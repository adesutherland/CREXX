/*
 * cREXX License (MIT)
 *
 * Selectable S/370 16-Byte Packed Decimal (BCD) backend for rxnano
 * (-DRXNANO_DECIMAL_BACKEND=bcd370 -> RXNANO_DEC_BACKEND_BCD370=1).
 *
 * Three-tier representation inside unchanged 16 B (ILP32) / 24 B (LP64) nano_value:
 *   - Tier 1 (1..18 digits, |exp| <= 30000): 0-heap NANO_KIND_DEC_INLINE.
 *   - Tier 2 (19..31 digits, |exp| <= 10^8): 16-byte S/370 Big-Endian Packed BCD
 *     (31 BCD digits + 0x0C/0x0D sign nibble) stored in nano_dec (NANO_DSPEC_BCD16,
 *     num_limbs = 8).
 *   - Tier 3 (> 31 digits, wide exponents, fractional DPOW, NaN/Inf): promotes
 *     seamlessly to rxnano's zero-decNumber base-10^4 nano_bigdec engine.
 *
 * Optional hardware S/370 / ESA/390 / z/Arch inline assembly (RXNANO_BCD370_HW_ASM)
 * uses authentic S/370 conditional branches (BC) rather than 31-bit-XA IPM so the
 * sequence is valid on 24-bit System/370 as well as 31/64-bit mainframes.
 */

#define NBCD_MAX_DIGITS 31
#define NBCD_SAFE_EXP   100000000
#define NBCD_SIGN_PLUS  0x0Cu
#define NBCD_SIGN_MINUS 0x0Du

typedef struct nbcd_num {
    int32_t exp;
    uint8_t digits; /* 1..31 */
    uint8_t neg;    /* 0 or 1 */
    uint8_t bcd[16];/* Big-endian S/370 Packed BCD: 31 digits + sign in bcd[15]&0xF */
} nbcd_num;

NANO_INLINE uint8_t nbcd_get_digit(const uint8_t *bcd, int nbytes, int k) {
    int nib = (2 * nbytes - 2) - k;
    uint8_t byte = bcd[nib >> 1];
    return (nib & 1) ? (uint8_t)(byte & 0x0Fu) : (uint8_t)(byte >> 4u);
}

NANO_INLINE void nbcd_set_digit(uint8_t *bcd, int nbytes, int k, uint8_t d) {
    int nib = (2 * nbytes - 2) - k;
    int idx = nib >> 1;
    if (nib & 1) bcd[idx] = (uint8_t)((bcd[idx] & 0xF0u) | (d & 0x0Fu));
    else         bcd[idx] = (uint8_t)((bcd[idx] & 0x0Fu) | ((d & 0x0Fu) << 4u));
}

NANO_INLINE int nbcd_sign_is_neg(uint8_t s) {
    return s == 0x0Du || s == 0x0Bu;
}

NANO_INLINE void nbcd_set_sign(uint8_t *bcd, int nbytes, int neg) {
    bcd[nbytes - 1] = (uint8_t)((bcd[nbytes - 1] & 0xF0u) |
                                (neg ? NBCD_SIGN_MINUS : NBCD_SIGN_PLUS));
}

NANO_INLINE void nbcd_zero(uint8_t *bcd, int nbytes, int neg) {
    memset(bcd, 0, (size_t)nbytes);
    bcd[nbytes - 1] = neg ? NBCD_SIGN_MINUS : NBCD_SIGN_PLUS;
}

static int nbcd_is_zero(const uint8_t *bcd, int nbytes) {
    int i;
    for (i = 0; i < nbytes - 1; i++) {
        if (bcd[i] != 0u) return 0;
    }
    return (bcd[nbytes - 1] & 0xF0u) == 0u;
}

static int nbcd_count_digits(const uint8_t *bcd, int nbytes) {
    int k, max_d = 2 * nbytes - 1;
    for (k = max_d - 1; k > 0; k--) {
        if (nbcd_get_digit(bcd, nbytes, k) != 0u) return k + 1;
    }
    return 1;
}

static int nbcd_cmp_mag(const uint8_t *a, const uint8_t *b, int nbytes) {
    int i;
    uint8_t al, bl;
    for (i = 0; i < nbytes - 1; i++) {
        if (a[i] != b[i]) return (a[i] > b[i]) ? 1 : -1;
    }
    al = (uint8_t)(a[nbytes - 1] & 0xF0u);
    bl = (uint8_t)(b[nbytes - 1] & 0xF0u);
    return (al > bl) ? 1 : (al < bl ? -1 : 0);
}

