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

/* These same-frame lowerings change values and control flow only. Lowerings
 * that change register bindings belong in general_cross_ops and need a
 * mapping effect in general_frame_effect. */
static const general_lowering general_lowerings[OP_MAX_INSTRUCTIONS] = {
#define LOWER(name, op) [OP_##name] = {RXVM_JIT_G_##op, RXVM_JIT_G_EQ}
#define CMP(name, op, cond) [OP_##name] = {RXVM_JIT_G_##op, RXVM_JIT_G_##cond}
    LOWER(BR_ID, JUMP),
    LOWER(BRTPANDT_ID_REG_INT, TYPE_BRANCH),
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
    LOWER(IDIV_REG_REG_INT, DIV_LITERAL),
    LOWER(IAND_REG_REG_REG, BIT_AND),
    LOWER(IAND_REG_REG_INT, BIT_AND),
    LOWER(IXOR_REG_REG_REG, BIT_XOR),
    LOWER(IXOR_REG_REG_INT, BIT_XOR),
    LOWER(BTOI_REG, BOOL_INT),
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

/* The experimental extensions are selected by opcode and canonical layout.
 * The original same-frame decoder remains available as a comparison. */
static const rxvm_jit_general_op general_cross_ops[OP_MAX_INSTRUCTIONS] = {
    [OP_CALL1_REG_FUNC_REG] = RXVM_JIT_G_CALL,
    [OP_CALL2_REG_FUNC_REG_REG] = RXVM_JIT_G_CALL,
    [OP_CALL3_REG_FUNC_REG_REG_REG] = RXVM_JIT_G_CALL,
    [OP_CALL4_REG_FUNC_REG_REG_REG_REG] = RXVM_JIT_G_CALL,
    [OP_CALL_REG_FUNC_REG] = RXVM_JIT_G_CALL,
    [OP_SWAPCALL_REG_FUNC_REG_REG_REG] = RXVM_JIT_G_CALL,
    [OP_RET] = RXVM_JIT_G_RETURN,
    [OP_RET_REG] = RXVM_JIT_G_RETURN,
    [OP_RET_INT] = RXVM_JIT_G_RETURN,
    [OP_ASSERTINITIALIZED_REG] = RXVM_JIT_G_ASSERT_INITIALIZED,
    [OP_NUMSCI_INT_INT_INT] = RXVM_JIT_G_NUMSCI,
    [OP_LINKATTR1_REG_REG_INT] = RXVM_JIT_G_LINKATTR,
    [OP_MINLINKATTR1_REG_REG_REG_INT] = RXVM_JIT_G_MINLINKATTR,
    [OP_ISETATTR1_REG_INT_REG] = RXVM_JIT_G_ISETATTR,
    [OP_IGETATTR1_REG_INT_REG] = RXVM_JIT_G_IGETATTR,
    [OP_GETATTRS_REG_REG_INT] = RXVM_JIT_G_GETATTRS,
    [OP_UNLINK_REG] = RXVM_JIT_G_UNLINK,
    [OP_UNLINKBR_REG_ID] = RXVM_JIT_G_UNLINKBR,
    [OP_UNLINKN_REG_REG] = RXVM_JIT_G_UNLINK2,
    [OP_IGETUNLINK_REG_REG] = RXVM_JIT_G_IGETUNLINK,
    [OP_ISETUNLINKN_REG_REG_REG] = RXVM_JIT_G_ISETUNLINK2,
    [OP_ILOADSETUNLINKN_REG_REG_INT_REG] = RXVM_JIT_G_ILOADSETUNLINK2,
    [OP_SETTP_REG_INT] = RXVM_JIT_G_SETTYPE,
    [OP_LINKREF_REG_REG] = RXVM_JIT_G_LINKREF,
    [OP_MKREF_REG_REG] = RXVM_JIT_G_MKREF,
    [OP_SWAP_REG_REG] = RXVM_JIT_G_HELPER,
    [OP_LOADSETTPSWAP_REG_INT_REG_INT_REG] = RXVM_JIT_G_HELPER,
    [OP_SIGNAL_STRING_STRING] = RXVM_JIT_G_HELPER,
};

typedef struct general_builder {
    rxvm_jit_sites *sites;
    site_record *record;
    int calls;
    rxvm_jit_general region;
    rxvm_jit_general_node nodes[RXVM_JIT_GENERAL_MAX_NODES];
    rxvm_jit_general_frame frames[RXVM_JIT_GENERAL_MAX_FRAMES];
} general_builder;

static const char general_node_budget[] = "region-node-budget";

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
                                      size_t end, size_t limit, int local_edges,
                                      general_graph *graph)
{
    const bin_space *binary = &image->owner->segment;
    const bin_code *words = binary->binary;
    for (size_t pc = start; pc < end; pc += (size_t)words[pc].instruction.no_ops + 1)
        if (++graph->count > limit) return "callee-graph-budget";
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

    const size_t first_pc = local_edges ? start : 0;
    const size_t last_pc = local_edges ? end : binary->inst_size;
    for (size_t pc = first_pc, i = 0; pc < last_pc;) {
        const opcode_layout *layout = &layouts[words[pc].instruction.opcode];
        const size_t operands = (size_t)words[pc].instruction.no_ops;
        const size_t next = pc + operands + 1;
        const int inside = pc >= start && pc < end;
        if (local_edges) {
            /* Native entry is possible only at the patched caller header.
             * Check destinations this region can use. An interpreter entry
             * into any other word still dispatches the original instruction. */
            for (size_t j = 0; j < operands; ++j) {
                if (layout->operands[j] != 'L') continue;
                const size_t dest = words[pc + j + 1].index;
                if (dest >= binary->inst_size || !(image->words[dest] & WORD_INSTRUCTION))
                    return "unresolved-region-target";
            }
        }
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
         * separate entry roots in the full natural-loop proof. */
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

static void general_free_graph(general_graph *graph)
{
    free(graph->work);
    free(graph->predecessors);
    free(graph->nodes);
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
        size_t locals, const rxvm_jit_sites *sites, int calls, int recursive,
        rxvm_jit_general_node *node, size_t *max_locals)
{
    const bin_code *words = image->binary + source->pc;
    const int opcode = words->instruction.opcode;
    const int scoped_calls = recursive && sites->recursive_support;
    const int owner_step = opcode == OP_REFVALID_REG_REG || opcode == OP_REFSAME_REG_REG_REG ||
        opcode == OP_ISINITIALIZED_REG_REG || opcode == OP_ISTYPE_REG_REG_STRING ||
        opcode == OP_SETTPSWAP_REG_INT_REG || opcode == OP_ENDLIFE_REG ||
        opcode == OP_SNE_REG_REG_STRING || opcode == OP_COPY_REG_REG ||
        opcode == OP_IDIV_REG_REG_REG || opcode == OP_CALL_REG_FUNC;
    if (owner_step && !(scoped_calls && sites->recursive_owner_checks)) return 0;
    if (opcode == OP_LOADSETTP2_REG_INT_REG_INT &&
        !(recursive && sites->recursive_loadsettp2)) return 0;
    if (!sites->general_stoi && (opcode == OP_STOI_REG || opcode == OP_STOI_REG_REG))
        return 0;
    if (!sites->general_nulln &&
        (opcode == OP_NULLN_REG_REG || opcode == OP_NULLN_REG_REG_REG ||
         opcode == OP_NULLN_REG_REG_REG_REG)) return 0;
    /* The recursive tier has live boxed frames. Inline loop frames would
     * also need to include each permutation in their recycler reset plan. */
    if (!scoped_calls && (opcode == OP_SWAPN_REG_REG_REG_REG ||
                          opcode == OP_SWAPN_REG_REG_REG_REG_REG_REG ||
                          opcode == OP_SWAPN_REG_REG_REG_REG_REG_REG_REG_REG ||
                          opcode == OP_SWAPSETTP_REG_REG_REG_INT)) return 0;
    const opcode_layout *layout = &layouts[opcode];
    general_lowering lower = general_lowerings[opcode];
    const rxvm_jit_general_op cross = scoped_calls &&
            (opcode == OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG ||
             opcode == OP_SETTPCALL_REG_FUNC_REG_REG_INT || opcode == OP_CALL_REG_FUNC)
            ? RXVM_JIT_G_CALL : general_cross_ops[opcode];
    if (cross != RXVM_JIT_G_UNSUPPORTED_OP) {
        if (!calls || (!recursive && !node->frame && (cross == RXVM_JIT_G_RETURN ||
                opcode == OP_SIGNAL_STRING_STRING))) return 0;
        lower.op = cross;
    }
    rxvm_jit_general_helper helper = NULL;
    if (lower.op == RXVM_JIT_G_UNSUPPORTED_OP || lower.op == RXVM_JIT_G_HELPER) {
        if (layout->flow != FLOW_NEXT) return 0;
        helper = rxvm_jit_general_helper_for(opcode, sites->general_itos_mode,
                                             sites->general_fast_stoi);
        if (!helper) return 0;
    }

    const int reference_compare = recursive && sites->recursive_reference_compare &&
                                  opcode == OP_IEQ_REG_REG_INT;
    const int minlink_fallback = recursive && sites->recursive_minlinkattr1 &&
                                 opcode == OP_MINLINKATTR1_REG_REG_REG_INT;
    if (reference_compare || minlink_fallback)
        helper = rxvm_jit_general_helper_for(opcode, RXVM_JIT_ITOS_CANONICAL, 0);
    node->pc = source->pc;
    node->op = helper && !reference_compare && !minlink_fallback ? RXVM_JIT_G_HELPER : lower.op;
    if (helper && sites->general_direct && opcode == OP_STRLEN_REG_REG)
        node->op = RXVM_JIT_G_STRLEN;
    node->predicate = lower.predicate;
    node->edge_count = source->target_count;
    node->helper = helper;
    node->reference_source = SIZE_MAX;
    size_t local_count = *max_locals;
    for (size_t i = 0; layout->operands[i]; ++i) {
        const char kind = layout->operands[i];
        if ((kind == 'L' && !helper) || (kind == 'P' && lower.op == RXVM_JIT_G_CALL)) continue;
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
            if (rx_graph_operand_kind(opcode, (unsigned int)i) == RX_GRAPH_OPERAND_TYPE) {
                const module *owner = image->module;
                const RxGraph *graph = owner && owner->file ? owner->file->semantic_graph : NULL;
                const size_t type = words[i + 1].index;
                if (!graph || type > UINT32_MAX || !rx_graph_type_ref(graph, (RxGraphId)type)) return 0;
            } else {
                size_t length;
                const unsigned char *bytes = pool_payload(image, words[i + 1].index,
                                                            STRING_CONST, &length);
                if (!bytes || bytes[length] != '\0') return 0;
            }
        } else {
            return 0;
        }
    }
    if (node->op == RXVM_JIT_G_NUMSCI &&
        (words[1].iconst < 5 || words[2].iconst < 1 || words[2].iconst > 2 ||
         words[3].iconst < 1 || words[3].iconst > 2)) return 0;
    if (node->op == RXVM_JIT_G_LINKATTR &&
        (words[3].iconst < 1 || words[3].iconst > INT_MAX)) return 0;
    if ((node->op == RXVM_JIT_G_BIT_AND || node->op == RXVM_JIT_G_BIT_XOR) && !scoped_calls)
        return 0;
    if (node->op == RXVM_JIT_G_DIV_LITERAL &&
        (scoped_calls ? words[3].iconst == 0 || words[3].iconst == -1
                      : words[3].iconst != 1)) return 0;
    if (node->op == RXVM_JIT_G_SETTYPE) {
        const uint32_t requested = (uint32_t)words[2].iconst;
        node->type_flags = RXFLAGS_PUBLIC_WRITE(0, requested);
        node->type_preserve = RXFLAGS_PUBLIC_WRITE(UINT32_MAX, requested) & ~node->type_flags;
    }
    *max_locals = local_count;
    return 1;
}

static const char *general_select_native(general_builder *, const module_sites *,
        general_graph *, size_t frame, size_t depth, size_t header, size_t latch,
        size_t *blocked_pc);

static void general_record_call_refusal(rxvm_jit_sites *sites, site_record *record,
        const proc_runtime *caller, size_t call_pc, const char *reason,
        const module *target, size_t blocked_pc)
{
    if (!sites->profile_path) return;
    ++record->general_call_refusals;
    general_call_refusal *refusal = malloc(sizeof(*refusal));
    if (!refusal) return;
    *refusal = (general_call_refusal){
        .next = record->general_refusals, .reason = reason, .call_pc = call_pc,
        .module_id = caller->binarySpace->module->module_number,
        .procedure_pc = caller->start,
        .target_module_id = target ? (size_t)target->module_number : SIZE_MAX,
        .target_pc = blocked_pc,
    };
    record->general_refusals = refusal;
}

static const char *general_inline_call(general_builder *builder, const module_sites *caller,
        size_t frame, size_t depth, size_t call_index, size_t continuation_pc,
        size_t argument_count, rxvm_jit_general_call_form call_form,
        const module **target_module, size_t *blocked_pc)
{
    rxvm_jit_general_node *call = &builder->nodes[call_index];
    const size_t frame_count = builder->region.frame_count;
    const size_t max_depth = builder->record->site.region.latch_pc == SIZE_MAX
            ? builder->sites->call_region_depth : RXVM_JIT_GENERAL_MAX_DEPTH;
    if (depth == max_depth || frame_count == RXVM_JIT_GENERAL_MAX_FRAMES)
        return "call-frame-budget";
    const proc_runtime *target = caller->execution ? caller->execution[call->pc + 2].handler : NULL;
    if (!target || !target->binarySpace || !target->binarySpace->module || target->locals < 0 ||
        target->binarySpace->globals < 0 || target->start >= target->binarySpace->inst_size)
        return "unsupported-call-target";
    if (target->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT) return "program-entry-call-target";
    const module *mod = target->binarySpace->module;
    *target_module = mod;
    *blocked_pc = target->start;
    for (size_t ancestor = frame; ancestor != SIZE_MAX; ancestor = builder->frames[ancestor].parent)
        if (target == builder->frames[ancestor].procedure) return "recursive-call-target";

    if (target->binarySpace != &mod->segment || mod->state < RXVM_MOD_THREADED ||
        !mod->execution_image || !target->frame_free_list)
        return "unavailable-call-target";
    module_sites *image = get_module_sites(builder->sites, mod);
    if (!image) return "validation-unavailable";
    const int selected_call = builder->record->site.region.latch_pc == SIZE_MAX;
    const char *refusal = selected_call ? prepare_module_layout(image) : prepare_module_targets(image);
    if (refusal) return refusal;
    const size_t end = procedure_end(mod, target);
    if (!(image->words[target->start] & WORD_PROCEDURE) || end <= target->start)
        return "invalid-callee-entry";
    const size_t argument_reg = (size_t)target->locals + (size_t)target->binarySpace->globals + 1;
    if (argument_reg > INT_MAX - argument_count) return "unsupported-callee-frame-size";

    general_graph graph = {0};
    const size_t entry_node = builder->region.count;
    refusal = general_build_graph(image, target->start, end,
            4 * RXVM_JIT_GENERAL_SAME_FRAME_NODES,
            selected_call, &graph);
    if (!refusal) {
        builder->frames[frame_count] = (rxvm_jit_general_frame){
            .procedure = target, .canonical = image->canonical, .execution = image->execution,
            .entry_pc = target->start, .owned_locals = (size_t)rxvm_owned_local_count(target),
            .parent = frame, .call_node = call_index,
            .continuation_node = SIZE_MAX, .continuation_pc = continuation_pc,
            .argument_reg = argument_reg, .argument_count = argument_count, .call_form = call_form,
        };
        ++builder->region.frame_count;
        refusal = general_select_native(builder, image, &graph, frame_count, depth + 1, 0,
                                        SIZE_MAX, blocked_pc);
    }
    general_free_graph(&graph);
    if (refusal) {
        builder->region.count = entry_node;
        builder->region.frame_count = frame_count;
        return refusal;
    }
    call->edges[0] = (rxvm_jit_general_edge){.pc = target->start, .node = entry_node};
    return NULL;
}

static void general_reference_source(const general_graph *graph, const general_graph_node *source,
        const rxvm_jit_general_frame *frame, rxvm_jit_general_node *nodes)
{
    rxvm_jit_general_node *node = &nodes[source->native_index];
    if (node->op != RXVM_JIT_G_MKREF || source->pc == frame->entry_pc ||
        source->flags & GENERAL_ROOT || source->first_predecessor == SIZE_MAX) return;
    const general_predecessor *incoming = &graph->predecessors[source->first_predecessor];
    if (incoming->next != SIZE_MAX) return;
    const size_t index = graph->nodes[incoming->source].native_index;
    if (index == SIZE_MAX) return;
    const rxvm_jit_general_node *link = &nodes[index];
    if (link->op != RXVM_JIT_G_MINLINKATTR || link->pc + 5 != node->pc) return;
    const size_t selected = link->operands[0].value.reg;
    const size_t root = link->operands[1].value.reg;
    if (selected == node->operands[1].value.reg && root < frame->owned_locals &&
        selected != root && selected != link->operands[2].value.reg)
        node->reference_source = index;
}

/* Find a candidate arity from the adjacent count producer. The live CALL
 * still guards the full-width count, including alternate paths and aliases. */
static size_t general_counted_arity(const general_graph *graph,
        const general_graph_node *source, const bin_code *code, size_t count_reg)
{
    for (size_t incoming = source->first_predecessor; incoming != SIZE_MAX;
         incoming = graph->predecessors[incoming].next) {
        const bin_code *producer = code + graph->nodes[graph->predecessors[incoming].source].pc;
        if (producer + producer->instruction.no_ops + 1 != code + source->pc) continue;
        switch (producer->instruction.opcode) {
            case OP_LOADSETTPSWAP_REG_INT_REG_INT_REG:
                if (count_reg == producer[3].index) count_reg = producer[5].index;
                else if (count_reg == producer[5].index) count_reg = producer[3].index;
                /* The integer is written before the slot permutation. */
                /* fall through */
            case OP_LOADSETTP2_REG_INT_REG_INT:
            case OP_LOADSETTP_REG_INT_INT:
            case OP_LOAD_REG_INT:
                if (producer[1].index == count_reg && producer[2].iconst >= 0 &&
                    producer[2].iconst <= 4) return (size_t)producer[2].iconst;
                return SIZE_MAX;
            default:
                return SIZE_MAX;
        }
    }
    return SIZE_MAX;
}

static const char *general_select_native(general_builder *builder, const module_sites *image,
        general_graph *graph, size_t frame_index, size_t depth, size_t header, size_t latch,
        size_t *blocked_pc)
{
    rxvm_jit_general *region = &builder->region;
    rxvm_jit_general_node *nodes = builder->nodes;
    rxvm_jit_general_frame *frame = &builder->frames[frame_index];
    /* Child activations have a proved argument count. The root uses the
     * interpreter's existing frame, which can also hold globals, a0 and
     * incoming arguments. Entry checks its live extent against locals_count
     * for every referenced operand. INT_MAX is the VM frame allocation cap. */
    const size_t locals = frame_index ? frame->argument_reg + frame->argument_count
                                     : INT_MAX;
    const size_t node_budget = builder->calls ? RXVM_JIT_GENERAL_MAX_NODES
                                              : RXVM_JIT_GENERAL_SAME_FRAME_NODES;
    const int selected_call = builder->record->site.region.latch_pc == SIZE_MAX;
    size_t used = 0;
    size_t first_unsupported = SIZE_MAX;
    int has_return = 0;
    general_queue(graph, header, GENERAL_VISITED, &used);
    for (size_t cursor = 0; cursor < used; ++cursor) {
        general_graph_node *source = &graph->nodes[graph->work[cursor]];
        rxvm_jit_general_node decoded = {.frame = frame_index};
        size_t locals_count = frame->locals_count;
        const int opcode = image->canonical[source->pc].instruction.opcode;
        if (selected_call && general_cross_ops[opcode] == RXVM_JIT_G_CALL &&
            ((!frame_index && source->pc != builder->record->general_call_pc) ||
             (frame_index && builder->sites->call_region_depth == 1))) continue;
        if (!general_decode_node(&image->owner->segment, source, locals, builder->sites, builder->calls, 0,
                                 &decoded, &locals_count)) {
            const rxvm_jit_general_op op = general_cross_ops[opcode];
            if (builder->calls && op == RXVM_JIT_G_CALL)
                general_record_call_refusal(builder->sites, builder->record, frame->procedure,
                                            source->pc, "unsupported-call-operands", NULL, SIZE_MAX);
            if (first_unsupported == SIZE_MAX) first_unsupported = source->pc;
            continue;
        }
        if (region->count >= node_budget) {
            *blocked_pc = source->pc;
            return general_node_budget;
        }
        const size_t native_index = region->count++;
        nodes[native_index] = decoded;
        if (decoded.op == RXVM_JIT_G_CALL) {
            rxvm_jit_general_call_form call_form = RXVM_JIT_FIXED_CALL;
            size_t argument_count = decoded.operand_count - 1;
            const size_t count_reg = decoded.operands[1].value.reg;
            if (opcode == OP_CALL_REG_FUNC_REG) {
                call_form = RXVM_JIT_COUNTED_CALL;
                argument_count = general_counted_arity(graph, source, image->canonical, count_reg);
            } else if (opcode == OP_SWAPCALL_REG_FUNC_REG_REG_REG) {
                call_form = RXVM_JIT_SWAPPED_CALL;
                argument_count = 1;
            }
            const module *target_module = NULL;
            size_t target_pc = SIZE_MAX;
            const char *refusal = NULL;
            if (argument_count == SIZE_MAX) {
                refusal = "unknown-call-arity";
            } else {
                const size_t extent = count_reg + 1 + argument_count;
                if (call_form != RXVM_JIT_FIXED_CALL && extent > locals) {
                    refusal = "unsupported-call-window";
                } else {
                    if (call_form != RXVM_JIT_FIXED_CALL && extent > locals_count)
                        locals_count = extent;
                    refusal = general_inline_call(builder, image, frame_index, depth, native_index,
                                                  source->targets[0], argument_count, call_form,
                                                  &target_module, &target_pc);
                }
            }
            if (refusal) {
                --region->count;
                general_record_call_refusal(builder->sites, builder->record, frame->procedure,
                                            source->pc, refusal, target_module, target_pc);
                if (first_unsupported == SIZE_MAX) first_unsupported = source->pc;
                continue;
            }
        }
        if (decoded.op == RXVM_JIT_G_RETURN) has_return = 1;
        source->native_index = native_index;
        frame->locals_count = locals_count;

        for (size_t i = 0; i < source->target_count; ++i) {
            size_t target = general_node_index(graph, source->targets[i]);
            if (target != SIZE_MAX && (frame_index || (graph->nodes[target].flags & GENERAL_MEMBER)))
                general_queue(graph, target, GENERAL_VISITED, &used);
        }
    }
    if (graph->nodes[header].native_index == SIZE_MAX ||
        (frame_index ? !has_return : latch != SIZE_MAX && graph->nodes[latch].native_index == SIZE_MAX)) {
        *blocked_pc = first_unsupported == SIZE_MAX ? graph->nodes[header].pc : first_unsupported;
        return frame_index ? "callee-no-native-return" : "unsupported-cycle";
    }

    for (size_t i = 0; i < used; ++i) {
        const general_graph_node *source = &graph->nodes[graph->work[i]];
        if (source->native_index == SIZE_MAX) continue;
        rxvm_jit_general_node *node = &nodes[source->native_index];
        if (node->op == RXVM_JIT_G_CALL) {
            const size_t target = general_node_index(graph, source->targets[0]);
            rxvm_jit_general_frame *child = &builder->frames[nodes[node->edges[0].node].frame];
            if (target != SIZE_MAX) child->continuation_node = graph->nodes[target].native_index;
            continue;
        }
        general_reference_source(graph, source, frame, nodes);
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
                if (frame_index || (successor->flags & GENERAL_MEMBER))
                    edge->reason = RXVM_JIT_G_UNSUPPORTED;
            }
        }
    }
    return NULL;
}

