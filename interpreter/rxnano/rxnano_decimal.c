/*
 * cREXX License (MIT)
 *
 * Portable zero-decNumber, zero-__uint128_t arbitrary-precision decimal engine
 * for rxnano (RXNANO-AC-04):
 *   - Tier 1 (NANO_KIND_DEC_INLINE): 1..18 digits in uint64_t + int16_t exponent
 *     inline inside nano_value (0 heap bytes), with direct 64-bit fast paths for
 *     DIGITS 1..9 arithmetic, comparisons, and string/int conversions.
 *   - Tier 2 (NANO_KIND_DEC_HEAP / stack nano_bigdec): base-10^4 (uint16_t limb,
 *     pure 32-bit uint32_t ALU) arbitrary-precision Rexx decimal supporting
 *     COMMON (round-half-even, fractional DPOW) and CLASSIC (round-half-up,
 *     whole-exponent DPOW), NUMERIC FUZZ, SCIENTIFIC & ENGINEERING formatting,
 *     DIDIV, DMOD, DEXTR, and loose Rexx numeric/padded-string comparison.
 */

#include <stdio.h>
#include <math.h>
#include "rxnano_internal.h"

#define NANO_DEC_RADIX       10000u
#define NANO_DEC_RDIG        4
#define NANO_DEC_FAST_MAX    UINT64_C(999999999999999999) /* 10^18 - 1 */
#define NANO_DEC_FAST_EMAX   30000
#define NANO_DEC_EMAX        999999999
#define NANO_DEC_EMIN       (-999999999)
#define NANO_DEC_STACK_LIMBS 40u /* 160 digits stack-resident without heap alloc */

#define NANO_DMETA_NEG     0x80u
#define NANO_DMETA_SPECIAL 0x40u
#define NANO_DMETA_DIGMASK 0x3Fu

/* Special codes stored in dec_u64 (inline) or nano_dec.special (heap) */
#define NANO_DSPEC_NONE  0u
#define NANO_DSPEC_NAN   1u
#define NANO_DSPEC_INF   2u
#define NANO_DSPEC_BCD16 3u /* S/370 16-byte Packed BCD in nano_dec.limbs[0..7] */

static const uint64_t NANO_POW10_U64[19] = {
    UINT64_C(1),
    UINT64_C(10),
    UINT64_C(100),
    UINT64_C(1000),
    UINT64_C(10000),
    UINT64_C(100000),
    UINT64_C(1000000),
    UINT64_C(10000000),
    UINT64_C(100000000),
    UINT64_C(1000000000),
    UINT64_C(10000000000),
    UINT64_C(100000000000),
    UINT64_C(1000000000000),
    UINT64_C(10000000000000),
    UINT64_C(100000000000000),
    UINT64_C(1000000000000000),
    UINT64_C(10000000000000000),
    UINT64_C(100000000000000000),
    UINT64_C(1000000000000000000)
};

static const uint16_t NANO_POW10_U16[5] = { 1u, 10u, 100u, 1000u, 10000u };

typedef struct nano_bigdec {
    int32_t   exp;
    uint32_t  digits;
    uint32_t  nlimbs;
    uint32_t  cap;
    uint8_t   neg;
    uint8_t   special; /* NANO_DSPEC_* */
    uint16_t *limbs;
    uint16_t  inline_limbs[NANO_DEC_STACK_LIMBS];
} nano_bigdec;

static int nano_count_digits_u64(uint64_t x) {
    int lo = 1, hi = 18;
    if (x < 10u) return 1;
    if (x >= NANO_POW10_U64[18]) return 19;
    while (lo < hi) {
        int mid = (lo + hi + 1) >> 1;
        if (x >= NANO_POW10_U64[mid - 1]) lo = mid;
        else hi = mid - 1;
    }
    return lo;
}

static int nano_limb_digits(uint16_t v) {
    if (v >= 1000u) return 4;
    if (v >= 100u)  return 3;
    if (v >= 10u)   return 2;
    return 1;
}

static void bd_init(nano_bigdec *b) {
    b->exp = 0;
    b->digits = 1u;
    b->nlimbs = 1u;
    b->cap = NANO_DEC_STACK_LIMBS;
    b->neg = 0u;
    b->special = NANO_DSPEC_NONE;
    b->limbs = b->inline_limbs;
    b->inline_limbs[0] = 0u;
}

static void bd_free(rxnano_vm *vm, nano_bigdec *b) {
    if (b->limbs && b->limbs != b->inline_limbs) {
        nano_free(vm, b->limbs);
    }
    b->limbs = b->inline_limbs;
    b->cap = NANO_DEC_STACK_LIMBS;
}

static int bd_reserve(rxnano_vm *vm, nano_bigdec *b, uint32_t need) {
    uint16_t *nl;
    uint32_t ncap;
    if (need <= b->cap) return 1;
    ncap = b->cap * 2u;
    if (ncap < need) ncap = need + 8u;
    if (b->limbs == b->inline_limbs) {
        nl = (uint16_t *)nano_alloc(vm, (size_t)ncap * sizeof(uint16_t));
        if (!nl) return 0;
        memcpy(nl, b->inline_limbs, (size_t)b->nlimbs * sizeof(uint16_t));
    } else {
        nl = (uint16_t *)nano_realloc(vm, b->limbs,
                                      (size_t)b->cap * sizeof(uint16_t),
                                      (size_t)ncap * sizeof(uint16_t));
        if (!nl) return 0;
    }
    b->limbs = nl;
    b->cap = ncap;
    return 1;
}

static void bd_recalc_digits(nano_bigdec *b) {
    while (b->nlimbs > 1u && b->limbs[b->nlimbs - 1u] == 0u) {
        b->nlimbs--;
    }
    if (b->nlimbs == 1u && b->limbs[0] == 0u) {
        b->digits = 1u;
    } else {
        b->digits = (b->nlimbs - 1u) * 4u + (uint32_t)nano_limb_digits(b->limbs[b->nlimbs - 1u]);
    }
}

static int bd_is_zero(const nano_bigdec *b) {
    return b->special == NANO_DSPEC_NONE && b->nlimbs == 1u && b->limbs[0] == 0u;
}

static int bd_copy(rxnano_vm *vm, nano_bigdec *dst, const nano_bigdec *src) {
    if (dst == src) return 1;
    if (!bd_reserve(vm, dst, src->nlimbs)) return 0;
    dst->exp = src->exp;
    dst->digits = src->digits;
    dst->nlimbs = src->nlimbs;
    dst->neg = src->neg;
    dst->special = src->special;
    memcpy(dst->limbs, src->limbs, (size_t)src->nlimbs * sizeof(uint16_t));
    return 1;
}

static void bd_set_u64(nano_bigdec *b, uint64_t val, int32_t exp, uint8_t neg) {
    uint32_t n = 0u;
    b->exp = exp;
    b->neg = neg ? 1u : 0u;
    b->special = NANO_DSPEC_NONE;
    if (val == 0u) {
        b->limbs[0] = 0u;
        b->nlimbs = 1u;
        b->digits = 1u;
        return;
    }
    while (val > 0u) {
        b->limbs[n++] = (uint16_t)(val % NANO_DEC_RADIX);
        val /= NANO_DEC_RADIX;
    }
    b->nlimbs = n;
    bd_recalc_digits(b);
}

/* Read 0-based decimal digit from LSD (0 = least significant, digits-1 = MSD) */
static unsigned int bd_get_digit_lsd(const nano_bigdec *b, uint32_t idx) {
    uint32_t li = idx >> 2u;
    uint32_t ri = idx & 3u;
    if (li >= b->nlimbs) return 0u;
    return ((unsigned int)b->limbs[li] / (unsigned int)NANO_POW10_U16[ri]) % 10u;
}

/* Strip trailing decimal zeros (increasing exp so numerical value is unchanged) */
static void bd_strip_trailing_zeros(nano_bigdec *b, int32_t max_exp_limit) {
    uint32_t zlimbs = 0u, rem_z = 0u;
    if (b->special != NANO_DSPEC_NONE || bd_is_zero(b)) return;
    while (zlimbs + 1u < b->nlimbs && b->limbs[zlimbs] == 0u &&
           b->exp + (int32_t)(zlimbs * 4u + 4u) <= max_exp_limit) {
        zlimbs++;
    }
    if (zlimbs > 0u) {
        memmove(b->limbs, b->limbs + zlimbs, (size_t)(b->nlimbs - zlimbs) * sizeof(uint16_t));
        b->nlimbs -= zlimbs;
        b->exp += (int32_t)(zlimbs * 4u);
    }
    while (b->exp < max_exp_limit && (b->nlimbs > 1u || b->limbs[0] >= 10u) &&
           (b->limbs[0] % 10u) == 0u) {
        uint32_t i, rem = 0u;
        for (i = b->nlimbs; i > 0u; i--) {
            uint32_t cur = rem * NANO_DEC_RADIX + b->limbs[i - 1u];
            b->limbs[i - 1u] = (uint16_t)(cur / 10u);
            rem = cur % 10u;
        }
        b->exp += 1;
        rem_z++;
        (void)rem_z;
        while (b->nlimbs > 1u && b->limbs[b->nlimbs - 1u] == 0u) b->nlimbs--;
    }
    bd_recalc_digits(b);
}

/* Multiply in-place by 10^shift (shift >= 0) */
static int bd_shift_left10(rxnano_vm *vm, nano_bigdec *b, uint32_t shift) {
    uint32_t limb_sh, rem_sh, i, carry;
    if (shift == 0u || bd_is_zero(b)) return 1;
    limb_sh = shift >> 2u;
    rem_sh = shift & 3u;
    if (!bd_reserve(vm, b, b->nlimbs + limb_sh + 2u)) return 0;
    if (rem_sh > 0u) {
        uint32_t mul = NANO_POW10_U16[rem_sh];
        carry = 0u;
        for (i = 0u; i < b->nlimbs; i++) {
            uint32_t prod = (uint32_t)b->limbs[i] * mul + carry;
            b->limbs[i] = (uint16_t)(prod % NANO_DEC_RADIX);
            carry = prod / NANO_DEC_RADIX;
        }
        if (carry > 0u) b->limbs[b->nlimbs++] = (uint16_t)carry;
    }
    if (limb_sh > 0u) {
        memmove(b->limbs + limb_sh, b->limbs, (size_t)b->nlimbs * sizeof(uint16_t));
        memset(b->limbs, 0, (size_t)limb_sh * sizeof(uint16_t));
        b->nlimbs += limb_sh;
    }
    b->exp -= (int32_t)shift;
    bd_recalc_digits(b);
    return 1;
}

/* Add 1 ULP to a non-zero rounded coefficient */
static int bd_inc_ulp(rxnano_vm *vm, nano_bigdec *b) {
    uint32_t i = 0u;
    while (i < b->nlimbs) {
        uint32_t v = (uint32_t)b->limbs[i] + 1u;
        if (v < NANO_DEC_RADIX) {
            b->limbs[i] = (uint16_t)v;
            bd_recalc_digits(b);
            return 1;
        }
        b->limbs[i] = 0u;
        i++;
    }
    if (!bd_reserve(vm, b, b->nlimbs + 1u)) return 0;
    b->limbs[b->nlimbs++] = 1u;
    bd_recalc_digits(b);
    return 1;
}

