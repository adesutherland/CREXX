/* Scoped owner calls keep the recycled frame on its free list. The generated
 * code uses its real value backing and private active bindings. A VM exit
 * removes each outstanding frame from the recycler before ordinary dispatch. */
RX_INLINE int rxvm_jit_owner_frame_held(const rxvm_jit_general_run *run, const stack_frame *frame) {
    for (unsigned int i = 0; i < run->owner_frame_depth; ++i)
        if (run->owner_frames[i].frame == frame) return 1;
    return 0;
}

static RXVM_HELPER_NOINLINE stack_frame *rxvm_jit_owner_prepare(
        rxvm_jit_general_run *run, const rxvm_jit_general_frame *target,
        proc_runtime *procedure, size_t argument_count, bin_code *return_pc, value *result,
        uint32_t caller_arg_base, unsigned init) {
#ifdef SAFE_RECYCLED_STACKFRAMES
    /* This test build resets every owned value during ordinary preparation. */
    (void)run; (void)target; (void)procedure; (void)argument_count; (void)return_pc; (void)result;
    (void)caller_arg_base; (void)init;
    return NULL;
#else
    rxvm_jit_virtual_bank *bank = run->virtual_bank;
    rxvm_jit_virtual_census *census = bank->report_path ? rxvm_jit_virtual_target(bank, procedure) : NULL;
    if (run->owner_frame_depth == RXVM_JIT_OWNER_FRAME_DEPTH)
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_DEPTH_LIMIT);
    if (!run->recursive_frame || target->owned_locals != (size_t)procedure->locals)
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_LAYOUT);

    const size_t extent = target->argument_reg + argument_count;
    stack_frame *frame = *procedure->frame_free_list;
    if (!frame || frame->procedure != procedure || frame->nominal_number_locals < extent)
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_SPARE);
    if (rxvm_jit_owner_frame_held(run, frame))
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_ACTIVE_RECYCLER);

    const size_t a0 = target->argument_reg - 1;
    if (!rxvm_jit_general_can_reset_a0(frame->baselocals[a0]) ||
        !rxvm_jit_can_borrow_frame_payloads(frame))
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_BACKING);

    /* Owned values retain exactly the same contents as on an ordinary warm
     * call. The already validated frame has no foreign private slots. */
    memcpy(frame->locals, frame->baselocals, target->argument_reg * sizeof(*frame->locals));
    /* A raw alias can observe the argument count independently of the
     * callee's register operands. Perform its usual activation reset. */
    value_zero(frame->locals[a0]);
    frame->locals[a0]->int_value = (rxinteger)argument_count;
    if (init & RXVM_JIT_OWNER_INIT_IDENTITIES)
        for (size_t i = 0; i < extent; ++i) frame->local_identity[i] = (uint32_t)i;

    /* Prepare the view used by native helpers and ordinary boxed children.
     * Its owner cannot become visible to the VM until the recycler releases it. */
    stack_frame *parent = run->recursive_frame;
    frame->parent = parent;
    frame->interrupt_table = parent->interrupt_table;
    frame->is_interrupt = parent->is_interrupt;
    frame->num_context = parent->num_context;
    frame->decimal = parent->decimal;
    frame->unicode = parent->unicode;
    frame->reference_lifetime_flags = 0;
    frame->number_locals = extent;

    run->owner_frames[run->owner_frame_depth++] = (rxvm_jit_owner_activation){
        .frame = frame, .census = census, .layout = target, .return_pc = return_pc,
        .return_reg = result, .caller_arg_base = caller_arg_base, .init = init,
    };
    if (census) ++census->activations;
    if (bank->report_path) ++bank->activations_started;
    return frame;
#endif
}

static RXVM_HELPER_NOINLINE void rxvm_jit_owner_return(rxvm_jit_general_run *run, stack_frame *frame) {
    rxvm_jit_owner_activation *activation = &run->owner_frames[--run->owner_frame_depth];
    rxvm_release_frame_reference_lifetimes(frame);
    if (activation->census) ++activation->census->returns;
    if (run->virtual_bank->report_path) ++run->virtual_bank->virtual_returns;
}

static int rxvm_jit_owner_publish(rxvm_jit_general_run *run) {
    for (unsigned int i = 0; i < run->owner_frame_depth; ++i) {
        const stack_frame *frame = run->owner_frames[i].frame;
        if (*frame->procedure->frame_free_list != frame) return 0;
    }
    for (unsigned int i = 0; i < run->owner_frame_depth; ++i) {
        rxvm_jit_owner_activation *activation = &run->owner_frames[i];
        stack_frame *frame = activation->frame;
        const size_t argument_reg = activation->layout->argument_reg;
        const size_t argument_count = frame->number_locals - argument_reg;
        if (!(activation->init & RXVM_JIT_OWNER_INIT_IDENTITIES))
            for (size_t r = 0; r < frame->number_locals; ++r) frame->local_identity[r] = (uint32_t)r;
        if (!(activation->init & RXVM_JIT_OWNER_INIT_ARGUMENT_BASES))
            memcpy(frame->baselocals + argument_reg, frame->locals + argument_reg,
                   argument_count * sizeof(*frame->locals));
        frame->invocation = NULL;
        frame->interrupt_stack = NULL;
        frame->signal_parent_address = SIZE_MAX;
        frame->interrupt_table_owned = 0;
        frame->decimal_loaded_here = 0;
        frame->unicode_loaded_here = 0;
        frame->is_interrupt_action = 0;
        frame->return_pc = activation->return_pc;
        frame->return_reg = activation->return_reg;
        frame->number_args = argument_count;
        frame->caller_arg_base = activation->caller_arg_base;
        *frame->procedure->frame_free_list = frame->prev_free;
        frame->prev_free = NULL;
        if (activation->census) ++activation->census->materializations;
    }
    if (run->virtual_bank->report_path) run->virtual_bank->materializations += run->owner_frame_depth;
    run->owner_frame_depth = 0;
    return 1;
}
