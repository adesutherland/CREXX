/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/*
 * Built-in primary RXVM decimal engine and ABI-3 rxvmplugin implementation.
 *
 * Two-tier 62-bit Base-10^18 architecture (VM-DECIMAL-02a/b/c & VM-DECIMAL-64LIMB):
 *   - Tier 1 (Inline Cache Line 0): Finite decimals with 1..18 significant digits
 *     (0 .. 10^18 - 1 < 2^60 < 2^62) and normal exponents [-16000, +16000] live
 *     directly inline inside struct value (dec_fast_coeff, dec_fast_exp,
 *     dec_fast_digits, dec_fast_flags) with zero heap sidecar allocation.
 *   - Tier 2 (Multi-Limb 62-bit Base-10^18 sidecar `mc_dec64`): Wide decimals
 *     (>18 digits, e.g. 34-digit IEEE decimal128, 50-digit, 100+-digit arbitrary
 *     precision), extreme exponents, and NaN/Infinity store 62-bit Base-10^18
 *     limbs (`uint64_t limbs[]`, 18 decimal digits per limb, 2.25x fewer limbs
 *     and 5.06x fewer schoolbook products than 32-bit DECDPUN=8) in
 *     value->decimal_value, using branchless Barrett 10^18 reduction and Knuth
 *     Algorithm D, delegating seamlessly to Mike Cowlishaw's decNumber for
 *     fractional powers, FUZZ > 0, and extreme-exponent clamping/subnormals.
 */

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "rxvmplugin.h"
#include "mc_decimal.h"
#include "decNumber.h"
#include "decNumberLocal.h"

/*
 * Portable 128-bit unsigned arithmetic layer (`mc_u128`):
 *   - Uses native `__uint128_t` on 64-bit GCC/Clang targets.
 *   - Uses pure-C99 `uint64_t { lo, hi }` 64x64->128 widening arithmetic on
 *     WebAssembly (`wasm32`, which has native 64-bit `i64` registers/instructions
 *     without Clang `__SIZEOF_INT128__`), 32-bit C99 `rxlean` targets, and when
 *     `MC_FORCE_PORTABLE_U128` is defined for continuous 64-bit CI verification.
 */
#if defined(__SIZEOF_INT128__) && !defined(MC_FORCE_PORTABLE_U128)
#define MC_NATIVE_UINT128 1
typedef __uint128_t mc_u128;
#define MC_U128_CONST(hi_, lo_) ((((mc_u128)(hi_)) << 64) | ((mc_u128)(lo_)))

static inline mc_u128 mc_u128_make(uint64_t hi, uint64_t lo) {
    return (((mc_u128)hi) << 64) | (mc_u128)lo;
}
static inline mc_u128 mc_u128_from_u64(uint64_t x) { return (mc_u128)x; }
static inline uint64_t mc_u128_lo(mc_u128 x) { return (uint64_t)x; }
static inline uint64_t mc_u128_hi(mc_u128 x) { return (uint64_t)(x >> 64); }
static inline int mc_u128_fits_u64(mc_u128 x) { return (x >> 64) == 0u; }
static inline int mc_u128_eq(mc_u128 a, mc_u128 b) { return a == b; }
static inline int mc_u128_lt(mc_u128 a, mc_u128 b) { return a < b; }
static inline int mc_u128_gt(mc_u128 a, mc_u128 b) { return a > b; }
static inline mc_u128 mc_u128_add(mc_u128 a, mc_u128 b) { return a + b; }
static inline mc_u128 mc_u128_add_u64(mc_u128 a, uint64_t b) { return a + (mc_u128)b; }
static inline mc_u128 mc_u128_sub(mc_u128 a, mc_u128 b) { return a - b; }
static inline mc_u128 mc_u128_shl(mc_u128 a, int s) { return s ? (a << s) : a; }
static inline mc_u128 mc_u128_shr(mc_u128 a, int s) {
    if (s == 0) return a;
    if (s == 64) return a >> 64;
    return a >> s;
}
static inline mc_u128 mc_u128_mul64(uint64_t a, uint64_t b) {
    return (mc_u128)a * (mc_u128)b;
}
static inline mc_u128 mc_u128_mul_u64(mc_u128 a, uint64_t b) {
    return a * (mc_u128)b;
}
#else
#define MC_NATIVE_UINT128 0
typedef struct mc_u128 {
    uint64_t lo;
    uint64_t hi;
} mc_u128;
#define MC_U128_CONST(hi_, lo_) { (uint64_t)(lo_), (uint64_t)(hi_) }

static inline mc_u128 mc_u128_make(uint64_t hi, uint64_t lo) {
    mc_u128 r;
    r.lo = lo;
    r.hi = hi;
    return r;
}
static inline mc_u128 mc_u128_from_u64(uint64_t x) { return mc_u128_make(0ULL, x); }
static inline uint64_t mc_u128_lo(mc_u128 x) { return x.lo; }
static inline uint64_t mc_u128_hi(mc_u128 x) { return x.hi; }
static inline int mc_u128_fits_u64(mc_u128 x) { return x.hi == 0ULL; }
static inline int mc_u128_eq(mc_u128 a, mc_u128 b) {
    return a.lo == b.lo && a.hi == b.hi;
}
static inline int mc_u128_lt(mc_u128 a, mc_u128 b) {
    return (a.hi != b.hi) ? (a.hi < b.hi) : (a.lo < b.lo);
}
static inline int mc_u128_gt(mc_u128 a, mc_u128 b) {
    return (a.hi != b.hi) ? (a.hi > b.hi) : (a.lo > b.lo);
}
static inline mc_u128 mc_u128_add(mc_u128 a, mc_u128 b) {
    uint64_t lo = a.lo + b.lo;
    uint64_t hi = a.hi + b.hi + (lo < a.lo ? 1ULL : 0ULL);
    return mc_u128_make(hi, lo);
}
static inline mc_u128 mc_u128_add_u64(mc_u128 a, uint64_t b) {
    uint64_t lo = a.lo + b;
    uint64_t hi = a.hi + (lo < a.lo ? 1ULL : 0ULL);
    return mc_u128_make(hi, lo);
}
static inline mc_u128 mc_u128_sub(mc_u128 a, mc_u128 b) {
    uint64_t lo = a.lo - b.lo;
    uint64_t hi = a.hi - b.hi - (a.lo < b.lo ? 1ULL : 0ULL);
    return mc_u128_make(hi, lo);
}
static inline mc_u128 mc_u128_shl(mc_u128 a, int s) {
    if (s == 0) return a;
    if (s == 64) return mc_u128_make(a.lo, 0ULL);
    return mc_u128_make((a.hi << s) | (a.lo >> (64 - s)), a.lo << s);
}
static inline mc_u128 mc_u128_shr(mc_u128 a, int s) {
    if (s == 0) return a;
    if (s == 64) return mc_u128_make(0ULL, a.hi);
    return mc_u128_make(a.hi >> s, (a.lo >> s) | (a.hi << (64 - s)));
}
static inline mc_u128 mc_u128_mul64(uint64_t a, uint64_t b) {
    uint64_t a0 = (uint32_t)a;
    uint64_t a1 = a >> 32;
    uint64_t b0 = (uint32_t)b;
    uint64_t b1 = b >> 32;
    uint64_t p00 = a0 * b0;
    uint64_t p01 = a0 * b1;
    uint64_t p10 = a1 * b0;
    uint64_t p11 = a1 * b1;
    uint64_t mid = (p00 >> 32) + (uint32_t)p01 + (uint32_t)p10;
    uint64_t lo = (p00 & 0xFFFFFFFFULL) | (mid << 32);
    uint64_t hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
    return mc_u128_make(hi, lo);
}
static inline mc_u128 mc_u128_mul_u64(mc_u128 a, uint64_t b) {
    mc_u128 lo_prod = mc_u128_mul64(a.lo, b);
    return mc_u128_make(lo_prod.hi + a.hi * b, lo_prod.lo);
}
#endif

#define MC_FAST_MAX_DIGITS  18
#define MC_FAST_MAX_COEFF   999999999999999999ULL  /* 10^18 - 1 < 2^60 < 2^62 */
#define MC_LIMB_RADIX       1000000000000000000ULL /* 10^18 < 2^60 < 2^62 */
#define MC_LIMB_DIGITS      18
#define MC_FAST_SAFE_EXP    15000                  /* Inline int16 guard margin inside [-16000, 16000] */
#define MC_LIMB_SAFE_EXP    900000000              /* Multi-limb guard margin inside [-999999999, 999999999] */
#define MC_STACK_MAX_DIGITS 240                    /* Zero-malloc stack multi-limb threshold (14 limbs) */
#define MC_STACK_LIMBS      20                     /* Stack limb array capacity (up to 360 digits) */
#define MC_DEC64_MAGIC      0x62u

/*
 * Tier-2 multi-limb 62-bit Base-10^18 sidecar payload stored in value->decimal_value.
 * `digits` stays at offset 0 and `limbs` starts at 8-byte-aligned offset 16.
 */
typedef struct mc_dec64 {
    int32_t  digits;    /* Count of decimal digits in coefficient (>= 1) */
    int32_t  exponent;  /* Unbiased base-10 exponent */
    uint8_t  bits;      /* DECNEG (0x80), DECINF (0x40), DECNAN (0x20), DECSNAN (0x10) */
    uint8_t  magic;     /* MC_DEC64_MAGIC */
    uint16_t reserved;  /* Explicit alignment padding */
    uint32_t nlimbs;    /* Number of active uint64_t base-10^18 limbs (>= 1) */
    uint64_t limbs[1];  /* Flexible tail: limbs[0] is LSU, each in [0, 10^18 - 1] */
} mc_dec64;

typedef char mc_dec64_limbs_offset_must_be_16[
    offsetof(mc_dec64, limbs) == 16u ? 1 : -1];

/* Zero-copy read view unifying Tier-1 inline and Tier-2 multi-limb decimals. */
typedef struct mc_view {
    const uint64_t *limbs;
    uint32_t nlimbs;
    int32_t  digits;
    int32_t  exponent;
    uint8_t  bits;
    uint8_t  valid;
    uint64_t inline_limb;
} mc_view;

static const uint64_t MC_POW10_U64[20] = {
    1ULL,
    10ULL,
    100ULL,
    1000ULL,
    10000ULL,
    100000ULL,
    1000000ULL,
    10000000ULL,
    100000000ULL,
    1000000000ULL,
    10000000000ULL,
    100000000000ULL,
    1000000000000ULL,
    10000000000000ULL,
    100000000000000ULL,
    1000000000000000ULL,
    10000000000000000ULL,
    100000000000000000ULL,
    1000000000000000000ULL,
    10000000000000000000ULL
};

static const char MC_DEC_PAIR[200] = {
    '0','0','0','1','0','2','0','3','0','4','0','5','0','6','0','7','0','8','0','9',
    '1','0','1','1','1','2','1','3','1','4','1','5','1','6','1','7','1','8','1','9',
    '2','0','2','1','2','2','2','3','2','4','2','5','2','6','2','7','2','8','2','9',
    '3','0','3','1','3','2','3','3','3','4','3','5','3','6','3','7','3','8','3','9',
    '4','0','4','1','4','2','4','3','4','4','4','5','4','6','4','7','4','8','4','9',
    '5','0','5','1','5','2','5','3','5','4','5','5','5','6','5','7','5','8','5','9',
    '6','0','6','1','6','2','6','3','6','4','6','5','6','6','6','7','6','8','6','9',
    '7','0','7','1','7','2','7','3','7','4','7','5','7','6','7','7','7','8','7','9',
    '8','0','8','1','8','2','8','3','8','4','8','5','8','6','8','7','8','8','8','9',
    '9','0','9','1','9','2','9','3','9','4','9','5','9','6','9','7','9','8','9','9'
};

/* Write exact `digits` (1..18) ASCII decimal digits of `val` into `dst[0..digits-1]`. */
static inline void mc_format_u64_digits(char *dst, uint64_t val, int digits) {
    int pos = digits;
    while (pos >= 2) {
        uint64_t q = val / 100ULL;
        uint32_t r2 = (uint32_t)(val - q * 100ULL) * 2u;
        val = q;
        pos -= 2;
        dst[pos]     = MC_DEC_PAIR[r2];
        dst[pos + 1] = MC_DEC_PAIR[r2 + 1u];
    }
    if (pos == 1) {
        dst[0] = (char)('0' + (unsigned)val);
    }
}

/* Branchless ILP=3 formatter for a full 18-digit base-10^18 limb in [0, 10^18 - 1]. */
static inline void mc_format_u64_18(char *dst, uint64_t val) {
    uint64_t hi6_64 = val / 1000000000000ULL;
    uint64_t rem12  = val - hi6_64 * 1000000000000ULL;
    uint32_t hi6    = (uint32_t)hi6_64;
    uint32_t mid6   = (uint32_t)(rem12 / 1000000ULL);
    uint32_t lo6    = (uint32_t)(rem12 - (uint64_t)mid6 * 1000000ULL);

    uint32_t h_q1 = hi6 / 100u,  h_r2 = (hi6 - h_q1 * 100u) * 2u;
    uint32_t h_q2 = h_q1 / 100u, h_r1 = (h_q1 - h_q2 * 100u) * 2u;
    uint32_t h_r0 = h_q2 * 2u;

    uint32_t m_q1 = mid6 / 100u, m_r2 = (mid6 - m_q1 * 100u) * 2u;
    uint32_t m_q2 = m_q1 / 100u, m_r1 = (m_q1 - m_q2 * 100u) * 2u;
    uint32_t m_r0 = m_q2 * 2u;

    uint32_t l_q1 = lo6 / 100u,  l_r2 = (lo6 - l_q1 * 100u) * 2u;
    uint32_t l_q2 = l_q1 / 100u, l_r1 = (l_q1 - l_q2 * 100u) * 2u;
    uint32_t l_r0 = l_q2 * 2u;

    dst[0]  = MC_DEC_PAIR[h_r0]; dst[1]  = MC_DEC_PAIR[h_r0 + 1u];
    dst[2]  = MC_DEC_PAIR[h_r1]; dst[3]  = MC_DEC_PAIR[h_r1 + 1u];
    dst[4]  = MC_DEC_PAIR[h_r2]; dst[5]  = MC_DEC_PAIR[h_r2 + 1u];
    dst[6]  = MC_DEC_PAIR[m_r0]; dst[7]  = MC_DEC_PAIR[m_r0 + 1u];
    dst[8]  = MC_DEC_PAIR[m_r1]; dst[9]  = MC_DEC_PAIR[m_r1 + 1u];
    dst[10] = MC_DEC_PAIR[m_r2]; dst[11] = MC_DEC_PAIR[m_r2 + 1u];
    dst[12] = MC_DEC_PAIR[l_r0]; dst[13] = MC_DEC_PAIR[l_r0 + 1u];
    dst[14] = MC_DEC_PAIR[l_r1]; dst[15] = MC_DEC_PAIR[l_r1 + 1u];
    dst[16] = MC_DEC_PAIR[l_r2]; dst[17] = MC_DEC_PAIR[l_r2 + 1u];
}

/* Format all `digits` of canonical `limbs[0..nlimbs-1]` into `dst[0..digits-1]`. */
static inline void mc_format_limbs_digits(char *dst, const uint64_t *limbs,
                                          uint32_t nlimbs, int digits) {
    int top_d = digits - (int)(nlimbs - 1u) * MC_LIMB_DIGITS;
    mc_format_u64_digits(dst, limbs[nlimbs - 1u], top_d);
    char *p = dst + top_d;
    for (uint32_t idx = nlimbs - 1u; idx > 0u; --idx) {
        mc_format_u64_18(p, limbs[idx - 1u]);
        p += MC_LIMB_DIGITS;
    }
}

/* Format signed integer exponent (|e| <= 999999999) after 'e'/'E' into dst, returning end ptr. */
static inline char *mc_format_exp_suffix(char *dst, int32_t e, char exp_ch) {
    *dst++ = exp_ch;
    uint32_t u;
    if (e < 0) {
        *dst++ = '-';
        u = (uint32_t)(-e);
    } else {
        *dst++ = '+';
        u = (uint32_t)e;
    }
    if (u < 10u) {
        *dst++ = (char)('0' + u);
        return dst;
    }
    if (u < 100u) {
        uint32_t r2 = u * 2u;
        *dst++ = MC_DEC_PAIR[r2];
        *dst++ = MC_DEC_PAIR[r2 + 1u];
        return dst;
    }
    char tmp[12];
    int n = 0;
    while (u >= 100u) {
        uint32_t q = u / 100u;
        uint32_t r2 = (u - q * 100u) * 2u;
        u = q;
        tmp[n++] = MC_DEC_PAIR[r2 + 1u];
        tmp[n++] = MC_DEC_PAIR[r2];
    }
    if (u >= 10u) {
        uint32_t r2 = u * 2u;
        *dst++ = MC_DEC_PAIR[r2];
        *dst++ = MC_DEC_PAIR[r2 + 1u];
    } else {
        *dst++ = (char)('0' + u);
    }
    while (n > 0) {
        *dst++ = tmp[--n];
    }
    return dst;
}

static inline int mc_clz64(uint64_t x) {
#if !defined(MC_FORCE_PORTABLE_U128) && (defined(__GNUC__) || defined(__clang__)) && (defined(__LP64__) || defined(_WIN64) || defined(__wasm__))
    return __builtin_clzll(x);
#else
    uint32_t y = (uint32_t)(x >> 32);
    int n = 0;
    if (y == 0u) { n = 32; y = (uint32_t)x; }
    if ((y >> 16) == 0u) { n += 16; y <<= 16; }
    if ((y >> 24) == 0u) { n += 8;  y <<= 8;  }
    if ((y >> 28) == 0u) { n += 4;  y <<= 4;  }
    if ((y >> 30) == 0u) { n += 2;  y <<= 2;  }
    if ((y >> 31) == 0u) { n += 1; }
    return n;
#endif
}

static inline int mc_count_digits_u64(uint64_t x) {
    static const uint8_t GUESS[64] = {
        1,  1,  1,  1,  2,  2,  2,  3,  3,  3,  4,  4,  4,  4,  5,  5,
        5,  6,  6,  6,  7,  7,  7,  7,  8,  8,  8,  9,  9,  9,  10, 10,
        10, 10, 11, 11, 11, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 15,
        15, 15, 16, 16, 16, 16, 17, 17, 17, 18, 18, 18, 19, 19, 19, 19
    };
    if (x == 0ULL) return 1;
    int bit = 63 - mc_clz64(x);
    int g = GUESS[bit];
    return g + (x >= MC_POW10_U64[g] ? 1 : 0);
}

