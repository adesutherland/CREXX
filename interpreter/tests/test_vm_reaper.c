/* VM-RETAIN-01 focused resource/lifecycle oracles. This is an internal native
 * fixture, not a public policy API or a performance verdict. All observations
 * before teardown occur while one real bytecode root invocation is running.
 */
#include "rxvm.h"
#include "rxvmintp.h"
#include "rxvmvars.h"
#include "crexxpa.h"

#include <errno.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void rxvm_addfunc(rxpa_libfunc, char *, char *, char *, char *);

#if UINTPTR_MAX == UINT64_MAX
/* Audited baseline geometry, independent of the reaper's layout decisions. */
_Static_assert(sizeof(value) == 64, "retain baseline value geometry");
_Static_assert(sizeof(stack_frame) == 176, "retain baseline frame geometry");
_Static_assert(sizeof(rxvm_worker) == 40, "retain baseline worker prefix");
_Static_assert(offsetof(rxvm_worker, reaper_countdown) == 36,
               "counter occupies former worker padding");
_Static_assert(offsetof(rxvm_context, modules) == 120,
               "retain baseline module-pointer offset");
_Static_assert(offsetof(rxvm_context, active) == 872,
               "retain baseline active-state offset");
#endif

enum { ACTIVE = 0, VICTIM_A, VICTIM_B, DEEP, WIDE, NATIVE, DECIMAL,
       REENTRY, ROSTER_PIN, ROSTER_TAIL, ROSTER_OTHER, FRESH, KIND_COUNT };
static struct {
    int failures, phase, finalizers, nested_probes;
    int payload_copies, payload_finalizers, raw_callbacks;
    uint64_t now, collections, cooldowns, backoffs, nested_collections, low_polls;
    uint64_t nested_polls, nested_deferred, pressure_samples, values_examined;
    uint64_t callback_polls, callback_collections, growth_overrides;
    uint64_t clock_step, last_clock;
    uint64_t cycles, completed_cycles, drain_deadline, drain_polls;
    uint64_t drain_headers, drain_pressure, drain_duty, drain_chunks, chunk_time;
    uint64_t final_chunk_duration;
    int drain_stage, drain_calls;
    int fresh_ready, roster_stage, roster_calls, roster_finalizers, reuse_native;
    uint64_t roster_completed, roster_chunks, roster_no_yield;
    uint64_t scratch_aborted, scratch_completed, scratch_no_yield;
    rxvm_reaper_metrics lifecycle;
    unsigned char lifecycle_level;
    int fail_clock;
    stack_frame *other_before_reuse;
    value *duty_growth;
    proc_runtime *owner[KIND_COUNT];
    stack_frame *frame[KIND_COUNT];
    value *global;
} fixture;

static void report_failure(const char *message) {
    rxvm_context *context = rxvm_active_context_current();
    fprintf(stderr, "FAIL: VM-RETAIN-01 phase=%d: %s\n", fixture.phase, message);
    if (context && fixture.failures < 4) {
        const rxvm_reaper_state *reaper = &context->reaper;
        fprintf(stderr, "DETAIL: collections=%" PRIu64 " scratch_skips=%" PRIu64
                " evicted=%" PRIu64 " native_skips=%" PRIu64
                " countdown=%u pending=%u scratch_limit=%zu depth=%zu\n",
                reaper->metrics.collections, reaper->metrics.scratch_skips,
                reaper->metrics.frames_evicted, reaper->metrics.native_skips,
                RXVM_REAPER_COUNTDOWN(context), (unsigned int)reaper->pending,
                reaper->scratch_limit, context->worker.execution_depth);
    }
    if (++fixture.failures >= 16) {
        fputs("FAIL: VM-RETAIN-01 stopped after 16 failures\n", stderr);
        exit(1);
    }
}
#define CHECK(condition, message) do {                                        \
    if (!(condition)) report_failure(message);                                \
} while (0)

static uint64_t test_clock(void *data) {
    uint64_t result = fixture.now;
    (void)data;
    /* Optional VM maintenance must preserve a just-returned native errno. */
    errno = ERANGE;
    if (fixture.fail_clock) {
        fixture.fail_clock = 0;
        return 0;
    }
    fixture.last_clock = result;
    fixture.now += fixture.clock_step;
    return result;
}

static void marker_finalize(void *storage) {
    value *v = storage;
    CHECK(v && rxvm_bin_len(v) == 0, "zero-size native marker remains intact");
    fixture.finalizers++;
}
static const rxvm_native_payload_ops marker_ops = {
    "vm-reaper-zero-marker", NULL, marker_finalize
};

static void roster_finalize(void *storage) {
    value *v = storage;
    CHECK(v && !rxvm_bin_len(v), "roster native marker remains intact until ordinary teardown");
    fixture.roster_finalizers++;
}
static const rxvm_native_payload_ops roster_ops = {
    "vm-reaper-roster-marker", NULL, roster_finalize
};

static stack_frame *cached(unsigned int kind) {
    stack_frame *frame;
    proc_runtime *owner = fixture.owner[kind];
    if (!owner) return NULL;
    for (frame = *owner->frame_free_list; frame; frame = frame->prev_free)
        if (frame == fixture.frame[kind]) return frame;
    return NULL;
}

static proc_runtime *alias_slot(rxvm_context *context) {
    size_t module_index, procedure_index;
    for (module_index = 0; module_index < context->num_modules; module_index++) {
        module *mod = context->modules[module_index];
        for (procedure_index = 0; procedure_index < mod->procedure_count; procedure_index++) {
            proc_runtime *procedure = &mod->procedures[procedure_index];
            if (procedure->name && strstr(procedure->name, "alias_slot")) return procedure;
        }
    }
    return NULL;
}

static void request_poll(rxvm_context *context) {
    RXVM_REAPER_COUNTDOWN(context) = RXVM_REAPER_RETIREMENT_INTERVAL;
    context->reaper.pending = 1;
}

static void due_after_retry(rxvm_context *context) {
    rxvm_reaper_state *reaper = &context->reaper;
    uint64_t deadline = reaper->next_base_ns > reaper->next_retry_ns
            ? reaper->next_base_ns : reaper->next_retry_ns;
    fixture.now = deadline > fixture.now ? deadline : fixture.now + UINT64_C(2000000000);
    request_poll(context);
}

static void remember_lifecycle(rxvm_context *context) {
    fixture.lifecycle = context->reaper.metrics;
    fixture.lifecycle_level = context->reaper.no_yield_level;
}

