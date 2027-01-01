#include "rxvmintp.h"
#include "rxvmvars.h"
#include "rxdefs.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/time.h>
#include <unistd.h>
#endif

rxvm_audit_hot_state rxvm_audit_hot = {0};
volatile sig_atomic_t rxvm_audit_prof_ticks = 0;

enum {
    AUDIT_MAX_PROCS = 8192,
    AUDIT_MEMO_WAYS = 64,
    AUDIT_EDGE_SLOTS = 16384,
    AUDIT_LOOP_SLOTS = 4096,
    AUDIT_SHADOW_MAX = 2048
};

typedef struct audit_memo_slot {
    uint64_t arg_hash;
    uint64_t res_hash;
    uint8_t valid;
} audit_memo_slot;

typedef struct audit_proc_entry {
    const proc_runtime *proc;
    size_t module_number;
    const char *module_name;
    const char *name;
    size_t start_pc;
    size_t end_pc;
    int locals;
    int is_native;
    int matches_root;

    uint64_t sample_seen_stamp;
    uint64_t excl_samples;
    uint64_t incl_samples;
    uint64_t root_excl_samples;
    uint64_t root_incl_samples;

    uint64_t calls;
    uint64_t returns;
    uint64_t root_calls;
    uint64_t recursive_calls;
    uint32_t active_depth;
    uint32_t max_depth;
    uint64_t self_insns;
    uint64_t root_self_insns;
    uint64_t subtree_insns;
    uint64_t backedges;
    uint64_t ref_dirty_returns;
    uint64_t ref_slots_scanned;

    uint64_t memo_probes;
    uint64_t memo_arg_hits;
    uint64_t memo_same_res_hits;
    uint64_t memo_diff_res_hits;
    audit_memo_slot memo[AUDIT_MEMO_WAYS];
} audit_proc_entry;

typedef struct audit_edge_slot {
    uint32_t caller_id;
    uint32_t callee_id;
    uint64_t samples;
    uint64_t root_samples;
    uint64_t calls;
    uint64_t sample_stamp;
} audit_edge_slot;

typedef struct audit_loop_slot {
    uint32_t proc_id;
    uint32_t from_pc;
    uint32_t to_pc;
    uint64_t backedges;
    uint64_t root_backedges;
} audit_loop_slot;

typedef struct audit_shadow_frame {
    const stack_frame *frame;
    uint32_t proc_id;
    uint32_t caller_id;
    value *return_reg;
    uint64_t start_insns;
    uint64_t arg_hash;
    uint8_t args_hashed;
    uint8_t outer_activation;
    uint8_t entered_root_here;
} audit_shadow_frame;

typedef struct audit_state {
    const char *output_path;
    const char *root_filter;
    int sample_enabled;
    int census_enabled;
    int hz;
    uint64_t start_ns;
    uint64_t max_insns;
    uint64_t total_samples;
    uint64_t root_samples;
    uint64_t sample_stamp;
    uint64_t total_insns;
    uint64_t root_insns;
    uint32_t root_active_depth;
    uint32_t active_proc_id;
    uint32_t active_native_id;

    size_t proc_count;
    audit_proc_entry procs[AUDIT_MAX_PROCS];
    const proc_runtime *proc_keys[AUDIT_MAX_PROCS * 2];
    uint32_t proc_ids[AUDIT_MAX_PROCS * 2];

    uint64_t opcode_samples[OP_MAX_INSTRUCTIONS + 8];
    uint64_t root_opcode_samples[OP_MAX_INSTRUCTIONS + 8];
    uint64_t opcode_counts[OP_MAX_INSTRUCTIONS + 8];
    uint64_t root_opcode_counts[OP_MAX_INSTRUCTIONS + 8];

    uint64_t copy_total, copy_scalar_only, copy_string, copy_object, copy_reference, copy_other;
    uint64_t loose_cmp_total, loose_cmp_non_numeric_ascii, loose_cmp_numeric_or_utf8;
    uint64_t ret_reg_total, ret_reg_scalar_only, ret_reg_string, ret_reg_object, ret_reg_reference;

    audit_edge_slot edges[AUDIT_EDGE_SLOTS];
    audit_loop_slot loops[AUDIT_LOOP_SLOTS];

    size_t shadow_depth;
    uint8_t pending_arg_capture;
    audit_shadow_frame shadow[AUDIT_SHADOW_MAX];
#ifndef _WIN32
    struct sigaction prev_sigprof;
    struct itimerval prev_timer;
    int timer_installed;
#endif
} audit_state;

static audit_state *g_audit = NULL;

