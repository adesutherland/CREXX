/* cREXX License (MIT).
 * One prepared-state control for the native persistent SSA kernel.
 *
 * This test includes the owning implementation, rather than copying its
 * resolver. Link with the ordinary rxaslib/rxbin/avl/platform libraries.
 * No native product API or serialized analysis format is introduced.
 *
 * The same five-state trace is authored in native-ssa-kernel.crexx:
 * ENTRY -> LOAD(r0=3) -> LINK(r1,r0) -> HEAD <- BACK <- HEAD.
 * HEAD has inputs LINK/BACK; BACK has input HEAD. Eight queries ask for
 * both storages and integer components, then repeat in the same order.
 * This is the unchanged-alias loop from test_storage_joins_and_loops.
 * The independent oracle is shared base r0, constant 3 and stable repeat IDs.
 * This single kernel control does not qualify the RXAS cleanup pipeline.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../../../../assembler/rxas_flow_ssa.c"

static double kernel_clock(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) exit(2);
    return (double)now.tv_sec + (double)now.tv_nsec / 1000000000.0;
}

static RxasFlowSsaAnalysis *kernel_import(
        const RxasFlowProcedure *owner, const Assembler_Token *constant,
        const FlowSsaState *states, const size_t *inputs) {
    RxasFlowSsaAnalysis *analysis;
    FlowStorageVersion storage;
    FlowBuildValueUpdate value;
    FlowBuildMapUpdate mapping;
    size_t index, offset;
    analysis = calloc(1, sizeof(*analysis));
    if (!analysis) return NULL;
    analysis->procedure = owner;
    analysis->metrics.epoch = 1;
    analysis->metrics.status = RXAS_FLOW_ANALYSIS_AVAILABLE;
    analysis->metrics.budget_limit = 1000000;
    analysis->block_count = 4;
    analysis->instruction_count = 2;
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
        if (flow_ssa_add_storage_version(analysis, storage) != index)
            goto failed;
    }
    memset(&value, 0, sizeof(value));
    value.target_register = 0;
    value.component = RXOP_COMPONENT_INTEGER;
    value.kind = RXAS_FLOW_VALUE_CONSTANT;
    value.presence = RXAS_FLOW_COMPONENT_PRESENT;
    value.source_register = RXAS_FLOW_ID_NONE;
    value.constant_token = constant;
    if (!flow_ssa_append_value_updates(analysis, &value, 1, 0, 0, &offset) ||
            offset != 0)
        goto failed;
    memset(&mapping, 0, sizeof(mapping));
    mapping.destination = 1;
    mapping.kind = FLOW_MAP_COPY_REGISTER;
    mapping.source_register = 0;
    if (!flow_ssa_append_map_updates(analysis, &mapping, 1, 1, &offset) ||
            offset != 0)
        goto failed;
    if (!flow_ssa_grow(analysis, (void **)&analysis->state_inputs,
            &analysis->state_input_capacity, 0,
            sizeof(*analysis->state_inputs), 3))
        goto failed;
    for (index = 0; index < 3; index++)
        analysis->state_inputs[index] = inputs[index];
    analysis->state_input_count = 3;
    for (index = 0; index < 5; index++)
        if (flow_ssa_add_state(analysis, states[index]) != index)
            goto failed;
    /* The matched control requests mapping/component caches only. The
     * unrelated native attribute-path table is omitted in both controls. */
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

static size_t kernel_storage(RxasFlowSsaAnalysis *analysis, size_t location) {
    if (!flow_ssa_valid(analysis, 1)) return 0;
    return flow_ssa_resolve_storage(analysis, 3, location);
}

static size_t kernel_component(RxasFlowSsaAnalysis *analysis, size_t storage) {
    if (!flow_ssa_valid(analysis, 1)) return RXAS_FLOW_ID_NONE;
    return flow_ssa_resolve_value(analysis, 3, storage, RXOP_COMPONENT_INTEGER);
}

