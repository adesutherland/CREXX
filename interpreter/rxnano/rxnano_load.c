/*
 * cREXX License (MIT)
 *
 * Direct RXBIN 009 ("cReXx009") Execute-In-Place (XIP) loader & cross-module
 * linker for rxnano (RXB9-AC-02):
 *   - Mounts 8-byte-aligned native-endian cReXx009 images directly in place
 *     (is_xip = 1: 0 B SRAM for RXM9, RXQ9 halfwords, RXC9 O(1) slot_off[]
 *     literals/binaries/floats/exposures, or 8B-aligned RXG9 semantic graph).
 *   - Supports concatenated multi-container cReXx009 archives, optional cold
 *     RXD9 LZSS metadata expansion, and cross-endian (LE <-> BE) arena cloning
 *     & byte-swapping when !RXNANO_XIP_ONLY.
 */

#include "rxnano_internal.h"
#include "rxnano_ops_private.h"
#include "../../binutils/include/rxbin.h"

static size_t nano_align8_sz(size_t n) {
    return (n + 7u) & ~(size_t)7u;
}

static uint32_t nano_rd32_end(const unsigned char *p, int be) {
    return be ? nano_read_be32(p) : nano_read_le32(p);
}

static uint64_t nano_rd64_end(const unsigned char *p, int be) {
    return be ? nano_read_be64(p) : nano_read_le64(p);
}

static int nano_append_module(rxnano_vm *vm, rxnano_module *mod) {
    if (vm->num_modules == vm->cap_modules) {
        uint16_t ncap = (uint16_t)(vm->cap_modules ? vm->cap_modules * 2u : 4u);
        rxnano_module **nm = (rxnano_module **)nano_realloc(
            vm, vm->modules,
            (size_t)vm->cap_modules * sizeof(rxnano_module *),
            (size_t)ncap * sizeof(rxnano_module *));
        if (!nm) return RXNANO_ERR_NOMEM;
        vm->modules = nm;
        vm->cap_modules = ncap;
    }
    mod->mod_index = vm->num_modules;
    vm->modules[vm->num_modules++] = mod;
    vm->linked = 0u;
    memset(vm->method_pic, 0, sizeof(vm->method_pic));
    return RXNANO_OK;
}

static int nano_alloc_mod_sram(rxnano_vm *vm, rxnano_module *mod) {
    if (mod->num_globals > 0u) {
        mod->globals = (nano_value *)nano_zalloc(
            vm, (size_t)mod->num_globals * sizeof(nano_value));
        mod->global_ptrs = (nano_value **)nano_zalloc(
            vm, (size_t)mod->num_globals * sizeof(nano_value *));
        if (!mod->globals || !mod->global_ptrs) return RXNANO_ERR_NOMEM;
    }
    if (mod->num_procs > 0u) {
        mod->resolved_procs = (uint32_t *)nano_zalloc(
            vm, (size_t)mod->num_procs * sizeof(uint32_t));
        if (!mod->resolved_procs) return RXNANO_ERR_NOMEM;
    }
    return RXNANO_OK;
}

typedef struct nano_sec_dir {
    uint32_t flags;
    size_t   off;
    size_t   stored;
    size_t   expanded;
} nano_sec_dir;

typedef struct nano_meta_item {
    uint32_t pool;
    uint32_t id;
    uint32_t next_id;
    uint32_t tag;
    uint32_t aux_u32;
    uint16_t aux_u16;
    uint16_t pad;
} nano_meta_item;

static const nano_meta_item *nano_find_meta(const nano_meta_item *items,
                                            uint32_t count,
                                            uint32_t pool,
                                            uint32_t id) {
    uint32_t i;
    for (i = 0u; i < count; i++) {
        if (items[i].pool == pool && items[i].id == id) return &items[i];
    }
    return NULL;
}

#ifndef RXNANO_XIP_ONLY

static int nano_lzss_decompress(const unsigned char *in, size_t in_len,
                                unsigned char *out, size_t out_len) {
    size_t ip = 0u, op = 0u;
    while (op < out_len) {
        unsigned char ctrl;
        unsigned int bit;
        if (ip >= in_len) return 0;
        ctrl = in[ip++];
        for (bit = 0u; bit < 8u && op < out_len; bit++) {
            if (ctrl & (unsigned char)(1u << bit)) {
                size_t len, dist, k;
                if (in_len - ip < 2u) return 0;
                len = (size_t)((in[ip] >> 4u) + 3u);
                dist = (size_t)((((size_t)in[ip] & 0x0fu) << 8u) | in[ip + 1u]) + 1u;
                ip += 2u;
                if (!dist || dist > op || len > out_len - op) return 0;
                for (k = 0u; k < len; k++) {
                    out[op] = out[op - dist];
                    op++;
                }
            } else {
                if (ip >= in_len) return 0;
                out[op++] = in[ip++];
            }
        }
    }
    return ip == in_len;
}

static void nano_swap16_at(unsigned char *p) {
    unsigned char t = p[0];
    p[0] = p[1];
    p[1] = t;
}

static void nano_swap32_at(unsigned char *p) {
    unsigned char t0 = p[0], t1 = p[1];
    p[0] = p[3];
    p[1] = p[2];
    p[2] = t1;
    p[3] = t0;
}

static void nano_swap64_at(unsigned char *p) {
    unsigned char t0 = p[0], t1 = p[1], t2 = p[2], t3 = p[3];
    p[0] = p[7];
    p[1] = p[6];
    p[2] = p[5];
    p[3] = p[4];
    p[4] = t3;
    p[5] = t2;
    p[6] = t1;
    p[7] = t0;
}

/* Swap multi-halfword immediate ordering in host-halfword RXQ9 stream */
static int nano_swap_rxq9_operands(uint16_t *cp, size_t hw_len) {
    size_t pos = 0u;
    while (pos < hw_len) {
        uint16_t hdr = cp[pos++];
        uint16_t op = (uint16_t)(hdr & 0x03FFu);
        const rxnano_op_desc *d;
        unsigned int wcs[8], a;
        if (op >= RXNANO_MAX_OPCODES) return 0;
        d = &rxnano_op_table[op];
        if (((hdr >> 10u) & 3u) == 3u) {
            uint16_t esc;
            if (d->arity < 4u || (hdr >> 12u) != 0u || pos >= hw_len) return 0;
            esc = cp[pos++];
            for (a = 0u; a < d->arity; a++) wcs[a] = (esc >> (a * 2u)) & 3u;
        } else {
            if (d->arity > 3u) return 0;
            wcs[0] = (hdr >> 10u) & 3u;
            wcs[1] = (hdr >> 12u) & 3u;
            wcs[2] = (hdr >> 14u) & 3u;
        }
        for (a = 0u; a < d->arity; a++) {
            if (wcs[a] == 0u) {
                if (pos + 1u > hw_len) return 0;
                pos += 1u;
            } else if (wcs[a] == 1u) {
                uint16_t t;
                if (pos + 2u > hw_len) return 0;
                t = cp[pos];
                cp[pos] = cp[pos + 1u];
                cp[pos + 1u] = t;
                pos += 2u;
            } else if (wcs[a] == 2u) {
                uint16_t t0, t1;
                if (pos + 4u > hw_len) return 0;
                t0 = cp[pos];
                t1 = cp[pos + 1u];
                cp[pos]      = cp[pos + 3u];
                cp[pos + 1u] = cp[pos + 2u];
                cp[pos + 2u] = t1;
                cp[pos + 3u] = t0;
                pos += 4u;
            } else {
                return 0;
            }
        }
    }
    return pos == hw_len;
}

/* Convert 8B-aligned RXM9, RXQ9, and RXC9 buffers in-place from opposite
 * wire endianness (!host_be) into native host endianness (host_be), or from
 * host endianness to opposite target endianness (to_opposite == 1). */
