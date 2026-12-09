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
 * IEEE 754-2008 64-Bit / 128-Bit Decimal Floating-Point Backend (`hw_dfp128`).
 *
 * Three-tier IEEE 754-2008 DFP representation in `struct value` (sizeof(value) == 168 unchanged):
 *   - Tier 1 (Inline Cache-Line-0 IEEE 754-2008 `Decimal64`, 8 bytes, 1..16 digits, |exp| <= 365):
 *     Stored directly inside `v->dec_fast_coeff` (`decDouble` / `_Decimal64` 64-bit DPD datum),
 *     `v->dec_fast_exp`, `v->dec_fast_digits`, and `v->dec_fast_flags` (`RXVM_DEC_FAST_ACTIVE`)
 *     with zero heap/slab allocation. Widens in O(1) via `decDoubleToWider` to 16-byte `Decimal128`.
 *   - Tier 2 (16-Byte IEEE 754-2008 `Decimal128`, 1..34 digits, |exp| <= 6100, ±Inf, qNaN):
 *     Stored in `v->decimal_value` (`dfp128_quad_box`, 16-byte `decQuad` / `_Decimal128` datum).
 *     Executes native C `_Decimal128` hardware DFP instructions on IBM z/Architecture (`s390x`),
 *     IBM POWER (`powerpc64` POWER6..POWER10), and C23/GNU `_Decimal128` DPD compilers, and
 *     executes IEEE 754-2008 128-bit DPD `decQuad` on hosts without compiler `_Decimal128`
 *     (such as AppleClang macOS), with provably single-rounded rerounding for `p < 34`.
 *   - Tier 3 (Arbitrary-Precision Promotion, > 34 digits or |exp| > 6100):
 *     Promotes losslessly via `decimal128ToNumber` / `decimal128FromNumber` to `decNumber`
 *     so arbitrary-precision REXX (`NUMERIC DIGITS 50`, `100`, `240+`, `DPOW`, `FUZZ > 0`)
 *     retains full ANSI X3.274 / cREXX semantics.
 */

#define RXVM_PLUGIN dfp128number

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "rxvmplugin.h"
#include "dfp128_decimal.h"
#include "decNumber.h"
#include "decNumberLocal.h"
#include "decQuad.h"
#include "decDouble.h"
#include "decimal128.h"

/* Detect native compiler `_Decimal128` support (z/Arch DFP, POWER DFP, GCC BID/DPD). */
#if !defined(DFP128_FORCE_SOFTWARE_DPD) && \
    (defined(__STDC_IEC_60559_DFP__) || defined(__DECIMAL_DPD_FORMAT__) || \
     defined(__DECIMAL_BID_FORMAT__) || (defined(__s390x__) && defined(__DFP__)) || \
     (defined(__powerpc64__) && defined(_ARCH_PWR6)))
#define DFP128_HAS_NATIVE_DFP 1
#if defined(__DECIMAL_DPD_FORMAT__) || (defined(__s390x__) && defined(__DFP__)) || \
    (defined(__powerpc64__) && defined(_ARCH_PWR6))
#define DFP128_NATIVE_IS_DPD 1
#else
#define DFP128_NATIVE_IS_DPD 0
#endif
#else
#define DFP128_HAS_NATIVE_DFP 0
#define DFP128_NATIVE_IS_DPD  0
#endif

#define DFP128_FAST64_MAX_DIGITS  16
#define DFP128_FAST64_SAFE_EXP    365
#define DFP128_QUAD_MAX_DIGITS    34
#define DFP128_QUAD_SAFE_EXP      6100

#define DFP128_KIND_QUAD16        0xD1u
#define DFP128_KIND_DECNUMBER     0xD2u

typedef struct dfp128_quad_box {
    uint8_t  kind;     /* DFP128_KIND_QUAD16 */
    uint8_t  reserved1;
    uint16_t reserved2;
    int32_t  reserved3;
    decQuad  dq;       /* 16-byte IEEE 754-2008 Decimal128 datum */
} dfp128_quad_box;

typedef struct dfp128_dn_box {
    uint8_t   kind;    /* DFP128_KIND_DECNUMBER */
    uint8_t   reserved[7];
    decNumber dn;
} dfp128_dn_box;

typedef struct dfp128_view {
    uint8_t  is_quad;  /* 1 if represented as 16-byte IEEE 754-2008 decQuad */
    uint8_t  valid;    /* 0 if uninitialized -> NaN */
    decQuad  dq;
    const decNumber *dn_ptr;
} dfp128_view;

typedef struct dfp128_private_context {
    decContext ctx;
    decContext dq_ctx; /* Synchronized IEEE 754-2008 Decimal128 context (34 digits) */
    decContext dd_ctx; /* Synchronized IEEE 754-2008 Decimal64 context (16 digits) */
    int32_t synced_digits;
    int synced_standard;
    char signal_buffer[128];
} dfp128_private_context;

/* -------------------------------------------------------------------------
 * Context & Storage Helpers
 * ------------------------------------------------------------------------- */

static inline dfp128_private_context *dfp128_ensure_synced(decplugin *plugin) {
    dfp128_private_context *priv = (dfp128_private_context *)plugin->base.private_context;
    const numeric_context *nc = plugin->num_context;
    int32_t d = nc ? (int32_t)nc->digits : DEFAULT_NUMERIC_DIGITS;
    int std = nc ? (int)nc->standard : NUMERIC_STANDARD_COMMON;

    if (priv->synced_digits != d || priv->synced_standard != std) {
        priv->ctx.digits = d;
        priv->synced_digits = d;
        priv->synced_standard = std;
        enum rounding rmode = (std == NUMERIC_STANDARD_COMMON)
            ? DEC_ROUND_HALF_EVEN : DEC_ROUND_HALF_UP;
        priv->ctx.clamp = (std == NUMERIC_STANDARD_COMMON) ? 1 : 0;
        priv->ctx.round = rmode;
        priv->dq_ctx.round = rmode;
        priv->dd_ctx.round = rmode;
    }
    return priv;
}

static void dfp128_syncNumericContext(decplugin *plugin) {
    (void)dfp128_ensure_synced(plugin);
}

static inline void dfp128_clear_signal(decplugin *plugin) {
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
}

static void dfp128_check_signal(decplugin *plugin, decContext *dec_context) {
    uint32_t status = dec_context->status;
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    if (status) {
        if (status & DEC_Errors) {
            dfp128_private_context *priv = (dfp128_private_context *)plugin->base.private_context;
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
                     "dfp128: %s", decContextStatusToString(dec_context));
            plugin->base.signal_string = priv->signal_buffer;
        }
        dec_context->status = 0;
    }
}

static inline size_t dfp128_decNumber_bytes(size_t digits) {
    if (digits <= DECNUMDIGITS) return sizeof(decNumber);
    size_t units = (digits + DECDPUN - 1u) / DECDPUN;
    return sizeof(decNumber) + (units - DECNUMUNITS) * sizeof(decNumberUnit);
}

