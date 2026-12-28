/*
 * cREXX License (MIT)
 *
 * Optional XIP .rxnbin interpreter fallback for Nano-Forge (NFG-AC-03 / NFG-AC-04).
 * Referenced ONLY when pkg->interp_ops = &rxnano_forge_interp_ops (non-stripped or
 * cold/deopt units). When pkg->interp_ops == NULL (deopt-free -s units), this file,
 * rxnano_exec.o (nano_exec_loop), rxnano_load.o, and rxnano_ops_table.o are 100%
 * dead-stripped by the linker!
 */

#include "rxnano_internal.h"
#include "rxnano_forge_rt.h"

static uint32_t interp_map_word_to_hw(const rxnano_forge_pkg *pkg,
                                      uint16_t mod_idx, uint32_t word_pc) {
    uint32_t lo = 0u, hi;
    if (!pkg || !pkg->pc_maps || pkg->pc_map_count == 0u) return 0u;
    hi = pkg->pc_map_count;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1u);
        const rxnano_forge_pc_map *e = &pkg->pc_maps[mid];
        if (e->mod_idx < mod_idx || (e->mod_idx == mod_idx && e->word_pc < word_pc)) {
            lo = mid + 1u;
        } else if (e->mod_idx > mod_idx || e->word_pc > word_pc) {
            hi = mid;
        } else {
            return e->hw_pc;
        }
    }
    if (lo < pkg->pc_map_count && pkg->pc_maps[lo].mod_idx == mod_idx) {
        return pkg->pc_maps[lo].hw_pc;
    }
    return 0u;
}

static void interp_unpack_num_ctx(uint64_t num_lo, uint32_t num_hi, nano_num_ctx *nc) {
    nc->digits   = (int32_t)(uint32_t)(num_lo & UINT64_C(0xffffffff));
    nc->fuzz     = (int16_t)(int32_t)(uint32_t)(num_lo >> 32u);
    nc->form     = (uint8_t)(num_hi & 0xffu);
    nc->casetype = (uint8_t)((num_hi >> 8u) & 0xffu);
    nc->standard = (uint8_t)((num_hi >> 16u) & 0xffu);
    if (nc->digits < 1) nc->digits = 18;
    if (nc->form < 1u || nc->form > 2u) nc->form = NANO_NUM_FORM_SCI;
    if (nc->casetype < 1u || nc->casetype > 2u) nc->casetype = NANO_NUM_CASE_LOWER;
    if (nc->standard < 1u || nc->standard > 2u) nc->standard = NANO_NUM_STD_COMMON;
}

static int interp_mount_and_link(rxnano_forge_rt *rt) {
    rxnano_vm *vm = rt->vm;
    const rxnano_forge_pkg *pkg = rt->pkg;
    int rc;
    uint32_t m;

    if (!pkg || !pkg->rxnbin_data || pkg->rxnbin_size == 0u) return RXNANO_OK;
    rc = rxnano_mount_xip(vm, pkg->rxnbin_data, pkg->rxnbin_size);
    if (rc != RXNANO_OK) return rc;
    rc = rxnano_link(vm);
    if (rc != RXNANO_OK) return rc;

    /* Alias forged module global tables directly to mounted rxnano_module globals
     * so AOT procedures and cold/deopt interpreter frames share 100% identical globals! */
    for (m = 0u; m < pkg->module_count && m < vm->num_modules; m++) {
        rt->mod_globals[m]     = vm->modules[m]->globals;
        rt->mod_global_ptrs[m] = vm->modules[m]->global_ptrs;
    }
    return RXNANO_OK;
}

static int interp_run_cold_inits(rxnano_forge_rt *rt) {
    rxnano_vm *vm = rt->vm;
    uint16_t m;
    for (m = 0u; m < vm->num_modules; m++) {
        rxnano_module *mod = vm->modules[m];
        if (mod && !mod->initialized) {
            int rc = nano_ensure_module_initialized(vm, mod);
            if (rc != RXNANO_OK) return rc;
        }
    }
    return RXNANO_OK;
}

