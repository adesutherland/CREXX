/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Zero-.bss Nano-Forge AOT Runtime Bridge (NFG-AC-03 / NFG-AC-04):
 *   - Dynamically sizes procedure/module tables to exact pkg->proc_count inside
 *     rxnano's arena (replacing Frontier rxforge's 5.15 MiB static .bss).
 *   - Executes all synchronous VM_HELPER, CAP_DECIMAL, UTF-8 cursor-cached string,
 *     object/reference, stem, binary, _rxparse, _rxroots, VFS, and RXG8 .extends
 *     operations directly over 16 B (ILP32) / 24 B (LP64) nano_value.
 *   - Contains ZERO direct symbol references to nano_exec_loop or rxnano_load_rxbin:
 *     when pkg->interp_ops == NULL (deopt-free -s packages), -Wl,-dead_strip /
 *     --gc-sections / /OPT:REF eliminates the bytecode interpreter completely!
 */

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if !defined(_WIN32) && !defined(__CMS__)
#include <sys/time.h>
#endif

#include "rxnano_internal.h"
#include "rxnano_forge_rt.h"
#include "../../binutils/include/rxdefs.h"
#include "../jit/rxvm_jit_auto.h"

#define NANO_FD_STDIN  1
#define NANO_FD_STDOUT 2
#define NANO_FD_STDERR 3

#ifndef CREXX_VERSION
#define CREXX_VERSION "1.0.0"
#endif

static const char * const FORGE_SIG_NAMES[RXSIGNAL_MAX] = {
    "NONE", "KILL", "FAILURE", "ERROR", "OVERFLOW_UNDERFLOW",
    "DIVISION_BY_ZERO", "CONVERSION_ERROR", "INVALID_ARGUMENTS",
    "OUT_OF_RANGE", "UNICODE_ERROR", "UNKNOWN_INSTRUCTION",
    "FUNCTION_NOT_FOUND", "NOT_IMPLEMENTED", "INVALID_SIGNAL_CODE",
    "REFERENCE_INVALID", "NOTREADY", "OBJECT_NOT_INITIALIZED",
    "RXBIN_CORRUPTION", "CANCEL", "QUIT", "TERM", "POSIX_INT",
    "POSIX_HUP", "POSIX_USR1", "POSIX_USR2", "POSIX_CHLD",
    "CHANNEL_ERROR", "TASK_FAILURE", "CLASSIC_SYNTAX",
    "CLASSIC_CONDITION", "OTHER", "BREAKPOINT"
};

static void forge_write_host(rxnano_vm *vm, const char *s, size_t len, int is_err) {
    if (!vm) return;
    if (!is_err && vm->say_exit) {
        vm->say_exit(s, len);
        return;
    }
    if (vm->host.write_out) {
        (void)vm->host.write_out(vm->host.user_data, s, len, is_err);
    }
}

static void forge_unpack_num_ctx(const rxnano_forge_rt *rt, nano_num_ctx *nc) {
    nc->digits   = (int32_t)(uint32_t)(rt->num_lo & UINT64_C(0xffffffff));
    nc->fuzz     = (int16_t)(int32_t)(uint32_t)(rt->num_lo >> 32u);
    nc->form     = (uint8_t)(rt->num_hi & 0xffu);
    nc->casetype = (uint8_t)((rt->num_hi >> 8u) & 0xffu);
    nc->standard = (uint8_t)((rt->num_hi >> 16u) & 0xffu);
    if (nc->digits < 1) nc->digits = 18;
    if (nc->form < 1u || nc->form > 2u) nc->form = NANO_NUM_FORM_SCI;
    if (nc->casetype < 1u || nc->casetype > 2u) nc->casetype = NANO_NUM_CASE_LOWER;
    if (nc->standard < 1u || nc->standard > 2u) nc->standard = NANO_NUM_STD_COMMON;
}

static void forge_mark_wf_dirty(rxnano_forge_rt *rt, uint32_t proc_id, uint8_t bit) {
    if (proc_id < rt->proc_count && rt->proc_depth && rt->warm_frames) {
        uint32_t d = rt->proc_depth[proc_id];
        if (d > 0u && d <= RXNF_MAX_DEPTH && rt->warm_frames[proc_id]) {
            rxnano_forge_wf *wf = rt->warm_frames[proc_id][d - 1u];
            if (wf) wf->ref_flags |= bit;
        }
    }
}

static void forge_mark_all_wf_dirty(rxnano_forge_rt *rt, uint8_t bit) {
    uint32_t p, d;
    if (!rt->proc_depth || !rt->warm_frames) return;
    for (p = 0u; p < rt->proc_count; p++) {
        uint32_t dp = rt->proc_depth[p];
        if (dp > 0u && rt->warm_frames[p]) {
            for (d = 0u; d < dp && d < RXNF_MAX_DEPTH; d++) {
                if (rt->warm_frames[p][d]) rt->warm_frames[p][d]->ref_flags |= bit;
            }
        }
    }
}

static void forge_scan_active_roots(rxnano_vm *vm,
                                    void (*visit)(const nano_value *v, void *ud),
                                    void *ud) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)vm->forge_rt_ptr;
    uint32_t p, d, r;
    if (!rt || !visit || !rt->proc_depth || !rt->warm_frames) return;
    for (p = 0u; p < rt->proc_count; p++) {
        uint32_t dp = rt->proc_depth[p];
        if (dp > 0u && rt->warm_frames[p]) {
            for (d = 0u; d < dp && d < RXNF_MAX_DEPTH; d++) {
                rxnano_forge_wf *wf = rt->warm_frames[p][d];
                if (wf && wf->owned) {
                    for (r = 0u; r < wf->owned_cnt; r++) {
                        visit((const nano_value *)&wf->owned[r], ud);
                    }
                }
            }
        }
    }
    if (rt->pkg && rt->mod_globals) {
        uint32_t m;
        for (m = 0u; m < rt->pkg->module_count; m++) {
            uint16_t g, ng = rt->pkg->modules[m].num_globals;
            if (rt->mod_globals[m]) {
                for (g = 0u; g < ng; g++) {
                    visit((const nano_value *)&rt->mod_globals[m][g], ud);
                }
            }
        }
    }
}

static void forge_on_checkpoint_cb(void *raw_rt, int armed) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    if (rt) rt->attn_pending = armed ? 1u : 0u;
}

/* =========================================================================
 * Checked 64-Bit Integer Arithmetic
 * ========================================================================= */
rxn_i32 rxnano_forge_iadd_chk(rxn_i64 a, rxn_i64 b, rxn_i64 *out) {
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    uint64_t ur = ua + ub;
    *out = (rxn_i64)ur;
    return (((ua ^ ur) & (ub ^ ur)) >> 63u) == 0u;
}

rxn_i32 rxnano_forge_isub_chk(rxn_i64 a, rxn_i64 b, rxn_i64 *out) {
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    uint64_t ur = ua - ub;
    *out = (rxn_i64)ur;
    return (((ua ^ ub) & (ua ^ ur)) >> 63u) == 0u;
}

rxn_i32 rxnano_forge_imul_chk(rxn_i64 a, rxn_i64 b, rxn_i64 *out) {
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    uint64_t ma, mb, lim;
    *out = (rxn_i64)(ua * ub);
    if (a == 0 || b == 0) return 1;
    ma = (a < 0) ? (UINT64_C(0) - ua) : ua;
    mb = (b < 0) ? (UINT64_C(0) - ub) : ub;
    if (((ma | mb) >> 31u) == 0u) return 1;
    lim = ((a < 0) ^ (b < 0)) ? (UINT64_C(1) << 63u) : ((UINT64_C(1) << 63u) - 1u);
    return ma <= (lim / mb);
}

/* =========================================================================
 * Warm Frame Lifecycle & Back-Edge / Entry Polls
 * ========================================================================= */
void *rxnano_forge_cb_acquire_warm_frame(void *raw_rt, rxn_u32 proc_id, rxn_u32 depth) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    const rxnano_forge_proc_meta *pm;
    rxnano_forge_wf **row;
    rxnano_forge_wf *wf;
    uint16_t owned_cnt, nom_slots, r;
    size_t hdr_b, ptrs_b, vals_b;
    unsigned char *mem;

    if (!rt || !rt->pkg || proc_id >= rt->proc_count || depth >= RXNF_MAX_DEPTH)
        return NULL;
    row = rt->warm_frames[proc_id];
    if (!row) {
        row = (rxnano_forge_wf **)nano_zalloc(rt->vm, RXNF_MAX_DEPTH * sizeof(rxnano_forge_wf *));
        if (!row) return NULL;
        rt->warm_frames[proc_id] = row;
    }
    if (row[depth]) return row[depth];

    pm = &rt->pkg->procs[proc_id];
    owned_cnt = (uint16_t)(pm->owned_locals + 1u);
    nom_slots = pm->nominal_slots > owned_cnt ? pm->nominal_slots : owned_cnt;

    hdr_b  = (sizeof(rxnano_forge_wf) + 7u) & ~(size_t)7u;
    ptrs_b = ((size_t)nom_slots * sizeof(nano_value *) + 7u) & ~(size_t)7u;
    vals_b = ((size_t)owned_cnt * sizeof(nano_value) + 7u) & ~(size_t)7u;
    mem = (unsigned char *)nano_zalloc(rt->vm, hdr_b + ptrs_b + vals_b);
    if (!mem) return NULL;

    wf = (rxnano_forge_wf *)mem;
    wf->baselocals = (rxnf_value **)(mem + hdr_b);
    wf->owned      = (rxnf_value *)(mem + hdr_b + ptrs_b);
    wf->proc_id    = proc_id;
    wf->owned_cnt  = owned_cnt;
    wf->ref_flags  = 0u;

    for (r = 0u; r < pm->owned_locals; r++) {
        wf->baselocals[r] = &wf->owned[r];
    }
    if (pm->mod_idx < rt->pkg->module_count && rt->mod_global_ptrs && rt->mod_global_ptrs[pm->mod_idx]) {
        uint16_t g;
        for (g = 0u; g < pm->globals_count && (uint32_t)(pm->owned_locals + g) < nom_slots; g++) {
            wf->baselocals[pm->owned_locals + g] = rt->mod_global_ptrs[pm->mod_idx][g];
        }
    }
    if (pm->arg_reg >= 1u && (pm->arg_reg - 1u) < nom_slots) {
        wf->baselocals[pm->arg_reg - 1u] = &wf->owned[pm->owned_locals];
    }
    for (r = pm->arg_reg; r < nom_slots; r++) {
        wf->baselocals[r] = rt->omitted_arg;
    }

    row[depth] = wf;
    return wf;
}

void rxnano_forge_cb_release_warm_frame_slow(void *raw_rt, void *raw_wf) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    rxnano_forge_wf *wf = (rxnano_forge_wf *)raw_wf;
    uint16_t i;
    if (!rt || !wf) return;

    if ((wf->ref_flags & RXNF_WF_DIRTY_REF) && rt->vm->active_refs) {
        nano_ref_expire_owner(rt->vm, wf, NANO_REF_LOCAL);
    }
    for (i = 0u; i < wf->owned_cnt; i++) {
        nano_value *v = (nano_value *)&wf->owned[i];
        if (v->kind > NANO_KIND_CSTR || (v->status & NANO_PRIV_HAS_REF)) {
            nano_val_clear(rt->vm, v);
        } else {
            v->status = 0u;
            v->kind = NANO_KIND_NONE;
            v->u.i64 = 0;
        }
    }
    wf->ref_flags = 0u;
}

rxn_i32 rxnano_forge_cb_poll(void *raw_rt, rxn_u32 proc_id, rxn_u32 pc) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    (void)proc_id;
    (void)pc;
    if (!rt || !rt->attn_pending) return 0;
    if (rt->exit_requested) return RXNF_HELPER_DEOPT;
    if (rt->pkg && rt->pkg->interp_ops && rt->pkg->interp_ops->poll_checkpoint) {
        return rt->pkg->interp_ops->poll_checkpoint(rt);
    }
    rt->attn_pending = 0u;
    return 0;
}

/* =========================================================================
 * Fast & Slow nano_value Scalar, String, Binary, Object & Reference Helpers
 * ========================================================================= */
rxn_i64 rxnano_forge_cb_get_int_slow(const void *val_cell) {
    return (rxn_i64)nano_get_int((const nano_value *)val_cell);
}

void rxnano_forge_cb_set_int_slow(void *raw_rt, void *val_cell, rxn_i64 val, rxn_i32 whole) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *v = (nano_value *)val_cell;
    if (!rt || !v) return;
    rt->global_epoch++;
    if (whole) nano_set_int(rt->vm, v, (int64_t)val);
    else       (void)nano_set_int_comp(rt->vm, v, (int64_t)val);
}

double rxnano_forge_cb_get_float_slow(const void *val_cell) {
    return nano_get_float((const nano_value *)val_cell);
}

void rxnano_forge_cb_set_float_slow(void *raw_rt, void *val_cell, double val, rxn_i32 whole) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *v = (nano_value *)val_cell;
    if (!rt || !v) return;
    rt->global_epoch++;
    if (whole) nano_set_float(rt->vm, v, val);
    else       (void)nano_set_float_comp(rt->vm, v, val);
}

void rxnano_forge_cb_store_scalar_return(void *raw_rt, void *ret_cell, rxn_i64 val) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *dst = (nano_value *)ret_cell;
    if (!dst) return;
    if (dst->kind <= NANO_KIND_DEC_INLINE && !(dst->status & NANO_PRIV_HAS_REF)) {
        dst->status = 0u;
        dst->kind = NANO_KIND_INT64;
        dst->u.i64 = (int64_t)val;
    } else if (rt) {
        nano_set_int(rt->vm, dst, (int64_t)val);
    }
}

void rxnano_forge_cb_store_float_return(void *raw_rt, void *ret_cell, double val) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *dst = (nano_value *)ret_cell;
    if (!dst) return;
    if (dst->kind <= NANO_KIND_DEC_INLINE && !(dst->status & NANO_PRIV_HAS_REF)) {
        dst->status = 0u;
        dst->kind = NANO_KIND_FLOAT64;
        dst->u.f64 = val;
    } else if (rt) {
        nano_set_float(rt->vm, dst, val);
    }
}

void rxnano_forge_cb_store_boxed_return(void *raw_rt, void *ret_cell, void *src_cell, void *wf_or_null) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *dst = (nano_value *)ret_cell;
    const nano_value *src = (const nano_value *)src_cell;
    (void)wf_or_null;
    if (!rt || !dst || !src || dst == src) return;
    if (dst->kind <= NANO_KIND_CSTR && src->kind <= NANO_KIND_CSTR &&
        !((dst->status | src->status) & NANO_PRIV_HAS_REF)) {
        *dst = *src;
    } else {
        (void)nano_val_copy(rt->vm, dst, src);
    }
    if (dst->status & RXFLAG_HEAP_HANDLE) {
        rt->vm->heap_handles_used = 1u;
        forge_mark_all_wf_dirty(rt, RXNF_WF_DIRTY_HANDLE);
    }
}

void rxnano_forge_cb_null_reg(void *raw_rt, void *val_cell) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *v = (nano_value *)val_cell;
    if (!rt || !v) return;
    nano_val_reset_whole(rt->vm, v);
}

void rxnano_forge_cb_load_rodata_str(void *raw_rt, void *val_cell, const char *bytes,
                                     rxn_u32 byte_len, rxn_u32 char_len) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *v = (nano_value *)val_cell;
    if (!rt || !v) return;
    nano_set_cstr(rt->vm, v, bytes ? bytes : "", byte_len, char_len == byte_len ? 1 : 0);
}

void rxnano_forge_cb_scopy_reg(void *raw_rt, void *dst_cell, void *src_cell) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *dst = (nano_value *)dst_cell;
    const nano_value *src = (const nano_value *)src_cell;
    const char *p;
    size_t l;
    int asc;
    if (!rt || !dst || !src || dst == src) return;
    if (src->kind == NANO_KIND_CSTR && dst->kind <= NANO_KIND_CSTR &&
        !(dst->status & NANO_PRIV_HAS_REF)) {
        nano_set_cstr(rt->vm, dst, src->u.cstr.ptr, src->u.cstr.len,
                      (src->status & NANO_PRIV_ASCII) != 0u);
        return;
    }
    nano_get_str_view(src, &p, &l, &asc);
    (void)nano_set_str_comp(rt->vm, dst, p, l);
    forge_mark_all_wf_dirty(rt, RXNF_WF_DIRTY_HEAP);
}

void rxnano_forge_cb_copy_reg(void *raw_rt, rxn_u32 proc_id, void *dst_cell, void *src_cell) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *dst = (nano_value *)dst_cell;
    const nano_value *src = (const nano_value *)src_cell;
    if (!rt || !dst || !src || dst == src) return;
    if (dst->kind <= NANO_KIND_CSTR && src->kind <= NANO_KIND_CSTR &&
        !((dst->status | src->status) & NANO_PRIV_HAS_REF)) {
        *dst = *src;
    } else {
        rt->global_epoch++;
        (void)nano_val_copy(rt->vm, dst, src);
        forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
    }
    if (dst->status & RXFLAG_HEAP_HANDLE) {
        rt->vm->heap_handles_used = 1u;
        forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HANDLE);
    }
}

void rxnano_forge_cb_settp(void *raw_rt, rxn_u32 proc_id, void *val_cell, rxn_u32 mask) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *v = (nano_value *)val_cell;
    if (!rt || !v) return;
    v->status = RXFLAGS_PUBLIC_WRITE(v->status, mask);
    if (mask & RXFLAG_HEAP_HANDLE) {
        rt->vm->heap_handles_used = 1u;
        forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HANDLE);
    }
}

void *rxnano_forge_cb_select_attr_slow(void *root_cell, rxn_i64 one_based) {
    const nano_obj *o = nano_get_obj((const nano_value *)root_cell);
    if (!o || !o->attrs || one_based < 1 || (uint64_t)one_based > (uint64_t)o->num_attrs)
        return NULL;
    return o->attrs[(size_t)one_based - 1u];
}

rxn_i64 rxnano_forge_cb_get_attrs_slow(const void *val_cell) {
    const nano_obj *o = nano_get_obj((const nano_value *)val_cell);
    return o ? (rxn_i64)o->num_attrs : 0;
}

void *rxnano_forge_cb_minlink_grow(void *raw_rt, void *root_cell, rxn_i64 one_based) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *root = (nano_value *)root_cell;
    nano_obj *o;
    if (!rt || !root || one_based < 0 || (uint64_t)one_based > UINT32_C(0x10000000))
        return NULL;
    rt->global_epoch++;
    forge_mark_all_wf_dirty(rt, RXNF_WF_DIRTY_HEAP);
    if (one_based == 0) {
        o = nano_ensure_obj(rt->vm, root);
        return o ? (void *)root : NULL;
    }
    if (nano_obj_min_attrs(rt->vm, root, (size_t)one_based) != RXNANO_OK)
        return NULL;
    o = nano_get_obj(root);
    if (!o || !o->attrs || (size_t)one_based > o->num_attrs) return NULL;
    return o->attrs[(size_t)one_based - 1u];
}

void *rxnano_forge_cb_linkref_check(void *ref_cell) {
    const nano_ref_cell *rc = nano_get_ref((const nano_value *)ref_cell);
    if (!rc || !rc->valid || !rc->target) return NULL;
    return rc->target;
}

rxn_i64 rxnano_forge_cb_refvalid(const void *ref_cell) {
    const nano_ref_cell *rc = nano_get_ref((const nano_value *)ref_cell);
    return (rc && rc->valid && rc->target) ? 1 : 0;
}

rxn_i64 rxnano_forge_cb_refsame(const void *lhs_cell, const void *rhs_cell) {
    const nano_ref_cell *c1 = nano_get_ref((const nano_value *)lhs_cell);
    const nano_ref_cell *c2 = nano_get_ref((const nano_value *)rhs_cell);
    return (c1 != NULL && c1 == c2) ? 1 : 0;
}

rxn_i32 rxnano_forge_cb_seq_const_slow(const void *val_cell, const char *str, rxn_u32 len) {
    const char *p;
    size_t l;
    if (!val_cell) return 0;
    nano_get_str_view((const nano_value *)val_cell, &p, &l, NULL);
    if (l != (size_t)len) return 0;
    return (len == 0u || memcmp(p, str, (size_t)len) == 0) ? 1 : 0;
}

