/* Recursive code activates ordinary VM frames. Leaving the generated stack
 * for a guard or signal never pops any live VM ancestors. */
RX_INLINE int rxvm_jit_recursive_matches(const proc_runtime *procedure,
        const rxvm_jit_general_frame *descriptor) {
    const bin_space *space = procedure ? procedure->binarySpace : NULL;
    return space && space->module && procedure->frame_free_list &&
           space->binary == descriptor->canonical &&
           space->module->execution_image == descriptor->execution &&
           procedure->start == descriptor->entry_pc && procedure->locals >= 0 &&
           space->globals >= 0 &&
           (size_t)rxvm_owned_local_count(procedure) == descriptor->owned_locals &&
           (size_t)procedure->locals + (size_t)space->globals + 1 == descriptor->argument_reg;
}

RX_INLINE void rxvm_jit_recursive_activate(rxvm_jit_general_run *run,
        rxvm_jit_state *state, stack_frame *frame) {
    run->recursive_frame = frame;
    state->locals = frame->locals;
    state->recursive_base = frame->baselocals;
    state->recursive_numeric = &frame->num_context;
}

static int rxvm_jit_recursive_call(rxvm_jit_general_run *run, rxvm_jit_state *state,
        const rxvm_jit_recursive_procedure *caller, const rxvm_jit_general_node *node, int stack_only) {
    rxvm_jit_owner_inline *inlined = run->recursive_group->owner_inline;
    if (state->recursive_depth + (inlined ? inlined->depth : 0) >= RXVM_JIT_RECURSIVE_MAX_DEPTH) {
        ++state->recursive_depth_bailouts;
        return RXVM_JIT_GENERAL_HELPER_GUARD;
    }
    stack_frame *parent = run->recursive_frame;
    const rxvm_jit_recursive_procedure *child = &state->recursive_procedures[node->recursive_callee];
    const rxvm_jit_general_frame *target = &child->frame;
    bin_code *call = (bin_code *)caller->frame.execution + node->pc;
    proc_runtime *procedure = call[2].handler;
    if (!rxvm_jit_recursive_matches(procedure, target) ||
        procedure->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT)
        return RXVM_JIT_GENERAL_HELPER_GUARD;

    value **locals = state->locals;
    const size_t caller_extent = run->virtual_depth
            ? rxvm_jit_virtual_top(run)->extent : (size_t)parent->number_locals;
    value *result = locals[call[1].index];
    value *arguments[RXVM_JIT_RECURSIVE_MAX_ARGS];
    size_t argument_base = UINT32_MAX;
    size_t argument_count = node->recursive_arity;
    const int clear_result = node->recursive_call_form == RXVM_JIT_FIXED_CALL && !argument_count;
    const int typed_swap = node->recursive_call_form == RXVM_JIT_TYPED_SWAPPED_CALL;
    const int set_type = typed_swap || node->recursive_call_form == RXVM_JIT_TYPED_COUNTED_CALL;
    const int swap = typed_swap || node->recursive_call_form == RXVM_JIT_SWAPPED_CALL;
    const size_t first = swap || set_type ? call[4].index : 0;
    const size_t second = swap ? call[set_type ? 6 : 5].index : 0;
    value *typed = set_type ? locals[first] : NULL;
    if (set_type && !typed) return RXVM_JIT_GENERAL_HELPER_GUARD;
    if (node->recursive_call_form == RXVM_JIT_FIXED_CALL) {
        for (size_t i = 0; i < argument_count; ++i)
            arguments[i] = locals[call[3 + i].index];
    } else {
        const size_t count_reg = call[3].index;
        argument_base = count_reg + 1;
        value *count = swap ? rxvm_jit_general_swapped_slot(locals, count_reg, first, second)
                            : locals[count_reg];
        if (!count || count->int_value < 0 || count->int_value > RXVM_JIT_RECURSIVE_MAX_ARGS ||
            (argument_count != SIZE_MAX && count->int_value != (rxinteger)argument_count))
            return RXVM_JIT_GENERAL_HELPER_GUARD;
        argument_count = (size_t)count->int_value;
        if (argument_count < target->locals_count - target->argument_reg ||
            argument_base > caller_extent || argument_count > caller_extent - argument_base)
            return RXVM_JIT_GENERAL_HELPER_GUARD;
        for (size_t i = 0; i < argument_count; ++i) {
            const size_t reg = argument_base + i;
            arguments[i] = swap ? rxvm_jit_general_swapped_slot(locals, reg, first, second)
                                : locals[reg];
        }
        if (swap) result = rxvm_jit_general_swapped_slot(locals, call[1].index, first, second);
    }
    if (!result) return RXVM_JIT_GENERAL_HELPER_GUARD;
    if (clear_result && (result->num_attributes || rxvm_value_native_ops(result)))
        return RXVM_JIT_GENERAL_HELPER_GUARD;
    for (size_t i = 0; i < argument_count; ++i)
        if (!arguments[i]) return RXVM_JIT_GENERAL_HELPER_GUARD;

    bin_code *return_pc = (bin_code *)caller->frame.execution + node->edges[0].pc;
    if (!set_type && !clear_result && run->virtual_bank && !run->virtual_bank->owner_mode &&
        (stack_only || !run->virtual_bank->stack_mode) &&
        rxvm_jit_virtual_push(run, state, procedure, target, node->recursive_callee,
                             argument_count, node->recursive_call_form, arguments, result,
                             (uint32_t)argument_base, return_pc, stack_only)) {
        state->recursive_procedure = (uint32_t)node->recursive_callee;
        if (++state->recursive_depth > state->recursive_peak_depth)
            state->recursive_peak_depth = state->recursive_depth;
        return RXVM_JIT_GENERAL_HELPER_RETIRED;
    }
    /* A real child cannot borrow virtual storage. The caller's canonical
     * CALL will execute after the active virtual ancestors are reconstructed. */
    if (stack_only || run->virtual_depth) return RXVM_JIT_GENERAL_HELPER_GUARD;

    stack_frame *callee = NULL;
    if (node->recursive_owner_frame && run->virtual_bank && run->virtual_bank->owner_mode)
        callee = rxvm_jit_owner_prepare(run, target, procedure, argument_count, return_pc, result,
                                       (uint32_t)argument_base, child->owner_frame_init);
    const int deferred = callee != NULL;
    if (!callee) {
        stack_frame *recycled = *procedure->frame_free_list;
        if (recycled && (rxvm_jit_owner_frame_held(run, recycled) ||
                         !rxvm_jit_general_can_reset_a0(recycled->baselocals[target->argument_reg - 1]) ||
                         !rxvm_jit_can_borrow_frame_payloads(recycled)))
            return RXVM_JIT_GENERAL_HELPER_GUARD;
        callee = frame_f_prepare(procedure, (int)argument_count, parent, return_pc, result, 0);
        if (!callee) return RXVM_JIT_GENERAL_HELPER_GUARD;
    }

    /* Preparation cannot expose caller slots. Commit the call effects
     * only after allocation succeeds so a guard retries the original PC. */
    if (clear_result) value_zero(result);
    if (set_type)
        typed->status.all_type_flags = RXFLAGS_PUBLIC_WRITE(typed->status.all_type_flags,
                                                           (uint32_t)call[5].iconst);
    if (swap) rxvm_jit_swap_frame_slots(parent, first, second);
    if (!deferred) callee->caller_arg_base = (uint32_t)argument_base;
    const int set_bases = !deferred || (child->owner_frame_init & RXVM_JIT_OWNER_INIT_ARGUMENT_BASES);
    for (size_t i = 0; i < argument_count; ++i) {
        const size_t slot = target->argument_reg + i;
        callee->locals[slot] = arguments[i];
        if (set_bases) callee->baselocals[slot] = arguments[i];
    }
    rxvm_jit_recursive_activate(run, state, callee);
    state->recursive_procedure = (uint32_t)node->recursive_callee;
    if (++state->recursive_depth > state->recursive_peak_depth)
        state->recursive_peak_depth = state->recursive_depth;
    return RXVM_JIT_GENERAL_HELPER_RETIRED;
}