static rxn_u64 interp_call_cold(rxnano_forge_rt *rt, rxn_u32 caller_pid, rxn_u32 return_word_pc,
                                rxn_u32 callee_pid, rxnf_value *ret_cell, rxn_u64 argc,
                                rxnf_value *a0, rxnf_value *a1, rxnf_value *a2, rxnf_value *a3) {
    rxnano_vm *vm = rt->vm;
    const rxnano_forge_pkg *pkg = rt->pkg;
    const rxnano_forge_proc_meta *pm;
    nano_value *argv_buf[RXNF_MAX_ARGS];
    nano_value scratch_ret;
    nano_value *eff_ret;
    uint32_t handle, k;
    int rc;
    (void)caller_pid;
    (void)return_word_pc;

    if (!pkg || callee_pid >= pkg->proc_count) {
        rt->deopt_oom = 1;
        return RXNF_DEOPT;
    }
    pm = &pkg->procs[callee_pid];
    if (pm->mod_idx >= vm->num_modules ||
        pm->mod_proc_idx >= vm->modules[pm->mod_idx]->num_procs) {
        rt->deopt_oom = 1;
        return RXNF_DEOPT;
    }

    if (argc > RXNF_MAX_ARGS) argc = RXNF_MAX_ARGS;
    if (argc > 0u) argv_buf[0] = (nano_value *)a0;
    if (argc > 1u) argv_buf[1] = (nano_value *)a1;
    if (argc > 2u) argv_buf[2] = (nano_value *)a2;
    if (argc > 3u) argv_buf[3] = (nano_value *)a3;
    for (k = 4u; k < (uint32_t)argc; k++) {
        argv_buf[k] = (nano_value *)rt->extra_args[k];
    }

    nano_val_init(&scratch_ret);
    eff_ret = ret_cell ? (nano_value *)ret_cell : &scratch_ret;
    handle = NANO_MAKE_BC_HANDLE(pm->mod_idx, pm->mod_proc_idx);

    rc = nano_exec_call_sync(vm, handle, (int)argc, argc ? argv_buf : NULL, eff_ret, 0);
    if (rc != RXNANO_OK) {
        nano_val_clear(vm, &scratch_ret);
        rt->unhandled_sig = vm->pending_sig ? vm->pending_sig : RXSIGNAL_FAILURE;
        rt->deopt_oom = 1;
        return RXNF_DEOPT;
    }

    rt->ret_int_out = nano_get_int(eff_ret);
    rt->ret_float_out = nano_get_float(eff_ret);
    rt->global_epoch++;
    nano_val_clear(vm, &scratch_ret);
    return RXNF_OK;
}

/* Allocate a nano_frame during leaf-to-caller AOT deoptimization unwind.
 * Because leaf deopts execute first and caller deopts unwind upward, frames
 * allocated transiently on the heap/fiber-chunk chain link parent -> child
 * cleanly so nano_frame_pop frees each frame in LIFO order! */
static void *interp_alloc_deopt_frame(rxnano_forge_rt *rt, rxn_u32 proc_id, rxn_u32 word_pc,
                                      rxn_u32 argc, rxn_u64 num_lo, rxn_u32 num_hi,
                                      int is_caller, rxn_u32 caller_arg_base) {
    rxnano_vm *vm = rt->vm;
    const rxnano_forge_pkg *pkg = rt->pkg;
    const rxnano_forge_proc_meta *pm;
    rxnano_module *mod;
    uint16_t L, G, arg_slots, total_regs, owned_count, i;
    size_t hdr_b, ptrs_b, vals_b, total_b;
    nano_fiber_chunk *chunk;
    unsigned char *mem;
    nano_frame *f;
    uint32_t hw_pc;
    uint32_t raw_wpc = word_pc;
    unsigned int fault_sig = 0u;

    if (!is_caller) {
        fault_sig = (unsigned int)(word_pc >> 27u);
        raw_wpc = word_pc & ((UINT32_C(1) << 27u) - 1u);
    }

    if (!pkg || proc_id >= pkg->proc_count) {
        rt->deopt_oom = 1;
        return NULL;
    }
    pm = &pkg->procs[proc_id];
    if (pm->mod_idx >= vm->num_modules) {
        rt->deopt_oom = 1;
        return NULL;
    }
    mod = vm->modules[pm->mod_idx];
    L = pm->owned_locals;
    G = mod->num_globals;
    arg_slots = (uint16_t)((argc > 16u ? argc : 16u) + 8u);
    total_regs = (uint16_t)(L + G + 1u + arg_slots);
    if (total_regs < pm->nominal_slots) total_regs = pm->nominal_slots;
    owned_count = (uint16_t)(L + 1u + arg_slots);

    hdr_b  = (sizeof(nano_frame) + 7u) & ~(size_t)7u;
    ptrs_b = ((size_t)total_regs * sizeof(nano_value *) + 7u) & ~(size_t)7u;
    vals_b = ((size_t)owned_count * sizeof(nano_value) + 7u) & ~(size_t)7u;
    total_b = hdr_b + ptrs_b + vals_b;

    chunk = (nano_fiber_chunk *)nano_alloc(vm, offsetof(nano_fiber_chunk, data) + total_b);
    if (!chunk) {
        rt->deopt_oom = 1;
        return NULL;
    }
    chunk->prev = NULL;
    chunk->used = total_b;
    chunk->cap  = total_b;
    mem = chunk->data;

    f = (nano_frame *)mem;
    memset(f, 0, sizeof(*f));
    f->mod         = mod;
    f->proc_idx    = pm->mod_proc_idx;
    f->num_locals  = L;
    f->num_globals = G;
    f->argc        = (uint16_t)argc;
    f->total_regs  = total_regs;
    f->owned_count = owned_count;
    f->arena_mark  = 0u;
    f->arena_chunk = chunk;
    interp_unpack_num_ctx(num_lo, num_hi, &f->num_ctx);

    f->locals = (nano_value **)(mem + hdr_b);
    f->owned  = (nano_value *)(mem + hdr_b + ptrs_b);
    memset(f->owned, 0, (size_t)owned_count * sizeof(nano_value));
    f->owned[L].kind  = NANO_KIND_INT64;
    f->owned[L].u.i64 = (int64_t)argc;

    for (i = 0u; i < total_regs; i++) {
        f->locals[i] = nano_frame_base_slot(f, i);
    }

    hw_pc = interp_map_word_to_hw(pkg, pm->mod_idx, raw_wpc);
    f->current_pc = hw_pc;

    if (!is_caller) {
        if (fault_sig != 0u && fault_sig < RXSIGNAL_MAX) {
            vm->pending_sig = (int)fault_sig;
            vm->pending_sig_mod = pm->mod_idx;
            vm->pending_sig_pc = hw_pc;
            vm->has_sig_origin = 1;
            vm->pending_sig_msg[0] = '\0';
        }
        rt->deopt_bottom     = f;
        rt->deopt_top        = f;
        rt->pending_child    = NULL;
        rt->deopt_leaf_hw_pc = hw_pc;
    } else {
        nano_frame *child = rt->deopt_top;
        if (child) {
            child->parent = f;
            child->return_pc = hw_pc;
            if (caller_arg_base != UINT32_MAX && caller_arg_base < total_regs) {
                child->caller_args = &f->locals[caller_arg_base];
            }
        }
        rt->pending_child = child;
        rt->deopt_top = f;
    }
    return f;
}