#if (defined(__s390__) || defined(__s390x__) || defined(__zarch__) || defined(__i370__)) && \
    defined(__GNUC__) && defined(RXNANO_BCD370_HW_ASM)
#define NBCD_USE_HW_ASM 1
/* Pure 24-bit S/370 compatible AP/SP/CP using BC conditional branches (no XA-only IPM). */
static int nbcd_hw_ap16(uint8_t dst[16], const uint8_t src[16]) {
    int ovf = 0;
    __asm__ volatile (
        "ap 0(16,%1),0(16,%2)\n\t"
        "bc 14,1f\n\t"
        "la %0,1\n"
        "1:"
        : "+d"(ovf)
        : "a"(dst), "a"(src)
        : "memory", "cc");
    return ovf;
}

static int nbcd_hw_sp16(uint8_t dst[16], const uint8_t src[16]) {
    int ovf = 0;
    __asm__ volatile (
        "sp 0(16,%1),0(16,%2)\n\t"
        "bc 14,1f\n\t"
        "la %0,1\n"
        "1:"
        : "+d"(ovf)
        : "a"(dst), "a"(src)
        : "memory", "cc");
    return ovf;
}

static int nbcd_hw_cp16(const uint8_t a[16], const uint8_t b[16]) {
    int res = 0;
    __asm__ volatile (
        "cp 0(16,%1),0(16,%2)\n\t"
        "bc 8,2f\n\t"
        "bc 4,1f\n\t"
        "la %0,1\n\t"
        "bc 15,2f\n"
        "1:\n\t"
        "la %0,1\n\t"
        "lcr %0,%0\n"
        "2:"
        : "+d"(res)
        : "a"(a), "a"(b)
        : "cc");
    return res;
}
#else
#define NBCD_USE_HW_ASM 0
#endif

static uint8_t nbcd_add_mag(uint8_t *dst, const uint8_t *a, const uint8_t *b, int nbytes) {
    uint8_t carry = 0u;
    uint8_t sign = (uint8_t)(a[nbytes - 1] & 0x0Fu);
    int i;
    if (sign < 0x0Au) sign = NBCD_SIGN_PLUS;
    {
        uint8_t d = (uint8_t)((a[nbytes - 1] >> 4u) + (b[nbytes - 1] >> 4u));
        if (d >= 10u) { d = (uint8_t)(d - 10u); carry = 1u; }
        dst[nbytes - 1] = (uint8_t)((d << 4u) | sign);
    }
    for (i = nbytes - 2; i >= 0; i--) {
        uint8_t lo = (uint8_t)((a[i] & 0x0Fu) + (b[i] & 0x0Fu) + carry);
        uint8_t hi;
        carry = 0u;
        if (lo >= 10u) { lo = (uint8_t)(lo - 10u); carry = 1u; }
        hi = (uint8_t)((a[i] >> 4u) + (b[i] >> 4u) + carry);
        carry = 0u;
        if (hi >= 10u) { hi = (uint8_t)(hi - 10u); carry = 1u; }
        dst[i] = (uint8_t)((hi << 4u) | lo);
    }
    return carry;
}

static void nbcd_sub_mag(uint8_t *dst, const uint8_t *a, const uint8_t *b, int nbytes) {
    int borrow = 0, i;
    uint8_t sign = (uint8_t)(a[nbytes - 1] & 0x0Fu);
    if (sign < 0x0Au) sign = NBCD_SIGN_PLUS;
    {
        int d = (int)(a[nbytes - 1] >> 4u) - (int)(b[nbytes - 1] >> 4u);
        if (d < 0) { d += 10; borrow = 1; }
        dst[nbytes - 1] = (uint8_t)(((uint8_t)d << 4u) | sign);
    }
    for (i = nbytes - 2; i >= 0; i--) {
        int lo = (int)(a[i] & 0x0Fu) - (int)(b[i] & 0x0Fu) - borrow;
        int hi;
        borrow = 0;
        if (lo < 0) { lo += 10; borrow = 1; }
        hi = (int)(a[i] >> 4u) - (int)(b[i] >> 4u) - borrow;
        borrow = 0;
        if (hi < 0) { hi += 10; borrow = 1; }
        dst[i] = (uint8_t)(((uint8_t)hi << 4u) | (uint8_t)lo);
    }
}

