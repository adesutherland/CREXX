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
 * IBM System/370 & z/Architecture 16-Byte Packed Decimal (BCD) Engine (`ibm_bcd370`).
 *
 * Three-tier S/370 Packed BCD storage in `struct value` (sizeof(value) == 168 unchanged):
 *   - Tier 1 (Inline S/370 Doubleword Packed BCD, 1..15 digits, |exp| <= 15000):
 *     Stored directly inside `v->dec_fast_coeff` (8 bytes = 15 BCD digits + 0xC/0xD
 *     sign nibble in big-endian S/370 `CVB`/`CVD` doubleword format), `v->dec_fast_exp`,
 *     `v->dec_fast_digits`, and `v->dec_fast_flags` (`RXVM_DEC_FAST_ACTIVE`), with zero
 *     heap/slab sidecar allocation.
 *   - Tier 2 (Full 16-Byte S/370 Max-Width Packed BCD, 16..31 digits, |exp| <= 10^8):
 *     Stored in `v->decimal_value` (`bcd370_packed_box`, 16-byte `uint8_t bcd[16]`
 *     holding 31 big-endian BCD digits + 0xC/0xD sign nibble).
 *   - Tier 3 (Arbitrary-Precision Promotion, > 31 digits, extreme exponents, NaN/Inf):
 *     Promotes seamlessly to `decNumber` so full ANSI X3.274 / cREXX arbitrary
 *     precision (`NUMERIC DIGITS 50`, `100`, `240+`, `DPOW`, `FUZZ > 0`) works
 *     identically without precision caps.
 *
 * S/370 Principles of Operation (GA22-7000) Packed Decimal ALU:
 *   - Implements canonical big-endian Packed BCD `PACK`, `UNPK`, `CVD`, `CVB`,
 *     `CP`, `SRP` (Classic `HALF_UP` & Common `HALF_EVEN`), `AP`, `SP`, `MP`, and `DP`,
 *     with optional z/Architecture / S/370 hardware BCD inline-assembly hooks
 *     (`#if (defined(__s390__) || defined(__s390x__)) && defined(RXVM_BCD370_HW_ASM)`).
 */

#define RXVM_PLUGIN bcd370number

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "rxvmplugin.h"
#include "bcd370_decimal.h"
#include "decNumber.h"
#include "decNumberLocal.h"
#include "decPacked.h"

#define BCD370_FAST_MAX_DIGITS  15   /* 8-byte S/370 doubleword: 15 BCD digits + sign */
#define BCD370_MAX_DIGITS       31   /* 16-byte S/370 Packed BCD: 31 BCD digits + sign */
#define BCD370_FAST_SAFE_EXP    15000
#define BCD370_SAFE_EXP         100000000

#define BCD370_SIGN_PLUS        0x0Cu
#define BCD370_SIGN_MINUS       0x0Du

#define BCD370_KIND_PACKED16    0x37u
#define BCD370_KIND_DECNUMBER   0x38u

typedef struct bcd370_packed_box {
    uint8_t  kind;      /* BCD370_KIND_PACKED16 */
    uint8_t  digits;    /* 1..31 */
    uint16_t reserved;
    int32_t  exponent;  /* Unbiased base-10 exponent */
    uint8_t  bcd[16];   /* Big-endian 16-byte S/370 Packed BCD (31 digits + sign) */
} bcd370_packed_box;

typedef struct bcd370_dn_box {
    uint8_t   kind;     /* BCD370_KIND_DECNUMBER */
    uint8_t   reserved[7];
    decNumber dn;
} bcd370_dn_box;

typedef struct bcd370_view {
    uint8_t  is_bcd;    /* 1 if represented in 16-byte S/370 Packed BCD */
    uint8_t  valid;     /* 0 if uninitialized value -> NaN */
    uint8_t  neg;       /* 1 if negative (including -0) */
    uint8_t  digits;    /* 1..31 when is_bcd == 1 */
    int32_t  exponent;  /* Base-10 exponent when is_bcd == 1 */
    uint8_t  bcd[16];   /* Canonical 16-byte S/370 Packed BCD */
    const decNumber *dn_ptr;
} bcd370_view;

typedef struct bcd370_private_context {
    decContext ctx;
    int32_t synced_digits;
    int synced_standard;
    char signal_buffer[128];
} bcd370_private_context;

/* -------------------------------------------------------------------------
 * S/370 Big-Endian Packed BCD Primitives (`uint8_t bcd[N]`, sign in low nibble)
 * Digit index `k = 0` is LSD (`bcd[N-1] >> 4`), `k = 2*N - 2` is MSD (`bcd[0] >> 4`).
 * ------------------------------------------------------------------------- */

static inline uint8_t bcd_get_digit(const uint8_t *bcd, int nbytes, int k) {
    int nib = (2 * nbytes - 2) - k;
    uint8_t byte = bcd[nib >> 1];
    return (nib & 1) ? (uint8_t)(byte & 0x0Fu) : (uint8_t)(byte >> 4);
}

static inline void bcd_set_digit(uint8_t *bcd, int nbytes, int k, uint8_t d) {
    int nib = (2 * nbytes - 2) - k;
    int idx = nib >> 1;
    if (nib & 1) {
        bcd[idx] = (uint8_t)((bcd[idx] & 0xF0u) | (d & 0x0Fu));
    } else {
        bcd[idx] = (uint8_t)((bcd[idx] & 0x0Fu) | ((d & 0x0Fu) << 4));
    }
}

static inline int bcd_sign_is_neg(uint8_t sign_nib) {
    return sign_nib == 0x0Du || sign_nib == 0x0Bu;
}

static inline void bcd_set_sign(uint8_t *bcd, int nbytes, int neg) {
    bcd[nbytes - 1] = (uint8_t)((bcd[nbytes - 1] & 0xF0u) |
                                (neg ? BCD370_SIGN_MINUS : BCD370_SIGN_PLUS));
}

static inline void bcd_zero(uint8_t *bcd, int nbytes, int neg) {
    memset(bcd, 0, (size_t)nbytes);
    bcd[nbytes - 1] = neg ? BCD370_SIGN_MINUS : BCD370_SIGN_PLUS;
}

static inline int bcd_is_zero(const uint8_t *bcd, int nbytes) {
    for (int i = 0; i < nbytes - 1; ++i) {
        if (bcd[i] != 0u) return 0;
    }
    return (bcd[nbytes - 1] & 0xF0u) == 0u;
}

static inline int bcd_count_digits(const uint8_t *bcd, int nbytes) {
    int max_d = 2 * nbytes - 1;
    for (int k = max_d - 1; k > 0; --k) {
        if (bcd_get_digit(bcd, nbytes, k) != 0u) return k + 1;
    }
    return 1;
}

/* Compare unsigned magnitudes of two N-byte Packed BCD fields (-1, 0, +1). */
static inline int bcd_cmp_mag(const uint8_t *a, const uint8_t *b, int nbytes) {
    for (int i = 0; i < nbytes - 1; ++i) {
        if (a[i] != b[i]) return (a[i] > b[i]) ? 1 : -1;
    }
    uint8_t al = (uint8_t)(a[nbytes - 1] & 0xF0u);
    uint8_t bl = (uint8_t)(b[nbytes - 1] & 0xF0u);
    return (al > bl) ? 1 : (al < bl ? -1 : 0);
}

#if (defined(__s390__) || defined(__s390x__) || defined(__zarch__) || defined(__i370__)) && \
    defined(__GNUC__) && defined(RXVM_BCD370_HW_ASM)
#define BCD370_USE_HW_ASM 1
/* Hardware z/Arch / S/370 16-byte AP (`Add Decimal`), returning CC (3 == overflow). */
static inline int bcd370_hw_ap16(uint8_t dst[16], const uint8_t src[16]) {
    int cc;
    __asm__ volatile (
        "ap 0(16,%1),0(16,%2)\n\t"
        "ipm %0\n\t"
        "srl %0,28"
        : "=d"(cc)
        : "a"(dst), "a"(src)
        : "memory", "cc");
    return cc;
}

/* Hardware z/Arch / S/370 16-byte SP (`Subtract Decimal`), returning CC (3 == overflow). */
static inline int bcd370_hw_sp16(uint8_t dst[16], const uint8_t src[16]) {
    int cc;
    __asm__ volatile (
        "sp 0(16,%1),0(16,%2)\n\t"
        "ipm %0\n\t"
        "srl %0,28"
        : "=d"(cc)
        : "a"(dst), "a"(src)
        : "memory", "cc");
    return cc;
}

/* Hardware z/Arch / S/370 16-byte CP (`Compare Decimal`), returning -1, 0, +1. */
static inline int bcd370_hw_cp16(const uint8_t a[16], const uint8_t b[16]) {
    int cc;
    __asm__ volatile (
        "cp 0(16,%1),0(16,%2)\n\t"
        "ipm %0\n\t"
        "srl %0,28"
        : "=d"(cc)
        : "a"(a), "a"(b)
        : "cc");
    return (cc == 1) ? -1 : (cc == 2 ? 1 : 0);
}
#else
#define BCD370_USE_HW_ASM 0
#endif

/* Add unsigned Packed BCD magnitudes `dst[0..nbytes-1] = a + b`, returning carry (0 or 1). */
static uint8_t bcd_add_mag(uint8_t *dst, const uint8_t *a, const uint8_t *b, int nbytes) {
    uint8_t carry = 0u;
    uint8_t sign = (uint8_t)(a[nbytes - 1] & 0x0Fu);
    if (sign < 0x0Au) sign = BCD370_SIGN_PLUS;

    /* Byte N-1: high nibble is LSD, low nibble is sign. */
    {
        uint8_t d = (uint8_t)((a[nbytes - 1] >> 4) + (b[nbytes - 1] >> 4));
        if (d >= 10u) {
            d = (uint8_t)(d - 10u);
            carry = 1u;
        }
        dst[nbytes - 1] = (uint8_t)((d << 4) | sign);
    }

    for (int i = nbytes - 2; i >= 0; --i) {
        uint8_t lo = (uint8_t)((a[i] & 0x0Fu) + (b[i] & 0x0Fu) + carry);
        carry = 0u;
        if (lo >= 10u) {
            lo = (uint8_t)(lo - 10u);
            carry = 1u;
        }
        uint8_t hi = (uint8_t)((a[i] >> 4) + (b[i] >> 4) + carry);
        carry = 0u;
        if (hi >= 10u) {
            hi = (uint8_t)(hi - 10u);
            carry = 1u;
        }
        dst[i] = (uint8_t)((hi << 4) | lo);
    }
    return carry;
}