rxn_i32 rxnano_forge_cb_req_const_slow(void *raw_rt, const void *val_cell, const char *str,
                                       rxn_u32 len, rxn_i32 non_num) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    const nano_value *v = (const nano_value *)val_cell;
    if (!v) return 0;
    if (non_num) {
        const char *lp;
        size_t ll, rl = (size_t)len, i;
        nano_get_str_view(v, &lp, &ll, NULL);
        while (rl > 0u && str[rl - 1u] == ' ') rl--;
        if (ll < rl) return 0;
        if (rl > 0u && memcmp(lp, str, rl) != 0) return 0;
        for (i = rl; i < ll; i++) {
            if (lp[i] != ' ') return 0;
        }
        return 1;
    }
    if (!rt) return 0;
    {
        nano_num_ctx nc;
        nano_value rhs;
        int cmp = 1;
        forge_unpack_num_ctx(rt, &nc);
        nano_val_init(&rhs);
        rhs.kind = NANO_KIND_CSTR;
        rhs.status = NANO_PRIV_ASCII;
        rhs.u.cstr.ptr = str ? str : "";
        rhs.u.cstr.len = len;
        if (nano_rexx_loose_compare(rt->vm, v, &rhs, &nc, &cmp) != RXNANO_OK) return 0;
        return cmp == 0 ? 1 : 0;
    }
}

rxn_i32 rxnano_forge_cb_strlen(void *raw_rt, const void *val_cell, rxn_i64 *out_chars) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    const nano_value *v = (const nano_value *)val_cell;
    size_t chars = 0u;
    if (!rt || !v || !out_chars) return RXNF_HELPER_DEOPT;
    if (!nano_utf8_val_chars(rt->vm, v, &chars)) return RXNF_HELPER_DEOPT;
    *out_chars = (rxn_i64)chars;
    return 0;
}

rxn_i64 rxnano_forge_cb_blen(const void *val_cell) {
    const unsigned char *bp;
    size_t bl = 0u;
    nano_get_bin_view((const nano_value *)val_cell, &bp, &bl);
    return (rxn_i64)bl;
}

rxn_i32 rxnano_forge_cb_bget_const(const char *raw_bp, rxn_u32 blen, rxn_i64 off,
                                   rxn_u32 width, rxn_u32 is_signed, rxn_i64 *out_val) {
    const unsigned char *bp = (const unsigned char *)raw_bp;
    const unsigned char *p;
    if (!bp || !out_val || off < 0 || blen < width || (uint64_t)off > (uint64_t)(blen - width))
        return RXNF_HELPER_DEOPT;
    p = bp + (size_t)off;
    if (width == 1u) {
        *out_val = is_signed ? (rxn_i64)(int8_t)p[0] : (rxn_i64)p[0];
    } else if (width == 2u) {
        uint16_t u16;
        memcpy(&u16, p, 2u);
        *out_val = is_signed ? (rxn_i64)(int16_t)u16 : (rxn_i64)u16;
    } else if (width == 4u) {
        uint32_t u32;
        memcpy(&u32, p, 4u);
        *out_val = is_signed ? (rxn_i64)(int32_t)u32 : (rxn_i64)u32;
    } else if (width == 8u) {
        int64_t i64;
        memcpy(&i64, p, 8u);
        *out_val = (rxn_i64)i64;
    } else {
        return RXNF_HELPER_DEOPT;
    }
    return 0;
}

rxn_i32 rxnano_forge_cb_bget(const void *val_cell, rxn_i64 off, rxn_u32 width,
                             rxn_u32 is_signed, rxn_i64 *out_val) {
    const unsigned char *bp = NULL;
    size_t bl = 0u;
    nano_get_bin_view((const nano_value *)val_cell, &bp, &bl);
    return rxnano_forge_cb_bget_const((const char *)bp, (rxn_u32)bl, off, width, is_signed, out_val);
}

rxn_i32 rxnano_forge_cb_bset(void *raw_rt, void *val_cell, rxn_i64 off, rxn_i64 val,
                             rxn_u32 width, rxn_u32 is_signed) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *v = (nano_value *)val_cell;
    const unsigned char *cur_p = NULL;
    size_t cur_l = 0u;
    nano_bin *nb;
    unsigned char *p;

    if (!rt || !v || off < 0) return RXNF_HELPER_DEOPT;
    nano_get_bin_view(v, &cur_p, &cur_l);
    if (cur_l < (size_t)width || (uint64_t)off > (uint64_t)(cur_l - width))
        return RXNF_HELPER_DEOPT;

    if (width == 1u) {
        if (is_signed ? (val < -128 || val > 127) : (val < 0 || val > 255))
            return RXNF_HELPER_DEOPT;
    } else if (width == 2u) {
        if (is_signed ? (val < -32768 || val > 32767) : (val < 0 || val > 65535))
            return RXNF_HELPER_DEOPT;
    } else if (width == 4u) {
        if (is_signed ? (val < -RXNF_I64_C(2147483648) || val > RXNF_I64_C(2147483647))
                      : (val < 0 || (uint64_t)val > UINT64_C(4294967295)))
            return RXNF_HELPER_DEOPT;
    }

    nb = nano_ensure_writable_bin(rt->vm, v, cur_l);
    if (!nb) return RXNF_HELPER_DEOPT;
    rt->global_epoch++;
    forge_mark_all_wf_dirty(rt, RXNF_WF_DIRTY_HEAP);
    p = nb->data + (size_t)off;
    if (width == 1u) {
        p[0] = (unsigned char)(val & 0xff);
    } else if (width == 2u) {
        uint16_t u16 = (uint16_t)val;
        memcpy(p, &u16, 2u);
    } else if (width == 4u) {
        uint32_t u32 = (uint32_t)val;
        memcpy(p, &u32, 4u);
    } else {
        int64_t i64 = (int64_t)val;
        memcpy(p, &i64, 8u);
    }
    return 0;
}

rxn_i32 rxnano_forge_cb_bgetf_const(const char *raw_bp, rxn_u32 blen, rxn_i64 off,
                                    rxn_u32 width, double *out_val) {
    const unsigned char *bp = (const unsigned char *)raw_bp;
    if (!bp || !out_val || off < 0 || blen < width || (uint64_t)off > (uint64_t)(blen - width))
        return RXNF_HELPER_DEOPT;
    if (width == 4u) {
        float f32;
        memcpy(&f32, bp + (size_t)off, 4u);
        *out_val = (double)f32;
    } else if (width == 8u) {
        double f64;
        memcpy(&f64, bp + (size_t)off, 8u);
        *out_val = f64;
    } else {
        return RXNF_HELPER_DEOPT;
    }
    return 0;
}

rxn_i32 rxnano_forge_cb_bgetf(const void *val_cell, rxn_i64 off, rxn_u32 width, double *out_val) {
    const unsigned char *bp = NULL;
    size_t bl = 0u;
    nano_get_bin_view((const nano_value *)val_cell, &bp, &bl);
    return rxnano_forge_cb_bgetf_const((const char *)bp, (rxn_u32)bl, off, width, out_val);
}

rxn_i32 rxnano_forge_cb_bsetf(void *raw_rt, void *val_cell, rxn_i64 off, double val, rxn_u32 width) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *v = (nano_value *)val_cell;
    const unsigned char *cur_p = NULL;
    size_t cur_l = 0u;
    nano_bin *nb;
    if (!rt || !v || off < 0) return RXNF_HELPER_DEOPT;
    nano_get_bin_view(v, &cur_p, &cur_l);
    if (cur_l < (size_t)width || (uint64_t)off > (uint64_t)(cur_l - width))
        return RXNF_HELPER_DEOPT;
    nb = nano_ensure_writable_bin(rt->vm, v, cur_l);
    if (!nb) return RXNF_HELPER_DEOPT;
    rt->global_epoch++;
    forge_mark_all_wf_dirty(rt, RXNF_WF_DIRTY_HEAP);
    if (width == 4u) {
        float f32 = (float)val;
        memcpy(nb->data + (size_t)off, &f32, 4u);
    } else {
        memcpy(nb->data + (size_t)off, &val, 8u);
    }
    return 0;
}

/* =========================================================================
 * Floating-Point Math & CAP_DECIMAL Callbacks
 * ========================================================================= */
double rxnano_forge_cb_fmath(rxn_u32 math_op, double x, double y) {
    switch ((rxvm_auto_fmath_op)math_op) {
        case AUTO_FMATH_SQRT:   return sqrt(x);
        case AUTO_FMATH_FABS:   return fabs(x);
        case AUTO_FMATH_ACOS:   return acos(x);
        case AUTO_FMATH_ASIN:   return asin(x);
        case AUTO_FMATH_ATAN:   return atan(x);
        case AUTO_FMATH_COS:    return cos(x);
        case AUTO_FMATH_COSH:   return cosh(x);
        case AUTO_FMATH_EXP:    return exp(x);
        case AUTO_FMATH_EXP2:   return exp2(x);
        case AUTO_FMATH_EXPM1:  return expm1(x);
        case AUTO_FMATH_LOG:    return log(x);
        case AUTO_FMATH_LOG2:   return log2(x);
        case AUTO_FMATH_LOG10:  return log10(x);
        case AUTO_FMATH_LOG1P:  return log1p(x);
        case AUTO_FMATH_CEIL:   return ceil(x);
        case AUTO_FMATH_FLOOR:  return floor(x);
        case AUTO_FMATH_ROUND:  return round(x);
        case AUTO_FMATH_TRUNC:  return trunc(x);
        case AUTO_FMATH_SIN:    return sin(x);
        case AUTO_FMATH_SINH:   return sinh(x);
        case AUTO_FMATH_CBRT:   return cbrt(x);
        case AUTO_FMATH_TAN:    return tan(x);
        case AUTO_FMATH_TANH:   return tanh(x);
        case AUTO_FMATH_ERF:    return erf(x);
        case AUTO_FMATH_ERFC:   return erfc(x);
        case AUTO_FMATH_TGAMMA: return tgamma(x);
        case AUTO_FMATH_LGAMMA: return lgamma(x);
        case AUTO_FMATH_ASINH:  return asinh(x);
        case AUTO_FMATH_ACOSH:  return acosh(x);
        case AUTO_FMATH_ATANH:  return atanh(x);
        case AUTO_FMATH_POW:    return pow(x, y);
        case AUTO_FMATH_FMOD:   return fmod(x, y);
        case AUTO_FMATH_HYPOT:  return hypot(x, y);
        case AUTO_FMATH_ATAN2:  return atan2(x, y);
        case AUTO_FMATH_POW10:  return pow(10.0, x);
        case AUTO_FMATH_PI:     return acos(-1.0);
        case AUTO_FMATH_EULER:  return exp(1.0);
        case AUTO_FMATH_FIDIV:  return trunc(x / y);
        default:                return 0.0;
    }
}

void rxnano_forge_cb_dcopy_reg(void *raw_rt, void *dst_cell, void *src_cell) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    if (!rt || !dst_cell || !src_cell || dst_cell == src_cell) return;
    (void)nano_dec_copy_comp(rt->vm, (nano_value *)dst_cell, (const nano_value *)src_cell);
    forge_mark_all_wf_dirty(rt, RXNF_WF_DIRTY_HEAP);
}

rxn_i32 rxnano_forge_cb_dec_unary(void *raw_rt, rxn_u32 opcode, void *raw_v0, const char *lit) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_value *v0 = (nano_value *)raw_v0;
    nano_num_ctx nc;
    int sig = RXSIGNAL_NONE;
    int rc = RXNANO_OK;

    if (!rt || !v0) return RXNF_HELPER_DEOPT;
    forge_unpack_num_ctx(rt, &nc);
    forge_mark_all_wf_dirty(rt, RXNF_WF_DIRTY_HEAP);

    switch (opcode) {
        case OP_LOAD_REG_DECIMAL:
            if (!lit) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            rc = nano_dec_from_cstr_ex(rt->vm, v0, lit, strlen(lit), &nc, 1, 0, &sig);
            break;
        case OP_STOD_REG: {
            const char *sp;
            size_t sl;
            nano_value tmp;
            nano_val_init(&tmp);
            nano_get_str_view(v0, &sp, &sl, NULL);
            rc = nano_dec_from_cstr(rt->vm, &tmp, sp, sl, &nc, 1, &sig);
            if (rc == RXNANO_OK && sig == RXSIGNAL_NONE) {
                rc = nano_dec_copy_comp(rt->vm, v0, &tmp);
            }
            nano_val_clear(rt->vm, &tmp);
            break;
        }
        case OP_ITOD_REG: {
            nano_value tmp;
            nano_val_init(&tmp);
            rc = nano_dec_from_int64(rt->vm, &tmp, nano_get_int(v0), &nc);
            if (rc == RXNANO_OK) rc = nano_dec_copy_comp(rt->vm, v0, &tmp);
            nano_val_clear(rt->vm, &tmp);
            break;
        }
        case OP_BTOD_REG: {
            nano_value tmp;
            nano_val_init(&tmp);
            rc = nano_dec_from_int64(rt->vm, &tmp, nano_get_int(v0) ? 1 : 0, &nc);
            if (rc == RXNANO_OK) rc = nano_dec_copy_comp(rt->vm, v0, &tmp);
            nano_val_clear(rt->vm, &tmp);
            break;
        }
        case OP_FTOD_REG: {
            nano_value tmp;
            nano_val_init(&tmp);
            rc = nano_dec_from_double(rt->vm, &tmp, nano_get_float(v0), &nc);
            if (rc == RXNANO_OK) rc = nano_dec_copy_comp(rt->vm, v0, &tmp);
            nano_val_clear(rt->vm, &tmp);
            break;
        }
        case OP_DTOS_REG: {
            char sbuf[128];
            char *hbuf = NULL;
            size_t slen = 0u;
            rc = nano_dec_to_str(rt->vm, v0, &nc, sbuf, sizeof(sbuf), &hbuf, &slen);
            if (rc == RXNANO_OK) {
                rc = nano_set_str_comp(rt->vm, v0, hbuf ? hbuf : sbuf, slen);
                if (hbuf) nano_free(rt->vm, hbuf);
            }
            break;
        }
        case OP_DTOI_REG: {
            int64_t iv = 0;
            rc = nano_dec_to_int64(rt->vm, v0, &nc, &iv, &sig);
            if (rc == RXNANO_OK && sig == RXSIGNAL_NONE) {
                rc = nano_set_int_comp(rt->vm, v0, iv);
            }
            break;
        }
        case OP_DTOB_REG: {
            nano_value z;
            int cmp = 0;
            nano_val_init(&z);
            z.kind = NANO_KIND_DEC_INLINE;
            z.dec_meta = 1u;
            rc = nano_dec_compare(rt->vm, v0, &z, &nc, &cmp, &sig);
            if (rc == RXNANO_OK && sig == RXSIGNAL_NONE) {
                rc = nano_set_int_comp(rt->vm, v0, cmp != 0 ? 1 : 0);
            }
            break;
        }
        case OP_DTOF_REG: {
            double dv = 0.0;
            rc = nano_dec_to_double(rt->vm, v0, &dv, &sig);
            if (rc == RXNANO_OK && sig == RXSIGNAL_NONE) {
                rc = nano_set_float_comp(rt->vm, v0, dv);
            }
            break;
        }
        default:
            return RXNF_HELPER_DEOPT;
    }

    if (rc != RXNANO_OK || sig != RXSIGNAL_NONE) {
        rt->unhandled_sig = (sig != RXSIGNAL_NONE) ? sig : RXSIGNAL_FAILURE;
        return RXNF_HELPER_DEOPT;
    }
    return 0;
}

rxn_i32 rxnano_forge_cb_dec_rrr(void *raw_rt, rxn_u32 proc_id, rxn_u32 pc, rxn_u32 packed_opcode,
                                void *raw_v0, void *raw_v1, void *raw_v2) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    uint32_t hflags = packed_opcode >> 24u;
    uint32_t opcode = packed_opcode & 0x00ffffffu;
    int unboxed_r0 = (hflags & 4u) != 0u;
    nano_value *v0 = unboxed_r0 ? NULL : (nano_value *)raw_v0;
    const nano_value *v1 = (const nano_value *)raw_v1;
    const nano_value *v2 = (const nano_value *)raw_v2;
    nano_num_ctx nc;
    int sig = RXSIGNAL_NONE;
    int rc = RXNANO_OK;
    (void)pc;

    if (!rt || !v1 || !v2) return RXNF_HELPER_DEOPT;
    forge_unpack_num_ctx(rt, &nc);

    switch (opcode) {
        case OP_DADD_REG_REG_REG:
        case OP_DSUB_REG_REG_REG:
        case OP_DMULT_REG_REG_REG:
        case OP_DDIV_REG_REG_REG:
        case OP_DIDIV_REG_REG_REG:
        case OP_DMOD_REG_REG_REG:
        case OP_DPOW_REG_REG_REG: {
            nano_value out;
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_val_init(&out);
            if (opcode == OP_DADD_REG_REG_REG)       rc = nano_dec_add_sub(rt->vm, &out, v1, v2, 0, &nc, &sig);
            else if (opcode == OP_DSUB_REG_REG_REG)  rc = nano_dec_add_sub(rt->vm, &out, v1, v2, 1, &nc, &sig);
            else if (opcode == OP_DMULT_REG_REG_REG) rc = nano_dec_mul(rt->vm, &out, v1, v2, &nc, &sig);
            else if (opcode == OP_DDIV_REG_REG_REG)  rc = nano_dec_div(rt->vm, &out, v1, v2, 0, &nc, &sig);
            else if (opcode == OP_DIDIV_REG_REG_REG) rc = nano_dec_div(rt->vm, &out, v1, v2, 1, &nc, &sig);
            else if (opcode == OP_DMOD_REG_REG_REG)  rc = nano_dec_div(rt->vm, &out, v1, v2, 2, &nc, &sig);
            else                                     rc = nano_dec_pow(rt->vm, &out, v1, v2, &nc, &sig);
            if (rc == RXNANO_OK && sig == RXSIGNAL_NONE) {
                nano_val_move(rt->vm, v0, &out);
                forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
                return 0;
            }
            nano_val_clear(rt->vm, &out);
            rt->unhandled_sig = (sig != RXSIGNAL_NONE) ? sig : RXSIGNAL_FAILURE;
            return RXNF_HELPER_DEOPT;
        }
        case OP_DEQ_REG_REG_REG:
        case OP_DNE_REG_REG_REG:
        case OP_DGT_REG_REG_REG:
        case OP_DGTE_REG_REG_REG:
        case OP_DLT_REG_REG_REG:
        case OP_DLTE_REG_REG_REG:
        case OP_DEQBR_ID_REG_REG:
        case OP_DGTBR_ID_REG_REG:
        case OP_DLTBR_ID_REG_REG: {
            int cmp = 0;
            rxn_i32 res;
            rc = nano_dec_compare(rt->vm, v1, v2, &nc, &cmp, &sig);
            if (rc != RXNANO_OK || sig != RXSIGNAL_NONE) {
                rt->unhandled_sig = (sig != RXSIGNAL_NONE) ? sig : RXSIGNAL_FAILURE;
                return RXNF_HELPER_DEOPT;
            }
            if (opcode == OP_DEQ_REG_REG_REG || opcode == OP_DEQBR_ID_REG_REG) res = (cmp == 0);
            else if (opcode == OP_DNE_REG_REG_REG)  res = (cmp != 0);
            else if (opcode == OP_DGT_REG_REG_REG || opcode == OP_DGTBR_ID_REG_REG) res = (cmp > 0);
            else if (opcode == OP_DGTE_REG_REG_REG) res = (cmp >= 0);
            else if (opcode == OP_DLT_REG_REG_REG || opcode == OP_DLTBR_ID_REG_REG) res = (cmp < 0);
            else                                    res = (cmp <= 0);
            if (!unboxed_r0) {
                if (!v0) return RXNF_HELPER_DEOPT;
                nano_set_int(rt->vm, v0, (int64_t)res);
            }
            return res;
        }
        case OP_DEXTR_REG_REG_REG: {
            if (!v0) return RXNF_HELPER_DEOPT;
            rc = nano_dec_extract(rt->vm, v0, (nano_value *)(uintptr_t)v1, v2, &nc, &sig);
            if (rc != RXNANO_OK || sig != RXSIGNAL_NONE) {
                rt->unhandled_sig = (sig != RXSIGNAL_NONE) ? sig : RXSIGNAL_FAILURE;
                return RXNF_HELPER_DEOPT;
            }
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return 0;
        }
        default:
            return RXNF_HELPER_DEOPT;
    }
}