static inline decNumber *dfp128_alloc_dn(size_t digits, decNumber *stack_buf) {
    if (digits <= DECNUMDIGITS) return stack_buf;
    size_t bytes = dfp128_decNumber_bytes(digits);
    decNumber *dn = (decNumber *)malloc(bytes);
    if (!dn) RX_PANIC_OOM("malloc dfp128 temporary decNumber", bytes, "decimal value");
    return dn;
}

/* Store a 16-byte IEEE 754-2008 `decQuad`: narrows to 8-byte Cache-Line-0 `decDouble`
 * whenever finite with `digits <= 16` and `|exp| <= 365`, otherwise stores 16-byte `decQuad`. */
static void dfp128_store_quad(decplugin *plugin, dfp128_private_context *priv,
                              value *v, const decQuad *dq) {
    if (decQuadIsFinite(dq)) {
        uint32_t d = decQuadDigits(dq);
        int32_t exp = decQuadGetExponent(dq);
        if (d <= DFP128_FAST64_MAX_DIGITS &&
            exp >= -DFP128_FAST64_SAFE_EXP && exp <= DFP128_FAST64_SAFE_EXP) {
            decDouble dd;
            priv->dd_ctx.status = 0;
            decDoubleFromWider(&dd, dq, &priv->dd_ctx);
            if (priv->dd_ctx.status == 0) {
                uint64_t raw64 = 0ULL;
                memcpy(&raw64, &dd, 8u);
                int neg = decQuadIsSigned(dq) != 0u;
                v->dec_fast_coeff = raw64;
                v->dec_fast_exp = (int16_t)exp;
                v->dec_fast_digits = (uint8_t)d;
                v->dec_fast_flags = (uint8_t)(RXVM_DEC_FAST_ACTIVE | (neg ? RXVM_DEC_FAST_NEG : 0u));
                if (v->decimal_value) {
                    rxvm_decimal_metadata *hdr = rxvm_value_decimal_header_from_data(v->decimal_value);
                    if (hdr) hdr->length = 0u;
                }
                return;
            }
            priv->dd_ctx.status = 0;
        }
    }

    v->dec_fast_flags = 0u;
    v->dec_fast_digits = 0u;
    v->dec_fast_exp = 0;
    dfp128_quad_box *box = (dfp128_quad_box *)plugin->reserve_decimal(v, sizeof(dfp128_quad_box));
    if (!box) RX_PANIC_OOM("reserve dfp128 16-byte Decimal128", sizeof(dfp128_quad_box), "decimal value");
    box->kind = DFP128_KIND_QUAD16;
    box->reserved1 = 0u;
    box->reserved2 = 0u;
    box->reserved3 = 0;
    box->dq = *dq;
}

static void dfp128_store_decNumber(decplugin *plugin, dfp128_private_context *priv,
                                   value *v, const decNumber *dn) {
    /* Store in IEEE 754-2008 Decimal64/Decimal128 whenever lossless (`<= 34` digits, safe exp). */
    if ((dn->bits & DECSPECIAL) ||
        (dn->digits >= 1 && dn->digits <= DFP128_QUAD_MAX_DIGITS &&
         dn->exponent >= -DFP128_QUAD_SAFE_EXP && dn->exponent <= DFP128_QUAD_SAFE_EXP)) {
        /* Skip signaling NaN in decQuad store if needed, or preserve qNaN/Inf cleanly. */
        if (!(dn->bits & DECSNAN)) {
            decQuad dq;
            priv->dq_ctx.status = 0;
            decimal128FromNumber((decimal128 *)&dq, dn, &priv->dq_ctx);
            if (priv->dq_ctx.status == 0) {
                dfp128_store_quad(plugin, priv, v, &dq);
                return;
            }
            priv->dq_ctx.status = 0;
        }
    }

    v->dec_fast_flags = 0u;
    v->dec_fast_digits = 0u;
    v->dec_fast_exp = 0;
    size_t dn_bytes = dfp128_decNumber_bytes(dn->digits > 0 ? (size_t)dn->digits : 1u);
    size_t total = offsetof(dfp128_dn_box, dn) + dn_bytes;
    dfp128_dn_box *box = (dfp128_dn_box *)plugin->reserve_decimal(v, total);
    if (!box) RX_PANIC_OOM("reserve dfp128 promoted decNumber", total, "decimal value");
    box->kind = DFP128_KIND_DECNUMBER;
    memset(box->reserved, 0, sizeof(box->reserved));
    memcpy(&box->dn, dn, dn_bytes);
}

static inline void dfp128_unpack(const value *v, dfp128_view *out) {
    if (v->dec_fast_flags & RXVM_DEC_FAST_ACTIVE) {
        decDouble dd;
        memcpy(&dd, &v->dec_fast_coeff, 8u);
        decDoubleToWider(&dd, &out->dq);
        out->is_quad = 1u;
        out->valid = 1u;
        out->dn_ptr = NULL;
        return;
    }
    size_t len = rxvm_value_heap_decimal_length(v);
    if (v->decimal_value && len >= sizeof(dfp128_quad_box)) {
        const uint8_t *raw = (const uint8_t *)v->decimal_value;
        if (raw[0] == DFP128_KIND_QUAD16) {
            const dfp128_quad_box *box = (const dfp128_quad_box *)v->decimal_value;
            out->dq = box->dq;
            out->is_quad = 1u;
            out->valid = 1u;
            out->dn_ptr = NULL;
            return;
        }
    }
    if (v->decimal_value && len >= offsetof(dfp128_dn_box, dn) + sizeof(decNumber)) {
        const uint8_t *raw = (const uint8_t *)v->decimal_value;
        if (raw[0] == DFP128_KIND_DECNUMBER) {
            const dfp128_dn_box *box = (const dfp128_dn_box *)v->decimal_value;
            out->is_quad = 0u;
            out->valid = 1u;
            out->dn_ptr = &box->dn;
            return;
        }
    }
    out->is_quad = 0u;
    out->valid = 0u;
    out->dn_ptr = NULL;
}

static decNumber *dfp128_view_to_dn(const dfp128_view *view, decNumber *stack_buf) {
    if (!view->valid) {
        decNumberZero(stack_buf);
        stack_buf->bits = DECNAN;
        return stack_buf;
    }
    if (view->is_quad) {
        decimal128ToNumber((const decimal128 *)&view->dq, stack_buf);
        return stack_buf;
    }
    size_t d = view->dn_ptr->digits > 0 ? (size_t)view->dn_ptr->digits : 1u;
    decNumber *dn = dfp128_alloc_dn(d, stack_buf);
    memcpy(dn, view->dn_ptr, dfp128_decNumber_bytes(d));
    return dn;
}

static decNumber *dfp128_get_dn(const value *v, decNumber *stack_buf) {
    dfp128_view view;
    dfp128_unpack(v, &view);
    return dfp128_view_to_dn(&view, stack_buf);
}

/* -------------------------------------------------------------------------
 * Single-Rounded Reround of 34-Digit IEEE `Decimal128` Result to `p <= 34`
 * ------------------------------------------------------------------------- */

