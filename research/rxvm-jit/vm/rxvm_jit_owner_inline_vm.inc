/* Private values are owned by the compiled group. No selected callee needs a
 * recycled frame or a free-list lookup on an ordinary entry or return. */
static void rxvm_jit_inline_dispose(rxvm_jit_owner_inline *plan) {
    for (size_t i = 0; i < plan->owned_count; ++i) clear_value(&plan->owned[i]);
    free(plan->owned);
}

static uintptr_t rxvm_jit_inline_begin(rxvm_jit_general_run *run, rxvm_jit_state *state) {
    rxvm_jit_owner_inline *plan = run->recursive_group->owner_inline;
    rxvm_context *vm = run->handler.context;
    if (plan->depth || run->recursive_frame->is_interrupt || run->recursive_frame->is_interrupt_action ||
        state->recursive_depth > RXVM_JIT_RECURSIVE_MAX_DEPTH - RXVM_JIT_OWNER_EDGES ||
        vm->debug_mode || vm->semantic_generation != run->direct_pair_generation ||
        vm->initialized_module_count != vm->num_modules) return 0;
    const rxvm_jit_recursive_procedure *owner = &state->recursive_procedures[plan->members[0]];
    const rxvm_jit_general_node *first_call = &owner->general.nodes[plan->calls[0]];
    if (first_call->recursive_call_form != RXVM_JIT_FIXED_CALL &&
        first_call->operands[1].value.reg + 1 + plan->arity[0] > run->recursive_frame->number_locals) return 0;
    if (!plan->owned) {
        size_t size = 0;
        for (size_t d = 0; d < RXVM_JIT_OWNER_EDGES; ++d) {
            const rxvm_jit_recursive_procedure *caller = &state->recursive_procedures[plan->members[d]];
            const rxvm_jit_general_frame *layout = &state->recursive_procedures[plan->members[d + 1]].frame;
            const rxvm_jit_general_node *call = &caller->general.nodes[plan->calls[d]];
            const bin_code *words = caller->frame.execution;
            proc_runtime *target = words[call->pc + 2].handler;
            if (!rxvm_jit_recursive_matches(target, layout) ||
                target->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT) return 0;
            plan->slots[d].target = target;
            size += layout->owned_locals + 1;
        }
        plan->owned = calloc(size, sizeof(value));
        if (!plan->owned) return 0;
        plan->owned_count = size;
        plan->dispose = rxvm_jit_inline_dispose;
        for (size_t i = 0; i < size; ++i) value_init(&plan->owned[i]);
        value *cells = plan->owned;
        for (size_t d = 0; d < RXVM_JIT_OWNER_EDGES; ++d) {
            const rxvm_jit_general_frame *layout = &state->recursive_procedures[plan->members[d + 1]].frame;
            rxvm_jit_inline_slots *slots = &plan->slots[d];
            const proc_runtime *target = slots->target;
            size_t owned = layout->owned_locals, a0 = layout->argument_reg - 1;
            for (size_t i = 0; i < owned; ++i) slots->base[i] = cells++;
            for (size_t i = owned; i < a0; ++i)
                slots->base[i] = target->binarySpace->module->globals[i - owned];
            slots->base[a0] = cells++;
        }
    }
#if RXOP_CALL_FRAME_REUSED_LOCALS_CLEAR
    for (size_t i = 0; i < plan->owned_count; ++i) value_zero(&plan->owned[i]);
#endif
    plan->anchor = run->recursive_frame;
    return (uintptr_t)plan;
}

static void rxvm_jit_inline_mark(rxvm_jit_owner_inline *plan, size_t depth) {
    while (depth) plan->slots[--depth].lifetime |= RXVM_FRAME_REFERENCE_DIRTY;
    rxvm_mark_reference_lifetime_ancestors(plan->anchor);
}

/* Fully copy the return into the already selected destination. This primitive
 * also handles a local reference even when returning a literal or no value. */
static int rxvm_jit_inline_copy(rxvm_jit_general_run *run, size_t d, value *source,
                                 const rxvm_jit_general_node *node) {
    rxvm_jit_owner_inline *plan = run->recursive_group->owner_inline;
    rxvm_jit_inline_slots *slots = &plan->slots[d];
    const proc_runtime *target = slots->target;
    const size_t a0 = run->recursive_group->procedures[plan->members[d + 1]].frame.argument_reg - 1;
    if (rxvm_native_payload_scan_required()) {
        if (!rxvm_jit_fused_can_discard(slots->base[a0])) return 0;
        for (int i = 0; i < rxvm_owned_local_count(target); ++i)
            if (!rxvm_jit_fused_can_discard(slots->base[i])) return 0;
    }
    if (node->operand_count) {
        if (node->operands[0].kind == 'I') {
            slots->result->int_value = node->operands[0].value.literal;
        } else {
            if (!source || (rxvm_native_payload_scan_required() &&
                (!rxvm_jit_fused_can_discard(source) || !rxvm_jit_fused_can_discard(slots->result)))) return 0;
            int mark_parent = slots->lifetime || source->reference_payload || source->reference_identity ||
                              source->num_attributes;
            copy_value(slots->result, source);
            if (mark_parent) rxvm_jit_inline_mark(plan, d);
        }
    }
    if (slots->lifetime) {
        size_t owned = (size_t)rxvm_owned_local_count(target);
        for (size_t r = 0; r < owned; ++r) release_value_reference_lifetime(slots->base[r]);
        release_value_reference_lifetime(slots->base[a0]);
    }
    return 1;
}