static void general_reset_selection(general_builder *builder, general_graph *graph)
{
    /* Each callee's temporary graph was freed when its call finished decode.
     * Keep the caller's CFG and dominance proof for the same-frame retry. */
    for (size_t i = 0; i < graph->count; ++i) {
        graph->nodes[i].flags &= ~GENERAL_VISITED;
        graph->nodes[i].native_index = SIZE_MAX;
    }
    builder->region.count = 0;
    builder->region.frame_count = 1;
    builder->frames[0].locals_count = 0;
    builder->calls = 0;
}

static int general_add_reset_slot(uint32_t *slots, size_t *count, size_t reg)
{
    for (size_t i = 0; i < *count; ++i)
        if (slots[i] == reg) return 1;
    if (*count == RXVM_JIT_GENERAL_MAX_REBOUND_SLOTS || reg > INT_MAX) return 0;
    slots[(*count)++] = (uint32_t)reg;
    return 1;
}

typedef enum general_binding_change {
    GENERAL_BIND_UNCHANGED, GENERAL_BIND_LINK, GENERAL_BIND_UNLINK,
    GENERAL_BIND_UNLINK_PAIR, GENERAL_BIND_SWAP, GENERAL_BIND_UNVERIFIED
} general_binding_change;

typedef struct general_binding_effect {
    general_binding_change change;
    size_t first, second;
} general_binding_effect;

