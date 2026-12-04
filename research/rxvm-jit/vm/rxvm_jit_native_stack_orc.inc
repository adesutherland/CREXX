/* Reuse the ordinary instruction lowerings over typed private slots. The
 * addresses of those slots never escape this generated invocation. */
void GeneralIR::enter_native_stack() {
    ir.SetInsertPoint(add_block("stack.entry"));
    root_locals = load_state_pointer(offsetof(rxvm_jit_state, locals));
    root_numeric = load_state_pointer(offsetof(rxvm_jit_state, recursive_numeric));
    pending = load_state_pointer(offsetof(rxvm_jit_state, pending));
    helper_context = load_state_pointer(offsetof(rxvm_jit_state, general_opaque));
    stack_control = load_state_pointer(offsetof(rxvm_jit_state, stack_control));
    empty_status = ir.CreateLoad(ir.getInt32Ty(), state_field(offsetof(rxvm_jit_state, stack_empty_status)));
    for (size_t i = 0; i < owned_stack_count(); ++i) {
        stack_i64[i] = ir.CreateAlloca(integer, nullptr, "private.i64");
        stack_status[i] = ir.CreateAlloca(ir.getInt32Ty(), nullptr, "private.status");
        stack_borrow[i] = ir.CreateAlloca(pointer, nullptr, "borrowed.cell");
        ir.CreateStore(ir.getInt64(0), stack_i64[i]);
        ir.CreateStore(empty_status, stack_status[i]);
        ir.CreateStore(llvm::ConstantPointerNull::get(pointer), stack_borrow[i]);
    }
    auto *spill = ir.CreateAlloca(ir.getInt8Ty(), index(sizeof(rxvm_jit_stack_spill)), "cold.spill");
    spill->setAlignment(llvm::Align(alignof(rxvm_jit_stack_spill)));
    stack_spill = spill;
    stack_outcome = ir.CreateAlloca(ir.getInt32Ty(), nullptr, "exit.outcome");
    if (general.profile) {
        direct = state_field(offsetof(rxvm_jit_state, general_direct));
        calls = state_field(offsetof(rxvm_jit_state, general_calls));
        returns = state_field(offsetof(rxvm_jit_state, general_returns));
        helpers = state_field(offsetof(rxvm_jit_state, general_helpers));
        auto *procedures = load_state_pointer(offsetof(rxvm_jit_state, recursive_procedures));
        auto *procedure = field(procedures, procedure_index * sizeof(rxvm_jit_recursive_procedure));
        if (recursive->procedures[procedure_index].node_counts)
            recursive_counts = ir.CreateLoad(pointer,
                field(procedure, offsetof(rxvm_jit_recursive_procedure, node_counts)));
    }
    for (size_t i = 0; i < general.count; ++i) blocks[i] = add_block("stack.bytecode");
    ir.CreateBr(blocks[recursive->procedures[procedure_index].entry_node]);

    stack_exit = add_block("stack.materialize");
    ir.SetInsertPoint(stack_exit);
    for (size_t i = 0; i < owned_stack_count(); ++i) {
        ir.CreateStore(ir.CreateLoad(integer, stack_i64[i]), field(stack_spill,
            offsetof(rxvm_jit_stack_spill, integers) + i * sizeof(int64_t)));
        ir.CreateStore(ir.CreateLoad(ir.getInt32Ty(), stack_status[i]), field(stack_spill,
            offsetof(rxvm_jit_stack_spill, statuses) + i * sizeof(uint32_t)));
        ir.CreateStore(ir.CreateLoad(pointer, stack_borrow[i]), field(stack_spill,
            offsetof(rxvm_jit_stack_spill, linked) + i * sizeof(void *)));
    }
    auto *restored = stack_action(RXVM_JIT_STACK_MATERIALIZE, index(0), nullptr, stack_spill);
    ir.CreateRet(ir.CreateSelect(ir.CreateIsNotNull(restored),
        ir.CreateLoad(ir.getInt32Ty(), stack_outcome), ir.getInt32(UINT32_MAX)));
}

llvm::Value *GeneralIR::stack_action(rxvm_jit_stack_action action, llvm::Value *first,
        llvm::Value *second, llvm::Value *data) {
    auto *type = llvm::FunctionType::get(word, {pointer, pointer, ir.getInt32Ty(), word, integer, pointer}, false);
    return ir.CreateCall(type, stack_control, {helper_context, state, ir.getInt32(action), first,
        second ? second : ir.getInt64(0), data ? data : llvm::ConstantPointerNull::get(pointer)});
}

llvm::BasicBlock *GeneralIR::native_stack_stop(const char *label, size_t pc, rxvm_jit_exit outcome,
        rxvm_jit_general_exit_reason reason, uint32_t leaf, uint32_t progress) {
    llvm::IRBuilderBase::InsertPointGuard restore(ir);
    auto *block = add_block(label);
    ir.SetInsertPoint(block);
    ir.CreateStore(index(pc), state_field(offsetof(rxvm_jit_state, exit_pc)));
    ir.CreateStore(ir.getInt32(reason), state_field(offsetof(rxvm_jit_state, general_exit_reason)));
    ir.CreateStore(ir.getInt32(leaf == UINT32_MAX ? node_index : progress),
                   state_field(offsetof(rxvm_jit_state, general_exit_node)));
    ir.CreateStore(ir.getInt32(outcome), stack_outcome);
    ir.CreateStore(ir.getInt64(native_stack->borrowed[node_index]),
                   field(stack_spill, offsetof(rxvm_jit_stack_spill, linked_mask)));
    ir.CreateStore(ir.getInt32(leaf), field(stack_spill, offsetof(rxvm_jit_stack_spill, leaf_node)));
    ir.CreateStore(ir.getInt32(progress), field(stack_spill, offsetof(rxvm_jit_stack_spill, leaf_progress)));
    ir.CreateBr(stack_exit);
    return block;
}

