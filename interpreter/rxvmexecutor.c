/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 */

#include "rxvmexecutor.h"
#include "rxvmchannel_internal.h"

#include "rxvm.h"
#include "rxvmintp.h"
#include "rxvmprogram.h"
#include "rxvmvars.h"
#include "rxvmworker.h"
#include "rxastree.h"
#include "rxsignature.h"

#include <stdint.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

/* Private PERF3-13 E5 carrier hooks; deliberately not in the RXVML header. */
int rxvm_signal_thread_doorbell_e5_install(void);
void rxvm_signal_thread_doorbell_e5_uninstall(void);
int rxvm_signal_thread_doorbell_e5_prepare_current(void);
void rxvm_signal_thread_doorbell_e5_discard_current(void);
void rxvm_signal_thread_doorbell_e5_release_current(void);
int rxvm_signal_thread_doorbell_e5_ring(void *thread_handle);

#if defined(_WIN32)
#include <process.h>
#include <windows.h>
typedef CRITICAL_SECTION rxvm_executor_mutex;
typedef CONDITION_VARIABLE rxvm_executor_condition;
typedef HANDLE rxvm_executor_thread;

static int executor_mutex_init(rxvm_executor_mutex *mutex) {
    InitializeCriticalSection(mutex);
    return 1;
}
static void executor_mutex_destroy(rxvm_executor_mutex *mutex) {
    DeleteCriticalSection(mutex);
}
static void executor_mutex_lock(rxvm_executor_mutex *mutex) {
    EnterCriticalSection(mutex);
}
static void executor_mutex_unlock(rxvm_executor_mutex *mutex) {
    LeaveCriticalSection(mutex);
}
static int executor_condition_init(rxvm_executor_condition *condition) {
    InitializeConditionVariable(condition);
    return 1;
}
static void executor_condition_destroy(rxvm_executor_condition *condition) {
    (void)condition;
}
static void executor_condition_wait(rxvm_executor_condition *condition,
                                    rxvm_executor_mutex *mutex) {
    if (!SleepConditionVariableCS(condition, mutex, INFINITE)) abort();
}
static int executor_condition_wait_for(rxvm_executor_condition *condition,
                                       rxvm_executor_mutex *mutex,
                                       int64_t microseconds) {
    DWORD milliseconds;
    BOOL result;

    if (microseconds < 0) {
        executor_condition_wait(condition, mutex);
        return 1;
    }
    if (microseconds == 0) return 0;
    milliseconds = microseconds > (int64_t)(INFINITE - 1u) * 1000
            ? INFINITE - 1u
            : (DWORD)((microseconds + 999) / 1000);
    result = SleepConditionVariableCS(condition, mutex, milliseconds);
    if (result) return 1;
    if (GetLastError() == ERROR_TIMEOUT) return 0;
    abort();
    return 0;
}
static void executor_condition_broadcast(rxvm_executor_condition *condition) {
    WakeAllConditionVariable(condition);
}
#else
#include <pthread.h>
#include <signal.h>
#include <time.h>
typedef pthread_mutex_t rxvm_executor_mutex;
typedef pthread_cond_t rxvm_executor_condition;
typedef pthread_t rxvm_executor_thread;

static int executor_mutex_init(rxvm_executor_mutex *mutex) {
    return pthread_mutex_init(mutex, 0) == 0;
}
static void executor_mutex_destroy(rxvm_executor_mutex *mutex) {
    if (pthread_mutex_destroy(mutex) != 0) abort();
}
static void executor_mutex_lock(rxvm_executor_mutex *mutex) {
    if (pthread_mutex_lock(mutex) != 0) abort();
}
static void executor_mutex_unlock(rxvm_executor_mutex *mutex) {
    if (pthread_mutex_unlock(mutex) != 0) abort();
}
static int executor_condition_init(rxvm_executor_condition *condition) {
#if defined(__linux__) && defined(CLOCK_MONOTONIC)
    pthread_condattr_t attributes;
    int result;

    if (pthread_condattr_init(&attributes) != 0) return 0;
    if (pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC) != 0) {
        pthread_condattr_destroy(&attributes);
        return 0;
    }
    result = pthread_cond_init(condition, &attributes) == 0;
    pthread_condattr_destroy(&attributes);
    return result;
#else
    return pthread_cond_init(condition, 0) == 0;
#endif
}
static void executor_condition_destroy(rxvm_executor_condition *condition) {
    if (pthread_cond_destroy(condition) != 0) abort();
}
static void executor_condition_wait(rxvm_executor_condition *condition,
                                    rxvm_executor_mutex *mutex) {
    if (pthread_cond_wait(condition, mutex) != 0) abort();
}
static int executor_condition_wait_for(rxvm_executor_condition *condition,
                                       rxvm_executor_mutex *mutex,
                                       int64_t microseconds) {
    int result;

    if (microseconds < 0) {
        executor_condition_wait(condition, mutex);
        return 1;
    }
    if (microseconds == 0) return 0;
#if defined(__APPLE__)
    {
        struct timespec relative;
        relative.tv_sec = (time_t)(microseconds / 1000000);
        relative.tv_nsec = (long)((microseconds % 1000000) * 1000);
        result = pthread_cond_timedwait_relative_np(
                condition, mutex, &relative);
    }
#else
    {
        struct timespec deadline;
#if defined(__linux__) && defined(CLOCK_MONOTONIC)
        if (clock_gettime(CLOCK_MONOTONIC, &deadline) != 0) abort();
#else
        if (clock_gettime(CLOCK_REALTIME, &deadline) != 0) abort();
#endif
        deadline.tv_sec += (time_t)(microseconds / 1000000);
        deadline.tv_nsec += (long)((microseconds % 1000000) * 1000);
        if (deadline.tv_nsec >= 1000000000L) {
            deadline.tv_sec++;
            deadline.tv_nsec -= 1000000000L;
        }
        result = pthread_cond_timedwait(condition, mutex, &deadline);
    }
#endif
    if (result == 0) return 1;
    if (result == ETIMEDOUT) return 0;
    abort();
    return 0;
}
static void executor_condition_broadcast(rxvm_executor_condition *condition) {
    if (pthread_cond_broadcast(condition) != 0) abort();
}
#endif

static uint64_t executor_monotonic_microseconds(void) {
#if defined(_WIN32)
    return (uint64_t)GetTickCount64() * UINT64_C(1000);
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) abort();
    return (uint64_t)now.tv_sec * UINT64_C(1000000) +
           (uint64_t)now.tv_nsec / UINT64_C(1000);
#endif
}

typedef struct rxvm_executor_worker rxvm_executor_worker;

typedef enum rxvm_executor_event {
    RXVM_EXECUTOR_EVENT_NONE = 0,
    RXVM_EXECUTOR_EVENT_CANCEL = 1,
    RXVM_EXECUTOR_EVENT_DEADLINE = 2,
    RXVM_EXECUTOR_EVENT_KILL = 4,
    RXVM_EXECUTOR_EVENT_SHUTDOWN = 8
} rxvm_executor_event;

typedef struct rxvm_executor_mailbox {
    volatile sig_atomic_t events;
    volatile sig_atomic_t published_generation;
    volatile sig_atomic_t active_generation;
} rxvm_executor_mailbox;

struct rxvm_executor_request {
    rxvm_executor_worker *worker;
    char *procedure;
    rxvm_executor_register_image *arguments;
    rxvm_executor_register_image result;
    int argc;
    int factory_argc;
    int procedure_result;
    size_t affinity;
    sig_atomic_t generation;
    uint64_t callable_id;
    uint64_t completion_sequence;
    unsigned char task_binding[RX_GRAPH_TASK_BINDING_SIZE];
    rxvm_executor_event terminal_event;
    rxvm_executor_request_state state;
    rxvm_executor_mutex mutex;
    rxvm_executor_condition changed;
    rxvm_executor_register_type expected_result;
    unsigned char uses_callable_id;
    unsigned char uses_task_binding;
};

#define RXVM_TASK_PLAN_CACHE_SETS 4u
#define RXVM_TASK_PLAN_CACHE_WAYS 2u

typedef struct rxvm_executor_task_plan {
    unsigned char task_binding[RX_GRAPH_TASK_BINDING_SIZE];
    const RxGraph *task_graph;
    RxMemberId task_member;
    const char *task_owner_type;
    proc_runtime *procedure;
    proc_runtime *receiver_factory;
    proc_runtime *result_encoder;
    proc_runtime *taskwork_run;
    const char *procedure_name;
    const char *task_descriptor;
    rxvm_executor_register_type requested_result;
    rxvm_executor_register_type resolved_result;
    unsigned int task_kind;
    unsigned char valid;
} rxvm_executor_task_plan;

struct rxvm_executor_worker {
    struct rxvm_executor *executor;
    rxvm_context *context;
    rxvm_executor_request **queue;
    size_t queue_capacity;
    size_t queue_head;
    size_t queue_count;
    size_t affinity;
    rxvm_executor_thread thread;
    rxvm_executor_mailbox mailbox;
    sig_atomic_t next_generation;
    rxvm_executor_mutex mutex;
    rxvm_executor_condition changed;
    rxvm_executor_result startup_result;
    rxvm_executor_task_plan
            task_plans[RXVM_TASK_PLAN_CACHE_SETS][RXVM_TASK_PLAN_CACHE_WAYS];
    unsigned char task_plan_next_way[RXVM_TASK_PLAN_CACHE_SETS];
    unsigned char initialized;
    unsigned char thread_started;
    unsigned char startup_complete;
    unsigned char stopping;
    unsigned char stopped;
    unsigned char quarantined;
};

static sig_atomic_t executor_atomic_load(
        volatile sig_atomic_t *value) {
#if defined(_WIN32)
    return (sig_atomic_t)InterlockedCompareExchange(
            (volatile LONG *)value, 0, 0);
#elif defined(__GNUC__) || defined(__clang__)
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
#else
    return *value;
#endif
}

static void executor_atomic_store(
        volatile sig_atomic_t *value,
        sig_atomic_t replacement) {
#if defined(_WIN32)
    InterlockedExchange((volatile LONG *)value, (LONG)replacement);
#elif defined(__GNUC__) || defined(__clang__)
    __atomic_store_n(value, replacement, __ATOMIC_RELEASE);
#else
    *value = replacement;
#endif
}

static sig_atomic_t executor_atomic_exchange(
        volatile sig_atomic_t *value,
        sig_atomic_t replacement) {
#if defined(_WIN32)
    return (sig_atomic_t)InterlockedExchange(
            (volatile LONG *)value, (LONG)replacement);
#elif defined(__GNUC__) || defined(__clang__)
    return __atomic_exchange_n(value, replacement, __ATOMIC_ACQ_REL);
#else
    sig_atomic_t previous = *value;
    *value = replacement;
    return previous;
#endif
}

static void executor_atomic_or(
        volatile sig_atomic_t *value,
        sig_atomic_t mask) {
#if defined(_WIN32)
    InterlockedOr((volatile LONG *)value, (LONG)mask);
#elif defined(__GNUC__) || defined(__clang__)
    (void)__atomic_fetch_or(value, mask, __ATOMIC_RELEASE);
#else
    *value |= mask;
#endif
}

static sig_atomic_t executor_mailbox_claim(void *owner) {
    rxvm_executor_mailbox *mailbox = (rxvm_executor_mailbox *)owner;
    sig_atomic_t active_generation;
    sig_atomic_t published_generation;
    sig_atomic_t events;

    if (!mailbox) return 0;
    active_generation = executor_atomic_load(&mailbox->active_generation);
    published_generation = executor_atomic_load(
            &mailbox->published_generation);
    if (!active_generation || published_generation != active_generation) {
        return 0;
    }
    events = executor_atomic_exchange(&mailbox->events, 0);
    if (events & (RXVM_EXECUTOR_EVENT_SHUTDOWN |
                  RXVM_EXECUTOR_EVENT_KILL)) {
        return rxsignal_mask(RXSIGNAL_KILL);
    }
    if (events & (RXVM_EXECUTOR_EVENT_DEADLINE |
                  RXVM_EXECUTOR_EVENT_CANCEL)) {
        return rxsignal_mask(RXSIGNAL_CANCEL);
    }
    return 0;
}

static sig_atomic_t executor_worker_next_generation(
        rxvm_executor_worker *worker) {
    if (worker->next_generation >= (sig_atomic_t)INT_MAX) {
        worker->next_generation = 1;
    } else {
        worker->next_generation++;
    }
    return worker->next_generation;
}

static void executor_mailbox_arm(
        rxvm_executor_worker *worker,
        rxvm_executor_request *request) {
    request->generation = executor_worker_next_generation(worker);
    executor_atomic_store(&worker->mailbox.events, 0);
    executor_atomic_store(&worker->mailbox.published_generation,
                          request->generation);
    executor_atomic_store(&worker->mailbox.active_generation,
                          request->generation);
}

static void executor_mailbox_disarm(rxvm_executor_worker *worker) {
    executor_atomic_store(&worker->mailbox.active_generation, 0);
    executor_atomic_store(&worker->mailbox.published_generation, 0);
    (void)executor_atomic_exchange(&worker->mailbox.events, 0);
}

static void executor_mailbox_publish(
        rxvm_executor_worker *worker,
        rxvm_executor_request *request,
        rxvm_executor_event event) {
    executor_atomic_store(&worker->mailbox.published_generation,
                          request->generation);
    executor_atomic_or(&worker->mailbox.events, (sig_atomic_t)event);
}