static general_binding_effect general_frame_effect(const rxvm_jit_general_node *node, int opcode)
{
    switch (opcode) {
        case OP_LINKATTR1_REG_REG_INT:
        case OP_MINLINKATTR1_REG_REG_REG_INT:
        case OP_LINKREF_REG_REG:
            return (general_binding_effect){GENERAL_BIND_LINK, node->operands[0].value.reg, 0};
        case OP_UNLINK_REG:
        case OP_UNLINKBR_REG_ID:
            return (general_binding_effect){GENERAL_BIND_UNLINK, node->operands[0].value.reg, 0};
        case OP_IGETUNLINK_REG_REG:
            return (general_binding_effect){GENERAL_BIND_UNLINK, node->operands[1].value.reg, 0};
        case OP_UNLINKN_REG_REG:
            return (general_binding_effect){GENERAL_BIND_UNLINK_PAIR, node->operands[0].value.reg,
                                            node->operands[1].value.reg};
        case OP_ISETUNLINKN_REG_REG_REG:
            return (general_binding_effect){GENERAL_BIND_UNLINK_PAIR, node->operands[0].value.reg,
                                            node->operands[2].value.reg};
        case OP_ILOADSETUNLINKN_REG_REG_INT_REG:
            return (general_binding_effect){GENERAL_BIND_UNLINK_PAIR, node->operands[1].value.reg,
                                            node->operands[3].value.reg};
        case OP_SWAP_REG_REG:
            return (general_binding_effect){GENERAL_BIND_SWAP, node->operands[0].value.reg,
                                            node->operands[1].value.reg};
        case OP_SWAPCALL_REG_FUNC_REG_REG_REG:
        case OP_LOADSETTPSWAP_REG_INT_REG_INT_REG:
            return (general_binding_effect){GENERAL_BIND_SWAP, node->operands[2].value.reg,
                                            node->operands[node->operand_count - 1].value.reg};
        case OP_CALL_REG_FUNC_REG:
        case OP_CALL1_REG_FUNC_REG:
        case OP_CALL2_REG_FUNC_REG_REG:
        case OP_CALL3_REG_FUNC_REG_REG_REG:
        case OP_CALL4_REG_FUNC_REG_REG_REG_REG:
        case OP_RET:
        case OP_RET_REG:
        case OP_RET_INT:
        case OP_ASSERTINITIALIZED_REG:
        case OP_NUMSCI_INT_INT_INT:
        case OP_ISETATTR1_REG_INT_REG:
        case OP_IGETATTR1_REG_INT_REG:
        case OP_GETATTRS_REG_REG_INT:
        case OP_SETTP_REG_INT:
        case OP_MKREF_REG_REG:
        case OP_DGT_REG_REG_REG:
        case OP_DLT_REG_REG_REG:
        case OP_DEQ_REG_REG_REG:
        case OP_DADD_REG_REG_REG:
        case OP_DMULT_REG_REG_REG:
        case OP_DCOPY_REG_REG:
        case OP_DTOS_REG:
        case OP_STOD_REG:
        case OP_STOI_REG:
        case OP_STOI_REG_REG:
        case OP_SCOPY_REG_REG:
        case OP_SGETATTR1_REG_INT_REG:
        case OP_LOAD_REG_STRING:
        case OP_LOADSETTP_REG_INT_INT:
        case OP_LOADSETTP_REG_STRING_INT:
        case OP_ITOS_REG:
        case OP_CONCAT_REG_REG_REG:
        case OP_CONCAT_REG_REG_STRING:
        case OP_CONCAT_REG_STRING_REG:
        case OP_APPEND_REG_REG:
        case OP_STRLEN_REG_REG:
        case OP_SUBSTRING_REG_REG_REG_REG:
        case OP_STRPOS_REG_REG_REG:
        case OP_FNDBLNK_REG_REG_REG:
        case OP_FNDNBLNK_REG_REG_REG:
        case OP_PARSEPOS2_REG_REG_REG_INT:
        case OP_PARSEWORDS3_REG_REG_REG_REG:
        case OP_PARSEWORDS3D_REG_REG_REG_REG:
        case OP_REQ_REG_REG_REG:
        case OP_REQ_REG_REG_STRING:
        case OP_RNE_REG_REG_STRING:
        case OP_SEQ_REG_REG_STRING:
        case OP_STEMGET_REG_REG_REG:
        case OP_STEMSET_REG_REG_REG:
        case OP_STEMRESET_REG_REG:
        case OP_NULL_REG:
        case OP_NULLN_REG_REG:
        case OP_NULLN_REG_REG_REG:
        case OP_NULLN_REG_REG_REG_REG:
        case OP_SIGNAL_STRING_STRING:
            return (general_binding_effect){GENERAL_BIND_UNCHANGED, 0, 0};
        default:
            /* A new cross-frame or outlined operation needs a mapping audit. */
            return (general_binding_effect){general_lowerings[opcode].op == RXVM_JIT_G_UNSUPPORTED_OP
                                            ? GENERAL_BIND_UNVERIFIED : GENERAL_BIND_UNCHANGED, 0, 0};
    }
}

