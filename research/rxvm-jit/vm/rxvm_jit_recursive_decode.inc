/* Build each admitted procedure once, independently of the recursive
 * activation path. General opcode decoding and canonical CFGs are shared. */
enum {
    RECURSIVE_PROCEDURE_NODE_LIMIT = 512,
    RECURSIVE_GROUP_NODE_LIMIT = 1800,
    RECURSIVE_GROUP_PROCEDURE_LIMIT = 16,
    RECURSIVE_EXTENDED_GROUP_NODE_LIMIT = 3200,
    RECURSIVE_SUPPORT_CANDIDATES = 64
};

typedef struct recursive_builder {
    rxvm_jit_sites *sites;
    site_record *record;
    rxvm_jit_recursive_procedure *procedures;
    const char *support_names;
    const proc_runtime *refused[RECURSIVE_SUPPORT_CANDIDATES];
    size_t count, refused_count, nodes;
    size_t procedure_limit, node_limit;
} recursive_builder;

static void free_recursive(const rxvm_jit_recursive *group)
{
    for (size_t i = 0; i < group->count; ++i) {
        free((void *)group->procedures[i].general.nodes);
        free(group->procedures[i].node_counts);
        free(group->procedures[i].stretch);
    }
    free((void *)group->procedures);
    free(group->direct_pair);
    if (group->owner_inline && group->owner_inline->dispose) group->owner_inline->dispose(group->owner_inline);
    free(group->owner_inline);
    free((void *)group);
}

static int recursive_same_procedure(const proc_runtime *left, const proc_runtime *right)
{
    return left->binarySpace == right->binarySpace && left->start == right->start;
}

static size_t recursive_procedure_index(const recursive_builder *builder, const proc_runtime *proc)
{
    for (size_t i = 0; i < builder->count; ++i)
        if (recursive_same_procedure(proc, builder->procedures[i].frame.procedure)) return i;
    return SIZE_MAX;
}

static const proc_runtime *recursive_call_target(const rxvm_jit_recursive_procedure *procedure,
        const rxvm_jit_general_node *node)
{
    const bin_code *execution = procedure->frame.execution;
    const proc_runtime *target = execution[node->pc + 2].handler;
    if (!target || !target->binarySpace || !target->binarySpace->module ||
        target->start >= target->binarySpace->inst_size ||
        target->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT)
        return NULL;
    return target;
}

static int recursive_decode_call(const general_graph *graph, const general_graph_node *source,
        const bin_code *canonical, rxvm_jit_general_node *node, size_t *locals_count,
        int dynamic_arity)
{
    const int opcode = canonical[source->pc].instruction.opcode;
    node->recursive_call_form = RXVM_JIT_FIXED_CALL;
    node->recursive_arity = node->operand_count - 1;
    if (opcode == OP_CALL_REG_FUNC_REG || opcode == OP_SWAPCALL_REG_FUNC_REG_REG_REG ||
        opcode == OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG ||
        opcode == OP_SETTPCALL_REG_FUNC_REG_REG_INT) {
        const size_t count_reg = node->operands[1].value.reg;
        if (opcode == OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG) {
            node->recursive_call_form = RXVM_JIT_TYPED_SWAPPED_CALL;
            node->recursive_arity = SIZE_MAX;
        } else if (opcode == OP_SETTPCALL_REG_FUNC_REG_REG_INT) {
            node->recursive_call_form = RXVM_JIT_TYPED_COUNTED_CALL;
            node->recursive_arity = SIZE_MAX;
        } else if (opcode == OP_SWAPCALL_REG_FUNC_REG_REG_REG) {
            node->recursive_call_form = RXVM_JIT_SWAPPED_CALL;
            node->recursive_arity = dynamic_arity ? SIZE_MAX : 1;
        } else {
            node->recursive_call_form = RXVM_JIT_COUNTED_CALL;
            node->recursive_arity = general_counted_arity(graph, source, canonical, count_reg);
        }
        if (node->recursive_arity == SIZE_MAX) {
            if (!dynamic_arity) return 0;
        } else {
            if (count_reg >= INT_MAX - node->recursive_arity) return 0;
            const size_t extent = count_reg + 1 + node->recursive_arity;
            if (extent > *locals_count) *locals_count = extent;
        }
    }
    return source->target_count == 1;
}

