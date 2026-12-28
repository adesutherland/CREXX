/*
 * cREXX License (MIT)
 *
 * Module loaders & cross-module linker for rxnano:
 *   - Option 2A: Streaming RXBIN 008 (cReXx008) reader, LZSS decompressor,
 *     2-pass varint -> uint16_t width-flagged bytecode transcoder, and
 *     L / proc.start / .jtable (LINEAR, OPENHASH, ACPH) target backpatcher.
 *     Compiled out when RXNANO_XIP_ONLY is defined for ultra-tiny Flash MCUs.
 *   - Option 2B: Zero-copy .rxnbin ("RXNL" / "RXNB") Execute-In-Place (XIP)
 *     mounter pointing const module slices directly into Flash / ROM / DCSS.
 */

#include "rxnano_internal.h"
#include "rxnano_ops_private.h"
#include "../../binutils/include/rxbin.h"

#ifndef RXNANO_XIP_ONLY
static size_t nano_align8_sz(size_t n) {
    return (n + 7u) & ~(size_t)7u;
}
#endif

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

/* =========================================================================
 * Option 2B: Pre-Packed .rxnbin Zero-Copy XIP Mounter
 * ========================================================================= */
int rxnano_mount_xip(rxnano_vm *vm, const unsigned char *xip_image, size_t size) {
    int img_be;
    int host_be = RXNANO_BIG_ENDIAN ? 1 : 0;
    const unsigned char *img = xip_image;
    int need_ram_clone = 0;
    unsigned char *cloned = NULL;
    uint32_t version, total_bytes, mod_count, rxg8_off, rxg8_len, mod_dir_off;
    uint32_t m;

    if (!vm || !xip_image || size < 32u) {
        nano_set_error(vm, "invalid or truncated .rxnbin XIP image");
        return RXNANO_ERR_FORMAT;
    }
    if (memcmp(xip_image, RXNANO_RXNBIN_MAGIC_LE, 4u) == 0) img_be = 0;
    else if (memcmp(xip_image, RXNANO_RXNBIN_MAGIC_BE, 4u) == 0) img_be = 1;
    else {
        nano_set_error(vm, "unrecognized .rxnbin magic (expected RXNL or RXNB)");
        return RXNANO_ERR_FORMAT;
    }

    /* If image endianness differs from host OR pointer is not 8-byte aligned,
     * clone into 8-byte-aligned arena RAM so strict-alignment CPUs never fault. */
#ifdef RXNANO_XIP_ONLY
    if (img_be != host_be) {
        nano_set_error(vm, "cross-endian .rxnbin disabled in RXNANO_XIP_ONLY build");
        return RXNANO_ERR_FORMAT;
    }
#endif
    if (img_be != host_be || (((uintptr_t)xip_image) & 7u) != 0u) {
        need_ram_clone = 1;
    }

#define RD32(off) (img_be ? (((uint32_t)img[(off)] << 24u) | ((uint32_t)img[(off)+1u] << 16u) | \
                             ((uint32_t)img[(off)+2u] << 8u) | (uint32_t)img[(off)+3u]) \
                          : nano_read_le32(img + (off)))

    version     = RD32(4u);
    total_bytes = RD32(8u);
    mod_count   = RD32(12u);
    rxg8_off    = RD32(16u);
    rxg8_len    = RD32(20u);
    mod_dir_off = RD32(24u);

    if (version != RXNANO_RXNBIN_VERSION || total_bytes > size ||
        mod_count == 0u || mod_count > 4096u ||
        mod_dir_off != 32u ||
        (uint64_t)mod_dir_off + (uint64_t)mod_count * 80u > (uint64_t)total_bytes ||
        (rxg8_len > 0u && ((uint64_t)rxg8_off + rxg8_len > total_bytes))) {
        nano_set_error(vm, "corrupt .rxnbin header or section directory bounds");
        return RXNANO_ERR_FORMAT;
    }

    if (need_ram_clone) {
        cloned = (unsigned char *)nano_alloc(vm, total_bytes);
        if (!cloned) {
            nano_set_error(vm, "out of arena memory cloning unaligned/cross-endian .rxnbin");
            return RXNANO_ERR_NOMEM;
        }
        memcpy(cloned, xip_image, total_bytes);
        img = cloned;
    }

    for (m = 0u; m < mod_count; m++) {
        size_t db = (size_t)mod_dir_off + (size_t)m * 80u;
        uint32_t name_off      = RD32(db + 0u);
        uint32_t ro_blob_off   = RD32(db + 4u);
        uint32_t ro_blob_len   = RD32(db + 8u);
        uint32_t code_off      = RD32(db + 12u);
        uint32_t code_hw_len   = RD32(db + 16u);
        uint32_t strs_off      = RD32(db + 20u);
        uint32_t num_strs      = RD32(db + 24u);
        uint32_t bins_off      = RD32(db + 28u);
        uint32_t num_bins      = RD32(db + 32u);
        uint32_t floats_off    = RD32(db + 36u);
        uint32_t num_floats    = RD32(db + 40u);
        uint32_t procs_off     = RD32(db + 44u);
        uint32_t num_procs     = RD32(db + 48u);
        uint32_t exp_regs_off  = RD32(db + 52u);
        uint32_t num_exp_regs  = RD32(db + 56u);
        uint32_t lines_off     = RD32(db + 60u);
        uint32_t num_lines     = RD32(db + 64u);
        uint32_t providers_off = RD32(db + 68u);
        uint32_t prov_and_init = RD32(db + 72u);
        uint32_t num_providers = prov_and_init & 0xFFFFu;
        uint32_t extra_inits   = (prov_and_init >> 16u) & 0xFFFFu;
        uint32_t glob_init     = RD32(db + 76u);
        rxnano_module *mod;

        /* Bounds & alignment verification */
        if ((uint64_t)ro_blob_off + ro_blob_len > total_bytes ||
            name_off >= ro_blob_len ||
            (code_off & 1u) != 0u || (uint64_t)code_off + (uint64_t)code_hw_len * 2u > total_bytes ||
            (strs_off & 3u) != 0u || (uint64_t)strs_off + (uint64_t)num_strs * sizeof(rxnano_str_desc) > total_bytes ||
            (bins_off & 3u) != 0u || (uint64_t)bins_off + (uint64_t)num_bins * sizeof(rxnano_str_desc) > total_bytes ||
            (floats_off & 7u) != 0u || (uint64_t)floats_off + (uint64_t)num_floats * sizeof(double) > total_bytes ||
            (procs_off & 3u) != 0u || (uint64_t)procs_off + (uint64_t)num_procs * sizeof(rxnano_proc_desc) > total_bytes ||
            (exp_regs_off & 3u) != 0u || (uint64_t)exp_regs_off + (uint64_t)num_exp_regs * sizeof(rxnano_expose_reg_desc) > total_bytes ||
            (num_lines > 0u && ((lines_off & 1u) != 0u || (uint64_t)lines_off + (uint64_t)num_lines * sizeof(rxnano_line_desc) > total_bytes)) ||
            ((num_providers > 0u || extra_inits > 0u) &&
             ((providers_off & 3u) != 0u ||
              (uint64_t)providers_off + (uint64_t)num_providers * 4u + (uint64_t)extra_inits * 2u > total_bytes))) {
            nano_set_error(vm, "corrupt .rxnbin module section bounds");
            return RXNANO_ERR_FORMAT;
        }

#ifndef RXNANO_XIP_ONLY
        if (cloned && img_be != host_be) {
            uint32_t k, pos;
            uint16_t *cp = (uint16_t *)(cloned + code_off);
            uint32_t *u32p;
            for (k = 0u; k < code_hw_len; k++) cp[k] = nano_bswap16(cp[k]);
            /* Reverse multi-halfword (32-bit / 64-bit) immediate operand order across endianness */
            for (pos = 0u; pos < code_hw_len; ) {
                uint16_t hdr = cp[pos++];
                uint16_t op = (uint16_t)(hdr & 0x03FFu);
                const rxnano_op_desc *d;
                unsigned int wcs[6], a;
                if (op >= RXNANO_MAX_OPCODES) break;
                d = &rxnano_op_table[op];
                if (((hdr >> 10u) & 3u) == 3u) {
                    uint16_t esc = cp[pos++];
                    for (a = 0u; a < 6u; a++) wcs[a] = (esc >> (a * 2u)) & 3u;
                } else {
                    wcs[0] = (hdr >> 10u) & 3u;
                    wcs[1] = (hdr >> 12u) & 3u;
                    wcs[2] = (hdr >> 14u) & 3u;
                    wcs[3] = 0u; wcs[4] = 0u; wcs[5] = 0u;
                }
                for (a = 0u; a < d->arity && pos <= code_hw_len; a++) {
                    if (wcs[a] == 0u) {
                        pos += 1u;
                    } else if (wcs[a] == 1u && pos + 2u <= code_hw_len) {
                        uint16_t t = cp[pos]; cp[pos] = cp[pos + 1u]; cp[pos + 1u] = t;
                        pos += 2u;
                    } else if (pos + 4u <= code_hw_len) {
                        uint16_t t0 = cp[pos], t1 = cp[pos + 1u];
                        cp[pos] = cp[pos + 3u]; cp[pos + 1u] = cp[pos + 2u];
                        cp[pos + 2u] = t1;      cp[pos + 3u] = t0;
                        pos += 4u;
                    } else break;
                }
            }
            u32p = (uint32_t *)(cloned + strs_off);
            for (k = 0u; k < num_strs * 2u; k++) u32p[k] = nano_bswap32(u32p[k]);
            u32p = (uint32_t *)(cloned + bins_off);
            for (k = 0u; k < num_bins * 2u; k++) u32p[k] = nano_bswap32(u32p[k]);
            for (k = 0u; k < num_floats; k++) {
                unsigned char *fp = cloned + floats_off + k * 8u;
                int b;
                for (b = 0; b < 4; b++) {
                    unsigned char t = fp[b]; fp[b] = fp[7 - b]; fp[7 - b] = t;
                }
            }
            for (k = 0u; k < num_procs; k++) {
                unsigned char *pp = cloned + procs_off + k * sizeof(rxnano_proc_desc);
                uint32_t *w = (uint32_t *)pp;
                uint16_t *hw = (uint16_t *)(pp + 16u);
                w[0] = nano_bswap32(w[0]); w[1] = nano_bswap32(w[1]);
                w[2] = nano_bswap32(w[2]); w[3] = nano_bswap32(w[3]);
                hw[0] = nano_bswap16(hw[0]); hw[1] = nano_bswap16(hw[1]);
            }
            u32p = (uint32_t *)(cloned + exp_regs_off);
            for (k = 0u; k < num_exp_regs * 2u; k++) u32p[k] = nano_bswap32(u32p[k]);
            if (num_lines > 0u) {
                uint16_t *lp = (uint16_t *)(cloned + lines_off);
                for (k = 0u; k < num_lines * 2u; k++) lp[k] = nano_bswap16(lp[k]);
            }
            if (num_providers > 0u) {
                u32p = (uint32_t *)(cloned + providers_off);
                for (k = 0u; k < num_providers; k++) u32p[k] = nano_bswap32(u32p[k]);
            }
            if (extra_inits > 0u) {
                uint16_t *ip = (uint16_t *)(cloned + providers_off + num_providers * 4u);
                for (k = 0u; k < extra_inits; k++) ip[k] = nano_bswap16(ip[k]);
            }
        }
#endif

        mod = (rxnano_module *)nano_zalloc(vm, sizeof(rxnano_module));
        if (!mod) return RXNANO_ERR_NOMEM;

        mod->ro_blob      = img + ro_blob_off;
        mod->ro_blob_len  = ro_blob_len;
        mod->name         = (const char *)(mod->ro_blob + name_off);
        mod->code         = (const uint16_t *)(img + code_off);
        mod->code_hw_len  = code_hw_len;
        mod->strs         = (const rxnano_str_desc *)(img + strs_off);
        mod->num_strs     = num_strs;
        mod->bins         = (const rxnano_str_desc *)(img + bins_off);
        mod->num_bins     = num_bins;
        mod->floats       = (const double *)(img + floats_off);
        mod->num_floats   = num_floats;
        mod->procs        = (const rxnano_proc_desc *)(img + procs_off);
        mod->num_procs    = num_procs;
        mod->exp_regs     = (const rxnano_expose_reg_desc *)(img + exp_regs_off);
        mod->num_exp_regs = num_exp_regs;
        mod->lines        = num_lines ? (const rxnano_line_desc *)(img + lines_off) : NULL;
        mod->num_lines    = (uint16_t)num_lines;
        mod->provider_name_offs = num_providers ? (uint32_t *)(uintptr_t)(img + providers_off) : NULL;
        mod->num_providers = (uint16_t)num_providers;
        mod->num_globals  = (uint16_t)(glob_init & 0xFFFFu);
        mod->init_proc_idx = (uint16_t)((glob_init >> 16u) & 0xFFFFu);
        mod->extra_init_procs = extra_inits ? (const uint16_t *)(img + providers_off + num_providers * 4u) : NULL;
        mod->num_extra_inits  = (uint16_t)extra_inits;
        mod->rxg8         = rxg8_len ? (img + rxg8_off) : NULL;
        mod->rxg8_len     = rxg8_len;
        mod->is_xip       = (cloned == NULL) ? 1u : 0u;
        mod->owned_block  = (m == 0u) ? cloned : NULL;

        if (nano_alloc_mod_sram(vm, mod) != RXNANO_OK ||
            nano_append_module(vm, mod) != RXNANO_OK) {
            return RXNANO_ERR_NOMEM;
        }
    }