/* Subtract unsigned Packed BCD magnitudes `dst[0..nbytes-1] = a - b` (requires a >= b). */
static void bcd_sub_mag(uint8_t *dst, const uint8_t *a, const uint8_t *b, int nbytes) {
    int borrow = 0;
    uint8_t sign = (uint8_t)(a[nbytes - 1] & 0x0Fu);
    if (sign < 0x0Au) sign = BCD370_SIGN_PLUS;

    {
        int d = (int)(a[nbytes - 1] >> 4) - (int)(b[nbytes - 1] >> 4);
        if (d < 0) {
            d += 10;
            borrow = 1;
        }
        dst[nbytes - 1] = (uint8_t)(((uint8_t)d << 4) | sign);
    }

    for (int i = nbytes - 2; i >= 0; --i) {
        int lo = (int)(a[i] & 0x0Fu) - (int)(b[i] & 0x0Fu) - borrow;
        borrow = 0;
        if (lo < 0) {
            lo += 10;
            borrow = 1;
        }
        int hi = (int)(a[i] >> 4) - (int)(b[i] >> 4) - borrow;
        borrow = 0;
        if (hi < 0) {
            hi += 10;
            borrow = 1;
        }
        dst[i] = (uint8_t)(((uint8_t)hi << 4) | (uint8_t)lo);
    }
}

/* S/370 `AP` / `SP` on N-byte Packed BCD fields (`negate_b == 1` for `SP`), returning overflow. */
static int bcd370_ap_sp(uint8_t *dst, const uint8_t *a, const uint8_t *b,
                        int nbytes, int negate_b) {
    int sa = bcd_sign_is_neg((uint8_t)(a[nbytes - 1] & 0x0Fu));
    int sb = bcd_sign_is_neg((uint8_t)(b[nbytes - 1] & 0x0Fu)) ^ (negate_b ? 1 : 0);

#if BCD370_USE_HW_ASM
    if (nbytes == 16) {
        uint8_t tmp[16];
        memcpy(tmp, a, 16);
        int cc = negate_b ? bcd370_hw_sp16(tmp, b) : bcd370_hw_ap16(tmp, b);
        if (cc != 3) {
            memcpy(dst, tmp, 16);
            return 0;
        }
        return 1;
    }
#endif

    if (sa == sb) {
        uint8_t carry = bcd_add_mag(dst, a, b, nbytes);
        bcd_set_sign(dst, nbytes, sa && !bcd_is_zero(dst, nbytes));
        return carry != 0u;
    }
    int cmp = bcd_cmp_mag(a, b, nbytes);
    if (cmp == 0) {
        bcd_zero(dst, nbytes, 0);
        return 0;
    }
    if (cmp > 0) {
        bcd_sub_mag(dst, a, b, nbytes);
        bcd_set_sign(dst, nbytes, sa);
    } else {
        bcd_sub_mag(dst, b, a, nbytes);
        bcd_set_sign(dst, nbytes, sb);
    }
    return 0;
}

/* S/370 `CP` (`Compare Decimal`) on N-byte Packed BCD fields (-1, 0, +1). */
static int bcd370_cp_raw(const uint8_t *a, const uint8_t *b, int nbytes) {
#if BCD370_USE_HW_ASM
    if (nbytes == 16) {
        return bcd370_hw_cp16(a, b);
    }
#endif
    int za = bcd_is_zero(a, nbytes);
    int zb = bcd_is_zero(b, nbytes);
    if (za && zb) return 0;
    int sa = bcd_sign_is_neg((uint8_t)(a[nbytes - 1] & 0x0Fu));
    int sb = bcd_sign_is_neg((uint8_t)(b[nbytes - 1] & 0x0Fu));
    if (za) return sb ? 1 : -1;
    if (zb) return sa ? -1 : 1;
    if (sa != sb) return sa ? -1 : 1;
    int mag = bcd_cmp_mag(a, b, nbytes);
    return sa ? -mag : mag;
}

/* Shift Packed BCD left by `shift >= 0` decimal digits into `dst[0..dst_bytes-1]`. */
static int bcd370_shift_left(uint8_t *dst, int dst_bytes,
                             const uint8_t *src, int src_bytes, int shift) {
    int neg = bcd_sign_is_neg((uint8_t)(src[src_bytes - 1] & 0x0Fu));
    bcd_zero(dst, dst_bytes, neg);
    int src_max = 2 * src_bytes - 1;
    int dst_max = 2 * dst_bytes - 1;
    for (int k = 0; k < src_max; ++k) {
        uint8_t d = bcd_get_digit(src, src_bytes, k);
        if (d != 0u) {
            if (k + shift >= dst_max) return -1; /* Overflow */
            bcd_set_digit(dst, dst_bytes, k + shift, d);
        }
    }
    return 0;
}

/*
 * S/370 `SRP` (`Shift and Round Decimal`) right-shift & round:
 * Rounds `src[0..src_bytes-1]` (`total_digits > p`) down to `p <= 31` digits in
 * `dst16[16]`, updating `*exp_io`. `extra_sticky` adds external remainder sticky.
 */
static void bcd370_srp_round_to_16(uint8_t dst16[16], const uint8_t *src, int src_bytes,
                                   int total_digits, int p, int half_even,
                                   int extra_sticky, int32_t *exp_io) {
    int drop = total_digits - p;
    int neg = bcd_sign_is_neg((uint8_t)(src[src_bytes - 1] & 0x0Fu));
    uint8_t guard = bcd_get_digit(src, src_bytes, drop - 1);
    int sticky = extra_sticky ? 1 : 0;
    for (int k = 0; k < drop - 1 && !sticky; ++k) {
        if (bcd_get_digit(src, src_bytes, k) != 0u) sticky = 1;
    }

    bcd_zero(dst16, 16, neg);
    for (int k = 0; k < p; ++k) {
        bcd_set_digit(dst16, 16, k, bcd_get_digit(src, src_bytes, k + drop));
    }

    uint8_t lsd = bcd_get_digit(dst16, 16, 0);
    int rup = half_even
        ? (guard > 5u || (guard == 5u && (sticky || (lsd & 1u) != 0u)))
        : (guard >= 5u);

    *exp_io += drop;
    if (rup) {
        /* Increment `dst16` by 1 ULPs in Packed BCD. */
        uint8_t one[16];
        bcd_zero(one, 16, neg);
        bcd_set_digit(one, 16, 0, 1u);
        uint8_t inc[16];
        uint8_t carry = bcd_add_mag(inc, dst16, one, 16);
        bcd_set_sign(inc, 16, neg);
        /* Check if `p`-digit value rolled over 999...9 -> 10^p. */
        int rolled = (carry != 0u) || (p < 31 && bcd_get_digit(inc, 16, p) != 0u);
        if (rolled) {
            bcd_zero(dst16, 16, neg);
            bcd_set_digit(dst16, 16, p - 1, 1u);
            (*exp_io)++;
        } else {
            memcpy(dst16, inc, 16);
        }
    }
    if (bcd_is_zero(dst16, 16)) {
        bcd_set_sign(dst16, 16, neg);
    }
}

/* S/370 `MP` (`Multiply Decimal`): `prod32[32] = a16 * b16` (up to 62 BCD digits). */
static void bcd370_mp_raw(uint8_t prod32[32], const uint8_t a16[16], int da,
                          const uint8_t b16[16], int db) {
    int neg = bcd_sign_is_neg((uint8_t)(a16[15] & 0x0Fu)) ^
              bcd_sign_is_neg((uint8_t)(b16[15] & 0x0Fu));
    uint8_t acc[63];
    memset(acc, 0, sizeof(acc));

    for (int i = 0; i < da; ++i) {
        uint8_t ai = bcd_get_digit(a16, 16, i);
        if (ai == 0u) continue;
        uint8_t carry = 0u;
        for (int j = 0; j < db; ++j) {
            uint8_t bj = bcd_get_digit(b16, 16, j);
            uint32_t s = (uint32_t)acc[i + j] + (uint32_t)ai * (uint32_t)bj + (uint32_t)carry;
            uint32_t q = s / 10u;
            acc[i + j] = (uint8_t)(s - q * 10u);
            carry = (uint8_t)q;
        }
        int pos = i + db;
        while (carry > 0u && pos < 63) {
            uint32_t s = (uint32_t)acc[pos] + (uint32_t)carry;
            if (s >= 10u) {
                acc[pos] = (uint8_t)(s - 10u);
                carry = 1u;
            } else {
                acc[pos] = (uint8_t)s;
                carry = 0u;
            }
            pos++;
        }
    }

    bcd_zero(prod32, 32, neg);
    for (int k = 0; k < da + db && k < 63; ++k) {
        if (acc[k] != 0u) {
            bcd_set_digit(prod32, 32, k, acc[k]);
        }
    }
}

/*
 * S/370 `DP` (`Divide Decimal`): exact BCD restoring decimal long division.
 * Computes `q_digits` (`p + 1` or `p + 2`) decimal digits of `floor((a * 10^shift) / b)`
 * into `q_buf[32]`, returning `*rem_sticky = 1` iff remainder != 0.
 */
