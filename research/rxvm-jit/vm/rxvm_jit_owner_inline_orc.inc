/* Clone the three canonical CFGs into the owner function. The public entries
 * for other callers keep their ordinary boxed code. Only the selected owner
 * can branch into these blocks. */
llvm::Value *GeneralIR::owner_slot(size_t edge) {
    return field(owner_data, offsetof(rxvm_jit_owner_inline, slots) + edge * sizeof(rxvm_jit_inline_slots));
}

void GeneralIR::owner_count(size_t edge, size_t offset) {
    if (general.profile)
        increment(field(owner_data, offsetof(rxvm_jit_owner_inline, counts) +
                        edge * sizeof(rxvm_jit_inline_counts) + offset));
}

void GeneralIR::enter_inline() {
    ir.SetInsertPoint(owner->entry[owner_depth - 1]);
    owner_data = ir.CreateIntToPtr(index(reinterpret_cast<uintptr_t>(recursive->owner_inline)), pointer);
    owner_slots = owner_slot(owner_depth - 1);
    root_locals = field(owner_slots, offsetof(rxvm_jit_inline_slots, locals));
    root_base = field(owner_slots, offsetof(rxvm_jit_inline_slots, base));
    root_numeric = field(owner_slots, offsetof(rxvm_jit_inline_slots, numeric));
    pending = load_state_pointer(offsetof(rxvm_jit_state, pending));
    helper_context = load_state_pointer(offsetof(rxvm_jit_state, general_opaque));
    stack_control = load_state_pointer(offsetof(rxvm_jit_state, stack_control));
    if (general.profile) {
        direct = state_field(offsetof(rxvm_jit_state, general_direct));
        helpers = state_field(offsetof(rxvm_jit_state, general_helpers));
        calls = state_field(offsetof(rxvm_jit_state, general_calls));
        returns = state_field(offsetof(rxvm_jit_state, general_returns));
        auto *procedures = load_state_pointer(offsetof(rxvm_jit_state, recursive_procedures));
        profile_recursive_body(field(procedures, procedure_index * sizeof(rxvm_jit_recursive_procedure)));
    }
    for (size_t i = 0; i < general.count; ++i) blocks[i] = add_block("owner.inline.op");
    ir.CreateBr(blocks[recursive->procedures[procedure_index].entry_node]);
}

void GeneralIR::emit_owner_call(const rxvm_jit_general_node &node) {
    const size_t d = owner_depth;
    const auto &plan = *recursive->owner_inline;
    const auto &child = recursive->procedures[plan.members[d + 1]];
    const size_t argc = plan.arity[d], arg = child.frame.argument_reg;
    const bool fixed = node.recursive_call_form == RXVM_JIT_FIXED_CALL;
    const bool typed = node.recursive_call_form == RXVM_JIT_TYPED_COUNTED_CALL ||
                       node.recursive_call_form == RXVM_JIT_TYPED_SWAPPED_CALL;
    const bool swap = node.recursive_call_form == RXVM_JIT_SWAPPED_CALL ||
                      node.recursive_call_form == RXVM_JIT_TYPED_SWAPPED_CALL;
    auto reg = [&](size_t i) { return node.operands[i].value.reg; };
    const size_t first = (swap || typed) ? reg(2) : 0, second = swap ? reg(typed ? 4 : 3) : 0;
    auto projected = [&](size_t i) {
        if (swap && i == first) return second;
        return swap && i == second ? first : i;
    };
    if (!d) {
        auto *ready = stack_action(RXVM_JIT_INLINE_BEGIN, index(0));
        guard(ir.CreateIsNotNull(ready), node.pc, RXVM_JIT_G_CALL_GUARD);
    }
    if (!fixed) {
        auto *count = require_cell(register_cell(projected(reg(1))), node.pc);
        guard(ir.CreateICmpEQ(load_integer(count), ir.getInt64(argc)), node.pc, RXVM_JIT_G_CALL_GUARD);
    }
    auto *result = require_cell(register_cell(projected(reg(0))), node.pc);
    llvm::Value *arguments[RXVM_JIT_RECURSIVE_MAX_ARGS];
    for (size_t i = 0; i < argc; ++i)
        arguments[i] = require_cell(register_cell(projected(fixed ? reg(i + 1) : reg(1) + 1 + i)), node.pc);
    if (typed) {
        auto *flags = status_field(require_cell(register_cell(first), node.pc));
        auto *old = ir.CreateLoad(ir.getInt32Ty(), flags);
        ir.CreateStore(ir.CreateOr(ir.CreateAnd(old, ir.getInt32(RXFLAGS_PUBLIC_WRITE(UINT32_MAX, node.operands[3].value.literal) ^
                                                       RXFLAGS_PUBLIC_WRITE(0, node.operands[3].value.literal))),
                                   ir.getInt32(RXFLAGS_PUBLIC_WRITE(0, node.operands[3].value.literal))), flags);
    }
    if (swap) {
        if (!d) {
            stack_action(RXVM_JIT_INLINE_SWAP, index(first), ir.getInt64(second));
        } else {
            auto exchange = [&](llvm::Value *left, llvm::Value *right, llvm::Type *type) {
                auto *a = ir.CreateLoad(type, left), *b = ir.CreateLoad(type, right);
                ir.CreateStore(b, left);
                ir.CreateStore(a, right);
            };
            exchange(register_slot(first), register_slot(second), pointer);
            auto *ids = field(owner_slots, offsetof(rxvm_jit_inline_slots, identities));
            exchange(field(ids, first * sizeof(uint32_t)), field(ids, second * sizeof(uint32_t)), ir.getInt32Ty());
        }
    }
    auto *slots = owner_slot(d);
    auto *base = field(slots, offsetof(rxvm_jit_inline_slots, base));
    auto *active = field(slots, offsetof(rxvm_jit_inline_slots, locals));
    ir.CreateStore(result, field(slots, offsetof(rxvm_jit_inline_slots, result)));
    for (size_t i = 0; i < argc; ++i)
        ir.CreateStore(arguments[i], ir.CreateGEP(pointer, base, index(arg + i)));
    ir.CreateMemCpy(active, llvm::Align(alignof(void *)), base, llvm::Align(alignof(void *)),
                    (arg + argc) * sizeof(void *));
    auto *a0 = ir.CreateLoad(pointer, ir.CreateGEP(pointer, base, index(arg - 1)));
    stack_action(RXVM_JIT_INLINE_CLEAR, index(argc), nullptr, a0);
    auto *ids = field(slots, offsetof(rxvm_jit_inline_slots, identities));
    if (child.owner_frame_init & RXVM_JIT_OWNER_INIT_IDENTITIES)
        for (size_t i = 0; i < arg + argc; ++i)
            ir.CreateStore(ir.getInt32(i), field(ids, i * sizeof(uint32_t)));
    ir.CreateMemCpy(field(slots, offsetof(rxvm_jit_inline_slots, numeric)), llvm::Align(alignof(numeric_context)),
                    root_numeric, llvm::Align(alignof(numeric_context)), sizeof(numeric_context));
    ir.CreateStore(ir.getInt8(0), field(slots, offsetof(rxvm_jit_inline_slots, lifetime)));
    ir.CreateStore(ir.getInt32(d + 1), field(owner_data, offsetof(rxvm_jit_owner_inline, depth)));
    if (general.profile) {
        if (!d || d + 1 == RXVM_JIT_OWNER_EDGES)
            ir.CreateStore(ir.getInt32(d + 1), field(owner_data, offsetof(rxvm_jit_owner_inline, reached)));
        owner_count(d, offsetof(rxvm_jit_inline_counts, entered));
    }
    ir.CreateBr(owner->entry[d]);
    ir.SetInsertPoint(owner->resume[d]);
    ir.CreateBr(edge_target(node.edges[0]));
}