static int nbcd_ap_sp_raw(uint8_t *dst, const uint8_t *a, const uint8_t *b,
                          int nbytes, int negate_b) {
    int sa = nbcd_sign_is_neg((uint8_t)(a[nbytes - 1] & 0x0Fu));
    int sb = nbcd_sign_is_neg((uint8_t)(b[nbytes - 1] & 0x0Fu)) ^ (negate_b ? 1 : 0);
    int cmp;

#if NBCD_USE_HW_ASM
    if (nbytes == 16) {
        uint8_t tmp[16];
        int ovf;
        memcpy(tmp, a, 16u);
        ovf = negate_b ? nbcd_hw_sp16(tmp, b) : nbcd_hw_ap16(tmp, b);
        if (!ovf) {
            memcpy(dst, tmp, 16u);
            return 0;
        }
        return 1;
    }
#endif

    if (sa == sb) {
        uint8_t carry = nbcd_add_mag(dst, a, b, nbytes);
        nbcd_set_sign(dst, nbytes, sa && !nbcd_is_zero(dst, nbytes));
        return carry != 0u;
    }
    cmp = nbcd_cmp_mag(a, b, nbytes);
    if (cmp == 0) {
        nbcd_zero(dst, nbytes, 0);
        return 0;
    }
    if (cmp > 0) {
        nbcd_sub_mag(dst, a, b, nbytes);
        nbcd_set_sign(dst, nbytes, sa);
    } else {
        nbcd_sub_mag(dst, b, a, nbytes);
        nbcd_set_sign(dst, nbytes, sb);
    }
    return 0;
}

static int nbcd_shift_left(uint8_t *dst, int dst_bytes,
                           const uint8_t *src, int src_bytes, int shift) {
    int neg = nbcd_sign_is_neg((uint8_t)(src[src_bytes - 1] & 0x0Fu));
    int src_max = 2 * src_bytes - 1;
    int dst_max = 2 * dst_bytes - 1;
    int k;
    nbcd_zero(dst, dst_bytes, neg);
    for (k = 0; k < src_max; k++) {
        uint8_t d = nbcd_get_digit(src, src_bytes, k);
        if (d != 0u) {
            if (k + shift >= dst_max) return -1;
            nbcd_set_digit(dst, dst_bytes, k + shift, d);
        }
    }
    return 0;
}

static void nbcd_srp_round_to_16(uint8_t dst16[16], const uint8_t *src, int src_bytes,
                                 int total_digits, int p, int half_even,
                                 int extra_sticky, int32_t *exp_io) {
    int drop = total_digits - p;
    int neg = nbcd_sign_is_neg((uint8_t)(src[src_bytes - 1] & 0x0Fu));
    uint8_t guard = nbcd_get_digit(src, src_bytes, drop - 1);
    int sticky = extra_sticky ? 1 : 0;
    int k, rup;
    uint8_t lsd;

    for (k = 0; k < drop - 1 && !sticky; k++) {
        if (nbcd_get_digit(src, src_bytes, k) != 0u) sticky = 1;
    }
    nbcd_zero(dst16, 16, neg);
    for (k = 0; k < p; k++) {
        nbcd_set_digit(dst16, 16, k, nbcd_get_digit(src, src_bytes, k + drop));
    }
    lsd = nbcd_get_digit(dst16, 16, 0);
    rup = half_even
        ? (guard > 5u || (guard == 5u && (sticky || (lsd & 1u) != 0u)))
        : (guard >= 5u);
    *exp_io += drop;
    if (rup) {
        uint8_t one[16], inc[16];
        uint8_t carry;
        int rolled;
        nbcd_zero(one, 16, neg);
        nbcd_set_digit(one, 16, 0, 1u);
        carry = nbcd_add_mag(inc, dst16, one, 16);
        nbcd_set_sign(inc, 16, neg);
        rolled = (carry != 0u) || (p < 31 && nbcd_get_digit(inc, 16, p) != 0u);
        if (rolled) {
            nbcd_zero(dst16, 16, neg);
            nbcd_set_digit(dst16, 16, p - 1, 1u);
            (*exp_io)++;
        } else {
            memcpy(dst16, inc, 16u);
        }
    }
    if (nbcd_is_zero(dst16, 16)) nbcd_set_sign(dst16, 16, 0);
}