/* Lifecycle probes request an eligible poll through the existing private seam.
 * The earlier slice checks separately prove actual N-return admission. */
static void request_continuation(rxvm_context *context) {
    CHECK(context->reaper.cycle_active, "lifecycle request starts with an unfinished cycle");
    fixture.now = context->reaper.next_slice_ns;
    request_poll(context);
}

static size_t remaining_roster(rxvm_context *context) {
    size_t m, p, count = 0;
    for (m = 0; m < context->num_modules; m++) {
        module *mod = context->modules[m];
        for (p = 0; mod && p < mod->procedure_count; p++) {
            proc_runtime *proc = &mod->procedures[p];
            stack_frame *frame;
            if (proc->frame_free_list != &proc->frame_free_list_head) continue;
            for (frame = proc->frame_free_list_head; frame; frame = frame->prev_free)
                if ((frame->reaper_grace_seen & RXVM_REAPER_ROSTER_MASK) ==
                        context->reaper.roster_tag) count++;
        }
    }
    return count;
}

static uint64_t recovery_delay(uint64_t duration) {
    uint64_t delay = duration > UINT64_MAX / 19u ? UINT64_MAX : duration * 19u;
    return delay < UINT64_C(100000000) ? UINT64_C(100000000) : delay;
}

static void roster_probe(rxvm_context *context, value *result) {
    rxvm_reaper_state *reaper = &context->reaper;
    CHECK(++fixture.roster_calls <= 32, "finite roster finishes while fresh physical frames arrive");
    if (!fixture.roster_stage) {
        if (fixture.reuse_native && cached(ROSTER_OTHER))
            CHECK(set_native_payload(fixture.frame[ROSTER_OTHER]->baselocals[1],
                                     NULL, 0, &roster_ops, 0) == 0,
                  "attach defensive zero-size native marker to reused rostered frame");
        CHECK(cached(ROSTER_OTHER) == fixture.other_before_reuse &&
              rxvm_value_native_ops(fixture.frame[ROSTER_OTHER]->baselocals[1]) &&
              (fixture.frame[ROSTER_OTHER]->reaper_grace_seen & RXVM_REAPER_ROSTER_MASK) ==
                  reaper->roster_tag,
              "actual reuse preserves the roster and adds native operations before fresh proof");
        fixture.roster_stage = 1;
    } else if (fixture.roster_stage == 2) {
        CHECK(reaper->metrics.collections == fixture.roster_chunks + 1 &&
              cached(ROSTER_OTHER) && cached(ROSTER_TAIL) &&
              !(fixture.frame[ROSTER_OTHER]->reaper_grace_seen & RXVM_REAPER_ROSTER_MASK) &&
              (fixture.frame[ROSTER_TAIL]->reaper_grace_seen & RXVM_REAPER_ROSTER_MASK) ==
                  reaper->roster_tag,
              "procedure rotation freshly proves the reused native frame before returning to the pinned prefix tail");
        fixture.roster_stage = 3;
    }
    if (!reaper->cycle_active) {
        CHECK(reaper->metrics.completed_cycles == fixture.roster_completed + 1 &&
              !cached(ROSTER_TAIL) && cached(ROSTER_PIN) && cached(ROSTER_OTHER) &&
              !fixture.roster_finalizers && reaper->metrics.no_yield_collections ==
                  fixture.roster_no_yield,
              "finite roster reaches an eligible tail behind native pins without treating partial slices as failed cycles");
        CHECK(cached(FRESH) && !fixture.frame[FRESH]->reaper_grace_seen,
              "fresh physical arrivals remain excluded from the completed roster");
        fixture.clock_step = 0;
        set_int(result, 0);
        return;
    }
    if (!fixture.fresh_ready) {
        fixture.fresh_ready = 1;
        set_int(result, -2);
        return;
    }
    CHECK(cached(FRESH) && !fixture.frame[FRESH]->reaper_grace_seen,
          "new physical zero flags neither join the roster nor consume grace");
    fixture.fresh_ready = 0;
    fixture.now = reaper->next_slice_ns;
    fixture.clock_step = UINT64_C(10000000);
    if (fixture.roster_stage == 1) {
        fixture.roster_chunks = reaper->metrics.collections;
        fixture.roster_stage = 2;
    }
    set_int(result, (rxinteger)RXVM_REAPER_COUNTDOWN(context));
}

/* Bytecode supplies the real retirement progress. This callback only observes
 * completed chunks and advances the private deterministic clock. */
