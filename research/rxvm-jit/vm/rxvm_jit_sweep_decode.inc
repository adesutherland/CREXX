/* Complete Bounce method and its resolved bytecode intabs callee. */
static size_t sweep_node_index(const rxvm_jit_sweep_node *nodes, size_t count, size_t pc)
{
    for (size_t i = 0; i < count; ++i)
        if (nodes[i].pc == pc) return i;
    return SIZE_MAX;
}

static int sweep_abs_binding(rxvm_jit_fused_sweep *sweep, const proc_runtime *abs)
{
    if (!abs || !abs->binarySpace || !abs->binarySpace->module ||
        abs->start >= abs->binarySpace->inst_size || abs->locals <= 0 ||
        abs->binarySpace->globals < 0)
        return 0;
    if (sweep->abs_procedure) return abs == sweep->abs_procedure;
    sweep->abs_procedure = abs;
    sweep->abs_entry_pc = abs->start;
    sweep->abs_locals_count = (size_t)abs->locals;
    sweep->abs_argument_reg = sweep->abs_locals_count + (size_t)abs->binarySpace->globals + 1;
    return 1;
}

static const char *sweep_decode_node(const module_sites *image, size_t locals,
        size_t receiver, rxvm_jit_method *method, rxvm_jit_fused_sweep *sweep,
        rxvm_jit_sweep_node *node)
{
    const bin_code *code = image->canonical + node->pc;
    const opcode_layout *layout = &layouts[code->instruction.opcode];
    const size_t next = node->pc + (size_t)code->instruction.no_ops + 1;
    node->edges[0] = next;
    node->edges[1] = SIZE_MAX;
    node->arm = SIZE_MAX;
    size_t n = 0;
    for (size_t i = 0; layout->operands[i]; ++i) {
        if (layout->operands[i] != 'R') continue;
        const size_t reg = code[i + 1].index;
        if (n == sizeof(node->operands) / sizeof(node->operands[0]) ||
            (reg >= locals && reg != receiver))
            return "sweep-register-range";
        node->operands[n++] = reg;
        if (method && reg > method->max_reg) method->max_reg = reg;
    }

    switch (code->instruction.opcode) {
    case OP_LOAD_REG_INT:
        node->op = RXVM_JIT_SWEEP_LOAD;
        node->literal = code[2].iconst;
        break;
    case OP_LINKATTR1_REG_REG_INT:
        if (!method || node->operands[1] != receiver || node->operands[0] == receiver ||
            code[3].iconst > INT_MAX || !method_field(method, code[3].iconst))
            return "sweep-attribute-range";
        node->op = RXVM_JIT_SWEEP_LINKATTR;
        node->literal = code[3].iconst;
        break;
    case OP_IADD_REG_REG_REG:
        node->op = RXVM_JIT_SWEEP_IADD;
        break;
    case OP_UNLINK_REG:
        if (!method || node->operands[0] == receiver) return "sweep-unlink-register";
        node->op = RXVM_JIT_SWEEP_UNLINK;
        break;
    case OP_UNLINKN_REG_REG:
        if (!method || node->operands[0] == receiver || node->operands[1] == receiver)
            return "sweep-unlink-register";
        node->op = RXVM_JIT_SWEEP_UNLINK2;
        break;
    case OP_ISETATTR1_REG_INT_REG:
        if (!method || node->operands[0] != receiver || !method_field(method, code[2].iconst))
            return "sweep-attribute-range";
        node->op = RXVM_JIT_SWEEP_ISETATTR;
        node->literal = code[2].iconst;
        break;
    case OP_IGT_REG_REG_INT:
        node->op = RXVM_JIT_SWEEP_IGT;
        node->literal = code[3].iconst;
        break;
    case OP_ILT_REG_REG_INT:
        node->op = RXVM_JIT_SWEEP_ILT;
        node->literal = code[3].iconst;
        break;
    case OP_IEQ_REG_REG_INT:
        node->op = RXVM_JIT_SWEEP_IEQ;
        node->literal = code[3].iconst;
        break;
    case OP_BRF_ID_REG:
        node->op = RXVM_JIT_SWEEP_BRF;
        node->edges[0] = code[1].index;
        node->edges[1] = next;
        break;
    case OP_BGE_ID_REG_INT:
        node->op = RXVM_JIT_SWEEP_BGE;
        node->literal = code[3].iconst;
        node->edges[0] = code[1].index;
        node->edges[1] = next;
        break;
    case OP_BNE_ID_REG_REG:
        node->op = RXVM_JIT_SWEEP_BNE_REG;
        node->edges[0] = code[1].index;
        node->edges[1] = next;
        break;
    case OP_BNE_ID_REG_INT:
        node->op = RXVM_JIT_SWEEP_BNE;
        node->literal = code[3].iconst;
        node->edges[0] = code[1].index;
        node->edges[1] = next;
        break;
    case OP_BR_ID:
        node->op = RXVM_JIT_SWEEP_BR;
        node->edges[0] = code[1].index;
        break;
    case OP_ISUB_REG_REG_REG:
        node->op = RXVM_JIT_SWEEP_ISUB_REG;
        break;
    case OP_ISUB_REG_INT_REG:
        node->op = RXVM_JIT_SWEEP_ISUB;
        node->literal = code[2].iconst;
        break;
    case OP_SWAPCALL_REG_FUNC_REG_REG_REG: {
        const size_t result = node->operands[0], count = node->operands[1];
        const size_t source = node->operands[2], window = node->operands[3];
        if (!method || !image->execution || count >= locals || window >= locals ||
            window != count + 1 || result >= locals || source >= locals ||
            result == source || result == window || result == count ||
            source == window || source == count ||
            !sweep_abs_binding(sweep, image->execution[node->pc + 2].handler))
            return "sweep-call-binding";
        node->op = RXVM_JIT_SWEEP_SWAPCALL;
        break;
    }
    case OP_SWAP_REG_REG:
        if (!method || node->operands[0] == receiver || node->operands[1] == receiver)
            return "sweep-swap-register";
        node->op = RXVM_JIT_SWEEP_SWAP;
        break;
    case OP_NUMSCI_INT_INT_INT:
        if (method || node->pc != sweep->abs_entry_pc || code[1].iconst < 5 ||
            code[2].iconst < 1 || code[2].iconst > 2 ||
            code[3].iconst < 1 || code[3].iconst > 2)
            return "sweep-numeric-context";
        node->op = RXVM_JIT_SWEEP_NUMSCI;
        break;
    case OP_SIGNAL_STRING_STRING:
        if (method) return "sweep-unsupported-method-effect";
        node->op = RXVM_JIT_SWEEP_SIGNAL;
        break;
    case OP_RET_REG:
        node->op = RXVM_JIT_SWEEP_RET;
        node->edges[0] = SIZE_MAX;
        break;
    default:
        return "sweep-unsupported-opcode";
    }
    return NULL;
}

