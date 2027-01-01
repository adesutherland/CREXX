/* cREXX License (MIT). Mandatory core RXPA bindings for heap-handle root
 * enumeration (_rxroots) and merged 1-bit clause checkpoints (_rxcheckpoint).
 * Binutils compiles this file with DECL_ONLY=1 for compiler/linker catalogues. */
#ifndef DECL_ONLY
#define rxpa_getnativepayload rxvm_getnativepayload
#define rxpa_setnativepayload rxvm_setnativepayload
#define rxpa_isinitialized rxvm_isinitialized
#define rxpa_setint rxvm_setint
#define rxpa_getint rxvm_getint
#define rxpa_setstring rxvm_setstring
#define rxpa_getstring rxvm_getstring
#define rxpa_addfunc_for_plugin rxvm_addfunc_for_plugin
#define rxpa_addclass rxvm_addclass
#define rxpa_addmember rxvm_addmember
#define rxpa_register_static_plugin_manifest_v2 rxvm_register_static_plugin_manifest_v2
#endif

#include "../rxpa/crexxpa.h"
#include "rxvmroots.h"

#ifdef DECL_ONLY
const char rxvm_roots_provider_id[] = "rxroots";
const char rxvm_checkpoint_provider_id[] = "rxcheckpoint";
const rxvm_core_func_binding rxvm_roots_bindings[] = {
    { "rxroots", "_rxroots.collect_handles", ".int", "expose out=.binary" },
    { "rxcheckpoint", "_rxcheckpoint.arm", ".int", "symbol=.string" },
    { "rxcheckpoint", "_rxcheckpoint.pending", ".int", "" }
};
const size_t rxvm_roots_binding_count =
    sizeof(rxvm_roots_bindings) / sizeof(rxvm_roots_bindings[0]);
#else

#include "rxvmintp.h"
#include "rxvmvars.h"
#include "rxvmlinkindex.h"
#include "rxvmfiber.h"
#include "rxflags.h"
#include <stdlib.h>
#include <string.h>
#if !defined(CREXX_VM_SINGLE_THREADED)
#if defined(_WIN32)
#include <windows.h>
#else
#include <pthread.h>
#endif
#endif

extern int rxvm_host_run_checkpoint_procedure(rxvm_context *context,
                                              proc_runtime *procedure);

typedef struct rxvm_ptr_set {
    const value **slots;
    size_t capacity;
    size_t count;
} rxvm_ptr_set;

static int ptr_set_init(rxvm_ptr_set *set, size_t initial_cap) {
    size_t cap = 64u;
    while (cap < initial_cap) cap <<= 1u;
    set->slots = (const value **)calloc(cap, sizeof(const value *));
    if (!set->slots) return 0;
    set->capacity = cap;
    set->count = 0u;
    return 1;
}

static void ptr_set_free(rxvm_ptr_set *set) {
    free((void *)set->slots);
    set->slots = NULL;
    set->capacity = 0u;
    set->count = 0u;
}

/* Returns 1 if newly inserted, 0 if already present, -1 on OOM. */
static int ptr_set_insert(rxvm_ptr_set *set, const value *ptr) {
    if (!ptr) return 0;
    if ((set->count + 1u) * 2u >= set->capacity) {
        size_t new_cap = set->capacity ? (set->capacity << 1u) : 64u;
        const value **new_slots = (const value **)calloc(new_cap, sizeof(const value *));
        if (!new_slots) return -1;
        size_t mask = new_cap - 1u;
        for (size_t i = 0; i < set->capacity; ++i) {
            const value *old = set->slots[i];
            if (!old) continue;
            size_t h = (((uintptr_t)old >> 4u) * (size_t)11400714819323198485ULL) & mask;
            while (new_slots[h]) h = (h + 1u) & mask;
            new_slots[h] = old;
        }
        free((void *)set->slots);
        set->slots = new_slots;
        set->capacity = new_cap;
    }
    size_t mask = set->capacity - 1u;
    size_t h = (((uintptr_t)ptr >> 4u) * (size_t)11400714819323198485ULL) & mask;
    while (set->slots[h]) {
        if (set->slots[h] == ptr) return 0;
        h = (h + 1u) & mask;
    }
    set->slots[h] = ptr;
    set->count++;
    return 1;
}

static void clear_value_heap_handles_rec(value *v, int depth) {
    if (!v || depth > 32) return;
    v->status.all_type_flags &= ~RXFLAG_HEAP_HANDLE;
    if (rxvm_attrs(v) && rxvm_num_attrs(v) > 0u) {
        value **attrs = rxvm_attrs(v);
        size_t nattrs = rxvm_num_attrs(v);
        for (size_t i = 0; i < nattrs; ++i) {
            clear_value_heap_handles_rec(attrs[i], depth + 1);
        }
    } else if (v->kind == RXVM_VAL_STEM && v->u.stem) {
        clear_value_heap_handles_rec(&v->u.stem->def_val, depth + 1);
        clear_value_heap_handles_rec(&v->u.stem->values, depth + 1);
    }
}

