/*
 * cREXX License (MIT)
 *
 * Selectable high-throughput decNumber arbitrary-precision backend for rxnano
 * (-DRXNANO_DECIMAL_BACKEND=full -> RXNANO_DEC_BACKEND_FULL=1).
 *
 * Preserves 0-heap Tier-1 NANO_KIND_DEC_INLINE (1..18 digits in nano_value) and
 * compiles Cowlishaw decContext + decNumber directly in base-10^4 (DECDPUN = 4,
 * decNumberUnit == uint16_t, matching nano_dec.limbs[] 1:1) with internal
 * oversize scratch allocations routed strictly through rxnano's arena
 * (nano_alloc / nano_free) so --fixed-arena zero-malloc OOM containment holds.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L && !defined(__STDC_NO_THREADS__)
#define NANO_DEC_TLS _Thread_local
#elif defined(_MSC_VER)
#define NANO_DEC_TLS __declspec(thread)
#elif defined(__GNUC__) || defined(__clang__)
#define NANO_DEC_TLS __thread
#else
#define NANO_DEC_TLS
#endif

static NANO_DEC_TLS rxnano_vm *g_nano_dec_active_vm = NULL;

static void *rxnano_decnumber_malloc(size_t bytes) {
    if (!g_nano_dec_active_vm) return NULL;
    return nano_alloc(g_nano_dec_active_vm, bytes);
}

static void rxnano_decnumber_free(void *ptr) {
    if (ptr && g_nano_dec_active_vm) {
        nano_free(g_nano_dec_active_vm, ptr);
    }
}

#define DECDPUN      4
#define DECNUMDIGITS 160
#define DECBUFFER    160
#define DECPRINT     0
#define DECCHECK     0
#define DECALLOC     0
#define DECTRACE     0

/* Namespace all non-static decNumber symbols so DECDPUN=4 librxnano.a never
 * collides with DECDPUN=8 libmc_decimal_manual.a in multi-engine hosts. */