static void cycle_probe(rxinteger argc, rxpa_attribute_value *args,
                        rxpa_attribute_value result, rxpa_attribute_value signal) {
    rxvm_context *context = rxvm_active_context_current();
    rxvm_reaper_state *reaper = &context->reaper;
    int entry_errno = errno;
    (void)argc; (void)args;
    value_zero(signal);
    if (fixture.phase == 28) {
        roster_probe(context, result);
        return;
    }
    CHECK(++fixture.drain_calls <= 64, "finite roster finishes despite repeated yields");
    if (!fixture.drain_stage) {
        CHECK(entry_errno == EDOM, "initial overrun preserves the native error state");
        CHECK(reaper->cycle_active && reaper->metrics.slice_yields &&
              reaper->metrics.slice_overruns && reaper->metrics.grace_skips == 1 &&
              reaper->metrics.completed_cycles == fixture.completed_cycles,
              "atomic overrun admits one item, yields and leaves the cycle unfinished");
        CHECK(!reaper->pending && RXVM_REAPER_COUNTDOWN(context) ==
              RXVM_REAPER_RETIREMENT_INTERVAL && !reaper->no_yield_level,
              "partial slice clears debt, rearms N and does not apply failed-cycle backoff");
        CHECK(reaper->next_slice_ns == fixture.last_clock +
              recovery_delay(reaper->metrics.collection_time_ns),
              "partial overrun receives completion-based duty recovery");
        fixture.drain_deadline = reaper->next_slice_ns;
        fixture.drain_polls = reaper->metrics.polls;
        fixture.drain_headers = reaper->metrics.header_visits;
        fixture.drain_pressure = reaper->metrics.pressure_checks;
        fixture.drain_duty = reaper->metrics.duty_polls;
        fixture.drain_chunks = reaper->metrics.collections;
        fixture.now = fixture.drain_deadline - 1;
        fixture.clock_step = 0;
        fixture.duty_growth = value_f_in(context->worker.memory_worker);
        CHECK(fixture.duty_growth &&
              set_binary(fixture.duty_growth, NULL, 96u * 1024u * 1024u) == 0,
              "material growth is present during the continuation duty gate");
        fixture.drain_stage = 1;
        set_int(result, -1); /* Immediately repeat the native call, without RET. */
        return;
    }
    if (fixture.drain_stage == 1) {
        CHECK(reaper->metrics.polls == fixture.drain_polls && !reaper->pending &&
              RXVM_REAPER_COUNTDOWN(context) == RXVM_REAPER_RETIREMENT_INTERVAL,
              "native completion alone cannot resume an unfinished cycle");
        fixture.drain_stage = 2;
    } else if (fixture.drain_stage <= 3) {
        CHECK(reaper->metrics.duty_polls == fixture.drain_duty +
                  (uint64_t)fixture.drain_stage - 1u &&
              reaper->metrics.collections == fixture.drain_chunks &&
              reaper->metrics.header_visits == fixture.drain_headers &&
              reaper->metrics.pressure_checks == fixture.drain_pressure &&
              reaper->next_slice_ns == fixture.drain_deadline,
              "real N-return early polls neither inspect storage nor slide the duty deadline, even after growth");
        fixture.drain_stage++;
        if (fixture.drain_stage == 4) {
            value_free(fixture.duty_growth);
            fixture.duty_growth = NULL;
        }
    }
    if (!reaper->cycle_active) {
        fixture.final_chunk_duration = reaper->metrics.collection_time_ns - fixture.chunk_time;
        CHECK(reaper->metrics.completed_cycles == fixture.completed_cycles + 1 &&
              !reaper->no_yield_level && !reaper->pending,
              "completed grace cycle resets normally after its partial chunks");
        CHECK(fixture.final_chunk_duration > RXVM_REAPER_SLICE_NS &&
              reaper->next_base_ns >= fixture.last_clock +
                  recovery_delay(fixture.final_chunk_duration) &&
              reaper->next_retry_ns >= reaper->next_base_ns,
              "final chunk overrun also receives recovery before a new cycle");
        fixture.clock_step = 0;
        set_int(result, 0);
        errno = EDOM;
        return;
    }
    if (fixture.drain_stage >= 4) {
        if (!fixture.fresh_ready) {
            fixture.fresh_ready = 1;
            set_int(result, -2);
            return;
        }
        CHECK(cached(FRESH) && !fixture.frame[FRESH]->reaper_grace_seen,
              "fresh arrivals do not enlarge the current finite roster");
        fixture.fresh_ready = 0;
        fixture.now = reaper->next_slice_ns;
        /* Force both an atomic final item and its terminating empty search to
         * overrun; earlier chunks also consume nonzero mock-clock time. */
        fixture.clock_step = remaining_roster(context) <= 1u
                ? UINT64_C(500000000) : UINT64_C(10000000);
    }
    fixture.chunk_time = reaper->metrics.collection_time_ns;
    set_int(result, (rxinteger)RXVM_REAPER_COUNTDOWN(context));
    errno = EDOM;
}

static void callback_reentry(void) {
    rxvm_context *context = rxvm_active_context_current();
    rxvm_reaper_state *reaper;
    CHECK(context && context->worker.execution_depth == 1,
          "payload/native callback starts in the outer execution");
    if (!context) return;
    reaper = &context->reaper;
    due_after_retry(context);
    fixture.callback_polls = reaper->metrics.polls;
    fixture.callback_collections = reaper->metrics.collections;
    CHECK(rxvm_call(context, "reapertest.nested_short", 0, NULL) == 37,
          "callback reentry returns an independent result");
    CHECK(reaper->pending && RXVM_REAPER_COUNTDOWN(context) == 1 &&
          reaper->metrics.polls == fixture.callback_polls &&
          reaper->metrics.collections == fixture.callback_collections,
          "nested exit promotes debt without collecting inside its enclosing callback");
}

static void payload_copy(void *destination, void *source) {
    CHECK(source && rxvm_value_native_ops(source), "copy receives its live native source");
    fixture.payload_copies++;
    callback_reentry();
    set_int(destination, 41);
}

static void payload_finalize(void *storage) {
    value *v = storage;
    CHECK(v && !rxvm_bin_len(v), "finalizer receives its zero-size native source");
    fixture.payload_finalizers++;
    callback_reentry();
}

static const rxvm_native_payload_ops reentry_ops = {
    "vm-reaper-reentry", payload_copy, payload_finalize
};

static void raw_handler(rxinteger argc, rxpa_attribute_value *args,
                        rxpa_attribute_value result, rxpa_attribute_value signal) {
    (void)args; (void)result;
    value_zero(signal);
    CHECK(argc == 1, "raw native signal handler receives its diagnostic argument");
    fixture.raw_callbacks++;
    callback_reentry();
}