static const char *recursive_decode_procedure(recursive_builder *builder, const proc_runtime *proc,
                                               size_t procedure_budget)
{
    const bin_space *space = proc->binarySpace;
    if (!space || !space->module || !space->module->execution_image ||
        proc->start >= space->inst_size || proc->start >= proc->end ||
        proc->end > space->inst_size || proc->locals < 0 || space->globals < 0 ||
        (size_t)proc->locals + (size_t)space->globals >= INT_MAX)
        return "invalid-recursive-procedure";

    module_sites *image = get_module_sites(builder->sites, space->module);
    if (!image) return "validation-unavailable";
    const char *failure = prepare_module_layout(image);
    if (failure) return failure;
    if (!(image->words[proc->start] & WORD_INSTRUCTION) ||
        (proc->end != space->inst_size && !(image->words[proc->end] & WORD_INSTRUCTION)))
        return "invalid-recursive-boundary";

    general_graph graph = {0};
    size_t budget = builder->node_limit - builder->nodes;
    if (budget > procedure_budget) budget = procedure_budget;
    failure = general_build_graph(image, proc->start, proc->end, budget, 1, &graph);
    if (failure) {
        general_free_graph(&graph);
        return failure;
    }

    const size_t argument_reg = (size_t)proc->locals + (size_t)space->globals + 1;
    size_t max_locals = argument_reg;
    rxvm_jit_general_node *nodes = calloc(graph.count, sizeof(*nodes));
    const int profile = builder->sites->profile_path != NULL;
    rxvm_jit_recursive_node_counts *counts = profile ? calloc(graph.count, sizeof(*counts)) : NULL;
    if (!nodes || (profile && !counts)) {
        general_free_graph(&graph);
        free(nodes);
        free(counts);
        return "validation-unavailable";
    }
    int table_dispatch = builder->support_names && builder->sites->recursive_owner_checks &&
        !builder->sites->recursive_stack_mode && proc->end <= INT_MAX;
    if (table_dispatch) {
        size_t tables = 0, targets = 0;
        for (size_t i = 0; i < graph.count; ++i) {
            const bin_code *op = image->canonical + graph.nodes[i].pc;
            if (op->instruction.opcode != OP_JUMPR_REG_BINARY) continue;
            ++tables;
            if (!mark_jump_table(space, op[2].index, image->words)) {
                table_dispatch = 0;
                break;
            }
        }
        if (tables)
            for (size_t i = 0; i < graph.count; ++i)
                if (image->words[graph.nodes[i].pc] & WORD_TABLE) ++targets;
        /* Bound generated switch cases per table in this procedure. */
        table_dispatch = table_dispatch && tables && targets <= 64;
    }
    for (size_t i = 0; i < graph.count; ++i) {
        const general_graph_node *source = &graph.nodes[i];
        rxvm_jit_general_node node = {0};
        size_t locals = max_locals;
        if (table_dispatch && image->canonical[source->pc].instruction.opcode == OP_JUMPR_REG_BINARY &&
            i + 1 < graph.count) {
            const size_t reg = image->canonical[source->pc + 1].index;
            if (reg < (size_t)INT_MAX && reg < argument_reg + RXVM_JIT_RECURSIVE_MAX_ARGS) {
                node.pc = source->pc;
                node.op = RXVM_JIT_G_JUMPR;
                node.helper = rxvm_jit_general_helper_for(OP_JUMPR_REG_BINARY, RXVM_JIT_ITOS_CANONICAL, 0);
                node.operand_count = 1;
                node.operands[0] = (rxvm_jit_general_operand){.kind = 'R', .value.reg = reg};
                node.edge_count = 1;
                node.edges[0] = (rxvm_jit_general_edge){.pc = graph.nodes[i + 1].pc, .node = i + 1};
                if (reg >= max_locals) max_locals = reg + 1;
                nodes[i] = node;
                continue;
            }
        }
        if (!general_decode_node(space, source, INT_MAX, builder->sites, 1, 1, &node, &locals) ||
            (node.op == RXVM_JIT_G_CALL &&
             !recursive_decode_call(&graph, source, image->canonical, &node, &locals,
                                    builder->support_names != NULL))) {
            nodes[i] = (rxvm_jit_general_node){.pc = source->pc,
                                              .op = RXVM_JIT_G_UNSUPPORTED_OP};
            continue;
        }
        const int opcode = image->canonical[node.pc].instruction.opcode;
        if (opcode == OP_NULL_REG) node.stack_helper = RXVM_JIT_STACK_HELPER_NULL;
        if (opcode == OP_SEQ_REG_REG_STRING) node.stack_helper = RXVM_JIT_STACK_HELPER_COMPARE_STRING;
        max_locals = locals;
        for (size_t e = 0; e < node.edge_count; ++e) {
            const size_t pc = source->targets[e];
            node.edges[e] = (rxvm_jit_general_edge){
                .pc = pc, .node = general_node_index(&graph, pc), .reason = RXVM_JIT_G_EDGE,
            };
        }
        nodes[i] = node;
    }
    if (table_dispatch)
        for (size_t i = 0; i < graph.count; ++i)
            nodes[i].recursive_table_target = (image->words[nodes[i].pc] & WORD_TABLE) != 0;
    rxvm_jit_recursive_procedure *procedure = &builder->procedures[builder->count++];
    procedure->frame = (rxvm_jit_general_frame){
        .procedure = proc, .canonical = image->canonical, .execution = image->execution,
        .entry_pc = proc->start, .locals_count = max_locals, .argument_reg = argument_reg,
        .owned_locals = (size_t)rxvm_owned_local_count(proc),
    };
    procedure->general = (rxvm_jit_general){
        .nodes = nodes, .count = graph.count, .locals_count = max_locals,
        .int_offset = offsetof(value, int_value),
        .reference_payload_offset = offsetof(value, reference_payload),
        .native_ops_offset = offsetof(value, native_payload_ops),
        .string_length_offset = offsetof(value, string_length), .profile = profile,
    };
#ifndef NUTF8
    procedure->general.string_chars_offset = offsetof(value, string_chars);
    procedure->general.status_offset = offsetof(value, status);
    procedure->general.utf8_valid_count_mask = RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID;
#endif
#ifdef CREXX_RXVM_JIT_ASYNC_TEST
    procedure->general.test_poll = 1;
#endif
    procedure->node_counts = counts;
    builder->nodes += graph.count;
    general_free_graph(&graph);
    return NULL;
}