static const char *sweep_decode_graph(const module_sites *image, size_t start, size_t end,
        size_t locals, size_t receiver, rxvm_jit_method *method, rxvm_jit_fused_sweep *sweep,
        rxvm_jit_sweep_node *nodes, size_t *count, size_t capacity, size_t *blocked_pc)
{
    for (size_t pc = start; pc < end;) {
        *blocked_pc = pc;
        const bin_code *code = image->canonical + pc;
        if (!(image->words[pc] & WORD_INSTRUCTION) ||
            (size_t)code->instruction.no_ops >= end - pc)
            return "sweep-instruction-boundary";
        if (pc != start) {
            const char *root = interior_root_reason(image->words[pc]);
            if (root) return root;
        }
        if (*count == capacity) return "sweep-region-budget";
        rxvm_jit_sweep_node *node = &nodes[(*count)++];
        node->pc = pc;
        const char *refusal = sweep_decode_node(image, locals, receiver, method, sweep, node);
        if (refusal) return refusal;
        pc += (size_t)code->instruction.no_ops + 1;
    }

    unsigned char reached[RXVM_JIT_SWEEP_MAX_METHOD] = {1};
    for (size_t i = 0; i < *count; ++i) {
        rxvm_jit_sweep_node *node = &nodes[i];
        *blocked_pc = node->pc;
        if (!reached[i]) return "sweep-unreachable-node";
        for (size_t e = 0; e < 2; ++e) {
            if (node->edges[e] == SIZE_MAX) continue;
            size_t successor = sweep_node_index(nodes, *count, node->edges[e]);
            if (successor == SIZE_MAX || successor <= i) return "sweep-graph-edge";
            node->edges[e] = successor;
            reached[successor] = 1;
        }
    }

    /* Roots by handler and table are already marked. Check origin of the
     * remaining direct branches instead of rejecting internal merges. */
    for (size_t pc = 0; pc < image->owner->segment.inst_size;) {
        const bin_code *code = image->canonical + pc;
        const opcode_layout *layout = &layouts[code->instruction.opcode];
        size_t operands = (size_t)code->instruction.no_ops;
        if ((pc < start || pc >= end) && (layout->flow == FLOW_COND || layout->flow == FLOW_JUMP)) {
            for (size_t i = 0; i < operands; ++i) {
                if (layout->operands[i] != 'L') continue;
                size_t target = code[i + 1].index;
                if (target > start && target < end) {
                    *blocked_pc = target;
                    return "sweep-external-interior-entry";
                }
            }
        }
        pc += operands + 1;
    }
    *blocked_pc = SIZE_MAX;
    return NULL;
}

