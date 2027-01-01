/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 */

#ifndef CREXX_RXVMWORKER_H
#define CREXX_RXVMWORKER_H

#include "rxvmmemory.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rxvm_runtime rxvm_runtime;
typedef void (*rxvm_runtime_program_state_destroyer)(void *state);
typedef void (*rxvm_runtime_channel_state_destroyer)(void *state);

typedef enum rxvm_worker_state {
    RXVM_WORKER_UNINITIALIZED = 0,
    RXVM_WORKER_IDLE = 1,
    RXVM_WORKER_RUNNING = 2,
    RXVM_WORKER_DRAINING = 3,
    RXVM_WORKER_STOPPED = 4
} rxvm_worker_state;

typedef enum rxvm_worker_transition_result {
    RXVM_WORKER_TRANSITION_OK = 0,
    RXVM_WORKER_TRANSITION_WRONG_THREAD = 1,
    RXVM_WORKER_TRANSITION_INVALID_STATE = 2
} rxvm_worker_transition_result;

/* Private owner-thread cache policy; these are not RXVML tuning controls. */
#define RXVM_REAPER_RETIREMENT_INTERVAL UINT32_C(524288)
#define RXVM_REAPER_HIGH_BYTES (UINT64_C(256) * 1024u * 1024u)
#define RXVM_REAPER_LOW_BYTES (UINT64_C(192) * 1024u * 1024u)
#define RXVM_REAPER_GROWTH_BYTES (RXVM_REAPER_HIGH_BYTES - RXVM_REAPER_LOW_BYTES)
#define RXVM_REAPER_BASE_COOLDOWN_NS UINT64_C(2000000000)
#define RXVM_REAPER_SLICE_NS UINT64_C(5000000)
#define RXVM_REAPER_MIN_SLICE_GAP_NS UINT64_C(100000000)
#define RXVM_REAPER_GRACE_FLAG 1u
#define RXVM_REAPER_ROSTER_MASK 6u
#define RXVM_REAPER_ROSTER_A 2u
#define RXVM_REAPER_ROSTER_B 4u

struct rxvm_reaper_cursor;

typedef struct rxvm_reaper_metrics {
    uint64_t polls;
    uint64_t timer_polls;
    uint64_t pressure_checks;
    uint64_t below_pressure_polls;
    uint64_t deferred_polls;
    uint64_t cooldown_polls;
    uint64_t backoff_polls;
    uint64_t growth_overrides;
    uint64_t collections;
    uint64_t collection_time_ns;
    uint64_t maximum_collection_time_ns;
    uint64_t destruction_time_ns;
    uint64_t maximum_destruction_time_ns;
    uint64_t frames_examined;
    uint64_t values_examined;
    uint64_t frames_evicted;
    uint64_t bytes_released;
    uint64_t grace_skips;
    uint64_t native_skips;
    uint64_t plugin_skips;
    uint64_t decimal_context_skips;
    uint64_t state_skips;
    uint64_t scratch_skips;
    uint64_t clock_failures;
    uint64_t no_yield_collections;
    uint64_t depot_trims;
    /* collections/time/max describe admitted chunks, including roster/search. */
    uint64_t cycles_started;
    uint64_t completed_cycles;
    uint64_t aborted_cycles;
    uint64_t catalogue_aborts;
    uint64_t low_cancellations;
    uint64_t slice_yields;
    uint64_t slice_overruns;
    uint64_t continuation_polls;
    uint64_t duty_polls;
    uint64_t roster_frames;
    uint64_t header_visits;
    uint64_t cycle_wall_time_ns;
    uint64_t maximum_cycle_wall_time_ns;
} rxvm_reaper_metrics;