struct rxvm_executor {
    rxvm_runtime *runtime;
    const rxvm_program_generation *generation;
    char *provider_location;
    rxvm_executor_output_writer output_writer;
    void *output_userdata;
    rxvm_executor_main_thread_fn main_thread_executor;
    void *main_thread_userdata;
    rxvm_executor_worker *workers;
    size_t worker_count;
    size_t queue_capacity;
    rxvm_executor_statistics statistics;
    rxvm_executor_mutex statistics_mutex;
    rxvm_executor_mutex completion_mutex;
    rxvm_executor_condition completion_changed;
    uint64_t completion_generation;
    unsigned char statistics_mutex_initialized;
    unsigned char completion_sync_initialized;
    unsigned char owns_runtime;
    unsigned char native_doorbell;
    unsigned char compatibility_doorbell;
    volatile sig_atomic_t shutdown_requested;
};

static void executor_publish_terminal(
        rxvm_executor *executor,
        rxvm_executor_request *request) {
    executor_mutex_lock(&executor->completion_mutex);
    if (executor->completion_generation == UINT64_MAX) abort();
    executor->completion_generation++;
    request->completion_sequence = executor->completion_generation;
    executor_condition_broadcast(&executor->completion_changed);
    executor_mutex_unlock(&executor->completion_mutex);
}

static int executor_worker_ring(rxvm_executor_worker *worker) {
    if (worker->executor->compatibility_doorbell) return 1;
    if (!worker->executor->native_doorbell) return 0;
#if defined(__APPLE__) || defined(__linux__)
    return pthread_kill(worker->thread, SIGURG) == 0;
#elif defined(_WIN32)
    return rxvm_signal_thread_doorbell_e5_ring(worker->thread) == 0;
#else
    return 0;
#endif
}

static int request_state_is_terminal(rxvm_executor_request_state state) {
    return state == RXVM_EXECUTOR_REQUEST_COMPLETED ||
           state == RXVM_EXECUTOR_REQUEST_CANCELLED ||
           state == RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND ||
           state == RXVM_EXECUTOR_REQUEST_SETUP_FAILED ||
           state == RXVM_EXECUTOR_REQUEST_DEADLINE_EXCEEDED ||
           state == RXVM_EXECUTOR_REQUEST_KILLED ||
           state == RXVM_EXECUTOR_REQUEST_SHUTDOWN ||
           state == RXVM_EXECUTOR_REQUEST_EXECUTION_FAILED;
}

static void executor_request_promote_event(
        rxvm_executor_request *request,
        rxvm_executor_event event) {
    if (event > request->terminal_event) request->terminal_event = event;
}

static rxvm_executor_request_state executor_request_event_state(
        rxvm_executor_event event,
        rxvm_executor_request_state fallback) {
    if (event == RXVM_EXECUTOR_EVENT_SHUTDOWN) {
        return RXVM_EXECUTOR_REQUEST_SHUTDOWN;
    }
    if (event == RXVM_EXECUTOR_EVENT_KILL) {
        return RXVM_EXECUTOR_REQUEST_KILLED;
    }
    if (event == RXVM_EXECUTOR_EVENT_DEADLINE) {
        return RXVM_EXECUTOR_REQUEST_DEADLINE_EXCEEDED;
    }
    if (event == RXVM_EXECUTOR_EVENT_CANCEL) {
        return RXVM_EXECUTOR_REQUEST_CANCELLED;
    }
    return fallback;
}

static char *executor_copy_string(const char *source) {
    size_t length;
    char *copy;

    if (!source) source = "";
    length = strlen(source);
    if (length == SIZE_MAX) return 0;
    copy = (char *)malloc(length + 1u);
    if (!copy) return 0;
    memcpy(copy, source, length + 1u);
    return copy;
}

static void executor_request_storage_destroy(
        rxvm_executor_request *request) {
    int i;

    if (!request) return;
    for (i = 0; i < request->argc; i++) {
        free((void *)request->arguments[i].bytes);
    }
    free(request->arguments);
    free((void *)request->result.bytes);
    free(request->procedure);
    executor_condition_destroy(&request->changed);
    executor_mutex_destroy(&request->mutex);
    free(request);
}

static rxvm_executor_request *executor_request_create(
        rxvm_executor_worker *worker,
        const char *procedure,
        size_t argument_count,
        const rxvm_executor_register_image *arguments) {
    rxvm_executor_request *request;
    size_t i;

    request = (rxvm_executor_request *)calloc(1u, sizeof(*request));
    if (!request) return 0;
    if (!executor_mutex_init(&request->mutex)) {
        free(request);
        return 0;
    }
    if (!executor_condition_init(&request->changed)) {
        executor_mutex_destroy(&request->mutex);
        free(request);
        return 0;
    }
    request->procedure = executor_copy_string(procedure);
    if (!request->procedure) {
        executor_request_storage_destroy(request);
        return 0;
    }
    if (argument_count > 0u) {
        if (argument_count > SIZE_MAX / sizeof(*request->arguments)) {
            executor_request_storage_destroy(request);
            return 0;
        }
        request->arguments = (rxvm_executor_register_image *)calloc(
                argument_count, sizeof(*request->arguments));
        if (!request->arguments) {
            executor_request_storage_destroy(request);
            return 0;
        }
        for (i = 0u; i < argument_count; i++) {
            const rxvm_executor_register_image *source = &arguments[i];
            rxvm_executor_register_image *destination =
                    &request->arguments[i];
            destination->type = source->type;
            destination->integer = source->integer;
            if (source->type == RXVM_EXECUTOR_REGISTER_STRING ||
                source->type == RXVM_EXECUTOR_REGISTER_BINARY ||
                source->type == RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE) {
                unsigned char *copy;
                if ((!source->bytes && source->length) ||
                    source->length == SIZE_MAX) {
                    request->argc = (int)i;
                    executor_request_storage_destroy(request);
                    return 0;
                }
                copy = (unsigned char *)malloc(source->length + 1u);
                if (!copy) {
                    request->argc = (int)i;
                    executor_request_storage_destroy(request);
                    return 0;
                }
                if (source->length) {
                    memcpy(copy, source->bytes, source->length);
                }
                copy[source->length] = 0;
                destination->bytes = (const char *)copy;
                destination->length = source->length;
            } else if (source->type != RXVM_EXECUTOR_REGISTER_INTEGER &&
                       source->type != RXVM_EXECUTOR_REGISTER_NONE) {
                request->argc = (int)i;
                executor_request_storage_destroy(request);
                return 0;
            }
            request->argc = (int)(i + 1u);
        }
    }
    request->worker = worker;
    request->argc = (int)argument_count;
    request->affinity = worker->affinity;
    request->state = RXVM_EXECUTOR_REQUEST_QUEUED;
    request->expected_result = RXVM_EXECUTOR_REGISTER_INTEGER;
    return request;
}

static void executor_statistics_start(rxvm_executor *executor) {
    executor_mutex_lock(&executor->statistics_mutex);
    executor->statistics.running_requests++;
    if (executor->statistics.maximum_parallel_requests <
        executor->statistics.running_requests) {
        executor->statistics.maximum_parallel_requests =
                executor->statistics.running_requests;
    }
    executor_mutex_unlock(&executor->statistics_mutex);
}

static void executor_statistics_finish(
        rxvm_executor *executor,
        rxvm_executor_request_state state) {
    executor_mutex_lock(&executor->statistics_mutex);
    if (!executor->statistics.running_requests) abort();
    executor->statistics.running_requests--;
    if (state == RXVM_EXECUTOR_REQUEST_COMPLETED) {
        executor->statistics.completed_requests++;
    } else if (state == RXVM_EXECUTOR_REQUEST_CANCELLED) {
        executor->statistics.cancelled_requests++;
    } else if (state == RXVM_EXECUTOR_REQUEST_DEADLINE_EXCEEDED) {
        executor->statistics.deadline_requests++;
    } else if (state == RXVM_EXECUTOR_REQUEST_KILLED) {
        executor->statistics.killed_requests++;
    } else if (state == RXVM_EXECUTOR_REQUEST_SHUTDOWN) {
        executor->statistics.shutdown_requests++;
    } else {
        executor->statistics.failed_requests++;
    }
    executor_mutex_unlock(&executor->statistics_mutex);
}

static void executor_statistics_terminal_queued(
        rxvm_executor *executor,
        rxvm_executor_request_state state) {
    executor_mutex_lock(&executor->statistics_mutex);
    if (state == RXVM_EXECUTOR_REQUEST_CANCELLED) {
        executor->statistics.cancelled_requests++;
    } else if (state == RXVM_EXECUTOR_REQUEST_DEADLINE_EXCEEDED) {
        executor->statistics.deadline_requests++;
    } else if (state == RXVM_EXECUTOR_REQUEST_KILLED) {
        executor->statistics.killed_requests++;
    } else if (state == RXVM_EXECUTOR_REQUEST_SHUTDOWN) {
        executor->statistics.shutdown_requests++;
    } else {
        executor->statistics.failed_requests++;
    }
    executor_mutex_unlock(&executor->statistics_mutex);
}

static void executor_worker_quarantine(rxvm_executor_worker *worker) {
    executor_mutex_lock(&worker->mutex);
    if (!worker->quarantined) {
        worker->quarantined = 1u;
        executor_mutex_lock(&worker->executor->statistics_mutex);
        worker->executor->statistics.quarantined_workers++;
        if (worker->executor->statistics.maximum_quarantined_workers <
            worker->executor->statistics.quarantined_workers) {
            worker->executor->statistics.maximum_quarantined_workers =
                    worker->executor->statistics.quarantined_workers;
        }
        executor_mutex_unlock(&worker->executor->statistics_mutex);
    }
    executor_mutex_unlock(&worker->mutex);
}

static void executor_worker_unquarantine(rxvm_executor_worker *worker) {
    executor_mutex_lock(&worker->mutex);
    if (worker->quarantined) {
        worker->quarantined = 0u;
        executor_mutex_lock(&worker->executor->statistics_mutex);
        if (!worker->executor->statistics.quarantined_workers) abort();
        worker->executor->statistics.quarantined_workers--;
        executor_mutex_unlock(&worker->executor->statistics_mutex);
    }
    executor_mutex_unlock(&worker->mutex);
}

static void executor_request_complete(
        rxvm_executor_request *request,
        rxvm_executor_request_state state,
        rxvm_executor_register_image *result) {
    rxvm_executor *executor = request->worker->executor;

    executor_mutex_lock(&request->mutex);
    /* Disarm this request while cancellation is excluded by the same mutex.
     * A late post after rxvm_call() returned must never reach the next request
     * assigned to this persistent VM. */
    if (executor->native_doorbell) {
        rxvm_signal_thread_doorbell_e5_discard_current();
    }
    executor_mailbox_disarm(request->worker);
    if (executor_atomic_load(&executor->shutdown_requested)) {
        executor_request_promote_event(
                request, RXVM_EXECUTOR_EVENT_SHUTDOWN);
    }
    state = executor_request_event_state(request->terminal_event, state);
    executor_worker_unquarantine(request->worker);
    executor_statistics_finish(executor, state);
    if (state == RXVM_EXECUTOR_REQUEST_COMPLETED && result) {
        request->result = *result;
        memset(result, 0, sizeof(*result));
        if (request->result.type == RXVM_EXECUTOR_REGISTER_INTEGER) {
            request->procedure_result = (int)request->result.integer;
        }
    } else if (result) {
        free((void *)result->bytes);
        memset(result, 0, sizeof(*result));
    }
    request->state = state;
    request->worker = 0;
    executor_publish_terminal(executor, request);
    executor_condition_broadcast(&request->changed);
    executor_mutex_unlock(&request->mutex);
}

static rxvm_executor_request *executor_worker_pop(
        rxvm_executor_worker *worker) {
    rxvm_executor_request *request;

    request = worker->queue[worker->queue_head];
    worker->queue[worker->queue_head] = 0;
    worker->queue_head = (worker->queue_head + 1u) % worker->queue_capacity;
    worker->queue_count--;
    return request;
}

static int executor_task_result_type(
        const RxGraph *graph,
        const RxGraphCallableView *callable,
        rxvm_executor_register_type *type_out,
        char **encoder_symbol_out) {
    rx_callable_signature signature;
    const char *name;

    (void)graph;
    if (encoder_symbol_out) *encoder_symbol_out = 0;
    if (!callable || !type_out ||
        !rx_sig_parse_descriptor(callable->descriptor, &signature)) {
        return 0;
    }
    name = signature.return_type;
    if (strcmp(name, ".int") == 0 || strcmp(name, ".boolean") == 0) {
        *type_out = RXVM_EXECUTOR_REGISTER_INTEGER;
    } else if (strcmp(name, ".string") == 0) {
        *type_out = RXVM_EXECUTOR_REGISTER_STRING;
    } else if (strcmp(name, ".binary") == 0) {
        *type_out = RXVM_EXECUTOR_REGISTER_BINARY;
    } else if (strcmp(name, ".void") == 0) {
        *type_out = RXVM_EXECUTOR_REGISTER_NONE;
    } else {
        size_t length;
        size_t source;
        size_t target = 0u;
        char *symbol;

        if (!encoder_symbol_out || name[0] != '.') {
            rx_sig_free(&signature);
            return 0;
        }
        length = strlen(name);
        if (length > SIZE_MAX - strlen(".to_channel") - 1u) {
            rx_sig_free(&signature);
            return 0;
        }
        symbol = (char *)malloc(length + strlen(".to_channel") + 1u);
        if (!symbol) {
            rx_sig_free(&signature);
            return 0;
        }
        for (source = 1u; source < length; source++) {
            symbol[target++] = name[source];
            if (name[source] == '.' && source + 1u < length &&
                name[source + 1u] == '.') {
                source++;
            }
        }
        memcpy(symbol + target, ".to_channel",
               strlen(".to_channel") + 1u);
        *type_out = RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE;
        *encoder_symbol_out = symbol;
    }
    rx_sig_free(&signature);
    return 1;
}