int main(void) {
    RxasFlowProcedure owner;
    RxasFlowInstruction origins[2];
    Assembler_Token constant;
    FlowSsaState states[5];
    const size_t inputs[3] = {2, 4, 3};
    RxasFlowSsaAnalysis *analysis;
    size_t first_storage[2], first_value[2], repeated_storage[2], repeated_value[2];
    size_t storages, values, storage_cache, value_cache, index;
    double started, prepared, first_started, first_finished, repeat_started, finished;
    double first_elapsed, repeat_elapsed, query_elapsed, total_elapsed;
    int failures = 0;
    memset(&owner, 0, sizeof(owner));
    memset(origins, 0, sizeof(origins));
    memset(&constant, 0, sizeof(constant));
    memset(states, 0, sizeof(states));
    owner.epoch = 1;
    owner.metrics.blocks = 4;
    owner.metrics.instructions = 2;
    owner.instructions = origins;
    origins[0].block_id = 1;
    origins[1].block_id = 1;
    constant.token_type = INT;
    constant.token_value.integer = 3;
    for (index = 0; index < 5; index++) {
        states[index].parent = RXAS_FLOW_ID_NONE;
        states[index].instruction_id = RXAS_FLOW_ID_NONE;
    }
    states[0].kind = FLOW_SSA_STATE_ENTRY;
    states[0].block_id = 1;
    states[1].kind = FLOW_SSA_STATE_TRANSFER;
    states[1].parent = 0;
    states[1].block_id = 1;
    states[1].instruction_id = 0;
    states[1].value_count = 1;
    states[2].kind = FLOW_SSA_STATE_TRANSFER;
    states[2].parent = 1;
    states[2].block_id = 1;
    states[2].instruction_id = 1;
    states[2].map_count = 1;
    states[3].kind = FLOW_SSA_STATE_JOIN;
    states[3].block_id = 2;
    states[3].input_count = 2;
    states[4].kind = FLOW_SSA_STATE_JOIN;
    states[4].block_id = 3;
    states[4].input_offset = 2;
    states[4].input_count = 1;

    /* Frozen carrier metadata above is outside both kernel clocks. Arena,
     * delta import and cache allocation belong to preparation, not free setup. */
    started = kernel_clock();
    analysis = kernel_import(&owner, &constant, states, inputs);
    prepared = kernel_clock();
    if (!analysis) {
        fprintf(stderr, "SSA_KERNEL|engine=C|status=import-failed\n");
        return 1;
    }
    first_started = kernel_clock();
    first_storage[0] = kernel_storage(analysis, 0);
    first_storage[1] = kernel_storage(analysis, 1);
    first_value[0] = kernel_component(analysis, first_storage[0]);
    first_value[1] = kernel_component(analysis, first_storage[1]);
    first_finished = kernel_clock();
    storages = analysis->storage_version_count;
    values = analysis->value_version_count;
    storage_cache = analysis->storage_cache_count;
    value_cache = analysis->value_cache_count;
    repeat_started = kernel_clock();
    repeated_storage[0] = kernel_storage(analysis, 0);
    repeated_storage[1] = kernel_storage(analysis, 1);
    repeated_value[0] = kernel_component(analysis, repeated_storage[0]);
    repeated_value[1] = kernel_component(analysis, repeated_storage[1]);
    finished = kernel_clock();
    first_elapsed = first_finished - first_started;
    repeat_elapsed = finished - repeat_started;
    query_elapsed = first_elapsed + repeat_elapsed;
    total_elapsed = prepared - started + query_elapsed;
    flow_ssa_set_retained_bytes(analysis);

    if (first_storage[0] != 1 || first_storage[1] != first_storage[0] ||
            first_value[0] == RXAS_FLOW_ID_NONE ||
            first_value[1] != first_value[0]) failures++;
    if (first_value[0] >= analysis->value_version_count) failures++;
    else if (analysis->value_versions[first_value[0]].kind !=
                    RXAS_FLOW_VALUE_CONSTANT ||
            analysis->value_versions[first_value[0]].constant_token != &constant)
        failures++;
    for (index = 0; index < 2; index++)
        if (first_storage[index] != repeated_storage[index] ||
                first_value[index] != repeated_value[index]) failures++;
    if (storages != analysis->storage_version_count ||
            values != analysis->value_version_count ||
            storage_cache != analysis->storage_cache_count ||
            value_cache != analysis->value_cache_count) failures++;
    if (analysis->state_count != 5 ||
            analysis->storage_bucket_count + analysis->value_bucket_count != 2048 ||
            analysis->metrics.status != RXAS_FLOW_ANALYSIS_AVAILABLE ||
            analysis->metrics.retained_bytes > 67108864) failures++;
    printf("SSA_KERNEL|engine=C|status=%s|states=%llu|locations=2|map.updates=1"
           "|value.updates=1|queries=8|storages=%llu|values=%llu"
           "|storage.cache=%llu|value.cache=%llu|storage.phis=%llu|value.phis=%llu"
           "|cache.buckets=%llu|work.native=%llu|bytes.native.capacity=%llu"
           "|prepare.elapsed=%.9f|query.first.elapsed=%.9f|query.repeat.elapsed=%.9f"
           "|query.elapsed=%.9f|total.elapsed=%.9f"
           "|shared.base=%d|constant=3|failures=%d\n",
           failures ? "failed" : "ok",
           (unsigned long long)analysis->state_count,
           (unsigned long long)analysis->storage_version_count,
           (unsigned long long)analysis->value_version_count,
           (unsigned long long)analysis->storage_cache_count,
           (unsigned long long)analysis->value_cache_count,
           (unsigned long long)analysis->metrics.storage_phis,
           (unsigned long long)analysis->metrics.value_phis,
           (unsigned long long)(analysis->storage_bucket_count + analysis->value_bucket_count),
           (unsigned long long)analysis->metrics.work,
           (unsigned long long)analysis->metrics.retained_bytes,
           prepared - started, first_elapsed, repeat_elapsed, query_elapsed, total_elapsed,
           first_storage[0] == first_storage[1], failures);
    flow_ssa_free(analysis);
    return failures ? 1 : 0;
}
