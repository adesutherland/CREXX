/* cREXX License (MIT). RPERF-STEP01 prepared persistent-SSA control.
 * Include the owning solver, never a second solver. See ../common/ssa-contract.md
 * for the independent graph/count oracle and the deliberately different
 * native recursion / Level L continuation and untouched-location paths.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../../../../../assembler/rxas_flow_ssa.c"

typedef struct KernelCounts {
    size_t storage_requests, value_requests, storage_finds, value_finds;
    size_t storage_misses, value_misses;
} KernelCounts;
static KernelCounts counts;
static int counting;

#ifdef SSA_KERNEL_COUNTS
/* This separate observation build must never supply elapsed-time ratios.
 * Cache-find calls include native post-recursion row reacquisition; requests
 * count resolver entries, matching the L request counter's logical frontier.
 * The admitted inputs never resolve an invalid state or unmapped storage, so
 * cache-add entries are misses and requests-minus-misses are cache hits. */
void __cyg_profile_func_enter(void *, void *) __attribute__((no_instrument_function));
void __cyg_profile_func_exit(void *, void *) __attribute__((no_instrument_function));
void __cyg_profile_func_enter(void *fn, void *caller) {
    (void)caller;
    if (!counting) return;
    if (fn == (void *)flow_ssa_resolve_storage) counts.storage_requests++;
    else if (fn == (void *)flow_ssa_resolve_value) counts.value_requests++;
    else if (fn == (void *)flow_ssa_storage_cache_find) counts.storage_finds++;
    else if (fn == (void *)flow_ssa_value_cache_find) counts.value_finds++;
    else if (fn == (void *)flow_ssa_storage_cache_add) counts.storage_misses++;
    else if (fn == (void *)flow_ssa_value_cache_add) counts.value_misses++;
}
void __cyg_profile_func_exit(void *fn, void *caller) { (void)fn; (void)caller; }
#endif

static double kernel_clock(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) exit(2);
    return (double)now.tv_sec + (double)now.tv_nsec / 1000000000.0;
}

static RxasFlowSsaAnalysis *kernel_import(
        const RxasFlowProcedure *owner, const Assembler_Token *constant,
        const FlowSsaState *states, size_t state_count,
        const size_t *inputs, size_t input_count, size_t size, int matched) {
    RxasFlowSsaAnalysis *analysis = calloc(1, sizeof(*analysis));
    FlowStorageVersion storage;
    FlowBuildValueUpdate value;
    FlowBuildMapUpdate mapping;
    size_t index, offset;
    if (!analysis) return NULL;
    analysis->procedure = owner;
    analysis->metrics.epoch = 1;
    analysis->metrics.status = RXAS_FLOW_ANALYSIS_AVAILABLE;
    analysis->metrics.budget_limit = 1000000;
    analysis->block_count = owner->metrics.blocks;
    analysis->instruction_count = size + 1;
    if (!flow_ssa_grow(analysis, (void **)&analysis->registers,
            &analysis->register_capacity, 0, sizeof(*analysis->registers), 2))
        goto failed;
    analysis->register_count = 2;
    analysis->metrics.registers = 2;
    for (index = 0; index < 2; index++) {
        analysis->registers[index].register_class = RXAS_FLOW_REGISTER_LOCAL;
        analysis->registers[index].number = index;
        memset(&storage, 0, sizeof(storage));
        storage.kind = RXAS_FLOW_STORAGE_BASE;
        storage.replacement = RXAS_FLOW_ID_NONE;
        storage.register_id = index;
        storage.defining_instruction = RXAS_FLOW_ID_NONE;
        storage.defining_block = RXAS_FLOW_ID_NONE;
        storage.join_state = RXAS_FLOW_ID_NONE;
        if (flow_ssa_add_storage_version(analysis, storage) != index) goto failed;
    }
    memset(&value, 0, sizeof(value));
    value.target_register = 0;
    value.component = RXOP_COMPONENT_INTEGER;
    value.kind = RXAS_FLOW_VALUE_CONSTANT;
    value.presence = RXAS_FLOW_COMPONENT_PRESENT;
    value.source_register = RXAS_FLOW_ID_NONE;
    value.constant_token = constant;
    if (!flow_ssa_append_value_updates(analysis, &value, 1, 0, 0, &offset) ||
            offset != 0) goto failed;
    memset(&mapping, 0, sizeof(mapping));
    if (matched) {
        mapping.destination = 0;
        mapping.kind = FLOW_MAP_COPY_REGISTER;
        mapping.source_register = 0;
        if (!flow_ssa_append_map_updates(analysis, &mapping, 1, 0, &offset) || offset != 0) goto failed;
    }
    mapping.destination = 1;
    mapping.kind = FLOW_MAP_COPY_REGISTER;
    mapping.source_register = 0;
    for (index = 0; index < size; index++)
        if (!flow_ssa_append_map_updates(analysis, &mapping, 1, index + 1,
                &offset) || offset != index + (size_t)matched) goto failed;
    if (input_count) {
        if (!flow_ssa_grow(analysis, (void **)&analysis->state_inputs,
                &analysis->state_input_capacity, 0,
                sizeof(*analysis->state_inputs), input_count)) goto failed;
        for (index = 0; index < input_count; index++)
            analysis->state_inputs[index] = inputs[index];
        analysis->state_input_count = input_count;
    }
    for (index = 0; index < state_count; index++)
        if (flow_ssa_add_state(analysis, states[index]) != index) goto failed;
    /* Neither arm needs the unrelated native attribute-path table. */
    analysis->storage_bucket_count = 1024;
    analysis->value_bucket_count = 1024;
    analysis->storage_buckets = flow_ssa_calloc(analysis, 1024, sizeof(size_t));
    analysis->value_buckets = flow_ssa_calloc(analysis, 1024, sizeof(size_t));
    if (!analysis->storage_buckets || !analysis->value_buckets) goto failed;
    return analysis;
failed:
    flow_ssa_free(analysis);
    return NULL;
}