static void executor_put_u64_le(unsigned char *bytes, uint64_t value) {
    size_t index;
    for (index = 0u; index < 8u; index++) {
        bytes[index] = (unsigned char)(value >> (index * 8u));
    }
}

static uint32_t executor_get_u32_le(const unsigned char *bytes) {
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8u) |
           ((uint32_t)bytes[2] << 16u) |
           ((uint32_t)bytes[3] << 24u);
}

static size_t executor_task_plan_cache_set(
        const unsigned char task_binding[RX_GRAPH_TASK_BINDING_SIZE],
        rxvm_executor_register_type requested_result) {
    uint32_t hash = executor_get_u32_le(task_binding + 8u) ^
                    executor_get_u32_le(task_binding + 12u) ^
                    executor_get_u32_le(task_binding + 44u) ^
                    executor_get_u32_le(task_binding + 76u) ^
                    ((uint32_t)task_binding[5] << 24u) ^
                    ((uint32_t)requested_result * UINT32_C(2654435761));
    return (size_t)(hash & (RXVM_TASK_PLAN_CACHE_SETS - 1u));
}

static const rxvm_executor_task_plan *executor_task_plan_cache_find(
        rxvm_executor_worker *worker,
        const unsigned char task_binding[RX_GRAPH_TASK_BINDING_SIZE],
        rxvm_executor_register_type requested_result) {
    size_t set;
    size_t way;

    set = executor_task_plan_cache_set(task_binding, requested_result);
    for (way = 0u; way < RXVM_TASK_PLAN_CACHE_WAYS; way++) {
        rxvm_executor_task_plan *plan = &worker->task_plans[set][way];
        if (plan->valid && plan->requested_result == requested_result &&
            memcmp(plan->task_binding, task_binding,
                   RX_GRAPH_TASK_BINDING_SIZE) == 0) {
            return plan;
        }
    }
    return 0;
}

static const rxvm_executor_task_plan *executor_task_plan_cache_install(
        rxvm_executor_worker *worker,
        const rxvm_executor_task_plan *resolved) {
    size_t set;
    size_t way;
    rxvm_executor_task_plan *slot;

    set = executor_task_plan_cache_set(resolved->task_binding,
                                       resolved->requested_result);
    way = worker->task_plan_next_way[set];
    if (way >= RXVM_TASK_PLAN_CACHE_WAYS) way = 0u;
    slot = &worker->task_plans[set][way];
    *slot = *resolved;
    slot->valid = 1u;
    worker->task_plan_next_way[set] =
            (unsigned char)((way + 1u) % RXVM_TASK_PLAN_CACHE_WAYS);
    return slot;
}

static rxvm_executor_request_state executor_resolve_task_plan(
        rxvm_executor_worker *worker,
        const rxvm_executor_request *request,
        rxvm_executor_task_plan *plan) {
    size_t binding_index;
    int inferred_result_seen = 0;

    memset(plan, 0, sizeof(*plan));
    plan->task_member = RX_GRAPH_NONE;
    memcpy(plan->task_binding, request->task_binding,
           RX_GRAPH_TASK_BINDING_SIZE);
    plan->requested_result = request->expected_result;
    plan->resolved_result = request->expected_result;

    for (binding_index = 0u;
         binding_index < worker->context->graph_binding_count;
         binding_index++) {
        rxvm_graph_binding *binding =
                worker->context->graph_bindings[binding_index];
        RxCallableId callable;
        RxCallableId auxiliary;
        unsigned int binding_kind;
        RxGraphCallableView view;
        proc_runtime *target;

        if (!binding) continue;
        if (!binding->task_graph_digest_valid) {
            if (!rx_graph_digest(binding->graph,
                                 binding->task_graph_digest)) {
                continue;
            }
            binding->task_graph_digest_valid = 1u;
        }
        if (!rx_graph_task_binding_validate_digest(
                    binding->graph, binding->task_graph_digest,
                    request->task_binding, &callable, &binding_kind)) {
            continue;
        }
        target = rxvm_bound_graph_callable(binding, callable);
        if (!target || !rx_graph_callable(binding->graph, callable, &view)) {
            continue;
        }
        if (request->expected_result == RXVM_EXECUTOR_REGISTER_NONE) {
            rxvm_executor_register_type inferred;
            char *encoder_symbol = 0;
            proc_runtime *result_encoder = 0;
            if (!executor_task_result_type(binding->graph, &view, &inferred,
                                           &encoder_symbol) ||
                (inferred_result_seen && inferred != plan->resolved_result)) {
                free(encoder_symbol);
                return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
            }
            if (encoder_symbol) {
                RxCallableId encoder_callable = rx_graph_find_callable(
                        binding->graph, encoder_symbol);
                result_encoder = encoder_callable == RX_GRAPH_NONE
                        ? 0 : rxvm_bound_graph_callable(
                                binding, encoder_callable);
                free(encoder_symbol);
                if (!result_encoder ||
                    (plan->result_encoder &&
                     plan->result_encoder != result_encoder)) {
                    return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
                }
                plan->result_encoder = result_encoder;
            }
            plan->resolved_result = inferred;
            inferred_result_seen = 1;
        }
        if (plan->procedure_name &&
            strcmp(plan->procedure_name, view.symbol) != 0) {
            return RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND;
        }
        if (plan->task_descriptor &&
            strcmp(plan->task_descriptor, view.descriptor) != 0) {
            return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
        }
        plan->procedure_name = view.symbol;
        plan->task_descriptor = view.descriptor;
        plan->procedure = target;
        if (!plan->task_graph) {
            plan->task_graph = binding->graph;
            plan->task_member = view.member;
            plan->task_owner_type = view.owner_type == RX_GRAPH_NONE
                    ? 0 : rx_graph_type_name(
                            binding->graph, view.owner_type);
        }
        if (plan->task_kind && plan->task_kind != binding_kind) {
            return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
        }
        plan->task_kind = binding_kind;
        if (binding_kind == 2u &&
            (request->task_binding[76] || request->task_binding[77] ||
             request->task_binding[78] || request->task_binding[79])) {
            proc_runtime *factory;
            auxiliary = executor_get_u32_le(
                    request->task_binding + 76u) - 1u;
            factory = rxvm_bound_graph_callable(binding, auxiliary);
            if (!factory ||
                (plan->receiver_factory &&
                 plan->receiver_factory != factory)) {
                return RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND;
            }
            plan->receiver_factory = factory;
        } else if (binding_kind == 3u) {
            proc_runtime *adapter;
            auxiliary = executor_get_u32_le(
                    request->task_binding + 76u) - 1u;
            adapter = rxvm_bound_graph_callable(binding, auxiliary);
            if (!adapter ||
                (plan->taskwork_run && plan->taskwork_run != adapter) ||
                !plan->task_descriptor) {
                return RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND;
            }
            plan->taskwork_run = adapter;
        }
    }
    if (!plan->procedure_name) {
        return RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND;
    }
    if (request->expected_result == RXVM_EXECUTOR_REGISTER_NONE &&
        !inferred_result_seen) {
        return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
    }
    plan->valid = 1u;
    return RXVM_EXECUTOR_REQUEST_COMPLETED;
}

static proc_runtime *executor_find_bound_callable(rxvm_context *context,
                                                  const char *symbol) {
    size_t binding_index;
    proc_runtime *procedure = 0;

    if (!context || !symbol) return 0;
    for (binding_index = 0u;
         binding_index < context->graph_binding_count;
         binding_index++) {
        rxvm_graph_binding *binding = context->graph_bindings[binding_index];
        RxCallableId callable;
        proc_runtime *candidate;

        if (!binding) continue;
        callable = rx_graph_find_callable(binding->graph, symbol);
        if (callable == RX_GRAPH_NONE) continue;
        candidate = rxvm_bound_graph_callable(binding, callable);
        if (!candidate) continue;
        if (procedure && procedure != candidate) return 0;
        procedure = candidate;
    }
    return procedure;
}

static int executor_run_external(rxvm_context *context,
                                 proc_runtime *procedure,
                                 int argc,
                                 value **arguments,
                                 value *return_value) {
    proc_runtime *saved_proc;
    int saved_argc;
    value **saved_args;
    value *saved_ret;
    char *dummy_argv[1];
    int run_status;

    if (!context || !procedure || argc < 0 || (argc && !arguments) ||
        !return_value) return -1;
    saved_proc = context->ext_proc;
    saved_argc = context->ext_argc;
    saved_args = context->ext_args;
    saved_ret = context->ext_ret;
    context->ext_proc = procedure;
    context->ext_argc = argc;
    context->ext_args = arguments;
    context->ext_ret = return_value;
    dummy_argv[0] = (char *)"rxvm_executor";
    run_status = rxvm_run_external_status(context, 0, dummy_argv);
    context->ext_proc = saved_proc;
    context->ext_argc = saved_argc;
    context->ext_args = saved_args;
    context->ext_ret = saved_ret;
    return run_status;
}

static int executor_task_type_is_channel_value(const char *type) {
    return type &&
           (strcmp(type, ".channelvalue") == 0 ||
            strcmp(type, ".concurrency..channelvalue") == 0 ||
            strcmp(type, "concurrency.channelvalue") == 0);
}

static int executor_task_type_is_primitive(const char *type) {
    return type &&
           (strcmp(type, ".int") == 0 ||
            strcmp(type, ".boolean") == 0 ||
            strcmp(type, ".string") == 0 ||
            strcmp(type, ".binary") == 0);
}

static char *executor_task_factory_symbol(const char *type,
                                          const char *owner_type) {
    static const char suffix[] = ".§factory.from_channel";
    const char *owner_separator;
    size_t length;
    size_t owner_prefix = 0u;
    size_t source;
    size_t target = 0u;
    char *symbol;

    if (!type || !*type) return 0;
    length = strlen(type);
    if (type[0] == '.' && !strchr(type + 1u, '.') && owner_type &&
        (owner_separator = strrchr(owner_type, '.')) != 0) {
        owner_prefix = (size_t)(owner_separator - owner_type) + 1u;
    }
    if (length > SIZE_MAX - owner_prefix - sizeof(suffix)) return 0;
    symbol = (char *)malloc(owner_prefix + length + sizeof(suffix));
    if (!symbol) return 0;
    if (owner_prefix) {
        memcpy(symbol, owner_type, owner_prefix);
        target = owner_prefix;
    }
    for (source = type[0] == '.' ? 1u : 0u; source < length; source++) {
        symbol[target++] = type[source];
        if (type[source] == '.' && source + 1u < length &&
            type[source + 1u] == '.') {
            source++;
        }
    }
    memcpy(symbol + target, suffix, sizeof(suffix));
    return symbol;
}

static proc_runtime *executor_find_bound_factory_for_type(
        rxvm_context *context,
        const char *type,
        const char *owner_type) {
    static const char suffix[] = ".§factory.from_channel";
    proc_runtime *factory = 0;
    char *symbol;
    const char *leaf;
    size_t leaf_length;
    size_t suffix_length = strlen(suffix);
    size_t binding_index;

    symbol = executor_task_factory_symbol(type, owner_type);
    if (symbol) factory = executor_find_bound_callable(context, symbol);
    if (factory) {
        free(symbol);
        return factory;
    }
    free(symbol);

    leaf = type ? strrchr(type, '.') : 0;
    leaf = leaf ? leaf + 1u : type;
    if (!leaf || !*leaf) return 0;
    leaf_length = strlen(leaf);
    for (binding_index = 0u;
         binding_index < context->graph_binding_count;
         binding_index++) {
        rxvm_graph_binding *binding = context->graph_bindings[binding_index];
        size_t callable_index;

        if (!binding) continue;
        for (callable_index = 0u;
             callable_index < binding->callable_count;
             callable_index++) {
            RxGraphCallableView view;
            proc_runtime *candidate;
            size_t symbol_length;
            size_t leaf_offset;

            if (!rx_graph_callable(binding->graph,
                                   (RxCallableId)callable_index, &view) ||
                !view.symbol) continue;
            symbol_length = strlen(view.symbol);
            if (symbol_length < leaf_length + suffix_length ||
                strcmp(view.symbol + symbol_length - suffix_length,
                       suffix) != 0) continue;
            leaf_offset = symbol_length - suffix_length - leaf_length;
            if (memcmp(view.symbol + leaf_offset, leaf, leaf_length) != 0 ||
                (leaf_offset && view.symbol[leaf_offset - 1u] != '.')) {
                continue;
            }
            candidate = rxvm_bound_graph_callable(
                    binding, (RxCallableId)callable_index);
            if (!candidate) continue;
            if (factory && factory != candidate) return 0;
            factory = candidate;
        }
    }
    return factory;
}

/* Materialize one sealed task argument against the target's exact formal
 * type.  Channel values stay encoded until the worker has selected and
 * validated the task plan, so object reconstruction cannot be redirected by
 * controller-provided type data.  Returns 1 on success, 0 for setup failure,
 * and -1 when a Rexx decoder/factory raised during execution. */