#undef RD32
    return RXNANO_OK;
}

/* =========================================================================
 * Option 2A: Streaming RXBIN 008 Reader, 2-Pass 16-Bit Transcoder & Patcher
 * ========================================================================= */
#ifdef RXNANO_XIP_ONLY

int rxnano_load_rxbin_ex(rxnano_vm *vm, const unsigned char *data, size_t size,
                         rxnano_pc_map_cb pc_cb, void *pc_ud) {
    (void)pc_cb;
    (void)pc_ud;
    if (vm && data && size >= 32u &&
        (memcmp(data, RXNANO_RXNBIN_MAGIC_LE, 4u) == 0 ||
         memcmp(data, RXNANO_RXNBIN_MAGIC_BE, 4u) == 0)) {
        return rxnano_mount_xip(vm, data, size);
    }
    nano_set_error(vm, NANO_DIAG_STR("RXBIN 008 loader disabled in RXNANO_XIP_ONLY build; mount .rxnbin"));
    return RXNANO_ERR_FORMAT;
}

int rxnano_load_rxbin(rxnano_vm *vm, const unsigned char *data, size_t size) {
    return rxnano_load_rxbin_ex(vm, data, size, NULL, NULL);
}

int rxnano_serialize_xip(rxnano_vm *vm, int big_endian,
                         unsigned char **out_buf, size_t *out_len) {
    (void)vm; (void)big_endian; (void)out_buf; (void)out_len;
    return RXNANO_ERR_FORMAT;
}

#else /* !RXNANO_XIP_ONLY */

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

typedef struct nano_var_cur {
    const unsigned char *cur;
    const unsigned char *end;
    uint64_t queued;
    uint8_t  has_queued;
} nano_var_cur;

static void nano_var_init(nano_var_cur *r, const unsigned char *d, size_t n) {
    r->cur = d;
    r->end = d + n;
    r->queued = 0u;
    r->has_queued = 0u;
}

static int nano_var_read(nano_var_cur *r, uint64_t *val) {
    unsigned char f;
    if (r->has_queued) {
        r->has_queued = 0u;
        *val = r->queued;
        return 1;
    }
    if (r->cur >= r->end) return 0;
    f = *(r->cur++);
    if ((f & 0x80u) == 0u) { *val = f; return 1; }
    if ((f & 0xC0u) == 0x80u) {
        *val = (uint64_t)((f >> 3u) & 0x07u);
        r->queued = (uint64_t)(f & 0x07u);
        r->has_queued = 1u;
        return 1;
    }
    if ((f & 0xE0u) == 0xC0u) {
        if (r->end - r->cur < 1) return 0;
        *val = ((uint64_t)(f & 0x1Fu) << 8u) | (uint64_t)*(r->cur++);
        return 1;
    }
    if ((f & 0xF0u) == 0xE0u) {
        if (r->end - r->cur < 2) return 0;
        *val = ((uint64_t)(f & 0x0Fu) << 16u) | ((uint64_t)r->cur[0] << 8u) | (uint64_t)r->cur[1];
        r->cur += 2; return 1;
    }
    if ((f & 0xF8u) == 0xF0u) {
        if (r->end - r->cur < 3) return 0;
        *val = ((uint64_t)(f & 0x07u) << 24u) | ((uint64_t)r->cur[0] << 16u) |
               ((uint64_t)r->cur[1] << 8u) | (uint64_t)r->cur[2];
        r->cur += 3; return 1;
    }
    if ((f & 0xFCu) == 0xF8u) {
        if (r->end - r->cur < 4) return 0;
        *val = ((uint64_t)(f & 0x03u) << 32u) | ((uint64_t)r->cur[0] << 24u) |
               ((uint64_t)r->cur[1] << 16u) | ((uint64_t)r->cur[2] << 8u) | (uint64_t)r->cur[3];
        r->cur += 4; return 1;
    }
    if ((f & 0xFEu) == 0xFCu) {
        if (r->end - r->cur < 5) return 0;
        *val = ((uint64_t)(f & 0x01u) << 40u) | ((uint64_t)r->cur[0] << 32u) |
               ((uint64_t)r->cur[1] << 24u) | ((uint64_t)r->cur[2] << 16u) |
               ((uint64_t)r->cur[3] << 8u) | (uint64_t)r->cur[4];
        r->cur += 5; return 1;
    }
    if (f == 0xFEu) {
        if (r->end - r->cur < 6) return 0;
        *val = ((uint64_t)r->cur[0] << 40u) | ((uint64_t)r->cur[1] << 32u) |
               ((uint64_t)r->cur[2] << 24u) | ((uint64_t)r->cur[3] << 16u) |
               ((uint64_t)r->cur[4] << 8u) | (uint64_t)r->cur[5];
        r->cur += 6; return 1;
    }
    if (r->end - r->cur < 8) return 0;
    *val = ((uint64_t)r->cur[0] << 56u) | ((uint64_t)r->cur[1] << 48u) |
           ((uint64_t)r->cur[2] << 40u) | ((uint64_t)r->cur[3] << 32u) |
           ((uint64_t)r->cur[4] << 24u) | ((uint64_t)r->cur[5] << 16u) |
           ((uint64_t)r->cur[6] << 8u) | (uint64_t)r->cur[7];
    r->cur += 8;
    return 1;
}

typedef struct nano_raw_rec {
    uint32_t             type;
    uint32_t             compact_idx;
    const unsigned char *payload;     /* RXC8 payload, or NULL for streamed RXD8 meta */
    uint32_t             payload_len;
    uint32_t             chain_next;  /* next rid in proc/expose/meta chain */
    uint32_t             aux_u32;     /* fn_id / prov_str_id / word_pc */
    uint16_t             aux_u16;     /* source line number */
    uint16_t             stamp;       /* module stamp (m + 1) when assigned */
    uint16_t             owned_stamp; /* module stamp (m + 1) when owned by m */
    uint16_t             jtab_stamp;  /* module stamp (m + 1) when used as .jtable */
} nano_raw_rec;

typedef struct nano_pool_tmp {
    nano_raw_rec *recs;
    uint32_t      rec_cap;
    uint32_t      rec_count;
} nano_pool_tmp;

typedef struct nano_u32_vec {
    uint32_t *items;
    uint32_t  len;
    uint32_t  cap;
} nano_u32_vec;

static int nano_vec_push(rxnano_vm *vm, nano_u32_vec *v, uint32_t val) {
    if (v->len == v->cap) {
        uint32_t ncap = v->cap ? v->cap * 2u : 32u;
        uint32_t *ni = (uint32_t *)nano_realloc(vm, v->items,
                                                (size_t)v->cap * sizeof(uint32_t),
                                                (size_t)ncap * sizeof(uint32_t));
        if (!ni) return 0;
        v->items = ni;
        v->cap = ncap;
    }
    v->items[v->len++] = val;
    return 1;
}