#define decContextDefault          rxnano_decContextDefault
#define decContextSetStatus        rxnano_decContextSetStatus
#define DECSTICKYTAB               rxnano_DECSTICKYTAB
#define d2utable                   rxnano_d2utable
#define DECPOWERS                  rxnano_DECPOWERS
#define powers64                   rxnano_powers64
#define LNnn                       rxnano_LNnn
#define decNumberFromInt32         rxnano_decNumberFromInt32
#define decNumberFromUInt32        rxnano_decNumberFromUInt32
#define decNumberFromInt64         rxnano_decNumberFromInt64
#define decNumberFromUInt64        rxnano_decNumberFromUInt64
#define decNumberFromString        rxnano_decNumberFromString
#define decNumberToString          rxnano_decNumberToString
#define decNumberToEngString       rxnano_decNumberToEngString
#define decNumberToUInt32          rxnano_decNumberToUInt32
#define decNumberToInt32           rxnano_decNumberToInt32
#define decNumberToInt64           rxnano_decNumberToInt64
#define decNumberToUInt64          rxnano_decNumberToUInt64
#define decNumberGetBCD            rxnano_decNumberGetBCD
#define decNumberSetBCD            rxnano_decNumberSetBCD
#define decNumberAbs               rxnano_decNumberAbs
#define decNumberAdd               rxnano_decNumberAdd
#define decNumberAnd               rxnano_decNumberAnd
#define decNumberCompare           rxnano_decNumberCompare
#define decNumberCompareSignal     rxnano_decNumberCompareSignal
#define decNumberCompareTotal      rxnano_decNumberCompareTotal
#define decNumberCompareTotalMag   rxnano_decNumberCompareTotalMag
#define decNumberDivide            rxnano_decNumberDivide
#define decNumberDivideInteger     rxnano_decNumberDivideInteger
#define decNumberExp               rxnano_decNumberExp
#define decNumberFMA               rxnano_decNumberFMA
#define decNumberInvert            rxnano_decNumberInvert
#define decNumberLn                rxnano_decNumberLn
#define decNumberLogB              rxnano_decNumberLogB
#define decNumberLog10             rxnano_decNumberLog10
#define decNumberMax               rxnano_decNumberMax
#define decNumberMaxMag            rxnano_decNumberMaxMag
#define decNumberMin               rxnano_decNumberMin
#define decNumberMinMag            rxnano_decNumberMinMag
#define decNumberMinus             rxnano_decNumberMinus
#define decNumberMultiply          rxnano_decNumberMultiply
#define decNumberNormalize         rxnano_decNumberNormalize
#define decNumberOr                rxnano_decNumberOr
#define decNumberPlus              rxnano_decNumberPlus
#define decNumberPower             rxnano_decNumberPower
#define decNumberQuantize          rxnano_decNumberQuantize
#define decNumberReduce            rxnano_decNumberReduce
#define decNumberRemainder         rxnano_decNumberRemainder
#define decNumberRemainderNear     rxnano_decNumberRemainderNear
#define decNumberRescale           rxnano_decNumberRescale
#define decNumberRotate            rxnano_decNumberRotate
#define decNumberSameQuantum       rxnano_decNumberSameQuantum
#define decNumberScaleB            rxnano_decNumberScaleB
#define decNumberShift             rxnano_decNumberShift
#define decNumberSquareRoot        rxnano_decNumberSquareRoot
#define decNumberSubtract          rxnano_decNumberSubtract
#define decNumberToIntegralExact   rxnano_decNumberToIntegralExact
#define decNumberToIntegralValue   rxnano_decNumberToIntegralValue
#define decNumberXor               rxnano_decNumberXor
#define decNumberClass             rxnano_decNumberClass
#define decNumberClassToString     rxnano_decNumberClassToString
#define decNumberCopy              rxnano_decNumberCopy
#define decNumberCopyAbs           rxnano_decNumberCopyAbs
#define decNumberCopyNegate        rxnano_decNumberCopyNegate
#define decNumberCopySign          rxnano_decNumberCopySign
#define decNumberNextMinus         rxnano_decNumberNextMinus
#define decNumberNextPlus          rxnano_decNumberNextPlus
#define decNumberNextToward        rxnano_decNumberNextToward
#define decNumberTrim              rxnano_decNumberTrim
#define decNumberVersion           rxnano_decNumberVersion
#define decNumberZero              rxnano_decNumberZero
#define decNumberIsNormal          rxnano_decNumberIsNormal
#define decNumberIsSubnormal       rxnano_decNumberIsSubnormal

#include "../rxvmplugin/rxvmplugins/mc_decimal/decnumber/decContext.h"

const uint8_t DECSTICKYTAB[10] = {1u, 1u, 2u, 3u, 4u, 6u, 6u, 7u, 8u, 9u};
const uint32_t DECPOWERS[10] = {
    1u, 10u, 100u, 1000u, 10000u,
    100000u, 1000000u, 10000000u, 100000000u, 1000000000u
};

decContext *decContextSetStatus(decContext *context, uint32_t status) {
    context->status |= status;
    return context;
}

decContext *decContextDefault(decContext *context, int32_t kind) {
    context->digits = 9;
    context->emax = DEC_MAX_EMAX;
    context->emin = DEC_MIN_EMIN;
    context->round = DEC_ROUND_HALF_UP;
    context->traps = DEC_Errors;
    context->status = 0u;
    context->clamp = 0u;
    if (kind == DEC_INIT_DECIMAL32) {
        context->digits = 7; context->emax = 96; context->emin = -95;
        context->round = DEC_ROUND_HALF_EVEN; context->traps = 0u; context->clamp = 1u;
    } else if (kind == DEC_INIT_DECIMAL64) {
        context->digits = 16; context->emax = 384; context->emin = -383;
        context->round = DEC_ROUND_HALF_EVEN; context->traps = 0u; context->clamp = 1u;
    } else if (kind == DEC_INIT_DECIMAL128) {
        context->digits = 34; context->emax = 6144; context->emin = -6143;
        context->round = DEC_ROUND_HALF_EVEN; context->traps = 0u; context->clamp = 1u;
    } else if (kind != DEC_INIT_BASE) {
        decContextSetStatus(context, DEC_Invalid_operation);
    }
    return context;
}

