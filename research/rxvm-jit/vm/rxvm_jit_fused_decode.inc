/* This decoder shares the canonical boundary map and the component shape
 * proofs with the caller and method decoders above. */
#include "rxflags.h"
#include "rxvm_jit_sweep_decode.inc"

enum {
    FUSED_BOUND_BRANCH = 1,
    FUSED_CALL = 8,
    FUSED_CALLEE_ASSERT = 9,
    FUSED_METHOD_BODY = 11,
    FUSED_GRAPH_MAX = FUSED_METHOD_BODY + 64 + 4
};

typedef struct fused_graph_node {
    size_t next[2], longest;
    int active;
} fused_graph_node;

/* Following any edge to the polled header ends this interval. An active
 * revisit of any other node disproves the bound. VM exits have no successor. */
static size_t fused_path_bound(fused_graph_node *graph, size_t node)
{
    fused_graph_node *current = &graph[node];
    if (current->active) return SIZE_MAX;
    if (current->longest) return current->longest;
    current->active = 1;
    size_t longest = 0;
    for (size_t i = 0; i < 2; ++i) {
        const size_t next = current->next[i];
        if (next == SIZE_MAX || next == 0) continue;
        const size_t path = fused_path_bound(graph, next);
        if (path == SIZE_MAX) return SIZE_MAX;
        if (path > longest) longest = path;
    }
    current->active = 0;
    return current->longest = longest + 1;
}

static size_t fused_poll_bound(const rxvm_jit_method *method)
{
    fused_graph_node graph[FUSED_GRAPH_MAX] = {0};
    const size_t ret = FUSED_METHOD_BODY + method->count;
    const size_t result_branch = ret + 1;
    const size_t latch = result_branch + 2;
    for (size_t i = 0; i <= latch; ++i) {
        graph[i].next[0] = i + 1;
        graph[i].next[1] = SIZE_MAX;
    }
    /* Caller BRT can leave the loop. A method BRF can exit to a collision
     * path in the interpreter; its native successor is the proved forward
     * target. Faults/guards exit before the failing operation and cannot
     * lengthen a path. CALL and RET transfer to their canonical successors. */
    graph[FUSED_BOUND_BRANCH].next[1] = SIZE_MAX;
    graph[FUSED_CALL].next[0] = FUSED_CALLEE_ASSERT;
    graph[result_branch].next[1] = latch;
    graph[latch].next[0] = 0;
    return fused_path_bound(graph, 0);
}

static int fused_opcode(const module_sites *image, size_t pc, Opcode opcode,
                        int operands)
{
    return pc < image->owner->segment.inst_size &&
           (image->words[pc] & WORD_INSTRUCTION) &&
           has_opcode(image->canonical + pc, opcode, operands);
}