static const mc_u128 MC_POW10_U128[39] = {
    MC_U128_CONST(0x0000000000000000ULL, 0x0000000000000001ULL), /* 10^0 */
    MC_U128_CONST(0x0000000000000000ULL, 0x000000000000000aULL), /* 10^1 */
    MC_U128_CONST(0x0000000000000000ULL, 0x0000000000000064ULL), /* 10^2 */
    MC_U128_CONST(0x0000000000000000ULL, 0x00000000000003e8ULL), /* 10^3 */
    MC_U128_CONST(0x0000000000000000ULL, 0x0000000000002710ULL), /* 10^4 */
    MC_U128_CONST(0x0000000000000000ULL, 0x00000000000186a0ULL), /* 10^5 */
    MC_U128_CONST(0x0000000000000000ULL, 0x00000000000f4240ULL), /* 10^6 */
    MC_U128_CONST(0x0000000000000000ULL, 0x0000000000989680ULL), /* 10^7 */
    MC_U128_CONST(0x0000000000000000ULL, 0x0000000005f5e100ULL), /* 10^8 */
    MC_U128_CONST(0x0000000000000000ULL, 0x000000003b9aca00ULL), /* 10^9 */
    MC_U128_CONST(0x0000000000000000ULL, 0x00000002540be400ULL), /* 10^10 */
    MC_U128_CONST(0x0000000000000000ULL, 0x000000174876e800ULL), /* 10^11 */
    MC_U128_CONST(0x0000000000000000ULL, 0x000000e8d4a51000ULL), /* 10^12 */
    MC_U128_CONST(0x0000000000000000ULL, 0x000009184e72a000ULL), /* 10^13 */
    MC_U128_CONST(0x0000000000000000ULL, 0x00005af3107a4000ULL), /* 10^14 */
    MC_U128_CONST(0x0000000000000000ULL, 0x00038d7ea4c68000ULL), /* 10^15 */
    MC_U128_CONST(0x0000000000000000ULL, 0x002386f26fc10000ULL), /* 10^16 */
    MC_U128_CONST(0x0000000000000000ULL, 0x016345785d8a0000ULL), /* 10^17 */
    MC_U128_CONST(0x0000000000000000ULL, 0x0de0b6b3a7640000ULL), /* 10^18 */
    MC_U128_CONST(0x0000000000000000ULL, 0x8ac7230489e80000ULL), /* 10^19 */
    MC_U128_CONST(0x0000000000000005ULL, 0x6bc75e2d63100000ULL), /* 10^20 */
    MC_U128_CONST(0x0000000000000036ULL, 0x35c9adc5dea00000ULL), /* 10^21 */
    MC_U128_CONST(0x000000000000021eULL, 0x19e0c9bab2400000ULL), /* 10^22 */
    MC_U128_CONST(0x000000000000152dULL, 0x02c7e14af6800000ULL), /* 10^23 */
    MC_U128_CONST(0x000000000000d3c2ULL, 0x1bcecceda1000000ULL), /* 10^24 */
    MC_U128_CONST(0x0000000000084595ULL, 0x161401484a000000ULL), /* 10^25 */
    MC_U128_CONST(0x000000000052b7d2ULL, 0xdcc80cd2e4000000ULL), /* 10^26 */
    MC_U128_CONST(0x00000000033b2e3cULL, 0x9fd0803ce8000000ULL), /* 10^27 */
    MC_U128_CONST(0x00000000204fce5eULL, 0x3e25026110000000ULL), /* 10^28 */
    MC_U128_CONST(0x00000001431e0faeULL, 0x6d7217caa0000000ULL), /* 10^29 */
    MC_U128_CONST(0x0000000c9f2c9cd0ULL, 0x4674edea40000000ULL), /* 10^30 */
    MC_U128_CONST(0x0000007e37be2022ULL, 0xc0914b2680000000ULL), /* 10^31 */
    MC_U128_CONST(0x000004ee2d6d415bULL, 0x85acef8100000000ULL), /* 10^32 */
    MC_U128_CONST(0x0000314dc6448d93ULL, 0x38c15b0a00000000ULL), /* 10^33 */
    MC_U128_CONST(0x0001ed09bead87c0ULL, 0x378d8e6400000000ULL), /* 10^34 */
    MC_U128_CONST(0x0013426172c74d82ULL, 0x2b878fe800000000ULL), /* 10^35 */
    MC_U128_CONST(0x00c097ce7bc90715ULL, 0xb34b9f1000000000ULL), /* 10^36 */
    MC_U128_CONST(0x0785ee10d5da46d9ULL, 0x00f436a000000000ULL), /* 10^37 */
    MC_U128_CONST(0x4b3b4ca85a86c47aULL, 0x098a224000000000ULL)  /* 10^38 */
};

/*
 * Exact branchless Barrett reduction of x in [0, 3 * 10^36) by 10^18 = 2^18 * 5^18.
 * Avoids software __udivti3 calls entirely (compiles to straight-line 64-bit ALU ops).
 */
static inline uint64_t mc_split_u128_1e18(mc_u128 x, uint64_t *rem_out) {
    const uint64_t M = 10633823966279326983ULL; /* floor(2^105 / 5^18) */
    mc_u128 y = mc_u128_shr(x, 18);
    uint64_t y_lo = mc_u128_lo(y);
    uint64_t y_hi = mc_u128_hi(y);
    uint64_t m_lo_hi = mc_u128_hi(mc_u128_mul64(y_lo, M));
    mc_u128 z = mc_u128_add_u64(mc_u128_mul64(y_hi, M), m_lo_hi);
    uint64_t q = mc_u128_lo(mc_u128_shr(z, 41));
    mc_u128 r = mc_u128_sub(x, mc_u128_mul64(q, MC_LIMB_RADIX));
    if (!mc_u128_fits_u64(r) || mc_u128_lo(r) >= MC_LIMB_RADIX) {
        q++;
        r = mc_u128_sub(r, mc_u128_from_u64(MC_LIMB_RADIX));
    }
    *rem_out = mc_u128_lo(r);
    return q;
}

/*
 * Exact normalized 128-by-64 unsigned division (Knuth / Warren divlu2) for
 * 0 <= num < den * 2^64 and 1 <= den < 2^63. Uses two 64-bit hardware udivs
 * and zero __udivti3 libcalls.
 */
static inline uint64_t mc_udiv128_by_64(mc_u128 num, uint64_t den, uint64_t *rem_out) {
    if (mc_u128_fits_u64(num)) {
        uint64_t n64 = mc_u128_lo(num);
        uint64_t q64 = n64 / den;
        *rem_out = n64 - q64 * den;
        return q64;
    }
    int s = mc_clz64(den);
    uint64_t d = den << s;
    mc_u128 n = mc_u128_shl(num, s);
    uint64_t n_hi = mc_u128_hi(n);
    uint64_t n_lo = mc_u128_lo(n);
    uint64_t d1 = d >> 32;
    uint64_t d0 = (uint32_t)d;

    uint64_t q1 = n_hi / d1;
    uint64_t rhat = n_hi - q1 * d1;
    while (q1 >= (1ULL << 32) || q1 * d0 > (rhat << 32) + (n_lo >> 32)) {
        q1--;
        rhat += d1;
        if (rhat >= (1ULL << 32)) break;
    }
    uint64_t rem1 = ((n_hi << 32) | (n_lo >> 32)) - q1 * d;

    uint64_t q0 = rem1 / d1;
    rhat = rem1 - q0 * d1;
    while (q0 >= (1ULL << 32) || q0 * d0 > (rhat << 32) + (uint32_t)n_lo) {
        q0--;
        rhat += d1;
        if (rhat >= (1ULL << 32)) break;
    }
    uint64_t rem0 = ((rem1 << 32) | (uint32_t)n_lo) - q0 * d;
    *rem_out = rem0 >> s;
    return (q1 << 32) | q0;
}

/* Count decimal digits of x in [0, 3 * 10^36). */
static inline int mc_count_digits_u128(mc_u128 x) {
    if (mc_u128_fits_u64(x)) {
        return mc_count_digits_u64(mc_u128_lo(x));
    }
    uint64_t r18;
    uint64_t q18 = mc_split_u128_1e18(x, &r18);
    return MC_LIMB_DIGITS + mc_count_digits_u64(q18);
}

typedef struct mc_private_context {
    decContext ctx; /* Must stay at offset 0 for ABI-3 private_context stability */
    int32_t synced_digits;
    int synced_standard;
    char signal_buffer[128];
} mc_private_context;

static inline decContext *mc_ensure_synced(decplugin *plugin) {
    mc_private_context *priv = (mc_private_context *)plugin->base.private_context;
    const numeric_context *nc = plugin->num_context;
    if (nc) {
        int32_t d = (int32_t)nc->digits;
        int std = (int)nc->standard;
        if (priv->synced_digits != d || priv->synced_standard != std) {
            priv->ctx.digits = d;
            priv->synced_digits = d;
            priv->synced_standard = std;
            if (std == NUMERIC_STANDARD_COMMON) {
                priv->ctx.clamp = 1;
                priv->ctx.round = DEC_ROUND_HALF_EVEN;
            } else {
                priv->ctx.clamp = 0;
                priv->ctx.round = DEC_ROUND_HALF_UP;
            }
        }
    } else if (priv->synced_digits != DEFAULT_NUMERIC_DIGITS ||
               priv->synced_standard != NUMERIC_STANDARD_COMMON) {
        priv->ctx.digits = DEFAULT_NUMERIC_DIGITS;
        priv->ctx.clamp = 1;
        priv->ctx.round = DEC_ROUND_HALF_EVEN;
        priv->synced_digits = DEFAULT_NUMERIC_DIGITS;
        priv->synced_standard = NUMERIC_STANDARD_COMMON;
    }
    return &priv->ctx;
}

static void builtin_syncNumericContext(decplugin *plugin) {
    (void)mc_ensure_synced(plugin);
}

static void plugin_syncNumericContext(decplugin *plugin) {
    (void)mc_ensure_synced(plugin);
}

int rxvm_mc_is_builtin_plugin(const decplugin *plugin) {
    return plugin != NULL && plugin->syncNumericContext == builtin_syncNumericContext;
}

static void report_dec_error(decplugin *plugin, decContext *dec_context, uint32_t errors) {
    mc_private_context *priv = (mc_private_context *)plugin->base.private_context;

    if (errors & (DEC_Conversion_syntax | DEC_Invalid_operation)) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
    } else if (errors & DEC_Division_by_zero) {
        plugin->base.signal_number = RXSIGNAL_DIVISION_BY_ZERO;
    } else if (errors & (DEC_Overflow | DEC_Underflow)) {
        plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
    } else {
        plugin->base.signal_number = RXSIGNAL_ERROR;
    }
    snprintf(priv->signal_buffer, sizeof(priv->signal_buffer),
             "decNumber: %s", decContextStatusToString(dec_context));
    plugin->base.signal_string = priv->signal_buffer;
    dec_context->status = 0;
}

static inline void check_signal_fast(decplugin *plugin, decContext *dec_context) {
    uint32_t status = dec_context->status;
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    if (status) {
        if (status & DEC_Errors) {
            report_dec_error(plugin, dec_context, status & DEC_Errors);
            return;
        }
        dec_context->status = 0;
    }
}

static inline void clear_signal_fast(decplugin *plugin) {
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
}

static inline size_t getRequiredDecNumberSize(size_t digits) {
    if (digits <= DECNUMDIGITS) {
        return sizeof(decNumber);
    }
    size_t units = (digits + DECDPUN - 1u) / DECDPUN;
    return sizeof(decNumber) + ((units - DECNUMUNITS) * sizeof(decNumberUnit));
}

static inline decNumber *mc_alloc_decNumber(size_t digits, decNumber *stack_buf) {
    if (digits <= DECNUMDIGITS) return stack_buf;
    size_t bytes = getRequiredDecNumberSize(digits);
    decNumber *dn = (decNumber *)malloc(bytes);
    if (!dn) {
        RX_PANIC_OOM("malloc mc_decimal temporary decNumber", bytes, "decimal value");
    }
    return dn;
}

static inline size_t mc_required_dec64_size(uint32_t nlimbs) {
    uint32_t count = nlimbs > 0u ? nlimbs : 1u;
    return offsetof(mc_dec64, limbs) + (size_t)count * sizeof(uint64_t);
}

static inline mc_dec64 *mc_reserve_dec64(decplugin *plugin, value *number, uint32_t nlimbs) {
    size_t size = mc_required_dec64_size(nlimbs);
    void *existing = rxvm_value_decimal_data(number);
    rxvm_decimal_metadata *header = rxvm_value_decimal_header_from_data(existing);
    if (header && size <= header->capacity) {
        header->length = size;
        return (mc_dec64 *)existing;
    }
    if (!plugin->reserve_decimal(number, size)) {
        RX_PANIC_OOM("reserve mc_decimal 64-bit limb payload", size, "decimal value");
    }
    return (mc_dec64 *)rxvm_value_decimal_data(number);
}

static inline void mc_store_fast_p(decplugin *plugin, value *v, uint64_t coeff,
                                   int32_t exp, int digits, int neg) {
    if (__builtin_expect(v->kind != RXVM_VAL_DEC_FAST &&
                         (v->kind > RXVM_VAL_CSTR ||
                          (v->val_flags & RXVM_VAL_FLAG_OVERWRITE_SLOW_MASK) != 0u), 0)) {
        (void)plugin->reserve_decimal(v, 0u);
    }
    v->kind = RXVM_VAL_DEC_FAST;
    v->val_flags = rxvm_dec_fast_pack_flags(v->val_flags, (uint8_t)digits, neg);
    v->meta_i16 = (int16_t)exp;
    v->u.dec_fast_coeff = coeff;
}

#define mc_store_fast(v_, coeff_, exp_, digits_, neg_) \
    mc_store_fast_p(plugin, (v_), (coeff_), (exp_), (digits_), (neg_))

static inline void mc_store_special(decplugin *plugin, value *v, uint8_t bits) {
    mc_dec64 *d = mc_reserve_dec64(plugin, v, 1u);
    d->digits = 1;
    d->exponent = 0;
    d->bits = bits;
    d->magic = MC_DEC64_MAGIC;
    d->reserved = 0u;
    d->nlimbs = 1u;
    d->limbs[0] = 0ULL;
}

/*
 * Store a finite Base-10^18 limb array into `v`: automatically uses Tier-1
 * inline storage when nlimbs == 1 (1..18 digits) and exponent fits in int16,
 * otherwise uses Tier-2 `mc_dec64` in `v->decimal_value`.
 */
static inline void mc_store_limbs(decplugin *plugin, value *v,
                                  const uint64_t *limbs, uint32_t nlimbs,
                                  int32_t digits, int32_t exp, int neg) {
    if (nlimbs == 1u &&
        digits >= 1 && digits <= MC_FAST_MAX_DIGITS &&
        exp >= RXVM_DEC_FAST_EXP_MIN && exp <= RXVM_DEC_FAST_EXP_MAX) {
        mc_store_fast(v, limbs[0], exp, (int)digits, neg);
        return;
    }
    mc_dec64 *d = mc_reserve_dec64(plugin, v, nlimbs);
    d->digits = digits;
    d->exponent = exp;
    d->bits = neg ? DECNEG : 0u;
    d->magic = MC_DEC64_MAGIC;
    d->reserved = 0u;
    d->nlimbs = nlimbs;
    memcpy(d->limbs, limbs, (size_t)nlimbs * sizeof(uint64_t));
}

static inline void mc_unpack_value(const value *v, mc_view *out) {
    if (rxvm_value_is_fast_decimal(v)) {
        out->inline_limb = rxvm_dec_fast_coeff(v);
        out->limbs = &out->inline_limb;
        out->nlimbs = 1u;
        out->digits = (int32_t)rxvm_dec_fast_digits(v);
        out->exponent = (int32_t)rxvm_dec_fast_exp(v);
        out->bits = rxvm_dec_fast_is_neg(v) ? DECNEG : 0u;
        out->valid = 1u;
        return;
    }
    const void *dec_ptr = rxvm_value_decimal_data(v);
    size_t len = rxvm_value_heap_decimal_length(v);
    if (dec_ptr && len >= offsetof(mc_dec64, limbs) + sizeof(uint64_t)) {
        const mc_dec64 *d = (const mc_dec64 *)dec_ptr;
        out->inline_limb = 0ULL;
        out->limbs = d->limbs;
        out->nlimbs = d->nlimbs;
        out->digits = d->digits;
        out->exponent = d->exponent;
        out->bits = d->bits;
        out->valid = 1u;
        return;
    }
    out->inline_limb = 0ULL;
    out->limbs = &out->inline_limb;
    out->nlimbs = 1u;
    out->digits = 1;
    out->exponent = 0;
    out->bits = DECNAN;
    out->valid = 0u;
}

/* Lossless Base-10^18 `mc_view` -> Base-10^8 `decNumber` bridge. */
static decNumber *mc_view_to_decNumber(const mc_view *view, decNumber *stack_buf) {
    size_t cap_digits = view->digits > 1 ? (size_t)view->digits : 1u;
    decNumber *dn = mc_alloc_decNumber(cap_digits, stack_buf);
    if (view->bits & DECSPECIAL) {
        decNumberZero(dn);
        dn->bits = view->bits;
        return dn;
    }
    dn->digits = view->digits;
    dn->exponent = view->exponent;
    dn->bits = view->bits & DECNEG;
    if (view->nlimbs == 1u) {
        uint64_t c = view->limbs[0];
        if (c < 100000000ULL) {
            dn->lsu[0] = (Unit)c;
        } else if (c < 10000000000000000ULL) {
            uint64_t q = c / 100000000ULL;
            dn->lsu[0] = (Unit)(c - q * 100000000ULL);
            dn->lsu[1] = (Unit)q;
        } else {
            uint64_t q = c / 100000000ULL;
            uint64_t q2 = q / 100000000ULL;
            dn->lsu[0] = (Unit)(c - q * 100000000ULL);
            dn->lsu[1] = (Unit)(q - q2 * 100000000ULL);
            dn->lsu[2] = (Unit)q2;
        }
        return dn;
    }
    mc_u128 acc = mc_u128_from_u64(0ULL);
    int acc_digits = 0;
    uint32_t u = 0u;
    for (uint32_t i = 0u; i < view->nlimbs; ++i) {
        int limb_d = (i + 1u == view->nlimbs)
            ? (int)(view->digits - (int32_t)i * MC_LIMB_DIGITS)
            : MC_LIMB_DIGITS;
        acc = mc_u128_add(acc, mc_u128_mul64(view->limbs[i], MC_POW10_U64[acc_digits]));
        acc_digits += limb_d;
        while (acc_digits >= DECDPUN) {
            uint64_t rem8;
            uint64_t q8 = mc_udiv128_by_64(acc, 100000000ULL, &rem8);
            dn->lsu[u++] = (Unit)rem8;
            acc = mc_u128_from_u64(q8);
            acc_digits -= DECDPUN;
        }
    }
    if (acc_digits > 0 || u == 0u) {
        dn->lsu[u++] = (Unit)mc_u128_lo(acc);
    }
    return dn;
}

static inline decNumber *mc_get_decNumber_alloc(const value *v, decNumber *stack_buf) {
    mc_view view;
    mc_unpack_value(v, &view);
    return mc_view_to_decNumber(&view, stack_buf);
}