static int executor_materialize_task_argument(
        rxvm_context *context,
        const rxvm_executor_register_image *source,
        const char *expected_type,
        const char *owner_type,
        value *destination) {
    rxvm_executor_register_image decoded_image;
    proc_runtime *channel_decoder;
    proc_runtime *object_factory = 0;
    value *encoded = 0;
    value *decoded_value = 0;
    value *single_argument[1];
    int status = 0;

    if (!context || !source || !expected_type || !destination) return 0;
    memset(&decoded_image, 0, sizeof(decoded_image));

    if (source->type == RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE) {
        if (executor_task_type_is_primitive(expected_type)) {
            if (rxvm_channel_decode_task_value(
                        source->bytes, source->length, expected_type,
                        &decoded_image) != RXVM_CHANNEL_OK) {
                return 0;
            }
            if (decoded_image.type == RXVM_EXECUTOR_REGISTER_INTEGER) {
                set_int(destination, (rxinteger)decoded_image.integer);
                status = 1;
            } else if (decoded_image.type == RXVM_EXECUTOR_REGISTER_STRING) {
                status = set_string_validated(
                        destination, decoded_image.bytes,
                        decoded_image.length) == 0;
            } else if (decoded_image.type == RXVM_EXECUTOR_REGISTER_BINARY) {
                status = set_binary(destination, decoded_image.bytes,
                                    decoded_image.length) == 0;
            }
            free((void *)decoded_image.bytes);
            return status;
        }

        channel_decoder = executor_find_bound_callable(
                context,
                "concurrency.channelvalue_impl.§factory.from_encoded");
        encoded = value_f_in(context->worker.memory_worker);
        if (!channel_decoder || !encoded ||
            set_binary(encoded, source->bytes, source->length) != 0) {
            if (encoded) value_free(encoded);
            return 0;
        }
        single_argument[0] = encoded;
        if (executor_task_type_is_channel_value(expected_type)) {
            status = executor_run_external(
                    context, channel_decoder, 1,
                    single_argument, destination) == 0 ? 1 : -1;
            value_free(encoded);
            return status;
        }

        object_factory = executor_find_bound_factory_for_type(
                context, expected_type, owner_type);
        decoded_value = value_f_in(context->worker.memory_worker);
        if (!object_factory || !decoded_value) {
            if (decoded_value) value_free(decoded_value);
            value_free(encoded);
            return 0;
        }
        if (executor_run_external(context, channel_decoder, 1,
                                  single_argument, decoded_value) != 0) {
            value_free(decoded_value);
            value_free(encoded);
            return -1;
        }
        single_argument[0] = decoded_value;
        status = executor_run_external(
                context, object_factory, 1,
                single_argument, destination) == 0 ? 1 : -1;
        value_free(decoded_value);
        value_free(encoded);
        return status;
    }

    if (source->type == RXVM_EXECUTOR_REGISTER_INTEGER &&
        (strcmp(expected_type, ".int") == 0 ||
         strcmp(expected_type, ".boolean") == 0)) {
        set_int(destination, (rxinteger)source->integer);
        return 1;
    }
    if (source->type == RXVM_EXECUTOR_REGISTER_STRING &&
        strcmp(expected_type, ".string") == 0) {
        return set_string_validated(destination, source->bytes,
                                    source->length) == 0;
    }
    if (source->type == RXVM_EXECUTOR_REGISTER_BINARY &&
        strcmp(expected_type, ".binary") == 0) {
        return set_binary(destination, source->bytes,
                          source->length) == 0;
    }
    return 0;
}