const char *rxvm_jit_decode_fused(rxvm_jit_sites *sites, const module *mod,
        const proc_runtime *procedure, size_t from_pc, size_t header_pc,
        int header_poll, rxvm_jit_region *region, rxvm_jit_caller *caller,
        rxvm_jit_method *method, rxvm_jit_fused *fused, size_t *blocked_target_pc)
{
    enum { TAIL_BEFORE_LATCH = 7, BRIDGE_WIDTH = 13 };
    *blocked_target_pc = SIZE_MAX;
    if (!sites || !mod || !procedure || procedure->binarySpace != &mod->segment)
        return "fused-procedure-mismatch";
    const size_t end = procedure_end(mod, procedure);
    if (header_pc < procedure->start || from_pc <= header_pc || from_pc >= end ||
        from_pc - header_pc < TAIL_BEFORE_LATCH)
        return "unsupported-fused-backedge";
    module_sites *image = get_module_sites(sites, mod);
    if (!image) return "validation-unavailable";
    const char *refusal = prepare_module_targets(image);
    if (refusal) return refusal;
    if (!fused_opcode(image, from_pc, OP_BCTP_ID_REG, 2) ||
        image->canonical[from_pc + 1].index != header_pc)
        return "unsupported-fused-backedge";

    site_record caller_record = {
        .site.region = { .header_pc = from_pc - TAIL_BEFORE_LATCH },
        .procedure = procedure,
        .procedure_pc = procedure->start,
        .procedure_end = end,
        .blocked_target_pc = SIZE_MAX,
    };
    refusal = decode_caller(image, &caller_record, caller);
    if (refusal) {
        *blocked_target_pc = caller_record.blocked_target_pc;
        return refusal;
    }
    *region = caller_record.site.region;
    if (caller->loop_head_pc != header_pc || region->latch_pc != from_pc ||
        caller->call_pc - region->exit_pc != BRIDGE_WIDTH)
        return "unsupported-fused-bridge";
    const size_t mkref_pc = region->exit_pc;
    const size_t unlink_selected = mkref_pc + 3;
    const size_t unlink_argument = unlink_selected + 2;
    const size_t linkref = unlink_argument + 2;
    const size_t settype = linkref + 3;
    const bin_code *code = image->canonical;
    if (!fused_opcode(image, mkref_pc, OP_MKREF_REG_REG, 2) ||
        !fused_opcode(image, unlink_selected, OP_UNLINK_REG, 1) ||
        !fused_opcode(image, unlink_argument, OP_UNLINK_REG, 1) ||
        !fused_opcode(image, linkref, OP_LINKREF_REG_REG, 2) ||
        !fused_opcode(image, settype, OP_SETTP_REG_INT, 2))
        return "unsupported-fused-bridge";

    const size_t mkref_reg = code[mkref_pc + 1].index;
    const size_t argument_reg = code[caller->call_pc + 3].index;
    const size_t selected_reg = region->destination_reg;
    if (code[mkref_pc + 2].index != selected_reg ||
        code[unlink_selected + 1].index != selected_reg ||
        code[unlink_argument + 1].index != argument_reg ||
        code[linkref + 1].index != argument_reg ||
        code[linkref + 2].index != mkref_reg ||
        code[settype + 1].index != argument_reg ||
        mkref_reg == selected_reg || mkref_reg == argument_reg ||
        selected_reg == argument_reg || mkref_reg >= (size_t)procedure->locals ||
        argument_reg >= (size_t)procedure->locals)
        return "fused-bridge-registers";
    if (caller->max_reg < mkref_reg) caller->max_reg = mkref_reg;
    if (caller->max_reg < argument_reg) caller->max_reg = argument_reg;

    const proc_runtime *callee = image->execution[caller->call_pc + 2].handler;
    if (callee == procedure || callee->binarySpace != &mod->segment)
        return "unsupported-fused-callee";
    const size_t callee_end = procedure_end(mod, callee);
    if (callee_end <= callee->start || callee_end - callee->start <= 6)
        return "unsupported-fused-callee";
    const size_t body = callee->start + 6;
    const size_t numeric = callee->start + 2;
    if (interior_root_reason(image->words[numeric]) ||
        (image->words[numeric] & WORD_BRANCH)) {
        *blocked_target_pc = numeric;
        return "fused-callee-numeric-entry";
    }
    site_record method_record = {
        .site.region = { .header_pc = body },
        .procedure = callee,
        .procedure_pc = callee->start,
        .procedure_end = callee_end,
        .blocked_target_pc = SIZE_MAX,
    };
    refusal = decode_method(image, &method_record, method);
    if (refusal) {
        *blocked_target_pc = method_record.blocked_target_pc;
        return refusal;
    }
    const size_t ret = method_record.site.region.exit_pc;
    const size_t return_reg = code[ret + 1].index;
    if (code[numeric + 1].iconst < 5 ||
        code[numeric + 2].iconst < 1 || code[numeric + 2].iconst > 2 ||
        code[numeric + 3].iconst < 1 || code[numeric + 3].iconst > 2 ||
        method_slot_is_linked(method, return_reg))
        return "unsupported-fused-callee";
    const size_t bound = fused_poll_bound(method);
    if (bound == SIZE_MAX) return "unbounded-fused-poll-path";
    rxvm_jit_fused_sweep *sweep = NULL;
    if (sites->sweep_mode) {
        refusal = decode_fused_sweep(sites, image, callee, method, body, ret, &sweep,
                                     blocked_target_pc);
        if (refusal) return refusal;
        header_poll = 0;
    }

    const uint32_t requested = (uint32_t)code[settype + 2].iconst;
    const uint32_t force = RXFLAGS_PUBLIC_WRITE(0, requested);
    *fused = (rxvm_jit_fused){
        .callee = callee,
        .callee_entry_pc = callee->start,
        .callee_numeric_pc = numeric,
        .callee_body_pc = body,
        .callee_ret_pc = ret,
        .callee_return_reg = return_reg,
        .callee_locals = (size_t)callee->locals,
        .return_pc = region->header_pc,
        .mkref_reg = mkref_reg,
        .unlink_selected_pc = unlink_selected,
        .unlink_argument_pc = unlink_argument,
        .linkref_pc = linkref,
        .argument_reg = argument_reg,
        .settype_pc = settype,
        .status_offset = offsetof(value, status) + offsetof(value_type, all_type_flags),
        .type_flags = force,
        .type_preserve = RXFLAGS_PUBLIC_WRITE(UINT32_MAX, requested) & ~force,
        .test_poll = caller->test_poll,
        .header_poll = header_poll,
        .max_unpolled = header_poll ? bound : 1,
        .sweep = sweep
    };
    region->header_pc = header_pc;
    region->kind = RXVM_JIT_FUSED_LOOP;
    region->method = method;
    region->fused = fused;
    return NULL;
}