rxn_i32 rxnano_forge_cb_dec_lit(void *raw_rt, rxn_u32 proc_id, rxn_u32 pc, rxn_u32 packed_opcode,
                                void *raw_v0, void *raw_v1, const char *lit) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    uint32_t hflags = packed_opcode >> 24u;
    uint32_t opcode = packed_opcode & 0x00ffffffu;
    nano_num_ctx nc;
    nano_value lv;
    int sig = RXSIGNAL_NONE;
    uint32_t mapped_op = 0u;
    const void *lhs = raw_v1;
    const void *rhs = &lv;
    rxn_i32 res;

    if (!rt || !raw_v1 || !lit) return RXNF_HELPER_DEOPT;
    forge_unpack_num_ctx(rt, &nc);
    nano_val_init(&lv);
    if (nano_dec_from_cstr(rt->vm, &lv, lit, strlen(lit), &nc, 0, &sig) != RXNANO_OK ||
        sig != RXSIGNAL_NONE) {
        nano_val_clear(rt->vm, &lv);
        rt->unhandled_sig = (sig != RXSIGNAL_NONE) ? sig : RXSIGNAL_CONVERSION_ERROR;
        return RXNF_HELPER_DEOPT;
    }

    switch (opcode) {
        case OP_DADD_REG_REG_DECIMAL:  mapped_op = OP_DADD_REG_REG_REG; break;
        case OP_DSUB_REG_REG_DECIMAL:  mapped_op = OP_DSUB_REG_REG_REG; break;
        case OP_DSUB_REG_DECIMAL_REG:  mapped_op = OP_DSUB_REG_REG_REG; lhs = &lv; rhs = raw_v1; break;
        case OP_DMULT_REG_REG_DECIMAL: mapped_op = OP_DMULT_REG_REG_REG; break;
        case OP_DDIV_REG_REG_DECIMAL:  mapped_op = OP_DDIV_REG_REG_REG; break;
        case OP_DDIV_REG_DECIMAL_REG:  mapped_op = OP_DDIV_REG_REG_REG; lhs = &lv; rhs = raw_v1; break;
        case OP_DIDIV_REG_REG_DECIMAL: mapped_op = OP_DIDIV_REG_REG_REG; break;
        case OP_DIDIV_REG_DECIMAL_REG: mapped_op = OP_DIDIV_REG_REG_REG; lhs = &lv; rhs = raw_v1; break;
        case OP_DMOD_REG_REG_DECIMAL:  mapped_op = OP_DMOD_REG_REG_REG; break;
        case OP_DMOD_REG_DECIMAL_REG:  mapped_op = OP_DMOD_REG_REG_REG; lhs = &lv; rhs = raw_v1; break;
        case OP_DPOW_REG_REG_DECIMAL:  mapped_op = OP_DPOW_REG_REG_REG; break;
        case OP_DPOW_REG_DECIMAL_REG:  mapped_op = OP_DPOW_REG_REG_REG; lhs = &lv; rhs = raw_v1; break;
        case OP_DEQ_REG_REG_DECIMAL:   mapped_op = OP_DEQ_REG_REG_REG; break;
        case OP_DNE_REG_REG_DECIMAL:   mapped_op = OP_DNE_REG_REG_REG; break;
        case OP_DGT_REG_REG_DECIMAL:   mapped_op = OP_DGT_REG_REG_REG; break;
        case OP_DGT_REG_DECIMAL_REG:   mapped_op = OP_DGT_REG_REG_REG; lhs = &lv; rhs = raw_v1; break;
        case OP_DGTE_REG_REG_DECIMAL:  mapped_op = OP_DGTE_REG_REG_REG; break;
        case OP_DGTE_REG_DECIMAL_REG:  mapped_op = OP_DGTE_REG_REG_REG; lhs = &lv; rhs = raw_v1; break;
        case OP_DLT_REG_REG_DECIMAL:   mapped_op = OP_DLT_REG_REG_REG; break;
        case OP_DLT_REG_DECIMAL_REG:   mapped_op = OP_DLT_REG_REG_REG; lhs = &lv; rhs = raw_v1; break;
        case OP_DLTE_REG_REG_DECIMAL:  mapped_op = OP_DLTE_REG_REG_REG; break;
        case OP_DLTE_REG_DECIMAL_REG:  mapped_op = OP_DLTE_REG_REG_REG; lhs = &lv; rhs = raw_v1; break;
        default:
            nano_val_clear(rt->vm, &lv);
            return RXNF_HELPER_DEOPT;
    }

    res = rxnano_forge_cb_dec_rrr(rt, proc_id, pc, mapped_op | (hflags << 24u),
                                  raw_v0, (void *)(uintptr_t)lhs, (void *)(uintptr_t)rhs);
    nano_val_clear(rt->vm, &lv);
    return res;
}

/* =========================================================================
 * Standalone .jtable Lookup & String/Integer Formatting Helpers
 * ========================================================================= */
static int forge_jtable_lookup(const unsigned char *blob, size_t blob_len,
                               const unsigned char *key, size_t key_len,
                               uint32_t *out_target) {
    unsigned char alg;
    uint16_t hdr_sz;
    uint32_t fixed_klen, case_cnt;
    if (!blob || blob_len < RX_JTABLE_HEADER_SIZE) return -1;
    alg        = blob[0];
    hdr_sz     = nano_read_le16(blob + 2u);
    fixed_klen = nano_read_le32(blob + 4u);
    case_cnt   = nano_read_le32(blob + 8u);
    if (fixed_klen != 0u && key_len != (size_t)fixed_klen) return 0;

    if (alg == RX_JTABLE_ALG_LINEAR) {
        uint32_t i;
        if (hdr_sz != RX_JTABLE_HEADER_SIZE ||
            (size_t)hdr_sz + (size_t)case_cnt * RX_JTABLE_LINEAR_ENTRY_SIZE > blob_len) return -1;
        for (i = 0u; i < case_cnt; i++) {
            size_t eo = (size_t)hdr_sz + (size_t)i * RX_JTABLE_LINEAR_ENTRY_SIZE;
            uint32_t koff = nano_read_le32(blob + eo);
            uint32_t klen = nano_read_le32(blob + eo + 4u);
            if ((uint64_t)koff + klen > blob_len) return -1;
            if ((size_t)klen == key_len && (klen == 0u || memcmp(blob + koff, key, key_len) == 0)) {
                *out_target = nano_read_le32(blob + eo + 8u);
                return 1;
            }
        }
        return 0;
    }
    if (alg == RX_JTABLE_ALG_OPENHASH) {
        uint32_t slot_cnt, hash, idx, step;
        if (hdr_sz != RX_JTABLE_OPEN_HEADER_SIZE || blob_len < 16u) return -1;
        slot_cnt = nano_read_le32(blob + 12u);
        if (slot_cnt == 0u || (slot_cnt & (slot_cnt - 1u)) != 0u ||
            (size_t)hdr_sz + (size_t)slot_cnt * RX_JTABLE_OPEN_SLOT_SIZE > blob_len) return -1;
        hash = rx_jtable_hash_bytes(key, key_len);
        idx = hash & (slot_cnt - 1u);
        for (step = 0u; step < slot_cnt; step++) {
            size_t so = (size_t)hdr_sz + (size_t)idx * RX_JTABLE_OPEN_SLOT_SIZE;
            uint32_t koff = nano_read_le32(blob + so + 4u);
            if (koff == RX_JTABLE_OPEN_EMPTY) return 0;
            if (nano_read_le32(blob + so) == hash) {
                uint32_t klen = nano_read_le32(blob + so + 8u);
                if ((uint64_t)koff + klen > blob_len) return -1;
                if ((size_t)klen == key_len && (klen == 0u || memcmp(blob + koff, key, key_len) == 0)) {
                    *out_target = nano_read_le32(blob + so + 12u);
                    return 1;
                }
            }
            idx = (idx + 1u) & (slot_cnt - 1u);
        }
        return 0;
    }
    if (alg == RX_JTABLE_ALG_ACPH) {
        uint32_t noff, depth = 0u;
        if (hdr_sz != RX_JTABLE_ACPH_HEADER_SIZE || blob_len < 16u) return -1;
        noff = nano_read_le32(blob + 12u);
        while (depth <= blob_len) {
            uint32_t pos, voff;
            uint8_t prime;
            uint16_t scnt, sym, sidx, stored_sym;
            unsigned char skind;
            if ((uint64_t)noff + RX_JTABLE_ACPH_NODE_SIZE > blob_len) return -1;
            pos   = nano_read_le32(blob + noff);
            scnt  = nano_read_le16(blob + noff + 4u);
            prime = blob[noff + 6u];
            if (scnt == 0u || scnt > RX_JTABLE_ACPH_SYMBOL_COUNT ||
                (scnt != RX_JTABLE_ACPH_SYMBOL_COUNT && prime == 0u) ||
                (uint64_t)noff + RX_JTABLE_ACPH_NODE_SIZE +
                (uint64_t)scnt * RX_JTABLE_ACPH_SLOT_SIZE > blob_len) return -1;
            sym = ((size_t)pos < key_len) ? (uint16_t)key[pos]
                                          : (uint16_t)RX_JTABLE_ACPH_END_SYMBOL;
            sidx = (uint16_t)rx_jtable_acph_hash(sym, prime, scnt);
            {
                size_t so = (size_t)noff + RX_JTABLE_ACPH_NODE_SIZE + (size_t)sidx * RX_JTABLE_ACPH_SLOT_SIZE;
                stored_sym = nano_read_le16(blob + so);
                skind = blob[so + 2u];
                voff = nano_read_le32(blob + so + 4u);
            }
            if (skind == RX_JTABLE_ACPH_SLOT_EMPTY) return 0;
            if (stored_sym > RX_JTABLE_ACPH_END_SYMBOL) return -1;
            if (stored_sym != sym) return 0;
            if (skind == RX_JTABLE_ACPH_SLOT_LEAF) {
                uint32_t koff, klen;
                if ((uint64_t)voff + RX_JTABLE_ACPH_LEAF_SIZE > blob_len) return -1;
                koff = nano_read_le32(blob + voff);
                klen = nano_read_le32(blob + voff + 4u);
                if ((uint64_t)koff + klen > blob_len) return -1;
                if ((size_t)klen == key_len && (klen == 0u || memcmp(blob + koff, key, key_len) == 0)) {
                    *out_target = nano_read_le32(blob + voff + 8u);
                    return 1;
                }
                return 0;
            }
            if (skind != RX_JTABLE_ACPH_SLOT_CHILD) return -1;
            noff = voff;
            depth++;
        }
        return -1;
    }
    return -1;
}

static int forge_parse_int64(const char *s, size_t len, int64_t *out) {
    size_t i = 0u;
    int neg = 0, digits = 0;
    uint64_t acc = 0u, lim;
    while (i < len && nano_is_space((unsigned char)s[i])) i++;
    if (i < len && (s[i] == '-' || s[i] == '+')) { neg = (s[i] == '-'); i++; }
    while (i < len && nano_is_space((unsigned char)s[i])) i++;
    lim = neg ? (UINT64_C(1) << 63u) : ((UINT64_C(1) << 63u) - 1u);
    while (i < len && s[i] >= '0' && s[i] <= '9') {
        uint64_t d = (uint64_t)(s[i] - '0');
        if (acc > (lim - d) / 10u) return -1;
        acc = acc * 10u + d;
        digits = 1;
        i++;
    }
    while (i < len && nano_is_space((unsigned char)s[i])) i++;
    if (!digits || i != len) return -1;
    *out = neg ? (int64_t)(UINT64_C(0) - acc) : (int64_t)acc;
    return 0;
}

static int forge_parse_double(const char *s, size_t len, double *out) {
    char buf[128];
    char *endp = NULL;
    size_t i = 0u, e = len;
    double d;
    while (i < e && nano_is_space((unsigned char)s[i])) i++;
    while (e > i && nano_is_space((unsigned char)s[e - 1u])) e--;
    if (e <= i || (e - i) >= sizeof(buf)) return -1;
    memcpy(buf, s + i, e - i);
    buf[e - i] = '\0';
    d = strtod(buf, &endp);
    if (!endp || *endp != '\0') return -1;
    *out = d;
    return 0;
}

static int forge_concat_bytes(rxnano_vm *vm, nano_value *dst,
                              const char *p1, size_t l1,
                              const char *p2, size_t l2, int space_sep, int comp_only) {
    size_t total = l1 + (space_sep ? 1u : 0u) + l2;
    char sbuf[256];
    char *buf = (total <= sizeof(sbuf)) ? sbuf : (char *)nano_alloc(vm, total);
    int rc;
    if (!buf) return RXNANO_ERR_NOMEM;
    if (l1) memcpy(buf, p1, l1);
    if (space_sep) buf[l1] = ' ';
    if (l2) memcpy(buf + l1 + (space_sep ? 1u : 0u), p2, l2);
    rc = comp_only ? nano_set_str_comp(vm, dst, buf, total)
                   : nano_set_str(vm, dst, buf, total);
    if (buf != sbuf) nano_free(vm, buf);
    return rc;
}

static void forge_say_val(rxnano_forge_rt *rt, const nano_value *v, int add_nl) {
    const char *p = "";
    size_t l = 0u;
    char numbuf[64];
    char *heap_dec = NULL;
    if (v) {
        if (v->kind == NANO_KIND_STR || v->kind == NANO_KIND_CSTR ||
            (v->kind == NANO_KIND_COMPOSITE && (v->u.comp->facets & NANO_FACET_STR))) {
            nano_get_str_view(v, &p, &l, NULL);
        } else if (v->kind == NANO_KIND_INT64) {
            nano_num_ctx nc;
            nano_value dv;
            forge_unpack_num_ctx(rt, &nc);
            nano_val_init(&dv);
            if (nano_dec_from_int64(rt->vm, &dv, v->u.i64, &nc) == RXNANO_OK &&
                nano_dec_to_str(rt->vm, &dv, &nc, numbuf, sizeof(numbuf), &heap_dec, &l) == RXNANO_OK) {
                p = heap_dec ? heap_dec : numbuf;
            }
            nano_val_clear(rt->vm, &dv);
        } else if (v->kind == NANO_KIND_FLOAT64) {
            int n = snprintf(numbuf, sizeof(numbuf), "%.15g", v->u.f64);
            p = numbuf;
            l = n > 0 ? (size_t)n : 0u;
        } else if (v->kind == NANO_KIND_DEC_INLINE || v->kind == NANO_KIND_DEC_HEAP) {
            nano_num_ctx nc;
            forge_unpack_num_ctx(rt, &nc);
            if (nano_dec_to_str(rt->vm, v, &nc, numbuf, sizeof(numbuf), &heap_dec, &l) == RXNANO_OK) {
                p = heap_dec ? heap_dec : numbuf;
            }
        }
    }
    if (l > 0u) forge_write_host(rt->vm, p, l, 0);
    if (add_nl) forge_write_host(rt->vm, "\n", 1u, 0);
    if (heap_dec) nano_free(rt->vm, heap_dec);
}

static const rxnano_forge_helper_site *forge_find_helper_site(
        const rxnano_forge_pkg *pkg, uint16_t mod_idx, uint32_t pc, uint32_t opcode) {
    uint32_t i;
    if (!pkg || !pkg->helper_sites) return NULL;
    if (pc < pkg->helper_site_count && pkg->helper_sites[pc].opcode == (uint16_t)opcode &&
        pkg->helper_sites[pc].mod_idx == mod_idx) {
        return &pkg->helper_sites[pc];
    }
    for (i = 0u; i < pkg->helper_site_count; i++) {
        const rxnano_forge_helper_site *hs = &pkg->helper_sites[i];
        if (hs->mod_idx == mod_idx && hs->pc == pc && hs->opcode == (uint16_t)opcode) {
            return hs;
        }
    }
    return NULL;
}

/* VFS open-file helpers matching rxnano_exec.c */
static int forge_vfs_alloc_fd(rxnano_vm *vm, void *fh) {
    uint16_t i;
    if (!fh) return 0;
    for (i = 0u; i < vm->cap_files; i++) {
        if (!vm->open_files[i]) {
            vm->open_files[i] = fh;
            return (int)i + 4;
        }
    }
    {
        uint16_t ncap = (uint16_t)(vm->cap_files ? vm->cap_files * 2u : 8u);
        void **nf = (void **)nano_realloc(vm, vm->open_files,
                                          (size_t)vm->cap_files * sizeof(void *),
                                          (size_t)ncap * sizeof(void *));
        if (!nf) return -1;
        memset(nf + vm->cap_files, 0, (size_t)(ncap - vm->cap_files) * sizeof(void *));
        vm->open_files = nf;
        i = vm->cap_files;
        vm->cap_files = ncap;
        vm->open_files[i] = fh;
        return (int)i + 4;
    }
}

static void *forge_vfs_get_fh(const rxnano_vm *vm, int64_t fd) {
    if (fd < 4 || (uint64_t)(fd - 4) >= (uint64_t)vm->cap_files) return NULL;
    return vm->open_files[fd - 4];
}

static uint32_t forge_cp_tolower(uint32_t cp) {
    if (cp >= 'A' && cp <= 'Z') return cp + 32u;
    if (cp >= 0x00C0u && cp <= 0x00DEu && cp != 0x00D7u) return cp + 32u;
    if (cp >= 0x0100u && cp <= 0x0136u && (cp & 1u) == 0u) return cp + 1u;
    if (cp >= 0x0139u && cp <= 0x0147u && (cp & 1u) == 1u) return cp + 1u;
    if (cp >= 0x014Au && cp <= 0x0176u && (cp & 1u) == 0u) return cp + 1u;
    if (cp == 0x0178u) return 0x00FFu;
    if (cp >= 0x0179u && cp <= 0x017Du && (cp & 1u) == 1u) return cp + 1u;
    if (cp >= 0x0391u && cp <= 0x03A9u && cp != 0x03A2u) return cp + 32u;
    if (cp == 0x0401u) return 0x0451u;
    if (cp >= 0x0410u && cp <= 0x042Fu) return cp + 32u;
    return cp;
}

static uint32_t forge_cp_toupper(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') return cp - 32u;
    if (cp >= 0x00E0u && cp <= 0x00FEu && cp != 0x00F7u) return cp - 32u;
    if (cp >= 0x0101u && cp <= 0x0137u && (cp & 1u) == 1u) return cp - 1u;
    if (cp >= 0x013Au && cp <= 0x0148u && (cp & 1u) == 0u) return cp - 1u;
    if (cp >= 0x014Bu && cp <= 0x0177u && (cp & 1u) == 1u) return cp - 1u;
    if (cp == 0x00FFu) return 0x0178u;
    if (cp >= 0x017Au && cp <= 0x017Eu && (cp & 1u) == 0u) return cp - 1u;
    if (cp >= 0x03B1u && cp <= 0x03C9u) return cp - 32u;
    if (cp == 0x0451u) return 0x0401u;
    if (cp >= 0x0430u && cp <= 0x044Fu) return cp - 32u;
    return cp;
}

static int forge_is_unicode_blank(uint32_t cp) {
    return cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' ||
           cp == '\v' || cp == '\f' || cp == 0x00A0u || cp == 0x1680u ||
           (cp >= 0x2000u && cp <= 0x200Au) || cp == 0x2028u ||
           cp == 0x2029u || cp == 0x202Fu || cp == 0x205Fu || cp == 0x3000u;
}

/* =========================================================================
 * Comprehensive Synchronous VM_HELPER Execution (Zero Bytecode Needed!)
 * ========================================================================= */