#define malloc(sz) rxnano_decnumber_malloc(sz)
#define free(ptr)  rxnano_decnumber_free(ptr)

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "../rxvmplugin/rxvmplugins/mc_decimal/decnumber/decNumber.c"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#undef malloc
#undef free

static void nfull_init_ctx(decContext *dctx, const nano_num_ctx *ctx) {
    int32_t digs = nano_ctx_digits(ctx);
    int is_common = nano_is_half_even(ctx);
    memset(dctx, 0, sizeof(*dctx));
    dctx->traps = 0u;
    dctx->status = 0u;
    dctx->digits = digs;
    dctx->emax = NANO_DEC_EMAX;
    dctx->emin = NANO_DEC_EMIN;
    dctx->clamp = is_common ? 1u : 0u;
    dctx->round = is_common ? DEC_ROUND_HALF_EVEN : DEC_ROUND_HALF_UP;
}

static int nfull_map_status(const decContext *dctx, int *out_sig) {
    uint32_t st = dctx->status;
    if (st & DEC_Insufficient_storage) return RXNANO_ERR_NOMEM;
    if (out_sig && (st & DEC_Errors)) {
        uint32_t err = st & DEC_Errors;
        if (err & (DEC_Conversion_syntax | DEC_Invalid_operation)) {
            *out_sig = RXSIGNAL_CONVERSION_ERROR;
        } else if (err & DEC_Division_by_zero) {
            *out_sig = RXSIGNAL_DIVISION_BY_ZERO;
        } else if (err & (DEC_Overflow | DEC_Underflow)) {
            *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
        } else {
            *out_sig = RXSIGNAL_ERROR;
        }
    }
    return RXNANO_OK;
}

static size_t nfull_dn_bytes(int32_t digits) {
    size_t d = (digits > 1) ? (size_t)digits : 1u;
    size_t units;
    if (d <= DECNUMDIGITS) return sizeof(decNumber);
    units = (d + DECDPUN - 1u) / DECDPUN;
    return sizeof(decNumber) + (units - DECNUMUNITS) * sizeof(decNumberUnit);
}

static decNumber *nfull_alloc_dn(rxnano_vm *vm, int32_t digits, decNumber *stk) {
    if (digits <= DECNUMDIGITS) return stk;
    return (decNumber *)nano_alloc(vm, nfull_dn_bytes(digits));
}

static void nfull_free_dn(rxnano_vm *vm, decNumber *dn, decNumber *stk) {
    if (dn && dn != stk) nano_free(vm, dn);
}