static void nbcd_preround_num(nbcd_num *n, int p, int half_even) {
    if ((int)n->digits > p) {
        uint8_t tmp[16];
        nbcd_srp_round_to_16(tmp, n->bcd, 16, (int)n->digits, p, half_even, 0, &n->exp);
        memcpy(n->bcd, tmp, 16u);
        n->digits = (uint8_t)nbcd_count_digits(n->bcd, 16);
        n->neg = (uint8_t)(!nbcd_is_zero(n->bcd, 16) && nbcd_sign_is_neg((uint8_t)(n->bcd[15] & 0x0Fu)));
    }
}

static void nbcd_mp_raw(uint8_t prod32[32], const uint8_t a16[16], int da,
                        const uint8_t b16[16], int db) {
    int neg = nbcd_sign_is_neg((uint8_t)(a16[15] & 0x0Fu)) ^
              nbcd_sign_is_neg((uint8_t)(b16[15] & 0x0Fu));
    uint8_t acc[64];
    int i, j, k;
    memset(acc, 0, sizeof(acc));
    for (i = 0; i < da; i++) {
        uint8_t ai = nbcd_get_digit(a16, 16, i);
        uint8_t carry = 0u;
        int pos;
        if (ai == 0u) continue;
        for (j = 0; j < db; j++) {
            uint8_t bj = nbcd_get_digit(b16, 16, j);
            uint32_t s = (uint32_t)acc[i + j] + (uint32_t)ai * (uint32_t)bj + (uint32_t)carry;
            uint32_t q = s / 10u;
            acc[i + j] = (uint8_t)(s - q * 10u);
            carry = (uint8_t)q;
        }
        pos = i + db;
        while (carry > 0u && pos < 63) {
            uint32_t s = (uint32_t)acc[pos] + (uint32_t)carry;
            if (s >= 10u) { acc[pos] = (uint8_t)(s - 10u); carry = 1u; }
            else          { acc[pos] = (uint8_t)s; carry = 0u; }
            pos++;
        }
    }
    nbcd_zero(prod32, 32, neg);
    for (k = 0; k < da + db && k < 63; k++) {
        if (acc[k] != 0u) nbcd_set_digit(prod32, 32, k, acc[k]);
    }
}

static void nbcd_dp_scaled(uint8_t q_buf[32], int *out_q_digits, int *rem_sticky,
                           const uint8_t a16[16], int da,
                           const uint8_t b16[16], int db,
                           int shift, int neg) {
    int na = da + shift;
    uint8_t rem[100], div_d[32], q_msd[68];
    int i, j, step, nsteps, sticky = 0, first_nz = 0, qlen;
    memset(rem, 0, sizeof(rem));
    for (i = 0; i < da; i++) rem[1 + i] = nbcd_get_digit(a16, 16, da - 1 - i);
    for (j = 0; j < db; j++) div_d[j] = nbcd_get_digit(b16, 16, db - 1 - j);

    nsteps = na - db + 1;
    memset(q_msd, 0, sizeof(q_msd));
    for (step = 0; step < nsteps; step++) {
        uint32_t top2 = (uint32_t)rem[step] * 10u + (uint32_t)rem[step + 1];
        int qd = (int)(top2 / (uint32_t)div_d[0]);
        if (qd > 9) qd = 9;
        while (qd > 0) {
            uint8_t prod[33];
            uint8_t carry = 0u;
            int gt = 0;
            for (j = db - 1; j >= 0; j--) {
                uint32_t p = (uint32_t)qd * (uint32_t)div_d[j] + (uint32_t)carry;
                uint32_t pq = p / 10u;
                prod[j + 1] = (uint8_t)(p - pq * 10u);
                carry = (uint8_t)pq;
            }
            prod[0] = carry;
            for (j = 0; j <= db; j++) {
                if (prod[j] != rem[step + j]) { gt = (prod[j] > rem[step + j]); break; }
            }
            if (!gt) {
                int borrow = 0;
                for (j = db; j >= 0; j--) {
                    int diff = (int)rem[step + j] - (int)prod[j] - borrow;
                    if (diff < 0) { diff += 10; borrow = 1; }
                    else borrow = 0;
                    rem[step + j] = (uint8_t)diff;
                }
                break;
            }
            qd--;
        }
        q_msd[step] = (uint8_t)qd;
    }
    for (i = 0; i <= na; i++) {
        if (rem[i] != 0u) { sticky = 1; break; }
    }
    *rem_sticky = sticky;
    while (first_nz < nsteps - 1 && q_msd[first_nz] == 0u) first_nz++;
    qlen = nsteps - first_nz;
    nbcd_zero(q_buf, 32, neg);
    for (i = 0; i < qlen; i++) nbcd_set_digit(q_buf, 32, i, q_msd[nsteps - 1 - i]);
    *out_q_digits = qlen;
}

