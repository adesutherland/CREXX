/* Inline the verified bytecode, passing private integer writes in SSA.
 * The boxed CALL is still available until the first child opcode retires. */
void GeneralIR::emit_direct_pair(const rxvm_jit_general_node &call,
                                const rxvm_jit_direct_pair &pair, size_t site) {
    auto *fallback = add_block("pair.boxed.fallback");
    DirectValueIR result(*this, fallback);
    const auto &leaf = recursive->procedures[pair.callee];
    const auto &body = leaf.general.nodes;
    const size_t local_count = leaf.frame.owned_locals;
    const auto count = [&](size_t offset) {
        increment_recursive_node(offsetof(rxvm_jit_recursive_node_counts, direct_pair) + offset);
    };

    auto *destination = register_cell(call.operands[0].value.reg);
    auto *left = register_cell(call.operands[1].value.reg);
    auto *right = register_cell(call.operands[2].value.reg);
    result.require(ir.CreateAnd(ir.CreateIsNotNull(left), ir.CreateIsNotNull(right)));
    auto *source = ir.CreateIntToPtr(stack_action(RXVM_JIT_DIRECT_PAIR_GUARD, index(site)), pointer);
    result.require_scalar_return(source, source, destination);
    count(offsetof(rxvm_jit_direct_pair_counts, admitted));
    increment(calls);
    increment_recursive_node(offsetof(rxvm_jit_recursive_node_counts, calls));

    auto *cold = add_block("pair.materialize");
    llvm::PHINode *progress, *written, *spills[RXVM_JIT_DIRECT_PAIR_LOCALS];
    {
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        ir.SetInsertPoint(cold);
        progress = ir.CreatePHI(integer, RXVM_JIT_DIRECT_PAIR_OPS, "pair.progress");
        written = ir.CreatePHI(ir.getInt32Ty(), RXVM_JIT_DIRECT_PAIR_OPS, "pair.written");
        for (size_t r = 0; r < local_count; ++r)
            spills[r] = ir.CreatePHI(integer, RXVM_JIT_DIRECT_PAIR_OPS, "pair.local");
        auto *spill = ir.CreateAlloca(ir.getInt8Ty(), index(sizeof(rxvm_jit_direct_pair_spill)), "pair.spill");
        spill->setAlignment(llvm::Align(alignof(rxvm_jit_direct_pair_spill)));
        ir.CreateStore(written, field(spill, offsetof(rxvm_jit_direct_pair_spill, written)));
        for (size_t r = 0; r < local_count; ++r)
            ir.CreateStore(spills[r], field(spill, offsetof(rxvm_jit_direct_pair_spill, integers) +
                                           r * sizeof(int64_t)));
        count(offsetof(rxvm_jit_direct_pair_counts, exits));
        auto *restored = stack_action(RXVM_JIT_DIRECT_PAIR_RESUME, index(site), progress, spill);
        ir.CreateRet(ir.CreateSelect(ir.CreateIsNotNull(restored),
                                     ir.getInt32(RXVM_JIT_EXIT_INTERRUPT), ir.getInt32(UINT32_MAX)));
    }

    llvm::Value *locals[RXVM_JIT_DIRECT_PAIR_LOCALS] = {};
    uint32_t written_mask = 0;
    const auto read = [&](const rxvm_jit_general_operand &operand) -> llvm::Value * {
        if (operand.kind == 'I') return ir.getInt64(operand.value.literal);
        const size_t reg = operand.value.reg;
        if (reg < local_count) return locals[reg];
        return load_integer(reg == leaf.frame.argument_reg ? left : right);
    };
    for (size_t i = 0; i < RXVM_JIT_DIRECT_PAIR_OPS; ++i) {
        const auto &node = body[pair.body[i]];
        auto *predecessor = ir.GetInsertBlock();
        progress->addIncoming(ir.getInt64(i), predecessor);
        written->addIncoming(ir.getInt32(written_mask), predecessor);
        for (size_t r = 0; r < local_count; ++r)
            spills[r]->addIncoming(locals[r] ? locals[r] : ir.getInt64(0), predecessor);
        poll_to(node.pc, cold);
        if (node.op == RXVM_JIT_G_NUMSCI) continue;
        if (node.op == RXVM_JIT_G_RETURN) {
            result.assign_scalar_return(source, destination, read(node.operands[0]));
            count(offsetof(rxvm_jit_direct_pair_counts, returns));
            increment(returns);
            increment_recursive_node(offsetof(rxvm_jit_recursive_node_counts, returns));
            ir.CreateBr(edge_target(call.edges[0]));
            break;
        }
        auto *lhs = read(node.operands[1]);
        auto *rhs = node.operand_count == 3 ? read(node.operands[2]) : nullptr;
        llvm::Value *value;
        switch (node.op) {
            case RXVM_JIT_G_COPY: value = lhs; break;
            // The verified masks bound both inputs to 32 bits, so the
            // addition/multiply chain fits signed 64-bit and the divisor is 4.
            case RXVM_JIT_G_ADD: value = ir.CreateAdd(lhs, rhs); break;
            case RXVM_JIT_G_MUL: value = ir.CreateMul(lhs, rhs); break;
            case RXVM_JIT_G_DIV_LITERAL: value = ir.CreateSDiv(lhs, rhs); break;
            case RXVM_JIT_G_BIT_AND: value = ir.CreateAnd(lhs, rhs); break;
            case RXVM_JIT_G_BIT_XOR: value = ir.CreateXor(lhs, rhs); break;
            default: llvm_unreachable("verified pair opcode");
        }
        const size_t reg = node.operands[0].value.reg;
        locals[reg] = value;
        written_mask |= UINT32_C(1) << reg;
        increment(direct);
    }
    ir.SetInsertPoint(fallback);
    count(offsetof(rxvm_jit_direct_pair_counts, fallbacks));
}