static int nano_swap_hot_c009(unsigned char *rxm, size_t rxm_len,
                              unsigned char *rxq, size_t rxq_len,
                              unsigned char *rxc, size_t rxc_len,
                              uint32_t mod_cnt, int to_opposite) {
    uint32_t m, k, p_cnt, r_cnt, total_slots, dir_words;
    size_t dir_end, pos;

    if (rxm_len < 16u + (size_t)mod_cnt * 88u || rxq_len < 8u || rxc_len < 24u ||
        memcmp(rxm, "RXM9", 4u) != 0 || memcmp(rxq, "RXQ9", 4u) != 0 ||
        memcmp(rxc, "RXC9", 4u) != 0) return 0;

    if (!to_opposite) {
        nano_swap32_at(rxm + 4u);
        nano_swap32_at(rxm + 8u);
        nano_swap32_at(rxm + 12u);
        for (m = 0u; m < mod_cnt; m++) {
            unsigned char *row = rxm + 16u + (size_t)m * 88u;
            for (k = 0u; k < 7u; k++) nano_swap64_at(row + (size_t)k * 8u);
            for (k = 0u; k < 6u; k++) nano_swap32_at(row + 56u + (size_t)k * 4u);
            nano_swap64_at(row + 80u);
        }
        nano_swap32_at(rxq + 4u);
    }

    if (nano_rd32_host(rxm + 8u) != mod_cnt) return 0;
    for (m = 0u; m < mod_cnt; m++) {
        const unsigned char *row = rxm + 16u + (size_t)m * 88u;
        uint64_t c_off = nano_rd64_host(row + 32u);
        uint64_t c_sz  = nano_rd64_host(row + 40u);
        size_t hw_len, h;
        uint16_t *cp;
        if (c_off < 8u || (c_off & 1u) != 0u || (c_sz & 1u) != 0u ||
            c_off > rxq_len || c_sz > rxq_len - (size_t)c_off) return 0;
        hw_len = (size_t)(c_sz / 2u);
        cp = (uint16_t *)(rxq + (size_t)c_off);
        if (to_opposite) {
            if (!nano_swap_rxq9_operands(cp, hw_len)) return 0;
            for (h = 0u; h < hw_len; h++) nano_swap16_at((unsigned char *)&cp[h]);
        } else {
            for (h = 0u; h < hw_len; h++) nano_swap16_at((unsigned char *)&cp[h]);
            if (!nano_swap_rxq9_operands(cp, hw_len)) return 0;
        }
    }

    if (to_opposite) {
        nano_swap32_at(rxm + 4u);
        nano_swap32_at(rxm + 8u);
        nano_swap32_at(rxm + 12u);
        for (m = 0u; m < mod_cnt; m++) {
            unsigned char *row = rxm + 16u + (size_t)m * 88u;
            for (k = 0u; k < 7u; k++) nano_swap64_at(row + (size_t)k * 8u);
            for (k = 0u; k < 6u; k++) nano_swap32_at(row + 56u + (size_t)k * 4u);
            nano_swap64_at(row + 80u);
        }
        nano_swap32_at(rxq + 4u);
    }

    /* RXC9 */
    if (!to_opposite) {
        nano_swap32_at(rxc + 4u);
        nano_swap32_at(rxc + 8u);
        nano_swap32_at(rxc + 12u);
    }
    p_cnt = nano_rd32_host(rxc + 8u);
    r_cnt = nano_rd32_host(rxc + 12u);
    if (p_cnt < 1u || p_cnt > mod_cnt || 16u + (size_t)(p_cnt + 1u) * 4u > rxc_len) return 0;
    if (!to_opposite) {
        for (k = 0u; k <= p_cnt; k++) nano_swap32_at(rxc + 16u + (size_t)k * 4u);
    }
    total_slots = nano_rd32_host(rxc + 16u + (size_t)p_cnt * 4u);
    dir_words = p_cnt + 1u + total_slots;
    if ((uint64_t)dir_words > (rxc_len - 16u) / 4u) return 0;
    if (!to_opposite) {
        for (k = p_cnt + 1u; k < dir_words; k++) nano_swap32_at(rxc + 16u + (size_t)k * 4u);
    }
    dir_end = nano_align8_sz(16u + (size_t)dir_words * 4u);
    if (dir_end > rxc_len) return 0;

    pos = dir_end;
    for (k = 0u; k < r_cnt; k++) {
        uint32_t tag;
        uint64_t p_sz;
        if (rxc_len - pos < 24u) return 0;
        if (!to_opposite) {
            nano_swap32_at(rxc + pos);
            nano_swap32_at(rxc + pos + 4u);
            nano_swap32_at(rxc + pos + 8u);
            nano_swap32_at(rxc + pos + 12u);
            nano_swap64_at(rxc + pos + 16u);
        }
        tag  = nano_rd32_host(rxc + pos + 8u);
        p_sz = nano_rd64_host(rxc + pos + 16u);
        if (p_sz > (uint64_t)(rxc_len - pos - 24u)) return 0;
        if (tag == 0u || tag == 1u || tag == 2u) {
            if (p_sz < 16u) return 0;
            nano_swap64_at(rxc + pos + 24u);
            nano_swap64_at(rxc + pos + 32u);
        } else if (tag == 3u) {
            if (p_sz != 8u) return 0;
            nano_swap64_at(rxc + pos + 24u);
        } else if (tag == 4u) {
            if (p_sz < 25u) return 0;
            nano_swap32_at(rxc + pos + 24u);
            nano_swap32_at(rxc + pos + 28u);
            nano_swap64_at(rxc + pos + 32u);
            nano_swap32_at(rxc + pos + 40u);
            nano_swap32_at(rxc + pos + 44u);
        } else if (tag == 5u) {
            if (p_sz < 13u) return 0;
            nano_swap32_at(rxc + pos + 24u);
            nano_swap32_at(rxc + pos + 28u);
            nano_swap32_at(rxc + pos + 32u);
        } else if (tag == 6u) {
            if (p_sz < 17u) return 0;
            nano_swap32_at(rxc + pos + 24u);
            nano_swap32_at(rxc + pos + 28u);
            nano_swap32_at(rxc + pos + 32u);
            nano_swap32_at(rxc + pos + 36u);
        } else {
            return 0;
        }
        if (to_opposite) {
            nano_swap32_at(rxc + pos);
            nano_swap32_at(rxc + pos + 4u);
            nano_swap32_at(rxc + pos + 8u);
            nano_swap32_at(rxc + pos + 12u);
            nano_swap64_at(rxc + pos + 16u);
        }
        pos = nano_align8_sz(pos + 24u + (size_t)p_sz);
    }
    if (pos != rxc_len) return 0;
    if (to_opposite) {
        for (k = 0u; k < dir_words; k++) nano_swap32_at(rxc + 16u + (size_t)k * 4u);
        nano_swap32_at(rxc + 4u);
        nano_swap32_at(rxc + 8u);
        nano_swap32_at(rxc + 12u);
    }
    return 1;
}

#endif /* !RXNANO_XIP_ONLY */

static int nano_parse_proc_rec(const unsigned char *rxc, size_t rxc_len,
                               const uint32_t *slot_table, uint32_t slot_count,
                               uint32_t pool_id, uint32_t code_hw_len, int is_owned,
                               rxnano_proc_desc *out_pd, uint32_t *out_next) {
    uint32_t rec_off, tag, exp_id, nlen;
    uint64_t plen, start_hw;
    int32_t loc;
    const unsigned char *rec;

    if (pool_id >= slot_count) return 0;
    rec_off = nano_rd32_host((const unsigned char *)&slot_table[pool_id]);
    if (rec_off < 24u || rec_off > rxc_len || rxc_len - rec_off < 49u) return 0;
    rec  = rxc + rec_off;
    tag  = nano_rd32_host(rec + 8u);
    plen = nano_rd64_host(rec + 16u);
    if (tag != (uint32_t)PROC_CONST || plen < 25u || plen > (uint64_t)(rxc_len - rec_off - 24u))
        return 0;

    if (out_next) *out_next = nano_rd32_host(rec + 24u);
    loc      = (int32_t)nano_rd32_host(rec + 28u);
    start_hw = nano_rd64_host(rec + 32u);
    exp_id   = nano_rd32_host(rec + 40u);
    nlen     = nano_rd32_host(rec + 44u);
    if (25u + (uint64_t)nlen != plen || rec[48u + nlen] != 0u) return 0;

    out_pd->pool_id     = pool_id;
    out_pd->name        = (const char *)(rec + 48u);
    out_pd->expose_name = NULL;
    out_pd->flags       = 0u;
    out_pd->pad         = 0u;

    if (!is_owned || start_hw == UINT64_MAX || (loc == -1 && start_hw == UINT32_MAX)) {
        out_pd->code_hw_off = UINT32_MAX;
        out_pd->num_locals  = -1;
        out_pd->flags      |= NANO_PROC_FLG_IMPORTED;
    } else {
        if (start_hw >= (uint64_t)code_hw_len) return 0;
        out_pd->code_hw_off = (uint32_t)start_hw;
        out_pd->num_locals  = loc;
    }

    if (exp_id != RXBIN009_NONE) {
        uint32_t erec_off, etag, imp, enlen;
        uint64_t eplen;
        const unsigned char *erec;
        if (exp_id >= slot_count) return 0;
        erec_off = nano_rd32_host((const unsigned char *)&slot_table[exp_id]);
        if (erec_off < 24u || erec_off > rxc_len || rxc_len - erec_off < 41u) return 0;
        erec  = rxc + erec_off;
        etag  = nano_rd32_host(erec + 8u);
        eplen = nano_rd64_host(erec + 16u);
        if (etag != (uint32_t)EXPOSE_PROC_CONST || eplen < 17u ||
            eplen > (uint64_t)(rxc_len - erec_off - 24u)) return 0;
        imp   = nano_rd32_host(erec + 32u);
        enlen = nano_rd32_host(erec + 36u);
        if (17u + (uint64_t)enlen != eplen || erec[40u + enlen] != 0u) return 0;
        out_pd->expose_name = (const char *)(erec + 40u);
        if (!is_owned || imp != 0u) out_pd->flags |= NANO_PROC_FLG_IMPORTED;
        else out_pd->flags |= NANO_PROC_FLG_EXPOSED;
    }
    return 1;
}