rxn_i32 rxnano_forge_cb_exec_helper(void *raw_rt, rxn_u32 proc_id, rxn_u32 site_or_pc,
                                    rxn_u32 packed_opcode, void *raw_v0, void *raw_v1,
                                    void *raw_v2, void *raw_v3, rxn_i64 imm) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    uint32_t hflags = packed_opcode >> 24u;
    uint32_t opcode = packed_opcode & 0x00ffffffu;
    int unboxed_r0;
    uint16_t mod_idx;
    const rxnano_forge_helper_site *hs;
    nano_value *v0, *v1, *v2, *v3;
    nano_value tmp_r0, tmp_imm;

    if (!rt || !rt->pkg || proc_id >= rt->proc_count) return RXNF_HELPER_DEOPT;
    if (packed_opcode == RXVM_AUTO_POLL_COMPACT) {
        return rxnano_forge_cb_poll(raw_rt, proc_id, site_or_pc);
    }

    unboxed_r0 = (hflags & 4u) != 0u;
    mod_idx = rt->pkg->procs[proc_id].mod_idx;
    hs = forge_find_helper_site(rt->pkg, mod_idx, site_or_pc, opcode);

    nano_val_init(&tmp_r0);
    nano_val_init(&tmp_imm);
    if (unboxed_r0) {
        tmp_r0.kind = NANO_KIND_INT64;
        tmp_r0.u.i64 = (int64_t)rt->helper_int_out;
        v0 = &tmp_r0;
    } else {
        v0 = (nano_value *)raw_v0;
    }
    v1 = (nano_value *)raw_v1;
    v2 = (nano_value *)raw_v2;
    v3 = (nano_value *)raw_v3;
    if (hflags & 2u) {
        tmp_imm.kind = NANO_KIND_INT64;
        tmp_imm.u.i64 = (int64_t)imm;
        v2 = &tmp_imm;
    }