static void fill(rxinteger argc, rxpa_attribute_value *args,
                 rxpa_attribute_value result, rxpa_attribute_value signal) {
    rxvm_context *context = rxvm_active_context_current();
    value *v = result;
    value *child;
    stack_frame *frame;
    unsigned int kind;
    size_t index;
    value_zero(signal);
    CHECK(argc == 1 && context && context->active.diagnostic_callout,
          "fill runs through a real native callout");
    if (argc != 1 || !context || !context->active.diagnostic_callout) return;
    kind = (unsigned int)rxvm_get_int((value *)args[0]);
    CHECK(kind < KIND_COUNT, "known storage fixture kind");
    if (kind >= KIND_COUNT) return;
    frame = context->active.diagnostic_callout->frame;
    fixture.owner[kind] = frame->procedure;
    fixture.frame[kind] = frame;
    if (kind == ACTIVE) {
        fixture.global = v;
        CHECK(set_binary(v, NULL, 128u * 1024u * 1024u) == 0,
              "prepare live global outside the recycler");
        if (rxvm_mutable_bin_ptr(v)) rxvm_mutable_bin_ptr(v)[0] = 37;
    } else if (kind == VICTIM_A || kind == VICTIM_B) {
        CHECK(set_binary(v, NULL, 64u * 1024u * 1024u) == 0,
              "prepare independent large cached helper storage");
        if (kind == VICTIM_A) {
            proc_runtime *alias = alias_slot(context);
            CHECK(alias != NULL && !alias->frame_free_list_head,
                  "alias fixture starts without owned frames");
            if (alias) alias->frame_free_list = frame->procedure->frame_free_list;
        }
    } else if (kind == DEEP) {
        set_num_attributes(v, 8);
        child = rxvm_attr_at(v, 7);
        for (index = 0; index < 48; index++) {
            set_num_attributes(child, 1);
            child = rxvm_attr_at(child, 0);
        }
        CHECK(set_binary(child, NULL, 65536) == 0, "deep owned byte storage");
        /* Physical capacity is deliberately inactive, but remains owned. */
        v->u.obj_inline.num_attributes = 1;
    } else if (kind == WIDE) {
        set_num_attributes(v, 1024);
        for (index = 0; index < 1024; index += 31)
            CHECK(set_binary(rxvm_attr_at(v, index), NULL, 32768) == 0,
                  "wide backing blocks retain ordinary and large children");
        /* A depth-one scratch limit must genuinely refuse this candidate;
         * its many ordinary leaf children alone require only the root cursor. */
        set_num_attributes(rxvm_attr_at(v, 1023), 1);
        CHECK(set_binary(rxvm_attr_at(rxvm_attr_at(v, 1023), 0),
                         NULL, 32768) == 0, "wide inactive container owns nested storage");
        v->u.obj_inline.num_attributes = 1;
    } else if (kind == NATIVE) {
        set_num_attributes(v, 8);
        set_num_attributes(rxvm_attr_at(v, 7), 1);
        v->u.obj_inline.num_attributes = 1;
    } else if (kind == DECIMAL) {
        CHECK(set_binary(v, NULL, 65536) == 0, "decimal-context owner scratch");
    } else if (kind == REENTRY) {
        CHECK(set_native_payload(v, NULL, 0, &reentry_ops, 0) == 0,
              "install callback-reentry source without payload allocation");
    } else {
        CHECK(set_binary(v, NULL, 65536) == 0, "prepare a small real roster candidate");
    }
}

static void nested_probe(rxinteger argc, rxpa_attribute_value *args,
                         rxpa_attribute_value result, rxpa_attribute_value signal) {
    rxvm_context *context = rxvm_active_context_current();
    (void)argc; (void)args;
    value_zero(signal);
    CHECK(context && context->worker.execution_depth == 2,
          "actual nested same-worker execution is active");
    if (context) {
        CHECK(context->reaper.metrics.collections == fixture.nested_collections,
              "nested run never services outer collection work");
        CHECK(context->reaper.metrics.polls == fixture.nested_polls &&
              context->reaper.metrics.deferred_polls == fixture.nested_deferred +
                  (fixture.nested_probes ? 1u : 0u),
              "only the nested zero edge enters the deferred cold helper");
        CHECK(context->reaper.pending && RXVM_REAPER_COUNTDOWN(context) > 0 &&
              RXVM_REAPER_COUNTDOWN(context) <= RXVM_REAPER_RETIREMENT_INTERVAL,
              "nested run preserves pending work with a rearmed counter");
        if (fixture.nested_probes == 0) {
            CHECK(RXVM_REAPER_COUNTDOWN(context) == RXVM_REAPER_RETIREMENT_INTERVAL,
                  "lazy nested entry preserves the countdown until the first return");
        } else {
            CHECK(RXVM_REAPER_COUNTDOWN(context) == RXVM_REAPER_RETIREMENT_INTERVAL - 1u,
                  "nested returns cross one full interval without saturation or losing pending work");
        }
    }
    fixture.nested_probes++;
    set_int(result, (rxinteger)RXVM_REAPER_RETIREMENT_INTERVAL + 1);
}