static int rxvm_jit_virtual_return(rxvm_jit_general_run *run, rxvm_jit_state *state,
        const rxvm_jit_general_node *node) {
    rxvm_jit_virtual_bank *bank = run->virtual_bank;
    const rxvm_jit_virtual_activation *activation = rxvm_jit_virtual_top(run);
    value *destination = activation->return_reg;
    if (destination && node->operand_count) {
        if (node->operands[0].kind == 'I') {
            destination->int_value = node->operands[0].value.literal;
        } else {
            value *source = activation->active[node->operands[0].value.reg];
            if (!rxvm_jit_virtual_plain_value(source) ||
                !rxvm_jit_general_can_replace(destination) ||
                !rxvm_jit_fused_can_discard(destination))
                return RXVM_JIT_GENERAL_HELPER_GUARD;
            copy_value(destination, source);
        }
    }

    --state->recursive_depth;
    if (--run->virtual_depth) rxvm_jit_virtual_select(state, rxvm_jit_virtual_top(run));
    else rxvm_jit_recursive_activate(run, state, run->recursive_frame);
    if (activation->census) ++activation->census->returns;
    if (bank->report_path) ++bank->virtual_returns;
    return RXVM_JIT_GENERAL_HELPER_RETIRED;
}

static void rxvm_jit_inline_mark(rxvm_jit_owner_inline *, size_t);

