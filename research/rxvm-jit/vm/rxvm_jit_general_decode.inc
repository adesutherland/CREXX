/* Source-private canonical CFG discovery for the general research tier. */
enum {
    GENERAL_ROOT = 1u,
    GENERAL_REACHABLE = 2u,
    GENERAL_FROM_HEADER = 4u,
    GENERAL_MEMBER = 8u,
    GENERAL_VISITED = 16u
};

typedef struct general_graph_node {
    size_t pc;
    size_t targets[2];
    size_t target_count;
    size_t first_predecessor;
    size_t native_index;
    unsigned flags;
} general_graph_node;

typedef struct general_predecessor {
    size_t source, next;
} general_predecessor;

typedef struct general_graph {
    general_graph_node *nodes;
    general_predecessor *predecessors;
    size_t *work;
    size_t count, edge_count;
} general_graph;

typedef struct general_lowering {
    rxvm_jit_general_op op;
    rxvm_jit_general_predicate predicate;
} general_lowering;

static const general_lowering general_lowerings[OP_MAX_INSTRUCTIONS] = {
#define LOWER(name, op) [OP_##name] = {RXVM_JIT_G_##op, RXVM_JIT_G_EQ}
#define CMP(name, op, cond) [OP_##name] = {RXVM_JIT_G_##op, RXVM_JIT_G_##cond}
    LOWER(BR_ID, JUMP),
    CMP(BRT_ID_REG, BRANCH, NE),
    CMP(BRF_ID_REG, BRANCH, EQ),
    CMP(BRTF_ID_ID_REG, BRANCH, NE),
    CMP(BEQ_ID_REG_REG, BRANCH, EQ),
    CMP(BEQ_ID_REG_INT, BRANCH, EQ),
    CMP(BNE_ID_REG_REG, BRANCH, NE),
    CMP(BNE_ID_REG_INT, BRANCH, NE),
    CMP(BGT_ID_REG_REG, BRANCH, GT),
    CMP(BGT_ID_REG_INT, BRANCH, GT),
    CMP(BGE_ID_REG_REG, BRANCH, GE),
    CMP(BGE_ID_REG_INT, BRANCH, GE),
    CMP(BLT_ID_REG_REG, BRANCH, LT),
    CMP(BLT_ID_REG_INT, BRANCH, LT),
    CMP(BLE_ID_REG_REG, BRANCH, LE),
    CMP(BLE_ID_REG_INT, BRANCH, LE),
    CMP(IGTBR_ID_REG_REG, BRANCH, GT),
    CMP(ILTBR_ID_REG_REG, BRANCH, LT),
    LOWER(LOAD_REG_INT, LOAD),
    LOWER(ICOPY_REG_REG, COPY),
    LOWER(IADD_REG_REG_REG, ADD),
    LOWER(IADD_REG_REG_INT, ADD),
    LOWER(ISUB_REG_REG_REG, SUB),
    LOWER(ISUB_REG_REG_INT, SUB),
    LOWER(ISUB_REG_INT_REG, SUB),
    LOWER(IMULT_REG_REG_REG, MUL),
    LOWER(IMULT_REG_REG_INT, MUL),
    CMP(IEQ_REG_REG_REG, COMPARE, EQ),
    CMP(IEQ_REG_REG_INT, COMPARE, EQ),
    CMP(INE_REG_REG_REG, COMPARE, NE),
    CMP(INE_REG_REG_INT, COMPARE, NE),
    CMP(IGT_REG_REG_REG, COMPARE, GT),
    CMP(IGT_REG_REG_INT, COMPARE, GT),
    CMP(IGT_REG_INT_REG, COMPARE, GT),
    CMP(IGTE_REG_REG_REG, COMPARE, GE),
    CMP(IGTE_REG_REG_INT, COMPARE, GE),
    CMP(IGTE_REG_INT_REG, COMPARE, GE),
    CMP(ILT_REG_REG_REG, COMPARE, LT),
    CMP(ILT_REG_REG_INT, COMPARE, LT),
    CMP(ILT_REG_INT_REG, COMPARE, LT),
    CMP(ILTE_REG_REG_REG, COMPARE, LE),
    CMP(ILTE_REG_REG_INT, COMPARE, LE),
    CMP(ILTE_REG_INT_REG, COMPARE, LE),
    LOWER(INC_REG, INC),
    LOWER(DEC_REG, DEC),
    LOWER(BCTP_ID_REG, COUNT_UP),
    LOWER(BCT_ID_REG, COUNT_POSITIVE),
    LOWER(BCT_ID_REG_REG, COUNT_POSITIVE),
    LOWER(BCTNM_ID_REG, COUNT_NONNEGATIVE),
    LOWER(BCTNM_ID_REG_REG, COUNT_NONNEGATIVE),
    LOWER(BCF_ID_REG, COUNT_ZERO),
    LOWER(BCF_ID_REG_REG, COUNT_ZERO),
#undef CMP
#undef LOWER
};

