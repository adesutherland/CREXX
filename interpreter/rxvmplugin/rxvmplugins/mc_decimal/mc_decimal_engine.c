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
 * VM-DECIMAL-02b: Finite decimals with 1..18 significant digits
 * (0 .. 10^18 - 1 < 2^60 < 2^62) and normal exponents [-16000, +16000] live
 * directly inline inside struct value (Cache Line 0: dec_fast_coeff,
 * dec_fast_exp, dec_fast_digits, dec_fast_flags) with zero heap sidecar
 * allocation and direct 64-bit / 128-bit integer arithmetic, promoting
 * seamlessly to Mike Cowlishaw's decNumber for >18 digits, extreme exponents,
 * NaN/Infinity, and transcendentals.
 */

#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "platform.h"
#include "rxvmplugin.h"
#include "mc_decimal.h"
#include "decNumber.h"
#include "decNumberLocal.h"

#if defined(__SIZEOF_INT128__)
#define MC_HAS_UINT128 1
typedef __uint128_t mc_u128;
#else
#define MC_HAS_UINT128 0
#endif

#define MC_FAST_MAX_DIGITS 18
#define MC_FAST_MAX_COEFF  999999999999999999ULL /* 10^18 - 1 < 2^60 */
#define MC_FAST_SAFE_EXP   15000                 /* Guard margin inside [-16000, 16000] */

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

#if MC_HAS_UINT128
#define MC_U128_MUL10_19(hi_) (((mc_u128)(hi_)) * ((mc_u128)10000000000000000000ULL))
static const mc_u128 MC_POW10_U128[39] = {
    (mc_u128)1ULL,
    (mc_u128)10ULL,
    (mc_u128)100ULL,
    (mc_u128)1000ULL,
    (mc_u128)10000ULL,
    (mc_u128)100000ULL,
    (mc_u128)1000000ULL,
    (mc_u128)10000000ULL,
    (mc_u128)100000000ULL,
    (mc_u128)1000000000ULL,
    (mc_u128)10000000000ULL,
    (mc_u128)100000000000ULL,
    (mc_u128)1000000000000ULL,
    (mc_u128)10000000000000ULL,
    (mc_u128)100000000000000ULL,
    (mc_u128)1000000000000000ULL,
    (mc_u128)10000000000000000ULL,
    (mc_u128)100000000000000000ULL,
    (mc_u128)1000000000000000000ULL,
    (mc_u128)10000000000000000000ULL,
    MC_U128_MUL10_19(10ULL),
    MC_U128_MUL10_19(100ULL),
    MC_U128_MUL10_19(1000ULL),
    MC_U128_MUL10_19(10000ULL),
    MC_U128_MUL10_19(100000ULL),
    MC_U128_MUL10_19(1000000ULL),
    MC_U128_MUL10_19(10000000ULL),
    MC_U128_MUL10_19(100000000ULL),
    MC_U128_MUL10_19(1000000000ULL),
    MC_U128_MUL10_19(10000000000ULL),
    MC_U128_MUL10_19(100000000000ULL),
    MC_U128_MUL10_19(1000000000000ULL),
    MC_U128_MUL10_19(10000000000000ULL),
    MC_U128_MUL10_19(100000000000000ULL),
    MC_U128_MUL10_19(1000000000000000ULL),
    MC_U128_MUL10_19(10000000000000000ULL),
    MC_U128_MUL10_19(100000000000000000ULL),
    MC_U128_MUL10_19(1000000000000000000ULL),
    MC_U128_MUL10_19(10000000000000000000ULL)
};
#endif

static inline int mc_count_digits_u64(uint64_t x) {
#if defined(__GNUC__) || defined(__clang__)
    static const uint8_t GUESS[64] = {
        1,  1,  1,  1,  2,  2,  2,  3,  3,  3,  4,  4,  4,  4,  5,  5,
        5,  6,  6,  6,  7,  7,  7,  7,  8,  8,  8,  9,  9,  9,  10, 10,
        10, 10, 11, 11, 11, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 15,
        15, 15, 16, 16, 16, 16, 17, 17, 17, 18, 18, 18, 19, 19, 19, 19
    };
    if (x == 0) return 1;
    int bit = 63 - __builtin_clzll(x);
    int g = GUESS[bit];
    return g + (x >= MC_POW10_U64[g] ? 1 : 0);
#else
    int lo = 1, hi = 19;
    if (x < 10ULL) return 1;
    if (x >= MC_POW10_U64[19]) return 20;
    while (lo < hi) {
        int mid = (lo + hi) >> 1;
        if (x >= MC_POW10_U64[mid]) lo = mid + 1;
        else hi = mid;
    }
    return lo;
#endif
}

