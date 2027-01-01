/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Nano-Forge Compilation Driver (NFG-AC-03 / NFG-AC-04 / NFG-AC-05):
 *   - Builds target-neutral rxnano_forge_unit IR via rxvm_jit_auto_build_nano_ir()
 *   - When !deopt_free, transcodes embedded .rxbin bytecode into an 8-byte-aligned
 *     endian-matched .rxnbin XIP image and builds compact sorted (mod_idx, word_pc -> hw_pc)
 *     deopt continuation maps
 *   - Dispatches to ISO C90, Direct LLVM (rxvm_jit_orc), or Direct-to-VM/370-CMS-MODULE.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rxvm_forge_nano_c90.h"
#include "../rxnano/rxnano_internal.h"

typedef struct nano_xip_build_ctx {
    uint32_t **mod_w2h;
    uint32_t  *mod_wlen;
    uint32_t   mod_cap;
    int        oom;
} nano_xip_build_ctx;

static void *scratch_ext_alloc(void *ud, size_t bytes) {
    (void)ud;
    return malloc(bytes);
}

static void scratch_ext_free(void *ud, void *ptr, size_t bytes) {
    (void)ud;
    (void)bytes;
    free(ptr);
}

static void capture_word_to_hw_cb(void *ud, uint16_t mod_idx,
                                  const uint32_t *word_to_hw, size_t inst_words) {
    nano_xip_build_ctx *c = (nano_xip_build_ctx *)ud;
    uint32_t *copy;
    if (!c || c->oom) return;
    if ((uint32_t)mod_idx >= c->mod_cap) {
        uint32_t ncap = c->mod_cap ? c->mod_cap * 2u : 8u;
        uint32_t **nw;
        uint32_t *nl;
        while (ncap <= (uint32_t)mod_idx) ncap *= 2u;
        nw = (uint32_t **)realloc(c->mod_w2h, (size_t)ncap * sizeof(*nw));
        nl = (uint32_t *)realloc(c->mod_wlen, (size_t)ncap * sizeof(*nl));
        if (!nw || !nl) {
            if (nw) c->mod_w2h = nw;
            if (nl) c->mod_wlen = nl;
            c->oom = 1;
            return;
        }
        memset(nw + c->mod_cap, 0, (size_t)(ncap - c->mod_cap) * sizeof(*nw));
        memset(nl + c->mod_cap, 0, (size_t)(ncap - c->mod_cap) * sizeof(*nl));
        c->mod_w2h = nw;
        c->mod_wlen = nl;
        c->mod_cap = ncap;
    }
    copy = (uint32_t *)malloc(((size_t)inst_words + 1u) * sizeof(uint32_t));
    if (!copy) {
        c->oom = 1;
        return;
    }
    memcpy(copy, word_to_hw, (inst_words + 1u) * sizeof(uint32_t));
    free(c->mod_w2h[mod_idx]);
    c->mod_w2h[mod_idx] = copy;
    c->mod_wlen[mod_idx] = (uint32_t)inst_words;
}

static int cmp_pc_map(const void *lhs, const void *rhs) {
    const rxnano_forge_pc_map *a = (const rxnano_forge_pc_map *)lhs;
    const rxnano_forge_pc_map *b = (const rxnano_forge_pc_map *)rhs;
    if (a->mod_idx != b->mod_idx) return (a->mod_idx < b->mod_idx) ? -1 : 1;
    if (a->word_pc != b->word_pc) return (a->word_pc < b->word_pc) ? -1 : 1;
    return 0;
}

static int push_pc_map(rxnano_forge_pc_map **arr, uint32_t *cnt, uint32_t *cap,
                       const nano_xip_build_ctx *xc, uint16_t mod_idx, uint32_t word_pc) {
    uint32_t hw = 0u;
    if (mod_idx >= xc->mod_cap || !xc->mod_w2h[mod_idx]) return 1;
    if (word_pc <= xc->mod_wlen[mod_idx]) hw = xc->mod_w2h[mod_idx][word_pc];
    else return 1;
    if (*cnt == *cap) {
        uint32_t ncap = *cap ? (*cap * 2u) : 64u;
        rxnano_forge_pc_map *na = (rxnano_forge_pc_map *)realloc(*arr, (size_t)ncap * sizeof(*na));
        if (!na) return 0;
        *arr = na;
        *cap = ncap;
    }
    (*arr)[*cnt].mod_idx = mod_idx;
    (*arr)[*cnt].pad     = 0u;
    (*arr)[*cnt].word_pc = word_pc;
    (*arr)[*cnt].hw_pc   = hw;
    (*cnt)++;
    return 1;
}