static size_t general_node_index(const general_graph *graph, size_t pc)
{
    size_t first = 0, end = graph->count;
    while (first < end) {
        size_t mid = first + (end - first) / 2;
        if (graph->nodes[mid].pc < pc) first = mid + 1;
        else end = mid;
    }
    return first < graph->count && graph->nodes[first].pc == pc ? first : SIZE_MAX;
}

static void general_mark_target(general_graph *graph, size_t source, size_t pc)
{
    general_graph_node *from = &graph->nodes[source];
    from->targets[from->target_count++] = pc;
    size_t target = general_node_index(graph, pc);
    if (target == SIZE_MAX) return;

    general_graph_node *to = &graph->nodes[target];
    graph->predecessors[graph->edge_count] = (general_predecessor){source, to->first_predecessor};
    to->first_predecessor = graph->edge_count++;
}

static const char *general_build_graph(const module_sites *image, size_t start,
                                      size_t end, general_graph *graph)
{
    const bin_space *binary = &image->owner->segment;
    const bin_code *words = binary->binary;
    for (size_t pc = start; pc < end; pc += (size_t)words[pc].instruction.no_ops + 1)
        ++graph->count;
    if (!graph->count || graph->count > SIZE_MAX / (2 * sizeof(*graph->predecessors)))
        return "validation-unavailable";
    graph->nodes = calloc(graph->count, sizeof(*graph->nodes));
    graph->predecessors = calloc(graph->count * 2, sizeof(*graph->predecessors));
    graph->work = calloc(graph->count, sizeof(*graph->work));
    if (!graph->nodes || !graph->predecessors || !graph->work)
        return "validation-unavailable";

    for (size_t i = 0, pc = start; i < graph->count; ++i) {
        graph->nodes[i].pc = pc;
        graph->nodes[i].first_predecessor = SIZE_MAX;
        graph->nodes[i].native_index = SIZE_MAX;
        if (pc == start || interior_root_reason(image->words[pc]))
            graph->nodes[i].flags |= GENERAL_ROOT;
        pc += (size_t)words[pc].instruction.no_ops + 1;
    }

    for (size_t pc = 0, i = 0; pc < binary->inst_size;) {
        const opcode_layout *layout = &layouts[words[pc].instruction.opcode];
        const size_t operands = (size_t)words[pc].instruction.no_ops;
        const size_t next = pc + operands + 1;
        const int inside = pc >= start && pc < end;
        size_t labels = 0;
        if (layout->flow == FLOW_COND || layout->flow == FLOW_JUMP) {
            for (size_t j = 0; j < operands; ++j) {
                if (layout->operands[j] != 'L') continue;
                size_t target_pc = words[pc + j + 1].index;
                if (++labels > 2) return "unsupported-transfer-layout";
                if (inside) {
                    general_mark_target(graph, i, target_pc);
                } else {
                    size_t target = general_node_index(graph, target_pc);
                    if (target != SIZE_MAX) graph->nodes[target].flags |= GENERAL_ROOT;
                }
            }
        }
        /* BRTF provides both successors as labels. Table destinations are
         * separate entry roots validated by scan_module. */
        if (inside) {
            if (layout->flow == FLOW_NEXT || (layout->flow == FLOW_COND && labels < 2)) {
                if (next >= binary->inst_size) return "unresolved-region-boundary";
                general_mark_target(graph, i, next);
            }
            ++i;
        }
        pc = next;
    }
    return NULL;
}