static int sweep_mark_arm(rxvm_jit_fused_sweep *sweep, size_t arm, size_t call,
                          size_t return_reg)
{
    rxvm_jit_sweep_node *nodes = sweep->method;
    const int high = arm % 2 == 0;
    const size_t position = arm < 2 ? 1 : 3;
    const size_t velocity = position + 1;
    const size_t finish = call + (high ? 5 : 4);
    if (call < 7 || finish >= sweep->method_count) return 0;

    const rxvm_jit_sweep_node *comparison = &nodes[call - 7];
    const rxvm_jit_sweep_node *branch = &nodes[call - 5];
    const rxvm_jit_sweep_node *clamp = &nodes[call - 4];
    const rxvm_jit_sweep_node *position_write = &nodes[call - 3];
    const rxvm_jit_sweep_node *velocity_link = &nodes[call - 2];
    const rxvm_jit_sweep_node *argc = &nodes[call - 1];
    const rxvm_jit_sweep_node *invoke = &nodes[call];
    const rxvm_jit_sweep_node *swap = &nodes[call + 1];
    const rxvm_jit_sweep_node *unlink = &nodes[call + 2];
    const rxvm_jit_sweep_node *velocity_write = &nodes[finish - 1];
    rxvm_jit_sweep_node *flag = &nodes[finish];
    size_t velocity_result = invoke->operands[0];
    if (high) {
        const rxvm_jit_sweep_node *negate = &nodes[call + 3];
        if (negate->op != RXVM_JIT_SWEEP_ISUB || negate->literal != 0 ||
            negate->operands[1] != velocity_result)
            return 0;
        velocity_result = negate->operands[0];
    }

    if (comparison->op != (high ? RXVM_JIT_SWEEP_IGT : RXVM_JIT_SWEEP_ILT) ||
        branch->op != RXVM_JIT_SWEEP_BRF || branch->operands[0] != comparison->operands[0] ||
        branch->edges[0] != finish + 1 || branch->edges[1] != call - 4 ||
        clamp->op != RXVM_JIT_SWEEP_LOAD || clamp->literal != comparison->literal ||
        position_write->op != RXVM_JIT_SWEEP_ISETATTR ||
        position_write->literal != (int64_t)position ||
        position_write->operands[1] != clamp->operands[0] ||
        velocity_link->op != RXVM_JIT_SWEEP_LINKATTR || velocity_link->literal != (int64_t)velocity ||
        velocity_link->operands[0] != invoke->operands[2] ||
        argc->op != RXVM_JIT_SWEEP_LOAD || argc->literal != 1 ||
        argc->operands[0] != invoke->operands[1] ||
        swap->op != RXVM_JIT_SWEEP_SWAP || swap->operands[0] != invoke->operands[2] ||
        swap->operands[1] != invoke->operands[3] ||
        unlink->op != RXVM_JIT_SWEEP_UNLINK || unlink->operands[0] != invoke->operands[2] ||
        velocity_write->op != RXVM_JIT_SWEEP_ISETATTR ||
        velocity_write->literal != (int64_t)velocity ||
        velocity_write->operands[1] != velocity_result ||
        flag->op != RXVM_JIT_SWEEP_LOAD || flag->operands[0] != return_reg || flag->literal != 1)
        return 0;

    const size_t first = call - 4;
    for (size_t i = 0; i < first; ++i) {
        for (size_t e = 0; e < 2; ++e) {
            size_t target = nodes[i].edges[e];
            if (target >= first && target <= finish && (i != first - 1 || target != first))
                return 0;
        }
    }
    sweep->arm_call_pcs[arm] = invoke->pc;
    flag->arm = arm;
    return 1;
}