int rxvm_jit_valid_fused_exit(const rxvm_jit_region *region, uint32_t outcome,
                              const rxvm_jit_state *state)
{
    if (!region || !region->fused || !region->caller || !region->method)
        return 0;
    const rxvm_jit_fused *fused = region->fused;
    if (!state || state->fused_in_callee > (fused->sweep ? 2u : 1u) ||
        state->iterations > state->fused_retired ||
        (outcome != RXVM_JIT_EXIT_RESUME && outcome != RXVM_JIT_EXIT_GUARD &&
         outcome != RXVM_JIT_EXIT_INTERRUPT))
        return 0;
    const size_t pc = state->exit_pc;
    if (outcome == RXVM_JIT_EXIT_INTERRUPT && fused->header_poll)
        return !state->fused_in_callee && pc == region->header_pc;
    if (fused->sweep && state->fused_in_callee) {
        const rxvm_jit_fused_sweep *sweep = fused->sweep;
        if (outcome == RXVM_JIT_EXIT_RESUME) return 0;
        if (state->fused_in_callee == 2)
            return sweep_node_index(sweep->abs, sweep->abs_count, pc) != SIZE_MAX;
        return pc == fused->callee_entry_pc || pc == fused->callee_numeric_pc ||
               sweep_node_index(sweep->method, sweep->method_count, pc) != SIZE_MAX;
    }
    if (state->fused_in_callee) {
        const rxvm_jit_method *method = region->method;
        if (outcome != RXVM_JIT_EXIT_RESUME &&
            (pc == fused->callee_entry_pc || pc == fused->callee_numeric_pc ||
             pc == fused->callee_ret_pc))
            return 1;
        for (size_t i = 0; i < method->count; ++i) {
            const rxvm_jit_method_op *op = &method->ops[i];
            if (outcome == RXVM_JIT_EXIT_RESUME ?
                op->opcode == RXVM_JIT_M_BRFALSE && pc == op->c : pc == op->pc)
                return 1;
        }
        return 0;
    }
    if (outcome == RXVM_JIT_EXIT_RESUME) return pc == region->taken_pc;
    const size_t caller_pcs[] = {
        region->header_pc, region->branch_pc, region->attribute_pc, region->exit_pc,
        fused->unlink_selected_pc, fused->unlink_argument_pc, fused->linkref_pc,
        fused->settype_pc, region->caller->call_pc, fused->return_pc,
        region->caller->count_pc, region->latch_pc
    };
    for (size_t i = 0; i < sizeof(caller_pcs) / sizeof(caller_pcs[0]); ++i)
        if (pc == caller_pcs[i]) return 1;
    return 0;
}