static void bcd370_dp_scaled(uint8_t q_buf[32], int *out_q_digits, int *rem_sticky,
                             const uint8_t a16[16], int da,
                             const uint8_t b16[16], int db,
                             int shift, int neg) {
    /* Unpack MSD-first BCD digits of dividend `A * 10^shift` (length `na = da + shift <= 96`). */
    int na = da + shift;
    uint8_t rem[100];
    memset(rem, 0, sizeof(rem));
    for (int i = 0; i < da; ++i) {
        rem[1 + i] = bcd_get_digit(a16, 16, da - 1 - i);
    }
    /* `rem[1 .. na]` holds dividend MSD..LSD; `rem[0]` is extra leading carry digit. */

    uint8_t div_d[32];
    for (int j = 0; j < db; ++j) {
        div_d[j] = bcd_get_digit(b16, 16, db - 1 - j);
    }

    int nsteps = na - db + 1;
    uint8_t q_msd[68];
    memset(q_msd, 0, sizeof(q_msd));

    for (int step = 0; step < nsteps; ++step) {
        /* Window is `rem[step .. step + db]` (`db + 1` BCD digits, value < 10 * B). */
        uint32_t top2 = (uint32_t)rem[step] * 10u + (uint32_t)rem[step + 1];
        uint32_t b0 = (uint32_t)div_d[0];
        int qd = (int)(top2 / b0);
        if (qd > 9) qd = 9;

        /* Refine `qd` down by at most 1..2 if `qd * B > window`. */
        while (qd > 0) {
            uint8_t prod[33];
            uint8_t carry = 0u;
            for (int j = db - 1; j >= 0; --j) {
                uint32_t p = (uint32_t)qd * (uint32_t)div_d[j] + (uint32_t)carry;
                uint32_t pq = p / 10u;
                prod[j + 1] = (uint8_t)(p - pq * 10u);
                carry = (uint8_t)pq;
            }
            prod[0] = carry;

            int gt = 0;
            for (int j = 0; j <= db; ++j) {
                if (prod[j] != rem[step + j]) {
                    gt = (prod[j] > rem[step + j]);
                    break;
                }
            }
            if (!gt) {
                /* Subtract `prod[0..db]` from `rem[step..step+db]`. */
                int borrow = 0;
                for (int j = db; j >= 0; --j) {
                    int diff = (int)rem[step + j] - (int)prod[j] - borrow;
                    if (diff < 0) {
                        diff += 10;
                        borrow = 1;
                    } else {
                        borrow = 0;
                    }
                    rem[step + j] = (uint8_t)diff;
                }
                break;
            }
            qd--;
        }
        q_msd[step] = (uint8_t)qd;
    }

    int sticky = 0;
    for (int i = 0; i <= na; ++i) {
        if (rem[i] != 0u) {
            sticky = 1;
            break;
        }
    }
    *rem_sticky = sticky;

    int first_nz = 0;
    while (first_nz < nsteps - 1 && q_msd[first_nz] == 0u) first_nz++;
    int qlen = nsteps - first_nz;
    bcd_zero(q_buf, 32, neg);
    for (int k = 0; k < qlen; ++k) {
        bcd_set_digit(q_buf, 32, k, q_msd[nsteps - 1 - k]);
    }
    *out_q_digits = qlen;
}

/* S/370 `CVD` (`Convert to Decimal`): 64-bit `rxinteger` -> 16-byte Packed BCD + digit count. */
static int bcd370_cvd64(uint8_t bcd16[16], rxinteger val) {
    int neg = val < 0;
    uint64_t mag = neg ? (0ULL - (uint64_t)val) : (uint64_t)val;
    bcd_zero(bcd16, 16, neg);
    if (mag == 0ULL) {
        bcd_set_sign(bcd16, 16, 0);
        return 1;
    }
    int k = 0;
    while (mag > 0ULL) {
        uint64_t q = mag / 10ULL;
        uint8_t d = (uint8_t)(mag - q * 10ULL);
        bcd_set_digit(bcd16, 16, k++, d);
        mag = q;
    }
    return k;
}

/* S/370 `CVB` (`Convert to Binary`): 16-byte Packed BCD + exponent -> `rxinteger` (0 on exact ok). */
static int bcd370_cvb64(const uint8_t bcd16[16], int digits, int32_t exp, rxinteger *out) {
    if (bcd_is_zero(bcd16, 16)) {
        *out = 0;
        return 0;
    }
    int neg = bcd_sign_is_neg((uint8_t)(bcd16[15] & 0x0Fu));
    if (exp < 0) {
        int drop = -exp;
        if (drop >= digits) return -1;
        for (int k = 0; k < drop; ++k) {
            if (bcd_get_digit(bcd16, 16, k) != 0u) return -1;
        }
        uint64_t acc = 0ULL;
        uint64_t limit = neg ? ((uint64_t)INT64_MAX + 1ULL) : (uint64_t)INT64_MAX;
        for (int k = digits - 1; k >= drop; --k) {
            uint8_t d = bcd_get_digit(bcd16, 16, k);
            if (acc > (limit - d) / 10ULL) return -1;
            acc = acc * 10ULL + d;
        }
        *out = neg ? ((acc == (uint64_t)INT64_MAX + 1ULL) ? INT64_MIN : -(rxinteger)acc)
                   : (rxinteger)acc;
        return 0;
    }
    if (digits + exp > 19) return -1;
    uint64_t acc = 0ULL;
    uint64_t limit = neg ? ((uint64_t)INT64_MAX + 1ULL) : (uint64_t)INT64_MAX;
    for (int k = digits - 1; k >= 0; --k) {
        uint8_t d = bcd_get_digit(bcd16, 16, k);
        if (acc > (limit - d) / 10ULL) return -1;
        acc = acc * 10ULL + d;
    }
    for (int e = 0; e < exp; ++e) {
        if (acc > limit / 10ULL) return -1;
        acc *= 10ULL;
    }
    *out = neg ? ((acc == (uint64_t)INT64_MAX + 1ULL) ? INT64_MIN : -(rxinteger)acc)
               : (rxinteger)acc;
    return 0;
}

/* -------------------------------------------------------------------------
 * Context & Storage Helpers
 * ------------------------------------------------------------------------- */

static inline decContext *bcd370_ensure_synced(decplugin *plugin) {
    bcd370_private_context *priv = (bcd370_private_context *)plugin->base.private_context;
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

static void bcd370_syncNumericContext(decplugin *plugin) {
    (void)bcd370_ensure_synced(plugin);
}

static inline void bcd370_clear_signal(decplugin *plugin) {
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
}

static void bcd370_check_signal(decplugin *plugin, decContext *dec_context) {
    uint32_t status = dec_context->status;
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    if (status) {
        if (status & DEC_Errors) {
            bcd370_private_context *priv = (bcd370_private_context *)plugin->base.private_context;
            uint32_t errors = status & DEC_Errors;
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
                     "bcd370: %s", decContextStatusToString(dec_context));
            plugin->base.signal_string = priv->signal_buffer;
        }
        dec_context->status = 0;
    }
}

static inline size_t bcd370_decNumber_bytes(size_t digits) {
    if (digits <= DECNUMDIGITS) return sizeof(decNumber);
    size_t units = (digits + DECDPUN - 1u) / DECDPUN;
    return sizeof(decNumber) + (units - DECNUMUNITS) * sizeof(decNumberUnit);
}

static inline decNumber *bcd370_alloc_dn(size_t digits, decNumber *stack_buf) {
    if (digits <= DECNUMDIGITS) return stack_buf;
    size_t bytes = bcd370_decNumber_bytes(digits);
    decNumber *dn = (decNumber *)malloc(bytes);
    if (!dn) RX_PANIC_OOM("malloc bcd370 temporary decNumber", bytes, "decimal value");
    return dn;
}

static inline void bcd370_store_bcd16(decplugin *plugin, value *v,
                                      const uint8_t bcd16[16], int digits, int32_t exp) {
    int neg = bcd_sign_is_neg((uint8_t)(bcd16[15] & 0x0Fu));
    if (digits >= 1 && digits <= BCD370_FAST_MAX_DIGITS &&
        exp >= RXVM_DEC_FAST_EXP_MIN && exp <= RXVM_DEC_FAST_EXP_MAX) {
        uint64_t dw = 0ULL;
        memcpy(&dw, bcd16 + 8, 8u);
        v->dec_fast_coeff = dw;
        v->dec_fast_exp = (int16_t)exp;
        v->dec_fast_digits = (uint8_t)digits;
        v->dec_fast_flags = (uint8_t)(RXVM_DEC_FAST_ACTIVE | (neg ? RXVM_DEC_FAST_NEG : 0u));
        if (v->decimal_value) {
            rxvm_decimal_metadata *hdr = rxvm_value_decimal_header_from_data(v->decimal_value);
            if (hdr) hdr->length = 0u;
        }
        return;
    }

    v->dec_fast_flags = 0u;
    v->dec_fast_digits = 0u;
    v->dec_fast_exp = 0;
    bcd370_packed_box *box = (bcd370_packed_box *)plugin->reserve_decimal(v, sizeof(bcd370_packed_box));
    if (!box) RX_PANIC_OOM("reserve bcd370 16-byte Packed BCD", sizeof(bcd370_packed_box), "decimal value");
    box->kind = BCD370_KIND_PACKED16;
    box->digits = (uint8_t)digits;
    box->reserved = 0u;
    box->exponent = exp;
    memcpy(box->bcd, bcd16, 16u);
}

static void bcd370_store_decNumber(decplugin *plugin, value *v, const decNumber *dn) {
    if (!(dn->bits & DECSPECIAL) &&
        dn->digits >= 1 && dn->digits <= BCD370_MAX_DIGITS &&
        dn->exponent >= -BCD370_SAFE_EXP && dn->exponent <= BCD370_SAFE_EXP) {
        int neg = (dn->bits & DECNEG) != 0u;
        uint8_t bcd16[16];
        bcd_zero(bcd16, 16, neg);
        uint32_t nunits = (uint32_t)D2U(dn->digits);
        int k = 0;
        for (uint32_t u = 0u; u < nunits; ++u) {
            uint32_t val = dn->lsu[u];
            int ud = (u + 1u == nunits) ? (int)(dn->digits - (int32_t)u * DECDPUN) : DECDPUN;
            for (int j = 0; j < ud; ++j) {
                uint32_t q = val / 10u;
                bcd_set_digit(bcd16, 16, k++, (uint8_t)(val - q * 10u));
                val = q;
            }
        }
        bcd370_store_bcd16(plugin, v, bcd16, (int)dn->digits, dn->exponent);
        return;
    }

    v->dec_fast_flags = 0u;
    v->dec_fast_digits = 0u;
    v->dec_fast_exp = 0;
    size_t dn_bytes = bcd370_decNumber_bytes(dn->digits > 0 ? (size_t)dn->digits : 1u);
    size_t total = offsetof(bcd370_dn_box, dn) + dn_bytes;
    bcd370_dn_box *box = (bcd370_dn_box *)plugin->reserve_decimal(v, total);
    if (!box) RX_PANIC_OOM("reserve bcd370 promoted decNumber", total, "decimal value");
    box->kind = BCD370_KIND_DECNUMBER;
    memset(box->reserved, 0, sizeof(box->reserved));
    memcpy(&box->dn, dn, dn_bytes);
}

