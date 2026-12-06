/* Recognize the bounded integer leaf in the canonical graph. Track the last
 * writer of each physical local so register reuse cannot change the proof. */
static int recursive_pair_body(const rxvm_jit_recursive_procedure *leaf,
                               rxvm_jit_direct_pair *pair)
{
    enum { ARG_LEFT = 0, ARG_RIGHT, LEFT, RIGHT, MASKED_LEFT, MASKED_RIGHT,
           VALUE, TIMES_64, RIGHT_PLUS, DIVIDED, MIXED, XOR, RESULT };
    static const struct {
        int opcode;
        unsigned first, second;
        int64_t literal;
    } shape[] = {
        { OP_ICOPY_REG_REG, ARG_LEFT, 0, 0 },
        { OP_ICOPY_REG_REG, ARG_RIGHT, 0, 0 },
        { OP_IAND_REG_REG_INT, LEFT, 0, INT64_C(4294967295) },
        { OP_IAND_REG_REG_INT, RIGHT, 0, INT64_C(4294967295) },
        { OP_IADD_REG_REG_INT, MASKED_LEFT, 0, INT64_C(2654435769) },
        { OP_IMULT_REG_REG_INT, VALUE, 0, 64 },
        { OP_IADD_REG_REG_REG, MASKED_RIGHT, TIMES_64, 0 },
        { OP_IDIV_REG_REG_INT, VALUE, 0, 4 },
        { OP_IADD_REG_REG_REG, RIGHT_PLUS, DIVIDED, 0 },
        { OP_IXOR_REG_REG_REG, VALUE, MIXED, 0 },
        { OP_IAND_REG_REG_INT, XOR, 0, INT64_C(4294967295) },
    };
    _Static_assert(sizeof(shape) / sizeof(*shape) + 2 == RXVM_JIT_DIRECT_PAIR_OPS,
                   "direct pair shape includes NUMSCI and RET");
    const rxvm_jit_general_frame *layout = &leaf->frame;
    const size_t owned = layout->owned_locals;
    if (leaf->general.count != RXVM_JIT_DIRECT_PAIR_OPS || !owned ||
        owned > RXVM_JIT_DIRECT_PAIR_LOCALS ||
        owned != (size_t)((const proc_runtime *)layout->procedure)->locals ||
        layout->locals_count != layout->argument_reg + 2)
        return 0;
    size_t index = leaf->entry_node;
    const bin_code *canonical = layout->canonical;
    const rxvm_jit_general_node *nodes = leaf->general.nodes;
    for (size_t i = 0; i < RXVM_JIT_DIRECT_PAIR_OPS; ++i) {
        if (index >= leaf->general.count) return 0;
        pair->body[i] = index;
        const rxvm_jit_general_node *node = &nodes[index];
        if (node->edge_count != (i + 1 < RXVM_JIT_DIRECT_PAIR_OPS ? 1u : 0u)) return 0;
        if (node->edge_count) index = node->edges[0].node;
    }
    const rxvm_jit_general_node *numsci = &nodes[pair->body[0]];
    if (canonical[numsci->pc].instruction.opcode != OP_NUMSCI_INT_INT_INT ||
        numsci->op != RXVM_JIT_G_NUMSCI ||
        numsci->operands[0].value.literal != 18 || numsci->operands[1].value.literal != 1 ||
        numsci->operands[2].value.literal != 1)
        return 0;

    // The global window and a0 are between the private locals and the inputs.
    unsigned last[RXVM_JIT_DIRECT_PAIR_LOCALS];
    for (size_t i = 0; i < owned; ++i) last[i] = UINT_MAX;
    for (size_t i = 0; i < sizeof(shape) / sizeof(*shape); ++i) {
        const rxvm_jit_general_node *node = &nodes[pair->body[i + 1]];
        if (canonical[node->pc].instruction.opcode != shape[i].opcode ||
            node->op == RXVM_JIT_G_UNSUPPORTED_OP || node->operand_count < 2)
            return 0;
        const size_t destination = node->operands[0].value.reg;
        const size_t source = node->operands[1].value.reg;
        if (destination >= owned) return 0;
        const unsigned writer = source < owned ? last[source] :
            source == layout->argument_reg ? ARG_LEFT :
            source == layout->argument_reg + 1 ? ARG_RIGHT : UINT_MAX;
        if (node->operand_count == 3 && node->operands[2].kind == 'R') {
            const size_t other = node->operands[2].value.reg;
            if (other >= owned || source >= owned ||
                !((last[source] == shape[i].first && last[other] == shape[i].second) ||
                  (last[source] == shape[i].second && last[other] == shape[i].first)))
                return 0;
        } else if (writer != shape[i].first ||
                   (node->operand_count == 3 && node->operands[2].value.literal != shape[i].literal)) {
            return 0;
        }
        last[destination] = (unsigned)i + LEFT;
    }
    const rxvm_jit_general_node *ret = &nodes[pair->body[RXVM_JIT_DIRECT_PAIR_OPS - 1]];
    return canonical[ret->pc].instruction.opcode == OP_RET_REG && ret->op == RXVM_JIT_G_RETURN &&
           ret->operands[0].value.reg < owned && last[ret->operands[0].value.reg] == RESULT;
}

static rxvm_jit_direct_pair *recursive_direct_pair(const rxvm_jit_recursive *group)
{
    for (size_t p = 0; p < group->count; ++p) {
        const rxvm_jit_recursive_procedure *caller = &group->procedures[p];
        if (!recursive_named_support("llirssa.persistent.bucket", caller->frame.procedure)) continue;
        const bin_code *canonical = caller->frame.canonical;
        const rxvm_jit_general_node *nodes = caller->general.nodes;
        rxvm_jit_direct_pair candidate = {.caller = p};
        size_t count = 0;
        for (size_t i = 0; i < caller->general.count; ++i) {
            const rxvm_jit_general_node *call = &nodes[i];
            if (canonical[call->pc].instruction.opcode != OP_CALL2_REG_FUNC_REG_REG) continue;
            if (count == RXVM_JIT_DIRECT_PAIR_SITES || call->op != RXVM_JIT_G_CALL ||
                call->recursive_callee == p || call->recursive_callee >= group->count ||
                (count && (call->recursive_callee != candidate.callee ||
                           nodes[candidate.calls[0]].operands[0].value.reg != call->operands[0].value.reg))) {
                count = 0;
                break;
            }
            candidate.callee = call->recursive_callee;
            candidate.calls[count++] = i;
        }
        if (count != RXVM_JIT_DIRECT_PAIR_SITES) continue;
        if (nodes[candidate.calls[0]].pc > nodes[candidate.calls[1]].pc) {
            const size_t first = candidate.calls[0];
            candidate.calls[0] = candidate.calls[1];
            candidate.calls[1] = first;
        }
        const rxvm_jit_general_node *second = &nodes[candidate.calls[1]];
        if (second->operands[0].value.reg != second->operands[1].value.reg) continue;
        const rxvm_jit_recursive_procedure *leaf = &group->procedures[candidate.callee];
        if (leaf->frame.execution != caller->frame.execution || !recursive_pair_body(leaf, &candidate))
            continue;
        rxvm_jit_direct_pair *pair = malloc(sizeof(*pair));
        if (pair) *pair = candidate;
        return pair;
    }
    return NULL;
}