static int nano_pool_ensure_rid(rxnano_vm *vm, nano_pool_tmp *pl, uint32_t rid) {
    if (rid >= pl->rec_cap) {
        uint32_t ncap = pl->rec_cap ? pl->rec_cap * 2u : 32u;
        nano_raw_rec *nr;
        while (ncap <= rid) ncap *= 2u;
        nr = (nano_raw_rec *)nano_realloc(vm, pl->recs,
                                          (size_t)pl->rec_cap * sizeof(nano_raw_rec),
                                          (size_t)ncap * sizeof(nano_raw_rec));
        if (!nr) return 0;
        memset(nr + pl->rec_cap, 0, (size_t)(ncap - pl->rec_cap) * sizeof(nano_raw_rec));
        pl->recs = nr;
        pl->rec_cap = ncap;
    }
    if (rid >= pl->rec_count) pl->rec_count = rid + 1u;
    return 1;
}

static const unsigned char *nano_open_section(rxnano_vm *vm,
                                              const unsigned char *img, size_t img_len,
                                              uint32_t sec_idx,
                                              size_t *out_len,
                                              unsigned char **out_owned) {
    const unsigned char *row = img + 64u + (size_t)sec_idx * 40u;
    uint32_t kind = nano_read_le32(row);
    uint32_t flags = nano_read_le32(row + 4u);
    uint32_t align = nano_read_le32(row + 8u);
    uint32_t res = nano_read_le32(row + 12u);
    uint64_t off = nano_read_le64(row + 16u);
    uint64_t stored = nano_read_le64(row + 24u);
    uint64_t expanded = nano_read_le64(row + 32u);

    *out_owned = NULL;
    if (kind != sec_idx + 1u || (flags & ~1u) != 0u || align != 8u || res != 0u ||
        off > img_len || stored > img_len - (size_t)off || expanded > UINT32_C(0x3FFFFFF0)) {
        return NULL;
    }
    if (flags & 1u) {
        unsigned char *buf;
        if (stored == 0u || stored >= expanded) return NULL;
        buf = (unsigned char *)nano_alloc(vm, (size_t)expanded);
        if (!buf) return NULL;
        if (!nano_lzss_decompress(img + (size_t)off, (size_t)stored, buf, (size_t)expanded)) {
            nano_free(vm, buf);
            return NULL;
        }
        *out_owned = buf;
        *out_len = (size_t)expanded;
        return buf;
    }
    if (stored != expanded) return NULL;
    *out_len = (size_t)stored;
    return img + (size_t)off;
}

static unsigned int nano_width_code_i64(int64_t v) {
    if (v >= -32768 && v <= 32767) return 0u;
    if (v >= (-2147483647LL - 1LL) && v <= 2147483647LL) return 1u;
    return 2u;
}

static unsigned int nano_width_code_u32(uint32_t v) {
    return (v <= 65535u) ? 0u : 1u;
}

static void nano_emit_val(uint16_t **out_ref, unsigned int wcode, int64_t sval, uint32_t uval, int is_signed) {
    uint16_t *p = *out_ref;
    if (wcode == 0u) {
        p[0] = is_signed ? (uint16_t)(int16_t)sval : (uint16_t)uval;
        *out_ref = p + 1;
    } else if (wcode == 1u) {
        uint32_t u = is_signed ? (uint32_t)(int32_t)sval : uval;
#if RXNANO_BIG_ENDIAN
        p[0] = (uint16_t)(u >> 16u);
        p[1] = (uint16_t)(u & 0xFFFFu);
#else
        p[0] = (uint16_t)(u & 0xFFFFu);
        p[1] = (uint16_t)(u >> 16u);
#endif
        *out_ref = p + 2;
    } else {
        uint64_t u64 = (uint64_t)sval;
        uint32_t hi = (uint32_t)(u64 >> 32u);
        uint32_t lo = (uint32_t)(u64 & UINT32_C(0xFFFFFFFF));
#if RXNANO_BIG_ENDIAN
        p[0] = (uint16_t)(hi >> 16u);
        p[1] = (uint16_t)(hi & 0xFFFFu);
        p[2] = (uint16_t)(lo >> 16u);
        p[3] = (uint16_t)(lo & 0xFFFFu);
#else
        p[0] = (uint16_t)(lo & 0xFFFFu);
        p[1] = (uint16_t)(lo >> 16u);
        p[2] = (uint16_t)(hi & 0xFFFFu);
        p[3] = (uint16_t)(hi >> 16u);
#endif
        *out_ref = p + 4;
    }
}

/* Remap all 32-bit word targets inside a .jtable binary payload in-place */
static int nano_patch_jtable_blob(unsigned char *bytes, size_t len,
                                  const uint32_t *word_to_hw, size_t word_count) {
    unsigned char alg;
    uint16_t hdr_size;
    uint32_t case_count;
    if (len < RX_JTABLE_HEADER_SIZE) return 0;
    alg = bytes[0];
    hdr_size = nano_read_le16(bytes + 2u);
    case_count = nano_read_le32(bytes + 8u);
    if (alg == RX_JTABLE_ALG_LINEAR) {
        uint32_t i;
        if (hdr_size != RX_JTABLE_HEADER_SIZE ||
            (size_t)hdr_size + (size_t)case_count * RX_JTABLE_LINEAR_ENTRY_SIZE > len) return 0;
        for (i = 0u; i < case_count; i++) {
            size_t eo = (size_t)hdr_size + (size_t)i * RX_JTABLE_LINEAR_ENTRY_SIZE;
            uint32_t tgt = nano_read_le32(bytes + eo + 8u);
            if (tgt >= word_count) return 0;
            nano_write_le32(bytes + eo + 8u, word_to_hw[tgt]);
        }
        return 1;
    }
    if (alg == RX_JTABLE_ALG_OPENHASH) {
        uint32_t slot_count, i;
        if (hdr_size != RX_JTABLE_OPEN_HEADER_SIZE || len < 16u) return 0;
        slot_count = nano_read_le32(bytes + 12u);
        if ((size_t)hdr_size + (size_t)slot_count * RX_JTABLE_OPEN_SLOT_SIZE > len) return 0;
        for (i = 0u; i < slot_count; i++) {
            size_t so = (size_t)hdr_size + (size_t)i * RX_JTABLE_OPEN_SLOT_SIZE;
            uint32_t key_off = nano_read_le32(bytes + so + 4u);
            if (key_off != RX_JTABLE_OPEN_EMPTY) {
                uint32_t tgt = nano_read_le32(bytes + so + 12u);
                if (tgt >= word_count) return 0;
                nano_write_le32(bytes + so + 12u, word_to_hw[tgt]);
            }
        }
        return 1;
    }
    if (alg == RX_JTABLE_ALG_ACPH) {
        /* Walk ACPH trie nodes recursively via small bounded stack */
        uint32_t node_stack[64];
        int sp = 0;
        if (hdr_size != RX_JTABLE_ACPH_HEADER_SIZE || len < 16u) return 0;
        node_stack[sp++] = nano_read_le32(bytes + 12u);
        while (sp > 0) {
            uint32_t noff = node_stack[--sp];
            uint16_t slot_count, s;
            if ((size_t)noff + RX_JTABLE_ACPH_NODE_SIZE > len) return 0;
            slot_count = nano_read_le16(bytes + noff + 4u);
            if ((size_t)noff + RX_JTABLE_ACPH_NODE_SIZE + (size_t)slot_count * RX_JTABLE_ACPH_SLOT_SIZE > len)
                return 0;
            for (s = 0u; s < slot_count; s++) {
                size_t soff = (size_t)noff + RX_JTABLE_ACPH_NODE_SIZE + (size_t)s * RX_JTABLE_ACPH_SLOT_SIZE;
                unsigned char skind = bytes[soff + 2u];
                uint32_t voff = nano_read_le32(bytes + soff + 4u);
                if (skind == RX_JTABLE_ACPH_SLOT_LEAF) {
                    uint32_t tgt;
                    if ((size_t)voff + RX_JTABLE_ACPH_LEAF_SIZE > len) return 0;
                    tgt = nano_read_le32(bytes + voff + 8u);
                    if (tgt >= word_count) return 0;
                    nano_write_le32(bytes + voff + 8u, word_to_hw[tgt]);
                } else if (skind == RX_JTABLE_ACPH_SLOT_CHILD) {
                    if (sp >= 64) return 0;
                    node_stack[sp++] = voff;
                }
            }
        }
        return 1;
    }
    return 0;
}