/* Lossless Base-10^8 `decNumber` -> Tier-1 inline or Tier-2 `mc_dec64` store. */
static void mc_store_decNumber(decplugin *plugin, value *v, const decNumber *dn) {
    if (dn->bits & DECSPECIAL) {
        mc_store_special(plugin, v, dn->bits);
        return;
    }
    int neg = (dn->bits & DECNEG) != 0;
    if (dn->digits >= 1 && dn->digits <= MC_FAST_MAX_DIGITS) {
        uint64_t coeff = (uint64_t)dn->lsu[0];
        if (dn->digits > 8) {
            coeff += (uint64_t)dn->lsu[1] * 100000000ULL;
            if (dn->digits > 16) {
                coeff += (uint64_t)dn->lsu[2] * 10000000000000000ULL;
            }
        }
        if (dn->exponent >= RXVM_DEC_FAST_EXP_MIN &&
            dn->exponent <= RXVM_DEC_FAST_EXP_MAX) {
            mc_store_fast(v, coeff, dn->exponent, (int)dn->digits, neg);
        } else {
            mc_store_limbs(plugin, v, &coeff, 1u, dn->digits, dn->exponent, neg);
        }
        return;
    }
    if (decNumberIsZero(dn)) {
        uint64_t z = 0ULL;
        mc_store_limbs(plugin, v, &z, 1u, 1, dn->exponent, neg);
        return;
    }

    uint32_t nlimbs = (uint32_t)((dn->digits + MC_LIMB_DIGITS - 1) / MC_LIMB_DIGITS);
    mc_dec64 *d = mc_reserve_dec64(plugin, v, nlimbs);
    d->digits = dn->digits;
    d->exponent = dn->exponent;
    d->bits = neg ? DECNEG : 0u;
    d->magic = MC_DEC64_MAGIC;
    d->reserved = 0u;
    d->nlimbs = nlimbs;

    uint32_t nunits = (uint32_t)D2U(dn->digits);
    mc_u128 acc = mc_u128_from_u64(0ULL);
    int acc_digits = 0;
    uint32_t k = 0u;
    for (uint32_t u = 0u; u < nunits; ++u) {
        int unit_d = (u + 1u == nunits)
            ? (int)(dn->digits - (int32_t)u * DECDPUN)
            : DECDPUN;
        acc = mc_u128_add(acc, mc_u128_mul64((uint64_t)dn->lsu[u], MC_POW10_U64[acc_digits]));
        acc_digits += unit_d;
        if (acc_digits >= MC_LIMB_DIGITS) {
            uint64_t r18;
            uint64_t q18 = mc_split_u128_1e18(acc, &r18);
            d->limbs[k++] = r18;
            acc = mc_u128_from_u64(q18);
            acc_digits -= MC_LIMB_DIGITS;
        }
    }
    if (acc_digits > 0 || k == 0u) {
        d->limbs[k++] = mc_u128_lo(acc);
    }
}

/* Round 64-bit significand c (total_digits in p+1 .. 20) down to p <= 18 digits. */
static inline void mc_round_u64(uint64_t c, int total_digits, int p, int half_even,
                                int32_t exp_in, uint64_t *out_c, int *out_d, int32_t *out_e) {
    int k = total_digits - p;
    uint64_t div = MC_POW10_U64[k];
    uint64_t half = div >> 1;
    uint64_t q = c / div;
    uint64_t r = c - q * div;
    int round_up = half_even
        ? (r > half || (r == half && (q & 1ULL) != 0ULL))
        : (r >= half);
    exp_in += k;
    if (round_up) {
        q++;
        if (q == MC_POW10_U64[p]) {
            q = MC_POW10_U64[p - 1];
            exp_in++;
        }
    }
    *out_c = q;
    *out_d = p;
    *out_e = exp_in;
}

/*
 * Round 128-bit significand c (total_digits in p+1 .. 36) down to p <= 18 digits
 * using branchless `mc_split_u128_1e18` (zero __udivti3 calls!).
 */
static inline void mc_round_u128(mc_u128 c, int total_digits, int p, int half_even,
                                 int32_t exp_in, uint64_t *out_c, int *out_d, int32_t *out_e) {
    if (mc_u128_fits_u64(c)) {
        mc_round_u64(mc_u128_lo(c), total_digits, p, half_even, exp_in, out_c, out_d, out_e);
        return;
    }
    int k = total_digits - p;
    uint64_t r18;
    uint64_t q18 = mc_split_u128_1e18(c, &r18);
    uint64_t q;
    int round_up;

    if (k < MC_LIMB_DIGITS) {
        uint64_t div = MC_POW10_U64[k];
        uint64_t half = div >> 1;
        uint64_t q_lo = r18 / div;
        uint64_t r = r18 - q_lo * div;
        q = q18 * MC_POW10_U64[MC_LIMB_DIGITS - k] + q_lo;
        round_up = half_even
            ? (r > half || (r == half && (q & 1ULL) != 0ULL))
            : (r >= half);
    } else if (k == MC_LIMB_DIGITS) {
        uint64_t half = MC_LIMB_RADIX >> 1;
        q = q18;
        round_up = half_even
            ? (r18 > half || (r18 == half && (q & 1ULL) != 0ULL))
            : (r18 >= half);
    } else {
        uint64_t div = MC_POW10_U64[k - MC_LIMB_DIGITS];
        uint64_t half = div >> 1;
        q = q18 / div;
        uint64_t r_hi = q18 - q * div;
        round_up = half_even
            ? (r_hi > half || (r_hi == half && (r18 != 0ULL || (q & 1ULL) != 0ULL)))
            : (r_hi > half || (r_hi == half));
    }

    exp_in += k;
    if (round_up) {
        q++;
        if (q == MC_POW10_U64[p]) {
            q = MC_POW10_U64[p - 1];
            exp_in++;
        }
    }
    *out_c = q;
    *out_d = p;
    *out_e = exp_in;
}

/* Increment canonical `p`-digit multi-limb integer by 1, handling all-9s rollover. */
static inline void mc_limbs_inc_rounded(uint64_t *limbs, uint32_t nlimbs,
                                        int p, int32_t *exp_io) {
    uint64_t carry = 1ULL;
    for (uint32_t i = 0u; i + 1u < nlimbs && carry; ++i) {
        uint64_t s = limbs[i] + 1ULL;
        if (s >= MC_LIMB_RADIX) {
            limbs[i] = s - MC_LIMB_RADIX;
        } else {
            limbs[i] = s;
            carry = 0ULL;
        }
    }
    if (carry) {
        int top_d = p - (int)(nlimbs - 1u) * MC_LIMB_DIGITS;
        uint64_t s = limbs[nlimbs - 1u] + 1ULL;
        if (s == MC_POW10_U64[top_d]) {
            limbs[nlimbs - 1u] = MC_POW10_U64[top_d - 1];
            (*exp_io)++;
        } else {
            limbs[nlimbs - 1u] = s;
        }
    }
}

/*
 * Round canonical non-zero multi-limb `limbs[0..*nlimbs_io-1]` from
 * `total_digits > p` down to `p >= 1` digits in place.
 */
static void mc_limbs_round_inplace(uint64_t *limbs, uint32_t *nlimbs_io,
                                   int total_digits, int p, int half_even,
                                   int32_t *exp_io) {
    uint32_t nlimbs = *nlimbs_io;
    int k = total_digits - p;
    int drop_limbs = k / MC_LIMB_DIGITS;
    int drop_rem = k % MC_LIMB_DIGITS;
    uint32_t out_limbs = (uint32_t)((p + MC_LIMB_DIGITS - 1) / MC_LIMB_DIGITS);
    uint32_t guard;
    int sticky = 0;

    if (drop_rem == 0) {
        uint64_t hi_drop = limbs[drop_limbs - 1];
        guard = (uint32_t)(hi_drop / MC_POW10_U64[17]);
        if (hi_drop - (uint64_t)guard * MC_POW10_U64[17] != 0ULL) sticky = 1;
        for (int i = 0; i < drop_limbs - 1 && !sticky; ++i) {
            if (limbs[i] != 0ULL) sticky = 1;
        }
        for (uint32_t i = 0u; i < out_limbs; ++i) {
            limbs[i] = limbs[(uint32_t)drop_limbs + i];
        }
    } else {
        for (int i = 0; i < drop_limbs; ++i) {
            if (limbs[i] != 0ULL) {
                sticky = 1;
                break;
            }
        }
        uint64_t div = MC_POW10_U64[drop_rem];
        uint64_t div_prev = MC_POW10_U64[drop_rem - 1];
        uint64_t cur = limbs[drop_limbs];
        uint64_t q_cur = cur / div;
        uint64_t r_cur = cur - q_cur * div;
        guard = (uint32_t)(r_cur / div_prev);
        if (r_cur - (uint64_t)guard * div_prev != 0ULL) sticky = 1;

        uint64_t mul = MC_POW10_U64[MC_LIMB_DIGITS - drop_rem];
        for (uint32_t i = 0u; i < out_limbs; ++i) {
            uint32_t src_idx = (uint32_t)drop_limbs + i;
            uint64_t lo_part = (i == 0u) ? q_cur : (limbs[src_idx] / div);
            uint64_t hi_part = 0ULL;
            if (src_idx + 1u < nlimbs) {
                uint64_t next_limb = limbs[src_idx + 1u];
                uint64_t next_q = next_limb / div;
                uint64_t next_rem = next_limb - next_q * div;
                hi_part = next_rem * mul;
            }
            limbs[i] = lo_part + hi_part;
        }
    }

    *exp_io += k;
    *nlimbs_io = out_limbs;
    int rup = half_even
        ? (guard > 5u || (guard == 5u && (sticky || (limbs[0] & 1ULL) != 0ULL)))
        : (guard >= 5u);
    if (rup) {
        mc_limbs_inc_rounded(limbs, out_limbs, p, exp_io);
    }
}

/* Scale non-zero `src[0..nsrc-1]` by `10^shift` (`shift >= 0`) into `dst`, returning `ndst`. */
static uint32_t mc_limbs_scale_pow10(uint64_t *dst, const uint64_t *src,
                                     uint32_t nsrc, int shift) {
    if (shift == 0) {
        if (dst != src) memcpy(dst, src, (size_t)nsrc * sizeof(uint64_t));
        return nsrc;
    }
    uint32_t shift_limbs = (uint32_t)(shift / MC_LIMB_DIGITS);
    int shift_rem = shift % MC_LIMB_DIGITS;
    if (shift_rem == 0) {
        memmove(dst + shift_limbs, src, (size_t)nsrc * sizeof(uint64_t));
        memset(dst, 0, (size_t)shift_limbs * sizeof(uint64_t));
        return nsrc + shift_limbs;
    }
    uint64_t mul = MC_POW10_U64[shift_rem];
    uint64_t carry = 0ULL;
    uint64_t tmp[MC_STACK_LIMBS];
    const uint64_t *in = (dst == src) ? tmp : src;
    if (dst == src) memcpy(tmp, src, (size_t)nsrc * sizeof(uint64_t));

    memset(dst, 0, (size_t)shift_limbs * sizeof(uint64_t));
    for (uint32_t i = 0u; i < nsrc; ++i) {
        uint64_t r18;
        carry = mc_split_u128_1e18(mc_u128_add_u64(mc_u128_mul64(in[i], mul), carry), &r18);
        dst[shift_limbs + i] = r18;
    }
    uint32_t ndst = shift_limbs + nsrc;
    if (carry != 0ULL) {
        dst[ndst++] = carry;
    }
    return ndst;
}

static inline int mc_limbs_count_digits(const uint64_t *limbs, uint32_t nlimbs) {
    return (int)(nlimbs - 1u) * MC_LIMB_DIGITS + mc_count_digits_u64(limbs[nlimbs - 1u]);
}

static size_t getDigits(decplugin *plugin) {
    return (size_t)((decContext *)(plugin->base.private_context))->digits;
}

static inline size_t required_string_size_ctx(const decContext *context, const value *number) {
    size_t digits = context->digits > 0 ? (size_t)context->digits : 0u;

    if (number) {
        if (rxvm_value_is_fast_decimal(number)) {
            size_t fast_d = (size_t)rxvm_dec_fast_digits(number);
            if (fast_d > digits) {
                digits = fast_d;
            }
        } else if (rxvm_value_decimal_data(number) && rxvm_value_heap_decimal_length(number) != 0u) {
            const mc_dec64 *d = (const mc_dec64 *)rxvm_value_decimal_data(number);
            if (d->digits > 0 && (size_t)d->digits > digits) {
                digits = (size_t)d->digits;
            }
        }
    }
    return digits > (SIZE_MAX - 16u) / 2u ? SIZE_MAX : digits * 2u + 16u;
}

static size_t getRequiredStringSize(decplugin *plugin, const value *number) {
    return required_string_size_ctx((const decContext *)plugin->base.private_context, number);
}

size_t rxvm_mc_required_string_size(decplugin *plugin, const value *number) {
    const decContext *context = mc_ensure_synced(plugin);
    return required_string_size_ctx(context, number);
}

/* Format pre-normalized ASCII significant digits `dig[0..digits-1]` with REXX layout rules. */
static inline size_t mc_layout_rexx_digits(const decplugin *plugin, const char *dig,
                                           int digits, int32_t exp, int neg,
                                           int32_t precision, char *string) {
    char *out = string;
    if (exp == 0) {
        if (neg) *out++ = '-';
        memcpy(out, dig, (size_t)digits);
        out += digits;
        *out = '\0';
        return (size_t)(out - string);
    }

    int64_t pre64 = (int64_t)digits + (int64_t)exp;
    if (exp < 0 && pre64 >= -5) {
        int pre = (int)pre64;
        if (neg) *out++ = '-';
        if (pre > 0) {
            memcpy(out, dig, (size_t)pre);
            out += pre;
            *out++ = '.';
            size_t rem = (size_t)(digits - pre);
            memcpy(out, dig + pre, rem);
            out += rem;
        } else {
            *out++ = '0';
            *out++ = '.';
            int zeros = -pre;
            for (int i = 0; i < zeros; ++i) *out++ = '0';
            memcpy(out, dig, (size_t)digits);
            out += digits;
        }
        *out = '\0';
        return (size_t)(out - string);
    }

    if (exp > 0 && exp <= precision - 1) {
        if (neg) *out++ = '-';
        memcpy(out, dig, (size_t)digits);
        out += digits;
        memset(out, '0', (size_t)exp);
        out += exp;
        *out = '\0';
        return (size_t)(out - string);
    }

    const numeric_context *nc = plugin->num_context;
    numeric_form form = nc ? nc->form : DEFAULT_NUMERIC_FORM;
    case_type casetype = nc ? nc->casetype : DEFAULT_NUMERIC_CASE;

    int32_t sci_e = exp + digits - 1;
    int int_digits = 1;
    if (form == NUMERIC_FORM_ENGINEERING && sci_e != 0) {
        int32_t adj;
        if (sci_e < 0) {
            adj = (-sci_e) % 3;
            if (adj != 0) adj = 3 - adj;
        } else {
            adj = sci_e % 3;
        }
        sci_e -= adj;
        int_digits += (int)adj;
    }

    if (neg) *out++ = '-';
    if (int_digits < digits) {
        memcpy(out, dig, (size_t)int_digits);
        out += int_digits;
        *out++ = '.';
        size_t rem = (size_t)(digits - int_digits);
        memcpy(out, dig + int_digits, rem);
        out += rem;
    } else {
        memcpy(out, dig, (size_t)digits);
        out += digits;
        for (int z = digits; z < int_digits; ++z) *out++ = '0';
    }
    if (sci_e != 0) {
        char exp_ch = (casetype == CASE_LOWER) ? 'e' : 'E';
        out = mc_format_exp_suffix(out, sci_e, exp_ch);
    }
    *out = '\0';
    return (size_t)(out - string);
}

/* Single-pass 2-digit-LUT DTOS formatter for Tier-1 inline 62-bit fast decimals. */
static size_t mc_fast_to_string_len(decplugin *plugin, const decContext *context,
                                    const value *number, char *string) {
    uint64_t c = rxvm_dec_fast_coeff(number);
    int32_t exp = (int32_t)rxvm_dec_fast_exp(number);
    int digits = (int)rxvm_dec_fast_digits(number);
    int neg = rxvm_dec_fast_is_neg(number);
    int32_t precision = context->digits;
    char *out = string;

    if (exp == 0 && digits <= precision) {
        if (neg) *out++ = '-';
        mc_format_u64_digits(out, c, digits);
        out += digits;
        *out = '\0';
        return (size_t)(out - string);
    }

    if (digits > precision) {
        uint64_t rc;
        int rd;
        int32_t re;
        mc_round_u64(c, digits, (int)precision,
                     context->round == DEC_ROUND_HALF_EVEN, exp,
                     &rc, &rd, &re);
        c = rc;
        digits = rd;
        exp = re;
    }
    if (c == 0ULL) {
        if (neg) *out++ = '-';
        *out++ = '0';
        *out = '\0';
        return (size_t)(out - string);
    }
    if ((c & 1ULL) == 0ULL) {
        while (digits > 1) {
            uint64_t q = c / 100ULL;
            if (q * 100ULL == c && digits > 2) {
                c = q;
                exp += 2;
                digits -= 2;
                continue;
            }
            uint64_t q1 = c / 10ULL;
            if (q1 * 10ULL != c) break;
            c = q1;
            exp += 1;
            digits -= 1;
        }
    }

    if (exp == 0) {
        if (neg) *out++ = '-';
        mc_format_u64_digits(out, c, digits);
        out += digits;
        *out = '\0';
        return (size_t)(out - string);
    }
    if (exp > 0 && exp <= precision - 1) {
        if (neg) *out++ = '-';
        mc_format_u64_digits(out, c, digits);
        out += digits;
        memset(out, '0', (size_t)exp);
        out += exp;
        *out = '\0';
        return (size_t)(out - string);
    }

    char dig[20];
    mc_format_u64_digits(dig, c, digits);
    return mc_layout_rexx_digits(plugin, dig, digits, exp, neg, precision, string);
}

/* Multi-limb 62-bit Base-10^18 DTOS formatter for Tier-2 `mc_dec64` values. */
static int mc_try_dec64_to_string_len(decplugin *plugin, const decContext *context,
                                      const mc_dec64 *d, char *string, size_t *len_out) {
    if (d->exponent < -MC_LIMB_SAFE_EXP || d->exponent > MC_LIMB_SAFE_EXP) {
        return 0;
    }
    int neg = (d->bits & DECNEG) != 0u;
    int32_t exp = d->exponent;
    int digits = (int)d->digits;
    int32_t precision = context->digits;

    if (d->nlimbs == 1u && d->limbs[0] == 0ULL) {
        char *out = string;
        if (neg) *out++ = '-';
        *out++ = '0';
        *out = '\0';
        *len_out = (size_t)(out - string);
        return 1;
    }

    /* Ultra-hot path: exact multi-limb integer within active precision. */
    if (exp == 0 && digits <= precision) {
        char *out = string;
        if (neg) *out++ = '-';
        mc_format_limbs_digits(out, d->limbs, d->nlimbs, digits);
        out += digits;
        *out = '\0';
        *len_out = (size_t)(out - string);
        return 1;
    }

    if (digits > MC_STACK_MAX_DIGITS) {
        return 0;
    }

    const uint64_t *limbs_ptr = d->limbs;
    uint32_t nlimbs = d->nlimbs;
    uint64_t work_limbs[MC_STACK_LIMBS];
    if (digits > precision) {
        memcpy(work_limbs, d->limbs, (size_t)nlimbs * sizeof(uint64_t));
        mc_limbs_round_inplace(work_limbs, &nlimbs, digits, (int)precision,
                               context->round == DEC_ROUND_HALF_EVEN, &exp);
        digits = (int)precision;
        limbs_ptr = work_limbs;
        if (exp < -MC_LIMB_SAFE_EXP || exp > MC_LIMB_SAFE_EXP) return 0;
    }

    char dig[MC_STACK_MAX_DIGITS + 8];
    mc_format_limbs_digits(dig, limbs_ptr, nlimbs, digits);
    while (digits > 1 && dig[digits - 1] == '0') {
        digits--;
        exp++;
    }
    *len_out = mc_layout_rexx_digits(plugin, dig, digits, exp, neg, precision, string);
    return 1;
}