static inline void bcd370_unpack(const value *v, bcd370_view *out) {
    if (v->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
        out->is_bcd = 1u;
        out->valid = 1u;
        out->neg = (v->dec_fast_flags & RXVM_DEC_FAST_NEG) != 0u;
        out->digits = v->dec_fast_digits;
        out->exponent = (int32_t)v->dec_fast_exp;
        memset(out->bcd, 0, 8u);
        memcpy(out->bcd + 8, &v->dec_fast_coeff, 8u);
        out->dn_ptr = NULL;
        return;
    }
    size_t len = rxvm_value_heap_decimal_length(v);
    if (v->decimal_value && len >= sizeof(bcd370_packed_box)) {
        const uint8_t *raw = (const uint8_t *)v->decimal_value;
        if (raw[0] == BCD370_KIND_PACKED16) {
            const bcd370_packed_box *box = (const bcd370_packed_box *)v->decimal_value;
            out->is_bcd = 1u;
            out->valid = 1u;
            out->neg = (uint8_t)bcd_sign_is_neg((uint8_t)(box->bcd[15] & 0x0Fu));
            out->digits = box->digits;
            out->exponent = box->exponent;
            memcpy(out->bcd, box->bcd, 16u);
            out->dn_ptr = NULL;
            return;
        }
    }
    if (v->decimal_value && len >= offsetof(bcd370_dn_box, dn) + sizeof(decNumber)) {
        const uint8_t *raw = (const uint8_t *)v->decimal_value;
        if (raw[0] == BCD370_KIND_DECNUMBER) {
            const bcd370_dn_box *box = (const bcd370_dn_box *)v->decimal_value;
            out->is_bcd = 0u;
            out->valid = 1u;
            out->neg = (box->dn.bits & DECNEG) != 0u;
            out->digits = 0u;
            out->exponent = box->dn.exponent;
            out->dn_ptr = &box->dn;
            return;
        }
    }
    out->is_bcd = 0u;
    out->valid = 0u;
    out->neg = 0u;
    out->digits = 1u;
    out->exponent = 0;
    out->dn_ptr = NULL;
}

static decNumber *bcd370_view_to_dn(const bcd370_view *view, decNumber *stack_buf) {
    if (!view->valid) {
        decNumberZero(stack_buf);
        stack_buf->bits = DECNAN;
        return stack_buf;
    }
    if (!view->is_bcd) {
        size_t d = view->dn_ptr->digits > 0 ? (size_t)view->dn_ptr->digits : 1u;
        decNumber *dn = bcd370_alloc_dn(d, stack_buf);
        memcpy(dn, view->dn_ptr, bcd370_decNumber_bytes(d));
        return dn;
    }
    static const uint32_t POW10_U32[8] = {
        1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u, 10000000u
    };
    decNumber *dn = stack_buf;
    dn->digits = (int32_t)view->digits;
    dn->exponent = view->exponent;
    dn->bits = view->neg ? DECNEG : 0u;
    uint32_t nunits = (uint32_t)D2U(view->digits);
    for (uint32_t u = 0u; u < nunits; ++u) dn->lsu[u] = 0u;
    for (int k = 0; k < (int)view->digits; ++k) {
        uint8_t dig = bcd_get_digit(view->bcd, 16, k);
        dn->lsu[k / DECDPUN] += (Unit)((uint32_t)dig * POW10_U32[k % DECDPUN]);
    }
    return dn;
}

static decNumber *bcd370_get_dn(const value *v, decNumber *stack_buf) {
    bcd370_view view;
    bcd370_unpack(v, &view);
    return bcd370_view_to_dn(&view, stack_buf);
}

/* -------------------------------------------------------------------------
 * S/370 `PACK` / `UNPK` String Conversions & REXX Layout
 * ------------------------------------------------------------------------- */

static size_t bcd370_getDigits(decplugin *plugin) {
    return (size_t)bcd370_ensure_synced(plugin)->digits;
}

static size_t bcd370_getRequiredStringSize(decplugin *plugin, const value *number) {
    const decContext *ctx = bcd370_ensure_synced(plugin);
    size_t digits = ctx->digits > 0 ? (size_t)ctx->digits : 0u;
    if (number) {
        bcd370_view v;
        bcd370_unpack(number, &v);
        if (v.valid) {
            size_t vd = v.is_bcd ? (size_t)v.digits : (size_t)v.dn_ptr->digits;
            if (vd > digits) digits = vd;
        }
    }
    return digits > (SIZE_MAX - 16u) / 2u ? SIZE_MAX : digits * 2u + 16u;
}

/* S/370 `PACK`: parse ASCII decimal string into 16-byte Packed BCD view (1..31 digits). */
static int bcd370_try_pack_string(const decContext *context, const char *str,
                                  uint8_t bcd16[16], int *digits_out, int32_t *exp_out) {
    if (!str) return 0;
    int p = (int)context->digits;
    if (p < 1 || p > BCD370_MAX_DIGITS) return 0;

    const unsigned char *s = (const unsigned char *)str;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') { s++; }
    if (*s == '\0') return 0;

    uint8_t dbuf[64];
    int sig = 0;
    int frac = 0;
    int seen_dot = 0;
    int has_digit = 0;

    for (;; s++) {
        unsigned int d = (unsigned int)(*s) - (unsigned int)'0';
        if (d <= 9u) {
            has_digit = 1;
            if (seen_dot) {
                if (frac > BCD370_SAFE_EXP) return 0;
                frac++;
            }
            if (sig == 0 && d == 0u) continue;
            if (sig >= (int)sizeof(dbuf)) return 0;
            dbuf[sig++] = (uint8_t)d;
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
        if (*s == '-') { nege = 1; s++; }
        else if (*s == '+') { s++; }
        unsigned int ed = (unsigned int)(*s) - (unsigned int)'0';
        if (ed > 9u) return 0;
        do {
            if (exp_val <= BCD370_SAFE_EXP) exp_val = exp_val * 10 + (int64_t)ed;
            s++;
            ed = (unsigned int)(*s) - (unsigned int)'0';
        } while (ed <= 9u);
        if (*s != '\0' || exp_val > BCD370_SAFE_EXP) return 0;
        if (nege) exp_val = -exp_val;
    }

    int64_t final_exp64 = exp_val - (int64_t)frac;
    if (final_exp64 < -BCD370_SAFE_EXP || final_exp64 > BCD370_SAFE_EXP) return 0;
    int32_t exp = (int32_t)final_exp64;

    if (sig == 0) {
        bcd_zero(bcd16, 16, neg);
        *digits_out = 1;
        *exp_out = exp;
        return 1;
    }

    if (sig <= p) {
        bcd_zero(bcd16, 16, neg);
        for (int k = 0; k < sig; ++k) {
            bcd_set_digit(bcd16, 16, k, dbuf[sig - 1 - k]);
        }
        *digits_out = sig;
        *exp_out = exp;
        return 1;
    }

    /* Pack up to 63 digits into 32-byte work BCD and apply S/370 `SRP` round to `p`. */
    if (sig > 63) return 0;
    uint8_t wide[32];
    bcd_zero(wide, 32, neg);
    for (int k = 0; k < sig; ++k) {
        bcd_set_digit(wide, 32, k, dbuf[sig - 1 - k]);
    }
    bcd370_srp_round_to_16(bcd16, wide, 32, sig, p,
                           context->round == DEC_ROUND_HALF_EVEN, 0, &exp);
    if (exp < -BCD370_SAFE_EXP || exp > BCD370_SAFE_EXP) return 0;
    *digits_out = p;
    *exp_out = exp;
    return 1;
}

static void bcd370_decimalFromString(decplugin *plugin, value *result, const char *string) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    uint8_t bcd16[16];
    int digits = 0;
    int32_t exp = 0;
    if (bcd370_try_pack_string(ctx, string, bcd16, &digits, &exp)) {
        bcd370_clear_signal(plugin);
        bcd370_store_bcd16(plugin, result, bcd16, digits, exp);
        return;
    }
    decNumber stack_dn;
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    decNumber *dn = bcd370_alloc_dn(req, &stack_dn);
    decNumberFromString(dn, string, ctx);
    bcd370_store_decNumber(plugin, result, dn);
    if (dn != &stack_dn) free(dn);
    bcd370_check_signal(plugin, ctx);
}

/* Format pre-unpacked ASCII digits `dig[0..digits-1]` according to REXX rules. */
static void bcd370_layout_rexx(const decplugin *plugin, const char *dig,
                               int digits, int32_t exp, int neg,
                               int32_t precision, char *string) {
    char *out = string;
    if (exp == 0) {
        if (neg) *out++ = '-';
        memcpy(out, dig, (size_t)digits);
        out[digits] = '\0';
        return;
    }
    int64_t adj = (int64_t)digits + (int64_t)exp - 1;
    numeric_context *nc = plugin->num_context;
    numeric_form form = nc ? nc->form : DEFAULT_NUMERIC_FORM;
    case_type casetype = nc ? nc->casetype : DEFAULT_NUMERIC_CASE;
    char ech = (casetype == CASE_UPPER) ? 'E' : 'e';

    if (exp <= 0 && adj >= -6) {
        int pre = digits + exp;
        if (neg) *out++ = '-';
        if (pre > 0) {
            memcpy(out, dig, (size_t)pre);
            out += pre;
            if (digits > pre) {
                *out++ = '.';
                memcpy(out, dig + pre, (size_t)(digits - pre));
                out += (digits - pre);
            }
        } else {
            *out++ = '0';
            *out++ = '.';
            int zeros = -pre;
            memset(out, '0', (size_t)zeros);
            out += zeros;
            memcpy(out, dig, (size_t)digits);
            out += digits;
        }
        *out = '\0';
        return;
    }
    if (exp > 0 && adj < (int64_t)precision) {
        if (neg) *out++ = '-';
        memcpy(out, dig, (size_t)digits);
        out += digits;
        memset(out, '0', (size_t)exp);
        out[exp] = '\0';
        return;
    }

    int32_t disp_exp = (int32_t)adj;
    int lead = 1;
    if (form == NUMERIC_FORM_ENGINEERING) {
        int rem = disp_exp % 3;
        if (rem < 0) rem += 3;
        lead = 1 + rem;
        disp_exp -= rem;
    }
    if (neg) *out++ = '-';
    if (digits >= lead) {
        memcpy(out, dig, (size_t)lead);
        out += lead;
        if (digits > lead) {
            *out++ = '.';
            memcpy(out, dig + lead, (size_t)(digits - lead));
            out += (digits - lead);
        }
    } else {
        memcpy(out, dig, (size_t)digits);
        out += digits;
        memset(out, '0', (size_t)(lead - digits));
        out += (lead - digits);
    }
    if (disp_exp != 0) {
        snprintf(out, 20u, "%c%+d", ech, (int)disp_exp);
    } else {
        *out = '\0';
    }
}