static int nano_upsert_proc(rxnano_vm *vm, rxnano_proc_desc **arr,
                            uint32_t *cnt, uint32_t *cap,
                            const rxnano_proc_desc *cand) {
    uint32_t i;
    for (i = 0u; i < *cnt; i++) {
        if ((*arr)[i].pool_id == cand->pool_id) {
            /* Upgrade imported stub to owned if later discovered on proc_head */
            if (!(cand->flags & NANO_PROC_FLG_IMPORTED) &&
                ((*arr)[i].flags & NANO_PROC_FLG_IMPORTED)) {
                (*arr)[i] = *cand;
            }
            return 1;
        }
    }
    if (*cnt == *cap) {
        uint32_t ncap = *cap ? (*cap * 2u) : 16u;
        rxnano_proc_desc *na = (rxnano_proc_desc *)nano_realloc(
            vm, *arr, (size_t)(*cap) * sizeof(*na), (size_t)ncap * sizeof(*na));
        if (!na) return 0;
        *arr = na;
        *cap = ncap;
    }
    (*arr)[(*cnt)++] = *cand;
    return 1;
}

static int nano_build_word_to_hw(rxnano_vm *vm, const uint16_t *code, uint32_t code_hw_len,
                                 size_t inst_words, rxnano_pc_map_cb pc_cb, void *pc_ud,
                                 uint16_t mod_idx) {
    uint32_t *w2h;
    uint32_t hw = 0u;
    size_t wpos = 0u;

    w2h = (uint32_t *)nano_alloc(vm, (inst_words + 1u) * sizeof(uint32_t));
    if (!w2h) return RXNANO_ERR_NOMEM;
    while (hw < code_hw_len && wpos < inst_words) {
        uint16_t hdr = code[hw];
        uint16_t op = (uint16_t)(hdr & 0x03FFu);
        const rxnano_op_desc *d;
        unsigned int wcs[8], a;
        if (op >= RXNANO_MAX_OPCODES) { nano_free(vm, w2h); return RXNANO_ERR_FORMAT; }
        d = &rxnano_op_table[op];
        if (wpos + d->arity >= inst_words) { nano_free(vm, w2h); return RXNANO_ERR_FORMAT; }
        w2h[wpos] = hw;
        if (((hdr >> 10u) & 3u) == 3u) {
            uint16_t esc;
            if (hw + 1u >= code_hw_len) { nano_free(vm, w2h); return RXNANO_ERR_FORMAT; }
            esc = code[hw + 1u];
            for (a = 0u; a < d->arity; a++) wcs[a] = (esc >> (a * 2u)) & 3u;
            hw += 2u;
        } else {
            wcs[0] = (hdr >> 10u) & 3u;
            wcs[1] = (hdr >> 12u) & 3u;
            wcs[2] = (hdr >> 14u) & 3u;
            hw += 1u;
        }
        for (a = 0u; a < d->arity; a++) {
            hw += (wcs[a] == 0u) ? 1u : ((wcs[a] == 1u) ? 2u : 4u);
        }
        wpos += (size_t)d->arity + 1u;
    }
    if (hw != code_hw_len || wpos != inst_words) {
        nano_free(vm, w2h);
        return RXNANO_ERR_FORMAT;
    }
    w2h[inst_words] = code_hw_len;
    pc_cb(pc_ud, mod_idx, w2h, inst_words);
    nano_free(vm, w2h);
    return RXNANO_OK;
}

