/* Automatic hotness discovery, bytecode-to-SSA analysis, and runtime execution
 * for the general-purpose RXVM JIT tier (CREXX_RXVM_JIT=auto). */
#include "rxvmintp.h"
#include "rxvmvars.h"
#include "rxvmref.h"
#include "rxdefs.h"
#include "rxflags.h"
#include "rxjtable.h"
#include "rxvmplugins/mc_decimal/mc_decimal.h"
#include "rxvm_jit_auto.h"
#include "rxvm_forge_nano_c90.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#ifndef CREXX_VM_SINGLE_THREADED
#include <pthread.h>
#define RXVM_AUTO_POSIX_BG 1
#endif
#endif

#ifdef RXVM_AUTO_POSIX_BG
#define AUTO_BG_HAS_DONE_RELAXED(st_) __atomic_load_n(&(st_)->bg_has_done, __ATOMIC_RELAXED)
#define AUTO_BG_HAS_DONE_ACQUIRE(st_) __atomic_load_n(&(st_)->bg_has_done, __ATOMIC_ACQUIRE)
#else
#define AUTO_BG_HAS_DONE_RELAXED(st_) 0
#define AUTO_BG_HAS_DONE_ACQUIRE(st_) 0
#endif

#ifndef CREXX_AOT_CC_DEFAULT
#define CREXX_AOT_CC_DEFAULT "cc"
#endif

_Static_assert(sizeof(rxvm_auto_callbacks) == RXVM_AUTO_CALLBACK_COUNT * sizeof(void *),
               "packed callback function-pointer table");

typedef struct auto_opcode_info {
    const char *fmt;
    FlowType flow;
    unsigned flags;
} auto_opcode_info;

static const auto_opcode_info g_op_info[OP_MAX_INSTRUCTIONS] = {
#define X(name, opcode, format, flow, flags, description) [OP_##name] = {format, flow, flags},
#include "rxops.h"
#undef X
};

static int (*g_loose_cmp_text)(const char *, size_t, const char *, size_t) = NULL;

enum {
    AUTO_PROC_UNSEEN = 0,
    AUTO_PROC_ELIGIBLE = 1,
    AUTO_PROC_REJECTED = 2,
    AUTO_PROC_COMPILED = 3,
    AUTO_PROC_COMPILING = 4
};

typedef struct auto_purity_edge {
    uint32_t callee_id;
    uint8_t param_src[4]; /* 0..3 = caller formal k; 253 = local int; 254 = local obj; 255 = unused/bad */
} auto_purity_edge;

typedef struct auto_proc_slot {
    proc_runtime *proc;
    module *mod;
    uint32_t proc_id;
    uint32_t heat;
    uint32_t calls_seen;
    uint32_t backedges_seen;
    uint8_t state;
    uint8_t pure_int_return;
    uint8_t max_formals_known;
    uint8_t max_formals;
    uint8_t uses_linkarg;
    uint8_t uses_fiber_op;
    uint8_t purity_analyzed;
    uint8_t local_effect_free;
    uint8_t local_int_return;
    uint8_t local_reads_heap;
    uint8_t local_bucket_mask;
    uint8_t local_param_kinds[4];
    uint8_t eff_effect_free;
    uint8_t eff_memo_kind;
    uint8_t eff_bucket_mask;
    uint8_t has_driver_loop;
    uint8_t driver_loop_checked;
    uint8_t overrides_num_ctx;
    uint8_t has_guard_tokens;
    uint8_t eff_param_kinds[4];
    uint16_t call_edge_count;
    uint16_t reject_reason;
    uint32_t init_num_hi;
    uint64_t init_num_lo;
    auto_purity_edge *call_edges;
    uint32_t owned_locals;
    uint32_t arg_reg;
    uint32_t nominal_slots;
} auto_proc_slot;

enum {
    AUTO_HASH_SLOTS = 32768
};

typedef struct auto_hash_entry {
    const bin_space *bspace;
    size_t start_pc;
    uint32_t proc_id_plus1;
} auto_hash_entry;

typedef struct deopt_num_record {
    stack_frame *frame;
    uint64_t num_lo;
    uint32_t num_hi;
} deopt_num_record;

struct decoded_proc_arena;
typedef struct auto_bg_job auto_bg_job;

/* A nested RXPA call may itself enter the VM. Keep the interpreter's
 * signal cell and the completed-call continuation local to each entry. */
typedef struct {
    value *signal;
    bin_code *return_pc;
    uint32_t resume_pc;
    int signalled;
    int instruction_error;
    int selected_interrupt;
} auto_native_scope;

struct rxvm_jit_auto_state {
    /* Must be first member so generated code's void *rt == &abi! */
    rxvm_auto_runtime_abi abi;

    rxvm_context *ctx;
    void *host_env;
    rxvm_auto_vm_hooks hooks;
    void *orc_session;
    int session_failed;

    uint64_t semantic_generation;
    size_t module_count;

    auto_hash_entry proc_hash[AUTO_HASH_SLOTS];

    uint32_t proc_count;
    uint32_t next_dyn_proc_id;
    auto_proc_slot procs[RXVM_AUTO_MAX_PROCS];
    uint8_t compiled_has_deopt[RXVM_AUTO_MAX_PROCS];
    uint8_t proc_overrides_num[RXVM_AUTO_MAX_PROCS];
    void **owned_fixed_slots[RXVM_AUTO_MAX_PROCS];

    uint64_t total_heat;
    uint64_t next_epoch_heat;
    uint32_t hot_threshold;
    uint32_t epoch_quantum;
    int opt_level;
    int async_enabled;
    int memo_enabled;
    int stats_enabled;
    const char *dump_object_path;
    const char *cache_dir;
    char cache_dir_buf[512];

    stack_frame *root_caller_frame;
    auto_native_scope *native_scope;
    struct proc_runtime *mru_be_proc;
    uint32_t mru_be_pid;
    value *work_scratch;
    value *omitted_zero_val;
    value *cold_ret_scratch[RXVM_AUTO_MAX_DEPTH];
    uint32_t cold_ret_depth;
    int ref_returned_in_run;
    numeric_context jit_num_ctx;
    proc_runtime *mru_dcall_proc;
    uint32_t mru_dcall_pid;

    /* Background ORC compiler worker */
#ifdef RXVM_AUTO_POSIX_BG
    pthread_t bg_thread;
    pthread_mutex_t bg_mu;
    pthread_cond_t bg_cv_req;
    pthread_cond_t bg_cv_done;
#endif
    int bg_mutex_ready;
    int bg_thread_started;
    int bg_stop;
    int bg_busy;
    volatile int bg_has_done;
    auto_bg_job *bg_pending_job;
    auto_bg_job *bg_done_job;

    /* Deopt reconstruction chain */
    stack_frame *deopt_bottom;
    stack_frame *deopt_top;
    stack_frame *pending_child;
    uint32_t deopt_leaf_pc;
    int deopt_oom;
    size_t deopt_num_count;
    deopt_num_record deopt_nums[512];

    /* Diagnostics */
    uint64_t aot_procs_loaded;
    uint64_t aot_packages_bound;
    uint64_t cpool_scans;
    uint64_t modules_digested;
    uint64_t batches_compiled;
    uint64_t batches_failed;
    uint64_t cache_hits_total;
    uint64_t procs_compiled;
    uint64_t memo_procs_compiled;
    uint64_t compile_ns;
    uint64_t bg_compile_ns;
    uint64_t root_calls_entered;
    uint64_t deopts_total;
    uint64_t cold_calls_total;
    uint64_t sync_cold_calls_total;
    uint64_t helper_calls_total;
    uint64_t deopt_op_counts[OP_MAX_INSTRUCTIONS];
    uint64_t helper_op_counts[OP_MAX_INSTRUCTIONS];
    uint32_t reject_op_counts[OP_MAX_INSTRUCTIONS];
    uint64_t proc_deopts[RXVM_AUTO_MAX_PROCS];
    uint64_t proc_root_entries[RXVM_AUTO_MAX_PROCS];
    uint16_t wf_procs[RXVM_AUTO_MAX_PROCS];
    uint8_t wf_proc_seen[RXVM_AUTO_MAX_PROCS];
    uint32_t wf_proc_count;

    int is_static_instance;
    uint8_t nano_forge_mode;
    uint8_t has_unmirrored_aot_pkg;
    uint32_t static_memo_used;
    uint32_t active_pid_count;
    uint32_t active_hslot_count;
    uint32_t active_pids[RXVM_AUTO_MAX_PROCS];
    uint16_t active_hslots[RXVM_AUTO_MAX_PROCS];
};

#define RXVM_AUTO_STATIC_MEMO_CAP 512u
static void *const g_empty_warm_frame_row[RXVM_AUTO_MAX_DEPTH] = {0};
static rxvm_jit_auto_state g_main_auto_state;
static rxvm_auto_memo_table g_static_memo_pool[RXVM_AUTO_STATIC_MEMO_CAP];

#if defined(_WIN32) && defined(_MSC_VER)
static volatile long g_main_auto_state_busy = 0;
static inline int try_claim_main_auto_state(void) {
    return InterlockedCompareExchange(&g_main_auto_state_busy, 1L, 0L) == 0L;
}
static inline void release_main_auto_state(void) {
    InterlockedExchange(&g_main_auto_state_busy, 0L);
}
#elif defined(CREXX_VM_SINGLE_THREADED)
static int g_main_auto_state_busy = 0;
static inline int try_claim_main_auto_state(void) {
    if (g_main_auto_state_busy) return 0;
    g_main_auto_state_busy = 1;
    return 1;
}
static inline void release_main_auto_state(void) {
    g_main_auto_state_busy = 0;
}
#else
static volatile int g_main_auto_state_busy = 0;
static inline int try_claim_main_auto_state(void) {
    int expected = 0;
    return __atomic_compare_exchange_n(&g_main_auto_state_busy, &expected, 1,
                                       0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}
static inline void release_main_auto_state(void) {
    __atomic_store_n(&g_main_auto_state_busy, 0, __ATOMIC_RELEASE);
}
#endif

static inline int auto_is_static_memo_table(const rxvm_auto_memo_table *tbl) {
    uintptr_t p = (uintptr_t)tbl;
    uintptr_t b = (uintptr_t)&g_static_memo_pool[0];
    uintptr_t e = (uintptr_t)&g_static_memo_pool[RXVM_AUTO_STATIC_MEMO_CAP];
    return p >= b && p < e;
}

static inline proc_runtime *auto_resolve_func_operand(const module *mod, size_t cell_idx) {
    if (!mod || !mod->segment.binary || cell_idx >= mod->segment.inst_size) return NULL;
    if (mod->execution_image) {
        return (proc_runtime *)mod->execution_image[cell_idx].handler;
    }
    size_t off = mod->segment.binary[cell_idx].index;
    if (off >= mod->segment.const_size) return NULL;
    return rxvm_get_module_runtime_procedure((module *)mod, off);
}

/* Resolve once against the canonical caller image. Execution images may
 * point at a provider entry, whose address and index are not portable. */
static uint32_t auto_native_ordinal(module *mod, size_t cell, const proc_runtime *callee) {
    if (!callee || !callee->native_invoker || callee->binarySpace ||
        callee->start == SIZE_MAX || !mod->procedures ||
        rxvm_native_requires_interpreter(callee)) return UINT32_MAX;
    proc_runtime *pe = rxvm_get_module_runtime_procedure(mod, mod->segment.binary[cell].index);
    if (!pe || pe < mod->procedures || pe >= mod->procedures + mod->procedure_count ||
        pe->native_invoker == NULL || pe->start == SIZE_MAX ||
        rxvm_native_requires_interpreter(pe)) return UINT32_MAX;
    size_t index = (size_t)(pe - mod->procedures);
    return index < UINT32_MAX ? (uint32_t)index : UINT32_MAX;
}

static void maybe_compile_batch(rxvm_jit_auto_state *st, rxvm_context *ctx);
static void maybe_compile_batch_ex(rxvm_jit_auto_state *st, rxvm_context *ctx, int force_sync);
static void drain_bg_done(rxvm_jit_auto_state *st);

static uint64_t auto_now_ns(void) {
#if defined(_WIN32)
    LARGE_INTEGER counter, freq;
    if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0 &&
        QueryPerformanceCounter(&counter) && counter.QuadPart >= 0) {
        uint64_t sec = (uint64_t)counter.QuadPart / (uint64_t)freq.QuadPart;
        uint64_t rem = (uint64_t)counter.QuadPart % (uint64_t)freq.QuadPart;
        return sec * UINT64_C(1000000000) + (rem * UINT64_C(1000000000)) / (uint64_t)freq.QuadPart;
    }
    return 0;
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
        return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
    return 0;
#else
    return 0;
#endif
}

static size_t fmt_word_width(const char *fmt) {
    return fmt ? (1u + strlen(fmt)) : 1u;
}

/* In RXAS 1.0 each conditional branch with a binary operand carries an
 * absolute jump table. JUMPBS uses operand three, the rest operand two.
 * The lean runtime has the opcode catalogue but no rxopmeta dependency. */
static size_t auto_jtable_operand(unsigned op) {
    const char *fmt = g_op_info[op].fmt;
    const char *table = g_op_info[op].flow == FLOW_COND ? strchr(fmt, 'B') : NULL;
    return table ? (size_t)(table - fmt) + 1u : 0u;
}

static int collect_jtable_targets(const string_constant *tbl, size_t inst_size,
                                  uint32_t start, uint32_t end, uint32_t ft_pc,
                                  uint32_t **out_pcs, uint32_t *out_count);

static void detect_proc_entry_num_override(rxvm_jit_auto_state *st, auto_proc_slot *s) {
    const proc_runtime *p = s->proc;
    const module *m = s->mod;
    if (!p || !m || !p->binarySpace || p->start == SIZE_MAX ||
        p->end <= p->start || p->end > p->binarySpace->inst_size) {
        return;
    }
    const bin_code *code = p->binarySpace->binary;
    size_t pc = p->start;
    size_t steps = 0;
    size_t num_pc = SIZE_MAX;
    uint64_t num_lo = 0;
    uint32_t num_hi = 0;

    while (pc < p->end && steps < 8u) {
        unsigned op = code[pc].instruction.opcode;
        if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) return;
        size_t w = fmt_word_width(g_op_info[op].fmt);
        if (pc + w > p->end) return;

        if (op == OP_CNOP) {
            pc += w;
            steps++;
            continue;
        }
        if (op == OP_CHECKINIT_REG) {
            if (code[pc + 1u].index >= s->nominal_slots) return;
            pc += w;
            steps++;
            continue;
        }
        if (op == OP_NUMSCI_INT_INT_INT || op == OP_NUMENG_INT_INT_INT) {
            int64_t dig = code[pc + 1u].iconst;
            int64_t cas = code[pc + 2u].iconst;
            int64_t std = code[pc + 3u].iconst;
            if (dig < 5 || dig > INT32_MAX || cas < 1 || cas > 2 || std < 1 || std > 2)
                return;
            uint32_t form = (op == OP_NUMENG_INT_INT_INT) ? 2u : 1u;
            num_lo = (uint64_t)(uint32_t)dig;
            num_hi = (form & 0xffu) |
                     (((uint32_t)cas & 0xffu) << 8) |
                     (((uint32_t)std & 0xffu) << 16);
            num_pc = pc;
            break;
        }
        return;
    }
    if (num_pc == SIZE_MAX) return;

    if (num_pc > p->start) {
        /* Ensure no branch or jump-table target lands inside (start, num_pc]. */
        const unsigned char *cpool = m->segment.const_pool;
        for (size_t cpc = p->start; cpc < p->end; ) {
            unsigned op = code[cpc].instruction.opcode;
            if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) return;
            const char *fmt = g_op_info[op].fmt;
            size_t w = fmt_word_width(fmt);
            if (cpc + w > p->end) return;
            for (size_t k = 0; fmt[k]; ++k) {
                if (fmt[k] == 'L') {
                    size_t tgt = code[cpc + k + 1u].index;
                    if (tgt > p->start && tgt <= num_pc) return;
                }
            }
            size_t table = auto_jtable_operand(op);
            if (table) {
                if (!cpool) return;
                const string_constant *tbl = (const string_constant *)(cpool + code[cpc + table].index);
                uint32_t *jt_pcs = NULL;
                uint32_t jt_n = 0;
                if (!collect_jtable_targets(tbl, p->binarySpace->inst_size,
                                            (uint32_t)p->start, (uint32_t)p->end,
                                            (uint32_t)(cpc + w), &jt_pcs, &jt_n)) {
                    return;
                }
                for (uint32_t ji = 0; ji < jt_n; ++ji) {
                    if (jt_pcs[ji] > p->start && jt_pcs[ji] <= num_pc) {
                        free(jt_pcs);
                        return;
                    }
                }
                free(jt_pcs);
            }
            cpc += w;
        }
    }

    s->overrides_num_ctx = 1u;
    s->init_num_lo = num_lo;
    s->init_num_hi = num_hi;
    if (s->proc_id < RXVM_AUTO_MAX_PROCS) {
        st->proc_overrides_num[s->proc_id] = 1u;
    }
}

static uint32_t init_proc_slot_at(rxvm_jit_auto_state *st,
                                  proc_runtime *canon,
                                  size_t hslot,
                                  uint32_t id,
                                  const rxvm_forge_snap_proc *snap_proc) {
    if (id >= RXVM_AUTO_MAX_PROCS) return UINT32_MAX;
    module *mod = canon->binarySpace->module;
    if (id + 1u > st->proc_count) st->proc_count = id + 1u;
    if (st->proc_hash[hslot].proc_id_plus1 == 0 &&
        st->active_hslot_count < RXVM_AUTO_MAX_PROCS) {
        st->active_hslots[st->active_hslot_count++] = (uint16_t)hslot;
    }
    st->proc_hash[hslot].bspace = canon->binarySpace;
    st->proc_hash[hslot].start_pc = canon->start;
    st->proc_hash[hslot].proc_id_plus1 = id + 1u;
    if (st->active_pid_count < RXVM_AUTO_MAX_PROCS) {
        st->active_pids[st->active_pid_count++] = id;
    }

    auto_proc_slot *s = &st->procs[id];
    memset(s, 0, sizeof(*s));
    s->proc = canon;
    s->mod = mod;
    s->proc_id = id;
    s->owned_locals = (uint32_t)rxvm_owned_local_count(canon);
    s->arg_reg = (uint32_t)canon->locals + (uint32_t)canon->binarySpace->globals + 1u;
    s->nominal_slots = s->arg_reg + RXVM_AUTO_MAX_ARGS;
    if (canon->start == SIZE_MAX || canon->end <= canon->start ||
        canon->end > canon->binarySpace->inst_size ||
        canon->locals < 0 || canon->binarySpace->globals < 0 ||
        s->nominal_slots > 1024u || (canon->end - canon->start) > 24576u) {
        s->reject_reason = (s->nominal_slots > 1024u) ? 60001u
                         : ((canon->end - canon->start) > 24576u) ? 60002u : 60000u;
        s->state = AUTO_PROC_REJECTED;
    } else {
        s->state = AUTO_PROC_ELIGIBLE;
        if (snap_proc) {
            s->has_guard_tokens = snap_proc->has_guard_tokens;
            s->overrides_num_ctx = snap_proc->overrides_num_ctx;
            s->init_num_lo = snap_proc->init_num_lo;
            s->init_num_hi = snap_proc->init_num_hi;
            if (s->overrides_num_ctx) {
                st->proc_overrides_num[id] = 1u;
            }
        } else {
            detect_proc_entry_num_override(st, s);
        }
    }
    return id;
}

static uint32_t ensure_proc_id_at_ex(rxvm_jit_auto_state *st,
                                     proc_runtime *proc,
                                     uint32_t forced_id,
                                     const rxvm_forge_snap_proc *snap_proc) {
    if (!proc || !proc->binarySpace || !proc->binarySpace->module ||
        proc->binarySpace->module->native || proc->start == SIZE_MAX ||
        forced_id >= RXVM_AUTO_MAX_PROCS) {
        return UINT32_MAX;
    }
    const bin_space *bs = proc->binarySpace;
    const size_t spc = proc->start;
    const size_t mask = AUTO_HASH_SLOTS - 1u;
    uint64_t h = (((uint64_t)(uintptr_t)bs >> 4) * UINT64_C(11400714819323198485)) ^
                 ((uint64_t)spc * UINT64_C(14029467366897019727));
    size_t hslot = (size_t)(h & mask);
    while (st->proc_hash[hslot].proc_id_plus1 != 0) {
        if (st->proc_hash[hslot].bspace == bs && st->proc_hash[hslot].start_pc == spc) {
            return st->proc_hash[hslot].proc_id_plus1 - 1u;
        }
        hslot = (hslot + 1u) & mask;
    }
    if (st->procs[forced_id].proc != NULL) return UINT32_MAX;
    return init_proc_slot_at(st, proc, hslot, forced_id, snap_proc);
}

static uint32_t ensure_proc_id_at(rxvm_jit_auto_state *st, proc_runtime *proc, uint32_t forced_id) {
    return ensure_proc_id_at_ex(st, proc, forced_id, NULL);
}

static uint32_t ensure_proc_id(rxvm_jit_auto_state *st, proc_runtime *proc) {
    if (!proc || !proc->binarySpace || !proc->binarySpace->module ||
        proc->binarySpace->module->native || proc->start == SIZE_MAX) {
        return UINT32_MAX;
    }
    const bin_space *bs = proc->binarySpace;
    const size_t spc = proc->start;
    const size_t mask = AUTO_HASH_SLOTS - 1u;
    uint64_t h = (((uint64_t)(uintptr_t)bs >> 4) * UINT64_C(11400714819323198485)) ^
                 ((uint64_t)spc * UINT64_C(14029467366897019727));
    size_t hslot = (size_t)(h & mask);
    while (st->proc_hash[hslot].proc_id_plus1 != 0) {
        if (st->proc_hash[hslot].bspace == bs && st->proc_hash[hslot].start_pc == spc) {
            return st->proc_hash[hslot].proc_id_plus1 - 1u;
        }
        hslot = (hslot + 1u) & mask;
    }
    while (st->next_dyn_proc_id < RXVM_AUTO_MAX_PROCS &&
           st->procs[st->next_dyn_proc_id].proc != NULL) {
        st->next_dyn_proc_id++;
    }
    if (st->next_dyn_proc_id >= RXVM_AUTO_MAX_PROCS) return UINT32_MAX;
    uint32_t id = st->next_dyn_proc_id++;
    return init_proc_slot_at(st, proc, hslot, id, NULL);
}

static uint32_t lookup_existing_proc_id(const rxvm_jit_auto_state *st, const proc_runtime *proc) {
    if (!proc || !proc->binarySpace || !proc->binarySpace->module ||
        proc->binarySpace->module->native || proc->start == SIZE_MAX) {
        return UINT32_MAX;
    }
    const bin_space *bs = proc->binarySpace;
    const size_t spc = proc->start;
    const size_t mask = AUTO_HASH_SLOTS - 1u;
    uint64_t h = (((uint64_t)(uintptr_t)bs >> 4) * UINT64_C(11400714819323198485)) ^
                 ((uint64_t)spc * UINT64_C(14029467366897019727));
    size_t hslot = (size_t)(h & mask);
    while (st->proc_hash[hslot].proc_id_plus1 != 0) {
        if (st->proc_hash[hslot].bspace == bs && st->proc_hash[hslot].start_pc == spc) {
            return st->proc_hash[hslot].proc_id_plus1 - 1u;
        }
        hslot = (hslot + 1u) & mask;
    }
    return UINT32_MAX;
}

/* Fixed and counted calls share the same binding decision. Only bytecode
 * targets have a global compiler procedure ID. */
static rxvm_auto_op auto_call_target(rxvm_jit_auto_state *st, module *mod, size_t cell,
                                     proc_runtime *callee, uint32_t *id) {
    *id = auto_native_ordinal(mod, cell, callee);
    if (*id != UINT32_MAX) return AUTO_OP_CALL_NATIVE;
    if (!callee || !callee->binarySpace || callee->start == SIZE_MAX ||
        callee->end <= callee->start || callee->end > callee->binarySpace->inst_size)
        return AUTO_OP_DEOPT;
    *id = ensure_proc_id(st, callee);
    return *id == UINT32_MAX ? AUTO_OP_DEOPT : AUTO_OP_CALL_DIRECT;
}

static uint32_t max_formal_args_of(rxvm_jit_auto_state *st, proc_runtime *cal) {
    if (!cal || !cal->binarySpace || cal->start == SIZE_MAX ||
        cal->end <= cal->start || cal->end > cal->binarySpace->inst_size ||
        cal->locals < 0 || cal->binarySpace->globals < 0) {
        return RXVM_AUTO_MAX_ARGS;
    }
    uint32_t cid = ensure_proc_id(st, cal);
    if (cid != UINT32_MAX && st->procs[cid].max_formals_known) {
        return st->procs[cid].max_formals;
    }
    const uint32_t cal_arg_reg = (uint32_t)cal->locals + (uint32_t)cal->binarySpace->globals + 1u;
    const bin_code *cc = cal->binarySpace->binary;
    uint32_t mf = 0;
    for (size_t cpc = cal->start; cpc < cal->end; ) {
        unsigned cop = cc[cpc].instruction.opcode;
        if (cop >= OP_MAX_INSTRUCTIONS || !g_op_info[cop].fmt) {
            mf = RXVM_AUTO_MAX_ARGS;
            break;
        }
        if (cop == OP_LINKARG_REG_INT || cop == OP_LINKARG_REG_REG_INT) {
            if (cid != UINT32_MAX) st->procs[cid].uses_linkarg = 1;
            mf = RXVM_AUTO_MAX_ARGS;
            break;
        }
        if (cop == OP_FIBERFORK_REG_REG_INT_REG || cop == OP_FIBERFORK_REG_REG_PROC_REG ||
            cop == OP_FIBERPARK_REG_REG_REG || cop == OP_FIBERYIELD_REG_REG) {
            if (cid != UINT32_MAX) st->procs[cid].uses_fiber_op = 1;
        }
        const char *cf = g_op_info[cop].fmt;
        size_t cw = fmt_word_width(cf);
        if (cpc + cw > cal->end) {
            mf = RXVM_AUTO_MAX_ARGS;
            break;
        }
        for (size_t k = 0; cf[k]; ++k) {
            if (cf[k] == 'R') {
                size_t r = cc[cpc + k + 1u].index;
                if (r >= cal_arg_reg) {
                    uint32_t ord = (uint32_t)(r - cal_arg_reg) + 1u;
                    if (ord > mf) mf = ord;
                }
            }
        }
        if (cop == OP_CALL_REG_FUNC_REG &&
            cc[cpc + 3].index + 1u >= cal_arg_reg) {
            mf = RXVM_AUTO_MAX_ARGS;
            break;
        }
        if (mf >= RXVM_AUTO_MAX_ARGS) {
            mf = RXVM_AUTO_MAX_ARGS;
            break;
        }
        cpc += cw;
    }
    if (mf > RXVM_AUTO_MAX_ARGS) mf = RXVM_AUTO_MAX_ARGS;
    if (cid != UINT32_MAX) {
        st->procs[cid].max_formals = (uint8_t)mf;
        st->procs[cid].max_formals_known = 1;
    }
    return mf;
}

/* --- Numeric Context, Math & Runtime Callbacks Invoked by Generated Native Code --- */

static inline void auto_pack_num_ctx(const numeric_context *nc, uint64_t *out_lo, uint32_t *out_hi) {
    uint32_t dig = (uint32_t)(int32_t)nc->digits;
    uint32_t fuz = (uint32_t)(int32_t)nc->fuzz;
    *out_lo = (uint64_t)dig | ((uint64_t)fuz << 32);
    *out_hi = ((uint32_t)nc->form & 0xffu) |
              (((uint32_t)nc->casetype & 0xffu) << 8) |
              (((uint32_t)nc->standard & 0xffu) << 16);
}

static inline void auto_unpack_num_ctx(uint64_t num_lo, uint32_t num_hi, numeric_context *nc) {
    nc->digits = (int)(int32_t)(uint32_t)(num_lo & 0xffffffffu);
    nc->fuzz = (int)(int32_t)(uint32_t)(num_lo >> 32);
    nc->form = (numeric_form)(num_hi & 0xffu);
    nc->casetype = (case_type)((num_hi >> 8) & 0xffu);
    nc->standard = (numeric_standard)((num_hi >> 16) & 0xffu);
}

static inline decplugin *auto_sync_decplugin(rxvm_jit_auto_state *st, int *out_is_mc) {
    stack_frame *rcf = st->root_caller_frame;
    if (!rcf || !rcf->decimal) return NULL;
    auto_unpack_num_ctx(st->abi.num_lo, st->abi.num_hi, &st->jit_num_ctx);
    decplugin *dec = rcf->decimal;
    dec->num_context = &st->jit_num_ctx;
    int is_mc = rcf->decimal_is_builtin_mc != 0;
    if (!is_mc) {
        dec->syncNumericContext(dec);
    }
    *out_is_mc = is_mc;
    return dec;
}

static inline void auto_commit_decimal_scratch(value *dst, value *scratch) {
    if (rxvm_value_is_fast_decimal(scratch)) {
        uint8_t keep_ref;
        if (dst->kind > RXVM_VAL_CSTR || rxvm_val_has_diag(dst)) {
            clear_value_contents(dst);
        } else if (dst->kind == RXVM_VAL_DEC_FAST) {
            rxvm_clear_dec_fast_type_override(dst);
        }
        keep_ref = (uint8_t)(dst->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);
        dst->kind = RXVM_VAL_DEC_FAST;
        dst->val_flags = (uint8_t)(keep_ref |
                (scratch->val_flags & (uint8_t)~RXVM_VAL_FLAG_PERSISTENT_MASK));
        dst->meta_i16 = scratch->meta_i16;
        dst->u.dec_fast_coeff = scratch->u.dec_fast_coeff;
        scratch->kind = RXVM_VAL_NONE;
        scratch->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
        scratch->meta_i16 = 0;
        scratch->u.int_value = 0;
    } else if (scratch->kind == RXVM_VAL_DEC_HEAP) {
        if (dst->kind == RXVM_VAL_DEC_HEAP) {
            void *tmp;
            if (rxvm_val_has_diag(dst)) rxvm_value_clear_diag_attachment(dst);
            tmp = dst->u.decimal_value;
            dst->u.decimal_value = scratch->u.decimal_value;
            scratch->u.decimal_value = tmp;
            dst->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
            dst->meta_i16 = 0;
            if (scratch->u.decimal_value) {
                rxvm_decimal_metadata *shdr =
                        rxvm_value_decimal_header_from_data(scratch->u.decimal_value);
                if (shdr) shdr->length = 0u;
            } else {
                scratch->kind = RXVM_VAL_NONE;
            }
        } else {
            if (dst->kind > RXVM_VAL_CSTR || dst->kind == RXVM_VAL_DEC_FAST ||
                rxvm_val_has_diag(dst)) {
                clear_value_contents(dst);
            }
            dst->kind = RXVM_VAL_DEC_HEAP;
            dst->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
            dst->meta_i16 = 0;
            dst->u.decimal_value = scratch->u.decimal_value;
            scratch->kind = RXVM_VAL_NONE;
            scratch->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
            scratch->meta_i16 = 0;
            scratch->u.decimal_value = NULL;
        }
    } else {
        clear_value_contents(dst);
    }
}

static int auto_classify_rxmath_call(const proc_runtime *cal, uint32_t *out_op, uint32_t *out_arity) {
    if (!cal || cal->binarySpace != NULL || cal->start == SIZE_MAX || !cal->name) return 0;
    const char *fn = NULL;
    if (strncmp(cal->name, "rxmath.", 7) == 0) fn = cal->name + 7;
    else if (strncmp(cal->name, "rxfloat.", 8) == 0) fn = cal->name + 8;
    else return 0;

    static const struct {
        const char *name;
        uint8_t op;
        uint8_t arity;
    } tbl[] = {
        {"sqrt",   AUTO_FMATH_SQRT,   1},
        {"fabs",   AUTO_FMATH_FABS,   1},
        {"sin",    AUTO_FMATH_SIN,    1},
        {"cos",    AUTO_FMATH_COS,    1},
        {"tan",    AUTO_FMATH_TAN,    1},
        {"asin",   AUTO_FMATH_ASIN,   1},
        {"acos",   AUTO_FMATH_ACOS,   1},
        {"atan",   AUTO_FMATH_ATAN,   1},
        {"atan2",  AUTO_FMATH_ATAN2,  2},
        {"sinh",   AUTO_FMATH_SINH,   1},
        {"cosh",   AUTO_FMATH_COSH,   1},
        {"tanh",   AUTO_FMATH_TANH,   1},
        {"asinh",  AUTO_FMATH_ASINH,  1},
        {"acosh",  AUTO_FMATH_ACOSH,  1},
        {"atanh",  AUTO_FMATH_ATANH,  1},
        {"exp",    AUTO_FMATH_EXP,    1},
        {"exp2",   AUTO_FMATH_EXP2,   1},
        {"expm1",  AUTO_FMATH_EXPM1,  1},
        {"log",    AUTO_FMATH_LOG,    1},
        {"log2",   AUTO_FMATH_LOG2,   1},
        {"log10",  AUTO_FMATH_LOG10,  1},
        {"log1p",  AUTO_FMATH_LOG1P,  1},
        {"ceil",   AUTO_FMATH_CEIL,   1},
        {"floor",  AUTO_FMATH_FLOOR,  1},
        {"round",  AUTO_FMATH_ROUND,  1},
        {"trunc",  AUTO_FMATH_TRUNC,  1},
        {"cbrt",   AUTO_FMATH_CBRT,   1},
        {"erf",    AUTO_FMATH_ERF,    1},
        {"erfc",   AUTO_FMATH_ERFC,   1},
        {"tgamma", AUTO_FMATH_TGAMMA, 1},
        {"lgamma", AUTO_FMATH_LGAMMA, 1},
        {"pow",    AUTO_FMATH_POW,    2},
        {"fmod",   AUTO_FMATH_FMOD,   2},
        {"hypot",  AUTO_FMATH_HYPOT,  2},
        {"pow10",  AUTO_FMATH_POW10,  1},
        {"pi",     AUTO_FMATH_PI,     0},
        {"euler",  AUTO_FMATH_EULER,  0},
    };
    for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); ++i) {
        if (strcmp(fn, tbl[i].name) == 0) {
            *out_op = tbl[i].op;
            *out_arity = tbl[i].arity;
            return 1;
        }
    }
    return 0;
}

static void *cb_acquire_warm_frame(void *raw_rt, uint32_t proc_id, uint32_t depth) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    if (proc_id >= st->proc_count || depth >= RXVM_AUTO_MAX_DEPTH ||
        !st->abi.warm_frames[proc_id]) return NULL;
    if (st->abi.warm_frames[proc_id] == (void **)g_empty_warm_frame_row) {
        void **row = (void **)calloc(RXVM_AUTO_MAX_DEPTH, sizeof(void *));
        if (!row) return NULL;
        st->abi.warm_frames[proc_id] = row;
    }
    proc_runtime *proc = st->procs[proc_id].proc;
    int alloc_argc = RXVM_AUTO_MAX_ARGS;
    if (st->procs[proc_id].arg_reg + (size_t)alloc_argc < st->procs[proc_id].nominal_slots) {
        alloc_argc = (int)(st->procs[proc_id].nominal_slots - st->procs[proc_id].arg_reg);
    }
    stack_frame *wf = st->hooks.alloc_frame(proc, alloc_argc, st->root_caller_frame);
    if (!wf) return NULL;
    {
        size_t a1_idx = (size_t)st->procs[proc_id].arg_reg;
        for (size_t j = a1_idx; j < wf->nominal_number_locals; ++j) {
            wf->locals[j] = NULL;
            wf->baselocals[j] = NULL;
        }
    }
    wf->parent = NULL;
    wf->interrupt_table = NULL;
    wf->interrupt_table_owned = 0;
    wf->reaper_grace_seen = 0;
    st->abi.warm_frames[proc_id][depth] = wf;
    if (!st->wf_proc_seen[proc_id]) {
        st->wf_proc_seen[proc_id] = 1;
        st->wf_procs[st->wf_proc_count++] = (uint16_t)proc_id;
    }
    return wf;
}

static void cb_release_warm_frame_slow(void *raw_rt, void *raw_wf) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    stack_frame *wf = (stack_frame *)raw_wf;
    st->abi.global_epoch++;
    if (wf) st->hooks.clean_warm_frame(wf);
}

static void cb_store_scalar_return(void *raw_ret_cell, int64_t val) {
    value *dst = (value *)raw_ret_cell;
    if (!dst) return;
    if (__builtin_expect(!rxvm_val_is_fast_overwrite_clean(dst), 0)) {
        clear_value_contents(dst);
    }
    dst->status.all_type_flags = 0u;
    dst->kind = RXVM_VAL_INT64;
    dst->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
    dst->meta_i16 = 0;
    dst->u.int_value = (rxinteger)val;
}

static void cb_store_float_return(void *raw_ret_cell, double val) {
    value *dst = (value *)raw_ret_cell;
    if (!dst) return;
    if (__builtin_expect(!rxvm_val_is_fast_overwrite_clean(dst), 0)) {
        clear_value_contents(dst);
    }
    dst->status.all_type_flags = 0u;
    dst->kind = RXVM_VAL_FLOAT64;
    dst->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
    dst->meta_i16 = 0;
    dst->u.float_value = val;
}

static int64_t cb_get_int_slow(const void *raw_val) {
    return (int64_t)rxvm_get_int((const value *)raw_val);
}

static inline int auto_value_may_carry_ref(const rxvm_jit_auto_state *st, const value *v) {
    if (!v) return 0;
    if (v->kind == RXVM_VAL_REF || rxvm_val_has_ref_target(v)) return 1;
    if (v->kind == RXVM_VAL_STEM) return st->ctx && st->ctx->references.active_count != 0;
    return rxvm_num_attrs(v) != 0u && st->ctx && st->ctx->references.active_count != 0;
}

static inline void auto_mark_active_heap_handle_dirty(rxvm_jit_auto_state *st) {
    for (uint32_t wi = 0; wi < st->wf_proc_count; ++wi) {
        uint32_t p = st->wf_procs[wi];
        uint32_t dp = st->abi.proc_depth[p];
        if (dp > 0 && st->abi.warm_frames[p] &&
            st->abi.warm_frames[p] != (void **)g_empty_warm_frame_row) {
            for (uint32_t k = 0; k < dp && k < RXVM_AUTO_MAX_DEPTH; ++k) {
                stack_frame *awf = (stack_frame *)st->abi.warm_frames[p][k];
                if (awf) awf->reference_lifetime_flags |= RXVM_JIT_HEAP_HANDLE_DIRTY;
            }
        }
    }
    for (stack_frame *af = st->root_caller_frame; af; af = af->parent) {
        af->reference_lifetime_flags |= RXVM_JIT_HEAP_HANDLE_DIRTY;
    }
}

static void cb_store_boxed_return(void *raw_rt, void *raw_ret, void *raw_src, void *raw_wf) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    value *dst = (value *)raw_ret;
    value *src = (value *)raw_src;
    int src_noalias = ((uintptr_t)raw_wf & (uintptr_t)1u) != 0u;
    stack_frame *wf = (stack_frame *)((uintptr_t)raw_wf & ~(uintptr_t)1u);
    if (!dst || !src || dst == src) return;

    if (__builtin_expect(rxvm_val_is_fast_overwrite_clean(dst) &&
                         rxvm_val_is_fast_overwrite_clean(src), 1)) {
        uint8_t keep_ref = (uint8_t)(dst->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);
        dst->status = src->status;
        dst->kind = src->kind;
        dst->val_flags = (uint8_t)(keep_ref |
                (src->val_flags & (uint8_t)~RXVM_VAL_FLAG_PERSISTENT_MASK));
        dst->meta_i16 = src->meta_i16;
        if (src->kind <= RXVM_VAL_DEC_FAST &&
            (src->kind == RXVM_VAL_DEC_FAST ||
             (src->val_flags & RXVM_VAL_FLAG_MEMO_STR) == 0u)) {
            dst->u.int_value = src->u.int_value;
        } else if (src->kind == RXVM_VAL_CSTR) {
            dst->u.cstr = src->u.cstr;
#ifndef NUTF8
#if UINTPTR_MAX == UINT64_MAX
            dst->u.cstr.cache_byte_pos = 0u;
            dst->u.cstr.cache_char_pos = 0u;
#else
            rxvm_cstr_cache_reset(dst);
#endif
#endif
        } else {
            dst->u.sso = src->u.sso;
#ifndef NUTF8
            if (src->kind == RXVM_VAL_SSO) {
                dst->u.sso.cache_byte_pos = 0u;
                dst->u.sso.cache_char_pos = 0u;
            }
#endif
        }
        if (__builtin_expect((dst->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
            auto_mark_active_heap_handle_dirty(st);
        }
        return;
    }

    int ref_res = (wf && (wf->reference_lifetime_flags & RXVM_JIT_REFERENCE_DIRTY)) ||
                  auto_value_may_carry_ref(st, src);
    if (__builtin_expect(src_noalias, 1)) {
        copy_value_noalias(dst, src);
    } else {
        copy_value(dst, src);
    }
    if (__builtin_expect((dst->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
        auto_mark_active_heap_handle_dirty(st);
    }
    if (ref_res) {
        st->ref_returned_in_run = 1;
    }
}

static int32_t cb_seq_const_slow(const void *raw_val, const char *str, uint32_t len) {
    const value *v = (const value *)raw_val;
    if (!v || rxvm_str_len(v) != len) return 0;
    return len == 0 || memcmp(rxvm_str_ptr(v), str, len) == 0 ? 1 : 0;
}

static int32_t cb_req_const_slow(const void *raw_val, const char *str, uint32_t len, int32_t non_num) {
    const value *v = (const value *)raw_val;
    if (!v) return 0;
    if (non_num) {
        const char *lp = rxvm_str_ptr(v);
        size_t ll = rxvm_str_len(v);
        size_t rl = len;
        while (rl > 0 && str[rl - 1] == ' ') rl--;
        if (ll < rl) return 0;
        if (rl > 0 && memcmp(lp, str, rl) != 0) return 0;
        for (size_t i = rl; i < ll; ++i) {
            if (lp[i] != ' ') return 0;
        }
        return 1;
    }
    return g_loose_cmp_text && g_loose_cmp_text(rxvm_str_ptr(v), rxvm_str_len(v), str, len) == 0 ? 1 : 0;
}

/* VM_HELPER subop. Unclassified callbacks may decline successful inputs. */
enum { AUTO_HELPER_SYNCHRONOUS = 1 };

static int32_t cb_exec_helper(void *raw_rt, uint32_t proc_id, uint32_t pc, uint32_t packed_opcode,
                              void *raw_v0, void *raw_v1, void *raw_v2, void *raw_v3, int64_t imm) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    if (proc_id >= st->proc_count) return RXVM_AUTO_HELPER_DEOPT;
    if (packed_opcode == RXVM_AUTO_POLL_COMPACT) {
        assert(st->native_scope && st->hooks.poll_compact && st->host_env);
        st->native_scope->selected_interrupt = st->hooks.poll_compact(
                st->host_env, st->root_caller_frame, st->procs[proc_id].mod, pc);
        return st->native_scope->selected_interrupt;
    }
    st->helper_calls_total++;
    uint32_t hflags = packed_opcode >> 24;
    uint32_t opcode = packed_opcode & 0x00ffffffu;
    if (opcode < OP_MAX_INSTRUCTIONS) st->helper_op_counts[opcode]++;
    int unboxed_r0 = (hflags & 4u) != 0;
    proc_runtime *proc = st->procs[proc_id].proc;
    module *mod = st->procs[proc_id].mod;
    const bin_code *inst = mod->segment.binary + pc;
    const unsigned char *cpool = mod->segment.const_pool;
    value *v0 = unboxed_r0 ? NULL : (value *)raw_v0;
    value *v1 = (value *)raw_v1;
    value *v2 = (value *)raw_v2;
    value *v3 = (value *)raw_v3;

    #define WRITE_HELPER_INT(val_) do { \
        rxinteger wi_ = (rxinteger)(val_); \
        if (unboxed_r0) { \
            st->abi.helper_int_out = (int64_t)wi_; \
        } else { \
            if (!v0) return RXVM_AUTO_HELPER_DEOPT; \
            set_int(v0, wi_); \
        } \
    } while (0)

    switch (opcode) {
        case OP_LOAD_REG_STRING: {
            if (!v0) return RXVM_AUTO_HELPER_DEOPT;
            string_constant *cs = (string_constant *)(cpool + inst[2].index);
            set_const_string(v0, cs);
            return 0;
        }
        case OP_LOAD_REG_BINARY: {
            if (!v0) return RXVM_AUTO_HELPER_DEOPT;
            string_constant *cs = (string_constant *)(cpool + inst[2].index);
            return set_binary(v0, cs->string, cs->string_len) == 0 ? 0 : RXVM_AUTO_HELPER_DEOPT;
        }
        case OP_SCOPY_REG_REG:
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            copy_string_value(v0, v1);
            return 0;
        case OP_BCOPY_REG_REG:
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            copy_binary_value(v0, v1);
            return 0;
        case OP_SETFLAGS_REG_INT:
            auto_mark_active_heap_handle_dirty(st);
            return 0;
        case OP_COPY_REG_REG: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            copy_value(v0, v1);
            if (__builtin_expect((v0->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
                auto_mark_active_heap_handle_dirty(st);
            }
            if (auto_value_may_carry_ref(st, v0)) {
                uint32_t d = st->abi.proc_depth[proc_id];
                if (d > 0 && st->abi.warm_frames[proc_id]) {
                    stack_frame *wf = (stack_frame *)st->abi.warm_frames[proc_id][d - 1];
                    if (wf) wf->reference_lifetime_flags |= RXVM_JIT_REFERENCE_DIRTY;
                }
            }
            return 0;
        }
        case OP_MOVE_REG_REG: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            move_value(v0, v1);
            if (__builtin_expect((v0->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
                auto_mark_active_heap_handle_dirty(st);
            }
            if (auto_value_may_carry_ref(st, v0)) {
                uint32_t d = st->abi.proc_depth[proc_id];
                if (d > 0 && st->abi.warm_frames[proc_id]) {
                    stack_frame *wf = (stack_frame *)st->abi.warm_frames[proc_id][d - 1];
                    if (wf) wf->reference_lifetime_flags |= RXVM_JIT_REFERENCE_DIRTY;
                }
            }
            return 0;
        }
        case OP_NULL_REG:
            if (!v0) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            value_zero(v0);
            return 0;
        case OP_REFEXPIRE_REG:
            if (!v0) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            release_value_reference_lifetime(v0);
            return 0;
        case OP_REFMAKE_REG_REG: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            uint32_t d = st->abi.proc_depth[proc_id];
            stack_frame *wf = (d > 0 && st->abi.warm_frames[proc_id])
                ? (stack_frame *)st->abi.warm_frames[proc_id][d - 1] : NULL;
            rxvm_ref_owner_kind owner_kind = RXVM_REF_ATTRIBUTE;
            void *owner = NULL;
            uint64_t owner_gen = (uint64_t)inst[2].index;
            int current_frame_owner = 0;

            if (v2 && rxvm_attrs(v2)) {
                /* O(1) exact-index attribute-backed MKREF fast path */
                if (imm >= 1 && (uint64_t)imm <= rxvm_num_attrs(v2) &&
                    rxvm_attr_at(v2, (size_t)imm - 1u) == v1) {
                    owner_kind = RXVM_REF_ATTRIBUTE;
                    owner = NULL;
                    size_t owned_n = st->procs[proc_id].owned_locals;
                    size_t root_idx = SIZE_MAX;
                    if (pc >= proc->start + 4u) {
                        const bin_code *p4 = mod->segment.binary + pc - 4u;
                        unsigned pop4 = p4[0].instruction.opcode;
                        if ((pop4 == OP_ATTRLINK_REG_REG_INT ||
                             pop4 == OP_ATTRLINK_REG_REG_REG) && p4[1].index == inst[2].index) {
                            root_idx = p4[2].index;
                        }
                    }
                    if (wf && wf->baselocals && root_idx < owned_n &&
                        root_idx < wf->number_locals && wf->baselocals[root_idx] == v2) {
                        current_frame_owner = 1;
                    }
                    goto mkref_create;
                }
            }

            if (wf && wf->baselocals) {
                size_t owned_n = st->procs[proc_id].owned_locals;
                size_t locals_n = (size_t)proc->locals;
                size_t globals_n = proc->binarySpace ? (size_t)proc->binarySpace->globals : 0;
                size_t r1_idx = inst[2].index;
                if (r1_idx < owned_n && r1_idx < wf->number_locals && wf->baselocals[r1_idx] == v1) {
                    owner_gen = (uint64_t)r1_idx;
                    owner_kind = RXVM_REF_LOCAL;
                    owner = wf;
                    current_frame_owner = 1;
                    goto mkref_create;
                }
                for (size_t i = 0; i < wf->number_locals; ++i) {
                    if (wf->baselocals[i] == v1) {
                        owner_gen = (uint64_t)i;
                        if (i < locals_n) {
                            owner_kind = RXVM_REF_LOCAL;
                            owner = wf;
                            current_frame_owner = 1;
                        } else if (i < locals_n + globals_n) {
                            owner_kind = RXVM_REF_GLOBAL;
                            owner = mod;
                        } else {
                            owner_kind = RXVM_REF_ARGUMENT;
                            owner = wf;
                        }
                        goto mkref_create;
                    }
                }
            }
            if (mod && mod->globals && proc->binarySpace) {
                size_t g_cnt = (size_t)proc->binarySpace->globals;
                size_t r1_idx = inst[2].index;
                size_t locals_n = (size_t)proc->locals;
                if (r1_idx >= locals_n && r1_idx - locals_n < g_cnt && mod->globals[r1_idx - locals_n] == v1) {
                    owner_kind = RXVM_REF_GLOBAL;
                    owner = mod;
                    owner_gen = (uint64_t)r1_idx;
                    goto mkref_create;
                }
                for (size_t g = 0; g < g_cnt; ++g) {
                    if (mod->globals[g] == v1) {
                        owner_kind = RXVM_REF_GLOBAL;
                        owner = mod;
                        owner_gen = (uint64_t)(locals_n + g);
                        goto mkref_create;
                    }
                }
            }

        mkref_create:;
            rxvm_reference_cell *cell = rxvm_reference_identity_for_context(
                &st->ctx->references, v1, owner_kind, owner, owner_gen, 0);
            if (!cell) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            rxvm_bind_reference(v0, cell);
            if (current_frame_owner) {
                if (wf) wf->reference_lifetime_flags |= RXVM_JIT_REFERENCE_DIRTY;
            } else {
                for (uint32_t wi = 0; wi < st->wf_proc_count; ++wi) {
                    uint32_t p = st->wf_procs[wi];
                    uint32_t dp = st->abi.proc_depth[p];
                    if (dp > 0 && st->abi.warm_frames[p]) {
                        for (uint32_t k = 0; k < dp && k < RXVM_AUTO_MAX_DEPTH; ++k) {
                            stack_frame *awf = (stack_frame *)st->abi.warm_frames[p][k];
                            if (awf) awf->reference_lifetime_flags |= RXVM_JIT_REFERENCE_DIRTY;
                        }
                    }
                }
                if (st->root_caller_frame) {
                    for (stack_frame *af = st->root_caller_frame; af; af = af->parent) {
                        af->reference_lifetime_flags |= RXVM_JIT_REFERENCE_DIRTY;
                    }
                }
                st->ref_returned_in_run = 1;
            }
            return 0;
        }
        case OP_SEQ_REG_REG_REG:
            if (!v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            WRITE_HELPER_INT(string_eq_value(v1, v2));
            return 0;
        case OP_SNE_REG_REG_REG:
            if (!v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            WRITE_HELPER_INT(!string_eq_value(v1, v2));
            return 0;
        case OP_SLTE_REG_REG_REG:
            if (!v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            WRITE_HELPER_INT(string_cmp_value(v1, v2) <= 0 ? 1 : 0);
            return 0;
        case OP_SLT_REG_REG_REG:
            if (!v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            WRITE_HELPER_INT(string_cmp_value(v1, v2) < 0 ? 1 : 0);
            return 0;
        case OP_SGT_REG_REG_REG:
            if (!v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            WRITE_HELPER_INT(string_cmp_value(v1, v2) > 0 ? 1 : 0);
            return 0;
        case OP_SGTE_REG_REG_REG:
            if (!v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            WRITE_HELPER_INT(string_cmp_value(v1, v2) >= 0 ? 1 : 0);
            return 0;
        case OP_REQ_REG_REG_REG:
        case OP_RNE_REG_REG_REG:
        case OP_RLT_REG_REG_REG:
        case OP_RLTE_REG_REG_REG:
        case OP_RGT_REG_REG_REG:
        case OP_RGTE_REG_REG_REG: {
            if (!v1 || !v2 || !g_loose_cmp_text) return RXVM_AUTO_HELPER_DEOPT;
            int cmp = g_loose_cmp_text(rxvm_str_ptr(v1), rxvm_str_len(v1),
                                       rxvm_str_ptr(v2), rxvm_str_len(v2));
            int res = (opcode == OP_REQ_REG_REG_REG) ? (cmp == 0)
                    : (opcode == OP_RNE_REG_REG_REG) ? (cmp != 0)
                    : (opcode == OP_RLT_REG_REG_REG) ? (cmp < 0)
                    : (opcode == OP_RLTE_REG_REG_REG) ? (cmp <= 0)
                    : (opcode == OP_RGT_REG_REG_REG) ? (cmp > 0) : (cmp >= 0);
            WRITE_HELPER_INT(res);
            return 0;
        }
        case OP_SETATTRS_REG_INT:
        case OP_SETATTRS_REG_INT_INT: {
            rxinteger cnt = 0;
            if (hflags & 16u) {
                cnt = imm;
            } else if (opcode == OP_SETATTRS_REG_INT) {
                cnt = inst[2].iconst;
            } else if (!rxinteger_checked_add(inst[2].iconst, inst[3].iconst, &cnt)) {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            if (!v0 || cnt < 0 || (uint64_t)cnt > RXVM_MAX_ATTRIBUTES) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            set_num_attributes(v0, (size_t)cnt);
            return 0;
        }
        case OP_SETATTRS_REG_REG:
        case OP_SETATTRS_REG_REG_INT: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger add_imm = (opcode == OP_SETATTRS_REG_REG_INT) ? inst[3].iconst : 0;
            rxinteger cnt = 0;
            if (!rxinteger_checked_add(rxvm_get_int(v1), add_imm, &cnt) ||
                cnt < 0 || (uint64_t)cnt > RXVM_MAX_ATTRIBUTES) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            set_num_attributes(v0, (size_t)cnt);
            return 0;
        }
        case OP_MINATTRS_REG_REG:
        case OP_MINATTRS_REG_INT:
        case OP_MINATTRS_REG_REG_INT:
        case OP_MINATTRS_REG_INT_INT: {
            if (!v0) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger cnt = 0;
            if (opcode == OP_MINATTRS_REG_REG) {
                if (!v1) return RXVM_AUTO_HELPER_DEOPT;
                cnt = rxvm_get_int(v1);
            } else if (opcode == OP_MINATTRS_REG_INT) {
                cnt = inst[2].iconst;
            } else if (opcode == OP_MINATTRS_REG_REG_INT) {
                if (!v1 || !rxinteger_checked_add(rxvm_get_int(v1), inst[3].iconst, &cnt))
                    return RXVM_AUTO_HELPER_DEOPT;
            } else if (!rxinteger_checked_add(inst[2].iconst, inst[3].iconst, &cnt)) {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            if (cnt < 0 || (uint64_t)cnt > RXVM_MAX_ATTRIBUTES) return RXVM_AUTO_HELPER_DEOPT;
            if ((uint64_t)cnt > rxvm_num_attrs(v0)) {
                st->abi.global_epoch++;
                set_num_attributes(v0, (size_t)cnt);
            }
            return 0;
        }
        case OP_BLEN_REG_BINARY: {
            string_constant *cs = (string_constant *)(cpool + inst[2].index);
            WRITE_HELPER_INT((rxinteger)cs->string_len);
            return 0;
        }
        case OP_GETBYTE_REG_REG_REG: {
            if (!v1) return RXVM_AUTO_HELPER_DEOPT;
            int64_t idx = (hflags & 2u) ? imm : (v2 ? (int64_t)rxvm_get_int(v2) : -1);
            rxinteger res = (idx < 0 || (uint64_t)idx >= rxvm_bin_len(v1))
                ? -1 : (rxinteger)((const unsigned char *)rxvm_bin_ptr(v1))[(size_t)idx];
            WRITE_HELPER_INT(res);
            return 0;
        }
        case OP_RESOLVEMETHOD_REG_REG_STRING: {
            if (!v1 || value_is_uninitialized_object(v1)) goto helper_vm_fallback;
            if (__builtin_expect(!mod->dynamic_site_caches_ready, 0))
                rxvm_ensure_module_dynamic_site_caches(mod);
            const RxGraphTypeRef *fast_t = rxvm_value_object_type(v1);
            rxvm_dynamic_site_cache *sc = rxvm_dynamic_cache_for_site(mod, pc);
            if (__builtin_expect(fast_t != 0 && sc != 0 &&
                                 sc->generation == st->ctx->semantic_generation, 1)) {
                proc_runtime *hit = NULL;
                if (sc->value.method.types[0] == fast_t) {
                    hit = sc->value.method.targets[0];
                } else if (sc->value.method.types[1] == fast_t) {
                    hit = sc->value.method.targets[1];
                    sc->value.method.types[1] = sc->value.method.types[0];
                    sc->value.method.targets[1] = sc->value.method.targets[0];
                    sc->value.method.types[0] = fast_t;
                    sc->value.method.targets[0] = hit;
                }
                if (__builtin_expect(hit != NULL, 1)) {
                    WRITE_HELPER_INT((rxinteger)(uintptr_t)hit);
                    return 0;
                }
            }
            goto helper_vm_fallback;
        }
        case OP_RESOLVEFACTORY_REG_STRING_REG: {
            if (__builtin_expect(!mod->dynamic_site_caches_ready, 0))
                rxvm_ensure_module_dynamic_site_caches(mod);
            rxvm_dynamic_site_cache *sc = rxvm_dynamic_cache_for_site(mod, pc);
            if (__builtin_expect(sc != 0 &&
                                 sc->generation == st->ctx->semantic_generation &&
                                 sc->value.factory.state == RXVM_FACTORY_CACHE_DIRECT &&
                                 sc->value.factory.target != 0, 1)) {
                WRITE_HELPER_INT((rxinteger)(uintptr_t)sc->value.factory.target);
                return 0;
            }
            const rxvm_graph_factory_binding *fb =
                rxvm_bound_graph_factory(mod->graph_binding, (RxFactoryId)inst[2].index);
            if (fb && fb->direct_target) {
                if (sc) {
                    memset(&sc->value, 0, sizeof(sc->value));
                    sc->generation = st->ctx->semantic_generation;
                    sc->value.factory.binding = fb;
                    sc->value.factory.target = fb->direct_target;
                    sc->value.factory.state = RXVM_FACTORY_CACHE_DIRECT;
                }
                WRITE_HELPER_INT((rxinteger)(uintptr_t)fb->direct_target);
                return 0;
            }
            /* Multi-provider or match-guarded factories inspect the caller argument
             * window (&op3R + 1); replay cleanly in the real interpreter frame. */
            return RXVM_AUTO_HELPER_DEOPT;
        }
        case OP_STOI_REG_REG: {
            if (!v1) return RXVM_AUTO_HELPER_DEOPT;
            if (unboxed_r0) {
                rxinteger parsed = 0;
                if (v1->kind == RXVM_VAL_SSO && (v1->val_flags & RXVM_VAL_FLAG_MEMO_INT) != 0u) {
                    parsed = v1->u.sso.memo_int;
                } else {
                    if (string2integer(&parsed, rxvm_str_ptr(v1), rxvm_str_len(v1)) != 0)
                        return RXVM_AUTO_HELPER_DEOPT;
                    if (v1->kind == RXVM_VAL_SSO && !rxvm_val_has_diag(v1)) {
                        v1->u.sso.memo_int = parsed;
                        v1->val_flags |= RXVM_VAL_FLAG_MEMO_INT;
                    }
                }
                st->abi.helper_int_out = (int64_t)parsed;
            } else if (v0) {
                st->abi.global_epoch++;
                if (rxvm_stoi_reg(v0, v1) != 0)
                    return RXVM_AUTO_HELPER_DEOPT;
            } else {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            return 0;
        }
        case OP_BTOS_REG_REG: {
            if (!v0 || (!(hflags & 1u) && !v1)) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger iv = (hflags & 1u) ? (rxinteger)imm : rxvm_get_int(v1);
            st->abi.global_epoch++;
            value_zero(v0);
            set_null_string(v0, iv ? "1" : "0");
            return 0;
        }
        case OP_ITOS_REG_REG: {
            if (!v0 || !st->work_scratch || (!(hflags & 1u) && !v1))
                return RXVM_AUTO_HELPER_DEOPT;
            numeric_context nc;
            auto_unpack_num_ctx(st->abi.num_lo, st->abi.num_hi, &nc);
            st->abi.global_epoch++;
            if (!(hflags & 1u)) {
                rxvm_itos_reg(&nc, st->work_scratch, v0, v1);
            } else {
                rxinteger iv = (rxinteger)imm;
                value_zero(v0);
                set_int(v0, iv);
                int_to_string(&nc, st->work_scratch, v0);
            }
            return 0;
        }
        case OP_FTOS_REG_REG: {
            if (!v0 || !st->work_scratch || (!(hflags & 1u) && !v1))
                return RXVM_AUTO_HELPER_DEOPT;
            double fv = 0.0;
            if (hflags & 1u) memcpy(&fv, &imm, sizeof(double));
            else fv = rxvm_get_float(v1);
            numeric_context nc;
            auto_unpack_num_ctx(st->abi.num_lo, st->abi.num_hi, &nc);
            st->abi.global_epoch++;
            value_zero(v0);
            set_float(v0, fv);
            float_to_string(&nc, st->work_scratch, v0);
            return 0;
        }
        case OP_STOB_REG_REG: {
            if (!v1) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger bv = (rxvm_str_len(v1) == 1u && rxvm_str_ptr(v1)[0] == '1') ? 1 : 0;
            if (unboxed_r0) {
                st->abi.helper_int_out = (int64_t)bv;
            } else if (v0) {
                st->abi.global_epoch++;
                value_zero(v0);
                set_int(v0, bv);
            } else {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            return 0;
        }
        case OP_STOF_REG_REG: {
            if (!v1) return RXVM_AUTO_HELPER_DEOPT;
            double parsed = 0.0;
            if (string2float(&parsed, rxvm_str_ptr(v1), rxvm_str_len(v1)) != 0)
                return RXVM_AUTO_HELPER_DEOPT;
            if (unboxed_r0) {
                int64_t fbits = 0;
                memcpy(&fbits, &parsed, sizeof(int64_t));
                st->abi.helper_int_out = fbits;
            } else if (v0) {
                st->abi.global_epoch++;
                value_zero(v0);
                set_float(v0, parsed);
            } else {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            return 0;
        }
        case OP_BTOD_REG_REG:
        case OP_ITOD_REG_REG: {
            if (!v0 || !st->work_scratch || (!(hflags & 1u) && !v1))
                return RXVM_AUTO_HELPER_DEOPT;
            int is_mc = 0;
            decplugin *dec = auto_sync_decplugin(st, &is_mc);
            if (!dec) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger iv = (hflags & 1u) ? (rxinteger)imm : rxvm_get_int(v1);
            if (opcode == OP_BTOD_REG_REG) iv = iv ? 1 : 0;
            st->abi.global_epoch++;
            value_zero(v0);
            if (is_mc) rxvm_mc_from_int(dec, v0, iv);
            else dec->decimalFromInt(dec, v0, iv);
            return 0;
        }
        case OP_FTOD_REG_REG: {
            if (!v0 || !st->work_scratch || (!(hflags & 1u) && !v1))
                return RXVM_AUTO_HELPER_DEOPT;
            int is_mc = 0;
            decplugin *dec = auto_sync_decplugin(st, &is_mc);
            if (!dec) return RXVM_AUTO_HELPER_DEOPT;
            double fv = 0.0;
            if (hflags & 1u) memcpy(&fv, &imm, sizeof(double));
            else fv = rxvm_get_float(v1);
            if (is_mc) rxvm_mc_from_double(dec, st->work_scratch, fv);
            else dec->decimalFromDouble(dec, st->work_scratch, fv);
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            st->abi.global_epoch++;
            value_zero(v0);
            auto_commit_decimal_scratch(v0, st->work_scratch);
            return 0;
        }
        case OP_STOD_REG_REG: {
            if (!v0 || !v1 || !st->work_scratch) return RXVM_AUTO_HELPER_DEOPT;
            int is_mc = 0;
            decplugin *dec = auto_sync_decplugin(st, &is_mc);
            if (!dec) return RXVM_AUTO_HELPER_DEOPT;
            null_terminate_string_buffer(v1);
            if (is_mc) rxvm_mc_from_string(dec, st->work_scratch, rxvm_str_ptr(v1));
            else dec->decimalFromString(dec, st->work_scratch, rxvm_str_ptr(v1));
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            st->abi.global_epoch++;
            value_zero(v0);
            auto_commit_decimal_scratch(v0, st->work_scratch);
            return 0;
        }
        case OP_DTOS_REG_REG: {
            if (!v0 || !v1 || !st->work_scratch) return RXVM_AUTO_HELPER_DEOPT;
            int is_mc = 0;
            decplugin *dec = auto_sync_decplugin(st, &is_mc);
            if (!dec) return RXVM_AUTO_HELPER_DEOPT;
            size_t written = 0u;
            if (is_mc) {
                size_t sz = rxvm_mc_required_string_size(dec, v1);
                extend_string_buffer(st->work_scratch, sz);
                written = rxvm_mc_to_string_len(dec, v1, rxvm_mutable_str_ptr(st->work_scratch));
            } else {
                size_t sz = dec->getRequiredStringSize(dec, v1);
                extend_string_buffer(st->work_scratch, sz);
                dec->decimalToString(dec, v1, rxvm_mutable_str_ptr(st->work_scratch));
                written = strlen(rxvm_str_ptr(st->work_scratch));
            }
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            st->abi.global_epoch++;
            value_zero(v0);
            set_known_utf8_string(v0, rxvm_str_ptr(st->work_scratch), written, written);
            return 0;
        }
        case OP_DTOI_REG_REG: {
            if (!v1) return RXVM_AUTO_HELPER_DEOPT;
            int is_mc = 0;
            decplugin *dec = auto_sync_decplugin(st, &is_mc);
            if (!dec) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger out_i = 0;
            if (is_mc) rxvm_mc_to_int(dec, v1, &out_i);
            else dec->decimalToInt(dec, v1, &out_i);
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            if (unboxed_r0) {
                st->abi.helper_int_out = (int64_t)out_i;
            } else if (v0) {
                st->abi.global_epoch++;
                value_zero(v0);
                set_int(v0, out_i);
            } else {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            return 0;
        }
        case OP_DTOB_REG_REG: {
            if (!v1) return RXVM_AUTO_HELPER_DEOPT;
            int is_mc = 0;
            decplugin *dec = auto_sync_decplugin(st, &is_mc);
            if (!dec) return RXVM_AUTO_HELPER_DEOPT;
            int z = is_mc ? rxvm_mc_is_zero(dec, v1) : dec->decimalIsZero(dec, v1);
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            rxinteger bv = z ? 0 : 1;
            if (unboxed_r0) {
                st->abi.helper_int_out = (int64_t)bv;
            } else if (v0) {
                st->abi.global_epoch++;
                value_zero(v0);
                set_int(v0, bv);
            } else {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            return 0;
        }
        case OP_DTOF_REG_REG: {
            if (!v1) return RXVM_AUTO_HELPER_DEOPT;
            int is_mc = 0;
            decplugin *dec = auto_sync_decplugin(st, &is_mc);
            if (!dec) return RXVM_AUTO_HELPER_DEOPT;
            double out_f = 0.0;
            if (is_mc) rxvm_mc_to_double(dec, v1, &out_f);
            else dec->decimalToDouble(dec, v1, &out_f);
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            if (unboxed_r0) {
                int64_t fbits = 0;
                memcpy(&fbits, &out_f, sizeof(int64_t));
                st->abi.helper_int_out = fbits;
            } else if (v0) {
                st->abi.global_epoch++;
                value_zero(v0);
                set_float(v0, out_f);
            } else {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            return 0;
        }
        case OP_BAPPEND_REG_REG: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            if (append_binary_value(v0, v1) != 0) return RXVM_AUTO_HELPER_DEOPT;
            return 0;
        }
        case OP_BCONCAT_REG_REG_REG: {
            if (!v0 || !v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            if (concat_binary(v0, v1, v2) != 0) return RXVM_AUTO_HELPER_DEOPT;
            return 0;
        }
        case OP_ATTRGETS_REG_INT_REG: {
            rxinteger idx = inst[2].iconst;
            if (!v0 || !v1 || idx < 1 || (uint64_t)idx > rxvm_num_attrs(v1))
                return RXVM_AUTO_HELPER_DEOPT;
            copy_string_component(v0, rxvm_attr_at(v1, (size_t)idx - 1u));
            return 0;
        }
        case OP_ATTRGETS_REG_REG_REG: {
            if (!v0 || !v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger idx = rxvm_get_int(v1);
            if (idx < 1 || (uint64_t)idx > rxvm_num_attrs(v2))
                return RXVM_AUTO_HELPER_DEOPT;
            copy_string_component(v0, rxvm_attr_at(v2, (size_t)idx - 1u));
            return 0;
        }
        case OP_ATTRSETS_REG_INT_REG: {
            rxinteger idx = inst[2].iconst;
            if (!v0 || !v1 || idx < 1 || (uint64_t)idx > rxvm_num_attrs(v0))
                return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            copy_string_component(rxvm_attr_at(v0, (size_t)idx - 1u), v1);
            return 0;
        }
        case OP_ATTRSETS_REG_REG_REG: {
            if (!v0 || !v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger idx = rxvm_get_int(v1);
            if (idx < 1 || (uint64_t)idx > rxvm_num_attrs(v0))
                return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            copy_string_component(rxvm_attr_at(v0, (size_t)idx - 1u), v2);
            return 0;
        }
        case OP_ATTRSETS_REG_INT_STRING: {
            rxinteger idx = inst[2].iconst;
            if (!v0 || idx < 1 || (uint64_t)idx > rxvm_num_attrs(v0))
                return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            copy_const_string_component(rxvm_attr_at(v0, (size_t)idx - 1u),
                                        (const string_constant *)(cpool + inst[3].index));
            return 0;
        }
        case OP_ATTRSETS_REG_REG_STRING: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger idx = rxvm_get_int(v1);
            if (idx < 1 || (uint64_t)idx > rxvm_num_attrs(v0))
                return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            copy_const_string_component(rxvm_attr_at(v0, (size_t)idx - 1u),
                                        (const string_constant *)(cpool + inst[3].index));
            return 0;
        }
        case OP_APPEND_REG_REG: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            string_append(v0, v1);
            return 0;
        }
        case OP_SAPPEND_REG_REG: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            string_sappend(v0, v1);
            return 0;
        }
        case OP_CONCAT_REG_REG_REG: {
            if (!v0 || !v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            string_concat(v0, v1, v2);
            return 0;
        }
        case OP_SCONCAT_REG_REG_REG: {
            if (!v0 || !v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            string_sconcat(v0, v1, v2);
            return 0;
        }
        case OP_CONCAT_REG_REG_STRING: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            string_concat_var_const(v0, v1, (string_constant *)(cpool + inst[3].index));
            return 0;
        }
        case OP_SCONCAT_REG_REG_STRING: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            string_sconcat_var_const(v0, v1, (string_constant *)(cpool + inst[3].index));
            return 0;
        }
        case OP_CONCAT_REG_STRING_REG: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            string_concat_const_var(v0, (string_constant *)(cpool + inst[2].index), v1);
            return 0;
        }
        case OP_SCONCAT_REG_STRING_REG: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            st->abi.global_epoch++;
            string_sconcat_const_var(v0, (string_constant *)(cpool + inst[2].index), v1);
            return 0;
        }
        case OP_FEXTR_REG_REG_REG: {
            if (!v0 || !v1 || !v2) return RXVM_AUTO_HELPER_DEOPT;
            numeric_context nc;
            auto_unpack_num_ctx(st->abi.num_lo, st->abi.num_hi, &nc);
            st->abi.global_epoch++;
            extract_double_decimal(&nc, v0, v1, rxvm_get_float(v2));
            return 0;
        }
        case OP_JUMPI_REG_BINARY:
        case OP_JUMPS_REG_BINARY:
        case OP_JUMPR_REG_BINARY: {
            if (!st->hooks.jtable_lookup) return RXVM_AUTO_HELPER_DEOPT;
            string_constant *tbl = (string_constant *)(cpool + inst[2].index);
            size_t target = 0;
            int found = -1;
            if (opcode == OP_JUMPI_REG_BINARY) {
                int64_t kv = v0 ? (int64_t)rxvm_get_int(v0) : imm;
                uint64_t uv = (uint64_t)kv;
                unsigned char key[8];
                for (int b = 0; b < 8; ++b) key[b] = (unsigned char)((uv >> (b * 8)) & 0xffu);
                found = st->hooks.jtable_lookup(tbl, key, 8, &target);
            } else {
                if (!v0) return RXVM_AUTO_HELPER_DEOPT;
                const char *ks = rxvm_str_ptr(v0);
                size_t klen = rxvm_str_len(v0);
                if (opcode == OP_JUMPR_REG_BINARY) {
                    while (klen > 0 && ks[klen - 1] == ' ') klen--;
                }
                found = st->hooks.jtable_lookup(tbl, (const unsigned char *)ks, klen, &target);
            }
            if (found < 0) return RXVM_AUTO_HELPER_DEOPT;
            if (found == 0) return (int32_t)(pc + 3u);
            if (target < proc->start || target >= proc->end)
                return RXVM_AUTO_HELPER_DEOPT;
            return (int32_t)target;
        }
        default:
        helper_vm_fallback: {
            /* The VM owns character indexing, binary ranges and alias order. */
            if (!st->hooks.exec_vm_op) return RXVM_AUTO_HELPER_DEOPT;
            /* Note: AUTO_OP_STRLEN slow path passes src in raw_v0 (unboxed_r0 == 0) */
            numeric_context nc_cur;
            auto_unpack_num_ctx(st->abi.num_lo, st->abi.num_hi, &nc_cur);
            if (opcode == OP_STRLEN_REG_REG && !v1 && v0) {
                /* Validate and refresh the source count. Return the validated
                 * character/byte count directly for both STR and CSTR/compat. */
                value count = {0};
                if (st->hooks.exec_vm_op(st->ctx, mod, proc, pc, opcode, &count, v0, NULL, NULL,
                                         st->root_caller_frame, &nc_cur, st->work_scratch) < 0)
                    return RXVM_AUTO_HELPER_DEOPT;
                rxinteger cval = rxvm_get_int(&count);
                return (cval >= 0 && cval <= INT32_MAX) ? (int32_t)cval : 0;
            }
            value tmp_r0;
            value tmp_imm;
            if (unboxed_r0) {
                value_init(&tmp_r0);
                set_int(&tmp_r0, (rxinteger)st->abi.helper_int_out);
                v0 = &tmp_r0;
            }
            if (hflags & 2u) {
                if (unboxed_r0 && inst[1].index == inst[3].index) {
                    set_int(&tmp_r0, (rxinteger)imm);
                    v2 = &tmp_r0;
                } else {
                    value_init(&tmp_imm);
                    set_int(&tmp_imm, (rxinteger)imm);
                    v2 = &tmp_imm;
                }
            }
            if (opcode == OP_BSETU8_REG_REG_REG || opcode == OP_BSETU16_REG_REG_REG ||
                opcode == OP_BSETU32_REG_REG_REG || opcode == OP_BSETI32_REG_REG_REG ||
                opcode == OP_BSETI64_REG_REG_REG || opcode == OP_BUPDATE_REG_REG_REG ||
                opcode == OP_BMOVE_REG_REG_REG || opcode == OP_BMEMMOVE_REG_REG_REG ||
                opcode == OP_BRESIZE_REG_REG || opcode == OP_STEMINIT_REG ||
                opcode == OP_STEMSET_REG_REG_REG || opcode == OP_STEMRESET_REG_REG ||
                opcode == OP_OBJTYPE_REG_STRING || opcode == OP_OBJUNINIT_REG_STRING ||
                opcode == OP_ATTRINS_REG_REG_REG || opcode == OP_ATTRINS_REG_REG_INT ||
                opcode == OP_ATTRDEL_REG_REG_REG || opcode == OP_ATTRDEL_REG_REG_INT ||
                opcode == OP_ATTRSETF_REG_INT_REG || opcode == OP_ATTRSETF_REG_REG_REG ||
                opcode == OP_ATTRSETF_REG_INT_FLOAT || opcode == OP_ATTRSETF_REG_REG_FLOAT ||
                opcode == OP_ATTRSETS_REG_INT_REG || opcode == OP_ATTRSETS_REG_REG_REG ||
                opcode == OP_ATTRSETS_REG_INT_STRING || opcode == OP_ATTRSETS_REG_REG_STRING ||
                opcode == OP_PARSEPLAN_REG_REG_STRING ||
                opcode == OP_STOBIN_REG_REG || opcode == OP_BINTOS_REG_REG ||
                opcode == OP_SAPPEND_REG_REG || opcode == OP_SCONCAT_REG_REG_REG ||
                opcode == OP_SCONCAT_REG_REG_STRING || opcode == OP_SCONCAT_REG_STRING_REG) {
                st->abi.global_epoch++;
            }
            int rc = st->hooks.exec_vm_op(st->ctx, mod, proc, pc, opcode, v0, v1, v2, v3,
                                          st->root_caller_frame, &nc_cur, st->work_scratch);
            if (rc < 0) return RXVM_AUTO_HELPER_DEOPT;
            if (!unboxed_r0 && v0 &&
                __builtin_expect((v0->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
                auto_mark_active_heap_handle_dirty(st);
            }
            if (unboxed_r0) {
                st->abi.helper_int_out = (int64_t)rxvm_get_int(&tmp_r0);
                clear_value(&tmp_r0);
            }
            return 0;
        }
    }
    #undef WRITE_HELPER_INT
}

static stack_frame *detach_or_alloc_frame(rxvm_jit_auto_state *st, uint32_t proc_id,
                                          uint32_t argc, void *raw_wf,
                                          uint64_t num_lo, uint32_t num_hi) {
    proc_runtime *proc = st->procs[proc_id].proc;
    stack_frame *f = NULL;
    if (raw_wf) {
        f = (stack_frame *)raw_wf;
        uint32_t d = st->abi.proc_depth[proc_id];
        if (d > 0 && st->abi.warm_frames[proc_id] &&
            st->abi.warm_frames[proc_id] != (void **)g_empty_warm_frame_row &&
            st->abi.warm_frames[proc_id][d - 1] == raw_wf) {
            st->abi.warm_frames[proc_id][d - 1] = NULL;
            st->abi.proc_depth[proc_id] = d - 1;
        }
        f->number_args = (size_t)argc;
        size_t nl = st->procs[proc_id].arg_reg + (size_t)argc;
        if (nl < st->procs[proc_id].nominal_slots) nl = st->procs[proc_id].nominal_slots;
        f->number_locals = nl;
        f->caller_arg_base = UINT32_MAX;
    } else {
        int alloc_argc = (int)argc;
        if (st->procs[proc_id].arg_reg + (size_t)argc < st->procs[proc_id].nominal_slots) {
            alloc_argc = (int)(st->procs[proc_id].nominal_slots - st->procs[proc_id].arg_reg);
        }
        f = st->hooks.alloc_frame(proc, alloc_argc, st->root_caller_frame);
        if (!f) {
            st->deopt_oom = 1;
            return NULL;
        }
        f->number_args = (size_t)argc;
        f->parent = NULL;
    }
    if (st->deopt_num_count < sizeof(st->deopt_nums) / sizeof(st->deopt_nums[0])) {
        st->deopt_nums[st->deopt_num_count++] = (deopt_num_record){f, num_lo, num_hi};
    }
    return f;
}

static void *cb_deopt_leaf(void *raw_rt, uint32_t proc_id, uint32_t pc, uint32_t argc,
                           void *raw_wf, uint64_t num_lo, uint32_t num_hi) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    st->deopts_total++;
    if (proc_id < st->proc_count) {
        auto_proc_slot *slot = &st->procs[proc_id];
        if (slot->has_guard_tokens) {
            /* Polls always pass a raw PC. A tag proves a synchronous
             * fault even if an asynchronous event arrived in the meantime.
             * Leave delivery order to the interpreter's pending mask. */
            unsigned fault = pc >> RXVM_AUTO_FAULT_PC_SHIFT;
            pc &= RXVM_AUTO_FAULT_PC_MASK;
            auto_native_scope *scope = st->native_scope;
            if (fault && scope) {
                assert(pc == slot->proc->start && fault < RXSIGNAL_MAX);
                value_zero(scope->signal);
                set_int(scope->signal, (rxinteger)fault);
                scope->signalled = 1;
                scope->resume_pc = pc;
                /* ICHKRNG is always replayed. A tagged range fault is a
                 * primitive instruction error, outside Rexx signal handling. */
                scope->instruction_error = fault == RXSIGNAL_OUT_OF_RANGE;
            }
        }
        uint64_t pd = ++st->proc_deopts[proc_id];
        /* Never retire the only executable body of a compact procedure. */
        if (!slot->has_guard_tokens && pd >= 128u && st->hot_threshold > 64u) {
            st->abi.proc_entries[proc_id] = NULL;
            st->procs[proc_id].state = AUTO_PROC_REJECTED;
            st->procs[proc_id].reject_reason = 60004u;
        }
        module *m = st->procs[proc_id].mod;
        if (m && m->segment.binary && pc < st->procs[proc_id].proc->end) {
            unsigned dop = m->segment.binary[pc].instruction.opcode;
            if (dop < OP_MAX_INSTRUCTIONS) st->deopt_op_counts[dop]++;
        }
    }
    st->deopt_num_count = 0;
    stack_frame *f = detach_or_alloc_frame(st, proc_id, argc, raw_wf, num_lo, num_hi);
    st->deopt_bottom = f;
    st->deopt_top = f;
    st->pending_child = NULL;
    st->deopt_leaf_pc = pc;
    return f;
}

static void *cb_deopt_caller(void *raw_rt, uint32_t proc_id, uint32_t return_pc,
                             uint32_t caller_arg_base, uint32_t argc,
                             void *raw_wf, uint64_t num_lo, uint32_t num_hi) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    stack_frame *child = st->deopt_top;
    stack_frame *f = detach_or_alloc_frame(st, proc_id, argc, raw_wf, num_lo, num_hi);
    if (f && child) {
        module *mod = st->procs[proc_id].mod;
        if (mod && mod->state < RXVM_MOD_THREADED && st->hooks.ensure_module_prepared) {
            (void)st->hooks.ensure_module_prepared(st->host_env, mod);
        }
        child->parent = f;
        child->return_pc = VM_MODULE_EXECUTION_BASE(mod) + return_pc;
        child->caller_arg_base = caller_arg_base;
    }
    st->pending_child = child;
    st->deopt_top = f;
    return f;
}

static void cb_deopt_bind_return(void *raw_rt, void *raw_caller, uint32_t ret_reg_idx) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    stack_frame *caller = (stack_frame *)raw_caller;
    stack_frame *child = st->pending_child;
    if (caller && child) {
        child->return_reg = (ret_reg_idx != UINT32_MAX && ret_reg_idx < caller->number_locals)
            ? caller->locals[ret_reg_idx] : NULL;
    }
    st->pending_child = NULL;
}

/* The decoder keeps every RXPA-visible cell boxed, including the dynamic
 * argument window. Dispatch through the installed module, never a compiler
 * pointer. A refusal before entry may retry the CALL in the interpreter.
 * After entry a fault resumes at its successor and must never replay RXPA. */
int32_t rxvm_auto_cb_call_native(void *rt, uint32_t caller_id, uint32_t pc, uint32_t next_pc,
                                 uint32_t local_proc, void *result, uint32_t argc, void *argv,
                                 uint32_t clear_result) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)rt;
    if (caller_id >= st->proc_count || !st->native_scope) return RXVM_AUTO_DEOPT;
    module *mod = st->procs[caller_id].mod;
    uint32_t depth = st->abi.proc_depth[caller_id];
    if (!mod || local_proc >= mod->procedure_count || !depth ||
        !st->abi.warm_frames[caller_id]) return RXVM_AUTO_DEOPT;
    stack_frame *frame = st->abi.warm_frames[caller_id][depth - 1u];
    proc_runtime *pe = &mod->procedures[local_proc];
    if (!frame || !pe->native_invoker || pe->binarySpace || pe->start == SIZE_MAX ||
        rxvm_native_requires_interpreter(pe)) return RXVM_AUTO_DEOPT;

    auto_native_scope *scope = st->native_scope;
    stack_frame *parent = st->root_caller_frame;
    frame->parent = parent;
    frame->return_pc = scope->return_pc;
    frame->interrupt_table = parent->interrupt_table;
    frame->unicode = parent->unicode;
    frame->decimal_is_builtin_mc = parent->decimal_is_builtin_mc;
    frame->num_context = parent->num_context;
    auto_unpack_num_ctx(st->abi.num_lo, st->abi.num_hi, &frame->num_context);
    frame->decimal = parent->decimal;
    if (frame->decimal) {
        frame->decimal->num_context = &frame->num_context;
        if (!parent->decimal_is_builtin_mc) frame->decimal->syncNumericContext(frame->decimal);
    }
    if (clear_result) value_zero((value *)result);
    st->abi.global_epoch++;
    rxvm_invocation *child = rxvm_scoped_native_call(st->ctx, frame, pc, pe, (int)argc,
                                                    (value **)argv, (value *)result, scope->signal);
    /* rxinvoke.invoke is the sole child submission service and is excluded
     * before entry. Only the interpreter can own that continuation. */
    assert(!child);
    (void)child;
    if (auto_value_may_carry_ref(st, (value *)result)) {
        frame->reference_lifetime_flags |= RXVM_JIT_REFERENCE_DIRTY;
        st->ref_returned_in_run = 1;
    }
    if (result && (((value *)result)->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u) {
        auto_mark_active_heap_handle_dirty(st);
    }
    if (rxvm_get_int(scope->signal) || rxvm_str_len(scope->signal)) {
        if (!rxvm_consume_ignored_native_signal(st->host_env, frame, pc, next_pc, scope->signal)) {
            scope->signalled = 1;
            scope->resume_pc = next_pc;
        }
    }
    frame->parent = NULL;
    frame->return_pc = NULL;
    frame->interrupt_table = NULL;
    if (frame->decimal) {
        st->jit_num_ctx = frame->num_context;
        frame->decimal->num_context = &st->jit_num_ctx;
    }
    return scope->signalled ? RXVM_AUTO_DEOPT : RXVM_AUTO_OK;
}

static uint64_t cb_call_cold(void *raw_rt, uint32_t caller_proc_id, uint32_t return_pc,
                             uint32_t callee_id, void *ret_cell, uint64_t argc,
                             void *a0, void *a1, void *a2, void *a3);

static uint64_t cb_dcall(void *raw_rt, uint32_t caller_proc_id, uint32_t call_pc,
                         uint32_t return_pc, int64_t fn_ptr_val, void *ret_cell,
                         uint64_t argc, void *a0, void *a1, void *a2, void *a3) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    proc_runtime *cal = (proc_runtime *)(uintptr_t)fn_ptr_val;
    (void)call_pc;
    if (__builtin_expect(!cal || cal->start == SIZE_MAX || cal->binarySpace == NULL ||
                         st->ctx->initialized_module_count != st->ctx->num_modules, 0)) {
        return UINT64_MAX; /* Replay DCALL cleanly at call_pc in interpreter */
    }
    uint32_t cid;
    if (__builtin_expect(st->mru_dcall_proc == cal, 1)) {
        cid = st->mru_dcall_pid;
    } else {
        cid = ensure_proc_id(st, cal);
        if (__builtin_expect(cid >= st->proc_count, 0)) return UINT64_MAX;
        st->mru_dcall_proc = cal;
        st->mru_dcall_pid = cid;
    }
    rxvm_auto_fn fn = st->abi.proc_entries[cid];
    if (__builtin_expect(fn != NULL, 1)) {
        return fn(&st->abi, ret_cell, argc, a0, a1, a2, a3);
    }
    return cb_call_cold(raw_rt, caller_proc_id, return_pc, cid, ret_cell, argc, a0, a1, a2, a3);
}

static uint64_t cb_call_cold(void *raw_rt, uint32_t caller_proc_id, uint32_t return_pc,
                             uint32_t callee_id, void *ret_cell, uint64_t argc,
                             void *a0, void *a1, void *a2, void *a3) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    st->cold_calls_total++;
    if (__builtin_expect(AUTO_BG_HAS_DONE_ACQUIRE(st) != 0, 0)) {
        drain_bg_done(st);
    }

    if (callee_id < st->proc_count) {
        rxvm_auto_fn newly_ready = st->abi.proc_entries[callee_id];
        if (newly_ready) {
            return newly_ready(&st->abi, ret_cell, argc, a0, a1, a2, a3);
        }
        (void)max_formal_args_of(st, st->procs[callee_id].proc);
        if (st->procs[callee_id].state == AUTO_PROC_ELIGIBLE) {
            if (st->procs[callee_id].calls_seen < UINT32_MAX) st->procs[callee_id].calls_seen++;
            if (st->procs[callee_id].heat < UINT32_MAX - 32u) st->procs[callee_id].heat += 16u;
            st->total_heat += 16u;
            if (__builtin_expect(st->total_heat >= st->next_epoch_heat, 0)) {
                maybe_compile_batch(st, st->ctx);
                newly_ready = st->abi.proc_entries[callee_id];
                if (newly_ready) {
                    return newly_ready(&st->abi, ret_cell, argc, a0, a1, a2, a3);
                }
            }
        }

        proc_runtime *callee = st->procs[callee_id].proc;
        if (callee && callee->binarySpace && callee->start < callee->end &&
            callee->end <= callee->binarySpace->inst_size) {
            stack_frame *cf = st->hooks.alloc_frame(callee, (int)argc, st->root_caller_frame);
            if (cf) {
                cf->parent = NULL;
                void *args[RXVM_AUTO_MAX_ARGS] = {0};
                args[0] = a0; args[1] = a1; args[2] = a2; args[3] = a3;
                for (size_t ak = 4; ak < argc && ak < RXVM_AUTO_MAX_ARGS; ++ak) {
                    args[ak] = st->abi.extra_args[ak];
                }
                size_t base_arg = (size_t)callee->locals + (size_t)callee->binarySpace->globals + 1u;
                for (uint64_t k = 0; k < argc && k < RXVM_AUTO_MAX_ARGS; ++k) {
                    value *av = (value *)args[k];
                    cf->locals[base_arg + k] = av;
                    cf->baselocals[base_arg + k] = av;
                }

                /* Synchronous cold-call fast path: execute callee in place without unwinding JIT callers! */
                if (st->hooks.run_cold_frame && st->host_env &&
                    !st->procs[callee_id].uses_linkarg &&
                    !st->procs[callee_id].uses_fiber_op &&
                    caller_proc_id < st->proc_count &&
                    st->root_caller_frame) {
                    uint32_t crd = st->cold_ret_depth;
                    value *eff_ret = (value *)ret_cell;
                    value *temporary = NULL;
                    if (!eff_ret) {
                        /* Discarded results still need a destination. Beyond
                         * the pool, own one for just this synchronous call. */
                        value **slot = crd < RXVM_AUTO_MAX_DEPTH
                                     ? &st->cold_ret_scratch[crd] : &temporary;
                        if (!*slot) *slot = value_f();
                        eff_ret = *slot;
                        value_zero(eff_ret);
                        eff_ret->status.all_type_flags = 0;
                    }
                    numeric_context caller_nc = st->root_caller_frame->num_context;
                    auto_unpack_num_ctx(st->abi.num_lo, st->abi.num_hi, &caller_nc);
                    proc_runtime *caller_proc = st->procs[caller_proc_id].proc;
                    module *caller_mod = st->procs[caller_proc_id].mod;
                    stack_frame sentinel = {0};
                    sentinel.locals = NULL;
                    sentinel.procedure = caller_proc;
                    /* The cold hook detaches this diagnostic edge before
                     * dispatch so guest unwind stops at the sentinel. */
                    sentinel.parent = st->root_caller_frame;
                    sentinel.return_pc = st->native_scope->return_pc;
                    sentinel.interrupt_table = st->root_caller_frame->interrupt_table;
                    sentinel.interrupt_table_owned = 0;
                    sentinel.is_interrupt = st->root_caller_frame->is_interrupt;
                    sentinel.unicode = st->root_caller_frame->unicode;
                    sentinel.decimal = st->root_caller_frame->decimal;
                    sentinel.decimal_is_builtin_mc = st->root_caller_frame->decimal_is_builtin_mc;
                    sentinel.num_context = caller_nc;

                    if (caller_mod && caller_mod->state < RXVM_MOD_THREADED &&
                        st->hooks.ensure_module_prepared) {
                        (void)st->hooks.ensure_module_prepared(st->host_env, caller_mod);
                    }
                    cf->parent = &sentinel;
                    cf->return_pc = (caller_mod && VM_MODULE_EXECUTION_BASE(caller_mod))
                        ? (VM_MODULE_EXECUTION_BASE(caller_mod) + return_pc) : NULL;
                    cf->return_reg = eff_ret;
                    cf->caller_arg_base = UINT32_MAX;
                    cf->interrupt_table = sentinel.interrupt_table;
                    cf->interrupt_table_owned = 0;
                    cf->is_interrupt = sentinel.is_interrupt;
                    cf->unicode = sentinel.unicode;
                    cf->decimal = sentinel.decimal;
                    cf->decimal_is_builtin_mc = sentinel.decimal_is_builtin_mc;
                    cf->num_context = caller_nc;

                    stack_frame *unwound_bot = NULL;
                    bin_code *unwound_pc = NULL;
                    st->cold_ret_depth = crd + 1u;
                    int sub_rc = st->hooks.run_cold_frame(st->host_env, cf, &sentinel,
                                                          &unwound_bot, &unwound_pc);
                    st->cold_ret_depth = crd;
                    if (sub_rc == 0 && st->root_caller_frame->decimal) {
                        st->jit_num_ctx = caller_nc;
                        st->root_caller_frame->decimal->num_context = &st->jit_num_ctx;
                    }
                    if (!st->procs[callee_id].eff_effect_free) {
                        st->abi.global_epoch++;
                    }
                    if (sentinel.reference_lifetime_flags != 0) {
                        /* Non-local MKREF inside cold subtree borrowed storage from an ancestor.
                         * Mark all active JIT warm_frames dirty so frame retirement expires it! */
                        for (uint32_t p = 0; p < st->proc_count; ++p) {
                            uint32_t dp = st->abi.proc_depth[p];
                            if (dp > 0 && st->abi.warm_frames[p]) {
                                for (uint32_t d = 0; d < dp && d < RXVM_AUTO_MAX_DEPTH; ++d) {
                                    stack_frame *wf = (stack_frame *)st->abi.warm_frames[p][d];
                                    if (wf) wf->reference_lifetime_flags |= RXVM_JIT_REFERENCE_DIRTY;
                                }
                            }
                        }
                        st->ref_returned_in_run = 1;
                    }
                    if (sub_rc == 0) {
                        st->sync_cold_calls_total++;
                        if (ret_cell && auto_value_may_carry_ref(st, (const value *)ret_cell)) {
                            st->ref_returned_in_run = 1;
                        }
                        int64_t rv = eff_ret ? (int64_t)rxvm_get_int(eff_ret) : 0;
                        st->abi.ret_int_out = rv;
                        st->abi.ret_float_out = eff_ret ? rxvm_get_float(eff_ret) : 0.0;
                        if (temporary) value_free(temporary);
                        return RXVM_AUTO_OK;
                    }
                    if (temporary) {
                        cf->return_reg = NULL;
                        value_free(temporary);
                    }
                    if (sub_rc > 0 && unwound_bot && unwound_pc &&
                        unwound_bot->procedure && unwound_bot->procedure->binarySpace &&
                        unwound_bot->procedure->binarySpace->module &&
                        VM_MODULE_EXECUTION_BASE(unwound_bot->procedure->binarySpace->module)) {
                        /* Escaping signal or EXIT inside cold subtree: unwind JIT callers cleanly! */
                        st->deopts_total++;
                        st->deopt_num_count = 0;
                        st->deopt_bottom = unwound_bot;
                        st->deopt_top = cf;
                        st->pending_child = NULL;
                        st->deopt_leaf_pc = (uint32_t)(unwound_pc -
                            VM_MODULE_EXECUTION_BASE(unwound_bot->procedure->binarySpace->module));
                        return RXVM_AUTO_DEOPT;
                    }
                    /* A refused hook has not entered the child. */
                    cf->parent = NULL;
                    cf->return_pc = NULL;
                    cf->return_reg = NULL;
                }

                /* LINKARG needs the real interpreter caller. */
                st->deopts_total++;
                st->deopt_num_count = 0;
                if (st->deopt_num_count < sizeof(st->deopt_nums) / sizeof(st->deopt_nums[0])) {
                    st->deopt_nums[st->deopt_num_count++] =
                        (deopt_num_record){cf, st->abi.num_lo, st->abi.num_hi};
                }
                st->deopt_bottom = cf;
                st->deopt_top = cf;
                st->pending_child = NULL;
                st->deopt_leaf_pc = (uint32_t)callee->start;
                return RXVM_AUTO_DEOPT;
            }
        }
    }
    st->deopts_total++;
    st->deopt_oom = 1;
    return RXVM_AUTO_DEOPT;
}

static void cb_null_reg(void *raw_rt, void *raw_val) {
    (void)raw_rt;
    value *v = (value *)raw_val;
    if (v) value_zero(v);
}

static void cb_load_const_str(void *raw_rt, void *raw_val, const void *raw_cs) {
    (void)raw_rt;
    value *v = (value *)raw_val;
    string_constant *cs = (string_constant *)raw_cs;
    if (v && cs) set_const_string(v, cs);
}

static void cb_scopy_reg(void *raw_rt, void *raw_dst, void *raw_src) {
    (void)raw_rt;
    value *dst = (value *)raw_dst;
    value *src = (value *)raw_src;
    if (dst && src && dst != src) copy_string_value(dst, src);
}

static void cb_copy_reg(void *raw_rt, uint32_t proc_id, void *raw_dst, void *raw_src) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    value *dst = (value *)raw_dst;
    value *src = (value *)raw_src;
    int src_noalias = (proc_id & 0x80000000u) != 0u;
    proc_id &= 0x7fffffffu;
    if (!dst || !src || dst == src) return;
    if (__builtin_expect(rxvm_val_is_fast_overwrite_clean(dst) &&
                         rxvm_val_is_fast_overwrite_clean(src), 1)) {
        uint8_t keep_ref = (uint8_t)(dst->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);
        dst->status = src->status;
        dst->kind = src->kind;
        dst->val_flags = (uint8_t)(keep_ref |
                (src->val_flags & (uint8_t)~RXVM_VAL_FLAG_PERSISTENT_MASK));
        dst->meta_i16 = src->meta_i16;
        if (src->kind <= RXVM_VAL_DEC_FAST &&
            (src->kind == RXVM_VAL_DEC_FAST ||
             (src->val_flags & RXVM_VAL_FLAG_MEMO_STR) == 0u)) {
            dst->u.int_value = src->u.int_value;
        } else if (src->kind == RXVM_VAL_CSTR) {
            dst->u.cstr = src->u.cstr;
#ifndef NUTF8
#if UINTPTR_MAX == UINT64_MAX
            dst->u.cstr.cache_byte_pos = 0u;
            dst->u.cstr.cache_char_pos = 0u;
#else
            rxvm_cstr_cache_reset(dst);
#endif
#endif
        } else {
            dst->u.sso = src->u.sso;
#ifndef NUTF8
            if (src->kind == RXVM_VAL_SSO) {
                dst->u.sso.cache_byte_pos = 0u;
                dst->u.sso.cache_char_pos = 0u;
            }
#endif
        }
        if (__builtin_expect((dst->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
            auto_mark_active_heap_handle_dirty(st);
        }
        return;
    }
    st->abi.global_epoch++;
    if (__builtin_expect(src_noalias, 1)) {
        copy_value_noalias(dst, src);
    } else {
        copy_value(dst, src);
    }
    if (__builtin_expect((dst->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
        auto_mark_active_heap_handle_dirty(st);
    }
    if (auto_value_may_carry_ref(st, dst) && proc_id < st->proc_count) {
        uint32_t d = st->abi.proc_depth[proc_id];
        if (d > 0 && st->abi.warm_frames[proc_id]) {
            stack_frame *wf = (stack_frame *)st->abi.warm_frames[proc_id][d - 1];
            if (wf) wf->reference_lifetime_flags |= RXVM_JIT_REFERENCE_DIRTY;
        }
    }
}

static void cb_set_int_slow(void *raw_rt, void *raw_val, int64_t val) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    st->abi.global_epoch++;
    value *v = (value *)raw_val;
    if (v) set_int(v, (rxinteger)val);
}

static void cb_set_int_cursor_slow(void *raw_rt, void *raw_val, int64_t val) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    st->abi.global_epoch++;
    value *v = (value *)raw_val;
    if (v) set_int_or_bin_cursor(v, (rxinteger)val);
}

static void cb_set_float_slow(void *raw_rt, void *raw_val, double val) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    st->abi.global_epoch++;
    value *v = (value *)raw_val;
    if (v) set_float(v, val);
}

static double cb_fmath(uint32_t math_op, double x, double y) {
    switch ((rxvm_auto_fmath_op)math_op) {
        case AUTO_FMATH_SQRT:   return sqrt(x);
        case AUTO_FMATH_FABS:   return fabs(x);
        case AUTO_FMATH_ACOS:   return acos(x);
        case AUTO_FMATH_ASIN:   return asin(x);
        case AUTO_FMATH_ATAN:   return atan(x);
        case AUTO_FMATH_COS:    return cos(x);
        case AUTO_FMATH_COSH:   return cosh(x);
        case AUTO_FMATH_EXP:    return exp(x);
        case AUTO_FMATH_EXP2:   return exp2(x);
        case AUTO_FMATH_EXPM1:  return expm1(x);
        case AUTO_FMATH_LOG:    return log(x);
        case AUTO_FMATH_LOG2:   return log2(x);
        case AUTO_FMATH_LOG10:  return log10(x);
        case AUTO_FMATH_LOG1P:  return log1p(x);
        case AUTO_FMATH_CEIL:   return ceil(x);
        case AUTO_FMATH_FLOOR:  return floor(x);
        case AUTO_FMATH_ROUND:  return round(x);
        case AUTO_FMATH_TRUNC:  return trunc(x);
        case AUTO_FMATH_SIN:    return sin(x);
        case AUTO_FMATH_SINH:   return sinh(x);
        case AUTO_FMATH_CBRT:   return cbrt(x);
        case AUTO_FMATH_TAN:    return tan(x);
        case AUTO_FMATH_TANH:   return tanh(x);
        case AUTO_FMATH_ERF:    return erf(x);
        case AUTO_FMATH_ERFC:   return erfc(x);
        case AUTO_FMATH_TGAMMA: return tgamma(x);
        case AUTO_FMATH_LGAMMA: return lgamma(x);
        case AUTO_FMATH_ASINH:  return asinh(x);
        case AUTO_FMATH_ACOSH:  return acosh(x);
        case AUTO_FMATH_ATANH:  return atanh(x);
        case AUTO_FMATH_POW:    return pow(x, y);
        case AUTO_FMATH_FMOD:   return fmod(x, y);
        case AUTO_FMATH_HYPOT:  return hypot(x, y);
        case AUTO_FMATH_ATAN2:  return atan2(x, y);
        case AUTO_FMATH_POW10:  return pow(10.0, x);
        case AUTO_FMATH_PI:     return acos(-1.0);
        case AUTO_FMATH_EULER:  return exp(1.0);
        case AUTO_FMATH_FIDIV:  return trunc(x / y);
        default:                return 0.0;
    }
}

static void cb_dcopy_reg(void *raw_rt, void *raw_dst, void *raw_src) {
    (void)raw_rt;
    value *dst = (value *)raw_dst;
    const value *src = (const value *)raw_src;
    if (!dst || !src || dst == src) return;
    if (rxvm_value_is_fast_decimal(src)) {
        uint8_t keep_ref;
        if (dst->kind > RXVM_VAL_CSTR || rxvm_val_has_diag(dst)) {
            clear_value_contents(dst);
        } else if (dst->kind == RXVM_VAL_DEC_FAST) {
            rxvm_clear_dec_fast_type_override(dst);
        }
        keep_ref = (uint8_t)(dst->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);
        dst->kind = RXVM_VAL_DEC_FAST;
        dst->val_flags = (uint8_t)(keep_ref |
                (src->val_flags & (uint8_t)~RXVM_VAL_FLAG_PERSISTENT_MASK));
        dst->meta_i16 = src->meta_i16;
        dst->u.dec_fast_coeff = src->u.dec_fast_coeff;
        return;
    }
    size_t decimal_length = rxvm_value_heap_decimal_length(src);
    if (!rxvm_value_decimal_data(src) || decimal_length == 0u) {
        if (dst->kind > RXVM_VAL_CSTR && dst->kind != RXVM_VAL_DEC_HEAP) {
            clear_value_contents(dst);
        }
        rxvm_value_set_decimal_length(dst, 0u);
        return;
    }
    void *decimal = rxvm_value_reserve_decimal(dst, decimal_length);
    if (!decimal) {
        RX_PANIC_OOM("copy decimal sidecar payload", decimal_length, "JIT DCOPY destination");
    }
    memcpy(decimal, rxvm_value_decimal_data(src), decimal_length);
}

static int32_t cb_dec_unary(void *raw_rt, uint32_t opcode, void *raw_v0, const char *lit) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    value *v0 = (value *)raw_v0;
    if (!v0 || !st->work_scratch) return RXVM_AUTO_HELPER_DEOPT;
    int is_mc = 0;
    decplugin *dec = auto_sync_decplugin(st, &is_mc);
    if (!dec) return RXVM_AUTO_HELPER_DEOPT;

    switch (opcode) {
        case OP_LOAD_REG_DECIMAL: {
            if (!lit) return RXVM_AUTO_HELPER_DEOPT;
            if (is_mc) rxvm_mc_from_string(dec, st->work_scratch, lit);
            else dec->decimalFromString(dec, st->work_scratch, lit);
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            st->abi.global_epoch++;
            value_zero(v0);
            auto_commit_decimal_scratch(v0, st->work_scratch);
            return 0;
        }
        default:
            return RXVM_AUTO_HELPER_DEOPT;
    }
}

static int32_t cb_dec_rrr(void *raw_rt, uint32_t proc_id, uint32_t pc, uint32_t packed_opcode,
                          void *raw_v0, void *raw_v1, void *raw_v2) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    uint32_t hflags = packed_opcode >> 24;
    uint32_t opcode = packed_opcode & 0x00ffffffu;
    int unboxed_r0 = (hflags & 4u) != 0;
    value *v0 = unboxed_r0 ? NULL : (value *)raw_v0;
    value *v1 = (value *)raw_v1;
    value *v2 = (value *)raw_v2;
    if (!v1 || !v2 || !st->work_scratch) return RXVM_AUTO_HELPER_DEOPT;

    int is_mc = 0;
    decplugin *dec = auto_sync_decplugin(st, &is_mc);
    if (!dec) return RXVM_AUTO_HELPER_DEOPT;

    switch (opcode) {
        case OP_DADD_REG_REG_REG:
        case OP_DSUB_REG_REG_REG:
        case OP_DMULT_REG_REG_REG:
        case OP_DDIV_REG_REG_REG:
        case OP_DPOW_REG_REG_REG: {
            if (!v0) return RXVM_AUTO_HELPER_DEOPT;
            value *out = st->work_scratch;
            if (is_mc) {
                if (opcode == OP_DADD_REG_REG_REG) rxvm_mc_add(dec, out, v1, v2);
                else if (opcode == OP_DSUB_REG_REG_REG) rxvm_mc_sub(dec, out, v1, v2);
                else if (opcode == OP_DMULT_REG_REG_REG) rxvm_mc_mul(dec, out, v1, v2);
                else if (opcode == OP_DDIV_REG_REG_REG) rxvm_mc_div(dec, out, v1, v2);
                else rxvm_mc_pow(dec, out, v1, v2);
            } else {
                if (opcode == OP_DADD_REG_REG_REG) dec->decimalAdd(dec, out, v1, v2);
                else if (opcode == OP_DSUB_REG_REG_REG) dec->decimalSub(dec, out, v1, v2);
                else if (opcode == OP_DMULT_REG_REG_REG) dec->decimalMul(dec, out, v1, v2);
                else if (opcode == OP_DDIV_REG_REG_REG) dec->decimalDiv(dec, out, v1, v2);
                else dec->decimalPow(dec, out, v1, v2);
            }
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            auto_commit_decimal_scratch(v0, out);
            return 0;
        }
        case OP_DIDIV_REG_REG_REG:
        case OP_DMOD_REG_REG_REG: {
            if (!v0 || proc_id >= st->proc_count || !st->hooks.exec_vm_op) return RXVM_AUTO_HELPER_DEOPT;
            if (st->hooks.exec_vm_op(st->ctx, st->procs[proc_id].mod, st->procs[proc_id].proc,
                                     pc, opcode, st->work_scratch, v1, v2, NULL,
                                     st->root_caller_frame, &st->jit_num_ctx, NULL) < 0) {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            auto_commit_decimal_scratch(v0, st->work_scratch);
            return 0;
        }
        case OP_DEQ_REG_REG_REG:
        case OP_DNE_REG_REG_REG:
        case OP_DGT_REG_REG_REG:
        case OP_DGTE_REG_REG_REG:
        case OP_DLT_REG_REG_REG:
        case OP_DLTE_REG_REG_REG: {
            int cmp = is_mc ? rxvm_mc_compare(dec, v1, v2) : dec->decimalCompare(dec, v1, v2);
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            int32_t res = (opcode == OP_DEQ_REG_REG_REG) ? (cmp == 0)
                        : (opcode == OP_DNE_REG_REG_REG) ? (cmp != 0)
                        : (opcode == OP_DGT_REG_REG_REG) ? (cmp > 0)
                        : (opcode == OP_DGTE_REG_REG_REG) ? (cmp >= 0)
                        : (opcode == OP_DLT_REG_REG_REG) ? (cmp < 0) : (cmp <= 0);
            if (!unboxed_r0) {
                if (!v0) return RXVM_AUTO_HELPER_DEOPT;
                set_int(v0, (rxinteger)res);
            }
            return res;
        }
        case OP_DEXTR_REG_REG_REG: {
            if (!v0 || !v1) return RXVM_AUTO_HELPER_DEOPT;
            rxinteger exp_out = 0;
            size_t req_sz = is_mc ? rxvm_mc_required_string_size(dec, v2)
                                  : dec->getRequiredStringSize(dec, v2);
            if (v0 == v2) {
                extend_string_buffer(st->work_scratch, req_sz);
                if (is_mc) rxvm_mc_extract(dec, rxvm_mutable_str_ptr(st->work_scratch), &exp_out, v2);
                else dec->decimalExtract(dec, rxvm_mutable_str_ptr(st->work_scratch), &exp_out, v2);
                if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                    dec->base.signal_number = 0;
                    dec->base.signal_string = NULL;
                    return RXVM_AUTO_HELPER_DEOPT;
                }
                size_t wlen = strlen(rxvm_str_ptr(st->work_scratch));
                set_known_utf8_string(v0, rxvm_str_ptr(st->work_scratch), wlen, wlen);
            } else {
                prep_string_buffer(v0, req_sz);
                if (is_mc) rxvm_mc_extract(dec, rxvm_mutable_str_ptr(v0), &exp_out, v2);
                else dec->decimalExtract(dec, rxvm_mutable_str_ptr(v0), &exp_out, v2);
                if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                    dec->base.signal_number = 0;
                    dec->base.signal_string = NULL;
                    return RXVM_AUTO_HELPER_DEOPT;
                }
                finish_ascii_string_write(v0, strlen(rxvm_str_ptr(v0)));
            }
            set_int(v1, exp_out);
            return 0;
        }
        default:
            return RXVM_AUTO_HELPER_DEOPT;
    }
}

static int32_t cb_dec_lit(void *raw_rt, uint32_t proc_id, uint32_t pc, uint32_t packed_opcode,
                          void *raw_v0, void *raw_v1, const char *lit) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    uint32_t hflags = packed_opcode >> 24;
    uint32_t opcode = packed_opcode & 0x00ffffffu;
    int unboxed_r0 = (hflags & 4u) != 0;
    value *v0 = unboxed_r0 ? NULL : (value *)raw_v0;
    value *v1 = (value *)raw_v1;
    if (!v1 || !lit || !st->work_scratch) return RXVM_AUTO_HELPER_DEOPT;

    int is_mc = 0;
    decplugin *dec = auto_sync_decplugin(st, &is_mc);
    if (!dec) return RXVM_AUTO_HELPER_DEOPT;

    switch (opcode) {
        case OP_DADD_REG_REG_DECIMAL:
        case OP_DSUB_REG_REG_DECIMAL:
        case OP_DSUB_REG_DECIMAL_REG:
        case OP_DMULT_REG_REG_DECIMAL:
        case OP_DDIV_REG_REG_DECIMAL:
        case OP_DDIV_REG_DECIMAL_REG:
        case OP_DPOW_REG_REG_DECIMAL:
        case OP_DPOW_REG_DECIMAL_REG: {
            if (!v0) return RXVM_AUTO_HELPER_DEOPT;
            value *out = st->work_scratch;
            if (is_mc) {
                if (opcode == OP_DADD_REG_REG_DECIMAL) rxvm_mc_add_lit(dec, out, v1, lit);
                else if (opcode == OP_DSUB_REG_REG_DECIMAL) rxvm_mc_sub_lit(dec, out, v1, lit);
                else if (opcode == OP_DSUB_REG_DECIMAL_REG) rxvm_mc_rsub_lit(dec, out, lit, v1);
                else if (opcode == OP_DMULT_REG_REG_DECIMAL) rxvm_mc_mul_lit(dec, out, v1, lit);
                else if (opcode == OP_DDIV_REG_REG_DECIMAL) rxvm_mc_div_lit(dec, out, v1, lit);
                else if (opcode == OP_DDIV_REG_DECIMAL_REG) rxvm_mc_rdiv_lit(dec, out, lit, v1);
                else if (opcode == OP_DPOW_REG_REG_DECIMAL) rxvm_mc_pow_lit(dec, out, v1, lit);
                else rxvm_mc_rpow_lit(dec, out, lit, v1);
            } else {
                value *op = value_f();
                if (!op) return RXVM_AUTO_HELPER_DEOPT;
                dec->decimalFromString(dec, op, lit);
                if (dec->base.signal_number == 0) {
                    if (opcode == OP_DADD_REG_REG_DECIMAL) dec->decimalAdd(dec, out, v1, op);
                    else if (opcode == OP_DSUB_REG_REG_DECIMAL) dec->decimalSub(dec, out, v1, op);
                    else if (opcode == OP_DSUB_REG_DECIMAL_REG) dec->decimalSub(dec, out, op, v1);
                    else if (opcode == OP_DMULT_REG_REG_DECIMAL) dec->decimalMul(dec, out, v1, op);
                    else if (opcode == OP_DDIV_REG_REG_DECIMAL) dec->decimalDiv(dec, out, v1, op);
                    else if (opcode == OP_DDIV_REG_DECIMAL_REG) dec->decimalDiv(dec, out, op, v1);
                    else if (opcode == OP_DPOW_REG_REG_DECIMAL) dec->decimalPow(dec, out, v1, op);
                    else dec->decimalPow(dec, out, op, v1);
                }
                value_free(op);
            }
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            auto_commit_decimal_scratch(v0, out);
            return 0;
        }
        case OP_DIDIV_REG_REG_DECIMAL:
        case OP_DIDIV_REG_DECIMAL_REG:
        case OP_DMOD_REG_REG_DECIMAL:
        case OP_DMOD_REG_DECIMAL_REG: {
            if (!v0 || proc_id >= st->proc_count || !st->hooks.exec_vm_op) return RXVM_AUTO_HELPER_DEOPT;
            if (st->hooks.exec_vm_op(st->ctx, st->procs[proc_id].mod, st->procs[proc_id].proc,
                                     pc, opcode, st->work_scratch, v1, NULL, NULL,
                                     st->root_caller_frame, &st->jit_num_ctx, NULL) < 0) {
                return RXVM_AUTO_HELPER_DEOPT;
            }
            auto_commit_decimal_scratch(v0, st->work_scratch);
            return 0;
        }
        case OP_DEQ_REG_REG_DECIMAL:
        case OP_DNE_REG_REG_DECIMAL:
        case OP_DGT_REG_REG_DECIMAL:
        case OP_DGT_REG_DECIMAL_REG:
        case OP_DGTE_REG_REG_DECIMAL:
        case OP_DGTE_REG_DECIMAL_REG:
        case OP_DLT_REG_REG_DECIMAL:
        case OP_DLT_REG_DECIMAL_REG:
        case OP_DLTE_REG_REG_DECIMAL:
        case OP_DLTE_REG_DECIMAL_REG: {
            int cmp = is_mc ? rxvm_mc_compare_string(dec, v1, lit) : dec->decimalCompareString(dec, v1, lit);
            if (__builtin_expect(dec->base.signal_number != 0, 0)) {
                dec->base.signal_number = 0;
                dec->base.signal_string = NULL;
                return RXVM_AUTO_HELPER_DEOPT;
            }
            int32_t res = 0;
            switch (opcode) {
                case OP_DEQ_REG_REG_DECIMAL:  res = (cmp == 0); break;
                case OP_DNE_REG_REG_DECIMAL:  res = (cmp != 0); break;
                case OP_DGT_REG_REG_DECIMAL:  res = (cmp > 0);  break;
                case OP_DGT_REG_DECIMAL_REG:  res = (cmp < 0);  break;
                case OP_DGTE_REG_REG_DECIMAL: res = (cmp >= 0); break;
                case OP_DGTE_REG_DECIMAL_REG: res = (cmp <= 0); break;
                case OP_DLT_REG_REG_DECIMAL:  res = (cmp < 0);  break;
                case OP_DLT_REG_DECIMAL_REG:  res = (cmp > 0);  break;
                case OP_DLTE_REG_REG_DECIMAL: res = (cmp <= 0); break;
                case OP_DLTE_REG_DECIMAL_REG: res = (cmp >= 0); break;
                default: break;
            }
            if (!unboxed_r0) {
                if (!v0) return RXVM_AUTO_HELPER_DEOPT;
                set_int(v0, (rxinteger)res);
            }
            return res;
        }
        default:
            return RXVM_AUTO_HELPER_DEOPT;
    }
}

static void *cb_minlink_grow(void *raw_rt, void *raw_root, int64_t one_based) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_rt;
    st->abi.global_epoch++;
    value *root = (value *)raw_root;
    if (!root || one_based < 1 || (uint64_t)one_based > RXVM_MAX_ATTRIBUTES) return NULL;
    size_t idx1 = (size_t)one_based;
    if (idx1 > rxvm_num_attrs(root)) {
        set_num_attributes(root, idx1);
    }
    if (root->kind == RXVM_VAL_OBJ) {
        root->u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
    }
    return rxvm_attr_at(root, idx1 - 1u);
}

static int32_t cb_cow_detach_binary(void *raw_val) {
    value *v = (value *)raw_val;
    if (!v) return -1;
    if (rxvm_binary_ensure_writable(v) != 0) {
        RX_PANIC_OOM("detach COW binary buffer", rxvm_bin_len(v), "binary write");
    }
    return 0;
}

static const rxvm_auto_callbacks g_auto_callbacks = {
    cb_acquire_warm_frame,
    cb_release_warm_frame_slow,
    cb_exec_helper,
    cb_store_boxed_return,
    cb_store_scalar_return,
    cb_seq_const_slow,
    cb_req_const_slow,
    cb_call_cold,
    cb_deopt_leaf,
    cb_deopt_caller,
    cb_deopt_bind_return,
    cb_null_reg,
    cb_load_const_str,
    cb_scopy_reg,
    cb_copy_reg,
    cb_set_int_slow,
    cb_minlink_grow,
    cb_store_float_return,
    cb_set_float_slow,
    cb_fmath,
    cb_dcopy_reg,
    cb_dec_unary,
    cb_dec_rrr,
    cb_dec_lit,
    cb_cow_detach_binary,
    rxvm_auto_cb_call_native,
    cb_get_int_slow,
    cb_dcall,
    cb_set_int_cursor_slow
};

/* Direct extern callback symbols linked by rxforge objects and librxstdlib_forge.a. */
void *rxvm_auto_cb_acquire_warm_frame(void *rt, uint32_t proc_id, uint32_t depth) {
    return cb_acquire_warm_frame(rt, proc_id, depth);
}
void rxvm_auto_cb_release_warm_frame_slow(void *rt, void *wf) {
    cb_release_warm_frame_slow(rt, wf);
}
int32_t rxvm_auto_cb_exec_helper(void *rt, uint32_t proc_id, uint32_t pc, uint32_t opcode,
                                 void *v0, void *v1, void *v2, void *v3, int64_t imm) {
    return cb_exec_helper(rt, proc_id, pc, opcode, v0, v1, v2, v3, imm);
}
void rxvm_auto_cb_store_boxed_return(void *rt, void *ret_cell, void *src_cell, void *wf_or_null) {
    cb_store_boxed_return(rt, ret_cell, src_cell, wf_or_null);
}
void rxvm_auto_cb_store_scalar_return(void *ret_cell, int64_t val) {
    cb_store_scalar_return(ret_cell, val);
}
int32_t rxvm_auto_cb_seq_const_slow(const void *val_cell, const char *str, uint32_t len) {
    return cb_seq_const_slow(val_cell, str, len);
}
int32_t rxvm_auto_cb_req_const_slow(const void *val_cell, const char *str, uint32_t len, int32_t non_num) {
    return cb_req_const_slow(val_cell, str, len, non_num);
}
uint64_t rxvm_auto_cb_dcall(void *rt, uint32_t caller_proc_id, uint32_t call_pc,
                            uint32_t return_pc, int64_t fn_ptr_val, void *ret_cell,
                            uint64_t argc, void *a0, void *a1, void *a2, void *a3) {
    return cb_dcall(rt, caller_proc_id, call_pc, return_pc, fn_ptr_val, ret_cell, argc, a0, a1, a2, a3);
}
uint64_t rxvm_auto_cb_call_cold(void *rt, uint32_t caller_proc_id, uint32_t call_pc,
                                uint32_t callee_id, void *ret_cell, uint64_t argc,
                                void *a0, void *a1, void *a2, void *a3) {
    return cb_call_cold(rt, caller_proc_id, call_pc, callee_id, ret_cell, argc, a0, a1, a2, a3);
}
void *rxvm_auto_cb_deopt_leaf(void *rt, uint32_t proc_id, uint32_t pc, uint32_t argc,
                              void *wf_or_null, uint64_t num_lo, uint32_t num_hi) {
    return cb_deopt_leaf(rt, proc_id, pc, argc, wf_or_null, num_lo, num_hi);
}
void *rxvm_auto_cb_deopt_caller(void *rt, uint32_t proc_id, uint32_t return_pc,
                                uint32_t caller_arg_base, uint32_t argc,
                                void *wf_or_null, uint64_t num_lo, uint32_t num_hi) {
    return cb_deopt_caller(rt, proc_id, return_pc, caller_arg_base, argc, wf_or_null, num_lo, num_hi);
}
void rxvm_auto_cb_deopt_bind_return(void *rt, void *caller_frame, uint32_t ret_reg_idx) {
    cb_deopt_bind_return(rt, caller_frame, ret_reg_idx);
}
void rxvm_auto_cb_null_reg(void *rt, void *val_cell) {
    cb_null_reg(rt, val_cell);
}
void rxvm_auto_cb_load_const_str(void *rt, void *val_cell, const void *const_str_ptr) {
    cb_load_const_str(rt, val_cell, const_str_ptr);
}
void rxvm_auto_cb_load_rodata_str(void *rt, void *val_cell, const char *bytes,
                                  uint32_t byte_len, uint32_t char_len) {
    (void)rt;
    value *v = (value *)val_cell;
    if (!v) return;
    const char *src = bytes ? bytes : "";
    rxvm_string_metric length = rxvm_value_narrow_string_metric_or_fail((size_t)byte_len);
    uint16_t keep_tid = 0u;
    uint8_t keep_flags;
    if (v->kind == RXVM_VAL_STR && v->u.str != 0 &&
        !RXVM_VALUE_STRING_IS_COW(v) &&
        (v->val_flags & (RXVM_VAL_FLAG_OVERWRITE_SLOW_MASK |
                         RXVM_VAL_FLAG_RXPA_SIGNAL)) == 0u &&
        (size_t)length <= v->u.str->capacity) {
        rxvm_str_box *box = v->u.str;
        if (length) memcpy(rxvm_str_box_data(box), src, length);
        rxvm_str_box_data(box)[length] = '\0';
        box->byte_len = length;
#ifndef NUTF8
        box->char_len = (rxvm_string_metric)char_len;
        box->cache_byte_pos = 0u;
        box->cache_char_pos = 0u;
#endif
        v->status.all_type_flags &= ~(RXFLAG_VM_PRIVATE_MASK | RXFLAG_LANG_NORMAL_FORM_MASK);
#ifndef NUTF8
        mark_utf8_valid_count(v);
        if (char_len == byte_len) {
            mark_string_normalization_certificates(v, RXFLAG_LANG_NORMAL_FORM_MASK);
        }
#endif
        return;
    }
    if (__builtin_expect(!rxvm_val_is_fast_overwrite_clean(v), 0)) {
        if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
        if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(v, 1);
        }
        keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
    }
    keep_flags = (uint8_t)(v->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK |
             (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
    v->kind = RXVM_VAL_CSTR;
    v->val_flags = keep_flags;
    v->meta_i16 = (int16_t)keep_tid;
    v->u.cstr.ptr = src;
    v->u.cstr.byte_len = length;
#if UINTPTR_MAX == UINT64_MAX
#ifndef NUTF8
    v->u.cstr.char_len = (rxvm_string_metric)char_len;
#else
    v->u.cstr.char_len = length;
#endif
#endif
    v->status.all_type_flags &= ~(RXFLAG_VM_PRIVATE_MASK | RXFLAG_LANG_NORMAL_FORM_MASK);
#ifndef NUTF8
    rxvm_cstr_cache_reset(v);
    mark_utf8_valid_count(v);
    if (char_len == byte_len) {
        mark_string_normalization_certificates(v, RXFLAG_LANG_NORMAL_FORM_MASK);
    }
#else
    (void)char_len;
#endif
}
int64_t rxvm_auto_cb_get_int_slow(const void *val_cell) {
    return cb_get_int_slow(val_cell);
}
void rxvm_auto_cb_scopy_reg(void *rt, void *dst_cell, void *src_cell) {
    cb_scopy_reg(rt, dst_cell, src_cell);
}
void rxvm_auto_cb_copy_reg(void *rt, uint32_t proc_id, void *dst_cell, void *src_cell) {
    cb_copy_reg(rt, proc_id, dst_cell, src_cell);
}
void rxvm_auto_cb_set_int_slow(void *rt, void *val_cell, int64_t val) {
    cb_set_int_slow(rt, val_cell, val);
}
void rxvm_auto_cb_set_int_cursor_slow(void *rt, void *val_cell, int64_t val) {
    cb_set_int_cursor_slow(rt, val_cell, val);
}
void *rxvm_auto_cb_minlink_grow(void *rt, void *root_cell, int64_t one_based) {
    return cb_minlink_grow(rt, root_cell, one_based);
}
void rxvm_auto_cb_store_float_return(void *ret_cell, double val) {
    cb_store_float_return(ret_cell, val);
}
void rxvm_auto_cb_set_float_slow(void *rt, void *val_cell, double val) {
    cb_set_float_slow(rt, val_cell, val);
}
double rxvm_auto_cb_fmath(uint32_t math_op, double x, double y) {
    return cb_fmath(math_op, x, y);
}
void rxvm_auto_cb_dcopy_reg(void *rt, void *dst_cell, void *src_cell) {
    cb_dcopy_reg(rt, dst_cell, src_cell);
}
int32_t rxvm_auto_cb_dec_unary(void *rt, uint32_t opcode, void *v0, const char *lit) {
    return cb_dec_unary(rt, opcode, v0, lit);
}
int32_t rxvm_auto_cb_dec_rrr(void *rt, uint32_t proc_id, uint32_t pc, uint32_t packed_opcode,
                             void *v0, void *v1, void *v2) {
    return cb_dec_rrr(rt, proc_id, pc, packed_opcode, v0, v1, v2);
}
int32_t rxvm_auto_cb_dec_lit(void *rt, uint32_t proc_id, uint32_t pc, uint32_t packed_opcode,
                             void *v0, void *v1, const char *lit) {
    return cb_dec_lit(rt, proc_id, pc, packed_opcode, v0, v1, lit);
}
int32_t rxvm_auto_cb_cow_detach_binary(void *val_cell) {
    return cb_cow_detach_binary(val_cell);
}

/* --- Procedure Static Analyzer & Decoder --- */

typedef struct decoded_proc_arena {
    rxvm_auto_inst *insts;
    uint32_t inst_cap;
    uint8_t *reg_flags;
    uint8_t *slot_write_buckets;
    void **fixed_ptrs;
    rxvm_auto_jump_table *jtables;
    uint32_t **jt_insts;
    uint32_t **jt_pcs;
    int64_t **jt_case_keys;
    uint32_t **jt_case_insts;
    uint32_t **jt_case_pcs;
    uint32_t jt_count;
} decoded_proc_arena;

static void free_decoded_arena(decoded_proc_arena *a) {
    if (!a) return;
    free(a->insts);
    free(a->reg_flags);
    free(a->slot_write_buckets);
    free(a->fixed_ptrs);
    for (uint32_t i = 0; i < a->jt_count; ++i) {
        free(a->jt_insts[i]);
        free(a->jt_pcs[i]);
        if (a->jt_case_keys) free(a->jt_case_keys[i]);
        if (a->jt_case_insts) free(a->jt_case_insts[i]);
        if (a->jt_case_pcs) free(a->jt_case_pcs[i]);
    }
    free(a->jt_insts);
    free(a->jt_pcs);
    free(a->jt_case_keys);
    free(a->jt_case_insts);
    free(a->jt_case_pcs);
    free(a->jtables);
}

static rxvm_auto_inst *push_inst(decoded_proc_arena *a, uint32_t *count, uint16_t op, uint32_t pc) {
    if (*count >= a->inst_cap) {
        uint32_t nc = a->inst_cap ? a->inst_cap * 2u : 256u;
        rxvm_auto_inst *ni = (rxvm_auto_inst *)realloc(a->insts, nc * sizeof(*ni));
        if (!ni) return NULL;
        a->insts = ni;
        a->inst_cap = nc;
    }
    rxvm_auto_inst *ins = &a->insts[(*count)++];
    memset(ins, 0, sizeof(*ins));
    ins->op = op;
    ins->pc = pc;
    ins->r0 = ins->r1 = ins->r2 = ins->r3 = UINT32_MAX;
    return ins;
}

static uint16_t auto_jt_u16(const unsigned char *b) {
    return (uint16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
}

static uint32_t auto_jt_u32(const unsigned char *b) {
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
           ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

typedef struct auto_jt_collect_ctx {
    uint32_t start;
    uint32_t end;
    uint32_t *pcs;
    uint32_t count;
    uint32_t cap;
} auto_jt_collect_ctx;

static int auto_jt_add_target(auto_jt_collect_ctx *jc, uint32_t tpc) {
    if (tpc < jc->start || tpc >= jc->end) return 0;
    for (uint32_t i = 0; i < jc->count; ++i) {
        if (jc->pcs[i] == tpc) return 1;
    }
    if (jc->count >= jc->cap) return 0;
    jc->pcs[jc->count++] = tpc;
    return 1;
}

static int auto_jt_visit_acph(void *raw, const unsigned char *key, uint32_t key_len, uint32_t target) {
    (void)key;
    (void)key_len;
    return auto_jt_add_target((auto_jt_collect_ctx *)raw, target);
}

static int64_t auto_jt_i64_le(const unsigned char *b) {
    uint64_t u = 0;
    for (int i = 0; i < 8; ++i) u |= ((uint64_t)b[i]) << (i * 8);
    return (int64_t)u;
}

typedef struct auto_jt_int_ctx {
    uint32_t start;
    uint32_t end;
    int64_t *keys;
    uint32_t *pcs;
    uint32_t count;
    uint32_t cap;
} auto_jt_int_ctx;

static int auto_jt_add_int_case(auto_jt_int_ctx *ic, int64_t kv, uint32_t tpc) {
    if (tpc < ic->start || tpc >= ic->end) return 0;
    for (uint32_t i = 0; i < ic->count; ++i) {
        if (ic->keys[i] == kv) return 1;
    }
    if (ic->count >= ic->cap) return 0;
    ic->keys[ic->count] = kv;
    ic->pcs[ic->count] = tpc;
    ic->count++;
    return 1;
}

static int auto_jt_visit_acph_int(void *raw, const unsigned char *key, uint32_t key_len, uint32_t target) {
    auto_jt_int_ctx *ic = (auto_jt_int_ctx *)raw;
    if (target < ic->start || target >= ic->end) return 0;
    if (key_len != 8u) return 1;
    return auto_jt_add_int_case(ic, auto_jt_i64_le(key), target);
}

static int collect_jtable_int_switch(const string_constant *tbl, size_t inst_size,
                                     uint32_t start, uint32_t end, uint32_t ft_pc,
                                     int64_t **out_keys, uint32_t **out_pcs, uint32_t *out_count) {
    if (!tbl || tbl->string_len < RX_JTABLE_HEADER_SIZE) return 0;
    if (ft_pc < start || ft_pc >= end) return 0;
    const unsigned char *bytes = (const unsigned char *)tbl->string;
    const size_t length = tbl->string_len;
    const unsigned char alg = bytes[0];
    const size_t header = auto_jt_u16(bytes + 2);
    const uint32_t fixed_klen = auto_jt_u32(bytes + 4);
    const size_t cases = auto_jt_u32(bytes + 8);
    if (alg < RX_JTABLE_ALG_LINEAR || alg > RX_JTABLE_ALG_ACPH) return 0;
    if (cases == 0 || cases > 2048u || header < RX_JTABLE_HEADER_SIZE || header > length) return 0;
    if (fixed_klen != 0u && fixed_klen != 8u) {
        *out_keys = NULL;
        *out_pcs = NULL;
        *out_count = 0;
        return 1;
    }
    uint32_t cap = (uint32_t)cases;
    int64_t *keys = (int64_t *)malloc(cap * sizeof(int64_t));
    uint32_t *pcs = (uint32_t *)malloc(cap * sizeof(uint32_t));
    if (!keys || !pcs) { free(keys); free(pcs); return 0; }
    auto_jt_int_ctx ic = {start, end, keys, pcs, 0, cap};

    if (alg == RX_JTABLE_ALG_ACPH) {
        if (header != RX_JTABLE_ACPH_HEADER_SIZE ||
            !rx_jtable_visit_acph(bytes, length, inst_size, auto_jt_visit_acph_int, &ic)) {
            free(keys); free(pcs);
            return 0;
        }
    } else if (alg == RX_JTABLE_ALG_LINEAR) {
        if (header != RX_JTABLE_HEADER_SIZE || cases > (length - header) / RX_JTABLE_LINEAR_ENTRY_SIZE) {
            free(keys); free(pcs);
            return 0;
        }
        for (size_t row = 0; row < cases; ++row) {
            const unsigned char *e = bytes + header + row * RX_JTABLE_LINEAR_ENTRY_SIZE;
            uint32_t koff = auto_jt_u32(e);
            uint32_t klen = auto_jt_u32(e + 4);
            uint32_t target = auto_jt_u32(e + 8);
            if ((size_t)koff > length || (size_t)klen > length - (size_t)koff ||
                target >= inst_size || target < start || target >= end) {
                free(keys); free(pcs);
                return 0;
            }
            if (klen == 8u && !auto_jt_add_int_case(&ic, auto_jt_i64_le(bytes + koff), target)) {
                free(keys); free(pcs);
                return 0;
            }
        }
    } else {
        if (header != RX_JTABLE_OPEN_HEADER_SIZE) { free(keys); free(pcs); return 0; }
        size_t rows = auto_jt_u32(bytes + 12);
        if (rows < 2u || (rows & (rows - 1u)) != 0 || cases > rows / 2u ||
            rows > (length - header) / RX_JTABLE_OPEN_SLOT_SIZE) {
            free(keys); free(pcs);
            return 0;
        }
        for (size_t row = 0; row < rows; ++row) {
            const unsigned char *s = bytes + header + row * RX_JTABLE_OPEN_SLOT_SIZE;
            uint32_t shash = auto_jt_u32(s);
            uint32_t koff = auto_jt_u32(s + 4);
            if (koff == RX_JTABLE_OPEN_EMPTY) continue;
            uint32_t klen = auto_jt_u32(s + 8);
            uint32_t target = auto_jt_u32(s + 12);
            if ((size_t)koff > length || (size_t)klen > length - (size_t)koff ||
                target >= inst_size || target < start || target >= end ||
                shash != rx_jtable_hash_bytes(bytes + koff, klen)) {
                free(keys); free(pcs);
                return 0;
            }
            if (klen == 8u && !auto_jt_add_int_case(&ic, auto_jt_i64_le(bytes + koff), target)) {
                free(keys); free(pcs);
                return 0;
            }
        }
    }
    *out_keys = keys;
    *out_pcs = pcs;
    *out_count = ic.count;
    return 1;
}

static int collect_jtable_targets(const string_constant *tbl, size_t inst_size,
                                  uint32_t start, uint32_t end, uint32_t ft_pc,
                                  uint32_t **out_pcs, uint32_t *out_count) {
    if (!tbl || tbl->string_len < RX_JTABLE_HEADER_SIZE) return 0;
    const unsigned char *bytes = (const unsigned char *)tbl->string;
    const size_t length = tbl->string_len;
    const size_t header = auto_jt_u16(bytes + 2);
    const size_t cases = auto_jt_u32(bytes + 8);
    if (cases == 0 || cases > 2048u || header > length) return 0;

    uint32_t cap = (uint32_t)cases + 2u;
    uint32_t *pcs = (uint32_t *)malloc(cap * sizeof(uint32_t));
    if (!pcs) return 0;
    auto_jt_collect_ctx jc = {start, end, pcs, 0, cap};
    if (ft_pc >= start && ft_pc < end) jc.pcs[jc.count++] = ft_pc;

    if (bytes[0] == RX_JTABLE_ALG_ACPH) {
        if (!rx_jtable_visit_acph(bytes, length, inst_size, auto_jt_visit_acph, &jc)) {
            free(pcs);
            return 0;
        }
    } else {
        size_t rows = 0, stride = 0, key_field = 0;
        if (bytes[0] == RX_JTABLE_ALG_LINEAR && header == RX_JTABLE_HEADER_SIZE) {
            rows = cases;
            stride = RX_JTABLE_LINEAR_ENTRY_SIZE;
            key_field = 0;
        } else if (bytes[0] == RX_JTABLE_ALG_OPENHASH && header == RX_JTABLE_OPEN_HEADER_SIZE) {
            rows = auto_jt_u32(bytes + 12);
            if (rows < 2 || (rows & (rows - 1)) != 0 || cases > rows / 2) { free(pcs); return 0; }
            stride = RX_JTABLE_OPEN_SLOT_SIZE;
            key_field = 4;
        } else {
            free(pcs);
            return 0;
        }
        if (rows > (length - header) / stride) { free(pcs); return 0; }
        for (size_t row = 0; row < rows; ++row) {
            const unsigned char *fields = bytes + header + row * stride + key_field;
            const size_t key = auto_jt_u32(fields);
            if (key_field && key == RX_JTABLE_OPEN_EMPTY) continue;
            uint32_t target = auto_jt_u32(fields + 8);
            if (!auto_jt_add_target(&jc, target)) { free(pcs); return 0; }
        }
    }
    *out_pcs = pcs;
    *out_count = jc.count;
    return 1;
}

/*
 * Pre-parse clean finite 1..18-digit decimal literals at decode time so JIT/AOT
 * can emit immediate Tier-1 62-bit fast-decimal metadata with zero string scan.
 * Packed meta layout: uint16_t(int16_t(exp)) | (uint8_t(digits) << 16) | (uint8_t(flags) << 24).
 */
static int auto_try_preparse_fast_dec_lit(const char *str, uint32_t len,
                                          uint64_t *out_coeff, uint32_t *out_packed_meta) {
    if (!str || len == 0u || str[len] != '\0') return 0;
    uint32_t i = 0u;
    int neg = 0;
    if (str[i] == '-') {
        neg = 1;
        i++;
    } else if (str[i] == '+') {
        i++;
    }
    if (i >= len) return 0;

    uint64_t coeff = 0ULL;
    int sig_digits = 0;
    int frac_digits = 0;
    int seen_dot = 0;
    int has_digit = 0;

    while (i < len) {
        unsigned int d = (unsigned int)(unsigned char)str[i] - (unsigned int)'0';
        if (d <= 9u) {
            has_digit = 1;
            if (seen_dot) {
                if (frac_digits > 15000) return 0;
                frac_digits++;
            }
            if (!(sig_digits == 0 && d == 0u)) {
                if (sig_digits >= 18) return 0;
                coeff = coeff * 10ULL + (uint64_t)d;
                sig_digits++;
            }
            i++;
            continue;
        }
        if (str[i] == '.' && !seen_dot) {
            seen_dot = 1;
            i++;
            continue;
        }
        break;
    }
    if (!has_digit) return 0;

    int64_t exp_val = 0;
    if (i < len) {
        if (str[i] != 'e' && str[i] != 'E') return 0;
        i++;
        if (i >= len) return 0;
        int nege = 0;
        if (str[i] == '-') {
            nege = 1;
            i++;
        } else if (str[i] == '+') {
            i++;
        }
        if (i >= len) return 0;
        unsigned int ed = (unsigned int)(unsigned char)str[i] - (unsigned int)'0';
        if (ed > 9u) return 0;
        while (i < len) {
            ed = (unsigned int)(unsigned char)str[i] - (unsigned int)'0';
            if (ed > 9u) return 0;
            exp_val = exp_val * 10 + (int64_t)ed;
            if (exp_val > 30000) return 0;
            i++;
        }
        if (nege) exp_val = -exp_val;
    }

    int64_t final_exp = exp_val - (int64_t)frac_digits;
    if (final_exp < -15000 || final_exp > 15000) return 0;

    uint8_t eff_digits = (sig_digits == 0) ? 1u : (uint8_t)sig_digits;
    uint8_t fl = (uint8_t)(RXVM_DEC_FAST_ACTIVE | (neg ? RXVM_DEC_FAST_NEG : 0u));
    *out_coeff = coeff;
    *out_packed_meta = (uint32_t)(uint16_t)(int16_t)final_exp |
                       ((uint32_t)eff_digits << 16) |
                       ((uint32_t)fl << 24);
    return 1;
}

static uint8_t auto_dec_subop_of(unsigned op) {
    switch (op) {
        case OP_LOAD_REG_DECIMAL: return AUTO_DEC_LOAD_LIT;
        case OP_DADD_REG_REG_REG:
        case OP_DADD_REG_REG_DECIMAL:
            return AUTO_DEC_ADD;
        case OP_DSUB_REG_REG_REG:
        case OP_DSUB_REG_REG_DECIMAL:
        case OP_DSUB_REG_DECIMAL_REG:
            return AUTO_DEC_SUB;
        case OP_DMULT_REG_REG_REG:
        case OP_DMULT_REG_REG_DECIMAL:
            return AUTO_DEC_MUL;
        case OP_DEQ_REG_REG_REG:
        case OP_DEQ_REG_REG_DECIMAL:
        case OP_DEQBR_ID_REG_REG:
            return AUTO_DEC_EQ;
        case OP_DNE_REG_REG_REG:
        case OP_DNE_REG_REG_DECIMAL:
            return AUTO_DEC_NE;
        case OP_DGT_REG_REG_REG:
        case OP_DGT_REG_REG_DECIMAL:
        case OP_DGT_REG_DECIMAL_REG:
        case OP_DGTBR_ID_REG_REG:
            return AUTO_DEC_GT;
        case OP_DGTE_REG_REG_REG:
        case OP_DGTE_REG_REG_DECIMAL:
        case OP_DGTE_REG_DECIMAL_REG:
            return AUTO_DEC_GTE;
        case OP_DLT_REG_REG_REG:
        case OP_DLT_REG_REG_DECIMAL:
        case OP_DLT_REG_DECIMAL_REG:
        case OP_DLTBR_ID_REG_REG:
            return AUTO_DEC_LT;
        case OP_DLTE_REG_REG_REG:
        case OP_DLTE_REG_REG_DECIMAL:
        case OP_DLTE_REG_DECIMAL_REG:
            return AUTO_DEC_LTE;
        default:
            return AUTO_DEC_NONE;
    }
}

static int decode_procedure(rxvm_jit_auto_state *st, auto_proc_slot *slot,
                            rxvm_auto_proc_desc *out, decoded_proc_arena *arena) {
    memset(out, 0, sizeof(*out));
    memset(arena, 0, sizeof(*arena));
    proc_runtime *proc = slot->proc;
    module *mod = slot->mod;
    if (!mod || !mod->segment.binary) return 0;
    const bin_code *code = mod->segment.binary;
    const unsigned char *cpool = mod->segment.const_pool;
    const uint32_t start = (uint32_t)proc->start;
    const uint32_t end = (uint32_t)proc->end;
    const uint32_t span = end - start;
    const uint32_t n_slots = slot->nominal_slots;
    const uint32_t owned = slot->owned_locals;

    uint32_t *pc_to_first_inst = (uint32_t *)malloc((span + 1u) * sizeof(uint32_t));
    uint32_t *reg_reads = (uint32_t *)calloc(n_slots, sizeof(uint32_t));
    uint32_t *reg_writes = (uint32_t *)calloc(n_slots, sizeof(uint32_t));
    uint32_t *link_writes = (uint32_t *)calloc(n_slots, sizeof(uint32_t));
    uint32_t *null_writes = (uint32_t *)calloc(n_slots, sizeof(uint32_t));
    uint32_t *endlife_ops = (uint32_t *)calloc(n_slots, sizeof(uint32_t));
    uint32_t *total_r_mentions = (uint32_t *)calloc(n_slots, sizeof(uint32_t));
    uint8_t *boxed_required = (uint8_t *)calloc(n_slots, sizeof(uint8_t));
    uint8_t *link_only_owned = (uint8_t *)malloc(n_slots * sizeof(uint8_t));
    uint8_t *in_call_window = (uint8_t *)calloc(n_slots, sizeof(uint8_t));
    uint8_t *written_by_call = (uint8_t *)calloc(n_slots, sizeof(uint8_t));
    uint8_t *int_used = (uint8_t *)calloc(n_slots, sizeof(uint8_t));
    uint8_t *float_used = (uint8_t *)calloc(n_slots, sizeof(uint8_t));
    uint8_t *pc_is_target = (uint8_t *)calloc(span + 1u, sizeof(uint8_t));
    if (!pc_to_first_inst || !reg_reads || !reg_writes || !link_writes ||
        !null_writes || !endlife_ops || !total_r_mentions || !boxed_required ||
        !link_only_owned || !in_call_window || !written_by_call ||
        !int_used || !float_used || !pc_is_target) {
        free(pc_to_first_inst); free(reg_reads); free(reg_writes); free(link_writes);
        free(null_writes); free(endlife_ops); free(total_r_mentions); free(boxed_required); free(link_only_owned);
        free(in_call_window); free(written_by_call); free(int_used); free(float_used); free(pc_is_target);
        return 0;
    }
    for (uint32_t i = 0; i <= span; ++i) pc_to_first_inst[i] = UINT32_MAX;
    memset(link_only_owned, 1, n_slots);

    /* Non-owned slots (globals, a0, incoming args) are always VIRTUAL_PTR */
    for (uint32_t r = owned; r < n_slots; ++r) {
        boxed_required[r] = 1;
        link_only_owned[r] = 0;
    }

    uint32_t max_arg_seen = 0;
    int has_self_call = 0;
    int has_native_call = 0;
    uint32_t native_window = n_slots;

    /* Pass 1: Validate opcodes, find branch targets, count register uses & boxed requirements */
    for (uint32_t pc = start; pc < end; ) {
        unsigned op = code[pc].instruction.opcode;
        if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) {
            slot->state = AUTO_PROC_REJECTED;
            goto fail;
        }
        /* Reject frame-local signal setup, dynamic calls, or I/O; cold decimal paths use deopt + circuit breaker */
        switch (op) {
            case OP_SIGBR_ID_STRING:
            case OP_SIGCATCH_ID_REG_STRING:
            case OP_SIGCALL_FUNC_STRING:
            case OP_SIGCALLBR_ID_FUNC_STRING:
            case OP_SIGIGNORE_STRING:
            case OP_SIGHALT_STRING:
            case OP_SIGPUSH_STRING:
            case OP_SIGPOP_STRING:
            case OP_SIGPUSHM_INT:
            case OP_SIGCATCHM_ID_REG_INT:
            case OP_SIGPOPM_INT:
            case OP_FIBERFORK_REG_REG_INT_REG:
            case OP_LINKARG_REG_INT:
            case OP_LINKARG_REG_REG_INT:
                st->reject_op_counts[op]++;
                slot->reject_reason = (uint16_t)op;
                slot->state = AUTO_PROC_REJECTED;
                goto fail;
            case OP_SAY_REG:
            case OP_SAY_INT:
            case OP_SAY_STRING:
            case OP_FOPEN_REG_REG_REG:
            case OP_FCLOSE_REG_REG:
            case OP_FREADB_REG_REG_REG:
            case OP_FWRITE_REG_REG:
            case OP_FWRITEB_REG_REG:
            case OP_FFLUSH_REG_REG:
            case OP_FEOF_REG_REG:
            case OP_FERROR_REG_REG:
                if (!st->nano_forge_mode) {
                    st->reject_op_counts[op]++;
                    slot->reject_reason = (uint16_t)op;
                    slot->state = AUTO_PROC_REJECTED;
                    goto fail;
                }
                break;
            default:
                break;
        }

        const char *fmt = g_op_info[op].fmt;
        size_t width = fmt_word_width(fmt);
        if (pc + width > end) {
            slot->state = AUTO_PROC_REJECTED;
            goto fail;
        }

        /* Scan format characters for register bounds, arg_reg high-water mark, and branch targets */
        for (size_t k = 0; fmt[k]; ++k) {
            size_t widx = k + 1u;
            if (fmt[k] == 'R') {
                size_t r = code[pc + widx].index;
                if (r >= n_slots) {
                    slot->reject_reason = 60003u;
                    slot->state = AUTO_PROC_REJECTED;
                    goto fail;
                }
                total_r_mentions[r]++;
                if (r >= slot->arg_reg) {
                    uint32_t a_ord = (uint32_t)(r - slot->arg_reg) + 1u;
                    if (a_ord > max_arg_seen) max_arg_seen = a_ord;
                }
            } else if (fmt[k] == 'L') {
                size_t tgt = code[pc + widx].index;
                if (tgt < start || tgt >= end) {
                    slot->state = AUTO_PROC_REJECTED;
                    goto fail;
                }
                pc_is_target[tgt - start] = 1;
            }
        }

        /* Specific register-role classification */
        #define MARK_BOXED(r_) do { uint32_t rr_ = (uint32_t)(r_); if (rr_ < n_slots) { boxed_required[rr_] = 1; link_only_owned[rr_] = 0; } } while (0)
        #define MARK_LINK_ONLY_CAND(r_) do { uint32_t rr_ = (uint32_t)(r_); if (rr_ < n_slots) { boxed_required[rr_] = 1; } } while (0)
        #define MARK_INT_USE(r_) do { uint32_t rr_ = (uint32_t)(r_); if (rr_ < n_slots) { link_only_owned[rr_] = 0; int_used[rr_] = 1; } } while (0)
        #define MARK_FLOAT_USE(r_) do { uint32_t rr_ = (uint32_t)(r_); if (rr_ < n_slots) { link_only_owned[rr_] = 0; float_used[rr_] = 1; } } while (0)

        switch (op) {
            case OP_REFMAKE_REG_REG:
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                MARK_BOXED(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                break;
            case OP_LINK_REG_REG:
                reg_writes[code[pc + 1].index]++;
                link_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                break;
            case OP_REFLINK_REG_REG:
                reg_writes[code[pc + 1].index]++;
                link_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                break;
            case OP_ATTRLINK_REG_REG_INT:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                reg_writes[code[pc + 1].index]++;
                link_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_ATTRLINK_REG_REG_REG:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                link_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_UNLINK_REG:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                break;
            case OP_SETATTRS_REG_INT:
            case OP_SETATTRS_REG_INT_INT:
            case OP_MINATTRS_REG_INT:
            case OP_MINATTRS_REG_INT_INT:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                reg_reads[code[pc + 1].index]++;
                break;
            case OP_SETATTRS_REG_REG:
            case OP_SETATTRS_REG_REG_INT:
            case OP_MINATTRS_REG_REG:
            case OP_MINATTRS_REG_REG_INT:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_ATTRSETI_REG_INT_REG:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRSETI_REG_INT_INT:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                reg_reads[code[pc + 1].index]++;
                break;
            case OP_ATTRSETI_REG_REG_INT:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_ATTRSETI_REG_REG_REG:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRGETI_REG_INT_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRGETI_REG_REG_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRSETF_REG_INT_REG:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                float_used[code[pc + 3].index] = 1;
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRSETF_REG_INT_FLOAT:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                reg_reads[code[pc + 1].index]++;
                break;
            case OP_ATTRSETF_REG_REG_FLOAT:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_ATTRSETF_REG_REG_REG:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                float_used[code[pc + 3].index] = 1;
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRGETF_REG_INT_REG:
                MARK_FLOAT_USE(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRGETF_REG_REG_REG:
                MARK_FLOAT_USE(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRSETS_REG_INT_REG:
                MARK_BOXED(code[pc + 1].index);
                MARK_BOXED(code[pc + 3].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRSETS_REG_INT_STRING:
                MARK_BOXED(code[pc + 1].index);
                reg_reads[code[pc + 1].index]++;
                break;
            case OP_ATTRSETS_REG_REG_STRING:
                MARK_BOXED(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_ATTRSETS_REG_REG_REG:
                MARK_BOXED(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                MARK_BOXED(code[pc + 3].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRGETS_REG_INT_REG:
                MARK_BOXED(code[pc + 1].index);
                MARK_BOXED(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ATTRGETS_REG_REG_REG:
                MARK_BOXED(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                MARK_BOXED(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_BLEN_REG_BINARY:
                MARK_INT_USE(code[pc + 1].index);
                reg_writes[code[pc + 1].index]++;
                break;
            case OP_GETATTRS_REG_REG:
            case OP_GETATTRS_REG_REG_INT:
            case OP_CHECKINIT_REG:
            case OP_ISINIT_REG_REG:
            case OP_REFVALID_REG_REG:
            case OP_STRLEN_REG_REG:
            case OP_BLEN_REG_REG:
            case OP_SEQ_REG_REG_STRING:
            case OP_SNE_REG_REG_STRING:
            case OP_REQ_REG_REG_STRING:
            case OP_RNE_REG_REG_STRING:
            case OP_ISTYPE_REG_REG_STRING:
            case OP_STEMSIZE_REG_REG:
                if (op == OP_CHECKINIT_REG) {
                    MARK_LINK_ONLY_CAND(code[pc + 1].index);
                    reg_reads[code[pc + 1].index]++;
                } else {
                    MARK_INT_USE(code[pc + 1].index);
                    MARK_LINK_ONLY_CAND(code[pc + 2].index);
                    reg_writes[code[pc + 1].index]++;
                    reg_reads[code[pc + 2].index]++;
                }
                break;
            case OP_REFSAME_REG_REG_REG:
            case OP_SEQ_REG_REG_REG:
            case OP_SNE_REG_REG_REG:
            case OP_SLTE_REG_REG_REG:
            case OP_SLT_REG_REG_REG:
            case OP_SGT_REG_REG_REG:
            case OP_SGTE_REG_REG_REG:
            case OP_REQ_REG_REG_REG:
            case OP_RNE_REG_REG_REG:
            case OP_RLT_REG_REG_REG:
            case OP_RLTE_REG_REG_REG:
            case OP_RGT_REG_REG_REG:
            case OP_RGTE_REG_REG_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_BGETU8_REG_BINARY_REG:
            case OP_BGETI8_REG_BINARY_REG:
            case OP_BGETU16_REG_BINARY_REG:
            case OP_BGETI16_REG_BINARY_REG:
            case OP_BGETU32_REG_BINARY_REG:
            case OP_BGETI32_REG_BINARY_REG:
            case OP_BGETI64_REG_BINARY_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_BGETU8_REG_REG_REG:
            case OP_BGETI8_REG_REG_REG:
            case OP_BGETU16_REG_REG_REG:
            case OP_BGETI16_REG_REG_REG:
            case OP_BGETU32_REG_REG_REG:
            case OP_BGETI32_REG_REG_REG:
            case OP_BGETI64_REG_REG_REG:
            case OP_PGETI_REG_REG_REG:
            case OP_FNDBLNK_REG_REG_REG:
            case OP_FNDNBLNK_REG_REG_REG:
            case OP_GETBYTE_REG_REG_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_BSETU8_REG_REG_REG:
            case OP_BSETI8_REG_REG_REG:
            case OP_BSETU16_REG_REG_REG:
            case OP_BSETI16_REG_REG_REG:
            case OP_BSETU32_REG_REG_REG:
            case OP_BSETI32_REG_REG_REG:
            case OP_BSETI64_REG_REG_REG:
            case OP_PSETI_REG_REG_REG:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_BGETF32_REG_BINARY_REG:
            case OP_BGETF64_REG_BINARY_REG:
                MARK_FLOAT_USE(code[pc + 1].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_BGETF32_REG_REG_REG:
            case OP_BGETF64_REG_REG_REG:
            case OP_PGETF_REG_REG_REG:
                MARK_FLOAT_USE(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_BSETF32_REG_REG_REG:
            case OP_BSETF64_REG_REG_REG:
            case OP_PSETF_REG_REG_REG:
                MARK_LINK_ONLY_CAND(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                float_used[code[pc + 3].index] = 1;
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_SETFLAGS_REG_INT:
            case OP_BRFLAGS_ID_REG_INT: {
                size_t r = (op == OP_SETFLAGS_REG_INT) ? code[pc + 1].index : code[pc + 2].index;
                MARK_BOXED(r);
                reg_reads[r]++;
                break;
            }
            case OP_GETFLAGS_REG_REG_INT:
                MARK_INT_USE(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_CALL_FUNC:
            case OP_CALL_REG_FUNC:
            case OP_CALL1_REG_FUNC_REG:
            case OP_CALL2_REG_FUNC_REG_REG:
            case OP_CALL3_REG_FUNC_REG_REG_REG:
            case OP_CALL4_REG_FUNC_REG_REG_REG_REG: {
                proc_runtime *cal = auto_resolve_func_operand(mod, pc + (op == OP_CALL_FUNC ? 1u : 2u));
                if (!cal) { slot->reject_reason = (uint16_t)op; slot->state = AUTO_PROC_REJECTED; goto fail; }
                size_t ar = (op == OP_CALL1_REG_FUNC_REG) ? 1 : (op == OP_CALL2_REG_FUNC_REG_REG) ? 2 :
                            (op == OP_CALL3_REG_FUNC_REG_REG_REG) ? 3 : (op == OP_CALL4_REG_FUNC_REG_REG_REG_REG) ? 4 : 0;
                uint32_t mop = 0, mar = 0;
                if (auto_classify_rxmath_call(cal, &mop, &mar) && ar == mar) {
                    if (op != OP_CALL_FUNC) {
                        size_t dst = code[pc + 1].index;
                        reg_writes[dst]++;
                        MARK_FLOAT_USE(dst);
                    }
                    for (size_t k = 0; k < ar; ++k) {
                        size_t r = code[pc + 3 + k].index;
                        float_used[r] = 1;
                        reg_reads[r]++;
                    }
                    break;
                }
                if (auto_native_ordinal(mod, pc + (op == OP_CALL_FUNC ? 1u : 2u), cal) != UINT32_MAX) {
                    has_native_call = 1;
                    if (op != OP_CALL_FUNC) MARK_BOXED(code[pc + 1].index);
                }
                if (cal->binarySpace == proc->binarySpace && cal->start == proc->start) has_self_call = 1;
                if (op != OP_CALL_FUNC) {
                    size_t dst = code[pc + 1].index;
                    reg_writes[dst]++;
                    written_by_call[dst] = 1;
                    link_only_owned[dst] = 0;
                }
                for (size_t k = 0; k < ar; ++k) {
                    size_t r = code[pc + 3 + k].index;
                    MARK_LINK_ONLY_CAND(r);
                    reg_reads[r]++;
                }
                break;
            }
            case OP_RESOLVEMETHOD_REG_REG_STRING: {
                size_t dst = code[pc + 1].index;
                size_t obj = code[pc + 2].index;
                MARK_INT_USE(dst);
                reg_writes[dst]++;
                MARK_BOXED(obj);
                reg_reads[obj]++;
                break;
            }
            case OP_RESOLVEFACTORY_REG_STRING_REG: {
                size_t dst = code[pc + 1].index;
                size_t sel = code[pc + 3].index;
                MARK_INT_USE(dst);
                reg_writes[dst]++;
                MARK_BOXED(sel);
                reg_reads[sel]++;
                break;
            }
            case OP_DCALL_REG_REG_REG: {
                size_t dst = code[pc + 1].index;
                size_t fn_r = code[pc + 2].index;
                size_t cnt_r = code[pc + 3].index;
                has_native_call = 1;
                reg_writes[dst]++;
                written_by_call[dst] = 1;
                link_only_owned[dst] = 0;
                MARK_BOXED(dst);
                MARK_INT_USE(fn_r);
                reg_reads[fn_r]++;
                MARK_INT_USE(cnt_r);
                reg_reads[cnt_r]++;
                for (size_t w = cnt_r + 1; w < n_slots && w <= cnt_r + RXVM_AUTO_MAX_ARGS; ++w) {
                    in_call_window[w] = 1;
                    MARK_LINK_ONLY_CAND(w);
                    if (w >= slot->arg_reg) {
                        uint32_t a_ord = (uint32_t)(w - slot->arg_reg) + 1u;
                        if (a_ord > max_arg_seen) max_arg_seen = a_ord;
                    }
                }
                break;
            }
            case OP_CALL_REG_FUNC_REG: {
                proc_runtime *cal = auto_resolve_func_operand(mod, pc + 2u);
                if (!cal) { slot->reject_reason = (uint16_t)op; slot->state = AUTO_PROC_REJECTED; goto fail; }
                size_t dst = code[pc + 1].index;
                size_t cnt_r = code[pc + 3].index;
                uint32_t mop = 0, mar = 0;
                if (auto_classify_rxmath_call(cal, &mop, &mar) && cnt_r + mar < n_slots) {
                    reg_writes[dst]++;
                    MARK_FLOAT_USE(dst);
                    MARK_INT_USE(cnt_r);
                    reg_reads[cnt_r]++;
                    for (size_t w = cnt_r + 1; w <= cnt_r + mar; ++w) {
                        float_used[w] = 1;
                        reg_reads[w]++;
                        if (w >= slot->arg_reg) {
                            uint32_t a_ord = (uint32_t)(w - slot->arg_reg) + 1u;
                            if (a_ord > max_arg_seen) max_arg_seen = a_ord;
                        }
                    }
                    break;
                }
                if (cal->binarySpace == proc->binarySpace && cal->start == proc->start) has_self_call = 1;
                reg_writes[dst]++;
                written_by_call[dst] = 1;
                link_only_owned[dst] = 0;
                MARK_INT_USE(cnt_r);
                reg_reads[cnt_r]++;
                if (auto_native_ordinal(mod, pc + 2u, cal) != UINT32_MAX) {
                    has_native_call = 1;
                    MARK_BOXED(dst);
                    /* A counted native call accepts the whole remaining frame,
                     * not just the direct compiled-call ABI's first 32 cells. */
                    if (cnt_r + 1u < native_window) native_window = (uint32_t)cnt_r + 1u;
                    break;
                }
                uint32_t cal_mf = max_formal_args_of(st, cal);
                for (size_t w = cnt_r + 1; w < n_slots && w <= cnt_r + cal_mf; ++w) {
                    in_call_window[w] = 1;
                    MARK_LINK_ONLY_CAND(w);
                    if (w >= slot->arg_reg) {
                        uint32_t a_ord = (uint32_t)(w - slot->arg_reg) + 1u;
                        if (a_ord > max_arg_seen) max_arg_seen = a_ord;
                    }
                }
                break;
            }
            case OP_LOAD_REG_INT:
            case OP_INC_REG:
            case OP_DEC_REG:
            case OP_BCTP_ID_REG:
            case OP_BCT_ID_REG:
            case OP_BCF_ID_REG: {
                size_t r = (op == OP_BCTP_ID_REG || op == OP_BCT_ID_REG || op == OP_BCF_ID_REG)
                         ? code[pc + 2].index : code[pc + 1].index;
                MARK_INT_USE(r);
                reg_writes[r]++;
                if (op != OP_LOAD_REG_INT) reg_reads[r]++;
                break;
            }
            case OP_BCF_ID_REG_REG:
                MARK_INT_USE(code[pc + 2].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_reads[code[pc + 2].index]++; reg_writes[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++; reg_writes[code[pc + 3].index]++;
                break;
            case OP_INC0: case OP_INC1: case OP_INC2:
            case OP_DEC0: case OP_DEC1: case OP_DEC2: {
                size_t r = (op == OP_INC0 || op == OP_DEC0) ? 0 : (op == OP_INC1 || op == OP_DEC1) ? 1 : 2;
                MARK_INT_USE(r);
                reg_reads[r]++; reg_writes[r]++;
                break;
            }
            case OP_ICOPY_REG_REG:
            case OP_BTOI_REG_REG:
            case OP_ITOB_REG_REG: {
                size_t dst = code[pc + 1].index;
                size_t src = code[pc + 2].index;
                MARK_INT_USE(dst);
                int_used[src] = 1;
                reg_writes[dst]++;
                reg_reads[src]++;
                break;
            }
            case OP_INOT_REG_INT:
                MARK_INT_USE(code[pc + 1].index);
                reg_writes[code[pc + 1].index]++;
                break;
            case OP_NOT_REG_REG:
            case OP_INOT_REG_REG:
            case OP_IADD_REG_REG_INT:
            case OP_ISUB_REG_REG_INT:
            case OP_ISUB_REG_INT_REG:
            case OP_IMULT_REG_REG_INT:
            case OP_IDIV_REG_REG_INT:
            case OP_IDIV_REG_INT_REG:
            case OP_IMOD_REG_REG_INT:
            case OP_IMOD_REG_INT_REG:
            case OP_IEQ_REG_REG_INT:
            case OP_INE_REG_REG_INT:
            case OP_IGT_REG_REG_INT:
            case OP_IGT_REG_INT_REG:
            case OP_IGTE_REG_REG_INT:
            case OP_IGTE_REG_INT_REG:
            case OP_ILT_REG_REG_INT:
            case OP_ILT_REG_INT_REG:
            case OP_ILTE_REG_REG_INT:
            case OP_ILTE_REG_INT_REG:
            case OP_IAND_REG_REG_INT:
            case OP_IOR_REG_REG_INT:
            case OP_IXOR_REG_REG_INT:
            case OP_ISHL_REG_REG_INT:
            case OP_ISHR_REG_REG_INT:
            case OP_IUSHR_REG_REG_INT:
            case OP_ISEXT_REG_REG_INT:
            case OP_IADDW_REG_REG_INT:
            case OP_ISUBW_REG_REG_INT:
            case OP_IMULW_REG_REG_INT: {
                size_t dst = code[pc + 1].index;
                size_t src = (op == OP_ISUB_REG_INT_REG || op == OP_IDIV_REG_INT_REG ||
                              op == OP_IMOD_REG_INT_REG ||
                              op == OP_IGT_REG_INT_REG || op == OP_IGTE_REG_INT_REG ||
                              op == OP_ILT_REG_INT_REG || op == OP_ILTE_REG_INT_REG)
                             ? code[pc + 3].index : code[pc + 2].index;
                MARK_INT_USE(dst);
                MARK_INT_USE(src);
                reg_writes[dst]++;
                reg_reads[src]++;
                break;
            }
            case OP_IADD_REG_REG_REG:
            case OP_ISUB_REG_REG_REG:
            case OP_IMULT_REG_REG_REG:
            case OP_IDIV_REG_REG_REG:
            case OP_IMOD_REG_REG_REG:
            case OP_IEQ_REG_REG_REG:
            case OP_INE_REG_REG_REG:
            case OP_IGT_REG_REG_REG:
            case OP_IGTE_REG_REG_REG:
            case OP_ILT_REG_REG_REG:
            case OP_ILTE_REG_REG_REG:
            case OP_IAND_REG_REG_REG:
            case OP_IOR_REG_REG_REG:
            case OP_IXOR_REG_REG_REG:
            case OP_ISHL_REG_REG_REG:
            case OP_ISHR_REG_REG_REG:
            case OP_IUSHR_REG_REG_REG:
            case OP_IADDW_REG_REG_REG:
            case OP_ISUBW_REG_REG_REG:
            case OP_IMULW_REG_REG_REG:
            case OP_AND_REG_REG_REG:
            case OP_OR_REG_REG_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_BRF_ID_REG:
            case OP_BRT_ID_REG:
                int_used[code[pc + 2].index] = 1;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_BEQ_ID_REG_INT:
            case OP_BNE_ID_REG_INT:
            case OP_BGT_ID_REG_INT:
            case OP_BGE_ID_REG_INT:
            case OP_BLT_ID_REG_INT:
            case OP_BLE_ID_REG_INT:
                MARK_INT_USE(code[pc + 2].index);
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_BRTF_ID_ID_REG:
                int_used[code[pc + 3].index] = 1;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_BEQ_ID_REG_REG:
            case OP_BNE_ID_REG_REG:
            case OP_BGT_ID_REG_REG:
            case OP_BGE_ID_REG_REG:
            case OP_BLT_ID_REG_REG:
            case OP_BLE_ID_REG_REG:
            case OP_IGTBR_ID_REG_REG:
            case OP_ILTBR_ID_REG_REG:
                MARK_INT_USE(code[pc + 2].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ICHKRNG_REG_INT_INT:
                MARK_INT_USE(code[pc + 1].index);
                reg_reads[code[pc + 1].index]++;
                break;
            case OP_ICHKRNG_REG_INT_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_ICHKRNG_REG_REG_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_INT_USE(code[pc + 2].index);
                MARK_INT_USE(code[pc + 3].index);
                reg_reads[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_NULL_REG:
                link_only_owned[code[pc + 1].index] = 0;
                reg_writes[code[pc + 1].index]++;
                null_writes[code[pc + 1].index]++;
                break;
            case OP_CNOP:
            case OP_BR_ID:
            case OP_RET:
            case OP_RET_INT:
            case OP_RET_FLOAT:
            case OP_RET_STRING:
            case OP_NUMSCI_INT_INT_INT:
            case OP_NUMENG_INT_INT_INT:
            case OP_SETNUMDGTS_INT:
            case OP_SETNUMFUZ_INT:
            case OP_SETNUMFRM_INT:
            case OP_SETNUMCAS_INT:
            case OP_SETNUMSTD_INT:
                break;
            case OP_SETNUMDGTS_REG:
            case OP_SETNUMFUZ_REG:
            case OP_SETNUMFRM_REG:
            case OP_SETNUMCAS_REG:
            case OP_SETNUMSTD_REG:
                int_used[code[pc + 1].index] = 1;
                reg_reads[code[pc + 1].index]++;
                break;
            case OP_GETNUMDGTS_REG:
            case OP_GETNUMFUZ_REG:
            case OP_GETNUMFRM_REG:
            case OP_GETNUMCAS_REG:
            case OP_GETNUMSTD_REG:
                MARK_INT_USE(code[pc + 1].index);
                reg_writes[code[pc + 1].index]++;
                break;
            case OP_LOAD_REG_FLOAT:
                MARK_FLOAT_USE(code[pc + 1].index);
                reg_writes[code[pc + 1].index]++;
                break;
            case OP_FCOPY_REG_REG:
                MARK_FLOAT_USE(code[pc + 1].index);
                float_used[code[pc + 2].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_ITOF_REG_REG:
            case OP_BTOF_REG_REG:
                MARK_FLOAT_USE(code[pc + 1].index);
                int_used[code[pc + 2].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_FTOI_REG_REG:
            case OP_FTOB_REG_REG:
                MARK_INT_USE(code[pc + 1].index);
                float_used[code[pc + 2].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_BTOS_REG_REG:
            case OP_ITOS_REG_REG:
            case OP_BTOD_REG_REG:
            case OP_ITOD_REG_REG:
                MARK_BOXED(code[pc + 1].index);
                int_used[code[pc + 2].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_FTOS_REG_REG:
            case OP_FTOD_REG_REG:
                MARK_BOXED(code[pc + 1].index);
                float_used[code[pc + 2].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_STOI_REG_REG:
            case OP_STOB_REG_REG:
            case OP_DTOI_REG_REG:
            case OP_DTOB_REG_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_STOF_REG_REG:
            case OP_DTOF_REG_REG:
                MARK_FLOAT_USE(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_STOD_REG_REG:
            case OP_DTOS_REG_REG:
            case OP_STOBIN_REG_REG:
            case OP_BINTOS_REG_REG:
                MARK_BOXED(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_FADD_REG_REG_REG:
            case OP_FSUB_REG_REG_REG:
            case OP_FMULT_REG_REG_REG:
            case OP_FDIV_REG_REG_REG:
            case OP_FIDIV_REG_REG_REG:
            case OP_FMOD_REG_REG_REG:
            case OP_FPOW_REG_REG_REG:
                MARK_FLOAT_USE(code[pc + 1].index);
                float_used[code[pc + 2].index] = 1;
                float_used[code[pc + 3].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_FADD_REG_REG_FLOAT:
            case OP_FSUB_REG_REG_FLOAT:
            case OP_FMULT_REG_REG_FLOAT:
            case OP_FDIV_REG_REG_FLOAT:
            case OP_FIDIV_REG_REG_FLOAT:
            case OP_FMOD_REG_REG_FLOAT:
            case OP_FPOW_REG_REG_FLOAT:
                MARK_FLOAT_USE(code[pc + 1].index);
                float_used[code[pc + 2].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_FSUB_REG_FLOAT_REG:
            case OP_FDIV_REG_FLOAT_REG:
            case OP_FIDIV_REG_FLOAT_REG:
            case OP_FMOD_REG_FLOAT_REG:
            case OP_FPOW_REG_FLOAT_REG:
                MARK_FLOAT_USE(code[pc + 1].index);
                float_used[code[pc + 3].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_FEQ_REG_REG_REG:
            case OP_FNE_REG_REG_REG:
            case OP_FGT_REG_REG_REG:
            case OP_FGTE_REG_REG_REG:
            case OP_FLT_REG_REG_REG:
            case OP_FLTE_REG_REG_REG:
                MARK_INT_USE(code[pc + 1].index);
                float_used[code[pc + 2].index] = 1;
                float_used[code[pc + 3].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_FEQ_REG_REG_FLOAT:
            case OP_FNE_REG_REG_FLOAT:
            case OP_FGT_REG_REG_FLOAT:
            case OP_FGTE_REG_REG_FLOAT:
            case OP_FLT_REG_REG_FLOAT:
            case OP_FLTE_REG_REG_FLOAT:
                MARK_INT_USE(code[pc + 1].index);
                float_used[code[pc + 2].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_FGT_REG_FLOAT_REG:
            case OP_FGTE_REG_FLOAT_REG:
            case OP_FLT_REG_FLOAT_REG:
            case OP_FLTE_REG_FLOAT_REG:
                MARK_INT_USE(code[pc + 1].index);
                float_used[code[pc + 3].index] = 1;
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_FGTBR_ID_REG_REG:
            case OP_FLTBR_ID_REG_REG:
                float_used[code[pc + 2].index] = 1;
                float_used[code[pc + 3].index] = 1;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_LOAD_REG_DECIMAL:
                MARK_BOXED(code[pc + 1].index);
                reg_writes[code[pc + 1].index]++;
                break;
            case OP_DCOPY_REG_REG:
                MARK_BOXED(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_DADD_REG_REG_REG:
            case OP_DSUB_REG_REG_REG:
            case OP_DMULT_REG_REG_REG:
            case OP_DDIV_REG_REG_REG:
            case OP_DIDIV_REG_REG_REG:
            case OP_DMOD_REG_REG_REG:
            case OP_DPOW_REG_REG_REG:
                MARK_BOXED(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_DADD_REG_REG_DECIMAL:
            case OP_DSUB_REG_REG_DECIMAL:
            case OP_DMULT_REG_REG_DECIMAL:
            case OP_DDIV_REG_REG_DECIMAL:
            case OP_DIDIV_REG_REG_DECIMAL:
            case OP_DMOD_REG_REG_DECIMAL:
            case OP_DPOW_REG_REG_DECIMAL:
                MARK_BOXED(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_DSUB_REG_DECIMAL_REG:
            case OP_DDIV_REG_DECIMAL_REG:
            case OP_DIDIV_REG_DECIMAL_REG:
            case OP_DMOD_REG_DECIMAL_REG:
            case OP_DPOW_REG_DECIMAL_REG:
                MARK_BOXED(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_DEQ_REG_REG_REG:
            case OP_DNE_REG_REG_REG:
            case OP_DGT_REG_REG_REG:
            case OP_DGTE_REG_REG_REG:
            case OP_DLT_REG_REG_REG:
            case OP_DLTE_REG_REG_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_DEQ_REG_REG_DECIMAL:
            case OP_DNE_REG_REG_DECIMAL:
            case OP_DGT_REG_REG_DECIMAL:
            case OP_DGTE_REG_REG_DECIMAL:
            case OP_DLT_REG_REG_DECIMAL:
            case OP_DLTE_REG_REG_DECIMAL:
                MARK_INT_USE(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 2].index]++;
                break;
            case OP_DGT_REG_DECIMAL_REG:
            case OP_DGTE_REG_DECIMAL_REG:
            case OP_DLT_REG_DECIMAL_REG:
            case OP_DLTE_REG_DECIMAL_REG:
                MARK_INT_USE(code[pc + 1].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_DGTBR_ID_REG_REG:
            case OP_DLTBR_ID_REG_REG:
            case OP_DEQBR_ID_REG_REG:
                MARK_LINK_ONLY_CAND(code[pc + 2].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_reads[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_DEXTR_REG_REG_REG:
                MARK_BOXED(code[pc + 1].index);
                MARK_BOXED(code[pc + 2].index);
                MARK_LINK_ONLY_CAND(code[pc + 3].index);
                reg_writes[code[pc + 1].index]++;
                reg_writes[code[pc + 2].index]++;
                reg_reads[code[pc + 3].index]++;
                break;
            case OP_REFEXPIRE_REG:
                MARK_BOXED(code[pc + 1].index);
                reg_reads[code[pc + 1].index]++;
                reg_writes[code[pc + 1].index]++;
                endlife_ops[code[pc + 1].index]++;
                break;
            case OP_RET_REG:
                reg_reads[code[pc + 1].index]++;
                if (written_by_call[code[pc + 1].index]) MARK_BOXED(code[pc + 1].index);
                break;
            case OP_JUMPI_REG_BINARY:
            case OP_JUMPR_REG_BINARY:
            case OP_JUMPS_REG_BINARY: {
                size_t r = code[pc + 1].index;
                reg_reads[r]++;
                if (op == OP_JUMPI_REG_BINARY) MARK_INT_USE(r);
                else MARK_BOXED(r);
                string_constant *tbl = (string_constant *)(cpool + code[pc + 2].index);
                uint32_t *tpcs = NULL;
                uint32_t tn = 0;
                if (collect_jtable_targets(tbl, proc->binarySpace->inst_size, start, end, pc + 3u, &tpcs, &tn)) {
                    for (uint32_t u = 0; u < tn; ++u) pc_is_target[tpcs[u] - start] = 1;
                    free(tpcs);
                }
                break;
            }
            default: {
                /* Any other string/binary/stem helper marks all its REG operands as boxed */
                for (size_t k = 0; fmt[k]; ++k) {
                    if (fmt[k] == 'R') {
                        size_t r = code[pc + k + 1u].index;
                        MARK_BOXED(r);
                        reg_reads[r]++;
                        if (k == 0 || (op == OP_FIBERFORK_REG_REG_PROC_REG && k == 1)) reg_writes[r]++;
                    }
                }
                if (op == OP_DCALL_REG_REG_REG) {
                    size_t cr = code[pc + 3].index;
                    for (size_t w = cr + 1; w < n_slots; ++w) in_call_window[w] = 1;
                }
                break;
            }
        }
        pc += (uint32_t)width;
    }
    #undef MARK_BOXED
    #undef MARK_LINK_ONLY_CAND
    #undef MARK_INT_USE
    #undef MARK_FLOAT_USE

    /* Detect dead-local MKREF -> LINKREF pairs (including reused ref locals, NULL, and ENDLIFE)! */
    uint8_t *elided_mkref_pc = (uint8_t *)calloc(span + 1u, sizeof(uint8_t));
    uint8_t *elided_linkref_pc = (uint8_t *)calloc(span + 1u, sizeof(uint8_t));
    uint8_t *save_target_pc = (uint8_t *)calloc(span + 1u, sizeof(uint8_t));
    uint32_t *cand_mkref_cnt = (uint32_t *)calloc(owned ? owned : 1u, sizeof(uint32_t));
    if (!elided_mkref_pc || !elided_linkref_pc || !save_target_pc || !cand_mkref_cnt) {
        free(elided_mkref_pc); free(elided_linkref_pc); free(save_target_pc); free(cand_mkref_cnt);
        goto fail;
    }
    /* One suffix covers every dynamic native window. Conservatively keep
     * its cells addressable, so linked and exposed updates are observed by
     * later instructions without stale scalar spills or copyback. */
    for (uint32_t w = native_window; w < n_slots; ++w) {
        boxed_required[w] = 1;
        in_call_window[w] = 1;
    }
    if (native_window < n_slots) max_arg_seen = RXVM_AUTO_MAX_ARGS;

    for (int subpass = 0; subpass < 2; ++subpass) {
        for (uint32_t pc = start; pc < end; ) {
            unsigned op = code[pc].instruction.opcode;
            size_t w1 = fmt_word_width(g_op_info[op].fmt);
            if ((op == OP_ATTRLINK_REG_REG_INT ||
                 op == OP_ATTRLINK_REG_REG_REG) &&
                pc + w1 < end && !pc_is_target[pc + w1 - start]) {
                uint32_t pc2 = pc + (uint32_t)w1;
                if (code[pc2].instruction.opcode == OP_REFMAKE_REG_REG) {
                    size_t r_tmp = code[pc + 1].index;
                    size_t r_ref = code[pc2 + 1].index;
                    size_t r_mk_src = code[pc2 + 2].index;
                    if (r_mk_src == r_tmp && r_ref < owned &&
                        !in_call_window[r_ref] && !written_by_call[r_ref] && link_writes[r_ref] == 0) {
                        uint32_t pc3 = pc2 + 3u;
                        while (pc3 < end && !pc_is_target[pc3 - start] &&
                               code[pc3].instruction.opcode == OP_UNLINK_REG) {
                            pc3 += (uint32_t)fmt_word_width(g_op_info[code[pc3].instruction.opcode].fmt);
                        }
                        if (pc3 < end && !pc_is_target[pc3 - start] &&
                            code[pc3].instruction.opcode == OP_REFLINK_REG_REG &&
                            code[pc3 + 2].index == r_ref && code[pc3 + 1].index != r_ref) {
                            if (subpass == 0) {
                                cand_mkref_cnt[r_ref]++;
                            } else if (cand_mkref_cnt[r_ref] > 0 &&
                                       total_r_mentions[r_ref] == 2u * cand_mkref_cnt[r_ref] + null_writes[r_ref] + endlife_ops[r_ref] &&
                                       reg_writes[r_ref] == cand_mkref_cnt[r_ref] + null_writes[r_ref] + endlife_ops[r_ref] &&
                                       reg_reads[r_ref] == cand_mkref_cnt[r_ref] + endlife_ops[r_ref]) {
                                save_target_pc[pc - start] = 1;
                                elided_mkref_pc[pc2 - start] = 1;
                                elided_linkref_pc[pc3 - start] = 1;
                            }
                        }
                    }
                }
            }
            pc += (uint32_t)w1;
        }
    }
    for (uint32_t r = 0; r < owned; ++r) {
        if (cand_mkref_cnt[r] > 0 &&
            total_r_mentions[r] == 2u * cand_mkref_cnt[r] + null_writes[r] + endlife_ops[r] &&
            reg_writes[r] == cand_mkref_cnt[r] + null_writes[r] + endlife_ops[r] &&
            reg_reads[r] == cand_mkref_cnt[r] + endlife_ops[r]) {
            boxed_required[r] = 0;
            link_only_owned[r] = 1;
            reg_reads[r] = 0;
            reg_writes[r] = 0;
        }
    }
    free(cand_mkref_cnt);

    arena->reg_flags = (uint8_t *)calloc(n_slots, sizeof(uint8_t));
    arena->slot_write_buckets = (uint8_t *)calloc(n_slots, sizeof(uint8_t));
    arena->fixed_ptrs = (void **)calloc(n_slots, sizeof(void *));
    if (!arena->reg_flags || !arena->slot_write_buckets || !arena->fixed_ptrs) {
        free(elided_mkref_pc); free(elided_linkref_pc); free(save_target_pc);
        goto fail;
    }

    for (uint32_t r = owned; r < n_slots; ++r) {
        arena->slot_write_buckets[r] = 255u;
    }
    {
        uint8_t *slot_unk = (uint8_t *)calloc(owned ? owned : 1u, sizeof(uint8_t));
        uint8_t *slot_bmask = (uint8_t *)calloc(owned ? owned : 1u, sizeof(uint8_t));
        if (slot_unk && slot_bmask) {
            for (uint32_t pc = start; pc < end; ) {
                unsigned op = code[pc].instruction.opcode;
                size_t w1 = fmt_word_width(g_op_info[op].fmt);
                if (!elided_mkref_pc[pc - start] && !elided_linkref_pc[pc - start]) {
                    if (op == OP_ATTRLINK_REG_REG_INT) {
                        size_t d = code[pc + 1].index;
                        int64_t idx = code[pc + 3].iconst;
                        if (d < owned) {
                            if (idx >= 1) slot_bmask[d] |= (uint8_t)(1u << (((uint64_t)(idx - 1)) & 7u));
                            else slot_unk[d] = 1u;
                        }
                    } else if (op == OP_ATTRLINK_REG_REG_REG ||
                               op == OP_REFLINK_REG_REG ||
                               op == OP_LINK_REG_REG) {
                        size_t d = code[pc + 1].index;
                        if (d < owned) slot_unk[d] = 1u;
                    }
                } else if (elided_linkref_pc[pc - start]) {
                    size_t d = code[pc + 1].index;
                    if (d < owned) slot_unk[d] = 1u;
                }
                pc += (uint32_t)w1;
            }
            for (uint32_t r = 0; r < owned; ++r) {
                if (link_writes[r] == 0) {
                    arena->slot_write_buckets[r] = 0u;
                } else if (slot_unk[r] || slot_bmask[r] == 0u || slot_bmask[r] == 255u) {
                    arena->slot_write_buckets[r] = 255u;
                } else {
                    arena->slot_write_buckets[r] = slot_bmask[r];
                }
            }
        } else {
            for (uint32_t r = 0; r < owned; ++r) {
                if (link_writes[r] > 0) arena->slot_write_buckets[r] = 255u;
            }
        }
        free(slot_unk);
        free(slot_bmask);
    }

    #define AUTO_REG_IS_ANY_UNBOXED(fl_) (((fl_) & (RXVM_AUTO_REG_UNBOXED | RXVM_AUTO_REG_UNBOXED_F64)) != 0u)
    for (uint32_t r = 0; r < owned; ++r) {
        if (!boxed_required[r] && int_used[r] && float_used[r]) {
            boxed_required[r] = 1;
            link_only_owned[r] = 0;
        }
        if (!boxed_required[r]) {
            arena->reg_flags[r] |= float_used[r] ? RXVM_AUTO_REG_UNBOXED_F64 : RXVM_AUTO_REG_UNBOXED;
        }
    }
    for (uint32_t r = 0; r < n_slots; ++r) {
        if (reg_reads[r] > 0 || reg_writes[r] > 0 || in_call_window[r]) {
            arena->reg_flags[r] |= RXVM_AUTO_REG_USED;
        }
    }
    for (uint32_t g = 0; g < (uint32_t)proc->binarySpace->globals; ++g) {
        arena->fixed_ptrs[(uint32_t)proc->locals + g] = mod->globals[g];
    }
    for (uint32_t r = owned; r < n_slots; ++r) {
        if (arena->fixed_ptrs[r] && link_writes[r] == 0) {
            arena->reg_flags[r] |= RXVM_AUTO_REG_CONST_PTR;
        }
    }

    /* Check if any owned non-unboxed register or a0 requires a warm stack_frame */
    uint8_t needs_wf = (uint8_t)has_native_call;
    uint32_t a0_reg = slot->arg_reg - 1u;
    if (reg_reads[a0_reg] > 0 || reg_writes[a0_reg] > 0) needs_wf = 1;
    if (!needs_wf && !st->nano_forge_mode) {
        for (uint32_t r = 0; r < n_slots; ++r) {
            if (link_writes[r] > 0) {
                needs_wf = 1;
                break;
            }
        }
    }
    if (!needs_wf && owned > 0) {
        for (uint32_t pc = start; pc < end; ) {
            unsigned op = code[pc].instruction.opcode;
            size_t w = fmt_word_width(g_op_info[op].fmt);
            if (op == OP_REFMAKE_REG_REG && !elided_mkref_pc[pc - start]) {
                needs_wf = 1;
                break;
            }
            pc += (uint32_t)w;
        }
    }
    for (uint32_t r = 0; r < owned && !needs_wf; ++r) {
        if (!AUTO_REG_IS_ANY_UNBOXED(arena->reg_flags[r]) &&
            (arena->reg_flags[r] & RXVM_AUTO_REG_USED)) {
            if (!link_only_owned[r] || reg_writes[r] == 0 || link_writes[r] != reg_writes[r]) {
                needs_wf = 1;
            }
        }
    }
    /* Also verify link_only_owned registers are always linked before read within each basic block */
    if (!needs_wf) {
        uint8_t *linked_now = (uint8_t *)calloc(owned ? owned : 1, sizeof(uint8_t));
        for (uint32_t pc = start; pc < end && !needs_wf; ) {
            if (pc_is_target[pc - start]) memset(linked_now, 0, owned);
            unsigned op = code[pc].instruction.opcode;
            size_t w = fmt_word_width(g_op_info[op].fmt);
            if (elided_mkref_pc[pc - start]) { pc += (uint32_t)w; continue; }
            if (elided_linkref_pc[pc - start]) {
                size_t d = code[pc + 1].index;
                if (d < owned) linked_now[d] = 1;
                pc += (uint32_t)w;
                continue;
            }
            switch (op) {
                case OP_ATTRLINK_REG_REG_INT:
                case OP_REFLINK_REG_REG: {
                    size_t src = code[pc + 2].index;
                    size_t dst = code[pc + 1].index;
                    if (src < owned && !AUTO_REG_IS_ANY_UNBOXED(arena->reg_flags[src]) && !linked_now[src])
                        needs_wf = 1;
                    if (dst < owned) linked_now[dst] = 1;
                    break;
                }
                case OP_ATTRLINK_REG_REG_REG: {
                    size_t src = code[pc + 2].index;
                    size_t idxr = code[pc + 3].index;
                    size_t dst = code[pc + 1].index;
                    if (src < owned && !AUTO_REG_IS_ANY_UNBOXED(arena->reg_flags[src]) && !linked_now[src])
                        needs_wf = 1;
                    if (idxr < owned && !AUTO_REG_IS_ANY_UNBOXED(arena->reg_flags[idxr]) && !linked_now[idxr])
                        needs_wf = 1;
                    if (dst < owned) linked_now[dst] = 1;
                    break;
                }
                case OP_UNLINK_REG:
                    if (code[pc + 1].index < owned) linked_now[code[pc + 1].index] = 0;
                    break;
                default: {
                    /* Any read of a non-unboxed owned local while !linked_now requires warm frame */
                    const char *fp = g_op_info[op].fmt;
                    for (size_t k = 0; fp && fp[k]; ++k) {
                        if (fp[k] == 'R') {
                            size_t r = code[pc + k + 1u].index;
                            if (r < owned && !AUTO_REG_IS_ANY_UNBOXED(arena->reg_flags[r]) && !linked_now[r])
                                needs_wf = 1;
                        }
                    }
                    if (op == OP_CALL_REG_FUNC_REG) {
                        size_t cr = code[pc + 3].index;
                        proc_runtime *cal = auto_resolve_func_operand(mod, pc + 2u);
                        uint32_t mop_wf = 0, mar_wf = 0;
                        size_t cal_formals = (auto_classify_rxmath_call(cal, &mop_wf, &mar_wf) && cr + mar_wf < n_slots)
                            ? (size_t)mar_wf : (size_t)max_formal_args_of(st, cal);
                        for (size_t w2 = cr + 1; w2 < owned && w2 <= cr + cal_formals; ++w2) {
                            if (!AUTO_REG_IS_ANY_UNBOXED(arena->reg_flags[w2]) && !linked_now[w2])
                                needs_wf = 1;
                        }
                    }
                    break;
                }
            }
            pc += (uint32_t)w;
        }
        free(linked_now);
    }

    /* Pass 2: Emit rxvm_auto_inst stream */
    uint32_t icount = 0;
    uint8_t pure_int_ret = 1;
    uint32_t *raw_jt_pcs_buf = NULL;
    (void)raw_jt_pcs_buf;

    for (uint32_t pc = start; pc < end; ) {
        pc_to_first_inst[pc - start] = icount;
        unsigned op = code[pc].instruction.opcode;
        size_t width = fmt_word_width(g_op_info[op].fmt);

        if (elided_mkref_pc[pc - start]) {
            push_inst(arena, &icount, AUTO_OP_NOP, pc);
            pc += (uint32_t)width;
            continue;
        }
        if (elided_linkref_pc[pc - start]) {
            rxvm_auto_inst *ins = push_inst(arena, &icount, AUTO_OP_ELIDED_LINKREF, pc);
            ins->r0 = (uint32_t)code[pc + 1].index;
            pc += (uint32_t)width;
            continue;
        }

        uint8_t helper_kind = 0u;
        #define EMIT(op_) push_inst(arena, &icount, (op_), pc)
        switch (op) {
            case OP_CNOP:
                EMIT(AUTO_OP_NOP);
                break;
            case OP_NUMSCI_INT_INT_INT:
            case OP_NUMENG_INT_INT_INT: {
                int64_t dig = code[pc + 1].iconst;
                int64_t cas = code[pc + 2].iconst;
                int64_t std = code[pc + 3].iconst;
                if (dig < 5 || dig > INT32_MAX || cas < 1 || cas > 2 || std < 1 || std > 2) {
                    EMIT(AUTO_OP_DEOPT);
                    break;
                }
                rxvm_auto_inst *ins = EMIT(op == OP_NUMSCI_INT_INT_INT ? AUTO_OP_NUMSCI : AUTO_OP_NUMENG);
                ins->r0 = (uint32_t)dig;
                ins->r1 = (uint32_t)cas;
                ins->r2 = (uint32_t)std;
                break;
            }
            case OP_SETNUMDGTS_INT:
            case OP_SETNUMFUZ_INT:
            case OP_SETNUMFRM_INT:
            case OP_SETNUMCAS_INT:
            case OP_SETNUMSTD_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_SETNUM);
                ins->subop = (op == OP_SETNUMDGTS_INT) ? 0u : (op == OP_SETNUMFUZ_INT) ? 1u :
                             (op == OP_SETNUMFRM_INT) ? 2u : (op == OP_SETNUMCAS_INT) ? 3u : 4u;
                ins->flags = 1u;
                ins->imm = code[pc + 1].iconst;
                break;
            }
            case OP_SETNUMDGTS_REG:
            case OP_SETNUMFUZ_REG:
            case OP_SETNUMFRM_REG:
            case OP_SETNUMCAS_REG:
            case OP_SETNUMSTD_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_SETNUM);
                ins->subop = (op == OP_SETNUMDGTS_REG) ? 0u : (op == OP_SETNUMFUZ_REG) ? 1u :
                             (op == OP_SETNUMFRM_REG) ? 2u : (op == OP_SETNUMCAS_REG) ? 3u : 4u;
                ins->flags = 0u;
                ins->r0 = (uint32_t)code[pc + 1].index;
                break;
            }
            case OP_GETNUMDGTS_REG:
            case OP_GETNUMFUZ_REG:
            case OP_GETNUMFRM_REG:
            case OP_GETNUMCAS_REG:
            case OP_GETNUMSTD_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_GETNUM);
                ins->subop = (op == OP_GETNUMDGTS_REG) ? 0u : (op == OP_GETNUMFUZ_REG) ? 1u :
                             (op == OP_GETNUMFRM_REG) ? 2u : (op == OP_GETNUMCAS_REG) ? 3u : 4u;
                ins->r0 = (uint32_t)code[pc + 1].index;
                break;
            }
            case OP_BR_ID: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_JUMP);
                ins->target0 = (uint32_t)code[pc + 1].index;
                break;
            }
            case OP_BCTP_ID_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BCTP);
                ins->target0 = (uint32_t)code[pc + 1].index;
                ins->r0 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_BCT_ID_REG: {
                rxvm_auto_inst *i1 = EMIT(AUTO_OP_INC_IMM);
                i1->r0 = (uint32_t)code[pc + 2].index;
                i1->imm = -1;
                rxvm_auto_inst *i2 = EMIT(AUTO_OP_BR_CMP_RI);
                i2->target0 = (uint32_t)code[pc + 1].index;
                i2->r0 = (uint32_t)code[pc + 2].index;
                i2->imm = 0;
                i2->subop = AUTO_CMP_GT;
                break;
            }
            case OP_BCF_ID_REG:
            case OP_BCF_ID_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BCF);
                ins->target0 = (uint32_t)code[pc + 1].index;
                ins->r0 = (uint32_t)code[pc + 2].index;
                ins->r1 = (op == OP_BCF_ID_REG_REG) ? (uint32_t)code[pc + 3].index : UINT32_MAX;
                break;
            }
            case OP_BRF_ID_REG:
            case OP_BRT_ID_REG: {
                rxvm_auto_inst *ins = EMIT(op == OP_BRF_ID_REG ? AUTO_OP_BRF : AUTO_OP_BRT);
                ins->target0 = (uint32_t)code[pc + 1].index;
                ins->r0 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_BRTF_ID_ID_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BRTF);
                ins->target0 = (uint32_t)code[pc + 1].index;
                ins->target1 = (uint32_t)code[pc + 2].index;
                ins->r0 = (uint32_t)code[pc + 3].index;
                break;
            }
            case OP_BEQ_ID_REG_REG: case OP_BNE_ID_REG_REG:
            case OP_BGT_ID_REG_REG: case OP_BGE_ID_REG_REG:
            case OP_BLT_ID_REG_REG: case OP_BLE_ID_REG_REG:
            case OP_IGTBR_ID_REG_REG: case OP_ILTBR_ID_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BR_CMP_RR);
                ins->target0 = (uint32_t)code[pc + 1].index;
                ins->r0 = (uint32_t)code[pc + 2].index;
                ins->r1 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_BEQ_ID_REG_REG) ? AUTO_CMP_EQ : (op == OP_BNE_ID_REG_REG) ? AUTO_CMP_NE :
                             (op == OP_BLT_ID_REG_REG || op == OP_ILTBR_ID_REG_REG) ? AUTO_CMP_LT :
                             (op == OP_BLE_ID_REG_REG) ? AUTO_CMP_LE :
                             (op == OP_BGT_ID_REG_REG || op == OP_IGTBR_ID_REG_REG) ? AUTO_CMP_GT : AUTO_CMP_GE;
                break;
            }
            case OP_FGTBR_ID_REG_REG:
            case OP_FLTBR_ID_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BR_FCMP_RR);
                ins->target0 = (uint32_t)code[pc + 1].index;
                ins->r0 = (uint32_t)code[pc + 2].index;
                ins->r1 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_FGTBR_ID_REG_REG) ? AUTO_CMP_GT : AUTO_CMP_LT;
                break;
            }
            case OP_DGTBR_ID_REG_REG:
            case OP_DLTBR_ID_REG_REG:
            case OP_DEQBR_ID_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BR_DEC_RR);
                ins->target0 = (uint32_t)code[pc + 1].index;
                ins->r0 = (uint32_t)code[pc + 2].index;
                ins->r1 = (uint32_t)code[pc + 3].index;
                ins->subop = auto_dec_subop_of(op);
                ins->aux = (op == OP_DGTBR_ID_REG_REG) ? OP_DGT_REG_REG_REG :
                           (op == OP_DLTBR_ID_REG_REG) ? OP_DLT_REG_REG_REG : OP_DEQ_REG_REG_REG;
                break;
            }
            case OP_BEQ_ID_REG_INT: case OP_BNE_ID_REG_INT:
            case OP_BGT_ID_REG_INT: case OP_BGE_ID_REG_INT:
            case OP_BLT_ID_REG_INT: case OP_BLE_ID_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BR_CMP_RI);
                ins->target0 = (uint32_t)code[pc + 1].index;
                ins->r0 = (uint32_t)code[pc + 2].index;
                ins->imm = code[pc + 3].iconst;
                ins->subop = (op == OP_BEQ_ID_REG_INT) ? AUTO_CMP_EQ : (op == OP_BNE_ID_REG_INT) ? AUTO_CMP_NE :
                             (op == OP_BLT_ID_REG_INT) ? AUTO_CMP_LT : (op == OP_BLE_ID_REG_INT) ? AUTO_CMP_LE :
                             (op == OP_BGT_ID_REG_INT) ? AUTO_CMP_GT : AUTO_CMP_GE;
                break;
            }
            case OP_BRFLAGS_ID_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BRTPANDT);
                ins->target0 = (uint32_t)code[pc + 1].index;
                ins->r0 = (uint32_t)code[pc + 2].index;
                ins->imm = code[pc + 3].iconst;
                break;
            }
            case OP_JUMPI_REG_BINARY:
            case OP_JUMPR_REG_BINARY:
            case OP_JUMPS_REG_BINARY: {
                string_constant *tbl = (string_constant *)(cpool + code[pc + 2].index);
                uint32_t *tpcs = NULL;
                uint32_t unique_n = 0;
                if (!collect_jtable_targets(tbl, proc->binarySpace->inst_size, start, end,
                                            pc + 3u, &tpcs, &unique_n)) {
                    EMIT(AUTO_OP_DEOPT);
                    break;
                }
                int64_t *ckeys = NULL;
                uint32_t *cpcs = NULL;
                uint32_t ccount = 0;
                int is_isw = 0;
                if (op == OP_JUMPI_REG_BINARY) {
                    is_isw = collect_jtable_int_switch(tbl, proc->binarySpace->inst_size, start, end,
                                                       pc + 3u, &ckeys, &cpcs, &ccount);
                }
                uint32_t jid = arena->jt_count++;
                arena->jtables = (rxvm_auto_jump_table *)realloc(arena->jtables, arena->jt_count * sizeof(*arena->jtables));
                arena->jt_insts = (uint32_t **)realloc(arena->jt_insts, arena->jt_count * sizeof(uint32_t *));
                arena->jt_pcs = (uint32_t **)realloc(arena->jt_pcs, arena->jt_count * sizeof(uint32_t *));
                arena->jt_case_keys = (int64_t **)realloc(arena->jt_case_keys, arena->jt_count * sizeof(int64_t *));
                arena->jt_case_insts = (uint32_t **)realloc(arena->jt_case_insts, arena->jt_count * sizeof(uint32_t *));
                arena->jt_case_pcs = (uint32_t **)realloc(arena->jt_case_pcs, arena->jt_count * sizeof(uint32_t *));
                uint32_t *tins = (uint32_t *)malloc((unique_n ? unique_n : 1u) * sizeof(uint32_t));
                uint32_t *cins = is_isw ? (uint32_t *)malloc((ccount ? ccount : 1u) * sizeof(uint32_t)) : NULL;
                arena->jt_pcs[jid] = tpcs;
                arena->jt_insts[jid] = tins;
                arena->jt_case_keys[jid] = ckeys;
                arena->jt_case_insts[jid] = cins;
                arena->jt_case_pcs[jid] = cpcs;
                memset(&arena->jtables[jid], 0, sizeof(arena->jtables[jid]));
                arena->jtables[jid].count = unique_n;
                arena->jtables[jid].target_pcs = tpcs;
                arena->jtables[jid].target_insts = tins;
                if (is_isw) {
                    arena->jtables[jid].is_int_switch = 1u;
                    arena->jtables[jid].default_pc = pc + 3u;
                    arena->jtables[jid].case_count = ccount;
                    arena->jtables[jid].case_keys = ckeys;
                    arena->jtables[jid].case_target_insts = cins;
                    arena->jtables[jid].case_target_pcs = cpcs;
                }
                rxvm_auto_inst *ins = EMIT(AUTO_OP_JUMP_TABLE);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)op;
                ins->aux = jid;
                break;
            }
            case OP_RET:
                EMIT(AUTO_OP_RET_VOID);
                break;
            case OP_RET_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_RET_INT);
                ins->imm = code[pc + 1].iconst;
                break;
            }
            case OP_RET_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_RET_REG);
                ins->r0 = (uint32_t)code[pc + 1].index;
                if (!(arena->reg_flags[ins->r0] & RXVM_AUTO_REG_UNBOXED)) pure_int_ret = 0;
                break;
            }
            case OP_RET_STRING: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 1].index);
                pure_int_ret = 0;
                rxvm_auto_inst *ins = EMIT(AUTO_OP_RET_STR);
                ins->cpool_off = (uint32_t)code[pc + 1].index;
                ins->str_ptr = cs->string;
                ins->str_len = (uint32_t)cs->string_len;
#ifndef NUTF8
                ins->aux = (uint32_t)cs->string_chars;
#else
                ins->aux = (uint32_t)cs->string_len;
#endif
                break;
            }
            case OP_RET_FLOAT: {
                pure_int_ret = 0;
                rxvm_auto_inst *ins = EMIT(AUTO_OP_RET_FLOAT);
                double dval = FLOAT_CONST_VALUE(cpool, code[pc + 1].index);
                memcpy(&ins->imm, &dval, sizeof(int64_t));
                break;
            }
            case OP_LOAD_REG_FLOAT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_LOAD_FLOAT);
                ins->r0 = (uint32_t)code[pc + 1].index;
                double dval = FLOAT_CONST_VALUE(cpool, code[pc + 2].index);
                memcpy(&ins->imm, &dval, sizeof(int64_t));
                break;
            }
            case OP_FCOPY_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FCOPY);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_ITOF_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ITOF);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->flags = 1u;
                break;
            }
            case OP_BTOF_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ITOF);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->flags = 3u;
                break;
            }
            case OP_FTOI_REG_REG:
            case OP_FTOB_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FTOI);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->flags = (uint8_t)(((op == OP_FTOB_REG_REG) ? 1u : 0u) | 2u);
                break;
            }
            case OP_FADD_REG_REG_REG: case OP_FSUB_REG_REG_REG: case OP_FMULT_REG_REG_REG:
            case OP_FDIV_REG_REG_REG: case OP_FIDIV_REG_REG_REG: case OP_FMOD_REG_REG_REG:
            case OP_FPOW_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FALU_RRR);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_FADD_REG_REG_REG) ? AUTO_FALU_ADD :
                             (op == OP_FSUB_REG_REG_REG) ? AUTO_FALU_SUB :
                             (op == OP_FMULT_REG_REG_REG) ? AUTO_FALU_MUL :
                             (op == OP_FDIV_REG_REG_REG) ? AUTO_FALU_DIV :
                             (op == OP_FIDIV_REG_REG_REG) ? AUTO_FALU_IDIV :
                             (op == OP_FMOD_REG_REG_REG) ? AUTO_FALU_MOD : AUTO_FALU_POW;
                break;
            }
            case OP_FADD_REG_REG_FLOAT: case OP_FSUB_REG_REG_FLOAT: case OP_FMULT_REG_REG_FLOAT:
            case OP_FDIV_REG_REG_FLOAT: case OP_FIDIV_REG_REG_FLOAT: case OP_FMOD_REG_REG_FLOAT:
            case OP_FPOW_REG_REG_FLOAT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FALU_RRF);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                double dval = FLOAT_CONST_VALUE(cpool, code[pc + 3].index);
                memcpy(&ins->imm, &dval, sizeof(int64_t));
                ins->subop = (op == OP_FADD_REG_REG_FLOAT) ? AUTO_FALU_ADD :
                             (op == OP_FSUB_REG_REG_FLOAT) ? AUTO_FALU_SUB :
                             (op == OP_FMULT_REG_REG_FLOAT) ? AUTO_FALU_MUL :
                             (op == OP_FDIV_REG_REG_FLOAT) ? AUTO_FALU_DIV :
                             (op == OP_FIDIV_REG_REG_FLOAT) ? AUTO_FALU_IDIV :
                             (op == OP_FMOD_REG_REG_FLOAT) ? AUTO_FALU_MOD : AUTO_FALU_POW;
                break;
            }
            case OP_FSUB_REG_FLOAT_REG: case OP_FDIV_REG_FLOAT_REG:
            case OP_FIDIV_REG_FLOAT_REG: case OP_FMOD_REG_FLOAT_REG:
            case OP_FPOW_REG_FLOAT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FALU_FRR);
                ins->r0 = (uint32_t)code[pc + 1].index;
                double dval = FLOAT_CONST_VALUE(cpool, code[pc + 2].index);
                memcpy(&ins->imm, &dval, sizeof(int64_t));
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_FSUB_REG_FLOAT_REG) ? AUTO_FALU_SUB :
                             (op == OP_FDIV_REG_FLOAT_REG) ? AUTO_FALU_DIV :
                             (op == OP_FIDIV_REG_FLOAT_REG) ? AUTO_FALU_IDIV :
                             (op == OP_FMOD_REG_FLOAT_REG) ? AUTO_FALU_MOD : AUTO_FALU_POW;
                break;
            }
            case OP_FEQ_REG_REG_REG: case OP_FNE_REG_REG_REG:
            case OP_FGT_REG_REG_REG: case OP_FGTE_REG_REG_REG:
            case OP_FLT_REG_REG_REG: case OP_FLTE_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FCMP_RRR);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_FEQ_REG_REG_REG) ? AUTO_CMP_EQ : (op == OP_FNE_REG_REG_REG) ? AUTO_CMP_NE :
                             (op == OP_FLT_REG_REG_REG) ? AUTO_CMP_LT : (op == OP_FLTE_REG_REG_REG) ? AUTO_CMP_LE :
                             (op == OP_FGT_REG_REG_REG) ? AUTO_CMP_GT : AUTO_CMP_GE;
                break;
            }
            case OP_FEQ_REG_REG_FLOAT: case OP_FNE_REG_REG_FLOAT:
            case OP_FGT_REG_REG_FLOAT: case OP_FGTE_REG_REG_FLOAT:
            case OP_FLT_REG_REG_FLOAT: case OP_FLTE_REG_REG_FLOAT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FCMP_RRF);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                double dval = FLOAT_CONST_VALUE(cpool, code[pc + 3].index);
                memcpy(&ins->imm, &dval, sizeof(int64_t));
                ins->subop = (op == OP_FEQ_REG_REG_FLOAT) ? AUTO_CMP_EQ : (op == OP_FNE_REG_REG_FLOAT) ? AUTO_CMP_NE :
                             (op == OP_FLT_REG_REG_FLOAT) ? AUTO_CMP_LT : (op == OP_FLTE_REG_REG_FLOAT) ? AUTO_CMP_LE :
                             (op == OP_FGT_REG_REG_FLOAT) ? AUTO_CMP_GT : AUTO_CMP_GE;
                break;
            }
            case OP_FGT_REG_FLOAT_REG: case OP_FGTE_REG_FLOAT_REG:
            case OP_FLT_REG_FLOAT_REG: case OP_FLTE_REG_FLOAT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FCMP_FRR);
                ins->r0 = (uint32_t)code[pc + 1].index;
                double dval = FLOAT_CONST_VALUE(cpool, code[pc + 2].index);
                memcpy(&ins->imm, &dval, sizeof(int64_t));
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_FLT_REG_FLOAT_REG) ? AUTO_CMP_LT : (op == OP_FLTE_REG_FLOAT_REG) ? AUTO_CMP_LE :
                             (op == OP_FGT_REG_FLOAT_REG) ? AUTO_CMP_GT : AUTO_CMP_GE;
                break;
            }
            case OP_LOAD_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_LOAD_INT);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                break;
            }
            case OP_ICOPY_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ICOPY);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_BTOI_REG_REG:
            case OP_ITOB_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BTOI);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->flags = 1u;
                break;
            }
            case OP_NOT_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_NOT);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_INC_REG: case OP_DEC_REG:
            case OP_INC0: case OP_INC1: case OP_INC2:
            case OP_DEC0: case OP_DEC1: case OP_DEC2: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_INC_IMM);
                ins->r0 = (op == OP_INC_REG || op == OP_DEC_REG) ? (uint32_t)code[pc + 1].index :
                          (op == OP_INC0 || op == OP_DEC0) ? 0u : (op == OP_INC1 || op == OP_DEC1) ? 1u : 2u;
                ins->imm = (op == OP_DEC_REG || op == OP_DEC0 || op == OP_DEC1 || op == OP_DEC2) ? -1 : 1;
                break;
            }
            case OP_IADD_REG_REG_REG: case OP_ISUB_REG_REG_REG: case OP_IMULT_REG_REG_REG:
            case OP_IDIV_REG_REG_REG: case OP_IMOD_REG_REG_REG:
            case OP_IAND_REG_REG_REG: case OP_IOR_REG_REG_REG: case OP_IXOR_REG_REG_REG:
            case OP_ISHL_REG_REG_REG: case OP_ISHR_REG_REG_REG: case OP_IUSHR_REG_REG_REG:
            case OP_IADDW_REG_REG_REG: case OP_ISUBW_REG_REG_REG: case OP_IMULW_REG_REG_REG:
            case OP_AND_REG_REG_REG: case OP_OR_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ALU_RRR);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_IADD_REG_REG_REG) ? AUTO_ALU_ADD : (op == OP_ISUB_REG_REG_REG) ? AUTO_ALU_SUB :
                             (op == OP_IMULT_REG_REG_REG) ? AUTO_ALU_MUL : (op == OP_IDIV_REG_REG_REG) ? AUTO_ALU_DIV :
                             (op == OP_IMOD_REG_REG_REG) ? AUTO_ALU_MOD : (op == OP_IAND_REG_REG_REG) ? AUTO_ALU_AND :
                             (op == OP_IOR_REG_REG_REG) ? AUTO_ALU_OR : (op == OP_IXOR_REG_REG_REG) ? AUTO_ALU_XOR :
                             (op == OP_ISHL_REG_REG_REG) ? AUTO_ALU_SHL : (op == OP_ISHR_REG_REG_REG) ? AUTO_ALU_SHR :
                             (op == OP_IUSHR_REG_REG_REG) ? AUTO_ALU_USHR :
                             (op == OP_IADDW_REG_REG_REG) ? AUTO_ALU_ADDW :
                             (op == OP_ISUBW_REG_REG_REG) ? AUTO_ALU_SUBW :
                             (op == OP_IMULW_REG_REG_REG) ? AUTO_ALU_MULW :
                             (op == OP_AND_REG_REG_REG) ? AUTO_ALU_LAND : AUTO_ALU_LOR;
                break;
            }
            case OP_INOT_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_LOAD_INT);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = ~code[pc + 2].iconst;
                break;
            }
            case OP_INOT_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ALU_RRI);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->imm = -1;
                ins->subop = AUTO_ALU_XOR;
                break;
            }
            case OP_IADD_REG_REG_INT: case OP_ISUB_REG_REG_INT: case OP_IMULT_REG_REG_INT:
            case OP_IDIV_REG_REG_INT: case OP_IMOD_REG_REG_INT:
            case OP_IAND_REG_REG_INT: case OP_IOR_REG_REG_INT: case OP_IXOR_REG_REG_INT:
            case OP_ISHL_REG_REG_INT: case OP_ISHR_REG_REG_INT:
            case OP_IUSHR_REG_REG_INT: case OP_ISEXT_REG_REG_INT:
            case OP_IADDW_REG_REG_INT: case OP_ISUBW_REG_REG_INT: case OP_IMULW_REG_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ALU_RRI);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->imm = code[pc + 3].iconst;
                ins->subop = (op == OP_IADD_REG_REG_INT) ? AUTO_ALU_ADD : (op == OP_ISUB_REG_REG_INT) ? AUTO_ALU_SUB :
                             (op == OP_IMULT_REG_REG_INT) ? AUTO_ALU_MUL : (op == OP_IDIV_REG_REG_INT) ? AUTO_ALU_DIV :
                             (op == OP_IMOD_REG_REG_INT) ? AUTO_ALU_MOD : (op == OP_IAND_REG_REG_INT) ? AUTO_ALU_AND :
                             (op == OP_IOR_REG_REG_INT) ? AUTO_ALU_OR : (op == OP_IXOR_REG_REG_INT) ? AUTO_ALU_XOR :
                             (op == OP_ISHL_REG_REG_INT) ? AUTO_ALU_SHL : (op == OP_ISHR_REG_REG_INT) ? AUTO_ALU_SHR :
                             (op == OP_IUSHR_REG_REG_INT) ? AUTO_ALU_USHR : (op == OP_ISEXT_REG_REG_INT) ? AUTO_ALU_SEXT :
                             (op == OP_IADDW_REG_REG_INT) ? AUTO_ALU_ADDW :
                             (op == OP_ISUBW_REG_REG_INT) ? AUTO_ALU_SUBW : AUTO_ALU_MULW;
                break;
            }
            case OP_ISUB_REG_INT_REG:
            case OP_IDIV_REG_INT_REG:
            case OP_IMOD_REG_INT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ALU_RIR);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_ISUB_REG_INT_REG) ? AUTO_ALU_SUB :
                             (op == OP_IDIV_REG_INT_REG) ? AUTO_ALU_DIV : AUTO_ALU_MOD;
                break;
            }
            case OP_IEQ_REG_REG_REG: case OP_INE_REG_REG_REG:
            case OP_IGT_REG_REG_REG: case OP_IGTE_REG_REG_REG:
            case OP_ILT_REG_REG_REG: case OP_ILTE_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_CMP_RRR);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_IEQ_REG_REG_REG) ? AUTO_CMP_EQ : (op == OP_INE_REG_REG_REG) ? AUTO_CMP_NE :
                             (op == OP_ILT_REG_REG_REG) ? AUTO_CMP_LT : (op == OP_ILTE_REG_REG_REG) ? AUTO_CMP_LE :
                             (op == OP_IGT_REG_REG_REG) ? AUTO_CMP_GT : AUTO_CMP_GE;
                break;
            }
            case OP_IEQ_REG_REG_INT: case OP_INE_REG_REG_INT:
            case OP_IGT_REG_REG_INT: case OP_IGTE_REG_REG_INT:
            case OP_ILT_REG_REG_INT: case OP_ILTE_REG_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_CMP_RRI);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->imm = code[pc + 3].iconst;
                ins->subop = (op == OP_IEQ_REG_REG_INT) ? AUTO_CMP_EQ : (op == OP_INE_REG_REG_INT) ? AUTO_CMP_NE :
                             (op == OP_ILT_REG_REG_INT) ? AUTO_CMP_LT : (op == OP_ILTE_REG_REG_INT) ? AUTO_CMP_LE :
                             (op == OP_IGT_REG_REG_INT) ? AUTO_CMP_GT : AUTO_CMP_GE;
                break;
            }
            case OP_IGT_REG_INT_REG: case OP_IGTE_REG_INT_REG:
            case OP_ILT_REG_INT_REG: case OP_ILTE_REG_INT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_CMP_RIR);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_ILT_REG_INT_REG) ? AUTO_CMP_LT : (op == OP_ILTE_REG_INT_REG) ? AUTO_CMP_LE :
                             (op == OP_IGT_REG_INT_REG) ? AUTO_CMP_GT : AUTO_CMP_GE;
                break;
            }
            case OP_ICHKRNG_REG_INT_INT: {
                int64_t lo = code[pc + 2].iconst;
                if (lo < INT32_MIN || lo > INT32_MAX) { EMIT(AUTO_OP_DEOPT); break; }
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ICHKRNG);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)(int32_t)lo;
                ins->imm = code[pc + 3].iconst;
                ins->flags = 1u;
                break;
            }
            case OP_ICHKRNG_REG_INT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ICHKRNG);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 0u;
                break;
            }
            case OP_ICHKRNG_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ICHKRNG);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 2u;
                break;
            }
            case OP_CHECKINIT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ASSERT_INIT);
                ins->r0 = (uint32_t)code[pc + 1].index;
                break;
            }
            case OP_ISINIT_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_IS_INIT);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_ATTRLINK_REG_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_LINKATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->imm = code[pc + 3].iconst;
                ins->flags = save_target_pc[pc - start] ? 1u : 0u;
                break;
            }
            case OP_ATTRLINK_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_LINKATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->imm = 0;
                ins->flags = 2u | (save_target_pc[pc - start] ? 1u : 0u);
                break;
            }
            case OP_UNLINK_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_UNLINK);
                ins->r0 = (uint32_t)code[pc + 1].index;
                break;
            }
            case OP_ATTRSETI_REG_INT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ISETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 0u;
                break;
            }
            case OP_ATTRSETI_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ISETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 1u;
                break;
            }
            case OP_ATTRSETI_REG_INT_INT: {
                int64_t idx = code[pc + 2].iconst;
                if (idx < 1 || idx > INT32_MAX) { EMIT(AUTO_OP_DEOPT); break; }
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ISETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)idx;
                ins->imm = code[pc + 3].iconst;
                ins->flags = 2u;
                break;
            }
            case OP_ATTRSETI_REG_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_ISETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->imm = code[pc + 3].iconst;
                ins->flags = 3u;
                break;
            }
            case OP_ATTRGETI_REG_INT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_IGETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 0u;
                break;
            }
            case OP_ATTRGETI_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_IGETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 1u;
                break;
            }
            case OP_ATTRSETF_REG_INT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FSETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 0u;
                break;
            }
            case OP_ATTRSETF_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FSETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 1u;
                break;
            }
            case OP_ATTRSETF_REG_INT_FLOAT: {
                int64_t idx = code[pc + 2].iconst;
                if (idx < 1 || idx > INT32_MAX) { EMIT(AUTO_OP_DEOPT); break; }
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FSETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)idx;
                double dval = FLOAT_CONST_VALUE(cpool, code[pc + 3].index);
                memcpy(&ins->imm, &dval, sizeof(int64_t));
                ins->flags = 2u;
                break;
            }
            case OP_ATTRSETF_REG_REG_FLOAT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FSETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                double dval = FLOAT_CONST_VALUE(cpool, code[pc + 3].index);
                memcpy(&ins->imm, &dval, sizeof(int64_t));
                ins->flags = 3u;
                break;
            }
            case OP_ATTRGETF_REG_INT_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FGETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 0u;
                break;
            }
            case OP_ATTRGETF_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_FGETATTR1);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->flags = 1u;
                break;
            }
            case OP_GETATTRS_REG_REG:
            case OP_GETATTRS_REG_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_GETATTRS);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->imm = (op == OP_GETATTRS_REG_REG_INT) ? code[pc + 3].iconst : 0;
                break;
            }
            case OP_MINATTRS_REG_INT:
            case OP_MINATTRS_REG_INT_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_MINATTRS);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst + ((op == OP_MINATTRS_REG_INT_INT) ? code[pc + 3].iconst : 0);
                ins->flags = 0u;
                break;
            }
            case OP_MINATTRS_REG_REG:
            case OP_MINATTRS_REG_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_MINATTRS);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->imm = (op == OP_MINATTRS_REG_REG_INT) ? code[pc + 3].iconst : 0;
                ins->flags = 1u;
                break;
            }
            case OP_SETATTRS_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_SETATTRS);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                ins->aux = op;
                ins->flags = 0u;
                break;
            }
            case OP_SETATTRS_REG_REG:
            case OP_SETATTRS_REG_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_SETATTRS);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->imm = (op == OP_SETATTRS_REG_REG_INT) ? code[pc + 3].iconst : 0;
                ins->aux = OP_SETATTRS_REG_INT;
                ins->flags = 1u;
                break;
            }
            case OP_LINK_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_LINK);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_REFLINK_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_LINKREF);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_REFVALID_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_REFVALID);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_REFSAME_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_REFSAME);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                break;
            }
            case OP_SETFLAGS_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_SETTP);
                ins->aux = op;
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = code[pc + 2].iconst;
                break;
            }
            case OP_GETFLAGS_REG_REG_INT: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_GETANDTP);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->imm = code[pc + 3].iconst;
                break;
            }
            case OP_NULL_REG:
                for (size_t k = 1; k < width; ++k) {
                    uint32_t r = (uint32_t)code[pc + k].index;
                    if (arena->reg_flags[r] & RXVM_AUTO_REG_UNBOXED) {
                        rxvm_auto_inst *ins = EMIT(AUTO_OP_NULL_INT);
                        ins->r0 = r;
                    } else if (arena->reg_flags[r] & RXVM_AUTO_REG_UNBOXED_F64) {
                        rxvm_auto_inst *ins = EMIT(AUTO_OP_NULL_FLOAT);
                        ins->r0 = r;
                    } else {
                        rxvm_auto_inst *ins = EMIT(AUTO_OP_NULL_BOXED);
                        ins->r0 = r;
                    }
                }
                break;
            case OP_SEQ_REG_REG_STRING:
            case OP_SNE_REG_REG_STRING: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 3].index);
                rxvm_auto_inst *ins = EMIT(AUTO_OP_SEQ_CONST);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->subop = (op == OP_SNE_REG_REG_STRING) ? 1u : 0u;
                ins->cpool_off = (uint32_t)(code[pc + 3].index + offsetof(string_constant, string));
                ins->str_ptr = cs->string;
                ins->str_len = (uint32_t)cs->string_len;
                break;
            }
            case OP_REQ_REG_REG_STRING:
            case OP_RNE_REG_REG_STRING: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 3].index);
                size_t trimmed_r = cs->string_len;
                while (trimmed_r > 0 && cs->string[trimmed_r - 1] == ' ') trimmed_r--;
                int non_num = st->hooks.string_to_float_check
                    ? (st->hooks.string_to_float_check(cs->string, cs->string_len) != 0) : 0;
                rxvm_auto_inst *ins = EMIT(AUTO_OP_REQ_FAST_CONST);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->subop = (op == OP_RNE_REG_REG_STRING) ? 1u : 0u;
                ins->flags = non_num ? 1u : 0u;
                ins->cpool_off = (uint32_t)(code[pc + 3].index + offsetof(string_constant, string));
                ins->str_ptr = cs->string;
                ins->str_len = (uint32_t)(non_num ? trimmed_r : cs->string_len);
                break;
            }
            case OP_STRLEN_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_STRLEN);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->aux = op;
                break;
            }
            case OP_BLEN_REG_BINARY: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 2].index);
                rxvm_auto_inst *ins = EMIT(AUTO_OP_LOAD_INT);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->imm = (int64_t)cs->string_len;
                break;
            }
            case OP_BLEN_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BLEN_REG);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_BGETU8_REG_REG_REG:
            case OP_BGETI8_REG_REG_REG:
            case OP_BGETU16_REG_REG_REG:
            case OP_BGETI16_REG_REG_REG:
            case OP_BGETU32_REG_REG_REG:
            case OP_BGETI32_REG_REG_REG:
            case OP_BGETI64_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BGET);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_BGETU8_REG_REG_REG || op == OP_BGETI8_REG_REG_REG) ? 1u
                           : (op == OP_BGETU16_REG_REG_REG || op == OP_BGETI16_REG_REG_REG) ? 2u
                           : (op == OP_BGETI64_REG_REG_REG) ? 8u : 4u;
                ins->flags = (op == OP_BGETI8_REG_REG_REG || op == OP_BGETI16_REG_REG_REG ||
                              op == OP_BGETI32_REG_REG_REG || op == OP_BGETI64_REG_REG_REG) ? 1u : 0u;
                break;
            }
            case OP_BGETU8_REG_BINARY_REG:
            case OP_BGETI8_REG_BINARY_REG:
            case OP_BGETU16_REG_BINARY_REG:
            case OP_BGETI16_REG_BINARY_REG:
            case OP_BGETU32_REG_BINARY_REG:
            case OP_BGETI32_REG_BINARY_REG:
            case OP_BGETI64_REG_BINARY_REG: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 2].index);
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BGET_CONST);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 3].index;
                ins->cpool_off = (uint32_t)(code[pc + 2].index + offsetof(string_constant, string));
                ins->str_ptr = cs->string;
                ins->str_len = (uint32_t)cs->string_len;
                ins->subop = (op == OP_BGETU8_REG_BINARY_REG || op == OP_BGETI8_REG_BINARY_REG) ? 1u
                           : (op == OP_BGETU16_REG_BINARY_REG || op == OP_BGETI16_REG_BINARY_REG) ? 2u
                           : (op == OP_BGETI64_REG_BINARY_REG) ? 8u : 4u;
                ins->flags = (op == OP_BGETI8_REG_BINARY_REG || op == OP_BGETI16_REG_BINARY_REG ||
                              op == OP_BGETI32_REG_BINARY_REG || op == OP_BGETI64_REG_BINARY_REG) ? 1u : 0u;
                break;
            }
            case OP_BSETU8_REG_REG_REG:
            case OP_BSETI8_REG_REG_REG:
            case OP_BSETU16_REG_REG_REG:
            case OP_BSETI16_REG_REG_REG:
            case OP_BSETU32_REG_REG_REG:
            case OP_BSETI32_REG_REG_REG:
            case OP_BSETI64_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BSET);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_BSETU8_REG_REG_REG || op == OP_BSETI8_REG_REG_REG) ? 1u
                           : (op == OP_BSETU16_REG_REG_REG || op == OP_BSETI16_REG_REG_REG) ? 2u
                           : (op == OP_BSETI64_REG_REG_REG) ? 8u : 4u;
                ins->flags = (op == OP_BSETI8_REG_REG_REG || op == OP_BSETI16_REG_REG_REG ||
                              op == OP_BSETI32_REG_REG_REG || op == OP_BSETI64_REG_REG_REG) ? 1u : 0u;
                break;
            }
            case OP_PGETI_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_PGETI);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                break;
            }
            case OP_PSETI_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_PSETI);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                break;
            }
            case OP_PGETF_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_PGETF);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                break;
            }
            case OP_PSETF_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_PSETF);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                break;
            }
            case OP_BGETF32_REG_REG_REG:
            case OP_BGETF64_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BGETF);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_BGETF64_REG_REG_REG) ? 8u : 4u;
                break;
            }
            case OP_BGETF32_REG_BINARY_REG:
            case OP_BGETF64_REG_BINARY_REG: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 2].index);
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BGETF_CONST);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 3].index;
                ins->cpool_off = (uint32_t)(code[pc + 2].index + offsetof(string_constant, string));
                ins->str_ptr = cs->string;
                ins->str_len = (uint32_t)cs->string_len;
                ins->subop = (op == OP_BGETF64_REG_BINARY_REG) ? 8u : 4u;
                break;
            }
            case OP_BSETF32_REG_REG_REG:
            case OP_BSETF64_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_BSETF);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->subop = (op == OP_BSETF64_REG_REG_REG) ? 8u : 4u;
                break;
            }
            case OP_CALL_FUNC:
            case OP_CALL_REG_FUNC:
            case OP_CALL1_REG_FUNC_REG:
            case OP_CALL2_REG_FUNC_REG_REG:
            case OP_CALL3_REG_FUNC_REG_REG_REG:
            case OP_CALL4_REG_FUNC_REG_REG_REG_REG: {
                proc_runtime *cal = auto_resolve_func_operand(mod, pc + (op == OP_CALL_FUNC ? 1u : 2u));
                uint32_t ar = (op == OP_CALL1_REG_FUNC_REG) ? 1u : (op == OP_CALL2_REG_FUNC_REG_REG) ? 2u :
                              (op == OP_CALL3_REG_FUNC_REG_REG_REG) ? 3u : (op == OP_CALL4_REG_FUNC_REG_REG_REG_REG) ? 4u : 0u;
                uint32_t mop = 0, mar = 0;
                if (auto_classify_rxmath_call(cal, &mop, &mar) && ar == mar) {
                    rxvm_auto_inst *ins = EMIT(AUTO_OP_FMATH);
                    ins->subop = (uint8_t)mop;
                    ins->flags = (uint8_t)ar;
                    ins->r0 = (op == OP_CALL_FUNC) ? UINT32_MAX : (uint32_t)code[pc + 1].index;
                    if (ar > 0) ins->r1 = (uint32_t)code[pc + 3].index;
                    if (ar > 1) ins->r2 = (uint32_t)code[pc + 4].index;
                    break;
                }
                uint32_t cid;
                rxvm_auto_op call_op = auto_call_target(st, mod, pc + (op == OP_CALL_FUNC ? 1u : 2u), cal, &cid);
                if (call_op == AUTO_OP_DEOPT) { EMIT(AUTO_OP_DEOPT); break; }
                rxvm_auto_inst *ins = EMIT(call_op);
                ins->subop = AUTO_CALL_FIXED;
                ins->aux = cid;
                ins->target1 = pc + (uint32_t)width;
                ins->r0 = (op == OP_CALL_FUNC) ? UINT32_MAX : (uint32_t)code[pc + 1].index;
                ins->flags = (uint8_t)ar;
                ins->imm = OP_NULL_REG;
                if (ar > 0) ins->r1 = (uint32_t)code[pc + 3].index;
                if (ar > 1) ins->r2 = (uint32_t)code[pc + 4].index;
                if (ar > 2) ins->r3 = (uint32_t)code[pc + 5].index;
                if (ar > 3) ins->target0 = (uint32_t)code[pc + 6].index;
                break;
            }
            case OP_CALL_REG_FUNC_REG: {
                proc_runtime *cal = auto_resolve_func_operand(mod, pc + 2u);
                size_t cnt_r = code[pc + 3].index;
                uint32_t mop = 0, mar = 0;
                if (auto_classify_rxmath_call(cal, &mop, &mar) && cnt_r + mar < n_slots) {
                    rxvm_auto_inst *ins = EMIT(AUTO_OP_FMATH);
                    ins->subop = (uint8_t)mop;
                    ins->flags = (uint8_t)(mar | 0x80u); /* counted call: guard read_int(r3) == mar */
                    ins->r0 = (uint32_t)code[pc + 1].index;
                    ins->r3 = (uint32_t)cnt_r;
                    if (mar > 0) ins->r1 = (uint32_t)(cnt_r + 1u);
                    if (mar > 1) ins->r2 = (uint32_t)(cnt_r + 2u);
                    break;
                }
                uint32_t cid;
                rxvm_auto_op call_op = auto_call_target(st, mod, pc + 2u, cal, &cid);
                if (call_op == AUTO_OP_DEOPT) { EMIT(AUTO_OP_DEOPT); break; }
                rxvm_auto_inst *ins = EMIT(call_op);
                ins->aux = cid;
                ins->flags = (uint8_t)max_formal_args_of(st, cal);
                ins->target1 = pc + (uint32_t)width;
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)cnt_r;
                ins->subop = AUTO_CALL_COUNTED;
                break;
            }
            case OP_DCALL_REG_REG_REG: {
                if (st->nano_forge_mode) { EMIT(AUTO_OP_DEOPT); break; }
                rxvm_auto_inst *ins = EMIT(AUTO_OP_CALL_DYNAMIC);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                ins->target1 = pc + (uint32_t)width;
                ins->flags = RXVM_AUTO_MAX_ARGS;
                break;
            }
            case OP_REFMAKE_REG_REG: {
                /* Check if preceded in same BB by LINKATTR1 on same reg */
                uint32_t root_reg = UINT32_MAX;
                uint32_t idx_reg = UINT32_MAX;
                int64_t attr_imm = 0;
                uint8_t mk_flags = 0u;
                if (pc >= start + 4u && !pc_is_target[pc - start]) {
                    uint32_t prev4 = pc - 4u;
                    unsigned pop4 = code[prev4].instruction.opcode;
                    if (pop4 == OP_ATTRLINK_REG_REG_INT &&
                        code[prev4 + 1].index == code[pc + 2].index) {
                        root_reg = (uint32_t)code[prev4 + 2].index;
                        attr_imm = code[prev4 + 3].iconst;
                    } else if (pop4 == OP_ATTRLINK_REG_REG_REG &&
                               code[prev4 + 1].index == code[pc + 2].index) {
                        root_reg = (uint32_t)code[prev4 + 2].index;
                        idx_reg = (uint32_t)code[prev4 + 3].index;
                        attr_imm = 0;
                        mk_flags = 32u;
                    }
                }
                rxvm_auto_inst *ins = EMIT(AUTO_OP_VM_HELPER);
                ins->aux = op;
                ins->subop = AUTO_HELPER_SYNCHRONOUS;
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = root_reg;
                ins->r3 = idx_reg;
                ins->imm = attr_imm;
                ins->flags = mk_flags;
                break;
            }
            case OP_LOAD_REG_STRING: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 2].index);
                rxvm_auto_inst *ins = EMIT(AUTO_OP_LOAD_STR);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->cpool_off = (uint32_t)code[pc + 2].index;
                ins->str_ptr = cs->string;
                ins->str_len = (uint32_t)cs->string_len;
#ifndef NUTF8
                ins->aux = (uint32_t)cs->string_chars;
#else
                ins->aux = (uint32_t)cs->string_len;
#endif
                break;
            }
            case OP_SCOPY_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_SCOPY);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_COPY_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_COPY);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_DCOPY_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_DCOPY);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                break;
            }
            case OP_LOAD_REG_DECIMAL: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_DEC_UNARY);
                ins->aux = op;
                ins->subop = auto_dec_subop_of(op);
                ins->r0 = (uint32_t)code[pc + 1].index;
                string_constant *cs = (string_constant *)(cpool + code[pc + 2].index);
                ins->cpool_off = (uint32_t)(code[pc + 2].index + offsetof(string_constant, string));
                ins->str_ptr = cs->string;
                ins->str_len = (uint32_t)cs->string_len;
                ins->flags = 1u;
                uint64_t lit_c = 0;
                uint32_t lit_m = 0;
                if (auto_try_preparse_fast_dec_lit(cs->string, (uint32_t)cs->string_len, &lit_c, &lit_m)) {
                    ins->flags |= 2u;
                    ins->imm = (int64_t)lit_c;
                    ins->target0 = lit_m;
                }
                break;
            }
            case OP_DADD_REG_REG_REG:
            case OP_DSUB_REG_REG_REG:
            case OP_DMULT_REG_REG_REG:
            case OP_DDIV_REG_REG_REG:
            case OP_DIDIV_REG_REG_REG:
            case OP_DMOD_REG_REG_REG:
            case OP_DPOW_REG_REG_REG:
            case OP_DEQ_REG_REG_REG:
            case OP_DNE_REG_REG_REG:
            case OP_DGT_REG_REG_REG:
            case OP_DGTE_REG_REG_REG:
            case OP_DLT_REG_REG_REG:
            case OP_DLTE_REG_REG_REG:
            case OP_DEXTR_REG_REG_REG: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_DEC_RRR);
                ins->aux = op;
                ins->subop = auto_dec_subop_of(op);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->r2 = (uint32_t)code[pc + 3].index;
                if (arena->reg_flags[ins->r0] & RXVM_AUTO_REG_UNBOXED) {
                    ins->flags |= 4u;
                }
                if (op == OP_DEXTR_REG_REG_REG) {
                    ins->flags |= 64u;
                }
                break;
            }
            case OP_DADD_REG_REG_DECIMAL:
            case OP_DSUB_REG_REG_DECIMAL:
            case OP_DMULT_REG_REG_DECIMAL:
            case OP_DDIV_REG_REG_DECIMAL:
            case OP_DIDIV_REG_REG_DECIMAL:
            case OP_DMOD_REG_REG_DECIMAL:
            case OP_DPOW_REG_REG_DECIMAL:
            case OP_DEQ_REG_REG_DECIMAL:
            case OP_DNE_REG_REG_DECIMAL:
            case OP_DGT_REG_REG_DECIMAL:
            case OP_DGTE_REG_REG_DECIMAL:
            case OP_DLT_REG_REG_DECIMAL:
            case OP_DLTE_REG_REG_DECIMAL: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 3].index);
                rxvm_auto_inst *ins = EMIT(AUTO_OP_DEC_LIT);
                ins->aux = op;
                ins->subop = auto_dec_subop_of(op);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 2].index;
                ins->cpool_off = (uint32_t)(code[pc + 3].index + offsetof(string_constant, string));
                ins->str_ptr = cs->string;
                ins->str_len = (uint32_t)cs->string_len;
                if (arena->reg_flags[ins->r0] & RXVM_AUTO_REG_UNBOXED) {
                    ins->flags |= 4u;
                }
                if (ins->subop != AUTO_DEC_NONE) {
                    uint64_t lit_c = 0;
                    uint32_t lit_m = 0;
                    if (auto_try_preparse_fast_dec_lit(cs->string, (uint32_t)cs->string_len, &lit_c, &lit_m)) {
                        ins->flags |= 2u;
                        ins->imm = (int64_t)lit_c;
                        ins->target0 = lit_m;
                    }
                }
                break;
            }
            case OP_DSUB_REG_DECIMAL_REG:
            case OP_DDIV_REG_DECIMAL_REG:
            case OP_DIDIV_REG_DECIMAL_REG:
            case OP_DMOD_REG_DECIMAL_REG:
            case OP_DPOW_REG_DECIMAL_REG:
            case OP_DGT_REG_DECIMAL_REG:
            case OP_DGTE_REG_DECIMAL_REG:
            case OP_DLT_REG_DECIMAL_REG:
            case OP_DLTE_REG_DECIMAL_REG: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 2].index);
                rxvm_auto_inst *ins = EMIT(AUTO_OP_DEC_LIT);
                ins->aux = op;
                ins->subop = auto_dec_subop_of(op);
                ins->r0 = (uint32_t)code[pc + 1].index;
                ins->r1 = (uint32_t)code[pc + 3].index;
                ins->cpool_off = (uint32_t)(code[pc + 2].index + offsetof(string_constant, string));
                ins->str_ptr = cs->string;
                ins->str_len = (uint32_t)cs->string_len;
                ins->flags = 16u; /* literal on LHS */
                if (arena->reg_flags[ins->r0] & RXVM_AUTO_REG_UNBOXED) {
                    ins->flags |= 4u;
                }
                if (ins->subop != AUTO_DEC_NONE) {
                    uint64_t lit_c = 0;
                    uint32_t lit_m = 0;
                    if (auto_try_preparse_fast_dec_lit(cs->string, (uint32_t)cs->string_len, &lit_c, &lit_m)) {
                        ins->flags |= 2u;
                        ins->imm = (int64_t)lit_c;
                        ins->target0 = lit_m;
                    }
                }
                break;
            }
            case OP_REFEXPIRE_REG:
                if (AUTO_REG_IS_ANY_UNBOXED(arena->reg_flags[code[pc + 1].index])) {
                    EMIT(AUTO_OP_NOP);
                    break;
                }
                /* FALLTHROUGH */
            case OP_LOAD_REG_BINARY:
            case OP_RESOLVEMETHOD_REG_REG_STRING:
            case OP_RESOLVEFACTORY_REG_STRING_REG:
                if (st->nano_forge_mode) {
                    EMIT(AUTO_OP_DEOPT);
                    break;
                }
                helper_kind = AUTO_HELPER_SYNCHRONOUS;
                goto emit_nano_sync_helper;
            case OP_BCOPY_REG_REG:
            case OP_MOVE_REG_REG:
            case OP_SEQ_REG_REG_REG:
            case OP_SNE_REG_REG_REG:
            case OP_SLTE_REG_REG_REG:
            case OP_SLT_REG_REG_REG:
            case OP_SGT_REG_REG_REG:
            case OP_SGTE_REG_REG_REG:
            case OP_REQ_REG_REG_REG:
            case OP_RNE_REG_REG_REG:
            case OP_RLT_REG_REG_REG:
            case OP_RLTE_REG_REG_REG:
            case OP_RGT_REG_REG_REG:
            case OP_RGTE_REG_REG_REG:
            case OP_ISTYPE_REG_REG_STRING:
            case OP_OBJTYPE_REG_STRING:
            case OP_OBJUNINIT_REG_STRING:
            case OP_CHECKTYPE_REG_STRING:
            case OP_ATTRINS_REG_REG_REG:
            case OP_ATTRINS_REG_REG_INT:
            case OP_ATTRDEL_REG_REG_REG:
            case OP_ATTRDEL_REG_REG_INT:
            case OP_ATTRGETS_REG_INT_REG:
            case OP_ATTRGETS_REG_REG_REG:
            case OP_ATTRSETS_REG_INT_REG:
            case OP_ATTRSETS_REG_REG_REG:
            case OP_ATTRSETS_REG_INT_STRING:
            case OP_ATTRSETS_REG_REG_STRING:
            case OP_FNDBLNK_REG_REG_REG:
            case OP_FNDNBLNK_REG_REG_REG:
            case OP_SUBSTRING_REG_REG_REG_REG:
            case OP_STRCHAR_REG_REG_REG:
            case OP_GETBYTE_REG_REG_REG:
            case OP_POSCHAR_REG_REG_REG:
            case OP_STRPOS_REG_REG_REG:
            case OP_PADSTR_REG_REG_REG:
            case OP_APPENDCHAR_REG_REG:
            case OP_APPEND_REG_REG:
            case OP_SAPPEND_REG_REG:
            case OP_CONCAT_REG_REG_STRING:
            case OP_CONCAT_REG_REG_REG:
            case OP_CONCAT_REG_STRING_REG:
            case OP_SCONCAT_REG_REG_STRING:
            case OP_SCONCAT_REG_REG_REG:
            case OP_SCONCAT_REG_STRING_REG:
            case OP_PARSEPLAN_REG_REG_STRING:
            case OP_STRLOWER_REG_REG:
            case OP_STRUPPER_REG_REG:
            case OP_STOI_REG_REG:
            case OP_BTOS_REG_REG:
            case OP_ITOS_REG_REG:
            case OP_FTOS_REG_REG:
            case OP_STOB_REG_REG:
            case OP_STOF_REG_REG:
            case OP_STOBIN_REG_REG:
            case OP_BINTOS_REG_REG:
            case OP_BTOD_REG_REG:
            case OP_STOD_REG_REG:
            case OP_DTOS_REG_REG:
            case OP_DTOI_REG_REG:
            case OP_DTOB_REG_REG:
            case OP_ITOD_REG_REG:
            case OP_FTOD_REG_REG:
            case OP_DTOF_REG_REG:
            case OP_FEXTR_REG_REG_REG:
            case OP_BRESIZE_REG_REG:
            case OP_BCOPY_REG_BINARY_REG:
            case OP_BCOPY_REG_REG_REG:
            case OP_BSLICE_REG_REG_REG_REG:
            case OP_BUPDATE_REG_REG_REG:
            case OP_BAPPEND_REG_REG:
            case OP_BCONCAT_REG_REG_REG:
            case OP_BMOVE_REG_REG_REG:
            case OP_BMEMMOVE_REG_REG_REG:
            case OP_BCHECKRANGE_REG_REG_REG:
            case OP_BINEQ_REG_REG_REG:
            case OP_BINNE_REG_REG_REG:
                /* These operations finish on every valid representation.
                 * A real fault can replay the retained instruction alone. */
                helper_kind = AUTO_HELPER_SYNCHRONOUS;
                /* FALLTHROUGH */
            case OP_STEMINIT_REG:
            case OP_STEMRESET_REG_REG:
            case OP_STEMSIZE_REG_REG:
            case OP_STEMGET_REG_REG_REG:
            case OP_STEMSET_REG_REG_REG:
            emit_nano_sync_helper: {
                rxvm_auto_inst *ins = EMIT(AUTO_OP_VM_HELPER);
                ins->aux = op;
                ins->subop = helper_kind;
                /* Populate up to 4 REG operands in r0..r3 */
                const char *fp = g_op_info[op].fmt;
                uint32_t rslots[4] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
                size_t r_ord = 0;
                for (size_t k = 0; fp && fp[k] && r_ord < 4; ++k) {
                    if (fp[k] == 'R') {
                        rslots[r_ord++] = (uint32_t)code[pc + k + 1u].index;
                    }
                }
                ins->r0 = rslots[0];
                ins->r1 = rslots[1];
                ins->r2 = rslots[2];
                ins->r3 = rslots[3];
                if (ins->r1 != UINT32_MAX &&
                    AUTO_REG_IS_ANY_UNBOXED(arena->reg_flags[ins->r1]) &&
                    (op == OP_BTOS_REG_REG || op == OP_ITOS_REG_REG || op == OP_FTOS_REG_REG ||
                     op == OP_BTOD_REG_REG || op == OP_ITOD_REG_REG || op == OP_FTOD_REG_REG)) {
                    ins->flags |= 1u; /* pass unboxed r1 (i64 or f64 bits) in imm */
                }
                if (ins->r2 != UINT32_MAX && (arena->reg_flags[ins->r2] & RXVM_AUTO_REG_UNBOXED)) {
                    ins->flags |= 2u; /* pass unboxed r2 in imm */
                }
                if (ins->r0 != UINT32_MAX && AUTO_REG_IS_ANY_UNBOXED(arena->reg_flags[ins->r0])) {
                    ins->flags |= 4u; /* store helper int/f64-bits result into unboxed r0 */
                }
                if (op == OP_FEXTR_REG_REG_REG ||
                    op == OP_ITOS_REG_REG || op == OP_FTOS_REG_REG ||
                    op == OP_BTOD_REG_REG || op == OP_STOD_REG_REG || op == OP_DTOS_REG_REG ||
                    op == OP_DTOI_REG_REG || op == OP_DTOB_REG_REG || op == OP_ITOD_REG_REG ||
                    op == OP_FTOD_REG_REG || op == OP_DTOF_REG_REG ||
                    op == OP_SAY_REG || op == OP_SAYX_REG || op == OP_SAY_INT ||
                    op == OP_REQ_REG_REG_REG || op == OP_RNE_REG_REG_REG ||
                    op == OP_RLT_REG_REG_REG || op == OP_RLTE_REG_REG_REG ||
                    op == OP_RGT_REG_REG_REG || op == OP_RGTE_REG_REG_REG ||
                    op == OP_RSEQ_REG_REG_REG) {
                    ins->flags |= 8u; /* uses numeric_context */
                }
                if (op == OP_FEXTR_REG_REG_REG) {
                    ins->flags |= 64u; /* also mutates r1 */
                }
                break;
            }
            case OP_SAY_REG:
            case OP_SAYX_REG:
            case OP_SAY_STRING:
            case OP_SAYX_STRING:
            case OP_SAY_INT:
            case OP_SAY_CHAR:
            case OP_RSEQ_REG_REG_REG:
            case OP_HEXCHAR_REG_REG_REG:
            case OP_CONCCHAR_REG_REG_REG:
            case OP_SUBSTCUT_REG_REG:
            case OP_TRUNC_REG_REG_REG:
            case OP_ATTRINS_REG_INT_REG:
            case OP_ATTRINS_REG_INT_INT:
            case OP_ATTRDEL_REG_INT_REG:
            case OP_ATTRDEL_REG_INT_INT:
            case OP_STEMGET2_REG_REG_REG_REG:
            case OP_STEMSET2_REG_REG_REG_REG:
            case OP_STEMKEYAT_REG_REG_REG:
            case OP_STEMVALUEAT_REG_REG_REG:
            case OP_TYPEOF_REG_REG:
            case OP_GETENV_REG_STRING:
            case OP_GETENV_REG_REG:
            case OP_TIME_REG:
            case OP_MTIME_REG:
            case OP_RXVERS_REG:
            case OP_READLINE_REG:
            case OP_FOPEN_REG_REG_REG:
            case OP_FCLOSE_REG_REG:
            case OP_FREADB_REG_REG_REG:
            case OP_FREADLINE_REG_REG:
            case OP_FWRITE_REG_REG:
            case OP_FWRITEB_REG_REG:
            case OP_FFLUSH_REG_REG:
            case OP_FEOF_REG_REG:
            case OP_FERROR_REG_REG:
            case OP_EXIT:
            case OP_EXIT_INT:
            case OP_EXIT_REG:
            case OP_SIGNAL_STRING:
            case OP_SIGNALT_STRING_REG:
            case OP_SIGNAL_STRING_STRING:
            case OP_SIGNAL_STRING_REG:
            case OP_SIGNALT_STRING_STRING_REG:
            case OP_SIGNAL_REG:
            case OP_SIGNAL_REG_REG:
                if (st->nano_forge_mode) {
                    helper_kind = AUTO_HELPER_SYNCHRONOUS;
                    goto emit_nano_sync_helper;
                }
                EMIT(AUTO_OP_DEOPT);
                break;
            default:
                EMIT(AUTO_OP_DEOPT);
                break;
        }
        #undef EMIT
        pc += (uint32_t)width;
    }
    #undef MARK_BOXED
    #undef MARK_LINK_ONLY_CAND
    #undef MARK_INT_USE
    #undef MARK_FLOAT_USE

    /* Resolve canonical PC targets in branches & jump tables into inst indices! */
    for (uint32_t i = 0; i < icount; ++i) {
        rxvm_auto_inst *ins = &arena->insts[i];
        switch ((rxvm_auto_op)ins->op) {
            case AUTO_OP_JUMP:
            case AUTO_OP_BCTP:
            case AUTO_OP_BCF:
            case AUTO_OP_UNLINKBR:
            case AUTO_OP_BRF:
            case AUTO_OP_BRT:
            case AUTO_OP_BR_CMP_RR:
            case AUTO_OP_BR_CMP_RI:
            case AUTO_OP_BR_FCMP_RR:
            case AUTO_OP_BR_DEC_RR:
            case AUTO_OP_BRTPANDT:
            case AUTO_OP_BRTPT:
                if (ins->target0 < start || ins->target0 >= end ||
                    pc_to_first_inst[ins->target0 - start] == UINT32_MAX) {
                    ins->op = AUTO_OP_DEOPT;
                } else {
                    ins->target0 = pc_to_first_inst[ins->target0 - start];
                }
                break;
            case AUTO_OP_BRTF:
                if (ins->target0 < start || ins->target0 >= end ||
                    ins->target1 < start || ins->target1 >= end ||
                    pc_to_first_inst[ins->target0 - start] == UINT32_MAX ||
                    pc_to_first_inst[ins->target1 - start] == UINT32_MAX) {
                    ins->op = AUTO_OP_DEOPT;
                } else {
                    ins->target0 = pc_to_first_inst[ins->target0 - start];
                    ins->target1 = pc_to_first_inst[ins->target1 - start];
                }
                break;
            case AUTO_OP_JUMP_TABLE: {
                rxvm_auto_jump_table *jt = &arena->jtables[ins->aux];
                uint32_t *tins = arena->jt_insts[ins->aux];
                for (uint32_t k = 0; k < jt->count; ++k) {
                    uint32_t tpc = jt->target_pcs[k];
                    tins[k] = pc_to_first_inst[tpc - start];
                }
                if (jt->is_int_switch) {
                    uint32_t di = pc_to_first_inst[jt->default_pc - start];
                    if (di == UINT32_MAX) {
                        ins->op = AUTO_OP_DEOPT;
                        break;
                    }
                    jt->default_inst = di;
                    uint32_t *cins = arena->jt_case_insts[ins->aux];
                    for (uint32_t k = 0; k < jt->case_count; ++k) {
                        uint32_t ci = pc_to_first_inst[jt->case_target_pcs[k] - start];
                        if (ci == UINT32_MAX) {
                            ins->op = AUTO_OP_DEOPT;
                            break;
                        }
                        cins[k] = ci;
                    }
                }
                break;
            }
            default:
                break;
        }
    }

    int has_direct_call = 0;
    int has_exp_deopt = 0;
    int has_backedge = 0;
    for (uint32_t i = 0; i < icount; ++i) {
        rxvm_auto_op aop = (rxvm_auto_op)arena->insts[i].op;
        if (aop == AUTO_OP_CALL_DIRECT || aop == AUTO_OP_CALL_NATIVE ||
            aop == AUTO_OP_CALL_DYNAMIC) has_direct_call = 1;
        if (aop == AUTO_OP_DEOPT) has_exp_deopt = 1;
        if ((aop == AUTO_OP_JUMP || aop == AUTO_OP_BCTP || aop == AUTO_OP_BCF ||
             aop == AUTO_OP_UNLINKBR ||
             aop == AUTO_OP_BRF || aop == AUTO_OP_BRT || aop == AUTO_OP_BR_CMP_RR ||
             aop == AUTO_OP_BR_CMP_RI || aop == AUTO_OP_BR_FCMP_RR ||
             aop == AUTO_OP_BR_DEC_RR || aop == AUTO_OP_BRTPANDT || aop == AUTO_OP_BRTPT) &&
            arena->insts[i].target0 <= i) {
            has_backedge = 1;
        }
        if (aop == AUTO_OP_BRTF &&
            (arena->insts[i].target0 <= i || arena->insts[i].target1 <= i)) {
            has_backedge = 1;
        }
        if (aop == AUTO_OP_JUMP_TABLE) {
            const rxvm_auto_jump_table *jt = &arena->jtables[arena->insts[i].aux];
            for (uint32_t k = 0; k < jt->count; ++k) {
                if (jt->target_insts[k] <= i) { has_backedge = 1; break; }
            }
        }
    }
    (void)has_self_call;
    uint32_t min_w_args = 0;
    for (uint32_t r = slot->arg_reg; r < n_slots; ++r) {
        if (reg_writes[r] > 0 || link_writes[r] > 0) {
            uint32_t ord1 = (r - slot->arg_reg) + 1u;
            if (ord1 > min_w_args) min_w_args = ord1;
        }
    }
    slot->pure_int_return = pure_int_ret;
    out->proc_id = slot->proc_id;
    out->start_pc = start;
    out->bytecode_span = span;
    out->owned_locals = owned;
    out->globals_count = (uint32_t)proc->binarySpace->globals;
    out->arg_reg = slot->arg_reg;
    out->min_args = max_arg_seen;
    out->min_written_args = min_w_args;
    out->nominal_slots = n_slots;
    out->needs_warm_frame = needs_wf;
    out->pure_int_return = pure_int_ret;
    out->small_inlineable = (!has_direct_call && !has_exp_deopt && icount <= 20u) ? 1u : 0u;
    out->has_explicit_deopt = (uint8_t)has_exp_deopt;
    out->overrides_num_ctx = slot->overrides_num_ctx;
    out->init_num_hi = slot->init_num_hi;
    out->init_num_lo = slot->init_num_lo;

    /* Attach VM-MEMO-01 memoization only to proved-pure non-trivial procedures! */
    if (st->memo_enabled && slot->eff_memo_kind != AUTO_MEMO_NONE &&
        max_arg_seen >= 1u && max_arg_seen <= 4u &&
        (has_direct_call || has_backedge || icount > 20u)) {
        out->memo_kind = slot->eff_memo_kind;
        out->memo_bucket_mask = slot->eff_bucket_mask;
        memcpy(out->param_kinds, slot->eff_param_kinds, sizeof(out->param_kinds));
    } else {
        out->memo_kind = AUTO_MEMO_NONE;
        out->memo_bucket_mask = 0u;
    }
    out->reg_flags = arena->reg_flags;
    out->slot_write_buckets = arena->slot_write_buckets;
    out->fixed_slot_ptrs = (void *const *)arena->fixed_ptrs;
    out->inst_count = icount;
    out->insts = arena->insts;
    out->jump_table_count = arena->jt_count;
    out->jump_tables = arena->jtables;

    #undef AUTO_REG_IS_ANY_UNBOXED
    free(elided_mkref_pc); free(elided_linkref_pc); free(save_target_pc);
    free(pc_to_first_inst); free(reg_reads); free(reg_writes); free(link_writes);
    free(null_writes); free(endlife_ops); free(total_r_mentions); free(boxed_required); free(link_only_owned);
    free(in_call_window); free(written_by_call); free(int_used); free(float_used); free(pc_is_target);
    return 1;

fail:
    free(pc_to_first_inst); free(reg_reads); free(reg_writes); free(link_writes);
    free(null_writes); free(endlife_ops); free(total_r_mentions); free(boxed_required); free(link_only_owned);
    free(in_call_window); free(written_by_call); free(int_used); free(float_used); free(pc_is_target);
    free_decoded_arena(arena);
    return 0;
}

/* --- VM-MEMO-01: Static Bytecode Effect & Purity Fixed-Point Verifier --- */

static int merge_param_kind(uint8_t *dst, uint8_t kind) {
    if (kind == AUTO_PARAM_UNUSED) return 1;
    if (*dst == AUTO_PARAM_UNUSED) {
        *dst = kind;
        return 1;
    }
    return *dst == kind;
}

static void analyze_proc_local_purity(rxvm_jit_auto_state *st, uint32_t pid) {
    if (pid >= st->proc_count) return;
    auto_proc_slot *s = &st->procs[pid];
    if (s->purity_analyzed) return;
    s->purity_analyzed = 1;
    s->local_effect_free = 0;
    s->local_int_return = 0;
    s->local_reads_heap = 0;
    s->local_bucket_mask = 0;
    memset(s->local_param_kinds, 0, sizeof(s->local_param_kinds));

    proc_runtime *proc = s->proc;
    module *mod = s->mod;
    if (!proc || !mod || !mod->segment.binary || !proc->binarySpace ||
        proc->start >= proc->end || proc->end > proc->binarySpace->inst_size ||
        s->nominal_slots > 1024u || (proc->end - proc->start) > 2048u) {
        return;
    }

    const bin_code *code = mod->segment.binary;
    const unsigned char *cpool = mod->segment.const_pool;
    const uint32_t start = (uint32_t)proc->start;
    const uint32_t end = (uint32_t)proc->end;
    const uint32_t span = end - start;
    const uint32_t owned = s->owned_locals;
    const uint32_t arg_reg = s->arg_reg;
    const uint32_t a0_reg = arg_reg - 1u;

    uint8_t *pc_is_tgt = (uint8_t *)calloc(span + 1u, sizeof(uint8_t));
    uint32_t *r_reads = (uint32_t *)calloc(s->nominal_slots, sizeof(uint32_t));
    uint32_t *r_writes = (uint32_t *)calloc(s->nominal_slots, sizeof(uint32_t));
    uint8_t *slot_linked = (uint8_t *)calloc(s->nominal_slots, sizeof(uint8_t));
    uint8_t *slot_val_written = (uint8_t *)calloc(s->nominal_slots, sizeof(uint8_t));
    uint8_t *slot_is_int = (uint8_t *)calloc(s->nominal_slots, sizeof(uint8_t));
    uint8_t *elided_mkref = (uint8_t *)calloc(span + 1u, sizeof(uint8_t));
    uint8_t *elided_ref_reg = (uint8_t *)calloc(s->nominal_slots, sizeof(uint8_t));
    auto_purity_edge *edges = NULL;
    uint16_t edge_cnt = 0;
    uint16_t edge_cap = 0;

    if (!pc_is_tgt || !r_reads || !r_writes || !slot_linked || !slot_val_written ||
        !slot_is_int || !elided_mkref || !elided_ref_reg) {
        goto done;
    }

    for (uint32_t pc = start; pc < end; ) {
        unsigned op = code[pc].instruction.opcode;
        if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) goto done;
        const char *fmt = g_op_info[op].fmt;
        size_t w = fmt_word_width(fmt);
        if (pc + w > end) goto done;
        for (size_t k = 0; fmt[k]; ++k) {
            if (fmt[k] == 'L') {
                size_t t = code[pc + k + 1u].index;
                if (t < start || t >= end) goto done;
                pc_is_tgt[t - start] = 1;
            } else if (fmt[k] == 'R') {
                size_t r = code[pc + k + 1u].index;
                if (r >= s->nominal_slots) goto done;
                if (op == OP_NULL_REG ||
                    op == OP_REFEXPIRE_REG) {
                    /* Tracked separately when checking dead local MKREF */
                } else if (k == 0 && op == OP_REFMAKE_REG_REG) {
                    r_writes[r]++;
                } else {
                    r_reads[r]++;
                }
            }
        }
        if (op == OP_CALL_REG_FUNC_REG) {
            proc_runtime *cal = auto_resolve_func_operand(mod, pc + 2u);
            uint32_t cr = (uint32_t)code[pc + 3].index;
            uint32_t mf = cal ? max_formal_args_of(st, cal) : RXVM_AUTO_MAX_ARGS;
            for (uint32_t k = 0; k < mf && cr + 1u + k < s->nominal_slots; ++k) {
                r_reads[cr + 1u + k]++;
            }
        }
        pc += (uint32_t)w;
    }

    for (uint32_t pc = start; pc < end; ) {
        unsigned op = code[pc].instruction.opcode;
        size_t w1 = fmt_word_width(g_op_info[op].fmt);
        if (op == OP_ATTRLINK_REG_REG_INT &&
            pc + w1 < end && !pc_is_tgt[pc + w1 - start]) {
            uint32_t pc2 = pc + (uint32_t)w1;
            if (code[pc2].instruction.opcode == OP_REFMAKE_REG_REG) {
                size_t r_tmp = code[pc + 1].index;
                size_t r_ref = code[pc2 + 1].index;
                if (code[pc2 + 2].index == r_tmp && r_ref < owned &&
                    r_writes[r_ref] == 1u && r_reads[r_ref] == 1u) {
                    uint32_t pc3 = pc2 + 3u;
                    while (pc3 < end && !pc_is_tgt[pc3 - start] &&
                           code[pc3].instruction.opcode == OP_UNLINK_REG) {
                        pc3 += (uint32_t)fmt_word_width(g_op_info[code[pc3].instruction.opcode].fmt);
                    }
                    if (pc3 < end && !pc_is_tgt[pc3 - start] &&
                        code[pc3].instruction.opcode == OP_REFLINK_REG_REG &&
                        code[pc3 + 2].index == r_ref && code[pc3 + 1].index != r_ref) {
                        elided_mkref[pc2 - start] = 1;
                        elided_ref_reg[r_ref] = 1;
                    }
                }
            }
        }
        pc += (uint32_t)w1;
    }

    if (owned > 64u) goto done;
    uint64_t *in_linked = (uint64_t *)calloc(span + 1u, sizeof(uint64_t));
    if (!in_linked) goto done;

    for (int lpass = 0; lpass < 6; ++lpass) {
        int lchanged = 0;
        uint64_t cur_lnk = 0;
        for (uint32_t pc = start; pc < end; ) {
            if (pc_is_tgt[pc - start]) {
                cur_lnk |= in_linked[pc - start];
                if (cur_lnk != in_linked[pc - start]) {
                    in_linked[pc - start] = cur_lnk;
                    lchanged = 1;
                }
            }
            unsigned op = code[pc].instruction.opcode;
            const char *fmt = g_op_info[op].fmt;
            size_t w = fmt_word_width(fmt);
            if (!elided_mkref[pc - start]) {
                if (op == OP_ATTRLINK_REG_REG_INT || op == OP_REFLINK_REG_REG || op == OP_LINK_REG_REG) {
                    size_t d = code[pc + 1].index;
                    if (d < owned) cur_lnk |= (UINT64_C(1) << d);
                } else if (op == OP_UNLINK_REG) {
                    size_t d = code[pc + 1].index;
                    if (d < owned) cur_lnk &= ~(UINT64_C(1) << d);
                }
                for (size_t k = 0; fmt[k]; ++k) {
                    if (fmt[k] == 'L') {
                        size_t t = code[pc + k + 1u].index;
                        if ((in_linked[t - start] | cur_lnk) != in_linked[t - start]) {
                            in_linked[t - start] |= cur_lnk;
                            lchanged = 1;
                        }
                    }
                }
                if (op == OP_BR_ID || op == OP_RET || op == OP_RET_INT ||
                    op == OP_RET_REG || op == OP_RET_STRING || op == OP_RET_FLOAT) {
                    cur_lnk = 0;
                }
            }
            pc += (uint32_t)w;
        }
        if (!lchanged) break;
    }

    int effect_free = 1;
    int int_ret = 1;
    int saw_ret = 0;
    int reads_heap = 0;
    int has_explicit_numsci = (start < end && code[start].instruction.opcode == OP_NUMSCI_INT_INT_INT);
    uint8_t bmask = 0;
    uint8_t pkinds[4] = {0, 0, 0, 0};
    uint32_t max_formal = 0;
    uint64_t cur_lnk = 0;

    #define CHECK_READ_REG(r_, pkind_) do { \
        uint32_t rr_ = (uint32_t)(r_); \
        if (rr_ == a0_reg) { int_ret = 0; } \
        else if (rr_ >= owned && rr_ < a0_reg) { reads_heap = 1; } \
        else if (rr_ >= arg_reg) { \
            uint32_t ord_ = rr_ - arg_reg; \
            if (ord_ + 1u > max_formal) max_formal = ord_ + 1u; \
            if (ord_ < 4u) { if (!merge_param_kind(&pkinds[ord_], (pkind_))) int_ret = 0; } \
            else { int_ret = 0; } \
        } \
    } while (0)

    #define CHECK_WRITE_LOCAL(r_, is_int_) do { \
        uint32_t rw_ = (uint32_t)(r_); \
        if (rw_ >= owned || ((cur_lnk >> rw_) & 1u) != 0u) { effect_free = 0; goto finish_scan; } \
        slot_val_written[rw_] = 1; \
        if (is_int_) slot_is_int[rw_] = 1; else slot_is_int[rw_] = 0; \
    } while (0)

    for (uint32_t pc = start; pc < end; ) {
        if (pc_is_tgt[pc - start]) cur_lnk |= in_linked[pc - start];
        unsigned op = code[pc].instruction.opcode;
        size_t w = fmt_word_width(g_op_info[op].fmt);
        if (elided_mkref[pc - start]) { pc += (uint32_t)w; continue; }

        switch (op) {
            case OP_NUMSCI_INT_INT_INT:
                break;
            case OP_BR_ID:
                cur_lnk = 0;
                break;
            case OP_LINK_REG_REG:
                if (code[pc + 1].index >= owned || code[pc + 2].index >= owned) { effect_free = 0; goto finish_scan; }
                cur_lnk |= (UINT64_C(1) << code[pc + 1].index);
                break;
            case OP_UNLINK_REG:
                if (code[pc + 1].index >= owned) { effect_free = 0; goto finish_scan; }
                cur_lnk &= ~(UINT64_C(1) << code[pc + 1].index);
                break;
            case OP_LOAD_REG_INT:
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_LOAD_REG_STRING:
                CHECK_WRITE_LOCAL(code[pc + 1].index, 0);
                break;
            case OP_NULL_REG:
                for (size_t k = 1; k < w; ++k) CHECK_WRITE_LOCAL(code[pc + k].index, 1);
                break;
            case OP_REFEXPIRE_REG:
                if (code[pc + 1].index >= owned || !elided_ref_reg[code[pc + 1].index]) {
                    effect_free = 0;
                    goto finish_scan;
                }
                break;
            case OP_SETFLAGS_REG_INT: {
                uint32_t uimm = (uint32_t)code[pc + 2].iconst;
                if ((uimm & RXFLAG_HEAP_HANDLE) != 0u) {
                    effect_free = 0;
                    goto finish_scan;
                }
                if (!((uimm & 0x300u) != 0u && (uimm & ~0x300u) == 0u)) {
                    CHECK_WRITE_LOCAL(code[pc + 1].index, slot_is_int[code[pc + 1].index]);
                }
                break;
            }
            case OP_ICOPY_REG_REG:
            case OP_BTOI_REG_REG:
            case OP_ITOB_REG_REG:
            case OP_NOT_REG_REG:
            case OP_IADD_REG_REG_INT: case OP_ISUB_REG_REG_INT:
            case OP_IMULT_REG_REG_INT: case OP_IDIV_REG_REG_INT: case OP_IMOD_REG_REG_INT:
            case OP_IADDW_REG_REG_INT: case OP_ISUBW_REG_REG_INT: case OP_IMULW_REG_REG_INT:
            case OP_IEQ_REG_REG_INT: case OP_INE_REG_REG_INT:
            case OP_IGT_REG_REG_INT: case OP_IGTE_REG_REG_INT:
            case OP_ILT_REG_REG_INT: case OP_ILTE_REG_REG_INT:
            case OP_IAND_REG_REG_INT: case OP_IOR_REG_REG_INT: case OP_IXOR_REG_REG_INT:
                CHECK_READ_REG(code[pc + 2].index, AUTO_PARAM_INT);
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_ISUB_REG_INT_REG: case OP_IDIV_REG_INT_REG:
            case OP_IGT_REG_INT_REG: case OP_IGTE_REG_INT_REG:
            case OP_ILT_REG_INT_REG: case OP_ILTE_REG_INT_REG:
                CHECK_READ_REG(code[pc + 3].index, AUTO_PARAM_INT);
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_IADD_REG_REG_REG: case OP_ISUB_REG_REG_REG:
            case OP_IMULT_REG_REG_REG: case OP_IDIV_REG_REG_REG: case OP_IMOD_REG_REG_REG:
            case OP_IADDW_REG_REG_REG: case OP_ISUBW_REG_REG_REG: case OP_IMULW_REG_REG_REG:
            case OP_IEQ_REG_REG_REG: case OP_INE_REG_REG_REG:
            case OP_IGT_REG_REG_REG: case OP_IGTE_REG_REG_REG:
            case OP_ILT_REG_REG_REG: case OP_ILTE_REG_REG_REG:
            case OP_IAND_REG_REG_REG: case OP_IOR_REG_REG_REG: case OP_IXOR_REG_REG_REG:
                CHECK_READ_REG(code[pc + 2].index, AUTO_PARAM_INT);
                CHECK_READ_REG(code[pc + 3].index, AUTO_PARAM_INT);
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_INC_REG: case OP_DEC_REG:
                CHECK_READ_REG(code[pc + 1].index, AUTO_PARAM_INT);
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_INC0: case OP_INC1: case OP_INC2:
            case OP_DEC0: case OP_DEC1: case OP_DEC2: {
                uint32_t r = (op == OP_INC0 || op == OP_DEC0) ? 0u : (op == OP_INC1 || op == OP_DEC1) ? 1u : 2u;
                CHECK_READ_REG(r, AUTO_PARAM_INT);
                CHECK_WRITE_LOCAL(r, 1);
                break;
            }
            case OP_BCTP_ID_REG:
                CHECK_READ_REG(code[pc + 2].index, AUTO_PARAM_INT);
                CHECK_WRITE_LOCAL(code[pc + 2].index, 1);
                break;
            case OP_BRF_ID_REG: case OP_BRT_ID_REG:
            case OP_BEQ_ID_REG_INT: case OP_BNE_ID_REG_INT:
            case OP_BGT_ID_REG_INT: case OP_BGE_ID_REG_INT:
            case OP_BLT_ID_REG_INT: case OP_BLE_ID_REG_INT:
                CHECK_READ_REG(code[pc + 2].index, AUTO_PARAM_INT);
                break;
            case OP_BRTF_ID_ID_REG:
                CHECK_READ_REG(code[pc + 3].index, AUTO_PARAM_INT);
                break;
            case OP_BEQ_ID_REG_REG: case OP_BNE_ID_REG_REG:
            case OP_BGT_ID_REG_REG: case OP_BGE_ID_REG_REG:
            case OP_BLT_ID_REG_REG: case OP_BLE_ID_REG_REG:
                CHECK_READ_REG(code[pc + 2].index, AUTO_PARAM_INT);
                CHECK_READ_REG(code[pc + 3].index, AUTO_PARAM_INT);
                break;
            case OP_ICHKRNG_REG_INT_REG:
                CHECK_READ_REG(code[pc + 1].index, AUTO_PARAM_INT);
                CHECK_READ_REG(code[pc + 3].index, AUTO_PARAM_INT);
                break;
            case OP_CHECKINIT_REG:
                CHECK_READ_REG(code[pc + 1].index, AUTO_PARAM_OBJ);
                break;
            case OP_ISINIT_REG_REG:
            case OP_REFVALID_REG_REG:
            case OP_GETATTRS_REG_REG_INT:
                reads_heap = 1;
                CHECK_READ_REG(code[pc + 2].index, AUTO_PARAM_OBJ);
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_REFSAME_REG_REG_REG:
                reads_heap = 1;
                CHECK_READ_REG(code[pc + 2].index, AUTO_PARAM_OBJ);
                CHECK_READ_REG(code[pc + 3].index, AUTO_PARAM_OBJ);
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_ATTRLINK_REG_REG_INT: {
                uint32_t dst = (uint32_t)code[pc + 1].index;
                int64_t idx = code[pc + 3].iconst;
                if (dst >= owned || idx < 1) { effect_free = 0; goto finish_scan; }
                reads_heap = 1;
                bmask |= (uint8_t)(1u << (((uint64_t)(idx - 1)) & 7u));
                cur_lnk |= (UINT64_C(1) << dst);
                slot_is_int[dst] = 1;
                CHECK_READ_REG(code[pc + 2].index, AUTO_PARAM_OBJ);
                break;
            }
            case OP_REFLINK_REG_REG: {
                uint32_t dst = (uint32_t)code[pc + 1].index;
                if (dst >= owned) { effect_free = 0; goto finish_scan; }
                reads_heap = 1;
                cur_lnk |= (UINT64_C(1) << dst);
                slot_is_int[dst] = 0;
                CHECK_READ_REG(code[pc + 2].index, AUTO_PARAM_OBJ);
                break;
            }
            case OP_ATTRGETI_REG_INT_REG: {
                int64_t idx = code[pc + 2].iconst;
                if (idx < 1) { effect_free = 0; goto finish_scan; }
                reads_heap = 1;
                bmask |= (uint8_t)(1u << (((uint64_t)(idx - 1)) & 7u));
                CHECK_READ_REG(code[pc + 3].index, AUTO_PARAM_OBJ);
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            }
            case OP_BLEN_REG_BINARY:
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_BGETU8_REG_BINARY_REG:
            case OP_BGETI8_REG_BINARY_REG:
            case OP_BGETU16_REG_BINARY_REG:
            case OP_BGETI16_REG_BINARY_REG:
            case OP_BGETU32_REG_BINARY_REG:
            case OP_BGETI32_REG_BINARY_REG:
            case OP_BGETI64_REG_BINARY_REG:
                CHECK_READ_REG(code[pc + 3].index, AUTO_PARAM_INT);
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_SEQ_REG_REG_STRING:
            case OP_SNE_REG_REG_STRING:
                if (code[pc + 2].index >= arg_reg) int_ret = 0;
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_REQ_REG_REG_STRING:
            case OP_RNE_REG_REG_STRING: {
                string_constant *cs = (string_constant *)(cpool + code[pc + 3].index);
                int non_num = st->hooks.string_to_float_check
                    ? (st->hooks.string_to_float_check(cs->string, cs->string_len) != 0) : 0;
                if (!non_num && !has_explicit_numsci) { effect_free = 0; goto finish_scan; }
                if (code[pc + 2].index >= arg_reg) int_ret = 0;
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            }
            case OP_SEQ_REG_REG_REG:
            case OP_SNE_REG_REG_REG:
            case OP_SLTE_REG_REG_REG:
                if (code[pc + 2].index >= arg_reg || code[pc + 3].index >= arg_reg) int_ret = 0;
                CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                break;
            case OP_SCOPY_REG_REG:
            case OP_COPY_REG_REG:
                if (code[pc + 2].index >= arg_reg) int_ret = 0;
                CHECK_WRITE_LOCAL(code[pc + 1].index, 0);
                break;
            case OP_CALL_FUNC:
            case OP_CALL_REG_FUNC:
            case OP_CALL1_REG_FUNC_REG:
            case OP_CALL2_REG_FUNC_REG_REG:
            case OP_CALL3_REG_FUNC_REG_REG_REG:
            case OP_CALL4_REG_FUNC_REG_REG_REG_REG:
            case OP_CALL_REG_FUNC_REG: {
                proc_runtime *cal = auto_resolve_func_operand(mod, pc + (op == OP_CALL_FUNC ? 1u : 2u));
                if (!cal || !cal->binarySpace) { effect_free = 0; goto finish_scan; }
                uint32_t cid = ensure_proc_id(st, cal);
                if (cid == UINT32_MAX) { effect_free = 0; goto finish_scan; }
                if (op != OP_CALL_FUNC) {
                    CHECK_WRITE_LOCAL(code[pc + 1].index, 1);
                }
                if (edge_cnt >= edge_cap) {
                    uint16_t nc = edge_cap ? (uint16_t)(edge_cap * 2u) : 8u;
                    auto_purity_edge *ne = (auto_purity_edge *)realloc(edges, nc * sizeof(*ne));
                    if (!ne) { effect_free = 0; goto finish_scan; }
                    edges = ne;
                    edge_cap = nc;
                }
                auto_purity_edge *ed = &edges[edge_cnt++];
                ed->callee_id = cid;
                memset(ed->param_src, 255, sizeof(ed->param_src));

                if (op == OP_CALL_REG_FUNC_REG) {
                    uint32_t cr = (uint32_t)code[pc + 3].index;
                    uint32_t mf = max_formal_args_of(st, cal);
                    for (uint32_t k = 0; k < mf && k < 4u && cr + 1u + k < s->nominal_slots; ++k) {
                        uint32_t ar_r = cr + 1u + k;
                        if (ar_r >= arg_reg && ar_r - arg_reg < 4u) ed->param_src[k] = (uint8_t)(ar_r - arg_reg);
                        else if (ar_r >= arg_reg) int_ret = 0;
                        else ed->param_src[k] = ((cur_lnk >> ar_r) & 1u) ? 254u : 253u;
                    }
                } else {
                    uint32_t ar = (op == OP_CALL1_REG_FUNC_REG) ? 1u : (op == OP_CALL2_REG_FUNC_REG_REG) ? 2u :
                                  (op == OP_CALL3_REG_FUNC_REG_REG_REG) ? 3u : (op == OP_CALL4_REG_FUNC_REG_REG_REG_REG) ? 4u : 0u;
                    for (uint32_t k = 0; k < ar; ++k) {
                        uint32_t ar_r = (uint32_t)code[pc + 3u + k].index;
                        if (ar_r >= arg_reg && ar_r - arg_reg < 4u) ed->param_src[k] = (uint8_t)(ar_r - arg_reg);
                        else if (ar_r >= arg_reg) int_ret = 0;
                        else ed->param_src[k] = ((cur_lnk >> ar_r) & 1u) ? 254u : 253u;
                    }
                }
                break;
            }
            case OP_RET_INT:
                saw_ret = 1;
                cur_lnk = 0;
                break;
            case OP_RET_REG: {
                saw_ret = 1;
                uint32_t rr = (uint32_t)code[pc + 1].index;
                if (rr >= owned && rr < a0_reg) {
                    reads_heap = 1;
                } else if (rr >= arg_reg) {
                    CHECK_READ_REG(rr, AUTO_PARAM_INT);
                } else if (!slot_is_int[rr]) {
                    int_ret = 0;
                }
                cur_lnk = 0;
                break;
            }
            case OP_RET_STRING:
            case OP_RET:
                saw_ret = 1;
                int_ret = 0;
                cur_lnk = 0;
                break;
            default:
                effect_free = 0;
                goto finish_scan;
        }
        pc += (uint32_t)w;
    }

finish_scan:
    free(in_linked);
    if (effect_free && saw_ret) {
        s->local_effect_free = 1;
        s->local_int_return = (int_ret && max_formal >= 1u && max_formal <= 4u) ? 1u : 0u;
        s->local_reads_heap = (uint8_t)reads_heap;
        s->local_bucket_mask = bmask;
        memcpy(s->local_param_kinds, pkinds, sizeof(pkinds));
        s->call_edges = edges;
        s->call_edge_count = edge_cnt;
        edges = NULL;
    }

    #undef CHECK_READ_REG
    #undef CHECK_WRITE_LOCAL

done:
    free(edges);
    free(pc_is_tgt); free(r_reads); free(r_writes);
    free(slot_linked); free(slot_val_written); free(slot_is_int);
    free(elided_mkref); free(elided_ref_reg);
}

static void recompute_purity_closure(rxvm_jit_auto_state *st) {
    if (!st->memo_enabled) return;
    for (uint32_t i = 0; i < st->proc_count; ++i) {
        analyze_proc_local_purity(st, i);
    }
    for (uint32_t i = 0; i < st->proc_count; ++i) {
        auto_proc_slot *s = &st->procs[i];
        s->eff_effect_free = s->local_effect_free;
        s->eff_bucket_mask = s->local_bucket_mask;
        memcpy(s->eff_param_kinds, s->local_param_kinds, sizeof(s->eff_param_kinds));
        s->eff_memo_kind = (s->local_effect_free && s->local_int_return)
            ? (s->local_reads_heap ? AUTO_MEMO_PURE_READONLY : AUTO_MEMO_PURE_SCALAR)
            : AUTO_MEMO_NONE;
    }

    for (int iter = 0; iter < 12; ++iter) {
        int changed = 0;
        for (uint32_t i = 0; i < st->proc_count; ++i) {
            auto_proc_slot *s = &st->procs[i];
            if (!s->eff_effect_free) continue;
            for (uint16_t e = 0; e < s->call_edge_count; ++e) {
                const auto_purity_edge *ed = &s->call_edges[e];
                if (ed->callee_id >= st->proc_count || !st->procs[ed->callee_id].eff_effect_free) {
                    s->eff_effect_free = 0;
                    s->eff_memo_kind = AUTO_MEMO_NONE;
                    changed = 1;
                    break;
                }
                const auto_proc_slot *cal = &st->procs[ed->callee_id];
                uint8_t nb = (uint8_t)(s->eff_bucket_mask | cal->eff_bucket_mask);
                if (nb != s->eff_bucket_mask) {
                    s->eff_bucket_mask = nb;
                    changed = 1;
                }
                if ((cal->local_reads_heap || cal->eff_memo_kind == AUTO_MEMO_PURE_READONLY || cal->eff_bucket_mask != 0) &&
                    s->eff_memo_kind == AUTO_MEMO_PURE_SCALAR) {
                    s->eff_memo_kind = AUTO_MEMO_PURE_READONLY;
                    changed = 1;
                }
                if (s->eff_memo_kind != AUTO_MEMO_NONE) {
                    for (int k = 0; k < 4; ++k) {
                        uint8_t cpk = cal->eff_param_kinds[k];
                        if (cpk == AUTO_PARAM_UNUSED) continue;
                        uint8_t src = ed->param_src[k];
                        if (src < 4u) {
                            uint8_t prev = s->eff_param_kinds[src];
                            if (!merge_param_kind(&s->eff_param_kinds[src], cpk)) {
                                s->eff_memo_kind = AUTO_MEMO_NONE;
                                changed = 1;
                                break;
                            }
                            if (s->eff_param_kinds[src] != prev) changed = 1;
                        }
                    }
                }
            }
        }
        if (!changed) break;
    }
}

/* --- Asynchronous Background ORC Compiler & Epoch Selector --- */

struct auto_bg_job {
    uint64_t semantic_generation;
    size_t module_count;
    uint32_t valid_n;
    uint32_t proc_ids[256];
    rxvm_auto_layout layout;
    rxvm_auto_batch batch;
    rxvm_auto_proc_desc *descs;
    decoded_proc_arena *arenas;
    rxvm_auto_fn *out_fns;
    rxvm_auto_fn existing_entries_snap[RXVM_AUTO_MAX_PROCS];
    uint8_t existing_deopt_snap[RXVM_AUTO_MAX_PROCS];
    uint8_t callee_overrides_snap[RXVM_AUTO_MAX_PROCS];
    uint64_t elapsed_ns;
    int ok;
    int cache_hit;
};

static void free_bg_job(auto_bg_job *job) {
    if (!job) return;
    if (job->arenas) {
        for (uint32_t i = 0; i < job->valid_n; ++i) {
            free_decoded_arena(&job->arenas[i]);
        }
        free(job->arenas);
    }
    free(job->descs);
    free(job->out_fns);
    free(job);
}

#ifdef RXVM_AUTO_POSIX_BG
static void *auto_bg_worker_main(void *arg) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)arg;
    for (;;) {
        pthread_mutex_lock(&st->bg_mu);
        while (!st->bg_pending_job && !__atomic_load_n(&st->bg_stop, __ATOMIC_ACQUIRE)) {
            pthread_cond_wait(&st->bg_cv_req, &st->bg_mu);
        }
        if (__atomic_load_n(&st->bg_stop, __ATOMIC_ACQUIRE)) {
            if (st->bg_pending_job) {
                free_bg_job(st->bg_pending_job);
                st->bg_pending_job = NULL;
            }
            pthread_mutex_unlock(&st->bg_mu);
            break;
        }
        auto_bg_job *job = st->bg_pending_job;
        st->bg_pending_job = NULL;
        st->bg_busy = 1;
        pthread_mutex_unlock(&st->bg_mu);

        uint64_t t0 = auto_now_ns();
        if (!st->orc_session && !st->session_failed) {
            st->orc_session = rxvm_jit_auto_session_create(&g_auto_callbacks);
            if (!st->orc_session) {
                st->session_failed = 1;
                if (st->stats_enabled >= 1) {
                    const char *detail = rxvm_jit_auto_backend_load_error();
                    if (detail && *detail) {
                        fprintf(stderr, "[rxvm_jit_auto] backend unavailable: %s\n", detail);
                    }
                }
            }
        }
        int cache_hit = 0;
        job->batch.out_cache_hit = &cache_hit;
        job->ok = st->orc_session
            ? rxvm_jit_auto_compile_batch(st->orc_session, &job->batch, job->out_fns)
            : 0;
        job->cache_hit = cache_hit;
        job->elapsed_ns = auto_now_ns() - t0;

        pthread_mutex_lock(&st->bg_mu);
        if (st->bg_done_job) free_bg_job(st->bg_done_job);
        st->bg_done_job = job;
        st->bg_busy = 0;
        __atomic_store_n(&st->bg_has_done, 1, __ATOMIC_RELEASE);
        pthread_cond_broadcast(&st->bg_cv_done);
        pthread_mutex_unlock(&st->bg_mu);
    }
    return NULL;
}
#endif

static void install_completed_job(rxvm_jit_auto_state *st, auto_bg_job *job) {
    if (!job) return;
    st->bg_compile_ns += job->elapsed_ns;
    if (job->semantic_generation != st->semantic_generation ||
        job->module_count != st->module_count) {
        free_bg_job(job);
        return;
    }
    if (job->ok) {
        if (job->cache_hit > 0) st->cache_hits_total += (uint64_t)job->cache_hit;
        for (uint32_t i = 0; i < job->valid_n; ++i) {
            uint32_t pid = job->proc_ids[i];
            if (job->arenas[i].fixed_ptrs) {
                free(st->owned_fixed_slots[pid]);
                st->owned_fixed_slots[pid] = job->arenas[i].fixed_ptrs;
                st->abi.fixed_slots[pid] = (void *const *)job->arenas[i].fixed_ptrs;
                job->arenas[i].fixed_ptrs = NULL;
            }
            if (st->procs[pid].mod) {
                st->abi.proc_cpools[pid] = st->procs[pid].mod->segment.const_pool;
            }
            if (job->descs[i].memo_kind != AUTO_MEMO_NONE && !st->abi.memo_tables[pid]) {
                st->abi.memo_tables[pid] = (rxvm_auto_memo_table *)calloc(1, sizeof(rxvm_auto_memo_table));
                if (st->abi.memo_tables[pid]) st->memo_procs_compiled++;
            }
            st->compiled_has_deopt[pid] = job->descs[i].has_explicit_deopt;
            st->abi.proc_entries[pid] = job->out_fns[i];
            st->procs[pid].state = AUTO_PROC_COMPILED;
        }
        st->batches_compiled++;
        st->procs_compiled += job->valid_n;
    } else {
        st->batches_failed++;
        for (uint32_t i = 0; i < job->valid_n; ++i) {
            st->procs[job->proc_ids[i]].state = AUTO_PROC_REJECTED;
        }
    }
    free_bg_job(job);
}

static void drain_bg_done(rxvm_jit_auto_state *st) {
#ifdef RXVM_AUTO_POSIX_BG
    if (!st || !st->bg_mutex_ready) return;
    if (__atomic_load_n(&st->bg_has_done, __ATOMIC_ACQUIRE) == 0) return;
    auto_bg_job *done = NULL;
    pthread_mutex_lock(&st->bg_mu);
    done = st->bg_done_job;
    st->bg_done_job = NULL;
    __atomic_store_n(&st->bg_has_done, 0, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&st->bg_mu);
    if (done) install_completed_job(st, done);
#else
    (void)st;
#endif
}

static void wait_bg_idle(rxvm_jit_auto_state *st) {
#ifdef RXVM_AUTO_POSIX_BG
    if (!st || !st->bg_mutex_ready) return;
    auto_bg_job *done = NULL;
    pthread_mutex_lock(&st->bg_mu);
    while (st->bg_pending_job || st->bg_busy) {
        pthread_cond_wait(&st->bg_cv_done, &st->bg_mu);
    }
    done = st->bg_done_job;
    st->bg_done_job = NULL;
    __atomic_store_n(&st->bg_has_done, 0, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&st->bg_mu);
    if (done) install_completed_job(st, done);
#else
    (void)st;
#endif
}

static int cmp_cand_heat_desc(const void *a, const void *b) {
    const auto_proc_slot *pa = *(const auto_proc_slot *const *)a;
    const auto_proc_slot *pb = *(const auto_proc_slot *const *)b;
    if (pa->heat != pb->heat) return pa->heat > pb->heat ? -1 : 1;
    return pa->proc_id < pb->proc_id ? -1 : 1;
}

static int proc_meets_compile_budget(const rxvm_jit_auto_state *st, const auto_proc_slot *s, int is_primary) {
    if (!s || s->state != AUTO_PROC_ELIGIBLE || !s->proc) return 0;
    if (st->hot_threshold <= 64u) {
        return s->heat >= (is_primary ? st->hot_threshold : 1u);
    }
    const size_t span = s->proc->end - s->proc->start;
    const int has_hot_loop = (s->backedges_seen >= 64u);
    if (!has_hot_loop && s->calls_seen < 12u) return 0;
    if (span > 4500u || span * (size_t)(s->owned_locals + 1u) > 900000u) return 0;
    if (span > 950u) {
        uint64_t big_req = (uint64_t)span * (is_primary ? UINT64_C(48) : UINT64_C(24));
        uint64_t cap_h = is_primary ? UINT64_C(600000) : UINT64_C(300000);
        if (big_req > cap_h) big_req = cap_h;
        uint64_t floor_b = is_primary ? (uint64_t)st->hot_threshold : (uint64_t)(st->hot_threshold / 2u);
        if (big_req < floor_b) big_req = floor_b;
        return (uint64_t)s->heat >= big_req;
    }
    uint64_t req = (uint64_t)span * (is_primary ? UINT64_C(256) : UINT64_C(96));
    uint64_t floor_h = is_primary ? st->hot_threshold : (st->hot_threshold / 3u);
    if (req < floor_h) req = floor_h;
    return (uint64_t)s->heat >= req;
}

static int check_eager_driver_loop(auto_proc_slot *s) {
    if (!s || s->driver_loop_checked) return s ? s->has_driver_loop : 0;
    s->driver_loop_checked = 1;
    if (!s->proc || !s->proc->binarySpace || s->state != AUTO_PROC_ELIGIBLE) return 0;
    size_t start = s->proc->start;
    size_t end = s->proc->end;
    size_t span = end - start;
    if (span < 280u || span > 7500u || span * (size_t)(s->owned_locals + 1u) > 2200000u) return 0;
    const bin_code *code = s->proc->binarySpace->binary;
    int found_backedge = 0;
    for (size_t pc = start; pc < end; ) {
        unsigned op = code[pc].instruction.opcode;
        if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) return 0;
        if (op == OP_SIGPUSH_STRING || op == OP_SIGPUSHM_INT) return 0;
        const char *fmt = g_op_info[op].fmt;
        size_t w = fmt_word_width(fmt);
        if (pc + w > end) return 0;
        for (size_t k = 0; fmt[k]; ++k) {
            if (fmt[k] == 'L') {
                size_t t = code[pc + k + 1u].index;
                if (t >= start && t <= pc) found_backedge = 1;
            }
        }
        pc += w;
    }
    if (found_backedge) s->has_driver_loop = 1;
    return found_backedge;
}

static void fill_auto_layout(rxvm_auto_layout *out) {
    *out = (rxvm_auto_layout){
        .ptr_size = (uint32_t)sizeof(void *),
        .sig_atomic_bits = (uint32_t)(sizeof(sig_atomic_t) * CHAR_BIT),
        .value_size = (uint32_t)sizeof(value),
        .int_offset = (uint32_t)offsetof(value, u.int_value),
        .float_offset = (uint32_t)offsetof(value, u.float_value),
        .status_offset = (uint32_t)offsetof(value, status),
        .kind_offset = (uint32_t)offsetof(value, kind),
        .val_flags_offset = (uint32_t)offsetof(value, val_flags),
        .meta_i16_offset = (uint32_t)offsetof(value, meta_i16),
        .dec_fast_exp_offset = (uint32_t)offsetof(value, meta_i16),
        .dec_fast_digits_offset = (uint32_t)offsetof(value, val_flags),
        .dec_fast_flags_offset = (uint32_t)offsetof(value, val_flags),
        .dec_fast_coeff_offset = (uint32_t)offsetof(value, u.dec_fast_coeff),
        .decimal_value_offset = (uint32_t)offsetof(value, u.decimal_value),
        .string_value_offset = (uint32_t)offsetof(value, u.cstr.ptr),
        .string_length_offset = (uint32_t)offsetof(value, u.cstr.byte_len),
#ifndef NUTF8
#if UINTPTR_MAX == UINT64_MAX
        .string_chars_offset = (uint32_t)offsetof(value, u.cstr.char_len),
#else
        .string_chars_offset = 0u,
#endif
        .str_box_char_len_offset = (uint32_t)offsetof(rxvm_str_box, char_len),
        .utf8_valid_count_mask = RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID,
#else
        .string_chars_offset = (uint32_t)offsetof(value, u.cstr.byte_len),
        .str_box_char_len_offset = (uint32_t)offsetof(rxvm_str_box, byte_len),
        .utf8_valid_count_mask = 0u,
#endif
        .str_box_byte_len_offset = (uint32_t)offsetof(rxvm_str_box, byte_len),
        .str_box_data_offset = (uint32_t)sizeof(rxvm_str_box),
        .sso_byte_len_offset = (uint32_t)offsetof(value, u.sso.byte_len),
        .sso_char_len_offset = (uint32_t)offsetof(value, u.sso.char_len),
        .sso_data_offset = (uint32_t)offsetof(value, u.sso.data),
        .binary_value_offset = (uint32_t)offsetof(value, u.bin.box),
        .bin_cursor_offset = (uint32_t)offsetof(value, u.bin.cursor),
        .binary_length_offset = (uint32_t)offsetof(rxvm_bin_box, length),
        .binary_buffer_length_offset = (uint32_t)offsetof(rxvm_bin_box, capacity),
        .bin_box_ops_offset = (uint32_t)offsetof(rxvm_bin_box, ops),
        .bin_box_data_offset = (uint32_t)sizeof(rxvm_bin_box),
        .attributes_offset = (uint32_t)offsetof(value, u.obj_inline.attributes),
        .num_attributes_offset = (uint32_t)offsetof(value, u.obj_inline.num_attributes),
        .obj_reserved_offset = (uint32_t)offsetof(value, u.obj_inline.reserved),
        .ref_payload_offset = (uint32_t)offsetof(value, u.reference_payload),
        .native_ops_offset = (uint32_t)offsetof(rxvm_bin_box, ops),
        .ref_cell_state_offset = (uint32_t)offsetof(rxvm_reference_cell, state),
        .ref_cell_target_offset = (uint32_t)offsetof(rxvm_reference_cell, target),
        .frame_baselocals_offset = (uint32_t)offsetof(stack_frame, baselocals),
        .frame_locals_offset = (uint32_t)offsetof(stack_frame, locals),
        .frame_ref_flags_offset = (uint32_t)offsetof(stack_frame, reference_lifetime_flags),
        .ref_valid_state = RXVM_REF_VALID,
        .flag_obj_uninit = RXFLAG_VM_OBJECT_UNINITIALIZED,
        .flag_public_mask = RXFLAG_PUBLIC_TEST_MASK,
        .flag_readable_mask = RXFLAG_READABLE_MASK,
        .flag_private_mask = RXFLAG_VM_PRIVATE_MASK,
    };
}

/* Exact ILP32 wasm32 layout (64-byte single-domain union struct value). */
static void fill_auto_layout_wasm32(rxvm_auto_layout *out) {
    *out = (rxvm_auto_layout){
        .ptr_size = 4u,
        .sig_atomic_bits = 32u,
        .value_size = 64u,
        .int_offset = 8u,
        .float_offset = 8u,
        .status_offset = 0u,
        .kind_offset = 4u,
        .val_flags_offset = 5u,
        .meta_i16_offset = 6u,
        .dec_fast_exp_offset = 6u,
        .dec_fast_digits_offset = 5u,
        .dec_fast_flags_offset = 5u,
        .dec_fast_coeff_offset = 8u,
        .decimal_value_offset = 8u,
        .string_value_offset = 8u,
        .string_length_offset = 12u,
#ifndef NUTF8
        .string_chars_offset = 0u,
        .str_box_byte_len_offset = 4u,
        .str_box_char_len_offset = 8u,
        .str_box_data_offset = 24u,
        .utf8_valid_count_mask = RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID,
#else
        .string_chars_offset = 12u,
        .str_box_byte_len_offset = 4u,
        .str_box_char_len_offset = 4u,
        .str_box_data_offset = 8u,
        .utf8_valid_count_mask = 0u,
#endif
        .binary_value_offset = 8u,
        .bin_cursor_offset = 12u,
        .sso_byte_len_offset = 16u,
        .sso_char_len_offset = 17u,
        .sso_data_offset = 20u,
        .binary_length_offset = 4u,
        .binary_buffer_length_offset = 0u,
        .bin_box_ops_offset = 8u,
        .bin_box_data_offset = 24u,
        .native_ops_offset = 8u,
        .ref_payload_offset = 8u,
        .attributes_offset = 16u,
        .num_attributes_offset = 24u,
        .obj_reserved_offset = 36u,
        .ref_cell_state_offset = 12u,
        .ref_cell_target_offset = 20u,
        .frame_baselocals_offset = 92u,
        .frame_locals_offset = 96u,
        .frame_ref_flags_offset = 40u,
        .ref_valid_state = RXVM_REF_VALID,
        .flag_obj_uninit = RXFLAG_VM_OBJECT_UNINITIALIZED,
        .flag_public_mask = RXFLAG_PUBLIC_TEST_MASK,
        .flag_readable_mask = RXFLAG_READABLE_MASK,
        .flag_private_mask = RXFLAG_VM_PRIVATE_MASK,
    };
}

static void aot_hash_bytes(uint64_t *lo, uint64_t *hi, const void *data, size_t len) {
    const unsigned char *bytes = (const unsigned char *)data;
    uint64_t l = *lo;
    uint64_t h = *hi;
    size_t i = 0;
    for (; i + 8u <= len; i += 8u) {
        uint64_t w = 0;
        memcpy(&w, bytes + i, sizeof(w));
        l ^= w;
        l *= UINT64_C(0x100000001b3);
        h ^= (w + (l >> 32));
        h *= UINT64_C(0x9e3779b97f4a7c15);
    }
    for (; i < len; ++i) {
        uint64_t b = bytes[i];
        l ^= b;
        l *= UINT64_C(0x100000001b3);
        h ^= (b + (l >> 32));
        h *= UINT64_C(0x9e3779b97f4a7c15);
    }
    *lo = l;
    *hi = h;
}

static void aot_hash_u64(uint64_t *lo, uint64_t *hi, uint64_t v) {
    aot_hash_bytes(lo, hi, &v, sizeof(v));
}

static uint32_t cpool_entry_ordinal(const size_t *offs, uint32_t count, size_t target_off) {
    uint32_t lo = 0u;
    uint32_t hi = count;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1u);
        if (offs[mid] < target_off) lo = mid + 1u;
        else hi = mid;
    }
    if (lo < count && offs[lo] == target_off) return lo;
    return UINT32_MAX;
}

static size_t *collect_cpool_entry_offsets(const unsigned char *pool,
                                           size_t pool_size,
                                           uint32_t *out_count) {
    size_t cap = 64u;
    uint32_t cnt = 0u;
    size_t off = 0u;
    size_t *offs = NULL;
    if (out_count) *out_count = 0u;
    if (!pool || pool_size < sizeof(chameleon_constant)) return NULL;
    offs = (size_t *)malloc(cap * sizeof(size_t));
    if (!offs) return NULL;
    while (off + sizeof(chameleon_constant) <= pool_size) {
        const chameleon_constant *entry = (const chameleon_constant *)(pool + off);
        if (entry->size_in_pool < sizeof(chameleon_constant) ||
            entry->size_in_pool > pool_size - off) {
            break;
        }
        if (cnt == cap) {
            size_t ncap = cap * 2u;
            size_t *noffs = (size_t *)realloc(offs, ncap * sizeof(size_t));
            if (!noffs) {
                free(offs);
                return NULL;
            }
            offs = noffs;
            cap = ncap;
        }
        offs[cnt++] = off;
        off += entry->size_in_pool;
    }
    if (out_count) *out_count = cnt;
    return offs;
}

static void aot_hash_const_pool(uint64_t *lo, uint64_t *hi,
                                const unsigned char *pool, size_t pool_size,
                                unsigned char is_native_module,
                                const size_t *entry_offs, uint32_t entry_count) {
    for (uint32_t ord = 0u; ord < entry_count; ++ord) {
        size_t off = entry_offs[ord];
        const chameleon_constant *entry = (const chameleon_constant *)(pool + off);
        if (off + sizeof(chameleon_constant) > pool_size ||
            entry->size_in_pool < sizeof(chameleon_constant) ||
            entry->size_in_pool > pool_size - off) {
            aot_hash_u64(lo, hi, UINT64_MAX);
            break;
        }
        aot_hash_u64(lo, hi, (uint64_t)ord);
        aot_hash_u64(lo, hi, (uint64_t)entry->type);
        switch (entry->type) {
            case STRING_CONST:
            case BINARY_CONST:
            case DECIMAL_CONST: {
                const string_constant *sc = (const string_constant *)entry;
                aot_hash_u64(lo, hi, (uint64_t)sc->string_len);
#ifndef NUTF8
                aot_hash_u64(lo, hi, (uint64_t)sc->string_chars);
#endif
                size_t hdr_bytes = offsetof(string_constant, string);
                if (hdr_bytes <= entry->size_in_pool &&
                    sc->string_len <= entry->size_in_pool - hdr_bytes) {
                    aot_hash_bytes(lo, hi, sc->string, sc->string_len);
                }
                break;
            }
            case FLOAT_CONST: {
                if (entry->size_in_pool >= sizeof(float_constant)) {
                    const float_constant *fc = (const float_constant *)entry;
                    aot_hash_bytes(lo, hi, &fc->double_value, sizeof(fc->double_value));
                }
                break;
            }
            case PROC_CONST: {
                if (entry->size_in_pool >= offsetof(proc_constant, name)) {
                    const proc_constant *pc = (const proc_constant *)entry;
                    uint32_t exp_ord = (pc->exposed == SIZE_MAX)
                        ? UINT32_MAX
                        : cpool_entry_ordinal(entry_offs, entry_count, pc->exposed);
                    aot_hash_u64(lo, hi, (uint64_t)(uint32_t)pc->locals);
                    if (!is_native_module) {
                        aot_hash_u64(lo, hi,
                                     (pc->start == SIZE_MAX) ? UINT64_MAX : (uint64_t)pc->start);
                    }
                    aot_hash_u64(lo, hi, (uint64_t)exp_ord);
                    size_t max_n = entry->size_in_pool - offsetof(proc_constant, name);
                    size_t nlen = strnlen(pc->name, max_n);
                    aot_hash_bytes(lo, hi, pc->name, nlen);
                }
                break;
            }
            case EXPOSE_REG_CONST: {
                if (entry->size_in_pool >= offsetof(expose_reg_constant, index)) {
                    const expose_reg_constant *er = (const expose_reg_constant *)entry;
                    aot_hash_u64(lo, hi, (uint64_t)(uint32_t)er->global_reg);
                    size_t max_n = entry->size_in_pool - offsetof(expose_reg_constant, index);
                    size_t nlen = strnlen(er->index, max_n);
                    aot_hash_bytes(lo, hi, er->index, nlen);
                }
                break;
            }
            case EXPOSE_PROC_CONST: {
                if (entry->size_in_pool >= offsetof(expose_proc_constant, index)) {
                    const expose_proc_constant *ep = (const expose_proc_constant *)entry;
                    uint32_t proc_ord = cpool_entry_ordinal(entry_offs, entry_count, ep->procedure);
                    aot_hash_u64(lo, hi, (uint64_t)proc_ord);
                    aot_hash_u64(lo, hi, (uint64_t)ep->imported);
                    size_t max_n = entry->size_in_pool - offsetof(expose_proc_constant, index);
                    size_t nlen = strnlen(ep->index, max_n);
                    aot_hash_bytes(lo, hi, ep->index, nlen);
                }
                break;
            }
            default:
                break;
        }
    }
}

static uint32_t count_module_owned_procs(const module *m) {
    uint32_t owned = 0u;
    if (!m || m->native || !m->procedures) return 0u;
    for (size_t pi = 0u; pi < m->procedure_count; ++pi) {
        const proc_runtime *pe = &m->procedures[pi];
        if (pe->frame_free_list == &pe->frame_free_list_head &&
            pe->binarySpace == &m->segment && pe->start != SIZE_MAX) {
            owned++;
        }
    }
    return owned;
}

static void bind_module_owned_procs_snap(rxvm_jit_auto_state *st,
                                         module *m,
                                         uint32_t base_proc_id,
                                         const rxvm_forge_snapshot_v1 *snap,
                                         const rxvm_forge_snap_module *sm) {
    uint32_t ord = 0u;
    int use_snap = (snap && sm && sm->proc_count == (uint32_t)m->procedure_count &&
                    sm->proc_begin + sm->proc_count <= snap->proc_count && snap->procs != NULL);
    if (!st || !m || m->native || !m->procedures) return;
    for (size_t pi = 0u; pi < m->procedure_count; ++pi) {
        proc_runtime *pe = &m->procedures[pi];
        if (pe->frame_free_list == &pe->frame_free_list_head &&
            pe->binarySpace == &m->segment && pe->start != SIZE_MAX) {
            const rxvm_forge_snap_proc *sp = use_snap
                ? &snap->procs[sm->proc_begin + (uint32_t)pi] : NULL;
            (void)ensure_proc_id_at_ex(st, pe, base_proc_id + ord, sp);
            ord++;
        }
    }
}

static void bind_module_owned_procs(rxvm_jit_auto_state *st,
                                    module *m,
                                    uint32_t base_proc_id) {
    bind_module_owned_procs_snap(st, m, base_proc_id, NULL, NULL);
}

typedef struct aot_cpool_memo_entry {
    const void *pool_identity;
    const unsigned char *pool;
    size_t pool_size;
    unsigned char is_native;
    uint32_t entry_count;
    size_t *entry_offs;
    uint64_t pool_hash_lo;
    uint64_t pool_hash_hi;
} aot_cpool_memo_entry;

typedef struct aot_cpool_memo_table {
    aot_cpool_memo_entry *entries;
    size_t count;
    size_t capacity;
    uint64_t cpool_scans;
    uint64_t modules_digested;
} aot_cpool_memo_table;

static void aot_cpool_memo_clear(aot_cpool_memo_table *memo) {
    if (!memo) return;
    for (size_t i = 0u; i < memo->count; ++i) {
        free(memo->entries[i].entry_offs);
    }
    free(memo->entries);
    memo->entries = NULL;
    memo->count = 0u;
    memo->capacity = 0u;
}

static const aot_cpool_memo_entry *aot_cpool_memo_get(aot_cpool_memo_table *memo,
                                                      const module *m) {
    if (!memo || !m || !m->segment.const_pool || m->segment.const_size == 0u) {
        return NULL;
    }
    const void *pool_identity = (m->file && m->file->shared_constant_pool)
        ? (const void *)m->file->shared_constant_pool
        : (const void *)m->segment.const_pool;
    const unsigned char *pool = m->segment.const_pool;
    size_t pool_size = m->segment.const_size;
    unsigned char is_native = m->native ? 1u : 0u;

    for (size_t i = 0u; i < memo->count; ++i) {
        const aot_cpool_memo_entry *e = &memo->entries[i];
        if (e->pool_identity == pool_identity &&
            e->pool == pool &&
            e->pool_size == pool_size &&
            e->is_native == is_native) {
            return e;
        }
    }

    if (memo->count == memo->capacity) {
        size_t ncap = memo->capacity ? (memo->capacity * 2u) : 8u;
        aot_cpool_memo_entry *nent = (aot_cpool_memo_entry *)realloc(
            memo->entries, ncap * sizeof(*nent));
        if (!nent) return NULL;
        memo->entries = nent;
        memo->capacity = ncap;
    }

    uint32_t entry_count = 0u;
    size_t *entry_offs = collect_cpool_entry_offsets(pool, pool_size, &entry_count);
    uint64_t plo = UINT64_C(0x9e3779b97f4a7c15);
    uint64_t phi = UINT64_C(0xbf58476d1ce4e5b9);
    if (entry_count > 0u && entry_offs) {
        aot_hash_const_pool(&plo, &phi, pool, pool_size, m->native, entry_offs, entry_count);
    }
    memo->cpool_scans++;

    aot_cpool_memo_entry *slot = &memo->entries[memo->count++];
    slot->pool_identity = pool_identity;
    slot->pool = pool;
    slot->pool_size = pool_size;
    slot->is_native = is_native;
    slot->entry_count = entry_count;
    slot->entry_offs = entry_offs;
    slot->pool_hash_lo = plo;
    slot->pool_hash_hi = phi;
    return slot;
}

static void compute_module_digest_memo(const module *m,
                                       aot_cpool_memo_table *memo,
                                       uint64_t *out_lo,
                                       uint64_t *out_hi,
                                       uint32_t *out_owned_procs) {
    uint64_t lo = UINT64_C(0xcbf29ce484222325);
    uint64_t hi = UINT64_C(0x84222325cbf29ce4);
    uint32_t owned = 0u;
    aot_cpool_memo_table local_memo = {0};
    aot_cpool_memo_table *active_memo = memo ? memo : &local_memo;
    if (!m) {
        *out_lo = 0u;
        *out_hi = 0u;
        if (out_owned_procs) *out_owned_procs = 0u;
        return;
    }
    active_memo->modules_digested++;
    const aot_cpool_memo_entry *ce = aot_cpool_memo_get(active_memo, m);
    const size_t *entry_offs = ce ? ce->entry_offs : NULL;
    uint32_t entry_count = ce ? ce->entry_count : 0u;

    aot_hash_u64(&lo, &hi, (uint64_t)m->native);
    aot_hash_u64(&lo, &hi, (uint64_t)m->segment.globals);
    aot_hash_u64(&lo, &hi, (uint64_t)m->segment.inst_size);
    aot_hash_u64(&lo, &hi, (uint64_t)entry_count);
    if (m->segment.binary && m->segment.inst_size > 0u) {
        const bin_code *code = m->segment.binary;
        size_t pc = 0u;
        while (pc < m->segment.inst_size) {
            unsigned int op = (unsigned int)code[pc].instruction.opcode;
            size_t nops = (size_t)code[pc].instruction.no_ops;
            const char *fmt = (op < OP_MAX_INSTRUCTIONS && g_op_info[op].fmt)
                ? g_op_info[op].fmt : "";
            aot_hash_u64(&lo, &hi, (uint64_t)op);
            aot_hash_u64(&lo, &hi, (uint64_t)nops);
            if (nops >= m->segment.inst_size - pc) break;
            for (size_t k = 0u; k < nops; ++k) {
                char fch = fmt[k];
                const bin_code *cell = &code[pc + 1u + k];
                if (fch == 'I') {
                    aot_hash_u64(&lo, &hi, (uint64_t)cell->iconst);
                } else if (fch == 'C') {
                    aot_hash_u64(&lo, &hi, (uint64_t)(unsigned char)cell->cconst);
                } else if (fch == 'S' || fch == 'B' || fch == 'D' || fch == 'F' || fch == 'P') {
                    if (rx_graph_operand_kind((int)op, (unsigned int)k) != RX_GRAPH_OPERAND_NONE) {
                        aot_hash_u64(&lo, &hi,
                                     (cell->index == SIZE_MAX) ? UINT64_MAX : (uint64_t)cell->index);
                    } else {
                        uint32_t ord = (cell->index == SIZE_MAX)
                            ? UINT32_MAX
                            : cpool_entry_ordinal(entry_offs, entry_count, cell->index);
                        aot_hash_u64(&lo, &hi, (uint64_t)ord);
                    }
                } else {
                    aot_hash_u64(&lo, &hi,
                                 (cell->index == SIZE_MAX) ? UINT64_MAX : (uint64_t)cell->index);
                }
            }
            pc += nops + 1u;
        }
    }
    if (ce && entry_count > 0u && entry_offs) {
        aot_hash_u64(&lo, &hi, ce->pool_hash_lo);
        aot_hash_u64(&lo, &hi, ce->pool_hash_hi);
    }
    if (!m->native && m->procedures) {
        for (size_t pi = 0; pi < m->procedure_count; ++pi) {
            const proc_runtime *pe = &m->procedures[pi];
            if (pe->frame_free_list == &pe->frame_free_list_head &&
                pe->binarySpace == &m->segment && pe->start != SIZE_MAX) {
                aot_hash_u64(&lo, &hi, (uint64_t)owned);
                aot_hash_u64(&lo, &hi, (uint64_t)(uint32_t)pe->locals);
                aot_hash_u64(&lo, &hi, (uint64_t)pe->start);
                aot_hash_u64(&lo, &hi, (uint64_t)pe->end);
                owned++;
            }
        }
    }
    aot_hash_u64(&lo, &hi, (uint64_t)owned);
    if (!memo) {
        aot_cpool_memo_clear(&local_memo);
    }
    *out_lo = lo;
    *out_hi = hi;
    if (out_owned_procs) *out_owned_procs = owned;
}

static void compute_module_digest(const module *m,
                                  uint64_t *out_lo,
                                  uint64_t *out_hi,
                                  uint32_t *out_owned_procs) {
    compute_module_digest_memo(m, NULL, out_lo, out_hi, out_owned_procs);
}

static int bind_registered_forge_packages(rxvm_jit_auto_state *st, rxvm_context *ctx);

static void maybe_compile_batch(rxvm_jit_auto_state *st, rxvm_context *ctx) {
    maybe_compile_batch_ex(st, ctx, 0);
}

static void maybe_compile_batch_ex(rxvm_jit_auto_state *st, rxvm_context *ctx, int force_sync) {
    if (__builtin_expect(AUTO_BG_HAS_DONE_ACQUIRE(st) != 0, 0)) {
        drain_bg_done(st);
    }
    st->next_epoch_heat = st->total_heat + st->epoch_quantum;
    if (st->session_failed || ctx->initialized_module_count != ctx->num_modules || ctx->link_dirty ||
        st->semantic_generation != ctx->semantic_generation || st->module_count != ctx->num_modules)
        return;

    if (force_sync) {
        wait_bg_idle(st);
    }
#ifdef RXVM_AUTO_POSIX_BG
    else if (st->async_enabled && st->bg_mutex_ready) {
        pthread_mutex_lock(&st->bg_mu);
        int busy = (st->bg_pending_job != NULL || st->bg_busy || st->bg_done_job != NULL);
        pthread_mutex_unlock(&st->bg_mu);
        if (busy) {
            st->next_epoch_heat = st->total_heat + 120000u;
            return;
        }
    }
#endif

    int has_hot = 0;
    for (uint32_t i = 0; i < st->proc_count; ++i) {
        if (proc_meets_compile_budget(st, &st->procs[i], 1)) {
            has_hot = 1;
            break;
        }
    }
    if (!has_hot) return;

    uint64_t t_wall0 = auto_now_ns();
    recompute_purity_closure(st);

    uint32_t min_callee_heat = (st->hot_threshold <= 64u) ? 1u : 64u;
    uint8_t *picked = (uint8_t *)calloc(RXVM_AUTO_MAX_PROCS, sizeof(uint8_t));
    auto_proc_slot **cands = (auto_proc_slot **)malloc(RXVM_AUTO_MAX_PROCS * sizeof(*cands));
    if (!picked || !cands) { free(picked); free(cands); return; }
    size_t n_cands = 0;
    for (uint32_t i = 0; i < st->proc_count; ++i) {
        if (proc_meets_compile_budget(st, &st->procs[i], 0)) {
            cands[n_cands++] = &st->procs[i];
        }
    }
    if (!n_cands) { free(picked); free(cands); return; }
    qsort(cands, n_cands, sizeof(cands[0]), cmp_cand_heat_desc);
    size_t total_hot_cands = n_cands;
    size_t max_primary = 160u;
    size_t max_with_callees = 224u;
    if (st->async_enabled && !force_sync && st->hot_threshold > 64u) {
        if (st->batches_compiled == 0u) {
            max_primary = 6u;
            max_with_callees = 12u;
        } else if (st->batches_compiled == 1u) {
            max_primary = 16u;
            max_with_callees = 24u;
        } else if (st->batches_compiled == 2u) {
            max_primary = 48u;
            max_with_callees = 64u;
        }
    }
    if (n_cands > max_primary) n_cands = max_primary;
    int truncated_micro_batch = (total_hot_cands > n_cands);
    for (size_t i = 0; i < n_cands; ++i) picked[cands[i]->proc_id] = 1;

    for (size_t i = 0; i < n_cands && n_cands < max_with_callees; ++i) {
        proc_runtime *p = cands[i]->proc;
        module *pmod = cands[i]->mod;
        if (!pmod || !pmod->segment.binary) continue;
        const bin_code *code = p->binarySpace->binary;
        for (size_t pc = p->start; pc < p->end && n_cands < max_with_callees; ) {
            unsigned op = code[pc].instruction.opcode;
            if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) break;
            size_t w = fmt_word_width(g_op_info[op].fmt);
            proc_runtime *cal = NULL;
            if (op == OP_CALL_FUNC) cal = auto_resolve_func_operand(pmod, pc + 1u);
            else if (op == OP_CALL_REG_FUNC || op == OP_CALL_REG_FUNC_REG ||
                     op == OP_CALL1_REG_FUNC_REG || op == OP_CALL2_REG_FUNC_REG_REG ||
                     op == OP_CALL3_REG_FUNC_REG_REG_REG || op == OP_CALL4_REG_FUNC_REG_REG_REG_REG) {
                cal = auto_resolve_func_operand(pmod, pc + 2u);
            }
            if (cal && cal->binarySpace && cal->end > cal->start && (cal->end - cal->start) <= 96u) {
                uint32_t cid = ensure_proc_id(st, cal);
                if (cid != UINT32_MAX && !picked[cid] &&
                    st->procs[cid].state == AUTO_PROC_ELIGIBLE &&
                    st->procs[cid].heat >= min_callee_heat) {
                    picked[cid] = 1;
                    cands[n_cands++] = &st->procs[cid];
                }
            }
            pc += w;
        }
    }

    auto_bg_job *job = (auto_bg_job *)calloc(1, sizeof(*job));
    if (!job) {
        free(picked);
        free(cands);
        return;
    }
    job->semantic_generation = st->semantic_generation;
    job->module_count = st->module_count;
    job->descs = (rxvm_auto_proc_desc *)calloc(n_cands, sizeof(*job->descs));
    job->arenas = (decoded_proc_arena *)calloc(n_cands, sizeof(*job->arenas));
    job->out_fns = (rxvm_auto_fn *)calloc(n_cands, sizeof(*job->out_fns));

    if (!job->descs || !job->arenas || !job->out_fns) {
        free_bg_job(job);
        free(picked);
        free(cands);
        return;
    }

    for (size_t i = 0; i < n_cands && job->valid_n < 256u; ++i) {
        uint32_t idx = job->valid_n;
        if (decode_procedure(st, cands[i], &job->descs[idx], &job->arenas[idx])) {
            uint32_t pid = cands[i]->proc_id;
            if (job->descs[idx].needs_warm_frame && !st->abi.warm_frames[pid]) {
                st->abi.warm_frames[pid] = (void **)g_empty_warm_frame_row;
            }
            job->descs[idx].warm_frame_row = st->abi.warm_frames[pid];
            job->proc_ids[idx] = pid;
            cands[i]->state = AUTO_PROC_COMPILING;
            job->valid_n++;
        }
    }
    free(picked);
    free(cands);

    if (job->valid_n == 0) {
        free_bg_job(job);
        return;
    }

    fill_auto_layout(&job->layout);
    memcpy(job->existing_entries_snap, st->abi.proc_entries, sizeof(job->existing_entries_snap));
    memcpy(job->existing_deopt_snap, st->compiled_has_deopt, sizeof(job->existing_deopt_snap));
    memcpy(job->callee_overrides_snap, st->proc_overrides_num, sizeof(job->callee_overrides_snap));
    job->batch = (rxvm_auto_batch){
        .layout = &job->layout,
        .callbacks = &g_auto_callbacks,
        .proc_count = job->valid_n,
        .procs = job->descs,
        .existing_entries = job->existing_entries_snap,
        .existing_has_deopt = job->existing_deopt_snap,
        .callee_overrides_num = job->callee_overrides_snap,
        .opt_level = st->opt_level,
        .dump_object_path = st->batches_compiled == 0 ? st->dump_object_path : NULL,
        .cache_dir = st->cache_dir,
        .out_cache_hit = NULL,
        .abort_flag = &st->bg_stop
    };

    if (!truncated_micro_batch && st->epoch_quantum < 2400000u) {
        st->epoch_quantum *= 2u;
        if (st->epoch_quantum > 2400000u) st->epoch_quantum = 2400000u;
    }
    st->next_epoch_heat = st->total_heat + (truncated_micro_batch ? 60000u : st->epoch_quantum);

#ifdef RXVM_AUTO_POSIX_BG
    if (st->async_enabled && st->bg_mutex_ready) {
        if (!st->bg_thread_started) {
            pthread_attr_t attr;
            pthread_attr_t *attrp = NULL;
            if (pthread_attr_init(&attr) == 0) {
                (void)pthread_attr_setstacksize(&attr, 8u * 1024u * 1024u);
                attrp = &attr;
            }
            if (pthread_create(&st->bg_thread, attrp, auto_bg_worker_main, st) == 0) {
                st->bg_thread_started = 1;
            }
            if (attrp) pthread_attr_destroy(&attr);
        }
        if (st->bg_thread_started) {
            pthread_mutex_lock(&st->bg_mu);
            st->bg_pending_job = job;
            pthread_cond_signal(&st->bg_cv_req);

            if (force_sync) {
                while ((st->bg_pending_job || st->bg_busy) && !st->bg_done_job) {
                    pthread_cond_wait(&st->bg_cv_done, &st->bg_mu);
                }
            }
            auto_bg_job *fast_done = st->bg_done_job;
            if (fast_done) {
                st->bg_done_job = NULL;
                __atomic_store_n(&st->bg_has_done, 0, __ATOMIC_RELEASE);
            }
            pthread_mutex_unlock(&st->bg_mu);
            if (fast_done) {
                install_completed_job(st, fast_done);
            } else {
                st->next_epoch_heat = st->total_heat + 60000u;
            }
            st->compile_ns += (auto_now_ns() - t_wall0);
            return;
        }
    }
#endif

    if (!st->orc_session && !st->session_failed) {
        st->orc_session = rxvm_jit_auto_session_create(&g_auto_callbacks);
        if (!st->orc_session) {
            st->session_failed = 1;
            if (st->stats_enabled >= 1) {
                const char *detail = rxvm_jit_auto_backend_load_error();
                if (detail && *detail) {
                    fprintf(stderr, "[rxvm_jit_auto] backend unavailable: %s\n", detail);
                }
            }
        }
    }
    int cache_hit = 0;
    job->batch.out_cache_hit = &cache_hit;
    uint64_t t_c0 = auto_now_ns();
    job->ok = st->orc_session
        ? rxvm_jit_auto_compile_batch(st->orc_session, &job->batch, job->out_fns)
        : 0;
    job->cache_hit = cache_hit;
    job->elapsed_ns = auto_now_ns() - t_c0;
    install_completed_job(st, job);
    st->compile_ns += (auto_now_ns() - t_wall0);
}

/* --- Public Entrypoints Called by rxvmintp.c --- */

rxvm_jit_auto_state *rxvm_jit_auto_create_ex(struct rxvm_context *ctx,
                                             volatile sig_atomic_t *pending,
                                             const rxvm_auto_vm_hooks *hooks,
                                             int aot_only) {
    if (!ctx || !pending || !hooks) return NULL;
    rxvm_jit_auto_state *st = NULL;
    if (try_claim_main_auto_state()) {
        st = &g_main_auto_state;
        st->is_static_instance = 1;
    } else {
        st = (rxvm_jit_auto_state *)calloc(1, sizeof(*st));
        if (!st) return NULL;
    }
    st->abi.pending = pending;
    st->abi.global_epoch = 1u;
    st->ctx = ctx;
    st->hooks = *hooks;
    g_loose_cmp_text = hooks->loose_cmp_text;
    st->semantic_generation = ctx->semantic_generation;
    st->module_count = ctx->num_modules;

    const char *memo_env = getenv("CREXX_RXVM_JIT_MEMO");
    st->memo_enabled = (!memo_env || !*memo_env || strcmp(memo_env, "0") != 0) ? 1 : 0;
    const char *st_env = getenv("CREXX_RXVM_JIT_AUTO_STATS");
    st->stats_enabled = (st_env && *st_env) ? atoi(st_env) : 0;

    if (aot_only) {
        st->session_failed = 1;
        st->hot_threshold = 450000u;
        st->epoch_quantum = 600000u;
        st->next_epoch_heat = 600000u;
        st->opt_level = 1;
        st->async_enabled = 0;
    } else {
        const char *th_env = getenv("CREXX_RXVM_JIT_HOT_THRESHOLD");
        long th = (th_env && *th_env) ? strtol(th_env, NULL, 10) : 450000L;
        if (th < 1L) th = 1L;
        st->hot_threshold = (uint32_t)th;

        const char *ep_env = getenv("CREXX_RXVM_JIT_AUTO_EPOCH");
        if (ep_env && *ep_env && atol(ep_env) > 0) {
            st->epoch_quantum = (uint32_t)atol(ep_env);
        } else if (st->hot_threshold <= 64u) {
            st->epoch_quantum = st->hot_threshold;
        } else {
            st->epoch_quantum = 600000u;
        }
        st->next_epoch_heat = st->epoch_quantum;

        const char *opt_env = getenv("CREXX_RXVM_JIT_AUTO_OPT");
        st->opt_level = (opt_env && *opt_env) ? atoi(opt_env) : 1;

        const char *async_env = getenv("CREXX_RXVM_JIT_ASYNC");
        st->async_enabled = (!async_env || !*async_env || strcmp(async_env, "0") != 0) ? 1 : 0;
        if (st->hot_threshold <= 64u && (!async_env || !*async_env)) {
            st->async_enabled = 0;
        }

        const char *cache_env = getenv("CREXX_RXVM_JIT_CACHE");
        if (cache_env && (strcmp(cache_env, "0") == 0 || strcmp(cache_env, "off") == 0)) {
            st->cache_dir = NULL;
        } else if (cache_env && *cache_env && strcmp(cache_env, "1") != 0) {
            snprintf(st->cache_dir_buf, sizeof(st->cache_dir_buf), "%s", cache_env);
            st->cache_dir = st->cache_dir_buf;
        } else {
#if defined(_WIN32) || defined(__EMSCRIPTEN__) || defined(__wasi__) || defined(CREXX_VM_SINGLE_THREADED)
            const char *tmp_base = getenv("TEMP");
            if (!tmp_base || !*tmp_base) tmp_base = getenv("TMP");
            if (!tmp_base || !*tmp_base) tmp_base = getenv("TMPDIR");
            if (!tmp_base || !*tmp_base) tmp_base = "/tmp";
            size_t tlen = strlen(tmp_base);
            while (tlen > 1 && (tmp_base[tlen - 1] == '/' || tmp_base[tlen - 1] == '\\')) tlen--;
            snprintf(st->cache_dir_buf, sizeof(st->cache_dir_buf),
                     "%.*s/crexx-rxvm-jit-cache", (int)tlen, tmp_base);
#else
            const char *tmp_base = getenv("TMPDIR");
            if (!tmp_base || !*tmp_base) tmp_base = "/tmp";
            size_t tlen = strlen(tmp_base);
            while (tlen > 1 && tmp_base[tlen - 1] == '/') tlen--;
            snprintf(st->cache_dir_buf, sizeof(st->cache_dir_buf),
                     "%.*s/crexx-rxvm-jit-cache-%lu", (int)tlen, tmp_base, (unsigned long)getuid());
#endif
            st->cache_dir = st->cache_dir_buf;
        }

        st->dump_object_path = getenv("CREXX_RXVM_JIT_AUTO_OBJECT");
        if (!st->dump_object_path || !*st->dump_object_path) {
            st->dump_object_path = getenv("CREXX_RXVM_JIT_GENERAL_OBJECT");
        }
    }

    st->work_scratch = value_f();
    st->omitted_zero_val = value_f();
    if (st->omitted_zero_val) {
        value_zero(st->omitted_zero_val);
    }
    st->abi.omitted_arg_cell = st->omitted_zero_val;

    int all_bound = bind_registered_forge_packages(st, ctx);
    if (ctx->snapshot_main_proc && ctx->forge_package_count == 1u) {
        const rxvm_forge_package_v1 *app = ctx->forge_packages[0];
        if (app && app->header && (app->header->flags & RXVM_FORGE_PKG_FLAG_STRIPPED) &&
            (!all_bound || st->aot_procs_loaded != app->header->compiled_proc_count)) {
            /* A compact anchor is data for diagnostics, never a fallback. */
            rxvm_jit_auto_destroy(st);
            return NULL;
        }
    }
    if (!all_bound) {
        for (size_t mj = 0; mj < ctx->num_modules; ++mj) {
            module *m = ctx->modules[mj];
            if (!m || m->native || !m->procedures) continue;
            for (size_t pi = 0; pi < m->procedure_count; ++pi) {
                proc_runtime *pe = &m->procedures[pi];
                if (pe->frame_free_list == &pe->frame_free_list_head) {
                    (void)ensure_proc_id(st, pe);
                }
            }
        }
    }

#ifdef RXVM_AUTO_POSIX_BG
    if (!aot_only) {
        if (pthread_mutex_init(&st->bg_mu, NULL) == 0) {
            if (pthread_cond_init(&st->bg_cv_req, NULL) == 0) {
                if (pthread_cond_init(&st->bg_cv_done, NULL) == 0) {
                    st->bg_mutex_ready = 1;
                } else {
                    pthread_cond_destroy(&st->bg_cv_req);
                    pthread_mutex_destroy(&st->bg_mu);
                }
            } else {
                pthread_mutex_destroy(&st->bg_mu);
            }
        }
    }
#endif
    return st;
}

rxvm_jit_auto_state *rxvm_jit_auto_create(struct rxvm_context *ctx,
                                          volatile sig_atomic_t *pending,
                                          const rxvm_auto_vm_hooks *hooks) {
    return rxvm_jit_auto_create_ex(ctx, pending, hooks, 0);
}

void rxvm_jit_auto_set_host_env(rxvm_jit_auto_state *st, void *host_env,
                                volatile sig_atomic_t *pending) {
    if (!st) return;
    st->host_env = host_env;
    if (pending) st->abi.pending = pending;
}

void rxvm_jit_auto_scan_active_frames(void *raw_st,
                                      void (*visit_frame)(struct stack_frame *frame, void *userdata),
                                      void *userdata) {
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)raw_st;
    if (!st || !visit_frame) return;
    for (uint32_t wi = 0; wi < st->wf_proc_count; ++wi) {
        uint32_t p = st->wf_procs[wi];
        uint32_t dp = st->abi.proc_depth[p];
        if (dp > 0 && st->abi.warm_frames[p] &&
            st->abi.warm_frames[p] != (void **)g_empty_warm_frame_row) {
            for (uint32_t k = 0; k < dp && k < RXVM_AUTO_MAX_DEPTH; ++k) {
                stack_frame *wf = (stack_frame *)st->abi.warm_frames[p][k];
                if (wf) visit_frame(wf, userdata);
            }
        }
    }
    for (stack_frame *af = st->root_caller_frame; af; af = af->parent) {
        visit_frame(af, userdata);
    }
}

int rxvm_jit_auto_links_are_mirrored(const void *raw_st) {
    const rxvm_jit_auto_state *st = (const rxvm_jit_auto_state *)raw_st;
    if (!st || st->has_unmirrored_aot_pkg != 0u) return 0;
    if (st->deopt_bottom != NULL || st->deopt_top != NULL ||
        st->pending_child != NULL) {
        return 0;
    }
    if (st->ctx) {
        for (unsigned char pk = 0u; pk < st->ctx->forge_package_count; ++pk) {
            const rxvm_forge_package_v1 *pkg =
                (const rxvm_forge_package_v1 *)st->ctx->forge_packages[pk];
            if (!pkg || !pkg->header) return 0;
            if (pkg->header->compiled_proc_count > 0u &&
                (pkg->header->flags & RXVM_FORGE_PKG_FLAG_WF_LINKS) == 0u) {
                return 0;
            }
        }
    }
    return 1;
}

void rxvm_jit_auto_set_aot_only(rxvm_jit_auto_state *st, int aot_only) {
    if (!st) return;
    st->session_failed = aot_only ? 1 : 0;
}

void rxvm_jit_auto_get_bind_stats(const rxvm_jit_auto_state *st,
                                  uint64_t *out_aot_procs,
                                  uint64_t *out_cpool_scans,
                                  uint64_t *out_modules_digested) {
    if (out_aot_procs) *out_aot_procs = st ? st->aot_procs_loaded : 0u;
    if (out_cpool_scans) *out_cpool_scans = st ? st->cpool_scans : 0u;
    if (out_modules_digested) *out_modules_digested = st ? st->modules_digested : 0u;
}

static const char *auto_proc_name_str(const auto_proc_slot *s) {
    if (!s || !s->proc || !s->proc->name) return "<unknown>";
    return s->proc->name;
}

void rxvm_jit_auto_destroy(rxvm_jit_auto_state *st) {
    if (!st) return;
#ifdef RXVM_AUTO_POSIX_BG
    if (st->bg_mutex_ready) {
        if (st->bg_thread_started) {
            pthread_mutex_lock(&st->bg_mu);
            __atomic_store_n(&st->bg_stop, 1, __ATOMIC_RELEASE);
            if (st->bg_pending_job) {
                free_bg_job(st->bg_pending_job);
                st->bg_pending_job = NULL;
            }
            pthread_cond_signal(&st->bg_cv_req);
            pthread_mutex_unlock(&st->bg_mu);
            pthread_join(st->bg_thread, NULL);
            st->bg_thread_started = 0;
        }
        if (st->bg_pending_job) {
            free_bg_job(st->bg_pending_job);
            st->bg_pending_job = NULL;
        }
        if (st->bg_done_job) {
            install_completed_job(st, st->bg_done_job);
            st->bg_done_job = NULL;
        }
    }
#endif

    uint64_t total_memo_probes = 0;
    uint64_t total_memo_hits = 0;
    uint64_t total_memo_disabled = 0;
    size_t total_memo_bytes = 0;
    if (st->stats_enabled >= 1) {
        for (uint32_t ai = 0; ai < st->active_pid_count; ++ai) {
            uint32_t p = st->active_pids[ai];
            if (st->abi.memo_tables[p]) {
                total_memo_probes += st->abi.memo_tables[p]->probes;
                total_memo_hits += st->abi.memo_tables[p]->hits;
                if (st->abi.memo_tables[p]->disabled) total_memo_disabled++;
                total_memo_bytes += sizeof(rxvm_auto_memo_table);
            }
        }
    }

    if (st->stats_enabled >= 1 &&
        (!st->session_failed || st->aot_procs_loaded || st->aot_packages_bound ||
         st->batches_compiled || st->root_calls_entered)) {
        fprintf(stderr,
                "[rxvm_jit_auto] aot_procs=%" PRIu64 " batches=%" PRIu64 " cache_hits=%" PRIu64
                " failed_batches=%" PRIu64
                " procs=%" PRIu64 " stall_ms=%.2f bg_compile_ms=%.2f root_calls=%" PRIu64
                " deopts=%" PRIu64 " cold_calls=%" PRIu64 " sync_cold=%" PRIu64
                " helpers=%" PRIu64 " memo_procs=%" PRIu64 " memo_hits=%" PRIu64
                " memo_probes=%" PRIu64 " memo_dis=%" PRIu64 " memo_kb=%.1f"
                " cpool_scans=%" PRIu64 " modules_digested=%" PRIu64 "\n",
                st->aot_procs_loaded, st->batches_compiled, st->cache_hits_total, st->batches_failed,
                st->procs_compiled, (double)st->compile_ns / 1e6, (double)st->bg_compile_ns / 1e6,
                st->root_calls_entered, st->deopts_total, st->cold_calls_total,
                st->sync_cold_calls_total, st->helper_calls_total,
                st->memo_procs_compiled, total_memo_hits, total_memo_probes,
                total_memo_disabled, (double)total_memo_bytes / 1024.0,
                st->cpool_scans, st->modules_digested);
    }
    if (st->stats_enabled >= 2) {
        static const char *const op_names[OP_MAX_INSTRUCTIONS] = {
#define X(name, opcode, format, flow, flags, description) [OP_##name] = #name,
#include "rxops.h"
#undef X
        };
        for (uint32_t ai = 0; ai < st->active_pid_count; ++ai) {
            uint32_t p = st->active_pids[ai];
            if (st->abi.memo_tables[p] && st->abi.memo_tables[p]->probes > 0) {
                fprintf(stderr, "  [memo_proc] hits=%-9" PRIu64 " probes=%-9" PRIu64 " dis=%u kind=%u %s\n",
                        st->abi.memo_tables[p]->hits, st->abi.memo_tables[p]->probes,
                        st->abi.memo_tables[p]->disabled, st->procs[p].eff_memo_kind,
                        auto_proc_name_str(&st->procs[p]));
            }
        }
        for (int pass = 0; pass < 8; ++pass) {
            uint64_t best = 0;
            unsigned best_op = 0;
            for (unsigned o = 0; o < OP_MAX_INSTRUCTIONS; ++o) {
                if (st->deopt_op_counts[o] > best) { best = st->deopt_op_counts[o]; best_op = o; }
            }
            if (!best) break;
            fprintf(stderr, "  [deopt_op] %-32s %" PRIu64 "\n",
                    op_names[best_op] ? op_names[best_op] : "?", best);
            st->deopt_op_counts[best_op] = 0;
        }
        for (int pass = 0; pass < 8; ++pass) {
            uint64_t best = 0;
            unsigned best_op = 0;
            for (unsigned o = 0; o < OP_MAX_INSTRUCTIONS; ++o) {
                if (st->helper_op_counts[o] > best) { best = st->helper_op_counts[o]; best_op = o; }
            }
            if (!best) break;
            fprintf(stderr, "  [helper_op] %-31s %" PRIu64 "\n",
                    op_names[best_op] ? op_names[best_op] : "?", best);
            st->helper_op_counts[best_op] = 0;
        }
        for (int pass = 0; pass < 8; ++pass) {
            uint32_t best = 0;
            uint32_t best_id = 0;
            for (uint32_t ai = 0; ai < st->active_pid_count; ++ai) {
                uint32_t i = st->active_pids[ai];
                if (st->procs[i].state == AUTO_PROC_REJECTED && st->procs[i].heat > best) {
                    best = st->procs[i].heat;
                    best_id = i;
                }
            }
            if (!best) break;
            uint16_t rr = st->procs[best_id].reject_reason;
            const char *rname = (rr < OP_MAX_INSTRUCTIONS && op_names[rr]) ? op_names[rr]
                              : (rr == 60001u) ? "SLOTS>512"
                              : (rr == 60002u) ? "SPAN>8192"
                              : (rr == 60003u) ? "REG>=NSLOTS"
                              : (rr == 60004u) ? "DEOPT_TRIPPED" : "META";
            fprintf(stderr, "  [rejected_proc] heat=%-8u reason=%-24s %s\n",
                    best, rname, auto_proc_name_str(&st->procs[best_id]));
            st->procs[best_id].heat = 0;
        }
        for (int pass = 0; pass < 8; ++pass) {
            uint64_t best = 0;
            uint32_t best_id = 0;
            for (uint32_t ai = 0; ai < st->active_pid_count; ++ai) {
                uint32_t i = st->active_pids[ai];
                if (st->proc_root_entries[i] > best) { best = st->proc_root_entries[i]; best_id = i; }
            }
            if (!best) break;
            fprintf(stderr, "  [root_entry] count=%-8" PRIu64 " %s\n", best, auto_proc_name_str(&st->procs[best_id]));
            st->proc_root_entries[best_id] = 0;
        }
        for (int pass = 0; pass < 8; ++pass) {
            uint64_t best = 0;
            uint32_t best_id = 0;
            for (uint32_t ai = 0; ai < st->active_pid_count; ++ai) {
                uint32_t i = st->active_pids[ai];
                if (st->proc_deopts[i] > best) { best = st->proc_deopts[i]; best_id = i; }
            }
            if (!best) break;
            fprintf(stderr, "  [proc_deopt] count=%-8" PRIu64 " %s\n", best, auto_proc_name_str(&st->procs[best_id]));
            st->proc_deopts[best_id] = 0;
        }
    }

    int had_deopts = (st->deopts_total != 0);
    int had_helpers = (st->helper_calls_total != 0);
    int had_jit = (!st->session_failed || st->batches_compiled != 0 || st->batches_failed != 0);

    for (uint32_t ai = 0; ai < st->active_pid_count; ++ai) {
        uint32_t p = st->active_pids[ai];
        free(st->procs[p].call_edges);
        free(st->owned_fixed_slots[p]);
        st->owned_fixed_slots[p] = NULL;
        if (st->abi.memo_tables[p]) {
            if (auto_is_static_memo_table(st->abi.memo_tables[p])) {
                if (st->abi.memo_tables[p]->probes != 0) {
                    memset(st->abi.memo_tables[p], 0, sizeof(*st->abi.memo_tables[p]));
                }
            } else {
                free(st->abi.memo_tables[p]);
            }
            st->abi.memo_tables[p] = NULL;
        }
        if (st->abi.warm_frames[p]) {
            if (st->abi.warm_frames[p] != (void **)g_empty_warm_frame_row) {
                for (uint32_t d = 0; d < RXVM_AUTO_MAX_DEPTH; ++d) {
                    stack_frame *wf = (stack_frame *)st->abi.warm_frames[p][d];
                    if (wf) {
                        st->abi.warm_frames[p][d] = NULL;
                        wf->parent = NULL;
                        wf->interrupt_table = NULL;
                        wf->interrupt_table_owned = 0;
                        st->hooks.free_frame_fn(wf);
                    }
                }
                free(st->abi.warm_frames[p]);
            }
            st->abi.warm_frames[p] = NULL;
        }
        if (st->is_static_instance) {
            memset(&st->procs[p], 0, sizeof(st->procs[p]));
            st->abi.proc_depth[p] = 0;
            st->abi.proc_entries[p] = NULL;
            st->abi.fixed_slots[p] = NULL;
            st->abi.proc_cpools[p] = NULL;
            st->compiled_has_deopt[p] = 0;
            st->proc_overrides_num[p] = 0;
            st->proc_deopts[p] = 0;
            st->proc_root_entries[p] = 0;
            st->wf_proc_seen[p] = 0;
        }
    }
    for (size_t c = 0; c < RXVM_AUTO_MAX_DEPTH; ++c) {
        if (st->cold_ret_scratch[c]) {
            value_free(st->cold_ret_scratch[c]);
            st->cold_ret_scratch[c] = NULL;
        }
    }
    if (st->work_scratch) {
        value_free(st->work_scratch);
        st->work_scratch = NULL;
    }
    if (st->omitted_zero_val) {
        value_free(st->omitted_zero_val);
        st->omitted_zero_val = NULL;
    }
    if (st->orc_session) {
        rxvm_jit_auto_session_destroy(st->orc_session);
        st->orc_session = NULL;
    }
#ifdef RXVM_AUTO_POSIX_BG
    if (st->bg_mutex_ready) {
        pthread_cond_destroy(&st->bg_cv_done);
        pthread_cond_destroy(&st->bg_cv_req);
        pthread_mutex_destroy(&st->bg_mu);
        st->bg_mutex_ready = 0;
    }
#endif
    if (st->is_static_instance) {
        for (uint32_t hi = 0; hi < st->active_hslot_count; ++hi) {
            st->proc_hash[st->active_hslots[hi]] = (auto_hash_entry){0};
        }
        memset(&st->abi, 0, offsetof(rxvm_auto_runtime_abi, proc_depth));
        st->abi.pending = NULL;
        st->abi.omitted_arg_cell = NULL;
        memset(st->abi.extra_args, 0, sizeof(st->abi.extra_args));
        st->ctx = NULL;
        st->host_env = NULL;
        memset(&st->hooks, 0, sizeof(st->hooks));
        st->session_failed = 0;
        st->semantic_generation = 0;
        st->module_count = 0;
        st->proc_count = 0;
        st->next_dyn_proc_id = 0;
        st->total_heat = 0;
        st->next_epoch_heat = 0;
        st->hot_threshold = 0;
        st->epoch_quantum = 0;
        st->opt_level = 0;
        st->async_enabled = 0;
        st->memo_enabled = 0;
        st->stats_enabled = 0;
        st->dump_object_path = NULL;
        st->cache_dir = NULL;
        st->cache_dir_buf[0] = '\0';
        st->root_caller_frame = NULL;
        st->mru_be_proc = NULL;
        st->mru_be_pid = 0;
        st->mru_dcall_proc = NULL;
        st->mru_dcall_pid = 0;
        st->cold_ret_depth = 0;
        st->ref_returned_in_run = 0;
        memset(&st->jit_num_ctx, 0, sizeof(st->jit_num_ctx));
        st->bg_thread_started = 0;
        st->bg_stop = 0;
        st->bg_busy = 0;
        st->bg_has_done = 0;
        st->bg_pending_job = NULL;
        st->bg_done_job = NULL;
        st->deopt_bottom = NULL;
        st->deopt_top = NULL;
        st->pending_child = NULL;
        st->deopt_leaf_pc = 0;
        st->deopt_oom = 0;
        st->deopt_num_count = 0;
        st->aot_procs_loaded = 0;
        st->aot_packages_bound = 0;
        st->cpool_scans = 0;
        st->modules_digested = 0;
        st->batches_compiled = 0;
        st->batches_failed = 0;
        st->cache_hits_total = 0;
        st->procs_compiled = 0;
        st->memo_procs_compiled = 0;
        st->compile_ns = 0;
        st->bg_compile_ns = 0;
        st->root_calls_entered = 0;
        st->deopts_total = 0;
        st->cold_calls_total = 0;
        st->sync_cold_calls_total = 0;
        st->helper_calls_total = 0;
        if (had_deopts) memset(st->deopt_op_counts, 0, sizeof(st->deopt_op_counts));
        if (had_helpers) memset(st->helper_op_counts, 0, sizeof(st->helper_op_counts));
        if (had_jit) memset(st->reject_op_counts, 0, sizeof(st->reject_op_counts));
        st->wf_proc_count = 0;
        st->is_static_instance = 0;
        st->static_memo_used = 0;
        st->active_pid_count = 0;
        st->active_hslot_count = 0;
        release_main_auto_state();
        return;
    }
    free(st);
}

static int validate_forge_package_for_host(const rxvm_forge_package_v1 *pkg,
                                           const rxvm_auto_layout *host_layout) {
    if (!pkg || !pkg->header) return 0;
    const rxvm_forge_package_header *hdr = pkg->header;
    if (hdr->magic != RXVM_FORGE_PACKAGE_MAGIC ||
        hdr->abi_version != RXVM_FORGE_ABI_VERSION ||
        memcmp(&hdr->layout, host_layout, sizeof(*host_layout)) != 0) {
        return 0;
    }
    if (hdr->module_count > 0u && !pkg->modules) return 0;
    if (hdr->compiled_proc_count > 0u && (!pkg->procs || !pkg->fns)) return 0;
    return 1;
}

static int bind_registered_forge_packages(rxvm_jit_auto_state *st, rxvm_context *ctx) {
    if (st) st->has_unmirrored_aot_pkg = 0u;
    if (!st || !ctx || ctx->forge_package_count == 0u || ctx->num_modules == 0u) return 0;

    rxvm_auto_layout host_layout;
    fill_auto_layout(&host_layout);

    uint8_t pkg_valid[16] = {0};
    uint8_t pkg_direct_bound[16] = {0};
    size_t unbound_pkg_modules = 0u;
    uint8_t *mod_bound = (uint8_t *)calloc(ctx->num_modules, sizeof(uint8_t));
    if (!mod_bound) return 0;

    /* Pass 1a: direct [mod_begin, mod_end) provenance binding for embedded forged packages
     * (standalone rxforge executables and rxvme pre-forged stdlib_pkgs). Binds fixed proc_ids
     * in O(M) without scanning or hashing bytecode or shared constant pools. */
    for (unsigned char pk = 0u; pk < ctx->forge_package_count; ++pk) {
        const rxvm_forge_package_v1 *pkg = (const rxvm_forge_package_v1 *)ctx->forge_packages[pk];
        if (!validate_forge_package_for_host(pkg, &host_layout)) continue;
        pkg_valid[pk] = 1u;
        st->aot_packages_bound++;
        const rxvm_forge_package_header *hdr = pkg->header;
        if (hdr->compiled_proc_count > 0u &&
            (hdr->flags & RXVM_FORGE_PKG_FLAG_WF_LINKS) == 0u) {
            st->has_unmirrored_aot_pkg = 1u;
        }
        if (hdr->module_count == 0u) {
            pkg_direct_bound[pk] = 1u;
            continue;
        }
        size_t mb = ctx->forge_package_mod_begin[pk];
        size_t me = ctx->forge_package_mod_end[pk];
        const rxvm_forge_snapshot_v1 *snap =
            ((hdr->flags & RXVM_FORGE_PKG_FLAG_HAS_SNAPSHOT) != 0u &&
             pkg->snapshot && pkg->snapshot->module_count == hdr->module_count &&
             pkg->snapshot->modules)
                ? pkg->snapshot : NULL;
        if (me > mb && me <= ctx->num_modules &&
            (me - mb) == (size_t)hdr->module_count) {
            int range_ok = 1;
            for (uint32_t mi = 0u; mi < hdr->module_count; ++mi) {
                size_t mj = mb + (size_t)mi;
                if (mod_bound[mj] ||
                    (!snap && count_module_owned_procs(ctx->modules[mj]) != pkg->modules[mi].owned_proc_count)) {
                    range_ok = 0;
                    break;
                }
            }
            if (range_ok) {
                for (uint32_t mi = 0u; mi < hdr->module_count; ++mi) {
                    size_t mj = mb + (size_t)mi;
                    bind_module_owned_procs_snap(st, ctx->modules[mj], pkg->modules[mi].base_proc_id,
                                                 snap, snap ? &snap->modules[mi] : NULL);
                    mod_bound[mj] = 1u;
                }
                pkg_direct_bound[pk] = 1u;
                continue;
            }
        }
        unbound_pkg_modules += (size_t)hdr->module_count;
    }

    /* Pass 1b: fallback matching for externally registered packages without load-range provenance.
     * Pre-filters unbound modules by cheap owned_proc_count metadata before lazy digesting and
     * memoizes shared constant-pool offsets/digests so each shared pool is scanned at most once. */
    if (unbound_pkg_modules > 0u) {
        uint64_t *mod_lo = (uint64_t *)calloc(ctx->num_modules, sizeof(uint64_t));
        uint64_t *mod_hi = (uint64_t *)calloc(ctx->num_modules, sizeof(uint64_t));
        uint32_t *mod_owned = (uint32_t *)calloc(ctx->num_modules, sizeof(uint32_t));
        uint8_t *mod_digested = (uint8_t *)calloc(ctx->num_modules, sizeof(uint8_t));
        if (mod_lo && mod_hi && mod_owned && mod_digested) {
            aot_cpool_memo_table memo = {0};
            for (size_t mj = 0u; mj < ctx->num_modules; ++mj) {
                if (!mod_bound[mj]) {
                    mod_owned[mj] = count_module_owned_procs(ctx->modules[mj]);
                }
            }
            for (unsigned char pk = 0u; pk < ctx->forge_package_count; ++pk) {
                if (!pkg_valid[pk] || pkg_direct_bound[pk]) continue;
                const rxvm_forge_package_v1 *pkg =
                    (const rxvm_forge_package_v1 *)ctx->forge_packages[pk];
                const rxvm_forge_package_header *hdr = pkg->header;
                for (uint32_t mi = 0u; mi < hdr->module_count; ++mi) {
                    const rxvm_forge_module_meta *mm = &pkg->modules[mi];
                    for (size_t mj = 0u; mj < ctx->num_modules; ++mj) {
                        if (mod_bound[mj] || mod_owned[mj] != mm->owned_proc_count) continue;
                        if (!mod_digested[mj]) {
                            compute_module_digest_memo(ctx->modules[mj], &memo,
                                                       &mod_lo[mj], &mod_hi[mj], NULL);
                            mod_digested[mj] = 1u;
                        }
                        if (mod_lo[mj] == mm->module_hash_lo &&
                            mod_hi[mj] == mm->module_hash_hi) {
                            bind_module_owned_procs(st, ctx->modules[mj], mm->base_proc_id);
                            mod_bound[mj] = 1u;
                            break;
                        }
                    }
                }
            }
            st->cpool_scans += memo.cpool_scans;
            st->modules_digested += memo.modules_digested;
            aot_cpool_memo_clear(&memo);
        }
        free(mod_lo);
        free(mod_hi);
        free(mod_owned);
        free(mod_digested);
    }

    int all_bytecode_bound = 1;
    for (size_t mj = 0u; mj < ctx->num_modules; ++mj) {
        const module *m = ctx->modules[mj];
        if (m && !m->native && !mod_bound[mj]) {
            all_bytecode_bound = 0;
            break;
        }
    }
    free(mod_bound);

    /* Pass 2: bind precompiled native procedure entrypoints whose module slots matched cleanly. */
    for (unsigned char pk = 0u; pk < ctx->forge_package_count; ++pk) {
        if (!pkg_valid[pk]) continue;
        const rxvm_forge_package_v1 *pkg = (const rxvm_forge_package_v1 *)ctx->forge_packages[pk];
        const rxvm_forge_package_header *hdr = pkg->header;
        for (uint32_t i = 0; i < hdr->compiled_proc_count; ++i) {
            const rxvm_forge_proc_meta *pm = &pkg->procs[i];
            uint32_t pid = pm->proc_id;
            if (pid >= st->proc_count || !pkg->fns[i]) continue;
            auto_proc_slot *s = &st->procs[pid];
            if (!s->proc || !s->mod || s->proc->start != pm->start_pc ||
                (s->proc->end - s->proc->start) != pm->inst_len) {
                continue;
            }
            if (st->abi.proc_entries[pid] != NULL) continue;
            proc_runtime *proc = s->proc;
            module *mod = s->mod;
            if (pm->needs_warm_frame && !st->abi.warm_frames[pid]) {
                st->abi.warm_frames[pid] = (void **)g_empty_warm_frame_row;
            }
            if (pm->has_fixed_slots) {
                void **fptrs = (void **)calloc(s->nominal_slots, sizeof(void *));
                if (!fptrs) continue;
                for (uint32_t g = 0; g < (uint32_t)proc->binarySpace->globals; ++g) {
                    fptrs[(uint32_t)proc->locals + g] = mod->globals[g];
                }
                free(st->owned_fixed_slots[pid]);
                st->owned_fixed_slots[pid] = fptrs;
                st->abi.fixed_slots[pid] = (void *const *)fptrs;
            }
            st->abi.proc_cpools[pid] = mod->segment.const_pool;
            if (pm->memo_kind != AUTO_MEMO_NONE && st->memo_enabled && !st->abi.memo_tables[pid]) {
                if (st->is_static_instance && st->static_memo_used < RXVM_AUTO_STATIC_MEMO_CAP) {
                    st->abi.memo_tables[pid] = &g_static_memo_pool[st->static_memo_used++];
                    st->memo_procs_compiled++;
                } else {
                    st->abi.memo_tables[pid] = (rxvm_auto_memo_table *)calloc(1, sizeof(rxvm_auto_memo_table));
                    if (st->abi.memo_tables[pid]) st->memo_procs_compiled++;
                }
            }
            if (pm->overrides_num_ctx) st->proc_overrides_num[pid] = 1u;
            st->compiled_has_deopt[pid] = pm->has_explicit_deopt;
            st->abi.proc_entries[pid] = pkg->fns[i];
            s->state = AUTO_PROC_COMPILED;
            st->aot_procs_loaded++;
        }
    }
    return all_bytecode_bound;
}

static int aot_proc_has_loop(const rxvm_auto_proc_desc *d) {
    for (uint32_t k = 0; k < d->inst_count; ++k) {
        const rxvm_auto_inst *ins = &d->insts[k];
        rxvm_auto_op aop = (rxvm_auto_op)ins->op;
        if ((aop == AUTO_OP_JUMP || aop == AUTO_OP_BCTP || aop == AUTO_OP_BCF ||
             aop == AUTO_OP_UNLINKBR || aop == AUTO_OP_BRF || aop == AUTO_OP_BRT ||
             aop == AUTO_OP_BR_CMP_RR || aop == AUTO_OP_BR_CMP_RI ||
             aop == AUTO_OP_BR_FCMP_RR || aop == AUTO_OP_BR_DEC_RR ||
             aop == AUTO_OP_BRTPANDT || aop == AUTO_OP_BRTPT) &&
            ins->target0 <= k) {
            return 1;
        }
        if (aop == AUTO_OP_BRTF && (ins->target0 <= k || ins->target1 <= k)) {
            return 1;
        }
        if (aop == AUTO_OP_JUMP_TABLE && ins->aux < d->jump_table_count) {
            const rxvm_auto_jump_table *jt = &d->jump_tables[ins->aux];
            for (uint32_t m = 0; m < jt->count; ++m) {
                if (jt->target_insts[m] <= k) return 1;
            }
        }
    }
    return 0;
}

static int aot_inst_in_loop(const rxvm_auto_proc_desc *d, uint32_t call_idx) {
    for (uint32_t k = call_idx; k < d->inst_count; ++k) {
        const rxvm_auto_inst *ins = &d->insts[k];
        rxvm_auto_op aop = (rxvm_auto_op)ins->op;
        if ((aop == AUTO_OP_JUMP || aop == AUTO_OP_BCTP || aop == AUTO_OP_BCF ||
             aop == AUTO_OP_UNLINKBR || aop == AUTO_OP_BRF || aop == AUTO_OP_BRT ||
             aop == AUTO_OP_BR_CMP_RR || aop == AUTO_OP_BR_CMP_RI ||
             aop == AUTO_OP_BR_FCMP_RR || aop == AUTO_OP_BR_DEC_RR ||
             aop == AUTO_OP_BRTPANDT || aop == AUTO_OP_BRTPT) &&
            ins->target0 <= call_idx) {
            return 1;
        }
        if (aop == AUTO_OP_BRTF && (ins->target0 <= call_idx || ins->target1 <= call_idx)) {
            return 1;
        }
        if (aop == AUTO_OP_JUMP_TABLE && ins->aux < d->jump_table_count) {
            const rxvm_auto_jump_table *jt = &d->jump_tables[ins->aux];
            for (uint32_t m = 0; m < jt->count; ++m) {
                if (jt->target_insts[m] <= call_idx) return 1;
            }
        }
    }
    return 0;
}

static int aot_proc_metrics(const rxvm_auto_proc_desc *d,
                            uint32_t *out_helpers,
                            uint32_t *out_compute,
                            int *out_has_loop,
                            int *out_has_mkref) {
    uint32_t helper_ops = 0;
    uint32_t compute_ops = 0;
    uint32_t max_fwd = 0;
    int seen_exit_or_cond = 0;
    int has_loop = aot_proc_has_loop(d);
    int has_mkref = 0;

    for (uint32_t k = 0; k < d->inst_count; ++k) {
        const rxvm_auto_inst *ins = &d->insts[k];
        rxvm_auto_op aop = (rxvm_auto_op)ins->op;
        if (aop == AUTO_OP_NOP) continue;
        if (aop == AUTO_OP_DEOPT) {
            if (!seen_exit_or_cond && k >= max_fwd) {
                /* Unconditional entry-path deopt (e.g. direct call to native RXPA plugin). */
                return 0;
            }
            continue;
        }
        if (aop == AUTO_OP_VM_HELPER) {
            helper_ops++;
            if (ins->aux == OP_REFMAKE_REG_REG) has_mkref = 1;
            continue;
        }
        compute_ops++;
        if (aop == AUTO_OP_JUMP) {
            if (ins->target0 > max_fwd) max_fwd = ins->target0;
            else seen_exit_or_cond = 1;
        } else if (aop == AUTO_OP_BCTP || aop == AUTO_OP_BCF || aop == AUTO_OP_UNLINKBR ||
                   aop == AUTO_OP_BRF || aop == AUTO_OP_BRT || aop == AUTO_OP_BR_CMP_RR ||
                   aop == AUTO_OP_BR_CMP_RI || aop == AUTO_OP_BR_FCMP_RR ||
                   aop == AUTO_OP_BR_DEC_RR || aop == AUTO_OP_BRTPANDT || aop == AUTO_OP_BRTPT) {
            if (ins->target0 > max_fwd) max_fwd = ins->target0;
            seen_exit_or_cond = 1;
        } else if (aop == AUTO_OP_BRTF) {
            if (ins->target0 > max_fwd) max_fwd = ins->target0;
            if (ins->target1 > max_fwd) max_fwd = ins->target1;
            seen_exit_or_cond = 1;
        } else if (aop == AUTO_OP_JUMP_TABLE || aop == AUTO_OP_RET_VOID ||
                   aop == AUTO_OP_RET_INT || aop == AUTO_OP_RET_FLOAT ||
                   aop == AUTO_OP_RET_STR || aop == AUTO_OP_RET_REG) {
            seen_exit_or_cond = 1;
        }
    }

    if (out_helpers) *out_helpers = helper_ops;
    if (out_compute) *out_compute = compute_ops;
    if (out_has_loop) *out_has_loop = has_loop;
    if (out_has_mkref) *out_has_mkref = has_mkref;

    if (!has_loop && helper_ops >= 3u && helper_ops * 2u > compute_ops) return 0;
    if (has_loop && helper_ops >= 6u && helper_ops > compute_ops * 2u) return 0;
    return 1;
}

static void aot_compute_cycle_and_hot_flags(uint32_t cap,
                                            const uint8_t *reachable,
                                            const uint8_t *raw_loop,
                                            const uint32_t *edge_u,
                                            const uint32_t *edge_v,
                                            size_t edge_count,
                                            uint8_t *in_cycle,
                                            uint8_t *hot_reachable) {
    uint32_t *head = (uint32_t *)malloc(cap * sizeof(uint32_t));
    uint32_t *next_e = (uint32_t *)malloc((edge_count ? edge_count : 1u) * sizeof(uint32_t));
    uint32_t *idx_arr = (uint32_t *)calloc(cap, sizeof(uint32_t));
    uint32_t *low_arr = (uint32_t *)calloc(cap, sizeof(uint32_t));
    uint8_t *on_stk = (uint8_t *)calloc(cap, sizeof(uint8_t));
    uint32_t *stk = (uint32_t *)malloc(cap * sizeof(uint32_t));
    uint32_t *dfs_u = (uint32_t *)malloc(cap * sizeof(uint32_t));
    uint32_t *dfs_ei = (uint32_t *)malloc(cap * sizeof(uint32_t));
    if (!head || !next_e || !idx_arr || !low_arr || !on_stk || !stk || !dfs_u || !dfs_ei) {
        for (uint32_t i = 0; i < cap; ++i) hot_reachable[i] = reachable[i];
        free(head); free(next_e); free(idx_arr); free(low_arr);
        free(on_stk); free(stk); free(dfs_u); free(dfs_ei);
        return;
    }
    for (uint32_t i = 0; i < cap; ++i) head[i] = UINT32_MAX;
    for (size_t e = 0; e < edge_count; ++e) {
        uint32_t u = edge_u[e];
        uint32_t v = edge_v[e];
        if (u < cap && v < cap) {
            if (u == v) in_cycle[u] = 1u;
            next_e[e] = head[u];
            head[u] = (uint32_t)e;
        }
    }

    /* Iterative Tarjan SCC to detect mutual recursion cycles. */
    uint32_t cur_idx = 1u, stk_top = 0u;
    for (uint32_t start = 0; start < cap; ++start) {
        if (!reachable[start] || idx_arr[start] != 0u) continue;
        uint32_t d_top = 0u;
        idx_arr[start] = low_arr[start] = cur_idx++;
        stk[stk_top++] = start;
        on_stk[start] = 1u;
        dfs_u[d_top] = start;
        dfs_ei[d_top] = head[start];
        d_top++;

        while (d_top > 0u) {
            uint32_t u = dfs_u[d_top - 1u];
            uint32_t ei = dfs_ei[d_top - 1u];
            if (ei != UINT32_MAX) {
                dfs_ei[d_top - 1u] = next_e[ei];
                uint32_t v = edge_v[ei];
                if (!reachable[v]) continue;
                if (idx_arr[v] == 0u) {
                    idx_arr[v] = low_arr[v] = cur_idx++;
                    stk[stk_top++] = v;
                    on_stk[v] = 1u;
                    dfs_u[d_top] = v;
                    dfs_ei[d_top] = head[v];
                    d_top++;
                } else if (on_stk[v] && idx_arr[v] < low_arr[u]) {
                    low_arr[u] = idx_arr[v];
                }
            } else {
                d_top--;
                if (d_top > 0u) {
                    uint32_t p = dfs_u[d_top - 1u];
                    if (low_arr[u] < low_arr[p]) low_arr[p] = low_arr[u];
                }
                if (low_arr[u] == idx_arr[u]) {
                    uint32_t scc_sz = 0u;
                    uint32_t scc_start = stk_top;
                    for (;;) {
                        uint32_t w = stk[--stk_top];
                        on_stk[w] = 0u;
                        scc_sz++;
                        if (w == u) break;
                    }
                    if (scc_sz > 1u) {
                        for (uint32_t k = stk_top; k < scc_start; ++k) {
                            in_cycle[stk[k]] = 1u;
                        }
                    }
                }
            }
        }
    }

    /* Seed BFS from every reachable procedure with a bytecode loop or call-graph cycle. */
    uint32_t q_head = 0u, q_tail = 0u;
    for (uint32_t i = 0; i < cap; ++i) {
        if (reachable[i] && (raw_loop[i] || in_cycle[i])) {
            hot_reachable[i] = 1u;
            stk[q_tail++] = i;
        }
    }
    if (q_tail == 0u) {
        /* Standalone straight-line micro-image with zero loops/recursion anywhere. */
        for (uint32_t i = 0; i < cap; ++i) hot_reachable[i] = reachable[i];
    } else {
        while (q_head < q_tail) {
            uint32_t u = stk[q_head++];
            for (uint32_t ei = head[u]; ei != UINT32_MAX; ei = next_e[ei]) {
                uint32_t v = edge_v[ei];
                if (v < cap && reachable[v] && !hot_reachable[v]) {
                    hot_reachable[v] = 1u;
                    stk[q_tail++] = v;
                }
            }
        }
    }

    free(head); free(next_e); free(idx_arr); free(low_arr);
    free(on_stk); free(stk); free(dfs_u); free(dfs_ei);
}

uint32_t rxvm_forge_canonical_stdlib_base(const char *pkg_stem) {
    if (!pkg_stem || !*pkg_stem) return 0u;
    if (strcmp(pkg_stem, "library") == 0)         return RXVM_FORGE_PKG_LIBRARY_BASE;
    if (strcmp(pkg_stem, "classlib") == 0)        return RXVM_FORGE_PKG_CLASSLIB_BASE;
    if (strcmp(pkg_stem, "classlib_native") == 0) return RXVM_FORGE_PKG_CLASSLIB_NAT_BASE;
    if (strcmp(pkg_stem, "rxfnsc") == 0)          return RXVM_FORGE_PKG_RXFNSC_BASE;
    if (strcmp(pkg_stem, "rxfnsg") == 0)          return RXVM_FORGE_PKG_RXFNSG_BASE;
    if (strcmp(pkg_stem, "rxfnsl") == 0)          return RXVM_FORGE_PKG_RXFNSL_BASE;
    if (strcmp(pkg_stem, "rexxscript") == 0)      return RXVM_FORGE_PKG_REXXSCRIPT_BASE;
    return 0u;
}

const char *rxvm_forge_canonical_stdlib_symbol(const char *pkg_stem) {
    if (!pkg_stem || !*pkg_stem) return NULL;
    if (strcmp(pkg_stem, "library") == 0)         return "rxforge_pkg_library";
    if (strcmp(pkg_stem, "classlib") == 0)        return "rxforge_pkg_classlib";
    if (strcmp(pkg_stem, "classlib_native") == 0) return "rxforge_pkg_classlib_native";
    if (strcmp(pkg_stem, "rxfnsc") == 0)          return "rxforge_pkg_rxfnsc";
    if (strcmp(pkg_stem, "rxfnsg") == 0)          return "rxforge_pkg_rxfnsg";
    if (strcmp(pkg_stem, "rxfnsl") == 0)          return "rxforge_pkg_rxfnsl";
    if (strcmp(pkg_stem, "rexxscript") == 0)      return "rxforge_pkg_rexxscript";
    return NULL;
}

typedef struct forge_snapshot_builder {
    uint8_t **owned_pools;
    const uint8_t **pool_ptrs;
    uint64_t *pool_sizes;
    uint32_t pool_count;
    uint32_t pool_cap;

    const RxGraph **graph_objs;
    uint8_t **graph_blobs;
    uint64_t *graph_sizes;
    uint32_t *graph_callable_begins;
    uint32_t *graph_callable_counts;
    uint32_t graph_count;
    uint32_t graph_cap;

    uint8_t *code_blob;
    size_t code_size;
    size_t code_cap;

    char *strings_blob;
    size_t strings_size;
    size_t strings_cap;

    rxvm_forge_snap_module *modules;
    uint32_t module_count;

    rxvm_forge_snap_proc *procs;
    uint32_t proc_count;
    uint32_t proc_cap;

    rxvm_forge_snap_global *globals;
    uint32_t global_count;
    uint32_t global_cap;

    rxvm_forge_snap_callable *callables;
    uint32_t callable_count;
    uint32_t callable_cap;

    uint32_t *native_sym_offs;
    uint32_t native_sym_count;
    uint32_t native_sym_cap;
} forge_snapshot_builder;

static void free_forge_snapshot_builder(forge_snapshot_builder *b) {
    if (!b) return;
    if (b->owned_pools) {
        for (uint32_t i = 0; i < b->pool_count; ++i) free(b->owned_pools[i]);
        free(b->owned_pools);
    }
    free((void *)b->pool_ptrs);
    free(b->pool_sizes);
    if (b->graph_blobs) {
        for (uint32_t i = 0; i < b->graph_count; ++i) free(b->graph_blobs[i]);
    }
    free((void *)b->graph_objs);
    free(b->graph_blobs);
    free(b->graph_sizes);
    free(b->graph_callable_begins);
    free(b->graph_callable_counts);
    free(b->code_blob);
    free(b->strings_blob);
    free(b->modules);
    free(b->procs);
    free(b->globals);
    free(b->callables);
    free(b->native_sym_offs);
    memset(b, 0, sizeof(*b));
}

static int snap_append_string(forge_snapshot_builder *b, const char *s, uint32_t *out_off) {
    if (!s || !*s) {
        *out_off = 0u;
        return 1;
    }
    size_t len = strlen(s) + 1u;
    if (b->strings_size + len > UINT32_MAX) return 0;
    if (b->strings_size + len > b->strings_cap) {
        size_t ncap = b->strings_cap ? b->strings_cap * 2u : 1024u;
        while (ncap < b->strings_size + len) ncap *= 2u;
        char *nb = (char *)realloc(b->strings_blob, ncap);
        if (!nb) return 0;
        b->strings_blob = nb;
        b->strings_cap = ncap;
    }
    uint32_t off = (uint32_t)b->strings_size;
    memcpy(b->strings_blob + off, s, len);
    b->strings_size += len;
    *out_off = off;
    return 1;
}

static int snap_intern_native_sym(forge_snapshot_builder *b, const char *sym, uint32_t *out_off) {
    if (!sym || !*sym) return 0;
    for (uint32_t i = 0; i < b->native_sym_count; ++i) {
        uint32_t off = b->native_sym_offs[i];
        if (strcmp(b->strings_blob + off, sym) == 0) {
            *out_off = off;
            return 1;
        }
    }
    uint32_t off = 0u;
    if (!snap_append_string(b, sym, &off)) return 0;
    if (b->native_sym_count == b->native_sym_cap) {
        uint32_t ncap = b->native_sym_cap ? b->native_sym_cap * 2u : 16u;
        uint32_t *na = (uint32_t *)realloc(b->native_sym_offs, ncap * sizeof(uint32_t));
        if (!na) return 0;
        b->native_sym_offs = na;
        b->native_sym_cap = ncap;
    }
    b->native_sym_offs[b->native_sym_count++] = off;
    *out_off = off;
    return 1;
}

static const char *snap_find_imported_proc_symbol(const module *m,
                                                  const proc_runtime *pe,
                                                  size_t cpool_off) {
    const unsigned char *cpool = m->segment.const_pool;
    size_t csz = m->segment.const_size;
    if (!cpool || !pe || !pe->definition) return NULL;
    if (pe->definition->exposed != SIZE_MAX &&
        pe->definition->exposed + offsetof(expose_proc_constant, index) < csz) {
        const chameleon_constant *ce = (const chameleon_constant *)(cpool + pe->definition->exposed);
        if (ce->type == EXPOSE_PROC_CONST) {
            const expose_proc_constant *ep = (const expose_proc_constant *)ce;
            if (ep->imported && ep->index[0]) return ep->index;
        }
    }
    int ix = m->expose_head;
    size_t guard = 0u;
    while (ix != -1 && guard++ <= csz / 8u + 1u) {
        if (ix < 0 || (size_t)ix + sizeof(chameleon_constant) > csz) break;
        const chameleon_constant *ce = (const chameleon_constant *)(cpool + (size_t)ix);
        if (ce->type == EXPOSE_PROC_CONST) {
            const expose_proc_constant *ep = (const expose_proc_constant *)ce;
            if (ep->imported && ep->procedure == cpool_off && ep->index[0]) {
                return ep->index;
            }
            ix = ep->next;
        } else if (ce->type == EXPOSE_REG_CONST) {
            ix = ((const expose_reg_constant *)ce)->next;
        } else {
            break;
        }
    }
    return NULL;
}

static const char *snap_find_native_exported_symbol(module *nmod, const proc_runtime *target) {
    if (!nmod || !nmod->native || !nmod->segment.const_pool || !target) return NULL;
    const unsigned char *cpool = nmod->segment.const_pool;
    size_t csz = nmod->segment.const_size;
    int ix = nmod->expose_head;
    size_t guard = 0u;
    while (ix != -1 && guard++ <= csz / 8u + 1u) {
        if (ix < 0 || (size_t)ix + sizeof(chameleon_constant) > csz) break;
        const chameleon_constant *ce = (const chameleon_constant *)(cpool + (size_t)ix);
        if (ce->type == EXPOSE_PROC_CONST) {
            const expose_proc_constant *ep = (const expose_proc_constant *)ce;
            if (!ep->imported && ep->index[0] &&
                rxvm_get_module_runtime_procedure(nmod, ep->procedure) == target) {
                return ep->index;
            }
            ix = ep->next;
        } else if (ce->type == EXPOSE_REG_CONST) {
            ix = ((const expose_reg_constant *)ce)->next;
        } else {
            break;
        }
    }
    return NULL;
}

/* Some guards need an operand, a specific payload, or interpreter-only
 * numeric and allocation semantics. Keep that original instruction.
 * Runtime-sized argument windows require a complete continuation. */
static int snap_inst_needs_bytecode(const rxvm_auto_proc_desc *d,
                                    const rxvm_auto_inst *ins) {
    switch (ins->op) {
        case AUTO_OP_VM_HELPER: case AUTO_OP_DEOPT:
        case AUTO_OP_ICHKRNG: case AUTO_OP_ASSERT_INIT:
        case AUTO_OP_DEC_UNARY: case AUTO_OP_DEC_RRR: case AUTO_OP_DEC_LIT:
        case AUTO_OP_BR_DEC_RR: case AUTO_OP_SETATTRS: case AUTO_OP_SETNUM:
        case AUTO_OP_LINKREF: case AUTO_OP_FTOI: case AUTO_OP_FMATH:
        case AUTO_OP_STRLEN:
            return 1;
        case AUTO_OP_JUMP_TABLE:
            return ins->aux >= d->jump_table_count || !d->jump_tables[ins->aux].is_int_switch;
        case AUTO_OP_ALU_RRR: case AUTO_OP_ALU_RRI: case AUTO_OP_ALU_RIR:
            return ins->subop == AUTO_ALU_DIV || ins->subop == AUTO_ALU_MOD ||
                   ins->subop == AUTO_ALU_SHL || ins->subop == AUTO_ALU_SHR ||
                   ins->subop == AUTO_ALU_USHR || ins->subop == AUTO_ALU_SEXT;
        default:
            return 0;
    }
}

/* The five high bits are reserved only inside compact native bodies.
 * Unconditional exits, polls and successful native calls use a raw PC. */
static uint32_t snap_guard_pc(const rxvm_auto_inst *ins, uint32_t anchor) {
    switch (ins->op) {
        case AUTO_OP_ALU_RRR: case AUTO_OP_ALU_RRI: case AUTO_OP_ALU_RIR:
            if (ins->subop != AUTO_ALU_ADD && ins->subop != AUTO_ALU_SUB &&
                ins->subop != AUTO_ALU_MUL) return anchor;
            return RXVM_AUTO_FAULT_PC(RXSIGNAL_OVERFLOW_UNDERFLOW, anchor);
        case AUTO_OP_BCTP: case AUTO_OP_BCF: case AUTO_OP_INC_IMM:
            return RXVM_AUTO_FAULT_PC(RXSIGNAL_OVERFLOW_UNDERFLOW, anchor);
        case AUTO_OP_MINLINKATTR1: case AUTO_OP_MINLINKATTR1_IMM: case AUTO_OP_MINATTRS:
        case AUTO_OP_LINKATTR1: case AUTO_OP_ISETATTR1: case AUTO_OP_IGETATTR1:
        case AUTO_OP_IGETUNLINK: case AUTO_OP_ISETUNLINK: case AUTO_OP_ISETUNLINK2:
        case AUTO_OP_ILOADSETUNLINK2: case AUTO_OP_FGETATTR1: case AUTO_OP_FSETATTR1:
        case AUTO_OP_BGET: case AUTO_OP_BGET_CONST: case AUTO_OP_BSET:
        case AUTO_OP_BGETF: case AUTO_OP_BGETF_CONST: case AUTO_OP_BSETF:
        case AUTO_OP_PGETI: case AUTO_OP_PSETI: case AUTO_OP_PGETF: case AUTO_OP_PSETF:
            return RXVM_AUTO_FAULT_PC(RXSIGNAL_OUT_OF_RANGE, anchor);
        default:
            return anchor;
    }
}

static int snap_proc_has_jtable_op(const module *m, const proc_runtime *pe) {
    if (!m || !pe || !m->segment.binary || pe->start == SIZE_MAX ||
        pe->end <= pe->start || pe->end > m->segment.inst_size) {
        return 0;
    }
    const bin_code *code = m->segment.binary;
    for (size_t pc = pe->start; pc < pe->end; ) {
        unsigned op = code[pc].instruction.opcode;
        if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) return 1;
        if (auto_jtable_operand(op)) return 1;
        size_t w = fmt_word_width(g_op_info[op].fmt);
        if (!w || w > pe->end - pc || w - 1u != (size_t)code[pc].instruction.no_ops) return 1;
        pc += w;
    }
    return 0;
}

/* LLVM switches on the helper's returned VM address and polls backwards
 * edges at a VM address. Native instruction ordinals remain unchanged. */
static uint32_t snap_table_pc(uint32_t pc, size_t from, size_t to, const uint32_t *map) {
    return map ? map[pc - from] : (uint32_t)(to + (pc - from));
}

static void snap_relocate_table_pcs(decoded_proc_arena *arena, size_t from, size_t to,
                                    const uint32_t *map) {
    for (uint32_t j = 0u; j < arena->jt_count; ++j) {
        rxvm_auto_jump_table *jt = &arena->jtables[j];
        for (uint32_t k = 0u; k < jt->count; ++k)
            arena->jt_pcs[j][k] = snap_table_pc(arena->jt_pcs[j][k], from, to, map);
        if (!jt->is_int_switch) continue;
        jt->default_pc = snap_table_pc(jt->default_pc, from, to, map);
        for (uint32_t k = 0u; k < jt->case_count; ++k)
            arena->jt_case_pcs[j][k] = snap_table_pc(arena->jt_case_pcs[j][k], from, to, map);
    }
}

#include "rxvm_forge_pool.inc"

enum {
    FORGE_DYNAMIC_TARGET = 1u,
    FORGE_PROCEDURE_VALUE = 2u,
    FORGE_DECLARED_ROOT = 4u
};

typedef struct {
    uint32_t cap;
    const uint8_t *in_unit;
    uint8_t *reachable;
    uint8_t *indirect;
    uint32_t *queue;
    uint32_t count;
    int has_dynamic_call;
    int has_resuming_handler;
    int has_unknown_entry;
    int reads_metadata_pc;
    int has_task_target;
} forge_reachability;

/* Match interpreter startup: search the module's procedure chain in order.
 * The entry may be an imported alias or have a non-default AOT ordinal. */
static proc_runtime *forge_module_main(module *m) {
    if (!m || m->native || !m->segment.const_pool) return NULL;
    size_t size = m->segment.const_size;
    size_t visited = 0;
    for (int off = m->proc_head; off >= 0 && (size_t)off <= size &&
         size - (size_t)off >= offsetof(proc_constant, name) && visited++ < size / 8u; ) {
        const proc_constant *def = (const proc_constant *)(m->segment.const_pool + off);
        if (def->base.type != PROC_CONST || def->base.size_in_pool > size - (size_t)off) break;
        if (def->base.size_in_pool >= offsetof(proc_constant, name) + sizeof("main") &&
            memcmp(def->name, "main", sizeof("main")) == 0)
            return rxvm_get_module_runtime_procedure(m, (size_t)off);
        off = def->next;
    }
    return NULL;
}

static uint32_t forge_enqueue(forge_reachability *r, rxvm_jit_auto_state *st,
                              proc_runtime *target, uint8_t indirect_kind) {
    uint32_t id = ensure_proc_id(st, target);
    if (id >= r->cap || !r->in_unit[id]) return UINT32_MAX;
    r->indirect[id] |= indirect_kind;
    if (!r->reachable[id]) {
        r->reachable[id] = 1u;
        r->queue[r->count++] = id;
    }
    return id;
}

static void forge_enqueue_registry_targets(forge_reachability *r, rxvm_jit_auto_state *st,
                                           const rxvm_context *ctx) {
    for (size_t i = 0; i < ctx->num_interface_methods; ++i)
        forge_enqueue(r, st, ctx->interface_methods[i].method_proc, FORGE_DYNAMIC_TARGET);
    for (size_t i = 0; i < ctx->num_interface_factories; ++i) {
        forge_enqueue(r, st, ctx->interface_factories[i].factory_proc, FORGE_DYNAMIC_TARGET);
        /* invoke_runtime_factory_match enters run() with context->ext_proc set
         * (handler_state.jit_auto == NULL), so match_proc and its callees run
         * without installed AOT entries just like declared roots. */
        forge_enqueue(r, st, ctx->interface_factories[i].match_proc,
                      FORGE_DYNAMIC_TARGET | FORGE_DECLARED_ROOT);
    }
    for (size_t i = 0; i < ctx->graph_binding_count; ++i) {
        const rxvm_graph_binding *binding = ctx->graph_bindings[i];
        if (!binding) continue;
        for (size_t p = 0; p < binding->provider_count; ++p) {
            forge_enqueue(r, st, binding->provider_bindings[p].factory_target, FORGE_DYNAMIC_TARGET);
            forge_enqueue(r, st, binding->provider_bindings[p].match_target,
                          FORGE_DYNAMIC_TARGET | FORGE_DECLARED_ROOT);
        }
    }
}

/* A shared graph may be used in many procedures and modules. Enumerate its
 * concrete receiver types only once for each distinct reachable member ID. */
typedef struct {
    const rxvm_graph_binding *binding;
    uint8_t *members;
} forge_method_marks;

static int forge_compare_bindings(const void *left, const void *right) {
    uintptr_t a = (uintptr_t)((const forge_method_marks *)left)->binding;
    uintptr_t b = (uintptr_t)((const forge_method_marks *)right)->binding;
    return (a > b) - (a < b);
}

static int forge_enqueue_method(forge_reachability *r, rxvm_jit_auto_state *st,
                                const rxvm_context *ctx, forge_method_marks **marks,
                                const module *m, size_t member) {
    const rxvm_graph_binding *binding = m->graph_binding;
    if (!m->file || !m->file->graph_operands || !binding || !binding->graph) return 1;
    size_t members = rx_graph_member_count(binding->graph);
    if (member >= members) return 1;
    if (!*marks) {
        *marks = calloc(ctx->graph_binding_count, sizeof(**marks));
        if (!*marks) return 0;
        for (size_t i = 0; i < ctx->graph_binding_count; ++i)
            (*marks)[i].binding = ctx->graph_bindings[i];
        qsort(*marks, ctx->graph_binding_count, sizeof(**marks), forge_compare_bindings);
    }
    forge_method_marks key = {.binding = binding};
    forge_method_marks *row = bsearch(&key, *marks, ctx->graph_binding_count, sizeof(key),
                                      forge_compare_bindings);
    if (!row) return 0;
    if (!row->members) {
        row->members = calloc(members, sizeof(*row->members));
        if (!row->members) return 0;
    }
    if (row->members[member]) return 1;
    row->members[member] = 1u;
    size_t types = rx_graph_type_count(binding->graph);
    for (size_t i = 0; i < types; ++i) {
        RxCallableId call = rx_graph_dispatch(binding->graph, (RxGraphId)i, (RxMemberId)member);
        forge_enqueue(r, st, rxvm_bound_graph_callable(binding, call), FORGE_DYNAMIC_TARGET);
    }
    return 1;
}

/* These procedures can run without a CALL instruction in the application.
 * The RXBIN loader has validated and materialized each metadata field. */
static void forge_enqueue_declared_roots(forge_reachability *r, rxvm_jit_auto_state *st,
                                         module *m) {
    if (!m || m->native) return;
    size_t limit = m->segment.const_size;
    size_t visited = 0;
    for (int off = m->meta_head; off >= 0 && (size_t)off <= limit &&
         limit - (size_t)off >= sizeof(meta_entry) && visited++ < limit / sizeof(meta_entry); ) {
        const meta_entry *entry = (const meta_entry *)(m->segment.const_pool + off);
        if (entry->base.type == META_INITIALIZER && entry->base.size_in_pool >= sizeof(meta_initializer_constant)) {
            const meta_initializer_constant *init = (const meta_initializer_constant *)entry;
            forge_enqueue(r, st, rxvm_get_module_runtime_procedure(m, init->function), FORGE_DECLARED_ROOT);
        } else if (entry->base.type == META_TASK_TARGET && m->graph_binding &&
                   entry->base.size_in_pool >= sizeof(meta_task_target_constant)) {
            const meta_task_target_constant *task = (const meta_task_target_constant *)entry;
            if (task->binding > limit ||
                limit - task->binding < offsetof(string_constant, string) + RX_GRAPH_TASK_BINDING_SIZE) break;
            const string_constant *blob = (const string_constant *)(m->segment.const_pool + task->binding);
            if (blob->string_len == RX_GRAPH_TASK_BINDING_SIZE && !memcmp(blob->string, "RXTB", 4u)) {
                /* Sealed task plans contain the callable and, for methods or
                 * factories, an optional receiver factory or taskwork adapter. */
                const unsigned char *bytes = (const unsigned char *)blob->string;
                RxCallableId primary = auto_jt_u32(bytes + 8);
                uint32_t auxiliary = auto_jt_u32(bytes + 76);
                r->has_task_target = 1;
                forge_enqueue(r, st, rxvm_bound_graph_callable(m->graph_binding, primary), FORGE_DECLARED_ROOT);
                if (auxiliary)
                    forge_enqueue(r, st, rxvm_bound_graph_callable(m->graph_binding, auxiliary - 1u), FORGE_DECLARED_ROOT);
            }
        }
        off = entry->next;
    }
}

/* Retain executor worker channel-transport callables (resolved by symbol
 * outside the bytecode instruction stream in rxvmexecutor.c) as declared
 * interpreter roots whenever any META_TASK_TARGET ("RXTB") is present. */
static void forge_enqueue_task_support_roots(forge_reachability *r,
                                             rxvm_jit_auto_state *st,
                                             const rxvm_context *ctx) {
    static const char sfx_from_chan[] = ".§factory.from_channel";
    static const char sfx_to_chan[] = ".to_channel";
    const size_t len_from_chan = sizeof(sfx_from_chan) - 1u;
    const size_t len_to_chan = sizeof(sfx_to_chan) - 1u;
    if (!r || !r->has_task_target || !ctx) return;
    for (size_t bk = 0u; bk < ctx->graph_binding_count; ++bk) {
        const rxvm_graph_binding *gb = ctx->graph_bindings[bk];
        if (!gb || !gb->graph) continue;
        for (size_t cid = 0u; cid < gb->callable_count; ++cid) {
            RxGraphCallableView view;
            size_t slen;
            if (!rx_graph_callable(gb->graph, (RxCallableId)cid, &view) ||
                !view.symbol) continue;
            slen = strlen(view.symbol);
            if (strcmp(view.symbol, "concurrency.channelvalue_impl.§factory.from_encoded") == 0 ||
                strcmp(view.symbol, "concurrency.channelvalue_impl.encode") == 0 ||
                strcmp(view.symbol, "concurrency.taskcontext_impl.§factory.new") == 0 ||
                (slen > len_from_chan &&
                 memcmp(view.symbol + slen - len_from_chan, sfx_from_chan, len_from_chan) == 0) ||
                (slen > len_to_chan &&
                 memcmp(view.symbol + slen - len_to_chan, sfx_to_chan, len_to_chan) == 0)) {
                forge_enqueue(r, st, rxvm_bound_graph_callable(gb, (RxCallableId)cid),
                              FORGE_DECLARED_ROOT);
            }
        }
    }
}

/* One lazy analysis per caller, shared by argument, continuation and
 * interpreter-entry checks. Zero in the map denotes an unknown count.
 * Allocation failure also leaves all counts unknown. */
typedef struct {
    uint8_t *count_plus_one;
    int scanned;
} forge_call_counts;

typedef struct {
    uint8_t width_before;
    uint8_t entry;
} forge_boundary;

static uint8_t *forge_analyse_counts(const proc_runtime *p) {
    int locals = rxvm_owned_local_count(p);
    if (locals <= 0 || !p->binarySpace || !p->binarySpace->binary ||
        p->start >= p->end || p->end > UINT32_MAX ||
        p->end > p->binarySpace->inst_size) return NULL;
    const bin_code *code = p->binarySpace->binary;
    size_t len = p->end - p->start;
    forge_boundary *sites = calloc(len, sizeof(*sites));
    uint8_t *aliased = calloc((size_t)locals, 1u);
    uint8_t *counts = NULL;
    if (!sites || !aliased) goto done;

    /* A backward branch can bypass the load. Collect labels and table
     * destinations across the whole procedure before testing any call. */
    for (size_t pc = p->start; pc < p->end; ) {
        unsigned op = code[pc].instruction.opcode;
        if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) goto done;
        const char *fmt = g_op_info[op].fmt;
        size_t w = fmt_word_width(fmt);
        if (w > UINT8_MAX || w > p->end - pc) goto done;
        if (pc + w < p->end) sites[pc + w - p->start].width_before = (uint8_t)w;
        for (size_t i = 0; fmt[i]; ++i) {
            size_t reg = code[pc + 1u + i].index;
            if (fmt[i] == 'L' && reg >= p->start && reg < p->end)
                sites[reg - p->start].entry = 1u;
            /* An intervening write through another name could change
             * the count even when it is absent from the operands. */
            if (fmt[i] == 'R' && reg < (size_t)locals &&
                (op == OP_LINK_REG_REG || op == OP_LOAD_REG_REG || op == OP_REFMAKE_REG_REG ||
                 op == OP_REFLINK_REG_REG || op == OP_LINKPARENT_REG_REG ||
                 op == OP_LINKARG_REG_INT || op == OP_LINKARG_REG_REG_INT ||
                 op == OP_ATTRLINK_REG_REG_REG || op == OP_ATTRLINK_REG_REG_INT))
                aliased[reg] = 1u;
        }
        size_t table = auto_jtable_operand(op);
        if (table) {
            size_t off = code[pc + table].index;
            const string_constant *tbl = snap_binary_record(p->binarySpace->const_pool,
                                                             p->binarySpace->const_size, off);
            if (!tbl) goto done;
            uint32_t *targets = NULL, n = 0;
            if (!collect_jtable_targets(tbl, p->binarySpace->inst_size, (uint32_t)p->start,
                                        (uint32_t)p->end, (uint32_t)(pc + w), &targets, &n)) goto done;
            for (uint32_t j = 0; j < n; ++j) sites[targets[j] - p->start].entry = 1u;
            free(targets);
        }
        pc += w;
    }
    counts = calloc(len, 1u);
    if (!counts) goto done;
    /* CALL is itself a barrier, so backward walks never overlap. Reject
     * even reads of the count in the setup rather than inferring writes
     * from operand order. The load itself may be a branch destination. */
    size_t next;
    for (size_t pc = p->start; pc < p->end; pc = next) {
        unsigned call = code[pc].instruction.opcode;
        next = pc + fmt_word_width(g_op_info[call].fmt);
        if (call != OP_CALL_REG_FUNC_REG) continue;
        size_t reg = code[pc + 3u].index;
        if (reg >= (size_t)locals) continue;
        size_t pos = pc - p->start;
        while (pos && !sites[pos].entry) {
            pos -= sites[pos].width_before;
            const bin_code *ins = code + p->start + pos;
            unsigned op = ins->instruction.opcode;
            if (op == OP_LOAD_REG_INT && ins[1].index == reg) {
                int64_t k = ins[2].iconst;
                if (k >= 0 && k <= RXVM_AUTO_MAX_ARGS && (size_t)k < (size_t)locals - reg)
                    counts[pc - p->start] = (uint8_t)(k + 1);
                break;
            }
            const auto_opcode_info *info = &g_op_info[op];
            if (aliased[reg] || info->flow != FLOW_NEXT ||
                (info->flags & (FLG_OPT_BARRIER | FLG_IMPLICIT_REG_USE))) break;
            size_t i = 0;
            while (info->fmt[i] && !(info->fmt[i] == 'R' && ins[i + 1u].index == reg)) ++i;
            if (info->fmt[i]) break;
        }
    }
done:
    free(sites);
    free(aliased);
    return counts;
}

static int forge_count_at(forge_call_counts *facts, const proc_runtime *p, size_t pc) {
    if (!facts->scanned) {
        facts->scanned = 1;
        facts->count_plus_one = forge_analyse_counts(p);
    }
    if (!facts->count_plus_one || pc < p->start || pc >= p->end) return -1;
    return (int)facts->count_plus_one[pc - p->start] - 1;
}

/* A successful fallback needs its successor and return chain. The owned
 * window proof at the original CALL PC satisfies both the direct and native
 * count guards. A callee that can deopt still pins its callers separately. */
static int snap_needs_continuation(const rxvm_auto_proc_desc *d, const proc_runtime *proc,
                                   forge_call_counts *counts) {
    for (uint32_t i = 0; i < d->inst_count; ++i) {
        const rxvm_auto_inst *ins = &d->insts[i];
        if (ins->op == AUTO_OP_CALL_DYNAMIC) return 1;
        if ((ins->op == AUTO_OP_CALL_DIRECT || ins->op == AUTO_OP_CALL_NATIVE) &&
            (ins->subop == AUTO_CALL_COUNTED || ins->subop == AUTO_CALL_TYPED_COUNTED) &&
            forge_count_at(counts, proc, ins->pc) < 0) return 1;
        if (ins->op == AUTO_OP_VM_HELPER && ins->subop != AUTO_HELPER_SYNCHRONOUS) return 1;
        /* Table callbacks return a VM address. A native integer switch can compact. */
        if (ins->op == AUTO_OP_JUMP_TABLE && snap_inst_needs_bytecode(d, ins)) return 1;
    }
    return 0;
}

/* Return zero for an unavailable snapshot. A negative result means that
 * emission must stop: translated native PCs cannot use the original RXBIN. */
static int build_forge_closed_world_snapshot(struct rxvm_context *ctx,
                                             rxvm_jit_auto_state *st,
                                             size_t compile_mod_begin,
                                             size_t compile_mod_end,
                                             uint32_t target_kind,
                                             const unsigned char *rxbin_data,
                                             size_t rxbin_size,
                                             uint32_t extra_pkg_count,
                                             rxvm_auto_proc_desc *descs,
                                             decoded_proc_arena *arenas,
                                             uint32_t desc_count,
                                             const uint8_t *in_cycle,
                                             const forge_reachability *reach,
                                             int strip_mode,
                                             forge_snapshot_builder *b,
                                             rxvm_forge_snapshot_v1 *out_snap) {
    memset(b, 0, sizeof(*b));
    memset(out_snap, 0, sizeof(*out_snap));
    if (!ctx || !st || target_kind != RXVM_FORGE_TARGET_NATIVE ||
        compile_mod_begin != 0u || compile_mod_end == 0u ||
        compile_mod_end > ctx->num_modules ||
        !rxbin_data || rxbin_size == 0u || extra_pkg_count != 0u) {
        return 0;
    }
    for (size_t mj = compile_mod_end; mj < ctx->num_modules; ++mj) {
        if (ctx->modules[mj] && !ctx->modules[mj]->native) {
            return 0;
        }
    }

    uint32_t mod_cnt = (uint32_t)compile_mod_end;
    b->strings_cap = 1024u;
    b->strings_blob = (char *)malloc(b->strings_cap);
    b->modules = (rxvm_forge_snap_module *)calloc(mod_cnt, sizeof(*b->modules));
    if (!b->strings_blob || !b->modules) {
        free_forge_snapshot_builder(b);
        return 0;
    }
    b->strings_blob[0] = '\0';
    b->strings_size = 1u;
    b->module_count = mod_cnt;

    uint32_t snap_flags = 0u;
    int has_dyn_call_op = reach->has_dynamic_call;
    int has_interrupt_or_sig_op = reach->has_resuming_handler;
    int has_provider_or_autoload = 0;
    if (ctx->num_interface_methods > 0u || ctx->num_interface_factories > 0u) {
        snap_flags |= RXVM_FORGE_SNAP_FLAG_HAS_OOP_OR_DYN;
    }
    int32_t main_mod_idx = -1;
    int32_t main_proc_idx = -1;

    int32_t *mod_graph_idx = (int32_t *)malloc(mod_cnt * sizeof(int32_t));
    if (!mod_graph_idx) {
        free_forge_snapshot_builder(b);
        return 0;
    }

    /* Pre-scan all modules for main(), metadata/graph flags, and deduplicated RxGraph pointers. */
    for (uint32_t mi = 0u; mi < mod_cnt; ++mi) {
        module *m = ctx->modules[mi];
        if (!m || m->native) {
            free(mod_graph_idx);
            free_forge_snapshot_builder(b);
            return 0;
        }
        mod_graph_idx[mi] = -1;
        const RxGraph *g = m->file ? m->file->semantic_graph : NULL;
        if (g) {
            int32_t gidx = -1;
            for (uint32_t gk = 0u; gk < b->graph_count; ++gk) {
                if (b->graph_objs[gk] == g) {
                    gidx = (int32_t)gk;
                    break;
                }
            }
            if (gidx < 0) {
                if (b->graph_count == b->graph_cap) {
                    uint32_t ncap = b->graph_cap ? b->graph_cap * 2u : 8u;
                    const RxGraph **no = (const RxGraph **)realloc((void *)b->graph_objs, ncap * sizeof(*no));
                    uint8_t **nb = (uint8_t **)realloc(b->graph_blobs, ncap * sizeof(*nb));
                    uint64_t *ns = (uint64_t *)realloc(b->graph_sizes, ncap * sizeof(*ns));
                    uint32_t *ncb = (uint32_t *)realloc(b->graph_callable_begins, ncap * sizeof(*ncb));
                    uint32_t *ncc = (uint32_t *)realloc(b->graph_callable_counts, ncap * sizeof(*ncc));
                    if (!no || !nb || !ns || !ncb || !ncc) {
                        if (no) b->graph_objs = no;
                        if (nb) b->graph_blobs = nb;
                        if (ns) b->graph_sizes = ns;
                        if (ncb) b->graph_callable_begins = ncb;
                        if (ncc) b->graph_callable_counts = ncc;
                        free(mod_graph_idx);
                        free_forge_snapshot_builder(b);
                        return 0;
                    }
                    b->graph_objs = no;
                    b->graph_blobs = nb;
                    b->graph_sizes = ns;
                    b->graph_callable_begins = ncb;
                    b->graph_callable_counts = ncc;
                    b->graph_cap = ncap;
                }
                uint32_t ngi = b->graph_count++;
                b->graph_objs[ngi] = g;
                b->graph_blobs[ngi] = NULL;
                b->graph_sizes[ngi] = 0u;
                b->graph_callable_begins[ngi] = 0u;
                b->graph_callable_counts[ngi] = 0u;
                gidx = (int32_t)ngi;
            }
            mod_graph_idx[mi] = gidx;
        }

        {
            int moff = m->meta_head;
            size_t visited = 0u;
            while (moff != -1 && visited++ <= m->segment.const_size / 8u + 1u) {
                if (moff < 0 || (size_t)moff + sizeof(meta_entry) > m->segment.const_size) break;
                const meta_entry *me = (const meta_entry *)(m->segment.const_pool + (size_t)moff);
                if (me->base.type == META_INITIALIZER) {
                    b->modules[mi].flags |= RXVM_FORGE_SNAP_MOD_FLAG_HAS_INITIALIZER;
                    snap_flags |= RXVM_FORGE_SNAP_FLAG_HAS_INITIALIZER;
                } else if (me->base.type == META_PROVIDER || me->base.type == META_AUTOLOAD) {
                    has_provider_or_autoload = 1;
                } else if (me->base.type == META_TASK_TARGET) {
                    snap_flags |= RXVM_FORGE_SNAP_FLAG_NEEDS_GRAPH_OBJ;
                } else if (me->base.type == META_INTERFACE ||
                           me->base.type == META_IMPLEMENTS ||
                           me->base.type == META_EXTENDS) {
                    snap_flags |= (RXVM_FORGE_SNAP_FLAG_HAS_OOP_OR_DYN |
                                   RXVM_FORGE_SNAP_FLAG_NEEDS_GRAPH_OBJ);
                }
                moff = me->next;
            }
        }

        if (m->segment.binary && m->segment.inst_size > 0u) {
            const bin_code *bc = m->segment.binary;
            size_t ipc = 0u;
            while (ipc < m->segment.inst_size) {
                unsigned bop = (unsigned)bc[ipc].instruction.opcode;
                size_t nops = (size_t)bc[ipc].instruction.no_ops;
                if (bop == OP_OBJTYPE_REG_STRING || bop == OP_OBJUNINIT_REG_STRING ||
                    bop == OP_ISTYPE_REG_REG_STRING || bop == OP_CHECKTYPE_REG_STRING) {
                    snap_flags |= RXVM_FORGE_SNAP_FLAG_NEEDS_GRAPH_OBJ;
                } else if (bop == OP_RESOLVEMETHOD_REG_REG_STRING ||
                           bop == OP_RESOLVEFACTORY_REG_STRING_REG) {
                    snap_flags |= (RXVM_FORGE_SNAP_FLAG_HAS_OOP_OR_DYN |
                                   RXVM_FORGE_SNAP_FLAG_NEEDS_GRAPH_OBJ);
                }
                if (nops >= m->segment.inst_size - ipc) break;
                ipc += nops + 1u;
            }
        }

        if (main_mod_idx < 0) {
            proc_runtime *entry = forge_module_main(m);
            if (entry && entry >= m->procedures && entry < m->procedures + m->procedure_count) {
                main_mod_idx = (int32_t)mi;
                main_proc_idx = (int32_t)(entry - m->procedures);
            }
        }
    }

    if (main_mod_idx < 0 || main_proc_idx < 0) {
        free(mod_graph_idx);
        free_forge_snapshot_builder(b);
        return 0;
    }

    for (uint32_t gi = 0u; gi < b->graph_count; ++gi) {
        const RxGraph *g = b->graph_objs[gi];
        for (size_t bk = 0u; bk < ctx->graph_binding_count; ++bk) {
            if (ctx->graph_bindings[bk] && ctx->graph_bindings[bk]->graph == g) {
                if (ctx->graph_bindings[bk]->factory_count > 0u) {
                    snap_flags |= (RXVM_FORGE_SNAP_FLAG_HAS_OOP_OR_DYN |
                                   RXVM_FORGE_SNAP_FLAG_NEEDS_GRAPH_OBJ);
                }
                break;
            }
        }
    }

    /* Serialize RXG8 semantic graph blobs ONLY when runtime opcodes/interfaces actually need RxGraph! */
    if ((snap_flags & (RXVM_FORGE_SNAP_FLAG_HAS_OOP_OR_DYN |
                       RXVM_FORGE_SNAP_FLAG_NEEDS_GRAPH_OBJ)) != 0u) {
        for (uint32_t gi = 0u; gi < b->graph_count; ++gi) {
            unsigned char *gbytes = NULL;
            size_t glen = 0u;
            if (!rx_graph_serialize(b->graph_objs[gi], &gbytes, &glen) || !gbytes || glen == 0u) {
                free(gbytes);
                free(mod_graph_idx);
                free_forge_snapshot_builder(b);
                return 0;
            }
            b->graph_blobs[gi] = gbytes;
            b->graph_sizes[gi] = (uint64_t)glen;
        }
    }

    uint32_t p_cap = st->proc_count ? st->proc_count : 1u;
    int32_t *desc_by_pid = NULL;
    uint8_t *must_retain_full = NULL;
    uint8_t *can_deopt_to_caller = NULL;
    uint8_t *may_omit_written_arg = NULL;
    /* METALOADEDPROCS can publish any procedure handle, and rxinvoke.invoke
     * can enter a target selected by runtime text. Only a reachable use needs
     * all interpreter continuations; native AOT and pool compaction still apply. */
    if (strip_mode && descs && arenas && !reach->has_unknown_entry && !reach->reads_metadata_pc) {
        desc_by_pid = (int32_t *)malloc(p_cap * sizeof(int32_t));
        must_retain_full = (uint8_t *)calloc(p_cap, sizeof(uint8_t));
        can_deopt_to_caller = (uint8_t *)calloc(p_cap, sizeof(uint8_t));
        may_omit_written_arg = (uint8_t *)calloc(p_cap, sizeof(uint8_t));
        if (!desc_by_pid || !must_retain_full || !can_deopt_to_caller || !may_omit_written_arg) {
            free(desc_by_pid);
            free(must_retain_full);
            free(can_deopt_to_caller);
            free(may_omit_written_arg);
            free(mod_graph_idx);
            free_forge_snapshot_builder(b);
            return 0;
        }
        for (uint32_t i = 0u; i < p_cap; ++i) desc_by_pid[i] = -1;
        for (uint32_t idx = 0u; idx < desc_count; ++idx) {
            if (descs[idx].proc_id < st->proc_count) {
                desc_by_pid[descs[idx].proc_id] = (int32_t)idx;
            }
        }

        uint8_t *init_reach = (uint8_t *)calloc(p_cap, sizeof(uint8_t));
        uint8_t *interp_frame = (uint8_t *)calloc(p_cap, sizeof(uint8_t));
        uint32_t *bfs_procs = (uint32_t *)malloc(p_cap * sizeof(uint32_t));
        forge_call_counts *counts = calloc(p_cap, sizeof(*counts));
        if (!counts || !init_reach || !interp_frame || !bfs_procs) {
            free(counts);
            free(init_reach);
            free(interp_frame);
            free(bfs_procs);
            free(desc_by_pid);
            free(must_retain_full);
            free(can_deopt_to_caller);
            free(may_omit_written_arg);
            free(mod_graph_idx);
            free_forge_snapshot_builder(b);
            return 0;
        }

        /* Step 1: Initialization and task entry cannot rely on installed AOT
         * entries. Follow only the declared roots and their callees. */
        uint32_t qh = 0u, qt = 0u;
        int init_dispatch = 0;
        for (uint32_t pid = 0; pid < reach->cap; ++pid) {
            if (reach->indirect[pid] & FORGE_DECLARED_ROOT) {
                init_reach[pid] = 1u;
                bfs_procs[qt++] = pid;
            }
        }
        while (qh < qt) {
            uint32_t ipid = bfs_procs[qh++];
            const proc_runtime *ipe = st->procs[ipid].proc;
            const module *imod = st->procs[ipid].mod;
            if (!ipe || !imod || !imod->segment.binary ||
                ipe->start == SIZE_MAX || ipe->end <= ipe->start ||
                ipe->end > imod->segment.inst_size) {
                continue;
            }
            const bin_code *icode = imod->segment.binary;
            for (size_t pc = ipe->start; pc < ipe->end; ) {
                unsigned op = icode[pc].instruction.opcode;
                if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) break;
                const char *fmt = g_op_info[op].fmt;
                size_t w = fmt_word_width(fmt);
                if (w == 0u || pc + w > ipe->end) break;
                if ((op == OP_DCALL_REG_REG_REG || op == OP_RESOLVEFACTORY_REG_STRING_REG) &&
                    !init_dispatch) {
                    init_dispatch = 1;
                    for (uint32_t id = 0; id < reach->cap; ++id) {
                        if (!init_reach[id] &&
                            (reach->indirect[id] & (FORGE_DYNAMIC_TARGET | FORGE_PROCEDURE_VALUE))) {
                            init_reach[id] = 1u;
                            bfs_procs[qt++] = id;
                        }
                    }
                }
                for (size_t fi = 0u; fmt[fi]; ++fi) {
                    if (fmt[fi] == 'P') {
                        proc_runtime *cal = auto_resolve_func_operand(imod, pc + 1u + fi);
                        if (cal) {
                            uint32_t cid = ensure_proc_id(st, cal);
                            if (cid < st->proc_count && !init_reach[cid]) {
                                init_reach[cid] = 1u;
                                bfs_procs[qt++] = cid;
                            }
                        }
                    }
                }
                pc += w;
            }
        }

        /* Mark procedures whose written formal args might be omitted at any call site. */
        if (has_dyn_call_op) {
            for (uint32_t pid = 0; pid < reach->cap; ++pid) {
                if ((reach->indirect[pid] & FORGE_DYNAMIC_TARGET) && desc_by_pid[pid] >= 0 &&
                    descs[desc_by_pid[pid]].min_written_args > 0u)
                    may_omit_written_arg[pid] = 1u;
            }
        }
        for (uint32_t idx = 0u; idx < desc_count; ++idx) {
            const rxvm_auto_proc_desc *d = &descs[idx];
            for (uint32_t k = 0u; k < d->inst_count; ++k) {
                const rxvm_auto_inst *ins = &d->insts[k];
                if (ins->op == AUTO_OP_CALL_DIRECT && ins->aux < st->proc_count &&
                    desc_by_pid[ins->aux] >= 0) {
                    uint32_t req = descs[desc_by_pid[ins->aux]].min_written_args;
                    if (!req) continue;
                    int64_t n = ins->subop == AUTO_CALL_FIXED ? ins->imm :
                        forge_count_at(&counts[d->proc_id], st->procs[d->proc_id].proc, ins->pc);
                    if (n < (int64_t)req) {
                        may_omit_written_arg[ins->aux] = 1u;
                    }
                }
            }
        }
        for (uint32_t mi = 0u; mi < mod_cnt; ++mi) {
            module *m = ctx->modules[mi];
            if (!m->procedures || !m->segment.binary) continue;
            for (uint32_t pi = 0u; pi < (uint32_t)m->procedure_count; ++pi) {
                proc_runtime *pe = &m->procedures[pi];
                if (pe->frame_free_list != &pe->frame_free_list_head ||
                    pe->binarySpace != &m->segment || pe->start == SIZE_MAX) {
                    continue;
                }
                uint32_t pid = ensure_proc_id(st, pe);
                int is_main_p = ((int32_t)mi == main_mod_idx && (int32_t)pi == main_proc_idx);
                if (pid < st->proc_count && desc_by_pid[pid] >= 0 &&
                    !is_main_p && !init_reach[pid]) {
                    continue;
                }
                const bin_code *code = m->segment.binary;
                for (size_t pc = pe->start; pc < pe->end; ) {
                    unsigned op = code[pc].instruction.opcode;
                    if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) break;
                    size_t w = fmt_word_width(g_op_info[op].fmt);
                    if (w == 0u || pc + w > pe->end) break;
                    proc_runtime *cal = NULL;
                    int var_arity = 0;
                    uint32_t fixed_arity = 0u;
                    if (op == OP_CALL_FUNC) {
                        cal = auto_resolve_func_operand(m, pc + 1u);
                        fixed_arity = 0u;
                    } else if (op == OP_CALL_REG_FUNC) {
                        cal = auto_resolve_func_operand(m, pc + 2u);
                        fixed_arity = 0u;
                    } else if (op == OP_CALL1_REG_FUNC_REG) {
                        cal = auto_resolve_func_operand(m, pc + 2u);
                        fixed_arity = 1u;
                    } else if (op == OP_CALL2_REG_FUNC_REG_REG) {
                        cal = auto_resolve_func_operand(m, pc + 2u);
                        fixed_arity = 2u;
                    } else if (op == OP_CALL3_REG_FUNC_REG_REG_REG) {
                        cal = auto_resolve_func_operand(m, pc + 2u);
                        fixed_arity = 3u;
                    } else if (op == OP_CALL4_REG_FUNC_REG_REG_REG_REG) {
                        cal = auto_resolve_func_operand(m, pc + 2u);
                        fixed_arity = 4u;
                    } else if (op == OP_CALL_REG_FUNC_REG) {
                        cal = auto_resolve_func_operand(m, pc + 2u);
                        int n = pid < p_cap ? forge_count_at(&counts[pid], pe, pc) : -1;
                        var_arity = n < 0;
                        if (!var_arity) fixed_arity = (uint32_t)n;
                    }
                    if (cal) {
                        uint32_t cid = ensure_proc_id(st, cal);
                        if (cid < st->proc_count && desc_by_pid[cid] >= 0) {
                            uint32_t req = descs[desc_by_pid[cid]].min_written_args;
                            if (req > 0u && (var_arity || fixed_arity < req)) {
                                may_omit_written_arg[cid] = 1u;
                            }
                        }
                    }
                    pc += w;
                }
            }
        }

        int any_fiber_op = 0;
        for (uint32_t pid = 0u; pid < st->proc_count; ++pid) {
            (void)max_formal_args_of(st, st->procs[pid].proc);
            if (st->procs[pid].uses_fiber_op) any_fiber_op = 1;
            if (desc_by_pid[pid] < 0) {
                must_retain_full[pid] = 1u;
                /* Fixed calls need no formal count during decoding. Prime
                 * the same lazy LINKARG fact as cb_call_cold before deciding
                 * which callers can lose their interpreter return PCs.
                 * Bit 0 (1u) marks direct AOT-stack deopt; bit 1 (2u) marks
                 * cross-frame rxfiber unwind that also crosses run_cold_frame. */
                if (st->procs[pid].uses_linkarg) can_deopt_to_caller[pid] |= 1u;
                if (st->procs[pid].uses_fiber_op) can_deopt_to_caller[pid] |= 3u;
            } else {
                const rxvm_auto_proc_desc *d = &descs[desc_by_pid[pid]];
                if (st->procs[pid].uses_fiber_op) {
                    must_retain_full[pid] = 1u;
                    can_deopt_to_caller[pid] |= 3u;
                }
                /* Keep raw and tagged PCs disjoint. Compaction only shrinks
                 * the module, so the original extent bounds relocated PCs. */
                if (d->has_explicit_deopt || (in_cycle && in_cycle[pid]) ||
                    may_omit_written_arg[pid] ||
                    snap_needs_continuation(d, st->procs[pid].proc, &counts[pid]) ||
                    st->procs[pid].mod->segment.inst_size > RXVM_AUTO_FAULT_PC_MASK) {
                    must_retain_full[pid] = 1u;
                    can_deopt_to_caller[pid] |= 1u;
                }
            }
        }
        /* Propagate upward callee-to-caller deopt-return closure:
         * AOT callers inherit both direct-deopt (1u) and fiber-unwind (2u),
         * while cold run_cold_frame boundaries propagate only fiber-unwind (2u). */
        for (;;) {
            int changed = 0;
            for (uint32_t pid = 0u; pid < st->proc_count; ++pid) {
                if (desc_by_pid[pid] >= 0) {
                    const rxvm_auto_proc_desc *d = &descs[desc_by_pid[pid]];
                    uint8_t want_mask = any_fiber_op ? 3u : 1u;
                    if ((can_deopt_to_caller[pid] & want_mask) == want_mask) continue;
                    for (uint32_t k = 0u; k < d->inst_count; ++k) {
                        const rxvm_auto_inst *ins = &d->insts[k];
                        if (ins->op == AUTO_OP_CALL_DIRECT ||
                            ins->op == AUTO_OP_CALL_DYNAMIC) {
                            uint8_t cbits = (ins->op == AUTO_OP_CALL_DYNAMIC ||
                                             ins->aux >= st->proc_count)
                                ? want_mask : can_deopt_to_caller[ins->aux];
                            uint8_t nbits = (uint8_t)(can_deopt_to_caller[pid] | cbits);
                            if (nbits != can_deopt_to_caller[pid]) {
                                can_deopt_to_caller[pid] = nbits;
                                must_retain_full[pid] = 1u;
                                changed = 1;
                                if ((nbits & want_mask) == want_mask) break;
                            }
                        }
                    }
                } else if (any_fiber_op && !(can_deopt_to_caller[pid] & 2u)) {
                    const proc_runtime *pe = st->procs[pid].proc;
                    const module *pmod = st->procs[pid].mod;
                    if (pe && pmod && pmod->segment.binary &&
                        pe->start != SIZE_MAX && pe->end > pe->start &&
                        pe->end <= pmod->segment.inst_size) {
                        const bin_code *pcode = pmod->segment.binary;
                        for (size_t pc = pe->start; pc < pe->end && !(can_deopt_to_caller[pid] & 2u); ) {
                            unsigned op = pcode[pc].instruction.opcode;
                            if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) break;
                            const char *fmt = g_op_info[op].fmt;
                            size_t w = fmt_word_width(fmt);
                            if (w == 0u || pc + w > pe->end) break;
                            if (op == OP_DCALL_REG_REG_REG) {
                                can_deopt_to_caller[pid] |= 3u;
                                changed = 1;
                                break;
                            }
                            for (size_t fi = 0u; fmt[fi]; ++fi) {
                                if (fmt[fi] == 'P') {
                                    proc_runtime *cal = auto_resolve_func_operand(pmod, pc + 1u + fi);
                                    uint32_t cid = cal ? ensure_proc_id(st, cal) : UINT32_MAX;
                                    if (cid >= st->proc_count || (can_deopt_to_caller[cid] & 2u)) {
                                        can_deopt_to_caller[pid] |= 3u;
                                        changed = 1;
                                        break;
                                    }
                                }
                            }
                            pc += w;
                        }
                    }
                }
            }
            if (!changed) break;
        }

        /* Forward interpreter-reachability closure: apply the initialization
         * set independently of the AOT caller continuation analysis. */
        for (uint32_t pid = 0; pid < st->proc_count; ++pid)
            if (init_reach[pid]) must_retain_full[pid] = 1u;

        /* Step 2: Seed all procedures that can run in an interpreter frame post-init. */
        qh = 0u;
        qt = 0u;
        #define SEED_INTERP_FRAME(pid_) do { \
            uint32_t spid_ = (pid_); \
            if (spid_ < st->proc_count && !interp_frame[spid_]) { \
                interp_frame[spid_] = 1u; \
                must_retain_full[spid_] = 1u; \
                bfs_procs[qt++] = spid_; \
            } \
        } while (0)

        if (main_mod_idx >= 0 && (uint32_t)main_mod_idx < mod_cnt) {
            module *mm = ctx->modules[main_mod_idx];
            if (mm->procedures && main_proc_idx >= 0 &&
                (uint32_t)main_proc_idx < (uint32_t)mm->procedure_count) {
                SEED_INTERP_FRAME(ensure_proc_id(st, &mm->procedures[main_proc_idx]));
            }
        }
        for (uint32_t pid = 0; pid < reach->cap; ++pid) {
            if (reach->reachable[pid] &&
                ((must_retain_full[pid] && !init_reach[pid]) ||
                 (reach->indirect[pid] & (FORGE_DYNAMIC_TARGET | FORGE_PROCEDURE_VALUE)))) {
                SEED_INTERP_FRAME(pid);
            }
        }
        while (qh < qt) {
            uint32_t upid = bfs_procs[qh++];
            const proc_runtime *upe = st->procs[upid].proc;
            const module *umod = st->procs[upid].mod;
            if (!upe || !umod || !umod->segment.binary ||
                upe->start == SIZE_MAX || upe->end <= upe->start ||
                upe->end > umod->segment.inst_size) {
                continue;
            }
            const bin_code *ucode = umod->segment.binary;
            for (size_t pc = upe->start; pc < upe->end; ) {
                unsigned op = ucode[pc].instruction.opcode;
                if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) break;
                const char *fmt = g_op_info[op].fmt;
                size_t w = fmt_word_width(fmt);
                if (w == 0u || pc + w > upe->end) break;
                for (size_t fi = 0u; fmt[fi]; ++fi) {
                    if (fmt[fi] == 'P') {
                        proc_runtime *cal = auto_resolve_func_operand(umod, pc + 1u + fi);
                        if (!cal) continue;
                        uint32_t cid = ensure_proc_id(st, cal);
                        if (cid >= st->proc_count) continue;
                        /* A compact direct entry polls before guest work. Only
                         * propagate through calls that can use the interpreter. */
                        int bounded = op == OP_CALL_REG_FUNC_REG &&
                            forge_count_at(&counts[upid], upe, pc) >= 0;
                        int can_decline_aot =
                            has_interrupt_or_sig_op || desc_by_pid[cid] < 0 ||
                            !(bounded || op == OP_CALL_FUNC || op == OP_CALL_REG_FUNC ||
                              op == OP_CALL1_REG_FUNC_REG || op == OP_CALL2_REG_FUNC_REG_REG ||
                              op == OP_CALL3_REG_FUNC_REG_REG_REG ||
                              op == OP_CALL4_REG_FUNC_REG_REG_REG_REG);
                        if (can_decline_aot) {
                            SEED_INTERP_FRAME(cid);
                        }
                    }
                }
                pc += w;
            }
        }
        #undef SEED_INTERP_FRAME

        for (uint32_t pid = 0; pid < p_cap; ++pid) free(counts[pid].count_plus_one);
        free(counts);
        free(init_reach);
        free(interp_frame);
        free(bfs_procs);
        free(can_deopt_to_caller);
        free(may_omit_written_arg);
    }

    int failure = 0;
    for (uint32_t mi = 0u; mi < mod_cnt; ++mi) {
        module *m = ctx->modules[mi];
        rxvm_forge_snap_module *sm = &b->modules[mi];
        uint32_t saved_mod_flags = sm->flags;

        /* Deduplicate shared constant pool pointers across modules. */
        uint32_t pool_idx = UINT32_MAX;
        const uint8_t *cpool = (const uint8_t *)m->segment.const_pool;
        uint64_t csz = (uint64_t)m->segment.const_size;
        for (uint32_t pk = 0u; pk < b->pool_count; ++pk) {
            if (b->pool_ptrs[pk] == cpool && b->pool_sizes[pk] == csz) {
                pool_idx = pk;
                break;
            }
        }
        if (pool_idx == UINT32_MAX) {
            if (b->pool_count == b->pool_cap) {
                uint32_t ncap = b->pool_cap ? b->pool_cap * 2u : 16u;
                const uint8_t **np = (const uint8_t **)realloc((void *)b->pool_ptrs, ncap * sizeof(*np));
                uint64_t *ns = (uint64_t *)realloc(b->pool_sizes, ncap * sizeof(*ns));
                if (!np || !ns) {
                    if (np) b->pool_ptrs = np;
                    if (ns) b->pool_sizes = ns;
                    free(desc_by_pid);
                    free(must_retain_full);
                    free(mod_graph_idx);
                    free_forge_snapshot_builder(b);
                    return failure;
                }
                b->pool_ptrs = np;
                b->pool_sizes = ns;
                b->pool_cap = ncap;
            }
            pool_idx = b->pool_count++;
            b->pool_ptrs[pool_idx] = cpool;
            b->pool_sizes[pool_idx] = csz;
        }

        if (!snap_append_string(b, m->name, &sm->name_off) ||
            !snap_append_string(b, m->description, &sm->desc_off)) {
            free(desc_by_pid);
            free(must_retain_full);
            free(mod_graph_idx);
            free_forge_snapshot_builder(b);
            return failure;
        }
        sm->pool_idx = pool_idx;
        sm->graph_idx = mod_graph_idx[mi];
        sm->semantic_module_index = m->file ? m->file->semantic_module_index : 0u;
        sm->graph_operands = (m->file && m->file->graph_operands) ? 1u : 0u;
        sm->globals = m->segment.globals;
        sm->proc_head = m->proc_head;
        sm->expose_head = m->expose_head;
        sm->meta_head = m->meta_head;
        sm->proc_begin = b->proc_count;
        sm->proc_count = (uint32_t)m->procedure_count;
        sm->global_begin = b->global_count;
        sm->flags = saved_mod_flags;

        /* Serialize procedures in exact m->procedures[0..procedure_count) order. */
        if (sm->proc_count > 0u) {
            if (b->proc_count + sm->proc_count > b->proc_cap) {
                uint32_t ncap = b->proc_cap ? b->proc_cap * 2u : 256u;
                while (ncap < b->proc_count + sm->proc_count) ncap *= 2u;
                rxvm_forge_snap_proc *np =
                    (rxvm_forge_snap_proc *)realloc(b->procs, ncap * sizeof(*np));
                if (!np) {
                    free(desc_by_pid);
                    free(must_retain_full);
                    free(mod_graph_idx);
                    free_forge_snapshot_builder(b);
                    return failure;
                }
                b->procs = np;
                b->proc_cap = ncap;
            }
            for (uint32_t pi = 0u; pi < sm->proc_count; ++pi) {
                proc_runtime *pe = &m->procedures[pi];
                rxvm_forge_snap_proc *sp = &b->procs[b->proc_count + pi];
                memset(sp, 0, sizeof(*sp));
                if (!pe->definition || !m->segment.const_pool) {
                    free(desc_by_pid);
                    free(must_retain_full);
                    free(mod_graph_idx);
                    free_forge_snapshot_builder(b);
                    return failure;
                }
                size_t cpool_off = (size_t)((const unsigned char *)pe->definition - m->segment.const_pool);
                if (cpool_off >= m->segment.const_size) {
                    free(desc_by_pid);
                    free(must_retain_full);
                    free(mod_graph_idx);
                    free_forge_snapshot_builder(b);
                    return failure;
                }
                sp->cpool_offset = (uint64_t)cpool_off;
                sp->locals = pe->locals;
                sp->target_mod_idx = -1;
                sp->target_proc_idx = -1;
                sp->lookup_proc_idx = pi;

                if (pe->frame_free_list == &pe->frame_free_list_head &&
                    pe->binarySpace == &m->segment &&
                    pe->start != SIZE_MAX && !pe->native_invoker) {
                    sp->kind = RXVM_FORGE_SNAP_PROC_OWNED_BYTECODE;
                    sp->start = (uint64_t)pe->start;
                    sp->end = (uint64_t)pe->end;
                    uint32_t pid = ensure_proc_id(st, pe);
                    if (pid < st->proc_count) {
                        sp->overrides_num_ctx = st->procs[pid].overrides_num_ctx;
                        sp->init_num_lo = st->procs[pid].init_num_lo;
                        sp->init_num_hi = st->procs[pid].init_num_hi;
                    }
                } else if (!pe->native_invoker && pe->binarySpace &&
                           pe->binarySpace->module && !pe->binarySpace->module->native &&
                           pe->start != SIZE_MAX) {
                    module *tmod = pe->binarySpace->module;
                    int32_t tmi = -1;
                    int32_t tpi = -1;
                    for (uint32_t k = 0u; k < mod_cnt; ++k) {
                        if (ctx->modules[k] == tmod) {
                            tmi = (int32_t)k;
                            break;
                        }
                    }
                    if (tmi < 0 || !tmod->procedures) {
                        free(desc_by_pid);
                        free(must_retain_full);
                        free(mod_graph_idx);
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    for (size_t k = 0u; k < tmod->procedure_count; ++k) {
                        proc_runtime *cand = &tmod->procedures[k];
                        if (&cand->frame_free_list_head == pe->frame_free_list ||
                            (cand->frame_free_list == &cand->frame_free_list_head &&
                             cand->binarySpace == pe->binarySpace &&
                             cand->start == pe->start)) {
                            tpi = (int32_t)k;
                            break;
                        }
                    }
                    if (tpi < 0) {
                        free(desc_by_pid);
                        free(must_retain_full);
                        free(mod_graph_idx);
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    sp->kind = RXVM_FORGE_SNAP_PROC_IMPORTED_BYTECODE;
                    sp->target_mod_idx = tmi;
                    sp->target_proc_idx = tpi;
                } else if (pe->native_invoker ||
                           (pe->binarySpace && pe->binarySpace->module && pe->binarySpace->module->native)) {
                    const char *sym = snap_find_imported_proc_symbol(m, pe, cpool_off);
                    uint32_t sym_off = 0u;
                    if (!sym || !snap_intern_native_sym(b, sym, &sym_off)) {
                        free(desc_by_pid);
                        free(must_retain_full);
                        free(mod_graph_idx);
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    sp->kind = RXVM_FORGE_SNAP_PROC_IMPORTED_NATIVE;
                    sp->target_mod_idx = (int32_t)sym_off;
                    sp->target_proc_idx = -1;
                } else {
                    sp->kind = RXVM_FORGE_SNAP_PROC_UNRESOLVED;
                    sp->target_mod_idx = -1;
                    sp->target_proc_idx = -1;
                }
            }
            if (m->proc_runtime_lookup && m->proc_runtime_lookup_size == m->procedure_count) {
                for (uint32_t k = 0u; k < sm->proc_count; ++k) {
                    const proc_runtime *rt = m->proc_runtime_lookup[k].runtime;
                    if (!rt || rt < m->procedures || rt >= m->procedures + m->procedure_count) {
                        free(desc_by_pid);
                        free(must_retain_full);
                        free(mod_graph_idx);
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    b->procs[b->proc_count + k].lookup_proc_idx = (uint32_t)(rt - m->procedures);
                }
            }
            b->proc_count += sm->proc_count;
        }

        /* Append module bytecode (compacting deopt-free AOT procedures when strip_mode != 0). */
        sm->code_byte_off = (uint64_t)b->code_size;
        if (m->segment.inst_size > 0u && !m->segment.binary) {
            free(desc_by_pid);
            free(must_retain_full);
            free(mod_graph_idx);
            free_forge_snapshot_builder(b);
            return failure;
        }
        if (strip_mode && desc_by_pid && must_retain_full &&
            m->segment.inst_size > 0u && sm->proc_count > 0u) {
            /* From here on native descriptors can name the packed image. */
            failure = -1;
            size_t keep_prefix_end = 0u;
            for (uint32_t pi = 0u; pi < sm->proc_count; ++pi) {
                rxvm_forge_snap_proc *sp = &b->procs[sm->proc_begin + pi];
                if (sp->kind != RXVM_FORGE_SNAP_PROC_OWNED_BYTECODE) continue;
                proc_runtime *pe = &m->procedures[pi];
                uint32_t pid = ensure_proc_id(st, pe);
                int retain = (pid >= st->proc_count || must_retain_full[pid]);
                if (retain) {
                    int has_jt = snap_proc_has_jtable_op(m, pe) ||
                                 (pid < st->proc_count && desc_by_pid[pid] >= 0 &&
                                  descs[desc_by_pid[pid]].jump_table_count > 0u);
                    if (has_jt && !snap_tables_local(m, pe)) {
                        /* An unverified table can address another procedure. */
                        keep_prefix_end = m->segment.inst_size;
                        break;
                    }
                }
            }

            bin_code *comp = (bin_code *)calloc(m->segment.inst_size + sm->proc_count + 1u,
                                                sizeof(bin_code));
            if (!comp) {
                free(desc_by_pid);
                free(must_retain_full);
                free(mod_graph_idx);
                free_forge_snapshot_builder(b);
                return failure;
            }
            if (keep_prefix_end > 0u) {
                memcpy(comp, m->segment.binary, keep_prefix_end * sizeof(bin_code));
            }
            size_t cur_words = keep_prefix_end;

            for (uint32_t pi = 0u; pi < sm->proc_count; ++pi) {
                rxvm_forge_snap_proc *sp = &b->procs[sm->proc_begin + pi];
                if (sp->kind != RXVM_FORGE_SNAP_PROC_OWNED_BYTECODE) continue;
                proc_runtime *pe = &m->procedures[pi];
                if (pe->start < keep_prefix_end || pe->end <= pe->start ||
                    pe->end > m->segment.inst_size) {
                    continue;
                }
                /* Handle rare duplicate proc_constant aliases sharing identical start_pc. */
                int dup_found = 0;
                for (uint32_t prev_pi = 0u; prev_pi < pi; ++prev_pi) {
                    const rxvm_forge_snap_proc *psp = &b->procs[sm->proc_begin + prev_pi];
                    if (psp->kind == RXVM_FORGE_SNAP_PROC_OWNED_BYTECODE &&
                        m->procedures[prev_pi].start == pe->start &&
                        m->procedures[prev_pi].end == pe->end) {
                        sp->start = psp->start;
                        sp->end = psp->end;
                        sp->has_guard_tokens = psp->has_guard_tokens;
                        dup_found = 1;
                        break;
                    }
                }
                if (dup_found) continue;

                size_t old_start = pe->start;
                size_t old_end = pe->end;
                size_t orig_len = old_end - old_start;
                uint32_t pid = ensure_proc_id(st, pe);
                int32_t d_idx = (pid < st->proc_count) ? desc_by_pid[pid] : -1;
                int retain = (d_idx < 0 || must_retain_full[pid]);

                if (retain) {
                    size_t new_start = cur_words;
                    memcpy(comp + new_start, m->segment.binary + old_start,
                           orig_len * sizeof(bin_code));
                    if (new_start != old_start) {
                        for (size_t pc = 0u; pc < orig_len; ) {
                            unsigned op = comp[new_start + pc].instruction.opcode;
                            if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) break;
                            const char *fmt = g_op_info[op].fmt;
                            size_t w = fmt_word_width(fmt);
                            if (w == 0u || pc + w > orig_len) break;
                            for (size_t fi = 0u; fmt[fi]; ++fi) {
                                if (fmt[fi] == 'L') {
                                    size_t tgt = comp[new_start + pc + 1u + fi].index;
                                    if (tgt >= old_start && tgt <= old_end) {
                                        comp[new_start + pc + 1u + fi].index =
                                            (tgt - old_start) + new_start;
                                    }
                                }
                            }
                            pc += w;
                        }
                        if (d_idx >= 0) {
                            int64_t delta = (int64_t)new_start - (int64_t)old_start;
                            snap_relocate_table_pcs(&arenas[d_idx], old_start, new_start, NULL);
                            descs[d_idx].start_pc = (uint32_t)((int64_t)descs[d_idx].start_pc + delta);
                            for (uint32_t k = 0u; k < descs[d_idx].inst_count; ++k) {
                                rxvm_auto_inst *ins = &arenas[d_idx].insts[k];
                                ins->pc = (uint32_t)((int64_t)ins->pc + delta);
                                if (ins->op == AUTO_OP_CALL_DIRECT ||
                                    ins->op == AUTO_OP_CALL_NATIVE ||
                                    ins->op == AUTO_OP_CALL_DYNAMIC) {
                                    ins->target1 = (uint32_t)((int64_t)ins->target1 + delta);
                                }
                            }
                        }
                    }
                    sp->start = (uint64_t)new_start;
                    sp->end = (uint64_t)(new_start + orig_len);
                    cur_words += orig_len;
                } else {
                    size_t new_start = cur_words;
                    comp[cur_words].instruction.opcode = OP_IUNKNOWN;
                    comp[cur_words].instruction.no_ops = 0;
                    cur_words++;

                    uint8_t *keep_pc = (uint8_t *)calloc(orig_len, sizeof(uint8_t));
                    uint32_t *map_pc = (uint32_t *)malloc(orig_len * sizeof(uint32_t));
                    if (!keep_pc || !map_pc) {
                        free(keep_pc);
                        free(map_pc);
                        free(comp);
                        free(desc_by_pid);
                        free(must_retain_full);
                        free(mod_graph_idx);
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    for (size_t z = 0u; z < orig_len; ++z) map_pc[z] = (uint32_t)new_start;

                    const rxvm_auto_proc_desc *d = &descs[d_idx];
                    for (uint32_t k = 0u; k < d->inst_count; ++k) {
                        const rxvm_auto_inst *ins = &arenas[d_idx].insts[k];
                        if (snap_inst_needs_bytecode(d, ins) &&
                            ins->pc >= old_start && ins->pc < old_end) {
                            size_t rel = (size_t)ins->pc - old_start;
                            keep_pc[rel] = 1u;
                            /* The attribute owner check reads the paired ATTRLINK
                             * at pc - 4. Keep that predecessor adjacent to REFMAKE. */
                            if (ins->op == AUTO_OP_VM_HELPER && ins->aux == OP_REFMAKE_REG_REG &&
                                ins->r2 != UINT32_MAX && rel >= 4u) keep_pc[rel - 4u] = 1u;
                        }
                    }

                    const bin_code *src = m->segment.binary;
                    for (size_t pc = old_start; pc < old_end; ) {
                        unsigned op = src[pc].instruction.opcode;
                        if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) break;
                        const char *fmt = g_op_info[op].fmt;
                        size_t w = fmt_word_width(fmt);
                        if (w == 0u || pc + w > old_end) break;
                        size_t rel = pc - old_start;
                        if (keep_pc[rel]) {
                            map_pc[rel] = (uint32_t)cur_words;
                            memcpy(comp + cur_words, src + pc, w * sizeof(bin_code));
                            for (size_t fi = 0u; fmt[fi]; ++fi) {
                                if (fmt[fi] == 'L') {
                                    comp[cur_words + 1u + fi].index = new_start;
                                }
                            }
                            cur_words += w;
                        }
                        pc += w;
                    }

                    for (uint32_t k = 0u; k < d->inst_count; ++k) {
                        rxvm_auto_inst *ins = &arenas[d_idx].insts[k];
                        if (ins->pc >= old_start && ins->pc < old_end) {
                            size_t rel = (size_t)ins->pc - old_start;
                            ins->pc = keep_pc[rel] ? map_pc[rel] : snap_guard_pc(ins, (uint32_t)new_start);
                        } else {
                            ins->pc = (uint32_t)new_start;
                        }
                        if (ins->op == AUTO_OP_CALL_DIRECT ||
                            ins->op == AUTO_OP_CALL_DYNAMIC) {
                            /* Only unwinding can observe a compact caller.
                             * Its diagnostic address is return_pc - 1. */
                            ins->target1 = (uint32_t)new_start + 1u;
                        } else if (ins->op == AUTO_OP_CALL_NATIVE) {
                            ins->target1 = (uint32_t)new_start;
                        }
                    }

                    snap_relocate_table_pcs(&arenas[d_idx], old_start, new_start, map_pc);
                    free(keep_pc);
                    free(map_pc);

                    descs[d_idx].has_guard_tokens = 1u;
                    sp->has_guard_tokens = 1u;
                    descs[d_idx].start_pc = (uint32_t)new_start;
                    descs[d_idx].bytecode_span = (uint32_t)(cur_words - new_start);
                    sp->start = (uint64_t)new_start;
                    sp->end = (uint64_t)cur_words;
                }
            }

            size_t code_bytes = cur_words * sizeof(bin_code);
            sm->inst_size = (uint64_t)cur_words;
            if (code_bytes > 0u) {
                if (b->code_size + code_bytes > b->code_cap) {
                    size_t ncap = b->code_cap ? b->code_cap * 2u : (code_bytes + 4096u);
                    while (ncap < b->code_size + code_bytes) ncap *= 2u;
                    uint8_t *nc = (uint8_t *)realloc(b->code_blob, ncap);
                    if (!nc) {
                        free(comp);
                        free(desc_by_pid);
                        free(must_retain_full);
                        free(mod_graph_idx);
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    b->code_blob = nc;
                    b->code_cap = ncap;
                }
                memcpy(b->code_blob + b->code_size, comp, code_bytes);
                b->code_size += code_bytes;
            }
            free(comp);
        } else {
            size_t code_bytes = m->segment.inst_size * sizeof(bin_code);
            sm->inst_size = (uint64_t)m->segment.inst_size;
            if (code_bytes > 0u) {
                if (b->code_size + code_bytes > b->code_cap) {
                    size_t ncap = b->code_cap ? b->code_cap * 2u : (code_bytes + 4096u);
                    while (ncap < b->code_size + code_bytes) ncap *= 2u;
                    uint8_t *nc = (uint8_t *)realloc(b->code_blob, ncap);
                    if (!nc) {
                        free(desc_by_pid);
                        free(must_retain_full);
                        free(mod_graph_idx);
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    b->code_blob = nc;
                    b->code_cap = ncap;
                }
                memcpy(b->code_blob + b->code_size, m->segment.binary, code_bytes);
                b->code_size += code_bytes;
            }
        }

        /* Serialize module global ownership slots. */
        if (sm->globals > 0) {
            uint32_t gcnt = (uint32_t)sm->globals;
            if (b->global_count + gcnt > b->global_cap) {
                uint32_t ncap = b->global_cap ? b->global_cap * 2u : 64u;
                while (ncap < b->global_count + gcnt) ncap *= 2u;
                rxvm_forge_snap_global *ng =
                    (rxvm_forge_snap_global *)realloc(b->globals, ncap * sizeof(*ng));
                if (!ng) {
                    free(desc_by_pid);
                    free(must_retain_full);
                    free(mod_graph_idx);
                    free_forge_snapshot_builder(b);
                    return failure;
                }
                b->globals = ng;
                b->global_cap = ncap;
            }
            for (uint32_t g_ix = 0u; g_ix < gcnt; ++g_ix) {
                rxvm_forge_snap_global *sg = &b->globals[b->global_count + g_ix];
                if (!m->globals_dont_free || !m->globals_dont_free[g_ix]) {
                    sg->owner_mod_idx = mi;
                    sg->owner_global_idx = g_ix;
                } else {
                    int found_owner = 0;
                    value *gv = m->globals ? m->globals[g_ix] : NULL;
                    for (uint32_t omi = 0u; omi < mod_cnt && !found_owner; ++omi) {
                        module *omod = ctx->modules[omi];
                        if (!omod || !omod->globals) continue;
                        for (int og = 0; og < omod->segment.globals; ++og) {
                            if ((!omod->globals_dont_free || !omod->globals_dont_free[og]) &&
                                omod->globals[og] == gv && gv != NULL) {
                                sg->owner_mod_idx = omi;
                                sg->owner_global_idx = (uint32_t)og;
                                found_owner = 1;
                                break;
                            }
                        }
                    }
                    if (!found_owner) {
                        free(desc_by_pid);
                        free(must_retain_full);
                        free(mod_graph_idx);
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                }
            }
            b->global_count += gcnt;
        }
    }

    if (strip_mode && st->stats_enabled >= 1) {
        size_t orig_total_bytes = 0u;
        uint32_t tot_owned = 0u, stripped_cnt = 0u, deopt_cnt = 0u, cyc_cnt = 0u, non_aot_cnt = 0u;
        for (uint32_t mi = 0u; mi < mod_cnt; ++mi) {
            orig_total_bytes += ctx->modules[mi]->segment.inst_size * sizeof(bin_code);
        }
        /* Count emitted bodies, not candidates pinned by a jump-table prefix. */
        for (uint32_t pid = 0u; pid < st->proc_count; ++pid) {
            if (!st->procs[pid].proc) continue;
            tot_owned++;
            if (in_cycle && in_cycle[pid]) cyc_cnt++;
        }
        non_aot_cnt = tot_owned - desc_count;
        for (uint32_t i = 0u; i < desc_count; ++i) {
            if (descs[i].has_guard_tokens) stripped_cnt++;
            if (descs[i].has_explicit_deopt) deopt_cnt++;
        }
        fprintf(stderr,
                "[rxforge-strip] orig_code=%zu B -> compacted_code=%zu B "
                "(owned=%" PRIu32 " stripped=%" PRIu32 " non_aot=%" PRIu32
                " exp_deopt=%" PRIu32 " cycle=%" PRIu32 ")\n",
                orig_total_bytes, b->code_size,
                tot_owned, stripped_cnt, non_aot_cnt, deopt_cnt, cyc_cnt);
    }

    free(desc_by_pid);
    free(must_retain_full);
    free(mod_graph_idx);

    /* Serialize graph callable target bindings for procedural RXG8 graphs. */
    for (uint32_t gi = 0u; gi < b->graph_count; ++gi) {
        const RxGraph *g = b->graph_objs[gi];
        const rxvm_graph_binding *gb = NULL;
        for (size_t bk = 0u; bk < ctx->graph_binding_count; ++bk) {
            if (ctx->graph_bindings[bk] && ctx->graph_bindings[bk]->graph == g) {
                gb = ctx->graph_bindings[bk];
                break;
            }
        }
        b->graph_callable_begins[gi] = b->callable_count;
        if (!gb) {
            b->graph_callable_counts[gi] = 0u;
            continue;
        }
        if (gb->factory_count > 0u) {
            snap_flags |= (RXVM_FORGE_SNAP_FLAG_HAS_OOP_OR_DYN |
                           RXVM_FORGE_SNAP_FLAG_NEEDS_GRAPH_OBJ);
        }
        uint32_t ccnt = gb->callable_count;
        b->graph_callable_counts[gi] = ccnt;
        if (ccnt > 0u) {
            if (b->callable_count + ccnt > b->callable_cap) {
                uint32_t ncap = b->callable_cap ? b->callable_cap * 2u : 256u;
                while (ncap < b->callable_count + ccnt) ncap *= 2u;
                rxvm_forge_snap_callable *nc =
                    (rxvm_forge_snap_callable *)realloc(b->callables, ncap * sizeof(*nc));
                if (!nc) {
                    free_forge_snapshot_builder(b);
                    return failure;
                }
                b->callables = nc;
                b->callable_cap = ncap;
            }
            for (uint32_t ci = 0u; ci < ccnt; ++ci) {
                rxvm_forge_snap_callable *sc = &b->callables[b->callable_count + ci];
                proc_runtime *gt = gb->callable_targets ? gb->callable_targets[ci] : NULL;
                if (!gt) {
                    sc->mod_idx = -1;
                    sc->proc_idx = -1;
                } else if (gt->binarySpace && gt->binarySpace->module &&
                           !gt->binarySpace->module->native) {
                    module *tmod = gt->binarySpace->module;
                    int32_t tmi = -1;
                    int32_t tpi = -1;
                    for (uint32_t k = 0u; k < mod_cnt; ++k) {
                        if (ctx->modules[k] == tmod) {
                            tmi = (int32_t)k;
                            break;
                        }
                    }
                    if (tmi < 0 || !tmod->procedures) {
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    if (gt >= tmod->procedures && gt < tmod->procedures + tmod->procedure_count) {
                        tpi = (int32_t)(gt - tmod->procedures);
                    } else {
                        for (size_t k = 0u; k < tmod->procedure_count; ++k) {
                            if (&tmod->procedures[k].frame_free_list_head == gt->frame_free_list) {
                                tpi = (int32_t)k;
                                break;
                            }
                        }
                    }
                    if (tpi < 0) {
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    sc->mod_idx = tmi;
                    sc->proc_idx = tpi;
                } else if (gt->native_invoker) {
                    const char *sym = NULL;
                    for (size_t nm = 0u; nm < ctx->num_modules && !sym; ++nm) {
                        module *nmod = ctx->modules[nm];
                        if (!nmod || !nmod->native || !nmod->procedures) continue;
                        if (gt >= nmod->procedures && gt < nmod->procedures + nmod->procedure_count) {
                            sym = snap_find_native_exported_symbol(nmod, gt);
                        } else {
                            for (size_t pk = 0u; pk < nmod->procedure_count; ++pk) {
                                if (&nmod->procedures[pk].frame_free_list_head == gt->frame_free_list) {
                                    sym = snap_find_native_exported_symbol(nmod, &nmod->procedures[pk]);
                                    break;
                                }
                            }
                        }
                    }
                    uint32_t sym_off = 0u;
                    if (!sym || !snap_intern_native_sym(b, sym, &sym_off)) {
                        free_forge_snapshot_builder(b);
                        return failure;
                    }
                    sc->mod_idx = -2;
                    sc->proc_idx = (int32_t)sym_off;
                } else {
                    sc->mod_idx = -1;
                    sc->proc_idx = -1;
                }
            }
            b->callable_count += ccnt;
        }
    }

    if (strip_mode) {
        int contracts = has_dyn_call_op || (snap_flags & (RXVM_FORGE_SNAP_FLAG_HAS_OOP_OR_DYN |
                                                          RXVM_FORGE_SNAP_FLAG_NEEDS_GRAPH_OBJ));
        if (!snap_compact_pools(b, ctx->modules, contracts,
                                has_provider_or_autoload || b->native_sym_count != 0u,
                                st->stats_enabled >= 1)) {
            free_forge_snapshot_builder(b);
            return failure;
        }
    }
    out_snap->module_count = b->module_count;
    out_snap->pool_count = b->pool_count;
    out_snap->graph_count = b->graph_count;
    out_snap->proc_count = b->proc_count;
    out_snap->global_count = b->global_count;
    out_snap->callable_count = b->callable_count;
    out_snap->native_import_count = b->native_sym_count;
    out_snap->flags = snap_flags;
    out_snap->main_mod_idx = main_mod_idx;
    out_snap->main_proc_idx = main_proc_idx;
    out_snap->code_blob_size = (uint64_t)b->code_size;
    out_snap->strings_blob_size = (uint64_t)b->strings_size;
    out_snap->pool_ptrs = b->pool_ptrs;
    out_snap->pool_sizes = b->pool_sizes;
    out_snap->graph_ptrs = (const uint8_t *const *)b->graph_blobs;
    out_snap->graph_sizes = b->graph_sizes;
    out_snap->graph_callable_begins = b->graph_callable_begins;
    out_snap->graph_callable_counts = b->graph_callable_counts;
    out_snap->code_blob = b->code_blob;
    out_snap->strings_blob = b->strings_blob;
    out_snap->modules = b->modules;
    out_snap->procs = b->procs;
    out_snap->globals = b->globals;
    out_snap->callables = b->callables;
    out_snap->native_import_sym_offs = b->native_sym_offs;
    return 1;
}

int rxvm_jit_auto_forge_compile_unit(struct rxvm_context *ctx,
                                     const rxvm_auto_vm_hooks *hooks,
                                     size_t compile_mod_begin,
                                     size_t compile_mod_end,
                                     uint32_t base_proc_id,
                                     int is_library_pkg,
                                     uint32_t target_kind,
                                     const unsigned char *rxbin_data,
                                     size_t rxbin_size,
                                     const char *package_symbol,
                                     const char *sym_prefix,
                                     const char *output_object_path,
                                     int opt_level,
                                     const uint32_t *module_base_overrides,
                                     int emit_main_entry,
                                     uint32_t extra_pkg_count,
                                     const char *const *extra_pkg_symbols,
                                     int strip_mode) {
    if (!ctx || !hooks || !output_object_path || !*output_object_path ||
        !package_symbol || !*package_symbol || !sym_prefix || !*sym_prefix) {
        return 2;
    }
    if (!rxvm_jit_auto_backend_available()) {
        const char *detail = rxvm_jit_auto_backend_load_error();
        if (detail && *detail) {
            fprintf(stderr,
                    "ERROR: rxforge requires the rxvm_jit_orc LLVM backend adjacent to rxforge: %s\n",
                    detail);
        } else {
            fprintf(stderr, "ERROR: rxforge requires the rxvm_jit_orc LLVM backend adjacent to rxforge\n");
        }
        return 2;
    }
    if (target_kind == RXVM_FORGE_TARGET_WASM32 && !rxvm_jit_auto_wasm32_available()) {
        fprintf(stderr, "ERROR: LLVM WebAssembly target is not enabled in rxvm_jit_orc\n");
        return 2;
    }
    if (compile_mod_end > ctx->num_modules) compile_mod_end = ctx->num_modules;
    if (compile_mod_begin > compile_mod_end) compile_mod_begin = compile_mod_end;

    volatile sig_atomic_t dummy_pending = 0;
    rxvm_jit_auto_state *st = (rxvm_jit_auto_state *)calloc(1, sizeof(*st));
    if (!st) {
        fprintf(stderr, "ERROR: unable to allocate rxforge compiler state\n");
        return 2;
    }
    st->abi.pending = &dummy_pending;
    st->abi.global_epoch = 1u;
    st->ctx = ctx;
    st->hooks = *hooks;
    g_loose_cmp_text = hooks->loose_cmp_text;
    st->semantic_generation = ctx->semantic_generation;
    st->module_count = ctx->num_modules;
    st->memo_enabled = 1;
    st->async_enabled = 0;
    if (opt_level >= 0) st->opt_level = opt_level;
    else {
        const char *opt_env = getenv("CREXX_RXVM_JIT_AUTO_OPT");
        st->opt_level = (opt_env && *opt_env) ? atoi(opt_env) : 2;
    }
    const char *st_env = getenv("CREXX_RXVM_JIT_AUTO_STATS");
    st->stats_enabled = (st_env && *st_env) ? atoi(st_env) : 0;

    uint32_t unit_cursor = base_proc_id;
    size_t unit_mod_cap = (compile_mod_end > compile_mod_begin)
        ? (compile_mod_end - compile_mod_begin) : 1u;
    rxvm_forge_module_meta *mod_metas =
        (rxvm_forge_module_meta *)calloc(unit_mod_cap, sizeof(*mod_metas));
    uint8_t *in_unit_proc = (uint8_t *)calloc(RXVM_AUTO_MAX_PROCS, sizeof(uint8_t));
    if (!mod_metas || !in_unit_proc) {
        free(mod_metas);
        free(in_unit_proc);
        rxvm_jit_auto_destroy(st);
        return 2;
    }

    uint64_t t0 = auto_now_ns();
    aot_cpool_memo_table cpool_memo = {0};
    uint32_t unit_mod_count = 0u;
    for (size_t mj = compile_mod_begin; mj < compile_mod_end; ++mj) {
        module *m = ctx->modules[mj];
        if (!m) continue;
        uint64_t m_lo = 0, m_hi = 0;
        uint32_t owned = 0u;
        compute_module_digest_memo(m, &cpool_memo, &m_lo, &m_hi, &owned);
        uint32_t m_base = (module_base_overrides && module_base_overrides[mj] != UINT32_MAX)
            ? module_base_overrides[mj] : unit_cursor;
        mod_metas[unit_mod_count].module_hash_lo = m_lo;
        mod_metas[unit_mod_count].module_hash_hi = m_hi;
        mod_metas[unit_mod_count].owned_proc_count = owned;
        mod_metas[unit_mod_count].base_proc_id = m_base;
        unit_mod_count++;

        if (!m->native && m->procedures) {
            uint32_t ord = 0u;
            for (size_t pi = 0; pi < m->procedure_count; ++pi) {
                proc_runtime *pe = &m->procedures[pi];
                if (pe->frame_free_list == &pe->frame_free_list_head &&
                    pe->binarySpace == &m->segment && pe->start != SIZE_MAX) {
                    uint32_t pid = ensure_proc_id_at(st, pe, m_base + ord);
                    if (pid < RXVM_AUTO_MAX_PROCS) in_unit_proc[pid] = 1u;
                    ord++;
                }
            }
        }
        if (!module_base_overrides || module_base_overrides[mj] == UINT32_MAX) {
            unit_cursor = m_base + owned;
        }
    }
    st->cpool_scans += cpool_memo.cpool_scans;
    st->modules_digested += cpool_memo.modules_digested;
    aot_cpool_memo_clear(&cpool_memo);
    if (st->next_dyn_proc_id < unit_cursor && unit_cursor < RXVM_FORGE_STDLIB_BASE) {
        st->next_dyn_proc_id = unit_cursor;
    }

    for (size_t mj = 0; mj < ctx->num_modules; ++mj) {
        if (mj >= compile_mod_begin && mj < compile_mod_end) continue;
        module *m = ctx->modules[mj];
        if (!m || m->native || !m->procedures) continue;
        uint32_t ov = module_base_overrides ? module_base_overrides[mj] : UINT32_MAX;
        uint32_t ord = 0u;
        for (size_t pi = 0; pi < m->procedure_count; ++pi) {
            proc_runtime *pe = &m->procedures[pi];
            if (pe->frame_free_list == &pe->frame_free_list_head &&
                pe->binarySpace == &m->segment && pe->start != SIZE_MAX) {
                if (ov != UINT32_MAX) {
                    (void)ensure_proc_id_at(st, pe, ov + ord);
                } else {
                    (void)ensure_proc_id(st, pe);
                }
                ord++;
            }
        }
    }

    recompute_purity_closure(st);

    uint32_t cap = st->proc_count ? st->proc_count : 1u;
    uint8_t *reachable = (uint8_t *)calloc(cap, sizeof(uint8_t));
    uint32_t *bfs_q = (uint32_t *)malloc(cap * sizeof(uint32_t));
    rxvm_auto_proc_desc *descs = (rxvm_auto_proc_desc *)calloc(cap, sizeof(*descs));
    decoded_proc_arena *arenas = (decoded_proc_arena *)calloc(cap, sizeof(*arenas));
    if (!reachable || !bfs_q || !descs || !arenas) {
        free(reachable); free(bfs_q); free(descs); free(arenas);
        free(mod_metas); free(in_unit_proc);
        rxvm_jit_auto_destroy(st);
        return 2;
    }

    size_t edge_cap = (size_t)cap * 4u + 64u;
    size_t edge_count = 0u;
    uint32_t *edge_u = (uint32_t *)malloc(edge_cap * sizeof(uint32_t));
    uint32_t *edge_v = (uint32_t *)malloc(edge_cap * sizeof(uint32_t));
    uint8_t *raw_loop = (uint8_t *)calloc(cap, sizeof(uint8_t));
    uint8_t *in_cycle = (uint8_t *)calloc(cap, sizeof(uint8_t));
    uint8_t *indirect_entries = (uint8_t *)calloc(cap, sizeof(uint8_t));
    uint8_t *hot_reachable = (uint8_t *)calloc(cap, sizeof(uint8_t));
    if (!edge_u || !edge_v || !raw_loop || !in_cycle || !indirect_entries || !hot_reachable) {
        free(edge_u); free(edge_v); free(raw_loop); free(in_cycle);
        free(indirect_entries); free(hot_reachable);
        free(reachable); free(bfs_q); free(descs); free(arenas);
        free(mod_metas); free(in_unit_proc);
        rxvm_jit_auto_destroy(st);
        return 2;
    }

    #define FORGE_PUSH_EDGE(u_, v_) do { \
        if (edge_count == edge_cap) { \
            size_t nc_ = edge_cap * 2u; \
            uint32_t *nu_ = (uint32_t *)realloc(edge_u, nc_ * sizeof(uint32_t)); \
            uint32_t *nv_ = (uint32_t *)realloc(edge_v, nc_ * sizeof(uint32_t)); \
            if (nu_) edge_u = nu_; \
            if (nv_) edge_v = nv_; \
            if (nu_ && nv_) edge_cap = nc_; \
        } \
        if (edge_count < edge_cap) { \
            edge_u[edge_count] = (u_); \
            edge_v[edge_count] = (v_); \
            edge_count++; \
        } \
    } while (0)

    forge_reachability reach = {
        .cap = cap, .in_unit = in_unit_proc, .reachable = reachable, .indirect = indirect_entries,
        .queue = bfs_q
    };
    if (!is_library_pkg) {
        for (size_t mi = compile_mod_begin; mi < compile_mod_end; ++mi) {
            proc_runtime *entry = forge_module_main(ctx->modules[mi]);
            if (entry) {
                forge_enqueue(&reach, st, entry, 0u);
                break;
            }
        }
    }
    /* A library or relocatable unit without main has no single entry. */
    if (!reach.count) {
        for (uint32_t id = 0; id < cap; ++id) {
            if (in_unit_proc[id] && (is_library_pkg || st->procs[id].mod == ctx->modules[compile_mod_begin]))
                forge_enqueue(&reach, st, st->procs[id].proc, 0u);
        }
        if (!reach.count) {
            for (uint32_t id = 0; id < cap; ++id)
                if (in_unit_proc[id]) forge_enqueue(&reach, st, st->procs[id].proc, 0u);
        }
    }
    /* --emit-obj selects all procedures like a library, but can still
     * contain a stripped standalone snapshot. Mark its declared entries
     * even if they are already reachable for native compilation. */
    for (size_t mi = compile_mod_begin; mi < compile_mod_end; ++mi)
        forge_enqueue_declared_roots(&reach, st, ctx->modules[mi]);
    forge_enqueue_task_support_roots(&reach, st, ctx);

    forge_method_marks *marks = NULL;
    int reach_ok = 1;
    for (uint32_t q_head = 0; reach_ok && q_head < reach.count; ++q_head) {
        uint32_t pid = bfs_q[q_head];
        const auto_proc_slot *s = &st->procs[pid];
        const proc_runtime *p = s->proc;
        const module *m = s->mod;
        if (!p || !m || !p->binarySpace || !m->segment.binary ||
            p->start == SIZE_MAX || p->end <= p->start || p->end > p->binarySpace->inst_size) {
            continue;
        }
        const bin_code *code = p->binarySpace->binary;
        const unsigned char *cpool = m->segment.const_pool;
        for (size_t pc = p->start; pc < p->end; ) {
            unsigned op = code[pc].instruction.opcode;
            if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) break;
            const char *fmt = g_op_info[op].fmt;
            size_t w = fmt_word_width(fmt);
            if (pc + w > p->end) break;

            if (!raw_loop[pid]) {
                for (size_t fi = 0; fmt[fi]; ++fi) {
                    if (fmt[fi] == 'L') {
                        size_t tgt = code[pc + fi + 1u].index;
                        if (tgt >= p->start && tgt <= pc) {
                            raw_loop[pid] = 1u;
                            break;
                        }
                    }
                }
                size_t table = auto_jtable_operand(op);
                if (!raw_loop[pid] && cpool && table) {
                    const string_constant *tbl = (const string_constant *)(cpool + code[pc + table].index);
                    uint32_t *jt_pcs = NULL;
                    uint32_t jt_n = 0;
                    if (collect_jtable_targets(tbl, p->binarySpace->inst_size,
                                               (uint32_t)p->start, (uint32_t)p->end,
                                               (uint32_t)(pc + w), &jt_pcs, &jt_n)) {
                        for (uint32_t ji = 0; ji < jt_n; ++ji) {
                            if (jt_pcs[ji] <= pc) { raw_loop[pid] = 1u; break; }
                        }
                        free(jt_pcs);
                    }
                }
            }

            if (op == OP_METALOADEDPROCS_REG_REG || op == OP_METALOADMODULE_REG_REG)
                reach.has_unknown_entry = 1;
            /* Exact metadata lookup can name another module. Preserve the
             * installed PCs until metadata addresses move with the code. */
            if (op == OP_METALOADDATA_REG_REG_REG) reach.reads_metadata_pc = 1;
            if (op == OP_BPON || op == OP_BPON_FUNC || op == OP_SIGIGNORE_STRING ||
                op == OP_SIGCALL_FUNC_STRING || op == OP_SIGCALLBR_ID_FUNC_STRING ||
                op == OP_SIGTRAP_FUNC_STRING) {
                reach.has_resuming_handler = 1;
            }
            if (op == OP_RESOLVEMETHOD_REG_REG_STRING || op == OP_RESOLVEFACTORY_REG_STRING_REG ||
                op == OP_DCALL_REG_REG_REG) {
                if (!reach.has_dynamic_call) {
                    reach.has_dynamic_call = 1;
                    forge_enqueue_registry_targets(&reach, st, ctx);
                }
                if (op == OP_RESOLVEMETHOD_REG_REG_STRING &&
                    !forge_enqueue_method(&reach, st, ctx, &marks, m, code[pc + 3u].index)) {
                    reach_ok = 0;
                    break;
                }
            }

            int ordinary_call = op == OP_CALL_FUNC || op == OP_CALL_REG_FUNC ||
                                op == OP_CALL_REG_FUNC_REG || op == OP_CALL1_REG_FUNC_REG ||
                                op == OP_CALL2_REG_FUNC_REG_REG || op == OP_CALL3_REG_FUNC_REG_REG_REG ||
                                op == OP_CALL4_REG_FUNC_REG_REG_REG_REG;
            for (size_t fi = 0; fmt[fi]; ++fi) {
                if (fmt[fi] != 'P') continue;
                proc_runtime *cal = auto_resolve_func_operand(m, pc + 1u + fi);
                if (cal && cal->native_invoker && rxvm_native_requires_interpreter(cal))
                    reach.has_unknown_entry = 1;
                if (cal && cal->name && strstr(cal->name, "_rxcheckpoint.arm") != NULL)
                    reach.has_unknown_entry = 1;
                uint32_t cid = forge_enqueue(&reach, st, cal, ordinary_call ? 0u : FORGE_PROCEDURE_VALUE);
                if (cid != UINT32_MAX && ordinary_call) FORGE_PUSH_EDGE(pid, cid);
            }
            pc += w;
        }
    }
    #undef FORGE_PUSH_EDGE
    if (marks) {
        for (size_t i = 0; i < ctx->graph_binding_count; ++i) free(marks[i].members);
        free(marks);
    }
    free(bfs_q);
    if (!reach_ok) {
        free(edge_u); free(edge_v); free(raw_loop); free(in_cycle);
        free(indirect_entries); free(hot_reachable);
        free(reachable); free(descs); free(arenas); free(mod_metas); free(in_unit_proc);
        rxvm_jit_auto_destroy(st);
        return 2;
    }

    if (is_library_pkg) {
        aot_compute_cycle_and_hot_flags(cap, reachable, raw_loop, edge_u, edge_v, edge_count,
                                        in_cycle, hot_reachable);
        for (uint32_t i = 0; i < cap; ++i) {
            if (in_unit_proc[i] && reachable[i]) hot_reachable[i] = 1u;
        }
    } else {
        aot_compute_cycle_and_hot_flags(cap, reachable, raw_loop, edge_u, edge_v, edge_count,
                                        in_cycle, hot_reachable);
        for (uint32_t i = 0; i < cap; ++i) {
            if (indirect_entries[i] & FORGE_DYNAMIC_TARGET) hot_reachable[i] = 1u;
        }
    }
    free(edge_u);
    free(edge_v);
    free(raw_loop);

    uint8_t *in_aot = (uint8_t *)calloc(cap, sizeof(uint8_t));
    uint8_t *has_aot_caller = (uint8_t *)calloc(cap, sizeof(uint8_t));
    uint32_t *d_helpers = (uint32_t *)calloc(cap, sizeof(uint32_t));
    uint32_t *d_compute = (uint32_t *)calloc(cap, sizeof(uint32_t));
    uint8_t *d_has_loop = (uint8_t *)calloc(cap, sizeof(uint8_t));
    uint8_t *d_has_mkref = (uint8_t *)calloc(cap, sizeof(uint8_t));
    if (!in_aot || !has_aot_caller || !d_helpers || !d_compute || !d_has_loop || !d_has_mkref) {
        free(in_aot); free(has_aot_caller); free(d_helpers);
        free(d_compute); free(d_has_loop); free(d_has_mkref);
        free(in_cycle); free(hot_reachable); free(indirect_entries);
        free(reachable); free(arenas); free(descs);
        free(mod_metas); free(in_unit_proc);
        rxvm_jit_auto_destroy(st);
        return 2;
    }

    uint32_t valid_n = 0;
    for (uint32_t i = 0; i < st->proc_count; ++i) {
        const auto_proc_slot *slot = &st->procs[i];
        if (!in_unit_proc[i] || !slot->proc || slot->proc->end <= slot->proc->start) continue;
        size_t span = slot->proc->end - slot->proc->start;
        /* Count even cold bodies and those above the decoder's own hard
         * limits. Report once per owned procedure, never once per import. */
        if (span > 16384u || (uint64_t)span * (slot->owned_locals + UINT64_C(1)) > 2800000u) {
            if (st->stats_enabled >= 2)
                fprintf(stderr, "[rxforge-size] output=%s module=%s procedure=%s span=%zu"
                                " owned_locals=%" PRIu32 " hot=%u\n",
                        output_object_path, slot->mod->name ? slot->mod->name : "<unnamed>",
                        auto_proc_name_str(slot), span, slot->owned_locals, (unsigned)hot_reachable[i]);
            continue;
        }
        if (!hot_reachable[i] || slot->state != AUTO_PROC_ELIGIBLE) continue;
        if (decode_procedure(st, &st->procs[i], &descs[valid_n], &arenas[valid_n])) {
            uint32_t hl = 0, cmp = 0;
            int hloop = 0, hmkref = 0;
            if (aot_proc_metrics(&descs[valid_n], &hl, &cmp, &hloop, &hmkref)) {
                in_aot[descs[valid_n].proc_id] = 1u;
                d_helpers[valid_n] = hl;
                d_compute[valid_n] = cmp;
                d_has_loop[valid_n] = (uint8_t)hloop;
                d_has_mkref[valid_n] = (uint8_t)hmkref;
                valid_n++;
            } else {
                free_decoded_arena(&arenas[valid_n]);
                memset(&arenas[valid_n], 0, sizeof(arenas[valid_n]));
                memset(&descs[valid_n], 0, sizeof(descs[valid_n]));
            }
        }
    }
    free(hot_reachable);

    if (!is_library_pkg) {
        for (;;) {
            int changed = 0;
            memset(has_aot_caller, 0, cap);
            for (uint32_t idx = 0; idx < valid_n; ++idx) {
                const rxvm_auto_proc_desc *d = &descs[idx];
                if (!in_aot[d->proc_id]) continue;
                for (uint32_t k = 0; k < d->inst_count; ++k) {
                    const rxvm_auto_inst *ins = &d->insts[k];
                    if (ins->op == AUTO_OP_CALL_DIRECT && ins->aux < cap && ins->aux != d->proc_id) {
                        has_aot_caller[ins->aux] = 1u;
                    }
                }
            }

            for (uint32_t idx = 0; idx < valid_n; ++idx) {
                const rxvm_auto_proc_desc *d = &descs[idx];
                if (!in_aot[d->proc_id]) continue;
                int has_loop = d_has_loop[idx] != 0;
                int drop = 0;
                if (!has_loop && !in_cycle[d->proc_id] && !has_aot_caller[d->proc_id]) {
                    if ((d_has_mkref[idx] && d_compute[idx] < 12u) ||
                        (d_helpers[idx] >= 2u && d_compute[idx] < d_helpers[idx] * 3u)) {
                        drop = 1;
                    }
                }
                if (!drop) {
                    for (uint32_t k = 0; k < d->inst_count; ++k) {
                        const rxvm_auto_inst *ins = &d->insts[k];
                        if (ins->op == AUTO_OP_CALL_DIRECT) {
                            uint32_t cid = ins->aux;
                            int ext_stdlib = (cid >= RXVM_FORGE_STDLIB_BASE && cid < RXVM_AUTO_MAX_PROCS &&
                                              !in_unit_proc[cid]);
                            if (!ext_stdlib && (cid >= st->proc_count || !in_aot[cid])) {
                                int forces_deopt = (cid >= st->proc_count ||
                                                    st->procs[cid].uses_linkarg ||
                                                    st->procs[cid].uses_fiber_op);
                                if (forces_deopt) {
                                    if (!has_loop || aot_inst_in_loop(d, k)) {
                                        drop = 1;
                                        break;
                                    }
                                } else if (!has_loop && !in_cycle[d->proc_id] && !has_aot_caller[d->proc_id]) {
                                    drop = 1;
                                    break;
                                }
                            }
                        }
                    }
                }
                if (drop) {
                    in_aot[d->proc_id] = 0u;
                    changed = 1;
                }
            }
            if (!changed) break;
        }
    }
    free(has_aot_caller);
    free(d_helpers);
    free(d_compute);
    free(d_has_loop);
    free(d_has_mkref);
    free(in_unit_proc);

    uint32_t kept_n = 0;
    for (uint32_t idx = 0; idx < valid_n; ++idx) {
        if (in_aot[descs[idx].proc_id]) {
            if (kept_n != idx) {
                descs[kept_n] = descs[idx];
                arenas[kept_n] = arenas[idx];
            }
            kept_n++;
        } else {
            free_decoded_arena(&arenas[idx]);
        }
    }
    valid_n = kept_n;
    free(in_aot);

    rxvm_auto_layout layout;
    if (target_kind == RXVM_FORGE_TARGET_WASM32) {
        fill_auto_layout_wasm32(&layout);
    } else {
        fill_auto_layout(&layout);
    }
    rxvm_auto_batch batch = {
        .layout = &layout,
        .callbacks = &g_auto_callbacks,
        .proc_count = valid_n,
        .procs = descs,
        .existing_entries = NULL,
        .existing_has_deopt = NULL,
        .callee_overrides_num = st->proc_overrides_num,
        .opt_level = st->opt_level,
        .dump_object_path = NULL,
        .cache_dir = NULL,
        .out_cache_hit = NULL
    };

    forge_snapshot_builder snap_builder;
    rxvm_forge_snapshot_v1 snap;
    int has_snapshot = build_forge_closed_world_snapshot(
        ctx, st, compile_mod_begin, compile_mod_end, target_kind,
        rxbin_data, rxbin_size, extra_pkg_count,
        descs, arenas, valid_n, in_cycle, &reach, strip_mode,
        &snap_builder, &snap);
    free(indirect_entries);
    free(reachable);
    free(in_cycle);

    rxvm_forge_object_request req = {
        .batch = &batch,
        .target_kind = target_kind,
        .module_count = unit_mod_count,
        .modules = mod_metas,
        .rxbin_data = rxbin_data,
        .rxbin_size = rxbin_size,
        .package_symbol = package_symbol,
        .sym_prefix = sym_prefix,
        .output_object_path = output_object_path,
        .emit_main_entry = emit_main_entry,
        .extra_pkg_count = extra_pkg_count,
        .extra_pkg_symbols = extra_pkg_symbols,
        .snapshot = has_snapshot > 0 ? &snap : NULL,
        .strip_mode = strip_mode
    };

    int ok = has_snapshot >= 0 && rxvm_jit_auto_emit_forge_object(NULL, &req);

    uint64_t elapsed_ns = auto_now_ns() - t0;
    if (ok && st->stats_enabled >= 1) {
        uint64_t pool_bytes = 0;
        for (uint32_t k = 0; has_snapshot && k < snap.pool_count; ++k)
            pool_bytes += snap.pool_sizes[k];
        fprintf(stderr,
                "[rxforge] output=%s pkg=%s target=%s compiled=%" PRIu32 " modules=%" PRIu32
                " opt=%d cpool_scans=%" PRIu64 " modules_digested=%" PRIu64 " elapsed_ms=%.2f"
                " snap_code_words=%" PRIu64 " snap_pool_bytes=%" PRIu64 "\n",
                output_object_path, package_symbol,
                target_kind == RXVM_FORGE_TARGET_WASM32 ? "wasm32" : "native",
                valid_n, unit_mod_count, st->opt_level,
                st->cpool_scans, st->modules_digested, (double)elapsed_ns / 1e6,
                has_snapshot ? snap.code_blob_size / sizeof(bin_code) : UINT64_C(0), pool_bytes);
    } else if (!ok) {
        fprintf(stderr, "ERROR: rxforge failed to emit %s\n", output_object_path);
    }

    free_forge_snapshot_builder(&snap_builder);
    for (uint32_t i = 0; i < valid_n; ++i) {
        free_decoded_arena(&arenas[i]);
    }
    free(arenas);
    free(descs);
    free(mod_metas);
    st->stats_enabled = 0;
    rxvm_jit_auto_destroy(st);
    return ok ? 0 : 2;
}

static void invalidate_if_modules_changed(rxvm_jit_auto_state *st, rxvm_context *ctx) {
    if (st->semantic_generation == ctx->semantic_generation &&
        st->module_count == ctx->num_modules)
        return;
    /* Active forged/JIT frames on the C stack own warm_frames, proc_depth, and
     * ORC code pages. Defer invalidation until jit_pin_depth returns to 0. */
    if (ctx->reaper.jit_pin_depth > 0 || st->native_scope != NULL || st->cold_ret_depth > 0)
        return;
    wait_bg_idle(st);
    for (uint32_t wi = 0; wi < st->wf_proc_count; ++wi) {
        st->wf_proc_seen[st->wf_procs[wi]] = 0;
    }
    st->wf_proc_count = 0;
    for (uint32_t ai = 0; ai < st->active_pid_count; ++ai) {
        uint32_t p = st->active_pids[ai];
        st->abi.proc_entries[p] = NULL;
        st->abi.fixed_slots[p] = NULL;
        st->abi.proc_cpools[p] = NULL;
        free(st->owned_fixed_slots[p]);
        st->owned_fixed_slots[p] = NULL;
        if (st->abi.memo_tables[p]) {
            if (auto_is_static_memo_table(st->abi.memo_tables[p])) {
                if (st->abi.memo_tables[p]->probes != 0) {
                    memset(st->abi.memo_tables[p], 0, sizeof(*st->abi.memo_tables[p]));
                }
            } else {
                free(st->abi.memo_tables[p]);
            }
            st->abi.memo_tables[p] = NULL;
        }
        st->compiled_has_deopt[p] = 0;
        if (st->abi.warm_frames[p]) {
            if (st->abi.warm_frames[p] != (void **)g_empty_warm_frame_row) {
                for (uint32_t d = 0; d < RXVM_AUTO_MAX_DEPTH; ++d) {
                    stack_frame *wf = (stack_frame *)st->abi.warm_frames[p][d];
                    if (wf) {
                        st->abi.warm_frames[p][d] = NULL;
                        wf->parent = NULL;
                        wf->interrupt_table = NULL;
                        wf->interrupt_table_owned = 0;
                        st->hooks.free_frame_fn(wf);
                    }
                }
            }
        }
        st->abi.proc_depth[p] = 0;
        if (st->procs[p].state == AUTO_PROC_COMPILED || st->procs[p].state == AUTO_PROC_COMPILING)
            st->procs[p].state = AUTO_PROC_ELIGIBLE;
    }
    st->static_memo_used = 0;
    if (st->orc_session) {
        rxvm_jit_auto_session_destroy(st->orc_session);
        st->orc_session = NULL;
    }
    st->abi.global_epoch++;
    st->mru_be_proc = NULL;
    st->mru_be_pid = UINT32_MAX;
    st->semantic_generation = ctx->semantic_generation;
    st->module_count = ctx->num_modules;
    int all_bound = bind_registered_forge_packages(st, ctx);
    if (!all_bound) {
        for (size_t mj = 0; mj < ctx->num_modules; ++mj) {
            module *m = ctx->modules[mj];
            if (!m || m->native || !m->procedures) continue;
            for (size_t pi = 0; pi < m->procedure_count; ++pi) {
                proc_runtime *pe = &m->procedures[pi];
                if (pe->frame_free_list == &pe->frame_free_list_head) {
                    (void)ensure_proc_id(st, pe);
                }
            }
        }
    }
}

void rxvm_jit_auto_on_backedge(rxvm_jit_auto_state *st, struct rxvm_context *ctx,
                               struct proc_runtime *proc) {
    if (!st || !proc || st->session_failed) return;
    if (__builtin_expect(st->mru_be_proc == proc &&
                         st->semantic_generation == ctx->semantic_generation &&
                         st->module_count == ctx->num_modules &&
                         AUTO_BG_HAS_DONE_RELAXED(st) == 0, 1)) {
        uint32_t pid = st->mru_be_pid;
        if (pid >= st->proc_count || st->procs[pid].state != AUTO_PROC_ELIGIBLE) return;
        if (st->procs[pid].backedges_seen < UINT32_MAX) st->procs[pid].backedges_seen++;
        if (st->procs[pid].heat < UINT32_MAX - 32u) st->procs[pid].heat += 16u;
        st->total_heat += 16u;
        if (__builtin_expect(st->total_heat >= st->next_epoch_heat, 0)) {
            maybe_compile_batch(st, ctx);
        }
        return;
    }
    invalidate_if_modules_changed(st, ctx);
    if (st->semantic_generation != ctx->semantic_generation ||
        st->module_count != ctx->num_modules)
        return;
    if (__builtin_expect(AUTO_BG_HAS_DONE_ACQUIRE(st) != 0, 0)) {
        drain_bg_done(st);
    }
    uint32_t pid = ensure_proc_id(st, proc);
    st->mru_be_proc = proc;
    st->mru_be_pid = pid;
    if (pid == UINT32_MAX || st->procs[pid].state != AUTO_PROC_ELIGIBLE) return;
    if (st->procs[pid].backedges_seen < UINT32_MAX) st->procs[pid].backedges_seen++;
    if (st->procs[pid].heat < UINT32_MAX - 32u) st->procs[pid].heat += 16u;
    st->total_heat += 16u;
    if (__builtin_expect(st->total_heat >= st->next_epoch_heat, 0)) {
        maybe_compile_batch(st, ctx);
    }
}

int rxvm_jit_auto_try_call(rxvm_jit_auto_state *st, struct rxvm_context *ctx,
                           struct stack_frame *caller, struct proc_runtime *callee,
                           union bin_code *call_pc, union bin_code *return_pc,
                           struct value *result_reg, int64_t count,
                           struct value *const *fixed_args, size_t arg_base,
                           unsigned call_form, struct stack_frame **out_resume_frame,
                           union bin_code **out_resume_pc, union bin_code **out_native_fault_pc,
                           struct value *out_native_signal) {
    *out_native_fault_pc = NULL;
    if (!st || !callee || !callee->binarySpace || caller->is_interrupt ||
        caller->is_interrupt_action || ctx->link_dirty ||
        ctx->initialized_module_count != ctx->num_modules) {
        return 0;
    }
    invalidate_if_modules_changed(st, ctx);
    if (__builtin_expect(AUTO_BG_HAS_DONE_ACQUIRE(st) != 0, 0)) {
        drain_bg_done(st);
    }
    int modules_deferred = (st->semantic_generation != ctx->semantic_generation ||
                            st->module_count != ctx->num_modules);
    uint32_t pid = modules_deferred
        ? lookup_existing_proc_id(st, callee)
        : ensure_proc_id(st, callee);
    if (pid == UINT32_MAX) return 0;
    int compact = st->procs[pid].has_guard_tokens;
    if (!compact && ctx->debug_mode) return 0;

    rxvm_auto_fn fn = st->abi.proc_entries[pid];
    if (!fn) {
        if (!modules_deferred && !st->session_failed && st->procs[pid].state == AUTO_PROC_ELIGIBLE) {
            if (st->procs[pid].calls_seen < UINT32_MAX) st->procs[pid].calls_seen++;
            if (st->procs[pid].heat < UINT32_MAX - 32u) st->procs[pid].heat += 16u;
            st->total_heat += 16u;
            if (__builtin_expect(st->total_heat >= st->next_epoch_heat, 0)) {
                maybe_compile_batch(st, ctx);
                fn = st->abi.proc_entries[pid];
            }
        }
        if (!fn) return 0;
    }

    /* A compact entry has no interpreter body. Its first native poll
     * observes pending signals before executing any guest instruction. */
    if (!compact && *st->abi.pending != 0) return 0;

    value *args[RXVM_AUTO_MAX_ARGS] = {0};
    int mapped_caller_window = 0;
    if (call_form == RXVM_JIT_FIXED_CALL) {
        if (count < 0 || count > RXVM_AUTO_MAX_ARGS) return 0;
        for (int64_t k = 0; k < count; ++k) {
            if (!fixed_args || !fixed_args[k]) return 0;
            args[k] = fixed_args[k];
        }
        /* CALL with a zero-argument result clears it before native entry. */
    } else if (call_form == RXVM_JIT_COUNTED_CALL) {
        if (count < 0 || count > RXVM_AUTO_MAX_ARGS) return 0;
        if (arg_base > caller->number_locals || (size_t)count > caller->number_locals - arg_base)
            return 0;
        for (int64_t k = 0; k < count; ++k) {
            value *av = caller->locals[arg_base + (size_t)k];
            if (!av) return 0;
            args[k] = av;
        }
        mapped_caller_window = 1;
    } else {
        (void)call_pc;
        return 0;
    }

    stack_frame *saved_root_caller = st->root_caller_frame;
    uint32_t saved_call_depth = st->abi.call_depth;
    int saved_ref_returned = st->ref_returned_in_run;
    uint64_t saved_num_lo = st->abi.num_lo;
    uint32_t saved_num_hi = st->abi.num_hi;
    uint8_t saved_is_builtin_mc = st->abi.is_builtin_mc;
    numeric_context *saved_dec_num_ptr = caller->decimal ? caller->decimal->num_context : NULL;
    void *saved_extra_args[RXVM_AUTO_MAX_ARGS];
    if (__builtin_expect(count > 4, 0)) {
        memcpy(saved_extra_args + 4, st->abi.extra_args + 4,
               (size_t)(count - 4) * sizeof(void *));
        for (int64_t k = 4; k < count; ++k) {
            st->abi.extra_args[k] = args[k];
        }
    }

    auto_pack_num_ctx(&caller->num_context, &st->abi.num_lo, &st->abi.num_hi);
    st->abi.is_builtin_mc = caller->decimal_is_builtin_mc ? 1u : 0u;
    st->abi.global_epoch++;
    st->root_calls_entered++;
    st->proc_root_entries[pid]++;
    st->root_caller_frame = caller;
    st->ref_returned_in_run = 0;
    st->deopt_bottom = NULL;
    st->deopt_top = NULL;
    st->pending_child = NULL;
    st->deopt_oom = 0;
    st->deopt_num_count = 0;
    st->abi.call_depth = 0;

    auto_native_scope scope = {.signal = out_native_signal, .return_pc = return_pc};
    auto_native_scope *previous_scope = st->native_scope;
    st->native_scope = &scope;
    ctx->reaper.jit_pin_depth++;
    uint64_t ret_status = fn(&st->abi, result_reg, (uint64_t)count,
                             args[0], args[1], args[2], args[3]);
    ctx->reaper.jit_pin_depth--;
    st->native_scope = previous_scope;

    int child_ref_returned = st->ref_returned_in_run;
    st->root_caller_frame = saved_root_caller;
    st->abi.call_depth = saved_call_depth;
    st->abi.num_lo = saved_num_lo;
    st->abi.num_hi = saved_num_hi;
    st->abi.is_builtin_mc = saved_is_builtin_mc;
    if (caller->decimal) {
        caller->decimal->num_context = saved_dec_num_ptr ? saved_dec_num_ptr : &caller->num_context;
    }
    st->ref_returned_in_run = saved_ref_returned | child_ref_returned;
    if (__builtin_expect(count > 4, 0)) {
        memcpy(st->abi.extra_args + 4, saved_extra_args + 4,
               (size_t)(count - 4) * sizeof(void *));
    }

    if (child_ref_returned) {
        st->hooks.mark_ref_ancestors(caller);
    }

    if (ret_status == RXVM_AUTO_OK) {
        if (--RXVM_REAPER_COUNTDOWN(ctx) == 0u) {
            rxvm_reaper_retirement_due(ctx);
        } else if (ctx->reaper.pending && !ctx->reaper.jit_pin_depth &&
                   ctx->worker.execution_depth == 1u) {
            rxvm_reaper_safe_point(ctx);
        }
        *out_resume_frame = caller;
        *out_resume_pc = return_pc;
        return 1;
    }

    if (st->deopt_oom || !st->deopt_top || !st->deopt_bottom) {
        return -1;
    }
    if (__builtin_expect(st->total_heat >= st->next_epoch_heat, 0)) {
        maybe_compile_batch(st, ctx);
    }

    st->deopt_top->parent = caller;
    st->deopt_top->return_pc = return_pc;
    st->deopt_top->return_reg = result_reg;
    st->deopt_top->caller_arg_base = mapped_caller_window
        ? (uint32_t)arg_base : UINT32_MAX;
    if (child_ref_returned) {
        st->hooks.mark_ref_ancestors(st->deopt_bottom);
    }

    for (size_t idx = st->deopt_num_count; idx > 0; --idx) {
        const deopt_num_record *nr = &st->deopt_nums[idx - 1];
        stack_frame *f = nr->frame;
        f->interrupt_table = caller->interrupt_table;
        f->interrupt_table_owned = 0;
        f->is_interrupt = caller->is_interrupt;
        f->unicode = caller->unicode;
        f->decimal = caller->decimal;
        f->decimal_is_builtin_mc = caller->decimal_is_builtin_mc;
        f->num_context = caller->num_context;
        auto_unpack_num_ctx(nr->num_lo, nr->num_hi, &f->num_context);
    }
    if (st->deopt_bottom->decimal) {
        st->deopt_bottom->decimal->num_context = &st->deopt_bottom->num_context;
        st->deopt_bottom->decimal->syncNumericContext(st->deopt_bottom->decimal);
    }

    module *deopt_mod = st->deopt_bottom->procedure->binarySpace->module;
    if (deopt_mod && deopt_mod->state < RXVM_MOD_THREADED && st->hooks.ensure_module_prepared) {
        (void)st->hooks.ensure_module_prepared(st->host_env, deopt_mod);
    }
    *out_resume_frame = st->deopt_bottom;
    *out_resume_pc = VM_MODULE_EXECUTION_BASE(deopt_mod) + st->deopt_leaf_pc;
    if (scope.instruction_error) return RXVM_JIT_INSTRUCTION_RANGE_ERROR;
    if (scope.selected_interrupt) return RXVM_JIT_SELECTED_INTERRUPT;
    if (scope.signalled) {
        *out_native_fault_pc = *out_resume_pc;
        *out_resume_pc = VM_MODULE_EXECUTION_BASE(deopt_mod) + scope.resume_pc;
    }
    return 1;
}

/* =========================================================================
 * Nano-Forge Target-Neutral IR Builder (NFG-AC-03 / NFG-AC-04 / NFG-AC-05)
 * ========================================================================= */

struct rxnano_forge_ir_arena {
    rxvm_jit_auto_state        *st;
    rxvm_auto_layout            layout;
    rxvm_auto_batch             batch;
    rxvm_auto_proc_desc        *descs;
    decoded_proc_arena         *arenas;
    uint32_t                    desc_count;
    rxnano_forge_mod_meta      *modules;
    rxnano_forge_exp_global    *exp_globals;
    rxnano_forge_proc_meta     *all_procs;
    int32_t                    *compiled_desc_idx;
    rxnano_forge_native_import *native_imports;
    char                      **native_syms_owned;
    uint32_t                    native_syms_owned_count;
    rxnano_forge_helper_site   *helper_sites;
    unsigned char              *rxg8_bytes;
};

static int nano_is_sync_helper_op(uint32_t opcode) {
    if (opcode == RXVM_AUTO_POLL_COMPACT) return 1;
    switch (opcode) {
        case OP_LOAD_REG_STRING:
        case OP_LOAD_REG_BINARY:
        case OP_SCOPY_REG_REG:
        case OP_BCOPY_REG_REG:
        case OP_COPY_REG_REG:
        case OP_MOVE_REG_REG:
        case OP_NULL_REG:
        case OP_BCLEAR_REG:
        case OP_SETFLAGS_REG_INT:
        case OP_REFEXPIRE_REG:
        case OP_REFMAKE_REG_REG:
        case OP_SAY_REG:
        case OP_SAYX_REG:
        case OP_SAY_STRING:
        case OP_SAYX_STRING:
        case OP_SAY_INT:
        case OP_SAY_CHAR:
        case OP_SEQ_REG_REG_REG:
        case OP_SNE_REG_REG_REG:
        case OP_SLT_REG_REG_REG:
        case OP_SLTE_REG_REG_REG:
        case OP_SGT_REG_REG_REG:
        case OP_SGTE_REG_REG_REG:
        case OP_REQ_REG_REG_REG:
        case OP_RNE_REG_REG_REG:
        case OP_RLT_REG_REG_REG:
        case OP_RLTE_REG_REG_REG:
        case OP_RGT_REG_REG_REG:
        case OP_RGTE_REG_REG_REG:
        case OP_RSEQ_REG_REG_REG:
        case OP_CONCAT_REG_REG_REG:
        case OP_SCONCAT_REG_REG_REG:
        case OP_CONCAT_REG_REG_STRING:
        case OP_SCONCAT_REG_REG_STRING:
        case OP_CONCAT_REG_STRING_REG:
        case OP_SCONCAT_REG_STRING_REG:
        case OP_APPEND_REG_REG:
        case OP_SAPPEND_REG_REG:
        case OP_APPENDCHAR_REG_REG:
        case OP_CONCCHAR_REG_REG_REG:
        case OP_STRLEN_REG_REG:
        case OP_STRCHAR_REG_REG_REG:
        case OP_HEXCHAR_REG_REG_REG:
        case OP_SUBSTRING_REG_REG_REG_REG:
        case OP_SUBSTCUT_REG_REG:
        case OP_TRUNC_REG_REG_REG:
        case OP_STRPOS_REG_REG_REG:
        case OP_POSCHAR_REG_REG_REG:
        case OP_PADSTR_REG_REG_REG:
        case OP_FNDBLNK_REG_REG_REG:
        case OP_FNDNBLNK_REG_REG_REG:
        case OP_STRUPPER_REG_REG:
        case OP_STRLOWER_REG_REG:
        case OP_STOI_REG_REG:
        case OP_BTOS_REG_REG:
        case OP_ITOS_REG_REG:
        case OP_FTOS_REG_REG:
        case OP_STOB_REG_REG:
        case OP_STOF_REG_REG:
        case OP_STOBIN_REG_REG:
        case OP_BINTOS_REG_REG:
        case OP_BTOD_REG_REG:
        case OP_STOD_REG_REG:
        case OP_DTOS_REG_REG:
        case OP_DTOI_REG_REG:
        case OP_DTOB_REG_REG:
        case OP_ITOD_REG_REG:
        case OP_FTOD_REG_REG:
        case OP_DTOF_REG_REG:
        case OP_FEXTR_REG_REG_REG:
        case OP_SETATTRS_REG_INT:
        case OP_SETATTRS_REG_INT_INT:
        case OP_SETATTRS_REG_REG:
        case OP_SETATTRS_REG_REG_INT:
        case OP_MINATTRS_REG_REG:
        case OP_MINATTRS_REG_INT:
        case OP_MINATTRS_REG_REG_INT:
        case OP_MINATTRS_REG_INT_INT:
        case OP_ATTRINS_REG_REG_REG:
        case OP_ATTRINS_REG_REG_INT:
        case OP_ATTRINS_REG_INT_REG:
        case OP_ATTRINS_REG_INT_INT:
        case OP_ATTRDEL_REG_REG_REG:
        case OP_ATTRDEL_REG_REG_INT:
        case OP_ATTRDEL_REG_INT_REG:
        case OP_ATTRDEL_REG_INT_INT:
        case OP_ATTRGETS_REG_INT_REG:
        case OP_ATTRGETS_REG_REG_REG:
        case OP_ATTRSETS_REG_INT_REG:
        case OP_ATTRSETS_REG_REG_REG:
        case OP_ATTRSETS_REG_INT_STRING:
        case OP_ATTRSETS_REG_REG_STRING:
        case OP_BLEN_REG_BINARY:
        case OP_GETBYTE_REG_REG_REG:
        case OP_BAPPEND_REG_REG:
        case OP_BCONCAT_REG_REG_REG:
        case OP_BRESIZE_REG_REG:
        case OP_BINEQ_REG_REG_REG:
        case OP_BINNE_REG_REG_REG:
        case OP_BCHECKRANGE_REG_REG_REG:
        case OP_BSLICE_REG_REG_REG_REG:
        case OP_BUPDATE_REG_REG_REG:
        case OP_BCOPY_REG_REG_REG:
        case OP_BCOPY_REG_BINARY_REG:
        case OP_BMOVE_REG_REG_REG:
        case OP_BMEMMOVE_REG_REG_REG:
        case OP_STEMINIT_REG:
        case OP_STEMRESET_REG_REG:
        case OP_STEMGET_REG_REG_REG:
        case OP_STEMGET2_REG_REG_REG_REG:
        case OP_STEMSET_REG_REG_REG:
        case OP_STEMSET2_REG_REG_REG_REG:
        case OP_STEMSIZE_REG_REG:
        case OP_STEMKEYAT_REG_REG_REG:
        case OP_STEMVALUEAT_REG_REG_REG:
        case OP_PARSEPLAN_REG_REG_STRING:
        case OP_JUMPI_REG_BINARY:
        case OP_JUMPS_REG_BINARY:
        case OP_JUMPR_REG_BINARY:
        case OP_OBJTYPE_REG_STRING:
        case OP_OBJUNINIT_REG_STRING:
        case OP_ISTYPE_REG_REG_STRING:
        case OP_CHECKTYPE_REG_STRING:
        case OP_TYPEOF_REG_REG:
        case OP_GETENV_REG_STRING:
        case OP_GETENV_REG_REG:
        case OP_TIME_REG:
        case OP_MTIME_REG:
        case OP_RXVERS_REG:
        case OP_READLINE_REG:
        case OP_FOPEN_REG_REG_REG:
        case OP_FCLOSE_REG_REG:
        case OP_FREADB_REG_REG_REG:
        case OP_FREADLINE_REG_REG:
        case OP_FWRITE_REG_REG:
        case OP_FWRITEB_REG_REG:
        case OP_FFLUSH_REG_REG:
        case OP_FEOF_REG_REG:
        case OP_FERROR_REG_REG:
        case OP_EXIT:
        case OP_EXIT_INT:
        case OP_EXIT_REG:
        case OP_SIGNAL_STRING:
        case OP_SIGNALT_STRING_REG:
        case OP_SIGNAL_STRING_STRING:
        case OP_SIGNAL_STRING_REG:
        case OP_SIGNALT_STRING_STRING_REG:
        case OP_SIGNAL_REG:
        case OP_SIGNAL_REG_REG:
            return 1;
        default:
            return 0;
    }
}

void rxvm_jit_auto_free_nano_ir(rxnano_forge_ir_arena *a) {
    uint32_t i;
    if (!a) return;
    if (a->arenas) {
        for (i = 0u; i < a->desc_count; i++) {
            free_decoded_arena(&a->arenas[i]);
        }
        free(a->arenas);
    }
    free(a->descs);
    free(a->modules);
    free(a->exp_globals);
    free(a->all_procs);
    free(a->compiled_desc_idx);
    if (a->native_syms_owned) {
        for (i = 0u; i < a->native_syms_owned_count; i++) {
            free(a->native_syms_owned[i]);
        }
        free(a->native_syms_owned);
    }
    free(a->native_imports);
    free(a->helper_sites);
    free(a->rxg8_bytes);
    if (a->st) {
        a->st->stats_enabled = 0;
        rxvm_jit_auto_destroy(a->st);
    }
    free(a);
}

static void fill_nano_auto_layout(rxvm_auto_layout *l, uint32_t target_kind) {
    const int is32 = (target_kind == RXVM_FORGE_TARGET_WASM32) || (sizeof(void *) == 4u);
    memset(l, 0, sizeof(*l));
    l->ptr_size                   = is32 ? 4u : 8u;
    l->sig_atomic_bits            = 32u;
    /* nano_value layout: status@0, kind@4, dec_meta@5, meta_i16@6, u.{i64,f64,dec_u64,ptr}@8 */
    l->status_offset              = 0u;
    l->dec_fast_flags_offset      = 4u;  /* kind */
    l->dec_fast_digits_offset     = 5u;  /* dec_meta */
    l->dec_fast_exp_offset        = 6u;  /* meta_i16 */
    l->int_offset                 = 8u;
    l->float_offset               = 8u;
    l->dec_fast_coeff_offset      = 8u;
    l->decimal_value_offset       = 8u;
    l->string_value_offset        = 8u;
    l->string_length_offset       = is32 ? 12u : 16u;
    l->string_chars_offset        = is32 ? 12u : 16u;
    l->binary_value_offset        = 8u;
    l->binary_length_offset       = 0u;
    l->binary_buffer_length_offset= 4u;
    l->attributes_offset          = 8u;  /* u.obj pointer */
    /* nano_obj layout: graph_mod_idx(2), num_chunks(2), type_id(4),
     * custom_type(P), num_attrs(4), max_attrs(4), attrs(P) */
    l->num_attributes_offset      = is32 ? 12u : 16u;
    l->native_ops_offset          = is32 ? 20u : 24u; /* repurposed: offsetof(nano_obj, attrs) */
    l->ref_payload_offset         = 8u;  /* u.ref pointer */
    /* nano_ref_cell layout: target(P), owner(P), next_active(P), refcount(4), owner_kind(1), valid(1) */
    l->ref_cell_target_offset     = 0u;
    l->ref_cell_state_offset      = is32 ? 17u : 29u; /* offsetof(nano_ref_cell, valid) */
    l->ref_valid_state            = 1u;
    /* rxnano_forge_wf layout: baselocals(P), owned(P), proc_id(4), owned_cnt(2), ref_flags(1) */
    l->frame_baselocals_offset    = 0u;
    l->frame_locals_offset        = is32 ? 4u : 8u;
    l->frame_ref_flags_offset     = is32 ? 14u : 22u;
    l->flag_obj_uninit            = RXFLAG_VM_OBJECT_UNINITIALIZED;
    l->flag_public_mask           = RXNF_PUBLIC_MASK;
    l->flag_readable_mask         = RXNF_READABLE_MASK;
    l->flag_private_mask          = RXNF_PRIV_MASK;
    l->utf8_valid_count_mask      = RXNF_PRIV_ASCII;
}

int rxvm_jit_auto_build_nano_ir(struct rxvm_context *ctx,
                                const rxvm_auto_vm_hooks *hooks,
                                size_t compile_mod_begin,
                                size_t compile_mod_end,
                                uint32_t llvm_target_kind,
                                int opt_level,
                                int strip_mode,
                                rxnano_forge_unit *out_unit,
                                rxnano_forge_ir_arena **out_arena) {
    static volatile sig_atomic_t dummy_pending = 0;
    rxnano_forge_ir_arena *a;
    rxvm_jit_auto_state *st;
    int32_t *mod_to_unit = NULL;
    uint8_t *in_unit_proc = NULL;
    uint8_t *reachable = NULL;
    uint8_t *indirect = NULL;
    uint32_t *bfs_q = NULL;
    const RxGraph *unique_graph = NULL;
    uint32_t unique_graph_count = 0u;
    int has_multi_init = 0;
    int used_rxg8_op = 0;
    uint32_t unit_mod_count = 0u;
    uint32_t exp_glob_cap = 0u, exp_glob_cnt = 0u;
    uint32_t total_procs = 0u;
    uint32_t main_proc_id = UINT32_MAX;
    uint32_t nat_cap = 0u, nat_cnt = 0u;
    uint32_t hs_cap = 0u, hs_cnt = 0u;
    size_t mj;

    if (out_arena) *out_arena = NULL;
    if (!ctx || !hooks || !out_unit || !out_arena) return 0;
    memset(out_unit, 0, sizeof(*out_unit));

    if (compile_mod_end > ctx->num_modules) compile_mod_end = ctx->num_modules;
    if (compile_mod_begin > compile_mod_end) compile_mod_begin = compile_mod_end;

    a = (rxnano_forge_ir_arena *)calloc(1, sizeof(*a));
    if (!a) return 0;

    st = (rxvm_jit_auto_state *)calloc(1, sizeof(*st));
    if (!st) { free(a); return 0; }
    a->st = st;
    st->nano_forge_mode = 1u;
    st->abi.pending = &dummy_pending;
    st->abi.global_epoch = 1u;
    st->ctx = ctx;
    st->hooks = *hooks;
    g_loose_cmp_text = hooks->loose_cmp_text;
    st->semantic_generation = ctx->semantic_generation;
    st->module_count = ctx->num_modules;
    st->memo_enabled = 0;
    st->async_enabled = 0;
    st->opt_level = (opt_level >= 0) ? opt_level : 2;

    mod_to_unit = (int32_t *)malloc((ctx->num_modules ? ctx->num_modules : 1u) * sizeof(int32_t));
    in_unit_proc = (uint8_t *)calloc(RXVM_AUTO_MAX_PROCS, sizeof(uint8_t));
    a->modules = (rxnano_forge_mod_meta *)calloc(
        (compile_mod_end > compile_mod_begin) ? (compile_mod_end - compile_mod_begin) : 1u,
        sizeof(*a->modules));
    if (!mod_to_unit || !in_unit_proc || !a->modules) goto fail;
    for (mj = 0u; mj < ctx->num_modules; mj++) mod_to_unit[mj] = -1;

    /* Pass 1: Assign unit module indices and compact proc_ids in proc_head chain order */
    for (mj = compile_mod_begin; mj < compile_mod_end; mj++) {
        module *m = ctx->modules[mj];
        uint32_t umod;
        uint16_t mod_proc_ord = 0u;
        int poff;
        if (!m || m->native) continue;

        umod = unit_mod_count++;
        mod_to_unit[mj] = (int32_t)umod;
        a->modules[umod].name = m->name ? m->name : "";
        a->modules[umod].num_globals = (rxn_u16)(m->segment.globals > 0 ? m->segment.globals : 0);
        a->modules[umod].init_proc_id = 0xFFFFu;
        a->modules[umod].exp_global_begin = (rxn_u16)exp_glob_cnt;
        a->modules[umod].exp_global_count = 0u;

        if (m->file && m->file->semantic_graph) {
            if (unique_graph == NULL) {
                unique_graph = m->file->semantic_graph;
                unique_graph_count = 1u;
            } else if (unique_graph != m->file->semantic_graph) {
                unique_graph_count++;
            }
        }

        /* Walk proc_head chain first so mod_proc_idx matches rxnano_load.c 1:1 */
        for (poff = m->proc_head; poff != -1 && m->segment.const_pool; ) {
            const proc_constant *pdef;
            proc_runtime *pe;
            if (poff < 0 || (size_t)poff + sizeof(proc_constant) > m->segment.const_size) break;
            pdef = (const proc_constant *)(m->segment.const_pool + (size_t)poff);
            if (pdef->base.type != PROC_CONST) break;
            pe = rxvm_get_module_runtime_procedure(m, (size_t)poff);
            if (pe && pe->frame_free_list == &pe->frame_free_list_head &&
                pe->binarySpace == &m->segment && pe->start != SIZE_MAX) {
                uint32_t pid = ensure_proc_id_at(st, pe, total_procs);
                if (pid == total_procs && pid < RXVM_AUTO_MAX_PROCS) {
                    if (total_procs >= (uint32_t)(st->proc_count ? st->proc_count : 0u)) {
                        /* ensure_proc_id_at already bumped st->proc_count */
                    }
                    in_unit_proc[pid] = 1u;
                    total_procs++;
                }
            }
            mod_proc_ord++;
            poff = pdef->next;
        }
        (void)mod_proc_ord;

        /* Walk expose_head for exposed global registers */
        for (poff = m->expose_head; poff != -1 && m->segment.const_pool; ) {
            const chameleon_constant *ce;
            if (poff < 0 || (size_t)poff + sizeof(chameleon_constant) > m->segment.const_size) break;
            ce = (const chameleon_constant *)(m->segment.const_pool + (size_t)poff);
            if (ce->type == EXPOSE_REG_CONST) {
                const expose_reg_constant *er = (const expose_reg_constant *)ce;
                if (exp_glob_cnt == exp_glob_cap) {
                    uint32_t nc = exp_glob_cap ? exp_glob_cap * 2u : 16u;
                    rxnano_forge_exp_global *ne = (rxnano_forge_exp_global *)realloc(
                        a->exp_globals, (size_t)nc * sizeof(*ne));
                    if (!ne) goto fail;
                    a->exp_globals = ne;
                    exp_glob_cap = nc;
                }
                a->exp_globals[exp_glob_cnt].sym = er->index;
                a->exp_globals[exp_glob_cnt].mod_idx = (rxn_u16)umod;
                a->exp_globals[exp_glob_cnt].global_idx = (rxn_u16)er->global_reg;
                exp_glob_cnt++;
                a->modules[umod].exp_global_count++;
                poff = er->next;
            } else if (ce->type == EXPOSE_PROC_CONST) {
                poff = ((const expose_proc_constant *)ce)->next;
            } else {
                break;
            }
        }
    }

    /* Register any external bytecode modules (if present) after total_procs */
    for (mj = 0u; mj < ctx->num_modules; mj++) {
        module *m = ctx->modules[mj];
        size_t pi;
        if ((mj >= compile_mod_begin && mj < compile_mod_end) || !m || m->native || !m->procedures)
            continue;
        for (pi = 0u; pi < m->procedure_count; pi++) {
            proc_runtime *pe = &m->procedures[pi];
            if (pe->frame_free_list == &pe->frame_free_list_head &&
                pe->binarySpace == &m->segment && pe->start != SIZE_MAX) {
                (void)ensure_proc_id(st, pe);
            }
        }
    }

    /* Build all_procs[0..total_procs-1] metadata */
    a->all_procs = (rxnano_forge_proc_meta *)calloc(total_procs ? total_procs : 1u, sizeof(*a->all_procs));
    a->compiled_desc_idx = (int32_t *)malloc((total_procs ? total_procs : 1u) * sizeof(int32_t));
    if (!a->all_procs || !a->compiled_desc_idx) goto fail;
    {
        uint32_t p;
        for (p = 0u; p < (total_procs ? total_procs : 1u); p++) a->compiled_desc_idx[p] = -1;
    }

    for (mj = compile_mod_begin; mj < compile_mod_end; mj++) {
        module *m = ctx->modules[mj];
        int32_t umod = mod_to_unit[mj];
        uint16_t ord = 0u;
        int poff;
        if (!m || m->native || umod < 0) continue;

        for (poff = m->proc_head; poff != -1 && m->segment.const_pool; ) {
            const proc_constant *pdef;
            proc_runtime *pe;
            if (poff < 0 || (size_t)poff + sizeof(proc_constant) > m->segment.const_size) break;
            pdef = (const proc_constant *)(m->segment.const_pool + (size_t)poff);
            if (pdef->base.type != PROC_CONST) break;
            pe = rxvm_get_module_runtime_procedure(m, (size_t)poff);
            if (pe && pe->frame_free_list == &pe->frame_free_list_head &&
                pe->binarySpace == &m->segment && pe->start != SIZE_MAX) {
                uint32_t pid = lookup_existing_proc_id(st, pe);
                if (pid < total_procs) {
                    rxnano_forge_proc_meta *pm = &a->all_procs[pid];
                    const auto_proc_slot *sl = &st->procs[pid];
                    pm->name             = pe->name ? pe->name : "";
                    pm->expose_sym       = NULL;
                    pm->mod_idx          = (rxn_u16)umod;
                    pm->mod_proc_idx     = ord;
                    pm->owned_locals     = (rxn_u16)sl->owned_locals;
                    pm->globals_count    = (rxn_u16)(m->segment.globals > 0 ? m->segment.globals : 0);
                    pm->arg_reg          = (rxn_u16)sl->arg_reg;
                    pm->nominal_slots    = (rxn_u16)sl->nominal_slots;
                    pm->start_word_pc    = (rxn_u32)pe->start;
                    pm->needs_warm_frame = 1u;
                    pm->has_explicit_deopt = 0u;
                    pm->is_compiled      = 0u;
                }
            }
            ord++;
            poff = pdef->next;
        }

        for (poff = m->expose_head; poff != -1 && m->segment.const_pool; ) {
            const chameleon_constant *ce;
            if (poff < 0 || (size_t)poff + sizeof(chameleon_constant) > m->segment.const_size) break;
            ce = (const chameleon_constant *)(m->segment.const_pool + (size_t)poff);
            if (ce->type == EXPOSE_PROC_CONST) {
                const expose_proc_constant *ep = (const expose_proc_constant *)ce;
                proc_runtime *pe = rxvm_get_module_runtime_procedure(m, ep->procedure);
                if (pe) {
                    uint32_t pid = lookup_existing_proc_id(st, pe);
                    if (pid < total_procs && !a->all_procs[pid].expose_sym) {
                        a->all_procs[pid].expose_sym = ep->index;
                    }
                }
                poff = ep->next;
            } else if (ce->type == EXPOSE_REG_CONST) {
                poff = ((const expose_reg_constant *)ce)->next;
            } else {
                break;
            }
        }

        /* Locate module META_INITIALIZER procedure (if any) */
        {
            int moff = m->meta_head;
            size_t visited = 0u;
            uint32_t mod_init_cnt = 0u;
            while (moff != -1 && m->segment.const_pool && visited++ <= m->segment.const_size / 8u + 1u) {
                const meta_entry *me;
                if (moff < 0 || (size_t)moff + sizeof(meta_entry) > m->segment.const_size) break;
                me = (const meta_entry *)(m->segment.const_pool + (size_t)moff);
                if (me->base.type == META_INITIALIZER &&
                    me->base.size_in_pool >= sizeof(meta_initializer_constant)) {
                    const meta_initializer_constant *ic = (const meta_initializer_constant *)me;
                    proc_runtime *ip = rxvm_get_module_runtime_procedure(m, ic->function);
                    uint32_t ipid = ip ? lookup_existing_proc_id(st, ip) : UINT32_MAX;
                    if (ipid < total_procs) {
                        if (mod_init_cnt == 0u) a->modules[umod].init_proc_id = (rxn_u16)ipid;
                        else has_multi_init = 1;
                        mod_init_cnt++;
                    } else {
                        has_multi_init = 1;
                    }
                }
                moff = me->next;
            }
        }

        if (main_proc_id == UINT32_MAX) {
            proc_runtime *entry = forge_module_main(m);
            if (entry) {
                uint32_t mpid = lookup_existing_proc_id(st, entry);
                if (mpid < total_procs) main_proc_id = mpid;
            }
        }
    }

    /* Pass 2: Reachability BFS from main + declared roots */
    {
        uint32_t cap = st->proc_count ? st->proc_count : 1u;
        forge_reachability reach;
        forge_method_marks *marks = NULL;
        int reach_ok = 1;
        uint32_t q_head;

        reachable = (uint8_t *)calloc(cap, sizeof(uint8_t));
        indirect  = (uint8_t *)calloc(cap, sizeof(uint8_t));
        bfs_q     = (uint32_t *)malloc(cap * sizeof(uint32_t));
        a->descs  = (rxvm_auto_proc_desc *)calloc(total_procs ? total_procs : 1u, sizeof(*a->descs));
        a->arenas = (decoded_proc_arena *)calloc(total_procs ? total_procs : 1u, sizeof(*a->arenas));
        if (!reachable || !indirect || !bfs_q || !a->descs || !a->arenas) goto fail;

        memset(&reach, 0, sizeof(reach));
        reach.cap       = cap;
        reach.in_unit   = in_unit_proc;
        reach.reachable = reachable;
        reach.indirect  = indirect;
        reach.queue     = bfs_q;

        if (main_proc_id < total_procs) {
            forge_enqueue(&reach, st, st->procs[main_proc_id].proc, 0u);
        } else {
            uint32_t id;
            for (id = 0u; id < total_procs; id++) {
                forge_enqueue(&reach, st, st->procs[id].proc, 0u);
            }
        }
        for (mj = compile_mod_begin; mj < compile_mod_end; mj++) {
            if (ctx->modules[mj] && !ctx->modules[mj]->native)
                forge_enqueue_declared_roots(&reach, st, ctx->modules[mj]);
        }
        forge_enqueue_task_support_roots(&reach, st, ctx);

        for (q_head = 0u; reach_ok && q_head < reach.count; q_head++) {
            uint32_t pid = bfs_q[q_head];
            const auto_proc_slot *s = &st->procs[pid];
            const proc_runtime *p = s->proc;
            const module *m = s->mod;
            const bin_code *code;
            size_t pc;
            if (!p || !m || !p->binarySpace || !m->segment.binary ||
                p->start == SIZE_MAX || p->end <= p->start || p->end > p->binarySpace->inst_size)
                continue;
            code = p->binarySpace->binary;
            for (pc = p->start; pc < p->end; ) {
                unsigned op = code[pc].instruction.opcode;
                const char *fmt;
                size_t w, fi;
                if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) break;
                fmt = g_op_info[op].fmt;
                w = fmt_word_width(fmt);
                if (pc + w > p->end) break;

                if (op == OP_METALOADEDPROCS_REG_REG || op == OP_METALOADMODULE_REG_REG)
                    reach.has_unknown_entry = 1;
                if (op == OP_METALOADDATA_REG_REG_REG)
                    reach.reads_metadata_pc = 1;
                if (op == OP_BPON || op == OP_BPON_FUNC || op == OP_SIGIGNORE_STRING ||
                    op == OP_SIGCALL_FUNC_STRING || op == OP_SIGCALLBR_ID_FUNC_STRING ||
                    op == OP_SIGTRAP_FUNC_STRING)
                    reach.has_resuming_handler = 1;
                if (op == OP_RESOLVEMETHOD_REG_REG_STRING || op == OP_RESOLVEFACTORY_REG_STRING_REG ||
                    op == OP_DCALL_REG_REG_REG) {
                    if (!reach.has_dynamic_call) {
                        reach.has_dynamic_call = 1;
                        forge_enqueue_registry_targets(&reach, st, ctx);
                    }
                    if (op == OP_RESOLVEMETHOD_REG_REG_STRING &&
                        !forge_enqueue_method(&reach, st, ctx, &marks, m, code[pc + 3u].index)) {
                        reach_ok = 0;
                        break;
                    }
                }
                for (fi = 0u; fmt[fi]; fi++) {
                    if (fmt[fi] != 'P') continue;
                    proc_runtime *cal = auto_resolve_func_operand(m, pc + 1u + fi);
                    if (cal && cal->native_invoker && rxvm_native_requires_interpreter(cal))
                        reach.has_unknown_entry = 1;
                    if (cal && cal->name && strstr(cal->name, "_rxcheckpoint.arm") != NULL)
                        reach.has_unknown_entry = 1;
                    (void)forge_enqueue(&reach, st, cal, 0u);
                }
                pc += w;
            }
        }
        if (marks) {
            size_t bi;
            for (bi = 0u; bi < ctx->graph_binding_count; bi++) free(marks[bi].members);
            free(marks);
        }
        if (!reach_ok) goto fail;

        /* Pass 3: Decode ALL reachable eligible procedures in the unit */
        {
            uint32_t pid;
            for (pid = 0u; pid < total_procs; pid++) {
                auto_proc_slot *slot = &st->procs[pid];
                size_t span;
                if (!reachable[pid] || !slot->proc || slot->state != AUTO_PROC_ELIGIBLE) continue;
                span = slot->proc->end - slot->proc->start;
                if (span > 16384u || (uint64_t)span * (slot->owned_locals + UINT64_C(1)) > 2800000u)
                    continue;
                if (decode_procedure(st, slot, &a->descs[a->desc_count], &a->arenas[a->desc_count])) {
                    rxvm_auto_proc_desc *d = &a->descs[a->desc_count];
                    a->compiled_desc_idx[pid] = (int32_t)a->desc_count;
                    a->all_procs[pid].needs_warm_frame   = d->needs_warm_frame;
                    a->all_procs[pid].has_explicit_deopt = d->has_explicit_deopt;
                    a->all_procs[pid].is_compiled        = 1u;
                    a->desc_count++;
                }
            }
        }

        /* Pass 4: Collect native RXPA imports & VM_HELPER constant-pool sites */
        {
            uint32_t di, ki;
            for (di = 0u; di < a->desc_count; di++) {
                const rxvm_auto_proc_desc *d = &a->descs[di];
                const module *m = st->procs[d->proc_id].mod;
                uint16_t umod = a->all_procs[d->proc_id].mod_idx;
                const bin_code *code = m ? m->segment.binary : NULL;
                const unsigned char *cpool = m ? m->segment.const_pool : NULL;

                for (ki = 0u; ki < d->inst_count; ki++) {
                    const rxvm_auto_inst *ins = &d->insts[ki];
                    if (ins->op == AUTO_OP_CALL_NATIVE && m && ins->aux < m->procedure_count) {
                        uint32_t lproc = ins->aux;
                        uint32_t ni;
                        int found = 0;
                        for (ni = 0u; ni < nat_cnt; ni++) {
                            if (a->native_imports[ni].mod_idx == umod &&
                                a->native_imports[ni].local_proc == lproc) {
                                found = 1;
                                break;
                            }
                        }
                        if (!found) {
                            const proc_runtime *pe = &m->procedures[lproc];
                            size_t cpoff = (pe->definition && cpool)
                                ? (size_t)((const unsigned char *)pe->definition - cpool) : 0u;
                            const char *sym = (pe->definition && cpool && cpoff < m->segment.const_size)
                                ? snap_find_imported_proc_symbol(m, pe, cpoff) : pe->name;
                            char *sym_copy;
                            char **nsyms;
                            if (!sym) sym = pe->name ? pe->name : "";
                            if (nat_cnt == nat_cap) {
                                uint32_t nc = nat_cap ? nat_cap * 2u : 16u;
                                rxnano_forge_native_import *nn = (rxnano_forge_native_import *)realloc(
                                    a->native_imports, (size_t)nc * sizeof(*nn));
                                if (!nn) goto fail;
                                a->native_imports = nn;
                                nat_cap = nc;
                            }
                            sym_copy = strdup(sym);
                            if (!sym_copy) goto fail;
                            nsyms = (char **)realloc(
                                a->native_syms_owned,
                                (size_t)(a->native_syms_owned_count + 1u) * sizeof(char *));
                            if (!nsyms) { free(sym_copy); goto fail; }
                            a->native_syms_owned = nsyms;
                            a->native_syms_owned[a->native_syms_owned_count++] = sym_copy;
                            a->native_imports[nat_cnt].mod_idx    = umod;
                            a->native_imports[nat_cnt].pad        = 0u;
                            a->native_imports[nat_cnt].local_proc = lproc;
                            a->native_imports[nat_cnt].sym        = sym_copy;
                            nat_cnt++;
                        }
                    } else if (ins->op == AUTO_OP_VM_HELPER ||
                               (ins->op == AUTO_OP_JUMP_TABLE &&
                                ins->aux < d->jump_table_count &&
                                !d->jump_tables[ins->aux].is_int_switch)) {
                        uint32_t hop = (ins->op == AUTO_OP_VM_HELPER) ? ins->aux : ins->r1;
                        uint32_t wpc = ins->pc;
                        uint32_t hi;
                        int found = 0;
                        if (hop == RXVM_AUTO_POLL_COMPACT || !code || hop >= OP_MAX_INSTRUCTIONS)
                            continue;
                        for (hi = 0u; hi < hs_cnt; hi++) {
                            if (a->helper_sites[hi].mod_idx == umod &&
                                a->helper_sites[hi].pc == wpc &&
                                a->helper_sites[hi].opcode == (rxn_u16)hop) {
                                found = 1;
                                break;
                            }
                        }
                        if (!found) {
                            rxnano_forge_helper_site hs;
                            memset(&hs, 0, sizeof(hs));
                            hs.mod_idx = umod;
                            hs.opcode  = (rxn_u16)hop;
                            hs.pc      = wpc;

                            if (hop == OP_OBJTYPE_REG_STRING || hop == OP_OBJUNINIT_REG_STRING ||
                                hop == OP_ISTYPE_REG_REG_STRING || hop == OP_CHECKTYPE_REG_STRING) {
                                size_t tid_off = (hop == OP_ISTYPE_REG_REG_STRING) ? 3u : 2u;
                                RxGraph *g = (m && m->file) ? m->file->semantic_graph : NULL;
                                const RxGraphTypeRef *tr = g
                                    ? rx_graph_type_ref(g, (RxGraphId)code[wpc + tid_off].index)
                                    : NULL;
                                hs.s1 = (tr && tr->name) ? tr->name : "";
                                hs.c1 = (rxn_i64)((tr && tr->name) ? tr->name_length : 0u);
                                used_rxg8_op = 1;
                            } else if (hop == OP_ATTRSETS_REG_INT_STRING && cpool) {
                                const string_constant *cs =
                                    (const string_constant *)(cpool + code[wpc + 3u].index);
                                hs.c1 = (rxn_i64)code[wpc + 2u].iconst;
                                hs.s1 = cs->string;
                                hs.c2 = (rxn_i64)cs->string_len;
                            } else if (hop == OP_ATTRSETS_REG_REG_STRING && cpool) {
                                const string_constant *cs =
                                    (const string_constant *)(cpool + code[wpc + 3u].index);
                                hs.s1 = cs->string;
                                hs.c2 = (rxn_i64)cs->string_len;
                            } else {
                                const char *fmt = g_op_info[hop].fmt;
                                int seen_int = 0;
                                int seen_str = 0;
                                size_t fk;
                                for (fk = 0u; fmt && fmt[fk]; fk++) {
                                    if ((fmt[fk] == 'S' || fmt[fk] == 'B' || fmt[fk] == 'D') && cpool) {
                                        const string_constant *cs =
                                            (const string_constant *)(cpool + code[wpc + fk + 1u].index);
                                        if (!seen_str) {
                                            hs.s1 = cs->string;
                                            hs.c1 = (rxn_i64)cs->string_len;
                                            seen_str = 1;
                                            if (hop == OP_LOAD_REG_STRING) {
#ifndef NUTF8
                                                hs.c2 = (cs->string_chars == cs->string_len) ? 1 : 0;
#else
                                                hs.c2 = 1;
#endif
                                            }
                                        } else {
                                            hs.s2 = cs->string;
                                            hs.c2 = (rxn_i64)cs->string_len;
                                        }
                                    } else if (fmt[fk] == 'I' || fmt[fk] == 'C') {
                                        if (!seen_int) {
                                            hs.c1 = (rxn_i64)code[wpc + fk + 1u].iconst;
                                            seen_int = 1;
                                        } else {
                                            hs.c2 = (rxn_i64)code[wpc + fk + 1u].iconst;
                                        }
                                    }
                                }
                            }

                            if (hs_cnt == hs_cap) {
                                uint32_t nc = hs_cap ? hs_cap * 2u : 32u;
                                rxnano_forge_helper_site *nh = (rxnano_forge_helper_site *)realloc(
                                    a->helper_sites, (size_t)nc * sizeof(*nh));
                                if (!nh) goto fail;
                                a->helper_sites = nh;
                                hs_cap = nc;
                            }
                            a->helper_sites[hs_cnt++] = hs;
                        }
                    }
                }
            }
        }

        /* Serialize RXG8 graph when needed by compiled OOP type checks */
        if (unique_graph && unique_graph_count == 1u && used_rxg8_op) {
            size_t glen = 0u;
            if (rx_graph_serialize(unique_graph, &a->rxg8_bytes, &glen) && a->rxg8_bytes && glen > 0u) {
                out_unit->rxg8_data = a->rxg8_bytes;
                out_unit->rxg8_size = glen;
            }
        }

        /* Pass 5: Exact deopt_free closed-world soundness check */
        {
            int df = (strip_mode != 0) &&
                     (main_proc_id < total_procs) &&
                     (a->compiled_desc_idx[main_proc_id] >= 0) &&
                     !reach.has_unknown_entry &&
                     !reach.reads_metadata_pc &&
                     !reach.has_resuming_handler &&
                     !reach.has_dynamic_call &&
                     !has_multi_init &&
                     !(used_rxg8_op && unique_graph_count > 1u);
            uint32_t pid, mi, di, ki;

            for (pid = 0u; df && pid < total_procs; pid++) {
                if (!reachable[pid]) continue;
                if (a->compiled_desc_idx[pid] < 0 ||
                    a->descs[a->compiled_desc_idx[pid]].has_explicit_deopt) {
                    df = 0;
                }
            }
            for (mi = 0u; df && mi < unit_mod_count; mi++) {
                uint16_t ipid = a->modules[mi].init_proc_id;
                if (ipid != 0xFFFFu &&
                    (ipid >= total_procs || a->compiled_desc_idx[ipid] < 0 ||
                     a->descs[a->compiled_desc_idx[ipid]].has_explicit_deopt)) {
                    df = 0;
                }
            }
            for (di = 0u; df && di < a->desc_count; di++) {
                const rxvm_auto_proc_desc *d = &a->descs[di];
                for (ki = 0u; ki < d->inst_count; ki++) {
                    const rxvm_auto_inst *ins = &d->insts[ki];
                    if (ins->op == AUTO_OP_DEOPT || ins->op == AUTO_OP_CALL_DYNAMIC) {
                        df = 0;
                        break;
                    }
                    if (ins->op == AUTO_OP_CALL_DIRECT &&
                        (ins->aux >= total_procs || a->compiled_desc_idx[ins->aux] < 0)) {
                        df = 0;
                        break;
                    }
                    if (ins->op == AUTO_OP_VM_HELPER && !nano_is_sync_helper_op(ins->aux)) {
                        df = 0;
                        break;
                    }
                }
            }
            out_unit->deopt_free = df;
        }
    }

    fill_nano_auto_layout(&a->layout, llvm_target_kind);
    memset(&a->batch, 0, sizeof(a->batch));
    a->batch.layout               = &a->layout;
    a->batch.callbacks            = &g_auto_callbacks;
    a->batch.proc_count           = a->desc_count;
    a->batch.procs                = a->descs;
    a->batch.callee_overrides_num = st->proc_overrides_num;
    a->batch.opt_level            = st->opt_level;

    out_unit->batch               = &a->batch;
    out_unit->module_count        = unit_mod_count;
    out_unit->modules             = a->modules;
    out_unit->exp_global_count    = exp_glob_cnt;
    out_unit->exp_globals         = a->exp_globals;
    out_unit->total_proc_count    = total_procs;
    out_unit->all_procs           = a->all_procs;
    out_unit->compiled_desc_idx   = a->compiled_desc_idx;
    out_unit->main_proc_id        = (main_proc_id < total_procs) ? main_proc_id : 0u;
    out_unit->native_import_count = nat_cnt;
    out_unit->native_imports      = a->native_imports;
    out_unit->helper_site_count   = hs_cnt;
    out_unit->helper_sites        = a->helper_sites;
    out_unit->llvm_target_kind    = llvm_target_kind;
    out_unit->strip_mode          = strip_mode;

    free(bfs_q);
    free(indirect);
    free(reachable);
    free(in_unit_proc);
    free(mod_to_unit);
    *out_arena = a;
    return 1;

fail:
    free(bfs_q);
    free(indirect);
    free(reachable);
    free(in_unit_proc);
    free(mod_to_unit);
    rxvm_jit_auto_free_nano_ir(a);
    return 0;
}