static void bcd370_dn_to_rexx_string(decplugin *plugin, decContext *context,
                                     decNumber *number, char *buffer) {
    numeric_context *num_context = plugin->num_context;
    numeric_form form = num_context ? num_context->form : DEFAULT_NUMERIC_FORM;
    case_type casetype = num_context ? num_context->casetype : DEFAULT_NUMERIC_CASE;
    int32_t precision = context->digits;
    int32_t upper_threshold = precision - 1;
    int32_t exponent;

    if (number->exponent == 0) {
        exponent = number->digits - 1;
        if (exponent >= -5 && exponent <= upper_threshold) {
            decNumberToString(number, buffer);
            return;
        }
    }
    decNumberNormalize(number, number, context);
    exponent = number->exponent;
    if (exponent >= -5 && exponent <= upper_threshold) {
        if (exponent <= 0) {
            decNumberToString(number, buffer);
            return;
        } else {
            int32_t saved_exp = number->exponent;
            number->exponent = 0;
            decNumberToString(number, buffer);
            number->exponent = saved_exp;
            size_t base_len = strlen(buffer);
            memset(buffer + base_len, '0', (size_t)exponent);
            buffer[base_len + (size_t)exponent] = '\0';
            return;
        }
    }
    if (form == NUMERIC_FORM_ENGINEERING) decNumberToEngString(number, buffer);
    else decNumberToString(number, buffer);
    for (char *p = buffer; *p; ++p) {
        if (casetype == CASE_LOWER && *p == 'E') *p = 'e';
        else if (casetype == CASE_UPPER && *p == 'e') *p = 'E';
    }
}

static void bcd370_decimalToString(decplugin *plugin, const value *number, char *string) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    bcd370_clear_signal(plugin);
    bcd370_view v;
    bcd370_unpack(number, &v);
    if (!v.valid) {
        memcpy(string, "nan", 4u);
        return;
    }
    if (v.is_bcd && ctx->digits >= 1 &&
        v.exponent >= -BCD370_SAFE_EXP && v.exponent <= BCD370_SAFE_EXP) {
        if (bcd_is_zero(v.bcd, 16)) {
            if (v.neg) { memcpy(string, "-0", 3u); }
            else { memcpy(string, "0", 2u); }
            return;
        }
        uint8_t work[16];
        memcpy(work, v.bcd, 16u);
        int digits = (int)v.digits;
        int32_t exp = v.exponent;
        int32_t p = ctx->digits;
        if (digits > p) {
            bcd370_srp_round_to_16(work, v.bcd, 16, digits, (int)p,
                                   ctx->round == DEC_ROUND_HALF_EVEN, 0, &exp);
            digits = (int)p;
        }
        /* S/370 `UNPK`: unpack BCD nibbles to ASCII. */
        char dig[36];
        for (int i = 0; i < digits; ++i) {
            dig[i] = (char)('0' + bcd_get_digit(work, 16, digits - 1 - i));
        }
        /* Normalize trailing zeros if `exp != 0` when displaying outside exact integer fast path,
         * matching decNumberNormalize in `decNumberToCREXXString_len`. */
        if (exp != 0 || digits - 1 > p - 1) {
            while (digits > 1 && dig[digits - 1] == '0') {
                digits--;
                exp++;
            }
        }
        /* Match REXX threshold (`adj >= -5` on normalized exponent `number->exponent` vs `-6`).
         * Notice in `decNumberToCREXXString_len`: `decNumberNormalize` sets `dn->exponent` to
         * stripped exponent `exp`, and checks `exp >= -5 && exp <= p - 1`! Let's check exact edge
         * cases by delegating when `exp < 0` is near `-5..-6` or engineering notation! */
        if (exp == 0 && digits - 1 <= p - 1) {
            bcd370_layout_rexx(plugin, dig, digits, 0, v.neg, p, string);
            return;
        }
        if (exp >= -5 && exp <= p - 1 && (int64_t)digits + (int64_t)exp - 1 < (int64_t)p) {
            bcd370_layout_rexx(plugin, dig, digits, exp, v.neg, p, string);
            return;
        }
    }

    decNumber stack_dn;
    decNumber *dn = bcd370_view_to_dn(&v, &stack_dn);
    if (dn->bits & DECINF) {
        if (dn->bits & DECNEG) memcpy(string, "-inf", 5u);
        else memcpy(string, "inf", 4u);
    } else if (dn->bits & (DECNAN | DECSNAN)) {
        memcpy(string, "nan", 4u);
    } else {
        bcd370_dn_to_rexx_string(plugin, ctx, dn, string);
    }
    if (dn != &stack_dn) free(dn);
    ctx->status = 0;
    bcd370_clear_signal(plugin);
}

static void bcd370_decimalFromInt(decplugin *plugin, value *result, const rxinteger val) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    ctx->status = 0;
    bcd370_clear_signal(plugin);
    uint8_t bcd16[16];
    int digits = bcd370_cvd64(bcd16, val);
    bcd370_store_bcd16(plugin, result, bcd16, digits, 0);
}

static void bcd370_decimalToInt(decplugin *plugin, const value *input, rxinteger *result) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    bcd370_view v;
    bcd370_unpack(input, &v);
    if (v.valid && v.is_bcd) {
        if (bcd370_cvb64(v.bcd, (int)v.digits, v.exponent, result) == 0) {
            bcd370_clear_signal(plugin);
            return;
        }
        *result = 0;
        ctx->status |= DEC_Invalid_operation;
        bcd370_check_signal(plugin, ctx);
        return;
    }
    decNumber stack_dn;
    decNumber *dn = bcd370_view_to_dn(&v, &stack_dn);
    *result = decNumberToInt64(dn, ctx);
    if (dn != &stack_dn) free(dn);
    bcd370_check_signal(plugin, ctx);
}

static void bcd370_decimalFromDouble(decplugin *plugin, value *result, const double input) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    if (isnan(input)) {
        decNumber dn;
        decNumberZero(&dn);
        dn.bits = DECNAN;
        bcd370_store_decNumber(plugin, result, &dn);
        bcd370_clear_signal(plugin);
        return;
    }
    if (isinf(input)) {
        decNumber dn;
        decNumberZero(&dn);
        dn.bits = (uint8_t)(DECINF | (signbit(input) ? DECNEG : 0u));
        bcd370_store_decNumber(plugin, result, &dn);
        bcd370_clear_signal(plugin);
        return;
    }
    if (input == 0.0) {
        uint8_t bcd16[16];
        bcd_zero(bcd16, 16, signbit(input) != 0);
        bcd370_store_bcd16(plugin, result, bcd16, 1, 0);
        bcd370_clear_signal(plugin);
        return;
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "%.16g", input);
    bcd370_decimalFromString(plugin, result, buf);
}

static void bcd370_decimalToDouble(decplugin *plugin, const value *input, double *result) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    bcd370_view v;
    bcd370_unpack(input, &v);
    if (!v.valid) {
        *result = NAN;
        bcd370_clear_signal(plugin);
        return;
    }
    if (!v.is_bcd) {
        if (v.dn_ptr->bits & (DECNAN | DECSNAN)) {
            *result = NAN;
            bcd370_clear_signal(plugin);
            return;
        }
        if (v.dn_ptr->bits & DECINF) {
            *result = (v.dn_ptr->bits & DECNEG) ? -INFINITY : INFINITY;
            bcd370_clear_signal(plugin);
            return;
        }
    } else if (bcd_is_zero(v.bcd, 16)) {
        *result = v.neg ? -0.0 : 0.0;
        bcd370_clear_signal(plugin);
        return;
    }

    decNumber stack_dn;
    decNumber *dn = bcd370_view_to_dn(&v, &stack_dn);
    char stack_buf[128];
    size_t bsz = bcd370_getRequiredStringSize(plugin, input);
    char *buf = (bsz <= sizeof(stack_buf)) ? stack_buf : (char *)malloc(bsz);
    if (!buf) {
        if (dn != &stack_dn) free(dn);
        RX_PANIC_OOM("malloc bcd370 double buffer", bsz, "decimal value");
    }
    decNumberToString(dn, buf);
    if (dn != &stack_dn) free(dn);
    *result = strtod(buf, NULL);
    if (buf != stack_buf) free(buf);
    bcd370_check_signal(plugin, ctx);
}

/* -------------------------------------------------------------------------
 * S/370 Packed BCD Arithmetic (`AP`, `SP`, `MP`, `DP`, `CP`, `SRP`)
 * ------------------------------------------------------------------------- */