static int recursive_named_support(const char *names, const proc_runtime *target)
{
    const char *name = target->name;
    if (!name) return 0;
    if (!strncmp(name, "§", sizeof("§") - 1)) name += sizeof("§") - 1;
    const size_t length = strlen(name);
    while (*names) {
        const size_t token = strcspn(names, ",");
        if (token == length && !strncmp(names, name, length)) return 1;
        names += token;
        if (*names) ++names;
    }
    return 0;
}

#include "rxvm_jit_direct_pair_decode.inc"

static int recursive_owner_name(const proc_runtime *procedure, const char *name, size_t length)
{
    const char *actual = procedure->name;
    if (!actual || !length) return 0;
    if (!strncmp(actual, "§", sizeof("§") - 1)) actual += sizeof("§") - 1;
    return strlen(actual) == length && !strncmp(actual, name, length);
}

static int recursive_owner_edge(const char *chain, const proc_runtime *caller,
                                const proc_runtime *callee)
{
    if (!chain) return 0;
    int ordinal = 1;
    for (const char *next = strchr(chain, ','); next; next = strchr(chain, ','), ++ordinal) {
        const char *after = strchr(next + 1, ',');
        const size_t length = after ? (size_t)(after - (next + 1)) : strlen(next + 1);
        if (recursive_owner_name(caller, chain, (size_t)(next - chain)) &&
            recursive_owner_name(callee, next + 1, length)) return ordinal;
        chain = next + 1;
    }
    return 0;
}