static void general_queue(general_graph *graph, size_t index, unsigned mark, size_t *used)
{
    if (index == SIZE_MAX || (graph->nodes[index].flags & mark)) return;
    graph->nodes[index].flags |= mark;
    graph->work[(*used)++] = index;
}

static void general_forward(general_graph *graph, size_t used, unsigned mark)
{
    for (size_t cursor = 0; cursor < used; ++cursor) {
        const general_graph_node *node = &graph->nodes[graph->work[cursor]];
        for (size_t i = 0; i < node->target_count; ++i)
            general_queue(graph, general_node_index(graph, node->targets[i]), mark, &used);
    }
}

static const char *general_members(general_graph *graph, size_t header, size_t latch,
                                    size_t *blocked_pc)
{
    size_t used = 0;
    general_queue(graph, header, GENERAL_FROM_HEADER, &used);
    general_forward(graph, used, GENERAL_FROM_HEADER);
    if (!(graph->nodes[latch].flags & GENERAL_FROM_HEADER))
        return "backedge-outside-cycle";

    /* A node is dominated by the header if it is reachable from there but
     * cannot be reached by any entry with the header removed. In particular,
     * an enclosing cycle can reach the preheader from the header. */
    used = 0;
    graph->nodes[header].flags |= GENERAL_REACHABLE;
    for (size_t i = 0; i < graph->count; ++i)
        if (graph->nodes[i].flags & GENERAL_ROOT)
            general_queue(graph, i, GENERAL_REACHABLE, &used);
    general_forward(graph, used, GENERAL_REACHABLE);
    if (latch != header && (graph->nodes[latch].flags & GENERAL_REACHABLE)) {
        *blocked_pc = graph->nodes[latch].pc;
        return "external-interior-entry";
    }

    /* Collect natural-loop predecessors from every dominated return to
     * this header. The same proof excludes live exterior predecessors while
     * allowing dead code such as an unreachable branch to the latch. */
    used = 0;
    general_queue(graph, header, GENERAL_MEMBER, &used);
    for (size_t cursor = 0; cursor < used; ++cursor) {
        for (size_t incoming = graph->nodes[graph->work[cursor]].first_predecessor;
             incoming != SIZE_MAX;
             incoming = graph->predecessors[incoming].next) {
            size_t source = graph->predecessors[incoming].source;
            if ((graph->nodes[source].flags & (GENERAL_FROM_HEADER | GENERAL_REACHABLE)) ==
                GENERAL_FROM_HEADER)
                general_queue(graph, source, GENERAL_MEMBER, &used);
        }
    }
    return NULL;
}

static int general_decode_node(const bin_space *image, const general_graph_node *source,
                               size_t locals, int direct, rxvm_jit_general_node *node,
                               size_t *max_locals)
{
    const bin_code *words = image->binary + source->pc;
    const int opcode = words->instruction.opcode;
    const opcode_layout *layout = &layouts[opcode];
    const general_lowering lower = general_lowerings[opcode];
    rxvm_jit_general_helper helper = NULL;
    if (lower.op == RXVM_JIT_G_UNSUPPORTED_OP) {
        if (layout->flow != FLOW_NEXT) return 0;
        helper = rxvm_jit_general_helper_for(opcode);
        if (!helper) return 0;
    }

    node->pc = source->pc;
    node->op = helper ? RXVM_JIT_G_HELPER : lower.op;
    if (helper && direct && opcode == OP_STRLEN_REG_REG) node->op = RXVM_JIT_G_STRLEN;
    node->predicate = lower.predicate;
    node->edge_count = source->target_count;
    node->helper = helper;
    size_t local_count = *max_locals;
    for (size_t i = 0; layout->operands[i]; ++i) {
        const char kind = layout->operands[i];
        if (kind == 'L' && !helper) continue;
        if (node->operand_count == sizeof(node->operands) / sizeof(node->operands[0]))
            return 0;
        rxvm_jit_general_operand *operand = &node->operands[node->operand_count++];
        operand->kind = kind;
        if (kind == 'R') {
            operand->value.reg = words[i + 1].index;
            if (operand->value.reg >= locals) return 0;
            if (operand->value.reg >= local_count) local_count = operand->value.reg + 1;
        } else if (kind == 'I') {
            operand->value.literal = words[i + 1].iconst;
        } else if (kind == 'S' && helper) {
            size_t length;
            const unsigned char *bytes = pool_payload(image, words[i + 1].index,
                                                        STRING_CONST, &length);
            if (!bytes || bytes[length] != '\0') return 0;
        } else {
            return 0;
        }
    }
    *max_locals = local_count;
    return 1;
}