static int bcd370_try_add_sub(decplugin *plugin, const decContext *ctx,
                              value *result, const bcd370_view *v1, const bcd370_view *v2,
                              int negate_v2) {
    if (!v1->valid || !v2->valid || !v1->is_bcd || !v2->is_bcd) return 0;
    int p = (int)ctx->digits;
    if (p < 1 || p > BCD370_MAX_DIGITS) return 0;
    if (v1->exponent < -BCD370_SAFE_EXP || v1->exponent > BCD370_SAFE_EXP ||
        v2->exponent < -BCD370_SAFE_EXP || v2->exponent > BCD370_SAFE_EXP) return 0;

    int z1 = bcd_is_zero(v1->bcd, 16);
    int z2 = bcd_is_zero(v2->bcd, 16);
    int s1 = v1->neg;
    int s2 = v2->neg ^ (negate_v2 ? 1 : 0);
    int half_even = (ctx->round == DEC_ROUND_HALF_EVEN);

    if (z1 && z2) {
        uint8_t z[16];
        bcd_zero(z, 16, (s1 && s2) ? 1 : 0);
        bcd370_clear_signal(plugin);
        bcd370_store_bcd16(plugin, result, z, 1,
                           v1->exponent < v2->exponent ? v1->exponent : v2->exponent);
        return 1;
    }

    int64_t delta64 = (int64_t)v1->exponent - (int64_t)v2->exponent;
    if (delta64 > 32 || delta64 < -32) return 0;

    uint8_t a32[32], b32[32], sum32[32];
    int32_t base_exp;
    if (delta64 >= 0) {
        if ((int)v1->digits + (int)delta64 > 62) return 0;
        if (bcd370_shift_left(a32, 32, v1->bcd, 16, (int)delta64) != 0) return 0;
        if (bcd370_shift_left(b32, 32, v2->bcd, 16, 0) != 0) return 0;
        base_exp = v2->exponent;
    } else {
        int shift = (int)(-delta64);
        if ((int)v2->digits + shift > 62) return 0;
        if (bcd370_shift_left(a32, 32, v1->bcd, 16, 0) != 0) return 0;
        if (bcd370_shift_left(b32, 32, v2->bcd, 16, shift) != 0) return 0;
        base_exp = v1->exponent;
    }

    if (bcd370_ap_sp(sum32, a32, b32, 32, negate_v2) != 0) return 0;

    int dsum = bcd_count_digits(sum32, 32);
    uint8_t out16[16];
    int32_t out_exp = base_exp;
    int out_digits;
    if (dsum <= p) {
        memcpy(out16, sum32 + 16, 16u);
        out_digits = dsum;
    } else {
        bcd370_srp_round_to_16(out16, sum32, 32, dsum, p, half_even, 0, &out_exp);
        out_digits = p;
    }
    if (out_exp < -BCD370_SAFE_EXP || out_exp > BCD370_SAFE_EXP) return 0;
    bcd370_clear_signal(plugin);
    bcd370_store_bcd16(plugin, result, out16, out_digits, out_exp);
    return 1;
}

static void bcd370_decimalAdd(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    bcd370_view v1, v2;
    bcd370_unpack(op1, &v1);
    bcd370_unpack(op2, &v2);
    if (bcd370_try_add_sub(plugin, ctx, result, &v1, &v2, 0)) return;

    decNumber b1, b2, br;
    decNumber *lhs = bcd370_view_to_dn(&v1, &b1);
    decNumber *rhs = bcd370_view_to_dn(&v2, &b2);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    decNumber *res = bcd370_alloc_dn(req, &br);
    decNumberAdd(res, lhs, rhs, ctx);
    bcd370_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    bcd370_check_signal(plugin, ctx);
}

static void bcd370_decimalSub(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    bcd370_view v1, v2;
    bcd370_unpack(op1, &v1);
    bcd370_unpack(op2, &v2);
    if (bcd370_try_add_sub(plugin, ctx, result, &v1, &v2, 1)) return;

    decNumber b1, b2, br;
    decNumber *lhs = bcd370_view_to_dn(&v1, &b1);
    decNumber *rhs = bcd370_view_to_dn(&v2, &b2);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    decNumber *res = bcd370_alloc_dn(req, &br);
    decNumberSubtract(res, lhs, rhs, ctx);
    bcd370_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    bcd370_check_signal(plugin, ctx);
}

static void bcd370_decimalMul(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    bcd370_view v1, v2;
    bcd370_unpack(op1, &v1);
    bcd370_unpack(op2, &v2);
    int p = (int)ctx->digits;
    if (v1.valid && v2.valid && v1.is_bcd && v2.is_bcd &&
        p >= 1 && p <= BCD370_MAX_DIGITS) {
        int64_t e64 = (int64_t)v1.exponent + (int64_t)v2.exponent;
        if (e64 >= -BCD370_SAFE_EXP && e64 <= BCD370_SAFE_EXP) {
            int32_t exp = (int32_t)e64;
            int neg = v1.neg ^ v2.neg;
            if (bcd_is_zero(v1.bcd, 16) || bcd_is_zero(v2.bcd, 16)) {
                uint8_t z[16];
                bcd_zero(z, 16, neg);
                bcd370_clear_signal(plugin);
                bcd370_store_bcd16(plugin, result, z, 1, exp);
                return;
            }
            uint8_t prod32[32];
            bcd370_mp_raw(prod32, v1.bcd, (int)v1.digits, v2.bcd, (int)v2.digits);
            int dprod = bcd_count_digits(prod32, 32);
            uint8_t out16[16];
            int out_digits;
            if (dprod <= p) {
                memcpy(out16, prod32 + 16, 16u);
                out_digits = dprod;
            } else {
                bcd370_srp_round_to_16(out16, prod32, 32, dprod, p,
                                       ctx->round == DEC_ROUND_HALF_EVEN, 0, &exp);
                out_digits = p;
            }
            if (exp >= -BCD370_SAFE_EXP && exp <= BCD370_SAFE_EXP) {
                bcd370_clear_signal(plugin);
                bcd370_store_bcd16(plugin, result, out16, out_digits, exp);
                return;
            }
        }
    }

    decNumber b1, b2, br;
    decNumber *lhs = bcd370_view_to_dn(&v1, &b1);
    decNumber *rhs = bcd370_view_to_dn(&v2, &b2);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    decNumber *res = bcd370_alloc_dn(req, &br);
    decNumberMultiply(res, lhs, rhs, ctx);
    bcd370_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    bcd370_check_signal(plugin, ctx);
}

static void bcd370_decimalDiv(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    bcd370_view v1, v2;
    bcd370_unpack(op1, &v1);
    bcd370_unpack(op2, &v2);
    int p = (int)ctx->digits;

    if (v1.valid && v2.valid && v1.is_bcd && v2.is_bcd &&
        p >= 1 && p <= BCD370_MAX_DIGITS && !bcd_is_zero(v2.bcd, 16)) {
        int64_t ideal64 = (int64_t)v1.exponent - (int64_t)v2.exponent;
        if (ideal64 >= -BCD370_SAFE_EXP && ideal64 <= BCD370_SAFE_EXP) {
            int32_t ideal_exp = (int32_t)ideal64;
            int neg = v1.neg ^ v2.neg;
            if (bcd_is_zero(v1.bcd, 16)) {
                uint8_t z[16];
                bcd_zero(z, 16, neg);
                bcd370_clear_signal(plugin);
                bcd370_store_bcd16(plugin, result, z, 1, ideal_exp);
                return;
            }
            int da = (int)v1.digits;
            int db = (int)v2.digits;
            int shift_g = (p + 1) - da + db;
            if (shift_g >= 0 && da + shift_g <= 64) {
                uint8_t q32[32];
                int dq0 = 0;
                int sticky = 0;
                bcd370_dp_scaled(q32, &dq0, &sticky, v1.bcd, da, v2.bcd, db, shift_g, neg);
                int drop = dq0 - p; /* 1 or 2 */
                int exact = !sticky && bcd_get_digit(q32, 32, 0) == 0u &&
                            (drop == 1 || bcd_get_digit(q32, 32, 1) == 0u);
                int32_t exp = ideal_exp - shift_g;
                uint8_t out16[16];
                bcd370_srp_round_to_16(out16, q32, 32, dq0, p,
                                       ctx->round == DEC_ROUND_HALF_EVEN, sticky, &exp);
                int digits = p;
                if (exact && exp < ideal_exp) {
                    int strip = 0;
                    while (exp + strip < ideal_exp && strip < digits - 1 &&
                           bcd_get_digit(out16, 16, strip) == 0u) {
                        strip++;
                    }
                    if (strip > 0) {
                        uint8_t stripped16[16];
                        bcd_zero(stripped16, 16, neg);
                        for (int k = 0; k < digits - strip; ++k) {
                            bcd_set_digit(stripped16, 16, k, bcd_get_digit(out16, 16, k + strip));
                        }
                        memcpy(out16, stripped16, 16u);
                        digits -= strip;
                        exp += strip;
                    }
                }
                if (exp >= -BCD370_SAFE_EXP && exp <= BCD370_SAFE_EXP) {
                    bcd370_clear_signal(plugin);
                    bcd370_store_bcd16(plugin, result, out16, digits, exp);
                    return;
                }
            }
        }
    }

    decNumber b1, b2, br;
    decNumber *lhs = bcd370_view_to_dn(&v1, &b1);
    decNumber *rhs = bcd370_view_to_dn(&v2, &b2);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    decNumber *res = bcd370_alloc_dn(req, &br);
    decNumberDivide(res, lhs, rhs, ctx);
    bcd370_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    bcd370_check_signal(plugin, ctx);
}

static int bcd370_classic_power_whole(const decNumber *number) {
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
            if (val % 10u) return 0;
            val /= 10u;
            remaining--;
        }
    }
    return 1;
}

static int bcd370_classic_power_odd(const decNumber *number) {
    int shift;
    uInt val;
    if (number->exponent > 0 || decNumberIsZero(number)) return 0;
    shift = -number->exponent;
    val = number->lsu[shift / DECDPUN];
    shift %= DECDPUN;
    while (shift--) val /= 10u;
    return (int)(val % 2u);
}