static size_t decNumberToCREXXString_len(decplugin *plugin, decContext *context,
                                         decNumber *number, char *buffer) {
    numeric_context *num_context = plugin->num_context;
    numeric_form form = num_context ? num_context->form : DEFAULT_NUMERIC_FORM;
    case_type casetype = num_context ? num_context->casetype : DEFAULT_NUMERIC_CASE;

    #define LOWER_THRESHOLD (-5)

    int32_t exponent;
    int32_t precision = context->digits;
    int32_t upper_threshold = precision - 1;

    if (number->exponent == 0) {
        exponent = number->digits - 1;
        if (exponent >= LOWER_THRESHOLD && exponent <= upper_threshold) {
            decNumberToString(number, buffer);
            return strlen(buffer);
        }
    }

    decNumberNormalize(number, number, context);
    exponent = number->exponent;

    if (exponent >= LOWER_THRESHOLD && exponent <= upper_threshold) {
        if (exponent <= 0) {
            decNumberToString(number, buffer);
            return strlen(buffer);
        } else {
            int32_t saved_exp = number->exponent;
            number->exponent = 0;
            decNumberToString(number, buffer);
            number->exponent = saved_exp;
            size_t base_len = strlen(buffer);
            memset(buffer + base_len, '0', (size_t)exponent);
            buffer[base_len + (size_t)exponent] = '\0';
            return base_len + (size_t)exponent;
        }
    } else {
        if (form == NUMERIC_FORM_ENGINEERING)
            decNumberToEngString(number, buffer);
        else
            decNumberToString(number, buffer);
    }

    char *p = buffer;
    if (casetype == CASE_LOWER) {
        for (; *p; p++) {
            if (*p == 'E') *p = 'e';
        }
    } else if (casetype == CASE_UPPER) {
        for (; *p; p++) {
            if (*p == 'e') *p = 'E';
        }
    } else {
        p += strlen(buffer);
    }
    return (size_t)(p - buffer);
}

static inline uint64_t mc_pack_digits_u64(const uint8_t *d, int len) {
    uint64_t v = 0ULL;
    int i = 0;
    for (; i + 4 <= len; i += 4) {
        uint32_t c4 = (uint32_t)d[i] * 1000u + (uint32_t)d[i + 1] * 100u +
                      (uint32_t)d[i + 2] * 10u + (uint32_t)d[i + 3];
        v = v * 10000ULL + (uint64_t)c4;
    }
    for (; i < len; ++i) {
        v = v * 10ULL + (uint64_t)d[i];
    }
    return v;
}

/*
 * Single-scan ASCII parser into Base-10^18 limbs (`limbs_buf[0..MC_STACK_LIMBS-1]`)
 * for up to `MC_STACK_MAX_DIGITS` (240) significant digits and ANY context->digits!
 * Keeps `<= 18` significant-digit inputs in a single 64-bit integer register with
 * zero buffer traffic. Returns 1 on success, 0 to fall back to decNumberFromString.
 */
static int mc_try_parse_to_view(const decContext *context, const char *str,
                                mc_view *out_view, uint64_t *limbs_buf) {
    if (!str) return 0;
    int p = (int)context->digits;
    if (p < 1) return 0;

    const unsigned char *s = (const unsigned char *)str;
    int neg = 0;
    if (*s == '-') {
        neg = 1;
        s++;
    } else if (*s == '+') {
        s++;
    }
    if (*s == '\0') return 0;

    uint64_t coeff = 0ULL;
    int sig_digits = 0;
    int frac_digits = 0;
    int seen_dot = 0;
    int has_digit = 0;
    uint8_t d_buf[MC_STACK_MAX_DIGITS];

    for (;; s++) {
        unsigned int d = (unsigned int)(*s) - (unsigned int)'0';
        if (d <= 9u) {
            has_digit = 1;
            if (seen_dot) {
                if (frac_digits > MC_LIMB_SAFE_EXP) return 0;
                frac_digits++;
            }
            if (sig_digits == 0 && d == 0u) {
                continue;
            }
            if (sig_digits < MC_FAST_MAX_DIGITS) {
                coeff = coeff * 10ULL + (uint64_t)d;
                sig_digits++;
                continue;
            }
            if (sig_digits == MC_FAST_MAX_DIGITS) {
                /* Spill first 18 digits into d_buf[0..17] on 19th significant digit. */
                uint64_t tmp = coeff;
                for (int k = MC_FAST_MAX_DIGITS - 1; k >= 0; --k) {
                    uint64_t q = tmp / 10ULL;
                    d_buf[k] = (uint8_t)(tmp - q * 10ULL);
                    tmp = q;
                }
            } else if (sig_digits >= MC_STACK_MAX_DIGITS) {
                return 0;
            }
            d_buf[sig_digits++] = (uint8_t)d;
            continue;
        }
        if (*s == '.' && !seen_dot) {
            seen_dot = 1;
            continue;
        }
        break;
    }

    if (!has_digit) return 0;

    int64_t exp_val = 0;
    if (*s != '\0') {
        if (*s != 'e' && *s != 'E') return 0;
        s++;
        int nege = 0;
        if (*s == '-') {
            nege = 1;
            s++;
        } else if (*s == '+') {
            s++;
        }
        unsigned int ed = (unsigned int)(*s) - (unsigned int)'0';
        if (ed > 9u) return 0;
        do {
            if (exp_val <= MC_LIMB_SAFE_EXP) {
                exp_val = exp_val * 10 + (int64_t)ed;
            }
            s++;
            ed = (unsigned int)(*s) - (unsigned int)'0';
        } while (ed <= 9u);
        if (*s != '\0') return 0;
        if (exp_val > MC_LIMB_SAFE_EXP) return 0;
        if (nege) exp_val = -exp_val;
    }

    int64_t final_exp64 = exp_val - (int64_t)frac_digits;
    if (final_exp64 < -MC_LIMB_SAFE_EXP || final_exp64 > MC_LIMB_SAFE_EXP) return 0;
    int32_t final_exp = (int32_t)final_exp64;

    out_view->bits = neg ? DECNEG : 0u;
    out_view->valid = 1u;

    /* Zero value */
    if (sig_digits == 0) {
        limbs_buf[0] = 0ULL;
        out_view->limbs = limbs_buf;
        out_view->nlimbs = 1u;
        out_view->digits = 1;
        out_view->exponent = final_exp;
        return 1;
    }

    /* Fast 1-limb path: 1..18 significant digits */
    if (sig_digits <= MC_FAST_MAX_DIGITS) {
        if (sig_digits <= p) {
            limbs_buf[0] = coeff;
            out_view->limbs = limbs_buf;
            out_view->nlimbs = 1u;
            out_view->digits = sig_digits;
            out_view->exponent = final_exp;
            return 1;
        }
        uint64_t rc;
        int rd;
        int32_t re;
        mc_round_u64(coeff, sig_digits, p, context->round == DEC_ROUND_HALF_EVEN,
                     final_exp, &rc, &rd, &re);
        if (re < -MC_LIMB_SAFE_EXP || re > MC_LIMB_SAFE_EXP) return 0;
        limbs_buf[0] = rc;
        out_view->limbs = limbs_buf;
        out_view->nlimbs = 1u;
        out_view->digits = rd;
        out_view->exponent = re;
        return 1;
    }

    /* Multi-limb path: 19..240 significant digits in d_buf[0..sig_digits-1] */
    int kept = (sig_digits <= p) ? sig_digits : p;
    if (sig_digits > p) {
        final_exp += (sig_digits - p);
        if (final_exp > MC_LIMB_SAFE_EXP) return 0;
    }
    uint32_t nlimbs = (uint32_t)((kept + MC_LIMB_DIGITS - 1) / MC_LIMB_DIGITS);
    int pos = kept;
    for (uint32_t i = 0u; i < nlimbs; ++i) {
        int chunk = (pos >= MC_LIMB_DIGITS) ? MC_LIMB_DIGITS : pos;
        pos -= chunk;
        limbs_buf[i] = mc_pack_digits_u64(d_buf + pos, chunk);
    }

    if (sig_digits > p) {
        uint8_t guard = d_buf[p];
        int sticky = 0;
        for (int j = p + 1; j < sig_digits; ++j) {
            if (d_buf[j] != 0u) {
                sticky = 1;
                break;
            }
        }
        int half_even = (context->round == DEC_ROUND_HALF_EVEN);
        int rup = half_even
            ? (guard > 5u || (guard == 5u && (sticky || (limbs_buf[0] & 1ULL) != 0ULL)))
            : (guard >= 5u);
        if (rup) {
            mc_limbs_inc_rounded(limbs_buf, nlimbs, p, &final_exp);
            if (final_exp > MC_LIMB_SAFE_EXP) return 0;
        }
    }

    out_view->limbs = limbs_buf;
    out_view->nlimbs = nlimbs;
    out_view->digits = kept;
    out_view->exponent = final_exp;
    return 1;
}

static inline int mc_try_parse_value(decplugin *plugin, const decContext *context,
                                     const char *str, value *result) {
    mc_view v;
    uint64_t limbs_buf[MC_STACK_LIMBS];
    if (!mc_try_parse_to_view(context, str, &v, limbs_buf)) {
        return 0;
    }
    mc_store_limbs(plugin, result, v.limbs, v.nlimbs, v.digits, v.exponent,
                   (v.bits & DECNEG) != 0u);
    return 1;
}

static void decimalFromString_impl(decplugin *plugin, decContext *context,
                                   value *result, const char *string) {
    if (mc_try_parse_value(plugin, context, string, result)) {
        clear_signal_fast(plugin);
        return;
    }
    decNumber stack_dn;
    size_t req_digits = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *dn = mc_alloc_decNumber(req_digits, &stack_dn);
    decNumberFromString(dn, string, context);
    mc_store_decNumber(plugin, result, dn);
    if (dn != &stack_dn) free(dn);
    check_signal_fast(plugin, context);
}

static void decimalFromString(decplugin *plugin, value *result, const char *string) {
    decimalFromString_impl(plugin, (decContext *)plugin->base.private_context, result, string);
}

void rxvm_mc_from_string(decplugin *plugin, value *result, const char *string) {
    decimalFromString_impl(plugin, mc_ensure_synced(plugin), result, string);
}

static size_t decimalToString_impl(decplugin *plugin, decContext *context,
                                   const value *number, char *string) {
    clear_signal_fast(plugin);

    if (rxvm_value_is_fast_decimal(number)) {
        return mc_fast_to_string_len(plugin, context, number, string);
    }

    const void *dec_ptr = rxvm_value_decimal_data(number);
    if (!dec_ptr || rxvm_value_heap_decimal_length(number) < offsetof(mc_dec64, limbs) + sizeof(uint64_t)) {
        memcpy(string, "nan", 4);
        return 3u;
    }

    const mc_dec64 *d = (const mc_dec64 *)dec_ptr;
    if (d->bits & DECINF) {
        if (d->bits & DECNEG) {
            memcpy(string, "-inf", 5);
            return 4u;
        }
        memcpy(string, "inf", 4);
        return 3u;
    }
    if (d->bits & (DECNAN | DECSNAN)) {
        memcpy(string, "nan", 4);
        return 3u;
    }

    size_t fast_len = 0u;
    if (mc_try_dec64_to_string_len(plugin, context, d, string, &fast_len)) {
        return fast_len;
    }

    decNumber stack_dn;
    decNumber *dn = mc_get_decNumber_alloc(number, &stack_dn);
    size_t len = decNumberToCREXXString_len(plugin, context, dn, string);
    if (dn != &stack_dn) free(dn);
    context->status = 0;
    clear_signal_fast(plugin);
    return len;
}

static void decimalToString(decplugin *plugin, const value *number, char *string) {
    decContext *context = (decContext *)(plugin->base.private_context);
    (void)decimalToString_impl(plugin, context, number, string);
}

size_t rxvm_mc_to_string_len(decplugin *plugin, const value *number, char *string) {
    decContext *context = mc_ensure_synced(plugin);
    return decimalToString_impl(plugin, context, number, string);
}

static inline void decimalFromInt_impl(decplugin *plugin, decContext *context,
                                       value *result, rxinteger val) {
    clear_signal_fast(plugin);
    context->status = 0;
    uint64_t mag = (val < 0) ? (0ULL - (uint64_t)val) : (uint64_t)val;
    if (mag <= MC_FAST_MAX_COEFF) {
        int digits = mc_count_digits_u64(mag);
        mc_store_fast(result, mag, 0, digits, val < 0);
        return;
    }
    /* 19-digit signed 64-bit integer (10^18 .. 9,223,372,036,854,775,808): 2 Base-10^18 limbs */
    uint64_t limbs[2];
    uint64_t hi = mag / MC_LIMB_RADIX;
    limbs[0] = mag - hi * MC_LIMB_RADIX;
    limbs[1] = hi;
    mc_store_limbs(plugin, result, limbs, 2u, 19, 0, val < 0);
}

static void decimalFromInt(decplugin *plugin, value *result, const rxinteger val) {
    decimalFromInt_impl(plugin, (decContext *)plugin->base.private_context, result, val);
}

void rxvm_mc_from_int(decplugin *plugin, value *result, rxinteger input) {
    decimalFromInt_impl(plugin, mc_ensure_synced(plugin), result, input);
}

static inline void decimalToInt_impl(decplugin *plugin, decContext *context,
                                     const value *number, rxinteger *integer) {
    if (rxvm_value_is_fast_decimal(number)) {
        uint64_t c = rxvm_dec_fast_coeff(number);
        int32_t e = (int32_t)rxvm_dec_fast_exp(number);
        int neg = rxvm_dec_fast_is_neg(number);
        clear_signal_fast(plugin);
        if (c == 0ULL) {
            *integer = 0;
            return;
        }
        if (e == 0) {
            *integer = neg ? -(rxinteger)c : (rxinteger)c;
            return;
        }
        if (e > 0) {
            int d = (int)rxvm_dec_fast_digits(number);
            if (d + e <= 19 && e <= 18) {
                uint64_t factor = MC_POW10_U64[e];
                if (c <= UINT64_MAX / factor) {
                    uint64_t total = c * factor;
                    if (!neg && total <= (uint64_t)INT64_MAX) {
                        *integer = (rxinteger)total;
                        return;
                    }
                    if (neg && total <= (uint64_t)INT64_MAX + 1ULL) {
                        *integer = (total == (uint64_t)INT64_MAX + 1ULL)
                            ? (rxinteger)INT64_MIN
                            : -(rxinteger)total;
                        return;
                    }
                }
            }
            *integer = 0;
            context->status |= DEC_Invalid_operation;
            check_signal_fast(plugin, context);
            return;
        } else {
            int neg_e = -e;
            int d = (int)rxvm_dec_fast_digits(number);
            if (neg_e < d) {
                uint64_t factor = MC_POW10_U64[neg_e];
                uint64_t q = c / factor;
                if (q * factor == c) {
                    *integer = neg ? -(rxinteger)q : (rxinteger)q;
                    return;
                }
            }
            *integer = 0;
            context->status |= DEC_Invalid_operation;
            check_signal_fast(plugin, context);
            return;
        }
    }

    /* Fast path for 19-digit integer Tier-2 `mc_dec64` (exponent == 0, nlimbs == 2) */
    if (rxvm_value_decimal_data(number) && rxvm_value_heap_decimal_length(number) >= offsetof(mc_dec64, limbs) + 2u * sizeof(uint64_t)) {
        const mc_dec64 *d64 = (const mc_dec64 *)rxvm_value_decimal_data(number);
        if (!(d64->bits & DECSPECIAL) && d64->exponent == 0 && d64->nlimbs == 2u && d64->digits == 19) {
            uint64_t total = d64->limbs[1] * MC_LIMB_RADIX + d64->limbs[0];
            int neg = (d64->bits & DECNEG) != 0u;
            clear_signal_fast(plugin);
            if (!neg && total <= (uint64_t)INT64_MAX) {
                *integer = (rxinteger)total;
                return;
            }
            if (neg && total <= (uint64_t)INT64_MAX + 1ULL) {
                *integer = (total == (uint64_t)INT64_MAX + 1ULL)
                    ? (rxinteger)INT64_MIN
                    : -(rxinteger)total;
                return;
            }
            *integer = 0;
            context->status |= DEC_Invalid_operation;
            check_signal_fast(plugin, context);
            return;
        }
    }

    decNumber stack_buf;
    decNumber *dn = mc_get_decNumber_alloc(number, &stack_buf);
    *integer = decNumberToInt64(dn, context);
    if (dn != &stack_buf) free(dn);
    check_signal_fast(plugin, context);
}

static void decimalToInt(decplugin *plugin, const value *number, rxinteger *integer) {
    decimalToInt_impl(plugin, (decContext *)plugin->base.private_context, number, integer);
}

void rxvm_mc_to_int(decplugin *plugin, const value *number, rxinteger *integer) {
    decimalToInt_impl(plugin, mc_ensure_synced(plugin), number, integer);
}

static void decimalFromDouble_impl(decplugin *plugin, decContext *context,
                                   value *result, double input) {
    char buffer[32];

    if (isnan(input)) {
        mc_store_special(plugin, result, DECNAN);
        clear_signal_fast(plugin);
        return;
    }

    if (isinf(input)) {
        mc_store_special(plugin, result, (uint8_t)(DECINF | (signbit(input) ? DECNEG : 0u)));
        clear_signal_fast(plugin);
        return;
    }

    if (input == 0.0) {
        mc_store_fast(result, 0ULL, 0, 1, signbit(input) != 0);
        clear_signal_fast(plugin);
        return;
    }

    snprintf(buffer, sizeof(buffer), "%.16g", input);
    decimalFromString_impl(plugin, context, result, buffer);
}

static void decimalFromDouble(decplugin *plugin, value *result, double input) {
    decimalFromDouble_impl(plugin, (decContext *)plugin->base.private_context, result, input);
}

void rxvm_mc_from_double(decplugin *plugin, value *result, double input) {
    decimalFromDouble_impl(plugin, mc_ensure_synced(plugin), result, input);
}