enum { GENERAL_BIND_UNKNOWN = UINT8_MAX };

typedef struct general_frame_bindings {
    uint8_t slot[RXVM_JIT_GENERAL_MAX_REBOUND_SLOTS];
    uint8_t identity[RXVM_JIT_GENERAL_MAX_REBOUND_SLOTS];
    int reached;
} general_frame_bindings;

static size_t general_binding_index(const rxvm_jit_general_frame_reset *reset, size_t reg)
{
    for (size_t i = 0; i < reset->rebound_count; ++i)
        if (reset->rebound[i] == reg) return i;
    return SIZE_MAX;
}

static void general_apply_binding_effect(general_frame_bindings *bindings,
        const rxvm_jit_general_frame_reset *reset, general_binding_effect effect)
{
    if (effect.change == GENERAL_BIND_UNCHANGED) return;
    const size_t first = general_binding_index(reset, effect.first);
    if (effect.change == GENERAL_BIND_LINK) {
        bindings->slot[first] = GENERAL_BIND_UNKNOWN;
    } else if (effect.change == GENERAL_BIND_SWAP) {
        const size_t second = general_binding_index(reset, effect.second);
        const uint8_t slot = bindings->slot[first], identity = bindings->identity[first];
        bindings->slot[first] = bindings->slot[second];
        bindings->identity[first] = bindings->identity[second];
        bindings->slot[second] = slot;
        bindings->identity[second] = identity;
    } else {
        if (first != SIZE_MAX) bindings->slot[first] = (uint8_t)first;
        if (effect.change == GENERAL_BIND_UNLINK_PAIR) {
            const size_t second = general_binding_index(reset, effect.second);
            if (second != SIZE_MAX) bindings->slot[second] = (uint8_t)second;
        }
    }
}