#define HELPER_WRITE_INT(iv_) do { \
    int64_t _wi = (int64_t)(iv_); \
    if (unboxed_r0) { rt->helper_int_out = (rxn_i64)_wi; } \
    else { if (!v0) return RXNF_HELPER_DEOPT; nano_set_int(rt->vm, v0, _wi); } \
} while (0)

    switch (opcode) {
        case OP_LOAD_REG_STRING:
            if (!v0 || !hs) return RXNF_HELPER_DEOPT;
            nano_set_cstr(rt->vm, v0, hs->s1 ? hs->s1 : "", (uint32_t)hs->c1, (int)hs->c2);
            return 0;

        case OP_LOAD_REG_BINARY:
            if (!v0 || !hs) return RXNF_HELPER_DEOPT;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_bin(rt->vm, v0, hs->s1 ? hs->s1 : "", (size_t)hs->c1) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;

        case OP_SCOPY_REG_REG:
            rxnano_forge_cb_scopy_reg(rt, v0, v1);
            return 0;

        case OP_BCOPY_REG_REG: {
            const unsigned char *bp;
            size_t bl;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v1, &bp, &bl);
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_bin(rt->vm, v0, bp, bl) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }

        case OP_COPY_REG_REG:
            rxnano_forge_cb_copy_reg(rt, proc_id, v0, v1);
            return 0;

        case OP_MOVE_REG_REG:
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            nano_val_move(rt->vm, v0, v1);
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return 0;

        case OP_NULL_REG:
        case OP_BCLEAR_REG:
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            nano_val_reset_whole(rt->vm, v0);
            return 0;

        case OP_SETFLAGS_REG_INT:
        case OP_SETFLAGS_REG_REG_INT:
            rt->vm->heap_handles_used = 1u;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HANDLE);
            return 0;

        case OP_REFEXPIRE_REG:
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            nano_ref_expire_storage(rt->vm, v0);
            return 0;

        case OP_REFMAKE_REG_REG: {
            nano_ref_cell *rcell;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            rcell = (nano_ref_cell *)nano_zalloc(rt->vm, sizeof(nano_ref_cell));
            if (!rcell) return RXNF_HELPER_DEOPT;
            rcell->target = v1;
            rcell->refcount = 1u;
            rcell->valid = 1u;
            rcell->owner_kind = NANO_REF_ATTR;
            if (rt->proc_depth && rt->warm_frames && rt->proc_depth[proc_id] > 0u &&
                rt->warm_frames[proc_id]) {
                rxnano_forge_wf *wf = rt->warm_frames[proc_id][rt->proc_depth[proc_id] - 1u];
                if (wf && wf->owned &&
                    (nano_value *)v1 >= (nano_value *)wf->owned &&
                    (nano_value *)v1 < (nano_value *)wf->owned + wf->owned_cnt) {
                    rcell->owner = wf;
                    rcell->owner_kind = NANO_REF_LOCAL;
                    wf->ref_flags |= RXNF_WF_DIRTY_REF;
                }
            }
            rcell->next_active = rt->vm->active_refs;
            rt->vm->active_refs = rcell;
            v1->status |= NANO_PRIV_HAS_REF;
            nano_val_reset_whole(rt->vm, v0);
            v0->kind = NANO_KIND_REF;
            v0->u.ref = rcell;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return 0;
        }

        /* --- SAY / SAYX --- */
        case OP_SAY_REG:
            forge_say_val(rt, v0, 1);
            return 0;
        case OP_SAYX_REG:
            forge_say_val(rt, v0, 0);
            return 0;
        case OP_SAY_STRING:
        case OP_SAYX_STRING:
            if (!hs) return RXNF_HELPER_DEOPT;
            if (hs->c1 > 0 && hs->s1) forge_write_host(rt->vm, hs->s1, (size_t)hs->c1, 0);
            if (opcode == OP_SAY_STRING) forge_write_host(rt->vm, "\n", 1u, 0);
            return 0;
        case OP_SAY_INT: {
            nano_value tv;
            nano_val_init(&tv);
            tv.kind = NANO_KIND_INT64;
            tv.u.i64 = hs ? hs->c1 : imm;
            forge_say_val(rt, &tv, 1);
            return 0;
        }
        case OP_SAY_CHAR: {
            char ubuf[4];
            size_t ul = nano_utf8_encode_cp((uint32_t)(hs ? hs->c1 : imm), ubuf);
            forge_write_host(rt->vm, ubuf, ul, 0);
            forge_write_host(rt->vm, "\n", 1u, 0);
            return 0;
        }

        /* --- String Comparisons --- */
        case OP_SEQ_REG_REG_REG:
        case OP_SNE_REG_REG_REG:
        case OP_SLT_REG_REG_REG:
        case OP_SLTE_REG_REG_REG:
        case OP_SGT_REG_REG_REG:
        case OP_SGTE_REG_REG_REG: {
            const char *p1, *p2;
            size_t l1, l2, ml;
            int mc, res;
            if (!v1 || !v2) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &p1, &l1, NULL);
            nano_get_str_view(v2, &p2, &l2, NULL);
            ml = l1 < l2 ? l1 : l2;
            mc = ml ? memcmp(p1, p2, ml) : 0;
            if (mc == 0) mc = (l1 < l2) ? -1 : (l1 > l2 ? 1 : 0);
            res = (opcode == OP_SEQ_REG_REG_REG) ? (mc == 0)
                : (opcode == OP_SNE_REG_REG_REG) ? (mc != 0)
                : (opcode == OP_SLT_REG_REG_REG) ? (mc < 0)
                : (opcode == OP_SLTE_REG_REG_REG) ? (mc <= 0)
                : (opcode == OP_SGT_REG_REG_REG) ? (mc > 0) : (mc >= 0);
            HELPER_WRITE_INT(res);
            return 0;
        }

        case OP_REQ_REG_REG_REG:
        case OP_RNE_REG_REG_REG:
        case OP_RLT_REG_REG_REG:
        case OP_RLTE_REG_REG_REG:
        case OP_RGT_REG_REG_REG:
        case OP_RGTE_REG_REG_REG:
        case OP_RSEQ_REG_REG_REG: {
            nano_num_ctx nc;
            int cmp = 0, res;
            if (!v1 || !v2) return RXNF_HELPER_DEOPT;
            forge_unpack_num_ctx(rt, &nc);
            if (nano_rexx_loose_compare(rt->vm, v1, v2, &nc, &cmp) != RXNANO_OK)
                return RXNF_HELPER_DEOPT;
            res = (opcode == OP_REQ_REG_REG_REG || opcode == OP_RSEQ_REG_REG_REG) ? (cmp == 0)
                : (opcode == OP_RNE_REG_REG_REG) ? (cmp != 0)
                : (opcode == OP_RLT_REG_REG_REG) ? (cmp < 0)
                : (opcode == OP_RLTE_REG_REG_REG) ? (cmp <= 0)
                : (opcode == OP_RGT_REG_REG_REG) ? (cmp > 0) : (cmp >= 0);
            HELPER_WRITE_INT(res);
            return 0;
        }

        /* --- String Concatenation & Append --- */
        case OP_CONCAT_REG_REG_REG:
        case OP_SCONCAT_REG_REG_REG: {
            const char *p1, *p2;
            size_t l1, l2;
            if (!v0 || !v1 || !v2) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &p1, &l1, NULL);
            nano_get_str_view(v2, &p2, &l2, NULL);
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return forge_concat_bytes(rt->vm, v0, p1, l1, p2, l2,
                                      opcode == OP_SCONCAT_REG_REG_REG, 0) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_CONCAT_REG_REG_STRING:
        case OP_SCONCAT_REG_REG_STRING: {
            const char *p1;
            size_t l1;
            if (!v0 || !v1 || !hs) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &p1, &l1, NULL);
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return forge_concat_bytes(rt->vm, v0, p1, l1, hs->s1 ? hs->s1 : "", (size_t)hs->c1,
                                      opcode == OP_SCONCAT_REG_REG_STRING, 0) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_CONCAT_REG_STRING_REG:
        case OP_SCONCAT_REG_STRING_REG: {
            const char *p2;
            size_t l2;
            if (!v0 || !v1 || !hs) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &p2, &l2, NULL);
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return forge_concat_bytes(rt->vm, v0, hs->s1 ? hs->s1 : "", (size_t)hs->c1, p2, l2,
                                      opcode == OP_SCONCAT_REG_STRING_REG, 0) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_APPEND_REG_REG:
        case OP_SAPPEND_REG_REG: {
            const char *p1, *p2;
            size_t l1, l2;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            nano_get_str_view(v0, &p1, &l1, NULL);
            nano_get_str_view(v1, &p2, &l2, NULL);
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return forge_concat_bytes(rt->vm, v0, p1, l1, p2, l2,
                                      opcode == OP_SAPPEND_REG_REG, 1) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_APPENDCHAR_REG_REG: {
            const char *p1;
            size_t l1, ul;
            char ubuf[4];
            int64_t cp;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            cp = nano_get_int(v1);
            if (cp < 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            ul = nano_utf8_encode_cp((uint32_t)cp, ubuf);
            nano_get_str_view(v0, &p1, &l1, NULL);
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return forge_concat_bytes(rt->vm, v0, p1, l1, ubuf, ul, 0, 1) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_CONCCHAR_REG_REG_REG: {
            const char *p1, *p2;
            size_t l1, l2, chars = 0u, bpos;
            int64_t idx;
            if (!v0 || !v1 || (!v2 && !(hflags & 2u))) return RXNF_HELPER_DEOPT;
            idx = (hflags & 2u) ? (int64_t)imm : nano_get_int(v2);
            if (!nano_utf8_val_chars(rt->vm, v1, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            if (idx < 0 || (uint64_t)idx >= (uint64_t)chars) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            nano_get_str_view(v1, &p2, &l2, NULL);
            bpos = nano_utf8_val_char_to_byte(rt->vm, v1, (size_t)idx);
            {
                size_t next_b = bpos;
                (void)nano_utf8_decode_at(p2, l2, &next_b);
                nano_get_str_view(v0, &p1, &l1, NULL);
                rt->global_epoch++;
                forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
                return forge_concat_bytes(rt->vm, v0, p1, l1, p2 + bpos, next_b - bpos, 0, 1) == RXNANO_OK
                       ? 0 : RXNF_HELPER_DEOPT;
            }
        }

        /* --- Cursor-Cached UTF-8 String Indexing & Slicing --- */
        case OP_STRLEN_REG_REG: {
            size_t chars = 0u;
            const nano_value *src = v1 ? v1 : v0;
            if (!src || !nano_utf8_val_chars(rt->vm, src, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            if (v1) {
                HELPER_WRITE_INT((int64_t)chars);
                return 0;
            }
            return chars <= (size_t)INT32_MAX ? (rxn_i32)chars : 0;
        }
        case OP_STRCHAR_REG_REG_REG:
        case OP_HEXCHAR_REG_REG_REG: {
            size_t chars = 0u, bpos, bl;
            const char *sp;
            int64_t idx;
            uint32_t cp;
            if (!v1 || (!v2 && !(hflags & 2u))) return RXNF_HELPER_DEOPT;
            idx = (hflags & 2u) ? (int64_t)imm : nano_get_int(v2);
            if (!nano_utf8_val_chars(rt->vm, v1, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            if (idx < 0 || (uint64_t)idx >= (uint64_t)chars) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            nano_get_str_view(v1, &sp, &bl, NULL);
            bpos = nano_utf8_val_char_to_byte(rt->vm, v1, (size_t)idx);
            cp = nano_utf8_decode_at(sp, bl, &bpos);
            if (opcode == OP_STRCHAR_REG_REG_REG) {
                HELPER_WRITE_INT((int64_t)cp);
                return 0;
            }
            {
                char hbuf[16];
                int n = snprintf(hbuf, sizeof(hbuf), "%X", (unsigned int)cp);
                if (!v0) return RXNF_HELPER_DEOPT;
                forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
                return nano_set_str(rt->vm, v0, hbuf, n > 0 ? (size_t)n : 0u) == RXNANO_OK
                       ? 0 : RXNF_HELPER_DEOPT;
            }
        }
        case OP_SUBSTRING_REG_REG_REG_REG: {
            size_t chars = 0u, bl, b0, b1;
            const char *sp;
            int64_t pos0, cnt;
            if (!v0 || !v1 || !v2 || !v3) return RXNF_HELPER_DEOPT;
            pos0 = nano_get_int(v2);
            cnt  = nano_get_int(v3);
            if (!nano_utf8_val_chars(rt->vm, v1, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            if (pos0 < 0 || cnt < 0 || (uint64_t)pos0 > (uint64_t)chars) {
                forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
                return nano_set_str(rt->vm, v0, "", 0u) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
            }
            if ((uint64_t)cnt > (uint64_t)chars - (uint64_t)pos0) {
                cnt = (int64_t)(chars - (size_t)pos0);
            }
            nano_get_str_view(v1, &sp, &bl, NULL);
            b0 = nano_utf8_val_char_to_byte(rt->vm, v1, (size_t)pos0);
            b1 = nano_utf8_val_char_to_byte(rt->vm, v1, (size_t)pos0 + (size_t)cnt);
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str(rt->vm, v0, sp + b0, b1 - b0) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_SUBSTCUT_REG_REG: {
            size_t chars = 0u, bl, b0;
            const char *sp;
            int64_t cut;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            cut = nano_get_int(v1);
            if (!nano_utf8_val_chars(rt->vm, v0, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            if (cut <= 0) cut = 0;
            if ((uint64_t)cut > (uint64_t)chars) cut = (int64_t)chars;
            nano_get_str_view(v0, &sp, &bl, NULL);
            b0 = nano_utf8_val_char_to_byte(rt->vm, v0, (size_t)cut);
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str_comp(rt->vm, v0, sp, b0) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_TRUNC_REG_REG_REG: {
            size_t chars = 0u, bl, b0;
            const char *sp;
            int64_t off;
            if (!v0 || !v1 || (!v2 && !(hflags & 2u))) return RXNF_HELPER_DEOPT;
            off = (hflags & 2u) ? (int64_t)imm : nano_get_int(v2);
            if (!nano_utf8_val_chars(rt->vm, v1, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            if (off < 0 || (uint64_t)off >= (uint64_t)chars) {
                forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
                return nano_set_str(rt->vm, v0, "", 0u) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
            }
            nano_get_str_view(v1, &sp, &bl, NULL);
            b0 = nano_utf8_val_char_to_byte(rt->vm, v1, (size_t)off);
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str(rt->vm, v0, sp + b0, bl - b0) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_STRPOS_REG_REG_REG: {
            const char *np, *hp;
            size_t nl, hl, hchars = 0u, start_c, start_b, i;
            int64_t pos_io;
            if (!v0 || !v1 || !v2) return RXNF_HELPER_DEOPT;
            pos_io = nano_get_int(v0);
            if (!nano_utf8_val_chars(rt->vm, v2, &hchars) ||
                !nano_utf8_val_chars(rt->vm, v1, NULL)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            nano_get_str_view(v1, &np, &nl, NULL);
            nano_get_str_view(v2, &hp, &hl, NULL);
            if (nl > hl || pos_io <= 0 || (uint64_t)(pos_io - 1) >= (uint64_t)hchars) {
                HELPER_WRITE_INT(0);
                return 0;
            }
            if (nl == 0u) {
                HELPER_WRITE_INT(pos_io);
                return 0;
            }
            start_c = (size_t)(pos_io - 1);
            start_b = nano_utf8_val_char_to_byte(rt->vm, v2, start_c);
            for (i = start_b; i + nl <= hl; i++) {
                if (memcmp(hp + i, np, nl) == 0) {
                    size_t cidx = nano_utf8_val_byte_to_char(rt->vm, v2, i);
                    HELPER_WRITE_INT((int64_t)cidx + 1);
                    return 0;
                }
            }
            HELPER_WRITE_INT(0);
            return 0;
        }
        case OP_POSCHAR_REG_REG_REG: {
            const char *sp;
            size_t bl, bpos = 0u, cidx = 0u;
            int64_t tcp = (hflags & 2u) ? (int64_t)imm : (v2 ? nano_get_int(v2) : -1);
            int64_t found = -1;
            if (!v1) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &sp, &bl, NULL);
            while (bpos < bl) {
                uint32_t cp = nano_utf8_decode_at(sp, bl, &bpos);
                if ((int64_t)cp == tcp) { found = (int64_t)cidx; break; }
                cidx++;
            }
            HELPER_WRITE_INT(found);
            return 0;
        }
        case OP_PADSTR_REG_REG_REG: {
            int64_t cnt = (hflags & 2u) ? (int64_t)imm : (v2 ? nano_get_int(v2) : 0);
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            if (cnt > 0) {
                char cpb[4], *buf;
                size_t clen = nano_utf8_encode_cp((uint32_t)nano_get_int(v1), cpb);
                const char *s1;
                size_t l1, i;
                int rc;
                if (clen == 0u) {
                    rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                    return RXNF_HELPER_DEOPT;
                }
                nano_get_str_view(v0, &s1, &l1, NULL);
                buf = (char *)nano_alloc(rt->vm, l1 + (size_t)cnt * clen + 1u);
                if (!buf) return RXNF_HELPER_DEOPT;
                if (l1) memcpy(buf, s1, l1);
                for (i = 0u; i < (size_t)cnt; i++) memcpy(buf + l1 + i * clen, cpb, clen);
                rt->global_epoch++;
                forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
                rc = nano_set_str_comp(rt->vm, v0, buf, l1 + (size_t)cnt * clen);
                nano_free(rt->vm, buf);
                if (rc != RXNANO_OK) return RXNF_HELPER_DEOPT;
            }
            return 0;
        }
        case OP_FNDBLNK_REG_REG_REG:
        case OP_FNDNBLNK_REG_REG_REG: {
            const char *sp;
            size_t bl, chars = 0u, bpos, cidx;
            int64_t start0, found;
            int want_blank = (opcode == OP_FNDBLNK_REG_REG_REG);
            if (!v1 || (!v2 && !(hflags & 2u))) return RXNF_HELPER_DEOPT;
            start0 = (hflags & 2u) ? (int64_t)imm : nano_get_int(v2);
            if (!nano_utf8_val_chars(rt->vm, v1, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            nano_get_str_view(v1, &sp, &bl, NULL);
            found = (chars == 0u) ? -1 : -(int64_t)chars;
            if (start0 >= 0) {
                if ((uint64_t)start0 < (uint64_t)chars) {
                    cidx = (size_t)start0;
                    bpos = nano_utf8_val_char_to_byte(rt->vm, v1, cidx);
                    while (bpos < bl) {
                        uint32_t cp = nano_utf8_decode_at(sp, bl, &bpos);
                        if (forge_is_unicode_blank(cp) == want_blank) { found = (int64_t)cidx; break; }
                        cidx++;
                    }
                }
            } else {
                int64_t cur = (start0 == (-INT64_C(9223372036854775807) - 1))
                              ? (int64_t)chars - 1 : -start0;
                if (cur >= (int64_t)chars) cur = (int64_t)chars - 1;
                found = -1;
                for (; cur >= 0; cur--) {
                    size_t bp = nano_utf8_val_char_to_byte(rt->vm, v1, (size_t)cur);
                    uint32_t cp = nano_utf8_decode_at(sp, bl, &bp);
                    if (forge_is_unicode_blank(cp) == want_blank) { found = cur; break; }
                }
            }
            HELPER_WRITE_INT(found);
            return 0;
        }
        case OP_STRUPPER_REG_REG:
        case OP_STRLOWER_REG_REG: {
            const char *sp;
            size_t bl, chars = 0u, bpos = 0u, out_len = 0u;
            char sbuf[256];
            char *buf;
            int rc;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &sp, &bl, NULL);
            if (!nano_utf8_validate(sp, bl, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            buf = (bl * 2u + 4u <= sizeof(sbuf))
                  ? sbuf : (char *)nano_alloc(rt->vm, bl * 2u + 4u);
            if (!buf) return RXNF_HELPER_DEOPT;
            while (bpos < bl) {
                uint32_t cp = nano_utf8_decode_at(sp, bl, &bpos);
                uint32_t mp = (opcode == OP_STRLOWER_REG_REG)
                              ? forge_cp_tolower(cp) : forge_cp_toupper(cp);
                out_len += nano_utf8_encode_cp(mp, buf + out_len);
            }
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_str(rt->vm, v0, buf, out_len);
            if (buf != sbuf) nano_free(rt->vm, buf);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }

        /* --- Primitive Conversions --- */
        case OP_ITOS_REG: {
            nano_num_ctx nc;
            nano_value dv;
            char sbuf[64];
            char *hbuf = NULL;
            size_t slen = 0u;
            int rc;
            if (!v0) return RXNF_HELPER_DEOPT;
            forge_unpack_num_ctx(rt, &nc);
            nano_val_init(&dv);
            rc = nano_dec_from_int64(rt->vm, &dv, nano_get_int(v0), &nc);
            if (rc == RXNANO_OK)
                rc = nano_dec_to_str(rt->vm, &dv, &nc, sbuf, sizeof(sbuf), &hbuf, &slen);
            nano_val_clear(rt->vm, &dv);
            if (rc != RXNANO_OK) return RXNF_HELPER_DEOPT;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_str_comp(rt->vm, v0, hbuf ? hbuf : sbuf, slen);
            if (hbuf) nano_free(rt->vm, hbuf);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_BTOS_REG:
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str_comp(rt->vm, v0, nano_get_int(v0) ? "1" : "0", 1u) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        case OP_FTOS_REG: {
            char fbuf[64];
            int n;
            if (!v0) return RXNF_HELPER_DEOPT;
            n = snprintf(fbuf, sizeof(fbuf), "%.15g", nano_get_float(v0));
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str_comp(rt->vm, v0, fbuf, n > 0 ? (size_t)n : 0u) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_STOI_REG_REG: {
            const char *sp;
            size_t sl;
            int64_t iv = 0;
            if (!v1) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &sp, &sl, NULL);
            if (forge_parse_int64(sp, sl, &iv) != 0) {
                nano_num_ctx nc;
                nano_value dv;
                int dsig = 0;
                forge_unpack_num_ctx(rt, &nc);
                nano_val_init(&dv);
                if (nano_dec_from_cstr_ex(rt->vm, &dv, sp, sl, &nc, 0, 0, &dsig) != RXNANO_OK || dsig ||
                    nano_dec_to_int64(rt->vm, &dv, &nc, &iv, &dsig) != RXNANO_OK || dsig) {
                    nano_val_clear(rt->vm, &dv);
                    rt->unhandled_sig = RXSIGNAL_CONVERSION_ERROR;
                    return RXNF_HELPER_DEOPT;
                }
                nano_val_clear(rt->vm, &dv);
            }
            if (unboxed_r0) { rt->helper_int_out = (rxn_i64)iv; return 0; }
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            nano_set_int(rt->vm, v0, iv);
            return 0;
        }
        case OP_BTOS_REG_REG: {
            int64_t iv;
            if (!v0 || (!(hflags & 1u) && !v1)) return RXNF_HELPER_DEOPT;
            iv = (hflags & 1u) ? (int64_t)imm : nano_get_int(v1);
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str(rt->vm, v0, iv ? "1" : "0", 1u) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_ITOS_REG_REG: {
            nano_num_ctx nc;
            nano_value dv;
            char sbuf[64];
            char *hbuf = NULL;
            size_t slen = 0u;
            int64_t iv;
            int rc;
            if (!v0 || (!(hflags & 1u) && !v1)) return RXNF_HELPER_DEOPT;
            iv = (hflags & 1u) ? (int64_t)imm : nano_get_int(v1);
            forge_unpack_num_ctx(rt, &nc);
            nano_val_init(&dv);
            rc = nano_dec_from_int64_ex(rt->vm, &dv, iv, &nc, 0);
            if (rc == RXNANO_OK)
                rc = nano_dec_to_str(rt->vm, &dv, &nc, sbuf, sizeof(sbuf), &hbuf, &slen);
            nano_val_clear(rt->vm, &dv);
            if (rc != RXNANO_OK) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_str(rt->vm, v0, hbuf ? hbuf : sbuf, slen);
            if (hbuf) nano_free(rt->vm, hbuf);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_FTOS_REG_REG: {
            nano_num_ctx nc;
            nano_value dv;
            char sbuf[80];
            char *hbuf = NULL;
            size_t slen = 0u;
            double fv = 0.0;
            int rc;
            if (!v0 || (!(hflags & 1u) && !v1)) return RXNF_HELPER_DEOPT;
            if (hflags & 1u) memcpy(&fv, &imm, sizeof(double));
            else fv = nano_get_float(v1);
            forge_unpack_num_ctx(rt, &nc);
            nano_val_init(&dv);
            rc = nano_dec_from_double_ex(rt->vm, &dv, fv, &nc, 0);
            if (rc == RXNANO_OK)
                rc = nano_dec_to_str(rt->vm, &dv, &nc, sbuf, sizeof(sbuf), &hbuf, &slen);
            nano_val_clear(rt->vm, &dv);
            if (rc != RXNANO_OK) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_str(rt->vm, v0, hbuf ? hbuf : sbuf, slen);
            if (hbuf) nano_free(rt->vm, hbuf);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_STOB_REG_REG: {
            const char *sp;
            size_t sl;
            int64_t bv;
            if (!v1) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &sp, &sl, NULL);
            bv = (sl == 1u && sp[0] == '1') ? 1 : 0;
            if (unboxed_r0) { rt->helper_int_out = (rxn_i64)bv; return 0; }
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            nano_set_int(rt->vm, v0, bv);
            return 0;
        }
        case OP_STOF_REG_REG: {
            const char *sp;
            size_t sl;
            double dv = 0.0;
            if (!v1) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &sp, &sl, NULL);
            if (forge_parse_double(sp, sl, &dv) != 0) {
                rt->unhandled_sig = RXSIGNAL_CONVERSION_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            if (unboxed_r0) {
                rxn_i64 fbits = 0;
                memcpy(&fbits, &dv, sizeof(fbits));
                rt->helper_int_out = fbits;
                return 0;
            }
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            nano_set_float(rt->vm, v0, dv);
            return 0;
        }
        case OP_STOBIN_REG_REG: {
            const char *sp;
            size_t sl;
            char *tmp;
            int rc;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &sp, &sl, NULL);
            tmp = nano_strdup_len(rt->vm, sp, sl);
            if (!tmp) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_bin(rt->vm, v0, tmp, sl);
            nano_free(rt->vm, tmp);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_BINTOS_REG_REG: {
            const unsigned char *bp;
            size_t bl, chars = 0u;
            char *tmp;
            int rc;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v1, &bp, &bl);
            if (!nano_utf8_validate((const char *)bp, bl, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            tmp = nano_strdup_len(rt->vm, (const char *)bp, bl);
            if (!tmp) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_str(rt->vm, v0, tmp, bl);
            nano_free(rt->vm, tmp);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_BTOD_REG_REG:
        case OP_ITOD_REG_REG: {
            nano_num_ctx nc;
            int64_t iv;
            if (!v0 || (!(hflags & 1u) && !v1)) return RXNF_HELPER_DEOPT;
            iv = (hflags & 1u) ? (int64_t)imm : nano_get_int(v1);
            if (opcode == OP_BTOD_REG_REG) iv = iv ? 1 : 0;
            forge_unpack_num_ctx(rt, &nc);
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_dec_from_int64_ex(rt->vm, v0, iv, &nc, 0) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_FTOD_REG_REG: {
            nano_num_ctx nc;
            double fv = 0.0;
            if (!v0 || (!(hflags & 1u) && !v1)) return RXNF_HELPER_DEOPT;
            if (hflags & 1u) memcpy(&fv, &imm, sizeof(double));
            else fv = nano_get_float(v1);
            forge_unpack_num_ctx(rt, &nc);
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_dec_from_double_ex(rt->vm, v0, fv, &nc, 0) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_STOD_REG_REG: {
            const char *sp;
            size_t sl;
            nano_num_ctx nc;
            nano_value tmp;
            int sig = RXSIGNAL_NONE;
            int rc;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            forge_unpack_num_ctx(rt, &nc);
            nano_val_init(&tmp);
            nano_get_str_view(v1, &sp, &sl, NULL);
            rc = nano_dec_from_cstr_ex(rt->vm, &tmp, sp, sl, &nc, 1, 0, &sig);
            if (rc != RXNANO_OK) { nano_val_clear(rt->vm, &tmp); return RXNF_HELPER_DEOPT; }
            if (sig != RXSIGNAL_NONE) {
                nano_val_clear(rt->vm, &tmp);
                rt->unhandled_sig = sig;
                return RXNF_HELPER_DEOPT;
            }
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_val_copy(rt->vm, v0, &tmp);
            nano_val_clear(rt->vm, &tmp);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_DTOS_REG_REG: {
            nano_num_ctx nc;
            char sbuf[128];
            char *hbuf = NULL;
            size_t slen = 0u;
            int rc;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            forge_unpack_num_ctx(rt, &nc);
            rc = nano_dec_to_str(rt->vm, v1, &nc, sbuf, sizeof(sbuf), &hbuf, &slen);
            if (rc != RXNANO_OK) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_str(rt->vm, v0, hbuf ? hbuf : sbuf, slen);
            if (hbuf) nano_free(rt->vm, hbuf);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_DTOI_REG_REG: {
            nano_num_ctx nc;
            int64_t iv = 0;
            int sig = RXSIGNAL_NONE;
            if (!v1) return RXNF_HELPER_DEOPT;
            forge_unpack_num_ctx(rt, &nc);
            if (nano_dec_to_int64(rt->vm, v1, &nc, &iv, &sig) != RXNANO_OK)
                return RXNF_HELPER_DEOPT;
            if (sig != RXSIGNAL_NONE) {
                rt->unhandled_sig = sig;
                return RXNF_HELPER_DEOPT;
            }
            if (unboxed_r0) { rt->helper_int_out = (rxn_i64)iv; return 0; }
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            nano_set_int(rt->vm, v0, iv);
            return 0;
        }
        case OP_DTOB_REG_REG: {
            nano_num_ctx nc;
            nano_value z;
            int cmp = 0, sig = RXSIGNAL_NONE;
            int64_t bv;
            if (!v1) return RXNF_HELPER_DEOPT;
            forge_unpack_num_ctx(rt, &nc);
            nano_val_init(&z);
            z.kind = NANO_KIND_DEC_INLINE;
            z.dec_meta = 1u;
            if (nano_dec_compare(rt->vm, v1, &z, &nc, &cmp, &sig) != RXNANO_OK)
                return RXNF_HELPER_DEOPT;
            if (sig != RXSIGNAL_NONE) {
                rt->unhandled_sig = sig;
                return RXNF_HELPER_DEOPT;
            }
            bv = (cmp != 0) ? 1 : 0;
            if (unboxed_r0) { rt->helper_int_out = (rxn_i64)bv; return 0; }
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            nano_set_int(rt->vm, v0, bv);
            return 0;
        }
        case OP_DTOF_REG_REG: {
            double dv = 0.0;
            int sig = RXSIGNAL_NONE;
            if (!v1) return RXNF_HELPER_DEOPT;
            if (nano_dec_to_double(rt->vm, v1, &dv, &sig) != RXNANO_OK)
                return RXNF_HELPER_DEOPT;
            if (sig != RXSIGNAL_NONE) {
                rt->unhandled_sig = sig;
                return RXNF_HELPER_DEOPT;
            }
            if (unboxed_r0) {
                rxn_i64 fbits = 0;
                memcpy(&fbits, &dv, sizeof(fbits));
                rt->helper_int_out = fbits;
                return 0;
            }
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            nano_set_float(rt->vm, v0, dv);
            return 0;
        }
        case OP_STOI_REG: {
            const char *sp;
            size_t sl;
            int64_t iv = 0;
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v0, &sp, &sl, NULL);
            if (forge_parse_int64(sp, sl, &iv) != 0) {
                rt->unhandled_sig = RXSIGNAL_CONVERSION_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_int_comp(rt->vm, v0, iv) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_STOF_REG: {
            const char *sp;
            size_t sl;
            double dv = 0.0;
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v0, &sp, &sl, NULL);
            if (forge_parse_double(sp, sl, &dv) != 0) {
                rt->unhandled_sig = RXSIGNAL_CONVERSION_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_float_comp(rt->vm, v0, dv) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_STOB_REG: {
            const char *sp;
            size_t sl;
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v0, &sp, &sl, NULL);
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_int_comp(rt->vm, v0, (sl == 1u && sp[0] == '1') ? 1 : 0) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_FEXTR_REG_REG_REG: {
            nano_num_ctx nc;
            nano_value dv;
            int dsig = 0;
            if (!v0 || !v1 || !v2) return RXNF_HELPER_DEOPT;
            forge_unpack_num_ctx(rt, &nc);
            nano_val_init(&dv);
            if (nano_dec_from_double(rt->vm, &dv, nano_get_float(v2), &nc) != RXNANO_OK)
                return RXNF_HELPER_DEOPT;
            if (nano_dec_extract(rt->vm, v0, v1, &dv, &nc, &dsig) != RXNANO_OK) {
                nano_val_clear(rt->vm, &dv);
                return RXNF_HELPER_DEOPT;
            }
            nano_val_clear(rt->vm, &dv);
            if (dsig) {
                rt->unhandled_sig = dsig;
                return RXNF_HELPER_DEOPT;
            }
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return 0;
        }
        case OP_STOBIN_REG: {
            const char *sp;
            size_t sl;
            char *tmp;
            int rc;
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v0, &sp, &sl, NULL);
            tmp = nano_strdup_len(rt->vm, sp, sl);
            if (!tmp) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_bin(rt->vm, v0, tmp, sl);
            nano_free(rt->vm, tmp);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_BINTOS_REG: {
            const unsigned char *bp;
            size_t bl, chars = 0u;
            char *tmp;
            int rc;
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v0, &bp, &bl);
            if (!nano_utf8_validate((const char *)bp, bl, &chars)) {
                rt->unhandled_sig = RXSIGNAL_UNICODE_ERROR;
                return RXNF_HELPER_DEOPT;
            }
            tmp = nano_strdup_len(rt->vm, (const char *)bp, bl);
            if (!tmp) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_str_comp(rt->vm, v0, tmp, bl);
            nano_free(rt->vm, tmp);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }

        /* --- Object Attributes --- */
        case OP_SETATTRS_REG_INT:
        case OP_SETATTRS_REG_INT_INT:
        case OP_SETATTRS_REG_REG:
        case OP_SETATTRS_REG_REG_INT: {
            rxn_i64 cnt = 0;
            if (!v0) return RXNF_HELPER_DEOPT;
            if (hflags & 16u) {
                cnt = imm;
            } else if (opcode == OP_SETATTRS_REG_INT) {
                cnt = hs ? hs->c1 : imm;
            } else if (opcode == OP_SETATTRS_REG_INT_INT) {
                if (!hs || !rxnano_forge_iadd_chk(hs->c1, hs->c2, &cnt)) return RXNF_HELPER_DEOPT;
            } else if (opcode == OP_SETATTRS_REG_REG) {
                if (!v1) return RXNF_HELPER_DEOPT;
                cnt = nano_get_int(v1);
            } else {
                if (!v1 || !rxnano_forge_iadd_chk(nano_get_int(v1), hs ? hs->c1 : 0, &cnt))
                    return RXNF_HELPER_DEOPT;
            }
            if (cnt < 0 || (uint64_t)cnt > UINT32_C(0x10000000)) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_obj_set_num_attrs(rt->vm, v0, (size_t)cnt) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_MINATTRS_REG_REG:
        case OP_MINATTRS_REG_INT:
        case OP_MINATTRS_REG_REG_INT:
        case OP_MINATTRS_REG_INT_INT: {
            rxn_i64 cnt = 0;
            if (!v0) return RXNF_HELPER_DEOPT;
            if (opcode == OP_MINATTRS_REG_REG) {
                if (!v1) return RXNF_HELPER_DEOPT;
                cnt = nano_get_int(v1);
            } else if (opcode == OP_MINATTRS_REG_INT) {
                cnt = hs ? hs->c1 : imm;
            } else if (opcode == OP_MINATTRS_REG_REG_INT) {
                if (!v1 || !rxnano_forge_iadd_chk(nano_get_int(v1), hs ? hs->c1 : 0, &cnt))
                    return RXNF_HELPER_DEOPT;
            } else {
                if (!hs || !rxnano_forge_iadd_chk(hs->c1, hs->c2, &cnt)) return RXNF_HELPER_DEOPT;
            }
            if (cnt < 0 || (uint64_t)cnt > UINT32_C(0x10000000)) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_obj_min_attrs(rt->vm, v0, (size_t)cnt) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_ATTRINS_REG_REG_REG:
        case OP_ATTRINS_REG_REG_INT:
        case OP_ATTRINS_REG_INT_REG:
        case OP_ATTRINS_REG_INT_INT: {
            int64_t idx1 = (opcode == OP_ATTRINS_REG_INT_REG || opcode == OP_ATTRINS_REG_INT_INT)
                           ? (hs ? hs->c1 : 1) : (v1 ? nano_get_int(v1) : 0);
            int64_t cnt  = (opcode == OP_ATTRINS_REG_REG_INT) ? (hs ? hs->c1 : imm)
                         : (opcode == OP_ATTRINS_REG_INT_INT) ? (hs ? hs->c2 : imm)
                         : ((opcode == OP_ATTRINS_REG_INT_REG ? v1 : v2)
                            ? nano_get_int(opcode == OP_ATTRINS_REG_INT_REG ? v1 : v2) : 0);
            if (!v0 || idx1 < 1 || cnt < 0) { rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE; return RXNF_HELPER_DEOPT; }
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_obj_ins_attrs(rt->vm, v0, (size_t)idx1, (size_t)cnt) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_ATTRDEL_REG_REG_REG:
        case OP_ATTRDEL_REG_REG_INT:
        case OP_ATTRDEL_REG_INT_REG:
        case OP_ATTRDEL_REG_INT_INT: {
            int64_t idx1 = (opcode == OP_ATTRDEL_REG_INT_REG || opcode == OP_ATTRDEL_REG_INT_INT)
                           ? (hs ? hs->c1 : 1) : (v1 ? nano_get_int(v1) : 0);
            int64_t cnt  = (opcode == OP_ATTRDEL_REG_REG_INT) ? (hs ? hs->c1 : imm)
                         : (opcode == OP_ATTRDEL_REG_INT_INT) ? (hs ? hs->c2 : imm)
                         : ((opcode == OP_ATTRDEL_REG_INT_REG ? v1 : v2)
                            ? nano_get_int(opcode == OP_ATTRDEL_REG_INT_REG ? v1 : v2) : 0);
            if (!v0 || idx1 < 1 || cnt < 0) { rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE; return RXNF_HELPER_DEOPT; }
            rt->global_epoch++;
            return nano_obj_del_attrs(rt->vm, v0, (size_t)idx1, (size_t)cnt) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_ATTRGETS_REG_INT_REG:
        case OP_ATTRGETS_REG_REG_REG: {
            int64_t idx = (opcode == OP_ATTRGETS_REG_INT_REG) ? (hs ? hs->c1 : imm) : (v1 ? nano_get_int(v1) : 0);
            const nano_value *root = (opcode == OP_ATTRGETS_REG_INT_REG) ? v1 : v2;
            const nano_obj *o = nano_get_obj(root);
            if (!v0 || !o || idx < 1 || (uint64_t)idx > (uint64_t)o->num_attrs) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            rxnano_forge_cb_scopy_reg(rt, v0, o->attrs[(size_t)idx - 1u]);
            return 0;
        }
        case OP_ATTRSETS_REG_INT_REG:
        case OP_ATTRSETS_REG_REG_REG:
        case OP_ATTRSETS_REG_INT_STRING:
        case OP_ATTRSETS_REG_REG_STRING: {
            int is_imm_idx = (opcode == OP_ATTRSETS_REG_INT_REG || opcode == OP_ATTRSETS_REG_INT_STRING);
            int is_str_lit = (opcode == OP_ATTRSETS_REG_INT_STRING || opcode == OP_ATTRSETS_REG_REG_STRING);
            int64_t idx = is_imm_idx ? (hs ? hs->c1 : imm) : (v1 ? nano_get_int(v1) : 0);
            const nano_obj *o = nano_get_obj(v0);
            nano_value *slot;
            if (!o || idx < 1 || (uint64_t)idx > (uint64_t)o->num_attrs) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            slot = o->attrs[(size_t)idx - 1u];
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            if (is_str_lit) {
                if (!hs) return RXNF_HELPER_DEOPT;
                return nano_set_str_comp(rt->vm, slot, hs->s1 ? hs->s1 : "", (size_t)hs->c2) == RXNANO_OK
                       ? 0 : RXNF_HELPER_DEOPT;
            } else {
                const nano_value *sv = is_imm_idx ? v1 : v2;
                if (!sv) return RXNF_HELPER_DEOPT;
                rxnano_forge_cb_scopy_reg(rt, slot, (void *)(uintptr_t)sv);
                return 0;
            }
        }

        /* --- Binary Operations --- */
        case OP_BLEN_REG_BINARY:
            if (!hs) return RXNF_HELPER_DEOPT;
            HELPER_WRITE_INT(hs->c1);
            return 0;
        case OP_GETBYTE_REG_REG_REG: {
            const unsigned char *bp = NULL;
            size_t bl = 0u;
            int64_t idx = (hflags & 2u) ? (int64_t)imm : (v2 ? nano_get_int(v2) : -1);
            if (!v1) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v1, &bp, &bl);
            HELPER_WRITE_INT((idx < 0 || (uint64_t)idx >= (uint64_t)bl) ? -1 : (int64_t)bp[(size_t)idx]);
            return 0;
        }
        case OP_BAPPEND_REG_REG:
        case OP_BCONCAT_REG_REG_REG: {
            const unsigned char *p1 = NULL, *p2 = NULL;
            size_t l1 = 0u, l2 = 0u;
            nano_bin *nb;
            if (!v0 || !v1 || (opcode == OP_BCONCAT_REG_REG_REG && !v2)) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(opcode == OP_BAPPEND_REG_REG ? v0 : v1, &p1, &l1);
            nano_get_bin_view(opcode == OP_BAPPEND_REG_REG ? v1 : v2, &p2, &l2);
            nb = nano_ensure_writable_bin(rt->vm, v0, l1 + l2);
            if (!nb) return RXNF_HELPER_DEOPT;
            if (opcode == OP_BCONCAT_REG_REG_REG && l1 && p1 != nb->data) memcpy(nb->data, p1, l1);
            if (l2) memcpy(nb->data + l1, p2, l2);
            nb->byte_len = (uint32_t)(l1 + l2);
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return 0;
        }
        case OP_BRESIZE_REG_REG: {
            int64_t nsz = v1 ? nano_get_int(v1) : -1;
            nano_bin *nb;
            if (!v0 || nsz < 0) { rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE; return RXNF_HELPER_DEOPT; }
            nb = nano_ensure_writable_bin(rt->vm, v0, (size_t)nsz);
            if (!nb) return RXNF_HELPER_DEOPT;
            if ((size_t)nsz > nb->byte_len) memset(nb->data + nb->byte_len, 0, (size_t)nsz - nb->byte_len);
            nb->byte_len = (uint32_t)nsz;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return 0;
        }
        case OP_BINEQ_REG_REG_REG:
        case OP_BINNE_REG_REG_REG: {
            const unsigned char *ba = NULL, *bb = NULL;
            size_t la = 0u, lb = 0u;
            int eq;
            if (!v1 || !v2) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v1, &ba, &la);
            nano_get_bin_view(v2, &bb, &lb);
            eq = (la == lb && (la == 0u || memcmp(ba, bb, la) == 0));
            HELPER_WRITE_INT(opcode == OP_BINEQ_REG_REG_REG ? eq : !eq);
            return 0;
        }
        case OP_BCHECKRANGE_REG_REG_REG: {
            const unsigned char *ba = NULL;
            size_t la = 0u;
            int64_t off = v1 ? nano_get_int(v1) : -1;
            int64_t len = (hflags & 2u) ? (int64_t)imm : (v2 ? nano_get_int(v2) : -1);
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v0, &ba, &la);
            if (off < 0 || len < 0 || (uint64_t)off > (uint64_t)la ||
                (uint64_t)len > (uint64_t)la - (uint64_t)off) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            return 0;
        }
        case OP_BSLICE_REG_REG_REG_REG: {
            const unsigned char *ba = NULL;
            size_t la = 0u;
            int64_t off = v2 ? nano_get_int(v2) : -1;
            int64_t len = v3 ? nano_get_int(v3) : -1;
            unsigned char *tmp;
            int rc;
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v1, &ba, &la);
            if (off < 0 || len < 0 || (uint64_t)off > (uint64_t)la ||
                (uint64_t)len > (uint64_t)la - (uint64_t)off) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            tmp = (unsigned char *)nano_alloc(rt->vm, (size_t)len + 1u);
            if (!tmp) return RXNF_HELPER_DEOPT;
            if (len > 0) memcpy(tmp, ba + off, (size_t)len);
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            rc = nano_set_bin(rt->vm, v0, tmp, (size_t)len);
            nano_free(rt->vm, tmp);
            return rc == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_BUPDATE_REG_REG_REG: {
            const unsigned char *bd = NULL, *bs = NULL;
            size_t ld = 0u, ls = 0u;
            int64_t off = v1 ? nano_get_int(v1) : -1;
            unsigned char *tmp = NULL;
            nano_bin *nb;
            if (!v0 || !v2) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v0, &bd, &ld);
            nano_get_bin_view(v2, &bs, &ls);
            if (off < 0 || (uint64_t)off > (uint64_t)ld ||
                (uint64_t)ls > (uint64_t)ld - (uint64_t)off) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            if (ls > 0u) {
                if (v0 == v2) {
                    tmp = (unsigned char *)nano_alloc(rt->vm, ls);
                    if (!tmp) return RXNF_HELPER_DEOPT;
                    memcpy(tmp, bs, ls);
                    bs = tmp;
                }
                nb = nano_ensure_writable_bin(rt->vm, v0, ld);
                if (!nb) { if (tmp) nano_free(rt->vm, tmp); return RXNF_HELPER_DEOPT; }
                memmove(nb->data + off, bs, ls);
                if (tmp) nano_free(rt->vm, tmp);
                rt->global_epoch++;
                forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            }
            return 0;
        }
        case OP_BCOPY_REG_REG_REG:
        case OP_BCOPY_REG_BINARY_REG: {
            const unsigned char *bd = NULL, *bs = NULL;
            size_t ld = 0u, ls = 0u;
            int64_t doff = v0 ? nano_get_int(v0) : -1;
            int64_t soff = 0;
            int64_t len = 0;
            unsigned char *tmp;
            nano_bin *nb;
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v0, &bd, &ld);
            if (opcode == OP_BCOPY_REG_BINARY_REG) {
                if (!hs || !v1) return RXNF_HELPER_DEOPT;
                bs = (const unsigned char *)(hs->s1 ? hs->s1 : "");
                ls = (size_t)hs->c1;
                len = nano_get_int(v1);
            } else {
                if (!v1 || !v2) return RXNF_HELPER_DEOPT;
                soff = nano_get_int(v1);
                len = nano_get_int(v2);
                nano_get_bin_view(v1, &bs, &ls);
            }
            if (doff < 0 || soff < 0 || len < 0 ||
                (uint64_t)doff > (uint64_t)ld || (uint64_t)len > (uint64_t)ld - (uint64_t)doff ||
                (uint64_t)soff > (uint64_t)ls || (uint64_t)len > (uint64_t)ls - (uint64_t)soff) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            if (len > 0) {
                tmp = (unsigned char *)nano_alloc(rt->vm, (size_t)len);
                if (!tmp) return RXNF_HELPER_DEOPT;
                memcpy(tmp, bs + soff, (size_t)len);
                nb = nano_ensure_writable_bin(rt->vm, v0, ld);
                if (!nb) { nano_free(rt->vm, tmp); return RXNF_HELPER_DEOPT; }
                memcpy(nb->data + doff, tmp, (size_t)len);
                nano_free(rt->vm, tmp);
                rt->global_epoch++;
                forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            }
            return 0;
        }
        case OP_BMOVE_REG_REG_REG:
        case OP_BMEMMOVE_REG_REG_REG: {
            const unsigned char *bd = NULL;
            size_t ld = 0u;
            int64_t doff = v0 ? nano_get_int(v0) : -1;
            int64_t soff = v1 ? nano_get_int(v1) : -1;
            int64_t len  = v2 ? nano_get_int(v2) : -1;
            nano_bin *nb;
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_get_bin_view(v0, &bd, &ld);
            if (doff < 0 || soff < 0 || len < 0 ||
                (uint64_t)doff > (uint64_t)ld || (uint64_t)len > (uint64_t)ld - (uint64_t)doff ||
                (uint64_t)soff > (uint64_t)ld || (uint64_t)len > (uint64_t)ld - (uint64_t)soff) {
                rt->unhandled_sig = RXSIGNAL_OUT_OF_RANGE;
                return RXNF_HELPER_DEOPT;
            }
            if (len > 0) {
                nb = nano_ensure_writable_bin(rt->vm, v0, ld);
                if (!nb) return RXNF_HELPER_DEOPT;
                memmove(nb->data + doff, nb->data + soff, (size_t)len);
                rt->global_epoch++;
                forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            }
            return 0;
        }

        /* --- Native Associative Stems --- */
        case OP_STEMINIT_REG:
            if (!v0) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_stem_init(rt->vm, v0) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        case OP_STEMRESET_REG_REG:
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            return nano_stem_reset(rt->vm, v0, v1) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        case OP_STEMGET_REG_REG_REG:
        case OP_STEMGET2_REG_REG_REG_REG: {
            const char *k1, *k2 = NULL;
            size_t l1, l2 = 0u;
            if (!v0 || !v1 || !v2) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v2, &k1, &l1, NULL);
            if (opcode == OP_STEMGET2_REG_REG_REG_REG) {
                if (!v3) return RXNF_HELPER_DEOPT;
                nano_get_str_view(v3, &k2, &l2, NULL);
            }
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_stem_get(rt->vm, v0, v1, k1, l1, k2, l2,
                                 opcode == OP_STEMGET2_REG_REG_REG_REG) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_STEMSET_REG_REG_REG:
        case OP_STEMSET2_REG_REG_REG_REG: {
            const char *k1, *k2 = NULL;
            size_t l1, l2 = 0u;
            const nano_value *sv;
            if (!v0 || !v1 || !v2) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &k1, &l1, NULL);
            if (opcode == OP_STEMSET2_REG_REG_REG_REG) {
                if (!v3) return RXNF_HELPER_DEOPT;
                nano_get_str_view(v2, &k2, &l2, NULL);
                sv = v3;
            } else {
                sv = v2;
            }
            rt->global_epoch++;
            return nano_stem_set(rt->vm, v0, k1, l1, k2, l2,
                                 opcode == OP_STEMSET2_REG_REG_REG_REG, sv) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_STEMSIZE_REG_REG:
            if (!v1) return RXNF_HELPER_DEOPT;
            HELPER_WRITE_INT(nano_stem_size(v1));
            return 0;
        case OP_STEMKEYAT_REG_REG_REG:
            if (!v0 || !v1 || (!v2 && !(hflags & 2u))) return RXNF_HELPER_DEOPT;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_stem_key_at(rt->vm, v0, v1, (hflags & 2u) ? (int64_t)imm : nano_get_int(v2)) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        case OP_STEMVALUEAT_REG_REG_REG:
            if (!v0 || !v1 || (!v2 && !(hflags & 2u))) return RXNF_HELPER_DEOPT;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_stem_val_at(rt->vm, v0, v1, (hflags & 2u) ? (int64_t)imm : nano_get_int(v2)) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;

        /* --- PARSEPLAN --- */
        case OP_PARSEPLAN_REG_REG_STRING: {
            int psig = RXSIGNAL_NONE;
            const char *pmsg = NULL;
            if (!v0 || !v1 || !hs || !hs->s1) return RXNF_HELPER_DEOPT;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            if (nano_parseplan_exec(rt->vm, v0, v1, hs->s1, (size_t)hs->c1, &psig, &pmsg) != RXNANO_OK ||
                psig != RXSIGNAL_NONE) {
                rt->unhandled_sig = (psig != RXSIGNAL_NONE) ? psig : RXSIGNAL_FAILURE;
                return RXNF_HELPER_DEOPT;
            }
            return 0;
        }

        /* --- String / Loose Jump Tables --- */
        case OP_JUMPI_REG_BINARY:
        case OP_JUMPS_REG_BINARY:
        case OP_JUMPR_REG_BINARY: {
            uint32_t target = 0u;
            int found;
            if (!hs || !hs->s1) return RXNF_HELPER_DEOPT;
            if (opcode == OP_JUMPI_REG_BINARY) {
                uint64_t uv = (uint64_t)(v0 ? nano_get_int(v0) : (int64_t)imm);
                unsigned char key[8];
                nano_write_le64(key, uv);
                found = forge_jtable_lookup((const unsigned char *)hs->s1, (size_t)hs->c1, key, 8u, &target);
            } else {
                const char *kp;
                size_t kl;
                if (!v0) return RXNF_HELPER_DEOPT;
                nano_get_str_view(v0, &kp, &kl, NULL);
                if (opcode == OP_JUMPR_REG_BINARY) {
                    while (kl > 0u && kp[kl - 1u] == ' ') kl--;
                }
                found = forge_jtable_lookup((const unsigned char *)hs->s1, (size_t)hs->c1,
                                            (const unsigned char *)kp, kl, &target);
            }
            if (found < 0) return RXNF_HELPER_DEOPT;
            if (found == 0) return (rxn_i32)(hs->pc + 3u);
            return (rxn_i32)target;
        }

        /* --- RXG8 .extends OOP Type & Method Queries --- */
        case OP_OBJTYPE_REG_STRING:
        case OP_OBJUNINIT_REG_STRING: {
            nano_obj *o;
            const char *tname;
            size_t tlen;
            uint32_t tid = UINT32_MAX;
            const unsigned char *gbytes = NULL;
            uint32_t glen = 0u;
            uint16_t gmod = 0u;
            if (!v0 || !hs || !hs->s1) return RXNF_HELPER_DEOPT;
            tname = hs->s1;
            tlen  = (size_t)hs->c1;
            if (tlen > 0u && tname[0] == '.') { tname++; tlen--; }
            o = nano_ensure_obj(rt->vm, v0);
            if (!o) return RXNF_HELPER_DEOPT;
            if (mod_idx < rt->vm->num_modules && rt->vm->modules[mod_idx] &&
                rt->vm->modules[mod_idx]->rxg8) {
                gbytes = rt->vm->modules[mod_idx]->rxg8;
                glen   = rt->vm->modules[mod_idx]->rxg8_len;
                gmod   = mod_idx;
            } else if (rt->pkg->rxg8_data) {
                gbytes = rt->pkg->rxg8_data;
                glen   = (uint32_t)rt->pkg->rxg8_size;
                gmod   = 0u;
            }
            if (gbytes && nano_rxg8_find_type_by_name(gbytes, glen, tname, tlen, &tid)) {
                o->graph_mod_idx = gmod;
                o->type_id = tid;
                o->custom_type = nano_rxg8_type_name(gbytes, glen, tid, NULL);
            } else {
                o->custom_type = hs->s1;
            }
            if (opcode == OP_OBJUNINIT_REG_STRING) v0->status |= RXFLAG_VM_OBJECT_UNINITIALIZED;
            else                                   v0->status &= ~RXFLAG_VM_OBJECT_UNINITIALIZED;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return 0;
        }
        case OP_ISTYPE_REG_REG_STRING:
        case OP_CHECKTYPE_REG_STRING: {
            const nano_value *subj = (opcode == OP_ISTYPE_REG_REG_STRING) ? v1 : v0;
            const nano_obj *o = nano_get_obj(subj);
            const char *tname;
            size_t tlen;
            uint32_t target_tid = 0u, obj_tid = UINT32_MAX;
            const unsigned char *gbytes = NULL;
            uint32_t glen = 0u;
            int is_match = 0;
            if (!subj || !hs || !hs->s1) return RXNF_HELPER_DEOPT;
            tname = hs->s1;
            tlen  = (size_t)hs->c1;
            if (tlen > 0u && tname[0] == '.') { tname++; tlen--; }
            if (mod_idx < rt->vm->num_modules && rt->vm->modules[mod_idx] &&
                rt->vm->modules[mod_idx]->rxg8) {
                gbytes = rt->vm->modules[mod_idx]->rxg8;
                glen   = rt->vm->modules[mod_idx]->rxg8_len;
            } else if (rt->pkg->rxg8_data) {
                gbytes = rt->pkg->rxg8_data;
                glen   = (uint32_t)rt->pkg->rxg8_size;
            }
            if (o && !(subj->status & RXFLAG_VM_OBJECT_UNINITIALIZED)) {
                if (gbytes && nano_rxg8_find_type_by_name(gbytes, glen, tname, tlen, &target_tid)) {
                    obj_tid = o->type_id;
                    if (o->custom_type &&
                        !nano_rxg8_find_type_by_name(gbytes, glen, o->custom_type, strlen(o->custom_type), &obj_tid)) {
                        obj_tid = o->type_id;
                    }
                    if (obj_tid != UINT32_MAX) {
                        is_match = nano_rxg8_type_is_a(gbytes, glen, obj_tid, target_tid);
                    }
                } else if (o->custom_type) {
                    const char *ct = (o->custom_type[0] == '.') ? (o->custom_type + 1) : o->custom_type;
                    if (strlen(ct) == tlen && memcmp(ct, tname, tlen) == 0) is_match = 1;
                }
            }
            if (opcode == OP_CHECKTYPE_REG_STRING) {
                if (!is_match) {
                    rt->unhandled_sig = RXSIGNAL_CONVERSION_ERROR;
                    return RXNF_HELPER_DEOPT;
                }
                return 0;
            }
            HELPER_WRITE_INT(is_match);
            return 0;
        }
        case OP_TYPEOF_REG_REG: {
            const nano_obj *o = nano_get_obj(v1);
            const char *tn = "";
            if (!v0 || !v1) return RXNF_HELPER_DEOPT;
            if (o && !(v1->status & RXFLAG_VM_OBJECT_UNINITIALIZED) && o->custom_type) {
                tn = o->custom_type;
            }
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str(rt->vm, v0, tn, strlen(tn)) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }

        /* --- Environment, Clock, VFS & Exit --- */
        case OP_GETENV_REG_STRING:
        case OP_GETENV_REG_REG: {
            const char *ks;
            size_t kl;
            char kbuf[128];
            const char *val = "";
            if (!v0) return RXNF_HELPER_DEOPT;
            if (opcode == OP_GETENV_REG_STRING) {
                if (!hs || !hs->s1) return RXNF_HELPER_DEOPT;
                ks = hs->s1;
                kl = (size_t)hs->c1;
            } else {
                if (!v1) return RXNF_HELPER_DEOPT;
                nano_get_str_view(v1, &ks, &kl, NULL);
            }
            if (kl == 18u && memcmp(ks, "__CREXX_VM_PROFILE", 18u) == 0) val = RXNANO_PROFILE_NAME;
            else if (kl == 15u && memcmp(ks, "__CREXX_VM_CAPS", 15u) == 0) val = rxnano_active_caps(rt->vm);
            else if (kl == 24u && memcmp(ks, "__CREXX_VM_EXCLUDED_CAPS", 24u) == 0) val = rxnano_excluded_caps(rt->vm);
            else if (kl == 18u && memcmp(ks, "__CREXX_VM_DECIMAL", 18u) == 0) val = RXNANO_DECIMAL_NAME;
            else if (rt->vm->host.getenv_str && kl < sizeof(kbuf)) {
                const char *ev;
                memcpy(kbuf, ks, kl);
                kbuf[kl] = '\0';
                ev = rt->vm->host.getenv_str(rt->vm->host.user_data, kbuf);
                if (ev) val = ev;
            }
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str(rt->vm, v0, val, strlen(val)) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_TIME_REG:
        case OP_MTIME_REG:
            if (!rt->vm->host.clock_us) {
                rt->unhandled_sig = RXSIGNAL_NOT_IMPLEMENTED;
                return RXNF_HELPER_DEOPT;
            }
            HELPER_WRITE_INT(rt->vm->host.clock_us(rt->vm->host.user_data, opcode == OP_TIME_REG ? 1 : 0));
            return 0;
        case OP_RXVERS_REG:
            if (!v0) return RXNF_HELPER_DEOPT;
            nano_set_cstr(rt->vm, v0, CREXX_VERSION, (uint32_t)strlen(CREXX_VERSION), 1);
            return 0;
        case OP_READLINE_REG: {
            char lbuf[1024];
            size_t olen = 0u;
            if (!v0 || !rt->vm->host.read_line) return RXNF_HELPER_DEOPT;
            if (rt->vm->host.read_line(rt->vm->host.user_data, lbuf, sizeof(lbuf), &olen) != 0)
                olen = 0u;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str(rt->vm, v0, lbuf, olen) == RXNANO_OK ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_FOPEN_REG_REG_REG: {
            const char *pp, *mp;
            size_t pl, ml;
            char pbuf[512], mbuf[16];
            void *fh;
            int fd;
            if (!rt->vm->host.vfs_open) { rt->unhandled_sig = RXSIGNAL_NOT_IMPLEMENTED; return RXNF_HELPER_DEOPT; }
            if (!v1 || !v2) return RXNF_HELPER_DEOPT;
            nano_get_str_view(v1, &pp, &pl, NULL);
            nano_get_str_view(v2, &mp, &ml, NULL);
            if (pl == 6u && memcmp(pp, "stdout", 6u) == 0) { HELPER_WRITE_INT(NANO_FD_STDOUT); return 0; }
            if (pl == 6u && memcmp(pp, "stderr", 6u) == 0) { HELPER_WRITE_INT(NANO_FD_STDERR); return 0; }
            if (pl == 5u && memcmp(pp, "stdin",  5u) == 0) { HELPER_WRITE_INT(NANO_FD_STDIN);  return 0; }
            if (pl >= sizeof(pbuf) || ml >= sizeof(mbuf)) { HELPER_WRITE_INT(0); return 0; }
            memcpy(pbuf, pp, pl); pbuf[pl] = '\0';
            memcpy(mbuf, mp, ml); mbuf[ml] = '\0';
            fh = rt->vm->host.vfs_open(rt->vm->host.user_data, pbuf, mbuf);
            fd = fh ? forge_vfs_alloc_fd(rt->vm, fh) : 0;
            if (fd < 0) { rt->vm->host.vfs_close(rt->vm->host.user_data, fh); return RXNF_HELPER_DEOPT; }
            HELPER_WRITE_INT(fd);
            return 0;
        }
        case OP_FCLOSE_REG_REG: {
            int64_t fd = v1 ? nano_get_int(v1) : 0;
            void *fh;
            int rc;
            if (!rt->vm->host.vfs_close) { rt->unhandled_sig = RXSIGNAL_NOT_IMPLEMENTED; return RXNF_HELPER_DEOPT; }
            if (fd >= 1 && fd <= 3) { HELPER_WRITE_INT(0); return 0; }
            fh = forge_vfs_get_fh(rt->vm, fd);
            if (!fh) { HELPER_WRITE_INT(-1); return 0; }
            rc = rt->vm->host.vfs_close(rt->vm->host.user_data, fh);
            rt->vm->open_files[fd - 4] = NULL;
            HELPER_WRITE_INT(rc);
            return 0;
        }
        case OP_FREADB_REG_REG_REG: {
            int64_t fd = v1 ? nano_get_int(v1) : 0;
            int64_t req = (hflags & 2u) ? (int64_t)imm : (v2 ? nano_get_int(v2) : -1);
            void *fh;
            nano_bin *nb;
            long got;
            if (!rt->vm->host.vfs_read) { rt->unhandled_sig = RXSIGNAL_NOT_IMPLEMENTED; return RXNF_HELPER_DEOPT; }
            fh = forge_vfs_get_fh(rt->vm, fd);
            if (!v0 || req < 0 || !fh) { rt->unhandled_sig = RXSIGNAL_FAILURE; return RXNF_HELPER_DEOPT; }
            nb = nano_ensure_writable_bin(rt->vm, v0, (size_t)req);
            if (!nb) return RXNF_HELPER_DEOPT;
            got = (req == 0) ? 0 : rt->vm->host.vfs_read(rt->vm->host.user_data, fh, nb->data, (size_t)req, 0);
            if (got < 0) got = 0;
            nb->byte_len = (uint32_t)got;
            rt->global_epoch++;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return 0;
        }
        case OP_FWRITE_REG_REG:
        case OP_FWRITEB_REG_REG: {
            int64_t fd = v0 ? nano_get_int(v0) : 0;
            const char *sp = NULL;
            size_t sl = 0u;
            void *fh;
            if (!v1) return RXNF_HELPER_DEOPT;
            if (opcode == OP_FWRITE_REG_REG) nano_get_str_view(v1, &sp, &sl, NULL);
            else nano_get_bin_view(v1, (const unsigned char **)&sp, &sl);
            if (fd == NANO_FD_STDOUT || fd == NANO_FD_STDERR) {
                forge_write_host(rt->vm, sp, sl, fd == NANO_FD_STDERR);
                return 0;
            }
            if (!rt->vm->host.vfs_write) { rt->unhandled_sig = RXSIGNAL_NOT_IMPLEMENTED; return RXNF_HELPER_DEOPT; }
            fh = forge_vfs_get_fh(rt->vm, fd);
            if (fh && sl > 0u) (void)rt->vm->host.vfs_write(rt->vm->host.user_data, fh, sp, sl);
            return 0;
        }
        case OP_FREADLINE_REG_REG: {
            int64_t fd = v1 ? nano_get_int(v1) : 0;
            char lbuf[1024];
            long got;
            void *fh;
            if (!v0 || !rt->vm->host.vfs_read) { rt->unhandled_sig = RXSIGNAL_NOT_IMPLEMENTED; return RXNF_HELPER_DEOPT; }
            fh = forge_vfs_get_fh(rt->vm, fd);
            got = fh ? rt->vm->host.vfs_read(rt->vm->host.user_data, fh, lbuf, sizeof(lbuf), 1) : -1;
            forge_mark_wf_dirty(rt, proc_id, RXNF_WF_DIRTY_HEAP);
            return nano_set_str(rt->vm, v0, lbuf, got > 0 ? (size_t)got : 0u) == RXNANO_OK
                   ? 0 : RXNF_HELPER_DEOPT;
        }
        case OP_FFLUSH_REG_REG:
        case OP_FEOF_REG_REG:
        case OP_FERROR_REG_REG: {
            int64_t fd = v1 ? nano_get_int(v1) : 0;
            int ctl = (opcode == OP_FFLUSH_REG_REG) ? RXNANO_VFS_FLUSH
                    : (opcode == OP_FEOF_REG_REG)   ? RXNANO_VFS_EOF : RXNANO_VFS_ERROR;
            void *fh;
            if (!rt->vm->host.vfs_ctl) { rt->unhandled_sig = RXSIGNAL_NOT_IMPLEMENTED; return RXNF_HELPER_DEOPT; }
            fh = forge_vfs_get_fh(rt->vm, fd);
            HELPER_WRITE_INT(fh ? rt->vm->host.vfs_ctl(rt->vm->host.user_data, fh, ctl) : -1);
            return 0;
        }
        case OP_EXIT:
        case OP_EXIT_INT:
        case OP_EXIT_REG:
            rt->exit_requested = 1;
            rt->exit_code = (opcode == OP_EXIT) ? 0
                          : (opcode == OP_EXIT_INT) ? (int)(hs ? hs->c1 : imm)
                          : (v0 ? (int)nano_get_int(v0) : 0);
            rt->attn_pending = 1u;
            return RXNF_HELPER_DEOPT;

        case OP_SIGNAL_STRING:
        case OP_SIGNALT_STRING_REG:
        case OP_SIGNAL_STRING_STRING:
        case OP_SIGNAL_STRING_REG:
        case OP_SIGNALT_STRING_STRING_REG:
        case OP_SIGNAL_REG:
        case OP_SIGNAL_REG_REG: {
            const char *sname = "";
            size_t slen = 0u, si;
            int scode = RXSIGNAL_OTHER;
            if (opcode == OP_SIGNALT_STRING_REG || opcode == OP_SIGNALT_STRING_STRING_REG) {
                if (!v0 || nano_get_int(v0) == 0) return 0;
            }
            if (opcode == OP_SIGNAL_REG || opcode == OP_SIGNAL_REG_REG) {
                if (v0) nano_get_str_view(v0, &sname, &slen, NULL);
            } else if (hs && hs->s1) {
                sname = hs->s1;
                slen = (size_t)hs->c1;
            }
            for (si = 1u; si < RXSIGNAL_MAX; si++) {
                const char *cand = FORGE_SIG_NAMES[si];
                size_t cl = strlen(cand);
                if (cl == slen) {
                    size_t k;
                    int match = 1;
                    for (k = 0u; k < cl; k++) {
                        unsigned char a = (unsigned char)sname[k];
                        unsigned char b = (unsigned char)cand[k];
                        if (a >= 'a' && a <= 'z') a = (unsigned char)(a - 32u);
                        if (a != b) { match = 0; break; }
                    }
                    if (match) { scode = (int)si; break; }
                }
            }
            rt->unhandled_sig = scode;
            return RXNF_HELPER_DEOPT;
        }

        default:
            return RXNF_HELPER_DEOPT;
    }

#undef HELPER_WRITE_INT
}

/* =========================================================================
 * Native RXPA Calls, Cold Calls, Deopt Materialization & Panic Handling
 * ========================================================================= */
rxn_i32 rxnano_forge_cb_call_native(void *raw_rt, rxn_u32 caller_id, rxn_u32 pc, rxn_u32 next_pc,
                                    rxn_u32 local_proc, void *result, rxn_u32 argc,
                                    void *argv, rxn_u32 clear_result) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    const rxnano_forge_pkg *pkg;
    uint16_t mod_idx;
    int32_t nat_idx = -1;
    uint32_t i;
    nano_value dummy_ret, sig_val;
    nano_value *eff_res;
    int rc;
    (void)pc;
    (void)next_pc;

    if (!rt || !rt->pkg || caller_id >= rt->proc_count) return (rxn_i32)RXNF_DEOPT;
    pkg = rt->pkg;
    mod_idx = pkg->procs[caller_id].mod_idx;

    for (i = 0u; i < pkg->native_import_count; i++) {
        if (pkg->native_imports[i].mod_idx == mod_idx &&
            pkg->native_imports[i].local_proc == local_proc) {
            nat_idx = rt->native_slot_map ? rt->native_slot_map[i] : -1;
            if (nat_idx < 0) {
                uint32_t ni;
                const char *sym = pkg->native_imports[i].sym;
                for (ni = 0u; ni < rt->vm->num_natives; ni++) {
                    if (strcmp(rt->vm->natives[ni].name, sym) == 0) {
                        nat_idx = (int32_t)ni;
                        if (rt->native_slot_map) rt->native_slot_map[i] = nat_idx;
                        break;
                    }
                }
            }
            break;
        }
    }
    if (nat_idx < 0) {
        rt->unhandled_sig = RXSIGNAL_FUNCTION_NOT_FOUND;
        return (rxn_i32)RXNF_DEOPT;
    }

    nano_val_init(&dummy_ret);
    nano_val_init(&sig_val);
    eff_res = result ? (nano_value *)result : &dummy_ret;
    if (clear_result && result) {
        nano_val_reset_whole(rt->vm, eff_res);
    }

    rt->global_epoch++;
    forge_mark_wf_dirty(rt, caller_id, RXNF_WF_DIRTY_HEAP);
    rc = nano_rxpa_invoke(rt->vm, (uint32_t)nat_idx, (int)argc,
                          (nano_value **)argv, eff_res, &sig_val);
    if ((eff_res->status & RXFLAG_HEAP_HANDLE) != 0u) {
        rt->vm->heap_handles_used = 1u;
        forge_mark_all_wf_dirty(rt, RXNF_WF_DIRTY_HANDLE);
    }
    {
        int64_t sc = nano_get_int(&sig_val);
        if (rc != RXNANO_OK || (sc > 0 && sc < RXSIGNAL_MAX)) {
            rt->unhandled_sig = (sc > 0 && sc < RXSIGNAL_MAX) ? (int)sc : RXSIGNAL_FAILURE;
            nano_val_clear(rt->vm, &dummy_ret);
            nano_val_clear(rt->vm, &sig_val);
            return (rxn_i32)RXNF_DEOPT;
        }
    }
    nano_val_clear(rt->vm, &dummy_ret);
    nano_val_clear(rt->vm, &sig_val);
    return (rxn_i32)RXNF_OK;
}

rxn_u64 rxnano_forge_cb_call_cold(void *raw_rt, rxn_u32 caller_proc_id, rxn_u32 return_pc,
                                  rxn_u32 callee_id, void *ret_cell, rxn_u64 argc,
                                  void *a0, void *a1, void *a2, void *a3) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    if (!rt) return RXNF_DEOPT;
    if (callee_id < rt->proc_count && rt->proc_entries && rt->proc_entries[callee_id]) {
        return rt->proc_entries[callee_id](rt, ret_cell, argc, a0, a1, a2, a3);
    }
    if (rt->pkg && rt->pkg->interp_ops && rt->pkg->interp_ops->call_cold) {
        return rt->pkg->interp_ops->call_cold(rt, caller_proc_id, return_pc, callee_id,
                                              (rxnf_value *)ret_cell, argc,
                                              (rxnf_value *)a0, (rxnf_value *)a1,
                                              (rxnf_value *)a2, (rxnf_value *)a3);
    }
    rt->unhandled_sig = RXSIGNAL_FUNCTION_NOT_FOUND;
    return RXNF_DEOPT;
}

void *rxnano_forge_cb_deopt_leaf(void *raw_rt, rxn_u32 proc_id, rxn_u32 pc, rxn_u32 argc,
                                 void *wf_or_null, rxn_u64 num_lo, rxn_u32 num_hi) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    (void)wf_or_null;
    if (!rt) return NULL;
    if (rt->exit_requested) return NULL;
    if (rt->pkg && rt->pkg->interp_ops && rt->pkg->interp_ops->alloc_deopt_frame) {
        return rt->pkg->interp_ops->alloc_deopt_frame(rt, proc_id, pc, argc, num_lo, num_hi,
                                                      0, UINT32_MAX);
    }
    if (rt->unhandled_sig == 0) {
        unsigned int fs = (unsigned int)(pc >> 27u);
        rt->unhandled_sig = (fs > 0u && fs < RXSIGNAL_MAX) ? (int)fs : RXSIGNAL_FAILURE;
    }
    return NULL;
}

void *rxnano_forge_cb_deopt_caller(void *raw_rt, rxn_u32 proc_id, rxn_u32 return_pc,
                                   rxn_u32 caller_arg_base, rxn_u32 argc,
                                   void *wf_or_null, rxn_u64 num_lo, rxn_u32 num_hi) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    (void)wf_or_null;
    if (!rt || rt->exit_requested) return NULL;
    if (rt->pkg && rt->pkg->interp_ops && rt->pkg->interp_ops->alloc_deopt_frame) {
        return rt->pkg->interp_ops->alloc_deopt_frame(rt, proc_id, return_pc, argc,
                                                      num_lo, num_hi, 1, caller_arg_base);
    }
    return NULL;
}

void rxnano_forge_cb_deopt_bind_return(void *raw_rt, void *caller_frame, rxn_u32 ret_reg_idx) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    if (!rt || rt->exit_requested) return;
    if (rt->pkg && rt->pkg->interp_ops && rt->pkg->interp_ops->bind_deopt_return) {
        rt->pkg->interp_ops->bind_deopt_return(rt, caller_frame, ret_reg_idx);
    }
}

/* mode: 0 = unboxed int, 1 = unboxed float, 2 = boxed local/global ptr, 3 = formal arg ptr */
void rxnano_forge_cb_mat_store_slot(void *raw_rt, void *raw_frame, rxn_u32 reg_idx,
                                    void *src_ptr, rxn_i64 unboxed_i, double unboxed_f,
                                    rxn_u32 mode) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    nano_frame *f = (nano_frame *)raw_frame;
    nano_value *base;
    if (!rt || !f || reg_idx >= f->total_regs) return;
    base = nano_frame_base_slot(f, (uint16_t)reg_idx);
    if (mode == 0u) {
        nano_set_int(rt->vm, base, (int64_t)unboxed_i);
        f->locals[reg_idx] = base;
    } else if (mode == 1u) {
        nano_set_float(rt->vm, base, unboxed_f);
        f->locals[reg_idx] = base;
    } else if (mode == 2u) {
        if (src_ptr && src_ptr != (void *)rt->omitted_arg) {
            if (reg_idx < f->num_locals && src_ptr != (void *)base) {
                /* Check whether src_ptr is warm-frame owned cell or linked alias */
                (void)nano_val_copy(rt->vm, base, (const nano_value *)src_ptr);
                f->locals[reg_idx] = base;
            } else {
                f->locals[reg_idx] = (nano_value *)src_ptr;
            }
        } else {
            f->locals[reg_idx] = base;
        }
    } else if (mode == 3u) {
        if (src_ptr && src_ptr != (void *)rt->omitted_arg) {
            f->locals[reg_idx] = (nano_value *)src_ptr;
        } else {
            f->locals[reg_idx] = base;
        }
    }
}

rxn_u64 rxnano_forge_cb_panic_signal(void *raw_rt, rxn_u32 proc_id, rxn_u32 pc, rxn_i32 sig_code) {
    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;
    (void)proc_id;
    (void)pc;
    if (rt && !rt->exit_requested) {
        if (sig_code > 0 && sig_code < RXSIGNAL_MAX) rt->unhandled_sig = sig_code;
        else if (rt->unhandled_sig == 0) rt->unhandled_sig = RXSIGNAL_FAILURE;
    }
    return RXNF_DEOPT;
}

/* =========================================================================
 * Hosted Stdio / VFS / Clock / Arena Launcher for Forged Executables
 * ========================================================================= */
typedef struct forge_host_ctx {
    int fixed_arena;
} forge_host_ctx;

static int fhost_write_out(void *ud, const char *utf8, size_t len, int is_err) {
    FILE *fp = is_err ? stderr : stdout;
    (void)ud;
    if (len > 0u && fwrite(utf8, 1u, len, fp) != len) return -1;
    if (is_err) fflush(fp);
    return 0;
}

static int fhost_read_line(void *ud, char *utf8_buf, size_t cap, size_t *out_len) {
    size_t n = 0u;
    int ch;
    (void)ud;
    if (cap == 0u) return -1;
    while ((ch = fgetc(stdin)) != EOF) {
        if (ch == '\n') break;
        if (ch == '\r') {
            int nx = fgetc(stdin);
            if (nx != '\n' && nx != EOF) ungetc(nx, stdin);
            break;
        }
        if (n + 1u < cap) utf8_buf[n++] = (char)ch;
    }
    if (ch == EOF && n == 0u && ferror(stdin)) return -1;
    utf8_buf[n] = '\0';
    *out_len = n;
    return 0;
}

static int64_t fhost_clock_us(void *ud, int wall_clock) {
    (void)ud;
#if !defined(_WIN32) && !defined(__CMS__)
    if (!wall_clock) {
#ifdef CLOCK_MONOTONIC
        struct timespec ts;
        if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
            return (int64_t)ts.tv_sec * INT64_C(1000000) + (int64_t)(ts.tv_nsec / 1000);
#endif
    }
    {
        struct timeval tv;
        if (gettimeofday(&tv, NULL) == 0)
            return (int64_t)tv.tv_sec * INT64_C(1000000) + (int64_t)tv.tv_usec;
    }
#endif
    return (int64_t)time(NULL) * INT64_C(1000000);
}

static void *fhost_ext_alloc(void *ud, size_t bytes) {
    forge_host_ctx *c = (forge_host_ctx *)ud;
    if (c && c->fixed_arena) return NULL;
    return malloc(bytes);
}

static void fhost_ext_free(void *ud, void *ptr, size_t bytes) {
    (void)ud;
    (void)bytes;
    free(ptr);
}

static void *fhost_vfs_open(void *ud, const char *path, const char *mode) {
    (void)ud;
    return (void *)fopen(path, mode);
}

static int fhost_vfs_close(void *ud, void *fh) {
    (void)ud;
    return fh ? fclose((FILE *)fh) : -1;
}

static long fhost_vfs_read(void *ud, void *fh, void *buf, size_t n, int line_mode) {
    FILE *fp = (FILE *)fh;
    (void)ud;
    if (!fp) return -1;
    if (!line_mode) return (long)fread(buf, 1u, n, fp);
    {
        char *out = (char *)buf;
        size_t pos = 0u;
        int ch;
        while ((ch = fgetc(fp)) != EOF) {
            if (ch == '\n') break;
            if (ch == '\r') {
                int nx = fgetc(fp);
                if (nx != '\n' && nx != EOF) ungetc(nx, fp);
                break;
            }
            if (pos + 1u < n) out[pos++] = (char)ch;
        }
        return (long)pos;
    }
}

static long fhost_vfs_write(void *ud, void *fh, const void *buf, size_t n) {
    (void)ud;
    return fh ? (long)fwrite(buf, 1u, n, (FILE *)fh) : -1;
}

static int fhost_vfs_ctl(void *ud, void *fh, int op) {
    FILE *fp = (FILE *)fh;
    (void)ud;
    if (!fp) return -1;
    if (op == RXNANO_VFS_FLUSH) return fflush(fp);
    if (op == RXNANO_VFS_EOF)   return feof(fp) != 0;
    if (op == RXNANO_VFS_ERROR) return ferror(fp) != 0;
    return -1;
}

static const char *fhost_getenv(void *ud, const char *name) {
    (void)ud;
    return getenv(name);
}

static int fhost_parse_size(const char *s, size_t def_mul, size_t *out) {
    char *endp = NULL;
    unsigned long val;
    size_t mul = def_mul;
    if (!s || !*s || s[0] == '-') return 0;
    val = strtoul(s, &endp, 10);
    if (endp == s || val == 0ul) return 0;
    if (*endp) {
        if (*endp == 'k' || *endp == 'K') {
            mul = 1024u; endp++;
            if (*endp == 'b' || *endp == 'B') endp++;
        } else if (*endp == 'm' || *endp == 'M') {
            mul = 1024u * 1024u; endp++;
            if (*endp == 'b' || *endp == 'B') endp++;
        } else if (*endp == 'b' || *endp == 'B') {
            mul = 1u; endp++;
        }
        if (*endp != '\0') return 0;
    }
    *out = (size_t)val * mul;
    return *out >= 4096u;
}

int rxnano_forge_entry_main(int argc, char **argv, const rxnano_forge_pkg *pkg) {
    forge_host_ctx hctx;
    rxnano_host_ops ops;
    size_t arena_bytes = 256u * 1024u;
    int mem_stats = 0, force_no_jit = 0;
    int arg_idx = 1;
    unsigned char *arena_buf = NULL;
    rxnano_vm *vm = NULL;
    rxnano_forge_rt rt;
    nano_value arg_arr;
    int pass_argc = 0;
    int exit_rc = 0;
    uint32_t m, p;

    if (!pkg || pkg->proc_count == 0u) {
        fprintf(stderr, "ERROR: empty rxnano forged package\n");
        return 2;
    }

    memset(&hctx, 0, sizeof(hctx));
    for (; arg_idx < argc && argv[arg_idx][0] == '-' && argv[arg_idx][1] == '-'; arg_idx++) {
        const char *a = argv[arg_idx];
        if (strcmp(a, "--a") == 0 || strcmp(a, "--") == 0) {
            arg_idx++;
            break;
        }
        if (strcmp(a, "--h") == 0 || strcmp(a, "--?") == 0) {
            printf("cREXX Forged Nano Executable (%s, decimal=%s)\n"
                   "Wrapper Options:\n"
                   "  --h              Print this help\n"
                   "  --v              Print version & profile\n"
                   "  --c              Print MIT license\n"
                   "  --arena <size>   Initial arena size (e.g. 32K, 256K, 1M)\n"
                   "  --fixed-arena    Strict zero-malloc arena ceiling\n"
                   "  --mem-stats      Report peak stack/heap SRAM on stderr\n"
                   "  --a, --          End wrapper options\n",
                   CREXX_VERSION, RXNANO_DECIMAL_NAME);
            return 0;
        }
        if (strcmp(a, "--v") == 0) {
            printf("cREXX %s (Forged rxnano, sizeof(nano_value)=%lu B, decimal=%s%s)\n",
                   CREXX_VERSION, (unsigned long)sizeof(nano_value), RXNANO_DECIMAL_NAME,
                   (pkg->flags & RXNANO_FORGE_PKG_DEOPT_FREE) ? ", deopt-free" : "");
            return 0;
        }
        if (strcmp(a, "--c") == 0) {
            printf("cREXX License (MIT) - Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen\n");
            return 0;
        }
        if (strcmp(a, "--fixed-arena") == 0) { hctx.fixed_arena = 1; continue; }
        if (strcmp(a, "--mem-stats") == 0) { mem_stats = 1; continue; }
        if (strcmp(a, "--no-autoload") == 0) continue;
        if (strcmp(a, "--no-jit") == 0) {
            if (!pkg->interp_ops) {
                fprintf(stderr, "ERROR: forged executable was built with --strip (deopt-free mode; --no-jit unavailable)\n");
                return 2;
            }
            force_no_jit = 1;
            continue;
        }
        if (strcmp(a, "--arena") == 0) {
            if (++arg_idx >= argc || !fhost_parse_size(argv[arg_idx], 1u, &arena_bytes)) {
                fprintf(stderr, "ERROR: invalid --arena size\n");
                return 2;
            }
            continue;
        }
        if (strncmp(a, "--arena=", 8u) == 0) {
            if (!fhost_parse_size(a + 8u, 1u, &arena_bytes)) {
                fprintf(stderr, "ERROR: invalid --arena size\n");
                return 2;
            }
            continue;
        }
        break;
    }

    memset(&ops, 0, sizeof(ops));
    ops.user_data  = &hctx;
    ops.write_out  = fhost_write_out;
    ops.read_line  = fhost_read_line;
    ops.clock_us   = fhost_clock_us;
    ops.ext_alloc  = fhost_ext_alloc;
    ops.ext_free   = fhost_ext_free;
    ops.vfs_open   = fhost_vfs_open;
    ops.vfs_close  = fhost_vfs_close;
    ops.vfs_read   = fhost_vfs_read;
    ops.vfs_write  = fhost_vfs_write;
    ops.vfs_ctl    = fhost_vfs_ctl;
    ops.getenv_str = fhost_getenv;

    vm = (rxnano_vm *)malloc(rxnano_vm_struct_size());
    arena_buf = (unsigned char *)malloc(arena_bytes);
    if (!vm || !arena_buf || rxnano_init(vm, arena_buf, arena_bytes, &ops) != RXNANO_OK) {
        fprintf(stderr, "ERROR: failed initializing rxnano forged arena\n");
        free(arena_buf);
        free(vm);
        return 2;
    }

    if (pkg->replay_static_rxpa) {
        if (pkg->replay_static_rxpa(vm) != RXNANO_OK) {
            fprintf(stderr, "ERROR: failed registering static RXPA providers\n");
            rxnano_destroy(vm);
            free(arena_buf);
            free(vm);
            return 2;
        }
    }

    memset(&rt, 0, sizeof(rt));
    rt.proc_count   = pkg->proc_count;
    rt.num_lo       = UINT64_C(18); /* Default DIGITS 18, FUZZ 0 */
    rt.num_hi       = NANO_NUM_FORM_SCI | (NANO_NUM_CASE_LOWER << 8u) | (NANO_NUM_STD_COMMON << 16u);
    rt.global_epoch = 1u;
    rt.vm           = vm;
    rt.omitted_arg  = (rxnf_value *)&rt.omitted_storage;
    rt.proc_entries = pkg->fns;
    rt.pkg          = pkg;

    vm->forge_scan_roots    = forge_scan_active_roots;
    vm->forge_on_checkpoint = forge_on_checkpoint_cb;
    vm->forge_rt_ptr        = &rt;

    rt.proc_depth   = (rxn_u32 *)nano_zalloc(vm, (size_t)pkg->proc_count * sizeof(rxn_u32));
    rt.warm_frames  = (rxnano_forge_wf ***)nano_zalloc(vm, (size_t)pkg->proc_count * sizeof(rxnano_forge_wf **));
    rt.fixed_slots  = (rxnf_value ***)nano_zalloc(vm, (size_t)pkg->proc_count * sizeof(rxnf_value **));
    rt.mod_globals  = (rxnf_value **)nano_zalloc(vm, (size_t)(pkg->module_count ? pkg->module_count : 1u) * sizeof(rxnf_value *));
    rt.mod_global_ptrs = (rxnf_value ***)nano_zalloc(vm, (size_t)(pkg->module_count ? pkg->module_count : 1u) * sizeof(rxnf_value **));
    if (pkg->native_import_count > 0u) {
        uint32_t ni;
        rt.native_slot_map = (rxn_i32 *)nano_alloc(vm, (size_t)pkg->native_import_count * sizeof(rxn_i32));
        if (!rt.native_slot_map) { exit_rc = 2; goto cleanup; }
        for (ni = 0u; ni < pkg->native_import_count; ni++) rt.native_slot_map[ni] = -1;
    }
    if (!rt.proc_depth || !rt.warm_frames || !rt.fixed_slots || !rt.mod_globals || !rt.mod_global_ptrs) {
        fprintf(stderr, "ERROR: arena too small for forged runtime tables\n");
        exit_rc = 2;
        goto cleanup;
    }

    if (pkg->interp_ops && pkg->interp_ops->mount_and_link) {
        if (pkg->interp_ops->mount_and_link(&rt) != RXNANO_OK) {
            fprintf(stderr, "ERROR: failed mounting forged XIP fallback: %s\n", rxnano_last_error(vm));
            exit_rc = 2;
            goto cleanup;
        }
    } else {
        /* Pure deopt-free standalone module global allocation & cross-module export aliasing */
        for (m = 0u; m < pkg->module_count; m++) {
            uint16_t ng = pkg->modules[m].num_globals, g;
            if (ng > 0u) {
                rt.mod_globals[m] = (rxnf_value *)nano_zalloc(vm, (size_t)ng * sizeof(nano_value));
                rt.mod_global_ptrs[m] = (rxnf_value **)nano_zalloc(vm, (size_t)ng * sizeof(nano_value *));
                if (!rt.mod_globals[m] || !rt.mod_global_ptrs[m]) { exit_rc = 2; goto cleanup; }
                for (g = 0u; g < ng; g++) {
                    rt.mod_global_ptrs[m][g] = &rt.mod_globals[m][g];
                }
            }
        }
        for (m = 0u; m < pkg->exp_global_count; m++) {
            const rxnano_forge_exp_global *eg = &pkg->exp_globals[m];
            uint32_t k;
            rxnf_value *canon_slot = NULL;
            for (k = 0u; k < m; k++) {
                if (strcmp(pkg->exp_globals[k].sym, eg->sym) == 0) {
                    uint16_t om = pkg->exp_globals[k].mod_idx;
                    uint16_t og = pkg->exp_globals[k].global_idx;
                    canon_slot = &rt.mod_globals[om][og];
                    break;
                }
            }
            if (canon_slot && eg->mod_idx < pkg->module_count &&
                eg->global_idx < pkg->modules[eg->mod_idx].num_globals) {
                rt.mod_global_ptrs[eg->mod_idx][eg->global_idx] = canon_slot;
            }
        }
    }

    /* Populate per-procedure fixed_slots[p] for global register slots (L .. L+G-1) */
    for (p = 0u; p < pkg->proc_count; p++) {
        const rxnano_forge_proc_meta *pm = &pkg->procs[p];
        if (pm->globals_count > 0u && pm->mod_idx < pkg->module_count &&
            (rt.mod_global_ptrs[pm->mod_idx] || rt.mod_globals[pm->mod_idx])) {
            uint16_t nslots = pm->nominal_slots;
            uint16_t g;
            if (nslots < (uint16_t)(pm->owned_locals + pm->globals_count))
                nslots = (uint16_t)(pm->owned_locals + pm->globals_count);
            rt.fixed_slots[p] = (rxnf_value **)nano_zalloc(vm, (size_t)nslots * sizeof(nano_value *));
            if (!rt.fixed_slots[p]) { exit_rc = 2; goto cleanup; }
            for (g = 0u; g < pm->globals_count; g++) {
                rxnf_value *gp = (rt.mod_global_ptrs[pm->mod_idx] &&
                                  rt.mod_global_ptrs[pm->mod_idx][g])
                                 ? rt.mod_global_ptrs[pm->mod_idx][g]
                                 : (rt.mod_globals[pm->mod_idx]
                                    ? &rt.mod_globals[pm->mod_idx][g] : NULL);
                rt.fixed_slots[p][pm->owned_locals + g] = gp;
            }
        }
    }

    /* Run module initializers (compiled AOT first, or via interp_ops if cold) */
    if (!force_no_jit) {
        for (m = 0u; m < pkg->module_count; m++) {
            uint16_t ipid = pkg->modules[m].init_proc_id;
            if (ipid != 0xFFFFu && ipid < pkg->proc_count && rt.proc_entries[ipid]) {
                rxn_u64 ist = rt.proc_entries[ipid](&rt, NULL, 0u, NULL, NULL, NULL, NULL);
                if (ist != RXNF_OK) {
                    if (pkg->interp_ops && pkg->interp_ops->resume_deopt) {
                        (void)pkg->interp_ops->resume_deopt(&rt, &exit_rc);
                    } else {
                        exit_rc = rt.unhandled_sig ? rt.unhandled_sig : RXSIGNAL_FAILURE;
                    }
                    goto done_exec;
                }
                if (m < vm->num_modules && vm->modules[m]) vm->modules[m]->initialized = 1u;
            }
        }
    }
    if (pkg->interp_ops && pkg->interp_ops->run_cold_inits) {
        if (pkg->interp_ops->run_cold_inits(&rt) != RXNANO_OK) {
            exit_rc = RXSIGNAL_FAILURE;
            goto done_exec;
        }
    }

    /* Build Level B .string[] argument vector */
    nano_val_init(&arg_arr);
    if (argc - arg_idx > 0) {
        int rargc = argc - arg_idx, k;
        nano_obj *ao;
        if (nano_obj_set_num_attrs(vm, &arg_arr, (size_t)rargc) != RXNANO_OK) {
            exit_rc = RXSIGNAL_FAILURE;
            goto done_exec;
        }
        ao = nano_get_obj(&arg_arr);
        for (k = 0; k < rargc; k++) {
            const char *s = argv[arg_idx + k] ? argv[arg_idx + k] : "";
            if (nano_set_str(vm, ao->attrs[k], s, strlen(s)) != RXNANO_OK) {
                nano_val_clear(vm, &arg_arr);
                exit_rc = RXSIGNAL_FAILURE;
                goto done_exec;
            }
        }
        pass_argc = 1;
    }

    if (!force_no_jit && pkg->main_proc_id < pkg->proc_count && rt.proc_entries[pkg->main_proc_id]) {
        nano_value ret_cell;
        rxn_u64 st;
        nano_val_init(&ret_cell);
        st = rt.proc_entries[pkg->main_proc_id](&rt, &ret_cell,
                                                (rxn_u64)pass_argc,
                                                pass_argc ? &arg_arr : NULL,
                                                NULL, NULL, NULL);
        if (st == RXNF_OK) {
            exit_rc = (ret_cell.kind == NANO_KIND_INT64) ? (int)ret_cell.u.i64 : (int)rt.ret_int_out;
        } else if (rt.exit_requested) {
            exit_rc = rt.exit_code;
        } else if (pkg->interp_ops && pkg->interp_ops->resume_deopt && rt.deopt_bottom) {
            (void)pkg->interp_ops->resume_deopt(&rt, &exit_rc);
        } else {
            int sc = (rt.unhandled_sig > 0 && rt.unhandled_sig < RXSIGNAL_MAX)
                     ? rt.unhandled_sig : RXSIGNAL_FAILURE;
            char pbuf[160];
            snprintf(pbuf, sizeof(pbuf), "PANIC: (SIGNAL %s)\n", FORGE_SIG_NAMES[sc]);
            forge_write_host(vm, pbuf, strlen(pbuf), 1);
            exit_rc = sc;
        }
        nano_val_clear(vm, &ret_cell);
    } else if (pkg->interp_ops && pkg->interp_ops->call_cold && pkg->main_proc_id < pkg->proc_count) {
        nano_value ret_cell;
        rxn_u64 st;
        nano_val_init(&ret_cell);
        st = pkg->interp_ops->call_cold(&rt, 0u, 0u, pkg->main_proc_id,
                                        (rxnf_value *)&ret_cell, (rxn_u64)pass_argc,
                                        pass_argc ? (rxnf_value *)&arg_arr : NULL,
                                        NULL, NULL, NULL);
        exit_rc = (st == RXNF_OK) ? (int)nano_get_int(&ret_cell)
                                  : (rt.unhandled_sig ? rt.unhandled_sig : 1);
        nano_val_clear(vm, &ret_cell);
    } else {
        fprintf(stderr, "ERROR: forged package main() entry is unavailable\n");
        exit_rc = 2;
    }
    nano_val_clear(vm, &arg_arr);

done_exec:
    /* Clear standalone deopt-free module globals if not owned by vm->modules */
    if (!pkg->interp_ops && rt.mod_globals) {
        for (m = 0u; m < pkg->module_count; m++) {
            uint16_t ng = pkg->modules[m].num_globals, g;
            if (rt.mod_globals[m]) {
                for (g = 0u; g < ng; g++) {
                    nano_val_clear(vm, (nano_value *)&rt.mod_globals[m][g]);
                }
            }
        }
    }

    if (mem_stats) {
        size_t sp_peak = 0u, hp_live = 0u, ar_cap = 0u;
        size_t hp_peak = vm->heap_peak_bytes;
        rxnano_memory_stats(vm, &sp_peak, &hp_live, &ar_cap);
        fprintf(stderr,
                "[rxnano-forge-mem] stack_peak=%lu heap_peak=%lu combined_sram_peak=%lu heap_live_end=%lu initial_arena=%lu\n",
                (unsigned long)sp_peak, (unsigned long)hp_peak,
                (unsigned long)(sp_peak + hp_peak), (unsigned long)hp_live, (unsigned long)ar_cap);
    }

cleanup:
    rxnano_destroy(vm);
    free(arena_buf);
    free(vm);
    return exit_rc;
}