static void decimalToDouble_impl(decplugin *plugin, decContext *context,
                                 const value *input, double *result) {
    if (rxvm_value_is_fast_decimal(input)) {
        uint64_t c = rxvm_dec_fast_coeff(input);
        int32_t e = (int32_t)rxvm_dec_fast_exp(input);
        int neg = rxvm_dec_fast_is_neg(input);
        clear_signal_fast(plugin);
        if (c == 0ULL) {
            *result = neg ? -0.0 : 0.0;
            return;
        }
        if (c <= 9007199254740992ULL && e >= -22 && e <= 22) {
            static const double POW10_F64[23] = {
                1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
                1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22
            };
            double val = (double)c;
            val = (e >= 0) ? (val * POW10_F64[e]) : (val / POW10_F64[-e]);
            *result = neg ? -val : val;
            return;
        }
    }

    mc_view v;
    mc_unpack_value(input, &v);
    if (v.bits & (DECNAN | DECSNAN)) {
        *result = NAN;
        clear_signal_fast(plugin);
        return;
    }
    if (v.bits & DECINF) {
        *result = (v.bits & DECNEG) ? -INFINITY : INFINITY;
        clear_signal_fast(plugin);
        return;
    }
    if (v.nlimbs == 1u && v.limbs[0] == 0ULL) {
        *result = (v.bits & DECNEG) ? -0.0 : 0.0;
        clear_signal_fast(plugin);
        return;
    }

    char stack_buf[128];
    decNumber stack_dn;
    decNumber *dn = mc_view_to_decNumber(&v, &stack_dn);
    size_t bufferSize = required_string_size_ctx(context, input);
    char *buffer = (bufferSize <= sizeof(stack_buf)) ? stack_buf : (char *)malloc(bufferSize);
    if (buffer == NULL) {
        if (dn != &stack_dn) free(dn);
        RX_PANIC_OOM("malloc mc_decimal double conversion buffer", bufferSize, "decimal value");
    }

    decNumberToString(dn, buffer);
    if (dn != &stack_dn) free(dn);
    *result = strtod(buffer, NULL);
    if (buffer != stack_buf) free(buffer);
    check_signal_fast(plugin, context);
}

static void decimalToDouble(decplugin *plugin, const value *input, double *result) {
    decimalToDouble_impl(plugin, (decContext *)plugin->base.private_context, input, result);
}

void rxvm_mc_to_double(decplugin *plugin, const value *input, double *result) {
    decimalToDouble_impl(plugin, mc_ensure_synced(plugin), input, result);
}

static inline decNumber *mc_parse_literal(decContext *context, const char *lit,
                                          decNumber *local_buf) {
    size_t digits = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *dn = mc_alloc_decNumber(digits, local_buf);
    decNumberFromString(dn, lit, context);
    return dn;
}

/* Tier-1 fast 62-bit inline DADD / DSUB for p = context->digits <= 18. */
static inline int mc_try_fast_add_sub(decplugin *plugin, const decContext *context,
                                      value *result, const value *op1, const value *op2,
                                      int negate_op2) {
    int p = (int)context->digits;
    if (p > MC_FAST_MAX_DIGITS) return 0;
    if (!rxvm_value_is_fast_decimal(op1) || !rxvm_value_is_fast_decimal(op2)) return 0;

    int32_t e1 = (int32_t)rxvm_dec_fast_exp(op1);
    int32_t e2 = (int32_t)rxvm_dec_fast_exp(op2);
    if (e1 < -MC_FAST_SAFE_EXP || e1 > MC_FAST_SAFE_EXP ||
        e2 < -MC_FAST_SAFE_EXP || e2 > MC_FAST_SAFE_EXP) {
        return 0;
    }

    uint64_t c1 = rxvm_dec_fast_coeff(op1);
    uint64_t c2 = rxvm_dec_fast_coeff(op2);
    int s1 = rxvm_dec_fast_is_neg(op1);
    int s2 = rxvm_dec_fast_is_neg(op2) ^ negate_op2;
    int half_even = (context->round == DEC_ROUND_HALF_EVEN);

    if (e1 == e2) {
        clear_signal_fast(plugin);
        if (s1 == s2) {
            if (c1 == 0ULL && c2 == 0ULL) {
                mc_store_fast(result, 0ULL, e1, 1, s1);
                return 1;
            }
            uint64_t sum = c1 + c2;
            int d = mc_count_digits_u64(sum);
            if (d <= p) {
                mc_store_fast(result, sum, e1, d, s1);
            } else {
                uint64_t rc; int rd; int32_t re;
                mc_round_u64(sum, d, p, half_even, e1, &rc, &rd, &re);
                mc_store_fast(result, rc, re, rd, s1);
            }
            return 1;
        } else {
            if (c1 == c2) {
                mc_store_fast(result, 0ULL, e1, 1, 0);
                return 1;
            }
            uint64_t diff = (c1 > c2) ? (c1 - c2) : (c2 - c1);
            int rs = (c1 > c2) ? s1 : s2;
            int d = mc_count_digits_u64(diff);
            if (d <= p) {
                mc_store_fast(result, diff, e1, d, rs);
            } else {
                uint64_t rc; int rd; int32_t re;
                mc_round_u64(diff, d, p, half_even, e1, &rc, &rd, &re);
                mc_store_fast(result, rc, re, rd, rs);
            }
            return 1;
        }
    }

    if (c1 == 0ULL || c2 == 0ULL) {
        if (c1 == 0ULL && c2 == 0ULL) {
            clear_signal_fast(plugin);
            mc_store_fast(result, 0ULL, (e1 < e2 ? e1 : e2), 1, (s1 && s2) ? 1 : 0);
            return 1;
        }
        uint64_t c = (c1 != 0ULL) ? c1 : c2;
        int d = (int)((c1 != 0ULL) ? rxvm_dec_fast_digits(op1) : rxvm_dec_fast_digits(op2));
        int s = (c1 != 0ULL) ? s1 : s2;
        int32_t ce = (c1 != 0ULL) ? e1 : e2;
        int32_t ze = (c1 != 0ULL) ? e2 : e1;
        clear_signal_fast(plugin);
        if (d > p) {
            uint64_t rc; int rd; int32_t re;
            mc_round_u64(c, d, p, half_even, ce, &rc, &rd, &re);
            c = rc; d = rd; ce = re;
        }
        if (ze < ce && d < p) {
            int32_t pad = ce - ze;
            if (pad > p - d) pad = p - d;
            c *= MC_POW10_U64[pad];
            d += (int)pad;
            ce -= pad;
        }
        mc_store_fast(result, c, ce, d, s);
        return 1;
    }

    int d1 = (int)rxvm_dec_fast_digits(op1);
    int d2 = (int)rxvm_dec_fast_digits(op2);
    if (e1 < e2) {
        uint64_t tc = c1; c1 = c2; c2 = tc;
        int32_t te = e1; e1 = e2; e2 = te;
        int ts = s1; s1 = s2; s2 = ts;
        int td = d1; d1 = d2; d2 = td;
    }
    int32_t delta = e1 - e2;
    if (delta <= 19) {
        clear_signal_fast(plugin);
        if (d1 + delta <= 18) {
            uint64_t a = c1 * MC_POW10_U64[delta];
            if (s1 == s2) {
                uint64_t sum = a + c2;
                int d = mc_count_digits_u64(sum);
                if (d <= p) {
                    mc_store_fast(result, sum, e2, d, s1);
                } else {
                    uint64_t rc; int rd; int32_t re;
                    mc_round_u64(sum, d, p, half_even, e2, &rc, &rd, &re);
                    mc_store_fast(result, rc, re, rd, s1);
                }
            } else if (a == c2) {
                mc_store_fast(result, 0ULL, e2, 1, 0);
            } else {
                uint64_t diff = (a > c2) ? (a - c2) : (c2 - a);
                int rs = (a > c2) ? s1 : s2;
                int d = mc_count_digits_u64(diff);
                if (d <= p) {
                    mc_store_fast(result, diff, e2, d, rs);
                } else {
                    uint64_t rc; int rd; int32_t re;
                    mc_round_u64(diff, d, p, half_even, e2, &rc, &rd, &re);
                    mc_store_fast(result, rc, re, rd, rs);
                }
            }
            return 1;
        }

        mc_u128 a = mc_u128_mul64(c1, MC_POW10_U64[delta]);
        mc_u128 b = mc_u128_from_u64(c2);
        if (s1 == s2) {
            mc_u128 sum = mc_u128_add(a, b);
            int d = mc_count_digits_u128(sum);
            if (d <= p) {
                mc_store_fast(result, mc_u128_lo(sum), e2, d, s1);
            } else {
                uint64_t rc; int rd; int32_t re;
                mc_round_u128(sum, d, p, half_even, e2, &rc, &rd, &re);
                mc_store_fast(result, rc, re, rd, s1);
            }
        } else if (mc_u128_eq(a, b)) {
            mc_store_fast(result, 0ULL, e2, 1, 0);
        } else {
            int a_gt_b = mc_u128_gt(a, b);
            mc_u128 diff = a_gt_b ? mc_u128_sub(a, b) : mc_u128_sub(b, a);
            int rs = a_gt_b ? s1 : s2;
            int d = mc_count_digits_u128(diff);
            if (d <= p) {
                mc_store_fast(result, mc_u128_lo(diff), e2, d, rs);
            } else {
                uint64_t rc; int rd; int32_t re;
                mc_round_u128(diff, d, p, half_even, e2, &rc, &rd, &re);
                mc_store_fast(result, rc, re, rd, rs);
            }
        }
        return 1;
    }
    return 0;
}

/* Tier-2 multi-limb 62-bit Base-10^18 DADD / DSUB for arbitrary precision up to 240 digits. */
static int mc_try_add_sub_views(decplugin *plugin, const decContext *context,
                                value *result, const mc_view *v1, const mc_view *v2,
                                int negate_op2) {
    if ((v1->bits | v2->bits) & DECSPECIAL) return 0;
    int p = (int)context->digits;
    if (p < 1 || p > MC_STACK_MAX_DIGITS) return 0;
    if (v1->digits > MC_STACK_MAX_DIGITS || v2->digits > MC_STACK_MAX_DIGITS) return 0;

    int32_t e1 = v1->exponent;
    int32_t e2 = v2->exponent;
    if (e1 < -MC_LIMB_SAFE_EXP || e1 > MC_LIMB_SAFE_EXP ||
        e2 < -MC_LIMB_SAFE_EXP || e2 > MC_LIMB_SAFE_EXP) {
        return 0;
    }

    int s1 = (v1->bits & DECNEG) != 0u;
    int s2 = ((v2->bits & DECNEG) != 0u) ^ negate_op2;
    int z1 = (v1->nlimbs == 1u && v1->limbs[0] == 0ULL);
    int z2 = (v2->nlimbs == 1u && v2->limbs[0] == 0ULL);
    int half_even = (context->round == DEC_ROUND_HALF_EVEN);

    if (z1 || z2) {
        if (z1 && z2) {
            uint64_t z = 0ULL;
            clear_signal_fast(plugin);
            mc_store_limbs(plugin, result, &z, 1u, 1, (e1 < e2 ? e1 : e2), (s1 && s2) ? 1 : 0);
            return 1;
        }
        const mc_view *nz = !z1 ? v1 : v2;
        int s = !z1 ? s1 : s2;
        int32_t ce = nz->exponent;
        int32_t ze = !z1 ? e2 : e1;
        int d = (int)nz->digits;
        uint32_t nl = nz->nlimbs;
        uint64_t work[MC_STACK_LIMBS];
        memcpy(work, nz->limbs, (size_t)nl * sizeof(uint64_t));
        if (d > p) {
            mc_limbs_round_inplace(work, &nl, d, p, half_even, &ce);
            d = p;
        }
        if (ze < ce && d < p) {
            int64_t pad64 = (int64_t)ce - (int64_t)ze;
            int pad = (pad64 > (int64_t)(p - d)) ? (p - d) : (int)pad64;
            nl = mc_limbs_scale_pow10(work, work, nl, pad);
            d += pad;
            ce -= pad;
        }
        if (ce < -MC_LIMB_SAFE_EXP || ce > MC_LIMB_SAFE_EXP) return 0;
        clear_signal_fast(plugin);
        mc_store_limbs(plugin, result, work, nl, d, ce, s);
        return 1;
    }

    const uint64_t *a = v1->limbs;
    uint32_t na = v1->nlimbs;
    int da = (int)v1->digits;
    int sa = s1;
    int32_t ea = e1;

    const uint64_t *b = v2->limbs;
    uint32_t nb = v2->nlimbs;
    int sb = s2;
    int32_t eb = e2;

    if (ea < eb) {
        const uint64_t *tl = a; a = b; b = tl;
        uint32_t tn = na; na = nb; nb = tn;
        da = (int)v2->digits;
        int ts = sa; sa = sb; sb = ts;
        int32_t te = ea; ea = eb; eb = te;
    }

    int64_t delta64 = (int64_t)ea - (int64_t)eb;
    if ((int64_t)da + delta64 > (int64_t)(MC_STACK_MAX_DIGITS + 12)) {
        return 0;
    }

    uint64_t a_scaled[MC_STACK_LIMBS];
    if (delta64 > 0) {
        na = mc_limbs_scale_pow10(a_scaled, a, na, (int)delta64);
        a = a_scaled;
    }

    uint64_t out[MC_STACK_LIMBS];
    uint32_t nout;
    int rs;

    if (sa == sb) {
        rs = sa;
        uint32_t nmax = (na > nb) ? na : nb;
        uint64_t carry = 0ULL;
        for (uint32_t i = 0u; i < nmax; ++i) {
            uint64_t av = (i < na) ? a[i] : 0ULL;
            uint64_t bv = (i < nb) ? b[i] : 0ULL;
            uint64_t sum = av + bv + carry;
            if (sum >= MC_LIMB_RADIX) {
                sum -= MC_LIMB_RADIX;
                carry = 1ULL;
            } else {
                carry = 0ULL;
            }
            out[i] = sum;
        }
        nout = nmax;
        if (carry) {
            out[nout++] = carry;
        }
    } else {
        int cmp = 0;
        if (na != nb) {
            cmp = (na > nb) ? 1 : -1;
        } else {
            for (uint32_t idx = na; idx > 0u; --idx) {
                if (a[idx - 1u] != b[idx - 1u]) {
                    cmp = (a[idx - 1u] > b[idx - 1u]) ? 1 : -1;
                    break;
                }
            }
        }
        if (cmp == 0) {
            uint64_t z = 0ULL;
            clear_signal_fast(plugin);
            mc_store_limbs(plugin, result, &z, 1u, 1, eb, 0);
            return 1;
        }
        const uint64_t *hi = (cmp > 0) ? a : b;
        uint32_t nhi = (cmp > 0) ? na : nb;
        const uint64_t *lo = (cmp > 0) ? b : a;
        uint32_t nlo = (cmp > 0) ? nb : na;
        rs = (cmp > 0) ? sa : sb;

        uint64_t borrow = 0ULL;
        for (uint32_t i = 0u; i < nhi; ++i) {
            uint64_t hv = hi[i];
            uint64_t lv = (i < nlo) ? lo[i] : 0ULL;
            uint64_t sub = lv + borrow;
            if (hv < sub) {
                out[i] = (hv + MC_LIMB_RADIX) - sub;
                borrow = 1ULL;
            } else {
                out[i] = hv - sub;
                borrow = 0ULL;
            }
        }
        nout = nhi;
        while (nout > 1u && out[nout - 1u] == 0ULL) {
            nout--;
        }
    }

    int dout = mc_limbs_count_digits(out, nout);
    int32_t eout = eb;
    if (dout > p) {
        mc_limbs_round_inplace(out, &nout, dout, p, half_even, &eout);
        dout = p;
        if (eout > MC_LIMB_SAFE_EXP) return 0;
    }
    clear_signal_fast(plugin);
    mc_store_limbs(plugin, result, out, nout, dout, eout, rs);
    return 1;
}

static void decimalAdd_slow(decplugin *plugin, decContext *context,
                            value *result, const value *op1, const value *op2) {
    decNumber b1, b2, br;
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberAdd(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    check_signal_fast(plugin, context);
}

static void decimalSub_slow(decplugin *plugin, decContext *context,
                            value *result, const value *op1, const value *op2) {
    decNumber b1, b2, br;
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberSubtract(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    check_signal_fast(plugin, context);
}

static inline void decimalAdd_impl(decplugin *plugin, decContext *context,
                                   value *result, const value *op1, const value *op2) {
    if (mc_try_fast_add_sub(plugin, context, result, op1, op2, 0)) return;
    mc_view v1, v2;
    mc_unpack_value(op1, &v1);
    mc_unpack_value(op2, &v2);
    if (mc_try_add_sub_views(plugin, context, result, &v1, &v2, 0)) return;
    decimalAdd_slow(plugin, context, result, op1, op2);
}

static inline void decimalSub_impl(decplugin *plugin, decContext *context,
                                   value *result, const value *op1, const value *op2) {
    if (mc_try_fast_add_sub(plugin, context, result, op1, op2, 1)) return;
    mc_view v1, v2;
    mc_unpack_value(op1, &v1);
    mc_unpack_value(op2, &v2);
    if (mc_try_add_sub_views(plugin, context, result, &v1, &v2, 1)) return;
    decimalSub_slow(plugin, context, result, op1, op2);
}

static void decimalAdd(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decimalAdd_impl(plugin, (decContext *)plugin->base.private_context, result, op1, op2);
}

void rxvm_mc_add(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decimalAdd_impl(plugin, mc_ensure_synced(plugin), result, op1, op2);
}

void rxvm_mc_add_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_parse_value(plugin, context, lit, &lit_val) &&
            mc_try_fast_add_sub(plugin, context, result, op1, &lit_val, 0)) {
            return;
        }
    }
    mc_view v1, vlit;
    uint64_t lit_limbs[MC_STACK_LIMBS];
    mc_unpack_value(op1, &v1);
    if (mc_try_parse_to_view(context, lit, &vlit, lit_limbs) &&
        mc_try_add_sub_views(plugin, context, result, &v1, &vlit, 0)) {
        return;
    }
    decNumber lit_buf, b1, br;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberAdd(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (lhs != &b1) free(lhs);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

static void decimalSub(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decimalSub_impl(plugin, (decContext *)plugin->base.private_context, result, op1, op2);
}

void rxvm_mc_sub(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decimalSub_impl(plugin, mc_ensure_synced(plugin), result, op1, op2);
}

void rxvm_mc_sub_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_parse_value(plugin, context, lit, &lit_val) &&
            mc_try_fast_add_sub(plugin, context, result, op1, &lit_val, 1)) {
            return;
        }
    }
    mc_view v1, vlit;
    uint64_t lit_limbs[MC_STACK_LIMBS];
    mc_unpack_value(op1, &v1);
    if (mc_try_parse_to_view(context, lit, &vlit, lit_limbs) &&
        mc_try_add_sub_views(plugin, context, result, &v1, &vlit, 1)) {
        return;
    }
    decNumber lit_buf, b1, br;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberSubtract(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (lhs != &b1) free(lhs);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

void rxvm_mc_rsub_lit(decplugin *plugin, value *result, const char *lit, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_parse_value(plugin, context, lit, &lit_val) &&
            mc_try_fast_add_sub(plugin, context, result, &lit_val, op2, 1)) {
            return;
        }
    }
    mc_view vlit, v2;
    uint64_t lit_limbs[MC_STACK_LIMBS];
    mc_unpack_value(op2, &v2);
    if (mc_try_parse_to_view(context, lit, &vlit, lit_limbs) &&
        mc_try_add_sub_views(plugin, context, result, &vlit, &v2, 1)) {
        return;
    }
    decNumber lit_buf, b2, br;
    decNumber *lhs = mc_parse_literal(context, lit, &lit_buf);
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberSubtract(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &lit_buf) free(lhs);
    check_signal_fast(plugin, context);
}