static int general_merge_bindings(general_frame_bindings *to,
        const general_frame_bindings *from, size_t count)
{
    if (!to->reached) {
        *to = *from;
        return 1;
    }
    int changed = 0;
    for (size_t i = 0; i < count; ++i) {
        if (to->slot[i] != GENERAL_BIND_UNKNOWN && to->slot[i] != from->slot[i]) {
            to->slot[i] = GENERAL_BIND_UNKNOWN;
            changed = 1;
        }
        if (to->identity[i] != GENERAL_BIND_UNKNOWN && to->identity[i] != from->identity[i]) {
            to->identity[i] = GENERAL_BIND_UNKNOWN;
            changed = 1;
        }
    }
    return changed;
}

static void general_dirty_return_slots(const general_builder *builder, size_t frame,
        const general_binding_effect *effects, const rxvm_jit_general_frame_reset *reset,
        uint32_t *dirty_slots, uint32_t *dirty_identities)
{
    general_frame_bindings at[RXVM_JIT_GENERAL_MAX_NODES] = {0};
    const size_t call = builder->frames[frame].call_node;
    const size_t entry = builder->nodes[call].edges[0].node;
    at[entry].reached = 1;
    for (size_t i = 0; i < reset->rebound_count; ++i)
        at[entry].slot[i] = at[entry].identity[i] = (uint8_t)i;

    /* Each reachable binding starts at its base. At joins, preserve an
     * origin only if all incoming paths agree. An UNLINK restores the
     * binding even on a path whose incoming origin is unknown. */
    int changed;
    do {
        changed = 0;
        for (size_t i = entry; i < builder->region.count; ++i) {
            const rxvm_jit_general_node *node = &builder->nodes[i];
            if (!at[i].reached || node->op == RXVM_JIT_G_RETURN) continue;
            general_frame_bindings next = at[i];
            general_apply_binding_effect(&next, reset, effects[i]);
            if (node->op == RXVM_JIT_G_CALL) {
                /* A child touches only its own slot table. Only a compiled
                 * return can reach the parent's continuation within this run. */
                const size_t child = builder->nodes[node->edges[0].node].frame;
                const size_t continuation = builder->frames[child].continuation_node;
                if (continuation != SIZE_MAX)
                    changed |= general_merge_bindings(&at[continuation], &next, reset->rebound_count);
            } else {
                for (size_t e = 0; e < node->edge_count; ++e) {
                    const size_t successor = node->edges[e].node;
                    if (successor != SIZE_MAX)
                        changed |= general_merge_bindings(&at[successor], &next, reset->rebound_count);
                }
            }
        }
    } while (changed);

    for (size_t i = entry; i < builder->region.count; ++i) {
        if (!at[i].reached || builder->nodes[i].op != RXVM_JIT_G_RETURN) continue;
        for (size_t j = 0; j < reset->rebound_count; ++j) {
            if (at[i].slot[j] != j) *dirty_slots |= UINT32_C(1) << j;
            if (at[i].identity[j] != j) *dirty_identities |= UINT32_C(1) << j;
        }
    }
}

