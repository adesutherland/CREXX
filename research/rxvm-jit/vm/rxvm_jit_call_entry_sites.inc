/* The compiled program and incoming cache have one execution-image owner. */
enum { CALL_ENTRY_REPORT_SLOTS = 256 };

typedef struct {
    size_t caller_module, caller_pc, call_pc, target_module, target_pc, root_module, root_pc;
    unsigned opcode;
    const char *membership;
    uint64_t outcomes[RXVM_JIT_CALL_ENTRY_OUTCOMES], materialized;
} call_entry_row;

struct rxvm_jit_call_entry_report {
    const char *path;
    size_t count;
    uint64_t omitted;
    call_entry_row totals, rows[CALL_ENTRY_REPORT_SLOTS];
};

static rxvm_jit_call_entry_cache *create_call_entries(void) {
    rxvm_jit_call_entry_cache *cache = calloc(1, sizeof(*cache));
    if (!cache) return NULL;
    const char *site = getenv("CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY_SITE");
    if (site && *site) {
        char *end;
        errno = 0;
        uintmax_t caller_module = strtoumax(site, &end, 10);
        if (errno || end == site || *end != ':' || caller_module > SIZE_MAX) {
            free(cache);
            return NULL;
        }
        site = end + 1;
        uintmax_t call_pc = strtoumax(site, &end, 10);
        if (errno || end == site || *end || call_pc > SIZE_MAX) {
            free(cache);
            return NULL;
        }
        cache->filter_site = 1;
        cache->caller_module = (size_t)caller_module;
        cache->call_pc = (size_t)call_pc;
    }
    const char *probe = getenv("CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY_PROBE");
    cache->probe_only = probe && strcmp(probe, "1") == 0;
    const char *path = getenv("CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY_REPORT");
    if (path && *path) {
        cache->report = calloc(1, sizeof(*cache->report));
        if (cache->report) cache->report->path = path;
    }
    return cache;
}

rxvm_jit_call_entry_cache *rxvm_jit_call_entries(rxvm_jit_sites *sites) {
    return sites->call_entries;
}

static void publish_call_entry(rxvm_jit_call_entry_cache *cache, const rxvm_jit_site *site) {
    const rxvm_jit_recursive *group = site->region.recursive;
    const proc_runtime *procedure = group->procedures[site->program.stack_procedure].frame.procedure;
    rxvm_jit_call_entry *entry = (rxvm_jit_call_entry *)rxvm_jit_call_entry_slot(cache, procedure);
    if (entry && !entry->procedure) {
        *entry = (rxvm_jit_call_entry){.procedure = procedure, .site = site};
        ++cache->published;
    }
}

void rxvm_jit_call_entry_record(rxvm_jit_call_entry_cache *cache, const rxvm_jit_site *site,
        const proc_runtime *caller, size_t pc, unsigned opcode,
        rxvm_jit_call_entry_outcome outcome, unsigned materialized) {
    struct rxvm_jit_call_entry_report *report = cache->report;
    ++report->totals.outcomes[outcome];
    report->totals.materialized += materialized;
    const rxvm_jit_recursive *group = site->region.recursive;
    const proc_runtime *target = group->procedures[site->program.stack_procedure].frame.procedure;
    const proc_runtime *root = group->procedures[0].frame.procedure;
    const size_t caller_module = caller->binarySpace->module->module_number;
    const size_t target_module = target->binarySpace->module->module_number;
    call_entry_row *row = NULL;
    for (size_t i = 0; i < report->count; ++i) {
        call_entry_row *found = &report->rows[i];
        if (found->caller_module == caller_module && found->call_pc == pc &&
            found->target_module == target_module && found->target_pc == target->start) {
            row = found;
            break;
        }
    }
    if (!row) {
        if (report->count == CALL_ENTRY_REPORT_SLOTS) {
            ++report->omitted;
            return;
        }
        row = &report->rows[report->count++];
        *row = (call_entry_row){
            .caller_module = caller_module, .caller_pc = caller->start, .call_pc = pc,
            .target_module = target_module, .target_pc = target->start,
            .root_module = root->binarySpace->module->module_number, .root_pc = root->start,
            .opcode = opcode, .membership = "outside"
        };
        for (size_t i = 0; i < group->count; ++i) {
            if (group->procedures[i].frame.procedure == caller) {
                row->membership = i < group->cycle_count ? "cycle" : "support";
                break;
            }
        }
    }
    ++row->outcomes[outcome];
    row->materialized += materialized;
}

static void write_call_entry_counts(FILE *out, const call_entry_row *row) {
    for (size_t i = 0; i < RXVM_JIT_CALL_ENTRY_OUTCOMES; ++i)
        fprintf(out, ",%" PRIu64, row->outcomes[i]);
    fprintf(out, ",%" PRIu64, row->materialized);
}

static void destroy_call_entries(rxvm_jit_call_entry_cache *cache) {
    if (!cache) return;
    struct rxvm_jit_call_entry_report *report = cache->report;
    if (report) {
        FILE *out = fopen(report->path, "w");
        if (out) {
            fputs("row,caller_module,caller_pc,call_pc,opcode,target_module,target_pc,"
                  "root_module,root_pc,membership,unsupported,arguments,state,spare,probe,"
                  "returned,guard,interrupt,invalid,frames_materialized,published,omitted\n",
                  out);
            fputs("total,,,,,,,,,", out);
            write_call_entry_counts(out, &report->totals);
            fprintf(out, ",%zu,%" PRIu64 "\n", cache->published, report->omitted);
            for (size_t i = 0; i < report->count; ++i) {
                const call_entry_row *row = &report->rows[i];
                fprintf(out, "site,%zu,%zu,%zu,%u,%zu,%zu,%zu,%zu,%s", row->caller_module,
                        row->caller_pc, row->call_pc, row->opcode, row->target_module,
                        row->target_pc, row->root_module, row->root_pc, row->membership);
                write_call_entry_counts(out, row);
                fputs(",,\n", out);
            }
            (void)fclose(out);
        }
        free(report);
    }
    free(cache);
}