int rxvm_jit_auto_nano_compile_unit(struct rxvm_context *ctx,
                                    const rxvm_auto_vm_hooks *hooks,
                                    size_t compile_mod_begin,
                                    size_t compile_mod_end,
                                    rxnano_forge_backend_kind backend,
                                    uint32_t llvm_target_kind,
                                    const unsigned char *rxbin_data,
                                    size_t rxbin_size,
                                    const char *package_symbol,
                                    const char *sym_prefix,
                                    const char *output_path,
                                    int opt_level,
                                    int emit_main_entry,
                                    int strip_mode,
                                    int has_static_rxpa,
                                    int cms_vrec_framing) {
    rxvm_auto_vm_hooks zero_hooks;
    rxnano_forge_unit unit;
    rxnano_forge_ir_arena *ir_arena = NULL;
    rxnano_vm *scratch_vm = NULL;
    unsigned char *scratch_buf = NULL;
    unsigned char *xip_copy = NULL;
    rxnano_forge_pc_map *pc_maps = NULL;
    uint32_t pc_map_cnt = 0u, pc_map_cap = 0u;
    nano_xip_build_ctx xctx;
    int ok = 0;

    if (!ctx || !output_path || !*output_path) return 2;
    if (backend == RXNANO_FORGE_BACKEND_LLVM) {
        if (!rxvm_jit_auto_backend_available()) {
            const char *detail = rxvm_jit_auto_backend_load_error();
            fprintf(stderr, "ERROR: rxforge --runtime=rxnano LLVM target requires rxvm_jit_orc%s%s\n",
                    (detail && *detail) ? ": " : "", (detail && *detail) ? detail : "");
            return 2;
        }
        if (llvm_target_kind == RXVM_FORGE_TARGET_WASM32 && !rxvm_jit_auto_wasm32_available()) {
            fprintf(stderr, "ERROR: LLVM WebAssembly target is not enabled in rxvm_jit_orc\n");
            return 2;
        }
    }

    memset(&zero_hooks, 0, sizeof(zero_hooks));
    memset(&xctx, 0, sizeof(xctx));

    if (!rxvm_jit_auto_build_nano_ir(ctx,
                                     hooks ? hooks : &zero_hooks,
                                     compile_mod_begin,
                                     compile_mod_end,
                                     llvm_target_kind,
                                     opt_level,
                                     strip_mode,
                                     &unit,
                                     &ir_arena)) {
        fprintf(stderr, "ERROR: Nano-Forge failed building IR for '%s'\n", output_path);
        return 2;
    }

    unit.has_static_rxpa  = has_static_rxpa;
    unit.emit_main_entry  = emit_main_entry;
    unit.cms_vrec_framing = cms_vrec_framing;
    unit.package_symbol   = (package_symbol && *package_symbol) ? package_symbol : "rxforge_pkg_app";
    unit.sym_prefix       = (sym_prefix && *sym_prefix) ? sym_prefix : "rxnf_app";
    unit.output_path      = output_path;

    /* CMS370 direct MODULE emission is always closed-world native S/370 machine code */
    if (backend == RXNANO_FORGE_BACKEND_CMS370) {
        ok = rxnano_forge_emit_cms370(&unit);
        goto cleanup;
    }

    /* When !deopt_free, pack rxbin_data into an 8-byte-aligned .rxnbin XIP image and
     * build exact (mod_idx, word_pc -> hw_pc) deoptimization continuation mappings. */
    if (!unit.deopt_free && rxbin_data && rxbin_size > 0u) {
        rxnano_host_ops sops;
        unsigned char *arena_xip = NULL;
        size_t arena_xip_sz = 0u;
        int target_be = (backend == RXNANO_FORGE_BACKEND_CMS370) ? 1 : (RXNANO_BIG_ENDIAN ? 1 : 0);
        uint32_t pi, di, ki;

        if (llvm_target_kind == RXVM_FORGE_TARGET_WASM32) target_be = 0;

        memset(&sops, 0, sizeof(sops));
        sops.ext_alloc = scratch_ext_alloc;
        sops.ext_free  = scratch_ext_free;

        scratch_vm = (rxnano_vm *)malloc(rxnano_vm_struct_size());
        scratch_buf = (unsigned char *)malloc(256u * 1024u);
        if (!scratch_vm || !scratch_buf ||
            rxnano_init(scratch_vm, scratch_buf, 256u * 1024u, &sops) != RXNANO_OK) {
            fprintf(stderr, "ERROR: Nano-Forge failed initializing scratch XIP packer\n");
            goto cleanup;
        }
        if (rxnano_load_rxbin_ex(scratch_vm, rxbin_data, rxbin_size,
                                 capture_word_to_hw_cb, &xctx) != RXNANO_OK || xctx.oom) {
            fprintf(stderr, "ERROR: Nano-Forge failed transcoding fallback .rxnbin: %s\n",
                    rxnano_last_error(scratch_vm));
            goto cleanup;
        }

        /* Reconcile mod_proc_idx directly against transcoded rxnano_module->procs[] */
        for (pi = 0u; pi < unit.total_proc_count; pi++) {
            rxnano_forge_proc_meta *pm = (rxnano_forge_proc_meta *)(uintptr_t)&unit.all_procs[pi];
            if (pm->mod_idx < scratch_vm->num_modules &&
                pm->mod_idx < xctx.mod_cap && xctx.mod_w2h[pm->mod_idx] &&
                pm->start_word_pc <= xctx.mod_wlen[pm->mod_idx]) {
                uint32_t exp_hw = xctx.mod_w2h[pm->mod_idx][pm->start_word_pc];
                const rxnano_module *nm = scratch_vm->modules[pm->mod_idx];
                /* The XIP table has a 32-bit count. Only the selected entry
                 * must fit the 16-bit procedure field in a bytecode handle. */
                uint32_t j;
                for (j = 0u; j < nm->num_procs; j++) {
                    if (!(nm->procs[j].flags & NANO_PROC_FLG_IMPORTED) &&
                        nm->procs[j].code_hw_off == exp_hw) {
                        if (j > UINT16_MAX) {
                            fprintf(stderr, "ERROR: Nano-Forge fallback procedure index exceeds 16 bits\n");
                            goto cleanup;
                        }
                        pm->mod_proc_idx = (uint16_t)j;
                        break;
                    }
                }
            }
            if (!push_pc_map(&pc_maps, &pc_map_cnt, &pc_map_cap,
                             &xctx, pm->mod_idx, pm->start_word_pc)) {
                goto cleanup;
            }
        }

        for (di = 0u; di < unit.batch->proc_count; di++) {
            const rxvm_auto_proc_desc *d = &unit.batch->procs[di];
            uint16_t m_idx = unit.all_procs[d->proc_id].mod_idx;
            for (ki = 0u; ki < d->inst_count; ki++) {
                const rxvm_auto_inst *ins = &d->insts[ki];
                if (!push_pc_map(&pc_maps, &pc_map_cnt, &pc_map_cap, &xctx, m_idx, ins->pc))
                    goto cleanup;
                if ((ins->op == AUTO_OP_CALL_DIRECT || ins->op == AUTO_OP_CALL_NATIVE ||
                     ins->op == AUTO_OP_CALL_DYNAMIC) &&
                    !push_pc_map(&pc_maps, &pc_map_cnt, &pc_map_cap, &xctx, m_idx, ins->target1))
                    goto cleanup;
            }
        }

        if (pc_map_cnt > 1u) {
            uint32_t w = 1u, r;
            qsort(pc_maps, pc_map_cnt, sizeof(*pc_maps), cmp_pc_map);
            for (r = 1u; r < pc_map_cnt; r++) {
                if (pc_maps[r].mod_idx != pc_maps[w - 1u].mod_idx ||
                    pc_maps[r].word_pc != pc_maps[w - 1u].word_pc) {
                    pc_maps[w++] = pc_maps[r];
                }
            }
            pc_map_cnt = w;
        }

        if (rxnano_prepare_xip_c009(scratch_vm, rxbin_data, rxbin_size, target_be,
                                    &arena_xip, &arena_xip_sz) != RXNANO_OK ||
            !arena_xip || arena_xip_sz == 0u) {
            fprintf(stderr, "ERROR: Nano-Forge failed preparing XIP fallback cReXx009\n");
            goto cleanup;
        }
        xip_copy = (unsigned char *)malloc(arena_xip_sz);
        if (!xip_copy) goto cleanup;
        memcpy(xip_copy, arena_xip, arena_xip_sz);

        unit.pc_map_count = pc_map_cnt;
        unit.pc_maps      = pc_maps;
        unit.rxnbin_data  = xip_copy;
        unit.rxnbin_size  = arena_xip_sz;
    }

    if (backend == RXNANO_FORGE_BACKEND_C90) {
        ok = rxnano_forge_emit_c90(&unit);
    } else if (backend == RXNANO_FORGE_BACKEND_LLVM) {
        ok = rxvm_jit_auto_emit_nano_forge_object(&unit);
    }

cleanup:
    if (xctx.mod_w2h) {
        uint32_t m;
        for (m = 0u; m < xctx.mod_cap; m++) free(xctx.mod_w2h[m]);
        free(xctx.mod_w2h);
    }
    free(xctx.mod_wlen);
    if (scratch_vm) {
        rxnano_destroy(scratch_vm);
        free(scratch_vm);
    }
    free(scratch_buf);
    free(xip_copy);
    free(pc_maps);
    rxvm_jit_auto_free_nano_ir(ir_arena);
    return ok ? 0 : 2;
}