typedef struct rxvm_reaper_state {
    /* ABIs without worker tail padding keep their canonical counter here. */
#if UINTPTR_MAX != UINT64_MAX
    uint32_t countdown;
#endif
    unsigned char pending;
    unsigned char collecting;
    unsigned char pressure_active;
    unsigned char no_yield_level;
    unsigned char clock_recovery;
    unsigned char cycle_active;
    unsigned char roster_tag;
    unsigned char cycle_grace_granted;
    unsigned char round_had_item;
    unsigned char cycle_incomplete;
    uint16_t jit_pin_depth;
    uint64_t next_base_ns;
    uint64_t next_retry_ns;
    uint64_t last_completion_live_bytes;
    uint64_t next_slice_ns;
    uint64_t cycle_started_ns;
    uint64_t cycle_released_bytes;
    uint64_t cycle_generation;
    size_t cycle_module_count;
    size_t rotor_module;
    size_t rotor_procedure;
    struct rxvm_reaper_cursor *scratch;
    size_t scratch_capacity;
    /* Internal deterministic diagnostics. Zero/NULL select normal behavior. */
    size_t scratch_limit;
    uint64_t (*clock_ns)(void *data);
    void *clock_data;
#if defined(CREXX_VM_NO_CLOCK)
    uint64_t synthetic_clock_ns;
#endif
    rxvm_reaper_metrics metrics;
} rxvm_reaper_state;

/*
 * The runtime is the execution domain. Gate E1 gives each public VM context
 * its own runtime; later Gate E slices may register multiple workers with one
 * runtime without changing the worker-local allocator contract.
 */
rxvm_runtime *rxvm_runtime_create(void);
size_t rxvm_runtime_destroy(rxvm_runtime *runtime);
rxvm_memory_context *rxvm_runtime_memory_context(rxvm_runtime *runtime);
size_t rxvm_runtime_worker_count(const rxvm_runtime *runtime);

/*
 * Cold extension point for the sealed-program catalogue.  The runtime owns
 * the installed state and destroys it only after its final worker has left.
 * Installation is synchronized so the E5 worker factory can retain the same
 * runtime object without introducing a process-global catalogue.
 */
void *rxvm_runtime_program_state(rxvm_runtime *runtime);
int rxvm_runtime_install_program_state(
        rxvm_runtime *runtime,
        void *state,
        rxvm_runtime_program_state_destroyer destroyer);

/* Cold private extension point for the Gate F provider registry. */
void *rxvm_runtime_channel_state(rxvm_runtime *runtime);
int rxvm_runtime_install_channel_state(
        rxvm_runtime *runtime,
        void *state,
        rxvm_runtime_channel_state_destroyer destroyer);

/* One worker is permanently affine to the thread that initializes it. */
typedef struct rxvm_worker {
    rxvm_runtime *runtime;
    rxvm_memory_worker *memory_worker;
    uintptr_t owner_thread_token;
    size_t execution_depth;
    rxvm_worker_state state;
#if UINTPTR_MAX == UINT64_MAX
    uint32_t reaper_countdown; /* Occupies the baseline worker's tail padding. */
#endif
} rxvm_worker;

#if UINTPTR_MAX == UINT64_MAX
typedef char rxvm_worker_must_remain_40_bytes[
        sizeof(rxvm_worker) == 40u ? 1 : -1];
#endif

int rxvm_worker_initialize(rxvm_worker *worker, rxvm_runtime *runtime);
size_t rxvm_worker_destroy(rxvm_worker *worker);

int rxvm_worker_is_current_thread_owner(const rxvm_worker *worker);
rxvm_worker_state rxvm_worker_get_state(const rxvm_worker *worker);
const char *rxvm_worker_state_name(rxvm_worker_state state);

rxvm_worker_transition_result rxvm_worker_begin_execution(rxvm_worker *worker);
rxvm_worker_transition_result rxvm_worker_end_execution(rxvm_worker *worker);
rxvm_worker_transition_result rxvm_worker_begin_draining(rxvm_worker *worker);

#ifdef __cplusplus
}
#endif

#endif