static int rxvm_jit_recursive_return(rxvm_jit_general_run *run, rxvm_jit_state *state,
        const rxvm_jit_general_node *node) {
    if (run->virtual_depth) return rxvm_jit_virtual_return(run, state, node);
    stack_frame *frame = run->recursive_frame;
    stack_frame *parent = frame->parent;
    const size_t a0 = state->recursive_procedures[state->recursive_procedure].frame.argument_reg - 1;
    const rxvm_jit_owner_activation *deferred = run->owner_frame_depth
        ? &run->owner_frames[run->owner_frame_depth - 1] : NULL;
    if (deferred && deferred->frame != frame) deferred = NULL;
    if (!parent || frame->is_interrupt ||
        (!deferred && (!frame->return_pc || frame->invocation || frame->interrupt_stack ||
                       frame->interrupt_table_owned || frame->is_interrupt_action)) ||
        !rxvm_jit_can_borrow_frame_payloads(frame) ||
        (rxvm_native_payload_scan_required() && !rxvm_jit_fused_can_discard(frame->baselocals[a0])))
        return RXVM_JIT_GENERAL_HELPER_GUARD;

    rxvm_jit_owner_inline *inlined = run->recursive_group->owner_inline;
    int mark_inline = (frame->reference_lifetime_flags & RXVM_FRAME_REFERENCE_CHAIN_COVERED) != 0;
    value *destination = deferred ? deferred->return_reg : frame->return_reg;
    if (destination && node->operand_count) {
        if (node->operands[0].kind == 'I') {
            destination->int_value = node->operands[0].value.literal;
        } else {
            value *source = frame->locals[node->operands[0].value.reg];
            if (!source || (rxvm_native_payload_scan_required() &&
                            (!rxvm_jit_fused_can_discard(source) ||
                             !rxvm_jit_fused_can_discard(destination))))
                return RXVM_JIT_GENERAL_HELPER_GUARD;
            const int reference_result = (frame->reference_lifetime_flags & RXVM_FRAME_REFERENCE_DIRTY) ||
                    source->reference_payload || source->reference_identity || source->num_attributes;
            copy_value(destination, source);
            if (reference_result) {
                rxvm_mark_reference_lifetime_ancestors(parent);
                mark_inline = 1;
            }
        }
    }
    if (mark_inline && inlined && inlined->depth)
        rxvm_jit_inline_mark(inlined, inlined->depth);
    if (state->recursive_depth) --state->recursive_depth;
    else run->recursive_return_pc = frame->return_pc;

    /* Decimal helpers bind the live frame lazily. Avoid leaving the provider
     * pointed at retired storage between a return and the next native helper. */
    if (parent->decimal && parent->decimal->num_context == &frame->num_context)
        rxvm_jit_general_sync_decimal(parent);
    if (deferred)
        rxvm_jit_owner_return(run, frame);
    else
        free_frame(frame);
    rxvm_jit_recursive_activate(run, state, parent);
    return RXVM_JIT_GENERAL_HELPER_RETIRED;
}

static int rxvm_jit_step_recursive(void *opaque, rxvm_jit_state *state, uint32_t node_index) {
    rxvm_jit_general_run *run = opaque;
    const rxvm_jit_recursive_procedure *procedure = &state->recursive_procedures[state->recursive_procedure];
    const rxvm_jit_general_node *node = &procedure->general.nodes[node_index];
    switch (node->op) {
        case RXVM_JIT_G_CALL: return rxvm_jit_recursive_call(run, state, procedure, node, 0);
        case RXVM_JIT_G_RETURN: return rxvm_jit_recursive_return(run, state, node);
        case RXVM_JIT_G_MKREF:
            if (run->virtual_depth) return RXVM_JIT_GENERAL_HELPER_GUARD;
            return rxvm_jit_general_MKREF_REG_REG(opaque, node->pc);
        default: return RXVM_JIT_GENERAL_HELPER_GUARD;
    }
}

#include "rxvm_jit_owner_inline_vm.inc"
#include "rxvm_jit_native_stack_vm.inc"
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
#include "rxvm_jit_call_entry_vm.inc"
#endif