static void kernel_query(RxasFlowSsaAnalysis *analysis, size_t point,
        size_t storage[2], size_t value[2]) {
    /* Native epoch precheck per query. L also validates after publication and
     * checks its index/schema/revision/function/ranges; this cost differs. */
    storage[0] = flow_ssa_valid(analysis, 1) ? flow_ssa_resolve_storage(analysis, point, 0) : 0;
    storage[1] = flow_ssa_valid(analysis, 1) ? flow_ssa_resolve_storage(analysis, point, 1) : 0;
    value[0] = flow_ssa_valid(analysis, 1) ? flow_ssa_resolve_value(analysis, point, storage[0], RXOP_COMPONENT_INTEGER) : RXAS_FLOW_ID_NONE;
    value[1] = flow_ssa_valid(analysis, 1) ? flow_ssa_resolve_value(analysis, point, storage[1], RXOP_COMPONENT_INTEGER) : RXAS_FLOW_ID_NONE;
}

static size_t positive(const char *text) {
    char *end;
    unsigned long value;
    errno = 0;
    value = strtoul(text, &end, 10);
    if (!*text || *end || errno || *text == '-' || !value || value > 1000000) return 0;
    return (size_t)value;
}

int main(int argc, char **argv) {
    const char *shape = argc > 1 ? argv[1] : "baseline5-state";
    size_t size = argc > 2 ? positive(argv[2]) : 1;
    size_t batches = argc > 3 ? positive(argv[3]) : 1;
    size_t repeats = argc > 4 ? positive(argv[4]) : 1;
    int matched = !strcmp(shape, "matched-chain");
    int loop = !strcmp(shape, "baseline5-state") || !strcmp(shape, "join-backedge");
    size_t state_count, input_count, point, index, batch, repeat;
    size_t first_storage[2], first_value[2], storage[2], value[2];
    size_t storages = 0, values = 0, storage_cache = 0, value_cache = 0;
    size_t work = 0, bytes = 0;
    unsigned long long digest = 0;
    int failures = 0;
    RxasFlowProcedure owner;
    RxasFlowInstruction *origins;
    Assembler_Token constant;
    FlowSsaState *states;
    size_t *inputs;
    KernelCounts first_counts = {0}, repeat_counts = {0};
    double started, carrier_elapsed, lifetime_started, elapsed;
    double prepare_elapsed = 0, first_elapsed = 0, repeat_elapsed = 0, cleanup_elapsed = 0;
    double before, after;
    if (argc > 5 || !size || size > 64 || !batches || !repeats ||
            (strcmp(shape, "baseline5-state") && strcmp(shape, "transfer-chain") && strcmp(shape, "join-backedge") && !matched) ||
            (!strcmp(shape, "baseline5-state") && size != 1)) {
        fprintf(stderr, "usage: ssa-kernel [baseline5-state|transfer-chain|join-backedge|matched-chain [SIZE(1..64) [BATCHES [REPEATS]]]]\n");
        return 2;
    }
    started = kernel_clock();
    state_count = loop ? 2 * size + 3 : size + 2;
    input_count = loop ? size + 2 : 0;
    point = loop ? size + 2 : size + 1;
    origins = calloc(size + 1, sizeof(*origins));
    states = calloc(state_count, sizeof(*states));
    inputs = calloc(input_count ? input_count : 1, sizeof(*inputs));
    if (!origins || !states || !inputs) {
        free(inputs); free(states); free(origins);
        return 2;
    }
    memset(&owner, 0, sizeof(owner));
    memset(&constant, 0, sizeof(constant));
    owner.epoch = 1;
    owner.metrics.blocks = loop ? size + 3 : 1;
    owner.metrics.instructions = size + 1;
    owner.instructions = origins;
    constant.token_type = INT;
    constant.token_value.integer = 3;
    for (index = 0; index < state_count; index++) {
        states[index].parent = RXAS_FLOW_ID_NONE;
        states[index].instruction_id = RXAS_FLOW_ID_NONE;
        states[index].block_id = 1;
    }
    states[0].kind = FLOW_SSA_STATE_ENTRY;
    states[1].kind = FLOW_SSA_STATE_TRANSFER;
    states[1].parent = 0;
    states[1].instruction_id = 0;
    states[1].value_count = 1;
    states[1].map_count = (size_t)matched;
    for (index = 0; index < size; index++) {
        origins[index + 1].block_id = 1;
        states[index + 2].kind = FLOW_SSA_STATE_TRANSFER;
        states[index + 2].parent = index + 1;
        states[index + 2].instruction_id = index + 1;
        states[index + 2].map_offset = index + (size_t)matched;
        states[index + 2].map_count = 1;
    }
    origins[0].block_id = 1;
    if (loop) {
        states[point].kind = FLOW_SSA_STATE_JOIN;
        states[point].block_id = 2;
        states[point].input_count = 2;
        inputs[0] = size + 1;
        inputs[1] = point + size;
        for (index = 0; index < size; index++) {
            states[point + index + 1].kind = FLOW_SSA_STATE_JOIN;
            states[point + index + 1].block_id = index + 3;
            states[point + index + 1].input_offset = index + 2;
            states[point + index + 1].input_count = 1;
            inputs[index + 2] = point + index;
        }
    }
    carrier_elapsed = kernel_clock() - started;
    lifetime_started = kernel_clock();
    for (batch = 0; batch < batches; batch++) {
        RxasFlowSsaAnalysis *analysis;
        before = kernel_clock();
        analysis = kernel_import(&owner, &constant, states, state_count, inputs, input_count, size, matched);
        after = kernel_clock(); prepare_elapsed += after - before;
        if (!analysis) {
            fprintf(stderr, "SSA_KERNEL|engine=C|status=import-failed\n");
            free(inputs); free(states); free(origins);
            return 1;
        }
        memset(&counts, 0, sizeof(counts)); counting = 1;
        before = kernel_clock();
        kernel_query(analysis, point, first_storage, first_value);
        digest += (first_storage[0] == 1) + (first_storage[1] == 1) + (first_value[0] == 0) + (first_value[1] == 0);
        after = kernel_clock(); counting = 0; first_elapsed += after - before;
        first_counts = counts;
        storages = analysis->storage_version_count; values = analysis->value_version_count;
        storage_cache = analysis->storage_cache_count; value_cache = analysis->value_cache_count;
        memset(&counts, 0, sizeof(counts)); counting = 1;
        before = kernel_clock();
        for (repeat = 0; repeat < repeats; repeat++) {
            kernel_query(analysis, point, storage, value);
            digest += (storage[0] == first_storage[0]) + (storage[1] == first_storage[1]) +
                      (value[0] == first_value[0]) + (value[1] == first_value[1]);
        }
        after = kernel_clock(); counting = 0; repeat_elapsed += after - before;
        repeat_counts = counts;
        flow_ssa_set_retained_bytes(analysis);
        work = analysis->metrics.work; bytes = analysis->metrics.retained_bytes;
        if (first_storage[0] != 1 || first_storage[1] != 1 || first_value[0] != 0 || first_value[1] != 0 ||
                analysis->value_versions[0].kind != RXAS_FLOW_VALUE_CONSTANT ||
                analysis->value_versions[0].constant_token != &constant) failures++;
        if (storages != analysis->storage_version_count || values != analysis->value_version_count ||
                storage_cache != analysis->storage_cache_count || value_cache != analysis->value_cache_count) failures++;
        if (analysis->state_count != state_count || storages != (loop ? 4 : 2) ||
                values != (loop ? size + 2 : 1) || storage_cache != (loop ? 3 * size + 5 : size + 3) ||
                value_cache != (loop ? 2 * size + 2 : size + 1) ||
                analysis->metrics.storage_phis != (loop ? 2 : 0) || analysis->metrics.value_phis != (loop ? size + 1 : 0) ||
                analysis->storage_bucket_count + analysis->value_bucket_count != 2048 ||
                analysis->metrics.status != RXAS_FLOW_ANALYSIS_AVAILABLE || bytes > 67108864) failures++;
#ifdef SSA_KERNEL_COUNTS
        if (first_counts.storage_misses != storage_cache || first_counts.value_misses != value_cache ||
                first_counts.storage_requests != (loop ? 3 * size + 13 : size + 5) ||
                first_counts.value_requests != (loop ? 2 * size + 4 : size + 2) ||
                repeat_counts.storage_misses || repeat_counts.value_misses ||
                repeat_counts.storage_requests != 2 * repeats || repeat_counts.value_requests != 2 * repeats) failures++;
#endif
        before = kernel_clock(); flow_ssa_free(analysis); after = kernel_clock();
        cleanup_elapsed += after - before;
    }
    elapsed = kernel_clock() - lifetime_started;
    if (digest != 4ULL * batches * (repeats + 1)) failures++;
    printf("SSA_KERNEL|engine=C|status=%s|shape=%s|size=%zu|batches=%zu|repeats=%zu"
           "|states=%zu|locations=2|map.updates=%zu|value.updates=1|queries=%zu"
           "|storages=%zu|values=%zu|storage.cache=%zu|value.cache=%zu|storage.phis=%zu|value.phis=%zu"
           "|cache.buckets=2048|shared.base=1|constant=3|repeat.growth=0|digest=%llu"
           "|work.native=%zu|bytes.native.capacity=%zu|counts.available=%d"
           "|storage.requests.first=%zu|value.requests.first=%zu|storage.cache.misses.first=%zu|value.cache.misses.first=%zu"
           "|storage.cache.hits.first=%zu|value.cache.hits.first=%zu|storage.find.calls.first=%zu|value.find.calls.first=%zu"
           "|storage.requests.repeat=%zu|value.requests.repeat=%zu|storage.cache.misses.repeat=%zu|value.cache.misses.repeat=%zu"
           "|storage.cache.hits.repeat=%zu|value.cache.hits.repeat=%zu|storage.find.calls.repeat=%zu|value.find.calls.repeat=%zu"
           "|carrier.elapsed=%.9f|prepare.elapsed=%.9f|query.first.elapsed=%.9f|query.repeat.elapsed=%.9f"
           "|cleanup.elapsed=%.9f|owner.total.elapsed=%.9f|query.first.resolved=%d|query.repeat.resolved=%d|failures=%d\n",
           failures ? "failed" : "ok", shape, size, batches, repeats, state_count, size + (size_t)matched, 4 * batches * (repeats + 1),
           storages, values, storage_cache, value_cache, (size_t)(loop ? 2 : 0), loop ? size + 1 : 0, digest, work, bytes,
#ifdef SSA_KERNEL_COUNTS
           1,
#else
           0,
#endif
           first_counts.storage_requests, first_counts.value_requests, first_counts.storage_misses, first_counts.value_misses,
           first_counts.storage_requests - first_counts.storage_misses, first_counts.value_requests - first_counts.value_misses,
           first_counts.storage_finds, first_counts.value_finds,
           repeat_counts.storage_requests, repeat_counts.value_requests, repeat_counts.storage_misses, repeat_counts.value_misses,
           repeat_counts.storage_requests - repeat_counts.storage_misses, repeat_counts.value_requests - repeat_counts.value_misses,
           repeat_counts.storage_finds, repeat_counts.value_finds,
           carrier_elapsed, prepare_elapsed, first_elapsed, repeat_elapsed, cleanup_elapsed, elapsed,
           first_elapsed >= 0.0001, repeat_elapsed >= 0.0001, failures);
    free(inputs); free(states); free(origins);
    return failures ? 1 : 0;
}