/*
 * Commit a finite 16-byte `decQuad` result produced with status `dq_status` under
 * active REXX precision `p <= 34`.
 *   - `p == 34`: already rounded once at IEEE Decimal128 precision!
 *   - `p < 34` and `!(dq_status & DEC_Inexact)`: `qres` is 100% exact, so rerounding
 *     `qres` to `p` digits is provably single-rounded!
 *   - `p <= 32` and `(dq_status & DEC_Inexact)`: checks the `34 - p >= 2` tail BCD
 *     digits; accepts whenever strictly outside the double-rounding tie window
 *     (`00..0`, `49..9`, `50..0`, `99..9`), and returns 0 on the `< 0.04%` tie window
 *     so the caller resolves the tie exactly in `decNumber`.
 *   - `is_div == 1`: strips trailing zeros down to `ideal_exp` when the quotient is exact.
 */
static int dfp128_commit_quad_result(decplugin *plugin, dfp128_private_context *priv,
                                     value *result, const decQuad *qres,
                                     uint32_t dq_status, int p,
                                     int is_div, int32_t ideal_exp) {
    if (dq_status & (DEC_Errors | DEC_Subnormal | DEC_Clamped)) return 0;
    if (!decQuadIsFinite(qres)) return 0;

    int32_t qexp = decQuadGetExponent(qres);
    if (qexp < -DFP128_QUAD_SAFE_EXP || qexp > DFP128_QUAD_SAFE_EXP) return 0;

    uint32_t qdigits = decQuadDigits(qres);
    int inexact = (dq_status & DEC_Inexact) != 0u;

    if (decQuadIsZero(qres)) {
        if (inexact) return 0; /* Underflow to zero */
        dfp128_clear_signal(plugin);
        dfp128_store_quad(plugin, priv, result, qres);
        return 1;
    }

    if (!inexact && (int)qdigits <= p) {
        if (is_div && qexp < ideal_exp) {
            uint8_t bcd34[DECQUAD_Pmax];
            int32_t exp_unp = 0;
            int32_t sign = decQuadToBCD(qres, &exp_unp, bcd34);
            int lead = DECQUAD_Pmax - (int)qdigits;
            int cur_d = (int)qdigits;
            while (exp_unp < ideal_exp && cur_d > 1 && bcd34[DECQUAD_Pmax - 1] == 0u) {
                memmove(bcd34 + 1, bcd34, DECQUAD_Pmax - 1);
                bcd34[0] = 0u;
                lead++;
                cur_d--;
                exp_unp++;
            }
            (void)lead;
            decQuad stripped;
            decQuadFromBCD(&stripped, exp_unp, bcd34, sign);
            dfp128_clear_signal(plugin);
            dfp128_store_quad(plugin, priv, result, &stripped);
            return 1;
        }
        dfp128_clear_signal(plugin);
        dfp128_store_quad(plugin, priv, result, qres);
        return 1;
    }

    if (p == DFP128_QUAD_MAX_DIGITS) {
        if (is_div && !inexact && qexp < ideal_exp) {
            /* Strip trailing zeros up to ideal_exp when exact at 34 digits. */
            uint8_t bcd34[DECQUAD_Pmax];
            int32_t exp_unp = 0;
            int32_t sign = decQuadToBCD(qres, &exp_unp, bcd34);
            int cur_d = (int)qdigits;
            while (exp_unp < ideal_exp && cur_d > 1 && bcd34[DECQUAD_Pmax - 1] == 0u) {
                memmove(bcd34 + 1, bcd34, DECQUAD_Pmax - 1);
                bcd34[0] = 0u;
                cur_d--;
                exp_unp++;
            }
            decQuad stripped;
            decQuadFromBCD(&stripped, exp_unp, bcd34, sign);
            dfp128_clear_signal(plugin);
            dfp128_store_quad(plugin, priv, result, &stripped);
            return 1;
        }
        dfp128_clear_signal(plugin);
        dfp128_store_quad(plugin, priv, result, qres);
        return 1;
    }

    /* `p < 34` and (`qdigits > p` or `inexact`): reround `bcd34` to `p` digits. */
    if (inexact && (p > 32 || (int)qdigits < DECQUAD_Pmax)) {
        return 0;
    }

    uint8_t bcd34[DECQUAD_Pmax];
    int32_t exp_unp = 0;
    int32_t sign = decQuadToBCD(qres, &exp_unp, bcd34);
    int start = DECQUAD_Pmax - (int)qdigits; /* Index of MSD in bcd34[0..33] */
    int guard_idx = start + p;               /* First dropped digit */
    int drop = (int)qdigits - p;
    uint8_t g = bcd34[guard_idx];

    int tail_all_zero = 1;
    int tail_all_nine = 1;
    for (int i = guard_idx + 1; i < DECQUAD_Pmax; ++i) {
        if (bcd34[i] != 0u) tail_all_zero = 0;
        if (bcd34[i] != 9u) tail_all_nine = 0;
    }

    if (inexact) {
        /* Reject the 4 boundary patterns where 34-digit rounding could cross 0 or 0.5. */
        if ((g == 0u && tail_all_zero) ||
            (g == 4u && tail_all_nine) ||
            (g == 5u && tail_all_zero) ||
            (g == 9u && tail_all_nine)) {
            return 0;
        }
    }

    int half_even = (priv->ctx.round == DEC_ROUND_HALF_EVEN);
    int sticky = !tail_all_zero || inexact;
    uint8_t lsd = bcd34[guard_idx - 1];
    int rup = half_even
        ? (g > 5u || (g == 5u && (sticky || (lsd & 1u) != 0u)))
        : (g >= 5u);

    uint8_t out_bcd[DECQUAD_Pmax];
    memset(out_bcd, 0, sizeof(out_bcd));
    int out_start = DECQUAD_Pmax - p;
    memcpy(out_bcd + out_start, bcd34 + start, (size_t)p);
    int32_t out_exp = exp_unp + drop;

    if (rup) {
        int carry = 1;
        for (int i = DECQUAD_Pmax - 1; i >= out_start && carry; --i) {
            uint8_t s = (uint8_t)(out_bcd[i] + 1u);
            if (s >= 10u) {
                out_bcd[i] = 0u;
            } else {
                out_bcd[i] = s;
                carry = 0;
            }
        }
        if (carry) {
            memset(out_bcd + out_start, 0, (size_t)p);
            out_bcd[out_start] = 1u;
            out_exp++;
        }
    }

    if (is_div && !inexact && g == 0u && tail_all_zero && out_exp < ideal_exp) {
        int cur_d = p;
        while (out_exp < ideal_exp && cur_d > 1 && out_bcd[DECQUAD_Pmax - 1] == 0u) {
            memmove(out_bcd + 1, out_bcd, DECQUAD_Pmax - 1);
            out_bcd[0] = 0u;
            cur_d--;
            out_exp++;
        }
    }

    if (out_exp < -DFP128_QUAD_SAFE_EXP || out_exp > DFP128_QUAD_SAFE_EXP) return 0;

    decQuad rounded;
    decQuadFromBCD(&rounded, out_exp, out_bcd, sign);
    dfp128_clear_signal(plugin);
    dfp128_store_quad(plugin, priv, result, &rounded);
    return 1;
}