static void control(rxinteger argc, rxpa_attribute_value *args,
                    rxpa_attribute_value result, rxpa_attribute_value signal) {
    rxvm_context *context = rxvm_active_context_current();
    rxvm_reaper_state *reaper;
    rxvm_memory_stats memory;
    int phase;
    int entry_errno = errno;
    /* The legacy native ABI reuses its signal value across calls. Each
     * successful fixture call must explicitly clear both number and text. */
    value_zero(signal);
    CHECK(argc == 1 && context, "control is an entered native call");
    if (argc != 1 || !context) return;
    phase = (int)rxvm_get_int((value *)args[0]);
    if (phase != fixture.phase + 1 && fixture.failures < 4)
        fprintf(stderr, "DETAIL: requested phase=%d previous phase=%d\n", phase, fixture.phase);
    CHECK(phase == fixture.phase + 1, "all continuous-invocation phases execute in order");
    fixture.phase = phase;
    reaper = &context->reaper;
    rxvm_memory_get_stats(rxvm_runtime_memory_context(context->worker.runtime), &memory);
    CHECK(context->worker.execution_depth == 1, "outer invocation remains active");
    switch (phase) {
        case 0:
            fixture.now = UINT64_C(10000000000);
            reaper->clock_ns = test_clock;
            reaper->clock_data = NULL;
            fixture.low_polls = reaper->metrics.polls;
            RXVM_REAPER_COUNTDOWN(context) = RXVM_REAPER_RETIREMENT_INTERVAL;
            reaper->pending = 0;
            break;
        case 1:
            CHECK(reaper->metrics.polls == fixture.low_polls + 1 &&
                  reaper->metrics.below_pressure_polls &&
                  RXVM_REAPER_COUNTDOWN(context) == RXVM_REAPER_RETIREMENT_INTERVAL - 1u && !reaper->pending,
                  "real returns cross one full interval and service one below-pressure poll");
            CHECK(!reaper->metrics.collections && !reaper->metrics.frames_examined &&
                  !reaper->metrics.values_examined, "low pressure performs zero frame/value visits");
            CHECK(reaper->metrics.pressure_checks == 1 &&
                  reaper->next_base_ns == fixture.now + UINT64_C(2000000000),
                  "first low-pressure sample arms a two-second deadline");
            fixture.pressure_samples = reaper->metrics.pressure_checks;
            fixture.now = reaper->next_base_ns - 1;
            request_poll(context);
            break;
        case 2:
            CHECK(reaper->metrics.pressure_checks == fixture.pressure_samples &&
                  !reaper->metrics.frames_examined && !reaper->metrics.values_examined,
                  "before deadline neither pressure getter nor frame/value walk runs");
            fixture.now = reaper->next_base_ns;
            request_poll(context);
            break;
        case 3:
            CHECK(reaper->metrics.pressure_checks == fixture.pressure_samples + 1 &&
                  reaper->next_base_ns == fixture.now + UINT64_C(2000000000) &&
                  !reaper->metrics.collections,
                  "exact-deadline low-pressure sample rearms without collection");
            fixture.pressure_samples = reaper->metrics.pressure_checks;
            fixture.now = reaper->next_base_ns - 1;
            request_poll(context);
            break;
        case 4:
            CHECK(cached(VICTIM_A) && cached(VICTIM_B), "both actual child frames are cached");
            CHECK(memory.live_capacity_bytes >= RXVM_REAPER_HIGH_BYTES,
                  "real managed storage crosses the high watermark");
            CHECK(reaper->metrics.pressure_checks == fixture.pressure_samples &&
                  !reaper->metrics.frames_examined && !reaper->metrics.values_examined,
                  "large storage writes add no pressure checks or ownership walks");
            fixture.collections = reaper->metrics.collections;
            fixture.cycles = reaper->metrics.cycles_started;
            fixture.completed_cycles = reaper->metrics.completed_cycles;
            request_poll(context);
            break;
        case 5:
            CHECK(memory.live_capacity_bytes >= RXVM_REAPER_HIGH_BYTES &&
                  reaper->metrics.pressure_checks == fixture.pressure_samples &&
                  !reaper->metrics.frames_examined && !reaper->metrics.values_examined,
                  "even an explicit high-pressure request cannot bypass timer admission");
            due_after_retry(context);
            fixture.clock_step = UINT64_C(500000000);
            break;
        case 6:
            CHECK(entry_errno == EDOM, "cold clock/classification preserves native errno");
            CHECK(reaper->metrics.cycles_started == fixture.cycles + 1 &&
                  reaper->metrics.completed_cycles == fixture.completed_cycles + 1 &&
                  cached(VICTIM_A) && cached(VICTIM_B),
                  "one completed pressure cycle grants grace, including shared aliases");
            CHECK(reaper->metrics.grace_skips >= 2 && !reaper->metrics.frames_evicted,
                  "first grace pass does not evict or count failure");
            CHECK(reaper->next_base_ns >= fixture.last_clock + UINT64_C(2000000000) &&
                  reaper->next_retry_ns == reaper->next_base_ns,
                  "mark-only grace preserves completion recovery and the two-second minimum");
            fixture.clock_step = 0;
            fixture.collections = reaper->metrics.collections;
            fixture.cooldowns = reaper->metrics.cooldown_polls;
            fixture.pressure_samples = reaper->metrics.pressure_checks;
            fixture.values_examined = reaper->metrics.values_examined;
            fixture.now = reaper->next_base_ns - 1;
            request_poll(context);
            break;
        case 7:
            CHECK(reaper->metrics.collections == fixture.collections &&
                  reaper->metrics.cooldown_polls > fixture.cooldowns &&
                  reaper->metrics.pressure_checks == fixture.pressure_samples &&
                  reaper->metrics.values_examined == fixture.values_examined,
                  "cooldown blocks a second pass before its completion deadline");
            CHECK(cached(VICTIM_A) && cached(VICTIM_B), "grace survives tiny reuse of giant helper");
            due_after_retry(context);
            break;
        case 8:
            CHECK(!cached(VICTIM_A) && !cached(VICTIM_B),
                  "later pass reclaims one giant frame per procedure despite intervening reuse");
            CHECK(reaper->metrics.frames_evicted >= 2 && reaper->metrics.bytes_released >=
                  UINT64_C(128) * 1024u * 1024u, "allocator ownership materially decreases");
            CHECK(memory.live_capacity_bytes < RXVM_REAPER_LOW_BYTES &&
                  !reaper->pressure_active, "collection stops below low watermark");
            CHECK(fixture.global && rxvm_bin_ptr(fixture.global)[0] == 37,
                  "live global and its payload survive frame eviction");
            CHECK(set_binary(fixture.global, NULL, 256u * 1024u * 1024u) == 0,
                  "prepare stable live pressure for pin/failure cases");
            rxvm_mutable_bin_ptr(fixture.global)[0] = 37;
            break;
        case 9:
            CHECK(cached(DEEP) && cached(WIDE) && cached(NATIVE), "nested fixtures own real retired frames");
            /* Ordinary RET now finalizes local native payloads immediately;
             * attach the defensive zero-size marker once the frame is cached. */
            if (cached(NATIVE)) {
                value *pin_root = fixture.frame[NATIVE]->baselocals[1];
                CHECK(pin_root && rxvm_value_max_attributes(pin_root) >= 8 &&
                      rxvm_attrs(pin_root)[7] &&
                      rxvm_value_max_attributes(rxvm_attrs(pin_root)[7]) >= 1 &&
                      set_native_payload(rxvm_attrs(pin_root)[7]->u.obj_inline.attributes[0],
                                         NULL, 0, &marker_ops, 0) == 0,
                      "install defensive zero-size native marker in retired inactive tree");
            }
            due_after_retry(context);
            break;
        case 10:
            CHECK(cached(DEEP) && cached(WIDE) && cached(NATIVE), "new nested frames receive grace");
            fixture.scratch_aborted = reaper->metrics.aborted_cycles;
            fixture.scratch_completed = reaper->metrics.completed_cycles;
            fixture.scratch_no_yield = reaper->metrics.no_yield_collections;
            reaper->scratch_limit = 1;
            due_after_retry(context);
            set_null_string(signal, "expected application signal during failed optional classification");
            ((value *)signal)->val_flags |= RXVM_VAL_FLAG_RXPA_SIGNAL;
            ((value *)signal)->meta_i16 = SIGNAL_INVALID_ARGUMENTS;
            break;
        case 11:
            CHECK(reaper->metrics.scratch_skips && cached(DEEP) && cached(WIDE),
                  "scratch failure preserves complete candidate frames");
            CHECK(reaper->metrics.aborted_cycles == fixture.scratch_aborted + 1 &&
                  reaper->metrics.completed_cycles == fixture.scratch_completed &&
                  reaper->metrics.no_yield_collections == fixture.scratch_no_yield &&
                  !reaper->no_yield_level,
                  "incomplete classification is aborted coverage, not a completed zero-yield cycle");
            CHECK(cached(NATIVE) && !fixture.finalizers,
                  "failed classification never partially clears a zero-payload native tree");
            reaper->scratch_limit = 0;
            due_after_retry(context);
            break;
        case 12:
            CHECK(!cached(DEEP) && !cached(WIDE), "retry destroys deep/wide inactive owned storage");
            CHECK(cached(NATIVE) && reaper->metrics.native_skips && !fixture.finalizers,
                  "native zero-size marker pins its whole frame without finalizing");
            break;
        case 13:
            CHECK(cached(DECIMAL), "plain RET cached the numeric-context owner");
            /* Plain RET now restores the parent's numeric context; simulate a
             * defensive residual decimal borrow against the cached frame. */
            if (cached(DECIMAL)) {
                decplugin *decimal = (decplugin *)rxvmplugin_instance_set_get(
                        &context->plugin_instances, RXVM_PLUGIN_DECIMAL);
                CHECK(decimal != NULL, "shared decimal provider is bound");
                if (decimal) decimal->num_context = &fixture.frame[DECIMAL]->num_context;
            }
            due_after_retry(context);
            break;
        case 14:
            CHECK(cached(DECIMAL), "numeric-context owner receives first grace");
            due_after_retry(context);
            break;
        case 15:
            CHECK(cached(DECIMAL) && reaper->metrics.decimal_context_skips,
                  "live decimal borrow prevents dangling numeric context");
            break;
        case 16:
            due_after_retry(context);
            break;
        case 17:
            CHECK(!cached(DECIMAL), "existing normal value return releases the decimal-context pin");
            due_after_retry(context);
            break;
        case 18:
            due_after_retry(context);
            break;
        case 19:
            CHECK(reaper->metrics.no_yield_collections && reaper->next_retry_ns > reaper->next_base_ns,
                  "stable pinned/live pressure enables retry backoff");
            CHECK(reaper->next_base_ns == fixture.now + UINT64_C(2000000000) &&
                  reaper->next_retry_ns == fixture.now + UINT64_C(4000000000),
                  "first genuinely unproductive pass retries in four seconds");
            fixture.collections = reaper->metrics.collections;
            fixture.backoffs = reaper->metrics.backoff_polls;
            fixture.now = reaper->next_base_ns;
            request_poll(context);
            break;
        case 20:
            CHECK(reaper->metrics.collections == fixture.collections &&
                  reaper->metrics.backoff_polls > fixture.backoffs,
                  "base cooldown expiration does not bypass no-yield retry");
            due_after_retry(context);
            break;
        case 21:
            CHECK(reaper->metrics.collections > fixture.collections && !fixture.finalizers,
                  "timed retry runs without allocation and retains native finalizer timing");
            CHECK(reaper->next_base_ns == fixture.now + UINT64_C(2000000000) &&
                  reaper->next_retry_ns == fixture.now + UINT64_C(8000000000),
                  "second unproductive pass caps retry at eight seconds");
            CHECK(set_binary(fixture.global, NULL, 352u * 1024u * 1024u) == 0,
                  "prepare material net growth during extended retry");
            rxvm_mutable_bin_ptr(fixture.global)[0] = 37;
            fixture.growth_overrides = reaper->metrics.growth_overrides;
            fixture.now = reaper->next_base_ns;
            fixture.nested_collections = reaper->metrics.collections;
            fixture.nested_polls = reaper->metrics.polls;
            fixture.nested_deferred = reaper->metrics.deferred_polls;
            /* A normal call now prepares modules lazily. Exercise the explicit
             * prepare-only exit separately, then start a fresh return interval. */
            request_poll(context);
            CHECK(rxvm_prepare(context) == 0 && reaper->pending &&
                  RXVM_REAPER_COUNTDOWN(context) == 1 &&
                  reaper->metrics.polls == fixture.nested_polls &&
                  reaper->metrics.collections == fixture.nested_collections,
                  "nested preparation promotes pending debt without collecting");
            request_poll(context);
            CHECK(rxvm_call(context, "reapertest.nested", 0, NULL) == 37,
                  "nested same-worker invocation returns its independent result");
            CHECK(fixture.nested_probes == 2 &&
                  reaper->metrics.collections == fixture.nested_collections &&
                  reaper->pending && RXVM_REAPER_COUNTDOWN(context) == 1,
                  "nested finish preserves the worker policy and defers collection");
            CHECK(fixture.finalizers == 1,
                  "ordinary nested finish, rather than the reaper, owns native teardown");
            break;
        case 22:
            CHECK(reaper->metrics.polls > fixture.nested_polls &&
                  !reaper->pending && RXVM_REAPER_COUNTDOWN(context) > 0 &&
                  RXVM_REAPER_COUNTDOWN(context) <= RXVM_REAPER_RETIREMENT_INTERVAL &&
                  rxvm_bin_ptr(fixture.global)[0] == 37,
                  "outer transition services pending work and preserves live outer state");
            CHECK(reaper->metrics.growth_overrides == fixture.growth_overrides + 1 &&
                  reaper->metrics.collections == fixture.nested_collections + 1 &&
                  RXVM_REAPER_COUNTDOWN(context) == RXVM_REAPER_RETIREMENT_INTERVAL,
                  "material growth bypasses extended retry after the base timer and consumes promotion");
            break;
        case 23:
            CHECK(fixture.payload_copies == 1 && !fixture.payload_finalizers &&
                  reaper->metrics.polls == fixture.callback_polls + 1 && !reaper->pending,
                  "next completed return drains debt from payload-copy reentry");
            break;
        case 24:
            CHECK(fixture.payload_finalizers == 1 &&
                  reaper->metrics.polls == fixture.callback_polls + 1 && !reaper->pending,
                  "next completed return drains debt from payload-finalizer reentry");
            break;
        case 25:
            CHECK(fixture.raw_callbacks == 1 &&
                  reaper->metrics.polls == fixture.callback_polls + 1 &&
                  !reaper->pending &&
                  RXVM_REAPER_COUNTDOWN(context) == RXVM_REAPER_RETIREMENT_INTERVAL,
                  "raw native signal completion drains debt before another bytecode return");
            break;
        case 26:
            CHECK(cached(ROSTER_PIN) && cached(ROSTER_TAIL) && cached(ROSTER_OTHER),
                  "recursive and independent procedures provide actual retired candidates");
            if (cached(ROSTER_PIN))
                CHECK(set_native_payload(fixture.frame[ROSTER_PIN]->baselocals[1],
                                         NULL, 0, &roster_ops, 0) == 0,
                      "install defensive zero-size native marker in retired prefix candidate");
            fixture.roster_completed = reaper->metrics.completed_cycles;
            due_after_retry(context);
            break;
        case 27:
            CHECK(reaper->metrics.completed_cycles == fixture.roster_completed + 1 &&
                  (fixture.frame[ROSTER_PIN]->reaper_grace_seen & RXVM_REAPER_GRACE_FLAG) &&
                  (fixture.frame[ROSTER_TAIL]->reaper_grace_seen & RXVM_REAPER_GRACE_FLAG),
                  "roster marking and clearing preserve first-cycle grace");
            fixture.roster_completed = reaper->metrics.completed_cycles;
            fixture.roster_no_yield = reaper->metrics.no_yield_collections;
            due_after_retry(context);
            fixture.clock_step = UINT64_C(10000000);
            break;
        case 28:
            CHECK(reaper->cycle_active && cached(ROSTER_PIN) && cached(ROSTER_TAIL) &&
                  !(fixture.frame[ROSTER_PIN]->reaper_grace_seen & RXVM_REAPER_ROSTER_MASK) &&
                  (fixture.frame[ROSTER_TAIL]->reaper_grace_seen & RXVM_REAPER_ROSTER_MASK) ==
                      reaper->roster_tag && !fixture.roster_finalizers,
                  "first atomic slice pins the prefix and leaves its eligible tail rostered");
            fixture.other_before_reuse = fixture.frame[ROSTER_OTHER];
            fixture.reuse_native = 1;
            fixture.fresh_ready = 0;
            break;
        case 29:
            CHECK(!reaper->cycle_active && !fixture.roster_finalizers,
                  "fairness cycle closes without native finalization");
            break;
        case 30:
            due_after_retry(context);
            fixture.clock_step = UINT64_C(10000000);
            break;
        case 31:
            CHECK(reaper->cycle_active && !reaper->pending &&
                  RXVM_REAPER_COUNTDOWN(context) == RXVM_REAPER_RETIREMENT_INTERVAL,
                  "cache-drain probe begins after a yielded slice without debt");
            remember_lifecycle(context);
            CHECK(rxvm_prepare(context) == 0 && fixture.roster_finalizers == 2 &&
                  !cached(ROSTER_PIN) && !cached(ROSTER_OTHER),
                  "real nested preparation drains cached native owners through ordinary cleanup");
            CHECK(reaper->cycle_active && !reaper->pending &&
                  RXVM_REAPER_COUNTDOWN(context) == RXVM_REAPER_RETIREMENT_INTERVAL &&
                  reaper->metrics.polls == fixture.lifecycle.polls &&
                  reaper->metrics.collections == fixture.lifecycle.collections,
                  "nested exit with only cycle-active state neither promotes debt nor runs a chunk");
            request_continuation(context);
            break;
        case 32:
            CHECK(!reaper->cycle_active &&
                  reaper->metrics.completed_cycles == fixture.lifecycle.completed_cycles + 1 &&
                  reaper->metrics.values_examined == fixture.lifecycle.values_examined,
                  "continuation safely completes its drained roster without stale value inspection");
            due_after_retry(context);
            break;
        case 33:
            remember_lifecycle(context);
            clear_binary_payload(fixture.global);
            request_continuation(context);
            break;
        case 34:
            CHECK(entry_errno == EDOM && !reaper->cycle_active && !reaper->pressure_active &&
                  !reaper->no_yield_level && !reaper->pending &&
                  reaper->metrics.low_cancellations == fixture.lifecycle.low_cancellations + 1 &&
                  reaper->metrics.aborted_cycles == fixture.lifecycle.aborted_cycles + 1 &&
                  reaper->metrics.completed_cycles == fixture.lifecycle.completed_cycles &&
                  reaper->metrics.collections == fixture.lifecycle.collections &&
                  reaper->metrics.header_visits == fixture.lifecycle.header_visits &&
                  reaper->metrics.values_examined == fixture.lifecycle.values_examined &&
                  reaper->metrics.no_yield_collections == fixture.lifecycle.no_yield_collections,
                  "LOW cancels before traversal, clears pressure and preserves native error without failed-cycle backoff");
            CHECK(set_binary(fixture.global, NULL, 256u * 1024u * 1024u) == 0,
                  "restore real pressure for catalogue and clock boundaries");
            rxvm_mutable_bin_ptr(fixture.global)[0] = 37;
            due_after_retry(context);
            break;
        case 35:
            {
                uint64_t generation = context->semantic_generation;
                size_t modules = context->num_modules;
                remember_lifecycle(context);
                rxvm_rebuild_graph_bindings(context);
                CHECK(context->semantic_generation != generation && context->num_modules == modules,
                      "real graph-binding rebuild changes generation without changing module count");
                request_continuation(context);
            }
            break;
        case 36:
            CHECK(!reaper->cycle_active &&
                  reaper->metrics.catalogue_aborts == fixture.lifecycle.catalogue_aborts + 1 &&
                  reaper->metrics.aborted_cycles == fixture.lifecycle.aborted_cycles + 1 &&
                  reaper->metrics.completed_cycles == fixture.lifecycle.completed_cycles &&
                  reaper->metrics.collections == fixture.lifecycle.collections &&
                  reaper->metrics.header_visits == fixture.lifecycle.header_visits &&
                  reaper->metrics.values_examined == fixture.lifecycle.values_examined &&
                  reaper->metrics.no_yield_collections == fixture.lifecycle.no_yield_collections &&
                  reaper->no_yield_level == fixture.lifecycle_level,
                  "same-count catalogue change aborts before stale rotor traversal without backoff escalation");
            due_after_retry(context);
            break;
        case 37:
            remember_lifecycle(context);
            request_continuation(context);
            fixture.fail_clock = 1;
            break;
        case 38:
            CHECK(entry_errno == EDOM && !reaper->cycle_active && reaper->clock_recovery &&
                  !reaper->pending && RXVM_REAPER_COUNTDOWN(context) == RXVM_REAPER_RETIREMENT_INTERVAL &&
                  reaper->metrics.clock_failures == fixture.lifecycle.clock_failures + 1 &&
                  reaper->metrics.aborted_cycles == fixture.lifecycle.aborted_cycles + 1 &&
                  reaper->metrics.completed_cycles == fixture.lifecycle.completed_cycles &&
                  reaper->metrics.collections == fixture.lifecycle.collections &&
                  reaper->metrics.pressure_checks == fixture.lifecycle.pressure_checks &&
                  reaper->metrics.header_visits == fixture.lifecycle.header_visits &&
                  reaper->metrics.values_examined == fixture.lifecycle.values_examined &&
                  reaper->metrics.no_yield_collections == fixture.lifecycle.no_yield_collections &&
                  reaper->no_yield_level == fixture.lifecycle_level,
                  "clock failure aborts before pressure or traversal, preserves error and does not escalate backoff");
            remember_lifecycle(context);
            fixture.clock_step = 0;
            fixture.now++;
            request_poll(context);
            break;
        case 39:
            CHECK(!reaper->cycle_active && !reaper->clock_recovery &&
                  reaper->next_base_ns == fixture.now + UINT64_C(2000000000) &&
                  reaper->next_retry_ns == reaper->next_base_ns &&
                  reaper->metrics.aborted_cycles == fixture.lifecycle.aborted_cycles &&
                  reaper->metrics.completed_cycles == fixture.lifecycle.completed_cycles &&
                  reaper->metrics.pressure_checks == fixture.lifecycle.pressure_checks &&
                  reaper->metrics.header_visits == fixture.lifecycle.header_visits &&
                  reaper->metrics.values_examined == fixture.lifecycle.values_examined,
                  "valid clock recovery rearms two-second admission without reading pressure or starting a cycle");
            break;
        default:
            CHECK(0, "unexpected fixture phase");
            break;
    }
    CHECK(!memory.invalid_frees && !memory.wrong_owner_allocations &&
          !memory.wrong_owner_resizes && !memory.wrong_owner_frees,
          "entered allocator has no ownership errors");
    set_int(result, phase == 0 ? (rxinteger)RXVM_REAPER_RETIREMENT_INTERVAL + 1 : 37);
    if (phase == 5 || phase == 33 || phase == 37) errno = EDOM;
}