#if MC_HAS_UINT128
/* Count decimal digits of x in [0, 10^38). */
static inline int mc_count_digits_u128(mc_u128 x) {
    if (x <= (mc_u128)UINT64_MAX) {
        return mc_count_digits_u64((uint64_t)x);
    }
    int lo = 20, hi = 38;
    while (lo < hi) {
        int mid = (lo + hi) >> 1;
        if (x >= MC_POW10_U128[mid]) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}
#endif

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

static inline void EnsureCapacity(decplugin *plugin, value *number, size_t digits) {
    size_t size = getRequiredDecNumberSize(digits);
    number->dec_fast_flags = 0u;
    number->dec_fast_digits = 0u;
    number->dec_fast_exp = 0;
    rxvm_decimal_metadata *header = rxvm_value_decimal_header_from_data(number->decimal_value);
    if (header && size <= header->capacity) {
        header->length = size;
        return;
    }
    if (!plugin->reserve_decimal(number, size))
        RX_PANIC_OOM("reserve mc_decimal sidecar payload", size,
                     "decimal value");
}

static inline void mc_store_fast(value *v, uint64_t coeff, int32_t exp,
                                 int digits, int neg) {
    v->dec_fast_coeff = coeff;
    v->dec_fast_exp = (int16_t)exp;
    v->dec_fast_digits = (uint8_t)digits;
    v->dec_fast_flags = (uint8_t)(RXVM_DEC_FAST_ACTIVE | (neg ? RXVM_DEC_FAST_NEG : 0u));
    if (v->decimal_value) {
        rxvm_decimal_metadata *hdr = rxvm_value_decimal_header_from_data(v->decimal_value);
        if (hdr) hdr->length = 0u;
    }
}

/* Convert inline 62-bit fast decimal into a stack decNumber (DECDPUN == 8). */
static inline void mc_fast_to_decNumber(const value *v, decNumber *dn) {
    uint64_t c = v->dec_fast_coeff;
    dn->digits = (int32_t)v->dec_fast_digits;
    dn->exponent = (int32_t)v->dec_fast_exp;
    dn->bits = (v->dec_fast_flags & RXVM_DEC_FAST_NEG) ? DECNEG : 0;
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
}

/* Read any value (inline fast decimal or heap decNumber) as a const decNumber *. */
static inline const decNumber *mc_get_decNumber(const value *v, decNumber *stack_buf) {
    if (v->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
        mc_fast_to_decNumber(v, stack_buf);
        return stack_buf;
    }
    if (v->decimal_value && rxvm_value_heap_decimal_length(v) != 0u) {
        return (const decNumber *)v->decimal_value;
    }
    decNumberZero(stack_buf);
    stack_buf->bits = DECNAN;
    return stack_buf;
}

/* Store a decNumber inline if finite with <=18 digits and normal exponent,
 * otherwise materialize/reuse the heap decNumber sidecar. */
static inline void mc_store_decNumber(decplugin *plugin, value *v, const decNumber *dn) {
    if (!(dn->bits & DECSPECIAL) &&
        dn->digits >= 1 && dn->digits <= MC_FAST_MAX_DIGITS &&
        dn->exponent >= RXVM_DEC_FAST_EXP_MIN &&
        dn->exponent <= RXVM_DEC_FAST_EXP_MAX) {
        uint64_t coeff = (uint64_t)dn->lsu[0];
        if (dn->digits > 8) {
            coeff += (uint64_t)dn->lsu[1] * 100000000ULL;
            if (dn->digits > 16) {
                coeff += (uint64_t)dn->lsu[2] * 10000000000000000ULL;
            }
        }
        mc_store_fast(v, coeff, dn->exponent, (int)dn->digits,
                      (dn->bits & DECNEG) != 0);
        return;
    }
    EnsureCapacity(plugin, v, (size_t)(dn->digits > 0 ? dn->digits : 1));
    decNumberCopy(v->decimal_value, dn);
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

#if MC_HAS_UINT128
/* Round 128-bit significand c (total_digits in p+1 .. 38) down to p <= 18 digits. */
static inline void mc_round_u128(mc_u128 c, int total_digits, int p, int half_even,
                                 int32_t exp_in, uint64_t *out_c, int *out_d, int32_t *out_e) {
    if (c <= (mc_u128)UINT64_MAX) {
        mc_round_u64((uint64_t)c, total_digits, p, half_even, exp_in, out_c, out_d, out_e);
        return;
    }
    int k = total_digits - p;
    mc_u128 div = MC_POW10_U128[k];
    mc_u128 half = div >> 1;
    uint64_t q = (uint64_t)(c / div);
    mc_u128 r = c - (mc_u128)q * div;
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
#endif

static size_t getDigits(decplugin *plugin) {
    return (size_t)((decContext *)(plugin->base.private_context))->digits;
}

static inline size_t required_string_size_ctx(const decContext *context, const value *number) {
    size_t digits = context->digits > 0 ? (size_t)context->digits : 0u;

    if (number) {
        if (number->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
            if ((size_t)number->dec_fast_digits > digits) {
                digits = (size_t)number->dec_fast_digits;
            }
        } else if (number->decimal_value && rxvm_value_heap_decimal_length(number) != 0u) {
            const decNumber *dn = (const decNumber *)number->decimal_value;
            if (dn->digits > 0 && (size_t)dn->digits > digits) {
                digits = (size_t)dn->digits;
            }
        }
    }
    /* Simple format can expand up to (context->digits - 1) trailing zeros after
     * `digits` coefficient digits (e.g. 25E+8 -> "2500000000", or 34 digits + 33 zeros). */
    return digits > (SIZE_MAX - 16u) / 2u ? SIZE_MAX : digits * 2u + 16u;
}

static size_t getRequiredStringSize(decplugin *plugin, const value *number) {
    return required_string_size_ctx((const decContext *)plugin->base.private_context, number);
}

size_t rxvm_mc_required_string_size(decplugin *plugin, const value *number) {
    const decContext *context = mc_ensure_synced(plugin);
    return required_string_size_ctx(context, number);
}

/* Single-pass 2-digit-LUT DTOS formatter for inline 62-bit fast decimals. */
static size_t mc_fast_to_string_len(decplugin *plugin, const decContext *context,
                                    const value *number, char *string) {
    uint64_t c = number->dec_fast_coeff;
    int32_t exp = (int32_t)number->dec_fast_exp;
    int digits = (int)number->dec_fast_digits;
    int neg = (number->dec_fast_flags & RXVM_DEC_FAST_NEG) != 0u;
    int32_t precision = context->digits;
    char *out = string;

    /* Ultra-hot path: integer exponent == 0 within active precision. */
    if (exp == 0 && digits <= precision) {
        if (neg) *out++ = '-';
        mc_format_u64_digits(out, c, digits);
        out += digits;
        *out = '\0';
        return (size_t)(out - string);
    }

    /* Equivalent of decNumberNormalize(number, number, context):
     * 1) Round to context->digits if stored value came from a wider precision.
     * 2) Strip all trailing zeros (0.00 -> coeff=0, digits=1, exp=0; sign preserved). */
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

    int32_t pre = digits + exp;
    /* Plain fixed-point fractional format (e.g. 123.45, 0.123456, 0.00000123). */
    if (exp < 0 && pre >= -5) {
        char dig[20];
        mc_format_u64_digits(dig, c, digits);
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

    /* Simple integer expansion when 0 < exp <= precision - 1 (e.g. 25E+8 -> "2500000000"). */
    if (exp > 0 && exp <= precision - 1) {
        if (neg) *out++ = '-';
        mc_format_u64_digits(out, c, digits);
        out += digits;
        memset(out, '0', (size_t)exp);
        out += exp;
        *out = '\0';
        return (size_t)(out - string);
    }

    /* Exponential notation (SCIENTIFIC or ENGINEERING). */
    const numeric_context *nc = plugin->num_context;
    numeric_form form = nc ? nc->form : DEFAULT_NUMERIC_FORM;
    case_type casetype = nc ? nc->casetype : DEFAULT_NUMERIC_CASE;
    char dig[20];
    mc_format_u64_digits(dig, c, digits);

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
            /* pre = digits + exponent >= -4 >= -5: decNumberToString directly emits plain fixed-point! */
            decNumberToString(number, buffer);
            return strlen(buffer);
        } else {
            /* 0 < exponent <= precision - 1: emit pure integer digits + `exponent` trailing zeros! */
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

/* Single-scan ASCII parser into inline 62-bit fast decimal for context->digits <= 18.
 * Returns 1 on fast parse success, 0 to fall back to decNumberFromString (for >19 sig digits,
 * extreme exponents, NaN/Inf, or syntax errors). */
static inline int mc_try_fast_parse_value(const decContext *context, const char *str,
                                          value *result) {
    int p = (int)context->digits;
    if (p > MC_FAST_MAX_DIGITS || !str) return 0;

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

    for (;; s++) {
        unsigned int d = (unsigned int)(*s) - (unsigned int)'0';
        if (d <= 9u) {
            has_digit = 1;
            if (seen_dot) frac_digits++;
            if (coeff == 0ULL && d == 0u) {
                continue;
            }
            if (sig_digits >= 19) {
                /* Fall back to decNumberFromString for 20+ significant-digit inputs. */
                return 0;
            }
            coeff = coeff * 10ULL + (uint64_t)d;
            sig_digits++;
            continue;
        }
        if (*s == '.' && !seen_dot) {
            seen_dot = 1;
            continue;
        }
        break;
    }

    if (!has_digit) return 0;

    int32_t exp_val = 0;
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
            if (exp_val <= 20000) {
                exp_val = exp_val * 10 + (int32_t)ed;
            }
            s++;
            ed = (unsigned int)(*s) - (unsigned int)'0';
        } while (ed <= 9u);
        if (*s != '\0') return 0;
        if (exp_val > 20000) return 0;
        if (nege) exp_val = -exp_val;
    }

    if (frac_digits > 20000) return 0;
    int32_t final_exp = exp_val - (int32_t)frac_digits;
    if (final_exp < -MC_FAST_SAFE_EXP || final_exp > MC_FAST_SAFE_EXP) return 0;

    if (coeff == 0ULL) {
        mc_store_fast(result, 0ULL, final_exp, 1, neg);
        return 1;
    }
    if (sig_digits <= p) {
        mc_store_fast(result, coeff, final_exp, sig_digits, neg);
        return 1;
    }
    uint64_t rc;
    int rd;
    int32_t re;
    mc_round_u64(coeff, sig_digits, p, context->round == DEC_ROUND_HALF_EVEN,
                 final_exp, &rc, &rd, &re);
    if (re < -MC_FAST_SAFE_EXP || re > MC_FAST_SAFE_EXP) return 0;
    mc_store_fast(result, rc, re, rd, neg);
    return 1;
}

static void decimalFromString_impl(decplugin *plugin, decContext *context,
                                   value *result, const char *string) {
    if (mc_try_fast_parse_value(context, string, result)) {
        clear_signal_fast(plugin);
        return;
    }
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        decNumber stack_dn;
        decNumberFromString(&stack_dn, string, context);
        mc_store_decNumber(plugin, result, &stack_dn);
        check_signal_fast(plugin, context);
        return;
    }
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberFromString(result->decimal_value, string, context);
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

    if (number->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
        return mc_fast_to_string_len(plugin, context, number, string);
    }

    decNumber *dn;
    size_t len;
    if (number->decimal_value && rxvm_value_heap_decimal_length(number) != 0u) {
        dn = (decNumber *)number->decimal_value;
    } else {
        memcpy(string, "nan", 4);
        return 3u;
    }

    if (decNumberIsInfinite(dn)) {
        if (dn->bits & DECNEG) {
            memcpy(string, "-inf", 5);
            len = 4u;
        } else {
            memcpy(string, "inf", 4);
            len = 3u;
        }
    } else if (decNumberIsNaN(dn)) {
        memcpy(string, "nan", 4);
        len = 3u;
    } else {
        len = decNumberToCREXXString_len(plugin, context, dn, string);
    }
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
    EnsureCapacity(plugin, result, 20u);
    decNumberFromInt64(result->decimal_value, val);
    context->status = 0;
}

static void decimalFromInt(decplugin *plugin, value *result, const rxinteger val) {
    decimalFromInt_impl(plugin, (decContext *)plugin->base.private_context, result, val);
}

void rxvm_mc_from_int(decplugin *plugin, value *result, rxinteger input) {
    decimalFromInt_impl(plugin, mc_ensure_synced(plugin), result, input);
}

static inline void decimalToInt_impl(decplugin *plugin, decContext *context,
                                     const value *number, rxinteger *integer) {
    if (number->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
        uint64_t c = number->dec_fast_coeff;
        int32_t e = (int32_t)number->dec_fast_exp;
        int neg = (number->dec_fast_flags & RXVM_DEC_FAST_NEG) != 0u;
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
            int d = (int)number->dec_fast_digits;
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
            int d = (int)number->dec_fast_digits;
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
    decNumber stack_buf;
    const decNumber *dn = mc_get_decNumber(number, &stack_buf);
    *integer = decNumberToInt64(dn, context);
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
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumber *dn = result->decimal_value;
        decNumberZero(dn);
        dn->bits |= DECNAN;
        clear_signal_fast(plugin);
        return;
    }

    if (isinf(input)) {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumber *dn = result->decimal_value;
        decNumberZero(dn);
        dn->bits |= DECINF;
        if (signbit(input)) dn->bits |= DECNEG;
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
    if (input->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
        uint64_t c = input->dec_fast_coeff;
        int32_t e = (int32_t)input->dec_fast_exp;
        int neg = (input->dec_fast_flags & RXVM_DEC_FAST_NEG) != 0u;
        clear_signal_fast(plugin);
        if (c == 0ULL) {
            *result = neg ? -0.0 : 0.0;
            return;
        }
        /* Exact IEEE-754 double fast path when both significand (<= 2^53) and 10^|e| (<= 10^22) are exact in double. */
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

    char stack_buf[96];
    decNumber fast_dn;
    const decNumber *dn = mc_get_decNumber(input, &fast_dn);

    if (dn->bits & DECNAN) {
        *result = NAN;
        clear_signal_fast(plugin);
        return;
    }

    if (dn->bits & DECINF) {
        *result = (dn->bits & DECNEG) ? -INFINITY : INFINITY;
        clear_signal_fast(plugin);
        return;
    }

    if (decNumberIsZero(dn)) {
        *result = (dn->bits & DECNEG) ? -0.0 : 0.0;
        clear_signal_fast(plugin);
        return;
    }

    size_t bufferSize = required_string_size_ctx(context, input);
    char *buffer = (bufferSize <= sizeof(stack_buf)) ? stack_buf : (char *)malloc(bufferSize);
    if (buffer == NULL) {
        RX_PANIC_OOM("malloc mc_decimal double conversion buffer", bufferSize, "decimal value");
    }

    decNumberToString(dn, buffer);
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
    size_t digits = (size_t)context->digits;
    decNumber *dn = (digits <= DECNUMDIGITS)
        ? local_buf
        : (decNumber *)malloc(getRequiredDecNumberSize(digits));
    if (!dn) {
        RX_PANIC_OOM("malloc mc_decimal literal buffer",
                     getRequiredDecNumberSize(digits), "decimal literal");
    }
    decNumberFromString(dn, lit, context);
    return dn;
}

/* Fast 62-bit inline DADD / DSUB for p = context->digits <= 18.
 * Returns 1 if handled entirely inline, 0 to fall back to decNumber. */
static inline int mc_try_fast_add_sub(decplugin *plugin, const decContext *context,
                                      value *result, const value *op1, const value *op2,
                                      int negate_op2) {
    int p = (int)context->digits;
    if (p > MC_FAST_MAX_DIGITS) return 0;
    if (!((op1->dec_fast_flags & op2->dec_fast_flags) & RXVM_DEC_FAST_ACTIVE)) return 0;

    int32_t e1 = (int32_t)op1->dec_fast_exp;
    int32_t e2 = (int32_t)op2->dec_fast_exp;
    if (e1 < -MC_FAST_SAFE_EXP || e1 > MC_FAST_SAFE_EXP ||
        e2 < -MC_FAST_SAFE_EXP || e2 > MC_FAST_SAFE_EXP) {
        return 0;
    }

    uint64_t c1 = op1->dec_fast_coeff;
    uint64_t c2 = op2->dec_fast_coeff;
    int s1 = (op1->dec_fast_flags & RXVM_DEC_FAST_NEG) != 0u;
    int s2 = ((op2->dec_fast_flags & RXVM_DEC_FAST_NEG) != 0u) ^ negate_op2;
    int half_even = (context->round == DEC_ROUND_HALF_EVEN);

    /* Fast path 1: equal exponents (integers, fixed-point decimals). */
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
                /* x - x == +0 under HALF_EVEN and HALF_UP */
                mc_store_fast(result, 0ULL, e1, 1, 0);
                return 1;
            }
            uint64_t diff;
            int rs;
            if (c1 > c2) { diff = c1 - c2; rs = s1; }
            else         { diff = c2 - c1; rs = s2; }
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

    /* Fast path 2: zero operand with distinct exponents (exact GDA quantum rule). */
    if (c1 == 0ULL || c2 == 0ULL) {
        if (c1 == 0ULL && c2 == 0ULL) {
            clear_signal_fast(plugin);
            mc_store_fast(result, 0ULL, (e1 < e2 ? e1 : e2), 1, (s1 && s2) ? 1 : 0);
            return 1;
        }
        uint64_t c = (c1 != 0ULL) ? c1 : c2;
        int d = (int)((c1 != 0ULL) ? op1->dec_fast_digits : op2->dec_fast_digits);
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

#if MC_HAS_UINT128
    /* Fast path 3: 1 <= |e1 - e2| <= 19 exact 128-bit alignment. */
    int d1 = (int)op1->dec_fast_digits;
    int d2 = (int)op2->dec_fast_digits;
    if (e1 < e2) {
        uint64_t tc = c1; c1 = c2; c2 = tc;
        int32_t te = e1; e1 = e2; e2 = te;
        int ts = s1; s1 = s2; s2 = ts;
        int td = d1; d1 = d2; d2 = td;
    }
    int32_t delta = e1 - e2;
    if (delta <= 19) {
        clear_signal_fast(plugin);
        /* If d1 + delta <= 18, scaled c1 fits in 64 bits too! */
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

        mc_u128 a = (mc_u128)c1 * (mc_u128)MC_POW10_U64[delta];
        mc_u128 b = (mc_u128)c2;
        if (s1 == s2) {
            mc_u128 sum = a + b;
            int d = mc_count_digits_u128(sum);
            if (d <= p) {
                mc_store_fast(result, (uint64_t)sum, e2, d, s1);
            } else {
                uint64_t rc; int rd; int32_t re;
                mc_round_u128(sum, d, p, half_even, e2, &rc, &rd, &re);
                mc_store_fast(result, rc, re, rd, s1);
            }
        } else if (a == b) {
            mc_store_fast(result, 0ULL, e2, 1, 0);
        } else {
            mc_u128 diff = (a > b) ? (a - b) : (b - a);
            int rs = (a > b) ? s1 : s2;
            int d = mc_count_digits_u128(diff);
            if (d <= p) {
                mc_store_fast(result, (uint64_t)diff, e2, d, rs);
            } else {
                uint64_t rc; int rd; int32_t re;
                mc_round_u128(diff, d, p, half_even, e2, &rc, &rd, &re);
                mc_store_fast(result, rc, re, rd, rs);
            }
        }
        return 1;
    }
#endif
    return 0;
}

static void decimalAdd_slow(decplugin *plugin, decContext *context,
                            value *result, const value *op1, const value *op2) {
    decNumber b1, b2, br;
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    if (context->digits <= DECNUMDIGITS) {
        decNumberAdd(&br, lhs, rhs, context);
        mc_store_decNumber(plugin, result, &br);
    } else {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberAdd(result->decimal_value, lhs, rhs, context);
    }
    check_signal_fast(plugin, context);
}

static void decimalSub_slow(decplugin *plugin, decContext *context,
                            value *result, const value *op1, const value *op2) {
    decNumber b1, b2, br;
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    if (context->digits <= DECNUMDIGITS) {
        decNumberSubtract(&br, lhs, rhs, context);
        mc_store_decNumber(plugin, result, &br);
    } else {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberSubtract(result->decimal_value, lhs, rhs, context);
    }
    check_signal_fast(plugin, context);
}

static void decimalAdd(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    if (mc_try_fast_add_sub(plugin, context, result, op1, op2, 0)) return;
    decimalAdd_slow(plugin, context, result, op1, op2);
}

void rxvm_mc_add(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    if (mc_try_fast_add_sub(plugin, context, result, op1, op2, 0)) return;
    decimalAdd_slow(plugin, context, result, op1, op2);
}

void rxvm_mc_add_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_fast_parse_value(context, lit, &lit_val) &&
            mc_try_fast_add_sub(plugin, context, result, op1, &lit_val, 0)) {
            return;
        }
        decNumber lit_dn, b1, br;
        decNumberFromString(&lit_dn, lit, context);
        const decNumber *lhs = mc_get_decNumber(op1, &b1);
        decNumberAdd(&br, lhs, &lit_dn, context);
        mc_store_decNumber(plugin, result, &br);
        check_signal_fast(plugin, context);
        return;
    }
    decNumber lit_buf, b1;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberAdd(result->decimal_value, lhs, rhs, context);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

static void decimalSub(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    if (mc_try_fast_add_sub(plugin, context, result, op1, op2, 1)) return;
    decimalSub_slow(plugin, context, result, op1, op2);
}

void rxvm_mc_sub(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    if (mc_try_fast_add_sub(plugin, context, result, op1, op2, 1)) return;
    decimalSub_slow(plugin, context, result, op1, op2);
}

void rxvm_mc_sub_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_fast_parse_value(context, lit, &lit_val) &&
            mc_try_fast_add_sub(plugin, context, result, op1, &lit_val, 1)) {
            return;
        }
        decNumber lit_dn, b1, br;
        decNumberFromString(&lit_dn, lit, context);
        const decNumber *lhs = mc_get_decNumber(op1, &b1);
        decNumberSubtract(&br, lhs, &lit_dn, context);
        mc_store_decNumber(plugin, result, &br);
        check_signal_fast(plugin, context);
        return;
    }
    decNumber lit_buf, b1;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberSubtract(result->decimal_value, lhs, rhs, context);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