/* -------------------------------------------------------------------------
 * ABI-3 `decplugin` Operations
 * ------------------------------------------------------------------------- */

static size_t dfp128_getDigits(decplugin *plugin) {
    return (size_t)dfp128_ensure_synced(plugin)->ctx.digits;
}

static size_t dfp128_getRequiredStringSize(decplugin *plugin, const value *number) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    size_t digits = priv->ctx.digits > 0 ? (size_t)priv->ctx.digits : 0u;
    if (number) {
        dfp128_view v;
        dfp128_unpack(number, &v);
        if (v.valid) {
            size_t vd = v.is_quad ? (size_t)decQuadDigits(&v.dq) : (size_t)v.dn_ptr->digits;
            if (vd > digits) digits = vd;
        }
    }
    return digits > (SIZE_MAX - 16u) / 2u ? SIZE_MAX : digits * 2u + 16u;
}

static void dfp128_decimalFromString(decplugin *plugin, value *result, const char *string) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    int p = (int)priv->ctx.digits;
    if (string && p >= 1 && p <= DFP128_QUAD_MAX_DIGITS) {
        /* Fast check: parse directly into `decQuad` when exact (`<= 34` digits, no status). */
        decQuad dq;
        priv->dq_ctx.status = 0;
        decQuadFromString(&dq, string, &priv->dq_ctx);
        if (priv->dq_ctx.status == 0 && decQuadIsFinite(&dq) &&
            (int)decQuadDigits(&dq) <= p) {
            int32_t qexp = decQuadGetExponent(&dq);
            if (qexp >= -DFP128_QUAD_SAFE_EXP && qexp <= DFP128_QUAD_SAFE_EXP) {
                dfp128_clear_signal(plugin);
                dfp128_store_quad(plugin, priv, result, &dq);
                return;
            }
        }
        priv->dq_ctx.status = 0;
    }

    decNumber stack_dn;
    size_t req = priv->ctx.digits > 0 ? (size_t)priv->ctx.digits : 1u;
    decNumber *dn = dfp128_alloc_dn(req, &stack_dn);
    decNumberFromString(dn, string, &priv->ctx);
    dfp128_store_decNumber(plugin, priv, result, dn);
    if (dn != &stack_dn) free(dn);
    dfp128_check_signal(plugin, &priv->ctx);
}

static void dfp128_dn_to_rexx_string(decplugin *plugin, decContext *context,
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

static void dfp128_decimalToString(decplugin *plugin, const value *number, char *string) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    dfp128_clear_signal(plugin);
    dfp128_view v;
    dfp128_unpack(number, &v);
    if (!v.valid) {
        memcpy(string, "nan", 4u);
        return;
    }
    if (v.is_quad) {
        if (decQuadIsNaN(&v.dq)) {
            memcpy(string, "nan", 4u);
            return;
        }
        if (decQuadIsInfinite(&v.dq)) {
            if (decQuadIsSigned(&v.dq)) memcpy(string, "-inf", 5u);
            else memcpy(string, "inf", 4u);
            return;
        }
        if (decQuadIsZero(&v.dq)) {
            if (decQuadIsSigned(&v.dq)) memcpy(string, "-0", 3u);
            else memcpy(string, "0", 2u);
            return;
        }
        int32_t qexp = decQuadGetExponent(&v.dq);
        int qd = (int)decQuadDigits(&v.dq);
        if (qexp == 0 && qd <= (int)priv->ctx.digits) {
            decQuadToString(&v.dq, string);
            return;
        }
    }

    decNumber stack_dn;
    decNumber *dn = dfp128_view_to_dn(&v, &stack_dn);
    if (dn->bits & DECINF) {
        if (dn->bits & DECNEG) memcpy(string, "-inf", 5u);
        else memcpy(string, "inf", 4u);
    } else if (dn->bits & (DECNAN | DECSNAN)) {
        memcpy(string, "nan", 4u);
    } else {
        dfp128_dn_to_rexx_string(plugin, &priv->ctx, dn, string);
    }
    if (dn != &stack_dn) free(dn);
    priv->ctx.status = 0;
    dfp128_clear_signal(plugin);
}

static void dfp128_decimalFromInt(decplugin *plugin, value *result, const rxinteger val) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    priv->ctx.status = 0;
    dfp128_clear_signal(plugin);

    if (val >= INT32_MIN && val <= INT32_MAX) {
        decDouble dd;
        decDoubleFromInt32(&dd, (int32_t)val);
        uint64_t raw64 = 0ULL;
        memcpy(&raw64, &dd, 8u);
        result->dec_fast_coeff = raw64;
        result->dec_fast_exp = 0;
        result->dec_fast_digits = (uint8_t)decDoubleDigits(&dd);
        result->dec_fast_flags = (uint8_t)(RXVM_DEC_FAST_ACTIVE | (val < 0 ? RXVM_DEC_FAST_NEG : 0u));
        if (result->decimal_value) {
            rxvm_decimal_metadata *hdr = rxvm_value_decimal_header_from_data(result->decimal_value);
            if (hdr) hdr->length = 0u;
        }
        return;
    }

    int neg = val < 0;
    uint64_t mag = neg ? (0ULL - (uint64_t)val) : (uint64_t)val;
    uint8_t bcd34[DECQUAD_Pmax];
    memset(bcd34, 0, sizeof(bcd34));
    int pos = DECQUAD_Pmax - 1;
    while (mag > 0ULL) {
        uint64_t q = mag / 10ULL;
        bcd34[pos--] = (uint8_t)(mag - q * 10ULL);
        mag = q;
    }
    decQuad dq;
    decQuadFromBCD(&dq, 0, bcd34, neg ? DECFLOAT_Sign : 0);
    dfp128_store_quad(plugin, priv, result, &dq);
}

static void dfp128_decimalToInt(decplugin *plugin, const value *input, rxinteger *result) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    decNumber stack_dn;
    decNumber *dn = dfp128_get_dn(input, &stack_dn);
    *result = decNumberToInt64(dn, &priv->ctx);
    if (dn != &stack_dn) free(dn);
    dfp128_check_signal(plugin, &priv->ctx);
}

static void dfp128_decimalFromDouble(decplugin *plugin, value *result, const double input) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    if (isnan(input)) {
        decNumber dn;
        decNumberZero(&dn);
        dn.bits = DECNAN;
        dfp128_store_decNumber(plugin, priv, result, &dn);
        dfp128_clear_signal(plugin);
        return;
    }
    if (isinf(input)) {
        decNumber dn;
        decNumberZero(&dn);
        dn.bits = (uint8_t)(DECINF | (signbit(input) ? DECNEG : 0u));
        dfp128_store_decNumber(plugin, priv, result, &dn);
        dfp128_clear_signal(plugin);
        return;
    }
    if (input == 0.0) {
        decQuad dq;
        decQuadZero(&dq);
        if (signbit(input)) {
            decQuad nq;
            decQuadCopyNegate(&nq, &dq);
            dq = nq;
        }
        dfp128_store_quad(plugin, priv, result, &dq);
        dfp128_clear_signal(plugin);
        return;
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "%.16g", input);
    dfp128_decimalFromString(plugin, result, buf);
}