void rxvm_clear_frame_heap_handles(stack_frame *frame) {
    if (!frame || !frame->procedure || !frame->baselocals) return;
    if (!(frame->reference_lifetime_flags & RXVM_FRAME_HEAP_HANDLE_DIRTY)) return;
    size_t owned = (size_t)rxvm_owned_local_count(frame->procedure);
    for (size_t i = 0; i < owned && i < frame->number_locals; ++i) {
        clear_value_heap_handles_rec(frame->baselocals[i], 0);
    }
    frame->reference_lifetime_flags &= (unsigned char)~RXVM_FRAME_HEAP_HANDLE_DIRTY;
}

typedef struct rxvm_root_collector {
    rxvm_ptr_set visited;
    rxinteger *handles;
    size_t count;
    size_t capacity;
    int oom;
} rxvm_root_collector;

static void collector_visit_value(rxvm_root_collector *c, const value *v) {
    if (!v || c->oom) return;
    int ins = ptr_set_insert(&c->visited, v);
    if (ins < 0) {
        c->oom = 1;
        return;
    }
    if (ins == 0) return;

    uint32_t flags = v->status.all_type_flags;
    if ((flags & RXFLAG_HEAP_HANDLE) != 0u &&
        (flags & RXFLAG_VM_OBJECT_UNINITIALIZED) == 0u &&
        rxvm_num_attrs(v) == 0u && !rxvm_value_object_type(v)) {
        if (c->count == c->capacity) {
            size_t new_cap = c->capacity ? (c->capacity << 1u) : 32u;
            rxinteger *grown = (rxinteger *)realloc(c->handles, new_cap * sizeof(rxinteger));
            if (!grown) {
                c->oom = 1;
                return;
            }
            c->handles = grown;
            c->capacity = new_cap;
        }
        c->handles[c->count++] = rxvm_get_int(v);
    }

    if (rxvm_attrs(v) && rxvm_num_attrs(v) > 0u &&
        (flags & RXFLAG_VM_OBJECT_UNINITIALIZED) == 0u) {
        value **attrs = rxvm_attrs(v);
        size_t nattrs = rxvm_num_attrs(v);
        for (size_t i = 0; i < nattrs; ++i) {
            collector_visit_value(c, attrs[i]);
            if (c->oom) return;
        }
    } else if (v->kind == RXVM_VAL_STEM && v->u.stem) {
        collector_visit_value(c, &v->u.stem->def_val);
        if (c->oom) return;
        collector_visit_value(c, &v->u.stem->values);
        if (c->oom) return;
    }
}

static void collector_visit_single_frame(stack_frame *frame, void *userdata) {
    rxvm_root_collector *c = (rxvm_root_collector *)userdata;
    if (!frame || c->oom) return;
    size_t owned = frame->procedure ? (size_t)rxvm_owned_local_count(frame->procedure) : 0u;
    size_t globals = (frame->procedure && frame->procedure->binarySpace)
                     ? (size_t)frame->procedure->binarySpace->globals : 0u;
    size_t live_slots = frame->procedure
                        ? (owned + globals + 1u + frame->number_args)
                        : frame->number_locals;
    if (live_slots > frame->number_locals) live_slots = frame->number_locals;
    if (frame->locals) {
        for (size_t i = 0; i < live_slots; ++i) {
            collector_visit_value(c, frame->locals[i]);
            if (c->oom) return;
        }
    }
    if (frame->baselocals && frame->procedure) {
        for (size_t i = 0; i < owned && i < frame->number_locals; ++i) {
            collector_visit_value(c, frame->baselocals[i]);
            if (c->oom) return;
        }
    }
}

static void collector_visit_frame_chain(stack_frame *top, void *userdata) {
    for (stack_frame *f = top; f; f = f->parent) {
        collector_visit_single_frame(f, userdata);
    }
}