/* Tier-1 fast 62-bit / 128-bit inline DMULT for p = context->digits <= 18. */
static inline int mc_try_fast_mul(decplugin *plugin, const decContext *context,
                                  value *result, const value *op1, const value *op2) {
    int p = (int)context->digits;
    if (p > MC_FAST_MAX_DIGITS) return 0;
    if (!rxvm_value_is_fast_decimal(op1) || !rxvm_value_is_fast_decimal(op2)) return 0;

    int32_t e1 = (int32_t)rxvm_dec_fast_exp(op1);
    int32_t e2 = (int32_t)rxvm_dec_fast_exp(op2);
    int32_t e = e1 + e2;
    if (e < -MC_FAST_SAFE_EXP || e > MC_FAST_SAFE_EXP) return 0;

    uint64_t c1 = rxvm_dec_fast_coeff(op1);
    uint64_t c2 = rxvm_dec_fast_coeff(op2);
    int s = (rxvm_dec_fast_is_neg(op1) != rxvm_dec_fast_is_neg(op2));
    int half_even = (context->round == DEC_ROUND_HALF_EVEN);

    if (c1 == 0ULL || c2 == 0ULL) {
        clear_signal_fast(plugin);
        mc_store_fast(result, 0ULL, e, 1, s);
        return 1;
    }

    int d1 = (int)rxvm_dec_fast_digits(op1);
    int d2 = (int)rxvm_dec_fast_digits(op2);
    if (d1 + d2 <= 19) {
        clear_signal_fast(plugin);
        uint64_t prod = c1 * c2;
        int d = d1 + d2 - (prod < MC_POW10_U64[d1 + d2 - 1] ? 1 : 0);
        if (d <= p) {
            mc_store_fast(result, prod, e, d, s);
        } else {
            uint64_t rc; int rd; int32_t re;
            mc_round_u64(prod, d, p, half_even, e, &rc, &rd, &re);
            mc_store_fast(result, rc, re, rd, s);
        }
        return 1;
    }

    clear_signal_fast(plugin);
    mc_u128 prod = mc_u128_mul64(c1, c2);
    int d = d1 + d2 - (mc_u128_lt(prod, MC_POW10_U128[d1 + d2 - 1]) ? 1 : 0);
    uint64_t rc; int rd; int32_t re;
    mc_round_u128(prod, d, p, half_even, e, &rc, &rd, &re);
    mc_store_fast(result, rc, re, rd, s);
    return 1;
}

/*
 * Tier-2 multi-limb 62-bit Base-10^18 DMULT using schoolbook 64x64->128 products
 * and branchless Barrett 10^18 reduction (4 products for 34-digit decimal128 vs
 * 25 products in DECDPUN=8; 9 products for 50-digit vs 49 in DECDPUN=8).
 */
static int mc_try_mul_views(decplugin *plugin, const decContext *context,
                            value *result, const mc_view *v1, const mc_view *v2) {
    if ((v1->bits | v2->bits) & DECSPECIAL) return 0;
    int p = (int)context->digits;
    if (p < 1 || p > MC_STACK_MAX_DIGITS) return 0;
    if (v1->nlimbs + v2->nlimbs > MC_STACK_LIMBS) return 0;

    int64_t e64 = (int64_t)v1->exponent + (int64_t)v2->exponent;
    if (e64 < -MC_LIMB_SAFE_EXP || e64 > MC_LIMB_SAFE_EXP) return 0;
    int32_t e = (int32_t)e64;
    int s = ((v1->bits ^ v2->bits) & DECNEG) != 0u;

    if ((v1->nlimbs == 1u && v1->limbs[0] == 0ULL) ||
        (v2->nlimbs == 1u && v2->limbs[0] == 0ULL)) {
        uint64_t z = 0ULL;
        clear_signal_fast(plugin);
        mc_store_limbs(plugin, result, &z, 1u, 1, e, s);
        return 1;
    }

    uint32_t na = v1->nlimbs;
    uint32_t nb = v2->nlimbs;
    uint64_t prod[MC_STACK_LIMBS];
    uint32_t nr;

    /* Fast path for 1x1 -> 1..2 limbs under wide precision (e.g. p = 20, 34, 50). */
    if (na == 1u && nb == 1u) {
        int d1 = (int)v1->digits;
        int d2 = (int)v2->digits;
        if (d1 + d2 <= 19) {
            uint64_t p64 = v1->limbs[0] * v2->limbs[0];
            if (p64 < MC_LIMB_RADIX) {
                prod[0] = p64;
                nr = 1u;
            } else {
                uint64_t hi = p64 / MC_LIMB_RADIX;
                prod[0] = p64 - hi * MC_LIMB_RADIX;
                prod[1] = hi;
                nr = 2u;
            }
        } else {
            mc_u128 p128 = mc_u128_mul64(v1->limbs[0], v2->limbs[0]);
            uint64_t r18;
            uint64_t q18 = mc_split_u128_1e18(p128, &r18);
            prod[0] = r18;
            if (q18 != 0ULL) {
                prod[1] = q18;
                nr = 2u;
            } else {
                nr = 1u;
            }
        }
    } else {
        nr = na + nb;
        memset(prod, 0, (size_t)nr * sizeof(uint64_t));
        for (uint32_t i = 0u; i < na; ++i) {
            uint64_t ai = v1->limbs[i];
            uint64_t carry = 0ULL;
            for (uint32_t j = 0u; j < nb; ++j) {
                mc_u128 cur = mc_u128_add_u64(
                    mc_u128_add_u64(mc_u128_mul64(ai, v2->limbs[j]), prod[i + j]),
                    carry);
                uint64_t rem;
                carry = mc_split_u128_1e18(cur, &rem);
                prod[i + j] = rem;
            }
            prod[i + nb] = carry;
        }
        while (nr > 1u && prod[nr - 1u] == 0ULL) {
            nr--;
        }
    }

    int d = mc_limbs_count_digits(prod, nr);
    if (d > p) {
        mc_limbs_round_inplace(prod, &nr, d, p,
                               context->round == DEC_ROUND_HALF_EVEN, &e);
        d = p;
        if (e > MC_LIMB_SAFE_EXP) return 0;
    }
    clear_signal_fast(plugin);
    mc_store_limbs(plugin, result, prod, nr, d, e, s);
    return 1;
}

static void decimalMul_slow(decplugin *plugin, decContext *context,
                            value *result, const value *op1, const value *op2) {
    decNumber b1, b2, br;
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberMultiply(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    check_signal_fast(plugin, context);
}

static inline void decimalMul_impl(decplugin *plugin, decContext *context,
                                   value *result, const value *op1, const value *op2) {
    if (mc_try_fast_mul(plugin, context, result, op1, op2)) return;
    mc_view v1, v2;
    mc_unpack_value(op1, &v1);
    mc_unpack_value(op2, &v2);
    if (mc_try_mul_views(plugin, context, result, &v1, &v2)) return;
    decimalMul_slow(plugin, context, result, op1, op2);
}

static void decimalMul(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decimalMul_impl(plugin, (decContext *)plugin->base.private_context, result, op1, op2);
}

void rxvm_mc_mul(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decimalMul_impl(plugin, mc_ensure_synced(plugin), result, op1, op2);
}

void rxvm_mc_mul_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_parse_value(plugin, context, lit, &lit_val)) {
            if (mc_try_fast_mul(plugin, context, result, op1, &lit_val)) {
                return;
            }
            if (lit_val.kind > RXVM_VAL_CSTR) plugin->release_value_storage(&lit_val);
        }
    }
    mc_view v1, vlit;
    uint64_t lit_limbs[MC_STACK_LIMBS];
    mc_unpack_value(op1, &v1);
    if (mc_try_parse_to_view(context, lit, &vlit, lit_limbs) &&
        mc_try_mul_views(plugin, context, result, &v1, &vlit)) {
        return;
    }
    decNumber lit_buf, b1, br;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberMultiply(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (lhs != &b1) free(lhs);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

/* Tier-1 fast 62-bit / 128-bit inline DDIV for p = context->digits <= 18. */
static inline int mc_try_fast_div(decplugin *plugin, const decContext *context,
                                  value *result, const value *op1, const value *op2) {
    int p = (int)context->digits;
    if (p > MC_FAST_MAX_DIGITS) return 0;
    if (!rxvm_value_is_fast_decimal(op1) || !rxvm_value_is_fast_decimal(op2)) return 0;

    uint64_t c2 = rxvm_dec_fast_coeff(op2);
    if (c2 == 0ULL) return 0;

    int32_t e1 = (int32_t)rxvm_dec_fast_exp(op1);
    int32_t e2 = (int32_t)rxvm_dec_fast_exp(op2);
    int32_t ideal_exp = e1 - e2;
    if (ideal_exp < -MC_FAST_SAFE_EXP || ideal_exp > MC_FAST_SAFE_EXP) return 0;

    uint64_t c1 = rxvm_dec_fast_coeff(op1);
    int s = (rxvm_dec_fast_is_neg(op1) != rxvm_dec_fast_is_neg(op2));
    if (c1 == 0ULL) {
        clear_signal_fast(plugin);
        mc_store_fast(result, 0ULL, ideal_exp, 1, s);
        return 1;
    }

    int d1 = (int)rxvm_dec_fast_digits(op1);
    int d2 = (int)rxvm_dec_fast_digits(op2);
    int shift = p - d1 + d2;
    if (shift < 0) return 0;

    int half_even = (context->round == DEC_ROUND_HALF_EVEN);
    uint64_t q;
    int exact = 0;
    int32_t exp = ideal_exp - shift;

    if (p + d2 <= 19 && shift <= 19) {
        uint64_t n0 = c1 * MC_POW10_U64[shift];
        uint64_t q0 = n0 / c2;
        uint64_t r0 = n0 - q0 * c2;

        if (q0 >= MC_POW10_U64[p]) {
            q = q0 / 10ULL;
            uint64_t last = q0 - q * 10ULL;
            exp++;
            if (r0 == 0ULL && last == 0ULL) {
                exact = 1;
            } else {
                int rup = half_even
                    ? (last > 5ULL || (last == 5ULL && (r0 != 0ULL || (q & 1ULL) != 0ULL)))
                    : (last >= 5ULL);
                if (rup) {
                    q++;
                    if (q == MC_POW10_U64[p]) {
                        q = MC_POW10_U64[p - 1];
                        exp++;
                    }
                }
            }
        } else {
            q = q0;
            if (r0 == 0ULL) {
                exact = 1;
            } else {
                uint64_t r2 = r0 << 1;
                int rup = half_even
                    ? (r2 > c2 || (r2 == c2 && (q & 1ULL) != 0ULL))
                    : (r2 >= c2);
                if (rup) {
                    q++;
                    if (q == MC_POW10_U64[p]) {
                        q = MC_POW10_U64[p - 1];
                        exp++;
                    }
                }
            }
        }
    } else if (shift <= 36) {
        mc_u128 n0 = mc_u128_mul_u64(MC_POW10_U128[shift], c1);
        uint64_t r0;
        uint64_t q0 = mc_udiv128_by_64(n0, c2, &r0);

        if (q0 >= MC_POW10_U64[p]) {
            q = q0 / 10ULL;
            uint64_t last = q0 - q * 10ULL;
            exp++;
            if (r0 == 0ULL && last == 0ULL) {
                exact = 1;
            } else {
                int rup = half_even
                    ? (last > 5ULL || (last == 5ULL && (r0 != 0ULL || (q & 1ULL) != 0ULL)))
                    : (last >= 5ULL);
                if (rup) {
                    q++;
                    if (q == MC_POW10_U64[p]) {
                        q = MC_POW10_U64[p - 1];
                        exp++;
                    }
                }
            }
        } else {
            q = q0;
            if (r0 == 0ULL) {
                exact = 1;
            } else {
                uint64_t r2 = r0 << 1;
                int rup = half_even
                    ? (r2 > c2 || (r2 == c2 && (q & 1ULL) != 0ULL))
                    : (r2 >= c2);
                if (rup) {
                    q++;
                    if (q == MC_POW10_U64[p]) {
                        q = MC_POW10_U64[p - 1];
                        exp++;
                    }
                }
            }
        }
    } else {
        return 0;
    }

    int digits = p;
    if (exact && exp < ideal_exp) {
        while (exp < ideal_exp) {
            uint64_t nq = q / 10ULL;
            if (nq * 10ULL != q) break;
            q = nq;
            exp++;
            digits--;
        }
    }
    clear_signal_fast(plugin);
    mc_store_fast(result, q, exp, digits, s);
    return 1;
}

/*
 * Multi-limb Base-10^18 unsigned integer division: `q_out[0..*nq_out-1] = floor(u / v)`,
 * returning `1` iff `u % v != 0` (sticky bit).
 *   - `nb == 1`: single-sweep 128-by-64 `mc_udiv128_by_64`.
 *   - `nb >= 2`: Knuth Algorithm D in Base 10^18.
 */
static int mc_limbs_div_knuth(uint64_t *q_out, uint32_t *nq_out,
                              const uint64_t *u_in, uint32_t nn,
                              const uint64_t *v_in, uint32_t nb) {
    if (nb == 1u) {
        uint64_t b0 = v_in[0];
        uint64_t rem = 0ULL;
        if (b0 < (1ULL << 32)) {
            for (uint32_t idx = nn; idx > 0u; --idx) {
                uint32_t i = idx - 1u;
                mc_u128 num = mc_u128_add_u64(mc_u128_mul64(rem, MC_LIMB_RADIX), u_in[i]);
                uint64_t top60 = mc_u128_lo(mc_u128_shr(num, 32));
                uint64_t q_hi = top60 / b0;
                uint64_t r_hi = top60 - q_hi * b0;
                uint64_t low64 = (r_hi << 32) | (uint32_t)mc_u128_lo(num);
                uint64_t q_lo = low64 / b0;
                rem = low64 - q_lo * b0;
                q_out[i] = (q_hi << 32) | q_lo;
            }
        } else {
            for (uint32_t idx = nn; idx > 0u; --idx) {
                uint32_t i = idx - 1u;
                q_out[i] = mc_udiv128_by_64(
                    mc_u128_add_u64(mc_u128_mul64(rem, MC_LIMB_RADIX), u_in[i]),
                    b0, &rem);
            }
        }
        uint32_t nq = nn;
        while (nq > 1u && q_out[nq - 1u] == 0ULL) nq--;
        *nq_out = nq;
        return rem != 0ULL;
    }

    if (nn < nb) {
        q_out[0] = 0ULL;
        *nq_out = 1u;
        for (uint32_t i = 0u; i < nn; ++i) {
            if (u_in[i] != 0ULL) return 1;
        }
        return 0;
    }

    uint64_t norm = MC_LIMB_RADIX / (v_in[nb - 1u] + 1ULL);
    uint64_t v[MC_STACK_LIMBS];
    uint64_t u[MC_STACK_LIMBS + 1];

    uint64_t carry = 0ULL;
    for (uint32_t i = 0u; i < nb; ++i) {
        uint64_t r18;
        carry = mc_split_u128_1e18(mc_u128_add_u64(mc_u128_mul64(v_in[i], norm), carry), &r18);
        v[i] = r18;
    }
    carry = 0ULL;
    for (uint32_t i = 0u; i < nn; ++i) {
        uint64_t r18;
        carry = mc_split_u128_1e18(mc_u128_add_u64(mc_u128_mul64(u_in[i], norm), carry), &r18);
        u[i] = r18;
    }
    u[nn] = carry;

    uint32_t m = nn - nb;
    for (uint32_t step = m + 1u; step > 0u; --step) {
        uint32_t j = step - 1u;
        uint64_t qhat;
        uint64_t rhat;
        int check_v2 = 1;
        if (u[j + nb] == v[nb - 1u]) {
            qhat = MC_LIMB_RADIX - 1ULL;
            uint64_t sum = u[j + nb - 1u] + v[nb - 1u];
            if (sum >= MC_LIMB_RADIX) {
                check_v2 = 0;
                rhat = 0ULL;
            } else {
                rhat = sum;
            }
        } else {
            qhat = mc_udiv128_by_64(
                mc_u128_add_u64(mc_u128_mul64(u[j + nb], MC_LIMB_RADIX), u[j + nb - 1u]),
                v[nb - 1u], &rhat);
        }
        if (check_v2) {
            while (mc_u128_gt(mc_u128_mul64(qhat, v[nb - 2u]),
                              mc_u128_add_u64(mc_u128_mul64(rhat, MC_LIMB_RADIX), u[j + nb - 2u]))) {
                qhat--;
                rhat += v[nb - 1u];
                if (rhat >= MC_LIMB_RADIX) break;
            }
        }

        uint64_t borrow = 0ULL;
        for (uint32_t i = 0u; i < nb; ++i) {
            uint64_t p_lo;
            uint64_t p_hi = mc_split_u128_1e18(
                mc_u128_add_u64(mc_u128_mul64(qhat, v[i]), borrow), &p_lo);
            borrow = p_hi;
            if (u[j + i] < p_lo) {
                u[j + i] = (u[j + i] + MC_LIMB_RADIX) - p_lo;
                borrow++;
            } else {
                u[j + i] -= p_lo;
            }
        }
        if (u[j + nb] < borrow) {
            qhat--;
            uint64_t c2 = 0ULL;
            for (uint32_t i = 0u; i < nb; ++i) {
                uint64_t s = u[j + i] + v[i] + c2;
                if (s >= MC_LIMB_RADIX) {
                    s -= MC_LIMB_RADIX;
                    c2 = 1ULL;
                } else {
                    c2 = 0ULL;
                }
                u[j + i] = s;
            }
            u[j + nb] = (u[j + nb] + MC_LIMB_RADIX - borrow + c2) % MC_LIMB_RADIX;
        } else {
            u[j + nb] -= borrow;
        }
        q_out[j] = qhat;
    }

    uint32_t nq = m + 1u;
    while (nq > 1u && q_out[nq - 1u] == 0ULL) nq--;
    *nq_out = nq;
    for (uint32_t i = 0u; i < nb; ++i) {
        if (u[i] != 0ULL) return 1;
    }
    return 0;
}

/* Strip up to `max_strip > 0` trailing decimal zeros from non-zero `limbs[0..*nl_io-1]`. */
static int mc_limbs_strip_trailing_zeros(uint64_t *limbs, uint32_t *nl_io,
                                         int digits, int max_strip) {
    int stripped = 0;
    while (stripped < max_strip && digits > 1 && limbs[0] == 0ULL) {
        int step = max_strip - stripped;
        if (step >= MC_LIMB_DIGITS && digits > MC_LIMB_DIGITS) {
            uint32_t nl = *nl_io - 1u;
            memmove(limbs, limbs + 1, (size_t)nl * sizeof(uint64_t));
            *nl_io = nl;
            digits -= MC_LIMB_DIGITS;
            stripped += MC_LIMB_DIGITS;
        } else {
            break;
        }
    }
    int rem_cap = max_strip - stripped;
    if (rem_cap <= 0 || digits <= 1 || (limbs[0] & 1ULL) != 0ULL) {
        return stripped;
    }
    if (rem_cap > digits - 1) rem_cap = digits - 1;
    if (rem_cap > MC_LIMB_DIGITS) rem_cap = MC_LIMB_DIGITS;

    int tz = 0;
    uint64_t l0 = limbs[0];
    if (rem_cap - tz >= 8) {
        uint64_t q = l0 / 100000000ULL;
        if (q * 100000000ULL == l0) { l0 = q; tz += 8; }
    }
    if (rem_cap - tz >= 8) {
        uint64_t q = l0 / 100000000ULL;
        if (q * 100000000ULL == l0) { l0 = q; tz += 8; }
    }
    if (rem_cap - tz >= 4) {
        uint64_t q = l0 / 10000ULL;
        if (q * 10000ULL == l0) { l0 = q; tz += 4; }
    }
    if (rem_cap - tz >= 2) {
        uint64_t q = l0 / 100ULL;
        if (q * 100ULL == l0) { l0 = q; tz += 2; }
    }
    if (rem_cap - tz >= 1) {
        uint64_t q = l0 / 10ULL;
        if (q * 10ULL == l0) { l0 = q; tz += 1; }
    }
    if (tz > 0) {
        uint32_t nl = *nl_io;
        int out_digits = digits - tz;
        uint32_t out_limbs = (uint32_t)((out_digits + MC_LIMB_DIGITS - 1) / MC_LIMB_DIGITS);
        uint64_t div = MC_POW10_U64[tz];
        uint64_t mul = MC_POW10_U64[MC_LIMB_DIGITS - tz];
        for (uint32_t i = 0u; i < out_limbs; ++i) {
            uint64_t lo_part = (i == 0u) ? l0 : (limbs[i] / div);
            uint64_t hi_part = 0ULL;
            if (i + 1u < nl) {
                uint64_t next = limbs[i + 1u];
                uint64_t nq = next / div;
                hi_part = (next - nq * div) * mul;
            }
            limbs[i] = lo_part + hi_part;
        }
        *nl_io = out_limbs;
        stripped += tz;
    }
    return stripped;
}

/* Tier-2 multi-limb 62-bit Base-10^18 DDIV for arbitrary precision up to 108 digits. */
static int mc_try_div_views(decplugin *plugin, const decContext *context,
                            value *result, const mc_view *v1, const mc_view *v2) {
    if ((v1->bits | v2->bits) & DECSPECIAL) return 0;
    if (v2->nlimbs == 1u && v2->limbs[0] == 0ULL) return 0; /* Delegate div-by-zero signal */

    int p = (int)context->digits;
    if (p < 1 || p > 120) return 0;

    int64_t ideal64 = (int64_t)v1->exponent - (int64_t)v2->exponent;
    if (ideal64 < -MC_LIMB_SAFE_EXP || ideal64 > MC_LIMB_SAFE_EXP) return 0;
    int32_t ideal_exp = (int32_t)ideal64;
    int s = ((v1->bits ^ v2->bits) & DECNEG) != 0u;

    if (v1->nlimbs == 1u && v1->limbs[0] == 0ULL) {
        uint64_t z = 0ULL;
        clear_signal_fast(plugin);
        mc_store_limbs(plugin, result, &z, 1u, 1, ideal_exp, s);
        return 1;
    }

    int d1 = (int)v1->digits;
    int d2 = (int)v2->digits;

    /* Exact finite quotient fast path for 1-limb operands under wide precision (p > 18):
     * finishes in a single 64-bit hardware udiv when the decimal quotient terminates
     * within 19 scaled digits (e.g. dividing by powers of 2 and 5 such as 2, 4, 8, 5, 25, 3.125). */
    if (v1->nlimbs == 1u && v2->nlimbs == 1u && d1 <= 19) {
        int fast_shift = 19 - d1;
        if (fast_shift <= p - d1 + d2) {
            uint64_t n64 = v1->limbs[0] * MC_POW10_U64[fast_shift];
            uint64_t b0 = v2->limbs[0];
            uint64_t q64 = n64 / b0;
            if (q64 * b0 == n64) {
                int dq = mc_count_digits_u64(q64);
                if (dq <= p) {
                    int32_t exp = ideal_exp - fast_shift;
                    while (exp < ideal_exp) {
                        uint64_t nq = q64 / 10ULL;
                        if (nq * 10ULL != q64) break;
                        q64 = nq;
                        exp++;
                        dq--;
                    }
                    clear_signal_fast(plugin);
                    mc_store_limbs(plugin, result, &q64, 1u, dq, exp, s);
                    return 1;
                }
            }
        }
    }

    int shift_g = (p + 1) - d1 + d2;
    if (shift_g < 0) return 0;
    if (d1 + shift_g > MC_STACK_MAX_DIGITS + 18 || v2->nlimbs >= MC_STACK_LIMBS) return 0;

    uint64_t u_scaled[MC_STACK_LIMBS];
    uint32_t nn = mc_limbs_scale_pow10(u_scaled, v1->limbs, v1->nlimbs, shift_g);

    uint64_t q_limbs[MC_STACK_LIMBS];
    uint32_t nq = 0u;
    int r_sticky = mc_limbs_div_knuth(q_limbs, &nq, u_scaled, nn, v2->limbs, v2->nlimbs);
    int dq0 = mc_limbs_count_digits(q_limbs, nq);
    int drop = dq0 - p; /* Guaranteed 1 or 2 */

    /* Determine exactness before rounding `q_limbs` from `dq0` down to `p` digits. */
    int exact;
    if (drop == 1) {
        exact = (!r_sticky && (q_limbs[0] % 10ULL) == 0ULL);
    } else {
        exact = (!r_sticky && (q_limbs[0] % 100ULL) == 0ULL);
    }

    int32_t exp = ideal_exp - shift_g;
    if (r_sticky) {
        /* Force sticky bit on least-significant dropped digit if non-zero division remainder.
         * When drop == 1, we cannot perturb guard directly unless we round manually;
         * do exact 1-or-2 digit shift + guard/sticky round here! */
        uint32_t out_limbs = (uint32_t)((p + MC_LIMB_DIGITS - 1) / MC_LIMB_DIGITS);
        uint64_t div = (drop == 1) ? 10ULL : 100ULL;
        uint64_t mul = (drop == 1) ? MC_POW10_U64[17] : MC_POW10_U64[16];
        uint64_t l0 = q_limbs[0];
        uint64_t q0_lo = l0 / div;
        uint64_t rem = l0 - q0_lo * div;
        uint32_t guard = (drop == 1) ? (uint32_t)rem : (uint32_t)(rem / 10ULL);
        int sticky = 1; /* r_sticky == 1 */

        for (uint32_t i = 0u; i < out_limbs; ++i) {
            uint64_t lo_part = (i == 0u) ? q0_lo : (q_limbs[i] / div);
            uint64_t hi_part = 0ULL;
            if (i + 1u < nq) {
                uint64_t next = q_limbs[i + 1u];
                uint64_t next_q = next / div;
                hi_part = (next - next_q * div) * mul;
            }
            q_limbs[i] = lo_part + hi_part;
        }
        nq = out_limbs;
        exp += drop;
        int half_even = (context->round == DEC_ROUND_HALF_EVEN);
        int rup = half_even
            ? (guard > 5u || (guard == 5u && (sticky || (q_limbs[0] & 1ULL) != 0ULL)))
            : (guard >= 5u);
        if (rup) {
            mc_limbs_inc_rounded(q_limbs, nq, p, &exp);
        }
    } else {
        mc_limbs_round_inplace(q_limbs, &nq, dq0, p,
                               context->round == DEC_ROUND_HALF_EVEN, &exp);
    }

    int digits = p;
    if (exact && exp < ideal_exp) {
        int stripped = mc_limbs_strip_trailing_zeros(q_limbs, &nq, digits, ideal_exp - exp);
        digits -= stripped;
        exp += stripped;
    }
    if (exp < -MC_LIMB_SAFE_EXP || exp > MC_LIMB_SAFE_EXP) return 0;

    clear_signal_fast(plugin);
    mc_store_limbs(plugin, result, q_limbs, nq, digits, exp, s);
    return 1;
}

static void decimalDiv_slow(decplugin *plugin, decContext *context,
                            value *result, const value *op1, const value *op2) {
    decNumber b1, b2, br;
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberDivide(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    check_signal_fast(plugin, context);
}

static inline void decimalDiv_impl(decplugin *plugin, decContext *context,
                                   value *result, const value *op1, const value *op2) {
    if (mc_try_fast_div(plugin, context, result, op1, op2)) return;
    mc_view v1, v2;
    mc_unpack_value(op1, &v1);
    mc_unpack_value(op2, &v2);
    if (mc_try_div_views(plugin, context, result, &v1, &v2)) return;
    decimalDiv_slow(plugin, context, result, op1, op2);
}

static void decimalDiv(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decimalDiv_impl(plugin, (decContext *)plugin->base.private_context, result, op1, op2);
}

void rxvm_mc_div(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decimalDiv_impl(plugin, mc_ensure_synced(plugin), result, op1, op2);
}

void rxvm_mc_div_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_parse_value(plugin, context, lit, &lit_val) &&
            mc_try_fast_div(plugin, context, result, op1, &lit_val)) {
            return;
        }
    }
    mc_view v1, vlit;
    uint64_t lit_limbs[MC_STACK_LIMBS];
    mc_unpack_value(op1, &v1);
    if (mc_try_parse_to_view(context, lit, &vlit, lit_limbs) &&
        mc_try_div_views(plugin, context, result, &v1, &vlit)) {
        return;
    }
    decNumber lit_buf, b1, br;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberDivide(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (lhs != &b1) free(lhs);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

void rxvm_mc_rdiv_lit(decplugin *plugin, value *result, const char *lit, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_parse_value(plugin, context, lit, &lit_val) &&
            mc_try_fast_div(plugin, context, result, &lit_val, op2)) {
            return;
        }
    }
    mc_view vlit, v2;
    uint64_t lit_limbs[MC_STACK_LIMBS];
    mc_unpack_value(op2, &v2);
    if (mc_try_parse_to_view(context, lit, &vlit, lit_limbs) &&
        mc_try_div_views(plugin, context, result, &vlit, &v2)) {
        return;
    }
    decNumber lit_buf, b2, br;
    decNumber *lhs = mc_parse_literal(context, lit, &lit_buf);
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberDivide(res, lhs, rhs, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &lit_buf) free(lhs);
    check_signal_fast(plugin, context);
}