/* Unpack nano_value -> decNumber (stack-resident up to 160 digits, DECDPUN == 4) */
static decNumber *nfull_unpack_dn(rxnano_vm *vm, const nano_value *v,
                                  const nano_num_ctx *ctx, decNumber *stk, int *out_sig) {
    if (!v) {
        decNumberZero(stk);
        return stk;
    }
    if (v->kind == NANO_KIND_DEC_INLINE) {
        uint8_t meta = v->dec_meta;
        uint8_t neg = (meta & NANO_DMETA_NEG) ? DECNEG : 0u;
        uint64_t val = v->u.dec_u64;
        uint32_t n = 0u;
        decNumberZero(stk);
        if (meta & NANO_DMETA_SPECIAL) {
            stk->bits = (val == NANO_DSPEC_NAN) ? DECNAN : (uint8_t)(DECINF | neg);
            return stk;
        }
        stk->exponent = (int32_t)v->meta_i16;
        if (val == 0u) {
            stk->bits = neg;
            return stk;
        }
        while (val > 0u) {
            stk->lsu[n++] = (uint16_t)(val % NANO_DEC_RADIX);
            val /= NANO_DEC_RADIX;
        }
        stk->digits = (int32_t)((n - 1u) * 4u + (uint32_t)nano_limb_digits(stk->lsu[n - 1u]));
        stk->bits = neg;
        return stk;
    }
    if (v->kind == NANO_KIND_DEC_HEAP && v->u.dec) {
        const nano_dec *hd = v->u.dec;
        int32_t real_digs;
        decNumber *dn;
        if (hd->special != NANO_DSPEC_NONE) {
            decNumberZero(stk);
            stk->bits = (hd->special == NANO_DSPEC_NAN)
                        ? DECNAN : (uint8_t)(DECINF | (hd->neg ? DECNEG : 0u));
            return stk;
        }
        if (hd->num_limbs == 1u && hd->limbs[0] == 0u) real_digs = 1;
        else real_digs = (int32_t)((uint32_t)(hd->num_limbs - 1u) * 4u +
                                   (uint32_t)nano_limb_digits(hd->limbs[hd->num_limbs - 1u]));
        dn = nfull_alloc_dn(vm, real_digs, stk);
        if (!dn) return NULL;
        dn->digits = real_digs;
        dn->exponent = hd->exp;
        dn->bits = hd->neg ? DECNEG : 0u;
        memcpy(dn->lsu, hd->limbs, (size_t)hd->num_limbs * sizeof(uint16_t));
        return dn;
    }
    if (v->kind == NANO_KIND_COMPOSITE && v->u.comp && (v->u.comp->facets & NANO_FACET_DEC)) {
        nano_value tv;
        memset(&tv, 0, sizeof(tv));
        if (!v->u.comp->dec_is_heap) {
            tv.kind = NANO_KIND_DEC_INLINE;
            tv.dec_meta = v->u.comp->dec_meta;
            tv.meta_i16 = v->u.comp->dec_exp_i16;
            tv.u.dec_u64 = v->u.comp->dec_u64;
        } else {
            tv.kind = NANO_KIND_DEC_HEAP;
            tv.u.dec = v->u.comp->dec_heap;
        }
        return nfull_unpack_dn(vm, &tv, ctx, stk, out_sig);
    }
    if (v->kind == NANO_KIND_INT64) {
        decNumberFromInt64(stk, v->u.i64);
        return stk;
    }
    {
        const char *sp;
        size_t sl;
        nano_value tmp;
        nano_val_init(&tmp);
        nano_get_str_view(v, &sp, &sl, NULL);
        if (sl > 0u) {
            if (nano_dec_from_cstr(vm, &tmp, sp, sl, ctx, 0, out_sig) == RXNANO_OK) {
                decNumber *dn = nfull_unpack_dn(vm, &tmp, ctx, stk, out_sig);
                nano_val_clear(vm, &tmp);
                return dn;
            }
            nano_val_clear(vm, &tmp);
        }
        decNumberZero(stk);
        return stk;
    }
}

/* Store decNumber -> nano_value (0-heap NANO_KIND_DEC_INLINE up to 18 digits, else nano_dec) */
static int nfull_store_dn(rxnano_vm *vm, nano_value *dst, const decNumber *dn, int keep_facets) {
    uint8_t neg = (dn->bits & DECNEG) ? 1u : 0u;
    uint32_t nunits;
    nano_dec *hd;
    size_t bytes;

    if (dn->bits & (DECNAN | DECSNAN)) {
        return nano_store_inline_dec(vm, dst, 0u, 0, 1, 0u, NANO_DSPEC_NAN, keep_facets);
    }
    if (dn->bits & DECINF) {
        return nano_store_inline_dec(vm, dst, 0u, 0, 1, neg, NANO_DSPEC_INF, keep_facets);
    }
    nunits = (uint32_t)((dn->digits + DECDPUN - 1) / DECDPUN);
    while (nunits > 1u && dn->lsu[nunits - 1u] == 0u) nunits--;
    if (nunits == 1u && dn->lsu[0] == 0u) {
        int32_t zexp = (dn->exponent >= -NANO_DEC_FAST_EMAX && dn->exponent <= NANO_DEC_FAST_EMAX)
                       ? dn->exponent : 0;
        return nano_store_inline_dec(vm, dst, 0u, zexp, 1, 0u, NANO_DSPEC_NONE, keep_facets);
    }
    if (dn->digits <= 18 && dn->exponent >= -NANO_DEC_FAST_EMAX && dn->exponent <= NANO_DEC_FAST_EMAX) {
        uint64_t coeff = 0u;
        uint32_t i;
        for (i = nunits; i > 0u; i--) {
            coeff = coeff * NANO_DEC_RADIX + (uint64_t)dn->lsu[i - 1u];
        }
        if (coeff <= NANO_DEC_FAST_MAX) {
            return nano_store_inline_dec(vm, dst, coeff, dn->exponent,
                                         nano_count_digits_u64(coeff), neg,
                                         NANO_DSPEC_NONE, keep_facets);
        }
    }
    if (nunits > 65535u) return RXNANO_ERR_NOMEM;
    bytes = offsetof(nano_dec, limbs) + (size_t)nunits * sizeof(uint16_t);
    hd = (nano_dec *)nano_alloc(vm, bytes);
    if (!hd) return RXNANO_ERR_NOMEM;
    hd->exp = dn->exponent;
    hd->digits = (uint16_t)(dn->digits > 65535 ? 65535 : dn->digits);
    hd->num_limbs = (uint16_t)nunits;
    hd->neg = neg;
    hd->special = NANO_DSPEC_NONE;
    memcpy(hd->limbs, dn->lsu, (size_t)nunits * sizeof(uint16_t));

    if (!keep_facets || dst->kind == NANO_KIND_NONE ||
        dst->kind == NANO_KIND_DEC_INLINE || dst->kind == NANO_KIND_DEC_HEAP) {
        nano_val_reset_whole(vm, dst);
        dst->kind = NANO_KIND_DEC_HEAP;
        dst->u.dec = hd;
        return RXNANO_OK;
    }
    if (nano_store_inline_dec(vm, dst, 0u, 0, 1, 0u, 0u, 1) != RXNANO_OK) {
        nano_free(vm, hd);
        return RXNANO_ERR_NOMEM;
    }
    dst->u.comp->dec_is_heap = 1u;
    dst->u.comp->dec_heap = hd;
    return RXNANO_OK;
}

