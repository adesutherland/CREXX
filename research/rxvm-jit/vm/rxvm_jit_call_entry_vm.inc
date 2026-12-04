/* An interpreted direct call can enter the same typed body as generated
 * callers. The ordinary VM owns declined calls and all reconstructed exits. */
static RXVM_HELPER_NOINLINE int rxvm_jit_enter_native_call(
        rxvm_jit_call_boundary *boundary, const rxvm_jit_site *site, rxvm_context *vm,
        stack_frame *caller, proc_runtime *procedure, bin_code *call, bin_code *return_pc,
        value *result, rxinteger count, value *const *arguments, size_t argument_base,
        unsigned form, volatile sig_atomic_t *pending, rxvm_jit_call_resume *resume) {
    rxvm_jit_call_entry_cache *cache = boundary->native_entries;
    const proc_runtime *owner = caller->procedure;
    const module *module = owner->binarySpace->module;
    const size_t call_pc = (size_t)(call - module->execution_image);
    const rxvm_jit_recursive *group = site->region.recursive;
    const size_t selected = site->program.stack_procedure;
    const rxvm_jit_recursive_procedure *target = &group->procedures[selected];
    const rxvm_jit_general_frame *layout = &target->frame;
    rxvm_jit_call_entry_outcome reason;
    unsigned materialized = 0;
    if (form == RXVM_JIT_SWAPPED_CALL) {
        reason = RXVM_JIT_CALL_ENTRY_UNSUPPORTED;
        goto record;
    }
    if (cache->probe_only) {
        reason = RXVM_JIT_CALL_ENTRY_PROBE;
        goto record;
    }
    if (caller->is_interrupt || caller->is_interrupt_action || vm->debug_mode ||
        vm->initialized_module_count != vm->num_modules || rxvm_compatibility_pending_load(pending) ||
        (caller->decimal && !rxvm_jit_owned_decimal_provider(vm, caller)) ||
        !rxvm_jit_recursive_matches(procedure, layout)) {
        reason = RXVM_JIT_CALL_ENTRY_STATE;
        goto record;
    }
    if (!result || count < 0 || count > NOMINAL_NUM_ARGS ||
        (form == RXVM_JIT_COUNTED_CALL &&
         (argument_base > UINT32_MAX || !rxvm_call_count_fits(caller, count, argument_base)))) {
        reason = RXVM_JIT_CALL_ENTRY_ARGUMENTS;
        goto record;
    }
    if (form == RXVM_JIT_COUNTED_CALL) arguments = caller->locals + argument_base;
    for (rxinteger i = 0; i < count; ++i) {
        if (!arguments[i]) {
            reason = RXVM_JIT_CALL_ENTRY_ARGUMENTS;
            goto record;
        }
    }

    rxvm_jit_general_run run = {
        .recursive_frame = caller, .virtual_bank = boundary->virtual_bank, .recursive_group = group,
    };
    rxvm_jit_poll_state poll = {pending};
    rxvm_jit_state state = {
        .pending = pending, .general_opaque = &run, .stack_control = rxvm_jit_stack_control,
        .stack_empty_status = run.virtual_bank->empty_status, .recursive_numeric = &caller->num_context,
        .recursive_procedures = group->procedures, .recursive_procedure = (uint32_t)selected,
        .recursive_depth = 1, .general_exit_node = UINT32_MAX,
    };
    if (!rxvm_jit_virtual_push(&run, &state, procedure, layout, selected, (size_t)count,
                              form, arguments, result, (uint32_t)argument_base, return_pc, 1)) {
        reason = RXVM_JIT_CALL_ENTRY_SPARE;
        goto record;
    }

    uint32_t outcome = site->program.stack_entry(&state, rxvm_jit_poll_pending, &poll,
                                                  (uint32_t)target->entry_node);
    resume->frame = run.recursive_frame;
    if (outcome == RXVM_JIT_RECURSIVE_RETURNED && !run.virtual_depth && !state.recursive_depth &&
        resume->frame == caller) {
        reason = RXVM_JIT_CALL_ENTRY_RETURNED;
        resume->instruction = return_pc;
        goto record;
    }

    /* The scalar body materializes its own exits. Check the active procedure
     * before exposing its selected PC to the ordinary signal dispatcher. */
    for (const stack_frame *frame = resume->frame; frame && frame != caller; frame = frame->parent)
        ++materialized;
    reason = RXVM_JIT_CALL_ENTRY_INVALID;
    if (!materialized || run.virtual_depth || state.recursive_procedure >= group->count ||
        (outcome != RXVM_JIT_EXIT_GUARD && outcome != RXVM_JIT_EXIT_RESUME &&
         outcome != RXVM_JIT_EXIT_INTERRUPT)) goto record;
    const rxvm_jit_general_frame *exit_layout = &group->procedures[state.recursive_procedure].frame;
    const proc_runtime *active = resume->frame->procedure;
    if (!rxvm_jit_recursive_matches(active, exit_layout) || state.exit_pc < active->start ||
        state.exit_pc >= active->end || state.exit_pc >= active->binarySpace->inst_size) goto record;
    resume->instruction = active->binarySpace->module->execution_image + state.exit_pc;
    if (resume->instruction->instruction.opcode == RXVM_PRIVATE_JIT_LOOP) {
        const rxvm_jit_site *patched =
                rxvm_jit_loop_installed(boundary->sites, active, resume->instruction);
        if (patched) rxvm_jit_loop_restore(patched);
    }
    rxvm_jit_general_sync_decimal(resume->frame);
    reason = outcome == RXVM_JIT_EXIT_INTERRUPT ? RXVM_JIT_CALL_ENTRY_INTERRUPT : RXVM_JIT_CALL_ENTRY_GUARD;

record:
    if (cache->report)
        rxvm_jit_call_entry_record(cache, site, owner, call_pc, call->instruction.opcode, reason, materialized);
    if (reason == RXVM_JIT_CALL_ENTRY_INVALID) return -1;
    return reason >= RXVM_JIT_CALL_ENTRY_RETURNED;
}