int main(int argc, char **argv) {
    rxvm_runtime *runtime;
    rxvm_context *context;
    rxvm_memory_context *memory;
    rxvm_memory_stats final;
    int result = 0;
    if (argc != 2) {
        fprintf(stderr, "usage: test_vm_reaper fixture.rxbin\n");
        return 2;
    }
    memset(&fixture, 0, sizeof(fixture));
    fixture.phase = -1;
    rxvm_addfunc(fill, "reapertest.fill", "b", ".object", "kind=.int");
    rxvm_addfunc(control, "reapertest.control", "b", ".int", "phase=.int");
    rxvm_addfunc(nested_probe, "reapertest.nested_probe", "b", ".int", "");
    rxvm_addfunc(cycle_probe, "reapertest.cycle_probe", "b", ".int", "");
    rxvm_addfunc(raw_handler, "reapertest.raw_handler", "b", ".int", "event=.object");
    runtime = rxvm_runtime_create();
    context = runtime ? rxvm_context_create_in_runtime(runtime) : NULL;
    CHECK(context != NULL, "create private worker/runtime");
    if (!context) {
        if (runtime) (void)rxvm_runtime_destroy(runtime);
        return 1;
    }
    memory = rxvm_runtime_memory_context(runtime);
    {
        uint64_t converted = 73;
        CHECK(rxvm_reaper_counter_ns(12345u, 10000u, &converted) &&
              converted == UINT64_C(1234500000), "high-resolution counter converts fractional seconds");
        converted = 73;
        CHECK(!rxvm_reaper_counter_ns(1u, 0u, &converted) && converted == 73,
              "zero clock frequency fails without publishing a timestamp");
        CHECK(!rxvm_reaper_counter_ns(UINT64_MAX, 1u, &converted) && converted == 73,
              "clock conversion overflow fails without publishing a timestamp");
        CHECK(!rxvm_reaper_counter_ns(1u, 1u, NULL), "null clock output is rejected");
        CHECK(rxvm_reaper_counter_ns(UINT64_MAX - 1u, UINT64_MAX, &converted) &&
              converted == UINT64_C(999999999), "high-frequency fractional conversion stays below one second");
        CHECK(rxvm_reaper_counter_ns(UINT64_MAX / UINT64_C(1000000000), 1u, &converted) &&
              converted == (UINT64_MAX / UINT64_C(1000000000)) * UINT64_C(1000000000),
              "last representable whole-second conversion succeeds");
    }
#if UINTPTR_MAX == UINT64_MAX
    {
        /* One owned local plus a0; two globals are pointer mappings. The
         * established nominal twenty-argument window yields 688 bytes under UOR64 64B values. */
        size_t frame_bytes = sizeof(stack_frame) + 24u *
                (2u * sizeof(value *)) + 2u * sizeof(value);
        rxvm_memory_worker *previous = rxvm_memory_enter(context->worker.memory_worker);
        void *frame_class = rxvm_memory_alloc_bytes(NULL, frame_bytes);
        CHECK(frame_bytes == 688u && frame_class &&
              rxvm_memory_capacity(frame_class) == 1024u,
              "baseline one-local/two-global frame remains in the one-KiB class");
        if (frame_class)
            CHECK(rxvm_memory_release(frame_class) == RXVM_MEMORY_OK,
                  "frame-class oracle releases its managed allocation");
        rxvm_memory_leave(previous);
    }
#endif
    CHECK(rxvm_load_file(context, argv[1]) && rxldmodp(context) >= 0 &&
          rxvm_initialize(context) == 0, "prepare actual callable fixture");
    if (!fixture.failures) result = rxvm_call(context, "reapertest.run", 0, NULL);
    CHECK(result == 37 && fixture.phase == 39, "complete continuous-invocation oracle");
    CHECK(fixture.finalizers == 1, "one native marker finalizes exactly once");
    CHECK(fixture.payload_copies == 1 && fixture.payload_finalizers == 1 &&
          fixture.raw_callbacks == 1, "all callback-reentry routes complete exactly once");
    CHECK(fixture.roster_finalizers == 2, "ordinary final teardown owns both roster native markers");
    printf("VM_REAPER|phases=%d|collections=%" PRIu64 "|evicted=%" PRIu64
           "|released=%" PRIu64 "|native_skips=%" PRIu64 "|scratch_skips=%" PRIu64 "\n",
           fixture.phase + 1, context->reaper.metrics.collections,
           context->reaper.metrics.frames_evicted,
           context->reaper.metrics.bytes_released,
           context->reaper.metrics.native_skips,
           context->reaper.metrics.scratch_skips);
    rxvm_destroy(context);
    rxvm_memory_get_stats(memory, &final);
    CHECK(!final.live_allocations && !final.live_capacity_bytes &&
          !rxvm_runtime_worker_count(runtime), "teardown/unload leaves no owned storage");
    CHECK(rxvm_runtime_destroy(runtime) == 0, "runtime teardown reports no leaked allocations");
    clear_rxvmplugin_factories();
    if (!fixture.failures) puts("PASS: VM retained frame pressure relief");
    return fixture.failures ? 1 : 0;
}