static rxvm_executor_request_state executor_worker_call(
        rxvm_executor_worker *worker,
        rxvm_executor_request *request,
        rxvm_executor_register_image *result_out) {
    proc_runtime *procedure = 0;
    proc_runtime *receiver_factory = 0;
    proc_runtime *result_encoder = 0;
    proc_runtime *taskwork_run = 0;
    const char *procedure_name = request->procedure;
    const char *task_descriptor = 0;
    const RxGraph *task_graph = 0;
    RxMemberId task_member = RX_GRAPH_NONE;
    const char *task_owner_type = 0;
    rxvm_context *context = worker->context;
    rxvm_memory_worker *previous;
    value **arguments = 0;
    value *decoded_receiver = 0;
    value *taskwork_receiver = 0;
    value *task_context = 0;
    value *channel_value_result = 0;
    value *encoded_result = 0;
    value *return_value = 0;
    rxvm_executor_register_image *decoded_factory_arguments = 0;
    rx_callable_signature factory_signature;
    rx_callable_signature task_signature;
    int run_status;
    int index;
    int factory_signature_parsed = 0;
    int task_signature_parsed = 0;
    unsigned int task_kind = 0u;
    rxvm_executor_register_type expected_result = request->expected_result;

    memset(result_out, 0, sizeof(*result_out));

    if (request->uses_task_binding) {
        const rxvm_executor_task_plan *plan =
                executor_task_plan_cache_find(
                        worker, request->task_binding,
                        request->expected_result);
        rxvm_executor_task_plan resolved;

        if (!plan) {
            rxvm_executor_request_state resolution =
                    executor_resolve_task_plan(worker, request, &resolved);
            if (resolution != RXVM_EXECUTOR_REQUEST_COMPLETED) {
                return resolution;
            }
            plan = executor_task_plan_cache_install(worker, &resolved);
        }
        procedure_name = plan->procedure_name;
        procedure = plan->procedure;
        receiver_factory = plan->receiver_factory;
        result_encoder = plan->result_encoder;
        taskwork_run = plan->taskwork_run;
        task_descriptor = plan->task_descriptor;
        task_graph = plan->task_graph;
        task_member = plan->task_member;
        task_owner_type = plan->task_owner_type;
        task_kind = plan->task_kind;
        expected_result = plan->resolved_result;
    } else if (request->uses_callable_id) {
        size_t binding_index;
        procedure_name = 0;
        for (binding_index = 0u;
             binding_index < worker->context->graph_binding_count;
             binding_index++) {
            rxvm_graph_binding *binding =
                    worker->context->graph_bindings[binding_index];
            RxGraphCallableView view;
            proc_runtime *target;

            if (!binding || request->callable_id >= binding->callable_count) {
                continue;
            }
            target = rxvm_bound_graph_callable(
                    binding, (RxCallableId)request->callable_id);
            if (!target || !rx_graph_callable(
                    binding->graph, (RxCallableId)request->callable_id,
                    &view)) {
                continue;
            }
            if (procedure_name && strcmp(procedure_name, view.symbol) != 0) {
                return RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND;
            }
            procedure_name = view.symbol;
            procedure = target;
        }
        if (!procedure_name) {
            return RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND;
        }
    }

    if (!procedure && strcmp(procedure_name, "main") != 0 &&
        !src_node(context->exposed_proc_tree, (char *)procedure_name,
                  (size_t *)&procedure)) {
        return RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND;
    }

    if (!procedure) return RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND;
    if (task_kind == 3u) {
        size_t factory_index;

        if (!taskwork_run || !task_descriptor || request->factory_argc < 0 ||
            request->factory_argc > request->argc ||
            request->expected_result != RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE ||
            !rx_sig_parse_descriptor(task_descriptor, &factory_signature) ||
            factory_signature.arg_count != (size_t)request->factory_argc) {
            return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
        }
        factory_signature_parsed = 1;
        for (factory_index = 0u;
             factory_index < factory_signature.arg_count;
             factory_index++) {
            if (factory_signature.args[factory_index].is_ref ||
                factory_signature.args[factory_index].is_vararg) {
                rx_sig_free(&factory_signature);
                return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
            }
        }
    } else if (task_kind == 1u || task_kind == 2u) {
        size_t supplied_arguments = (size_t)request->argc;
        size_t parameter_index;
        size_t source_index;
        int channel_arguments = 0;

        if (task_kind == 2u && supplied_arguments == 0u) {
            return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
        }
        source_index = task_kind == 2u ? 1u : 0u;
        for (; source_index < (size_t)request->argc; source_index++) {
            if (request->arguments[source_index].type ==
                    RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE) {
                channel_arguments = 1;
                break;
            }
        }
        if (channel_arguments &&
            (!task_graph || task_member == RX_GRAPH_NONE)) {
            if (!task_descriptor ||
                !rx_sig_parse_descriptor(task_descriptor, &task_signature)) {
                return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
            }
            task_signature_parsed = 1;
            if (task_kind == 2u) supplied_arguments--;
            if (supplied_arguments > task_signature.arg_count) {
                rx_sig_free(&task_signature);
                return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
            }
            for (parameter_index = 0u;
                 parameter_index < supplied_arguments;
                 parameter_index++) {
                if (task_signature.args[parameter_index].is_ref ||
                    task_signature.args[parameter_index].is_vararg) {
                    rx_sig_free(&task_signature);
                    return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
                }
            }
        }
    }
    previous = rxvm_memory_enter(context->worker.memory_worker);
    if (task_kind == 3u && request->factory_argc) {
        decoded_factory_arguments =
                (rxvm_executor_register_image *)calloc(
                        (size_t)request->factory_argc,
                        sizeof(*decoded_factory_arguments));
        if (!decoded_factory_arguments) goto setup_failed;
        for (index = 0; index < request->factory_argc; index++) {
            const rxvm_executor_register_image *source =
                    &request->arguments[index];
            if (source->type != RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE ||
                rxvm_channel_decode_task_value(
                        source->bytes, source->length,
                        factory_signature.args[index].type,
                        &decoded_factory_arguments[index]) !=
                            RXVM_CHANNEL_OK) {
                goto setup_failed;
            }
        }
    }
    if (request->argc) {
        arguments = (value **)rxvm_memory_alloc_bytes(
                context->worker.memory_worker,
                sizeof(*arguments) * (size_t)request->argc);
        if (!arguments) goto setup_failed;
        memset(arguments, 0, sizeof(*arguments) * (size_t)request->argc);
    }
    for (index = 0; index < request->argc; index++) {
        const rxvm_executor_register_image *source =
                task_kind == 3u && index < request->factory_argc
                ? &decoded_factory_arguments[index]
                : &request->arguments[index];
        arguments[index] = value_f_in(context->worker.memory_worker);
        if (!arguments[index]) goto setup_failed;
        if ((task_kind == 1u || task_kind == 2u) &&
            source->type == RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE &&
            (task_kind != 2u || index > 0)) {
            size_t parameter_index = task_kind == 2u
                    ? (size_t)index - 1u : (size_t)index;
            const char *expected_type;
            RxGraphParamView parameter;
            if (task_graph && task_member != RX_GRAPH_NONE) {
                if (parameter_index > UINT32_MAX ||
                    !rx_graph_member_parameter(
                            task_graph, task_member,
                            (uint32_t)parameter_index, &parameter)) {
                    goto setup_failed;
                }
                expected_type = rx_graph_type_name(
                        task_graph, parameter.type);
            } else if (task_signature_parsed &&
                       parameter_index < task_signature.arg_count) {
                expected_type = task_signature.args[parameter_index].type;
            } else {
                goto setup_failed;
            }
            if (!expected_type) goto setup_failed;
            int materialized = executor_materialize_task_argument(
                    context, source, expected_type, task_owner_type,
                    arguments[index]);
            if (materialized < 0) goto execution_failed;
            if (!materialized) goto setup_failed;
            continue;
        }
        if (source->type == RXVM_EXECUTOR_REGISTER_INTEGER) {
            if (request->uses_task_binding) {
                set_int(arguments[index], (rxinteger)source->integer);
            } else {
                char number[64];
                int number_length = snprintf(
                        number, sizeof(number), "%" PRId64, source->integer);
                if (number_length < 0 ||
                    (size_t)number_length >= sizeof(number) ||
                    set_string_validated(arguments[index], number,
                                         (size_t)number_length) != 0) {
                    goto setup_failed;
                }
            }
        } else if (source->type == RXVM_EXECUTOR_REGISTER_STRING) {
            if (set_string_validated(arguments[index], source->bytes,
                                     source->length) != 0) goto setup_failed;
        } else if (source->type == RXVM_EXECUTOR_REGISTER_BINARY) {
            if (set_binary(arguments[index], source->bytes,
                           source->length) != 0) goto setup_failed;
        } else if (source->type == RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE) {
            proc_runtime *decoder = executor_find_bound_callable(
                    context,
                    "concurrency.channelvalue_impl.§factory.from_encoded");
            value *encoded = arguments[index];
            value *decoded = value_f_in(context->worker.memory_worker);
            value *single_argument[1];

            if (!decoder || !decoded ||
                set_binary(encoded, source->bytes, source->length) != 0) {
                if (decoded) value_free(decoded);
                goto setup_failed;
            }
            single_argument[0] = encoded;
            if (executor_run_external(context, decoder, 1,
                                      single_argument, decoded) != 0) {
                value_free(decoded);
                goto execution_failed;
            }
            value_free(encoded);
            arguments[index] = decoded;
        }
    }
    if (task_kind == 2u && receiver_factory) {
        proc_runtime *decoder;
        value *receiver;
        value *single_argument[1];

        if (request->argc < 1 || !receiver_factory ||
            request->arguments[0].type != RXVM_EXECUTOR_REGISTER_BINARY) {
            goto setup_failed;
        }
        decoder = executor_find_bound_callable(
                context,
                "concurrency.channelvalue_impl.§factory.from_encoded");
        decoded_receiver = value_f_in(context->worker.memory_worker);
        receiver = value_f_in(context->worker.memory_worker);
        if (!decoder || !decoded_receiver || !receiver) {
            if (receiver) value_free(receiver);
            goto setup_failed;
        }
        single_argument[0] = arguments[0];
        if (executor_run_external(context, decoder, 1, single_argument,
                                  decoded_receiver) != 0) {
            value_free(receiver);
            goto execution_failed;
        }
        single_argument[0] = decoded_receiver;
        if (executor_run_external(context, receiver_factory, 1,
                                  single_argument, receiver) != 0) {
            value_free(receiver);
            goto execution_failed;
        }
        value_free(arguments[0]);
        arguments[0] = receiver;
    }
    if (task_kind == 3u) {
        proc_runtime *context_factory;
        proc_runtime *encoder;
        value *context_arguments[3];
        value *run_arguments[3];
        value *encode_arguments[1];
        value *timeout_value;
        value *cancelled_value;
        value *trace_value;
        size_t result_length;
        unsigned char *copy;

        if (request->argc - request->factory_argc != 1) goto setup_failed;
        taskwork_receiver = value_f_in(context->worker.memory_worker);
        task_context = value_f_in(context->worker.memory_worker);
        return_value = value_f_in(context->worker.memory_worker);
        encoded_result = value_f_in(context->worker.memory_worker);
        timeout_value = value_f_in(context->worker.memory_worker);
        cancelled_value = value_f_in(context->worker.memory_worker);
        trace_value = value_f_in(context->worker.memory_worker);
        context_factory = executor_find_bound_callable(
                context, "concurrency.taskcontext_impl.§factory.new");
        encoder = executor_find_bound_callable(
                context, "concurrency.channelvalue_impl.encode");
        if (!taskwork_receiver || !task_context || !return_value ||
            !encoded_result || !timeout_value || !cancelled_value ||
            !trace_value || !context_factory || !encoder) {
            if (timeout_value) value_free(timeout_value);
            if (cancelled_value) value_free(cancelled_value);
            if (trace_value) value_free(trace_value);
            goto setup_failed;
        }
        set_int(timeout_value, -1);
        set_int(cancelled_value, 0);
        if (set_string_validated(trace_value, "", 0u) != 0) {
            value_free(timeout_value);
            value_free(cancelled_value);
            value_free(trace_value);
            goto setup_failed;
        }
        if (executor_run_external(context, procedure, request->factory_argc,
                                  arguments, taskwork_receiver) != 0) {
            value_free(timeout_value);
            value_free(cancelled_value);
            value_free(trace_value);
            goto execution_failed;
        }
        context_arguments[0] = timeout_value;
        context_arguments[1] = cancelled_value;
        context_arguments[2] = trace_value;
        if (executor_run_external(context, context_factory, 3,
                                  context_arguments, task_context) != 0) {
            value_free(timeout_value);
            value_free(cancelled_value);
            value_free(trace_value);
            goto execution_failed;
        }
        value_free(timeout_value);
        value_free(cancelled_value);
        value_free(trace_value);
        run_arguments[0] = taskwork_receiver;
        run_arguments[1] = arguments[request->factory_argc];
        run_arguments[2] = task_context;
        if (executor_run_external(context, taskwork_run, 3,
                                  run_arguments, return_value) != 0) {
            goto execution_failed;
        }
        encode_arguments[0] = return_value;
        if (executor_run_external(context, encoder, 1,
                                  encode_arguments, encoded_result) != 0) {
            goto execution_failed;
        }
        result_length = encoded_result->binary_length;
        if ((!encoded_result->binary_value && result_length) ||
            result_length == SIZE_MAX) goto setup_failed;
        copy = (unsigned char *)malloc(result_length + 1u);
        if (!copy) goto setup_failed;
        if (result_length) {
            memcpy(copy, encoded_result->binary_value, result_length);
        }
        copy[result_length] = 0;
        /* A taskwork result is encoded as a complete RXCV document.  The
         * channel completion boundary validates that document and extracts
         * its root node; CHANNEL_VALUE is reserved there for an already
         * extracted node frame. */
        result_out->type = RXVM_EXECUTOR_REGISTER_BINARY;
        result_out->bytes = (const char *)copy;
        result_out->length = result_length;
        goto completed;
    }
    return_value = value_f_in(context->worker.memory_worker);
    if (!return_value) goto setup_failed;

    run_status = executor_run_external(context, procedure, request->argc,
                                       arguments, return_value);

    /* Status is independent of every returned value's physical integer field,
     * including strings from native methods and full-width integer results. */
    if (run_status != 0) {
        goto execution_failed;
    }

    if (expected_result == RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE) {
        proc_runtime *encoder = executor_find_bound_callable(
                context, "concurrency.channelvalue_impl.encode");
        value *result_arguments[1];
        value *encode_arguments[1];
        size_t result_length;
        unsigned char *copy;

        channel_value_result = value_f_in(context->worker.memory_worker);
        encoded_result = value_f_in(context->worker.memory_worker);
        if (!result_encoder || !encoder || !channel_value_result ||
            !encoded_result) goto setup_failed;
        result_arguments[0] = return_value;
        if (executor_run_external(context, result_encoder, 1,
                                  result_arguments,
                                  channel_value_result) != 0) {
            goto execution_failed;
        }
        encode_arguments[0] = channel_value_result;
        if (executor_run_external(context, encoder, 1,
                                  encode_arguments, encoded_result) != 0) {
            goto execution_failed;
        }
        result_length = encoded_result->binary_length;
        if ((!encoded_result->binary_value && result_length) ||
            result_length == SIZE_MAX) goto setup_failed;
        copy = (unsigned char *)malloc(result_length + 1u);
        if (!copy) goto setup_failed;
        if (result_length) {
            memcpy(copy, encoded_result->binary_value, result_length);
        }
        copy[result_length] = 0;
        result_out->type = RXVM_EXECUTOR_REGISTER_BINARY;
        result_out->bytes = (const char *)copy;
        result_out->length = result_length;
        goto completed;
    }

    result_out->type = expected_result;
    if (expected_result == RXVM_EXECUTOR_REGISTER_INTEGER) {
        result_out->integer = (int64_t)return_value->int_value;
    } else if (expected_result == RXVM_EXECUTOR_REGISTER_STRING ||
               expected_result == RXVM_EXECUTOR_REGISTER_BINARY) {
        const void *source = expected_result ==
                RXVM_EXECUTOR_REGISTER_STRING
                ? (const void *)return_value->string_value
                : (const void *)return_value->binary_value;
        size_t length = expected_result ==
                RXVM_EXECUTOR_REGISTER_STRING
                ? (size_t)return_value->string_length
                : return_value->binary_length;
        int wrap_channel_value = request->uses_task_binding &&
                request->expected_result == RXVM_EXECUTOR_REGISTER_NONE;
        size_t prefix = wrap_channel_value ? 12u : 0u;
        unsigned char *copy;
        if (length > SIZE_MAX - prefix - 1u) goto setup_failed;
        copy = (unsigned char *)malloc(prefix + length + 1u);
        if (!copy) goto setup_failed;
        if (wrap_channel_value) {
            memset(copy, 0, prefix);
            copy[0] = expected_result == RXVM_EXECUTOR_REGISTER_STRING
                    ? 6u : 7u;
            executor_put_u64_le(copy + 4u, (uint64_t)length);
            result_out->type = RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE;
        }
        if (length) memcpy(copy + prefix, source, length);
        copy[prefix + length] = 0;
        result_out->bytes = (const char *)copy;
        result_out->length = prefix + length;
    }

completed:
    if (return_value) value_free(return_value);
    if (taskwork_receiver) value_free(taskwork_receiver);
    if (task_context) value_free(task_context);
    if (channel_value_result) value_free(channel_value_result);
    if (encoded_result) value_free(encoded_result);
    if (decoded_receiver) value_free(decoded_receiver);
    for (index = 0; index < request->argc; index++) {
        value_free(arguments[index]);
    }
    (void)rxvm_memory_release(arguments);
    if (decoded_factory_arguments) {
        for (index = 0; index < request->factory_argc; index++) {
            free((void *)decoded_factory_arguments[index].bytes);
        }
        free(decoded_factory_arguments);
    }
    if (factory_signature_parsed) rx_sig_free(&factory_signature);
    if (task_signature_parsed) rx_sig_free(&task_signature);
    rxvm_memory_leave(previous);
    return RXVM_EXECUTOR_REQUEST_COMPLETED;

execution_failed:
    free((void *)result_out->bytes);
    memset(result_out, 0, sizeof(*result_out));
    if (return_value) value_free(return_value);
    if (taskwork_receiver) value_free(taskwork_receiver);
    if (task_context) value_free(task_context);
    if (channel_value_result) value_free(channel_value_result);
    if (encoded_result) value_free(encoded_result);
    if (decoded_receiver) value_free(decoded_receiver);
    for (index = 0; index < request->argc; index++) {
        value_free(arguments[index]);
    }
    if (arguments) (void)rxvm_memory_release(arguments);
    if (decoded_factory_arguments) {
        for (index = 0; index < request->factory_argc; index++) {
            free((void *)decoded_factory_arguments[index].bytes);
        }
        free(decoded_factory_arguments);
    }
    if (factory_signature_parsed) rx_sig_free(&factory_signature);
    if (task_signature_parsed) rx_sig_free(&task_signature);
    rxvm_memory_leave(previous);
    return RXVM_EXECUTOR_REQUEST_EXECUTION_FAILED;

setup_failed:
    free((void *)result_out->bytes);
    memset(result_out, 0, sizeof(*result_out));
    if (return_value) value_free(return_value);
    if (taskwork_receiver) value_free(taskwork_receiver);
    if (task_context) value_free(task_context);
    if (channel_value_result) value_free(channel_value_result);
    if (encoded_result) value_free(encoded_result);
    if (decoded_receiver) value_free(decoded_receiver);
    for (index = 0; index < request->argc; index++) {
        if (arguments && arguments[index]) value_free(arguments[index]);
    }
    if (arguments) (void)rxvm_memory_release(arguments);
    if (decoded_factory_arguments) {
        for (index = 0; index < request->factory_argc; index++) {
            free((void *)decoded_factory_arguments[index].bytes);
        }
        free(decoded_factory_arguments);
    }
    if (factory_signature_parsed) rx_sig_free(&factory_signature);
    if (task_signature_parsed) rx_sig_free(&task_signature);
    rxvm_memory_leave(previous);
    return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
}

static void executor_worker_run(rxvm_executor_worker *worker) {
    rxvm_executor_request *request;
    rxvm_executor_request_state state;
    rxvm_executor_register_image result;

    if (worker->executor->native_doorbell &&
        rxvm_signal_thread_doorbell_e5_prepare_current() != 0) {
        worker->startup_result = RXVM_EXECUTOR_WORKER_START_FAILED;
    }
    worker->context = worker->startup_result == RXVM_EXECUTOR_OK
            ? rxvm_context_create_in_runtime(worker->executor->runtime) : 0;
    if (worker->context) {
        worker->context->provider_location = executor_copy_string(
                worker->executor->provider_location);
        if (!worker->context->provider_location) {
            worker->startup_result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        }
        worker->context->is_worker_context = 1u;
        worker->context->main_thread_executor =
                worker->executor->main_thread_executor;
        worker->context->main_thread_userdata =
                worker->executor->main_thread_userdata;
        worker->context->active.output_writer =
                worker->executor->output_writer;
        worker->context->active.output_userdata =
                worker->executor->output_userdata;
        worker->context->active.external_mailbox_owner = &worker->mailbox;
        worker->context->active.external_mailbox_claim =
                executor_mailbox_claim;
        if (worker->executor->compatibility_doorbell) {
            worker->context->active.compatibility_interrupts =
                    &worker->mailbox.events;
        }
    }
    if (!worker->context) {
        worker->startup_result = RXVM_EXECUTOR_WORKER_START_FAILED;
    } else if (worker->startup_result == RXVM_EXECUTOR_OK &&
               rxvm_program_generation_attach(
                       worker->context, worker->executor->generation) !=
                       RXVM_PROGRAM_OK) {
        worker->startup_result = RXVM_EXECUTOR_WORKER_START_FAILED;
    } else if (worker->startup_result == RXVM_EXECUTOR_OK &&
               (rxldmodp(worker->context) < 0 ||
                rxvm_link(worker->context) != 0)) {
        worker->startup_result =
                RXVM_EXECUTOR_PROVIDER_RESOLUTION_FAILED;
    } else if (worker->startup_result == RXVM_EXECUTOR_OK &&
               (rxvm_prepare(worker->context) != 0 ||
                rxvm_initialize(worker->context) != 0)) {
        worker->startup_result = RXVM_EXECUTOR_WORKER_START_FAILED;
    } else if (worker->startup_result == RXVM_EXECUTOR_OK) {
        worker->startup_result = RXVM_EXECUTOR_OK;
    }

    executor_mutex_lock(&worker->mutex);
    worker->startup_complete = 1u;
    executor_condition_broadcast(&worker->changed);
    executor_mutex_unlock(&worker->mutex);

    if (worker->startup_result == RXVM_EXECUTOR_OK) {
        for (;;) {
            executor_mutex_lock(&worker->mutex);
            while (!worker->queue_count && !worker->stopping) {
                executor_condition_wait(&worker->changed, &worker->mutex);
            }
            if (!worker->queue_count && worker->stopping) {
                executor_mutex_unlock(&worker->mutex);
                break;
            }
            request = executor_worker_pop(worker);
            executor_mutex_unlock(&worker->mutex);

            executor_mutex_lock(&request->mutex);
            if (executor_atomic_load(
                        &worker->executor->shutdown_requested)) {
                executor_request_promote_event(
                        request, RXVM_EXECUTOR_EVENT_SHUTDOWN);
            }
            if (request->terminal_event != RXVM_EXECUTOR_EVENT_NONE) {
                state = executor_request_event_state(
                        request->terminal_event,
                        RXVM_EXECUTOR_REQUEST_CANCELLED);
                executor_statistics_terminal_queued(
                        worker->executor, state);
                request->state = state;
                request->worker = 0;
                executor_publish_terminal(worker->executor, request);
                executor_condition_broadcast(&request->changed);
                executor_mutex_unlock(&request->mutex);
                continue;
            }
            executor_mailbox_arm(worker, request);
            if (executor_atomic_load(
                        &worker->executor->shutdown_requested)) {
                executor_request_promote_event(
                        request, RXVM_EXECUTOR_EVENT_SHUTDOWN);
                executor_mailbox_publish(
                        worker, request, RXVM_EXECUTOR_EVENT_SHUTDOWN);
            }
            request->state = RXVM_EXECUTOR_REQUEST_RUNNING;
            executor_condition_broadcast(&request->changed);
            executor_mutex_unlock(&request->mutex);

            executor_statistics_start(worker->executor);
            if (executor_atomic_load(
                        &worker->executor->shutdown_requested)) {
                executor_request_complete(
                        request, RXVM_EXECUTOR_REQUEST_SHUTDOWN, 0);
                continue;
            }
            memset(&result, 0, sizeof(result));
            state = executor_worker_call(worker, request, &result);
            executor_request_complete(request, state, &result);
        }
    }

    if (worker->context) {
        rxvm_destroy(worker->context);
        worker->context = 0;
    }
    if (worker->executor->native_doorbell) {
        rxvm_signal_thread_doorbell_e5_release_current();
    }
    executor_mutex_lock(&worker->mutex);
    worker->stopped = 1u;
    executor_condition_broadcast(&worker->changed);
    executor_mutex_unlock(&worker->mutex);
}