static void dfp128_decimalToDouble(decplugin *plugin, const value *input, double *result) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    dfp128_view v;
    dfp128_unpack(input, &v);
    if (!v.valid) {
        *result = NAN;
        dfp128_clear_signal(plugin);
        return;
    }
    if (v.is_quad) {
        if (decQuadIsNaN(&v.dq)) {
            *result = NAN;
            dfp128_clear_signal(plugin);
            return;
        }
        if (decQuadIsInfinite(&v.dq)) {
            *result = decQuadIsSigned(&v.dq) ? -INFINITY : INFINITY;
            dfp128_clear_signal(plugin);
            return;
        }
        if (decQuadIsZero(&v.dq)) {
            *result = decQuadIsSigned(&v.dq) ? -0.0 : 0.0;
            dfp128_clear_signal(plugin);
            return;
        }
        char qbuf[DECQUAD_String];
        decQuadToString(&v.dq, qbuf);
        *result = strtod(qbuf, NULL);
        dfp128_clear_signal(plugin);
        return;
    }

    if (v.dn_ptr->bits & (DECNAN | DECSNAN)) {
        *result = NAN;
        dfp128_clear_signal(plugin);
        return;
    }
    if (v.dn_ptr->bits & DECINF) {
        *result = (v.dn_ptr->bits & DECNEG) ? -INFINITY : INFINITY;
        dfp128_clear_signal(plugin);
        return;
    }
    decNumber stack_dn;
    decNumber *dn = dfp128_view_to_dn(&v, &stack_dn);
    char stack_buf[128];
    size_t bsz = dfp128_getRequiredStringSize(plugin, input);
    char *buf = (bsz <= sizeof(stack_buf)) ? stack_buf : (char *)malloc(bsz);
    if (!buf) {
        if (dn != &stack_dn) free(dn);
        RX_PANIC_OOM("malloc dfp128 double buffer", bsz, "decimal value");
    }
    decNumberToString(dn, buf);
    if (dn != &stack_dn) free(dn);
    *result = strtod(buf, NULL);
    if (buf != stack_buf) free(buf);
    dfp128_check_signal(plugin, &priv->ctx);
}

static void dfp128_decimalAdd(decplugin *plugin, value *result, const value *op1, const value *op2) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    dfp128_view v1, v2;
    dfp128_unpack(op1, &v1);
    dfp128_unpack(op2, &v2);
    int p = (int)priv->ctx.digits;

    if (v1.valid && v2.valid && v1.is_quad && v2.is_quad &&
        p >= 1 && p <= DFP128_QUAD_MAX_DIGITS &&
        decQuadIsFinite(&v1.dq) && decQuadIsFinite(&v2.dq)) {
#if DFP128_HAS_NATIVE_DFP && DFP128_NATIVE_IS_DPD
        if (p == DFP128_QUAD_MAX_DIGITS && priv->ctx.round == DEC_ROUND_HALF_EVEN) {
            int32_t e1 = decQuadGetExponent(&v1.dq);
            int32_t e2 = decQuadGetExponent(&v2.dq);
            if (e1 >= -6000 && e1 <= 6000 && e2 >= -6000 && e2 <= 6000) {
                _Decimal128 da, db, dr;
                memcpy(&da, &v1.dq, 16u);
                memcpy(&db, &v2.dq, 16u);
                dr = da + db;
                decQuad qhw;
                memcpy(&qhw, &dr, 16u);
                dfp128_clear_signal(plugin);
                dfp128_store_quad(plugin, priv, result, &qhw);
                return;
            }
        }
#endif
        decQuad qres;
        priv->dq_ctx.status = 0;
        decQuadAdd(&qres, &v1.dq, &v2.dq, &priv->dq_ctx);
        uint32_t st = priv->dq_ctx.status;
        priv->dq_ctx.status = 0;
        if (dfp128_commit_quad_result(plugin, priv, result, &qres, st, p, 0, 0)) {
            return;
        }
    }

    decNumber b1, b2, br;
    decNumber *lhs = dfp128_view_to_dn(&v1, &b1);
    decNumber *rhs = dfp128_view_to_dn(&v2, &b2);
    size_t req = priv->ctx.digits > 0 ? (size_t)priv->ctx.digits : 1u;
    decNumber *res = dfp128_alloc_dn(req, &br);
    decNumberAdd(res, lhs, rhs, &priv->ctx);
    dfp128_store_decNumber(plugin, priv, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    dfp128_check_signal(plugin, &priv->ctx);
}

static void dfp128_decimalSub(decplugin *plugin, value *result, const value *op1, const value *op2) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    dfp128_view v1, v2;
    dfp128_unpack(op1, &v1);
    dfp128_unpack(op2, &v2);
    int p = (int)priv->ctx.digits;

    if (v1.valid && v2.valid && v1.is_quad && v2.is_quad &&
        p >= 1 && p <= DFP128_QUAD_MAX_DIGITS &&
        decQuadIsFinite(&v1.dq) && decQuadIsFinite(&v2.dq)) {
#if DFP128_HAS_NATIVE_DFP && DFP128_NATIVE_IS_DPD
        if (p == DFP128_QUAD_MAX_DIGITS && priv->ctx.round == DEC_ROUND_HALF_EVEN) {
            int32_t e1 = decQuadGetExponent(&v1.dq);
            int32_t e2 = decQuadGetExponent(&v2.dq);
            if (e1 >= -6000 && e1 <= 6000 && e2 >= -6000 && e2 <= 6000) {
                _Decimal128 da, db, dr;
                memcpy(&da, &v1.dq, 16u);
                memcpy(&db, &v2.dq, 16u);
                dr = da - db;
                decQuad qhw;
                memcpy(&qhw, &dr, 16u);
                dfp128_clear_signal(plugin);
                dfp128_store_quad(plugin, priv, result, &qhw);
                return;
            }
        }
#endif
        decQuad qres;
        priv->dq_ctx.status = 0;
        decQuadSubtract(&qres, &v1.dq, &v2.dq, &priv->dq_ctx);
        uint32_t st = priv->dq_ctx.status;
        priv->dq_ctx.status = 0;
        if (dfp128_commit_quad_result(plugin, priv, result, &qres, st, p, 0, 0)) {
            return;
        }
    }

    decNumber b1, b2, br;
    decNumber *lhs = dfp128_view_to_dn(&v1, &b1);
    decNumber *rhs = dfp128_view_to_dn(&v2, &b2);
    size_t req = priv->ctx.digits > 0 ? (size_t)priv->ctx.digits : 1u;
    decNumber *res = dfp128_alloc_dn(req, &br);
    decNumberSubtract(res, lhs, rhs, &priv->ctx);
    dfp128_store_decNumber(plugin, priv, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    dfp128_check_signal(plugin, &priv->ctx);
}