static int nano_load_c009_one(rxnano_vm *vm, const unsigned char *c_base, size_t rem_size,
                              size_t *out_consumed, rxnano_pc_map_cb pc_cb, void *pc_ud) {
    int host_be = RXNANO_BIG_ENDIAN ? 1 : 0;
    int img_be = 0;
    uint32_t fmt_flags, sec_cnt, mod_cnt, pool_cnt, meta_rows = 0u;
    uint64_t decl_total, dir_off;
    size_t c_len, prev_end;
    nano_sec_dir sec[6];
    const unsigned char *rxm, *rxq, *rxc, *rxd, *rxg;
    unsigned char *hot_owned = NULL;
    unsigned char *own_rxd = NULL;
    nano_meta_item *meta_items = NULL;
    uint32_t meta_item_cnt = 0u;
    uint8_t is_xip = 1u;
    uint32_t k, m;
    int rc = RXNANO_ERR_FORMAT;

    if (rem_size < 264u || memcmp(c_base, RXBIN009_MAGIC, 8u) != 0) {
        nano_set_error(vm, NANO_DIAG_STR("invalid or truncated RXBIN 009 (cReXx009) magic"));
        return RXNANO_ERR_FORMAT;
    }
    if (nano_read_le32(c_base + 8u) == 64u) {
        img_be = 0;
        fmt_flags = nano_read_le32(c_base + 12u);
        if ((fmt_flags & ~RXBIN009_FLAG_STRIPPED) != 0u) {
            nano_set_error(vm, NANO_DIAG_STR("unsupported RXBIN 009 header format flags"));
            return RXNANO_ERR_FORMAT;
        }
    } else if (nano_read_be32(c_base + 8u) == 64u) {
        img_be = 1;
        fmt_flags = nano_read_be32(c_base + 12u);
        if (fmt_flags != RXBIN009_FLAG_BIG_ENDIAN &&
            fmt_flags != (RXBIN009_FLAG_BIG_ENDIAN | RXBIN009_FLAG_STRIPPED)) {
            nano_set_error(vm, NANO_DIAG_STR("unsupported Big-Endian RXBIN 009 header flags"));
            return RXNANO_ERR_FORMAT;
        }
    } else {
        nano_set_error(vm, NANO_DIAG_STR("invalid RXBIN 009 header size"));
        return RXNANO_ERR_FORMAT;
    }

    for (k = 40u; k < 64u; k++) {
        if (c_base[k] != 0u) {
            nano_set_error(vm, NANO_DIAG_STR("non-zero reserved bytes in RXBIN 009 header"));
            return RXNANO_ERR_FORMAT;
        }
    }

    decl_total = nano_rd64_end(c_base + 16u, img_be);
    sec_cnt    = nano_rd32_end(c_base + 24u, img_be);
    mod_cnt    = nano_rd32_end(c_base + 28u, img_be);
    dir_off    = nano_rd64_end(c_base + 32u, img_be);
    if (decl_total < 304u || decl_total > (uint64_t)rem_size ||
        sec_cnt != 6u || mod_cnt == 0u || mod_cnt > 4096u || dir_off != 64u) {
        nano_set_error(vm, NANO_DIAG_STR("invalid RXBIN 009 directory dimensions"));
        return RXNANO_ERR_FORMAT;
    }
    c_len = (size_t)decl_total;
    prev_end = 304u;
    for (k = 0u; k < 6u; k++) {
        const unsigned char *row = c_base + 64u + (size_t)k * 40u;
        uint32_t sid   = nano_rd32_end(row, img_be);
        uint32_t sfl   = nano_rd32_end(row + 4u, img_be);
        uint32_t saln  = nano_rd32_end(row + 8u, img_be);
        uint32_t sres  = nano_rd32_end(row + 12u, img_be);
        uint64_t soff  = nano_rd64_end(row + 16u, img_be);
        uint64_t sstor = nano_rd64_end(row + 24u, img_be);
        uint64_t sexp  = nano_rd64_end(row + 32u, img_be);
        size_t z;
        if (sid != k + 1u || sfl > 1u || saln != 8u || sres != 0u ||
            (soff & 7u) != 0u || soff < (uint64_t)prev_end || soff > (uint64_t)c_len ||
            sstor > (uint64_t)c_len - soff || sexp > UINT32_C(0x3FFFFFF0) ||
            (sfl == 1u ? (sstor == 0u || sstor >= sexp) : (sstor != sexp))) {
            nano_set_error(vm, NANO_DIAG_STR("corrupt RXBIN 009 section directory row"));
            return RXNANO_ERR_FORMAT;
        }
        for (z = prev_end; z < (size_t)soff; z++) {
            if (c_base[z] != 0u) return RXNANO_ERR_FORMAT;
        }
        sec[k].flags    = sfl;
        sec[k].off      = (size_t)soff;
        sec[k].stored   = (size_t)sstor;
        sec[k].expanded = (size_t)sexp;
        prev_end = (size_t)soff + (size_t)sstor;
    }
    if (prev_end != c_len) return RXNANO_ERR_FORMAT;

#ifdef RXNANO_XIP_ONLY
    if (img_be != host_be || (((uintptr_t)c_base) & 7u) != 0u ||
        sec[0].flags != 0u || sec[1].flags != 0u || sec[2].flags != 0u ||
        sec[3].flags != 0u || sec[4].flags != 0u) {
        nano_set_error(vm, NANO_DIAG_STR("RXNANO_XIP_ONLY requires 8B-aligned native-endian uncompressed cReXx009"));
        return RXNANO_ERR_FORMAT;
    }
    rxm = c_base + sec[0].off;
    rxq = c_base + sec[1].off;
    rxc = c_base + sec[2].off;
    rxd = c_base + sec[3].off;
    rxg = c_base + sec[4].off;
#else
    if (img_be == host_be && (((uintptr_t)c_base) & 7u) == 0u &&
        sec[0].flags == 0u && sec[1].flags == 0u && sec[2].flags == 0u && sec[4].flags == 0u) {
        rxm = c_base + sec[0].off;
        rxq = c_base + sec[1].off;
        rxc = c_base + sec[2].off;
        rxg = c_base + sec[4].off;
        is_xip = 1u;
    } else {
        static const unsigned int HOT_IDX[4] = { 0u, 1u, 2u, 4u };
        size_t hot_offs[4];
        size_t hot_tot = 0u;
        unsigned int hi;
        for (hi = 0u; hi < 4u; hi++) {
            hot_offs[hi] = hot_tot;
            hot_tot += nano_align8_sz(sec[HOT_IDX[hi]].expanded);
        }
        hot_owned = (unsigned char *)nano_alloc(vm, hot_tot ? hot_tot : 8u);
        if (!hot_owned) return RXNANO_ERR_NOMEM;
        for (hi = 0u; hi < 4u; hi++) {
            unsigned int si = HOT_IDX[hi];
            unsigned char *dst = hot_owned + hot_offs[hi];
            if (sec[si].flags == 1u) {
                if (!nano_lzss_decompress(c_base + sec[si].off, sec[si].stored,
                                          dst, sec[si].expanded)) {
                    nano_set_error(vm, NANO_DIAG_STR("corrupt LZSS section in RXBIN 009"));
                    goto cleanup;
                }
            } else {
                memcpy(dst, c_base + sec[si].off, sec[si].stored);
            }
        }
        if (img_be != host_be) {
            if (!nano_swap_hot_c009(hot_owned + hot_offs[0], sec[0].expanded,
                                    hot_owned + hot_offs[1], sec[1].expanded,
                                    hot_owned + hot_offs[2], sec[2].expanded,
                                    mod_cnt, 0)) {
                nano_set_error(vm, NANO_DIAG_STR("corrupt cross-endian RXBIN 009 section"));
                goto cleanup;
            }
        }
        rxm = hot_owned + hot_offs[0];
        rxq = hot_owned + hot_offs[1];
        rxc = hot_owned + hot_offs[2];
        rxg = hot_owned + hot_offs[3];
        is_xip = 0u;
    }

    if (sec[3].flags == 1u) {
        own_rxd = (unsigned char *)nano_alloc(vm, sec[3].expanded);
        if (!own_rxd) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
        if (!nano_lzss_decompress(c_base + sec[3].off, sec[3].stored,
                                  own_rxd, sec[3].expanded)) {
            nano_set_error(vm, NANO_DIAG_STR("corrupt LZSS RXD9 section"));
            goto cleanup;
        }
        rxd = own_rxd;
    } else {
        rxd = c_base + sec[3].off;
    }
#endif

    if (sec[0].expanded < 16u + (size_t)mod_cnt * 88u || sec[1].expanded < 8u ||
        sec[2].expanded < 24u || sec[3].expanded < 16u || sec[4].expanded < 48u ||
        memcmp(rxm, "RXM9", 4u) != 0 || nano_rd32_host(rxm + 4u) != 1u ||
        nano_rd32_host(rxm + 8u) != mod_cnt ||
        memcmp(rxq, "RXQ9", 4u) != 0 || nano_rd32_host(rxq + 4u) != 1u ||
        memcmp(rxc, "RXC9", 4u) != 0 || nano_rd32_host(rxc + 4u) != 1u ||
        memcmp(rxd, "RXD9", 4u) != 0 || nano_rd32_end(rxd + 4u, img_be) != 1u ||
        memcmp(rxg, "RXG9", 4u) != 0) {
        nano_set_error(vm, NANO_DIAG_STR("invalid RXBIN 009 section signature or schema"));
        goto cleanup;
    }

    pool_cnt = nano_rd32_host(rxm + 12u);
    if (pool_cnt == 0u || pool_cnt > mod_cnt ||
        nano_rd32_host(rxc + 8u) != pool_cnt ||
        nano_rd32_end(rxd + 8u, img_be) != pool_cnt ||
        16u + (size_t)(pool_cnt + 1u) * 4u > sec[2].expanded ||
        nano_rd32_host(rxc + 16u) != 0u) {
        nano_set_error(vm, NANO_DIAG_STR("inconsistent RXM9/RXC9/RXD9 pool counts"));
        goto cleanup;
    }
    {
        uint32_t prev_pf = 0u, p;
        for (p = 1u; p <= pool_cnt; p++) {
            uint32_t pf = nano_rd32_host(rxc + 16u + (size_t)p * 4u);
            if (pf < prev_pf) goto cleanup;
            prev_pf = pf;
        }
        if ((uint64_t)(pool_cnt + 1u) + (uint64_t)prev_pf > (sec[2].expanded - 16u) / 4u) {
            goto cleanup;
        }
    }

    /* Transiently extract only META_INITIALIZER, META_PROVIDER, META_AUTOLOAD,
     * and optional keep_lines META_SOURCE_STEP chain nodes from RXD9, then free own_rxd! */
    meta_rows = nano_rd32_end(rxd + 12u, img_be);
    if (meta_rows > 0u) {
        size_t pos = 16u;
        meta_items = (nano_meta_item *)nano_alloc(vm, (size_t)meta_rows * sizeof(*meta_items));
        if (!meta_items) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
        for (k = 0u; k < meta_rows; k++) {
            uint32_t mp_pool, mp_id, mp_tag, mp_flg;
            uint64_t mp_len;
            const unsigned char *pay;
            nano_meta_item *mi;
            if (sec[3].expanded - pos < 24u) goto cleanup;
            mp_pool = nano_rd32_end(rxd + pos, img_be);
            mp_id   = nano_rd32_end(rxd + pos + 4u, img_be);
            mp_tag  = nano_rd32_end(rxd + pos + 8u, img_be);
            mp_flg  = nano_rd32_end(rxd + pos + 12u, img_be);
            mp_len  = nano_rd64_end(rxd + pos + 16u, img_be);
            pos += 24u;
            if (mp_pool >= pool_cnt || mp_flg != 0u || mp_len < 20u ||
                mp_len > (uint64_t)(sec[3].expanded - pos)) goto cleanup;
            pay = rxd + pos;
            mi = &meta_items[meta_item_cnt++];
            mi->pool    = mp_pool;
            mi->id      = mp_id;
            mi->next_id = nano_rd32_end(pay, img_be);
            mi->tag     = mp_tag;
            mi->aux_u32 = UINT32_MAX;
            mi->aux_u16 = 0u;
            mi->pad     = 0u;
            if (mp_tag == (uint32_t)META_INITIALIZER && mp_len == 24u) {
                mi->aux_u32 = nano_rd32_end(pay + 20u, img_be);
            } else if ((mp_tag == (uint32_t)META_PROVIDER && mp_len == 28u) ||
                       (mp_tag == (uint32_t)META_AUTOLOAD && mp_len == 24u)) {
                mi->aux_u32 = nano_rd32_end(pay + 20u, img_be);
            } else if (vm->keep_lines && mp_tag == (uint32_t)META_SOURCE_STEP && mp_len == 48u) {
                uint64_t hw_addr = nano_rd64_end(pay + 8u, img_be);
                uint32_t line    = nano_rd32_end(pay + 32u, img_be);
                if (line > 0u && line <= 65535u && hw_addr <= 65535u) {
                    mi->aux_u32 = (uint32_t)hw_addr;
                    mi->aux_u16 = (uint16_t)line;
                }
            }
            pos = nano_align8_sz(pos + (size_t)mp_len);
        }
        if (pos != sec[3].expanded) goto cleanup;
    }
    if (own_rxd) { nano_free(vm, own_rxd); own_rxd = NULL; }

    /* Mount each module directly over XIP sections */
    for (m = 0u; m < mod_cnt; m++) {
        const unsigned char *mrow = rxm + 16u + (size_t)m * 88u;
        uint64_t name_off   = nano_rd64_host(mrow + 0u);
        uint64_t name_sz    = nano_rd64_host(mrow + 8u);
        uint64_t inst_off   = nano_rd64_host(mrow + 32u);
        uint64_t inst_bytes = nano_rd64_host(mrow + 40u);
        uint64_t inst_words = nano_rd64_host(mrow + 48u);
        uint32_t pidx       = nano_rd32_host(mrow + 56u);
        uint32_t globals    = nano_rd32_host(mrow + 64u);
        uint32_t proc_head  = nano_rd32_host(mrow + 68u);
        uint32_t exp_head   = nano_rd32_host(mrow + 72u);
        uint32_t meta_head  = nano_rd32_host(mrow + 76u);
        uint32_t pf0, pf1, slot_cnt, code_hw_len, cur_id, steps;
        const uint32_t *slot_table;
        rxnano_proc_desc *procs = NULL;
        uint32_t proc_cnt = 0u, proc_cap = 0u;
        const char *prov_stack[32];
        uint16_t prov_cnt = 0u;
        uint32_t init_pids[32];
        uint16_t init_cnt = 0u;
        rxnano_line_desc *lines = NULL;
        uint16_t line_cnt = 0u, line_cap = 0u;
        rxnano_module *mod;

        if (pidx >= pool_cnt || name_sz == 0u || name_off >= sec[0].expanded ||
            name_sz > sec[0].expanded - (size_t)name_off ||
            rxm[(size_t)name_off + (size_t)name_sz - 1u] != 0u ||
            inst_off < 8u || (inst_off & 1u) != 0u || (inst_bytes & 1u) != 0u ||
            inst_off > sec[1].expanded || inst_bytes > sec[1].expanded - (size_t)inst_off ||
            globals > 65535u) {
            nano_set_error(vm, NANO_DIAG_STR("invalid RXM9 module record bounds"));
            goto cleanup;
        }
        code_hw_len = (uint32_t)(inst_bytes / 2u);
        pf0 = nano_rd32_host(rxc + 16u + (size_t)pidx * 4u);
        pf1 = nano_rd32_host(rxc + 16u + (size_t)(pidx + 1u) * 4u);
        slot_cnt = pf1 - pf0;
        slot_table = (const uint32_t *)(rxc + 16u + ((size_t)pool_cnt + 1u + (size_t)pf0) * 4u);

        /* 1. Walk proc_head chain */
        steps = 0u;
        for (cur_id = proc_head; cur_id != RXBIN009_NONE; ) {
            rxnano_proc_desc pd;
            uint32_t nxt = RXBIN009_NONE;
            if (++steps > slot_cnt ||
                !nano_parse_proc_rec(rxc, sec[2].expanded, slot_table, slot_cnt,
                                     cur_id, code_hw_len, 1, &pd, &nxt)) {
                if (procs) nano_free(vm, procs);
                goto cleanup;
            }
            if (!nano_upsert_proc(vm, &procs, &proc_cnt, &proc_cap, &pd)) {
                if (procs) nano_free(vm, procs);
                rc = RXNANO_ERR_NOMEM;
                goto cleanup;
            }
            cur_id = nxt;
        }

        /* 2. Walk expose_head chain (validate EXPOSE_REG_CONST & capture any EXPOSE_PROC_CONST) */
        steps = 0u;
        for (cur_id = exp_head; cur_id != RXBIN009_NONE; ) {
            uint32_t rec_off, etag, nxt;
            uint64_t eplen;
            const unsigned char *erec;
            if (++steps > slot_cnt || cur_id >= slot_cnt) {
                if (procs) nano_free(vm, procs);
                goto cleanup;
            }
            rec_off = nano_rd32_host((const unsigned char *)&slot_table[cur_id]);
            if (rec_off < 24u || rec_off > sec[2].expanded || sec[2].expanded - rec_off < 37u) {
                if (procs) nano_free(vm, procs);
                goto cleanup;
            }
            erec  = rxc + rec_off;
            etag  = nano_rd32_host(erec + 8u);
            eplen = nano_rd64_host(erec + 16u);
            if (eplen > (uint64_t)(sec[2].expanded - rec_off - 24u)) {
                if (procs) nano_free(vm, procs);
                goto cleanup;
            }
            nxt = nano_rd32_host(erec + 24u);
            if (etag == (uint32_t)EXPOSE_REG_CONST) {
                uint32_t nlen = nano_rd32_host(erec + 32u);
                if (13u + (uint64_t)nlen != eplen || erec[36u + nlen] != 0u) {
                    if (procs) nano_free(vm, procs);
                    goto cleanup;
                }
            } else if (etag == (uint32_t)EXPOSE_PROC_CONST) {
                uint32_t prid = nano_rd32_host(erec + 28u);
                uint32_t imp  = nano_rd32_host(erec + 32u);
                rxnano_proc_desc pd;
                if (!nano_parse_proc_rec(rxc, sec[2].expanded, slot_table, slot_cnt,
                                         prid, code_hw_len, imp == 0u, &pd, NULL)) {
                    if (procs) nano_free(vm, procs);
                    goto cleanup;
                }
                if (!nano_upsert_proc(vm, &procs, &proc_cnt, &proc_cap, &pd)) {
                    if (procs) nano_free(vm, procs);
                    rc = RXNANO_ERR_NOMEM;
                    goto cleanup;
                }
            } else {
                if (procs) nano_free(vm, procs);
                goto cleanup;
            }
            cur_id = nxt;
        }

        /* 3. Walk meta_head chain in transient RXD9 items */
        mod = (rxnano_module *)nano_zalloc(vm, sizeof(rxnano_module));
        if (!mod) {
            if (procs) nano_free(vm, procs);
            rc = RXNANO_ERR_NOMEM;
            goto cleanup;
        }
        mod->rxc9            = rxc;
        mod->rxc9_len        = (uint32_t)sec[2].expanded;
        mod->pool_slots      = slot_table;
        mod->pool_slot_count = slot_cnt;

        steps = 0u;
        for (cur_id = meta_head; cur_id != RXBIN009_NONE && meta_item_cnt > 0u; ) {
            const nano_meta_item *mi = nano_find_meta(meta_items, meta_item_cnt, pidx, cur_id);
            if (!mi || ++steps > meta_item_cnt) break;
            if (mi->tag == (uint32_t)META_INITIALIZER && mi->aux_u32 != UINT32_MAX) {
                rxnano_proc_desc pd;
                if (nano_parse_proc_rec(rxc, sec[2].expanded, slot_table, slot_cnt,
                                        mi->aux_u32, code_hw_len, 1, &pd, NULL)) {
                    if (!nano_upsert_proc(vm, &procs, &proc_cnt, &proc_cap, &pd)) {
                        if (procs) nano_free(vm, procs);
                        if (lines) nano_free(vm, lines);
                        rc = RXNANO_ERR_NOMEM;
                        goto cleanup;
                    }
                    if (init_cnt < 32u) init_pids[init_cnt++] = mi->aux_u32;
                }
            } else if ((mi->tag == (uint32_t)META_PROVIDER || mi->tag == (uint32_t)META_AUTOLOAD) &&
                       mi->aux_u32 != UINT32_MAX) {
                const char *ps = NULL;
                uint32_t pbl = 0u;
                if (nano_rxc9_get_str(mod, mi->aux_u32, 1, &ps, &pbl, NULL) &&
                    ps && ps[0] && prov_cnt < 32u) {
                    prov_stack[prov_cnt++] = ps;
                }
            } else if (vm->keep_lines && mi->tag == (uint32_t)META_SOURCE_STEP &&
                       mi->aux_u16 > 0u && mi->aux_u32 < code_hw_len && line_cnt < 16384u) {
                if (line_cnt == line_cap) {
                    uint16_t ncap = (uint16_t)(line_cap ? line_cap * 2u : 32u);
                    rxnano_line_desc *nl = (rxnano_line_desc *)nano_realloc(
                        vm, lines, (size_t)line_cap * sizeof(*nl), (size_t)ncap * sizeof(*nl));
                    if (!nl) {
                        if (procs) nano_free(vm, procs);
                        if (lines) nano_free(vm, lines);
                        rc = RXNANO_ERR_NOMEM;
                        goto cleanup;
                    }
                    lines = nl;
                    line_cap = ncap;
                }
                lines[line_cnt].hw_pc = (uint16_t)mi->aux_u32;
                lines[line_cnt].line  = mi->aux_u16;
                line_cnt++;
            }
            cur_id = mi->next_id;
        }

        if (proc_cnt > 65535u) {
            if (procs) nano_free(vm, procs);
            if (lines) nano_free(vm, lines);
            nano_set_error(vm, NANO_DIAG_STR("module exceeds 65535 procedures"));
            goto cleanup;
        }

        /* Insertion-sort procs ascending by pool_id for O(1)/O(log P) OPK_P lookup */
        {
            uint32_t a;
            for (a = 1u; a < proc_cnt; a++) {
                rxnano_proc_desc key = procs[a];
                uint32_t b = a;
                while (b > 0u && procs[b - 1u].pool_id > key.pool_id) {
                    procs[b] = procs[b - 1u];
                    b--;
                }
                procs[b] = key;
            }
        }

        mod->name          = (const char *)(rxm + (size_t)name_off);
        mod->code          = (const uint16_t *)(rxq + (size_t)inst_off);
        mod->code_hw_len   = code_hw_len;
        mod->procs         = procs;
        mod->num_procs     = proc_cnt;
        mod->expose_head   = exp_head;
        mod->lines         = lines;
        mod->num_lines     = line_cnt;
        mod->num_globals   = (uint16_t)globals;
        mod->rxg8          = rxg;
        mod->rxg8_len      = (uint32_t)sec[4].expanded;
        mod->is_xip        = is_xip;
        mod->owned_block   = (m == 0u) ? hot_owned : NULL;

        if (prov_cnt > 0u) {
            const char **pa = (const char **)nano_alloc(vm, (size_t)prov_cnt * sizeof(const char *));
            if (!pa) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
            memcpy((void *)pa, (const void *)prov_stack, (size_t)prov_cnt * sizeof(const char *));
            mod->provider_names = pa;
            mod->num_providers  = prov_cnt;
        }

        if (init_cnt == 0u) {
            mod->init_proc_idx = UINT16_MAX;
        } else if (init_cnt == 1u) {
            uint32_t pidx0 = nano_mod_find_proc_idx(mod, init_pids[0]);
            mod->init_proc_idx = (pidx0 < proc_cnt) ? (uint16_t)pidx0 : UINT16_MAX;
        } else {
            uint16_t *ia = (uint16_t *)nano_alloc(vm, (size_t)init_cnt * sizeof(uint16_t));
            uint16_t ik, out_ik = 0u;
            if (!ia) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
            for (ik = 0u; ik < init_cnt; ik++) {
                uint32_t pi = nano_mod_find_proc_idx(mod, init_pids[ik]);
                if (pi < proc_cnt) ia[out_ik++] = (uint16_t)pi;
            }
            mod->init_proc_idx    = 0xFFFEu;
            mod->extra_init_procs = ia;
            mod->num_extra_inits  = out_ik;
        }

        if (pc_cb) {
            int prc = nano_build_word_to_hw(vm, mod->code, mod->code_hw_len,
                                            (size_t)inst_words, pc_cb, pc_ud, vm->num_modules);
            if (prc != RXNANO_OK) { rc = prc; goto cleanup; }
        }

        if (nano_alloc_mod_sram(vm, mod) != RXNANO_OK ||
            nano_append_module(vm, mod) != RXNANO_OK) {
            rc = RXNANO_ERR_NOMEM;
            goto cleanup;
        }
        hot_owned = NULL; /* Transferred to first module of this container */
    }

    *out_consumed = c_len;
    rc = RXNANO_OK;

cleanup:
    if (meta_items) nano_free(vm, meta_items);
    if (own_rxd) nano_free(vm, own_rxd);
    if (hot_owned) nano_free(vm, hot_owned);
    return rc;
}