int rxnano_load_rxbin_ex(rxnano_vm *vm, const unsigned char *data, size_t size,
                         rxnano_pc_map_cb pc_cb, void *pc_ud) {
    uint64_t declared_size, dir_off;
    uint32_t sec_count, mod_count, pool_count, const_recs;
    const unsigned char *rxm8 = NULL, *rxq8 = NULL, *rxc8 = NULL, *rxd8 = NULL, *rxg8 = NULL;
    unsigned char *own_rxm8 = NULL, *own_rxq8 = NULL, *own_rxc8 = NULL, *own_rxd8 = NULL, *own_rxg8 = NULL;
    size_t rxm8_len = 0u, rxq8_len = 0u, rxc8_len = 0u, rxd8_len = 0u, rxg8_len = 0u;
    unsigned char *shared_rxg8_copy = NULL;
    nano_pool_tmp *pools = NULL;
    nano_u32_vec m_strs = {NULL, 0u, 0u}, m_bins = {NULL, 0u, 0u}, m_flts = {NULL, 0u, 0u};
    nano_u32_vec m_prcs = {NULL, 0u, 0u}, m_exps = {NULL, 0u, 0u};
    nano_u32_vec m_provs = {NULL, 0u, 0u}, m_inits = {NULL, 0u, 0u}, m_lines = {NULL, 0u, 0u};
    uint32_t i;
    int rc = RXNANO_ERR_FORMAT;

    if (!vm || !data || size < 32u) {
        nano_set_error(vm, "truncated RXBIN 008 image");
        return RXNANO_ERR_FORMAT;
    }
    /* Accept .rxnbin transparently if passed to rxnano_load_rxbin */
    if (memcmp(data, RXNANO_RXNBIN_MAGIC_LE, 4u) == 0 ||
        memcmp(data, RXNANO_RXNBIN_MAGIC_BE, 4u) == 0) {
        return rxnano_mount_xip(vm, data, size);
    }
    if (size < 64u) {
        nano_set_error(vm, "truncated RXBIN 008 image");
        return RXNANO_ERR_FORMAT;
    }
    if (memcmp(data, RXBIN008_MAGIC, 8u) != 0 ||
        nano_read_le32(data + 8u) != 64u ||
        nano_read_le32(data + 12u) != 0u) {
        nano_set_error(vm, "invalid RXBIN 008 magic or non-zero header flags");
        return RXNANO_ERR_FORMAT;
    }
    declared_size = nano_read_le64(data + 16u);
    sec_count     = nano_read_le32(data + 24u);
    mod_count     = nano_read_le32(data + 28u);
    dir_off       = nano_read_le64(data + 32u);
    if (declared_size > size || sec_count != 6u || mod_count == 0u || dir_off != 64u ||
        size < 64u + 6u * 40u) {
        nano_set_error(vm, "invalid RXBIN 008 directory dimensions");
        return RXNANO_ERR_FORMAT;
    }

    /* Stream-open needed sections (note: section 5 RXI8 is skipped completely!) */
    rxm8 = nano_open_section(vm, data, (size_t)declared_size, 0u, &rxm8_len, &own_rxm8);
    rxq8 = nano_open_section(vm, data, (size_t)declared_size, 1u, &rxq8_len, &own_rxq8);
    rxc8 = nano_open_section(vm, data, (size_t)declared_size, 2u, &rxc8_len, &own_rxc8);
    rxd8 = nano_open_section(vm, data, (size_t)declared_size, 3u, &rxd8_len, &own_rxd8);
    rxg8 = nano_open_section(vm, data, (size_t)declared_size, 4u, &rxg8_len, &own_rxg8);
    if (!rxm8 || !rxq8 || !rxc8 || !rxd8 || !rxg8 ||
        rxm8_len < 16u || rxq8_len < 8u || rxc8_len < 16u || rxd8_len < 16u || rxg8_len < 48u ||
        memcmp(rxm8, "RXM8", 4u) != 0 || memcmp(rxq8, "RXQ8", 4u) != 0 ||
        memcmp(rxc8, "RXC8", 4u) != 0 || memcmp(rxd8, "RXD8", 4u) != 0 ||
        memcmp(rxg8, "RXG8", 4u) != 0) {
        nano_set_error(vm, "corrupt RXBIN 008 compressed sections or section magics");
        goto cleanup;
    }

    pool_count = nano_read_le32(rxc8 + 8u);
    const_recs = nano_read_le32(rxc8 + 12u);
    if (pool_count == 0u || pool_count > mod_count ||
        nano_read_le32(rxm8 + 8u) != mod_count ||
        nano_read_le32(rxm8 + 12u) != pool_count ||
        rxm8_len < 16u + (size_t)mod_count * 88u) {
        nano_set_error(vm, "inconsistent RXM8 / RXC8 pool counts");
        goto cleanup;
    }

    pools = (nano_pool_tmp *)nano_zalloc(vm, (size_t)pool_count * sizeof(nano_pool_tmp));
    if (!pools) { rc = RXNANO_ERR_NOMEM; goto cleanup; }

    /* Index RXC8 runtime constant records */
    {
        size_t pos = 16u;
        for (i = 0u; i < const_recs; i++) {
            uint32_t pidx, rid, rtype, rflags;
            uint64_t plen;
            size_t pad;
            nano_pool_tmp *pl;
            if (rxc8_len - pos < 24u) goto cleanup;
            pidx   = nano_read_le32(rxc8 + pos);
            rid    = nano_read_le32(rxc8 + pos + 4u);
            rtype  = nano_read_le32(rxc8 + pos + 8u);
            rflags = nano_read_le32(rxc8 + pos + 12u);
            plen   = nano_read_le64(rxc8 + pos + 16u);
            pos += 24u;
            if (pidx >= pool_count || rflags != 0u || plen > rxc8_len - pos) goto cleanup;
            pl = &pools[pidx];
            if (!nano_pool_ensure_rid(vm, pl, rid)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
            pl->recs[rid].type = rtype;
            pl->recs[rid].payload = rxc8 + pos;
            pl->recs[rid].payload_len = (uint32_t)plen;
            pl->recs[rid].compact_idx = UINT32_MAX;
            if ((rtype == (uint32_t)PROC_CONST || rtype == (uint32_t)EXPOSE_REG_CONST ||
                 rtype == (uint32_t)EXPOSE_PROC_CONST) && plen >= 4u) {
                pl->recs[rid].chain_next = nano_read_le32(rxc8 + pos);
            } else {
                pl->recs[rid].chain_next = RXBIN008_NONE;
            }
            pos += (size_t)plen;
            pad = (8u - (pos & 7u)) & 7u;
            if (pad > rxc8_len - pos) goto cleanup;
            pos += pad;
        }
    }

    /* Streaming scan of RXD8 metadata: preserve meta_head -> next links & fields
     * for META_INITIALIZER, META_PROVIDER, and META_SOURCE_STEP, then free own_rxd8! */
    {
        uint32_t meta_recs = nano_read_le32(rxd8 + 12u);
        size_t pos = 16u;
        for (i = 0u; i < meta_recs; i++) {
            uint32_t pidx, rid, rtype, rflags;
            uint64_t plen;
            const unsigned char *mp;
            size_t pad;
            nano_pool_tmp *pl;
            if (rxd8_len - pos < 24u) goto cleanup;
            pidx   = nano_read_le32(rxd8 + pos);
            rid    = nano_read_le32(rxd8 + pos + 4u);
            rtype  = nano_read_le32(rxd8 + pos + 8u);
            rflags = nano_read_le32(rxd8 + pos + 12u);
            plen   = nano_read_le64(rxd8 + pos + 16u);
            pos += 24u;
            if (pidx >= pool_count || rflags != 0u || plen > rxd8_len - pos) goto cleanup;
            mp = rxd8 + pos;
            pl = &pools[pidx];
            if (!nano_pool_ensure_rid(vm, pl, rid)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
            pl->recs[rid].type = rtype;
            pl->recs[rid].payload = NULL;
            pl->recs[rid].payload_len = (uint32_t)plen;
            pl->recs[rid].chain_next = (plen >= 8u) ? nano_read_le32(mp + 4u) : RXBIN008_NONE;
            if (rtype == (uint32_t)META_INITIALIZER && plen == 24u) {
                pl->recs[rid].aux_u32 = nano_read_le32(mp + 20u);
            } else if ((rtype == (uint32_t)META_PROVIDER && plen == 28u) ||
                       (rtype == (uint32_t)META_AUTOLOAD && plen == 24u)) {
                pl->recs[rid].aux_u32 = nano_read_le32(mp + 20u);
            } else if (vm->keep_lines && rtype == (uint32_t)META_SOURCE_STEP && plen == 48u) {
                uint64_t addr = nano_read_le64(mp + 8u);
                uint32_t line = nano_read_le32(mp + 32u);
                if (line > 0u && line <= 65535u && addr <= UINT32_MAX) {
                    pl->recs[rid].aux_u32 = (uint32_t)addr;
                    pl->recs[rid].aux_u16 = (uint16_t)line;
                }
            }
            pos += (size_t)plen;
            pad = (8u - (pos & 7u)) & 7u;
            if (pad > rxd8_len - pos) goto cleanup;
            pos += pad;
        }
    }
    if (own_rxd8) { nano_free(vm, own_rxd8); own_rxd8 = NULL; rxd8 = NULL; }

    /* Retain one compact copy of RXG8 shared across all modules in this container */
    shared_rxg8_copy = (unsigned char *)nano_alloc(vm, rxg8_len);
    if (!shared_rxg8_copy) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
    memcpy(shared_rxg8_copy, rxg8, rxg8_len);
    if (own_rxg8) { nano_free(vm, own_rxg8); own_rxg8 = NULL; rxg8 = NULL; }

    /* Transcode & materialize each module with per-module constant scoping */
    for (i = 0u; i < mod_count; i++) {
        const unsigned char *mrec = rxm8 + 16u + (size_t)i * 88u;
        uint64_t name_off   = nano_read_le64(mrec + 0u);
        uint64_t name_sz    = nano_read_le64(mrec + 8u);
        uint64_t inst_off   = nano_read_le64(mrec + 32u);
        uint64_t inst_bytes = nano_read_le64(mrec + 40u);
        uint64_t inst_words = nano_read_le64(mrec + 48u);
        uint32_t pidx       = nano_read_le32(mrec + 56u);
        uint32_t globals    = nano_read_le32(mrec + 64u);
        uint32_t proc_head  = nano_read_le32(mrec + 68u);
        uint32_t expose_head= nano_read_le32(mrec + 72u);
        uint32_t meta_head  = nano_read_le32(mrec + 76u);
        uint16_t stamp      = (uint16_t)(i + 1u);
        nano_pool_tmp *pl;
        uint32_t *word_to_hw = NULL;
        uint32_t total_hw = 0u;
        int wide_labels = 0, first_sweep = 1;
        size_t ro_bytes = 0u;
        uint32_t cur_id, idx;

        if (pidx >= pool_count || name_sz == 0u || name_off + name_sz > rxm8_len ||
            inst_off < 8u || inst_off + inst_bytes > rxq8_len || inst_words > UINT32_C(0x0FFFFFFF)) {
            nano_set_error(vm, "invalid RXM8 module record offsets");
            goto cleanup;
        }
        pl = &pools[pidx];
        m_strs.len = 0u; m_bins.len = 0u; m_flts.len = 0u;
        m_prcs.len = 0u; m_exps.len = 0u;
        m_provs.len = 0u; m_inits.len = 0u; m_lines.len = 0u;

        /* 1. Walk this module's proc_head chain */
        for (cur_id = proc_head; cur_id != RXBIN008_NONE && cur_id < pl->rec_count; ) {
            nano_raw_rec *rec = &pl->recs[cur_id];
            if (!rec->payload || rec->type != (uint32_t)PROC_CONST) break;
            if (rec->stamp != stamp) {
                rec->stamp = stamp;
                rec->compact_idx = m_prcs.len;
                if (!nano_vec_push(vm, &m_prcs, cur_id)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
            }
            rec->owned_stamp = stamp;
            cur_id = rec->chain_next;
        }

        /* 2. Walk this module's expose_head chain */
        for (cur_id = expose_head; cur_id != RXBIN008_NONE && cur_id < pl->rec_count; ) {
            nano_raw_rec *rec = &pl->recs[cur_id];
            if (!rec->payload) break;
            if (rec->type == (uint32_t)EXPOSE_REG_CONST) {
                if (rec->stamp != stamp) {
                    rec->stamp = stamp;
                    rec->compact_idx = m_exps.len;
                    if (!nano_vec_push(vm, &m_exps, cur_id)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
                }
            } else if (rec->type == (uint32_t)EXPOSE_PROC_CONST && rec->payload_len >= 8u) {
                uint32_t prid = nano_read_le32(rec->payload + 4u);
                if (prid < pl->rec_count && pl->recs[prid].payload &&
                    pl->recs[prid].type == (uint32_t)PROC_CONST) {
                    nano_raw_rec *pr = &pl->recs[prid];
                    if (pr->stamp != stamp) {
                        pr->stamp = stamp;
                        pr->compact_idx = m_prcs.len;
                        if (!nano_vec_push(vm, &m_prcs, prid)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
                    }
                    pr->owned_stamp = stamp;
                }
            } else break;
            cur_id = rec->chain_next;
        }

        /* 3. Walk this module's meta_head chain */
        for (cur_id = meta_head; cur_id != RXBIN008_NONE && cur_id < pl->rec_count; ) {
            nano_raw_rec *rec = &pl->recs[cur_id];
            if (rec->payload != NULL) break; /* must be an RXD8 metadata record */
            if (rec->type == (uint32_t)META_INITIALIZER && rec->payload_len == 24u) {
                uint32_t prid = rec->aux_u32;
                if (prid < pl->rec_count && pl->recs[prid].payload &&
                    pl->recs[prid].type == (uint32_t)PROC_CONST) {
                    nano_raw_rec *pr = &pl->recs[prid];
                    if (pr->stamp != stamp) {
                        pr->stamp = stamp;
                        pr->compact_idx = m_prcs.len;
                        if (!nano_vec_push(vm, &m_prcs, prid)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
                    }
                    pr->owned_stamp = stamp;
                    if (!nano_vec_push(vm, &m_inits, pr->compact_idx)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
                }
            } else if ((rec->type == (uint32_t)META_PROVIDER && rec->payload_len == 28u) ||
                       (rec->type == (uint32_t)META_AUTOLOAD && rec->payload_len == 24u)) {
                uint32_t sid = rec->aux_u32;
                if (sid < pl->rec_count && pl->recs[sid].payload &&
                    (pl->recs[sid].type == (uint32_t)STRING_CONST ||
                     pl->recs[sid].type == (uint32_t)DECIMAL_CONST)) {
                    nano_raw_rec *sr = &pl->recs[sid];
                    if (sr->stamp != stamp) {
                        sr->stamp = stamp;
                        sr->compact_idx = m_strs.len;
                        if (!nano_vec_push(vm, &m_strs, sid)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
                    }
                    if (!nano_vec_push(vm, &m_provs, sr->compact_idx)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
                }
            } else if (vm->keep_lines && rec->type == (uint32_t)META_SOURCE_STEP &&
                       rec->aux_u16 > 0u && rec->aux_u32 < inst_words && m_lines.len < 16384u) {
                if (!nano_vec_push(vm, &m_lines, cur_id)) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
            }
            cur_id = rec->chain_next;
        }

        if (inst_words > 0u) {
            word_to_hw = (uint32_t *)nano_alloc(vm, ((size_t)inst_words + 1u) * sizeof(uint32_t));
            if (!word_to_hw) { rc = RXNANO_ERR_NOMEM; goto cleanup; }
        }

        /* Pass 1: assign per-module literal indices on first sweep & measure packed halfwords */
        for (;;) {
            nano_var_cur vr;
            size_t wpos = 0u;
            uint32_t hw = 0u;
            nano_var_init(&vr, rxq8 + (size_t)inst_off, (size_t)inst_bytes);
            while (wpos < (size_t)inst_words) {
                uint64_t op_tok;
                const rxnano_op_desc *d;
                unsigned int k, need_esc = 0u;
                if (!nano_var_read(&vr, &op_tok) || op_tok >= RXNANO_MAX_OPCODES) {
                    nano_free(vm, word_to_hw);
                    nano_set_error(vm, "invalid opcode in RXQ8 stream");
                    goto cleanup;
                }
                d = &rxnano_op_table[op_tok];
                if (wpos + d->arity >= (size_t)inst_words) {
                    nano_free(vm, word_to_hw); goto cleanup;
                }
                word_to_hw[wpos] = hw;
                hw += 1u;

                for (k = 0u; k < d->arity; k++) {
                    uint64_t tok;
                    uint8_t okind = rxnano_desc_op_kind(d, k);
                    unsigned int wc = 0u;
                    if (!nano_var_read(&vr, &tok)) { nano_free(vm, word_to_hw); goto cleanup; }
                    if (okind == OPK_I) {
                        uint64_t mag = (tok >> 1u) ^ (UINT64_C(0) - (tok & 1u));
                        wc = nano_width_code_i64((int64_t)mag);
                    } else if (okind == OPK_L) {
                        wc = wide_labels ? 1u : 0u;
                    } else if (okind == OPK_S || okind == OPK_D || okind == OPK_B ||
                               okind == OPK_F || okind == OPK_P) {
                        nano_raw_rec *rec;
                        if (tok >= pl->rec_count || !pl->recs[(uint32_t)tok].payload) {
                            nano_free(vm, word_to_hw); goto cleanup;
                        }
                        rec = &pl->recs[(uint32_t)tok];
                        if (first_sweep && rec->stamp != stamp) {
                            rec->stamp = stamp;
                            if (rec->type == (uint32_t)STRING_CONST || rec->type == (uint32_t)DECIMAL_CONST) {
                                rec->compact_idx = m_strs.len;
                                if (!nano_vec_push(vm, &m_strs, (uint32_t)tok)) { nano_free(vm, word_to_hw); rc = RXNANO_ERR_NOMEM; goto cleanup; }
                            } else if (rec->type == (uint32_t)BINARY_CONST) {
                                rec->compact_idx = m_bins.len;
                                if (!nano_vec_push(vm, &m_bins, (uint32_t)tok)) { nano_free(vm, word_to_hw); rc = RXNANO_ERR_NOMEM; goto cleanup; }
                            } else if (rec->type == (uint32_t)FLOAT_CONST) {
                                rec->compact_idx = m_flts.len;
                                if (!nano_vec_push(vm, &m_flts, (uint32_t)tok)) { nano_free(vm, word_to_hw); rc = RXNANO_ERR_NOMEM; goto cleanup; }
                            } else if (rec->type == (uint32_t)PROC_CONST) {
                                rec->compact_idx = m_prcs.len;
                                if (!nano_vec_push(vm, &m_prcs, (uint32_t)tok)) { nano_free(vm, word_to_hw); rc = RXNANO_ERR_NOMEM; goto cleanup; }
                            } else {
                                nano_free(vm, word_to_hw); goto cleanup;
                            }
                        }
                        if (d->sem_op == SEM_JTABLE && okind == OPK_B) rec->jtab_stamp = stamp;
                        wc = nano_width_code_u32(rec->compact_idx);
                    } else {
                        wc = nano_width_code_u32((uint32_t)tok);
                    }
                    if (k >= 3u && wc != 0u) need_esc = 1u;
                    hw += (wc == 0u) ? 1u : ((wc == 1u) ? 2u : 4u);
                }
                if (need_esc) hw += 1u;
                wpos += (size_t)d->arity + 1u;
            }
            if (vr.cur != vr.end || vr.has_queued) { nano_free(vm, word_to_hw); goto cleanup; }
            if (inst_words > 0u) word_to_hw[inst_words] = hw;
            total_hw = hw;
            first_sweep = 0;
            if (!wide_labels && total_hw > 65535u) {
                wide_labels = 1;
                continue;
            }
            break;
        }

        /* Measure ro_blob bytes strictly for this module's referenced constants */
        ro_bytes = (size_t)name_sz;
        for (idx = 0u; idx < m_strs.len; idx++) {
            const nano_raw_rec *rec = &pl->recs[m_strs.items[idx]];
            uint64_t blen;
            if (rec->payload_len < 16u) { nano_free(vm, word_to_hw); goto cleanup; }
            blen = nano_read_le64(rec->payload);
            if (16u + blen != rec->payload_len) { nano_free(vm, word_to_hw); goto cleanup; }
            ro_bytes += (size_t)blen + 1u;
        }
        for (idx = 0u; idx < m_bins.len; idx++) {
            const nano_raw_rec *rec = &pl->recs[m_bins.items[idx]];
            uint64_t blen;
            if (rec->payload_len < 16u) { nano_free(vm, word_to_hw); goto cleanup; }
            blen = nano_read_le64(rec->payload);
            if (16u + blen != rec->payload_len) { nano_free(vm, word_to_hw); goto cleanup; }
            ro_bytes = nano_align8_sz(ro_bytes) + (size_t)blen + 1u;
        }
        for (idx = 0u; idx < m_prcs.len; idx++) {
            const nano_raw_rec *rec = &pl->recs[m_prcs.items[idx]];
            uint32_t exp_id, nlen;
            if (rec->payload_len < 24u) { nano_free(vm, word_to_hw); goto cleanup; }
            exp_id = nano_read_le32(rec->payload + 16u);
            nlen = nano_read_le32(rec->payload + 20u);
            ro_bytes += (size_t)nlen + 1u;
            if (exp_id != RXBIN008_NONE && exp_id < pl->rec_count &&
                pl->recs[exp_id].payload && pl->recs[exp_id].type == (uint32_t)EXPOSE_PROC_CONST) {
                if (pl->recs[exp_id].payload_len < 16u) { nano_free(vm, word_to_hw); goto cleanup; }
                ro_bytes += (size_t)nano_read_le32(pl->recs[exp_id].payload + 12u) + 1u;
            }
        }
        for (idx = 0u; idx < m_exps.len; idx++) {
            const nano_raw_rec *rec = &pl->recs[m_exps.items[idx]];
            if (rec->payload_len < 12u) { nano_free(vm, word_to_hw); goto cleanup; }
            ro_bytes += (size_t)nano_read_le32(rec->payload + 8u) + 1u;
        }

        /* Allocate one contiguous 8-byte-aligned block for all immutable module tables */
        {
            size_t off_floats   = 0u;
            size_t off_strs     = off_floats + nano_align8_sz((size_t)m_flts.len * sizeof(double));
            size_t off_bins     = off_strs   + nano_align8_sz((size_t)m_strs.len * sizeof(rxnano_str_desc));
            size_t off_procs    = off_bins   + nano_align8_sz((size_t)m_bins.len * sizeof(rxnano_str_desc));
            size_t off_expregs  = off_procs  + nano_align8_sz((size_t)m_prcs.len * sizeof(rxnano_proc_desc));
            size_t off_provs    = off_expregs+ nano_align8_sz((size_t)m_exps.len * sizeof(rxnano_expose_reg_desc));
            size_t off_inits    = off_provs  + nano_align8_sz((size_t)m_provs.len * sizeof(uint32_t));
            size_t off_lines    = off_inits  + nano_align8_sz((size_t)(m_inits.len > 1u ? m_inits.len : 0u) * sizeof(uint16_t));
            size_t off_code     = off_lines  + nano_align8_sz((size_t)m_lines.len * sizeof(rxnano_line_desc));
            size_t off_ro       = off_code   + nano_align8_sz((size_t)total_hw * sizeof(uint16_t));
            size_t block_total  = off_ro     + nano_align8_sz(ro_bytes);
            unsigned char *blk  = (unsigned char *)nano_zalloc(vm, block_total ? block_total : 8u);
            double *flts;
            rxnano_str_desc *strs, *bins;
            rxnano_proc_desc *procs;
            rxnano_expose_reg_desc *expregs;
            uint32_t *provs;
            uint16_t *inits;
            rxnano_line_desc *lines;
            uint16_t *code;
            unsigned char *ro;
            size_t ro_cur = 0u;
            rxnano_module *mod;

            if (!blk) { nano_free(vm, word_to_hw); rc = RXNANO_ERR_NOMEM; goto cleanup; }
            flts    = (double *)(blk + off_floats);
            strs    = (rxnano_str_desc *)(blk + off_strs);
            bins    = (rxnano_str_desc *)(blk + off_bins);
            procs   = (rxnano_proc_desc *)(blk + off_procs);
            expregs = (rxnano_expose_reg_desc *)(blk + off_expregs);
            provs   = (uint32_t *)(blk + off_provs);
            inits   = (uint16_t *)(blk + off_inits);
            lines   = (rxnano_line_desc *)(blk + off_lines);
            code    = (uint16_t *)(blk + off_code);
            ro      = blk + off_ro;

            memcpy(ro + ro_cur, rxm8 + (size_t)name_off, (size_t)name_sz);
            ro_cur += (size_t)name_sz;

            for (idx = 0u; idx < m_strs.len; idx++) {
                const nano_raw_rec *rec = &pl->recs[m_strs.items[idx]];
                uint32_t blen = (uint32_t)nano_read_le64(rec->payload);
                uint32_t clen = (uint32_t)nano_read_le64(rec->payload + 8u);
                uint32_t af = (blen == clen) ? NANO_STR_ASCII_FLAG : 0u;
                strs[idx].byte_off = (uint32_t)ro_cur;
                strs[idx].len_and_flags = (blen & NANO_STR_LEN_MASK) | af;
                if (blen) memcpy(ro + ro_cur, rec->payload + 16u, blen);
                ro[ro_cur + blen] = 0u;
                ro_cur += (size_t)blen + 1u;
            }
            for (idx = 0u; idx < m_bins.len; idx++) {
                const nano_raw_rec *rec = &pl->recs[m_bins.items[idx]];
                uint32_t blen = (uint32_t)nano_read_le64(rec->payload);
                ro_cur = nano_align8_sz(ro_cur);
                bins[idx].byte_off = (uint32_t)ro_cur;
                bins[idx].len_and_flags = blen & NANO_STR_LEN_MASK;
                if (blen) memcpy(ro + ro_cur, rec->payload + 16u, blen);
                ro[ro_cur + blen] = 0u;
                if (rec->jtab_stamp == stamp) {
                    if (!nano_patch_jtable_blob(ro + ro_cur, blen, word_to_hw, (size_t)inst_words)) {
                        nano_free(vm, blk); nano_free(vm, word_to_hw);
                        nano_set_error(vm, "invalid .jtable target in RXBIN 008");
                        goto cleanup;
                    }
                }
                ro_cur += (size_t)blen + 1u;
            }
            for (idx = 0u; idx < m_flts.len; idx++) {
                const nano_raw_rec *rec = &pl->recs[m_flts.items[idx]];
                uint64_t bits = nano_read_le64(rec->payload);
                double d;
                memcpy(&d, &bits, sizeof(d));
                flts[idx] = d;
            }
            for (idx = 0u; idx < m_prcs.len; idx++) {
                const nano_raw_rec *rec = &pl->recs[m_prcs.items[idx]];
                int is_owned = (rec->owned_stamp == stamp);
                int32_t loc = (int32_t)nano_read_le32(rec->payload + 4u);
                uint64_t start_w = nano_read_le64(rec->payload + 8u);
                uint32_t exp_id = nano_read_le32(rec->payload + 16u);
                uint32_t nlen = nano_read_le32(rec->payload + 20u);
                rxnano_proc_desc *pd = &procs[idx];
                pd->flags = 0u;
                if (!is_owned || start_w == UINT64_MAX || (loc == -1 && start_w == UINT32_MAX)) {
                    pd->code_hw_off = UINT32_MAX;
                    pd->num_locals = -1;
                    pd->flags |= NANO_PROC_FLG_IMPORTED;
                } else {
                    if (start_w >= inst_words) {
                        nano_free(vm, blk); nano_free(vm, word_to_hw); goto cleanup;
                    }
                    pd->code_hw_off = word_to_hw[(size_t)start_w];
                    pd->num_locals = loc;
                }
                pd->name_off = (uint32_t)ro_cur;
                if (nlen) memcpy(ro + ro_cur, rec->payload + 24u, nlen);
                ro[ro_cur + nlen] = 0u;
                ro_cur += (size_t)nlen + 1u;
                pd->expose_off = UINT32_MAX;
                if (exp_id != RXBIN008_NONE && exp_id < pl->rec_count &&
                    pl->recs[exp_id].payload && pl->recs[exp_id].type == (uint32_t)EXPOSE_PROC_CONST) {
                    const nano_raw_rec *er = &pl->recs[exp_id];
                    uint32_t imp = nano_read_le32(er->payload + 8u);
                    uint32_t enlen = nano_read_le32(er->payload + 12u);
                    pd->expose_off = (uint32_t)ro_cur;
                    if (enlen) memcpy(ro + ro_cur, er->payload + 16u, enlen);
                    ro[ro_cur + enlen] = 0u;
                    ro_cur += (size_t)enlen + 1u;
                    if (!is_owned || imp) pd->flags |= NANO_PROC_FLG_IMPORTED;
                    else pd->flags |= NANO_PROC_FLG_EXPOSED;
                }
            }
            for (idx = 0u; idx < m_exps.len; idx++) {
                const nano_raw_rec *rec = &pl->recs[m_exps.items[idx]];
                uint32_t greg = nano_read_le32(rec->payload + 4u);
                uint32_t nlen = nano_read_le32(rec->payload + 8u);
                expregs[idx].global_reg = greg;
                expregs[idx].index_off = (uint32_t)ro_cur;
                if (nlen) memcpy(ro + ro_cur, rec->payload + 12u, nlen);
                ro[ro_cur + nlen] = 0u;
                ro_cur += (size_t)nlen + 1u;
            }
            for (idx = 0u; idx < m_provs.len; idx++) {
                provs[idx] = strs[m_provs.items[idx]].byte_off;
            }
            for (idx = 0u; idx < m_lines.len; idx++) {
                const nano_raw_rec *lr = &pl->recs[m_lines.items[idx]];
                lines[idx].hw_pc = (uint16_t)word_to_hw[lr->aux_u32];
                lines[idx].line = lr->aux_u16;
            }

            /* Pass 2: Emit packed uint16_t width-flagged bytecode & backpatched L targets */
            {
                nano_var_cur vr;
                size_t wpos = 0u;
                uint16_t *emit = code;
                nano_var_init(&vr, rxq8 + (size_t)inst_off, (size_t)inst_bytes);
                while (wpos < (size_t)inst_words) {
                    uint64_t op_tok;
                    const rxnano_op_desc *d;
                    uint64_t raw_toks[6];
                    int64_t  svals[6];
                    uint32_t uvals[6];
                    int      is_sgn[6];
                    unsigned int wcodes[6];
                    unsigned int k, need_esc = 0u;
                    uint16_t hdr_w;

                    (void)nano_var_read(&vr, &op_tok);
                    d = &rxnano_op_table[op_tok];
                    for (k = 0u; k < d->arity; k++) {
                        uint8_t okind = rxnano_desc_op_kind(d, k);
                        (void)nano_var_read(&vr, &raw_toks[k]);
                        svals[k] = 0; uvals[k] = 0u; is_sgn[k] = 0;
                        if (okind == OPK_I) {
                            uint64_t mag = (raw_toks[k] >> 1u) ^ (UINT64_C(0) - (raw_toks[k] & 1u));
                            svals[k] = (int64_t)mag;
                            is_sgn[k] = 1;
                            wcodes[k] = nano_width_code_i64(svals[k]);
                        } else if (okind == OPK_L) {
                            if (raw_toks[k] > inst_words) {
                                nano_free(vm, blk); nano_free(vm, word_to_hw); goto cleanup;
                            }
                            uvals[k] = word_to_hw[(size_t)raw_toks[k]];
                            wcodes[k] = wide_labels ? 1u : 0u;
                        } else if (okind == OPK_S || okind == OPK_D || okind == OPK_B ||
                                   okind == OPK_F || okind == OPK_P) {
                            uvals[k] = pl->recs[(uint32_t)raw_toks[k]].compact_idx;
                            wcodes[k] = nano_width_code_u32(uvals[k]);
                        } else {
                            uvals[k] = (uint32_t)raw_toks[k];
                            wcodes[k] = nano_width_code_u32(uvals[k]);
                        }
                        if (k >= 3u && wcodes[k] != 0u) need_esc = 1u;
                    }

                    if (need_esc) {
                        uint16_t esc = 0u;
                        for (k = 0u; k < d->arity; k++) esc |= (uint16_t)((wcodes[k] & 3u) << (k * 2u));
                        hdr_w = (uint16_t)((op_tok & 0x03FFu) | (3u << 10u));
                        *emit++ = hdr_w;
                        *emit++ = esc;
                    } else {
                        unsigned int w1 = d->arity > 0u ? wcodes[0] : 0u;
                        unsigned int w2 = d->arity > 1u ? wcodes[1] : 0u;
                        unsigned int w3 = d->arity > 2u ? wcodes[2] : 0u;
                        hdr_w = (uint16_t)((op_tok & 0x03FFu) | (w1 << 10u) | (w2 << 12u) | (w3 << 14u));
                        *emit++ = hdr_w;
                    }

                    for (k = 0u; k < d->arity; k++) {
                        nano_emit_val(&emit, wcodes[k], svals[k], uvals[k], is_sgn[k]);
                    }
                    wpos += (size_t)d->arity + 1u;
                }
            }

            if (pc_cb) {
                pc_cb(pc_ud, vm->num_modules, word_to_hw, (size_t)inst_words);
            }
            nano_free(vm, word_to_hw);
            word_to_hw = NULL;

            mod = (rxnano_module *)nano_zalloc(vm, sizeof(rxnano_module));
            if (!mod) { nano_free(vm, blk); rc = RXNANO_ERR_NOMEM; goto cleanup; }
            mod->owned_block  = (void *)blk;
            mod->ro_blob      = ro;
            mod->ro_blob_len  = (uint32_t)ro_cur;
            mod->name         = (const char *)ro;
            mod->code         = code;
            mod->code_hw_len  = total_hw;
            mod->strs         = strs;
            mod->num_strs     = m_strs.len;
            mod->bins         = bins;
            mod->num_bins     = m_bins.len;
            mod->floats       = flts;
            mod->num_floats   = m_flts.len;
            mod->procs        = procs;
            mod->num_procs    = m_prcs.len;
            mod->exp_regs     = expregs;
            mod->num_exp_regs = m_exps.len;
            mod->lines        = m_lines.len ? lines : NULL;
            mod->num_lines    = (uint16_t)m_lines.len;
            mod->provider_name_offs = m_provs.len ? provs : NULL;
            mod->num_providers = (uint16_t)m_provs.len;
            mod->num_globals  = (uint16_t)globals;
            if (m_inits.len == 0u) {
                mod->init_proc_idx = UINT16_MAX;
            } else if (m_inits.len == 1u) {
                mod->init_proc_idx = (uint16_t)m_inits.items[0];
            } else {
                for (idx = 0u; idx < m_inits.len; idx++) inits[idx] = (uint16_t)m_inits.items[idx];
                mod->init_proc_idx = 0xFFFEu;
                mod->extra_init_procs = inits;
                mod->num_extra_inits = (uint16_t)m_inits.len;
            }
            mod->rxg8         = shared_rxg8_copy;
            mod->rxg8_len     = (uint32_t)rxg8_len;
            mod->is_xip       = 0u;

            if (nano_alloc_mod_sram(vm, mod) != RXNANO_OK ||
                nano_append_module(vm, mod) != RXNANO_OK) {
                rc = RXNANO_ERR_NOMEM;
                goto cleanup;
            }
        }
    }

    shared_rxg8_copy = NULL; /* Owned via loaded modules */
    rc = RXNANO_OK;

cleanup:
    if (m_strs.items) nano_free(vm, m_strs.items);
    if (m_bins.items) nano_free(vm, m_bins.items);
    if (m_flts.items) nano_free(vm, m_flts.items);
    if (m_prcs.items) nano_free(vm, m_prcs.items);
    if (m_exps.items) nano_free(vm, m_exps.items);
    if (m_provs.items) nano_free(vm, m_provs.items);
    if (m_inits.items) nano_free(vm, m_inits.items);
    if (m_lines.items) nano_free(vm, m_lines.items);
    if (shared_rxg8_copy) nano_free(vm, shared_rxg8_copy);
    if (pools) {
        for (i = 0u; i < pool_count; i++) {
            if (pools[i].recs) nano_free(vm, pools[i].recs);
        }
        nano_free(vm, pools);
    }
    if (own_rxm8) nano_free(vm, own_rxm8);
    if (own_rxq8) nano_free(vm, own_rxq8);
    if (own_rxc8) nano_free(vm, own_rxc8);
    if (own_rxd8) nano_free(vm, own_rxd8);
    if (own_rxg8) nano_free(vm, own_rxg8);
    return rc;
}

int rxnano_load_rxbin(rxnano_vm *vm, const unsigned char *data, size_t size) {
    return rxnano_load_rxbin_ex(vm, data, size, NULL, NULL);
}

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

static void nano_wr16_end(unsigned char *p, uint16_t v, int be) {
    if (be) {
        p[0] = (unsigned char)((v >> 8u) & 0xffu);
        p[1] = (unsigned char)(v & 0xffu);
    } else {
        nano_write_le16(p, v);
    }
}

int rxnano_serialize_xip(rxnano_vm *vm, int big_endian,
                         unsigned char **out_buf, size_t *out_len) {
    int host_be = RXNANO_BIG_ENDIAN ? 1 : 0;
    int img_be = big_endian ? 1 : 0;
    uint32_t mod_count;
    const unsigned char *rxg8_ptr = NULL;
    uint32_t rxg8_len = 0u, rxg8_off = 0u;
    size_t cur = 32u;
    unsigned char *buf;
    uint32_t m;

    if (out_buf) *out_buf = NULL;
    if (out_len) *out_len = 0u;
    if (!vm || vm->num_modules == 0u || !out_buf || !out_len) return RXNANO_ERR_ARGS;

    mod_count = vm->num_modules;
    cur += (size_t)mod_count * 80u;
    for (m = 0u; m < mod_count; m++) {
        if (vm->modules[m]->rxg8 && vm->modules[m]->rxg8_len > 0u) {
            rxg8_ptr = vm->modules[m]->rxg8;
            rxg8_len = vm->modules[m]->rxg8_len;
            break;
        }
    }
    if (rxg8_len > 0u) {
        cur = nano_align8_sz(cur);
        rxg8_off = (uint32_t)cur;
        cur += rxg8_len;
    }
    for (m = 0u; m < mod_count; m++) {
        const rxnano_module *mod = vm->modules[m];
        cur = nano_align8_sz(cur) + mod->ro_blob_len;
        cur = nano_align8_sz(cur) + (size_t)mod->code_hw_len * 2u;
        cur = nano_align8_sz(cur) + (size_t)mod->num_strs * sizeof(rxnano_str_desc);
        cur = nano_align8_sz(cur) + (size_t)mod->num_bins * sizeof(rxnano_str_desc);
        cur = nano_align8_sz(cur) + (size_t)mod->num_floats * sizeof(double);
        cur = nano_align8_sz(cur) + (size_t)mod->num_procs * sizeof(rxnano_proc_desc);
        cur = nano_align8_sz(cur) + (size_t)mod->num_exp_regs * sizeof(rxnano_expose_reg_desc);
        cur = nano_align8_sz(cur) + (size_t)mod->num_lines * sizeof(rxnano_line_desc);
        cur = nano_align8_sz(cur) + (size_t)mod->num_providers * 4u + (size_t)mod->num_extra_inits * 2u;
    }
    cur = nano_align8_sz(cur);
    if (cur > UINT32_C(0x3FFFFFF0)) return RXNANO_ERR_NOMEM;

    buf = (unsigned char *)nano_zalloc(vm, cur);
    if (!buf) return RXNANO_ERR_NOMEM;

    memcpy(buf, img_be ? RXNANO_RXNBIN_MAGIC_BE : RXNANO_RXNBIN_MAGIC_LE, 4u);
    nano_wr32_end(buf + 4u, RXNANO_RXNBIN_VERSION, img_be);
    nano_wr32_end(buf + 8u, (uint32_t)cur, img_be);
    nano_wr32_end(buf + 12u, mod_count, img_be);
    nano_wr32_end(buf + 16u, rxg8_off, img_be);
    nano_wr32_end(buf + 20u, rxg8_len, img_be);
    nano_wr32_end(buf + 24u, 32u, img_be);
    nano_wr32_end(buf + 28u, 0u, img_be);

    if (rxg8_len > 0u && rxg8_ptr) {
        memcpy(buf + rxg8_off, rxg8_ptr, rxg8_len);
    }

    cur = 32u + (size_t)mod_count * 80u;
    if (rxg8_len > 0u) cur = nano_align8_sz(cur) + rxg8_len;

    for (m = 0u; m < mod_count; m++) {
        const rxnano_module *mod = vm->modules[m];
        size_t db = 32u + (size_t)m * 80u;
        uint32_t name_off = (mod->name && mod->ro_blob &&
                             (const unsigned char *)mod->name >= mod->ro_blob &&
                             (const unsigned char *)mod->name < mod->ro_blob + mod->ro_blob_len)
                            ? (uint32_t)((const unsigned char *)mod->name - mod->ro_blob) : 0u;
        uint32_t ro_off, code_off, strs_off, bins_off, flts_off, procs_off, exps_off, lns_off, prov_off;
        uint32_t k;

        cur = nano_align8_sz(cur); ro_off = (uint32_t)cur;
        if (mod->ro_blob_len) memcpy(buf + ro_off, mod->ro_blob, mod->ro_blob_len);
        cur += mod->ro_blob_len;

        cur = nano_align8_sz(cur); code_off = (uint32_t)cur;
        if (mod->code_hw_len) {
            memcpy(buf + code_off, mod->code, (size_t)mod->code_hw_len * 2u);
            if (img_be != host_be) {
                uint16_t *cp = (uint16_t *)(buf + code_off);
                uint32_t pos = 0u;
                while (pos < mod->code_hw_len) {
                    uint16_t hdr = mod->code[pos++];
                    uint16_t op = (uint16_t)(hdr & 0x03FFu);
                    const rxnano_op_desc *d;
                    unsigned int wcs[6], a;
                    if (op >= RXNANO_MAX_OPCODES) break;
                    d = &rxnano_op_table[op];
                    if (((hdr >> 10u) & 3u) == 3u) {
                        uint16_t esc = mod->code[pos++];
                        for (a = 0u; a < 6u; a++) wcs[a] = (esc >> (a * 2u)) & 3u;
                    } else {
                        wcs[0] = (hdr >> 10u) & 3u;
                        wcs[1] = (hdr >> 12u) & 3u;
                        wcs[2] = (hdr >> 14u) & 3u;
                        wcs[3] = 0u; wcs[4] = 0u; wcs[5] = 0u;
                    }
                    for (a = 0u; a < d->arity && pos <= mod->code_hw_len; a++) {
                        if (wcs[a] == 0u) {
                            pos += 1u;
                        } else if (wcs[a] == 1u && pos + 2u <= mod->code_hw_len) {
                            uint16_t t = cp[pos]; cp[pos] = cp[pos + 1u]; cp[pos + 1u] = t;
                            pos += 2u;
                        } else if (pos + 4u <= mod->code_hw_len) {
                            uint16_t t0 = cp[pos], t1 = cp[pos + 1u];
                            cp[pos] = cp[pos + 3u]; cp[pos + 1u] = cp[pos + 2u];
                            cp[pos + 2u] = t1;      cp[pos + 3u] = t0;
                            pos += 4u;
                        } else break;
                    }
                }
                for (k = 0u; k < mod->code_hw_len; k++) cp[k] = nano_bswap16(cp[k]);
            }
        }
        cur += (size_t)mod->code_hw_len * 2u;

        cur = nano_align8_sz(cur); strs_off = (uint32_t)cur;
        for (k = 0u; k < mod->num_strs; k++) {
            nano_wr32_end(buf + strs_off + k * 8u, mod->strs[k].byte_off, img_be);
            nano_wr32_end(buf + strs_off + k * 8u + 4u, mod->strs[k].len_and_flags, img_be);
        }
        cur += (size_t)mod->num_strs * 8u;

        cur = nano_align8_sz(cur); bins_off = (uint32_t)cur;
        for (k = 0u; k < mod->num_bins; k++) {
            nano_wr32_end(buf + bins_off + k * 8u, mod->bins[k].byte_off, img_be);
            nano_wr32_end(buf + bins_off + k * 8u + 4u, mod->bins[k].len_and_flags, img_be);
        }
        cur += (size_t)mod->num_bins * 8u;

        cur = nano_align8_sz(cur); flts_off = (uint32_t)cur;
        for (k = 0u; k < mod->num_floats; k++) {
            unsigned char fb[8];
            memcpy(fb, &mod->floats[k], 8u);
            if (img_be != host_be) {
                int b;
                for (b = 0; b < 4; b++) { unsigned char t = fb[b]; fb[b] = fb[7 - b]; fb[7 - b] = t; }
            }
            memcpy(buf + flts_off + k * 8u, fb, 8u);
        }
        cur += (size_t)mod->num_floats * 8u;

        cur = nano_align8_sz(cur); procs_off = (uint32_t)cur;
        for (k = 0u; k < mod->num_procs; k++) {
            unsigned char *pp = buf + procs_off + k * 20u;
            nano_wr32_end(pp + 0u, mod->procs[k].code_hw_off, img_be);
            nano_wr32_end(pp + 4u, mod->procs[k].name_off, img_be);
            nano_wr32_end(pp + 8u, mod->procs[k].expose_off, img_be);
            nano_wr32_end(pp + 12u, (uint32_t)mod->procs[k].num_locals, img_be);
            nano_wr16_end(pp + 16u, mod->procs[k].flags, img_be);
            nano_wr16_end(pp + 18u, mod->procs[k].pad, img_be);
        }
        cur += (size_t)mod->num_procs * 20u;

        cur = nano_align8_sz(cur); exps_off = (uint32_t)cur;
        for (k = 0u; k < mod->num_exp_regs; k++) {
            nano_wr32_end(buf + exps_off + k * 8u, mod->exp_regs[k].index_off, img_be);
            nano_wr32_end(buf + exps_off + k * 8u + 4u, mod->exp_regs[k].global_reg, img_be);
        }
        cur += (size_t)mod->num_exp_regs * 8u;

        cur = nano_align8_sz(cur); lns_off = (uint32_t)cur;
        for (k = 0u; k < mod->num_lines; k++) {
            nano_wr16_end(buf + lns_off + k * 4u, mod->lines[k].hw_pc, img_be);
            nano_wr16_end(buf + lns_off + k * 4u + 2u, mod->lines[k].line, img_be);
        }
        cur += (size_t)mod->num_lines * 4u;

        cur = nano_align8_sz(cur); prov_off = (uint32_t)cur;
        for (k = 0u; k < mod->num_providers; k++) {
            nano_wr32_end(buf + prov_off + k * 4u, mod->provider_name_offs[k], img_be);
        }
        for (k = 0u; k < mod->num_extra_inits; k++) {
            nano_wr16_end(buf + prov_off + (size_t)mod->num_providers * 4u + k * 2u,
                          mod->extra_init_procs[k], img_be);
        }
        cur += (size_t)mod->num_providers * 4u + (size_t)mod->num_extra_inits * 2u;

        nano_wr32_end(buf + db + 0u,  name_off, img_be);
        nano_wr32_end(buf + db + 4u,  ro_off, img_be);
        nano_wr32_end(buf + db + 8u,  mod->ro_blob_len, img_be);
        nano_wr32_end(buf + db + 12u, code_off, img_be);
        nano_wr32_end(buf + db + 16u, mod->code_hw_len, img_be);
        nano_wr32_end(buf + db + 20u, strs_off, img_be);
        nano_wr32_end(buf + db + 24u, mod->num_strs, img_be);
        nano_wr32_end(buf + db + 28u, bins_off, img_be);
        nano_wr32_end(buf + db + 32u, mod->num_bins, img_be);
        nano_wr32_end(buf + db + 36u, flts_off, img_be);
        nano_wr32_end(buf + db + 40u, mod->num_floats, img_be);
        nano_wr32_end(buf + db + 44u, procs_off, img_be);
        nano_wr32_end(buf + db + 48u, mod->num_procs, img_be);
        nano_wr32_end(buf + db + 52u, exps_off, img_be);
        nano_wr32_end(buf + db + 56u, mod->num_exp_regs, img_be);
        nano_wr32_end(buf + db + 60u, lns_off, img_be);
        nano_wr32_end(buf + db + 64u, mod->num_lines, img_be);
        nano_wr32_end(buf + db + 68u, prov_off, img_be);
        nano_wr32_end(buf + db + 72u,
                      (uint32_t)mod->num_providers | ((uint32_t)mod->num_extra_inits << 16u), img_be);
        nano_wr32_end(buf + db + 76u,
                      (uint32_t)mod->num_globals | ((uint32_t)mod->init_proc_idx << 16u), img_be);
    }

    *out_buf = buf;
    *out_len = nano_align8_sz(cur);
    return RXNANO_OK;
}
#endif /* !RXNANO_XIP_ONLY */

/* =========================================================================
 * Cross-Module Linker & Direct RXG8 In-Place Graph Queries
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

int rxnano_link(rxnano_vm *vm) {
    uint16_t m;
    uint32_t p, e;

    if (!vm) return RXNANO_ERR_ARGS;
    vm->num_exp_procs = 0u;
    vm->num_exp_globals = 0u;

    /* Step 1: Trigger optional provider resolution for META_PROVIDER entries */
    if (vm->host.resolve_provider) {
        for (m = 0u; m < vm->num_modules; m++) {
            rxnano_module *mod = vm->modules[m];
            uint16_t k;
            for (k = 0u; k < mod->num_providers; k++) {
                const char *prov = (const char *)(mod->ro_blob + mod->provider_name_offs[k]);
                if (prov[0] && strcmp(prov, "rxroots") != 0 && strcmp(prov, "rxcheckpoint") != 0) {
                    (void)vm->host.resolve_provider(vm->host.user_data, vm, prov);
                }
            }
        }
    }

    /* Step 2: Register all exported bytecode procedures and exposed global registers */
    for (m = 0u; m < vm->num_modules; m++) {
        rxnano_module *mod = vm->modules[m];
        for (p = 0u; p < mod->num_procs; p++) {
            const rxnano_proc_desc *pd = &mod->procs[p];
            if (!(pd->flags & NANO_PROC_FLG_IMPORTED)) {
                mod->resolved_procs[p] = NANO_MAKE_BC_HANDLE(m, p);
                if ((pd->flags & NANO_PROC_FLG_EXPOSED) && pd->expose_off != UINT32_MAX) {
                    const char *sym = (const char *)(mod->ro_blob + pd->expose_off);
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

        for (e = 0u; e < mod->num_exp_regs; e++) {
            const char *gsym = (const char *)(mod->ro_blob + mod->exp_regs[e].index_off);
            uint32_t greg = mod->exp_regs[e].global_reg;
            uint32_t gx;
            int found = 0;
            if (greg >= mod->num_globals) continue;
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

    /* Step 3: Bind imported procedures against native RXPA table first, then exported bytecode procs */
    for (m = 0u; m < vm->num_modules; m++) {
        rxnano_module *mod = vm->modules[m];
        for (p = 0u; p < mod->num_procs; p++) {
            const rxnano_proc_desc *pd = &mod->procs[p];
            if (pd->flags & NANO_PROC_FLG_IMPORTED) {
                const char *sym = (pd->expose_off != UINT32_MAX)
                                  ? (const char *)(mod->ro_blob + pd->expose_off)
                                  : (const char *)(mod->ro_blob + pd->name_off);
                uint32_t nidx = 0u;
                if (nano_find_native_idx(vm, sym, &nidx)) {
                    mod->resolved_procs[p] = NANO_PROC_NATIVE_BIT | nidx;
                } else {
                    uint32_t ex;
                    mod->resolved_procs[p] = 0u;
                    for (ex = 0u; ex < vm->num_exp_procs; ex++) {
                        if (strcmp(vm->exp_procs[ex].sym, sym) == 0) {
                            mod->resolved_procs[p] = vm->exp_procs[ex].proc_handle;
                            break;
                        }
                    }
                    /* Lazy fallback: try prefix before '.' as dynamic provider name */
                    if (mod->resolved_procs[p] == 0u && vm->host.resolve_provider) {
                        const char *dot = strchr(sym, '.');
                        if (dot && (size_t)(dot - sym) < 47u) {
                            char pbuf[48];
                            size_t pl = (size_t)(dot - sym);
                            memcpy(pbuf, sym, pl);
                            pbuf[pl] = '\0';
                            if (vm->host.resolve_provider(vm->host.user_data, vm, pbuf) == RXNANO_OK &&
                                nano_find_native_idx(vm, sym, &nidx)) {
                                mod->resolved_procs[p] = NANO_PROC_NATIVE_BIT | nidx;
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