static rxvm_jit_owner_inline *recursive_owner_inline(const rxvm_jit_recursive *group, size_t entry_count)
{
    size_t members[RXVM_JIT_OWNER_EDGES + 1], calls[RXVM_JIT_OWNER_EDGES], arity[RXVM_JIT_OWNER_EDGES];
    for (size_t d = 0; d <= RXVM_JIT_OWNER_EDGES; ++d) members[d] = SIZE_MAX;
    for (size_t d = 0; d < RXVM_JIT_OWNER_EDGES; ++d) calls[d] = SIZE_MAX;
    for (size_t p = 0; p < group->count; ++p) {
        const rxvm_jit_general *body = &group->procedures[p].general;
        for (size_t n = 0; n < body->count; ++n) {
            const rxvm_jit_general_node *node = &body->nodes[n];
            if (!node->recursive_owner_frame) continue;
            size_t d = (size_t)node->recursive_owner_frame - 1;
            size_t child = node->recursive_callee;
            if (d >= RXVM_JIT_OWNER_EDGES || calls[d] != SIZE_MAX ||
                (members[d] != SIZE_MAX && members[d] != p) ||
                (members[d + 1] != SIZE_MAX && members[d + 1] != child)) return NULL;
            const rxvm_jit_general_frame *layout = &group->procedures[child].frame;
            size_t count = node->recursive_arity == SIZE_MAX ?
                    layout->locals_count - layout->argument_reg : node->recursive_arity;
            if (!count || count > RXVM_JIT_RECURSIVE_MAX_ARGS ||
                layout->argument_reg + count > RXVM_JIT_INLINE_REGISTERS ||
                layout->owned_locals != (size_t)((proc_runtime *)layout->procedure)->locals) return NULL;
            members[d] = p;
            members[d + 1] = child;
            calls[d] = n;
            arity[d] = count;
        }
    }
    for (size_t d = 0; d < RXVM_JIT_OWNER_EDGES; ++d)
        if (calls[d] == SIZE_MAX) return NULL;
    for (size_t d = 1; d < RXVM_JIT_OWNER_EDGES; ++d) {
        const rxvm_jit_recursive_procedure *parent = &group->procedures[members[d]];
        const rxvm_jit_general_node *call = &parent->general.nodes[calls[d]];
        if (call->recursive_call_form != RXVM_JIT_FIXED_CALL &&
            call->operands[1].value.reg + 1 + arity[d] > parent->frame.argument_reg + arity[d - 1])
            return NULL;
    }
    for (size_t d = 1; d <= RXVM_JIT_OWNER_EDGES; ++d)
        for (size_t ancestor = 0; ancestor < d; ++ancestor)
            if (members[d] == members[ancestor]) return NULL;
    rxvm_jit_owner_inline *plan = calloc(1, sizeof(*plan));
    if (plan) {
        plan->entry_count = entry_count;
        memcpy(plan->members, members, sizeof(members));
        memcpy(plan->calls, calls, sizeof(calls));
        memcpy(plan->arity, arity, sizeof(arity));
    }
    return plan;
}

/* While executing generated code, only these admitted instructions consume a
 * frame's permutation or restore an argument binding from its base. The
 * ordinary dispatcher sees all metadata initialized on entry from a bailout. */
