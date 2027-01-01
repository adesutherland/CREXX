/*
 * PERF3-13 E5 persistent fixed-affinity worker proof.
 *
 * The private executor moves copied logical inputs and integer completions;
 * it never shares RXVM values, frames or mutable module state between workers.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif

void rxvm_signal_thread_doorbell_e5_statistics(
        unsigned long *callback_count,
        unsigned long *maximum_depth);
void e5_native_return_reset(void);
int e5_native_return_entered(void);
void e5_native_return_release(void);

#include "rxvm.h"
#include "rxvmexecutor.h"
#include "rxvmintp.h"
#include "rxvmworker.h"

static int failures;

#define CHECK(condition, message)                                             \
    do {                                                                      \
        if (!(condition)) {                                                   \
            fprintf(stderr, "FAIL: %s\n", (message));                       \
            failures++;                                                       \
        }                                                                     \
    } while (0)

static rxvm_executor_request *submit_one(
        rxvm_executor *executor,
        size_t affinity,
        const char *procedure,
        const char *argument) {
    const char *arguments[1];
    rxvm_executor_request *request = 0;
    rxvm_executor_result result;

    arguments[0] = argument;
    result = rxvm_executor_submit(executor, affinity, procedure, 1,
                                  arguments, &request);
    if (result != RXVM_EXECUTOR_OK) {
        fprintf(stderr, "FAIL: submit %s to worker %zu: %s\n", procedure,
                affinity, rxvm_executor_result_name(result));
        failures++;
        return 0;
    }
    CHECK(request != 0, "accepted submission returns a request handle");
    CHECK(rxvm_executor_request_affinity(request) == affinity,
          "request retains its fixed worker affinity");
    return request;
}

static rxvm_executor_request *submit_zero(
        rxvm_executor *executor,
        size_t affinity,
        const char *procedure) {
    rxvm_executor_request *request = 0;
    rxvm_executor_result result;

    result = rxvm_executor_submit(executor, affinity, procedure, 0, 0,
                                  &request);
    if (result != RXVM_EXECUTOR_OK) {
        fprintf(stderr, "FAIL: submit %s to worker %zu: %s\n", procedure,
                affinity, rxvm_executor_result_name(result));
        failures++;
        return 0;
    }
    CHECK(request != 0, "accepted zero-argument submission returns a handle");
    CHECK(rxvm_executor_request_affinity(request) == affinity,
          "zero-argument request retains fixed worker affinity");
    return request;
}

static int wait_completed(rxvm_executor_request *request,
                          int expected,
                          const char *description) {
    rxvm_executor_request_state state;
    int result = 0;

    if (!request) return 0;
    state = rxvm_executor_request_wait(request, &result);
    if (state != RXVM_EXECUTOR_REQUEST_COMPLETED || result != expected) {
        fprintf(stderr,
                "FAIL: %s: state=%s result=%d expected=%d\n",
                description, rxvm_executor_request_state_name(state), result,
                expected);
        failures++;
        return 0;
    }
    return 1;
}

static void destroy_terminal(rxvm_executor_request **request) {
    if (!request || !*request) return;
    CHECK(rxvm_executor_request_destroy(*request) == RXVM_EXECUTOR_OK,
          "destroy a terminal request handle");
    *request = 0;
}

static int seal_task_binding(const char *rxbin,
                             const char *symbol,
                             unsigned char binding[RX_GRAPH_TASK_BINDING_SIZE]) {
    rxvm_context *context = rxvm_create();
    size_t index;
    int sealed = 0;

    if (!context) return 0;
    if (!rxvm_load_file(context, (char *)rxbin) || rxldmodp(context) < 0 ||
        rxvm_link(context) != 0) {
        rxvm_destroy(context);
        return 0;
    }
    for (index = 0u; index < context->num_modules; index++) {
        module *loaded = context->modules[index];
        const RxGraph *graph = loaded && loaded->file
                ? loaded->file->semantic_graph : 0;
        if (graph && rx_graph_task_binding(graph, symbol, 1u, binding)) {
            sealed = 1;
            break;
        }
    }
    rxvm_destroy(context);
    return sealed;
}

/* Five sealed symbols, each with an inferred and an explicit result, give
 * ten different keys to an eight-slot cache. Revisit every key after
 * replacement and check observable state on the same worker. */
static void check_task_plan_replacement(rxvm_executor *executor, const char *rxbin) {
    static const char *symbols[] = {
        "e5worker.add", "e5worker.get", "e5worker.identity",
        "e5worker.spin", "e5worker.churn"
    };
    unsigned char bindings[5][RX_GRAPH_TASK_BINDING_SIZE];
    rxvm_executor_register_image argument = {0};
    size_t index, warm_entries = 0u;
    int round, state = 100;

    for (index = 0u; index < 5u; ++index) {
        CHECK(seal_task_binding(rxbin, symbols[index], bindings[index]),
              "seal task for cache replacement");
    }
    if (failures) return;
    argument.type = RXVM_EXECUTOR_REGISTER_STRING;
    for (round = 0; round < 64 && !failures; ++round) {
        rxvm_executor_register_type type = (round % 2)
                ? RXVM_EXECUTOR_REGISTER_INTEGER : RXVM_EXECUTOR_REGISTER_NONE;
        for (index = 0u; index < 5u && !failures; ++index) {
            rxvm_executor_request *request = 0;
            rxvm_executor_completion completion;
            rxvm_executor_result submitted;
            argument.bytes = index == 4u ? "1024" : "7";
            argument.length = index == 4u ? 4u : 1u;
            submitted = rxvm_executor_submit_task_binding_registers_result(
                    executor, 0u, bindings[index], 0u, 0,
                    index == 1u ? 0u : 1u, index == 1u ? 0 : &argument, type, &request);
            CHECK(submitted == RXVM_EXECUTOR_OK && request, "submit task after cache replacement");
            if (!request) break;
            if (index == 0u) state += 7;
            CHECK(rxvm_executor_request_wait_completion(request, &completion) ==
                          RXVM_EXECUTOR_REQUEST_COMPLETED &&
                          completion.result.type == RXVM_EXECUTOR_REGISTER_INTEGER &&
                          completion.result.integer == (index < 2u ? state : (index == 4u ? 1024 : 7)),
                  "replacement preserves the sealed target and worker state");
            destroy_terminal(&request);
        }
        if (round == 1) {
            warm_entries = rxvm_executor_task_plan_cache_entry_count(executor, 0u);
            CHECK(warm_entries > 1u && warm_entries <= 8u, "warm the bounded task plan cache");
        } else if (round > 1) {
            CHECK(rxvm_executor_task_plan_cache_entry_count(executor, 0u) == warm_entries,
                  "replacing task plans preserves warm cache occupancy");
        }
    }
}