#if defined(_WIN32)
static unsigned __stdcall executor_worker_entry(void *argument) {
    executor_worker_run((rxvm_executor_worker *)argument);
    return 0u;
}
static int executor_thread_start(rxvm_executor_worker *worker) {
    uintptr_t thread = _beginthreadex(0, 0u, executor_worker_entry,
                                      worker, 0u, 0);
    if (!thread) return 0;
    worker->thread = (HANDLE)thread;
    return 1;
}
static void executor_thread_join(rxvm_executor_worker *worker) {
    if (WaitForSingleObject(worker->thread, INFINITE) != WAIT_OBJECT_0) abort();
    CloseHandle(worker->thread);
    worker->thread = 0;
}
#else
static void *executor_worker_entry(void *argument) {
    executor_worker_run((rxvm_executor_worker *)argument);
    return 0;
}
static int executor_thread_start(rxvm_executor_worker *worker) {
    pthread_attr_t attr;
    int rc;
    if (pthread_attr_init(&attr) != 0) return 0;
    /* Secondary threads default to 512 KiB on Darwin/iOS and 1 MiB on Android;
     * give worker VMs room for deep REXX recursion and PARSE/initializer calls. */
    (void)pthread_attr_setstacksize(&attr, (size_t)8u * 1024u * 1024u);
    rc = pthread_create(&worker->thread, &attr, executor_worker_entry, worker);
    pthread_attr_destroy(&attr);
    return rc == 0;
}
static void executor_thread_join(rxvm_executor_worker *worker) {
    if (pthread_join(worker->thread, 0) != 0) abort();
}
#endif

static int executor_worker_initialize(
        rxvm_executor_worker *worker,
        rxvm_executor *executor,
        size_t affinity,
        size_t queue_capacity) {
    memset(worker, 0, sizeof(*worker));
    worker->executor = executor;
    worker->affinity = affinity;
    worker->queue_capacity = queue_capacity;
    worker->queue = (rxvm_executor_request **)calloc(
            queue_capacity, sizeof(*worker->queue));
    if (!worker->queue) return 0;
    if (!executor_mutex_init(&worker->mutex)) {
        free(worker->queue);
        worker->queue = 0;
        return 0;
    }
    if (!executor_condition_init(&worker->changed)) {
        executor_mutex_destroy(&worker->mutex);
        free(worker->queue);
        worker->queue = 0;
        return 0;
    }
    worker->initialized = 1u;
    return 1;
}

static void executor_worker_storage_destroy(rxvm_executor_worker *worker) {
    if (!worker->initialized) return;
    if (worker->queue_count) abort();
    executor_condition_destroy(&worker->changed);
    executor_mutex_destroy(&worker->mutex);
    free(worker->queue);
    memset(worker, 0, sizeof(*worker));
}

static void executor_stop_and_join_workers(rxvm_executor *executor) {
    size_t i;

    for (i = 0u; i < executor->worker_count; i++) {
        rxvm_executor_worker *worker = &executor->workers[i];
        if (!worker->thread_started) continue;
        executor_mutex_lock(&worker->mutex);
        worker->stopping = 1u;
        executor_condition_broadcast(&worker->changed);
        executor_mutex_unlock(&worker->mutex);
    }
    for (i = 0u; i < executor->worker_count; i++) {
        rxvm_executor_worker *worker = &executor->workers[i];
        if (!worker->thread_started) continue;
        executor_thread_join(worker);
        worker->thread_started = 0u;
    }
}

static void executor_storage_destroy(rxvm_executor *executor) {
    size_t i;

    if (!executor) return;
    for (i = 0u; i < executor->worker_count; i++) {
        executor_worker_storage_destroy(&executor->workers[i]);
    }
    free(executor->workers);
    if (executor->statistics_mutex_initialized) {
        executor_mutex_destroy(&executor->statistics_mutex);
    }
    if (executor->completion_sync_initialized) {
        executor_condition_destroy(&executor->completion_changed);
        executor_mutex_destroy(&executor->completion_mutex);
    }
    free(executor->provider_location);
    free(executor);
}

rxvm_executor *rxvm_executor_create(
        const char *rxbin_path,
        size_t worker_count,
        size_t queue_capacity,
        rxvm_executor_result *result_out) {
    return rxvm_executor_create_with_provider_path(
            rxbin_path, 0, worker_count, queue_capacity, result_out);
}