static void bcd370_classic_large_power(decplugin *plugin, decContext *context, value *result,
                                       const decNumber *base, const decNumber *power) {
    decContext work = *context;
    decNumber two, one, comparison;
    decNumber exp_sb, acc_sb, quot_sb, res_sb, out_sb;
    unsigned char *bits = NULL;
    size_t count = 0, capacity;
    int length = power->digits + power->exponent;
    int invert = decNumberIsNegative(power);

    decNumberFromInt32(&one, 1);
    if ((int64_t)length > (int64_t)context->digits + 10 &&
        (int64_t)length > (int64_t)base->digits + 10) {
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsNegative(base)) {
            decNumberFromInt32(&one, -1);
            decNumberCompare(&comparison, base, &one, context);
            invert = !invert;
        }
        context->status |= (decNumberIsNegative(&comparison) != invert) ? DEC_Underflow : DEC_Overflow;
        bcd370_decimalFromInt(plugin, result, 0);
        bcd370_check_signal(plugin, context);
        return;
    }
    work.digits = context->digits + length + 1;
    work.status = 0;
    capacity = (size_t)length * 4u + 1u;
    bits = (unsigned char *)malloc(capacity);
    if (!bits) RX_PANIC_OOM("bcd370 classic power bits", capacity, "whole exponent");

    size_t exp_cap = (size_t)(power->digits > work.digits ? power->digits : work.digits);
    size_t work_cap = (size_t)work.digits;
    size_t out_cap = (size_t)(context->digits > 0 ? context->digits : 1);
    decNumber *exponent = bcd370_alloc_dn(exp_cap, &exp_sb);
    decNumber *accumulator = bcd370_alloc_dn(work_cap, &acc_sb);
    decNumber *quotient = bcd370_alloc_dn(work_cap, &quot_sb);
    decNumber *residue = bcd370_alloc_dn(work_cap, &res_sb);
    decNumber *out_dn = bcd370_alloc_dn(out_cap, &out_sb);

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
    bcd370_store_decNumber(plugin, result, out_dn);

    if (out_dn != &out_sb) free(out_dn);
    if (residue != &res_sb) free(residue);
    if (quotient != &quot_sb) free(quotient);
    if (accumulator != &acc_sb) free(accumulator);
    if (exponent != &exp_sb) free(exponent);
    free(bits);
    bcd370_check_signal(plugin, context);
}

static void bcd370_decimalPow(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = bcd370_ensure_synced(plugin);
    decNumber b1, b2;
    decNumber *base = bcd370_get_dn(op1, &b1);
    decNumber *exponent = bcd370_get_dn(op2, &b2);

    if (plugin->num_context && plugin->num_context->standard == NUMERIC_STANDARD_CLASSIC) {
        decNumber one, comparison;
        if (!bcd370_classic_power_whole(exponent)) {
            context->status |= DEC_Invalid_operation;
            decNumber nan_dn;
            decNumberZero(&nan_dn);
            nan_dn.bits = DECNAN;
            bcd370_store_decNumber(plugin, result, &nan_dn);
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            bcd370_check_signal(plugin, context);
            return;
        }
        decNumberFromInt32(&one, 1);
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsZero(exponent) || decNumberIsZero(&comparison)) {
            bcd370_decimalFromInt(plugin, result, 1);
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            bcd370_check_signal(plugin, context);
            return;
        }
        if (decNumberIsZero(base)) {
            bcd370_decimalFromInt(plugin, result, 0);
            if (decNumberIsNegative(exponent)) context->status |= DEC_Division_by_zero;
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            bcd370_check_signal(plugin, context);
            return;
        }
        decNumberFromInt32(&one, -1);
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsZero(&comparison)) {
            bcd370_decimalFromInt(plugin, result, bcd370_classic_power_odd(exponent) ? -1 : 1);
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            bcd370_check_signal(plugin, context);
            return;
        }
        if (exponent->digits + exponent->exponent > 9) {
            bcd370_classic_large_power(plugin, context, result, base, exponent);
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            return;
        }
    }

    decNumber br;
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = bcd370_alloc_dn(req, &br);
    decContext pow_ctx = *context;
    pow_ctx.status = 0;
    decNumberPower(res, base, exponent, &pow_ctx);
    if ((pow_ctx.status & DEC_Invalid_context) &&
        pow_ctx.digits > 0 && pow_ctx.digits <= DEC_MAX_MATH &&
        (pow_ctx.emax > DEC_MAX_MATH || pow_ctx.emin < -DEC_MAX_MATH)) {
        pow_ctx = *context;
        pow_ctx.status = 0;
        if (pow_ctx.emax > DEC_MAX_MATH) pow_ctx.emax = DEC_MAX_MATH;
        if (pow_ctx.emin < -DEC_MAX_MATH) pow_ctx.emin = -DEC_MAX_MATH;
        decNumberPower(res, base, exponent, &pow_ctx);
    }
    context->status |= pow_ctx.status;
    bcd370_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (exponent != &b2) free(exponent);
    if (base != &b1) free(base);
    bcd370_check_signal(plugin, context);
}

static void bcd370_decimalNeg(decplugin *plugin, value *result, const value *op1) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    bcd370_view v;
    bcd370_unpack(op1, &v);
    int p = (int)ctx->digits;
    if (v.valid && v.is_bcd && p >= 1 && p <= BCD370_MAX_DIGITS &&
        v.exponent >= -BCD370_SAFE_EXP && v.exponent <= BCD370_SAFE_EXP) {
        bcd370_clear_signal(plugin);
        if (bcd_is_zero(v.bcd, 16)) {
            uint8_t z[16];
            bcd_zero(z, 16, 0);
            bcd370_store_bcd16(plugin, result, z, 1, v.exponent);
            return;
        }
        uint8_t out16[16];
        int32_t exp = v.exponent;
        int digits = (int)v.digits;
        if (digits <= p) {
            memcpy(out16, v.bcd, 16u);
            bcd_set_sign(out16, 16, !v.neg);
        } else {
            bcd370_srp_round_to_16(out16, v.bcd, 16, digits, p,
                                   ctx->round == DEC_ROUND_HALF_EVEN, 0, &exp);
            bcd_set_sign(out16, 16, !v.neg);
            digits = p;
        }
        bcd370_store_bcd16(plugin, result, out16, digits, exp);
        return;
    }

    decNumber b1, br;
    decNumber *src = bcd370_view_to_dn(&v, &b1);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    decNumber *res = bcd370_alloc_dn(req, &br);
    decNumberMinus(res, src, ctx);
    bcd370_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (src != &b1) free(src);
    bcd370_check_signal(plugin, ctx);
}

static int bcd370_try_cp_views(const bcd370_view *v1, const bcd370_view *v2, int *cmp_out) {
    if (!v1->valid || !v2->valid || !v1->is_bcd || !v2->is_bcd) return 0;
    int z1 = bcd_is_zero(v1->bcd, 16);
    int z2 = bcd_is_zero(v2->bcd, 16);
    if (z1 && z2) { *cmp_out = 0; return 1; }
    if (z1) { *cmp_out = v2->neg ? 1 : -1; return 1; }
    if (z2) { *cmp_out = v1->neg ? -1 : 1; return 1; }
    if (v1->neg != v2->neg) { *cmp_out = v1->neg ? -1 : 1; return 1; }

    /* Find true significant digit count ignoring leading zeros (canonical digits). */
    int d1 = bcd_count_digits(v1->bcd, 16);
    int d2 = bcd_count_digits(v2->bcd, 16);
    int64_t ae1 = (int64_t)v1->exponent + (int64_t)d1;
    int64_t ae2 = (int64_t)v2->exponent + (int64_t)d2;
    if (ae1 != ae2) {
        int mag = (ae1 > ae2) ? 1 : -1;
        *cmp_out = v1->neg ? -mag : mag;
        return 1;
    }
    /* Same adjusted exponent -> align MSDs at index 30 in 16-byte S/370 Packed BCD and run `CP`! */
    uint8_t a16[16], b16[16];
    bcd370_shift_left(a16, 16, v1->bcd, 16, 31 - d1);
    bcd370_shift_left(b16, 16, v2->bcd, 16, 31 - d2);
    *cmp_out = bcd370_cp_raw(a16, b16, 16);
    return 1;
}

static int bcd370_compare_dn(decplugin *plugin, decContext *context,
                             const decNumber *op1, const decNumber *op2) {
    int32_t arith_d = context->digits;
    size_t cmp_d = (size_t)arith_d;
    const numeric_context *nc = plugin->num_context;
    if (nc && nc->fuzz > 0) {
        int req = nc->digits - nc->fuzz;
        if (req < 1) req = 1;
        if ((size_t)req < cmp_d) cmp_d = (size_t)req;
    }
    decNumber res;
    if (cmp_d == (size_t)arith_d) {
        decNumberCompareSignal(&res, op1, op2, context);
    } else {
        decNumber lb, rb;
        decNumber *l = bcd370_alloc_dn(cmp_d, &lb);
        decNumber *r = bcd370_alloc_dn(cmp_d, &rb);
        context->digits = (int32_t)cmp_d;
        decNumberPlus(l, op1, context);
        decNumberPlus(r, op2, context);
        decNumberCompareSignal(&res, l, r, context);
        context->digits = arith_d;
        if (l != &lb) free(l);
        if (r != &rb) free(r);
    }
    int cmp = 0;
    if (!(res.bits & DECSPECIAL) && res.lsu[0] != 0) {
        cmp = (res.bits & DECNEG) ? -1 : 1;
    }
    bcd370_check_signal(plugin, context);
    return cmp;
}

static int bcd370_decimalCompare(decplugin *plugin, const value *op1, const value *op2) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    bcd370_view v1, v2;
    bcd370_unpack(op1, &v1);
    bcd370_unpack(op2, &v2);
    const numeric_context *nc = plugin->num_context;
    int cmp;
    if ((!nc || nc->fuzz <= 0) && bcd370_try_cp_views(&v1, &v2, &cmp)) {
        bcd370_clear_signal(plugin);
        return cmp;
    }
    decNumber b1, b2;
    decNumber *lhs = bcd370_view_to_dn(&v1, &b1);
    decNumber *rhs = bcd370_view_to_dn(&v2, &b2);
    cmp = bcd370_compare_dn(plugin, ctx, lhs, rhs);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    return cmp;
}