static unsigned recursive_owner_initialization(const rxvm_jit_recursive_procedure *procedure)
{
    const size_t argument_reg = procedure->frame.argument_reg;
    const bin_code *canonical = procedure->frame.canonical;
    unsigned init = 0;
    for (size_t i = 0; i < procedure->general.count; ++i) {
        const rxvm_jit_general_node *node = &procedure->general.nodes[i];
        if (node->op == RXVM_JIT_G_UNSUPPORTED_OP) continue;
        const int opcode = canonical[node->pc].instruction.opcode;
        switch (opcode) {
            case OP_SWAP_REG_REG:
            case OP_SWAPN_REG_REG_REG_REG:
            case OP_SWAPN_REG_REG_REG_REG_REG_REG:
            case OP_SWAPN_REG_REG_REG_REG_REG_REG_REG_REG:
            case OP_SETTPSWAP_REG_INT_REG:
            case OP_LOADSETTPSWAP_REG_INT_REG_INT_REG:
            case OP_SWAPSETTP_REG_REG_REG_INT:
            case OP_SWAPCALL_REG_FUNC_REG_REG_REG:
            case OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG:
                init |= RXVM_JIT_OWNER_INIT_IDENTITIES | RXVM_JIT_OWNER_INIT_ARGUMENT_BASES;
                break;
        }

        unsigned binding_operands = 0;
        switch (node->op) {
            case RXVM_JIT_G_LINKATTR:
            case RXVM_JIT_G_MINLINKATTR:
            case RXVM_JIT_G_LINKREF:
            case RXVM_JIT_G_UNLINK:
            case RXVM_JIT_G_UNLINKBR:
                binding_operands = 1u << 0;
                break;
            case RXVM_JIT_G_UNLINK2:
                binding_operands = (1u << 0) | (1u << 1);
                break;
            case RXVM_JIT_G_IGETUNLINK:
                binding_operands = 1u << 1;
                break;
            case RXVM_JIT_G_ISETUNLINK2:
                binding_operands = (1u << 0) | (1u << 2);
                break;
            case RXVM_JIT_G_ILOADSETUNLINK2:
                binding_operands = (1u << 1) | (1u << 3);
                break;
            case RXVM_JIT_G_MKREF:
                init |= RXVM_JIT_OWNER_INIT_ARGUMENT_BASES;
                break;
            default:
                break;
        }
        for (size_t n = 0; n < node->operand_count; ++n)
            if ((binding_operands & (1u << n)) && node->operands[n].value.reg >= argument_reg)
                init |= RXVM_JIT_OWNER_INIT_ARGUMENT_BASES;
    }
    return init;
}

static void recursive_admit_support(recursive_builder *builder)
{
    const char *names = builder->support_names;
    const size_t procedure_budget = names ? RXVM_JIT_RECURSIVE_MAX_NODES :
                                            RECURSIVE_PROCEDURE_NODE_LIMIT;
    for (size_t p = 0; p < builder->count; ++p) {
        const rxvm_jit_recursive_procedure *procedure = &builder->procedures[p];
        const rxvm_jit_general *general = &procedure->general;
        for (size_t i = 0; i < general->count; ++i) {
            if (builder->count == builder->procedure_limit ||
                builder->refused_count == RECURSIVE_SUPPORT_CANDIDATES)
                return;
            const rxvm_jit_general_node *node = &general->nodes[i];
            if (node->op != RXVM_JIT_G_CALL) continue;
            const proc_runtime *target = recursive_call_target(procedure, node);
            if (!target || (names && !recursive_named_support(names, target)) ||
                recursive_procedure_index(builder, target) != SIZE_MAX) continue;
            size_t rejected = 0;
            while (rejected < builder->refused_count &&
                   !recursive_same_procedure(target, builder->refused[rejected])) ++rejected;
            if (rejected != builder->refused_count) continue;
            if (recursive_decode_procedure(builder, target, procedure_budget))
                builder->refused[builder->refused_count++] = target;
        }
    }
}