static const char *general_select_native(const bin_space *image, general_graph *graph,
        size_t header, size_t latch, size_t locals, int direct, rxvm_jit_general *region,
        rxvm_jit_general_node *nodes, size_t *blocked_pc)
{
    size_t used = 0;
    size_t first_unsupported = SIZE_MAX;
    general_queue(graph, header, GENERAL_VISITED, &used);
    for (size_t cursor = 0; cursor < used; ++cursor) {
        general_graph_node *source = &graph->nodes[graph->work[cursor]];
        rxvm_jit_general_node decoded = {0};
        if (!general_decode_node(image, source, locals, direct, &decoded, &region->locals_count)) {
            if (first_unsupported == SIZE_MAX) first_unsupported = source->pc;
            continue;
        }
        if (region->count >= RXVM_JIT_GENERAL_MAX_NODES) {
            *blocked_pc = source->pc;
            return "region-node-budget";
        }
        source->native_index = region->count;
        nodes[region->count++] = decoded;
        if (decoded.helper) ++region->helper_nodes;
        else ++region->direct_nodes;
        if (decoded.op == RXVM_JIT_G_STRLEN) ++region->strlen_nodes;

        for (size_t i = 0; i < source->target_count; ++i) {
            size_t target = general_node_index(graph, source->targets[i]);
            if (target != SIZE_MAX && (graph->nodes[target].flags & GENERAL_MEMBER))
                general_queue(graph, target, GENERAL_VISITED, &used);
        }
    }
    if (graph->nodes[header].native_index == SIZE_MAX ||
        graph->nodes[latch].native_index == SIZE_MAX) {
        *blocked_pc = first_unsupported;
        return "unsupported-cycle";
    }

    for (size_t i = 0; i < region->count; ++i) {
        rxvm_jit_general_node *node = &nodes[i];
        const general_graph_node *source = &graph->nodes[general_node_index(graph, node->pc)];
        for (size_t e = 0; e < source->target_count; ++e) {
            const size_t pc = source->targets[e];
            const size_t target = general_node_index(graph, pc);
            rxvm_jit_general_edge *edge = &node->edges[e];
            edge->pc = pc;
            edge->node = SIZE_MAX;
            edge->reason = RXVM_JIT_G_EDGE;
            if (target != SIZE_MAX) {
                const general_graph_node *successor = &graph->nodes[target];
                edge->node = successor->native_index;
                if (successor->flags & GENERAL_MEMBER) edge->reason = RXVM_JIT_G_UNSUPPORTED;
            }
            if (edge->node == SIZE_MAX) ++region->exit_edges;
        }
    }
    return NULL;
}