void GeneralIR::stack_leaf_call(const rxvm_jit_general_node &node) {
    const auto &leaf = recursive->procedures[node.recursive_callee];
    const auto &settings = leaf.general.nodes[0];
    const auto &result = leaf.general.nodes[1];
    auto *count = require_cell(register_cell(node.operands[1].value.reg), node.pc);
    guard(ir.CreateIsNull(load_integer(count)), node.pc, RXVM_JIT_G_CALL_GUARD);
    auto *borrowed_word = stack_action(RXVM_JIT_STACK_LEAF_VALUE, index(node_index));
    guard(ir.CreateIsNotNull(borrowed_word), node.pc, RXVM_JIT_G_CALL_GUARD);
    auto *borrowed = ir.CreateIntToPtr(borrowed_word, pointer);
    increment(calls);
    increment_recursive_node(offsetof(rxvm_jit_recursive_node_counts, calls));

    // The suspended parent keeps its own numeric state. The inline child's
    // NUMSCI is applied only to its reconstructed state on a cold exit.
    auto leaf_poll = [&](size_t pc, uint32_t progress) {
        auto *interrupted = native_stack_stop("stack.leaf.poll", pc, RXVM_JIT_EXIT_INTERRUPT,
                                               RXVM_JIT_G_POLL, node_index, progress);
        if (general.test_poll) {
            poll_before(pc, interrupted);
        } else {
            auto *type = ir.getIntNTy(sizeof(sig_atomic_t) * CHAR_BIT);
            auto *waiting = ir.CreateLoad(type, pending, "pending.event");
            waiting->setAlignment(llvm::Align(alignof(sig_atomic_t)));
            waiting->setAtomic(llvm::AtomicOrdering::Acquire);
            waiting->setVolatile(true);
            auto *ready = add_block("stack.leaf.ready");
            ir.CreateCondBr(ir.CreateIsNull(waiting), ready, interrupted);
            ir.SetInsertPoint(ready);
        }
    };
    leaf_poll(settings.pc, 0);
    leaf_poll(result.pc, 1);

    llvm::Value *plain = ir.getTrue();
    auto field_empty = [&](llvm::Type *type, size_t offset) {
        auto *component = ir.CreateLoad(type, field(borrowed, offset));
        plain = ir.CreateAnd(plain, ir.CreateICmpEQ(component, llvm::Constant::getNullValue(type)));
    };
    field_empty(pointer, offsetof(value, reference_identity));
    field_empty(pointer, offsetof(value, reference_payload));
    field_empty(pointer, offsetof(value, native_payload_ops));
    field_empty(pointer, offsetof(value, object_type));
    field_empty(pointer, offsetof(value, decimal_value));
    // A register COPY preserves the floating bit pattern, including -0.0.
    field_empty(ir.getIntNTy(sizeof(value::float_value) * CHAR_BIT), offsetof(value, float_value));
    field_empty(ir.getIntNTy(sizeof(value::string_length) * CHAR_BIT), offsetof(value, string_length));
    field_empty(ir.getIntNTy(sizeof(value::binary_length) * CHAR_BIT), offsetof(value, binary_length));
    field_empty(ir.getIntNTy(sizeof(value::num_attributes) * CHAR_BIT), offsetof(value, num_attributes));
    auto *accepted = add_block("stack.leaf.scalar.return");
    ir.CreateCondBr(plain, accepted, native_stack_stop("stack.leaf.copy", result.pc,
        RXVM_JIT_EXIT_GUARD, RXVM_JIT_G_RETURN_GUARD, node_index, 1));
    ir.SetInsertPoint(accepted);
    auto *destination = register_cell(node.operands[0].value.reg);
    store_integer(destination, load_integer(borrowed));
    ir.CreateStore(ir.CreateLoad(ir.getInt32Ty(), status_field(borrowed)), status_field(destination));
    increment(returns);
    increment_recursive_node(offsetof(rxvm_jit_recursive_node_counts, returns));
    ir.CreateBr(edge_target(node.edges[0]));
}

void GeneralIR::stack_ret(const rxvm_jit_general_node &node) {
    unsigned kind = 0;
    llvm::Value *scalar = ir.getInt64(0);
    llvm::Value *status = index(0);
    if (node.operand_count) {
        const auto &operand = node.operands[0];
        if (operand.kind == 'I') {
            kind = 1;
            scalar = ir.getInt64(operand.value.literal);
        } else {
            kind = 2;
            auto *cell = register_cell(operand.value.reg);
            scalar = load_integer(cell);
            status = ir.CreateZExt(ir.CreateLoad(ir.getInt32Ty(), status_field(cell)), word);
        }
    }
    auto *accepted = stack_action(RXVM_JIT_STACK_RETURN,
        ir.CreateOr(ir.CreateShl(status, index(2)), index(kind)), scalar);
    guard(ir.CreateIsNotNull(accepted), node.pc, RXVM_JIT_G_RETURN_GUARD);
    increment(returns);
    ir.CreateRet(ir.getInt32(RXVM_JIT_RECURSIVE_RETURNED));
}