static void recursive_bind_procedure(recursive_builder *builder, size_t index)
{
    rxvm_jit_recursive_procedure *procedure = &builder->procedures[index];
    rxvm_jit_general *general = &procedure->general;
    rxvm_jit_general_node *nodes = (rxvm_jit_general_node *)general->nodes;
    nodes[0].recursive_entry = 1;
    for (size_t i = 0; i < general->count; ++i) {
        rxvm_jit_general_node *node = &nodes[i];
        const bin_code *canonical = procedure->frame.canonical;
        const int opcode = canonical[node->pc].instruction.opcode;
        if (node->op == RXVM_JIT_G_UNSUPPORTED_OP &&
            (general_cross_ops[opcode] == RXVM_JIT_G_CALL ||
             opcode == OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG ||
             opcode == OP_SETTPCALL_REG_FUNC_REG_REG_INT)) {
            const proc_runtime *callee = recursive_call_target(procedure, node);
            general_record_call_refusal(builder->sites, builder->record, procedure->frame.procedure,
                    node->pc, "unsupported-call-operands-or-arity",
                    callee ? callee->binarySpace->module : NULL, callee ? callee->start : SIZE_MAX);
        }
        if (node->op == RXVM_JIT_G_CALL) {
            const proc_runtime *callee = recursive_call_target(procedure, node);
            const size_t target = callee ? recursive_procedure_index(builder, callee) : SIZE_MAX;
            const char *reason = NULL;
            if (target != SIZE_MAX && node->edges[0].node != SIZE_MAX) {
                const rxvm_jit_general_frame *frame = &builder->procedures[target].frame;
                const size_t arity = node->recursive_arity == SIZE_MAX ?
                    RXVM_JIT_RECURSIVE_MAX_ARGS : node->recursive_arity;
                if (frame->locals_count - frame->argument_reg <= arity) {
                    node->recursive_callee = target;
                    node->recursive_owner_frame = recursive_owner_edge(
                            builder->sites->recursive_owner_frame_chain, procedure->frame.procedure, callee);
                } else
                    reason = "callee-live-register-window";
            } else if (target != SIZE_MAX) {
                reason = "unsupported-call-continuation";
            } else {
                reason = callee ? "callee-outside-group" : "unresolved-bytecode-callee";
            }
            if (reason) {
                general_record_call_refusal(builder->sites, builder->record, procedure->frame.procedure,
                        node->pc, reason, callee ? callee->binarySpace->module : NULL,
                        callee ? callee->start : SIZE_MAX);
                const int entry = node->recursive_entry, label = node->recursive_table_target;
                *node = (rxvm_jit_general_node){.pc = node->pc, .recursive_entry = entry,
                                                .recursive_table_target = label,
                                                .op = RXVM_JIT_G_UNSUPPORTED_OP};
            }
        }
        if (node->op == RXVM_JIT_G_CALL || node->op == RXVM_JIT_G_RETURN ||
            node->op == RXVM_JIT_G_MKREF) ++general->vm_step_nodes;
        if (node->helper) ++general->helper_nodes;
        else if (node->op != RXVM_JIT_G_UNSUPPORTED_OP) ++general->direct_nodes;
        if (node->op == RXVM_JIT_G_STRLEN) ++general->strlen_nodes;
        for (size_t e = 0; e < node->edge_count; ++e)
            if (node->edges[e].node == SIZE_MAX) ++general->exit_edges;
    }
    for (size_t i = 0; i + 1 < general->count; ++i) {
        const rxvm_jit_general_node *node = &nodes[i];
        rxvm_jit_general_node *next = &nodes[i + 1];
        if (next->op == RXVM_JIT_G_UNSUPPORTED_OP) continue;
        const bin_code *canonical = procedure->frame.canonical;
        const FlowType flow = layouts[canonical[node->pc].instruction.opcode].flow;
        if (flow == FLOW_NEXT && (node->op == RXVM_JIT_G_CALL ||
                                 node->op == RXVM_JIT_G_UNSUPPORTED_OP))
            next->recursive_entry = 1;
    }
}