void rxvm_mc_rsub_lit(decplugin *plugin, value *result, const char *lit, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_fast_parse_value(context, lit, &lit_val) &&
            mc_try_fast_add_sub(plugin, context, result, &lit_val, op2, 1)) {
            return;
        }
        decNumber lit_dn, b2, br;
        decNumberFromString(&lit_dn, lit, context);
        const decNumber *rhs = mc_get_decNumber(op2, &b2);
        decNumberSubtract(&br, &lit_dn, rhs, context);
        mc_store_decNumber(plugin, result, &br);
        check_signal_fast(plugin, context);
        return;
    }
    decNumber lit_buf, b2;
    decNumber *lhs = mc_parse_literal(context, lit, &lit_buf);
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberSubtract(result->decimal_value, lhs, rhs, context);
    if (lhs != &lit_buf) free(lhs);
    check_signal_fast(plugin, context);
}

/* Fast 62-bit / 128-bit inline DMULT for p = context->digits <= 18. */
static inline int mc_try_fast_mul(decplugin *plugin, const decContext *context,
                                  value *result, const value *op1, const value *op2) {
    int p = (int)context->digits;
    if (p > MC_FAST_MAX_DIGITS) return 0;
    if (!((op1->dec_fast_flags & op2->dec_fast_flags) & RXVM_DEC_FAST_ACTIVE)) return 0;

    int32_t e1 = (int32_t)op1->dec_fast_exp;
    int32_t e2 = (int32_t)op2->dec_fast_exp;
    int32_t e = e1 + e2;
    if (e < -MC_FAST_SAFE_EXP || e > MC_FAST_SAFE_EXP) return 0;

    uint64_t c1 = op1->dec_fast_coeff;
    uint64_t c2 = op2->dec_fast_coeff;
    int s = ((op1->dec_fast_flags ^ op2->dec_fast_flags) & RXVM_DEC_FAST_NEG) != 0u;
    int half_even = (context->round == DEC_ROUND_HALF_EVEN);

    if (c1 == 0ULL || c2 == 0ULL) {
        clear_signal_fast(plugin);
        mc_store_fast(result, 0ULL, e, 1, s);
        return 1;
    }

    int d1 = (int)op1->dec_fast_digits;
    int d2 = (int)op2->dec_fast_digits;
    if (d1 + d2 <= 19) {
        /* 64-bit hardware multiply covers 100% of Classic REXX (9x9 <= 18 digits)! */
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

#if MC_HAS_UINT128
    /* 128-bit hardware multiply covers Common REXX (18x18 <= 36 digits)! */
    clear_signal_fast(plugin);
    mc_u128 prod = (mc_u128)c1 * (mc_u128)c2;
    int d = d1 + d2 - (prod < MC_POW10_U128[d1 + d2 - 1] ? 1 : 0);
    uint64_t rc; int rd; int32_t re;
    mc_round_u128(prod, d, p, half_even, e, &rc, &rd, &re);
    mc_store_fast(result, rc, re, rd, s);
    return 1;
#else
    return 0;
#endif
}

static void decimalMul_slow(decplugin *plugin, decContext *context,
                            value *result, const value *op1, const value *op2) {
    decNumber b1, b2, br;
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    if (context->digits <= DECNUMDIGITS) {
        decNumberMultiply(&br, lhs, rhs, context);
        mc_store_decNumber(plugin, result, &br);
    } else {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberMultiply(result->decimal_value, lhs, rhs, context);
    }
    check_signal_fast(plugin, context);
}

static void decimalMul(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    if (mc_try_fast_mul(plugin, context, result, op1, op2)) return;
    decimalMul_slow(plugin, context, result, op1, op2);
}

void rxvm_mc_mul(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    if (mc_try_fast_mul(plugin, context, result, op1, op2)) return;
    decimalMul_slow(plugin, context, result, op1, op2);
}

void rxvm_mc_mul_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_fast_parse_value(context, lit, &lit_val) &&
            mc_try_fast_mul(plugin, context, result, op1, &lit_val)) {
            return;
        }
        decNumber lit_dn, b1, br;
        decNumberFromString(&lit_dn, lit, context);
        const decNumber *lhs = mc_get_decNumber(op1, &b1);
        decNumberMultiply(&br, lhs, &lit_dn, context);
        mc_store_decNumber(plugin, result, &br);
        check_signal_fast(plugin, context);
        return;
    }
    decNumber lit_buf, b1;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberMultiply(result->decimal_value, lhs, rhs, context);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