static void general_plan_frame_resets(general_builder *builder)
{
    general_binding_effect effects[RXVM_JIT_GENERAL_MAX_NODES];
    if (builder->sites->general_reactivate) {
        for (size_t i = 0; i < builder->region.count; ++i) {
            const rxvm_jit_general_node *node = &builder->nodes[i];
            const bin_code *canonical = builder->frames[node->frame].canonical;
            effects[i] = general_frame_effect(node, canonical[node->pc].instruction.opcode);
        }
    }
    for (size_t f = 1; f < builder->region.frame_count; ++f) {
        rxvm_jit_general_frame *frame = &builder->frames[f];
        rxvm_jit_general_frame_reset *reset = &frame->reset;
        if (!builder->sites->general_reactivate) {
            reset->full = 1;
            continue;
        }
        size_t previous = 1;
        while (previous < f && builder->frames[previous].procedure != frame->procedure) ++previous;
        if (previous < f) {
            *reset = builder->frames[previous].reset;
            continue;
        }

        /* Static call contexts can share one reserved frame. Include the
         * effects of every compiled context that can have used its storage.
         * Unsupported or abnormal exits end this native entry, so only
         * completed native returns can be followed by reactivation. */
        for (size_t i = 0; i < builder->region.count && !reset->full; ++i) {
            const rxvm_jit_general_node *node = &builder->nodes[i];
            if (builder->frames[node->frame].procedure != frame->procedure) continue;
            const general_binding_effect effect = effects[i];
            if (effect.change == GENERAL_BIND_UNVERIFIED ||
                ((effect.change == GENERAL_BIND_LINK || effect.change == GENERAL_BIND_SWAP) &&
                 !general_add_reset_slot(reset->rebound, &reset->rebound_count, effect.first)) ||
                (effect.change == GENERAL_BIND_SWAP &&
                 !general_add_reset_slot(reset->rebound, &reset->rebound_count, effect.second)))
                reset->full = 1;
        }
        if (reset->full || !reset->rebound_count) continue;

        uint32_t dirty_slots = 0, dirty_identities = 0;
        for (size_t context = f; context < builder->region.frame_count; ++context) {
            if (builder->frames[context].procedure == frame->procedure)
                general_dirty_return_slots(builder, context, effects, reset, &dirty_slots,
                                           &dirty_identities);
        }
        size_t retained = 0;
        for (size_t i = 0; i < reset->rebound_count; ++i) {
            const uint32_t reg = reset->rebound[i];
            if (dirty_slots & (UINT32_C(1) << i)) reset->rebound[retained++] = reg;
            if (dirty_identities & (UINT32_C(1) << i))
                reset->permuted[reset->permuted_count++] = reg;
        }
        reset->rebound_count = retained;
    }
}