static void interp_bind_deopt_return(rxnano_forge_rt *rt, void *raw_caller, rxn_u32 ret_reg_idx) {
    nano_frame *caller = (nano_frame *)raw_caller;
    nano_frame *child  = rt->pending_child;
    if (caller && child) {
        child->return_reg = (ret_reg_idx != UINT32_MAX && ret_reg_idx < caller->total_regs)
                            ? caller->locals[ret_reg_idx] : NULL;
        /* Re-point child's argument slots into materialized caller's window if counted */
        if (child->caller_args) {
            uint16_t k;
            uint16_t base = (uint16_t)(child->num_locals + child->num_globals + 1u);
            for (k = 0u; k < child->argc && (uint32_t)(base + k) < child->total_regs; k++) {
                if (child->caller_args[k]) {
                    child->locals[base + k] = child->caller_args[k];
                }
            }
        }
    }
    rt->pending_child = NULL;
}

static int interp_resume_deopt(rxnano_forge_rt *rt, int *out_exit_rc) {
    rxnano_vm *vm = rt->vm;
    int rc;
    if (rt->deopt_oom || !rt->deopt_bottom || !rt->deopt_top) {
        if (out_exit_rc) *out_exit_rc = rt->unhandled_sig ? rt->unhandled_sig : RXSIGNAL_FAILURE;
        return RXNANO_ERR_UNHANDLED;
    }
    vm->current_frame = rt->deopt_bottom;
    vm->main_fiber.top_frame = rt->deopt_bottom;
    vm->main_fiber.state = NANO_FIBER_RUNNING;
    vm->main_fiber.is_main = 1u;
    vm->active_fiber = &vm->main_fiber;
    if (!vm->all_fibers) vm->all_fibers = &vm->main_fiber;

    rc = nano_exec_loop(vm, NULL, out_exit_rc);
    return rc;
}

static int interp_poll_checkpoint(rxnano_forge_rt *rt) {
    rxnano_vm *vm = rt->vm;
    uint32_t h;
    if (!vm->checkpoint_armed || vm->checkpoint_running) {
        rt->attn_pending = 0u;
        return 0;
    }
    vm->checkpoint_armed = 0u;
    rt->attn_pending = 0u;
    h = vm->checkpoint_proc_handle;
    if (h == 0u) return 0;
    vm->checkpoint_running = 1u;
    (void)nano_exec_call_sync(vm, h, 0, NULL, NULL, 1);
    vm->checkpoint_running = 0u;
    return 0;
}

const rxnano_forge_interp_vtable rxnano_forge_interp_ops = {
    interp_mount_and_link,
    interp_run_cold_inits,
    interp_call_cold,
    interp_alloc_deopt_frame,
    interp_bind_deopt_return,
    interp_resume_deopt,
    interp_poll_checkpoint
};