/* Fast 62-bit / 128-bit inline DDIV for p = context->digits <= 18. */
static inline int mc_try_fast_div(decplugin *plugin, const decContext *context,
                                  value *result, const value *op1, const value *op2) {
    int p = (int)context->digits;
    if (p > MC_FAST_MAX_DIGITS) return 0;
    if (!((op1->dec_fast_flags & op2->dec_fast_flags) & RXVM_DEC_FAST_ACTIVE)) return 0;

    uint64_t c2 = op2->dec_fast_coeff;
    if (c2 == 0ULL) return 0; /* Let decNumberDivide raise exact Division_by_zero / Invalid_operation */

    int32_t e1 = (int32_t)op1->dec_fast_exp;
    int32_t e2 = (int32_t)op2->dec_fast_exp;
    int32_t ideal_exp = e1 - e2;
    if (ideal_exp < -MC_FAST_SAFE_EXP || ideal_exp > MC_FAST_SAFE_EXP) return 0;

    uint64_t c1 = op1->dec_fast_coeff;
    int s = ((op1->dec_fast_flags ^ op2->dec_fast_flags) & RXVM_DEC_FAST_NEG) != 0u;
    if (c1 == 0ULL) {
        clear_signal_fast(plugin);
        mc_store_fast(result, 0ULL, ideal_exp, 1, s);
        return 1;
    }

    int d1 = (int)op1->dec_fast_digits;
    int d2 = (int)op2->dec_fast_digits;
    int shift = p - d1 + d2;
    if (shift < 0) {
        /* Only possible when d1 - d2 > p (wide caller operand into narrow context). */
        return 0;
    }

    int half_even = (context->round == DEC_ROUND_HALF_EVEN);
    uint64_t q;
    int exact = 0;
    int32_t exp = ideal_exp - shift;

    if (p + d2 <= 19 && shift <= 19) {
        /* Pure 64-bit hardware udiv covers 100% of Classic REXX (DIGITS 9: p+d2 <= 18)! */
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
                uint64_t r2 = r0 << 1; /* Safe: r0 < c2 < 10^18 < 2^60 */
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
    }
#if MC_HAS_UINT128
    else if (shift <= 36) {
        mc_u128 n0 = (mc_u128)c1 * MC_POW10_U128[shift];
        uint64_t q0 = (uint64_t)(n0 / (mc_u128)c2);
        uint64_t r0 = (uint64_t)(n0 - (mc_u128)q0 * (mc_u128)c2);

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
    }
#endif
    else {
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

static void decimalDiv_slow(decplugin *plugin, decContext *context,
                            value *result, const value *op1, const value *op2) {
    decNumber b1, b2, br;
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    if (context->digits <= DECNUMDIGITS) {
        decNumberDivide(&br, lhs, rhs, context);
        mc_store_decNumber(plugin, result, &br);
    } else {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberDivide(result->decimal_value, lhs, rhs, context);
    }
    check_signal_fast(plugin, context);
}

static void decimalDiv(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    if (mc_try_fast_div(plugin, context, result, op1, op2)) return;
    decimalDiv_slow(plugin, context, result, op1, op2);
}

void rxvm_mc_div(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    if (mc_try_fast_div(plugin, context, result, op1, op2)) return;
    decimalDiv_slow(plugin, context, result, op1, op2);
}

void rxvm_mc_div_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_fast_parse_value(context, lit, &lit_val) &&
            mc_try_fast_div(plugin, context, result, op1, &lit_val)) {
            return;
        }
        decNumber lit_dn, b1, br;
        decNumberFromString(&lit_dn, lit, context);
        const decNumber *lhs = mc_get_decNumber(op1, &b1);
        decNumberDivide(&br, lhs, &lit_dn, context);
        mc_store_decNumber(plugin, result, &br);
        check_signal_fast(plugin, context);
        return;
    }
    decNumber lit_buf, b1;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberDivide(result->decimal_value, lhs, rhs, context);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