static void run_task_binding_cache(const char *rxbin) {
    unsigned char binding[RX_GRAPH_TASK_BINDING_SIZE];
    rxvm_executor *executor = 0;
    rxvm_executor_result create_result = RXVM_EXECUTOR_INVALID;
    rxvm_executor_register_image argument;
    size_t submission;

    CHECK(seal_task_binding(rxbin, "e5worker.identity", binding),
          "seal the repeated-submission task binding");
    if (failures) return;
    executor = rxvm_executor_create(rxbin, 1u, 4u, &create_result);
    CHECK(executor && create_result == RXVM_EXECUTOR_OK,
          "create one worker for task-plan cache conformance");
    if (!executor) return;

    memset(&argument, 0, sizeof(argument));
    argument.type = RXVM_EXECUTOR_REGISTER_STRING;
    argument.bytes = "41";
    argument.length = 2u;
    for (submission = 0u; submission < 3u; submission++) {
        rxvm_executor_request *request = 0;
        rxvm_executor_completion completion;
        rxvm_executor_result result =
                rxvm_executor_submit_task_binding_registers_result(
                        executor, 0u, binding, 0u, 0, 1u, &argument,
                        RXVM_EXECUTOR_REGISTER_INTEGER, &request);
        CHECK(result == RXVM_EXECUTOR_OK && request,
              "accept a sealed task through the cache path");
        if (!request) continue;
        CHECK(rxvm_executor_request_wait_completion(request, &completion) ==
                      RXVM_EXECUTOR_REQUEST_COMPLETED &&
                      completion.result.type == RXVM_EXECUTOR_REGISTER_INTEGER &&
                      completion.result.integer == 41,
              "return the exact typed result through the cache path");
        CHECK(rxvm_executor_request_destroy(request) == RXVM_EXECUTOR_OK,
              "destroy a cached-task terminal request");
        CHECK(rxvm_executor_task_plan_cache_entry_count(executor, 0u) == 1u,
              "reuse one validated task plan for repeated identical submissions");
    }
    /* Keep the same worker alive across bursts of large transient values,
     * cancellation and recovery. Compare idle state before destroying it. */
    for (submission = 0u; submission < 3u && !failures; submission++) {
        rxvm_executor_statistics stats;
        rxvm_executor_request *request;
        int result;
        request = submit_one(executor, 0u, "e5worker.churn", "1024");
        wait_completed(request, 1024, "large transient array completed");
        destroy_terminal(&request);
        request = submit_zero(executor, 0u, "e5worker.loop_forever");
        if (request) {
            CHECK(rxvm_executor_request_wait_started(request) == RXVM_EXECUTOR_REQUEST_RUNNING,
                  "start cancellable work after allocation burst");
            CHECK(rxvm_executor_cancel(request) == RXVM_EXECUTOR_OK,
                  "cancel work on persistent worker");
            CHECK(rxvm_executor_request_wait(request, &result) == RXVM_EXECUTOR_REQUEST_CANCELLED,
                  "cancellation reaches a terminal state");
            destroy_terminal(&request);
        }
        request = submit_one(executor, 0u, "e5worker.identity", "37");
        wait_completed(request, 37, "recover after cancellation");
        destroy_terminal(&request);
        rxvm_executor_statistics_get(executor, &stats);
        CHECK(stats.running_requests == 0u && stats.quarantined_workers == 0u &&
              stats.completed_requests == 3u + 2u * (submission + 1u) &&
              stats.cancelled_requests == submission + 1u &&
              stats.accepted_requests == stats.completed_requests + stats.cancelled_requests,
              "all work accounted for at each idle checkpoint");
    }
    if (!failures) check_task_plan_replacement(executor, rxbin);
    CHECK(rxvm_executor_destroy(executor) == 0u,
          "cached task-plan worker tears down without leaks");
}

static void run_affinity_and_isolation(const char *rxbin) {
    rxvm_executor *executor;
    rxvm_executor_result create_result;
    rxvm_executor_request *spin0 = 0;
    rxvm_executor_request *spin1 = 0;
    rxvm_executor_request *recursive = 0;
    rxvm_executor_request *add0 = 0;
    rxvm_executor_request *add1 = 0;
    rxvm_executor_request *again0 = 0;
    rxvm_executor_request *again1 = 0;
    rxvm_executor_request *get0 = 0;
    rxvm_executor_request *get1 = 0;
    rxvm_executor_request *missing = 0;
    rxvm_executor_request *failed = 0;
    rxvm_executor_request *recovery = 0;
    rxvm_executor_statistics statistics;
    rxvm_executor_request_state state;
    int result = 0;
    size_t leaks;

    executor = rxvm_executor_create(rxbin, 2u, 16u, &create_result);
    CHECK(executor && create_result == RXVM_EXECUTOR_OK,
          "create two persistent E5 workers over one sealed generation");
    if (!executor) return;

    /* Worker zero cannot reach a call boundary without the VM interrupt. */
    spin0 = submit_zero(executor, 0u, "e5worker.loop_forever");
    spin1 = submit_one(executor, 1u, "e5worker.spin", "3000000");
    if (spin0) {
        state = rxvm_executor_request_wait_started(spin0);
        CHECK(state == RXVM_EXECUTOR_REQUEST_RUNNING,
              "worker zero starts its request on the persistent thread");
    }
    if (spin1) {
        state = rxvm_executor_request_wait_started(spin1);
        CHECK(state == RXVM_EXECUTOR_REQUEST_RUNNING,
              "worker one starts while worker zero is executing");
    }
    if (spin0) {
        CHECK(rxvm_executor_cancel(spin0) == RXVM_EXECUTOR_OK,
              "running cancellation request is accepted");
        state = rxvm_executor_request_wait(spin0, &result);
        CHECK(state == RXVM_EXECUTOR_REQUEST_CANCELLED,
              "running cancellation stops an otherwise infinite VM request");
        CHECK(rxvm_executor_cancel(spin0) == RXVM_EXECUTOR_ALREADY_TERMINAL,
              "a terminal request cannot receive a second cancellation");
    }
    wait_completed(spin1, 3000000,
                   "the other worker completes independently");
    destroy_terminal(&spin0);
    destroy_terminal(&spin1);

    recursive = submit_zero(executor, 0u, "e5worker.recurse_forever");
    if (recursive) {
        state = rxvm_executor_request_wait_started(recursive);
        CHECK(state == RXVM_EXECUTOR_REQUEST_RUNNING,
              "recursive request starts on its persistent worker");
        CHECK(rxvm_executor_cancel(recursive) == RXVM_EXECUTOR_OK,
              "recursive cancellation request is accepted");
        state = rxvm_executor_request_wait(recursive, &result);
        CHECK(state == RXVM_EXECUTOR_REQUEST_CANCELLED,
              "call-boundary safepoints stop otherwise infinite recursion");
    }
    destroy_terminal(&recursive);

    add0 = submit_one(executor, 0u, "e5worker.add", "5");
    add1 = submit_one(executor, 1u, "e5worker.add", "11");
    wait_completed(add0, 105,
                   "worker zero observes its initialized module instance");
    wait_completed(add1, 111,
                   "worker one observes its initialized module instance");
    destroy_terminal(&add0);
    destroy_terminal(&add1);

    again0 = submit_one(executor, 0u, "e5worker.add", "2");
    again1 = submit_one(executor, 1u, "e5worker.add", "3");
    wait_completed(again0, 107,
                   "worker zero retains warm state without reinitializing");
    wait_completed(again1, 114,
                   "worker one retains distinct state without reinitializing");
    destroy_terminal(&again0);
    destroy_terminal(&again1);

    get0 = submit_zero(executor, 0u, "e5worker.get");
    get1 = submit_zero(executor, 1u, "e5worker.get");
    wait_completed(get0, 107, "worker zero initialized global remains isolated");
    wait_completed(get1, 114, "worker one initialized global remains isolated");
    destroy_terminal(&get0);
    destroy_terminal(&get1);

    CHECK(rxvm_executor_submit(executor, 0u, "e5worker.missing", 0, 0,
                               &missing) == RXVM_EXECUTOR_OK,
          "accept a request whose logical procedure is absent");
    if (missing) {
        state = rxvm_executor_request_wait(missing, &result);
        CHECK(state == RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND,
              "missing procedure produces a typed terminal failure");
        CHECK(rxvm_executor_request_wait(missing, &result) == state,
              "terminal completion is stable across a repeated wait");
    }
    destroy_terminal(&missing);
    failed = submit_zero(executor, 0u, "e5worker.fail");
    if (failed) {
        state = rxvm_executor_request_wait(failed, &result);
        CHECK(state == RXVM_EXECUTOR_REQUEST_EXECUTION_FAILED,
              "an unhandled worker signal is a typed execution failure");
    }
    destroy_terminal(&failed);
    recovery = submit_one(executor, 0u, "e5worker.identity", "37");
    wait_completed(recovery, 37,
                   "worker remains usable after a failed request");
    destroy_terminal(&recovery);

    rxvm_executor_statistics_get(executor, &statistics);
    CHECK(statistics.worker_count == 2u &&
              statistics.queue_capacity_per_worker == 16u,
          "executor reports the selected fixed worker topology");
    CHECK(statistics.maximum_parallel_requests == 2u,
          "two persistent workers execute VM requests simultaneously");
    CHECK(statistics.running_requests == 0u,
          "no request remains running after the isolation panel");
    CHECK(statistics.cancelled_requests == 2u,
          "loop and recursive cancellation each publish one completion");
    CHECK(statistics.failed_requests == 2u,
          "missing target and worker signal contribute failed completions");

    leaks = rxvm_executor_destroy(executor);
    CHECK(leaks == 0u,
          "two-worker sealed runtime tears down with zero live allocations");
}