/* Some canonical opcode helpers need a frame-shaped operand interface. The
 * adapter lives only for that primitive. It is never pushed or retained as
 * an activation. A boxed sibling receives the nearest physical parent until
 * a side exit publishes the missing inline ancestors. */
static uintptr_t rxvm_jit_inline_opcode(rxvm_jit_general_run *run, rxvm_jit_state *state,
                                         size_t d, size_t index) {
    rxvm_jit_owner_inline *plan = run->recursive_group->owner_inline;
    rxvm_jit_inline_slots *slots = &plan->slots[d];
    const rxvm_jit_recursive_procedure *member = &state->recursive_procedures[plan->members[d + 1]];
    const rxvm_jit_general_node *node = &member->general.nodes[index];
    /* These scalar/descriptor primitives take only value operands. Calling
     * the same value owners as the handlers avoids constructing an opcode
     * adapter for the repeated string, reference and stamp checks. */
    const proc_runtime *target = slots->target;
    const bin_code *words = (const bin_code *)member->frame.canonical + node->pc;
    int opcode = words->instruction.opcode;
    if (opcode == OP_REQ_REG_REG_STRING || opcode == OP_RNE_REG_REG_STRING ||
        opcode == OP_REFVALID_REG_REG || opcode == OP_COPY_REG_REG || opcode == OP_IEQ_REG_REG_INT) {
        value *dest = slots->locals[words[1].index], *src = slots->locals[words[2].index];
        if (!dest || !src) return RXVM_JIT_GENERAL_HELPER_GUARD;
        if (opcode == OP_REFVALID_REG_REG) {
            if (dest->num_attributes || rxvm_value_native_ops(dest)) return RXVM_JIT_GENERAL_HELPER_GUARD;
            int valid = rxvm_reference_cell_is_valid(src->reference_payload);
            value_zero(dest);
            dest->int_value = valid;
        } else if (opcode == OP_COPY_REG_REG) {
            if (rxvm_native_payload_scan_required() &&
                (!rxvm_jit_fused_can_discard(dest) || !rxvm_jit_fused_can_discard(src)))
                return RXVM_JIT_GENERAL_HELPER_GUARD;
            copy_value(dest, src);
        } else if (opcode == OP_IEQ_REG_REG_INT) {
            if (rxvm_value_native_ops(dest)) return RXVM_JIT_GENERAL_HELPER_GUARD;
            set_int(dest, src->int_value == words[3].iconst);
        } else {
            if (!rxvm_jit_general_can_replace(dest)) return RXVM_JIT_GENERAL_HELPER_GUARD;
            string_constant *literal = (string_constant *)(target->binarySpace->const_pool +
                                                                       words[3].index);
            int equal = rxvm_loose_compare_value_const(src, literal) == 0;
            set_int(dest, opcode == OP_REQ_REG_REG_STRING ? equal : !equal);
        }
        return RXVM_JIT_GENERAL_HELPER_RETIRED;
    }
    stack_frame *anchor = plan->anchor;
    stack_frame operands = {
        .procedure = slots->target, .parent = anchor,
        .number_args = plan->arity[d], .number_locals = member->frame.argument_reg + plan->arity[d],
        .num_context = slots->numeric, .interrupt_table = anchor->interrupt_table,
        .decimal = anchor->decimal, .unicode = anchor->unicode, .caller_arg_base = UINT32_MAX,
        .baselocals = slots->base, .locals = slots->locals, .local_identity = slots->identities,
    };
    int result;
    run->recursive_frame = &operands;
    if (node->op == RXVM_JIT_G_CALL) {
        /* recursive_call reads the parent's extent and active bindings and
         * sets the boxed child's actual procedure and canonical return PC. */
        state->locals = slots->locals;
        result = rxvm_jit_recursive_call(run, state, member, node, 0);
        if (result == RXVM_JIT_GENERAL_HELPER_RETIRED) {
            run->recursive_frame->parent = anchor;
            return result;
        }
    } else if (node->op == RXVM_JIT_G_MKREF) {
        result = rxvm_jit_general_MKREF_REG_REG(run, node->pc);
        /* The descriptor's storage survives the temporary opcode adapter. */
        value *destination = slots->locals[node->operands[0].value.reg];
        if (destination && destination->reference_payload && destination->reference_payload->owner == &operands)
            destination->reference_payload->owner = slots;
    } else {
        result = node->helper(run, node->pc);
    }
    if (operands.reference_lifetime_flags & RXVM_FRAME_REFERENCE_CHAIN_COVERED)
        rxvm_jit_inline_mark(plan, d + 1);
    else slots->lifetime |= operands.reference_lifetime_flags;
    rxvm_jit_recursive_activate(run, state, anchor);
    rxvm_jit_general_bind_frame(run, anchor);
    return (uintptr_t)(intptr_t)result;
}