static RXVM_HELPER_NOINLINE rxvm_jit_general_result_kind rxvm_jit_execute_recursive(
        const rxvm_jit_site *site, rxvm_context *vm, stack_frame *root,
        rxvm_jit_poll_state *poll, value **interrupt_object, value *diagnostic_owners,
        value *scratch, rxvm_jit_call_boundary *boundary, rxvm_jit_general_result *result) {
    const rxvm_jit_recursive *group = site->region.recursive;
    const rxvm_jit_recursive_procedure *procedure = &group->procedures[site->recursive_procedure];
    if (!root->locals || root->number_locals < procedure->frame.locals_count ||
        !rxvm_jit_recursive_matches(root->procedure, &procedure->frame) ||
        vm->initialized_module_count != vm->num_modules)
        return RXVM_JIT_GENERAL_RETRY;

    rxvm_jit_general_run run = {
        .frame = root, .scratch = scratch, .virtual_bank = boundary->virtual_bank,
        .recursive_group = group, .direct_pair_generation = vm->semantic_generation,
    };
    run.decimal_allowed = rxvm_jit_owned_decimal_provider(vm, root);
    if (root->decimal && !run.decimal_allowed) return RXVM_JIT_GENERAL_RETRY;
    rxvm_jit_prepare_general(&run, vm, poll->pending, interrupt_object, diagnostic_owners);
    rxvm_jit_state state = {
        .pending = poll->pending, .general_opaque = &run, .general_step = rxvm_jit_step_recursive,
        .stack_control = group->direct_pair || group->owner_inline || (run.virtual_bank && run.virtual_bank->stack_mode)
            ? rxvm_jit_stack_control : NULL,
        .stack_empty_status = run.virtual_bank ? run.virtual_bank->empty_status : 0,
        .recursive_procedures = group->procedures, .recursive_procedure = site->recursive_procedure,
        .recursive_node = site->recursive_node, .general_exit_node = UINT32_MAX,
    };
    rxvm_jit_recursive_activate(&run, &state, root);
    const uint32_t outcome = site->program.entry(&state, rxvm_jit_poll_pending, poll);
    if (group->owner_inline && group->owner_inline->depth && !rxvm_jit_inline_publish(&run, &state)) {
        result->frame = run.recursive_frame;
        return RXVM_JIT_GENERAL_INVALID;
    }
    if (run.owner_frame_depth && !rxvm_jit_owner_publish(&run)) {
        result->frame = run.recursive_frame;
        return RXVM_JIT_GENERAL_INVALID;
    }
    if (run.virtual_depth && !rxvm_jit_virtual_materialize(&run)) {
        result->frame = run.recursive_frame;
        return RXVM_JIT_GENERAL_INVALID;
    }
    stack_frame *active = run.recursive_frame;
    const bin_space *space = active->procedure->binarySpace;
    bin_code *image = space->module->execution_image;
    const int returned = outcome == RXVM_JIT_RECURSIVE_RETURNED;
    int valid;
    if (returned) {
        const uintptr_t base = (uintptr_t)image;
        const uintptr_t address = (uintptr_t)run.recursive_return_pc;
        const uintptr_t offset = address - base;
        valid = !state.recursive_depth && address >= base && offset % sizeof(bin_code) == 0 &&
                offset / sizeof(bin_code) < space->inst_size;
        if (valid) state.exit_pc = offset / sizeof(bin_code);
    } else {
        valid = outcome <= RXVM_JIT_EXIT_GUARD && state.exit_pc < space->inst_size &&
                state.recursive_procedure < group->count &&
                rxvm_jit_recursive_matches(active->procedure,
                    &group->procedures[state.recursive_procedure].frame);
    }
    if (outcome == RXVM_JIT_EXIT_SIGNAL) {
        valid = valid && run.fault.code && run.fault_pc == image + state.exit_pc && run.next_pc &&
                run.next_pc >= image && run.next_pc < image + space->inst_size;
    } else {
        valid = valid && !run.fault.code && !run.fault_pc;
    }
    rxvm_jit_general_sync_decimal(active);
    if (!valid) {
        clear_value(&run.fault.payload);
        return RXVM_JIT_GENERAL_INVALID;
    }
    if (boundary->recursive_observation) {
        if (boundary->recursive_observation == RXVM_JIT_RECURSIVE_OBSERVE_PROFILE) {
            rxvm_jit_site_record(site, returned ? RXVM_JIT_EXIT_RESUME : outcome, &state);
        } else {
            *boundary->recursive_witness = 1;
            boundary->recursive_observation = RXVM_JIT_RECURSIVE_OBSERVE_NONE;
        }
    }
    *result = (rxvm_jit_general_result) {
        .frame = active, .pc = state.exit_pc, .outcome = outcome,
        .retry_instruction = outcome == RXVM_JIT_EXIT_GUARD ||
                    (outcome == RXVM_JIT_EXIT_RESUME && state.general_exit_reason == RXVM_JIT_G_UNSUPPORTED),
        .profiled_work = state.general_direct || state.general_helpers || state.general_calls ||
                         state.general_returns,
        .fault_pc = run.fault_pc, .next_pc = run.next_pc, .fault = run.fault,
    };
    return RXVM_JIT_GENERAL_FINISHED;
}
