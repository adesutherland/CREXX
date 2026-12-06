/* VM-RETAIN-01 same-input baseline/candidate performance driver.
 * Policy has no test override here: use ordinary profiling-off Release cores.
 * The RXAS image verifies the complete loop checksum inside one invocation.
 */
#include "rxvm.h"
#include "rxvmintp.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int positive_count(const char *text, uint64_t maximum, uint64_t *result) {
    char *end;
    unsigned long long number;
    errno = 0;
    if (!text[0] || text[0] == '-') return 0;
    number = strtoull(text, &end, 10);
    if (errno || *end || !number || number > maximum) return 0;
    *result = (uint64_t)number;
    return 1;
}

int main(int argc, char **argv) {
    rxvm_context *context;
    rxvm_runtime *runtime;
    rxvm_memory_context *memory;
    rxvm_memory_stats point;
    char procedure[64], count_text[32], bytes_text[32];
    char *arguments[2] = {count_text, bytes_text};
    uint64_t count, bytes = UINT64_C(268435456);
    int result, failed = 0;
    if (argc < 4 || argc > 5 ||
        (strcmp(argv[1], "scalar") && strcmp(argv[1], "hotlarge") &&
         strcmp(argv[1], "hotsmall")) ||
        !positive_count(argv[3], UINT64_C(1000000000), &count) ||
        (argc == 5 && !positive_count(argv[4], UINT64_C(1073741824), &bytes))) {
        fprintf(stderr, "usage: driver scalar|hotlarge|hotsmall fixture.rxbin iterations [scratch-bytes]\n");
        return 2;
    }
    snprintf(procedure, sizeof(procedure), "retainedbench.%s", argv[1]);
    snprintf(count_text, sizeof(count_text), "%" PRIu64, count);
    snprintf(bytes_text, sizeof(bytes_text), "%" PRIu64, bytes);
    runtime = rxvm_runtime_create();
    context = runtime ? rxvm_context_create_in_runtime(runtime) : NULL;
    if (!context) {
        if (runtime) (void)rxvm_runtime_destroy(runtime);
        return 1;
    }
    memory = rxvm_runtime_memory_context(runtime);
    if (!rxvm_load_file(context, argv[2]) || rxldmodp(context) < 0 ||
        rxvm_initialize(context) != 0) {
        fprintf(stderr, "FAIL: VM-RETAIN-01 benchmark preparation\n");
        rxvm_destroy(context);
        (void)rxvm_runtime_destroy(runtime);
        return 1;
    }
    result = rxvm_call(context, procedure, 2, arguments);
    rxvm_memory_get_stats(memory, &point);
    if (result != 37 || point.invalid_frees || point.wrong_owner_allocations ||
        point.wrong_owner_resizes || point.wrong_owner_frees || point.allocation_failures) {
        fprintf(stderr, "FAIL: VM-RETAIN-01 benchmark result=%d\n", result);
        failed = 1;
    }
    if (!failed) {
        printf("VM_REAPER_BENCH|mode=%s|iterations=%" PRIu64
               "|scratch_bytes=%" PRIu64 "|checksum=37|peak_capacity=%" PRIu64
               "|allocation_calls=%" PRIu64 "|free_calls=%" PRIu64 "|PASS\n",
               argv[1], count, bytes, point.peak_live_capacity_bytes,
               point.allocation_calls, point.free_calls);
#ifdef RXVM_REAPER_HIGH_BYTES
        /* Compile this optional tail only against its matching candidate core.
         * The frozen baseline driver has no dependency on new worker state. */
        printf("VM_REAPER_METRICS|collections=%" PRIu64 "|frames_evicted=%" PRIu64
               "|bytes_released=%" PRIu64 "|maximum_pass_ns=%" PRIu64
               "|native_skips=%" PRIu64 "|decimal_skips=%" PRIu64
               "|no_yield=%" PRIu64 "|polls=%" PRIu64
               "|timer_polls=%" PRIu64 "|pressure_checks=%" PRIu64 "\n",
               context->reaper.metrics.collections,
               context->reaper.metrics.frames_evicted,
               context->reaper.metrics.bytes_released,
               context->reaper.metrics.maximum_collection_time_ns,
               context->reaper.metrics.native_skips,
               context->reaper.metrics.decimal_context_skips,
               context->reaper.metrics.no_yield_collections,
               context->reaper.metrics.polls,
               context->reaper.metrics.timer_polls,
               context->reaper.metrics.pressure_checks);
#endif
    }
    rxvm_destroy(context);
    rxvm_memory_get_stats(memory, &point);
    if (point.live_allocations || point.live_capacity_bytes ||
        rxvm_runtime_worker_count(runtime)) {
        fprintf(stderr, "FAIL: VM-RETAIN-01 benchmark teardown ownership\n");
        failed = 1;
    }
    if (rxvm_runtime_destroy(runtime)) failed = 1;
    clear_rxvmplugin_factories();
    return failed;
}