PROCEDURE(rxroots_collect_handles) {
    rxvm_context *ctx = rxvm_active_context_current();
    if (NUM_ARGS != 1 || !_arg || !ARG0 || !ctx) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "_rxroots.collect_handles requires expose out=.binary")
    }
    value *out_bin = (value *)ARG0;

    rxvm_root_collector c;
    memset(&c, 0, sizeof(c));
    if (!ptr_set_init(&c.visited, 64u)) {
        RETURNSIGNAL(SIGNAL_FAILURE, "Cannot allocate heap-handle root visited set")
    }
    /* Exclude the output buffer cell itself from root collection. */
    (void)ptr_set_insert(&c.visited, out_bin);

    /* 1. Active interpreter frame chains across all nested C callout scopes. */
    for (rxvm_diagnostic_callout_scope *s = ctx->active.diagnostic_callout;
         s && !c.oom; s = s->previous) {
        collector_visit_frame_chain(s->frame, &c);
    }

    /* 2. Active JIT / rxforge AOT warm frames on the C stack. */
    if (!c.oom && ctx->active_jit_state && ctx->active_jit_scan_frames) {
        ctx->active_jit_scan_frames(ctx->active_jit_state,
                                    collector_visit_single_frame, &c);
    }

    /* 3. Suspended (RUNNABLE and PARKED) rxfiber frame chains. */
    if (!c.oom && ctx->fibers) {
        rxvm_fiber_scan_frames(ctx, collector_visit_frame_chain, &c);
    }

    /* 4. Loaded module globals. */
    for (size_t m = 0; !c.oom && m < ctx->num_modules; ++m) {
        module *mod = ctx->modules[m];
        if (!mod || !mod->globals || mod->segment.globals <= 0) continue;
        size_t gcount = (size_t)mod->segment.globals;
        for (size_t g = 0; g < gcount && !c.oom; ++g) {
            collector_visit_value(&c, mod->globals[g]);
        }
    }

    ptr_set_free(&c.visited);
    if (c.oom) {
        free(c.handles);
        RETURNSIGNAL(SIGNAL_FAILURE, "Out of memory collecting heap-handle roots")
    }
    if (set_binary(out_bin, c.handles, c.count * sizeof(rxinteger)) != 0) {
        free(c.handles);
        RETURNSIGNAL(SIGNAL_FAILURE, "Cannot publish heap-handle root buffer")
    }
    free(c.handles);
    RETURNINT((rxinteger)c.count);
    RESETSIGNAL
}

static proc_runtime *resolve_checkpoint_symbol(rxvm_context *ctx,
                                               const char *sym,
                                               size_t len) {
    if (!ctx || !sym || !len) return NULL;
    if (sym[0] == '.') {
        sym++;
        len--;
    }
    if (!len) return NULL;
    proc_runtime *p = rxvm_link_index_resolve_procedure(ctx, NULL, sym, len);
    if (p && p->binarySpace && p->start != SIZE_MAX) return p;
    /* Fallback to exposed / local procedure runtime names across loaded modules. */
    for (size_t m = 0; m < ctx->num_modules; ++m) {
        module *mod = ctx->modules[m];
        if (!mod || !mod->procedures) continue;
        for (size_t i = 0; i < mod->procedure_count; ++i) {
            proc_runtime *cand = &mod->procedures[i];
            if (!cand->name || !cand->binarySpace || cand->start == SIZE_MAX) continue;
            if (strlen(cand->name) == len && memcmp(cand->name, sym, len) == 0) {
                return cand;
            }
        }
    }
    return NULL;
}

void rxvm_checkpoint_disarm_context(rxvm_context *context) {
    if (!context) return;
    context->checkpoint_armed = 0u;
    if (context->active.pending_interrupts) {
        rxvm_signal_pending_and(context->active.pending_interrupts,
                                (sig_atomic_t)~RXVM_ATTN_CHECKPOINT);
    }
}

void rxvm_roots_free_context(rxvm_context *context) {
    if (!context) return;
    rxvm_checkpoint_disarm_context(context);
    free(context->checkpoint_symbol);
    context->checkpoint_symbol = NULL;
    context->checkpoint_proc = NULL;
    context->checkpoint_generation = 0u;
    context->checkpoint_active = 0u;
}

int rxvm_checkpoint_is_armed(const rxvm_context *context) {
    return context && context->checkpoint_armed != 0u;
}

PROCEDURE(rxcheckpoint_arm) {
    rxvm_context *ctx = rxvm_active_context_current();
    if (NUM_ARGS != 1 || !_arg || !ARG0 || !ctx) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "_rxcheckpoint.arm requires symbol=.string")
    }
    const value *sym_val = (const value *)ARG0;
    const char *sym = rxvm_str_ptr(sym_val);
    size_t len = rxvm_str_len(sym_val);

    if (!sym || len == 0u) {
        rxvm_checkpoint_disarm_context(ctx);
        RETURNINT(0);
        RESETSIGNAL
        return;
    }

    proc_runtime *target = NULL;
    if (ctx->checkpoint_symbol &&
        ctx->checkpoint_proc &&
        ctx->checkpoint_generation == ctx->semantic_generation &&
        strlen(ctx->checkpoint_symbol) == len &&
        memcmp(ctx->checkpoint_symbol, sym, len) == 0) {
        target = ctx->checkpoint_proc;
    } else {
        target = resolve_checkpoint_symbol(ctx, sym, len);
        if (!target) {
            RETURNINT(-1);
            RESETSIGNAL
            return;
        }
        char *copy = (char *)malloc(len + 1u);
        if (!copy) {
            RETURNSIGNAL(SIGNAL_FAILURE, "Out of memory arming checkpoint symbol")
        }
        memcpy(copy, sym, len);
        copy[len] = '\0';
        free(ctx->checkpoint_symbol);
        ctx->checkpoint_symbol = copy;
        ctx->checkpoint_proc = target;
        ctx->checkpoint_generation = ctx->semantic_generation;
    }

    ctx->checkpoint_armed = 1u;
    if (!ctx->checkpoint_active && ctx->active.pending_interrupts) {
        rxvm_signal_pending_or(ctx->active.pending_interrupts, RXVM_ATTN_CHECKPOINT);
    }
    RETURNINT(1);
    RESETSIGNAL
}