static const char *decode_fused_sweep(rxvm_jit_sites *sites, const module_sites *method_image,
        const proc_runtime *callee, rxvm_jit_method *method, size_t body, size_t ret,
        rxvm_jit_fused_sweep **result, size_t *blocked_pc)
{
    rxvm_jit_fused_sweep *sweep = calloc(1, sizeof(*sweep));
    if (!sweep) return "validation-unavailable";
    const char *refusal = sweep_decode_graph(method_image, body, ret + 2, (size_t)callee->locals,
            method->receiver_reg, method, sweep, sweep->method, &sweep->method_count,
            RXVM_JIT_SWEEP_MAX_METHOD, blocked_pc);
    if (refusal) goto refused;

    const size_t return_reg = method_image->canonical[ret + 1].index;
    size_t arms = 0;
    for (size_t i = 0; i < sweep->method_count; ++i) {
        if (sweep->method[i].op == RXVM_JIT_SWEEP_RET && sweep->method[i].pc != ret) {
            refusal = "sweep-method-return";
            goto refused;
        }
        if (sweep->method[i].op != RXVM_JIT_SWEEP_SWAPCALL) continue;
        if (arms >= RXVM_JIT_SWEEP_ARMS || !sweep_mark_arm(sweep, arms, i, return_reg)) {
            *blocked_pc = sweep->method[i].pc;
            refusal = "sweep-collision-shape";
            goto refused;
        }
        ++arms;
    }
    if (arms != RXVM_JIT_SWEEP_ARMS || !sweep->abs_procedure) {
        refusal = "sweep-collision-count";
        goto refused;
    }

    const proc_runtime *abs = sweep->abs_procedure;
    const module *abs_module = abs->binarySpace->module;
    module_sites *image = get_module_sites(sites, abs_module);
    if (!image || abs->binarySpace != &abs_module->segment) {
        refusal = "sweep-abs-module";
        goto refused;
    }
    refusal = prepare_module_targets(image);
    if (refusal) goto refused;
    refusal = sweep_decode_graph(image, abs->start, procedure_end(abs_module, abs),
            sweep->abs_locals_count, sweep->abs_argument_reg, NULL, sweep, sweep->abs,
            &sweep->abs_count, RXVM_JIT_SWEEP_MAX_ABS, blocked_pc);
    if (refusal) goto refused;
    if (!sweep->abs_count || sweep->abs[0].op != RXVM_JIT_SWEEP_NUMSCI) {
        refusal = "sweep-abs-prologue";
        goto refused;
    }

    *result = sweep;
    return NULL;
refused:
    free(sweep);
    return refusal;
}
