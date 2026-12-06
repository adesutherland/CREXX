/* The direct leaf holds no VM frame on success. Require the ordinary frame's
 * recycled storage to be available so a cold exit can still enter at any PC. */
static value *rxvm_jit_direct_pair_guard(const rxvm_jit_general_run *run,
        const rxvm_jit_state *state, size_t site)
{
#if RXOP_CALL_FRAME_REUSED_LOCALS_CLEAR != 0
    (void)run;
    (void)state;
    (void)site;
    return NULL;
#else
    const rxvm_jit_direct_pair *pair = run->recursive_group->direct_pair;
    const rxvm_context *vm = run->handler.context;
    if (run->virtual_depth || state->recursive_depth >= RXVM_JIT_RECURSIVE_MAX_DEPTH ||
        vm->debug_mode || vm->semantic_generation != run->direct_pair_generation ||
        vm->initialized_module_count != vm->num_modules ||
        run->recursive_frame->is_interrupt || run->recursive_frame->is_interrupt_action)
        return NULL;

    const rxvm_jit_recursive_procedure *caller = &state->recursive_procedures[pair->caller];
    const rxvm_jit_recursive_procedure *leaf = &state->recursive_procedures[pair->callee];
    const rxvm_jit_general_frame *layout = &leaf->frame;
    const rxvm_jit_general_node *node = &caller->general.nodes[pair->calls[site]];
    const bin_code *call = (const bin_code *)caller->frame.execution + node->pc;
    const proc_runtime *target = call[2].handler;
    if (!rxvm_jit_recursive_matches(target, layout) ||
        target->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT)
        return NULL;
    const stack_frame *spare = *target->frame_free_list;
    if (!spare || spare->nominal_number_locals < layout->argument_reg + 2)
        return NULL;
    // Every writable cell is private. A recycled payload can make SETINT or
    // ordinary retirement observable even in a body that uses only integers.
    for (size_t i = 0; i < layout->owned_locals; ++i)
        if (!rxvm_jit_general_can_reset_a0(spare->baselocals[i])) return NULL;
    if (!rxvm_jit_general_can_reset_a0(spare->baselocals[layout->argument_reg - 1])) return NULL;
    const rxvm_jit_general_node *ret = &leaf->general.nodes[pair->body[RXVM_JIT_DIRECT_PAIR_OPS - 1]];
    return spare->baselocals[ret->operands[0].value.reg];
#endif
}

static int rxvm_jit_direct_pair_resume(rxvm_jit_general_run *run, rxvm_jit_state *state,
        size_t site, size_t progress, const rxvm_jit_direct_pair_spill *spill)
{
    const rxvm_jit_direct_pair *pair = run->recursive_group->direct_pair;
    const rxvm_jit_recursive_procedure *caller = &state->recursive_procedures[pair->caller];
    const rxvm_jit_recursive_procedure *leaf = &state->recursive_procedures[pair->callee];
    const rxvm_jit_general_node *node = &caller->general.nodes[pair->calls[site]];
    bin_code *image = (bin_code *)caller->frame.execution;
    const bin_code *call = image + node->pc;
    stack_frame *parent = run->recursive_frame;
    value *const left = parent->locals[call[3].index];
    value *const right = parent->locals[call[4].index];
    stack_frame *child = frame_f_prepare(call[2].handler, 2, parent, image + node->edges[0].pc,
                                         parent->locals[call[1].index], 0);
    if (!child) return 0;
    const size_t arg = leaf->frame.argument_reg;
    child->baselocals[arg] = child->locals[arg] = left;
    child->baselocals[arg + 1] = child->locals[arg + 1] = right;
    if (progress) {
        const rxvm_jit_general_node *numsci = &leaf->general.nodes[pair->body[0]];
        RXVM_SET_SCIENTIFIC_CONTEXT(child, numsci->operands[0].value.literal,
                                    numsci->operands[1].value.literal, numsci->operands[2].value.literal)
    }
    for (size_t i = 0; i < leaf->frame.owned_locals; ++i)
        if (spill->written & (UINT32_C(1) << i)) child->locals[i]->int_value = spill->integers[i];
    rxvm_jit_recursive_activate(run, state, child);
    state->recursive_procedure = (uint32_t)pair->callee;
    if (++state->recursive_depth > state->recursive_peak_depth)
        state->recursive_peak_depth = state->recursive_depth;
    state->general_exit_node = (uint32_t)pair->body[progress];
    state->general_exit_reason = RXVM_JIT_G_POLL;
    state->exit_pc = leaf->general.nodes[pair->body[progress]].pc;
    return 1;
}