static int nfull_is_whole(const decNumber *dn) {
    int rem, unit = 0;
    if (decNumberIsSpecial(dn)) return 0;
    if (decNumberIsZero(dn) || dn->exponent >= 0) return 1;
    rem = -dn->exponent;
    if (rem >= dn->digits) return 0;
    while (rem > 0) {
        int cnt = (rem < DECDPUN) ? rem : DECDPUN;
        uint32_t v = dn->lsu[unit++];
        while (cnt--) {
            if ((v % 10u) != 0u) return 0;
            v /= 10u;
            rem--;
        }
    }
    return 1;
}

static int nfull_is_odd(const decNumber *dn) {
    int sh;
    uint32_t v;
    if (dn->exponent > 0 || decNumberIsZero(dn)) return 0;
    sh = -dn->exponent;
    v = dn->lsu[sh / DECDPUN];
    sh %= DECDPUN;
    while (sh--) v /= 10u;
    return (int)(v & 1u);
}

static int nfull_add_sub(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                         const nano_value *b, int subtract, const nano_num_ctx *ctx, int *out_sig) {
    rxnano_vm *prev_vm = g_nano_dec_active_vm;
    decContext dctx;
    decNumber sa, sb, sr, *da, *db, *dr;
    int rc;

    g_nano_dec_active_vm = vm;
    nfull_init_ctx(&dctx, ctx);
    da = nfull_unpack_dn(vm, a, ctx, &sa, out_sig);
    db = nfull_unpack_dn(vm, b, ctx, &sb, out_sig);
    dr = nfull_alloc_dn(vm, dctx.digits + 4, &sr);
    if (!da || !db || !dr) {
        nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
        g_nano_dec_active_vm = prev_vm;
        return RXNANO_ERR_NOMEM;
    }
    if (subtract) decNumberSubtract(dr, da, db, &dctx);
    else          decNumberAdd(dr, da, db, &dctx);
    rc = nfull_map_status(&dctx, out_sig);
    if (rc == RXNANO_OK) rc = nfull_store_dn(vm, dst, dr, 0);
    nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
    g_nano_dec_active_vm = prev_vm;
    return rc;
}