/* A cold exit transfers values and their target identities into canonical
 * storage. Arguments, result pointers and live bindings may point into any
 * older inline scope, including in a real sibling or its descendants. */
static value *rxvm_jit_inline_translate(const rxvm_jit_owner_inline *plan, stack_frame **real, value *v) {
    for (size_t d = 0; d < plan->depth; ++d) {
        const rxvm_jit_inline_slots *slots = &plan->slots[d];
        const proc_runtime *target = slots->target;
        size_t owned = (size_t)rxvm_owned_local_count(target);
        size_t a0 = (size_t)target->locals + target->binarySpace->globals;
        for (size_t r = 0; r < owned; ++r)
            if (v == slots->base[r]) return real[d]->baselocals[r];
        if (v == slots->base[a0]) return real[d]->baselocals[a0];
    }
    return v;
}

static void rxvm_jit_inline_move(value *destination, value *source, const void *owner, stack_frame *frame) {
    move_value(destination, source);
    if (destination->reference_identity && destination->reference_identity->owner == owner)
        destination->reference_identity->owner = frame;
}

static int rxvm_jit_inline_publish(rxvm_jit_general_run *run, rxvm_jit_state *state) {
    rxvm_jit_owner_inline *plan = run->recursive_group->owner_inline;
    stack_frame *anchor = plan->anchor, *parent = anchor, *real[RXVM_JIT_OWNER_EDGES];
    for (stack_frame *f = run->recursive_frame; f && f != anchor; f = f->parent)
        if (f->reference_lifetime_flags & RXVM_FRAME_REFERENCE_CHAIN_COVERED) {
            rxvm_jit_inline_mark(plan, plan->depth);
            break;
        }
    for (size_t d = 0; d < plan->depth; ++d) {
        rxvm_jit_inline_slots *slots = &plan->slots[d];
        const rxvm_jit_recursive_procedure *caller = &state->recursive_procedures[plan->members[d]];
        const rxvm_jit_general_node *call = &caller->general.nodes[plan->calls[d]];
        bin_code *next = (bin_code *)caller->frame.execution + call->edges[0].pc;
        real[d] = frame_f_prepare(slots->target, (int)plan->arity[d], parent, next, NULL, 0);
        if (!real[d]) {
            while (d) free_frame(real[--d]);
            return 0;
        }
        parent = real[d];
    }
    for (size_t d = 0; d < plan->depth; ++d) {
        rxvm_jit_inline_slots *slots = &plan->slots[d];
        stack_frame *frame = real[d];
        const rxvm_jit_recursive_procedure *caller = &state->recursive_procedures[plan->members[d]];
        const rxvm_jit_recursive_procedure *child = &state->recursive_procedures[plan->members[d + 1]];
        const rxvm_jit_general_frame *layout = &child->frame;
        const rxvm_jit_general_node *call = &caller->general.nodes[plan->calls[d]];
        for (size_t i = 0; i < layout->owned_locals; ++i)
            rxvm_jit_inline_move(frame->baselocals[i], slots->base[i], slots, frame);
        size_t a0 = layout->argument_reg - 1;
        rxvm_jit_inline_move(frame->baselocals[a0], slots->base[a0], slots, frame);
        for (size_t i = 0; i < plan->arity[d]; ++i)
            frame->baselocals[layout->argument_reg + i] =
                    rxvm_jit_inline_translate(plan, real, slots->base[layout->argument_reg + i]);
        for (size_t i = 0; i < frame->number_locals; ++i)
            frame->locals[i] = rxvm_jit_inline_translate(plan, real, slots->locals[i]);
        if (child->owner_frame_init & RXVM_JIT_OWNER_INIT_IDENTITIES)
            memcpy(frame->local_identity, slots->identities, frame->number_locals * sizeof(uint32_t));
        frame->caller_arg_base = call->recursive_call_form == RXVM_JIT_FIXED_CALL ? UINT32_MAX :
                (uint32_t)call->operands[1].value.reg + 1;
        frame->return_reg = rxvm_jit_inline_translate(plan, real, slots->result);
        frame->num_context = slots->numeric;
        frame->reference_lifetime_flags = slots->lifetime;
        if (caller->general.profile) ++plan->counts[d].materialized;
    }
    if (run->recursive_frame == anchor) rxvm_jit_recursive_activate(run, state, parent);
    else {
        stack_frame *boxed = run->recursive_frame;
        while (boxed && boxed != anchor) {
            for (size_t i = 0; i < boxed->number_locals; ++i) {
                boxed->locals[i] = rxvm_jit_inline_translate(plan, real, boxed->locals[i]);
                boxed->baselocals[i] = rxvm_jit_inline_translate(plan, real, boxed->baselocals[i]);
            }
            boxed->return_reg = rxvm_jit_inline_translate(plan, real, boxed->return_reg);
            if (boxed->parent == anchor) {
                boxed->parent = parent;
                break;
            }
            boxed = boxed->parent;
        }
    }
    state->recursive_depth += plan->depth;
    plan->depth = 0;
    return 1;
}
