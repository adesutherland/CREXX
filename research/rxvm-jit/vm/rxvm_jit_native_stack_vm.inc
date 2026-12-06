#include "rxvm_jit_direct_pair_vm.inc"

/* Cold bridge between scalar LLVM activations and the ordinary frame owner. */
static value *rxvm_jit_stack_leaf_value(rxvm_jit_general_run *run, rxvm_jit_state *state,
        const rxvm_jit_recursive_procedure *parent, const rxvm_jit_general_node *node) {
    const rxvm_jit_recursive_procedure *leaf = &state->recursive_procedures[node->recursive_callee];
    const rxvm_jit_general_frame *layout = &leaf->frame;
    const bin_code *call = (const bin_code *)parent->frame.execution + node->pc;
    proc_runtime *procedure = call[2].handler;
    if (state->recursive_depth >= RXVM_JIT_RECURSIVE_MAX_DEPTH ||
        !rxvm_jit_recursive_matches(procedure, layout) || procedure->locals ||
        procedure->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT ||
        !rxvm_jit_virtual_spare(run, procedure, layout, node->recursive_callee,
                               node->recursive_arity, node->recursive_call_form, NULL))
        return NULL;
    const rxvm_jit_general_node *return_node = &leaf->general.nodes[1];
    const size_t global = return_node->operands[0].value.reg;
    return global < (size_t)procedure->binarySpace->globals
        ? procedure->binarySpace->module->globals[global] : NULL;
}

static int rxvm_jit_stack_leave(rxvm_jit_general_run *run, rxvm_jit_state *state,
                                unsigned kind, int64_t integer, uint32_t status) {
    rxvm_jit_virtual_activation *activation = rxvm_jit_virtual_top(run);
    value *destination = activation->return_reg;
    if (kind && destination) {
        if (kind == 1) destination->int_value = integer;
        else {
            if (!rxvm_jit_general_can_replace(destination) || !rxvm_jit_fused_can_discard(destination))
                return 0;
            value source = {0};
            value_init(&source);
            source.int_value = integer;
            source.status.all_type_flags = status;
            copy_value(destination, &source);
        }
    }
    if (activation->census) ++activation->census->returns;
    if (run->virtual_bank->report_path) ++run->virtual_bank->virtual_returns;
    --run->virtual_depth;
    --state->recursive_depth;
    rxvm_jit_recursive_activate(run, state, run->recursive_frame);
    return 1;
}

static int rxvm_jit_stack_resume(rxvm_jit_general_run *run, rxvm_jit_state *state,
                                 const rxvm_jit_stack_spill *spill) {
    rxvm_jit_virtual_activation *activation = rxvm_jit_virtual_top(run);
    const rxvm_jit_recursive_procedure *parent = &state->recursive_procedures[state->recursive_procedure];
    for (size_t i = 0; i < activation->layout->owned_locals; ++i) {
        value *owned = &activation->owned[i];
        owned->int_value = spill->integers[i];
        owned->status.all_type_flags = spill->statuses[i];
        activation->base[i] = owned;
        activation->active[i] = (spill->linked_mask & (UINT64_C(1) << i)) ? spill->linked[i] : owned;
    }
    if (spill->leaf_node != UINT32_MAX) {
        const rxvm_jit_general_node *call = &parent->general.nodes[spill->leaf_node];
        const rxvm_jit_recursive_procedure *leaf = &state->recursive_procedures[call->recursive_callee];
        const rxvm_jit_general_node *numsci = &leaf->general.nodes[0];
        if (!rxvm_jit_recursive_call(run, state, parent, call, 1)) return 0;
        if (spill->leaf_progress) {
            numeric_context *numeric = state->recursive_numeric;
            numeric->digits = (int)numsci->operands[0].value.literal;
            numeric->fuzz = 0;
            numeric->form = 1;
            numeric->casetype = (int)numsci->operands[1].value.literal;
            numeric->standard = (int)numsci->operands[2].value.literal;
        }
    }
    return rxvm_jit_virtual_materialize(run);
}

static uintptr_t rxvm_jit_stack_control(void *opaque, rxvm_jit_state *state,
        uint32_t action, size_t first, uint64_t second, void *data) {
    rxvm_jit_general_run *run = opaque;
    const rxvm_jit_recursive_procedure *procedure =
            &state->recursive_procedures[state->recursive_procedure];
    switch (action) {
        case RXVM_JIT_INLINE_BEGIN:
            return rxvm_jit_inline_begin(run, state);
        case RXVM_JIT_INLINE_OPCODE:
            return rxvm_jit_inline_opcode(run, state, first, (size_t)second);
        case RXVM_JIT_INLINE_COPY: {
            const rxvm_jit_owner_inline *plan = run->recursive_group->owner_inline;
            const rxvm_jit_general *body = &state->recursive_procedures[plan->members[first + 1]].general;
            return rxvm_jit_inline_copy(run, first, data, &body->nodes[second]);
        }
        case RXVM_JIT_INLINE_CLEAR:
            rxvm_jit_general_reset_a0(data, first);
            return 1;
        case RXVM_JIT_INLINE_SWAP:
            rxvm_jit_swap_frame_slots(run->recursive_frame, first, (size_t)second);
            return 1;
        case RXVM_JIT_STACK_ENTER:
            return rxvm_jit_recursive_call(run, state, procedure, &procedure->general.nodes[first], 1);
        case RXVM_JIT_STACK_LEAF_VALUE:
            return (uintptr_t)rxvm_jit_stack_leaf_value(run, state, procedure,
                                                        &procedure->general.nodes[first]);
        case RXVM_JIT_STACK_STRING_EQUAL: {
            const bin_space *space = ((const proc_runtime *)procedure->frame.procedure)->binarySpace;
            const bin_code *instruction = space->binary + first;
            string_constant *constant = (string_constant *)(space->const_pool + instruction[3].index);
            return string_cmp_const(data, constant) == 0;
        }
        case RXVM_JIT_STACK_RETURN:
            return rxvm_jit_stack_leave(run, state, (unsigned)(first & 3), (int64_t)second,
                                        (uint32_t)(first >> 2));
        case RXVM_JIT_STACK_MATERIALIZE:
            return rxvm_jit_stack_resume(run, state, data);
        case RXVM_JIT_DIRECT_PAIR_GUARD:
            return (uintptr_t)rxvm_jit_direct_pair_guard(run, state, first);
        case RXVM_JIT_DIRECT_PAIR_RESUME:
            return rxvm_jit_direct_pair_resume(run, state, first, (size_t)second, data);
        default:
            return 0;
    }
}