rxvm_executor *rxvm_executor_create_with_provider_path(
        const char *rxbin_path,
        const char *provider_location,
        size_t worker_count,
        size_t queue_capacity,
        rxvm_executor_result *result_out) {
    rxvm_executor *executor = 0;
    rxvm_context *source = 0;
    rxvm_executor_result result = RXVM_EXECUTOR_INVALID;
    size_t runtime_leaks = 0u;
    size_t i;

    if (result_out) *result_out = RXVM_EXECUTOR_INVALID;
    if (!rxbin_path || !*rxbin_path || !worker_count || !queue_capacity ||
        worker_count > SIZE_MAX / sizeof(*executor->workers) ||
        queue_capacity > SIZE_MAX / sizeof(*executor->workers[0].queue)) {
        return 0;
    }
    executor = (rxvm_executor *)calloc(1u, sizeof(*executor));
    if (!executor) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    executor->provider_location = executor_copy_string(provider_location);
    if (!executor->provider_location) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    if (!executor_mutex_init(&executor->statistics_mutex)) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    executor->statistics_mutex_initialized = 1u;
    if (!executor_mutex_init(&executor->completion_mutex)) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    if (!executor_condition_init(&executor->completion_changed)) {
        executor_mutex_destroy(&executor->completion_mutex);
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    executor->completion_sync_initialized = 1u;
    {
        const char *doorbell = getenv("CREXX_VM_E5_DOORBELL");
        const char *force_sparse = getenv(
                "CREXX_VM_E5_FORCE_SPARSE_OWNER");
        if (force_sparse && strcmp(force_sparse, "1") == 0) {
            executor->compatibility_doorbell = 1u;
        }
#if defined(_WIN32)
        executor->native_doorbell = !executor->compatibility_doorbell &&
                doorbell &&
                strcmp(doorbell, "windows-special-apc") == 0;
#else
        executor->native_doorbell = !executor->compatibility_doorbell &&
                doorbell &&
                strcmp(doorbell, "posix") == 0;
#endif
    }
    if (executor->native_doorbell &&
        rxvm_signal_thread_doorbell_e5_install() != 0) {
#if defined(_WIN32)
        executor->native_doorbell = 0u;
        executor->compatibility_doorbell = 1u;
#else
        result = RXVM_EXECUTOR_DOORBELL_UNAVAILABLE;
        goto fail;
#endif
    }
    executor->worker_count = worker_count;
    executor->queue_capacity = queue_capacity;
    executor->statistics.worker_count = worker_count;
    executor->statistics.queue_capacity_per_worker = queue_capacity;
    executor->workers = (rxvm_executor_worker *)calloc(
            worker_count, sizeof(*executor->workers));
    if (!executor->workers) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    executor->runtime = rxvm_runtime_create();
    if (!executor->runtime) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    executor->owns_runtime = 1u;
    source = rxvm_context_create_in_runtime(executor->runtime);
    if (!source) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    if (rxvm_set_provider_path(source, provider_location) != 0 ||
        !rxvm_load_file(source, (char *)rxbin_path) ||
        rxvm_program_generation_seal(source, &executor->generation) !=
                RXVM_PROGRAM_OK ||
        rxldmodp(source) < 0 ||
        rxvm_link(source) != 0 || rxvm_prepare(source) != 0) {
        result = RXVM_EXECUTOR_PROGRAM_LOAD_FAILED;
        goto fail;
    }

    for (i = 0u; i < worker_count; i++) {
        rxvm_executor_worker *worker = &executor->workers[i];
        if (!executor_worker_initialize(worker, executor, i, queue_capacity)) {
            result = RXVM_EXECUTOR_OUT_OF_MEMORY;
            goto fail;
        }
        if (!executor_thread_start(worker)) {
            result = RXVM_EXECUTOR_WORKER_START_FAILED;
            goto fail;
        }
        worker->thread_started = 1u;
        executor_mutex_lock(&worker->mutex);
        while (!worker->startup_complete) {
            executor_condition_wait(&worker->changed, &worker->mutex);
        }
        result = worker->startup_result;
        executor_mutex_unlock(&worker->mutex);
        if (result != RXVM_EXECUTOR_OK) goto fail;
    }

    rxvm_destroy(source);
    source = 0;
    if (result_out) *result_out = RXVM_EXECUTOR_OK;
    return executor;

fail:
    if (executor) executor_stop_and_join_workers(executor);
    if (source) rxvm_destroy(source);
    if (executor && executor->runtime && executor->owns_runtime) {
        runtime_leaks = rxvm_runtime_destroy(executor->runtime);
        executor->runtime = 0;
        if (runtime_leaks) abort();
    }
    if (executor && executor->native_doorbell) {
        rxvm_signal_thread_doorbell_e5_uninstall();
        executor->native_doorbell = 0u;
    }
    executor_storage_destroy(executor);
    if (result_out) *result_out = result;
    return 0;
}

rxvm_executor *rxvm_executor_create_attached(
        rxvm_runtime *runtime,
        const rxvm_program_generation *generation,
        const char *provider_location,
        size_t worker_count,
        size_t queue_capacity,
        rxvm_executor_result *result_out) {
    return rxvm_executor_create_attached_with_output(
            runtime, generation, provider_location, 0, 0,
            worker_count, queue_capacity, result_out);
}

rxvm_executor *rxvm_executor_create_attached_with_output(
        rxvm_runtime *runtime,
        const rxvm_program_generation *generation,
        const char *provider_location,
        rxvm_executor_output_writer output_writer,
        void *output_userdata,
        size_t worker_count,
        size_t queue_capacity,
        rxvm_executor_result *result_out) {
    return rxvm_executor_create_attached_with_callbacks(
            runtime, generation, provider_location,
            output_writer, output_userdata, 0, 0,
            worker_count, queue_capacity, result_out);
}

rxvm_executor *rxvm_executor_create_attached_with_callbacks(
        rxvm_runtime *runtime,
        const rxvm_program_generation *generation,
        const char *provider_location,
        rxvm_executor_output_writer output_writer,
        void *output_userdata,
        rxvm_executor_main_thread_fn main_thread_executor,
        void *main_thread_userdata,
        size_t worker_count,
        size_t queue_capacity,
        rxvm_executor_result *result_out) {
    rxvm_executor *executor = 0;
    rxvm_executor_result result = RXVM_EXECUTOR_INVALID;
    size_t i;

    if (result_out) *result_out = RXVM_EXECUTOR_INVALID;
    if (!runtime || !generation || !worker_count || !queue_capacity ||
        worker_count > SIZE_MAX / sizeof(*executor->workers) ||
        queue_capacity > SIZE_MAX / sizeof(*executor->workers[0].queue)) {
        return 0;
    }
    /* The child can trigger legacy invoker rebinding while this thread waits
     * for startup. Park all nested VM executions, but never a live legacy C
     * callback or protected provider callback. Keep the boundary through join
     * on failure so a partially started child can finish its cold transition. */
    if (!rxpa_compatibility_suspend_thread()) {
        if (result_out) *result_out = RXVM_EXECUTOR_WORKER_START_FAILED;
        return 0;
    }
    executor = (rxvm_executor *)calloc(1u, sizeof(*executor));
    if (!executor) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    executor->provider_location = executor_copy_string(provider_location);
    if (!executor->provider_location) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    if (!executor_mutex_init(&executor->statistics_mutex)) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    executor->statistics_mutex_initialized = 1u;
    if (!executor_mutex_init(&executor->completion_mutex)) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    if (!executor_condition_init(&executor->completion_changed)) {
        executor_mutex_destroy(&executor->completion_mutex);
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }
    executor->completion_sync_initialized = 1u;
    {
        const char *doorbell = getenv("CREXX_VM_E5_DOORBELL");
        const char *force_sparse = getenv(
                "CREXX_VM_E5_FORCE_SPARSE_OWNER");
        if (force_sparse && strcmp(force_sparse, "1") == 0) {
            executor->compatibility_doorbell = 1u;
        }
#if defined(_WIN32)
        executor->native_doorbell = !executor->compatibility_doorbell &&
                doorbell &&
                strcmp(doorbell, "windows-special-apc") == 0;
#else
        executor->native_doorbell = !executor->compatibility_doorbell &&
                doorbell &&
                strcmp(doorbell, "posix") == 0;
#endif
        if (!executor->native_doorbell &&
            !executor->compatibility_doorbell) {
            /* Local channels require cooperative cancellation on every
             * supported host, including those without a native doorbell. */
            executor->compatibility_doorbell = 1u;
        }
    }
    if (executor->native_doorbell &&
        rxvm_signal_thread_doorbell_e5_install() != 0) {
#if defined(_WIN32)
        executor->native_doorbell = 0u;
        executor->compatibility_doorbell = 1u;
#else
        result = RXVM_EXECUTOR_DOORBELL_UNAVAILABLE;
        goto fail;
#endif
    }
    executor->runtime = runtime;
    executor->generation = generation;
    executor->output_writer = output_writer;
    executor->output_userdata = output_userdata;
    executor->main_thread_executor = main_thread_executor;
    executor->main_thread_userdata = main_thread_userdata;
    executor->worker_count = worker_count;
    executor->queue_capacity = queue_capacity;
    executor->statistics.worker_count = worker_count;
    executor->statistics.queue_capacity_per_worker = queue_capacity;
    executor->workers = (rxvm_executor_worker *)calloc(
            worker_count, sizeof(*executor->workers));
    if (!executor->workers) {
        result = RXVM_EXECUTOR_OUT_OF_MEMORY;
        goto fail;
    }

    for (i = 0u; i < worker_count; i++) {
        rxvm_executor_worker *worker = &executor->workers[i];
        if (!executor_worker_initialize(worker, executor, i, queue_capacity)) {
            result = RXVM_EXECUTOR_OUT_OF_MEMORY;
            goto fail;
        }
        if (!executor_thread_start(worker)) {
            result = RXVM_EXECUTOR_WORKER_START_FAILED;
            goto fail;
        }
        worker->thread_started = 1u;
        executor_mutex_lock(&worker->mutex);
        while (!worker->startup_complete) {
            executor_condition_wait(&worker->changed, &worker->mutex);
        }
        result = worker->startup_result;
        executor_mutex_unlock(&worker->mutex);
        if (result != RXVM_EXECUTOR_OK) goto fail;
    }

    rxpa_compatibility_resume_thread();
    if (result_out) *result_out = RXVM_EXECUTOR_OK;
    return executor;

fail:
    if (executor) executor_stop_and_join_workers(executor);
    if (executor && executor->native_doorbell) {
        rxvm_signal_thread_doorbell_e5_uninstall();
        executor->native_doorbell = 0u;
    }
    if (executor) executor->runtime = 0;
    executor_storage_destroy(executor);
    rxpa_compatibility_resume_thread();
    if (result_out) *result_out = result;
    return 0;
}

size_t rxvm_executor_destroy(rxvm_executor *executor) {
    size_t leaks = 0u;

    if (!executor) return 0u;
    executor_stop_and_join_workers(executor);
    if (executor->native_doorbell) {
        rxvm_signal_thread_doorbell_e5_uninstall();
        executor->native_doorbell = 0u;
    }
    if (executor->owns_runtime) {
        leaks = rxvm_runtime_destroy(executor->runtime);
    }
    executor->runtime = 0;
    executor_storage_destroy(executor);
    return leaks;
}

static rxvm_executor_result executor_submit_internal(
        rxvm_executor *executor,
        size_t worker_affinity,
        const char *procedure,
        size_t argument_count,
        const rxvm_executor_register_image *arguments,
        unsigned char uses_callable_id,
        uint64_t callable_id,
        const unsigned char *task_binding,
        size_t factory_argument_count,
        rxvm_executor_register_type expected_result,
        rxvm_executor_request **request_out) {
    rxvm_executor_worker *worker;
    rxvm_executor_request *request;
    size_t tail;
    size_t index;

    if (request_out) *request_out = 0;
    if (!executor || !request_out || !procedure || !*procedure ||
        argument_count > (size_t)INT_MAX ||
        factory_argument_count > argument_count ||
        (argument_count && !arguments) ||
        worker_affinity >= executor->worker_count ||
        expected_result < RXVM_EXECUTOR_REGISTER_NONE ||
        expected_result > RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE) {
        return RXVM_EXECUTOR_INVALID;
    }
    for (index = 0u; index < argument_count; index++) {
        const rxvm_executor_register_image *argument = &arguments[index];
        if (argument->type < RXVM_EXECUTOR_REGISTER_NONE ||
            argument->type > RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE ||
            ((argument->type == RXVM_EXECUTOR_REGISTER_STRING ||
              argument->type == RXVM_EXECUTOR_REGISTER_BINARY ||
              argument->type == RXVM_EXECUTOR_REGISTER_CHANNEL_VALUE) &&
             ((!argument->bytes && argument->length) ||
              argument->length == SIZE_MAX)) ||
            (argument->type == RXVM_EXECUTOR_REGISTER_STRING &&
             argument->length &&
             memchr(argument->bytes, 0, argument->length))) {
            return RXVM_EXECUTOR_INVALID;
        }
    }
    worker = &executor->workers[worker_affinity];
    request = executor_request_create(
            worker, procedure, argument_count, arguments);
    if (!request) return RXVM_EXECUTOR_OUT_OF_MEMORY;
    request->uses_callable_id = uses_callable_id;
    request->callable_id = callable_id;
    request->factory_argc = (int)factory_argument_count;
    request->uses_task_binding = task_binding != 0;
    if (task_binding) {
        memcpy(request->task_binding,
               task_binding,
               RX_GRAPH_TASK_BINDING_SIZE);
    }
    request->expected_result = expected_result;

    executor_mutex_lock(&worker->mutex);
    if (worker->stopping ||
        executor_atomic_load(&executor->shutdown_requested)) {
        executor_mutex_unlock(&worker->mutex);
        executor_request_storage_destroy(request);
        return RXVM_EXECUTOR_STOPPING;
    }
    if (worker->queue_count == worker->queue_capacity) {
        executor_mutex_unlock(&worker->mutex);
        executor_mutex_lock(&executor->statistics_mutex);
        executor->statistics.rejected_full_requests++;
        executor_mutex_unlock(&executor->statistics_mutex);
        executor_request_storage_destroy(request);
        return RXVM_EXECUTOR_QUEUE_FULL;
    }
    tail = (worker->queue_head + worker->queue_count) % worker->queue_capacity;
    worker->queue[tail] = request;
    worker->queue_count++;
    executor_mutex_lock(&executor->statistics_mutex);
    executor->statistics.accepted_requests++;
    executor_mutex_unlock(&executor->statistics_mutex);
    executor_condition_broadcast(&worker->changed);
    executor_mutex_unlock(&worker->mutex);
    *request_out = request;
    return RXVM_EXECUTOR_OK;
}

rxvm_executor_result rxvm_executor_submit(
        rxvm_executor *executor,
        size_t worker_affinity,
        const char *procedure,
        int argc,
        const char *const *argv,
        rxvm_executor_request **request_out) {
    rxvm_executor_register_image *arguments = 0;
    rxvm_executor_result result;
    int index;
    if (request_out) *request_out = 0;
    if (argc < 0 || (argc && !argv) ||
        (size_t)argc > SIZE_MAX / sizeof(*arguments)) {
        return RXVM_EXECUTOR_INVALID;
    }
    if (argc) {
        arguments = (rxvm_executor_register_image *)calloc(
                (size_t)argc, sizeof(*arguments));
        if (!arguments) return RXVM_EXECUTOR_OUT_OF_MEMORY;
    }
    for (index = 0; index < argc; index++) {
        arguments[index].type = RXVM_EXECUTOR_REGISTER_STRING;
        arguments[index].bytes = argv[index] ? argv[index] : "";
        arguments[index].length = strlen(arguments[index].bytes);
    }
    result = executor_submit_internal(
            executor, worker_affinity, procedure, (size_t)argc, arguments,
            0u, 0u, 0, 0u, RXVM_EXECUTOR_REGISTER_INTEGER, request_out);
    free(arguments);
    return result;
}

static rxvm_executor_result executor_submit_registers_internal(
        rxvm_executor *executor,
        size_t worker_affinity,
        const char *procedure,
        unsigned char uses_callable_id,
        uint64_t callable_id,
        const unsigned char *task_binding,
        size_t factory_argument_count,
        size_t argument_count,
        const rxvm_executor_register_image *arguments,
        rxvm_executor_register_type expected_result,
        rxvm_executor_request **request_out) {
    return executor_submit_internal(
            executor, worker_affinity, procedure, argument_count, arguments,
            uses_callable_id, callable_id, task_binding,
            factory_argument_count,
            expected_result, request_out);
}

rxvm_executor_result rxvm_executor_submit_registers(
        rxvm_executor *executor,
        size_t worker_affinity,
        const char *procedure,
        size_t argument_count,
        const rxvm_executor_register_image *arguments,
        rxvm_executor_request **request_out) {
    return executor_submit_registers_internal(
            executor, worker_affinity, procedure, 0u, 0u, 0, 0u,
            argument_count, arguments, RXVM_EXECUTOR_REGISTER_INTEGER,
            request_out);
}

rxvm_executor_result rxvm_executor_submit_callable_registers(
        rxvm_executor *executor,
        size_t worker_affinity,
        uint64_t callable_id,
        size_t argument_count,
        const rxvm_executor_register_image *arguments,
        rxvm_executor_request **request_out) {
    if (callable_id > UINT32_MAX) {
        if (request_out) *request_out = 0;
        return RXVM_EXECUTOR_INVALID;
    }
    return executor_submit_registers_internal(
            executor, worker_affinity, "@semantic-callable", 1u,
            callable_id, 0, 0u, argument_count, arguments,
            RXVM_EXECUTOR_REGISTER_INTEGER, request_out);
}

rxvm_executor_result rxvm_executor_submit_callable_registers_result(
        rxvm_executor *executor,
        size_t worker_affinity,
        uint64_t callable_id,
        size_t argument_count,
        const rxvm_executor_register_image *arguments,
        rxvm_executor_register_type expected_result,
        rxvm_executor_request **request_out) {
    if (callable_id > UINT32_MAX) {
        if (request_out) *request_out = 0;
        return RXVM_EXECUTOR_INVALID;
    }
    return executor_submit_registers_internal(
            executor, worker_affinity, "@semantic-callable", 1u,
            callable_id, 0, 0u, argument_count, arguments, expected_result,
            request_out);
}

rxvm_executor_result rxvm_executor_submit_task_binding_registers_result(
        rxvm_executor *executor,
        size_t worker_affinity,
        const unsigned char task_binding[RX_GRAPH_TASK_BINDING_SIZE],
        size_t factory_argument_count,
        const rxvm_executor_register_image *factory_arguments,
        size_t argument_count,
        const rxvm_executor_register_image *arguments,
        rxvm_executor_register_type expected_result,
        rxvm_executor_request **request_out) {
    rxvm_executor_register_image *combined = 0;
    rxvm_executor_result result;
    size_t total;

    if (!task_binding || memcmp(task_binding, "RXTB", 4u) != 0 ||
        (factory_argument_count && !factory_arguments) ||
        (argument_count && !arguments) ||
        factory_argument_count > SIZE_MAX - argument_count) {
        if (request_out) *request_out = 0;
        return RXVM_EXECUTOR_INVALID;
    }
    total = factory_argument_count + argument_count;
    if (total) {
        if (total > SIZE_MAX / sizeof(*combined)) {
            if (request_out) *request_out = 0;
            return RXVM_EXECUTOR_INVALID;
        }
        combined = (rxvm_executor_register_image *)malloc(
                total * sizeof(*combined));
        if (!combined) {
            if (request_out) *request_out = 0;
            return RXVM_EXECUTOR_OUT_OF_MEMORY;
        }
        if (factory_argument_count) {
            memcpy(combined, factory_arguments,
                   factory_argument_count * sizeof(*combined));
        }
        if (argument_count) {
            memcpy(combined + factory_argument_count, arguments,
                   argument_count * sizeof(*combined));
        }
    }
    result = executor_submit_registers_internal(
            executor, worker_affinity, "@sealed-task", 0u, 0u,
            task_binding, factory_argument_count, total, combined,
            expected_result,
            request_out);
    free(combined);
    return result;
}

static rxvm_executor_result executor_request_event(
        rxvm_executor_request *request,
        rxvm_executor_event event) {
    rxvm_executor_worker *worker;
    rxvm_executor_event previous_event;
    size_t i;

    if (!request) return RXVM_EXECUTOR_INVALID;
    executor_mutex_lock(&request->mutex);
    if (request_state_is_terminal(request->state)) {
        executor_mutex_unlock(&request->mutex);
        return RXVM_EXECUTOR_ALREADY_TERMINAL;
    }
    worker = request->worker;
    if (!worker) {
        executor_mutex_unlock(&request->mutex);
        return RXVM_EXECUTOR_INVALID;
    }
    previous_event = request->terminal_event;
    executor_request_promote_event(request, event);
    executor_mutex_lock(&worker->mutex);
    for (i = 0u; i < worker->queue_count; i++) {
        size_t index = (worker->queue_head + i) % worker->queue_capacity;
        if (worker->queue[index] == request) {
            size_t move;
            for (move = i; move + 1u < worker->queue_count; move++) {
                size_t from = (worker->queue_head + move + 1u) %
                              worker->queue_capacity;
                size_t to = (worker->queue_head + move) %
                            worker->queue_capacity;
                worker->queue[to] = worker->queue[from];
            }
            worker->queue[(worker->queue_head + worker->queue_count - 1u) %
                          worker->queue_capacity] = 0;
            worker->queue_count--;
            request->state = executor_request_event_state(
                    request->terminal_event,
                    RXVM_EXECUTOR_REQUEST_CANCELLED);
            executor_statistics_terminal_queued(
                    worker->executor, request->state);
            request->worker = 0;
            executor_publish_terminal(worker->executor, request);
            executor_condition_broadcast(&request->changed);
            executor_mutex_unlock(&worker->mutex);
            executor_mutex_unlock(&request->mutex);
            return RXVM_EXECUTOR_OK;
        }
    }
    executor_mutex_unlock(&worker->mutex);
    if (request->state == RXVM_EXECUTOR_REQUEST_RUNNING) {
        /* The request mutex is the arm/disarm authority. While it is held,
         * completion cannot retire this request and reuse the VM. */
        executor_mailbox_publish(worker, request, event);
        if (event == RXVM_EXECUTOR_EVENT_DEADLINE ||
            event == RXVM_EXECUTOR_EVENT_KILL ||
            event == RXVM_EXECUTOR_EVENT_SHUTDOWN) {
            executor_worker_quarantine(worker);
        }
        if (!executor_worker_ring(worker)) {
            request->terminal_event = previous_event;
            (void)executor_atomic_exchange(&worker->mailbox.events, 0);
            if (event == RXVM_EXECUTOR_EVENT_DEADLINE ||
                event == RXVM_EXECUTOR_EVENT_KILL ||
                event == RXVM_EXECUTOR_EVENT_SHUTDOWN) {
                int previous_quarantine =
                        previous_event == RXVM_EXECUTOR_EVENT_DEADLINE ||
                        previous_event == RXVM_EXECUTOR_EVENT_KILL ||
                        previous_event == RXVM_EXECUTOR_EVENT_SHUTDOWN;
                if (!previous_quarantine) {
                    executor_worker_unquarantine(worker);
                }
            }
            if (previous_event != RXVM_EXECUTOR_EVENT_NONE) {
                executor_mailbox_publish(
                        worker, request, previous_event);
            }
            executor_mutex_unlock(&request->mutex);
            return RXVM_EXECUTOR_INVALID;
        }
    }
    executor_mutex_unlock(&request->mutex);
    return RXVM_EXECUTOR_OK;
}

rxvm_executor_result rxvm_executor_cancel(
        rxvm_executor_request *request) {
    return executor_request_event(request, RXVM_EXECUTOR_EVENT_CANCEL);
}

rxvm_executor_result rxvm_executor_kill(
        rxvm_executor_request *request) {
    return executor_request_event(request, RXVM_EXECUTOR_EVENT_KILL);
}

rxvm_executor_result rxvm_executor_expire(
        rxvm_executor_request *request) {
    return executor_request_event(request, RXVM_EXECUTOR_EVENT_DEADLINE);
}

rxvm_executor_result rxvm_executor_shutdown(rxvm_executor *executor) {
    rxvm_executor_result result = RXVM_EXECUTOR_OK;
    size_t i;

    if (!executor) return RXVM_EXECUTOR_INVALID;
    if (executor_atomic_exchange(&executor->shutdown_requested, 1)) {
        return RXVM_EXECUTOR_OK;
    }
    for (i = 0u; i < executor->worker_count; i++) {
        rxvm_executor_worker *worker = &executor->workers[i];
        sig_atomic_t generation;

        if (!worker->thread_started) continue;
        executor_mutex_lock(&worker->mutex);
        worker->stopping = 1u;
        executor_condition_broadcast(&worker->changed);
        executor_mutex_unlock(&worker->mutex);

        generation = executor_atomic_load(
                &worker->mailbox.active_generation);
        if (!generation) continue;
        executor_atomic_store(&worker->mailbox.published_generation,
                              generation);
        executor_atomic_or(&worker->mailbox.events,
                           RXVM_EXECUTOR_EVENT_SHUTDOWN);
        executor_worker_quarantine(worker);
        if (executor_atomic_load(&worker->mailbox.active_generation) !=
                generation) {
            executor_worker_unquarantine(worker);
            continue;
        }
        if (!executor_worker_ring(worker)) result = RXVM_EXECUTOR_INVALID;
    }
    return result;
}

rxvm_executor_request_state rxvm_executor_request_wait(
        rxvm_executor_request *request,
        int *procedure_result_out) {
    rxvm_executor_request_state state;

    if (!request) return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
    executor_mutex_lock(&request->mutex);
    while (!request_state_is_terminal(request->state)) {
        executor_condition_wait(&request->changed, &request->mutex);
    }
    state = request->state;
    if (procedure_result_out) *procedure_result_out = request->procedure_result;
    executor_mutex_unlock(&request->mutex);
    return state;
}

rxvm_executor_request_state rxvm_executor_request_wait_completion(
        rxvm_executor_request *request,
        rxvm_executor_completion *completion_out) {
    rxvm_executor_request_state state = rxvm_executor_request_wait(
            request, 0);

    if (completion_out) {
        memset(completion_out, 0, sizeof(*completion_out));
        completion_out->state = state;
        if (state == RXVM_EXECUTOR_REQUEST_COMPLETED) {
            completion_out->result = request->result;
        }
    }
    return state;
}

rxvm_executor_request_state rxvm_executor_request_wait_started(
        rxvm_executor_request *request) {
    rxvm_executor_request_state state;

    if (!request) return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
    executor_mutex_lock(&request->mutex);
    while (request->state == RXVM_EXECUTOR_REQUEST_QUEUED) {
        executor_condition_wait(&request->changed, &request->mutex);
    }
    state = request->state;
    executor_mutex_unlock(&request->mutex);
    return state;
}

rxvm_executor_request_state rxvm_executor_request_state_get(
        rxvm_executor_request *request) {
    rxvm_executor_request_state state;

    if (!request) return RXVM_EXECUTOR_REQUEST_SETUP_FAILED;
    executor_mutex_lock(&request->mutex);
    state = request->state;
    executor_mutex_unlock(&request->mutex);
    return state;
}

int rxvm_executor_request_completion_snapshot(
        rxvm_executor_request *request,
        rxvm_executor_completion *completion_out,
        uint64_t *completion_sequence_out) {
    int terminal;

    if (completion_out) memset(completion_out, 0, sizeof(*completion_out));
    if (completion_sequence_out) *completion_sequence_out = 0u;
    if (!request) return 0;
    executor_mutex_lock(&request->mutex);
    terminal = request_state_is_terminal(request->state);
    if (terminal) {
        if (completion_out) {
            completion_out->state = request->state;
            if (request->state == RXVM_EXECUTOR_REQUEST_COMPLETED) {
                completion_out->result = request->result;
            }
        }
        if (completion_sequence_out) {
            *completion_sequence_out = request->completion_sequence;
        }
    }
    executor_mutex_unlock(&request->mutex);
    return terminal;
}

uint64_t rxvm_executor_completion_generation_get(
        rxvm_executor *executor) {
    uint64_t generation;

    if (!executor) return 0u;
    executor_mutex_lock(&executor->completion_mutex);
    generation = executor->completion_generation;
    executor_mutex_unlock(&executor->completion_mutex);
    return generation;
}

int rxvm_executor_completion_generation_wait(
        rxvm_executor *executor,
        uint64_t observed_generation,
        int64_t wait_microseconds,
        uint64_t *generation_out) {
    uint64_t deadline = 0u;
    int result = 1;

    if (generation_out) *generation_out = observed_generation;
    if (!executor || wait_microseconds < -1) return -1;
    if (wait_microseconds > 0) {
        uint64_t now = executor_monotonic_microseconds();
        uint64_t duration = (uint64_t)wait_microseconds;
        deadline = duration > UINT64_MAX - now ? UINT64_MAX : now + duration;
    }
    executor_mutex_lock(&executor->completion_mutex);
    while (executor->completion_generation == observed_generation) {
        if (wait_microseconds == 0) {
            result = 0;
            break;
        }
        if (wait_microseconds < 0) {
            executor_condition_wait(&executor->completion_changed,
                                    &executor->completion_mutex);
        } else {
            uint64_t now = executor_monotonic_microseconds();
            int64_t remaining;
            if (now >= deadline) {
                result = 0;
                break;
            }
            remaining = deadline - now > (uint64_t)INT64_MAX
                    ? INT64_MAX : (int64_t)(deadline - now);
            if (!executor_condition_wait_for(
                    &executor->completion_changed,
                    &executor->completion_mutex, remaining) &&
                executor->completion_generation == observed_generation) {
                result = 0;
                break;
            }
        }
    }
    if (generation_out) {
        *generation_out = executor->completion_generation;
    }
    executor_mutex_unlock(&executor->completion_mutex);
    return result;
}

size_t rxvm_executor_request_affinity(
        const rxvm_executor_request *request) {
    return request ? request->affinity : SIZE_MAX;
}

rxvm_executor_result rxvm_executor_request_destroy(
        rxvm_executor_request *request) {
    rxvm_executor_request_state state;

    if (!request) return RXVM_EXECUTOR_INVALID;
    executor_mutex_lock(&request->mutex);
    state = request->state;
    executor_mutex_unlock(&request->mutex);
    if (!request_state_is_terminal(state)) return RXVM_EXECUTOR_INVALID;
    executor_request_storage_destroy(request);
    return RXVM_EXECUTOR_OK;
}

void rxvm_executor_statistics_get(
        rxvm_executor *executor,
        rxvm_executor_statistics *statistics_out) {
    if (!executor || !statistics_out) return;
    executor_mutex_lock(&executor->statistics_mutex);
    *statistics_out = executor->statistics;
    executor_mutex_unlock(&executor->statistics_mutex);
}

size_t rxvm_executor_task_plan_cache_entry_count(
        const rxvm_executor *executor,
        size_t worker_affinity) {
    const rxvm_executor_worker *worker;
    size_t set;
    size_t way;
    size_t count = 0u;

    if (!executor || worker_affinity >= executor->worker_count) return 0u;
    worker = &executor->workers[worker_affinity];
    for (set = 0u; set < RXVM_TASK_PLAN_CACHE_SETS; set++) {
        for (way = 0u; way < RXVM_TASK_PLAN_CACHE_WAYS; way++) {
            if (worker->task_plans[set][way].valid) count++;
        }
    }
    return count;
}

const char *rxvm_executor_doorbell_backend_name(
        const rxvm_executor *executor) {
    if (!executor) return "none";
    if (executor->native_doorbell) return "native";
    if (executor->compatibility_doorbell) return "sparse-owner";
    return "none";
}

const char *rxvm_executor_result_name(rxvm_executor_result result) {
    switch (result) {
        case RXVM_EXECUTOR_OK: return "ok";
        case RXVM_EXECUTOR_INVALID: return "invalid";
        case RXVM_EXECUTOR_OUT_OF_MEMORY: return "out-of-memory";
        case RXVM_EXECUTOR_PROGRAM_LOAD_FAILED: return "program-load-failed";
        case RXVM_EXECUTOR_WORKER_START_FAILED: return "worker-start-failed";
        case RXVM_EXECUTOR_QUEUE_FULL: return "queue-full";
        case RXVM_EXECUTOR_STOPPING: return "stopping";
        case RXVM_EXECUTOR_ALREADY_TERMINAL: return "already-terminal";
        case RXVM_EXECUTOR_DOORBELL_UNAVAILABLE: return "doorbell-unavailable";
        case RXVM_EXECUTOR_PROVIDER_RESOLUTION_FAILED:
            return "provider-resolution-failed";
        default: return "unknown";
    }
}

const char *rxvm_executor_request_state_name(
        rxvm_executor_request_state state) {
    switch (state) {
        case RXVM_EXECUTOR_REQUEST_QUEUED: return "queued";
        case RXVM_EXECUTOR_REQUEST_RUNNING: return "running";
        case RXVM_EXECUTOR_REQUEST_COMPLETED: return "completed";
        case RXVM_EXECUTOR_REQUEST_CANCELLED: return "cancelled";
        case RXVM_EXECUTOR_REQUEST_PROCEDURE_NOT_FOUND:
            return "procedure-not-found";
        case RXVM_EXECUTOR_REQUEST_SETUP_FAILED: return "setup-failed";
        case RXVM_EXECUTOR_REQUEST_DEADLINE_EXCEEDED:
            return "deadline-exceeded";
        case RXVM_EXECUTOR_REQUEST_KILLED: return "killed";
        case RXVM_EXECUTOR_REQUEST_SHUTDOWN: return "shutdown";
        case RXVM_EXECUTOR_REQUEST_EXECUTION_FAILED:
            return "execution-failed";
        default: return "unknown";
    }
}