static void run_backpressure_copy_and_drain(const char *rxbin) {
    rxvm_executor *executor;
    rxvm_executor_result create_result;
    rxvm_executor_result submit_result;
    rxvm_executor_request *running = 0;
    rxvm_executor_request *queued = 0;
    rxvm_executor_request *rejected = 0;
    rxvm_executor_request *copied = 0;
    rxvm_executor_request *drained = 0;
    rxvm_executor_request_state state;
    char copied_argument[8] = "41";
    int result = 0;
    size_t leaks;

    executor = rxvm_executor_create(rxbin, 1u, 1u, &create_result);
    CHECK(executor && create_result == RXVM_EXECUTOR_OK,
          "create one persistent worker with a one-entry bounded queue");
    if (!executor) return;

    running = submit_zero(executor, 0u, "e5worker.loop_forever");
    if (running) {
        state = rxvm_executor_request_wait_started(running);
        CHECK(state == RXVM_EXECUTOR_REQUEST_RUNNING,
              "backpressure control occupies the worker");
    }
    queued = submit_one(executor, 0u, "e5worker.identity", "17");
    submit_result = rxvm_executor_submit(executor, 0u, "e5worker.identity",
                                         1, (const char *const[]){"19"},
                                         &rejected);
    CHECK(submit_result == RXVM_EXECUTOR_QUEUE_FULL && rejected == 0,
          "bounded queue rejects excess work with explicit backpressure");
    if (queued) {
        CHECK(rxvm_executor_cancel(queued) == RXVM_EXECUTOR_OK,
              "queued cancellation removes the request immediately");
        state = rxvm_executor_request_wait(queued, &result);
        CHECK(state == RXVM_EXECUTOR_REQUEST_CANCELLED,
              "queued cancellation publishes one terminal completion");
    }

    copied = submit_one(executor, 0u, "e5worker.identity", copied_argument);
    strcpy(copied_argument, "99");
    CHECK(rxvm_executor_cancel(running) == RXVM_EXECUTOR_OK,
          "running backpressure control accepts cooperative cancellation");
    state = rxvm_executor_request_wait(running, &result);
    CHECK(state == RXVM_EXECUTOR_REQUEST_CANCELLED,
          "running control cancels at its request boundary");
    wait_completed(copied, 41,
                   "cancel bit is disarmed and the next copied request runs");
    destroy_terminal(&running);
    destroy_terminal(&queued);
    destroy_terminal(&copied);

    drained = submit_one(executor, 0u, "e5worker.identity", "23");
    leaks = rxvm_executor_destroy(executor);
    CHECK(leaks == 0u,
          "shutdown drains and joins the persistent worker without leaks");
    wait_completed(drained, 23,
                   "shutdown drains an accepted request before returning");
    destroy_terminal(&drained);

}

