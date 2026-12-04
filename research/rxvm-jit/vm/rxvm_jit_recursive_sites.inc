/* Nominate a cyclic group from a live direct-call chain. Descriptors and
 * patched entries are local to the same prepared execution generation. */
static int recursive_scope_matches(const rxvm_jit_sites *sites, const proc_runtime *procedure)
{
    const char *scope = sites->recursive_procedure;
    if (!scope) return 1;
    const char *name = procedure->name;
    return name && (!strcmp(name, scope) ||
        (!strncmp(name, "§", sizeof("§") - 1) && !strcmp(name + sizeof("§") - 1, scope)));
}

static recursive_candidate *recursive_candidate_for(rxvm_jit_sites *sites,
        const proc_runtime *procedure)
{
    const size_t slot = ((uintptr_t)procedure->binarySpace / sizeof(void *) ^
                         procedure->start * 2654435761u) % RECURSIVE_CANDIDATE_SLOTS;
    for (size_t probe = 0; probe < RECURSIVE_CANDIDATE_PROBES; ++probe) {
        recursive_candidate *candidate = &sites->recursive_candidates[
            (slot + probe) % RECURSIVE_CANDIDATE_SLOTS];
        if (!candidate->procedure) candidate->procedure = procedure;
        if (recursive_same_procedure(candidate->procedure, procedure)) return candidate;
    }
    if (sites->profile_path && sites->recursive_candidate_misses < UINT64_MAX)
        ++sites->recursive_candidate_misses;
    return NULL;
}

static size_t recursive_direct_call_pc(const stack_frame *frame, const bin_code *source)
{
    const proc_runtime *caller = frame->parent->procedure;
    const bin_space *space = caller->binarySpace;
    if (!space || !space->module || !space->module->execution_image) return SIZE_MAX;
    const bin_code *execution = space->module->execution_image;
    const uintptr_t begin = (uintptr_t)execution;
    const uintptr_t address = (uintptr_t)source;
    if (address < begin || (address - begin) % sizeof(bin_code)) return SIZE_MAX;
    const size_t pc = (address - begin) / sizeof(bin_code);
    if (pc < caller->start || pc >= caller->end || pc >= space->inst_size)
        return SIZE_MAX;

    const opcode_layout *layout = instruction_layout(space, pc);
    if (!layout) return SIZE_MAX;
    const size_t width = (size_t)space->binary[pc].instruction.no_ops + 1;
    if (width >= caller->end - pc || frame->return_pc != execution + pc + width)
        return SIZE_MAX;
    /* The CALL transition names an ordinary newly activated frame. Its
     * procedure operand must also resolve to that canonical bytecode entry. */
    for (size_t operand = 1; operand < width; ++operand) {
        if (layout->operands[operand - 1] != 'P') continue;
        const proc_runtime *resolved = execution[pc + operand].handler;
        if (resolved && recursive_same_procedure(resolved, frame->procedure)) return pc;
    }
    return SIZE_MAX;
}

static int recursive_cycle(const stack_frame *frame, const proc_runtime **procedures,
                           size_t *members, int *limited)
{
    const proc_runtime *root = frame->procedure;
    *members = 1;
    procedures[0] = root;
    size_t steps = 0;
    for (const stack_frame *parent = frame->parent; parent; parent = parent->parent) {
        if (++steps > RECURSIVE_STACK_LIMIT) {
            *limited = 1;
            break;
        }
        if (parent->is_interrupt || parent->invocation) break;
        const proc_runtime *procedure = parent->procedure;
        if (recursive_same_procedure(root, procedure)) return 1;
        if (*members > RECURSIVE_GROUP_LIMIT) continue;
        size_t i = 1;
        while (i < *members && !recursive_same_procedure(procedures[i], procedure)) ++i;
        if (i == *members) procedures[(*members)++] = procedure;
    }
    return 0;
}

static int install_recursive(rxvm_jit_sites *sites, site_record *root, int private_opcode)
{
    const rxvm_jit_recursive *group = root->site.region.recursive;
    bin_code *root_word = root->procedure->binarySpace->module->execution_image +
                          root->site.region.header_pc;
    if (!rxvm_jit_loop_install(sites, &root->site, root_word, private_opcode)) return 0;
    /* The decoder places the observed cycle before any admitted support procedures. */
    const size_t entry_members = sites->recursive_cycle_entries ? root->recursive_members : group->count;
    for (size_t procedure = 0; procedure < entry_members; ++procedure) {
        const rxvm_jit_recursive_procedure *member = &group->procedures[procedure];
        const rxvm_jit_general *general = &member->general;
        const proc_runtime *owner = member->frame.procedure;
        bin_code *execution = owner->binarySpace->module->execution_image;
        for (size_t node = 0; node < general->count; ++node) {
            const rxvm_jit_general_node *entry = &general->nodes[node];
            if (!entry->recursive_entry || (!procedure && node == group->root_node)) continue;
            if (execution[entry->pc].instruction.opcode == private_opcode) continue;
            site_record *installed = calloc(1, sizeof(*installed));
            if (!installed) return 1;
            installed->site = root->site;
            installed->site.recursive_procedure = procedure;
            installed->site.recursive_node = node;
            installed->site.region.header_pc = entry->pc;
            installed->site.region.general = general;
            installed->procedure = owner;
            installed->recursive_owner = root;
            if (!rxvm_jit_loop_install(sites, &installed->site, execution + entry->pc, private_opcode)) {
                free(installed);
                continue;
            }
            installed->next = root->recursive_entries;
            root->recursive_entries = installed;
            if (sites->profile_path) ++root->general_installations;
        }
    }
    return 1;
}