static int classic_power_whole(const decNumber *number) {
    int remaining;
    int unit = 0;
    uInt val;
    if (decNumberIsSpecial(number)) return 0;
    if (decNumberIsZero(number) || number->exponent >= 0) return 1;
    remaining = -number->exponent;
    if (remaining >= number->digits) return 0;
    while (remaining > 0) {
        int count = remaining < DECDPUN ? remaining : DECDPUN;
        val = number->lsu[unit++];
        while (count--) {
            if (val % 10) return 0;
            val /= 10;
            remaining--;
        }
    }
    return 1;
}

static int classic_power_odd(const decNumber *number) {
    int shift;
    uInt val;
    if (number->exponent > 0 || decNumberIsZero(number)) return 0;
    shift = -number->exponent;
    val = number->lsu[shift / DECDPUN];
    shift %= DECDPUN;
    while (shift--) val /= 10;
    return (int)(val % 2);
}

static void classic_large_power(decplugin *plugin, decContext *context, value *result,
                                const decNumber *base, const decNumber *power) {
    decContext work = *context;
    decNumber two, one, comparison;
    decNumber exp_sb, acc_sb, quot_sb, res_sb, out_sb;
    unsigned char *bits = NULL;
    size_t count = 0, capacity;
    int length = power->digits + power->exponent;
    int invert = decNumberIsNegative(power);
    uInt status = 0;

    decNumberFromInt32(&one, 1);
    if ((int64_t)length > (int64_t)context->digits + 10 &&
        (int64_t)length > (int64_t)base->digits + 10) {
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsNegative(base)) {
            decNumberFromInt32(&one, -1);
            decNumberCompare(&comparison, base, &one, context);
            invert = !invert;
        }
        status = (decNumberIsNegative(&comparison) != invert) ? DEC_Underflow : DEC_Overflow;
        context->status |= status;
        mc_store_fast(result, 0ULL, 0, 1, 0);
        check_signal_fast(plugin, context);
        return;
    }
    work.digits = context->digits + length + 1;
    work.status = 0;
    capacity = (size_t)length * 4 + 1;
    bits = (unsigned char *)malloc(capacity);
    if (!bits) RX_PANIC_OOM("Classic power bits", capacity, "whole exponent");

    size_t exp_cap = (size_t)(power->digits > work.digits ? power->digits : work.digits);
    size_t work_cap = (size_t)work.digits;
    size_t out_cap = (size_t)(context->digits > 0 ? context->digits : 1);
    decNumber *exponent = mc_alloc_decNumber(exp_cap, &exp_sb);
    decNumber *accumulator = mc_alloc_decNumber(work_cap, &acc_sb);
    decNumber *quotient = mc_alloc_decNumber(work_cap, &quot_sb);
    decNumber *residue = mc_alloc_decNumber(work_cap, &res_sb);
    decNumber *out_dn = mc_alloc_decNumber(out_cap, &out_sb);

    decNumberCopy(exponent, power);
    exponent->bits &= ~DECNEG;
    decNumberFromInt32(&two, 2);
    while (!decNumberIsZero(exponent)) {
        decNumberRemainder(residue, exponent, &two, &work);
        bits[count++] = !decNumberIsZero(residue);
        decNumberDivideInteger(quotient, exponent, &two, &work);
        decNumberCopy(exponent, quotient);
    }
    decNumberFromInt32(accumulator, 1);
    while (count) {
        if (bits[--count]) decNumberMultiply(accumulator, accumulator, base, &work);
        if (work.status & DEC_Errors) break;
        if (count) decNumberMultiply(accumulator, accumulator, accumulator, &work);
        if (work.status & DEC_Errors) break;
    }
    if (!(work.status & DEC_Errors) && invert) {
        decNumberFromInt32(&one, 1);
        decNumberDivide(accumulator, &one, accumulator, &work);
    }
    context->status |= work.status & DEC_Errors;
    decNumberPlus(out_dn, accumulator, context);
    mc_store_decNumber(plugin, result, out_dn);

    if (out_dn != &out_sb) free(out_dn);
    if (residue != &res_sb) free(residue);
    if (quotient != &quot_sb) free(quotient);
    if (accumulator != &acc_sb) free(accumulator);
    if (exponent != &exp_sb) free(exponent);
    free(bits);
    check_signal_fast(plugin, context);
}

static void decimalPow_dn(decplugin *plugin, decContext *context, value *result,
                          const decNumber *base, const decNumber *exponent) {
    if (plugin->num_context && plugin->num_context->standard == NUMERIC_STANDARD_CLASSIC) {
        decNumber one, comparison;
        if (!classic_power_whole(exponent)) {
            context->status |= DEC_Invalid_operation;
            mc_store_special(plugin, result, DECNAN);
            check_signal_fast(plugin, context);
            return;
        }
        decNumberFromInt32(&one, 1);
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsZero(exponent) || decNumberIsZero(&comparison)) {
            mc_store_fast(result, 1ULL, 0, 1, 0);
            check_signal_fast(plugin, context);
            return;
        }
        if (decNumberIsZero(base)) {
            mc_store_fast(result, 0ULL, 0, 1, 0);
            if (decNumberIsNegative(exponent))
                context->status |= DEC_Division_by_zero;
            check_signal_fast(plugin, context);
            return;
        }
        decNumberFromInt32(&one, -1);
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsZero(&comparison)) {
            mc_store_fast(result, 1ULL, 0, 1, classic_power_odd(exponent) != 0);
            check_signal_fast(plugin, context);
            return;
        }
        if (exponent->digits + exponent->exponent > 9) {
            classic_large_power(plugin, context, result, base, exponent);
            return;
        }
    }
    decNumber br;
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decContext pow_ctx = *context;
    pow_ctx.status = 0;
    decNumberPower(res, base, exponent, &pow_ctx);
    if ((pow_ctx.status & DEC_Invalid_context) &&
        pow_ctx.digits > 0 && pow_ctx.digits <= DEC_MAX_MATH &&
        (pow_ctx.emax > DEC_MAX_MATH || pow_ctx.emin < -DEC_MAX_MATH)) {
        /*
         * decNumberPower allows full ±999999999 emax/emin for integer exponents
         * in [-1999999997, 999999999], whereas non-integer exponents evaluate
         * exp(ln(base) * exponent) whose decCheckMath() requires
         * |emax|, |emin| <= DEC_MAX_MATH (999999).
         */
        pow_ctx = *context;
        pow_ctx.status = 0;
        if (pow_ctx.emax > DEC_MAX_MATH) pow_ctx.emax = DEC_MAX_MATH;
        if (pow_ctx.emin < -DEC_MAX_MATH) pow_ctx.emin = -DEC_MAX_MATH;
        decNumberPower(res, base, exponent, &pow_ctx);
    }
    context->status |= pow_ctx.status;
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    check_signal_fast(plugin, context);
}

static void decimalPow(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    decNumber b1, b2;
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    decimalPow_dn(plugin, context, result, lhs, rhs);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
}

void rxvm_mc_pow(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber b1, b2;
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    decimalPow_dn(plugin, context, result, lhs, rhs);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
}

void rxvm_mc_pow_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf, b1;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    if (context->status & DEC_Errors) {
        mc_store_special(plugin, result, DECNAN);
        if (rhs != &lit_buf) free(rhs);
        check_signal_fast(plugin, context);
        return;
    }
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    decimalPow_dn(plugin, context, result, lhs, rhs);
    if (lhs != &b1) free(lhs);
    if (rhs != &lit_buf) free(rhs);
}

void rxvm_mc_rpow_lit(decplugin *plugin, value *result, const char *lit, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf, b2;
    decNumber *lhs = mc_parse_literal(context, lit, &lit_buf);
    if (context->status & DEC_Errors) {
        mc_store_special(plugin, result, DECNAN);
        if (lhs != &lit_buf) free(lhs);
        check_signal_fast(plugin, context);
        return;
    }
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    decimalPow_dn(plugin, context, result, lhs, rhs);
    if (rhs != &b2) free(rhs);
    if (lhs != &lit_buf) free(lhs);
}