static void run_industrial_envelope_and_lifecycle(const char *rxbin) {
    rxvm_executor *executor;
    rxvm_executor_result create_result;
    rxvm_executor_request *typed = 0;
    rxvm_executor_request *expired = 0;
    rxvm_executor_request *killed = 0;
    rxvm_executor_request *shutdown_running = 0;
    rxvm_executor_request *shutdown_queued = 0;
    rxvm_executor_request *rejected = 0;
    rxvm_executor_register_image argument;
    rxvm_executor_completion completion;
    rxvm_executor_statistics statistics;
    rxvm_executor_request_state state;
    char typed_string[3] = "44";
    size_t leaks;

    executor = rxvm_executor_create(rxbin, 1u, 4u, &create_result);
    CHECK(executor && create_result == RXVM_EXECUTOR_OK,
          "create industrial E5 lifecycle executor");
    if (!executor) return;

    memset(&argument, 0, sizeof(argument));
    argument.type = RXVM_EXECUTOR_REGISTER_INTEGER;
    argument.integer = 43;
    CHECK(rxvm_executor_submit_registers(
                  executor, 0u, "e5worker.identity", 1u, &argument,
                  &typed) == RXVM_EXECUTOR_OK,
          "submit a copied typed logical-register image");
    memset(&completion, 0, sizeof(completion));
    state = rxvm_executor_request_wait_completion(typed, &completion);
    CHECK(state == RXVM_EXECUTOR_REQUEST_COMPLETED &&
              completion.state == RXVM_EXECUTOR_REQUEST_COMPLETED &&
              completion.result.type == RXVM_EXECUTOR_REGISTER_INTEGER &&
              completion.result.integer == 43,
          "publish an integer logical-register terminal completion");
    destroy_terminal(&typed);

    memset(&argument, 0, sizeof(argument));
    argument.type = RXVM_EXECUTOR_REGISTER_STRING;
    argument.bytes = typed_string;
    argument.length = strlen(typed_string);
    CHECK(rxvm_executor_submit_registers(
                  executor, 0u, "e5worker.identity", 1u, &argument,
                  &typed) == RXVM_EXECUTOR_OK,
          "submit a copied string logical-register image");
    strcpy(typed_string, "99");
    memset(&completion, 0, sizeof(completion));
    state = rxvm_executor_request_wait_completion(typed, &completion);
    CHECK(state == RXVM_EXECUTOR_REQUEST_COMPLETED &&
              completion.state == RXVM_EXECUTOR_REQUEST_COMPLETED &&
              completion.result.type == RXVM_EXECUTOR_REGISTER_INTEGER &&
              completion.result.integer == 44,
          "typed string input is copied before worker execution");
    destroy_terminal(&typed);

    expired = submit_zero(executor, 0u, "e5worker.loop_forever");
    if (expired) {
        CHECK(rxvm_executor_request_wait_started(expired) ==
                      RXVM_EXECUTOR_REQUEST_RUNNING,
              "deadline control starts on its fixed worker");
        CHECK(rxvm_executor_expire(expired) == RXVM_EXECUTOR_OK,
              "external deadline authority publishes expiry");
        CHECK(rxvm_executor_request_wait(expired, 0) ==
                      RXVM_EXECUTOR_REQUEST_DEADLINE_EXCEEDED,
              "deadline expiry has a typed terminal outcome");
    }
    destroy_terminal(&expired);

    killed = submit_zero(executor, 0u, "e5worker.loop_forever");
    if (killed) {
        CHECK(rxvm_executor_request_wait_started(killed) ==
                      RXVM_EXECUTOR_REQUEST_RUNNING,
              "kill control starts on its fixed worker");
        CHECK(rxvm_executor_kill(killed) == RXVM_EXECUTOR_OK,
              "strong cooperative kill is accepted");
        CHECK(rxvm_executor_request_wait(killed, 0) ==
                      RXVM_EXECUTOR_REQUEST_KILLED,
              "kill has a typed terminal outcome");
    }
    destroy_terminal(&killed);

    shutdown_running = submit_zero(
            executor, 0u, "e5worker.loop_forever");
    if (shutdown_running) {
        CHECK(rxvm_executor_request_wait_started(shutdown_running) ==
                      RXVM_EXECUTOR_REQUEST_RUNNING,
              "shutdown control occupies the worker");
    }
    shutdown_queued = submit_one(
            executor, 0u, "e5worker.identity", "47");
    CHECK(rxvm_executor_shutdown(executor) == RXVM_EXECUTOR_OK,
          "immediate shutdown closes submission and wakes active bytecode");
    if (shutdown_running) {
        CHECK(rxvm_executor_request_wait(shutdown_running, 0) ==
                      RXVM_EXECUTOR_REQUEST_SHUTDOWN,
              "running request reports shutdown terminal state");
    }
    if (shutdown_queued) {
        CHECK(rxvm_executor_request_wait(shutdown_queued, 0) ==
                      RXVM_EXECUTOR_REQUEST_SHUTDOWN,
              "queued request reports shutdown terminal state");
    }
    CHECK(rxvm_executor_submit(executor, 0u, "e5worker.identity", 0, 0,
                               &rejected) == RXVM_EXECUTOR_STOPPING &&
              rejected == 0,
          "shutdown rejects later submission explicitly");

    rxvm_executor_statistics_get(executor, &statistics);
    CHECK(statistics.deadline_requests == 1u &&
              statistics.killed_requests == 1u &&
              statistics.shutdown_requests == 2u,
          "typed terminal statistics preserve deadline kill shutdown priority");
    CHECK(statistics.quarantined_workers == 0u &&
              statistics.maximum_quarantined_workers == 1u,
          "strong events quarantine and recover exactly one worker");

    leaks = rxvm_executor_destroy(executor);
    CHECK(leaks == 0u,
          "industrial shutdown deterministically joins without leaks");
    destroy_terminal(&shutdown_running);
    destroy_terminal(&shutdown_queued);
}

static uint64_t monotonic_nanoseconds(void) {
#if defined(_WIN32)
    LARGE_INTEGER counter;
    LARGE_INTEGER frequency;
    uint64_t whole_seconds;
    uint64_t remainder;

    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0 ||
        !QueryPerformanceCounter(&counter) || counter.QuadPart < 0) {
        abort();
    }
    whole_seconds = (uint64_t)counter.QuadPart /
                    (uint64_t)frequency.QuadPart;
    remainder = (uint64_t)counter.QuadPart %
                (uint64_t)frequency.QuadPart;
    return whole_seconds * 1000000000ULL +
           (remainder * 1000000000ULL) / (uint64_t)frequency.QuadPart;
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) abort();
    return (uint64_t)now.tv_sec * 1000000000ULL + (uint64_t)now.tv_nsec;
#endif
}

static void sleep_milliseconds(unsigned milliseconds) {
#if defined(_WIN32)
    Sleep((DWORD)milliseconds);
#else
    struct timespec delay;
    delay.tv_sec = (time_t)(milliseconds / 1000u);
    delay.tv_nsec = (long)(milliseconds % 1000u) * 1000000L;
    while (nanosleep(&delay, &delay) != 0) {
    }
#endif
}

static void wait_for_native_return_entry(void) {
    while (!e5_native_return_entered()) sleep_milliseconds(1u);
}

static int parse_positive_size(const char *text, size_t *value_out) {
    char *end = 0;
    unsigned long long value;

    if (!text || !*text || !value_out) return 0;
    value = strtoull(text, &end, 10);
    if (!end || *end || !value || value > (unsigned long long)SIZE_MAX) {
        return 0;
    }
    *value_out = (size_t)value;
    return 1;
}

/* The first request on each worker must stay live until the caller releases
 * it. RUNNING is published just before the executor increments its count. */
static int wait_all_running(rxvm_executor *executor,
                            rxvm_executor_request **requests, size_t count) {
    rxvm_executor_statistics statistics;
    size_t worker;
    for (worker = 0; worker < count; worker++) {
        if (rxvm_executor_request_wait_started(requests[worker]) !=
                RXVM_EXECUTOR_REQUEST_RUNNING) return 0;
    }
    for (;;) {
        rxvm_executor_statistics_get(executor, &statistics);
        if (statistics.running_requests >= count)
            return statistics.running_requests == count;
        for (worker = 0; worker < count; worker++) {
            if (rxvm_executor_request_state_get(requests[worker]) !=
                    RXVM_EXECUTOR_REQUEST_RUNNING) return 0;
        }
        sleep_milliseconds(1u);
    }
}