static int compile_general(rxvm_jit_sites *sites, const module *mod,
                           const proc_runtime *procedure, site_record *record)
{
    module_sites *image = get_module_sites(sites, mod);
    if (!image) {
        record->refusal = "validation-unavailable";
        return 0;
    }
    record->refusal = prepare_module_targets(image);
    if (record->refusal) return 0;
    rxvm_jit_region *region = &record->site.region;
    general_graph graph = {0};
    rxvm_jit_general decoded = {0};
    rxvm_jit_general_node nodes[RXVM_JIT_GENERAL_MAX_NODES];
    record->refusal = general_build_graph(image, procedure->start, record->procedure_end, &graph);
    if (!record->refusal) {
        size_t header = general_node_index(&graph, region->header_pc);
        size_t latch = general_node_index(&graph, region->latch_pc);
        if (header == SIZE_MAX || latch == SIZE_MAX || procedure->locals < 0) {
            record->refusal = "invalid-loop-boundary";
        } else {
            record->refusal = general_members(&graph, header, latch, &record->blocked_target_pc);
            if (!record->refusal)
                record->refusal = general_select_native(&mod->segment, &graph, header, latch,
                        (size_t)procedure->locals, sites->general_direct, &decoded, nodes,
                        &record->blocked_target_pc);
        }
    }
    free(graph.work);
    free(graph.predecessors);
    free(graph.nodes);
    if (record->refusal) return 0;

    rxvm_jit_general *general = malloc(sizeof(*general));
    rxvm_jit_general_node *owned = malloc(decoded.count * sizeof(*owned));
    if (!general || !owned) {
        free(general);
        free(owned);
        record->refusal = "validation-unavailable";
        return 0;
    }
    memcpy(owned, nodes, decoded.count * sizeof(*owned));
    decoded.nodes = owned;
    decoded.profile = sites->profile_path != NULL;
#ifdef CREXX_RXVM_JIT_ASYNC_TEST
    decoded.test_poll = 1;
#endif
    decoded.int_offset = offsetof(value, int_value);
    decoded.reference_payload_offset = offsetof(value, reference_payload);
    decoded.native_ops_offset = offsetof(value, native_payload_ops);
    _Static_assert(sizeof(rxvm_string_metric) == sizeof(uint32_t), "JIT string metric is 32-bit");
    decoded.string_length_offset = offsetof(value, string_length);
#ifndef NUTF8
    decoded.string_chars_offset = offsetof(value, string_chars);
    decoded.status_offset = offsetof(value, status);
    decoded.utf8_valid_count_mask = RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID;
#endif
    *general = decoded;
    region->general = general;
    record->region_valid = 1;
    if (!rxvm_jit_compile(region, &record->site.program)) {
        record->refusal = "compile-failed";
        return 0;
    }
    return 1;
}

int rxvm_jit_valid_general_exit(const rxvm_jit_region *region, uint32_t outcome,
                               const rxvm_jit_state *state)
{
    const rxvm_jit_general *general = region->general;
    const uint32_t reason = state->general_exit_reason;
    static const uint32_t outcomes[] = {
        [RXVM_JIT_G_EDGE] = RXVM_JIT_EXIT_RESUME,
        [RXVM_JIT_G_UNSUPPORTED] = RXVM_JIT_EXIT_RESUME,
        [RXVM_JIT_G_POLL] = RXVM_JIT_EXIT_INTERRUPT,
        [RXVM_JIT_G_LAYOUT] = RXVM_JIT_EXIT_GUARD,
        [RXVM_JIT_G_OVERFLOW] = RXVM_JIT_EXIT_GUARD,
        [RXVM_JIT_G_HELPER_GUARD] = RXVM_JIT_EXIT_GUARD,
        [RXVM_JIT_G_HELPER_SIGNAL] = RXVM_JIT_EXIT_SIGNAL
    };
    if (!general || state->general_exit_node >= general->count ||
        reason >= RXVM_JIT_G_EXIT_REASON_COUNT || outcomes[reason] != outcome)
        return 0;
    const rxvm_jit_general_node *node = &general->nodes[state->general_exit_node];
    if (outcome == RXVM_JIT_EXIT_RESUME) {
        for (size_t e = 0; e < node->edge_count; ++e) {
            const rxvm_jit_general_edge *edge = &node->edges[e];
            if (edge->node == SIZE_MAX && edge->pc == state->exit_pc &&
                (uint32_t)edge->reason == reason)
                return 1;
        }
        return 0;
    }
    if (node->pc != state->exit_pc) return 0;
    return reason == RXVM_JIT_G_HELPER_SIGNAL || reason == RXVM_JIT_G_HELPER_GUARD
        ? node->helper != NULL : 1;
}