static int recursive_has_root_cycle(const recursive_builder *builder)
{
    unsigned char visited[RXVM_JIT_RECURSIVE_MAX_PROCEDURES] = {1};
    size_t queue[RXVM_JIT_RECURSIVE_MAX_PROCEDURES] = {0};
    size_t count = 1;
    for (size_t next = 0; next < count; ++next) {
        const rxvm_jit_general *body = &builder->procedures[queue[next]].general;
        for (size_t i = 0; i < body->count; ++i) {
            const rxvm_jit_general_node *node = &body->nodes[i];
            if (node->op != RXVM_JIT_G_CALL) continue;
            if (!node->recursive_callee) return 1;
            if (visited[node->recursive_callee]) continue;
            visited[node->recursive_callee] = 1;
            queue[count++] = node->recursive_callee;
        }
    }
    return 0;
}

#include "rxvm_jit_stretch_profile.inc"

static int compile_recursive(rxvm_jit_sites *sites, const module *mod,
        const proc_runtime *procedure, site_record *record,
        const proc_runtime *const *members, size_t count)
{
    rxvm_jit_recursive *group = calloc(1, sizeof(*group));
    const int extended = sites->recursive_extended_group;
    recursive_builder builder = {
        .sites = sites, .record = record, .support_names = sites->recursive_support,
        .procedure_limit = extended ? RXVM_JIT_RECURSIVE_MAX_PROCEDURES : RECURSIVE_GROUP_PROCEDURE_LIMIT,
        .node_limit = extended ? RECURSIVE_EXTENDED_GROUP_NODE_LIMIT : RECURSIVE_GROUP_NODE_LIMIT,
    };
    builder.procedures = calloc(builder.procedure_limit, sizeof(*builder.procedures));
    if (!group || !builder.procedures) {
        free(group);
        free(builder.procedures);
        record->refusal = "validation-unavailable";
        return 0;
    }
    group->procedures = builder.procedures;
    record->refusal = recursive_decode_procedure(&builder, procedure, RECURSIVE_PROCEDURE_NODE_LIMIT);
    for (size_t i = 0; !record->refusal && i < count; ++i)
        if (recursive_procedure_index(&builder, members[i]) == SIZE_MAX)
            record->refusal = recursive_decode_procedure(&builder, members[i],
                                                        RECURSIVE_PROCEDURE_NODE_LIMIT);
    if (record->refusal) {
        group->count = builder.count;
        free_recursive(group);
        return 0;
    }
    group->cycle_count = count;
    group->stack_mode = sites->recursive_stack_mode;
    recursive_admit_support(&builder);
    group->count = builder.count;
    for (size_t i = 0; i < builder.count; ++i) recursive_bind_procedure(&builder, i);
    if (sites->recursive_owner_inline)
        group->owner_inline = recursive_owner_inline(group, sites->recursive_cycle_entries ? count : group->count);
    if (sites->recursive_owner_frame_chain)
        for (size_t i = 0; i < builder.count; ++i)
            builder.procedures[i].owner_frame_init = recursive_owner_initialization(&builder.procedures[i]);
    if (sites->recursive_direct_pair) group->direct_pair = recursive_direct_pair(group);
    if (!sites->recursive_direct_root && !recursive_has_root_cycle(&builder)) {
        record->refusal = "no-lowered-recursive-cycle";
        free_recursive(group);
        return 0;
    }

    if (sites->profile_path && !group->stack_mode && !group->direct_pair)
        bind_recursive_stretch(&builder, getenv("CREXX_RXVM_JIT_RECURSIVE_STRETCH"));
    rxvm_jit_site *site = &record->site;
    site->region.recursive = group;
    site->region.general = &builder.procedures[0].general;
    site->region.header_pc = procedure->start;
    site->recursive_procedure = 0;
    site->recursive_node = 0;
    record->region_valid = 1;
    (void)mod;
    if (rxvm_jit_compile(&site->region, &site->program)) return 1;
    record->refusal = "compile-failed";
    return 0;
}