static int nfull_mul(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                     const nano_value *b, const nano_num_ctx *ctx, int *out_sig) {
    rxnano_vm *prev_vm = g_nano_dec_active_vm;
    decContext dctx;
    decNumber sa, sb, sr, *da, *db, *dr;
    int rc;

    g_nano_dec_active_vm = vm;
    nfull_init_ctx(&dctx, ctx);
    da = nfull_unpack_dn(vm, a, ctx, &sa, out_sig);
    db = nfull_unpack_dn(vm, b, ctx, &sb, out_sig);
    dr = nfull_alloc_dn(vm, dctx.digits + 4, &sr);
    if (!da || !db || !dr) {
        nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
        g_nano_dec_active_vm = prev_vm;
        return RXNANO_ERR_NOMEM;
    }
    decNumberMultiply(dr, da, db, &dctx);
    rc = nfull_map_status(&dctx, out_sig);
    if (rc == RXNANO_OK) rc = nfull_store_dn(vm, dst, dr, 0);
    nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
    g_nano_dec_active_vm = prev_vm;
    return rc;
}

static int nfull_div(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                     const nano_value *b, int div_mode, const nano_num_ctx *ctx, int *out_sig) {
    rxnano_vm *prev_vm = g_nano_dec_active_vm;
    decContext dctx;
    decNumber sa, sb, sr, *da, *db, *dr;
    int rc;

    g_nano_dec_active_vm = vm;
    nfull_init_ctx(&dctx, ctx);
    da = nfull_unpack_dn(vm, a, ctx, &sa, out_sig);
    db = nfull_unpack_dn(vm, b, ctx, &sb, out_sig);
    dr = nfull_alloc_dn(vm, dctx.digits + 4, &sr);
    if (!da || !db || !dr) {
        nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
        g_nano_dec_active_vm = prev_vm;
        return RXNANO_ERR_NOMEM;
    }
    if (div_mode == 0)      decNumberDivide(dr, da, db, &dctx);
    else if (div_mode == 1) decNumberDivideInteger(dr, da, db, &dctx);
    else                    decNumberRemainder(dr, da, db, &dctx);
    rc = nfull_map_status(&dctx, out_sig);
    if (rc == RXNANO_OK) rc = nfull_store_dn(vm, dst, dr, 0);
    nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
    g_nano_dec_active_vm = prev_vm;
    return rc;
}

static int nfull_pow(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                     const nano_value *b, const nano_num_ctx *ctx, int *out_sig) {
    rxnano_vm *prev_vm = g_nano_dec_active_vm;
    decContext dctx, pctx;
    decNumber sa, sb, sr, *da, *db, *dr;
    int is_classic = (ctx && ctx->standard == NANO_NUM_STD_CLASSIC);
    int rc = RXNANO_OK;

    g_nano_dec_active_vm = vm;
    nfull_init_ctx(&dctx, ctx);
    da = nfull_unpack_dn(vm, a, ctx, &sa, out_sig);
    db = nfull_unpack_dn(vm, b, ctx, &sb, out_sig);
    dr = nfull_alloc_dn(vm, dctx.digits + 4, &sr);
    if (!da || !db || !dr) {
        nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
        g_nano_dec_active_vm = prev_vm;
        return RXNANO_ERR_NOMEM;
    }

    if (is_classic) {
        decNumber one, cmp;
        if (!nfull_is_whole(db)) {
            if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
            rc = nano_store_inline_dec(vm, dst, 0u, 0, 1, 0u, NANO_DSPEC_NAN, 0);
            goto done;
        }
        decNumberFromInt32(&one, 1);
        decNumberCompare(&cmp, da, &one, &dctx);
        if (decNumberIsZero(db) || decNumberIsZero(&cmp)) {
            rc = nano_store_inline_dec(vm, dst, 1u, 0, 1, 0u, NANO_DSPEC_NONE, 0);
            goto done;
        }
        if (decNumberIsZero(da)) {
            if (decNumberIsNegative(db) && out_sig) *out_sig = RXSIGNAL_DIVISION_BY_ZERO;
            rc = nano_store_inline_dec(vm, dst, 0u, 0, 1, 0u, NANO_DSPEC_NONE, 0);
            goto done;
        }
        decNumberFromInt32(&one, -1);
        decNumberCompare(&cmp, da, &one, &dctx);
        if (decNumberIsZero(&cmp)) {
            rc = nano_store_inline_dec(vm, dst, 1u, 0, 1, (uint8_t)nfull_is_odd(db), NANO_DSPEC_NONE, 0);
            goto done;
        }
    }

    pctx = dctx;
    pctx.status = 0u;
    decNumberPower(dr, da, db, &pctx);
    if ((pctx.status & DEC_Invalid_context) &&
        pctx.digits > 0 && pctx.digits <= DEC_MAX_MATH &&
        (pctx.emax > DEC_MAX_MATH || pctx.emin < -DEC_MAX_MATH)) {
        pctx = dctx;
        pctx.status = 0u;
        if (pctx.emax > DEC_MAX_MATH) pctx.emax = DEC_MAX_MATH;
        if (pctx.emin < -DEC_MAX_MATH) pctx.emin = -DEC_MAX_MATH;
        decNumberPower(dr, da, db, &pctx);
    }
    dctx.status |= pctx.status;
    rc = nfull_map_status(&dctx, out_sig);
    if (rc == RXNANO_OK) rc = nfull_store_dn(vm, dst, dr, 0);

done:
    nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
    g_nano_dec_active_vm = prev_vm;
    return rc;
}