int rxnano_load_rxbin_ex(rxnano_vm *vm, const unsigned char *data, size_t size,
                         rxnano_pc_map_cb pc_cb, void *pc_ud) {
    size_t pos = 0u;
    if (!vm || !data || size < 264u) {
        nano_set_error(vm, NANO_DIAG_STR("invalid or truncated RXBIN 009 image"));
        return RXNANO_ERR_FORMAT;
    }
    while (pos < size) {
        size_t consumed = 0u;
        int rc = nano_load_c009_one(vm, data + pos, size - pos, &consumed, pc_cb, pc_ud);
        if (rc != RXNANO_OK) return rc;
        pos += consumed;
    }
    return RXNANO_OK;
}

int rxnano_load_rxbin(rxnano_vm *vm, const unsigned char *data, size_t size) {
    return rxnano_load_rxbin_ex(vm, data, size, NULL, NULL);
}

int rxnano_mount_xip(rxnano_vm *vm, const unsigned char *xip_image, size_t size) {
    return rxnano_load_rxbin_ex(vm, xip_image, size, NULL, NULL);
}

/* Prepare an 8B-aligned uncompressed (flags=0) cReXx009 XIP container for
 * Nano-Forge .rodata fallback embedding (stripping cold RXD9/RXI9 rows when not
 * needed so cross-endian C90/LLVM embedding is 100% uncompressed XIP!). */