/* Round b in-place to max_digits (1..), checking Rexx exponent bounds */
static int bd_round(rxnano_vm *vm, nano_bigdec *b, int32_t max_digits,
                    int half_even, int check_exp, int *out_sig) {
    if (b->special != NANO_DSPEC_NONE) return 1;
    if (max_digits < 1) max_digits = 1;
    if (b->digits > (uint32_t)max_digits) {
        uint32_t drop = b->digits - (uint32_t)max_digits;
        unsigned int guard = bd_get_digit_lsd(b, drop - 1u);
        int sticky = 0;
        uint32_t k, limb_sh, rem_sh;
        int rup;

        /* Check sticky bits below guard */
        if (drop > 1u) {
            uint32_t full_zero_limbs = (drop - 1u) >> 2u;
            for (k = 0u; k < full_zero_limbs; k++) {
                if (b->limbs[k] != 0u) { sticky = 1; break; }
            }
            if (!sticky) {
                uint32_t rem_d = (drop - 1u) & 3u;
                if (rem_d > 0u && (b->limbs[full_zero_limbs] % NANO_POW10_U16[rem_d]) != 0u) {
                    sticky = 1;
                }
            }
        }

        /* Divide coefficient by 10^drop */
        limb_sh = drop >> 2u;
        rem_sh = drop & 3u;
        if (limb_sh > 0u) {
            memmove(b->limbs, b->limbs + limb_sh, (size_t)(b->nlimbs - limb_sh) * sizeof(uint16_t));
            b->nlimbs -= limb_sh;
        }
        if (rem_sh > 0u) {
            uint32_t div = NANO_POW10_U16[rem_sh];
            uint32_t rem = 0u, idx;
            for (idx = b->nlimbs; idx > 0u; idx--) {
                uint32_t cur = rem * NANO_DEC_RADIX + b->limbs[idx - 1u];
                b->limbs[idx - 1u] = (uint16_t)(cur / div);
                rem = cur % div;
            }
        }
        b->exp += (int32_t)drop;
        bd_recalc_digits(b);

        rup = half_even
            ? (guard > 5u || (guard == 5u && (sticky || (b->limbs[0] & 1u) != 0u)))
            : (guard >= 5u);
        if (rup) {
            if (!bd_inc_ulp(vm, b)) return 0;
            /* If 999..9 rounded up to 1000..0 (max_digits + 1), shift by 1 digit */
            if (b->digits > (uint32_t)max_digits) {
                uint32_t idx, rem = 0u;
                for (idx = b->nlimbs; idx > 0u; idx--) {
                    uint32_t cur = rem * NANO_DEC_RADIX + b->limbs[idx - 1u];
                    b->limbs[idx - 1u] = (uint16_t)(cur / 10u);
                    rem = cur % 10u;
                }
                b->exp += 1;
                bd_recalc_digits(b);
            }
        }
    }
    if (check_exp && !bd_is_zero(b)) {
        int64_t sci_e = (int64_t)b->exp + (int64_t)b->digits - 1;
        if (sci_e > NANO_DEC_EMAX) {
            b->special = NANO_DSPEC_INF;
            b->nlimbs = 1u; b->limbs[0] = 0u; b->digits = 1u; b->exp = 0;
            if (out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
        } else if (sci_e < NANO_DEC_EMIN) {
            b->nlimbs = 1u; b->limbs[0] = 0u; b->digits = 1u; b->exp = 0;
            if (out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
        }
    }
    return 1;
}

/* Store inline or heap decimal into dst (either whole-register or preserving facets) */
static int nano_store_inline_dec(rxnano_vm *vm, nano_value *dst, uint64_t coeff,
                                 int32_t exp, int digits, uint8_t neg,
                                 uint8_t special, int keep_facets) {
    uint8_t meta = (uint8_t)((neg ? NANO_DMETA_NEG : 0u) |
                             (special ? NANO_DMETA_SPECIAL : 0u) |
                             ((uint8_t)digits & NANO_DMETA_DIGMASK));
    uint64_t u = special ? (uint64_t)special : coeff;
    if (!keep_facets || dst->kind == NANO_KIND_NONE ||
        dst->kind == NANO_KIND_DEC_INLINE || dst->kind == NANO_KIND_DEC_HEAP) {
        nano_val_reset_whole(vm, dst);
        dst->kind = NANO_KIND_DEC_INLINE;
        dst->dec_meta = meta;
        dst->meta_i16 = (int16_t)exp;
        dst->u.dec_u64 = u;
        return RXNANO_OK;
    }
    /* Materialize or update NANO_KIND_COMPOSITE */
    if (dst->kind != NANO_KIND_COMPOSITE) {
        nano_value saved = *dst;
        nano_composite *c = (nano_composite *)nano_zalloc(vm, sizeof(nano_composite));
        if (!c) return RXNANO_ERR_NOMEM;
        switch ((enum rxnano_val_kind)saved.kind) {
            case NANO_KIND_INT64:   c->facets |= NANO_FACET_INT;   c->i64 = saved.u.i64; break;
            case NANO_KIND_FLOAT64: c->facets |= NANO_FACET_FLOAT; c->f64 = saved.u.f64; break;
            case NANO_KIND_CSTR:    c->facets |= NANO_FACET_STR;   c->str_is_cstr = 1u;
                                    c->cstr_ptr = saved.u.cstr.ptr; c->cstr_len = saved.u.cstr.len; break;
            case NANO_KIND_STR:     c->facets |= NANO_FACET_STR;   c->str = saved.u.str; break;
            case NANO_KIND_BIN:     c->facets |= NANO_FACET_BIN;   c->bin = saved.u.bin; break;
            case NANO_KIND_OBJ:     c->facets |= NANO_FACET_OBJ;   c->obj = saved.u.obj; break;
            case NANO_KIND_REF:     c->facets |= NANO_FACET_REF;   c->ref = saved.u.ref; break;
            default: break;
        }
        dst->kind = NANO_KIND_COMPOSITE;
        dst->u.comp = c;
    }
    if (dst->u.comp->dec_is_heap && dst->u.comp->dec_heap) {
        nano_free(vm, dst->u.comp->dec_heap);
        dst->u.comp->dec_heap = NULL;
    }
    dst->u.comp->facets |= NANO_FACET_DEC;
    dst->u.comp->dec_is_heap = 0u;
    dst->u.comp->dec_meta = meta;
    dst->u.comp->dec_exp_i16 = (int16_t)exp;
    dst->u.comp->dec_u64 = u;
    return RXNANO_OK;
}

static int bd_store(rxnano_vm *vm, nano_value *dst, const nano_bigdec *b, int keep_facets) {
    nano_dec *hd;
    size_t bytes;
    if (b->special != NANO_DSPEC_NONE) {
        return nano_store_inline_dec(vm, dst, 0u, 0, 1, b->neg, b->special, keep_facets);
    }
    if (b->digits <= 18u && b->exp >= -NANO_DEC_FAST_EMAX && b->exp <= NANO_DEC_FAST_EMAX) {
        uint64_t coeff = 0u;
        uint32_t i;
        for (i = b->nlimbs; i > 0u; i--) {
            coeff = coeff * NANO_DEC_RADIX + (uint64_t)b->limbs[i - 1u];
        }
        if (coeff <= NANO_DEC_FAST_MAX) {
            return nano_store_inline_dec(vm, dst, coeff, b->exp, (int)b->digits,
                                         b->neg, NANO_DSPEC_NONE, keep_facets);
        }
    }
    bytes = offsetof(nano_dec, limbs) + (size_t)b->nlimbs * sizeof(uint16_t);
    hd = (nano_dec *)nano_alloc(vm, bytes);
    if (!hd) return RXNANO_ERR_NOMEM;
    hd->exp = b->exp;
    hd->digits = (uint16_t)(b->digits > 65535u ? 65535u : b->digits);
    hd->num_limbs = (uint16_t)b->nlimbs;
    hd->neg = b->neg;
    hd->special = NANO_DSPEC_NONE;
    memcpy(hd->limbs, b->limbs, (size_t)b->nlimbs * sizeof(uint16_t));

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

/* Unpack any nano_value into nano_bigdec (converting string/int/float if needed) */
static int bd_unpack(rxnano_vm *vm, const nano_value *v, const nano_num_ctx *ctx,
                     nano_bigdec *out, int *out_sig) {
    bd_init(out);
    if (!v) return 1;
    if (v->kind == NANO_KIND_DEC_INLINE) {
        uint8_t meta = v->dec_meta;
        out->neg = (meta & NANO_DMETA_NEG) ? 1u : 0u;
        if (meta & NANO_DMETA_SPECIAL) {
            out->special = (uint8_t)v->u.dec_u64;
            return 1;
        }
        bd_set_u64(out, v->u.dec_u64, (int32_t)v->meta_i16, out->neg);
        return 1;
    }
    if (v->kind == NANO_KIND_DEC_HEAP && v->u.dec) {
        const nano_dec *d = v->u.dec;
        if (d->special == NANO_DSPEC_BCD16 && d->num_limbs == 8u) {
            const uint8_t *bcd = (const uint8_t *)d->limbs;
            int max_d = 31, k;
            uint32_t nl = 8u;
            if (!bd_reserve(vm, out, nl)) return 0;
            memset(out->limbs, 0, nl * sizeof(uint16_t));
            for (k = 0; k < max_d; k++) {
                int nib = 30 - k;
                uint8_t byte = bcd[nib >> 1];
                uint8_t dig = (nib & 1) ? (uint8_t)(byte & 0x0Fu) : (uint8_t)(byte >> 4u);
                if (dig != 0u) {
                    out->limbs[k >> 2] = (uint16_t)(out->limbs[k >> 2] +
                                                    (uint16_t)dig * NANO_POW10_U16[k & 3]);
                }
            }
            out->exp = d->exp;
            out->nlimbs = nl;
            out->neg = (uint8_t)(((bcd[15] & 0x0Fu) == 0x0Du || (bcd[15] & 0x0Fu) == 0x0Bu) ? 1u : 0u);
            out->special = NANO_DSPEC_NONE;
            bd_recalc_digits(out);
            if (bd_is_zero(out)) out->neg = 0u;
            return 1;
        }
        if (!bd_reserve(vm, out, d->num_limbs)) return 0;
        out->exp = d->exp;
        out->digits = d->digits;
        out->nlimbs = d->num_limbs;
        out->neg = d->neg;
        out->special = d->special;
        memcpy(out->limbs, d->limbs, (size_t)d->num_limbs * sizeof(uint16_t));
        if (out->special == NANO_DSPEC_NONE) bd_recalc_digits(out);
        return 1;
    }
    if (v->kind == NANO_KIND_COMPOSITE && v->u.comp && (v->u.comp->facets & NANO_FACET_DEC)) {
        const nano_composite *c = v->u.comp;
        if (!c->dec_is_heap) {
            out->neg = (c->dec_meta & NANO_DMETA_NEG) ? 1u : 0u;
            if (c->dec_meta & NANO_DMETA_SPECIAL) {
                out->special = (uint8_t)c->dec_u64;
                return 1;
            }
            bd_set_u64(out, c->dec_u64, (int32_t)c->dec_exp_i16, out->neg);
            return 1;
        } else if (c->dec_heap) {
            nano_value tv;
            memset(&tv, 0, sizeof(tv));
            tv.kind = NANO_KIND_DEC_HEAP;
            tv.u.dec = c->dec_heap;
            return bd_unpack(vm, &tv, ctx, out, out_sig);
        }
    }
    if (v->kind == NANO_KIND_INT64) {
        int64_t iv = v->u.i64;
        uint64_t mag = (iv < 0) ? (UINT64_C(0) - (uint64_t)iv) : (uint64_t)iv;
        bd_set_u64(out, mag, 0, (uint8_t)(iv < 0));
        return 1;
    }
    /* Fallback: parse string facet if present */
    {
        const char *sp;
        size_t sl;
        nano_value tmp;
        nano_val_init(&tmp);
        nano_get_str_view(v, &sp, &sl, NULL);
        if (sl > 0u) {
            int rc = nano_dec_from_cstr(vm, &tmp, sp, sl, ctx, 0, out_sig);
            if (rc == RXNANO_OK) {
                int ok = bd_unpack(vm, &tmp, ctx, out, out_sig);
                nano_val_clear(vm, &tmp);
                return ok;
            }
            nano_val_clear(vm, &tmp);
        }
    }
    return 1;
}

static int nano_is_half_even(const nano_num_ctx *ctx) {
    return (!ctx || ctx->standard == NANO_NUM_STD_COMMON) ? 1 : 0;
}

static int32_t nano_ctx_digits(const nano_num_ctx *ctx) {
    return (ctx && ctx->digits > 0) ? ctx->digits : 9;
}

/* Parse decimal string into nano_bigdec */
static int bd_parse_str(rxnano_vm *vm, const char *s, size_t len, nano_bigdec *out,
                        int *out_syntax_err) {
    size_t i = 0u, end = len;
    uint8_t neg = 0u;
    int seen_dot = 0, seen_digit = 0;
    int64_t frac_digits = 0, exp_part = 0;
    size_t sig_start = 0u, sig_count = 0u;
    uint32_t nlimbs, li;

    bd_init(out);
    *out_syntax_err = 0;
    while (i < end && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++;
    while (end > i && (s[end - 1u] == ' ' || s[end - 1u] == '\t' ||
                       s[end - 1u] == '\r' || s[end - 1u] == '\n')) end--;
    if (i >= end) { *out_syntax_err = 1; return 1; }

    if (s[i] == '+' || s[i] == '-') {
        neg = (s[i] == '-') ? 1u : 0u;
        i++;
        while (i < end && (s[i] == ' ' || s[i] == '\t')) {
            /* Note: Rexx allows no internal spaces in STOD/LOAD_REG_DECIMAL literals,
             * except Classic prefix; reject spaces after sign in strict decimal token. */
            *out_syntax_err = 1;
            return 1;
        }
        if (i >= end) { *out_syntax_err = 1; return 1; }
    }

    /* Check special tokens: nan, inf, infinity */
    if (end - i == 3u &&
        (s[i] == 'n' || s[i] == 'N') &&
        (s[i + 1u] == 'a' || s[i + 1u] == 'A') &&
        (s[i + 2u] == 'n' || s[i + 2u] == 'N')) {
        out->special = NANO_DSPEC_NAN;
        out->neg = 0u;
        return 1;
    }
    if ((end - i == 3u || end - i == 8u) &&
        (s[i] == 'i' || s[i] == 'I') &&
        (s[i + 1u] == 'n' || s[i + 1u] == 'N') &&
        (s[i + 2u] == 'f' || s[i + 2u] == 'F')) {
        if (end - i == 8u) {
            const char *rest = "inity";
            size_t k;
            for (k = 0u; k < 5u; k++) {
                char c = s[i + 3u + k];
                if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
                if (c != rest[k]) { *out_syntax_err = 1; return 1; }
            }
        }
        out->special = NANO_DSPEC_INF;
        out->neg = neg;
        return 1;
    }

    /* Scan significand */
    sig_start = i;
    while (i < end) {
        char c = s[i];
        if (c >= '0' && c <= '9') {
            seen_digit = 1;
            if (seen_dot) frac_digits++;
            if (sig_count > 0u || c != '0') {
                if (sig_count == 0u) sig_start = i;
                sig_count++;
            }
            i++;
        } else if (c == '.' && !seen_dot) {
            seen_dot = 1;
            i++;
        } else {
            break;
        }
    }
    if (!seen_digit) { *out_syntax_err = 1; return 1; }

    /* Optional exponent */
    if (i < end && (s[i] == 'e' || s[i] == 'E')) {
        int exp_neg = 0;
        int seen_edig = 0;
        i++;
        if (i < end && (s[i] == '+' || s[i] == '-')) {
            exp_neg = (s[i] == '-');
            i++;
        }
        while (i < end && s[i] >= '0' && s[i] <= '9') {
            seen_edig = 1;
            if (exp_part < INT64_C(1000000000000)) {
                exp_part = exp_part * 10 + (s[i] - '0');
            }
            i++;
        }
        if (!seen_edig) { *out_syntax_err = 1; return 1; }
        if (exp_neg) exp_part = -exp_part;
    }
    if (i != end) { *out_syntax_err = 1; return 1; }

    exp_part -= frac_digits;
    out->neg = neg;
    if (sig_count == 0u) {
        out->limbs[0] = 0u;
        out->nlimbs = 1u;
        out->digits = 1u;
        out->exp = (exp_part < NANO_DEC_EMIN) ? NANO_DEC_EMIN :
                   (exp_part > NANO_DEC_EMAX ? NANO_DEC_EMAX : (int32_t)exp_part);
        return 1;
    }

    /* Pack significant digits [sig_start .. i_sig_end) from right to left into base-10000 limbs */
    nlimbs = (uint32_t)((sig_count + 3u) >> 2u);
    if (!bd_reserve(vm, out, nlimbs)) return 0;
    {
        size_t cur = i;
        /* Rewind cur past exponent if any */
        size_t scan_end = sig_start;
        size_t p = sig_start;
        while (p < end && ((s[p] >= '0' && s[p] <= '9') || s[p] == '.')) p++;
        scan_end = p;
        cur = scan_end;
        for (li = 0u; li < nlimbs; li++) {
            uint16_t val = 0u, mult = 1u;
            int d = 0;
            while (cur > sig_start && d < 4) {
                char ch = s[--cur];
                if (ch == '.') continue;
                val = (uint16_t)(val + (uint16_t)(ch - '0') * mult);
                mult = (uint16_t)(mult * 10u);
                d++;
            }
            out->limbs[li] = val;
        }
    }
    out->nlimbs = nlimbs;
    bd_recalc_digits(out);
    if (exp_part + (int64_t)out->digits - 1 > NANO_DEC_EMAX) {
        out->special = NANO_DSPEC_INF;
        out->nlimbs = 1u; out->limbs[0] = 0u; out->digits = 1u; out->exp = 0;
        return 2; /* Overflow */
    }
    if (exp_part + (int64_t)out->digits - 1 < NANO_DEC_EMIN) {
        out->nlimbs = 1u; out->limbs[0] = 0u; out->digits = 1u; out->exp = 0;
        return 2; /* Underflow */
    }
    out->exp = (int32_t)exp_part;
    return 1;
}

int nano_dec_from_cstr_ex(rxnano_vm *vm, nano_value *dst, const char *s, size_t len,
                          const nano_num_ctx *ctx, int round_to_ctx, int keep_facets,
                          int *out_sig) {
    nano_bigdec b;
    int syn_err = 0, prc, rc;
    if (out_sig) *out_sig = RXSIGNAL_NONE;

    prc = bd_parse_str(vm, s, len, &b, &syn_err);
    if (prc == 0) { bd_free(vm, &b); return RXNANO_ERR_NOMEM; }
    if (syn_err) {
        bd_free(vm, &b);
        if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        return nano_store_inline_dec(vm, dst, 0u, 0, 1, 0u, NANO_DSPEC_NAN, keep_facets);
    }
    if (prc == 2 && out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
    if (round_to_ctx && b.special == NANO_DSPEC_NONE) {
        if (!bd_round(vm, &b, nano_ctx_digits(ctx), nano_is_half_even(ctx), 1, out_sig)) {
            bd_free(vm, &b);
            return RXNANO_ERR_NOMEM;
        }
    }
    rc = bd_store(vm, dst, &b, keep_facets);
    bd_free(vm, &b);
    return rc;
}

int nano_dec_from_cstr(rxnano_vm *vm, nano_value *dst, const char *s, size_t len,
                       const nano_num_ctx *ctx, int round_to_ctx, int *out_sig) {
    return nano_dec_from_cstr_ex(vm, dst, s, len, ctx, round_to_ctx, round_to_ctx, out_sig);
}

int nano_dec_from_int64_ex(rxnano_vm *vm, nano_value *dst, int64_t val,
                           const nano_num_ctx *ctx, int keep_facets) {
    uint8_t neg = (val < 0) ? 1u : 0u;
    uint64_t mag = neg ? (UINT64_C(0) - (uint64_t)val) : (uint64_t)val;
    (void)ctx;
    if (mag <= NANO_DEC_FAST_MAX) {
        return nano_store_inline_dec(vm, dst, mag, 0, nano_count_digits_u64(mag),
                                     neg, NANO_DSPEC_NONE, keep_facets);
    }
    {
        nano_bigdec b;
        int rc;
        bd_init(&b);
        bd_set_u64(&b, mag, 0, neg);
        rc = bd_store(vm, dst, &b, keep_facets);
        bd_free(vm, &b);
        return rc;
    }
}

int nano_dec_from_int64(rxnano_vm *vm, nano_value *dst, int64_t val, const nano_num_ctx *ctx) {
    return nano_dec_from_int64_ex(vm, dst, val, ctx, 1);
}

int nano_dec_from_double_ex(rxnano_vm *vm, nano_value *dst, double val,
                            const nano_num_ctx *ctx, int keep_facets) {
    char buf[48];
    int sig = 0;
    if (isnan(val)) {
        return nano_store_inline_dec(vm, dst, 0u, 0, 1, 0u, NANO_DSPEC_NAN, keep_facets);
    }
    if (isinf(val)) {
        return nano_store_inline_dec(vm, dst, 0u, 0, 1, (uint8_t)(val < 0.0), NANO_DSPEC_INF, keep_facets);
    }
    snprintf(buf, sizeof(buf), "%.15g", val);
    return nano_dec_from_cstr_ex(vm, dst, buf, strlen(buf), ctx, 1, keep_facets, &sig);
}

int nano_dec_from_double(rxnano_vm *vm, nano_value *dst, double val, const nano_num_ctx *ctx) {
    return nano_dec_from_double_ex(vm, dst, val, ctx, 1);
}

int nano_dec_copy_comp(rxnano_vm *vm, nano_value *dst, const nano_value *src) {
    nano_bigdec b;
    int sig = 0, rc;
    if (dst == src) return RXNANO_OK;
    if (src->kind == NANO_KIND_DEC_INLINE) {
        uint8_t meta = src->dec_meta;
        return nano_store_inline_dec(
            vm, dst,
            (meta & NANO_DMETA_SPECIAL) ? 0u : src->u.dec_u64,
            (int32_t)src->meta_i16,
            (int)(meta & NANO_DMETA_DIGMASK),
            (uint8_t)((meta & NANO_DMETA_NEG) != 0u),
            (meta & NANO_DMETA_SPECIAL) ? (uint8_t)src->u.dec_u64 : NANO_DSPEC_NONE,
            1);
    }
    if (!bd_unpack(vm, src, NULL, &b, &sig)) { bd_free(vm, &b); return RXNANO_ERR_NOMEM; }
    rc = bd_store(vm, dst, &b, 1);
    bd_free(vm, &b);
    return rc;
}

/* Write bigdec ASCII digits (MSD..LSD) into out[0..digits-1] */
static void bd_write_digits_ascii(const nano_bigdec *b, char *out) {
    uint32_t li = b->nlimbs;
    char *p = out;
    if (bd_is_zero(b)) { *p = '0'; return; }
    {
        uint16_t top = b->limbs[--li];
        if (top >= 1000u) { *p++ = (char)('0' + (top / 1000u)); top %= 1000u; *p++ = (char)('0' + (top / 100u)); top %= 100u; *p++ = (char)('0' + (top / 10u)); *p++ = (char)('0' + (top % 10u)); }
        else if (top >= 100u) { *p++ = (char)('0' + (top / 100u)); top %= 100u; *p++ = (char)('0' + (top / 10u)); *p++ = (char)('0' + (top % 10u)); }
        else if (top >= 10u) { *p++ = (char)('0' + (top / 10u)); *p++ = (char)('0' + (top % 10u)); }
        else { *p++ = (char)('0' + top); }
    }
    while (li > 0u) {
        uint16_t v = b->limbs[--li];
        p[0] = (char)('0' + (v / 1000u)); v %= 1000u;
        p[1] = (char)('0' + (v / 100u));  v %= 100u;
        p[2] = (char)('0' + (v / 10u));
        p[3] = (char)('0' + (v % 10u));
        p += 4;
    }
}

int nano_dec_to_str(rxnano_vm *vm, const nano_value *src, const nano_num_ctx *ctx,
                    char *stack_buf, size_t stack_cap, char **out_heap, size_t *out_len) {
    nano_bigdec b;
    int sig = 0;
    int32_t prec = nano_ctx_digits(ctx);
    char *dig_buf = NULL, *out, *res_buf;
    char dig_stack[168];
    size_t max_out;

    *out_heap = NULL;
    *out_len = 0u;
    if (!bd_unpack(vm, src, ctx, &b, &sig)) { bd_free(vm, &b); return RXNANO_ERR_NOMEM; }

    if (b.special != NANO_DSPEC_NONE) {
        const char *sp = (b.special == NANO_DSPEC_NAN) ? "nan" : (b.neg ? "-inf" : "inf");
        size_t sl = strlen(sp);
        memcpy(stack_buf, sp, sl + 1u);
        *out_len = sl;
        bd_free(vm, &b);
        return RXNANO_OK;
    }

    if (b.digits > (uint32_t)prec) {
        if (!bd_round(vm, &b, prec, nano_is_half_even(ctx), 0, &sig)) {
            bd_free(vm, &b);
            return RXNANO_ERR_NOMEM;
        }
    }
    if (bd_is_zero(&b)) {
        char *p = stack_buf;
        if (b.neg) *p++ = '-';
        *p++ = '0';
        *p = '\0';
        *out_len = (size_t)(p - stack_buf);
        bd_free(vm, &b);
        return RXNANO_OK;
    }

    bd_strip_trailing_zeros(&b, NANO_DEC_EMAX);
    if (b.digits <= 160u) dig_buf = dig_stack;
    else {
        dig_buf = (char *)nano_alloc(vm, (size_t)b.digits + 4u);
        if (!dig_buf) { bd_free(vm, &b); return RXNANO_ERR_NOMEM; }
    }
    bd_write_digits_ascii(&b, dig_buf);

    max_out = (size_t)b.digits + (size_t)(prec > 0 ? prec : 9) + 32u;
    if (max_out <= stack_cap) res_buf = stack_buf;
    else {
        res_buf = (char *)nano_alloc(vm, max_out);
        if (!res_buf) {
            if (dig_buf != dig_stack) nano_free(vm, dig_buf);
            bd_free(vm, &b);
            return RXNANO_ERR_NOMEM;
        }
        *out_heap = res_buf;
    }
    out = res_buf;

    if (b.exp == 0) {
        if (b.neg) *out++ = '-';
        memcpy(out, dig_buf, b.digits);
        out += b.digits;
    } else if (b.exp < 0 && (int64_t)b.digits + (int64_t)b.exp >= -5) {
        int pre = (int)((int64_t)b.digits + (int64_t)b.exp);
        if (b.neg) *out++ = '-';
        if (pre > 0) {
            memcpy(out, dig_buf, (size_t)pre);
            out += pre;
            *out++ = '.';
            memcpy(out, dig_buf + pre, (size_t)(b.digits - (uint32_t)pre));
            out += (b.digits - (uint32_t)pre);
        } else {
            int z, zeros = -pre;
            *out++ = '0';
            *out++ = '.';
            for (z = 0; z < zeros; z++) *out++ = '0';
            memcpy(out, dig_buf, b.digits);
            out += b.digits;
        }
    } else if (b.exp > 0 && b.exp <= prec - 1) {
        if (b.neg) *out++ = '-';
        memcpy(out, dig_buf, b.digits);
        out += b.digits;
        memset(out, '0', (size_t)b.exp);
        out += b.exp;
    } else {
        int32_t sci_e = b.exp + (int32_t)b.digits - 1;
        uint32_t int_digs = 1u;
        uint8_t form = ctx ? ctx->form : NANO_NUM_FORM_SCI;
        char ech = (ctx && ctx->casetype == NANO_NUM_CASE_UPPER) ? 'E' : 'e';
        if (form == NANO_NUM_FORM_ENG && sci_e != 0) {
            int32_t adj;
            if (sci_e < 0) {
                adj = (-sci_e) % 3;
                if (adj != 0) adj = 3 - adj;
            } else {
                adj = sci_e % 3;
            }
            sci_e -= adj;
            int_digs += (uint32_t)adj;
        }
        if (b.neg) *out++ = '-';
        if (int_digs < b.digits) {
            memcpy(out, dig_buf, int_digs);
            out += int_digs;
            *out++ = '.';
            memcpy(out, dig_buf + int_digs, b.digits - int_digs);
            out += (b.digits - int_digs);
        } else {
            uint32_t z;
            memcpy(out, dig_buf, b.digits);
            out += b.digits;
            for (z = b.digits; z < int_digs; z++) *out++ = '0';
        }
        if (sci_e != 0) {
            out += snprintf(out, 20u, "%c%+ld", ech, (long)sci_e);
        }
    }
    *out = '\0';
    *out_len = (size_t)(out - res_buf);
    if (dig_buf != dig_stack) nano_free(vm, dig_buf);
    bd_free(vm, &b);
    return RXNANO_OK;
}

int nano_dec_to_int64(rxnano_vm *vm, const nano_value *src, const nano_num_ctx *ctx,
                      int64_t *out_i64, int *out_sig) {
    nano_bigdec b;
    uint64_t acc = 0u, limit;
    uint32_t i;
    int32_t e;
    if (out_sig) *out_sig = RXSIGNAL_NONE;
    *out_i64 = 0;

    if (src->kind == NANO_KIND_DEC_INLINE && !(src->dec_meta & NANO_DMETA_SPECIAL)) {
        uint64_t c = src->u.dec_u64;
        int16_t ex = src->meta_i16;
        uint8_t neg = (src->dec_meta & NANO_DMETA_NEG) != 0u;
        if (c == 0u) { *out_i64 = 0; return RXNANO_OK; }
        if (ex == 0) {
            *out_i64 = neg ? -(int64_t)c : (int64_t)c;
            return RXNANO_OK;
        }
    }

    if (!bd_unpack(vm, src, ctx, &b, out_sig)) { bd_free(vm, &b); return RXNANO_ERR_NOMEM; }
    if (b.special != NANO_DSPEC_NONE) {
        bd_free(vm, &b);
        if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        return RXNANO_OK;
    }
    if (bd_is_zero(&b)) {
        bd_free(vm, &b);
        *out_i64 = 0;
        return RXNANO_OK;
    }
    /* Strip trailing zeros so 12.00 becomes integer 12 (exp >= 0) */
    bd_strip_trailing_zeros(&b, 0);
    if (b.exp < 0) {
        /* Fractional part non-zero -> Rexx DTOI raises CONVERSION_ERROR */
        bd_free(vm, &b);
        if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        return RXNANO_OK;
    }
    if (b.exp > 19 || (int64_t)b.digits + b.exp > 19) {
        bd_free(vm, &b);
        if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        return RXNANO_OK;
    }
    limit = b.neg ? (UINT64_C(9223372036854775807) + 1u) : UINT64_C(9223372036854775807);
    for (i = b.nlimbs; i > 0u; i--) {
        uint16_t limb = b.limbs[i - 1u];
        if (acc > (limit - limb) / NANO_DEC_RADIX) {
            bd_free(vm, &b);
            if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
            return RXNANO_OK;
        }
        acc = acc * NANO_DEC_RADIX + limb;
    }
    for (e = 0; e < b.exp; e++) {
        if (acc > limit / 10u) {
            bd_free(vm, &b);
            if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
            return RXNANO_OK;
        }
        acc *= 10u;
    }
    bd_free(vm, &b);
    if (b.neg) {
        if (acc == UINT64_C(9223372036854775807) + 1u) *out_i64 = (-INT64_C(9223372036854775807) - 1);
        else *out_i64 = -(int64_t)acc;
    } else {
        *out_i64 = (int64_t)acc;
    }
    return RXNANO_OK;
}

int nano_dec_to_double(rxnano_vm *vm, const nano_value *src, double *out_f64, int *out_sig) {
    char sbuf[80], *hbuf = NULL;
    size_t slen = 0u;
    nano_num_ctx fctx;
    if (out_sig) *out_sig = RXSIGNAL_NONE;
    fctx.digits = 17;
    fctx.fuzz = 0;
    fctx.form = NANO_NUM_FORM_SCI;
    fctx.casetype = NANO_NUM_CASE_LOWER;
    fctx.standard = NANO_NUM_STD_COMMON;
    if (nano_dec_to_str(vm, src, &fctx, sbuf, sizeof(sbuf), &hbuf, &slen) != RXNANO_OK)
        return RXNANO_ERR_NOMEM;
    {
        const char *p = hbuf ? hbuf : sbuf;
        if (strcmp(p, "nan") == 0) *out_f64 = NAN;
        else if (strcmp(p, "inf") == 0) *out_f64 = INFINITY;
        else if (strcmp(p, "-inf") == 0) *out_f64 = -INFINITY;
        else {
            double v = 0.0;
            if (sscanf(p, "%lf", &v) != 1 && out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
            *out_f64 = v;
        }
    }
    if (hbuf) nano_free(vm, hbuf);
    return RXNANO_OK;
}

int nano_dec_extract(rxnano_vm *vm, nano_value *coef_dst, nano_value *exp_dst,
                     const nano_value *src, const nano_num_ctx *ctx, int *out_sig) {
    nano_bigdec b;
    char sbuf[180], *dig = NULL, *out_s = NULL;
    char dig_stack[168];
    size_t out_len;
    int rc;

    if (out_sig) *out_sig = RXSIGNAL_NONE;
    if (!bd_unpack(vm, src, ctx, &b, out_sig)) { bd_free(vm, &b); return RXNANO_ERR_NOMEM; }
    if (b.special != NANO_DSPEC_NONE) {
        const char *sp = (b.special == NANO_DSPEC_NAN) ? "nan" : (b.neg ? "-inf" : "inf");
        nano_set_int(vm, exp_dst, 0);
        rc = nano_set_str(vm, coef_dst, sp, strlen(sp));
        bd_free(vm, &b);
        return rc;
    }
    if (bd_is_zero(&b)) {
        nano_set_int(vm, exp_dst, 0);
        rc = nano_set_str(vm, coef_dst, "0", 1u);
        bd_free(vm, &b);
        return rc;
    }
    {
        int64_t sci_e = (int64_t)b.exp + (int64_t)b.digits - 1;
        bd_strip_trailing_zeros(&b, NANO_DEC_EMAX);
        dig = (b.digits <= 160u) ? dig_stack : (char *)nano_alloc(vm, (size_t)b.digits + 4u);
        if (!dig) { bd_free(vm, &b); return RXNANO_ERR_NOMEM; }
        bd_write_digits_ascii(&b, dig);
        out_s = (b.digits + 4u <= sizeof(sbuf)) ? sbuf : (char *)nano_alloc(vm, (size_t)b.digits + 4u);
        if (!out_s) {
            if (dig != dig_stack) nano_free(vm, dig);
            bd_free(vm, &b);
            return RXNANO_ERR_NOMEM;
        }
        {
            char *p = out_s;
            if (b.neg) *p++ = '-';
            *p++ = dig[0];
            if (b.digits > 1u) {
                *p++ = '.';
                memcpy(p, dig + 1, b.digits - 1u);
                p += (b.digits - 1u);
            }
            *p = '\0';
            out_len = (size_t)(p - out_s);
        }
        nano_set_int(vm, exp_dst, sci_e);
        rc = nano_set_str(vm, coef_dst, out_s, out_len);
        if (out_s != sbuf) nano_free(vm, out_s);
        if (dig != dig_stack) nano_free(vm, dig);
    }
    bd_free(vm, &b);
    return rc;
}

/* =========================================================================
 * Unsigned Magnitude Compare & Add/Sub/Mul/Div on nano_bigdec
 * ========================================================================= */
static int bd_cmp_mag_aligned(const nano_bigdec *a, const nano_bigdec *b) {
    uint32_t i;
    if (a->nlimbs != b->nlimbs) return (a->nlimbs > b->nlimbs) ? 1 : -1;
    for (i = a->nlimbs; i > 0u; i--) {
        if (a->limbs[i - 1u] != b->limbs[i - 1u])
            return (a->limbs[i - 1u] > b->limbs[i - 1u]) ? 1 : -1;
    }
    return 0;
}

static int bd_add_mag(rxnano_vm *vm, nano_bigdec *res,
                      const nano_bigdec *a, const nano_bigdec *b) {
    uint32_t n = (a->nlimbs > b->nlimbs) ? a->nlimbs : b->nlimbs;
    uint32_t i, carry = 0u;
    if (!bd_reserve(vm, res, n + 1u)) return 0;
    for (i = 0u; i < n; i++) {
        uint32_t av = (i < a->nlimbs) ? a->limbs[i] : 0u;
        uint32_t bv = (i < b->nlimbs) ? b->limbs[i] : 0u;
        uint32_t sum = av + bv + carry;
        if (sum >= NANO_DEC_RADIX) { sum -= NANO_DEC_RADIX; carry = 1u; }
        else carry = 0u;
        res->limbs[i] = (uint16_t)sum;
    }
    if (carry) res->limbs[n++] = 1u;
    res->nlimbs = n;
    bd_recalc_digits(res);
    return 1;
}

/* Requires |a| >= |b| at same exponent */
static int bd_sub_mag(rxnano_vm *vm, nano_bigdec *res,
                      const nano_bigdec *a, const nano_bigdec *b) {
    uint32_t n = a->nlimbs, i;
    int32_t borrow = 0;
    if (!bd_reserve(vm, res, n)) return 0;
    for (i = 0u; i < n; i++) {
        int32_t av = (int32_t)a->limbs[i];
        int32_t bv = (i < b->nlimbs) ? (int32_t)b->limbs[i] : 0;
        int32_t diff = av - bv - borrow;
        if (diff < 0) { diff += (int32_t)NANO_DEC_RADIX; borrow = 1; }
        else borrow = 0;
        res->limbs[i] = (uint16_t)diff;
    }
    res->nlimbs = n;
    bd_recalc_digits(res);
    return 1;
}

static int bd_add_sub_core(rxnano_vm *vm, nano_bigdec *res,
                           nano_bigdec *a, nano_bigdec *b,
                           int32_t prec, int half_even, int check_exp, int *out_sig) {
    if (!bd_round(vm, a, prec, half_even, check_exp, out_sig) ||
        !bd_round(vm, b, prec, half_even, check_exp, out_sig)) return 0;
    if (a->special == NANO_DSPEC_NAN || b->special == NANO_DSPEC_NAN) {
        bd_init(res); res->special = NANO_DSPEC_NAN; return 1;
    }
    if (a->special == NANO_DSPEC_INF || b->special == NANO_DSPEC_INF) {
        bd_init(res);
        if (a->special == NANO_DSPEC_INF && b->special == NANO_DSPEC_INF && a->neg != b->neg) {
            res->special = NANO_DSPEC_NAN;
            if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
            return 1;
        }
        res->special = NANO_DSPEC_INF;
        res->neg = (a->special == NANO_DSPEC_INF) ? a->neg : b->neg;
        return 1;
    }
    if (bd_is_zero(a)) {
        if (!bd_copy(vm, res, b)) return 0;
        if (bd_is_zero(res)) res->neg = 0u;
        return bd_round(vm, res, prec, half_even, check_exp, out_sig);
    }
    if (bd_is_zero(b)) {
        if (!bd_copy(vm, res, a)) return 0;
        return bd_round(vm, res, prec, half_even, check_exp, out_sig);
    }

    /* Cap huge exponent gap: if |sci_a - sci_b| > prec + 2, smaller operand is purely sticky! */
    {
        int64_t sa = (int64_t)a->exp + (int64_t)a->digits - 1;
        int64_t sb = (int64_t)b->exp + (int64_t)b->digits - 1;
        if (sa > sb + (int64_t)prec + 3) {
            int32_t target_e = a->exp - ((int32_t)prec + 3 - (int32_t)a->digits > 0
                                         ? ((int32_t)prec + 3 - (int32_t)a->digits) : 2);
            bd_set_u64(b, 1u, target_e, b->neg);
        } else if (sb > sa + (int64_t)prec + 3) {
            int32_t target_e = b->exp - ((int32_t)prec + 3 - (int32_t)b->digits > 0
                                         ? ((int32_t)prec + 3 - (int32_t)b->digits) : 2);
            bd_set_u64(a, 1u, target_e, a->neg);
        }
    }

    if (a->exp > b->exp) {
        if (!bd_shift_left10(vm, a, (uint32_t)(a->exp - b->exp))) return 0;
    } else if (b->exp > a->exp) {
        if (!bd_shift_left10(vm, b, (uint32_t)(b->exp - a->exp))) return 0;
    }

    res->special = NANO_DSPEC_NONE;
    res->exp = a->exp;
    if (a->neg == b->neg) {
        res->neg = a->neg;
        if (!bd_add_mag(vm, res, a, b)) return 0;
    } else {
        int cmp = bd_cmp_mag_aligned(a, b);
        if (cmp == 0) {
            bd_set_u64(res, 0u, a->exp, 0u);
            return 1;
        } else if (cmp > 0) {
            res->neg = a->neg;
            if (!bd_sub_mag(vm, res, a, b)) return 0;
        } else {
            res->neg = b->neg;
            if (!bd_sub_mag(vm, res, b, a)) return 0;
        }
    }
    return bd_round(vm, res, prec, half_even, check_exp, out_sig);
}

#if !defined(RXNANO_DEC_BACKEND_FULL)
static int bd_mul_core(rxnano_vm *vm, nano_bigdec *res,
                       nano_bigdec *a, nano_bigdec *b,
                       int32_t prec, int half_even, int check_exp, int *out_sig) {
    uint32_t na, nb, nr, i, j;
    int64_t rexp;
    if (prec > 0) {
        if (!bd_round(vm, a, prec, half_even, check_exp, out_sig) ||
            !bd_round(vm, b, prec, half_even, check_exp, out_sig)) return 0;
    }
    if (a->special == NANO_DSPEC_NAN || b->special == NANO_DSPEC_NAN) {
        bd_init(res); res->special = NANO_DSPEC_NAN; return 1;
    }
    if (a->special == NANO_DSPEC_INF || b->special == NANO_DSPEC_INF) {
        bd_init(res);
        if (bd_is_zero(a) || bd_is_zero(b)) {
            res->special = NANO_DSPEC_NAN;
            if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
            return 1;
        }
        res->special = NANO_DSPEC_INF;
        res->neg = (uint8_t)(a->neg ^ b->neg);
        return 1;
    }
    rexp = (int64_t)a->exp + (int64_t)b->exp;
    if (bd_is_zero(a) || bd_is_zero(b)) {
        bd_set_u64(res, 0u, 0, (uint8_t)(a->neg ^ b->neg));
        if (res->neg) res->neg = 0u; /* Rexx 0 * -x -> 0 unless DTOS -0 literal */
        return 1;
    }
    na = a->nlimbs;
    nb = b->nlimbs;
    nr = na + nb;
    if (!bd_reserve(vm, res, nr)) return 0;
    memset(res->limbs, 0, (size_t)nr * sizeof(uint16_t));
    for (i = 0u; i < na; i++) {
        uint32_t av = a->limbs[i];
        uint32_t carry = 0u;
        if (av == 0u) continue;
        for (j = 0u; j < nb; j++) {
            uint32_t acc = (uint32_t)res->limbs[i + j] + av * (uint32_t)b->limbs[j] + carry;
            res->limbs[i + j] = (uint16_t)(acc % NANO_DEC_RADIX);
            carry = acc / NANO_DEC_RADIX;
        }
        res->limbs[i + nb] = (uint16_t)((uint32_t)res->limbs[i + nb] + carry);
    }
    res->nlimbs = nr;
    res->neg = (uint8_t)(a->neg ^ b->neg);
    res->special = NANO_DSPEC_NONE;
    bd_recalc_digits(res);
    if (check_exp) {
        int64_t sci_e = rexp + (int64_t)res->digits - 1;
        if (sci_e > NANO_DEC_EMAX + (prec > 0 ? prec + 4 : 4)) {
            res->special = NANO_DSPEC_INF;
            res->nlimbs = 1u; res->limbs[0] = 0u; res->digits = 1u; res->exp = 0;
            if (out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
            return 1;
        }
        if (sci_e < NANO_DEC_EMIN - (prec > 0 ? prec + 4 : 4)) {
            res->nlimbs = 1u; res->limbs[0] = 0u; res->digits = 1u; res->exp = 0;
            if (out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
            return 1;
        }
    }
    res->exp = (int32_t)rexp;
    if (prec > 0) return bd_round(vm, res, prec, half_even, check_exp, out_sig);
    return 1;
}

/* Long division producing integer quotient q = floor(u / v) and remainder rem (both >= 0) */
static int bd_divmod_mag(rxnano_vm *vm, nano_bigdec *q_out, nano_bigdec *r_out,
                         const nano_bigdec *u_in, const nano_bigdec *v_in) {
    uint32_t n = v_in->nlimbs, m;
    if (bd_cmp_mag_aligned(u_in, v_in) < 0) {
        bd_set_u64(q_out, 0u, 0, 0u);
        return bd_copy(vm, r_out, u_in);
    }
    if (n == 1u) {
        /* Fast single-limb divisor in pure 32-bit uint32_t */
        uint32_t d = v_in->limbs[0], rem = 0u, i;
        if (!bd_reserve(vm, q_out, u_in->nlimbs)) return 0;
        for (i = u_in->nlimbs; i > 0u; i--) {
            uint32_t cur = rem * NANO_DEC_RADIX + u_in->limbs[i - 1u];
            q_out->limbs[i - 1u] = (uint16_t)(cur / d);
            rem = cur % d;
        }
        q_out->nlimbs = u_in->nlimbs;
        q_out->exp = 0; q_out->neg = 0u; q_out->special = NANO_DSPEC_NONE;
        bd_recalc_digits(q_out);
        bd_set_u64(r_out, rem, 0, 0u);
        return 1;
    }

    /* Knuth Algorithm D in base 10000 using pure 32-bit uint32_t arithmetic */
    {
        nano_bigdec un, vn;
        uint32_t d_norm = NANO_DEC_RADIX / ((uint32_t)v_in->limbs[n - 1u] + 1u);
        uint32_t i, carry;
        int j;
        bd_init(&un); bd_init(&vn);
        m = u_in->nlimbs - n;
        if (!bd_reserve(vm, &un, u_in->nlimbs + 2u) ||
            !bd_reserve(vm, &vn, n + 1u) ||
            !bd_reserve(vm, q_out, m + 1u)) {
            bd_free(vm, &un); bd_free(vm, &vn); return 0;
        }
        carry = 0u;
        for (i = 0u; i < u_in->nlimbs; i++) {
            uint32_t p = (uint32_t)u_in->limbs[i] * d_norm + carry;
            un.limbs[i] = (uint16_t)(p % NANO_DEC_RADIX);
            carry = p / NANO_DEC_RADIX;
        }
        un.limbs[u_in->nlimbs] = (uint16_t)carry;

        carry = 0u;
        for (i = 0u; i < n; i++) {
            uint32_t p = (uint32_t)v_in->limbs[i] * d_norm + carry;
            vn.limbs[i] = (uint16_t)(p % NANO_DEC_RADIX);
            carry = p / NANO_DEC_RADIX;
        }

        for (j = (int)m; j >= 0; j--) {
            uint32_t num = (uint32_t)un.limbs[(uint32_t)j + n] * NANO_DEC_RADIX +
                           (uint32_t)un.limbs[(uint32_t)j + n - 1u];
            uint32_t qhat = num / (uint32_t)vn.limbs[n - 1u];
            uint32_t rhat = num % (uint32_t)vn.limbs[n - 1u];
            int32_t borrow;
            uint32_t k;

            if (qhat >= NANO_DEC_RADIX) {
                qhat = NANO_DEC_RADIX - 1u;
                rhat = num - qhat * (uint32_t)vn.limbs[n - 1u];
            }
            while (rhat < NANO_DEC_RADIX &&
                   qhat * (uint32_t)vn.limbs[n - 2u] >
                   NANO_DEC_RADIX * rhat + (uint32_t)un.limbs[(uint32_t)j + n - 2u]) {
                qhat--;
                rhat += vn.limbs[n - 1u];
            }

            /* Multiply and subtract qhat * vn from un[j..j+n] */
            {
                uint32_t ub = 0u;
                for (k = 0u; k < n; k++) {
                    uint32_t prod = qhat * (uint32_t)vn.limbs[k] + ub;
                    uint32_t plow = prod % NANO_DEC_RADIX;
                    uint32_t ucur = (uint32_t)un.limbs[(uint32_t)j + k];
                    ub = prod / NANO_DEC_RADIX;
                    if (ucur < plow) {
                        un.limbs[(uint32_t)j + k] = (uint16_t)(ucur + NANO_DEC_RADIX - plow);
                        ub++;
                    } else {
                        un.limbs[(uint32_t)j + k] = (uint16_t)(ucur - plow);
                    }
                }
                borrow = (int32_t)ub;
            }
            {
                int32_t sub_top = (int32_t)un.limbs[(uint32_t)j + n] - borrow;
                if (sub_top < 0) {
                    /* Rare D6 add-back */
                    uint32_t c_add = 0u;
                    qhat--;
                    for (k = 0u; k < n; k++) {
                        uint32_t s = (uint32_t)un.limbs[(uint32_t)j + k] +
                                     (uint32_t)vn.limbs[k] + c_add;
                        if (s >= NANO_DEC_RADIX) { s -= NANO_DEC_RADIX; c_add = 1u; }
                        else c_add = 0u;
                        un.limbs[(uint32_t)j + k] = (uint16_t)s;
                    }
                    un.limbs[(uint32_t)j + n] = 0u;
                } else {
                    un.limbs[(uint32_t)j + n] = (uint16_t)sub_top;
                }
            }
            q_out->limbs[j] = (uint16_t)qhat;
        }
        q_out->nlimbs = m + 1u;
        q_out->exp = 0; q_out->neg = 0u; q_out->special = NANO_DSPEC_NONE;
        bd_recalc_digits(q_out);

        /* Denormalize remainder un[0..n-1] / d_norm */
        if (!bd_reserve(vm, r_out, n)) { bd_free(vm, &un); bd_free(vm, &vn); return 0; }
        {
            uint32_t rem_d = 0u;
            for (i = n; i > 0u; i--) {
                uint32_t cur = rem_d * NANO_DEC_RADIX + un.limbs[i - 1u];
                r_out->limbs[i - 1u] = (uint16_t)(cur / d_norm);
                rem_d = cur % d_norm;
            }
            r_out->nlimbs = n;
            r_out->exp = 0; r_out->neg = 0u; r_out->special = NANO_DSPEC_NONE;
            bd_recalc_digits(r_out);
        }
        bd_free(vm, &un);
        bd_free(vm, &vn);
        return 1;
    }
}

/* div_mode: 0 = DDIV (/), 1 = DIDIV (%), 2 = DMOD (//) */
static int bd_div_core(rxnano_vm *vm, nano_bigdec *res,
                       nano_bigdec *a, nano_bigdec *b,
                       int div_mode, int32_t prec, int half_even,
                       int check_exp, int *out_sig) {
    nano_bigdec u, q, r;
    int ok = 0;

    if (!bd_round(vm, a, prec, half_even, check_exp, out_sig) ||
        !bd_round(vm, b, prec, half_even, check_exp, out_sig)) return 0;

    if (a->special == NANO_DSPEC_NAN || b->special == NANO_DSPEC_NAN) {
        bd_init(res); res->special = NANO_DSPEC_NAN; return 1;
    }
    if (bd_is_zero(b)) {
        bd_init(res);
        if (bd_is_zero(a)) {
            res->special = NANO_DSPEC_NAN;
            if (out_sig) *out_sig = RXSIGNAL_ERROR;
        } else {
            res->special = NANO_DSPEC_INF;
            res->neg = (uint8_t)(a->neg ^ b->neg);
            if (out_sig) *out_sig = RXSIGNAL_DIVISION_BY_ZERO;
        }
        return 1;
    }
    if (a->special == NANO_DSPEC_INF) {
        bd_init(res);
        if (b->special == NANO_DSPEC_INF || div_mode != 0) {
            res->special = NANO_DSPEC_NAN;
            if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        } else {
            res->special = NANO_DSPEC_INF;
            res->neg = (uint8_t)(a->neg ^ b->neg);
        }
        return 1;
    }
    if (b->special == NANO_DSPEC_INF) {
        if (div_mode == 2) return bd_copy(vm, res, a);
        bd_set_u64(res, 0u, 0, 0u);
        return 1;
    }
    if (bd_is_zero(a)) {
        bd_set_u64(res, 0u, 0, 0u);
        return 1;
    }

    bd_init(&u); bd_init(&q); bd_init(&r);
    if (div_mode == 0) {
        /* Standard Rexx division: scale u so integer q has >= prec + 2 digits */
        int64_t ideal_exp = (int64_t)a->exp - (int64_t)b->exp;
        int32_t need_shift = (prec + 3) + (int32_t)b->digits - (int32_t)a->digits;
        int64_t q_exp;
        if (need_shift < 0) need_shift = 0;
        if (!bd_copy(vm, &u, a) || !bd_shift_left10(vm, &u, (uint32_t)need_shift)) goto done;
        u.exp = 0;
        if (!bd_divmod_mag(vm, &q, &r, &u, b)) goto done;
        q_exp = ideal_exp - (int64_t)need_shift;
        /* Attach sticky digit if remainder != 0 so HALF_EVEN ties never misround */
        if (!bd_shift_left10(vm, &q, 1u)) goto done;
        q_exp -= 1;
        if (!bd_is_zero(&r)) q.limbs[0] = (uint16_t)(q.limbs[0] + 1u);
        q.neg = (uint8_t)(a->neg ^ b->neg);
        if (check_exp) {
            int64_t sci_e = q_exp + (int64_t)q.digits - 1;
            if (sci_e > NANO_DEC_EMAX + prec + 4) {
                bd_init(res); res->special = NANO_DSPEC_INF; res->neg = q.neg;
                if (out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
                ok = 1; goto done;
            }
            if (sci_e < NANO_DEC_EMIN - prec - 4) {
                bd_set_u64(res, 0u, 0, 0u);
                if (out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
                ok = 1; goto done;
            }
        }
        q.exp = (int32_t)q_exp;
        if (!bd_round(vm, &q, prec, half_even, check_exp, out_sig)) goto done;
        if (q.special == NANO_DSPEC_NONE && !bd_is_zero(&q) && q.exp < ideal_exp) {
            int32_t lim = (ideal_exp > NANO_DEC_EMAX) ? NANO_DEC_EMAX : (int32_t)ideal_exp;
            bd_strip_trailing_zeros(&q, lim);
        }
        ok = bd_copy(vm, res, &q);
    } else {
        /* DIDIV (%) and DMOD (//): Check integer quotient digit count <= prec */
        int64_t sa = (int64_t)a->exp + (int64_t)a->digits - 1;
        int64_t sb = (int64_t)b->exp + (int64_t)b->digits - 1;
        if (sa - sb > (int64_t)prec) {
            /* Quotient certainly exceeds NUMERIC DIGITS -> Division impossible */
            bd_init(res); res->special = NANO_DSPEC_NAN;
            if (out_sig) *out_sig = RXSIGNAL_ERROR;
            ok = 1; goto done;
        }
        if (sa < sb - 1) {
            /* |a| < |b| -> integer quotient is 0, remainder is a */
            if (div_mode == 1) {
                bd_set_u64(res, 0u, 0, 0u);
                ok = 1;
            } else {
                ok = bd_copy(vm, res, a);
            }
            goto done;
        }
        /* Align a and b to min(a->exp, b->exp) */
        {
            nano_bigdec vb;
            int32_t common_exp = (a->exp < b->exp) ? a->exp : b->exp;
            bd_init(&vb);
            if (!bd_copy(vm, &u, a) || !bd_copy(vm, &vb, b)) { bd_free(vm, &vb); goto done; }
            if (u.exp > common_exp && !bd_shift_left10(vm, &u, (uint32_t)(u.exp - common_exp))) {
                bd_free(vm, &vb); goto done;
            }
            if (vb.exp > common_exp && !bd_shift_left10(vm, &vb, (uint32_t)(vb.exp - common_exp))) {
                bd_free(vm, &vb); goto done;
            }
            u.exp = 0; vb.exp = 0;
            if (!bd_divmod_mag(vm, &q, &r, &u, &vb)) { bd_free(vm, &vb); goto done; }
            bd_free(vm, &vb);
            if (!bd_is_zero(&q) && q.digits > (uint32_t)prec) {
                bd_init(res); res->special = NANO_DSPEC_NAN;
                if (out_sig) *out_sig = RXSIGNAL_ERROR;
                ok = 1; goto done;
            }
            if (div_mode == 1) {
                q.exp = 0;
                q.neg = bd_is_zero(&q) ? 0u : (uint8_t)(a->neg ^ b->neg);
                ok = bd_copy(vm, res, &q);
            } else {
                r.exp = common_exp;
                r.neg = bd_is_zero(&r) ? 0u : a->neg;
                if (!bd_round(vm, &r, prec, half_even, check_exp, out_sig)) goto done;
                ok = bd_copy(vm, res, &r);
            }
        }
    }

done:
    bd_free(vm, &u);
    bd_free(vm, &q);
    bd_free(vm, &r);
    return ok;
}
#endif /* !RXNANO_DEC_BACKEND_FULL */

/* =========================================================================
 * Selectable Backend Tier-2 Implementations (full decNumber / bcd370)
 * ========================================================================= */
#if defined(RXNANO_DEC_BACKEND_FULL)
#include "rxnano_decimal_full.inc"
#elif defined(RXNANO_DEC_BACKEND_BCD370)
#include "rxnano_decimal_bcd370.inc"
#endif

#if !defined(RXNANO_DEC_BACKEND_FULL)
static void bd_init_n(nano_bigdec *v, int n) {
    int i;
    for (i = 0; i < n; i++) bd_init(&v[i]);
}

static void bd_free_n(rxnano_vm *vm, nano_bigdec *v, int n) {
    int i;
    for (i = 0; i < n; i++) bd_free(vm, &v[i]);
}
#endif

static void nano_round_u64_fast(uint64_t *rc, int32_t *rexp, int *rdig,
                                int32_t prec, int half_even) {
    if (*rdig > prec) {
        int drop = *rdig - (int)prec;
        uint64_t p10 = NANO_POW10_U64[drop];
        uint64_t q = *rc / p10;
        uint64_t rem = *rc - q * p10;
        uint64_t half = p10 >> 1u;
        int rup = half_even ? (rem > half || (rem == half && (q & 1u) != 0u))
                            : (rem >= half);
        *rc = q + (uint64_t)rup;
        *rexp += drop;
        *rdig = nano_count_digits_u64(*rc);
        if (*rdig > prec) {
            *rc /= 10u;
            *rexp += 1;
            *rdig = (int)prec;
        }
    }
}

int nano_dec_add_sub(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                     const nano_value *b, int subtract, const nano_num_ctx *ctx, int *out_sig) {
    int32_t prec = nano_ctx_digits(ctx);
    int half_even = nano_is_half_even(ctx);
    if (out_sig) *out_sig = RXSIGNAL_NONE;

    /* Tier-1 64-bit zero-allocation fast path for DIGITS 1..9 */
    if (prec <= 9 &&
        a->kind == NANO_KIND_DEC_INLINE && b->kind == NANO_KIND_DEC_INLINE &&
        !((a->dec_meta | b->dec_meta) & NANO_DMETA_SPECIAL)) {
        int da = (int)(a->dec_meta & NANO_DMETA_DIGMASK);
        int db = (int)(b->dec_meta & NANO_DMETA_DIGMASK);
        int32_t ea = (int32_t)a->meta_i16;
        int32_t eb = (int32_t)b->meta_i16;
        int32_t diff = (ea >= eb) ? (ea - eb) : (eb - ea);
        if (da <= prec && db <= prec && diff <= 9 &&
            ea >= -29000 && ea <= 29000 && eb >= -29000 && eb <= 29000) {
            uint64_t ca = a->u.dec_u64;
            uint64_t cb = b->u.dec_u64;
            uint8_t na = (a->dec_meta & NANO_DMETA_NEG) ? 1u : 0u;
            uint8_t nb = ((b->dec_meta & NANO_DMETA_NEG) ? 1u : 0u) ^ (subtract ? 1u : 0u);
            int32_t rexp = (ea <= eb) ? ea : eb;
            uint64_t rc;
            uint8_t rneg = 0u;
            int rdig;

            if (ea > eb && ca != 0u) ca *= NANO_POW10_U64[ea - eb];
            else if (eb > ea && cb != 0u) cb *= NANO_POW10_U64[eb - ea];

            if (ca == 0u && cb == 0u) {
                return nano_store_inline_dec(vm, dst, 0u, rexp, 1, 0u, NANO_DSPEC_NONE, 0);
            }
            if (na == nb) {
                rc = ca + cb;
                rneg = na;
            } else if (ca > cb) {
                rc = ca - cb;
                rneg = na;
            } else if (cb > ca) {
                rc = cb - ca;
                rneg = nb;
            } else {
                return nano_store_inline_dec(vm, dst, 0u, rexp, 1, 0u, NANO_DSPEC_NONE, 0);
            }
            rdig = nano_count_digits_u64(rc);
            nano_round_u64_fast(&rc, &rexp, &rdig, prec, half_even);
            return nano_store_inline_dec(vm, dst, rc, rexp, rdig, rneg, NANO_DSPEC_NONE, 0);
        }
    }

#if defined(RXNANO_DEC_BACKEND_FULL)
    return nfull_add_sub(vm, dst, a, b, subtract, ctx, out_sig);
#else
#if defined(RXNANO_DEC_BACKEND_BCD370)
    {
        int bcd_rc = RXNANO_OK;
        if (nbcd_try_add_sub(vm, dst, a, b, subtract, prec, half_even, &bcd_rc))
            return bcd_rc;
    }
#endif
    {
        nano_bigdec w[3];
        int rc = RXNANO_ERR_NOMEM;
        bd_init_n(w, 3);
        if (bd_unpack(vm, a, ctx, &w[0], out_sig) &&
            bd_unpack(vm, b, ctx, &w[1], out_sig)) {
            if (subtract) w[1].neg ^= 1u;
            if (bd_add_sub_core(vm, &w[2], &w[0], &w[1], prec, half_even, 1, out_sig))
                rc = bd_store(vm, dst, &w[2], 0);
        }
        bd_free_n(vm, w, 3);
        return rc;
    }
#endif
}

int nano_dec_mul(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                 const nano_value *b, const nano_num_ctx *ctx, int *out_sig) {
    int32_t prec = nano_ctx_digits(ctx);
    int half_even = nano_is_half_even(ctx);
    if (out_sig) *out_sig = RXSIGNAL_NONE;

    /* Tier-1 pure 64-bit fast path when both <= prec <= 9 (product <= 18 digits < 10^18) */
    if (prec <= 9 &&
        a->kind == NANO_KIND_DEC_INLINE && b->kind == NANO_KIND_DEC_INLINE &&
        !((a->dec_meta | b->dec_meta) & NANO_DMETA_SPECIAL)) {
        int da = (int)(a->dec_meta & NANO_DMETA_DIGMASK);
        int db = (int)(b->dec_meta & NANO_DMETA_DIGMASK);
        int32_t ea = (int32_t)a->meta_i16;
        int32_t eb = (int32_t)b->meta_i16;
        if (da <= prec && db <= prec && da + db <= 18 &&
            ea >= -14000 && ea <= 14000 && eb >= -14000 && eb <= 14000) {
            uint64_t ca = a->u.dec_u64;
            uint64_t cb = b->u.dec_u64;
            uint8_t rneg = (uint8_t)(((a->dec_meta ^ b->dec_meta) & NANO_DMETA_NEG) != 0u);
            uint64_t rc = ca * cb;
            int32_t rexp = ea + eb;
            int rdig;
            if (rc == 0u) {
                return nano_store_inline_dec(vm, dst, 0u, 0, 1, 0u, NANO_DSPEC_NONE, 0);
            }
            rdig = nano_count_digits_u64(rc);
            nano_round_u64_fast(&rc, &rexp, &rdig, prec, half_even);
            return nano_store_inline_dec(vm, dst, rc, rexp, rdig, rneg, NANO_DSPEC_NONE, 0);
        }
    }

#if defined(RXNANO_DEC_BACKEND_FULL)
    return nfull_mul(vm, dst, a, b, ctx, out_sig);
#else
#if defined(RXNANO_DEC_BACKEND_BCD370)
    {
        int bcd_rc = RXNANO_OK;
        if (nbcd_try_mul(vm, dst, a, b, prec, half_even, &bcd_rc))
            return bcd_rc;
    }
#endif
    {
        nano_bigdec w[3];
        int rc = RXNANO_ERR_NOMEM;
        bd_init_n(w, 3);
        if (bd_unpack(vm, a, ctx, &w[0], out_sig) &&
            bd_unpack(vm, b, ctx, &w[1], out_sig) &&
            bd_mul_core(vm, &w[2], &w[0], &w[1], prec, half_even, 1, out_sig))
            rc = bd_store(vm, dst, &w[2], 0);
        bd_free_n(vm, w, 3);
        return rc;
    }
#endif
}

int nano_dec_div(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                 const nano_value *b, int div_mode, const nano_num_ctx *ctx, int *out_sig) {
    if (out_sig) *out_sig = RXSIGNAL_NONE;
#if defined(RXNANO_DEC_BACKEND_FULL)
    return nfull_div(vm, dst, a, b, div_mode, ctx, out_sig);
#else
#if defined(RXNANO_DEC_BACKEND_BCD370)
    {
        int bcd_rc = RXNANO_OK;
        if (nbcd_try_div(vm, dst, a, b, div_mode, nano_ctx_digits(ctx),
                         nano_is_half_even(ctx), &bcd_rc))
            return bcd_rc;
    }
#endif
    {
        nano_bigdec w[3];
        int rc = RXNANO_ERR_NOMEM;
        bd_init_n(w, 3);
        if (bd_unpack(vm, a, ctx, &w[0], out_sig) &&
            bd_unpack(vm, b, ctx, &w[1], out_sig) &&
            bd_div_core(vm, &w[2], &w[0], &w[1], div_mode, nano_ctx_digits(ctx),
                        nano_is_half_even(ctx), 1, out_sig))
            rc = bd_store(vm, dst, &w[2], 0);
        bd_free_n(vm, w, 3);
        return rc;
    }
#endif
}

/* =========================================================================
 * Arbitrary-Precision Whole & Fractional DPOW (Zero decNumber / Zero libm cap)
 * ========================================================================= */
#if !defined(RXNANO_DEC_BACKEND_FULL)
static int bd_add_ip(rxnano_vm *vm, nano_bigdec *acc, nano_bigdec *rhs, int32_t wp) {
    nano_bigdec t;
    int ok;
    bd_init(&t);
    ok = bd_add_sub_core(vm, &t, acc, rhs, wp, 1, 0, NULL) && bd_copy(vm, acc, &t);
    bd_free(vm, &t);
    return ok;
}

static int bd_mul_ip(rxnano_vm *vm, nano_bigdec *acc, nano_bigdec *rhs,
                     int32_t wp, int chk, int *sig) {
    nano_bigdec t;
    int ok;
    bd_init(&t);
    ok = bd_mul_core(vm, &t, acc, rhs, wp, 1, chk, sig) && bd_copy(vm, acc, &t);
    bd_free(vm, &t);
    return ok;
}

static int bd_div_ip(rxnano_vm *vm, nano_bigdec *acc, nano_bigdec *rhs,
                     int32_t wp, int chk, int *sig) {
    nano_bigdec t;
    int ok;
    bd_init(&t);
    ok = bd_div_core(vm, &t, acc, rhs, 0, wp, 1, chk, sig) && bd_copy(vm, acc, &t);
    bd_free(vm, &t);
    return ok;
}

static int bd_mul_u64_ip(rxnano_vm *vm, nano_bigdec *acc, uint64_t u,
                         int32_t exp10, uint8_t neg, int32_t wp) {
    nano_bigdec k;
    bd_init(&k);
    bd_set_u64(&k, u, exp10, neg);
    return bd_mul_ip(vm, acc, &k, wp, 0, NULL);
}

static int bd_div_u64_ip(rxnano_vm *vm, nano_bigdec *acc, uint64_t u, int32_t wp) {
    nano_bigdec k;
    bd_init(&k);
    bd_set_u64(&k, u, 0, 0u);
    return bd_div_ip(vm, acc, &k, wp, 0, NULL);
}

/* Compute 2 * atanh(num / den) = 2 * sum_{k>=0} (num/den)^{2k+1} / (2k+1) for small integers */
static int bd_atanh2_rat(rxnano_vm *vm, nano_bigdec *out,
                         uint32_t num, uint32_t den, int32_t work_p) {
    /* w[0]=term, w[1]=sum, w[2]=div_t */
    nano_bigdec w[3];
    int32_t wp = work_p + 4;
    uint64_t sq_n = (uint64_t)num * (uint64_t)num;
    uint64_t sq_d = (uint64_t)den * (uint64_t)den;
    uint32_t k;
    int ok = 0;

    bd_init_n(w, 3);
    bd_set_u64(&w[0], (uint64_t)num * 2u, 0, 0u);
    if (!bd_div_u64_ip(vm, &w[0], den, wp) || !bd_copy(vm, &w[1], &w[0])) goto done;

    for (k = 1u; k < 4000u; k++) {
        if (!bd_mul_u64_ip(vm, &w[0], sq_n, 0, 0u, wp) ||
            !bd_div_u64_ip(vm, &w[0], sq_d, wp)) goto done;
        if (bd_is_zero(&w[0]) || (int64_t)w[0].exp + (int64_t)w[0].digits - 1 < -(work_p + 3))
            break;
        if (!bd_copy(vm, &w[2], &w[0]) ||
            !bd_div_u64_ip(vm, &w[2], (uint64_t)(2u * k + 1u), wp) ||
            !bd_add_ip(vm, &w[1], &w[2], wp)) goto done;
    }
    ok = bd_copy(vm, out, &w[1]);

done:
    bd_free_n(vm, w, 3);
    return ok;
}

/* Compute ln(x) for positive finite x at precision work_p */
static int bd_ln(rxnano_vm *vm, nano_bigdec *out, const nano_bigdec *x_in, int32_t work_p) {
    /* w[0]=m/u, w[1]=u2, w[2]=term/tmp, w[3]=sum, w[4]=ln125, w[5]=aux */
    nano_bigdec w[6], one;
    int32_t wp = work_p + 4;
    int64_t k10;
    int c_steps = 0, ok = 0;
    uint32_t j;

    bd_init_n(w, 6);
    if (!bd_copy(vm, &w[0], x_in)) goto done;
    w[0].neg = 0u;
    /* Normalize m into [0.1, 1.0): m * 10^{k10} == x_in -> m.exp = -(int32_t)m.digits */
    k10 = (int64_t)w[0].exp + (int64_t)w[0].digits;
    w[0].exp = -(int32_t)w[0].digits;

    /* Multiply m by 1.25 (0..11 times) while m < 0.89 (top 2 decimal digits < 89) */
    while (c_steps < 12 && (int64_t)w[0].exp + (int64_t)w[0].digits == 0) {
        unsigned int d0 = bd_get_digit_lsd(&w[0], w[0].digits - 1u);
        unsigned int d1 = (w[0].digits >= 2u) ? bd_get_digit_lsd(&w[0], w[0].digits - 2u) : 0u;
        if (d0 * 10u + d1 >= 89u) break;
        if (!bd_mul_u64_ip(vm, &w[0], 125u, -2, 0u, wp)) goto done;
        c_steps++;
    }

    /* u = (m - 1) / (m + 1), |u| <= 0.062 -> ln(m) = 2 * sum u^{2j+1}/(2j+1) */
    if (!bd_copy(vm, &w[5], &w[0])) goto done;
    bd_init(&one);
    bd_set_u64(&one, 1u, 0, 1u);
    if (!bd_add_ip(vm, &w[0], &one, wp)) goto done;
    one.neg = 0u;
    if (!bd_add_ip(vm, &w[5], &one, wp) ||
        !bd_div_ip(vm, &w[0], &w[5], wp, 0, NULL) ||
        !bd_mul_core(vm, &w[1], &w[0], &w[0], wp, 1, 0, NULL) ||
        !bd_copy(vm, &w[2], &w[0]) ||
        !bd_mul_u64_ip(vm, &w[2], 2u, 0, 0u, wp) ||
        !bd_copy(vm, &w[3], &w[2])) goto done;

    for (j = 1u; j < 2000u; j++) {
        if (!bd_mul_ip(vm, &w[2], &w[1], wp, 0, NULL)) goto done;
        if (bd_is_zero(&w[2]) || (int64_t)w[2].exp + (int64_t)w[2].digits - 1 < -(work_p + 3))
            break;
        if (!bd_copy(vm, &w[5], &w[2]) ||
            !bd_div_u64_ip(vm, &w[5], (uint64_t)(2u * j + 1u), wp) ||
            !bd_add_ip(vm, &w[3], &w[5], wp)) goto done;
    }

    /* ln(1.25) = 2*atanh(1/9); ln(2) = 3*ln(1.25) + 2*atanh(3/253); ln(10) = 3*ln(2) + ln(1.25) */
    if (c_steps != 0 || k10 != 0) {
        if (!bd_atanh2_rat(vm, &w[4], 1u, 9u, wp)) goto done;
        if (c_steps != 0) {
            if (!bd_copy(vm, &w[5], &w[4]) ||
                !bd_mul_u64_ip(vm, &w[5], (uint64_t)c_steps, 0, 1u, wp) ||
                !bd_add_ip(vm, &w[3], &w[5], wp)) goto done;
        }
        if (k10 != 0) {
            uint64_t mag_k = (k10 < 0) ? (UINT64_C(0) - (uint64_t)k10) : (uint64_t)k10;
            if (!bd_atanh2_rat(vm, &w[5], 3u, 253u, wp) ||
                !bd_copy(vm, &w[2], &w[4]) ||
                !bd_mul_u64_ip(vm, &w[2], 3u, 0, 0u, wp) ||
                !bd_add_ip(vm, &w[2], &w[5], wp) ||
                !bd_mul_u64_ip(vm, &w[2], 3u, 0, 0u, wp) ||
                !bd_add_ip(vm, &w[2], &w[4], wp) ||
                !bd_mul_u64_ip(vm, &w[2], mag_k, 0, (uint8_t)(k10 < 0), wp) ||
                !bd_add_ip(vm, &w[3], &w[2], wp)) goto done;
        }
    }
    ok = bd_copy(vm, out, &w[3]);

done:
    bd_free_n(vm, w, 6);
    return ok;
}

/* Compute exp(z) at precision work_p via halving + Taylor series + squaring */
static int bd_exp(rxnano_vm *vm, nano_bigdec *out, const nano_bigdec *z_in,
                  int32_t work_p, int *out_sig) {
    /* w[0]=r, w[1]=sum, w[2]=term */
    nano_bigdec w[3];
    int32_t wp = work_p + 12;
    int halvings = 0, s, ok = 0;
    uint32_t j;

    if (bd_is_zero(z_in)) {
        bd_init(out);
        bd_set_u64(out, 1u, 0, 0u);
        return 1;
    }
    if ((int64_t)z_in->exp + (int64_t)z_in->digits - 1 > 9) {
        bd_init(out);
        if (z_in->neg) bd_set_u64(out, 0u, 0, 0u);
        else out->special = NANO_DSPEC_INF;
        if (out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
        return 1;
    }

    bd_init_n(w, 3);
    if (!bd_copy(vm, &w[0], z_in)) goto done;
    while (!bd_is_zero(&w[0]) && (int64_t)w[0].exp + (int64_t)w[0].digits - 1 >= -1 && halvings < 40) {
        if (!bd_mul_u64_ip(vm, &w[0], 5u, -1, 0u, wp)) goto done;
        halvings++;
    }

    bd_set_u64(&w[1], 1u, 0, 0u);
    bd_set_u64(&w[2], 1u, 0, 0u);
    for (j = 1u; j < 2000u; j++) {
        if (!bd_mul_ip(vm, &w[2], &w[0], wp, 0, NULL) ||
            !bd_div_u64_ip(vm, &w[2], j, wp)) goto done;
        if (bd_is_zero(&w[2]) || (int64_t)w[2].exp + (int64_t)w[2].digits - 1 < -(work_p + 11))
            break;
        if (!bd_add_ip(vm, &w[1], &w[2], wp)) goto done;
    }

    for (s = 0; s < halvings; s++) {
        if (!bd_mul_ip(vm, &w[1], &w[1], wp, 1, out_sig)) goto done;
        if (w[1].special != NANO_DSPEC_NONE || bd_is_zero(&w[1])) break;
    }
    ok = bd_copy(vm, out, &w[1]);

done:
    bd_free_n(vm, w, 3);
    return ok;
}
#endif /* !RXNANO_DEC_BACKEND_FULL */

int nano_dec_pow(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                 const nano_value *b, const nano_num_ctx *ctx, int *out_sig) {
#if defined(RXNANO_DEC_BACKEND_FULL)
    if (out_sig) *out_sig = RXSIGNAL_NONE;
    return nfull_pow(vm, dst, a, b, ctx, out_sig);
#else
    nano_bigdec w[5]; /* 0=ba, 1=bb, 2=br, 3=acc/lnx, 4=cur/prod */
    int32_t prec = nano_ctx_digits(ctx);
    int half_even = nano_is_half_even(ctx);
    int is_classic = (ctx && ctx->standard == NANO_NUM_STD_CLASSIC);
    int is_whole = 0;
    int rc = RXNANO_OK;

    if (out_sig) *out_sig = RXSIGNAL_NONE;
    bd_init_n(w, 5);
    if (!bd_unpack(vm, a, ctx, &w[0], out_sig) ||
        !bd_unpack(vm, b, ctx, &w[1], out_sig) ||
        !bd_round(vm, &w[0], prec, half_even, 1, out_sig) ||
        !bd_round(vm, &w[1], prec, half_even, 1, out_sig)) {
        rc = RXNANO_ERR_NOMEM;
        goto cleanup;
    }

    if (w[0].special == NANO_DSPEC_NAN || w[1].special == NANO_DSPEC_NAN) {
        w[2].special = NANO_DSPEC_NAN;
        rc = bd_store(vm, dst, &w[2], 0);
        goto cleanup;
    }

    if (w[1].special == NANO_DSPEC_NONE) {
        bd_strip_trailing_zeros(&w[1], 0);
        if (bd_is_zero(&w[1]) || w[1].exp >= 0) is_whole = 1;
    }

    if (is_classic && !is_whole) {
        w[2].special = NANO_DSPEC_NAN;
        if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        rc = bd_store(vm, dst, &w[2], 0);
        goto cleanup;
    }

    if (bd_is_zero(&w[1])) {
        if (w[0].special == NANO_DSPEC_INF && !is_classic) {
            w[2].special = NANO_DSPEC_NAN;
            if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        } else {
            bd_set_u64(&w[2], 1u, 0, 0u);
        }
        rc = bd_store(vm, dst, &w[2], 0);
        goto cleanup;
    }

    if (bd_is_zero(&w[0])) {
        if (w[1].neg) {
            w[2].special = NANO_DSPEC_INF;
            if (out_sig) *out_sig = RXSIGNAL_DIVISION_BY_ZERO;
        } else {
            bd_set_u64(&w[2], 0u, 0, 0u);
        }
        rc = bd_store(vm, dst, &w[2], 0);
        goto cleanup;
    }

    /* Whole-number exponent fitting in 64-bit integer: ANSI square-and-multiply */
    if (is_whole && (int64_t)w[1].digits + w[1].exp <= 12) {
        uint64_t n = 0u;
        uint32_t i;
        int32_t e, work_p;
        for (i = w[1].nlimbs; i > 0u; i--) n = n * NANO_DEC_RADIX + w[1].limbs[i - 1u];
        for (e = 0; e < w[1].exp; e++) n *= 10u;

        if (w[0].exp == 0 && w[0].nlimbs == 1u && w[0].limbs[0] == 1u) {
            bd_set_u64(&w[2], 1u, 0, (uint8_t)(w[0].neg && (n & 1u)));
            rc = bd_store(vm, dst, &w[2], 0);
            goto cleanup;
        }

        work_p = prec + (int32_t)w[1].digits + w[1].exp + 5;
        bd_set_u64(&w[3], 1u, 0, 0u);
        if (!bd_copy(vm, &w[4], &w[0])) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
        while (n > 0u) {
            if (n & 1u) {
                if (!bd_mul_ip(vm, &w[3], &w[4], work_p, 1, out_sig)) {
                    rc = RXNANO_ERR_NOMEM; goto cleanup;
                }
                if (w[3].special != NANO_DSPEC_NONE || bd_is_zero(&w[3])) break;
            }
            n >>= 1u;
            if (n > 0u) {
                if (!bd_mul_ip(vm, &w[4], &w[4], work_p, 1, out_sig)) {
                    rc = RXNANO_ERR_NOMEM; goto cleanup;
                }
                if (w[4].special != NANO_DSPEC_NONE || bd_is_zero(&w[4])) {
                    if (w[4].special == NANO_DSPEC_INF) {
                        w[3].special = NANO_DSPEC_INF;
                        w[3].neg = 0u;
                    } else {
                        bd_set_u64(&w[3], 0u, 0, 0u);
                    }
                    break;
                }
            }
        }
        if (w[1].neg && (!out_sig || *out_sig == RXSIGNAL_NONE)) {
            bd_set_u64(&w[2], 1u, 0, 0u);
            if (!bd_div_ip(vm, &w[2], &w[3], work_p, 1, out_sig)) {
                rc = RXNANO_ERR_NOMEM; goto cleanup;
            }
        } else {
            if (w[1].neg && w[3].special == NANO_DSPEC_INF) {
                if (out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
                bd_set_u64(&w[3], 0u, 0, 0u);
            } else if (w[1].neg && bd_is_zero(&w[3])) {
                if (out_sig) *out_sig = RXSIGNAL_OVERFLOW_UNDERFLOW;
                w[3].special = NANO_DSPEC_INF;
            }
            if (!bd_copy(vm, &w[2], &w[3])) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
        }
        if (!bd_round(vm, &w[2], prec, half_even, 1, out_sig)) {
            rc = RXNANO_ERR_NOMEM; goto cleanup;
        }
        if (w[2].special == NANO_DSPEC_NONE && !bd_is_zero(&w[2]) && w[2].exp < 0)
            bd_strip_trailing_zeros(&w[2], 0);
        rc = bd_store(vm, dst, &w[2], 0);
        goto cleanup;
    }

    /* Fractional exponent (COMMON standard): exp(bb * ln(ba)) */
    if (w[0].neg && !is_whole) {
        w[2].special = NANO_DSPEC_NAN;
        if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        rc = bd_store(vm, dst, &w[2], 0);
        goto cleanup;
    }
    if (w[0].exp == 0 && w[0].nlimbs == 1u && w[0].limbs[0] == 1u && !w[0].neg) {
        bd_set_u64(&w[2], 1u, 0, 0u);
        rc = bd_store(vm, dst, &w[2], 0);
        goto cleanup;
    }
    {
        int32_t math_p = (prec > 999 ? 999 : prec) + 10;
        uint8_t res_neg = (uint8_t)(w[0].neg && is_whole && (w[1].limbs[0] & 1u) != 0u && w[1].exp == 0);
        if (!bd_ln(vm, &w[3], &w[0], math_p) ||
            !bd_mul_core(vm, &w[4], &w[1], &w[3], math_p, 1, 0, NULL) ||
            !bd_exp(vm, &w[2], &w[4], math_p, out_sig)) {
            rc = RXNANO_ERR_NOMEM; goto cleanup;
        }
        w[2].neg = bd_is_zero(&w[2]) ? 0u : res_neg;
        if (!bd_round(vm, &w[2], prec, half_even, 1, out_sig)) {
            rc = RXNANO_ERR_NOMEM; goto cleanup;
        }
        if (w[2].special == NANO_DSPEC_NONE && !bd_is_zero(&w[2]) && w[2].exp < 0)
            bd_strip_trailing_zeros(&w[2], 0);
        rc = bd_store(vm, dst, &w[2], 0);
    }

cleanup:
    bd_free_n(vm, w, 5);
    return rc;
#endif
}

int nano_dec_compare(rxnano_vm *vm, const nano_value *a, const nano_value *b,
                     const nano_num_ctx *ctx, int *out_cmp, int *out_sig) {
    int32_t prec = nano_ctx_digits(ctx);
    int32_t fuzz = (ctx && ctx->fuzz > 0 && ctx->fuzz < prec) ? ctx->fuzz : 0;
    int32_t eff_prec = prec - fuzz;
    int half_even = nano_is_half_even(ctx);
    nano_bigdec ba, bb, diff;

    if (out_sig) *out_sig = RXSIGNAL_NONE;
    *out_cmp = 0;

    /* Fast inline Tier-1 path when fuzz == 0 and both fit in <= 9 digits */
    if (fuzz == 0 && prec <= 9 &&
        a->kind == NANO_KIND_DEC_INLINE && b->kind == NANO_KIND_DEC_INLINE &&
        !((a->dec_meta | b->dec_meta) & NANO_DMETA_SPECIAL)) {
        int da = (int)(a->dec_meta & NANO_DMETA_DIGMASK);
        int db = (int)(b->dec_meta & NANO_DMETA_DIGMASK);
        if (da <= prec && db <= prec) {
            uint64_t ca = a->u.dec_u64;
            uint64_t cb = b->u.dec_u64;
            uint8_t na = (a->dec_meta & NANO_DMETA_NEG) ? 1u : 0u;
            uint8_t nb = (b->dec_meta & NANO_DMETA_NEG) ? 1u : 0u;
            if (ca == 0u && cb == 0u) { *out_cmp = 0; return RXNANO_OK; }
            if (ca == 0u) { *out_cmp = nb ? 1 : -1; return RXNANO_OK; }
            if (cb == 0u) { *out_cmp = na ? -1 : 1; return RXNANO_OK; }
            if (na != nb) { *out_cmp = na ? -1 : 1; return RXNANO_OK; }
            {
                int32_t sa = (int32_t)a->meta_i16 + da - 1;
                int32_t sb = (int32_t)b->meta_i16 + db - 1;
                int mag_cmp;
                if (sa != sb) mag_cmp = (sa > sb) ? 1 : -1;
                else {
                    uint64_t sa_c = ca * NANO_POW10_U64[9 - da];
                    uint64_t sb_c = cb * NANO_POW10_U64[9 - db];
                    mag_cmp = (sa_c > sb_c) ? 1 : ((sa_c < sb_c) ? -1 : 0);
                }
                *out_cmp = na ? -mag_cmp : mag_cmp;
                return RXNANO_OK;
            }
        }
    }

#if defined(RXNANO_DEC_BACKEND_FULL)
    (void)eff_prec; (void)half_even; (void)ba; (void)bb; (void)diff;
    return nfull_compare(vm, a, b, ctx, out_cmp, out_sig);
#else
#if defined(RXNANO_DEC_BACKEND_BCD370)
    if (nbcd_try_compare(a, b, eff_prec, half_even, out_cmp))
        return RXNANO_OK;
#endif
    bd_init(&diff);
    if (!bd_unpack(vm, a, ctx, &ba, out_sig) ||
        !bd_unpack(vm, b, ctx, &bb, out_sig)) {
        bd_free(vm, &ba); bd_free(vm, &bb); bd_free(vm, &diff);
        return RXNANO_ERR_NOMEM;
    }
    if (ba.special == NANO_DSPEC_NAN || bb.special == NANO_DSPEC_NAN) {
        if (out_sig) *out_sig = RXSIGNAL_CONVERSION_ERROR;
        *out_cmp = -2; /* Unordered NaN */
        bd_free(vm, &ba); bd_free(vm, &bb); bd_free(vm, &diff);
        return RXNANO_OK;
    }
    bb.neg ^= 1u;
    if (!bd_add_sub_core(vm, &diff, &ba, &bb, eff_prec, half_even, 0, NULL)) {
        bd_free(vm, &ba); bd_free(vm, &bb); bd_free(vm, &diff);
        return RXNANO_ERR_NOMEM;
    }
    if (bd_is_zero(&diff)) *out_cmp = 0;
    else *out_cmp = diff.neg ? -1 : 1;
    bd_free(vm, &ba); bd_free(vm, &bb); bd_free(vm, &diff);
    return RXNANO_OK;
#endif
}

/* Rexx non-strict comparison (REQ..RLTE): numeric if both parse as numbers,
 * otherwise leading/trailing-space-trimmed & space-padded string comparison. */
int nano_rexx_loose_compare(rxnano_vm *vm, const nano_value *a, const nano_value *b,
                            const nano_num_ctx *ctx, int *out_cmp) {
    const char *sa, *sb;
    size_t la, lb;
    nano_bigdec da, db, diff;
    int err_a = 0, err_b = 0;

    nano_get_str_view(a, &sa, &la, NULL);
    nano_get_str_view(b, &sb, &lb, NULL);

    if (la > 0u && lb > 0u) {
        int pa = bd_parse_str(vm, sa, la, &da, &err_a);
        if (pa == 0) { bd_free(vm, &da); return RXNANO_ERR_NOMEM; }
        if (!err_a && da.special == NANO_DSPEC_NONE) {
            int pb = bd_parse_str(vm, sb, lb, &db, &err_b);
            if (pb == 0) { bd_free(vm, &da); bd_free(vm, &db); return RXNANO_ERR_NOMEM; }
            if (!err_b && db.special == NANO_DSPEC_NONE) {
                int32_t prec = nano_ctx_digits(ctx);
                int32_t fuzz = (ctx && ctx->fuzz > 0 && ctx->fuzz < prec) ? ctx->fuzz : 0;
                bd_init(&diff);
                db.neg ^= 1u;
                if (!bd_add_sub_core(vm, &diff, &da, &db, prec - fuzz,
                                     nano_is_half_even(ctx), 0, NULL)) {
                    bd_free(vm, &da); bd_free(vm, &db); bd_free(vm, &diff);
                    return RXNANO_ERR_NOMEM;
                }
                *out_cmp = bd_is_zero(&diff) ? 0 : (diff.neg ? -1 : 1);
                bd_free(vm, &da); bd_free(vm, &db); bd_free(vm, &diff);
                return RXNANO_OK;
            }
            bd_free(vm, &db);
        }
        bd_free(vm, &da);
    }

    /* Non-strict Rexx string compare: strip leading spaces, pad shorter with ' ' */
    {
        size_t ia = 0u, ib = 0u, n, k;
        while (ia < la && sa[ia] == ' ') ia++;
        while (ib < lb && sb[ib] == ' ') ib++;
        sa += ia; la -= ia;
        sb += ib; lb -= ib;
        n = (la > lb) ? la : lb;
        for (k = 0u; k < n; k++) {
            unsigned char ca = (k < la) ? (unsigned char)sa[k] : (unsigned char)' ';
            unsigned char cb = (k < lb) ? (unsigned char)sb[k] : (unsigned char)' ';
            if (ca != cb) {
                *out_cmp = (ca > cb) ? 1 : -1;
                return RXNANO_OK;
            }
        }
        *out_cmp = 0;
        return RXNANO_OK;
    }
}

/* Canonical normalized decimal key for JUMPN (.jtable numeric switch) */
int nano_dec_canonical_key(rxnano_vm *vm, const nano_value *src, const nano_num_ctx *ctx,
                           char *buf, size_t cap, size_t *out_len) {
    const char *sp;
    size_t sl;
    nano_bigdec b;
    int syn_err = 0;

    *out_len = 0u;
    if (src->kind == NANO_KIND_DEC_INLINE || src->kind == NANO_KIND_DEC_HEAP ||
        src->kind == NANO_KIND_INT64) {
        int sig = 0;
        if (!bd_unpack(vm, src, ctx, &b, &sig)) { bd_free(vm, &b); return 0; }
    } else {
        nano_get_str_view(src, &sp, &sl, NULL);
        if (sl == 0u) return 0;
        if (!bd_parse_str(vm, sp, sl, &b, &syn_err) || syn_err) {
            bd_free(vm, &b);
            return 0;
        }
    }
    if (b.special != NANO_DSPEC_NONE) { bd_free(vm, &b); return 0; }
    if (!bd_round(vm, &b, nano_ctx_digits(ctx), nano_is_half_even(ctx), 0, NULL)) {
        bd_free(vm, &b); return 0;
    }
    if (bd_is_zero(&b)) {
        if (cap < 2u) { bd_free(vm, &b); return 0; }
        buf[0] = '0'; buf[1] = '\0';
        *out_len = 1u;
        bd_free(vm, &b);
        return 1;
    }
    bd_strip_trailing_zeros(&b, NANO_DEC_EMAX);
    /* Canonical JUMPN format matches rxvm_jtable_canonical_numeric:
     * normalized scientific "[-]d[.ddd]E+exp" or plain? Let's format via standard
     * SCIENTIFIC uppercase Ectx so JUMPN matches assembler's canonical key! */
    {
        nano_value tv;
        nano_num_ctx kctx;
        char *hbuf = NULL;
        size_t flen = 0u;
        nano_val_init(&tv);
        if (bd_store(vm, &tv, &b, 0) != RXNANO_OK) { bd_free(vm, &b); return 0; }
        bd_free(vm, &b);
        kctx.digits = nano_ctx_digits(ctx);
        kctx.fuzz = 0;
        kctx.form = NANO_NUM_FORM_SCI;
        kctx.casetype = NANO_NUM_CASE_UPPER;
        kctx.standard = ctx ? ctx->standard : NANO_NUM_STD_COMMON;
        if (nano_dec_to_str(vm, &tv, &kctx, buf, cap, &hbuf, &flen) != RXNANO_OK) {
            nano_val_clear(vm, &tv);
            return 0;
        }
        nano_val_clear(vm, &tv);
        if (hbuf) {
            if (flen >= cap) { nano_free(vm, hbuf); return 0; }
            memcpy(buf, hbuf, flen + 1u);
            nano_free(vm, hbuf);
        }
        *out_len = flen;
        return 1;
    }
}