static void dfp128_decimalMul(decplugin *plugin, value *result, const value *op1, const value *op2) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    dfp128_view v1, v2;
    dfp128_unpack(op1, &v1);
    dfp128_unpack(op2, &v2);
    int p = (int)priv->ctx.digits;

    if (v1.valid && v2.valid && v1.is_quad && v2.is_quad &&
        p >= 1 && p <= DFP128_QUAD_MAX_DIGITS &&
        decQuadIsFinite(&v1.dq) && decQuadIsFinite(&v2.dq)) {
#if DFP128_HAS_NATIVE_DFP && DFP128_NATIVE_IS_DPD
        if (p == DFP128_QUAD_MAX_DIGITS && priv->ctx.round == DEC_ROUND_HALF_EVEN) {
            int32_t e1 = decQuadGetExponent(&v1.dq);
            int32_t e2 = decQuadGetExponent(&v2.dq);
            if (e1 + e2 >= -6000 && e1 + e2 <= 6000) {
                _Decimal128 da, db, dr;
                memcpy(&da, &v1.dq, 16u);
                memcpy(&db, &v2.dq, 16u);
                dr = da * db;
                decQuad qhw;
                memcpy(&qhw, &dr, 16u);
                dfp128_clear_signal(plugin);
                dfp128_store_quad(plugin, priv, result, &qhw);
                return;
            }
        }
#endif
        decQuad qres;
        priv->dq_ctx.status = 0;
        decQuadMultiply(&qres, &v1.dq, &v2.dq, &priv->dq_ctx);
        uint32_t st = priv->dq_ctx.status;
        priv->dq_ctx.status = 0;
        if (dfp128_commit_quad_result(plugin, priv, result, &qres, st, p, 0, 0)) {
            return;
        }
    }

    decNumber b1, b2, br;
    decNumber *lhs = dfp128_view_to_dn(&v1, &b1);
    decNumber *rhs = dfp128_view_to_dn(&v2, &b2);
    size_t req = priv->ctx.digits > 0 ? (size_t)priv->ctx.digits : 1u;
    decNumber *res = dfp128_alloc_dn(req, &br);
    decNumberMultiply(res, lhs, rhs, &priv->ctx);
    dfp128_store_decNumber(plugin, priv, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    dfp128_check_signal(plugin, &priv->ctx);
}

static void dfp128_decimalDiv(decplugin *plugin, value *result, const value *op1, const value *op2) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    dfp128_view v1, v2;
    dfp128_unpack(op1, &v1);
    dfp128_unpack(op2, &v2);
    int p = (int)priv->ctx.digits;

    if (v1.valid && v2.valid && v1.is_quad && v2.is_quad &&
        p >= 1 && p <= DFP128_QUAD_MAX_DIGITS &&
        decQuadIsFinite(&v1.dq) && decQuadIsFinite(&v2.dq) &&
        !decQuadIsZero(&v2.dq)) {
        int32_t ideal_exp = decQuadGetExponent(&v1.dq) - decQuadGetExponent(&v2.dq);
        decQuad qres;
        priv->dq_ctx.status = 0;
        decQuadDivide(&qres, &v1.dq, &v2.dq, &priv->dq_ctx);
        uint32_t st = priv->dq_ctx.status;
        priv->dq_ctx.status = 0;
        if (dfp128_commit_quad_result(plugin, priv, result, &qres, st, p, 1, ideal_exp)) {
            return;
        }
    }

    decNumber b1, b2, br;
    decNumber *lhs = dfp128_view_to_dn(&v1, &b1);
    decNumber *rhs = dfp128_view_to_dn(&v2, &b2);
    size_t req = priv->ctx.digits > 0 ? (size_t)priv->ctx.digits : 1u;
    decNumber *res = dfp128_alloc_dn(req, &br);
    decNumberDivide(res, lhs, rhs, &priv->ctx);
    dfp128_store_decNumber(plugin, priv, result, res);
    if (res != &br) free(res);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    dfp128_check_signal(plugin, &priv->ctx);
}

static int dfp128_classic_power_whole(const decNumber *number) {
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

static int dfp128_classic_power_odd(const decNumber *number) {
    int shift;
    uInt val;
    if (number->exponent > 0 || decNumberIsZero(number)) return 0;
    shift = -number->exponent;
    val = number->lsu[shift / DECDPUN];
    shift %= DECDPUN;
    while (shift--) val /= 10u;
    return (int)(val % 2u);
}

static void dfp128_classic_large_power(decplugin *plugin, dfp128_private_context *priv,
                                       value *result, const decNumber *base, const decNumber *power) {
    decContext *context = &priv->ctx;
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
        dfp128_decimalFromInt(plugin, result, 0);
        dfp128_check_signal(plugin, context);
        return;
    }
    work.digits = context->digits + length + 1;
    work.status = 0;
    capacity = (size_t)length * 4u + 1u;
    bits = (unsigned char *)malloc(capacity);
    if (!bits) RX_PANIC_OOM("dfp128 classic power bits", capacity, "whole exponent");

    size_t exp_cap = (size_t)(power->digits > work.digits ? power->digits : work.digits);
    size_t work_cap = (size_t)work.digits;
    size_t out_cap = (size_t)(context->digits > 0 ? context->digits : 1);
    decNumber *exponent = dfp128_alloc_dn(exp_cap, &exp_sb);
    decNumber *accumulator = dfp128_alloc_dn(work_cap, &acc_sb);
    decNumber *quotient = dfp128_alloc_dn(work_cap, &quot_sb);
    decNumber *residue = dfp128_alloc_dn(work_cap, &res_sb);
    decNumber *out_dn = dfp128_alloc_dn(out_cap, &out_sb);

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
    dfp128_store_decNumber(plugin, priv, result, out_dn);

    if (out_dn != &out_sb) free(out_dn);
    if (residue != &res_sb) free(residue);
    if (quotient != &quot_sb) free(quotient);
    if (accumulator != &acc_sb) free(accumulator);
    if (exponent != &exp_sb) free(exponent);
    free(bits);
    dfp128_check_signal(plugin, context);
}

static void dfp128_decimalPow(decplugin *plugin, value *result, const value *op1, const value *op2) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    decContext *context = &priv->ctx;
    decNumber b1, b2;
    decNumber *base = dfp128_get_dn(op1, &b1);
    decNumber *exponent = dfp128_get_dn(op2, &b2);

    if (plugin->num_context && plugin->num_context->standard == NUMERIC_STANDARD_CLASSIC) {
        decNumber one, comparison;
        if (!dfp128_classic_power_whole(exponent)) {
            context->status |= DEC_Invalid_operation;
            decNumber nan_dn;
            decNumberZero(&nan_dn);
            nan_dn.bits = DECNAN;
            dfp128_store_decNumber(plugin, priv, result, &nan_dn);
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            dfp128_check_signal(plugin, context);
            return;
        }
        decNumberFromInt32(&one, 1);
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsZero(exponent) || decNumberIsZero(&comparison)) {
            dfp128_decimalFromInt(plugin, result, 1);
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            dfp128_check_signal(plugin, context);
            return;
        }
        if (decNumberIsZero(base)) {
            dfp128_decimalFromInt(plugin, result, 0);
            if (decNumberIsNegative(exponent)) context->status |= DEC_Division_by_zero;
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            dfp128_check_signal(plugin, context);
            return;
        }
        decNumberFromInt32(&one, -1);
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsZero(&comparison)) {
            dfp128_decimalFromInt(plugin, result, dfp128_classic_power_odd(exponent) ? -1 : 1);
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            dfp128_check_signal(plugin, context);
            return;
        }
        if (exponent->digits + exponent->exponent > 9) {
            dfp128_classic_large_power(plugin, priv, result, base, exponent);
            if (exponent != &b2) free(exponent);
            if (base != &b1) free(base);
            return;
        }
    }

    decNumber br;
    size_t req = context->digits > 0 ? (size_t)context->digits : 1u;
    decNumber *res = dfp128_alloc_dn(req, &br);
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
    dfp128_store_decNumber(plugin, priv, result, res);
    if (res != &br) free(res);
    if (exponent != &b2) free(exponent);
    if (base != &b1) free(base);
    dfp128_check_signal(plugin, context);
}