#ifdef RXNANO_XIP_ONLY
int rxnano_prepare_xip_c009(rxnano_vm *vm,
                            const unsigned char *rxbin_data, size_t rxbin_size,
                            int target_big_endian,
                            unsigned char **out_buf, size_t *out_len) {
    (void)vm; (void)rxbin_data; (void)rxbin_size; (void)target_big_endian;
    if (out_buf) *out_buf = NULL;
    if (out_len) *out_len = 0u;
    return RXNANO_ERR_FORMAT;
}
#else
static void nano_wr32_end(unsigned char *p, uint32_t v, int be) {
    if (be) {
        p[0] = (unsigned char)((v >> 24u) & 0xffu);
        p[1] = (unsigned char)((v >> 16u) & 0xffu);
        p[2] = (unsigned char)((v >> 8u) & 0xffu);
        p[3] = (unsigned char)(v & 0xffu);
    } else {
        nano_write_le32(p, v);
    }
}

static void nano_wr64_end(unsigned char *p, uint64_t v, int be) {
    if (be) {
        nano_wr32_end(p, (uint32_t)(v >> 32u), 1);
        nano_wr32_end(p + 4u, (uint32_t)(v & UINT32_C(0xffffffff)), 1);
    } else {
        nano_write_le64(p, v);
    }
}