static inline void decimalNeg_impl(decplugin *plugin, decContext *context,
                                   value *result, const value *op1) {
    int p = (int)context->digits;
    if (p <= MC_FAST_MAX_DIGITS && rxvm_value_is_fast_decimal(op1)) {
        int32_t e = (int32_t)rxvm_dec_fast_exp(op1);
        if (e >= -MC_FAST_SAFE_EXP && e <= MC_FAST_SAFE_EXP) {
            uint64_t c = rxvm_dec_fast_coeff(op1);
            int d = (int)rxvm_dec_fast_digits(op1);
            int neg = rxvm_dec_fast_is_neg(op1);
            clear_signal_fast(plugin);
            if (c == 0ULL) {
                mc_store_fast(result, 0ULL, e, 1, 0);
                return;
            }
            if (d <= p) {
                mc_store_fast(result, c, e, d, !neg);
                return;
            }
            uint64_t rc; int rd; int32_t re;
            mc_round_u64(c, d, p, context->round == DEC_ROUND_HALF_EVEN, e, &rc, &rd, &re);
            mc_store_fast(result, rc, re, rd, !neg);
            return;
        }
    }

    mc_view v;
    mc_unpack_value(op1, &v);
    if (!(v.bits & DECSPECIAL) &&
        v.exponent >= -MC_LIMB_SAFE_EXP && v.exponent <= MC_LIMB_SAFE_EXP &&
        v.digits <= MC_STACK_MAX_DIGITS) {
        clear_signal_fast(plugin);
        if (v.nlimbs == 1u && v.limbs[0] == 0ULL) {
            uint64_t z = 0ULL;
            mc_store_limbs(plugin, result, &z, 1u, 1, v.exponent, 0);
            return;
        }
        int neg = (v.bits & DECNEG) != 0u;
        uint64_t work[MC_STACK_LIMBS];
        uint32_t nl = v.nlimbs;
        int d = (int)v.digits;
        int32_t e = v.exponent;
        memcpy(work, v.limbs, (size_t)nl * sizeof(uint64_t));
        if (d > p) {
            mc_limbs_round_inplace(work, &nl, d, p,
                                   context->round == DEC_ROUND_HALF_EVEN, &e);
            d = p;
        }
        mc_store_limbs(plugin, result, work, nl, d, e, !neg);
        return;
    }

    decNumber b1, br;
    decNumber *src = mc_get_decNumber_alloc(op1, &b1);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberMinus(res, src, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (src != &b1) free(src);
    check_signal_fast(plugin, context);
}

static void decimalNeg(decplugin *plugin, value *result, const value *op1) {
    decimalNeg_impl(plugin, (decContext *)plugin->base.private_context, result, op1);
}

void rxvm_mc_neg(decplugin *plugin, value *result, const value *op1) {
    decimalNeg_impl(plugin, mc_ensure_synced(plugin), result, op1);
}

static inline size_t getComparisonDigits_ctx(const decplugin *plugin, const decContext *context) {
    size_t digits = (size_t)context->digits;
    const numeric_context *num_context = plugin->num_context;

    if (num_context && num_context->fuzz > 0) {
        int requested_digits = num_context->digits - num_context->fuzz;
        if (requested_digits < 1) requested_digits = 1;
        if ((size_t)requested_digits < digits) digits = (size_t)requested_digits;
    }
    return digits;
}

static inline int dec_compare_result_to_int(const decNumber *result) {
    if (result->bits & DECSPECIAL) return 0;
    if (result->lsu[0] == 0) return 0;
    return (result->bits & DECNEG) ? -1 : 1;
}

/* O(1) 64-bit comparison of two Tier-1 inline fast decimals (valid when FUZZ == 0). */
static inline int mc_fast_compare_values(const value *op1, const value *op2) {
    uint64_t c1 = rxvm_dec_fast_coeff(op1);
    uint64_t c2 = rxvm_dec_fast_coeff(op2);
    if (c1 == 0ULL && c2 == 0ULL) return 0;
    int s1 = rxvm_dec_fast_is_neg(op1);
    int s2 = rxvm_dec_fast_is_neg(op2);
    if (c1 == 0ULL) return s2 ? 1 : -1;
    if (c2 == 0ULL) return s1 ? -1 : 1;
    if (s1 != s2) return s1 ? -1 : 1;

    int32_t e1 = (int32_t)rxvm_dec_fast_exp(op1);
    int32_t e2 = (int32_t)rxvm_dec_fast_exp(op2);
    int d1 = (int)rxvm_dec_fast_digits(op1);
    int d2 = (int)rxvm_dec_fast_digits(op2);

    int32_t ae1 = e1 + d1;
    int32_t ae2 = e2 + d2;
    int mag_cmp;
    if (ae1 != ae2) {
        mag_cmp = (ae1 > ae2) ? 1 : -1;
    } else if (e1 == e2) {
        mag_cmp = (c1 > c2) ? 1 : (c1 < c2 ? -1 : 0);
    } else if (e1 > e2) {
        uint64_t sc1 = c1 * MC_POW10_U64[e1 - e2];
        mag_cmp = (sc1 > c2) ? 1 : (sc1 < c2 ? -1 : 0);
    } else {
        uint64_t sc2 = c2 * MC_POW10_U64[e2 - e1];
        mag_cmp = (c1 > sc2) ? 1 : (c1 < sc2 ? -1 : 0);
    }
    return s1 ? -mag_cmp : mag_cmp;
}

/* O(nlimbs) Base-10^18 comparison of two finite `mc_view` values (FUZZ == 0). */
static int mc_try_compare_views(const mc_view *v1, const mc_view *v2, int *cmp_out) {
    if ((v1->bits | v2->bits) & DECSPECIAL) return 0;
    int z1 = (v1->nlimbs == 1u && v1->limbs[0] == 0ULL);
    int z2 = (v2->nlimbs == 1u && v2->limbs[0] == 0ULL);
    if (z1 && z2) { *cmp_out = 0; return 1; }
    int s1 = (v1->bits & DECNEG) != 0u;
    int s2 = (v2->bits & DECNEG) != 0u;
    if (z1) { *cmp_out = s2 ? 1 : -1; return 1; }
    if (z2) { *cmp_out = s1 ? -1 : 1; return 1; }
    if (s1 != s2) { *cmp_out = s1 ? -1 : 1; return 1; }

    int64_t ae1 = (int64_t)v1->exponent + (int64_t)v1->digits;
    int64_t ae2 = (int64_t)v2->exponent + (int64_t)v2->digits;
    if (ae1 != ae2) {
        int mag_cmp = (ae1 > ae2) ? 1 : -1;
        *cmp_out = s1 ? -mag_cmp : mag_cmp;
        return 1;
    }
    if (v1->exponent == v2->exponent) {
        int mag_cmp = 0;
        for (uint32_t idx = v1->nlimbs; idx > 0u; --idx) {
            uint64_t a = v1->limbs[idx - 1u];
            uint64_t b = v2->limbs[idx - 1u];
            if (a != b) {
                mag_cmp = (a > b) ? 1 : -1;
                break;
            }
        }
        *cmp_out = s1 ? -mag_cmp : mag_cmp;
        return 1;
    }

    int max_d = (v1->digits > v2->digits) ? (int)v1->digits : (int)v2->digits;
    if (max_d > MC_STACK_MAX_DIGITS) return 0;

    uint64_t scaled[MC_STACK_LIMBS];
    const uint64_t *a = v1->limbs;
    const uint64_t *b = v2->limbs;
    uint32_t n;
    if (v1->exponent > v2->exponent) {
        n = mc_limbs_scale_pow10(scaled, v1->limbs, v1->nlimbs, (int)(v1->exponent - v2->exponent));
        a = scaled;
    } else {
        n = mc_limbs_scale_pow10(scaled, v2->limbs, v2->nlimbs, (int)(v2->exponent - v1->exponent));
        b = scaled;
    }
    int mag_cmp = 0;
    for (uint32_t idx = n; idx > 0u; --idx) {
        if (a[idx - 1u] != b[idx - 1u]) {
            mag_cmp = (a[idx - 1u] > b[idx - 1u]) ? 1 : -1;
            break;
        }
    }
    *cmp_out = s1 ? -mag_cmp : mag_cmp;
    return 1;
}

static int decimalCompareNumbers(decplugin *plugin, decContext *context,
                                 const decNumber *op1, const decNumber *op2) {
    int32_t arithmetic_digits = context->digits;
    size_t comparison_digits = getComparisonDigits_ctx(plugin, context);
    decNumber result;
    int cmp;

    if (comparison_digits == (size_t)arithmetic_digits) {
        decNumberCompareSignal(&result, op1, op2, context);
        cmp = dec_compare_result_to_int(&result);
        check_signal_fast(plugin, context);
        return cmp;
    }

    decNumber left_buffer;
    decNumber right_buffer;
    decNumber *left = mc_alloc_decNumber(comparison_digits, &left_buffer);
    decNumber *right = mc_alloc_decNumber(comparison_digits, &right_buffer);
    context->digits = (int32_t)comparison_digits;
    decNumberPlus(left, op1, context);
    decNumberPlus(right, op2, context);
    decNumberCompareSignal(&result, left, right, context);
    cmp = dec_compare_result_to_int(&result);
    context->digits = arithmetic_digits;

    if (left != &left_buffer) free(left);
    if (right != &right_buffer) free(right);
    check_signal_fast(plugin, context);
    return cmp;
}

static inline int decimalCompare_impl(decplugin *plugin, decContext *context,
                                      const value *op1, const value *op2) {
    const numeric_context *nc = plugin->num_context;
    if (!nc || nc->fuzz <= 0) {
        if (rxvm_value_is_fast_decimal(op1) && rxvm_value_is_fast_decimal(op2)) {
            clear_signal_fast(plugin);
            return mc_fast_compare_values(op1, op2);
        }
        mc_view v1, v2;
        int cmp;
        mc_unpack_value(op1, &v1);
        mc_unpack_value(op2, &v2);
        if (mc_try_compare_views(&v1, &v2, &cmp)) {
            clear_signal_fast(plugin);
            return cmp;
        }
    }
    decNumber b1, b2;
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    decNumber *rhs = mc_get_decNumber_alloc(op2, &b2);
    int cmp = decimalCompareNumbers(plugin, context, lhs, rhs);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    return cmp;
}

static int decimalCompare(decplugin *plugin, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    return decimalCompare_impl(plugin, context, op1, op2);
}

int rxvm_mc_compare(decplugin *plugin, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    return decimalCompare_impl(plugin, context, op1, op2);
}

static int decimalCompareString_impl(decplugin *plugin, decContext *context,
                                     const value *op1, const char *op2) {
    const numeric_context *nc = plugin->num_context;
    if (!nc || nc->fuzz <= 0) {
        if (context->digits <= MC_FAST_MAX_DIGITS &&
            rxvm_value_is_fast_decimal(op1)) {
            value lit_val = {0};
            if (mc_try_parse_value(plugin, context, op2, &lit_val)) {
                if (rxvm_value_is_fast_decimal(&lit_val)) {
                    clear_signal_fast(plugin);
                    return mc_fast_compare_values(op1, &lit_val);
                }
                if (lit_val.kind > RXVM_VAL_CSTR) plugin->release_value_storage(&lit_val);
            }
        }
        mc_view v1, vlit;
        uint64_t lit_limbs[MC_STACK_LIMBS];
        int cmp;
        mc_unpack_value(op1, &v1);
        if (mc_try_parse_to_view(context, op2, &vlit, lit_limbs) &&
            mc_try_compare_views(&v1, &vlit, &cmp)) {
            clear_signal_fast(plugin);
            return cmp;
        }
    }
    decNumber buffer, b1;
    decNumber *op2dn = mc_parse_literal(context, op2, &buffer);
    decNumber *lhs = mc_get_decNumber_alloc(op1, &b1);
    int cmp = decimalCompareNumbers(plugin, context, lhs, op2dn);
    if (lhs != &b1) free(lhs);
    if (op2dn != &buffer) free(op2dn);
    return cmp;
}

static int decimalCompareString(decplugin *plugin, const value *op1, const char *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    return decimalCompareString_impl(plugin, context, op1, op2);
}

int rxvm_mc_compare_string(decplugin *plugin, const value *op1, const char *op2) {
    decContext *context = mc_ensure_synced(plugin);
    return decimalCompareString_impl(plugin, context, op1, op2);
}

static void decimalExtract(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal) {
    (void)plugin;
    if (rxvm_value_is_fast_decimal(decimal)) {
        uint64_t c = rxvm_dec_fast_coeff(decimal);
        if (c == 0ULL) {
            memcpy(coefficient, "0", 2);
            *exponent = 0;
            return;
        }
        int d = (int)rxvm_dec_fast_digits(decimal);
        *exponent = (rxinteger)((int32_t)rxvm_dec_fast_exp(decimal) + d - 1);
        while (d > 1) {
            uint64_t q = c / 10ULL;
            if (q * 10ULL != c) break;
            c = q;
            d--;
        }
        char *out = coefficient;
        if (rxvm_dec_fast_is_neg(decimal)) *out++ = '-';
        if (d == 1) {
            *out++ = (char)('0' + (unsigned)c);
            *out = '\0';
            return;
        }
        char dig[20];
        mc_format_u64_digits(dig, c, d);
        *out++ = dig[0];
        *out++ = '.';
        memcpy(out, dig + 1, (size_t)(d - 1));
        out[d - 1] = '\0';
        return;
    }

    mc_view v;
    mc_unpack_value(decimal, &v);
    if (v.bits & (DECNAN | DECSNAN)) {
        memcpy(coefficient, "nan", 4);
        *exponent = 0;
        return;
    }
    if (v.bits & DECINF) {
        if (v.bits & DECNEG) {
            memcpy(coefficient, "-inf", 5);
        } else {
            memcpy(coefficient, "inf", 4);
        }
        *exponent = 0;
        return;
    }
    if (v.nlimbs == 1u && v.limbs[0] == 0ULL) {
        memcpy(coefficient, "0", 2);
        *exponent = 0;
        return;
    }

    int d = (int)v.digits;
    *exponent = (rxinteger)v.exponent + (rxinteger)d - 1;

    char stack_dig[MC_STACK_MAX_DIGITS + 8];
    char *dig = (d <= MC_STACK_MAX_DIGITS) ? stack_dig : (char *)malloc((size_t)d + 4u);
    if (!dig) {
        RX_PANIC_OOM("malloc mc_decimal extract buffer", (size_t)d + 4u, "decimal extract");
    }
    mc_format_limbs_digits(dig, v.limbs, v.nlimbs, d);
    while (d > 1 && dig[d - 1] == '0') {
        d--;
    }

    char *out = coefficient;
    if (v.bits & DECNEG) *out++ = '-';
    *out++ = dig[0];
    if (d > 1) {
        *out++ = '.';
        memcpy(out, dig + 1, (size_t)(d - 1));
        out += d - 1;
    }
    *out = '\0';
    if (dig != stack_dig) free(dig);
}

void rxvm_mc_extract(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal) {
    (void)mc_ensure_synced(plugin);
    decimalExtract(plugin, coefficient, exponent, decimal);
}

static int decimalIsZero(decplugin *plugin, const value *number) {
    clear_signal_fast(plugin);
    if (rxvm_value_is_fast_decimal(number)) {
        return rxvm_dec_fast_coeff(number) == 0ULL;
    }
    mc_view v;
    mc_unpack_value(number, &v);
    return !(v.bits & DECSPECIAL) && v.nlimbs == 1u && v.limbs[0] == 0ULL;
}

int rxvm_mc_is_zero(decplugin *plugin, const value *number) {
    return decimalIsZero(plugin, number);
}

static void decimalTruncate(decplugin *plugin, value *result, const value *op1) {
    decContext *context = (decContext *)(plugin->base.private_context);
    decNumber b1, br;
    decNumber *src = mc_get_decNumber_alloc(op1, &b1);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    if (src->digits > 0 && (size_t)src->digits > req) req = (size_t)src->digits;
    decNumber *res = mc_alloc_decNumber(req, &br);
    enum rounding rounding_value = decContextGetRounding(context);
    decContextSetRounding(context, DEC_ROUND_DOWN);
    decNumberToIntegralValue(res, src, context);
    decContextSetRounding(context, rounding_value);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (src != &b1) free(src);
    check_signal_fast(plugin, context);
}

static void decimalRound(decplugin *plugin, value *result, const value *op1) {
    decContext *context = (decContext *)(plugin->base.private_context);
    decNumber b1, br;
    decNumber *src = mc_get_decNumber_alloc(op1, &b1);
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    if (src->digits > 0 && (size_t)src->digits > req) req = (size_t)src->digits;
    decNumber *res = mc_alloc_decNumber(req, &br);
    decNumberToIntegralValue(res, src, context);
    mc_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (src != &b1) free(src);
    check_signal_fast(plugin, context);
}

static void destroy_decplugin(rxvm_plugin *plugin) {
    free(plugin->private_context);
    free(plugin);
}

static rxvm_plugin *create_mc_decplugin(void (*sync_fn)(decplugin *)) {
    mc_private_context *priv = (mc_private_context *)calloc(1u, sizeof(mc_private_context));
    if (!priv) {
        RX_PANIC_OOM("calloc mc_decimal private_context", sizeof(mc_private_context), "mc_decimal");
    }
    decContext *context = &priv->ctx;
    decContextDefault(context, DEC_INIT_BASE);
    context->traps = 0;
    context->digits = DECNUMDIGITS;
    priv->synced_digits = -1;
    priv->synced_standard = -1;

    decplugin *plugin = (decplugin *)malloc(sizeof(decplugin));
    if (!plugin) {
        free(priv);
        RX_PANIC_OOM("malloc mc_decimal decplugin", sizeof(decplugin), "mc_decimal");
    }
    plugin->base.type = RXVM_PLUGIN_DECIMAL;
    plugin->base.signal_number = RXSIGNAL_NONE;
    plugin->base.signal_string = NULL;
    plugin->base.private_context = context;
    plugin->base.name = "mcdecimal";
    plugin->base.version = "Plugin:0.2 Library:3.68-limb64";
    plugin->base.description = "62-bit Base-10^18 + decNumber Decimal Plugin";
    plugin->base.free = destroy_decplugin;
    plugin->syncNumericContext = sync_fn;
    plugin->getDigits = getDigits;
    plugin->getRequiredStringSize = getRequiredStringSize;
    plugin->decimalFromString = decimalFromString;
    plugin->decimalToString = decimalToString;
    plugin->decimalFromInt = decimalFromInt;
    plugin->decimalToInt = decimalToInt;
    plugin->decimalFromDouble = decimalFromDouble;
    plugin->decimalToDouble = decimalToDouble;
    plugin->decimalAdd = decimalAdd;
    plugin->decimalSub = decimalSub;
    plugin->decimalMul = decimalMul;
    plugin->decimalDiv = decimalDiv;
    plugin->decimalPow = decimalPow;
    plugin->decimalNeg = decimalNeg;
    plugin->decimalCompare = decimalCompare;
    plugin->decimalCompareString = decimalCompareString;
    plugin->decimalExtract = decimalExtract;
    plugin->decimalIsZero = decimalIsZero;
    plugin->decimalTruncate = decimalTruncate;
    plugin->decimalRound = decimalRound;

    return (rxvm_plugin *)plugin;
}

rxvm_plugin *rxvm_mc_new_builtin_decplugin(void) {
    return create_mc_decplugin(builtin_syncNumericContext);
}

rxvm_plugin *rxvm_mc_new_plugin_decplugin(void) {
    return create_mc_decplugin(plugin_syncNumericContext);
}