static void dfp128_decimalNeg(decplugin *plugin, value *result, const value *op1) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    dfp128_view v;
    dfp128_unpack(op1, &v);
    int p = (int)priv->ctx.digits;
    if (v.valid && v.is_quad && p >= 1 && p <= DFP128_QUAD_MAX_DIGITS &&
        decQuadIsFinite(&v.dq)) {
        decQuad qres;
        priv->dq_ctx.status = 0;
        decQuadMinus(&qres, &v.dq, &priv->dq_ctx);
        uint32_t st = priv->dq_ctx.status;
        priv->dq_ctx.status = 0;
        if (dfp128_commit_quad_result(plugin, priv, result, &qres, st, p, 0, 0)) {
            return;
        }
    }

    decNumber b1, br;
    decNumber *src = dfp128_view_to_dn(&v, &b1);
    size_t req = priv->ctx.digits > 0 ? (size_t)priv->ctx.digits : 1u;
    decNumber *res = dfp128_alloc_dn(req, &br);
    decNumberMinus(res, src, &priv->ctx);
    dfp128_store_decNumber(plugin, priv, result, res);
    if (res != &br) free(res);
    if (src != &b1) free(src);
    dfp128_check_signal(plugin, &priv->ctx);
}

static int dfp128_compare_dn(decplugin *plugin, decContext *context,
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
        decNumber *l = dfp128_alloc_dn(cmp_d, &lb);
        decNumber *r = dfp128_alloc_dn(cmp_d, &rb);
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
    dfp128_check_signal(plugin, context);
    return cmp;
}

static int dfp128_decimalCompare(decplugin *plugin, const value *op1, const value *op2) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    const numeric_context *nc = plugin->num_context;
    dfp128_view v1, v2;
    dfp128_unpack(op1, &v1);
    dfp128_unpack(op2, &v2);

    if ((!nc || nc->fuzz <= 0) && v1.valid && v2.valid && v1.is_quad && v2.is_quad &&
        !decQuadIsNaN(&v1.dq) && !decQuadIsNaN(&v2.dq)) {
#if DFP128_HAS_NATIVE_DFP && DFP128_NATIVE_IS_DPD
        _Decimal128 da, db;
        memcpy(&da, &v1.dq, 16u);
        memcpy(&db, &v2.dq, 16u);
        dfp128_clear_signal(plugin);
        return (da > db) ? 1 : (da < db ? -1 : 0);
#else
        decQuad qcmp;
        priv->dq_ctx.status = 0;
        decQuadCompare(&qcmp, &v1.dq, &v2.dq, &priv->dq_ctx);
        if (priv->dq_ctx.status == 0) {
            dfp128_clear_signal(plugin);
            if (decQuadIsZero(&qcmp)) return 0;
            return decQuadIsSigned(&qcmp) ? -1 : 1;
        }
        priv->dq_ctx.status = 0;
#endif
    }

    decNumber b1, b2;
    decNumber *lhs = dfp128_view_to_dn(&v1, &b1);
    decNumber *rhs = dfp128_view_to_dn(&v2, &b2);
    int cmp = dfp128_compare_dn(plugin, &priv->ctx, lhs, rhs);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    return cmp;
}

static int dfp128_decimalCompareString(decplugin *plugin, const value *op1, const char *op2) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    const numeric_context *nc = plugin->num_context;
    dfp128_view v1;
    dfp128_unpack(op1, &v1);

    if ((!nc || nc->fuzz <= 0) && v1.valid && v1.is_quad && !decQuadIsNaN(&v1.dq) &&
        op2 && priv->ctx.digits <= DFP128_QUAD_MAX_DIGITS) {
        decQuad q2;
        priv->dq_ctx.status = 0;
        decQuadFromString(&q2, op2, &priv->dq_ctx);
        if (priv->dq_ctx.status == 0 && !decQuadIsNaN(&q2) &&
            (!decQuadIsFinite(&q2) || (int)decQuadDigits(&q2) <= (int)priv->ctx.digits)) {
            decQuad qcmp;
            decQuadCompare(&qcmp, &v1.dq, &q2, &priv->dq_ctx);
            if (priv->dq_ctx.status == 0) {
                dfp128_clear_signal(plugin);
                if (decQuadIsZero(&qcmp)) return 0;
                return decQuadIsSigned(&qcmp) ? -1 : 1;
            }
        }
        priv->dq_ctx.status = 0;
    }

    decNumber b1, b2;
    decNumber *lhs = dfp128_view_to_dn(&v1, &b1);
    size_t req = priv->ctx.digits > 0 ? (size_t)priv->ctx.digits : 1u;
    decNumber *rhs = dfp128_alloc_dn(req, &b2);
    decNumberFromString(rhs, op2, &priv->ctx);
    int cmp = dfp128_compare_dn(plugin, &priv->ctx, lhs, rhs);
    if (rhs != &b2) free(rhs);
    if (lhs != &b1) free(lhs);
    return cmp;
}