static int run_worker_topology(int argc, char **argv) {
    rxvm_executor *executor;
    rxvm_executor_request **requests;
    rxvm_executor_result create_result;
    rxvm_executor_statistics statistics;
    size_t worker_count;
    size_t worker;
    size_t leaks;
    int ok = 1;

    if (argc != 4 || !parse_positive_size(argv[3], &worker_count)) {
        fprintf(stderr, "usage: %s --worker-topology E5_RXBIN WORKERS\n",
                argv[0]);
        return 2;
    }
    executor = rxvm_executor_create(argv[2], worker_count, 1u, &create_result);
    if (!executor || create_result != RXVM_EXECUTOR_OK) return 1;
    requests = (rxvm_executor_request **)calloc(worker_count,
                                                 sizeof(*requests));
    if (!requests) {
        (void)rxvm_executor_destroy(executor);
        return 1;
    }

    for (worker = 0u; worker < worker_count; worker++) {
        requests[worker] = submit_zero(
                executor, worker, "e5worker.loop_forever");
        if (!requests[worker]) ok = 0;
    }
    if (ok) ok = wait_all_running(executor, requests, worker_count);
    rxvm_executor_statistics_get(executor, &statistics);
    if (statistics.worker_count != worker_count ||
        statistics.queue_capacity_per_worker != 1u ||
        statistics.running_requests != worker_count ||
        statistics.maximum_parallel_requests != worker_count) {
        ok = 0;
    }

    for (worker = 0u; worker < worker_count; worker++) {
        if (requests[worker] &&
            rxvm_executor_cancel(requests[worker]) != RXVM_EXECUTOR_OK) {
            ok = 0;
        }
    }
    for (worker = 0u; worker < worker_count; worker++) {
        int result = 0;
        if (!requests[worker]) continue;
        if (rxvm_executor_request_wait(requests[worker], &result) !=
                RXVM_EXECUTOR_REQUEST_CANCELLED) {
            ok = 0;
        }
        if (rxvm_executor_request_destroy(requests[worker]) !=
                RXVM_EXECUTOR_OK) {
            ok = 0;
        }
    }
    free(requests);

    rxvm_executor_statistics_get(executor, &statistics);
    if (statistics.running_requests != 0u ||
        statistics.cancelled_requests != worker_count) {
        ok = 0;
    }
    leaks = rxvm_executor_destroy(executor);
    if (leaks != 0u) ok = 0;
    if (failures) ok = 0;

    printf("E5_WORKER_TOPOLOGY result=%s workers=%zu max_parallel=%zu "
           "running_after=%zu cancelled=%zu leaks=%zu\n",
           ok ? "PASS" : "FAIL", worker_count,
           statistics.maximum_parallel_requests,
           statistics.running_requests, statistics.cancelled_requests, leaks);
    return ok ? 0 : 1;
}

static int run_benchmark_direct(const char *rxbin,
                                const char *procedure,
                                size_t jobs,
                                const char *iterations,
                                uint64_t *elapsed_out,
                                long long *checksum_out) {
    struct rxvm_context *context = rxvm_create();
    char *arguments[1];
    uint64_t started;
    size_t job;

    if (!context) return 0;
    if (!rxvm_load_file(context, (char *)rxbin) ||
        rxvm_link(context) != 0 || rxvm_prepare(context) != 0) {
        rxvm_destroy(context);
        return 0;
    }
    arguments[0] = (char *)iterations;
    started = monotonic_nanoseconds();
    for (job = 0u; job < jobs; job++) {
        *checksum_out += rxvm_call(context, (char *)procedure, 1, arguments);
    }
    *elapsed_out = monotonic_nanoseconds() - started;
    rxvm_destroy(context);
    return 1;
}

static int run_benchmark_executor(const char *rxbin,
                                  const char *procedure,
                                  int synchronize_churn,
                                  size_t worker_count,
                                  size_t jobs,
                                  const char *iterations,
                                  uint64_t *elapsed_out,
                                  long long *checksum_out,
                                  size_t *maximum_parallel_out) {
    rxvm_executor *executor;
    rxvm_executor_request **requests;
    rxvm_executor_result create_result;
    rxvm_executor_statistics statistics;
    uint64_t started;
    size_t job;
    int ok = 1;

    if (synchronize_churn && jobs < worker_count) return 0;
    executor = rxvm_executor_create(rxbin, worker_count, jobs, &create_result);
    if (!executor || create_result != RXVM_EXECUTOR_OK) return 0;
    requests = (rxvm_executor_request **)calloc(jobs, sizeof(*requests));
    if (!requests) {
        (void)rxvm_executor_destroy(executor);
        return 0;
    }

    /* The short sanitizer burst can otherwise finish before the last worker
     * is scheduled. Only the first wave waits. Timed workloads are unchanged. */
    if (synchronize_churn) e5_native_return_reset();
    started = monotonic_nanoseconds();
    for (job = 0u; job < jobs; job++) {
        const char *arguments[1] = {iterations};
        const char *entry = synchronize_churn && job < worker_count
                ? "e5worker.churn_together" : procedure;
        if (rxvm_executor_submit(executor, job % worker_count,
                                 entry, 1, arguments,
                                 &requests[job]) != RXVM_EXECUTOR_OK) {
            ok = 0;
            break;
        }
    }
    if (synchronize_churn) {
        if (ok) ok = wait_all_running(executor, requests, worker_count);
        /* Always free waiting workers, including on partial submission. */
        e5_native_return_release();
    }
    for (job = 0u; job < jobs; job++) {
        int result = 0;
        if (!requests[job]) continue;
        if (rxvm_executor_request_wait(requests[job], &result) !=
                RXVM_EXECUTOR_REQUEST_COMPLETED) {
            ok = 0;
        }
        *checksum_out += result;
    }
    *elapsed_out = monotonic_nanoseconds() - started;
    rxvm_executor_statistics_get(executor, &statistics);
    *maximum_parallel_out = statistics.maximum_parallel_requests;
    for (job = 0u; job < jobs; job++) {
        if (requests[job] &&
            rxvm_executor_request_destroy(requests[job]) != RXVM_EXECUTOR_OK) {
            ok = 0;
        }
    }
    free(requests);
    if (rxvm_executor_destroy(executor) != 0u) ok = 0;
    return ok;
}

static int check_churn(int argc, char **argv) {
    size_t workers, maximum_parallel = 0;
    uint64_t elapsed = 0;
    long long checksum = 0;
    int ok;

    if (argc != 4 || !parse_positive_size(argv[3], &workers) ||
        (workers != 1 && workers != 8)) {
        fprintf(stderr, "usage: %s --check-churn E5_RXBIN 1|8\n", argv[0]);
        return 2;
    }
    ok = run_benchmark_executor(argv[2], "e5worker.churn", workers > 1,
                                workers, 64, "1024", &elapsed, &checksum,
                                &maximum_parallel);
    ok = ok && elapsed != 0 && checksum == 65536 && maximum_parallel == workers;
    printf("E5_CHURN result=%s workers=%zu jobs=64 iterations=1024 "
           "checksum=%lld max_parallel=%zu\n",
           ok ? "PASS" : "FAIL", workers, checksum, maximum_parallel);
    return ok ? 0 : 1;
}