static uint64_t audit_now_ns(void) {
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

static uint64_t fnv1a_bytes(uint64_t h, const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    for (size_t i = 0; i < len; ++i) {
        h ^= p[i];
        h *= UINT64_C(1099511628211);
    }
    return h;
}

static uint64_t fnv1a_u64(uint64_t h, uint64_t v) {
    return fnv1a_bytes(h, &v, sizeof(v));
}

static int name_matches_root(const char *proc_name, const char *filter) {
    if (!proc_name || !filter || !*filter) return 0;
    if (!strncmp(proc_name, "\xc2\xa7", 2)) proc_name += 2;
    return strcmp(proc_name, filter) == 0 || strstr(proc_name, filter) != NULL;
}

static uint32_t get_or_add_proc(const proc_runtime *proc) {
    if (!proc || !g_audit) return 0;
    const size_t mask = (AUDIT_MAX_PROCS * 2) - 1;
    size_t slot = (((uintptr_t)proc >> 4) * UINT64_C(11400714819323198485)) & mask;
    while (g_audit->proc_keys[slot]) {
        if (g_audit->proc_keys[slot] == proc) return g_audit->proc_ids[slot];
        slot = (slot + 1) & mask;
    }
    if (g_audit->proc_count + 1 >= AUDIT_MAX_PROCS) return 0;
    uint32_t id = (uint32_t)(++g_audit->proc_count);
    g_audit->proc_keys[slot] = proc;
    g_audit->proc_ids[slot] = id;
    audit_proc_entry *e = &g_audit->procs[id];
    memset(e, 0, sizeof(*e));
    e->proc = proc;
    e->name = proc->name ? proc->name : "<unnamed>";
    e->is_native = proc->binarySpace == NULL;
    e->locals = proc->locals;
    if (proc->binarySpace && proc->binarySpace->module) {
        e->module_number = proc->binarySpace->module->module_number;
        e->module_name = proc->binarySpace->module->name ? proc->binarySpace->module->name : "";
        e->start_pc = proc->start;
        e->end_pc = proc->end;
    } else {
        e->module_name = "<native>";
    }
    e->matches_root = name_matches_root(e->name, g_audit->root_filter);
    return id;
}

void rxvm_audit_modules_changed(struct rxvm_context *ctx) {
    if (!g_audit || !ctx) return;
    for (size_t m = 0; m < ctx->num_modules; ++m) {
        const module *mod = ctx->modules[m];
        if (!mod) continue;
        for (size_t p = 0; p < mod->procedure_count; ++p) {
            (void)get_or_add_proc(&mod->procedures[p]);
        }
    }
}

#ifndef _WIN32
static void audit_sigprof_handler(int sig) {
    (void)sig;
    rxvm_audit_prof_ticks++;
}
static void audit_sigalrm_handler(int sig) {
    (void)sig;
    if (g_audit) {
        fprintf(stderr, "AUDIT_WALL_TIMEOUT: insns=%" PRIu64 " active_proc=%s last_opcode=%d\n",
                g_audit->total_insns,
                (g_audit->active_proc_id < AUDIT_MAX_PROCS && g_audit->procs[g_audit->active_proc_id].name)
                    ? g_audit->procs[g_audit->active_proc_id].name : "<none>",
                (int)rxvm_audit_hot.last_opcode);
        for (size_t i = 0; i < g_audit->shadow_depth; ++i) {
            uint32_t pid = g_audit->shadow[i].proc_id;
            fprintf(stderr, "  frame[%zu]: %s\n", i, g_audit->procs[pid].name ? g_audit->procs[pid].name : "?");
        }
        rxvm_audit_vm_end(NULL, 124);
    }
    _exit(124);
}
#endif

void rxvm_audit_vm_begin(struct rxvm_context *ctx) {
    const char *out = getenv("CREXX_RXVM_AUDIT");
    if (!out || !*out) out = getenv("CREXX_RXVM_AUDIT_JSON");
    if (!out || !*out || g_audit) return;
    g_audit = (audit_state *)calloc(1, sizeof(*g_audit));
    if (!g_audit) return;
    g_audit->output_path = out;
    g_audit->root_filter = getenv("CREXX_RXVM_AUDIT_ROOT");
    const char *mode = getenv("CREXX_RXVM_AUDIT_MODE");
    if (!mode || !*mode || strcmp(mode, "both") == 0) {
        g_audit->sample_enabled = 1;
        g_audit->census_enabled = 1;
    } else if (strcmp(mode, "sample") == 0) {
        g_audit->sample_enabled = 1;
    } else if (strcmp(mode, "census") == 0) {
        g_audit->census_enabled = 1;
    }
    const char *hz_env = getenv("CREXX_RXVM_AUDIT_HZ");
    g_audit->hz = (hz_env && atoi(hz_env) > 0) ? atoi(hz_env) : 4000;
    const char *max_env = getenv("CREXX_RXVM_AUDIT_MAX_INSNS");
    g_audit->max_insns = max_env ? strtoull(max_env, NULL, 10) : 0;
    g_audit->start_ns = audit_now_ns();

    rxvm_audit_modules_changed(ctx);
    rxvm_audit_hot.enabled = 1;
    rxvm_audit_hot.census = g_audit->census_enabled;
    rxvm_audit_prof_ticks = 0;

#ifndef _WIN32
    if (g_audit->sample_enabled) {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = audit_sigprof_handler;
        sa.sa_flags = SA_RESTART;
        sigemptyset(&sa.sa_mask);
        if (sigaction(SIGPROF, &sa, &g_audit->prev_sigprof) == 0) {
            long usec = 1000000L / g_audit->hz;
            if (usec < 50) usec = 50;
            struct itimerval it;
            it.it_interval.tv_sec = 0;
            it.it_interval.tv_usec = (suseconds_t)usec;
            it.it_value = it.it_interval;
            if (setitimer(ITIMER_PROF, &it, &g_audit->prev_timer) == 0) {
                g_audit->timer_installed = 1;
            }
        }
    }
    const char *wall_env = getenv("CREXX_RXVM_AUDIT_WALL_SEC");
    if (wall_env && atoi(wall_env) > 0) {
        signal(SIGALRM, audit_sigalrm_handler);
        alarm((unsigned int)atoi(wall_env));
    }
#endif
}

static audit_edge_slot *lookup_edge(uint32_t caller_id, uint32_t callee_id) {
    const size_t mask = AUDIT_EDGE_SLOTS - 1;
    size_t h = (((uint64_t)caller_id * 1315423911u) ^ ((uint64_t)callee_id * 2654435761u)) & mask;
    for (size_t probe = 0; probe < 16; ++probe) {
        audit_edge_slot *s = &g_audit->edges[(h + probe) & mask];
        if (!s->callee_id || (s->caller_id == caller_id && s->callee_id == callee_id)) {
            s->caller_id = caller_id;
            s->callee_id = callee_id;
            return s;
        }
    }
    return NULL;
}

void rxvm_audit_on_tick(const struct stack_frame *frame, const struct module *mod,
                        const void *pc, int opcode) {
    (void)mod;
    (void)pc;
    sig_atomic_t ticks = rxvm_audit_prof_ticks;
    rxvm_audit_prof_ticks = 0;
    if (!g_audit || ticks <= 0) return;
    uint64_t weight = (uint64_t)ticks;
    g_audit->total_samples += weight;
    const uint64_t stamp = ++g_audit->sample_stamp;

    int in_root = 0;
    if (g_audit->root_filter && *g_audit->root_filter) {
        for (const stack_frame *f = frame; f; f = f->parent) {
            uint32_t id = get_or_add_proc(f->procedure);
            if (id && g_audit->procs[id].matches_root) {
                in_root = 1;
                break;
            }
        }
    }
    if (in_root) g_audit->root_samples += weight;

    int clamped_op = (opcode >= 0 && opcode < OP_MAX_INSTRUCTIONS + 8) ? opcode : 0;
    g_audit->opcode_samples[clamped_op] += weight;
    if (in_root) g_audit->root_opcode_samples[clamped_op] += weight;

    uint32_t inner_id = g_audit->active_native_id ? g_audit->active_native_id
                                                  : (frame ? get_or_add_proc(frame->procedure) : 0);
    if (inner_id) {
        g_audit->procs[inner_id].excl_samples += weight;
        if (in_root) g_audit->procs[inner_id].root_excl_samples += weight;
        if (g_audit->active_native_id && frame) {
            g_audit->procs[inner_id].incl_samples += weight;
            if (in_root) g_audit->procs[inner_id].root_incl_samples += weight;
            uint32_t caller_id = get_or_add_proc(frame->procedure);
            audit_edge_slot *edge = caller_id ? lookup_edge(caller_id, inner_id) : NULL;
            if (edge && edge->sample_stamp != stamp) {
                edge->sample_stamp = stamp;
                edge->samples += weight;
                if (in_root) edge->root_samples += weight;
            }
        }
    }

    uint32_t child_id = 0;
    for (const stack_frame *f = frame; f; f = f->parent) {
        uint32_t id = get_or_add_proc(f->procedure);
        if (id) {
            audit_proc_entry *p = &g_audit->procs[id];
            if (p->sample_seen_stamp != stamp) {
                p->sample_seen_stamp = stamp;
                p->incl_samples += weight;
                if (in_root) p->root_incl_samples += weight;
            }
            if (child_id) {
                audit_edge_slot *edge = lookup_edge(id, child_id);
                if (edge && edge->sample_stamp != stamp) {
                    edge->sample_stamp = stamp;
                    edge->samples += weight;
                    if (in_root) edge->root_samples += weight;
                }
            }
            child_id = id;
        }
    }
}

static int value_is_scalar_only(const value *v) {
    return v && v->kind <= RXVM_VAL_DEC_FAST && !rxvm_val_has_ref_target(v);
}

static uint64_t hash_value_state(uint64_t h, const value *v, int *ok) {
    const rxvm_reference_cell *ref_cell;
    if (!v) { *ok = 0; return h; }
    h = fnv1a_u64(h, v->status.all_type_flags);
    h = fnv1a_u64(h, (uint64_t)v->kind);
    if (rxvm_value_native_ops(v)) { *ok = 0; return h; }
    ref_cell = rxvm_reference_value_payload(v);
    if (ref_cell) {
        h = fnv1a_u64(h, ref_cell->id);
        h = fnv1a_u64(h, (uint64_t)ref_cell->state);
        return fnv1a_u64(h, (uintptr_t)ref_cell->target);
    }
    if (rxvm_num_attrs(v) || rxvm_value_object_type(v)) {
        h = fnv1a_u64(h, (uintptr_t)v);
        h = fnv1a_u64(h, (uintptr_t)rxvm_attrs(v));
        return fnv1a_u64(h, rxvm_num_attrs(v));
    }
    if (v->kind == RXVM_VAL_INT64) {
        return fnv1a_u64(h, (uint64_t)rxvm_get_int(v));
    }
    if (v->kind == RXVM_VAL_FLOAT64) {
        uint64_t fbits = 0;
        double fv = rxvm_get_float(v);
        memcpy(&fbits, &fv, sizeof(fbits));
        return fnv1a_u64(h, fbits);
    }
    if (v->kind == RXVM_VAL_DEC_FAST) {
        h = fnv1a_u64(h, v->u.dec_fast_coeff);
        h = fnv1a_u64(h, (uint64_t)v->val_flags);
        return fnv1a_u64(h, (uint64_t)(uint16_t)v->meta_i16);
    }
    if (v->kind == RXVM_VAL_STR || v->kind == RXVM_VAL_CSTR) {
        size_t slen = rxvm_str_len(v);
        size_t cap = slen < 64u ? slen : 64u;
        h = fnv1a_u64(h, slen);
        if (cap) h = fnv1a_bytes(h, rxvm_str_ptr(v), cap);
        return h;
    }
    if (v->kind == RXVM_VAL_BIN || v->kind == RXVM_VAL_STEM || v->kind == RXVM_VAL_DEC_HEAP) {
        *ok = 0;
    }
    return h;
}

static void retire_shadow_frame(audit_shadow_frame *sf, int normal_return) {
    audit_proc_entry *p = &g_audit->procs[sf->proc_id];
    if (normal_return) {
        p->returns++;
        if (sf->return_reg) {
            g_audit->ret_reg_total++;
            if (value_is_scalar_only(sf->return_reg)) g_audit->ret_reg_scalar_only++;
            else if (rxvm_reference_value_payload(sf->return_reg)) g_audit->ret_reg_reference++;
            else if (rxvm_num_attrs(sf->return_reg)) g_audit->ret_reg_object++;
            else if (rxvm_str_len(sf->return_reg)) g_audit->ret_reg_string++;
        }
    }
    if (sf->outer_activation) {
        p->subtree_insns += (g_audit->total_insns - sf->start_insns);
    }
    if (p->active_depth > 0) p->active_depth--;
    if (sf->entered_root_here && g_audit->root_active_depth > 0) {
        g_audit->root_active_depth--;
    }
    if (normal_return && sf->args_hashed) {
        int ok = 1;
        uint64_t rhash = sf->return_reg
            ? hash_value_state(UINT64_C(14695981039346656037), sf->return_reg, &ok)
            : UINT64_C(0x9e3779b97f4a7c15);
        if (ok) {
            p->memo_probes++;
            audit_memo_slot *slot = &p->memo[(sf->arg_hash >> 12) & (AUDIT_MEMO_WAYS - 1)];
            if (slot->valid && slot->arg_hash == sf->arg_hash) {
                p->memo_arg_hits++;
                if (slot->res_hash == rhash) p->memo_same_res_hits++;
                else p->memo_diff_res_hits++;
            }
            slot->valid = 1;
            slot->arg_hash = sf->arg_hash;
            slot->res_hash = rhash;
        }
    }
}

void rxvm_audit_on_frame_activate(struct stack_frame *frame, size_t mod_num,
                                  size_t index, rxvm_transition_reason reason) {
    (void)mod_num;
    (void)index;
    if (!g_audit || !frame) return;
    uint32_t id = get_or_add_proc(frame->procedure);
    g_audit->active_proc_id = id;
    g_audit->pending_arg_capture = 0;

    if (reason == RXVM_TRANSITION_CALL || reason == RXVM_TRANSITION_EXTERNAL_ENTRY) {
        uint32_t caller_id = (g_audit->shadow_depth > 0)
            ? g_audit->shadow[g_audit->shadow_depth - 1].proc_id : 0;
        if (id) {
            audit_proc_entry *p = &g_audit->procs[id];
            p->calls++;
            if (g_audit->root_active_depth > 0 || p->matches_root) p->root_calls++;
            if (p->active_depth > 0) p->recursive_calls++;
            p->active_depth++;
            if (p->active_depth > p->max_depth) p->max_depth = p->active_depth;
            if (caller_id) {
                audit_edge_slot *edge = lookup_edge(caller_id, id);
                if (edge) edge->calls++;
            }
            if (g_audit->shadow_depth < AUDIT_SHADOW_MAX) {
                audit_shadow_frame *sf = &g_audit->shadow[g_audit->shadow_depth++];
                sf->frame = frame;
                sf->proc_id = id;
                sf->caller_id = caller_id;
                sf->return_reg = frame->return_reg;
                sf->start_insns = g_audit->total_insns;
                sf->arg_hash = 0;
                sf->args_hashed = 0;
                sf->outer_activation = (p->active_depth == 1);
                sf->entered_root_here = 0;
                if (p->matches_root) {
                    g_audit->root_active_depth++;
                    sf->entered_root_here = 1;
                }
                if (frame->number_args <= 4) {
                    g_audit->pending_arg_capture = 1;
                }
            }
        }
    } else if (reason == RXVM_TRANSITION_RETURN) {
        if (g_audit->shadow_depth > 0) {
            audit_shadow_frame *top = &g_audit->shadow[g_audit->shadow_depth - 1];
            if (top->frame != frame) {
                retire_shadow_frame(top, 1);
                g_audit->shadow_depth--;
            }
        }
        while (g_audit->shadow_depth > 0 &&
               g_audit->shadow[g_audit->shadow_depth - 1].frame != frame) {
            retire_shadow_frame(&g_audit->shadow[g_audit->shadow_depth - 1], 0);
            g_audit->shadow_depth--;
        }
    } else if (reason == RXVM_TRANSITION_INTERRUPT_ENTRY) {
        while (g_audit->shadow_depth > 0 &&
               g_audit->shadow[g_audit->shadow_depth - 1].frame != frame &&
               g_audit->shadow[g_audit->shadow_depth - 1].frame != frame->parent) {
            retire_shadow_frame(&g_audit->shadow[g_audit->shadow_depth - 1], 0);
            g_audit->shadow_depth--;
        }
    }
}

static int looks_non_numeric_ascii(const char *s, size_t len) {
    if (len == 0) return 1;
    unsigned char c = (unsigned char)s[0];
    if (c >= 0x80 || c <= ' ' || (c >= '0' && c <= '9') ||
        c == '+' || c == '-' || c == '.' || c == ',' ||
        c == 'i' || c == 'I' || c == 'n' || c == 'N')
        return 0;
    return 1;
}

void rxvm_audit_on_inst_begin(struct stack_frame *frame, const struct module *mod,
                              size_t index, int opcode, struct value *const *locals) {
    (void)index;
    if (!g_audit) return;
    if (__builtin_expect(g_audit->pending_arg_capture, 0)) {
        g_audit->pending_arg_capture = 0;
        if (frame && g_audit->shadow_depth > 0) {
            audit_shadow_frame *sf = &g_audit->shadow[g_audit->shadow_depth - 1];
            if (sf->frame == frame && frame->procedure && frame->procedure->binarySpace) {
                size_t arg_base = (size_t)frame->procedure->locals +
                                  (size_t)frame->procedure->binarySpace->globals + 1;
                int ok = 1;
                uint64_t h = fnv1a_u64(UINT64_C(14695981039346656037), frame->number_args);
                for (size_t i = 0; i < frame->number_args && ok; ++i) {
                    if (arg_base + i >= frame->number_locals) { ok = 0; break; }
                    h = hash_value_state(h, frame->locals[arg_base + i], &ok);
                }
                if (ok) {
                    sf->arg_hash = h;
                    sf->args_hashed = 1;
                }
            }
        }
    }

    g_audit->total_insns++;
    if (__builtin_expect(g_audit->max_insns != 0 && g_audit->total_insns >= g_audit->max_insns, 0)) {
        rxvm_audit_vm_end(NULL, 124);
        fflush(NULL);
        _exit(124);
    }
    const int in_root = g_audit->root_active_depth > 0;
    if (in_root) g_audit->root_insns++;

    int clamped = (opcode >= 0 && opcode < OP_MAX_INSTRUCTIONS + 8) ? opcode : 0;
    g_audit->opcode_counts[clamped]++;
    if (in_root) g_audit->root_opcode_counts[clamped]++;

    uint32_t pid = g_audit->active_proc_id;
    if (!pid && frame) pid = g_audit->active_proc_id = get_or_add_proc(frame->procedure);
    if (pid) {
        g_audit->procs[pid].self_insns++;
        if (in_root) g_audit->procs[pid].root_self_insns++;
    }

    if (opcode == OP_COPY_REG_REG && locals && mod && mod->segment.binary) {
        const bin_code *inst = mod->segment.binary + index;
        const value *src = locals[inst[2].index];
        g_audit->copy_total++;
        if (value_is_scalar_only(src)) g_audit->copy_scalar_only++;
        else if (src && rxvm_reference_value_payload(src)) g_audit->copy_reference++;
        else if (src && rxvm_num_attrs(src)) g_audit->copy_object++;
        else if (src && rxvm_str_len(src)) g_audit->copy_string++;
        else g_audit->copy_other++;
    } else if ((opcode == OP_REQ_REG_REG_STRING || opcode == OP_RNE_REG_REG_STRING) &&
               locals && mod && mod->segment.binary) {
        const bin_code *inst = mod->segment.binary + index;
        const value *lhs = locals[inst[2].index];
        const string_constant *rhs = (const string_constant *)(mod->segment.const_pool + inst[3].index);
        g_audit->loose_cmp_total++;
        if (lhs && rhs && looks_non_numeric_ascii(rxvm_str_ptr(lhs), rxvm_str_len(lhs)) &&
            looks_non_numeric_ascii(rhs->string, rhs->string_len)) {
            g_audit->loose_cmp_non_numeric_ascii++;
        } else {
            g_audit->loose_cmp_numeric_or_utf8++;
        }
    } else if ((opcode == OP_RET_REG || opcode == OP_RET_INT || opcode == OP_RET) &&
               frame && (frame->reference_lifetime_flags & 1u) && pid) {
        g_audit->procs[pid].ref_dirty_returns++;
        g_audit->procs[pid].ref_slots_scanned += (uint64_t)rxvm_owned_local_count(frame->procedure) + 1u;
    }
}

void rxvm_audit_on_backedge(struct stack_frame *frame, size_t mod_num,
                            size_t from_pc, size_t to_pc) {
    (void)mod_num;
    if (!g_audit) return;
    uint32_t pid = g_audit->active_proc_id;
    if (!pid && frame) pid = get_or_add_proc(frame->procedure);
    if (pid) g_audit->procs[pid].backedges++;

    const size_t mask = AUDIT_LOOP_SLOTS - 1;
    size_t h = (((uint64_t)pid * 2654435761u) ^ ((uint64_t)to_pc * 40503u) ^ from_pc) & mask;
    for (size_t probe = 0; probe < 16; ++probe) {
        audit_loop_slot *s = &g_audit->loops[(h + probe) & mask];
        if (!s->proc_id || (s->proc_id == pid && s->from_pc == (uint32_t)from_pc &&
                            s->to_pc == (uint32_t)to_pc)) {
            s->proc_id = pid;
            s->from_pc = (uint32_t)from_pc;
            s->to_pc = (uint32_t)to_pc;
            s->backedges++;
            if (g_audit->root_active_depth > 0) s->root_backedges++;
            break;
        }
    }
}

void rxvm_audit_on_native_begin(const struct proc_runtime *proc) {
    if (!g_audit || !proc) return;
    uint32_t id = get_or_add_proc(proc);
    g_audit->active_native_id = id;
    if (id && g_audit->census_enabled) {
        g_audit->procs[id].calls++;
        if (g_audit->root_active_depth > 0) g_audit->procs[id].root_calls++;
        if (g_audit->active_proc_id) {
            audit_edge_slot *edge = lookup_edge(g_audit->active_proc_id, id);
            if (edge) edge->calls++;
        }
    }
}

void rxvm_audit_on_native_end(const struct stack_frame *frame) {
    if (!g_audit) return;
    if (__builtin_expect(rxvm_audit_prof_ticks != 0, 0)) {
        rxvm_audit_on_tick(frame, NULL, NULL, (int)rxvm_audit_hot.last_opcode);
    }
    g_audit->active_native_id = 0;
}

static void json_escape(FILE *out, const char *s) {
    fputc('"', out);
    for (; s && *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { fputc('\\', out); fputc(c, out); }
        else if (c < 0x20) fprintf(out, "\\u%04x", c);
        else fputc(c, out);
    }
    fputc('"', out);
}

static const char *opcode_names[OP_MAX_INSTRUCTIONS + 8] = {
#define X(NAME, OPCODE, FMT, FLOW, FLAGS, DESC) [OP_##NAME] = #NAME,
#include "rxops.h"
#undef X
};

void rxvm_audit_vm_end(struct rxvm_context *ctx, int result) {
    (void)ctx;
    if (!g_audit) return;
#ifndef _WIN32
    if (g_audit->timer_installed) {
        setitimer(ITIMER_PROF, &g_audit->prev_timer, NULL);
        sigaction(SIGPROF, &g_audit->prev_sigprof, NULL);
        g_audit->timer_installed = 0;
    }
#endif
    while (g_audit->shadow_depth > 0) {
        retire_shadow_frame(&g_audit->shadow[--g_audit->shadow_depth], 0);
    }
    uint64_t elapsed_ns = audit_now_ns() - g_audit->start_ns;
    FILE *out = fopen(g_audit->output_path, "w");
    if (out) {
        fprintf(out, "{\n");
        fprintf(out, "  \"result\": %d,\n", result);
        fprintf(out, "  \"elapsed_ns\": %" PRIu64 ",\n", elapsed_ns);
        fprintf(out, "  \"sample_enabled\": %d,\n", g_audit->sample_enabled);
        fprintf(out, "  \"census_enabled\": %d,\n", g_audit->census_enabled);
        fprintf(out, "  \"root_filter\": ");
        json_escape(out, g_audit->root_filter ? g_audit->root_filter : "");
        fprintf(out, ",\n");
        fprintf(out, "  \"total_samples\": %" PRIu64 ",\n", g_audit->total_samples);
        fprintf(out, "  \"root_samples\": %" PRIu64 ",\n", g_audit->root_samples);
        fprintf(out, "  \"total_insns\": %" PRIu64 ",\n", g_audit->total_insns);
        fprintf(out, "  \"root_insns\": %" PRIu64 ",\n", g_audit->root_insns);
        fprintf(out, "  \"value_shapes\": {\"copy_total\": %" PRIu64 ", \"copy_scalar\": %" PRIu64
                     ", \"copy_string\": %" PRIu64 ", \"copy_object\": %" PRIu64
                     ", \"copy_reference\": %" PRIu64 ", \"loose_cmp_total\": %" PRIu64
                     ", \"loose_cmp_fast_ascii\": %" PRIu64 ", \"ret_reg_total\": %" PRIu64
                     ", \"ret_reg_scalar\": %" PRIu64 ", \"ret_reg_string\": %" PRIu64
                     ", \"ret_reg_object\": %" PRIu64 ", \"ret_reg_reference\": %" PRIu64 "},\n",
                g_audit->copy_total, g_audit->copy_scalar_only, g_audit->copy_string,
                g_audit->copy_object, g_audit->copy_reference, g_audit->loose_cmp_total,
                g_audit->loose_cmp_non_numeric_ascii, g_audit->ret_reg_total,
                g_audit->ret_reg_scalar_only, g_audit->ret_reg_string,
                g_audit->ret_reg_object, g_audit->ret_reg_reference);

        fprintf(out, "  \"procedures\": [\n");
        int first = 1;
        for (size_t i = 1; i <= g_audit->proc_count; ++i) {
            const audit_proc_entry *p = &g_audit->procs[i];
            if (!p->calls && !p->incl_samples && !p->excl_samples && !p->self_insns) continue;
            if (!first) fprintf(out, ",\n");
            first = 0;
            fprintf(out, "    {\"id\": %zu, \"module_id\": %zu, \"module\": ", i, p->module_number);
            json_escape(out, p->module_name);
            fprintf(out, ", \"name\": ");
            json_escape(out, p->name);
            fprintf(out, ", \"start_pc\": %zu, \"end_pc\": %zu, \"inst_span\": %zu, \"locals\": %d, \"native\": %d"
                         ", \"excl_samples\": %" PRIu64 ", \"incl_samples\": %" PRIu64
                         ", \"root_excl_samples\": %" PRIu64 ", \"root_incl_samples\": %" PRIu64
                         ", \"calls\": %" PRIu64 ", \"returns\": %" PRIu64 ", \"root_calls\": %" PRIu64
                         ", \"recursive_calls\": %" PRIu64 ", \"max_depth\": %u"
                         ", \"self_insns\": %" PRIu64 ", \"root_self_insns\": %" PRIu64
                         ", \"subtree_insns\": %" PRIu64 ", \"backedges\": %" PRIu64
                         ", \"ref_dirty_returns\": %" PRIu64 ", \"ref_slots_scanned\": %" PRIu64
                         ", \"memo_probes\": %" PRIu64 ", \"memo_arg_hits\": %" PRIu64
                         ", \"memo_same_res_hits\": %" PRIu64 ", \"memo_diff_res_hits\": %" PRIu64 "}",
                    p->start_pc, p->end_pc, p->end_pc > p->start_pc ? p->end_pc - p->start_pc : 0,
                    p->locals, p->is_native,
                    p->excl_samples, p->incl_samples, p->root_excl_samples, p->root_incl_samples,
                    p->calls, p->returns, p->root_calls, p->recursive_calls, p->max_depth,
                    p->self_insns, p->root_self_insns, p->subtree_insns, p->backedges,
                    p->ref_dirty_returns, p->ref_slots_scanned,
                    p->memo_probes, p->memo_arg_hits, p->memo_same_res_hits, p->memo_diff_res_hits);
        }
        fprintf(out, "\n  ],\n");

        fprintf(out, "  \"opcodes\": [\n");
        first = 1;
        for (int op = 0; op < OP_MAX_INSTRUCTIONS + 8; ++op) {
            if (!g_audit->opcode_counts[op] && !g_audit->opcode_samples[op]) continue;
            if (!first) fprintf(out, ",\n");
            first = 0;
            const char *nm = opcode_names[op] ? opcode_names[op] : "PRIVATE_OR_UNKNOWN";
            fprintf(out, "    {\"opcode\": %d, \"name\": ", op);
            json_escape(out, nm);
            fprintf(out, ", \"samples\": %" PRIu64 ", \"root_samples\": %" PRIu64
                         ", \"count\": %" PRIu64 ", \"root_count\": %" PRIu64 "}",
                    g_audit->opcode_samples[op], g_audit->root_opcode_samples[op],
                    g_audit->opcode_counts[op], g_audit->root_opcode_counts[op]);
        }
        fprintf(out, "\n  ],\n");

        fprintf(out, "  \"edges\": [\n");
        first = 1;
        for (size_t i = 0; i < AUDIT_EDGE_SLOTS; ++i) {
            const audit_edge_slot *e = &g_audit->edges[i];
            if (!e->callee_id || (!e->samples && !e->calls)) continue;
            if (!first) fprintf(out, ",\n");
            first = 0;
            fprintf(out, "    {\"caller\": %u, \"callee\": %u, \"samples\": %" PRIu64
                         ", \"root_samples\": %" PRIu64 ", \"calls\": %" PRIu64 "}",
                    e->caller_id, e->callee_id, e->samples, e->root_samples, e->calls);
        }
        fprintf(out, "\n  ],\n");

        fprintf(out, "  \"loops\": [\n");
        first = 1;
        for (size_t i = 0; i < AUDIT_LOOP_SLOTS; ++i) {
            const audit_loop_slot *l = &g_audit->loops[i];
            if (!l->proc_id || !l->backedges) continue;
            if (!first) fprintf(out, ",\n");
            first = 0;
            fprintf(out, "    {\"proc\": %u, \"to_pc\": %u, \"from_pc\": %u, \"backedges\": %" PRIu64
                         ", \"root_backedges\": %" PRIu64 "}",
                    l->proc_id, l->to_pc, l->from_pc, l->backedges, l->root_backedges);
        }
        fprintf(out, "\n  ]\n}\n");
        fclose(out);
    }

    rxvm_audit_hot.enabled = 0;
    rxvm_audit_hot.census = 0;
    free(g_audit);
    g_audit = NULL;
}