/* Convert uint64_t (0..10^18-1) -> 16-byte S/370 Packed BCD (CVD) */
static int nbcd_from_u64(uint8_t bcd16[16], uint64_t mag, int neg) {
    int k = 0;
    nbcd_zero(bcd16, 16, neg && mag != 0u);
    if (mag == 0u) return 1;
    while (mag > 0u) {
        uint64_t q = mag / 10u;
        nbcd_set_digit(bcd16, 16, k++, (uint8_t)(mag - q * 10u));
        mag = q;
    }
    return k;
}

/* Store 16-byte S/370 Packed BCD into dst:
 *   - 1..18 digits & |exp| <= 30000 -> 0-heap NANO_KIND_DEC_INLINE
 *   - 19..31 digits -> 16-byte NANO_DSPEC_BCD16 nano_dec */
static int nbcd_store(rxnano_vm *vm, nano_value *dst, const uint8_t bcd16[16],
                      int digits, int32_t exp, int keep_facets) {
    uint8_t neg = (uint8_t)(!nbcd_is_zero(bcd16, 16) &&
                            nbcd_sign_is_neg((uint8_t)(bcd16[15] & 0x0Fu)));
    nano_dec *hd;
    size_t bytes;

    if (digits <= 18 && exp >= -NANO_DEC_FAST_EMAX && exp <= NANO_DEC_FAST_EMAX) {
        uint64_t coeff = 0u;
        int k;
        for (k = digits - 1; k >= 0; k--) {
            coeff = coeff * 10u + (uint64_t)nbcd_get_digit(bcd16, 16, k);
        }
        if (coeff <= NANO_DEC_FAST_MAX) {
            int cdig = (coeff == 0u) ? 1 : nano_count_digits_u64(coeff);
            return nano_store_inline_dec(vm, dst, coeff, exp, cdig, neg, NANO_DSPEC_NONE, keep_facets);
        }
    }

    bytes = offsetof(nano_dec, limbs) + 8u * sizeof(uint16_t);
    hd = (nano_dec *)nano_alloc(vm, bytes);
    if (!hd) return RXNANO_ERR_NOMEM;
    hd->exp = exp;
    hd->digits = (uint16_t)digits;
    hd->num_limbs = 8u; /* 16 bytes = bcd[16] */
    hd->neg = neg;
    hd->special = NANO_DSPEC_BCD16;
    memcpy(hd->limbs, bcd16, 16u);
    if (neg) nbcd_set_sign((uint8_t *)hd->limbs, 16, 1);
    else     nbcd_set_sign((uint8_t *)hd->limbs, 16, 0);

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

/* Unpack nano_value into 16-byte S/370 Packed BCD if finite and <= 31 digits */
static int nbcd_try_unpack(const nano_value *v, nbcd_num *out) {
    if (!v) return 0;
    if (v->kind == NANO_KIND_DEC_INLINE) {
        uint8_t meta = v->dec_meta;
        int neg = (meta & NANO_DMETA_NEG) != 0u;
        if (meta & NANO_DMETA_SPECIAL) return 0;
        out->exp = (int32_t)v->meta_i16;
        out->digits = (uint8_t)nbcd_from_u64(out->bcd, v->u.dec_u64, neg);
        out->neg = (uint8_t)(neg && v->u.dec_u64 != 0u);
        return 1;
    }
    if (v->kind == NANO_KIND_DEC_HEAP && v->u.dec) {
        const nano_dec *d = v->u.dec;
        if (d->special == NANO_DSPEC_BCD16 && d->num_limbs == 8u &&
            d->exp >= -NBCD_SAFE_EXP && d->exp <= NBCD_SAFE_EXP) {
            out->exp = d->exp;
            memcpy(out->bcd, d->limbs, 16u);
            out->digits = (uint8_t)nbcd_count_digits(out->bcd, 16);
            out->neg = (uint8_t)(!nbcd_is_zero(out->bcd, 16) &&
                                 nbcd_sign_is_neg((uint8_t)(out->bcd[15] & 0x0Fu)));
            return 1;
        }
        if (d->special == NANO_DSPEC_NONE && d->digits <= NBCD_MAX_DIGITS &&
            d->exp >= -NBCD_SAFE_EXP && d->exp <= NBCD_SAFE_EXP) {
            uint16_t li;
            int k = 0;
            nbcd_zero(out->bcd, 16, d->neg);
            for (li = 0u; li < d->num_limbs; li++) {
                uint16_t lv = d->limbs[li];
                int j;
                for (j = 0; j < 4 && k < NBCD_MAX_DIGITS; j++, k++) {
                    nbcd_set_digit(out->bcd, 16, k, (uint8_t)(lv % 10u));
                    lv /= 10u;
                }
            }
            out->exp = d->exp;
            out->digits = (uint8_t)nbcd_count_digits(out->bcd, 16);
            out->neg = (uint8_t)(!nbcd_is_zero(out->bcd, 16) && d->neg);
            nbcd_set_sign(out->bcd, 16, out->neg);
            return 1;
        }
        return 0;
    }
    if (v->kind == NANO_KIND_COMPOSITE && v->u.comp && (v->u.comp->facets & NANO_FACET_DEC)) {
        nano_value tmp;
        memset(&tmp, 0, sizeof(tmp));
        if (!v->u.comp->dec_is_heap) {
            tmp.kind = NANO_KIND_DEC_INLINE;
            tmp.dec_meta = v->u.comp->dec_meta;
            tmp.meta_i16 = v->u.comp->dec_exp_i16;
            tmp.u.dec_u64 = v->u.comp->dec_u64;
        } else {
            tmp.kind = NANO_KIND_DEC_HEAP;
            tmp.u.dec = v->u.comp->dec_heap;
        }
        return nbcd_try_unpack(&tmp, out);
    }
    if (v->kind == NANO_KIND_INT64) {
        int64_t iv = v->u.i64;
        int neg = iv < 0;
        uint64_t mag = neg ? (UINT64_C(0) - (uint64_t)iv) : (uint64_t)iv;
        if (mag > UINT64_C(999999999999999999)) {
            uint64_t hi = mag / 10u;
            uint8_t lo = (uint8_t)(mag - hi * 10u);
            uint8_t tmp[16];
            (void)nbcd_from_u64(tmp, hi, neg);
            (void)nbcd_shift_left(out->bcd, 16, tmp, 16, 1);
            nbcd_set_digit(out->bcd, 16, 0, lo);
            out->digits = 19u;
        } else {
            out->digits = (uint8_t)nbcd_from_u64(out->bcd, mag, neg);
        }
        out->exp = 0;
        out->neg = (uint8_t)(neg && mag != 0u);
        return 1;
    }
    return 0;
}

static int nbcd_try_add_sub(rxnano_vm *vm, nano_value *dst,
                            const nano_value *a, const nano_value *b,
                            int subtract, int32_t prec, int half_even,
                            int *out_ok_rc) {
    nbcd_num na, nb;
    int64_t delta;
    uint8_t a32[32], b32[32], sum32[32], out16[16];
    int32_t base_exp, out_exp;
    int dsum, out_digits;

    if (prec < 1 || prec > NBCD_MAX_DIGITS) return 0;
    if (!nbcd_try_unpack(a, &na) || !nbcd_try_unpack(b, &nb)) return 0;
    if (na.exp < -NBCD_SAFE_EXP || na.exp > NBCD_SAFE_EXP ||
        nb.exp < -NBCD_SAFE_EXP || nb.exp > NBCD_SAFE_EXP) return 0;

    nbcd_preround_num(&na, (int)prec, half_even);
    nbcd_preround_num(&nb, (int)prec, half_even);

    if (nbcd_is_zero(na.bcd, 16) && nbcd_is_zero(nb.bcd, 16)) {
        uint8_t z[16];
        nbcd_zero(z, 16, 0);
        *out_ok_rc = nbcd_store(vm, dst, z, 1, na.exp < nb.exp ? na.exp : nb.exp, 0);
        return 1;
    }

    /* Fast direct 16-byte S/370 AP/SP when same exponent and max(da,db) < 31 */
    if (na.exp == nb.exp && na.digits < 31u && nb.digits < 31u) {
        if (nbcd_ap_sp_raw(out16, na.bcd, nb.bcd, 16, subtract) == 0) {
            out_exp = na.exp;
            dsum = nbcd_count_digits(out16, 16);
            if (dsum > (int)prec) {
                uint8_t r16[16];
                nbcd_srp_round_to_16(r16, out16, 16, dsum, (int)prec, half_even, 0, &out_exp);
                memcpy(out16, r16, 16u);
                dsum = nbcd_count_digits(out16, 16);
            }
            if (out_exp >= -NBCD_SAFE_EXP && out_exp <= NBCD_SAFE_EXP) {
                *out_ok_rc = nbcd_store(vm, dst, out16, dsum, out_exp, 0);
                return 1;
            }
        }
    }

    delta = (int64_t)na.exp - (int64_t)nb.exp;
    if (delta > 32 || delta < -32) return 0;
    if (delta >= 0) {
        if ((int)na.digits + (int)delta > 62) return 0;
        if (nbcd_shift_left(a32, 32, na.bcd, 16, (int)delta) != 0) return 0;
        if (nbcd_shift_left(b32, 32, nb.bcd, 16, 0) != 0) return 0;
        base_exp = nb.exp;
    } else {
        int sh = (int)(-delta);
        if ((int)nb.digits + sh > 62) return 0;
        if (nbcd_shift_left(a32, 32, na.bcd, 16, 0) != 0) return 0;
        if (nbcd_shift_left(b32, 32, nb.bcd, 16, sh) != 0) return 0;
        base_exp = na.exp;
    }
    if (nbcd_ap_sp_raw(sum32, a32, b32, 32, subtract) != 0) return 0;
    dsum = nbcd_count_digits(sum32, 32);
    out_exp = base_exp;
    if (dsum <= (int)prec) {
        memcpy(out16, sum32 + 16, 16u);
        out_digits = dsum;
    } else {
        nbcd_srp_round_to_16(out16, sum32, 32, dsum, (int)prec, half_even, 0, &out_exp);
        out_digits = nbcd_count_digits(out16, 16);
    }
    if (out_exp < -NBCD_SAFE_EXP || out_exp > NBCD_SAFE_EXP) return 0;
    *out_ok_rc = nbcd_store(vm, dst, out16, out_digits, out_exp, 0);
    return 1;
}

static int nbcd_try_mul(rxnano_vm *vm, nano_value *dst,
                        const nano_value *a, const nano_value *b,
                        int32_t prec, int half_even, int *out_ok_rc) {
    nbcd_num na, nb;
    int64_t e64;
    int32_t exp;
    uint8_t prod32[32], out16[16];
    int dprod, out_digits;

    if (prec < 1 || prec > NBCD_MAX_DIGITS) return 0;
    if (!nbcd_try_unpack(a, &na) || !nbcd_try_unpack(b, &nb)) return 0;
    nbcd_preround_num(&na, (int)prec, half_even);
    nbcd_preround_num(&nb, (int)prec, half_even);

    e64 = (int64_t)na.exp + (int64_t)nb.exp;
    if (e64 < -NBCD_SAFE_EXP || e64 > NBCD_SAFE_EXP) return 0;
    exp = (int32_t)e64;

    if (nbcd_is_zero(na.bcd, 16) || nbcd_is_zero(nb.bcd, 16)) {
        uint8_t z[16];
        nbcd_zero(z, 16, 0);
        *out_ok_rc = nbcd_store(vm, dst, z, 1, 0, 0);
        return 1;
    }
    nbcd_mp_raw(prod32, na.bcd, (int)na.digits, nb.bcd, (int)nb.digits);
    dprod = nbcd_count_digits(prod32, 32);
    if (dprod <= (int)prec) {
        memcpy(out16, prod32 + 16, 16u);
        out_digits = dprod;
    } else {
        nbcd_srp_round_to_16(out16, prod32, 32, dprod, (int)prec, half_even, 0, &exp);
        out_digits = nbcd_count_digits(out16, 16);
    }
    if (exp < -NBCD_SAFE_EXP || exp > NBCD_SAFE_EXP) return 0;
    *out_ok_rc = nbcd_store(vm, dst, out16, out_digits, exp, 0);
    return 1;
}

static int nbcd_try_div(rxnano_vm *vm, nano_value *dst,
                        const nano_value *a, const nano_value *b,
                        int div_mode, int32_t prec, int half_even,
                        int *out_ok_rc) {
    nbcd_num na, nb;
    int64_t ideal64;
    int32_t ideal_exp, exp;
    int da, db, shift_g, neg, dq0 = 0, sticky = 0, drop, exact, digits;
    uint8_t q32[32], out16[16];

    if (div_mode != 0 || prec < 1 || prec > NBCD_MAX_DIGITS) return 0;
    if (!nbcd_try_unpack(a, &na) || !nbcd_try_unpack(b, &nb)) return 0;
    nbcd_preround_num(&na, (int)prec, half_even);
    nbcd_preround_num(&nb, (int)prec, half_even);
    if (nbcd_is_zero(nb.bcd, 16)) return 0;

    ideal64 = (int64_t)na.exp - (int64_t)nb.exp;
    if (ideal64 < -NBCD_SAFE_EXP || ideal64 > NBCD_SAFE_EXP) return 0;
    ideal_exp = (int32_t)ideal64;
    neg = na.neg ^ nb.neg;

    if (nbcd_is_zero(na.bcd, 16)) {
        uint8_t z[16];
        nbcd_zero(z, 16, 0);
        *out_ok_rc = nbcd_store(vm, dst, z, 1, 0, 0);
        return 1;
    }

    da = (int)na.digits;
    db = (int)nb.digits;
    shift_g = ((int)prec + 1) - da + db;
    if (shift_g < 0 || da + shift_g > 64) return 0;

    nbcd_dp_scaled(q32, &dq0, &sticky, na.bcd, da, nb.bcd, db, shift_g, neg);
    drop = dq0 - (int)prec;
    exact = !sticky && nbcd_get_digit(q32, 32, 0) == 0u &&
            (drop == 1 || nbcd_get_digit(q32, 32, 1) == 0u);
    exp = ideal_exp - shift_g;
    nbcd_srp_round_to_16(out16, q32, 32, dq0, (int)prec, half_even, sticky, &exp);
    digits = nbcd_count_digits(out16, 16);
    if (exact && exp < ideal_exp) {
        int strip = 0;
        while (exp + strip < ideal_exp && strip < digits - 1 &&
               nbcd_get_digit(out16, 16, strip) == 0u) strip++;
        if (strip > 0) {
            uint8_t stripped[16];
            int k;
            nbcd_zero(stripped, 16, neg);
            for (k = 0; k < digits - strip; k++) {
                nbcd_set_digit(stripped, 16, k, nbcd_get_digit(out16, 16, k + strip));
            }
            memcpy(out16, stripped, 16u);
            digits -= strip;
            exp += strip;
        }
    }
    if (exp < -NBCD_SAFE_EXP || exp > NBCD_SAFE_EXP) return 0;
    *out_ok_rc = nbcd_store(vm, dst, out16, digits, exp, 0);
    return 1;
}

static int nbcd_try_compare(const nano_value *a, const nano_value *b,
                            int32_t eff_prec, int half_even, int *out_cmp) {
    nbcd_num na, nb;
    if (eff_prec < 1 || eff_prec > NBCD_MAX_DIGITS) return 0;
    if (!nbcd_try_unpack(a, &na) || !nbcd_try_unpack(b, &nb)) return 0;
    if (na.exp < -NBCD_SAFE_EXP || na.exp > NBCD_SAFE_EXP ||
        nb.exp < -NBCD_SAFE_EXP || nb.exp > NBCD_SAFE_EXP) return 0;
    nbcd_preround_num(&na, (int)eff_prec, half_even);
    nbcd_preround_num(&nb, (int)eff_prec, half_even);

    if (na.exp == nb.exp) {
#if NBCD_USE_HW_ASM
        *out_cmp = nbcd_hw_cp16(na.bcd, nb.bcd);
        return 1;
#else
        int za = nbcd_is_zero(na.bcd, 16), zb = nbcd_is_zero(nb.bcd, 16);
        if (za && zb) { *out_cmp = 0; return 1; }
        if (za) { *out_cmp = nb.neg ? 1 : -1; return 1; }
        if (zb) { *out_cmp = na.neg ? -1 : 1; return 1; }
        if (na.neg != nb.neg) { *out_cmp = na.neg ? -1 : 1; return 1; }
        {
            int mc = nbcd_cmp_mag(na.bcd, nb.bcd, 16);
            *out_cmp = na.neg ? -mc : mc;
            return 1;
        }
#endif
    }
    return 0;
}