static void dfp128_decimalExtract(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal) {
    (void)plugin;
    dfp128_view v;
    dfp128_unpack(decimal, &v);
    if (!v.valid) {
        memcpy(coefficient, "nan", 4u);
        *exponent = 0;
        return;
    }
    if (v.is_quad) {
        if (decQuadIsNaN(&v.dq)) {
            memcpy(coefficient, "nan", 4u);
            *exponent = 0;
            return;
        }
        if (decQuadIsInfinite(&v.dq)) {
            if (decQuadIsSigned(&v.dq)) memcpy(coefficient, "-inf", 5u);
            else memcpy(coefficient, "inf", 4u);
            *exponent = 0;
            return;
        }
        if (decQuadIsZero(&v.dq)) {
            memcpy(coefficient, "0", 2u);
            *exponent = 0;
            return;
        }
        uint8_t bcd34[DECQUAD_Pmax];
        int32_t qexp = 0;
        int32_t sign = decQuadToBCD(&v.dq, &qexp, bcd34);
        int qd = (int)decQuadDigits(&v.dq);
        *exponent = (rxinteger)qexp + (rxinteger)qd - 1;
        int start = DECQUAD_Pmax - qd;
        int end = DECQUAD_Pmax;
        while (end - start > 1 && bcd34[end - 1] == 0u) end--;
        char *out = coefficient;
        if (sign) *out++ = '-';
        *out++ = (char)('0' + bcd34[start]);
        if (end - start > 1) {
            *out++ = '.';
            for (int i = start + 1; i < end; ++i) {
                *out++ = (char)('0' + bcd34[i]);
            }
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
    if (!dig) RX_PANIC_OOM("malloc dfp128 extract buffer", (size_t)d + 32u, "decimal extract");
    decNumber copy_sb;
    decNumber *copy_dn = dfp128_alloc_dn((size_t)d, &copy_sb);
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

static int dfp128_decimalIsZero(decplugin *plugin, const value *number) {
    dfp128_clear_signal(plugin);
    dfp128_view v;
    dfp128_unpack(number, &v);
    if (!v.valid) return 0;
    if (v.is_quad) return decQuadIsZero(&v.dq) != 0u;
    return !(v.dn_ptr->bits & DECSPECIAL) && decNumberIsZero(v.dn_ptr);
}

static void dfp128_decimalTruncate(decplugin *plugin, value *result, const value *op1) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    decContext *ctx = &priv->ctx;
    decNumber b1, br;
    decNumber *src = dfp128_get_dn(op1, &b1);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    if (src->digits > 0 && (size_t)src->digits > req) req = (size_t)src->digits;
    decNumber *res = dfp128_alloc_dn(req, &br);
    enum rounding saved = decContextGetRounding(ctx);
    decContextSetRounding(ctx, DEC_ROUND_DOWN);
    decNumberToIntegralValue(res, src, ctx);
    decContextSetRounding(ctx, saved);
    dfp128_store_decNumber(plugin, priv, result, res);
    if (res != &br) free(res);
    if (src != &b1) free(src);
    dfp128_check_signal(plugin, ctx);
}

static void dfp128_decimalRound(decplugin *plugin, value *result, const value *op1) {
    dfp128_private_context *priv = dfp128_ensure_synced(plugin);
    decContext *ctx = &priv->ctx;
    decNumber b1, br;
    decNumber *src = dfp128_get_dn(op1, &b1);
    size_t req = ctx->digits > 0 ? (size_t)ctx->digits : 1u;
    if (src->digits > 0 && (size_t)src->digits > req) req = (size_t)src->digits;
    decNumber *res = dfp128_alloc_dn(req, &br);
    decNumberToIntegralValue(res, src, ctx);
    dfp128_store_decNumber(plugin, priv, result, res);
    if (res != &br) free(res);
    if (src != &b1) free(src);
    dfp128_check_signal(plugin, ctx);
}

static void dfp128_destroy(rxvm_plugin *plugin) {
    free(plugin->private_context);
    free(plugin);
}

rxvm_plugin *rxvm_dfp128_new_decplugin(void) {
    dfp128_private_context *priv = (dfp128_private_context *)calloc(1u, sizeof(dfp128_private_context));
    if (!priv) RX_PANIC_OOM("calloc dfp128 private_context", sizeof(dfp128_private_context), "dfp128_decimal");
    decContextDefault(&priv->ctx, DEC_INIT_BASE);
    priv->ctx.traps = 0;
    priv->ctx.digits = DEFAULT_NUMERIC_DIGITS;
    decContextDefault(&priv->dq_ctx, DEC_INIT_DECQUAD);
    priv->dq_ctx.traps = 0;
    decContextDefault(&priv->dd_ctx, DEC_INIT_DECDOUBLE);
    priv->dd_ctx.traps = 0;
    priv->synced_digits = -1;
    priv->synced_standard = -1;

    decplugin *p = (decplugin *)calloc(1u, sizeof(decplugin));
    if (!p) {
        free(priv);
        RX_PANIC_OOM("calloc dfp128 decplugin", sizeof(decplugin), "dfp128_decimal");
    }
    p->base.type = RXVM_PLUGIN_DECIMAL;
    p->base.name = "hw_dfp128";
#if DFP128_HAS_NATIVE_DFP
    p->base.version = "Plugin:1.0 IEEE754-DFP128-HW";
#else
    p->base.version = "Plugin:1.0 IEEE754-DFP128-DPD";
#endif
    p->base.description = "IEEE 754-2008 Decimal64/Decimal128 + decNumber Promotion Plugin";
    p->base.private_context = priv;
    p->base.free = dfp128_destroy;

    p->syncNumericContext = dfp128_syncNumericContext;
    p->getDigits = dfp128_getDigits;
    p->getRequiredStringSize = dfp128_getRequiredStringSize;
    p->decimalFromString = dfp128_decimalFromString;
    p->decimalToString = dfp128_decimalToString;
    p->decimalFromInt = dfp128_decimalFromInt;
    p->decimalToInt = dfp128_decimalToInt;
    p->decimalFromDouble = dfp128_decimalFromDouble;
    p->decimalToDouble = dfp128_decimalToDouble;
    p->decimalExtract = dfp128_decimalExtract;
    p->decimalAdd = dfp128_decimalAdd;
    p->decimalSub = dfp128_decimalSub;
    p->decimalMul = dfp128_decimalMul;
    p->decimalDiv = dfp128_decimalDiv;
    p->decimalPow = dfp128_decimalPow;
    p->decimalNeg = dfp128_decimalNeg;
    p->decimalCompare = dfp128_decimalCompare;
    p->decimalCompareString = dfp128_decimalCompareString;
    p->decimalIsZero = dfp128_decimalIsZero;
    p->decimalTruncate = dfp128_decimalTruncate;
    p->decimalRound = dfp128_decimalRound;
    return (rxvm_plugin *)p;
}

/* Unit self-test verifying 8-byte Decimal64 inline widening & 16-byte Decimal128 IEEE 754-2008 ops. */
int rxvm_dfp128_selftest(void) {
    int errors = 0;
    if (decContextTestEndian(1) != 0) errors++;
    decContext dq_ctx, dd_ctx;
    decContextDefault(&dq_ctx, DEC_INIT_DECQUAD);
    decContextDefault(&dd_ctx, DEC_INIT_DECDOUBLE);

    decDouble dd;
    decDoubleFromString(&dd, "1234567890123456e-8", &dd_ctx);
    if (dd_ctx.status != 0 || sizeof(dd) != 8u) errors++;

    decQuad dq1, dq2, dq_prod;
    decDoubleToWider(&dd, &dq1);
    decQuadFromString(&dq2, "3.141592653589793238462643383279503", &dq_ctx);
    if (dq_ctx.status != 0 || sizeof(dq2) != 16u || decQuadDigits(&dq2) != 34u) errors++;

    decQuadMultiply(&dq_prod, &dq1, &dq2, &dq_ctx);
    char buf[DECQUAD_String];
    decQuadToString(&dq_prod, buf);
    if (strcmp(buf, "38785094.13969700426586673999565481") != 0) errors++;

#if DFP128_HAS_NATIVE_DFP
    {
        _Decimal128 hw_a = 0.1DL;
        _Decimal128 hw_b = 0.2DL;
        _Decimal128 hw_c = hw_a + hw_b;
        if (hw_c != 0.3DL) errors++;
    }
#endif
    return errors;
}

REGISTER_DECIMAL_PLUGIN(rxvm_dfp128_new_decplugin)