int rxnano_prepare_xip_c009(rxnano_vm *vm,
                            const unsigned char *rxbin_data, size_t rxbin_size,
                            int target_big_endian,
                            unsigned char **out_buf, size_t *out_len) {
    int host_be = RXNANO_BIG_ENDIAN ? 1 : 0;
    int tgt_be  = target_big_endian ? 1 : 0;
    size_t pos = 0u;
    unsigned char *accum = NULL;
    size_t accum_len = 0u;

    if (out_buf) *out_buf = NULL;
    if (out_len) *out_len = 0u;
    if (!vm || !rxbin_data || rxbin_size < 304u || !out_buf || !out_len)
        return RXNANO_ERR_ARGS;

    while (pos < rxbin_size) {
        const unsigned char *cb = rxbin_data + pos;
        size_t rem = rxbin_size - pos;
        int img_be;
        uint32_t fmt_flags, mod_cnt, pool_cnt, k;
        uint64_t decl_total;
        nano_sec_dir sec[6];
        size_t sec_offs[6], sec_lens[6], cur_off, c_len;
        unsigned char *out_c;

        if (rem < 304u || memcmp(cb, RXBIN009_MAGIC, 8u) != 0) return RXNANO_ERR_FORMAT;
        img_be = (nano_read_le32(cb + 8u) == 64u) ? 0 : 1;
        fmt_flags  = nano_rd32_end(cb + 12u, img_be);
        decl_total = nano_rd64_end(cb + 16u, img_be);
        mod_cnt    = nano_rd32_end(cb + 28u, img_be);
        if (decl_total < 304u || decl_total > (uint64_t)rem) return RXNANO_ERR_FORMAT;
        c_len = (size_t)decl_total;

        cur_off = 304u;
        for (k = 0u; k < 6u; k++) {
            const unsigned char *row = cb + 64u + (size_t)k * 40u;
            sec[k].flags    = nano_rd32_end(row + 4u, img_be);
            sec[k].off      = (size_t)nano_rd64_end(row + 16u, img_be);
            sec[k].stored   = (size_t)nano_rd64_end(row + 24u, img_be);
            sec[k].expanded = (size_t)nano_rd64_end(row + 32u, img_be);
            cur_off = nano_align8_sz(cur_off);
            sec_offs[k] = cur_off;
            /* Replace cold RXI9 (section 5) with minimal 40-byte empty RXI9 for XIP compactness */
            sec_lens[k] = (k == 5u) ? 40u : sec[k].expanded;
            cur_off += sec_lens[k];
        }

        out_c = (unsigned char *)nano_zalloc(vm, accum_len + cur_off);
        if (!out_c) return RXNANO_ERR_NOMEM;
        if (accum_len > 0u && accum) {
            memcpy(out_c, accum, accum_len);
            nano_free(vm, accum);
        }
        accum = out_c;
        out_c = accum + accum_len;

        for (k = 0u; k < 5u; k++) {
            unsigned char *dst = out_c + sec_offs[k];
            if (sec[k].flags == 1u) {
                if (!nano_lzss_decompress(cb + sec[k].off, sec[k].stored, dst, sec[k].expanded))
                    return RXNANO_ERR_FORMAT;
            } else {
                memcpy(dst, cb + sec[k].off, sec[k].stored);
            }
        }
        /* Minimal 40-byte RXI9 header */
        memcpy(out_c + sec_offs[5], "RXI9", 4u);
        nano_wr32_end(out_c + sec_offs[5] + 4u, 1u, tgt_be);

        /* Normalize hot sections to host endianness first if img_be != host_be */
        if (img_be != host_be) {
            if (!nano_swap_hot_c009(out_c + sec_offs[0], sec_lens[0],
                                    out_c + sec_offs[1], sec_lens[1],
                                    out_c + sec_offs[2], sec_lens[2],
                                    mod_cnt, 0)) return RXNANO_ERR_FORMAT;
        }
        pool_cnt = nano_rd32_host(out_c + sec_offs[0] + 12u);
        /* Swap RXD9 header/records if img_be != tgt_be */
        if (img_be != tgt_be) {
            unsigned char *rxd = out_c + sec_offs[3];
            uint32_t m_rows = nano_rd32_end(rxd + 12u, img_be);
            size_t rpos = 16u;
            uint32_t ri;
            for (ri = 0u; ri < m_rows; ri++) {
                uint32_t rtag = nano_rd32_end(rxd + rpos + 8u, img_be);
                uint64_t rpsz = nano_rd64_end(rxd + rpos + 16u, img_be);
                nano_swap32_at(rxd + rpos);
                nano_swap32_at(rxd + rpos + 4u);
                nano_swap32_at(rxd + rpos + 8u);
                nano_swap32_at(rxd + rpos + 12u);
                nano_swap64_at(rxd + rpos + 16u);
                nano_swap32_at(rxd + rpos + 24u);
                nano_swap32_at(rxd + rpos + 28u);
                nano_swap64_at(rxd + rpos + 32u);
                if (rtag == 18u && rpsz == 52u) {
                    nano_swap32_at(rxd + rpos + 44u);
                    nano_swap32_at(rxd + rpos + 48u);
                    nano_swap64_at(rxd + rpos + 52u);
                    nano_swap32_at(rxd + rpos + 60u);
                    nano_swap32_at(rxd + rpos + 64u);
                    nano_swap32_at(rxd + rpos + 68u);
                    nano_swap32_at(rxd + rpos + 72u);
                } else {
                    size_t fk;
                    for (fk = 16u; fk + 4u <= (size_t)rpsz; fk += 4u)
                        nano_swap32_at(rxd + rpos + 24u + fk);
                }
                rpos = nano_align8_sz(rpos + 24u + (size_t)rpsz);
            }
            nano_wr32_end(rxd + 4u, 1u, tgt_be);
            nano_wr32_end(rxd + 8u, pool_cnt, tgt_be);
            nano_wr32_end(rxd + 12u, m_rows, tgt_be);
        }
        /* Convert hot sections from host_be to tgt_be if needed */
        if (tgt_be != host_be) {
            if (!nano_swap_hot_c009(out_c + sec_offs[0], sec_lens[0],
                                    out_c + sec_offs[1], sec_lens[1],
                                    out_c + sec_offs[2], sec_lens[2],
                                    mod_cnt, 1)) return RXNANO_ERR_FORMAT;
        }

        memcpy(out_c, RXBIN009_MAGIC, 8u);
        nano_wr32_end(out_c + 8u,  64u, tgt_be);
        nano_wr32_end(out_c + 12u, (fmt_flags & RXBIN009_FLAG_STRIPPED) |
                                   (tgt_be ? RXBIN009_FLAG_BIG_ENDIAN : 0u), tgt_be);
        nano_wr64_end(out_c + 16u, (uint64_t)cur_off, tgt_be);
        nano_wr32_end(out_c + 24u, 6u, tgt_be);
        nano_wr32_end(out_c + 28u, mod_cnt, tgt_be);
        nano_wr64_end(out_c + 32u, 64u, tgt_be);
        for (k = 0u; k < 6u; k++) {
            unsigned char *drow = out_c + 64u + (size_t)k * 40u;
            nano_wr32_end(drow + 0u,  k + 1u, tgt_be);
            nano_wr32_end(drow + 4u,  0u, tgt_be);
            nano_wr32_end(drow + 8u,  8u, tgt_be);
            nano_wr32_end(drow + 12u, 0u, tgt_be);
            nano_wr64_end(drow + 16u, (uint64_t)sec_offs[k], tgt_be);
            nano_wr64_end(drow + 24u, (uint64_t)sec_lens[k], tgt_be);
            nano_wr64_end(drow + 32u, (uint64_t)sec_lens[k], tgt_be);
        }

        accum_len += cur_off;
        pos += c_len;
    }

    *out_buf = accum;
    *out_len = accum_len;
    return RXNANO_OK;
}
#endif

/* =========================================================================
 * Cross-Module Linker Directly Over XIP RXC9
 * ========================================================================= */
static int nano_find_native_idx(const rxnano_vm *vm, const char *sym, uint32_t *out_idx) {
    uint32_t i;
    for (i = 0u; i < vm->num_natives; i++) {
        if (strcmp(vm->natives[i].name, sym) == 0) {
            *out_idx = i;
            return 1;
        }
    }
    return 0;
}