rxvm_jit_recursive_node_counts *rxvm_jit_recursive_return_edge(
        const rxvm_jit_site *child, const rxvm_jit_site *caller)
{
    const rxvm_jit_recursive *group = child->region.recursive;
    if (!caller || group != caller->region.recursive || !caller->recursive_node) return NULL;
    const rxvm_jit_recursive_procedure *member = &group->procedures[caller->recursive_procedure];
    const size_t call_index = caller->recursive_node - 1;
    const rxvm_jit_general_node *call = &member->general.nodes[call_index];
    if (!member->node_counts || call->op != RXVM_JIT_G_CALL ||
        call->recursive_callee != child->recursive_procedure ||
        call->edges[0].node != caller->recursive_node ||
        call->edges[0].pc != caller->region.header_pc)
        return NULL;
    return &member->node_counts[call_index];
}

rxvm_jit_recursive_probe *rxvm_jit_recursive_probes(rxvm_jit_sites *sites)
{
    rxvm_jit_recursive_comparison *comparison = sites->recursive_comparison;
    if (comparison) comparison->armed = recursive_comparison_now(comparison);
    return sites->recursive_candidates ? sites->recursive_probes : NULL;
}

uint32_t rxvm_jit_recursive_visit(rxvm_jit_sites *sites, const stack_frame *frame,
        const bin_code *source, int private_opcode, rxvm_jit_recursive_probe **armed_probes)
{
    if (frame->invocation || !frame->parent) return 0;
    const proc_runtime *procedure = frame->procedure;
    if (!recursive_scope_matches(sites, procedure)) return UINT32_MAX;
    recursive_candidate *candidate = recursive_candidate_for(sites, procedure);
    if (!candidate) return 63;
    if (candidate->done) return UINT32_MAX;
    /* Probe cold arrivals and cheaply resample frequent acyclic calls. Once
     * an actual recurrence is seen, count each subsequent verified reentry. */
    if (candidate->observed < 16) ++candidate->observed;
    const uint32_t skip = !candidate->record && !sites->recursive_procedure &&
                          candidate->observed == 16 ? 63 : 0;
    const proc_runtime *members[RECURSIVE_GROUP_LIMIT + 1];
    size_t count = 1;
    if (sites->recursive_direct_root) {
        members[0] = procedure;
    } else {
        int limited = 0;
        if (!recursive_cycle(frame, members, &count, &limited)) {
            if (limited && sites->profile_path && sites->recursive_stack_misses < UINT64_MAX)
                ++sites->recursive_stack_misses;
            return skip;
        }
    }
    const size_t call_pc = recursive_direct_call_pc(frame, source);
    if (call_pc == SIZE_MAX) return skip;
    const module *mod = procedure->binarySpace->module;
    site_record *record = candidate->record;
    if (!record) {
        module_sites *image = get_module_sites(sites, mod);
        if (!image) return skip;
        record = calloc(1, sizeof(*record));
        if (!record) return skip;
        record->site.region = (rxvm_jit_region){
            .kind = RXVM_JIT_GENERAL_LOOP, .header_pc = procedure->start, .latch_pc = SIZE_MAX,
            .exit_pc = procedure->end,
        };
        record->procedure = procedure;
        record->procedure_pc = procedure->start;
        record->procedure_end = procedure->end;
        record->blocked_target_pc = SIZE_MAX;
        record->general_budget_retry_pc = SIZE_MAX;
        if (sites->profile_path) record->procedure_name = copy_string(procedure->name);
        record->next = image->sites;
        image->sites = record;
        candidate->record = record;
    }
    ++record->recursive_reentries;
    record->recursive_members = count;
    record->recursive_call_module = frame->parent->procedure->binarySpace->module->module_number;
    record->recursive_call_pc = call_pc;
    if (record->recursive_reentries < sites->threshold) return 0;
    candidate->done = 1;
    rxvm_jit_recursive_comparison *comparison = sites->recursive_comparison;
    if (comparison) {
        comparison->decided = recursive_comparison_now(comparison);
        comparison->module = mod->module_number;
        comparison->procedure_pc = procedure->start;
        comparison->call_module = record->recursive_call_module;
        comparison->call_pc = call_pc;
        comparison->heat = record->recursive_reentries;
        comparison->members = count;
        /* Both inline and outlined CALL transitions read this same pointer. */
        *armed_probes = NULL;
    }
    if (count > RECURSIVE_GROUP_LIMIT) {
        record->refusal = "recursive-procedure-budget";
    } else if (sites->recursive_attempts >= RECURSIVE_COMPILE_ATTEMPTS) {
        record->refusal = "recursive-compilation-budget";
    } else {
        ++sites->recursive_attempts;
        const uint64_t start = sites->profile_path ? jit_profile_now_ns() : 0;
        const int compiled = compile_recursive(sites, mod, procedure, record, members, count);
        if (start) record->jit_compile_ns = elapsed_ns(start, jit_profile_now_ns());
        if (comparison) {
            comparison->compiled_at = recursive_comparison_now(comparison);
            comparison->compiled = compiled;
            if (compiled) comparison->bodies = record->site.region.recursive->count;
        }
        if (compiled && (!comparison || comparison->install)) {
            if (install_recursive(sites, record, private_opcode)) {
                if (sites->call_entries && record->site.program.stack_entry)
                    publish_call_entry(sites->call_entries, &record->site);
            } else {
                record->refusal = "recursive-entry-installation";
                rxvm_jit_dispose(&record->site.program);
            }
        }
    }
    if (comparison) {
        comparison->decision = record->refusal ? record->refusal : "compiled";
        comparison->patches = sites->patch_count;
        comparison->resumed = recursive_comparison_now(comparison);
    }
    return UINT32_MAX;
}