PROCEDURE(rxcheckpoint_pending) {
    rxvm_context *ctx = rxvm_active_context_current();
    RETURNINT(ctx && ctx->checkpoint_armed ? 1 : 0);
    RESETSIGNAL
}

int rxvm_checkpoint_poll(rxvm_context *context, stack_frame *current_frame) {
    if (!context) return 0;
    if (context->active.pending_interrupts) {
        rxvm_signal_pending_and(context->active.pending_interrupts,
                                (sig_atomic_t)~RXVM_ATTN_CHECKPOINT);
    }
    if (!context->checkpoint_armed) return 0;
    /* Defer re-entrant delivery while already inside a checkpoint callback or
     * signal handler; the attention bit will be re-asserted on exit. */
    if (context->checkpoint_active || (current_frame && current_frame->is_interrupt)) {
        return 0;
    }

    proc_runtime *target = context->checkpoint_proc;
    if (!target || context->checkpoint_generation != context->semantic_generation) {
        if (context->checkpoint_symbol) {
            target = resolve_checkpoint_symbol(context,
                                               context->checkpoint_symbol,
                                               strlen(context->checkpoint_symbol));
            context->checkpoint_proc = target;
            context->checkpoint_generation = context->semantic_generation;
        }
    }
    context->checkpoint_armed = 0u;
    if (!target) return 0;

    context->checkpoint_active = 1u;
    int status = rxvm_host_run_checkpoint_procedure(context, target);
    context->checkpoint_active = 0u;

    if (context->checkpoint_armed && context->active.pending_interrupts) {
        rxvm_signal_pending_or(context->active.pending_interrupts, RXVM_ATTN_CHECKPOINT);
    }
    return status;
}

static uint32_t rxroots_proc_caps(const char *name) {
    return name ? RXPA_PROCEDURE_CAP_PROCESS_REENTRANT : 0u;
}

static const rxpa_plugin_manifest_v2 rxroots_manifest_v2 = {
    sizeof(rxpa_plugin_manifest_v2),
    RXPA_PLUGIN_MANIFEST_ABI_V2,
    "rxroots",
    rxroots_proc_caps,
    0, 0, 0, 0, 0
};

static const rxpa_plugin_manifest_v2 rxcheckpoint_manifest_v2 = {
    sizeof(rxpa_plugin_manifest_v2),
    RXPA_PLUGIN_MANIFEST_ABI_V2,
    "rxcheckpoint",
    rxroots_proc_caps,
    0, 0, 0, 0, 0
};

static void register_roots_and_checkpoint(void) {
    rxpa_register_static_plugin_manifest_v2(&rxroots_manifest_v2);
    rxpa_register_static_plugin_manifest_v2(&rxcheckpoint_manifest_v2);
    rxpa_addfunc_for_plugin("rxroots", rxroots_collect_handles,
                            "_rxroots.collect_handles", "b", ".int", "expose out=.binary");
    rxpa_addfunc_for_plugin("rxcheckpoint", rxcheckpoint_arm,
                            "_rxcheckpoint.arm", "b", ".int", "symbol=.string");
    rxpa_addfunc_for_plugin("rxcheckpoint", rxcheckpoint_pending,
                            "_rxcheckpoint.pending", "b", ".int", "");
}

#if defined(CREXX_VM_SINGLE_THREADED)
void rxvm_roots_init(void) {
    static int initialized;
    if (!initialized) {
        register_roots_and_checkpoint();
        initialized = 1;
    }
}
#elif defined(_WIN32)
static INIT_ONCE roots_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK init_roots_win32(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once; (void)param; (void)ctx;
    register_roots_and_checkpoint();
    return TRUE;
}
void rxvm_roots_init(void) {
    (void)InitOnceExecuteOnce(&roots_once, init_roots_win32, NULL, NULL);
}
#else
static pthread_once_t roots_once = PTHREAD_ONCE_INIT;
void rxvm_roots_init(void) {
    (void)pthread_once(&roots_once, register_roots_and_checkpoint);
}
#endif

#endif