static int nano_register_module_exports(rxnano_vm *vm, uint16_t m) {
    rxnano_module *mod = vm->modules[m];
    uint32_t p, cur_id, steps = 0u;
    for (p = 0u; p < mod->num_procs; p++) {
        const rxnano_proc_desc *pd = &mod->procs[p];
        if (!(pd->flags & NANO_PROC_FLG_IMPORTED)) {
            mod->resolved_procs[p] = NANO_MAKE_BC_HANDLE(m, p);
            if ((pd->flags & NANO_PROC_FLG_EXPOSED) && pd->expose_name != NULL) {
                const char *sym = pd->expose_name;
                uint32_t ex;
                int replaced = 0;
                for (ex = 0u; ex < vm->num_exp_procs; ex++) {
                    if (strcmp(vm->exp_procs[ex].sym, sym) == 0) {
                        vm->exp_procs[ex].proc_handle = mod->resolved_procs[p];
                        replaced = 1;
                        break;
                    }
                }
                if (!replaced) {
                    if (vm->num_exp_procs == vm->cap_exp_procs) {
                        uint32_t ncap = vm->cap_exp_procs ? vm->cap_exp_procs * 2u : 16u;
                        void *ne = nano_realloc(vm, vm->exp_procs,
                                                (size_t)vm->cap_exp_procs * sizeof(*vm->exp_procs),
                                                (size_t)ncap * sizeof(*vm->exp_procs));
                        if (!ne) return RXNANO_ERR_NOMEM;
                        vm->exp_procs = ne;
                        vm->cap_exp_procs = ncap;
                    }
                    vm->exp_procs[vm->num_exp_procs].sym = sym;
                    vm->exp_procs[vm->num_exp_procs].proc_handle = mod->resolved_procs[p];
                    vm->num_exp_procs++;
                }
            }
        }
    }

    /* Walk expose_head directly in XIP RXC9 for EXPOSE_REG_CONST */
    for (cur_id = mod->expose_head;
         cur_id != RXBIN009_NONE && cur_id < mod->pool_slot_count && steps < mod->pool_slot_count;
         steps++) {
        uint32_t rec_off = nano_rd32_host((const unsigned char *)&mod->pool_slots[cur_id]);
        const unsigned char *erec;
        uint32_t etag, nxt;
        if (rec_off < 24u || rec_off > mod->rxc9_len - 37u) break;
        erec = mod->rxc9 + rec_off;
        etag = nano_rd32_host(erec + 8u);
        nxt  = nano_rd32_host(erec + 24u);
        if (etag == (uint32_t)EXPOSE_REG_CONST) {
            uint32_t greg = nano_rd32_host(erec + 28u);
            const char *gsym = (const char *)(erec + 36u);
            if (greg < mod->num_globals) {
                uint32_t gx;
                int found = 0;
                for (gx = 0u; gx < vm->num_exp_globals; gx++) {
                    if (strcmp(vm->exp_globals[gx].sym, gsym) == 0) {
                        mod->global_ptrs[greg] = vm->exp_globals[gx].slot;
                        found = 1;
                        break;
                    }
                }
                if (!found) {
                    if (vm->num_exp_globals == vm->cap_exp_globals) {
                        uint32_t ncap = vm->cap_exp_globals ? vm->cap_exp_globals * 2u : 16u;
                        void *ng = nano_realloc(vm, vm->exp_globals,
                                                (size_t)vm->cap_exp_globals * sizeof(*vm->exp_globals),
                                                (size_t)ncap * sizeof(*vm->exp_globals));
                        if (!ng) return RXNANO_ERR_NOMEM;
                        vm->exp_globals = ng;
                        vm->cap_exp_globals = ncap;
                    }
                    mod->global_ptrs[greg] = &mod->globals[greg];
                    vm->exp_globals[vm->num_exp_globals].sym = gsym;
                    vm->exp_globals[vm->num_exp_globals].slot = &mod->globals[greg];
                    vm->num_exp_globals++;
                }
            }
        }
        cur_id = nxt;
    }
    return RXNANO_OK;
}

static int nano_find_exp_proc(const rxnano_vm *vm, const char *sym, uint32_t *out_handle) {
    uint32_t ex;
    for (ex = 0u; ex < vm->num_exp_procs; ex++) {
        if (strcmp(vm->exp_procs[ex].sym, sym) == 0) {
            *out_handle = vm->exp_procs[ex].proc_handle;
            return 1;
        }
    }
    return 0;
}

int rxnano_link(rxnano_vm *vm) {
    uint16_t m;
    uint32_t p;

    if (!vm) return RXNANO_ERR_ARGS;
    vm->num_exp_procs = 0u;
    vm->num_exp_globals = 0u;

    /* Step 1: Trigger optional provider resolution for META_PROVIDER / META_AUTOLOAD entries */
    if (vm->host.resolve_provider) {
        for (m = 0u; m < vm->num_modules; m++) {
            rxnano_module *mod = vm->modules[m];
            uint16_t k;
            for (k = 0u; k < mod->num_providers; k++) {
                const char *prov = mod->provider_names[k];
                if (prov && prov[0] &&
                    strcmp(prov, "rxroots") != 0 && strcmp(prov, "rxcheckpoint") != 0) {
                    (void)vm->host.resolve_provider(vm->host.user_data, vm, prov);
                }
            }
        }
    }

    /* Step 2: Register all exported bytecode procedures and exposed global registers */
    for (m = 0u; m < vm->num_modules; m++) {
        int rrc = nano_register_module_exports(vm, m);
        if (rrc != RXNANO_OK) return rrc;
    }

    /* Step 3: Bind imported procedures against native RXPA table first, then exported bytecode procs */
    for (m = 0u; m < vm->num_modules; m++) {
        rxnano_module *mod = vm->modules[m];
        for (p = 0u; p < mod->num_procs; p++) {
            const rxnano_proc_desc *pd = &mod->procs[p];
            if (pd->flags & NANO_PROC_FLG_IMPORTED) {
                const char *sym = pd->expose_name ? pd->expose_name : pd->name;
                uint32_t nidx = 0u;
                uint32_t bch = 0u;
                if (nano_find_native_idx(vm, sym, &nidx)) {
                    mod->resolved_procs[p] = NANO_PROC_NATIVE_BIT | nidx;
                } else if (nano_find_exp_proc(vm, sym, &bch)) {
                    mod->resolved_procs[p] = bch;
                } else {
                    mod->resolved_procs[p] = 0u;
                    if (vm->host.resolve_provider) {
                        const char *dot = strchr(sym, '.');
                        if (dot && (size_t)(dot - sym) < 47u) {
                            char pbuf[48];
                            size_t pl = (size_t)(dot - sym);
                            uint16_t prev_mods = vm->num_modules;
                            memcpy(pbuf, sym, pl);
                            pbuf[pl] = '\0';
                            if (vm->host.resolve_provider(vm->host.user_data, vm, pbuf) == RXNANO_OK) {
                                uint16_t nm;
                                for (nm = prev_mods; nm < vm->num_modules; nm++) {
                                    int rrc = nano_register_module_exports(vm, nm);
                                    if (rrc != RXNANO_OK) return rrc;
                                    /* Trigger nested providers on newly autoloaded modules */
                                    if (vm->modules[nm]->num_providers > 0u) {
                                        uint16_t pk;
                                        for (pk = 0u; pk < vm->modules[nm]->num_providers; pk++) {
                                            const char *np = vm->modules[nm]->provider_names[pk];
                                            if (np && np[0] &&
                                                strcmp(np, "rxroots") != 0 &&
                                                strcmp(np, "rxcheckpoint") != 0) {
                                                (void)vm->host.resolve_provider(vm->host.user_data, vm, np);
                                            }
                                        }
                                    }
                                }
                                mod = vm->modules[m];
                                pd = &mod->procs[p];
                                if (nano_find_native_idx(vm, sym, &nidx)) {
                                    mod->resolved_procs[p] = NANO_PROC_NATIVE_BIT | nidx;
                                } else if (nano_find_exp_proc(vm, sym, &bch)) {
                                    mod->resolved_procs[p] = bch;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    vm->linked = 1u;
    return RXNANO_OK;
}