static int nfull_compare(rxnano_vm *vm, const nano_value *a, const nano_value *b,
                         const nano_num_ctx *ctx, int *out_cmp, int *out_sig) {
    rxnano_vm *prev_vm = g_nano_dec_active_vm;
    int32_t prec = nano_ctx_digits(ctx);
    int32_t fuzz = (ctx && ctx->fuzz > 0 && ctx->fuzz < prec) ? ctx->fuzz : 0;
    nano_num_ctx eff_ctx;
    decContext dctx;
    decNumber sa, sb, sr, *da, *db, *dr;
    int rc;

    g_nano_dec_active_vm = vm;
    eff_ctx.digits = prec - fuzz;
    eff_ctx.fuzz = 0;
    eff_ctx.form = ctx ? ctx->form : NANO_NUM_FORM_SCI;
    eff_ctx.casetype = ctx ? ctx->casetype : NANO_NUM_CASE_LOWER;
    eff_ctx.standard = ctx ? ctx->standard : NANO_NUM_STD_COMMON;
    nfull_init_ctx(&dctx, &eff_ctx);

    da = nfull_unpack_dn(vm, a, ctx, &sa, out_sig);
    db = nfull_unpack_dn(vm, b, ctx, &sb, out_sig);
    dr = nfull_alloc_dn(vm, dctx.digits + 4, &sr);
    if (!da || !db || !dr) {
        nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
        g_nano_dec_active_vm = prev_vm;
        return RXNANO_ERR_NOMEM;
    }
    if (decNumberIsNaN(da) || decNumberIsNaN(db)) {
        if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        *out_cmp = -2;
        rc = RXNANO_OK;
    } else {
        if (fuzz > 0 && !decNumberIsSpecial(da) && !decNumberIsSpecial(db)) {
            decNumber sla, srb, *la, *rb;
            la = nfull_alloc_dn(vm, dctx.digits + 4, &sla);
            rb = nfull_alloc_dn(vm, dctx.digits + 4, &srb);
            if (!la || !rb) {
                nfull_free_dn(vm, rb, &srb);
                nfull_free_dn(vm, la, &sla);
                nfull_free_dn(vm, dr, &sr);
                nfull_free_dn(vm, db, &sb);
                nfull_free_dn(vm, da, &sa);
                g_nano_dec_active_vm = prev_vm;
                return RXNANO_ERR_NOMEM;
            }
            decNumberPlus(la, da, &dctx);
            decNumberPlus(rb, db, &dctx);
            decNumberCompare(dr, la, rb, &dctx);
            nfull_free_dn(vm, rb, &srb);
            nfull_free_dn(vm, la, &sla);
        } else {
            decNumberCompare(dr, da, db, &dctx);
        }
        if (decNumberIsNaN(dr)) *out_cmp = -2;
        else if (decNumberIsZero(dr)) *out_cmp = 0;
        else *out_cmp = decNumberIsNegative(dr) ? -1 : 1;
        rc = nfull_map_status(&dctx, out_sig);
    }
    nfull_free_dn(vm, dr, &sr); nfull_free_dn(vm, db, &sb); nfull_free_dn(vm, da, &sa);
    g_nano_dec_active_vm = prev_vm;
    return rc;
}