static void general_bind_warm_call1(general_builder *builder)
{
    if (!builder->sites->general_warm_call1) return;
    for (size_t i = 1; i < builder->region.frame_count; ++i) {
        rxvm_jit_general_frame *frame = &builder->frames[i];
        const rxvm_jit_general_frame_reset *reset = &frame->reset;
        const rxvm_jit_general_node *call = &builder->nodes[frame->call_node];
        const rxvm_jit_general_frame *caller = &builder->frames[frame->parent];
        const bin_code *canonical = caller->canonical;
        if (reset->full || reset->rebound_count || reset->permuted_count ||
            canonical[call->pc].instruction.opcode != OP_CALL1_REG_FUNC_REG) continue;
        const bin_code *execution = caller->execution;
        frame->warm_call1_pc = execution + call->pc;
        frame->warm_result = call->operands[0].value.reg;
        frame->warm_argument = call->operands[1].value.reg;
        builder->region.warm_call1 = 1;
    }
}

static int compile_general(rxvm_jit_sites *sites, const module *mod,
                           const proc_runtime *procedure, site_record *record)
{
    module_sites *image = get_module_sites(sites, mod);
    if (!image) {
        record->refusal = "validation-unavailable";
        return 0;
    }
    rxvm_jit_region *region = &record->site.region;
    const int selected_call = region->latch_pc == SIZE_MAX;
    record->refusal = selected_call ? prepare_module_layout(image) : prepare_module_targets(image);
    if (record->refusal) return 0;
    const size_t first_pc = selected_call ? region->header_pc : procedure->start;
    const size_t last_pc = selected_call ? region->exit_pc : record->procedure_end;
    if (selected_call && (!(image->words[first_pc] & WORD_INSTRUCTION) ||
                          !(image->words[last_pc] & WORD_INSTRUCTION))) {
        record->refusal = "invalid-caller-boundary";
        return 0;
    }
    general_graph graph = {0};
    general_builder builder = {.sites = sites, .record = record, .calls = sites->general_calls};
    record->refusal = general_build_graph(image, first_pc, last_pc,
            selected_call ? RXVM_JIT_GENERAL_MAX_NODES : SIZE_MAX, selected_call, &graph);
    if (!record->refusal) {
        size_t header = general_node_index(&graph, region->header_pc);
        size_t latch = general_node_index(&graph, region->latch_pc);
        if (header == SIZE_MAX || (!selected_call && latch == SIZE_MAX) || procedure->locals < 0) {
            record->refusal = "invalid-loop-boundary";
        } else {
            if (selected_call) {
                /* Only the entry word is patched. Other callers and canonical
                 * transfers into the interior continue in the interpreter. */
                for (size_t i = 0; i < graph.count; ++i) graph.nodes[i].flags |= GENERAL_MEMBER;
            } else {
                record->refusal = general_members(&graph, header, latch, &record->blocked_target_pc);
            }
            if (!record->refusal) {
                builder.region.frame_count = 1;
                builder.frames[0] = (rxvm_jit_general_frame){
                    .procedure = procedure, .canonical = image->canonical,
                    .execution = image->execution, .entry_pc = region->header_pc,
                    .owned_locals = (size_t)rxvm_owned_local_count(procedure), .parent = SIZE_MAX,
                    .call_node = SIZE_MAX, .continuation_node = SIZE_MAX,
                    .continuation_pc = SIZE_MAX, .argument_reg = SIZE_MAX,
                };
                record->refusal = general_select_native(&builder, image, &graph, 0, 0, header,
                                                        latch, &record->blocked_target_pc);
                if (!selected_call && record->refusal == general_node_budget &&
                    builder.region.frame_count > 1) {
                    record->general_budget_retry_pc = record->blocked_target_pc;
                    record->blocked_target_pc = SIZE_MAX;
                    general_reset_selection(&builder, &graph);
                    record->refusal = general_select_native(&builder, image, &graph, 0, 0, header,
                                                            latch, &record->blocked_target_pc);
                }
                if (selected_call && !record->refusal && builder.region.frame_count < 2) {
                    record->refusal = "selected-call-not-lowered";
                    record->blocked_target_pc = record->general_call_pc;
                }
            }
        }
    }
    general_free_graph(&graph);
    if (record->refusal) return 0;

    general_plan_frame_resets(&builder);
    general_bind_warm_call1(&builder);
    rxvm_jit_general decoded = builder.region;
    int needs_frames = decoded.frame_count > 1;
    for (size_t i = 0; i < decoded.count; ++i) {
        rxvm_jit_general_node *node = &builder.nodes[i];
        if (node->op == RXVM_JIT_G_RETURN) {
            const rxvm_jit_general_frame *frame = &builder.frames[node->frame];
            node->edge_count = 1;
            node->edges[0] = (rxvm_jit_general_edge){
                .pc = frame->continuation_pc, .node = frame->continuation_node,
                .reason = RXVM_JIT_G_EDGE,
            };
        }
        if (node->op == RXVM_JIT_G_CALL || node->op == RXVM_JIT_G_RETURN ||
            node->op == RXVM_JIT_G_MKREF) ++decoded.vm_step_nodes;
        if (node->op >= RXVM_JIT_G_CALL) needs_frames = 1;
        if (node->helper) ++decoded.helper_nodes;
        else ++decoded.direct_nodes;
        if (node->op == RXVM_JIT_G_STRLEN) ++decoded.strlen_nodes;
        for (size_t e = 0; e < node->edge_count; ++e)
            if (node->edges[e].node == SIZE_MAX) ++decoded.exit_edges;
    }
    decoded.locals_count = builder.frames[0].locals_count;
    if (!needs_frames) decoded.frame_count = 0;
    rxvm_jit_general *general = malloc(sizeof(*general));
    rxvm_jit_general_node *owned = malloc(decoded.count * sizeof(*owned));
    rxvm_jit_general_frame *frames = needs_frames ? malloc(decoded.frame_count * sizeof(*frames)) : NULL;
    const int count_frames = selected_call && sites->profile_path;
    rxvm_jit_general_frame_counts *counts = count_frames ? calloc(decoded.frame_count, sizeof(*counts)) : NULL;
    if (!general || !owned || (needs_frames && !frames) || (count_frames && !counts)) {
        free(general);
        free(owned);
        free(frames);
        free(counts);
        record->refusal = "validation-unavailable";
        return 0;
    }
    memcpy(owned, builder.nodes, decoded.count * sizeof(*owned));
    if (frames) memcpy(frames, builder.frames, decoded.frame_count * sizeof(*frames));
    for (size_t i = 0; counts && i < decoded.frame_count; ++i) {
        const proc_runtime *procedure = frames[i].procedure;
        counts[i].module_id = procedure->binarySpace->module->module_number;
    }
    decoded.nodes = owned;
    decoded.frames = frames;
    decoded.frame_counts = counts;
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
    unsigned char digest[32];
    int compiled;
    if (selected_call) {
        const int have_identity = rxvm_jit_prebuilt_requested() &&
                                  rxvm_jit_reusable_identity(mod, region, digest);
        compiled = rxvm_jit_compile_reusable(region, have_identity ? digest : NULL,
                                              &record->site.program);
    } else {
        compiled = rxvm_jit_compile(region, &record->site.program);
    }
    if (!compiled) {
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
        [RXVM_JIT_G_HELPER_SIGNAL] = RXVM_JIT_EXIT_SIGNAL,
        [RXVM_JIT_G_CALL_GUARD] = RXVM_JIT_EXIT_GUARD,
        [RXVM_JIT_G_RETURN_GUARD] = RXVM_JIT_EXIT_GUARD,
    };
    if (!general || state->general_exit_node >= general->count ||
        reason >= RXVM_JIT_G_EXIT_REASON_COUNT || outcomes[reason] != outcome)
        return 0;
    const rxvm_jit_general_node *node = &general->nodes[state->general_exit_node];
    const size_t frame = outcome == RXVM_JIT_EXIT_RESUME && node->op == RXVM_JIT_G_RETURN
        ? general->frames[node->frame].parent : node->frame;
    if (state->general_frame != frame) return 0;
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
    if (reason == RXVM_JIT_G_CALL_GUARD) return node->op == RXVM_JIT_G_CALL;
    if (reason == RXVM_JIT_G_RETURN_GUARD) return node->op == RXVM_JIT_G_RETURN;
    if (reason == RXVM_JIT_G_HELPER_SIGNAL || reason == RXVM_JIT_G_HELPER_GUARD)
        return node->helper != NULL || node->op == RXVM_JIT_G_MKREF;
    return 1;
}
