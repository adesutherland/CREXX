/* A bounded path through the canonical graph. A native stack body only owns
 * scalar components, and borrowed values retain their actual cell address. */
struct NativeStackPlan {
    uint64_t borrowed[RXVM_JIT_RECURSIVE_MAX_NODES] = {};
    bool reachable[RXVM_JIT_RECURSIVE_MAX_NODES] = {};
    bool emitted[RXVM_JIT_RECURSIVE_MAX_NODES] = {};
};

bool scalar_leaf(const rxvm_jit_recursive &group, const rxvm_jit_general_node &call) {
    if (call.recursive_call_form != RXVM_JIT_COUNTED_CALL || call.recursive_arity ||
        call.recursive_callee < group.cycle_count || call.recursive_callee >= group.count)
        return false;
    const auto &leaf = group.procedures[call.recursive_callee];
    if (leaf.frame.owned_locals || leaf.entry_node || leaf.general.count != 2) return false;
    const auto &settings = leaf.general.nodes[0];
    const auto &result = leaf.general.nodes[1];
    return settings.op == RXVM_JIT_G_NUMSCI && settings.edges[0].node == 1 &&
           result.op == RXVM_JIT_G_RETURN && result.operand_count == 1 &&
           result.operands[0].kind == 'R' &&
           result.operands[0].value.reg < leaf.frame.argument_reg - 1;
}

bool native_stack_node(const rxvm_jit_recursive &group, const rxvm_jit_general_node &node,
        size_t owned, uint64_t &binding, bool &effectful, bool &nested) {
    const auto reg = [&](size_t operand) { return node.operands[operand].value.reg; };
    const auto borrowed = [&](size_t operand) {
        return reg(operand) >= owned || (binding & (UINT64_C(1) << reg(operand)));
    };
    switch (node.op) {
        case RXVM_JIT_G_CALL:
            if (borrowed(0) || !scalar_leaf(group, node)) return false;
            nested = true;
            return true;
        case RXVM_JIT_G_RETURN:
            return !node.operand_count || node.operands[0].kind == 'I' || !borrowed(0);
        case RXVM_JIT_G_HELPER:
            return (node.stack_helper == RXVM_JIT_STACK_HELPER_NULL && !borrowed(0)) ||
                   (node.stack_helper == RXVM_JIT_STACK_HELPER_COMPARE_STRING && borrowed(1));
        case RXVM_JIT_G_LINKATTR:
            if (reg(0) >= owned || !borrowed(1)) return false;
            binding |= UINT64_C(1) << reg(0);
            return true;
        case RXVM_JIT_G_UNLINK:
        case RXVM_JIT_G_UNLINKBR:
            if (reg(0) >= owned) return false;
            binding &= ~(UINT64_C(1) << reg(0));
            return true;
        case RXVM_JIT_G_UNLINK2:
            if (reg(0) >= owned || reg(1) >= owned) return false;
            binding &= ~((UINT64_C(1) << reg(0)) | (UINT64_C(1) << reg(1)));
            return true;
        case RXVM_JIT_G_ISETATTR:
            if (!borrowed(0)) return false;
            effectful = true;
            return true;
        case RXVM_JIT_G_IGETATTR:
            return borrowed(2);
        case RXVM_JIT_G_ASSERT_INITIALIZED:
        case RXVM_JIT_G_NUMSCI:
        case RXVM_JIT_G_SETTYPE:
        case RXVM_JIT_G_JUMP:
        case RXVM_JIT_G_BRANCH:
        case RXVM_JIT_G_TYPE_BRANCH:
        case RXVM_JIT_G_LOAD:
        case RXVM_JIT_G_COPY:
        case RXVM_JIT_G_BOOL_INT:
        case RXVM_JIT_G_ADD:
        case RXVM_JIT_G_SUB:
        case RXVM_JIT_G_MUL:
        case RXVM_JIT_G_DIV_LITERAL:
        case RXVM_JIT_G_BIT_AND:
        case RXVM_JIT_G_BIT_XOR:
        case RXVM_JIT_G_COMPARE:
        case RXVM_JIT_G_INC:
        case RXVM_JIT_G_DEC:
            return true;
        default:
            return false;
    }
}

bool plan_native_stack(const rxvm_jit_recursive &group, size_t procedure, NativeStackPlan &plan) {
    const auto &body = group.procedures[procedure];
    const size_t owned = body.frame.owned_locals;
    if (procedure < group.cycle_count || !owned || owned > RXVM_JIT_NATIVE_STACK_LOCALS)
        return false;
    llvm::SmallVector<size_t, 64> pending;
    pending.push_back(body.entry_node);
    plan.reachable[body.entry_node] = true;
    bool effectful = false, nested = false;
    for (size_t work = 0; work < pending.size(); ++work) {
        const size_t index = pending[work];
        const auto &node = body.general.nodes[index];
        uint64_t binding = plan.borrowed[index];
        if (!native_stack_node(group, node, owned, binding, effectful, nested)) continue;
        bool leaves_with_new_binding = false;
        if (binding != plan.borrowed[index]) {
            for (size_t e = 0; e < node.edge_count; ++e)
                leaves_with_new_binding |= node.edges[e].node == SIZE_MAX;
        }
        if (leaves_with_new_binding) continue;
        plan.emitted[index] = true;
        for (size_t e = 0; e < node.edge_count; ++e) {
            const size_t next = node.edges[e].node;
            if (next == SIZE_MAX) continue;
            if (plan.reachable[next]) {
                if (plan.borrowed[next] != binding) return false;
            } else {
                plan.reachable[next] = true;
                plan.borrowed[next] = binding;
                pending.push_back(next);
            }
        }
    }
    return effectful && nested;
}