static int run_benchmark(int argc, char **argv) {
    const char *mode;
    const char *rxbin;
    const char *workload = "spin";
    const char *procedure = "e5worker.spin";
    size_t jobs;
    size_t iterations;
    size_t worker_count = 0u;
    size_t maximum_parallel = 0u;
    uint64_t elapsed = 0u;
    long long checksum = 0;
    double jobs_per_second;
    int ok;

    if ((argc != 6 && argc != 7) ||
        !parse_positive_size(argv[4], &jobs) ||
        !parse_positive_size(argv[5], &iterations)) {
        fprintf(stderr,
                "usage: %s --benchmark "
                "direct|executor1|executor2|executor4|executor8 "
                "E5_RXBIN JOBS ITERATIONS [spin|churn|identity]\n", argv[0]);
        return 2;
    }
    mode = argv[2];
    rxbin = argv[3];
    if (argc == 7) workload = argv[6];
    if (strcmp(workload, "churn") == 0) {
        procedure = "e5worker.churn";
    } else if (strcmp(workload, "identity") == 0) {
        procedure = "e5worker.identity";
    } else if (strcmp(workload, "spin") != 0) {
        fprintf(stderr, "ERROR: unknown E6 benchmark workload: %s\n",
                workload);
        return 2;
    }
    if (strcmp(mode, "direct") == 0) {
        ok = run_benchmark_direct(rxbin, procedure, jobs, argv[5],
                                  &elapsed, &checksum);
    } else {
        if (strcmp(mode, "executor1") == 0) worker_count = 1u;
        else if (strcmp(mode, "executor2") == 0) worker_count = 2u;
        else if (strcmp(mode, "executor4") == 0) worker_count = 4u;
        else if (strcmp(mode, "executor8") == 0) worker_count = 8u;
        else {
            fprintf(stderr, "ERROR: unknown E5 benchmark mode: %s\n", mode);
            return 2;
        }
        ok = run_benchmark_executor(rxbin, procedure, 0, worker_count, jobs,
                                    argv[5], &elapsed, &checksum,
                                    &maximum_parallel);
    }
    if (!ok || !elapsed ||
        checksum != (long long)jobs * (long long)iterations ||
        (worker_count && maximum_parallel != worker_count)) {
        fprintf(stderr,
                "E5_BENCHMARK result=FAIL mode=%s workload=%s jobs=%zu iterations=%zu "
                "elapsed_ns=%llu checksum=%lld max_parallel=%zu\n",
                mode, workload, jobs, iterations,
                (unsigned long long)elapsed, checksum, maximum_parallel);
        return 1;
    }
    jobs_per_second = ((double)jobs * 1000000000.0) / (double)elapsed;
    printf("E5_RATE: %.9f jobs_per_second\n", jobs_per_second);
    printf("E5_BENCHMARK result=PASS mode=%s workload=%s workers=%zu jobs=%zu "
           "iterations=%zu elapsed_ns=%llu checksum=%lld max_parallel=%zu\n",
           mode, workload, worker_count, jobs, iterations,
           (unsigned long long)elapsed, checksum, maximum_parallel);
    return 0;
}

static int compare_u64(const void *left, const void *right) {
    const uint64_t a = *(const uint64_t *)left;
    const uint64_t b = *(const uint64_t *)right;
    return a < b ? -1 : a > b;
}

static int run_doorbell_latency(int argc, char **argv) {
    rxvm_executor_result create_result;
    rxvm_executor *executor;
    uint64_t *samples;
    size_t sample_count;
    size_t sample;
    size_t p95_index;
    int ok = 1;

    if (argc != 4 || !parse_positive_size(argv[3], &sample_count)) {
        fprintf(stderr, "usage: %s --doorbell-latency E5_RXBIN SAMPLES\n",
                argv[0]);
        return 2;
    }
    samples = (uint64_t *)calloc(sample_count, sizeof(*samples));
    if (!samples) return 1;
    executor = rxvm_executor_create(argv[2], 1u, 1u, &create_result);
    if (!executor || create_result != RXVM_EXECUTOR_OK) {
        free(samples);
        return 1;
    }

    for (sample = 0u; sample < sample_count; sample++) {
        rxvm_executor_request *request = submit_zero(
                executor, 0u, "e5worker.loop_forever");
        rxvm_executor_request_state state;
        uint64_t started;
        int result = 0;

        if (!request || rxvm_executor_request_wait_started(request) !=
                            RXVM_EXECUTOR_REQUEST_RUNNING) {
            ok = 0;
            break;
        }
        started = monotonic_nanoseconds();
        if (rxvm_executor_cancel(request) != RXVM_EXECUTOR_OK) {
            ok = 0;
            break;
        }
        state = rxvm_executor_request_wait(request, &result);
        samples[sample] = monotonic_nanoseconds() - started;
        if (state != RXVM_EXECUTOR_REQUEST_CANCELLED ||
            rxvm_executor_request_destroy(request) != RXVM_EXECUTOR_OK) {
            ok = 0;
            break;
        }
        printf("E5_DOORBELL_SAMPLE sample=%zu latency_ns=%llu\n", sample,
               (unsigned long long)samples[sample]);
    }

    if (rxvm_executor_destroy(executor) != 0u) ok = 0;
    if (!ok || sample != sample_count) {
        free(samples);
        fprintf(stderr, "E5_DOORBELL_LATENCY result=FAIL completed=%zu\n",
                sample);
        return 1;
    }
    qsort(samples, sample_count, sizeof(*samples), compare_u64);
    p95_index = (sample_count * 95u + 99u) / 100u;
    if (p95_index) p95_index--;
    printf("E5_DOORBELL_LATENCY result=PASS samples=%zu min_ns=%llu "
           "median_ns=%llu p95_ns=%llu max_ns=%llu\n",
           sample_count,
           (unsigned long long)samples[0],
           (unsigned long long)samples[sample_count / 2u],
           (unsigned long long)samples[p95_index],
           (unsigned long long)samples[sample_count - 1u]);
    free(samples);
    return 0;
}