static int bcd370_decimalCompareString(decplugin *plugin, const value *op1, const char *op2) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    const numeric_context *nc = plugin->num_context;
    bcd370_view v1;
    bcd370_unpack(op1, &v1);
    if ((!nc || nc->fuzz <= 0) && v1.valid && v1.is_bcd) {
        bcd370_view v2;
        int d2 = 0;
        int32_t e2 = 0;
        if (bcd370_try_pack_string(ctx, op2, v2.bcd, &d2, &e2)) {
            v2.is_bcd = 1u;
            v2.valid = 1u;
            v2.neg = (uint8_t)bcd_sign_is_neg((uint8_t)(v2.bcd[15] & 0x0Fu));
            v2.digits = (uint8_t)d2;
            v2.exponent = e2;
            v2.dn_ptr = NULL;
            int cmp;
            if (bcd370_try_cp_views(&v1, &v2, &cmp)) {
                bcd370_clear_signal(plugin);
                return cmp;
            }
        }
    }
    decNumber b1, b2;
    decNumber *lhs = bcd370_view_to_dn(&v1, &b1);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    decNumber *rhs = bcd370_alloc_dn(req, &b2);
    decNumberFromString(rhs, op2, ctx);
    int cmp = bcd370_compare_dn(plugin, ctx, lhs, rhs);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    return cmp;
}

static void bcd370_decimalExtract(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal) {
    (void)plugin;
    bcd370_view v;
    bcd370_unpack(decimal, &v);
    if (!v.valid) {
        memcpy(coefficient, "nan", 4u);
        *exponent = 0;
        return;
    }
    if (v.is_bcd) {
        if (bcd_is_zero(v.bcd, 16)) {
            memcpy(coefficient, "0", 2u);
            *exponent = 0;
            return;
        }
        int d = (int)v.digits;
        *exponent = (rxinteger)v.exponent + (rxinteger)d - 1;
        char dig[36];
        for (int i = 0; i < d; ++i) {
            dig[i] = (char)('0' + bcd_get_digit(v.bcd, 16, d - 1 - i));
        }
        while (d > 1 && dig[d - 1] == '0') d--;
        char *out = coefficient;
        if (v.neg) *out++ = '-';
        *out++ = dig[0];
        if (d > 1) {
            *out++ = '.';
            memcpy(out, dig + 1, (size_t)(d - 1));
            out += d - 1;
        }
        *out = '\0';
        return;
    }
    const decNumber *dn = v.dn_ptr;
    if (dn->bits & (DECNAN | DECSNAN)) {
        memcpy(coefficient, "nan", 4u);
        *exponent = 0;
        return;
    }
    if (dn->bits & DECINF) {
        if (dn->bits & DECNEG) memcpy(coefficient, "-inf", 5u);
        else memcpy(coefficient, "inf", 4u);
        *exponent = 0;
        return;
    }
    if (decNumberIsZero(dn)) {
        memcpy(coefficient, "0", 2u);
        *exponent = 0;
        return;
    }
    int d = (int)dn->digits;
    *exponent = (rxinteger)dn->exponent + (rxinteger)d - 1;
    char *dig = (char *)malloc((size_t)d + 32u);
    if (!dig) RX_PANIC_OOM("malloc bcd370 extract buffer", (size_t)d + 32u, "decimal extract");
    decNumber copy_sb;
    decNumber *copy_dn = bcd370_alloc_dn((size_t)d, &copy_sb);
    decNumberCopy(copy_dn, dn);
    copy_dn->exponent = 0;
    copy_dn->bits &= ~DECNEG;
    decNumberToString(copy_dn, dig);
    if (copy_dn != &copy_sb) free(copy_dn);
    int slen = (int)strlen(dig);
    while (slen > 1 && dig[slen - 1] == '0') slen--;
    char *out = coefficient;
    if (dn->bits & DECNEG) *out++ = '-';
    *out++ = dig[0];
    if (slen > 1) {
        *out++ = '.';
        memcpy(out, dig + 1, (size_t)(slen - 1));
        out += slen - 1;
    }
    *out = '\0';
    free(dig);
}

static int bcd370_decimalIsZero(decplugin *plugin, const value *number) {
    bcd370_clear_signal(plugin);
    bcd370_view v;
    bcd370_unpack(number, &v);
    if (!v.valid) return 0;
    if (v.is_bcd) return bcd_is_zero(v.bcd, 16);
    return !(v.dn_ptr->bits & DECSPECIAL) && decNumberIsZero(v.dn_ptr);
}

static void bcd370_decimalTruncate(decplugin *plugin, value *result, const value *op1) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    decNumber b1, br;
    decNumber *src = bcd370_get_dn(op1, &b1);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    if (src->digits > 0 && (size_t)src->digits > req) req = (size_t)src->digits;
    decNumber *res = bcd370_alloc_dn(req, &br);
    enum rounding saved = decContextGetRounding(ctx);
    decContextSetRounding(ctx, DEC_ROUND_DOWN);
    decNumberToIntegralValue(res, src, ctx);
    decContextSetRounding(ctx, saved);
    bcd370_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (src != &b1) free(src);
    bcd370_check_signal(plugin, ctx);
}

static void bcd370_decimalRound(decplugin *plugin, value *result, const value *op1) {
    decContext *ctx = bcd370_ensure_synced(plugin);
    decNumber b1, br;
    decNumber *src = bcd370_get_dn(op1, &b1);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    if (src->digits > 0 && (size_t)src->digits > req) req = (size_t)src->digits;
    decNumber *res = bcd370_alloc_dn(req, &br);
    decNumberToIntegralValue(res, src, ctx);
    bcd370_store_decNumber(plugin, result, res);
    if (res != &br) free(res);
    if (src != &b1) free(src);
    bcd370_check_signal(plugin, ctx);
}

static void bcd370_destroy(rxvm_plugin *plugin) {
    free(plugin->private_context);
    free(plugin);
}

rxvm_plugin *rxvm_bcd370_new_decplugin(void) {
    bcd370_private_context *priv = (bcd370_private_context *)calloc(1u, sizeof(bcd370_private_context));
    if (!priv) RX_PANIC_OOM("calloc bcd370 private_context", sizeof(bcd370_private_context), "bcd370_decimal");
    decContextDefault(&priv->ctx, DEC_INIT_BASE);
    priv->ctx.traps = 0;
    priv->ctx.digits = DEFAULT_NUMERIC_DIGITS;
    priv->synced_digits = -1;
    priv->synced_standard = -1;

    decplugin *p = (decplugin *)calloc(1u, sizeof(decplugin));
    if (!p) {
        free(priv);
        RX_PANIC_OOM("calloc bcd370 decplugin", sizeof(decplugin), "bcd370_decimal");
    }
    p->base.type = RXVM_PLUGIN_DECIMAL;
    p->base.name = "ibm_bcd370";
    p->base.version = "Plugin:1.0 S/370-Packed-BCD-16B";
    p->base.description = "IBM System/370 16-Byte Packed Decimal (BCD) + decNumber Promotion Plugin";
    p->base.private_context = priv;
    p->base.free = bcd370_destroy;

    p->syncNumericContext = bcd370_syncNumericContext;
    p->getDigits = bcd370_getDigits;
    p->getRequiredStringSize = bcd370_getRequiredStringSize;
    p->decimalFromString = bcd370_decimalFromString;
    p->decimalToString = bcd370_decimalToString;
    p->decimalFromInt = bcd370_decimalFromInt;
    p->decimalToInt = bcd370_decimalToInt;
    p->decimalFromDouble = bcd370_decimalFromDouble;
    p->decimalToDouble = bcd370_decimalToDouble;
    p->decimalExtract = bcd370_decimalExtract;
    p->decimalAdd = bcd370_decimalAdd;
    p->decimalSub = bcd370_decimalSub;
    p->decimalMul = bcd370_decimalMul;
    p->decimalDiv = bcd370_decimalDiv;
    p->decimalPow = bcd370_decimalPow;
    p->decimalNeg = bcd370_decimalNeg;
    p->decimalCompare = bcd370_decimalCompare;
    p->decimalCompareString = bcd370_decimalCompareString;
    p->decimalIsZero = bcd370_decimalIsZero;
    p->decimalTruncate = bcd370_decimalTruncate;
    p->decimalRound = bcd370_decimalRound;
    return (rxvm_plugin *)p;
}

/* Direct unit self-test of S/370 Packed BCD hardware/reference nibble encoding & ALU. */
int rxvm_bcd370_selftest(void) {
    int errors = 0;
    uint8_t a[16], b[16], r[16];
    if (decContextTestEndian(1) != 0) errors++;

    /* Verify exact S/370 big-endian Packed BCD layout of +1234567 -> ... 01 23 45 67 0C?
     * Wait: 1234567 has 7 digits:
     *   bcd[15] = 0x7C (LSD=7, sign=C), bcd[14] = 0x56, bcd[13] = 0x34, bcd[12] = 0x12! */
    int da = bcd370_cvd64(a, 1234567);
    if (da != 7 || a[15] != 0x7Cu || a[14] != 0x56u || a[13] != 0x34u || a[12] != 0x12u) {
        errors++;
    }
    int db = bcd370_cvd64(b, -7654321);
    if (db != 7 || b[15] != 0x1Du || b[14] != 0x32u || b[13] != 0x54u || b[12] != 0x76u) {
        errors++;
    }
    if (bcd370_ap_sp(r, a, b, 16, 0) != 0) errors++;
    rxinteger sum_int = 0;
    if (bcd370_cvb64(r, bcd_count_digits(r, 16), 0, &sum_int) != 0 || sum_int != -6419754) {
        errors++;
    }
    /* 31-digit max S/370 Packed BCD roundtrip: 9999999999999999999999999999999 (all 0x9 nibbles + 0xC) */
    decContext ctx;
    decContextDefault(&ctx, DEC_INIT_BASE);
    ctx.digits = 31;
    ctx.round = DEC_ROUND_HALF_EVEN;
    int d31 = 0;
    int32_t e31 = 0;
    if (!bcd370_try_pack_string(&ctx, "9999999999999999999999999999999", a, &d31, &e31) ||
        d31 != 31 || e31 != 0 || a[0] != 0x99u || a[14] != 0x99u || a[15] != 0x9Cu) {
        errors++;
    }
    return errors;
}

REGISTER_DECIMAL_PLUGIN(rxvm_bcd370_new_decplugin)