void rxvm_mc_rdiv_lit(decplugin *plugin, value *result, const char *lit, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        value lit_val = {0};
        if (mc_try_fast_parse_value(context, lit, &lit_val) &&
            mc_try_fast_div(plugin, context, result, &lit_val, op2)) {
            return;
        }
        decNumber lit_dn, b2, br;
        decNumberFromString(&lit_dn, lit, context);
        const decNumber *rhs = mc_get_decNumber(op2, &b2);
        decNumberDivide(&br, &lit_dn, rhs, context);
        mc_store_decNumber(plugin, result, &br);
        check_signal_fast(plugin, context);
        return;
    }
    decNumber lit_buf, b2;
    decNumber *lhs = mc_parse_literal(context, lit, &lit_buf);
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberDivide(result->decimal_value, lhs, rhs, context);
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
    value exponent = {0}, accumulator = {0}, quotient = {0}, residue = {0};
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
    EnsureCapacity(plugin, &exponent,
                   (size_t)(power->digits > work.digits ? power->digits : work.digits));
    EnsureCapacity(plugin, &accumulator, (size_t)work.digits);
    EnsureCapacity(plugin, &quotient, (size_t)work.digits);
    EnsureCapacity(plugin, &residue, (size_t)work.digits);
    decNumberCopy(exponent.decimal_value, power);
    ((decNumber *)exponent.decimal_value)->bits &= ~DECNEG;
    decNumberFromInt32(&two, 2);
    while (!decNumberIsZero((decNumber *)exponent.decimal_value)) {
        decNumberRemainder(residue.decimal_value, exponent.decimal_value, &two, &work);
        bits[count++] = !decNumberIsZero((decNumber *)residue.decimal_value);
        decNumberDivideInteger(quotient.decimal_value, exponent.decimal_value, &two, &work);
        decNumberCopy(exponent.decimal_value, quotient.decimal_value);
    }
    decNumberFromInt32(accumulator.decimal_value, 1);
    while (count) {
        if (bits[--count]) decNumberMultiply(accumulator.decimal_value,
                                             accumulator.decimal_value, base, &work);
        if (work.status & DEC_Errors) break;
        if (count) decNumberMultiply(accumulator.decimal_value,
                                     accumulator.decimal_value, accumulator.decimal_value, &work);
        if (work.status & DEC_Errors) break;
    }
    if (!(work.status & DEC_Errors) && invert) {
        decNumberFromInt32(&one, 1);
        decNumberDivide(accumulator.decimal_value, &one, accumulator.decimal_value, &work);
    }
    context->status |= work.status & DEC_Errors;
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberPlus(result->decimal_value, accumulator.decimal_value, context);
    if (context->digits <= MC_FAST_MAX_DIGITS) {
        decNumber tmp;
        decNumberCopy(&tmp, result->decimal_value);
        mc_store_decNumber(plugin, result, &tmp);
    }
    plugin->release_value_storage(&exponent);
    plugin->release_value_storage(&accumulator);
    plugin->release_value_storage(&quotient);
    plugin->release_value_storage(&residue);
    free(bits);
    check_signal_fast(plugin, context);
}