static int run_doorbell_fallback(int argc, char **argv) {
    rxvm_executor_result create_result = RXVM_EXECUTOR_OK;
    rxvm_executor *executor;
    rxvm_executor_request *cancelled = NULL;
    rxvm_executor_request *reuse = NULL;
    int result = 0;
    int ok = 1;

    if (argc != 3) {
        fprintf(stderr, "usage: %s --doorbell-fallback E5_RXBIN\n",
                argv[0]);
        return 2;
    }
    executor = rxvm_executor_create(argv[2], 1u, 1u, &create_result);
    if (!executor || create_result != RXVM_EXECUTOR_OK ||
        strcmp(rxvm_executor_doorbell_backend_name(executor),
               "sparse-owner") != 0) {
        if (executor && rxvm_executor_destroy(executor) != 0u) abort();
        fprintf(stderr, "E5_DOORBELL_FALLBACK result=FAIL create_result=%s\n",
                rxvm_executor_result_name(create_result));
        return 1;
    }

    cancelled = submit_zero(executor, 0u, "e5worker.loop_forever");
    if (!cancelled ||
        rxvm_executor_request_wait_started(cancelled) !=
                RXVM_EXECUTOR_REQUEST_RUNNING ||
        rxvm_executor_cancel(cancelled) != RXVM_EXECUTOR_OK ||
        rxvm_executor_request_wait(cancelled, &result) !=
                RXVM_EXECUTOR_REQUEST_CANCELLED ||
        rxvm_executor_request_destroy(cancelled) != RXVM_EXECUTOR_OK) {
        ok = 0;
    }
    reuse = submit_one(executor, 0u, "e5worker.identity", "31");
    if (!reuse ||
        rxvm_executor_request_wait(reuse, &result) !=
                RXVM_EXECUTOR_REQUEST_COMPLETED ||
        result != 31 ||
        rxvm_executor_request_destroy(reuse) != RXVM_EXECUTOR_OK) {
        ok = 0;
    }
    if (rxvm_executor_destroy(executor) != 0u) ok = 0;
    printf("E5_DOORBELL_FALLBACK backend=sparse-owner cancellation=%s "
           "no_spill=%s result=%s\n",
           ok ? "PASS" : "FAIL", ok ? "PASS" : "FAIL",
           ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

static int run_sparse_progress(int argc, char **argv) {
    static const char *const procedures[] = {
        "e5sparse.conditional_forever",
        "e5sparse.counted_forever",
        "e5sparse.indirect_forever"
    };
    rxvm_executor_result create_result = RXVM_EXECUTOR_OK;
    rxvm_executor *executor;
    size_t procedure_index;

    if (argc != 3) {
        fprintf(stderr, "usage: %s --sparse-progress E5_SPARSE_RXBIN\n",
                argv[0]);
        return 2;
    }
    executor = rxvm_executor_create(argv[2], 1u, 1u, &create_result);
    if (!executor || create_result != RXVM_EXECUTOR_OK ||
        strcmp(rxvm_executor_doorbell_backend_name(executor),
               "sparse-owner") != 0) {
        if (executor && rxvm_executor_destroy(executor) != 0u) abort();
        fprintf(stderr, "E5_SPARSE_PROGRESS result=FAIL create_result=%s\n",
                rxvm_executor_result_name(create_result));
        return 1;
    }

    for (procedure_index = 0u;
         procedure_index < sizeof(procedures) / sizeof(procedures[0]);
         procedure_index++) {
        rxvm_executor_request *request = submit_zero(
                executor, 0u, procedures[procedure_index]);
        rxvm_executor_request_state started;
        rxvm_executor_request_state state;
        rxvm_executor_result cancel_result = RXVM_EXECUTOR_INVALID;
        int result = 0;

        started = request
                ? rxvm_executor_request_wait_started(request)
                : RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
        if (request && started == RXVM_EXECUTOR_REQUEST_RUNNING) {
            cancel_result = rxvm_executor_cancel(request);
        }
        if (!request || started != RXVM_EXECUTOR_REQUEST_RUNNING ||
            cancel_result != RXVM_EXECUTOR_OK) {
            fprintf(stderr,
                    "FAIL: sparse request at %s: started=%s cancel=%s\n",
                    procedures[procedure_index],
                    rxvm_executor_request_state_name(started),
                    rxvm_executor_result_name(cancel_result));
            if (request) {
                state = rxvm_executor_request_wait(request, &result);
                if (rxvm_executor_request_destroy(request) != RXVM_EXECUTOR_OK) {
                    fprintf(stderr,
                            "FAIL: sparse request cleanup at %s: state=%s\n",
                            procedures[procedure_index],
                            rxvm_executor_request_state_name(state));
                }
            }
            failures++;
            break;
        }
        state = rxvm_executor_request_wait(request, &result);
        if (state != RXVM_EXECUTOR_REQUEST_CANCELLED ||
            rxvm_executor_request_destroy(request) != RXVM_EXECUTOR_OK) {
            fprintf(stderr, "FAIL: sparse cancellation at %s: state=%s\n",
                    procedures[procedure_index],
                    rxvm_executor_request_state_name(state));
            failures++;
            break;
        }
    }

    if (!failures) {
        rxvm_executor_request *returns = submit_zero(
                executor, 0u, "e5sparse.return_chain");
        wait_completed(returns, 37,
                       "all sparse-owner bytecode return forms complete");
        destroy_terminal(&returns);
    }
    if (rxvm_executor_destroy(executor) != 0u) failures++;
    printf("E5_SPARSE_PROGRESS conditional=%s counted=%s indirect=%s "
           "returns=%s result=%s\n",
           failures ? "FAIL" : "PASS", failures ? "FAIL" : "PASS",
           failures ? "FAIL" : "PASS", failures ? "FAIL" : "PASS",
           failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}

static int run_native_return(int argc, char **argv) {
    rxvm_executor_result create_result = RXVM_EXECUTOR_OK;
    rxvm_executor_result cancel_result;
    rxvm_executor_result kill_result;
    rxvm_executor_result destroy_result;
    rxvm_executor *executor;
    rxvm_executor_request *request = 0;
    rxvm_executor_request *coalesced = 0;
    rxvm_executor_request *reuse = 0;
    rxvm_executor_request_state state = RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
    int result = 0;
    int mailbox_ok = 1;
    int coalesced_ok = 1;
    int reuse_ok = 1;
    int teardown_ok;

    if (argc != 3) {
        fprintf(stderr, "usage: %s --native-return E5_RXBIN\n", argv[0]);
        return 2;
    }
    executor = rxvm_executor_create(argv[2], 1u, 1u, &create_result);
    if (!executor || create_result != RXVM_EXECUTOR_OK ||
        strcmp(rxvm_executor_doorbell_backend_name(executor),
               "sparse-owner") != 0) {
        if (executor && rxvm_executor_destroy(executor) != 0u) abort();
        fprintf(stderr, "E5_NATIVE_RETURN result=FAIL create_result=%s\n",
                rxvm_executor_result_name(create_result));
        return 1;
    }

    e5_native_return_reset();
    request = submit_zero(executor, 0u, "e5worker.native_then_complete");
    if (!request || rxvm_executor_request_wait_started(request) !=
                            RXVM_EXECUTOR_REQUEST_RUNNING) {
        mailbox_ok = 0;
    } else {
        wait_for_native_return_entry();
    }
    cancel_result = request
            ? rxvm_executor_cancel(request) : RXVM_EXECUTOR_INVALID;
    if (cancel_result != RXVM_EXECUTOR_OK) {
        fprintf(stderr, "FAIL: native-return cancellation publish: %s\n",
                rxvm_executor_result_name(cancel_result));
        mailbox_ok = 0;
    }
    e5_native_return_release();
    if (request) {
        state = rxvm_executor_request_wait(request, &result);
        destroy_result = rxvm_executor_request_destroy(request);
        if (state != RXVM_EXECUTOR_REQUEST_CANCELLED ||
            destroy_result != RXVM_EXECUTOR_OK) {
            fprintf(stderr,
                    "FAIL: native-return cancellation completion: state=%s destroy=%s\n",
                    rxvm_executor_request_state_name(state),
                    rxvm_executor_result_name(destroy_result));
            mailbox_ok = 0;
        }
    }

    e5_native_return_reset();
    coalesced = submit_zero(
            executor, 0u, "e5worker.native_then_complete");
    if (!coalesced ||
        rxvm_executor_request_wait_started(coalesced) !=
                RXVM_EXECUTOR_REQUEST_RUNNING) {
        coalesced_ok = 0;
    } else {
        wait_for_native_return_entry();
    }
    cancel_result = coalesced
            ? rxvm_executor_cancel(coalesced) : RXVM_EXECUTOR_INVALID;
    kill_result = coalesced
            ? rxvm_executor_kill(coalesced) : RXVM_EXECUTOR_INVALID;
    if (cancel_result != RXVM_EXECUTOR_OK ||
        kill_result != RXVM_EXECUTOR_OK) {
        fprintf(stderr,
                "FAIL: native-return coalesced publish: cancel=%s kill=%s\n",
                rxvm_executor_result_name(cancel_result),
                rxvm_executor_result_name(kill_result));
        coalesced_ok = 0;
    }
    e5_native_return_release();
    if (coalesced) {
        state = rxvm_executor_request_wait(coalesced, &result);
        destroy_result = rxvm_executor_request_destroy(coalesced);
        if (state != RXVM_EXECUTOR_REQUEST_KILLED ||
            destroy_result != RXVM_EXECUTOR_OK) {
            fprintf(stderr,
                    "FAIL: native-return coalesced completion: state=%s destroy=%s\n",
                    rxvm_executor_request_state_name(state),
                    rxvm_executor_result_name(destroy_result));
            coalesced_ok = 0;
        }
    }

    reuse = submit_one(executor, 0u, "e5worker.identity", "59");
    if (reuse) {
        state = rxvm_executor_request_wait(reuse, &result);
        destroy_result = rxvm_executor_request_destroy(reuse);
    } else {
        state = RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
        destroy_result = RXVM_EXECUTOR_INVALID;
    }
    if (!reuse || state != RXVM_EXECUTOR_REQUEST_COMPLETED ||
        result != 59 || destroy_result != RXVM_EXECUTOR_OK) {
        fprintf(stderr,
                "FAIL: native-return worker reuse: state=%s result=%d destroy=%s\n",
                rxvm_executor_request_state_name(state), result,
                rxvm_executor_result_name(destroy_result));
        reuse_ok = 0;
    }
    teardown_ok = rxvm_executor_destroy(executor) == 0u;
    printf("E5_NATIVE_RETURN mailbox_after_native=%s coalesced_priority=%s "
           "reuse=%s result=%s\n",
           mailbox_ok ? "PASS" : "FAIL",
           coalesced_ok ? "PASS" : "FAIL",
           reuse_ok ? "PASS" : "FAIL",
           mailbox_ok && coalesced_ok && reuse_ok && teardown_ok
                   ? "PASS" : "FAIL");
    return mailbox_ok && coalesced_ok && reuse_ok && teardown_ok ? 0 : 1;
}

static int run_doorbell_stress(int argc, char **argv) {
    rxvm_executor_result create_result;
    rxvm_executor *executor;
    size_t rounds;
    size_t round;
    unsigned long callbacks_before = 0u;
    unsigned long callbacks_after = 0u;
    unsigned long maximum_depth = 0u;
    const char *backend;
    int ok = 1;

    if (argc != 4 || !parse_positive_size(argv[3], &rounds)) {
        fprintf(stderr, "usage: %s --doorbell-stress E5_RXBIN ROUNDS\n",
                argv[0]);
        return 2;
    }
    rxvm_signal_thread_doorbell_e5_statistics(&callbacks_before, NULL);
    executor = rxvm_executor_create(argv[2], 2u, 2u, &create_result);
    if (!executor || create_result != RXVM_EXECUTOR_OK) return 1;
    backend = rxvm_executor_doorbell_backend_name(executor);

    for (round = 0u; round < rounds; round++) {
        const size_t affinity = round % 2u;
        rxvm_executor_request *request = submit_zero(
                executor, affinity, "e5worker.loop_forever");
        rxvm_executor_request *reuse = NULL;
        int result = 0;

        if (!request || rxvm_executor_request_wait_started(request) !=
                            RXVM_EXECUTOR_REQUEST_RUNNING ||
            rxvm_executor_cancel(request) != RXVM_EXECUTOR_OK ||
            rxvm_executor_request_wait(request, &result) !=
                            RXVM_EXECUTOR_REQUEST_CANCELLED ||
            rxvm_executor_request_destroy(request) != RXVM_EXECUTOR_OK) {
            ok = 0;
            break;
        }
        reuse = submit_one(executor, affinity, "e5worker.identity", "29");
        if (!reuse || rxvm_executor_request_wait(reuse, &result) !=
                            RXVM_EXECUTOR_REQUEST_COMPLETED ||
            result != 29 ||
            rxvm_executor_request_destroy(reuse) != RXVM_EXECUTOR_OK) {
            ok = 0;
            break;
        }
    }
    if (rxvm_executor_destroy(executor) != 0u) ok = 0;
    rxvm_signal_thread_doorbell_e5_statistics(
            &callbacks_after, &maximum_depth);
#if defined(_WIN32)
    if (strcmp(backend, "native") == 0 &&
        (callbacks_after - callbacks_before < (unsigned long)rounds ||
         maximum_depth < 1u)) {
        ok = 0;
    }
#endif
    printf("E5_DOORBELL_STRESS result=%s backend=%s rounds=%zu callbacks=%lu "
           "maximum_depth=%lu\n",
           ok ? "PASS" : "FAIL", backend, round,
           callbacks_after - callbacks_before,
           maximum_depth);
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--worker-topology") == 0) {
        return run_worker_topology(argc, argv);
    }
    if (argc > 1 && strcmp(argv[1], "--check-churn") == 0) {
        return check_churn(argc, argv);
    }
    if (argc > 1 && strcmp(argv[1], "--benchmark") == 0) {
        return run_benchmark(argc, argv);
    }
    if (argc > 1 && strcmp(argv[1], "--doorbell-latency") == 0) {
        return run_doorbell_latency(argc, argv);
    }
    if (argc > 1 && strcmp(argv[1], "--doorbell-fallback") == 0) {
        return run_doorbell_fallback(argc, argv);
    }
    if (argc > 1 && strcmp(argv[1], "--doorbell-stress") == 0) {
        return run_doorbell_stress(argc, argv);
    }
    if (argc > 1 && strcmp(argv[1], "--sparse-progress") == 0) {
        return run_sparse_progress(argc, argv);
    }
    if (argc > 1 && strcmp(argv[1], "--native-return") == 0) {
        return run_native_return(argc, argv);
    }
    if (argc != 2) {
        fprintf(stderr, "usage: %s E5_RXBIN\n", argv[0]);
        return 2;
    }

    run_affinity_and_isolation(argv[1]);
    run_backpressure_copy_and_drain(argv[1]);
    run_industrial_envelope_and_lifecycle(argv[1]);
    run_task_binding_cache(argv[1]);
    if (failures) {
        fprintf(stderr, "E5_PERSISTENT_WORKERS result=FAIL failures=%d\n",
                failures);
        return 1;
    }
    printf("E5_PERSISTENT_WORKERS concurrency=PASS affinity=PASS "
           "register_envelope=PASS backpressure=PASS cancellation=PASS "
           "deadline=PASS kill=PASS shutdown=PASS quarantine=PASS "
           "failure_isolation=PASS drain_join=PASS teardown=PASS result=PASS\n");
    return 0;
}