void GeneralIR::emit_owner_return(const rxvm_jit_general_node &node) {
    size_t d = owner_depth - 1;
    auto *source = node.operand_count && node.operands[0].kind == 'R' ?
        register_cell(node.operands[0].value.reg) : nullptr;
    auto *ok = stack_action(RXVM_JIT_INLINE_COPY, index(d), ir.getInt64(node_index), source);
    guard(ir.CreateIsNotNull(ok), node.pc, RXVM_JIT_G_RETURN_GUARD);
    ir.CreateStore(ir.getInt32(d), field(owner_data, offsetof(rxvm_jit_owner_inline, depth)));
    ir.CreateStore(ir.getInt32(recursive->owner_inline->members[d]),
                   state_field(offsetof(rxvm_jit_state, recursive_procedure)));
    owner_count(d, offsetof(rxvm_jit_inline_counts, returned));
    if (!d && general.profile) {
        auto *reached = ir.CreateLoad(ir.getInt32Ty(), field(owner_data, offsetof(rxvm_jit_owner_inline, reached)));
        auto *counter = field(owner_data, offsetof(rxvm_jit_owner_inline, counts) +
                              offsetof(rxvm_jit_inline_counts, complete_chain));
        ir.CreateStore(ir.CreateAdd(ir.CreateLoad(integer, counter),
            ir.CreateZExt(ir.CreateICmpEQ(reached, ir.getInt32(RXVM_JIT_OWNER_EDGES)), integer)), counter);
    }
    increment_body(offsetof(rxvm_jit_recursive_body_counts, returns));
    ir.CreateBr(owner->resume[d]);
}

/* A standalone body is needed only if the VM can enter it or an emitted
 * boxed call can reach it. Traversing the copied CFGs also discovers their
 * ordinary siblings. A different caller can still need the same leaf. */
void owner_boxed_bodies(const rxvm_jit_recursive &group, bool *needed) {
    const auto &plan = *group.owner_inline;
    llvm::SmallVector<size_t, RXVM_JIT_RECURSIVE_MAX_PROCEDURES> pending;
    auto admit = [&](size_t p) {
        if (!needed[p]) {
            needed[p] = true;
            pending.push_back(p);
        }
    };
    auto scan = [&](size_t p, size_t inline_call) {
        const auto &body = group.procedures[p].general;
        for (size_t n = 0; n < body.count; ++n)
            if (body.nodes[n].op == RXVM_JIT_G_CALL && n != inline_call)
                admit(body.nodes[n].recursive_callee);
    };
    for (size_t p = 0; p < plan.entry_count; ++p) admit(p);
    while (!pending.empty()) {
        size_t p = pending.pop_back_val();
        if (p == plan.members[0]) {
            for (size_t d = 0; d <= RXVM_JIT_OWNER_EDGES; ++d)
                scan(plan.members[d], d < RXVM_JIT_OWNER_EDGES ? plan.calls[d] : SIZE_MAX);
        } else scan(p, SIZE_MAX);
    }
}