static void decimalPow_dn(decplugin *plugin, decContext *context, value *result,
                          const decNumber *base, const decNumber *exponent) {
    if (plugin->num_context && plugin->num_context->standard == NUMERIC_STANDARD_CLASSIC) {
        decNumber one, comparison;
        if (!classic_power_whole(exponent)) {
            context->status |= DEC_Invalid_operation;
            EnsureCapacity(plugin, result, (size_t)context->digits);
            decNumberZero(result->decimal_value);
            ((decNumber *)result->decimal_value)->bits |= DECNAN;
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
    if (context->digits <= DECNUMDIGITS) {
        decNumber br;
        decNumberPower(&br, base, exponent, context);
        mc_store_decNumber(plugin, result, &br);
    } else {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberPower(result->decimal_value, base, exponent, context);
    }
    check_signal_fast(plugin, context);
}

static void decimalPow(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    decNumber b1, b2;
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    decimalPow_dn(plugin, context, result, lhs, rhs);
}

void rxvm_mc_pow(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber b1, b2;
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    decimalPow_dn(plugin, context, result, lhs, rhs);
}

void rxvm_mc_pow_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf, b1;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    if (context->status & DEC_Errors) {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberZero(result->decimal_value);
        ((decNumber *)result->decimal_value)->bits |= DECNAN;
        if (rhs != &lit_buf) free(rhs);
        check_signal_fast(plugin, context);
        return;
    }
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    decimalPow_dn(plugin, context, result, lhs, rhs);
    if (rhs != &lit_buf) free(rhs);
}

void rxvm_mc_rpow_lit(decplugin *plugin, value *result, const char *lit, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf, b2;
    decNumber *lhs = mc_parse_literal(context, lit, &lit_buf);
    if (context->status & DEC_Errors) {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberZero(result->decimal_value);
        ((decNumber *)result->decimal_value)->bits |= DECNAN;
        if (lhs != &lit_buf) free(lhs);
        check_signal_fast(plugin, context);
        return;
    }
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    decimalPow_dn(plugin, context, result, lhs, rhs);
    if (lhs != &lit_buf) free(lhs);
}

static inline void decimalNeg_impl(decplugin *plugin, decContext *context,
                                   value *result, const value *op1) {
    int p = (int)context->digits;
    if (p <= MC_FAST_MAX_DIGITS && (op1->dec_fast_flags & RXVM_DEC_FAST_ACTIVE)) {
        int32_t e = (int32_t)op1->dec_fast_exp;
        if (e >= -MC_FAST_SAFE_EXP && e <= MC_FAST_SAFE_EXP) {
            uint64_t c = op1->dec_fast_coeff;
            int d = (int)op1->dec_fast_digits;
            int neg = (op1->dec_fast_flags & RXVM_DEC_FAST_NEG) != 0u;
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
    decNumber b1, br;
    const decNumber *src = mc_get_decNumber(op1, &b1);
    if (context->digits <= DECNUMDIGITS) {
        decNumberMinus(&br, src, context);
        mc_store_decNumber(plugin, result, &br);
    } else {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberMinus(result->decimal_value, src, context);
    }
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

static decNumber *comparisonNumber(size_t digits, decNumber *local) {
    if (digits <= DECNUMDIGITS) return local;
    decNumber *number = (decNumber *)malloc(getRequiredDecNumberSize(digits));
    if (!number) {
        RX_PANIC_OOM("malloc mc_decimal comparison value",
                     getRequiredDecNumberSize(digits), "decimal comparison value");
    }
    return number;
}

static inline int dec_compare_result_to_int(const decNumber *result) {
    if (result->bits & DECSPECIAL) return 0;
    if (result->lsu[0] == 0) return 0;
    return (result->bits & DECNEG) ? -1 : 1;
}

/* O(1) 64-bit comparison of two inline fast decimals (valid when FUZZ == 0). */
static inline int mc_fast_compare_values(const value *op1, const value *op2) {
    uint64_t c1 = op1->dec_fast_coeff;
    uint64_t c2 = op2->dec_fast_coeff;
    if (c1 == 0ULL && c2 == 0ULL) return 0;
    int s1 = (op1->dec_fast_flags & RXVM_DEC_FAST_NEG) != 0u;
    int s2 = (op2->dec_fast_flags & RXVM_DEC_FAST_NEG) != 0u;
    if (c1 == 0ULL) return s2 ? 1 : -1;
    if (c2 == 0ULL) return s1 ? -1 : 1;
    if (s1 != s2) return s1 ? -1 : 1;

    int32_t e1 = (int32_t)op1->dec_fast_exp;
    int32_t e2 = (int32_t)op2->dec_fast_exp;
    int d1 = (int)op1->dec_fast_digits;
    int d2 = (int)op2->dec_fast_digits;

    /* Note: GDA comparison narrows operands > context->digits? No, FUZZ==0
     * decimalCompareNumbers calls decNumberCompareSignal directly, which
     * compares stored values when DECSUBSET == 0! */
    int32_t ae1 = e1 + d1;
    int32_t ae2 = e2 + d2;
    int mag_cmp;
    if (ae1 != ae2) {
        mag_cmp = (ae1 > ae2) ? 1 : -1;
    } else if (e1 == e2) {
        mag_cmp = (c1 > c2) ? 1 : (c1 < c2 ? -1 : 0);
    } else if (e1 > e2) {
        /* ae1 == ae2 => e1 - e2 == d2 - d1 <= 17, so c1 * 10^(e1-e2) < 10^18! */
        uint64_t sc1 = c1 * MC_POW10_U64[e1 - e2];
        mag_cmp = (sc1 > c2) ? 1 : (sc1 < c2 ? -1 : 0);
    } else {
        uint64_t sc2 = c2 * MC_POW10_U64[e2 - e1];
        mag_cmp = (c1 > sc2) ? 1 : (c1 < sc2 ? -1 : 0);
    }
    return s1 ? -mag_cmp : mag_cmp;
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
    decNumber *left = comparisonNumber(comparison_digits, &left_buffer);
    decNumber *right = comparisonNumber(comparison_digits, &right_buffer);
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
    if ((!nc || nc->fuzz <= 0) &&
        ((op1->dec_fast_flags & op2->dec_fast_flags) & RXVM_DEC_FAST_ACTIVE)) {
        clear_signal_fast(plugin);
        return mc_fast_compare_values(op1, op2);
    }
    decNumber b1, b2;
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    const decNumber *rhs = mc_get_decNumber(op2, &b2);
    return decimalCompareNumbers(plugin, context, lhs, rhs);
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
    if ((!nc || nc->fuzz <= 0) &&
        context->digits <= MC_FAST_MAX_DIGITS &&
        (op1->dec_fast_flags & RXVM_DEC_FAST_ACTIVE)) {
        value lit_val = {0};
        if (mc_try_fast_parse_value(context, op2, &lit_val)) {
            clear_signal_fast(plugin);
            return mc_fast_compare_values(op1, &lit_val);
        }
        decNumber lit_dn, b1;
        decNumberFromString(&lit_dn, op2, context);
        const decNumber *lhs = mc_get_decNumber(op1, &b1);
        return decimalCompareNumbers(plugin, context, lhs, &lit_dn);
    }
    decNumber buffer, b1;
    decNumber *op2dn = mc_parse_literal(context, op2, &buffer);
    const decNumber *lhs = mc_get_decNumber(op1, &b1);
    int cmp = decimalCompareNumbers(plugin, context, lhs, op2dn);
    if (op2dn != &buffer) {
        free(op2dn);
    }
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

static void trim_numeric_trailing_zeros(char *str, char *end_ptr) {
    if (end_ptr <= str)
        return;

    char *dot = strchr(str, '.');
    if (!dot)
        return;

    char *end = end_ptr - 1;
    while (end > dot && *end == '0') {
        *end = '\0';
        end--;
    }
    if (end == dot) {
        *end = '\0';
    }
}

static void decimalExtract(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal) {
    if (decimal->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
        uint64_t c = decimal->dec_fast_coeff;
        if (c == 0ULL) {
            memcpy(coefficient, "0", 2);
            *exponent = 0;
            return;
        }
        int d = (int)decimal->dec_fast_digits;
        *exponent = (rxinteger)((int32_t)decimal->dec_fast_exp + d - 1);
        while (d > 1) {
            uint64_t q = c / 10ULL;
            if (q * 10ULL != c) break;
            c = q;
            d--;
        }
        char *out = coefficient;
        if (decimal->dec_fast_flags & RXVM_DEC_FAST_NEG) *out++ = '-';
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

    const Unit *up;
    char *c = coefficient;
    uInt u, pow;
    Int cut;
    decNumber fast_buf;
    (void)plugin;

    const decNumber *dn = mc_get_decNumber(decimal, &fast_buf);
    if (decNumberIsNaN(dn)) {
        memcpy(coefficient, "nan", 4);
        *exponent = 0;
        return;
    }
    if (decNumberIsInfinite(dn)) {
        if (dn->bits & DECNEG) {
            memcpy(coefficient, "-inf", 5);
        } else {
            memcpy(coefficient, "inf", 4);
        }
        *exponent = 0;
        return;
    }

    if (decNumberIsZero(dn) || dn->digits == 0) {
        memcpy(coefficient, "0", 2);
        *exponent = 0;
        return;
    }

    *exponent = dn->exponent + dn->digits - 1;

    if (dn->bits & DECNEG) *c++ = '-';

    up = dn->lsu + D2U(dn->digits) - 1;
    cut = MSUDIGITS(dn->digits) - 1;
    u = *up;
    TODIGIT(u, cut, c, pow);
    c++;
    cut--;

    if (dn->digits > 1) {
        *c++ = '.';
    }

    for (; cut >= 0; c++, cut--) {
        TODIGIT(u, cut, c, pow);
    }

    cut = DECDPUN - 1;
    up--;
    for (; up >= dn->lsu; up--) {
        u = *up;
        for (; cut >= 0; c++, cut--) {
            TODIGIT(u, cut, c, pow);
        }
        cut = DECDPUN - 1;
    }
    *c = '\0';

    trim_numeric_trailing_zeros(coefficient, c);
}

void rxvm_mc_extract(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal) {
    (void)mc_ensure_synced(plugin);
    decimalExtract(plugin, coefficient, exponent, decimal);
}

static int decimalIsZero(decplugin *plugin, const value *number) {
    clear_signal_fast(plugin);
    if (number->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
        return number->dec_fast_coeff == 0ULL;
    }
    decNumber stack_buf;
    const decNumber *dn = mc_get_decNumber(number, &stack_buf);
    return decNumberIsZero(dn);
}

int rxvm_mc_is_zero(decplugin *plugin, const value *number) {
    clear_signal_fast(plugin);
    if (number->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
        return number->dec_fast_coeff == 0ULL;
    }
    decNumber stack_buf;
    const decNumber *dn = mc_get_decNumber(number, &stack_buf);
    return decNumberIsZero(dn);
}

static void decimalTruncate(decplugin *plugin, value *result, const value *op1) {
    decContext *context = (decContext *)(plugin->base.private_context);
    decNumber b1, br;
    const decNumber *src = mc_get_decNumber(op1, &b1);
    enum rounding rounding_value = decContextGetRounding(context);
    decContextSetRounding(context, DEC_ROUND_DOWN);
    if (context->digits <= DECNUMDIGITS) {
        decNumberToIntegralValue(&br, src, context);
        mc_store_decNumber(plugin, result, &br);
    } else {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberToIntegralValue(result->decimal_value, src, context);
    }
    decContextSetRounding(context, rounding_value);
    check_signal_fast(plugin, context);
}

static void decimalRound(decplugin *plugin, value *result, const value *op1) {
    decContext *context = (decContext *)(plugin->base.private_context);
    decNumber b1, br;
    const decNumber *src = mc_get_decNumber(op1, &b1);
    if (context->digits <= DECNUMDIGITS) {
        decNumberToIntegralValue(&br, src, context);
        mc_store_decNumber(plugin, result, &br);
    } else {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberToIntegralValue(result->decimal_value, src, context);
    }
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
    plugin->base.version = "Plugin:0.1 Library:3.64";
    plugin->base.description = "Decimal Plugin using Mike Cowlishaw's decNumber library";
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
