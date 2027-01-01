/* cREXX License (MIT). Portable C99 intra-context cooperative frame fibers (rxfiber).
 * Zero OS threads, zero atomics: works identically across rxtvm, rxbvm, rxlean,
 * rxwasm/WASI, and rxforge while keeping struct value (168 B) and stack_frame
 * (176 B) unchanged. */
#include "rxvmfiber.h"
#include "rxvmintp.h"
#include "rxvmvars.h"
#include "rxvmroots.h"
#include "rxflags.h"
#include <stdlib.h>
#include <string.h>
#if !defined(CREXX_VM_NO_CLOCK)
#if defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif
#endif

extern stack_frame *rxvm_fiber_host_alloc_frame(proc_runtime *procedure,
                                                int no_args,
                                                stack_frame *template_parent);
extern void rxvm_fiber_host_free_frame(stack_frame *frame);
extern void rxvm_fiber_host_free_root_args(stack_frame *frame);
extern int rxvm_fiber_host_own_interrupt_table(stack_frame *frame);
extern uint64_t rxvm_fiber_host_monotonic_ns(rxvm_context *context);
extern void rxvm_fiber_host_mark_ref_ancestors(stack_frame *frame);

typedef enum rxvm_fiber_state {
    RXVM_FIBER_UNUSED = 0,
    RXVM_FIBER_ACTIVE = 1,
    RXVM_FIBER_RUNNABLE = 2,
    RXVM_FIBER_PARKED = 3,
    RXVM_FIBER_TERMINATED = 4
} rxvm_fiber_state;

typedef struct rxvm_fiber_entry {
    int64_t id;
    rxvm_fiber_state state;
    unsigned char is_primary;
    stack_frame *top_frame;
    stack_frame *root_frame;
    size_t resume_pc_index;
    size_t status_reg_index;
    int64_t wake_tag;
    uint64_t deadline_ns;
    uint32_t next_q; /* UINT32_MAX when not at tail/in runnable queue */
} rxvm_fiber_entry;

typedef struct rxvm_fiber_table {
    rxvm_fiber_entry *entries;
    uint32_t count;
    uint32_t capacity;
    uint32_t active_idx;
    uint32_t rq_head;
    uint32_t rq_tail;
    uint32_t rq_count;
    int64_t next_id;
    int primary_rc;
    unsigned char primary_returned;
} rxvm_fiber_table;

static stack_frame *find_root_frame(stack_frame *top) {
    stack_frame *f = top;
    while (f && f->parent) f = f->parent;
    return f;
}

static rxvm_fiber_table *fiber_ensure_table(rxvm_context *context,
                                            stack_frame *active_frame) {
    if (!context || !active_frame) return NULL;
    if (context->fibers) return context->fibers;

    rxvm_fiber_table *tbl = (rxvm_fiber_table *)calloc(1u, sizeof(*tbl));
    if (!tbl) return NULL;
    tbl->capacity = 8u;
    tbl->entries = (rxvm_fiber_entry *)calloc(tbl->capacity, sizeof(*tbl->entries));
    if (!tbl->entries) {
        free(tbl);
        return NULL;
    }
    tbl->rq_head = UINT32_MAX;
    tbl->rq_tail = UINT32_MAX;
    tbl->rq_count = 0u;
    tbl->next_id = 1;
    tbl->active_idx = 0u;
    tbl->count = 1u;

    rxvm_fiber_entry *prim = &tbl->entries[0];
    prim->id = 1;
    prim->state = RXVM_FIBER_ACTIVE;
    prim->is_primary = 1u;
    prim->top_frame = active_frame;
    prim->root_frame = find_root_frame(active_frame);
    prim->resume_pc_index = 0u;
    prim->status_reg_index = SIZE_MAX;
    prim->next_q = UINT32_MAX;

    context->fibers = tbl;
    return tbl;
}

static uint32_t fiber_alloc_slot(rxvm_fiber_table *tbl) {
    for (uint32_t i = 1u; i < tbl->count; ++i) {
        if (tbl->entries[i].state == RXVM_FIBER_TERMINATED ||
            tbl->entries[i].state == RXVM_FIBER_UNUSED) {
            memset(&tbl->entries[i], 0, sizeof(tbl->entries[i]));
            tbl->entries[i].next_q = UINT32_MAX;
            tbl->entries[i].status_reg_index = SIZE_MAX;
            return i;
        }
    }
    if (tbl->count == tbl->capacity) {
        uint32_t new_cap = tbl->capacity ? (tbl->capacity << 1u) : 8u;
        rxvm_fiber_entry *grown = (rxvm_fiber_entry *)realloc(
            tbl->entries, (size_t)new_cap * sizeof(*grown));
        if (!grown) return UINT32_MAX;
        memset(grown + tbl->capacity, 0,
               (size_t)(new_cap - tbl->capacity) * sizeof(*grown));
        tbl->entries = grown;
        tbl->capacity = new_cap;
    }
    uint32_t idx = tbl->count++;
    memset(&tbl->entries[idx], 0, sizeof(tbl->entries[idx]));
    tbl->entries[idx].next_q = UINT32_MAX;
    tbl->entries[idx].status_reg_index = SIZE_MAX;
    return idx;
}

static void rq_push(rxvm_fiber_table *tbl, uint32_t idx) {
    rxvm_fiber_entry *e = &tbl->entries[idx];
    e->state = RXVM_FIBER_RUNNABLE;
    e->next_q = UINT32_MAX;
    if (tbl->rq_tail == UINT32_MAX) {
        tbl->rq_head = idx;
        tbl->rq_tail = idx;
    } else {
        tbl->entries[tbl->rq_tail].next_q = idx;
        tbl->rq_tail = idx;
    }
    tbl->rq_count++;
}

static uint32_t rq_pop(rxvm_fiber_table *tbl) {
    if (tbl->rq_head == UINT32_MAX) return UINT32_MAX;
    uint32_t idx = tbl->rq_head;
    rxvm_fiber_entry *e = &tbl->entries[idx];
    tbl->rq_head = e->next_q;
    if (tbl->rq_head == UINT32_MAX) tbl->rq_tail = UINT32_MAX;
    e->next_q = UINT32_MAX;
    tbl->rq_count--;
    return idx;
}

static int fiber_check_c_boundary(const rxvm_context *context,
                                  const stack_frame *frame,
                                  const char **out_error_msg) {
    if (!context || !frame) {
        if (out_error_msg) *out_error_msg = "Invalid VM execution context for fiber operation";
        return RXSIGNAL_FAILURE;
    }
    if (context->worker.execution_depth > 1u ||
        frame->is_interrupt != 0u ||
        frame->invocation != NULL) {
        if (out_error_msg) {
            *out_error_msg = "Cannot park, switch, or detach fiber across active native C callback boundary";
        }
        return RXSIGNAL_FAILURE;
    }
    return 0;
}

static void fiber_sleep_until_ns(const rxvm_context *context,
                                 uint64_t now_ns,
                                 uint64_t target_ns) {
    (void)context;
#if !defined(CREXX_VM_NO_CLOCK)
    if (target_ns <= now_ns) return;
    uint64_t diff_ns = target_ns - now_ns;
    /* Cap single sleep slice to 5 ms so external interrupts remain responsive. */
    if (diff_ns > UINT64_C(5000000)) diff_ns = UINT64_C(5000000);
#if defined(_WIN32)
    DWORD ms = (DWORD)((diff_ns + UINT64_C(999999)) / UINT64_C(1000000));
    if (ms == 0) ms = 1;
    Sleep(ms);
#else
    struct timespec req;
    req.tv_sec = (time_t)(diff_ns / UINT64_C(1000000000));
    req.tv_nsec = (long)(diff_ns % UINT64_C(1000000000));
    (void)nanosleep(&req, NULL);
#endif
#else
    (void)now_ns;
    (void)target_ns;
#endif
}

static void fiber_promote_expired_timers(rxvm_context *context,
                                         rxvm_fiber_table *tbl,
                                         uint64_t *out_earliest_deadline) {
    uint64_t earliest = 0u;
    uint64_t now_ns = 0u;
    int have_now = 0;

    for (uint32_t i = 0u; i < tbl->count; ++i) {
        rxvm_fiber_entry *e = &tbl->entries[i];
        if (e->state != RXVM_FIBER_PARKED || e->deadline_ns == 0u) continue;
        if (!have_now) {
            now_ns = rxvm_fiber_host_monotonic_ns(context);
            have_now = 1;
        }
        if (now_ns >= e->deadline_ns) {
            e->wake_tag = 0;
            e->deadline_ns = 0u;
            if (e->top_frame && e->top_frame->locals &&
                e->status_reg_index < e->top_frame->number_locals) {
                set_int(e->top_frame->locals[e->status_reg_index], RXVM_FIBER_TIMEOUT);
            }
            e->status_reg_index = SIZE_MAX;
            rq_push(tbl, i);
        } else if (earliest == 0u || e->deadline_ns < earliest) {
            earliest = e->deadline_ns;
        }
    }
    if (out_earliest_deadline) *out_earliest_deadline = earliest;
}

/* Select next ACTIVE fiber from runnable queue or wait on earliest timer.
 * Returns:
 *   0 = switched to a runnable fiber (*out_frame, *out_pc_index)
 *   1 = all fibers terminated cleanly
 *   RXSIGNAL_FAILURE = deterministic deadlock (no runnable fibers and no timers) */
static int fiber_select_next(rxvm_context *context,
                             rxvm_fiber_table *tbl,
                             stack_frame **out_frame,
                             size_t *out_pc_index,
                             const char **out_error_msg) {
    for (;;) {
        uint64_t earliest = 0u;
        fiber_promote_expired_timers(context, tbl, &earliest);
        uint32_t next_idx = rq_pop(tbl);
        if (next_idx != UINT32_MAX) {
            rxvm_fiber_entry *next = &tbl->entries[next_idx];
            next->state = RXVM_FIBER_ACTIVE;
            tbl->active_idx = next_idx;
            *out_frame = next->top_frame;
            *out_pc_index = next->resume_pc_index;
            return 0;
        }

        if (earliest != 0u) {
            if (context->active.pending_interrupts &&
                (*context->active.pending_interrupts & (sig_atomic_t)~RXVM_ATTN_CHECKPOINT) != 0) {
                /* Wake earliest parked fiber so external OS signal (e.g. SIGINT) is delivered. */
                for (uint32_t i = 0u; i < tbl->count; ++i) {
                    rxvm_fiber_entry *e = &tbl->entries[i];
                    if (e->state == RXVM_FIBER_PARKED && e->deadline_ns == earliest) {
                        e->wake_tag = 0;
                        e->deadline_ns = 0u;
                        if (e->top_frame && e->top_frame->locals &&
                            e->status_reg_index < e->top_frame->number_locals) {
                            set_int(e->top_frame->locals[e->status_reg_index], RXVM_FIBER_TIMEOUT);
                        }
                        e->status_reg_index = SIZE_MAX;
                        e->state = RXVM_FIBER_ACTIVE;
                        tbl->active_idx = i;
                        *out_frame = e->top_frame;
                        *out_pc_index = e->resume_pc_index;
                        return 0;
                    }
                }
            }
            uint64_t now_ns = rxvm_fiber_host_monotonic_ns(context);
            if (now_ns == 0u || now_ns >= earliest) continue;
            fiber_sleep_until_ns(context, now_ns, earliest);
            continue;
        }

        /* No runnable fibers and no timed waiters: check if any PARKED fibers remain. */
        int any_parked = 0;
        for (uint32_t i = 0u; i < tbl->count; ++i) {
            if (tbl->entries[i].state == RXVM_FIBER_PARKED) {
                any_parked = 1;
                break;
            }
        }
        if (!any_parked) {
            return 1; /* All fibers terminated cleanly! */
        }
        if (out_error_msg) {
            *out_error_msg = "Fiber deadlock: all live fibers are parked with no runnable fibers or timers";
        }
        return RXSIGNAL_FAILURE;
    }
}

int rxvm_fiber_fork_reply(rxvm_context *context,
                          stack_frame **io_frame,
                          size_t child_next_pc_index,
                          size_t status_reg_idx,
                          size_t child_id_reg_idx,
                          rxinteger mode,
                          value *payload_val,
                          size_t *out_next_pc_index,
                          const char **out_error_msg) {
    stack_frame *child_frame = io_frame ? *io_frame : NULL;
    value *status_cell = (child_frame && status_reg_idx < child_frame->number_locals)
                         ? child_frame->locals[status_reg_idx] : NULL;
    if (mode != RXVM_FIBER_FORK_REPLY_PARENT_FIRST &&
        mode != RXVM_FIBER_FORK_REPLY_CHILD_FIRST) {
        if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_INVALID_MODE);
        if (out_error_msg) *out_error_msg = "Invalid FIBERFORK REPLY mode (must be 0 or 1)";
        return RXSIGNAL_INVALID_ARGUMENTS;
    }
    int berr = fiber_check_c_boundary(context, child_frame, out_error_msg);
    if (berr != 0) {
        if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_C_PINNED);
        return berr;
    }
    if (!child_frame->parent || child_frame == context->c_entry_root_frame) {
        if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_NO_CALLER);
        if (out_error_msg) *out_error_msg = "FIBERFORK REPLY requires an active caller frame";
        return RXSIGNAL_FAILURE;
    }

    rxvm_fiber_table *tbl = fiber_ensure_table(context, child_frame);
    if (!tbl) {
        if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_NO_MEMORY);
        if (out_error_msg) *out_error_msg = "Out of memory initializing fiber scheduler";
        return RXSIGNAL_FAILURE;
    }
    uint32_t child_idx = fiber_alloc_slot(tbl);
    if (child_idx == UINT32_MAX) {
        if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_NO_MEMORY);
        if (out_error_msg) *out_error_msg = "Out of memory allocating detached REPLY fiber";
        return RXSIGNAL_FAILURE;
    }

    /* Snapshot payload before detaching or writing child status/id registers. */
    stack_frame *parent_frame = child_frame->parent;
    module *parent_mod = parent_frame->procedure->binarySpace->module;
    bin_code *parent_base = VM_MODULE_EXECUTION_BASE(parent_mod);
    size_t parent_resume_pc = (size_t)(child_frame->return_pc - parent_base);

    if (child_frame->return_reg && payload_val) {
        const rxvm_native_payload_ops *rops = rxvm_value_native_ops(payload_val);
        int ref_res = (child_frame->reference_lifetime_flags & 1u) ||
                      rxvm_reference_value_payload(payload_val) != 0 ||
                      rxvm_val_has_ref_target(payload_val) ||
                      rxvm_num_attrs(payload_val) != 0u ||
                      (rops && rops->copy);
        int handle_res = (payload_val->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u;
        copy_value(child_frame->return_reg, payload_val);
        if (ref_res) rxvm_fiber_host_mark_ref_ancestors(parent_frame);
        if (handle_res) parent_frame->reference_lifetime_flags |= RXVM_FRAME_HEAP_HANDLE_DIRTY;
    }

    /* Give detached child frame private ownership of its interrupt table and
     * clone its incoming argument cells a1..aN so parent frame mutations/exit
     * cannot corrupt child arguments and free_external_entry_arguments cleans cleanly. */
    if (!rxvm_fiber_host_own_interrupt_table(child_frame)) {
        tbl->entries[child_idx].state = RXVM_FIBER_TERMINATED;
        if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_NO_MEMORY);
        if (out_error_msg) *out_error_msg = "Out of memory detaching fiber signal table";
        return RXSIGNAL_FAILURE;
    }

    size_t locals_n = (size_t)child_frame->procedure->locals;
    size_t globals_n = child_frame->procedure->binarySpace
                       ? (size_t)child_frame->procedure->binarySpace->globals : 0u;
    size_t a1_base = locals_n + globals_n + 1u;
    value **cloned_args = NULL;
    if (child_frame->number_args > 0u) {
        cloned_args = (value **)calloc(child_frame->number_args, sizeof(value *));
        if (!cloned_args) {
            tbl->entries[child_idx].state = RXVM_FIBER_TERMINATED;
            if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_NO_MEMORY);
            if (out_error_msg) *out_error_msg = "Out of memory detaching fiber arguments";
            return RXSIGNAL_FAILURE;
        }
        for (size_t k = 0; k < child_frame->number_args; ++k) {
            cloned_args[k] = value_f();
            if (!cloned_args[k]) {
                for (size_t j = 0; j < k; ++j) value_free(cloned_args[j]);
                free(cloned_args);
                tbl->entries[child_idx].state = RXVM_FIBER_TERMINATED;
                if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_NO_MEMORY);
                if (out_error_msg) *out_error_msg = "Out of memory cloning fiber argument cell";
                return RXSIGNAL_FAILURE;
            }
            if (a1_base + k < child_frame->number_locals && child_frame->baselocals[a1_base + k]) {
                copy_value(cloned_args[k], child_frame->baselocals[a1_base + k]);
            }
        }
        for (size_t k = 0; k < child_frame->number_args; ++k) {
            value *old_arg = (a1_base + k < child_frame->number_locals)
                             ? child_frame->baselocals[a1_base + k] : NULL;
            if (a1_base + k < child_frame->number_locals) {
                child_frame->baselocals[a1_base + k] = cloned_args[k];
                child_frame->locals[a1_base + k] = cloned_args[k];
            }
            if (old_arg) {
                for (size_t r = 0; r < locals_n; ++r) {
                    if (child_frame->locals[r] == old_arg) {
                        child_frame->locals[r] = cloned_args[k];
                    }
                }
            }
        }
        free(cloned_args);
    }

    /* Snapshot any remaining caller-borrowed local links into child's own baselocals. */
    for (size_t r = 0; r < locals_n; ++r) {
        if (child_frame->locals[r] != child_frame->baselocals[r]) {
            int is_own_slot = 0;
            for (size_t s = 0; s < child_frame->number_locals; ++s) {
                if (child_frame->locals[r] == child_frame->baselocals[s]) {
                    is_own_slot = 1;
                    break;
                }
            }
            if (!is_own_slot && child_frame->locals[r]) {
                copy_value(child_frame->baselocals[r], child_frame->locals[r]);
                if (child_frame->baselocals[r]->status.all_type_flags & RXFLAG_HEAP_HANDLE) {
                    child_frame->reference_lifetime_flags |= RXVM_FRAME_HEAP_HANDLE_DIRTY;
                }
                child_frame->locals[r] = child_frame->baselocals[r];
            }
        }
    }

    child_frame->parent = NULL;
    child_frame->return_pc = NULL;
    child_frame->return_reg = NULL;
    child_frame->caller_arg_base = UINT32_MAX;

    int64_t child_id = ++tbl->next_id;
    if (child_id_reg_idx < child_frame->number_locals) {
        set_int(child_frame->locals[child_id_reg_idx], (rxinteger)child_id);
    }
    if (status_reg_idx < child_frame->number_locals) {
        set_int(child_frame->locals[status_reg_idx], RXVM_FIBER_OK);
    }

    uint32_t parent_idx = tbl->active_idx;
    tbl->entries[parent_idx].top_frame = parent_frame;
    tbl->entries[parent_idx].resume_pc_index = parent_resume_pc;

    rxvm_fiber_entry *child_ent = &tbl->entries[child_idx];
    child_ent->id = child_id;
    child_ent->is_primary = 0u;
    child_ent->top_frame = child_frame;
    child_ent->root_frame = child_frame;
    child_ent->resume_pc_index = child_next_pc_index;
    child_ent->status_reg_index = SIZE_MAX;

    if (mode == RXVM_FIBER_FORK_REPLY_PARENT_FIRST) {
        rq_push(tbl, child_idx);
        tbl->entries[parent_idx].state = RXVM_FIBER_ACTIVE;
        tbl->active_idx = parent_idx;
        *io_frame = parent_frame;
        *out_next_pc_index = parent_resume_pc;
    } else {
        rq_push(tbl, parent_idx);
        child_ent->state = RXVM_FIBER_ACTIVE;
        tbl->active_idx = child_idx;
        *io_frame = child_frame;
        *out_next_pc_index = child_next_pc_index;
    }
    return 0;
}

int rxvm_fiber_fork_spawn(rxvm_context *context,
                          stack_frame *caller_frame,
                          proc_runtime *entry_proc,
                          const value *payload_val,
                          value *status_reg,
                          value *child_id_reg,
                          const char **out_error_msg) {
    int berr = fiber_check_c_boundary(context, caller_frame, out_error_msg);
    if (berr != 0) {
        if (status_reg) set_int(status_reg, RXVM_FIBER_ERR_C_PINNED);
        return berr;
    }
    if (!entry_proc || !entry_proc->binarySpace || entry_proc->start == SIZE_MAX) {
        if (status_reg) set_int(status_reg, RXVM_FIBER_ERR_INVALID_MODE);
        if (out_error_msg) *out_error_msg = entry_proc && entry_proc->name
                                            ? entry_proc->name : "Unresolved fiber entry procedure";
        return RXSIGNAL_FUNCTION_NOT_FOUND;
    }

    rxvm_fiber_table *tbl = fiber_ensure_table(context, caller_frame);
    if (!tbl) {
        if (status_reg) set_int(status_reg, RXVM_FIBER_ERR_NO_MEMORY);
        if (out_error_msg) *out_error_msg = "Out of memory initializing fiber scheduler";
        return RXSIGNAL_FAILURE;
    }
    uint32_t child_idx = fiber_alloc_slot(tbl);
    if (child_idx == UINT32_MAX) {
        if (status_reg) set_int(status_reg, RXVM_FIBER_ERR_NO_MEMORY);
        if (out_error_msg) *out_error_msg = "Out of memory allocating fiber entry";
        return RXSIGNAL_FAILURE;
    }

    value payload_snap;
    value_init(&payload_snap);
    if (payload_val) copy_value(&payload_snap, (value *)payload_val);

    stack_frame *cf = rxvm_fiber_host_alloc_frame(entry_proc, 1, caller_frame);
    if (!cf) {
        clear_value(&payload_snap);
        tbl->entries[child_idx].state = RXVM_FIBER_TERMINATED;
        if (status_reg) set_int(status_reg, RXVM_FIBER_ERR_NO_MEMORY);
        if (out_error_msg) *out_error_msg = "Unable to allocate fiber stack frame";
        return RXSIGNAL_FAILURE;
    }
    cf->parent = NULL;
    cf->return_pc = NULL;
    cf->return_reg = NULL;
    cf->caller_arg_base = UINT32_MAX;
    if (!rxvm_fiber_host_own_interrupt_table(cf)) {
        clear_value(&payload_snap);
        rxvm_fiber_host_free_frame(cf);
        tbl->entries[child_idx].state = RXVM_FIBER_TERMINATED;
        if (status_reg) set_int(status_reg, RXVM_FIBER_ERR_NO_MEMORY);
        if (out_error_msg) *out_error_msg = "Unable to allocate fiber signal table";
        return RXSIGNAL_FAILURE;
    }

    size_t a1 = (size_t)entry_proc->locals + (size_t)entry_proc->binarySpace->globals + 1u;
    value *arg_cell = value_f();
    if (!arg_cell) {
        clear_value(&payload_snap);
        rxvm_fiber_host_free_frame(cf);
        tbl->entries[child_idx].state = RXVM_FIBER_TERMINATED;
        if (status_reg) set_int(status_reg, RXVM_FIBER_ERR_NO_MEMORY);
        if (out_error_msg) *out_error_msg = "Unable to allocate fiber argument cell";
        return RXSIGNAL_FAILURE;
    }
    copy_value(arg_cell, &payload_snap);
    clear_value(&payload_snap);
    cf->baselocals[a1] = arg_cell;
    cf->locals[a1] = arg_cell;
    if (arg_cell->status.all_type_flags & RXFLAG_HEAP_HANDLE) {
        cf->reference_lifetime_flags |= RXVM_FRAME_HEAP_HANDLE_DIRTY;
    }

    int64_t child_id = ++tbl->next_id;
    rxvm_fiber_entry *child_ent = &tbl->entries[child_idx];
    child_ent->id = child_id;
    child_ent->is_primary = 0u;
    child_ent->top_frame = cf;
    child_ent->root_frame = cf;
    child_ent->resume_pc_index = entry_proc->start;
    child_ent->status_reg_index = SIZE_MAX;
    rq_push(tbl, child_idx);

    if (child_id_reg) set_int(child_id_reg, (rxinteger)child_id);
    if (status_reg) set_int(status_reg, RXVM_FIBER_OK);
    return 0;
}

int rxvm_fiber_park(rxvm_context *context,
                    stack_frame **io_frame,
                    size_t resume_pc_index,
                    size_t status_reg_idx,
                    rxinteger wake_tag,
                    rxinteger timeout_us,
                    size_t *out_next_pc_index,
                    const char **out_error_msg) {
    stack_frame *cur = io_frame ? *io_frame : NULL;
    value *status_cell = (cur && status_reg_idx < cur->number_locals)
                         ? cur->locals[status_reg_idx] : NULL;
    int berr = fiber_check_c_boundary(context, cur, out_error_msg);
    if (berr != 0) {
        if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_C_PINNED);
        return berr;
    }

    /* Pure 0-timeout poll with no wake tag returns TIMEOUT immediately. */
    if (wake_tag <= 0 && timeout_us == 0) {
        if (status_cell) set_int(status_cell, RXVM_FIBER_TIMEOUT);
        *out_next_pc_index = resume_pc_index;
        return 0;
    }

    uint64_t deadline_ns = 0u;
    if (timeout_us > 0) {
        uint64_t now_ns = rxvm_fiber_host_monotonic_ns(context);
        if (now_ns == 0u) {
            if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_INVALID_MODE);
            if (out_error_msg) *out_error_msg = "Timed FIBERPARK requires CLOCK capability";
            return RXSIGNAL_NOT_IMPLEMENTED;
        }
        uint64_t delta_ns = (uint64_t)timeout_us > (UINT64_MAX / UINT64_C(1000))
                            ? (UINT64_MAX - now_ns)
                            : ((uint64_t)timeout_us * UINT64_C(1000));
        deadline_ns = (UINT64_MAX - now_ns < delta_ns) ? UINT64_MAX : (now_ns + delta_ns);
    }

    rxvm_fiber_table *tbl = fiber_ensure_table(context, cur);
    if (!tbl) {
        if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_NO_MEMORY);
        if (out_error_msg) *out_error_msg = "Out of memory initializing fiber scheduler";
        return RXSIGNAL_FAILURE;
    }

    uint32_t cur_idx = tbl->active_idx;
    rxvm_fiber_entry *ent = &tbl->entries[cur_idx];
    ent->state = RXVM_FIBER_PARKED;
    ent->top_frame = cur;
    ent->resume_pc_index = resume_pc_index;
    ent->status_reg_index = status_reg_idx;
    ent->wake_tag = wake_tag > 0 ? (int64_t)wake_tag : 0;
    ent->deadline_ns = deadline_ns;

    stack_frame *next_frame = NULL;
    size_t next_pc = 0u;
    int sel = fiber_select_next(context, tbl, &next_frame, &next_pc, out_error_msg);
    if (sel == 0) {
        *io_frame = next_frame;
        *out_next_pc_index = next_pc;
        return 0;
    }
    /* Deadlock: restore calling fiber as ACTIVE so SIGCATCH/SIGCATCHM can trap RXSIGNAL_FAILURE. */
    ent = &tbl->entries[cur_idx];
    ent->state = RXVM_FIBER_ACTIVE;
    ent->wake_tag = 0;
    ent->deadline_ns = 0u;
    ent->status_reg_index = SIZE_MAX;
    tbl->active_idx = cur_idx;
    if (status_cell) set_int(status_cell, RXVM_FIBER_ERR_INVALID_MODE);
    *io_frame = cur;
    *out_next_pc_index = resume_pc_index;
    return RXSIGNAL_FAILURE;
}

int rxvm_fiber_yield(rxvm_context *context,
                     stack_frame **io_frame,
                     size_t resume_pc_index,
                     value *status_reg,
                     rxinteger wake_tag,
                     size_t *out_next_pc_index,
                     const char **out_error_msg) {
    stack_frame *cur = io_frame ? *io_frame : NULL;
    int berr = fiber_check_c_boundary(context, cur, out_error_msg);
    if (berr != 0) {
        if (status_reg) set_int(status_reg, RXVM_FIBER_ERR_C_PINNED);
        return berr;
    }
    if (status_reg) set_int(status_reg, RXVM_FIBER_OK);

    rxvm_fiber_table *tbl = context->fibers;
    if (!tbl) {
        *out_next_pc_index = resume_pc_index;
        return 0;
    }

    if (wake_tag > 0) {
        for (uint32_t i = 0u; i < tbl->count; ++i) {
            rxvm_fiber_entry *e = &tbl->entries[i];
            if (e->state == RXVM_FIBER_PARKED && e->wake_tag == (int64_t)wake_tag) {
                e->wake_tag = 0;
                e->deadline_ns = 0u;
                if (e->top_frame && e->top_frame->locals &&
                    e->status_reg_index < e->top_frame->number_locals) {
                    set_int(e->top_frame->locals[e->status_reg_index], RXVM_FIBER_OK);
                }
                e->status_reg_index = SIZE_MAX;
                rq_push(tbl, i);
            }
        }
    }

    fiber_promote_expired_timers(context, tbl, NULL);
    if (tbl->rq_count == 0u) {
        *out_next_pc_index = resume_pc_index;
        return 0;
    }

    uint32_t cur_idx = tbl->active_idx;
    tbl->entries[cur_idx].top_frame = cur;
    tbl->entries[cur_idx].resume_pc_index = resume_pc_index;
    rq_push(tbl, cur_idx);

    uint32_t next_idx = rq_pop(tbl);
    rxvm_fiber_entry *next = &tbl->entries[next_idx];
    next->state = RXVM_FIBER_ACTIVE;
    tbl->active_idx = next_idx;
    *io_frame = next->top_frame;
    *out_next_pc_index = next->resume_pc_index;
    return 0;
}

int rxvm_fiber_on_root_return(rxvm_context *context,
                              stack_frame *returning_root_frame,
                              int frame_rc,
                              int *io_rc,
                              stack_frame **out_next_frame,
                              size_t *out_next_pc_index,
                              int *out_deadlock_signal,
                              const char **out_error_msg) {
    if (out_deadlock_signal) *out_deadlock_signal = 0;
    rxvm_fiber_table *tbl = context ? context->fibers : NULL;
    if (!tbl || context->worker.execution_depth > 1u) {
        if (io_rc) *io_rc = frame_rc;
        return 0;
    }

    uint32_t cur_idx = tbl->active_idx;
    rxvm_fiber_entry *cur = &tbl->entries[cur_idx];
    if (cur->is_primary) {
        tbl->primary_rc = frame_rc;
        tbl->primary_returned = 1u;
    } else if (returning_root_frame) {
        rxvm_fiber_host_free_root_args(returning_root_frame);
    }
    cur->state = RXVM_FIBER_TERMINATED;
    cur->top_frame = NULL;
    cur->root_frame = NULL;

    stack_frame *next_frame = NULL;
    size_t next_pc = 0u;
    int sel = fiber_select_next(context, tbl, &next_frame, &next_pc, out_error_msg);
    if (sel == 0) {
        *out_next_frame = next_frame;
        *out_next_pc_index = next_pc;
        return 1;
    }
    if (sel == RXSIGNAL_FAILURE) {
        /* Remaining parked fiber(s) deadlocked after active fiber exited.
         * Activate the first parked fiber so VM unwinds/reports or traps cleanly. */
        for (uint32_t i = 0u; i < tbl->count; ++i) {
            rxvm_fiber_entry *e = &tbl->entries[i];
            if (e->state == RXVM_FIBER_PARKED && e->top_frame) {
                e->state = RXVM_FIBER_ACTIVE;
                e->wake_tag = 0;
                e->deadline_ns = 0u;
                e->status_reg_index = SIZE_MAX;
                tbl->active_idx = i;
                *out_next_frame = e->top_frame;
                *out_next_pc_index = e->resume_pc_index;
                if (out_deadlock_signal) *out_deadlock_signal = RXSIGNAL_FAILURE;
                return 1;
            }
        }
    }
    if (io_rc) *io_rc = tbl->primary_returned ? tbl->primary_rc : frame_rc;
    return 0;
}

int rxvm_fiber_active_is_child(const rxvm_context *context) {
    const rxvm_fiber_table *tbl = context ? context->fibers : NULL;
    if (!tbl || context->worker.execution_depth > 1u) return 0;
    if (tbl->active_idx >= tbl->count) return 0;
    return tbl->entries[tbl->active_idx].is_primary == 0u;
}

void rxvm_fiber_scan_frames(const rxvm_context *context,
                            rxvm_fiber_frame_visitor visitor,
                            void *userdata) {
    const rxvm_fiber_table *tbl = context ? context->fibers : NULL;
    if (!tbl || !visitor) return;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        const rxvm_fiber_entry *e = &tbl->entries[i];
        if ((e->state == RXVM_FIBER_RUNNABLE || e->state == RXVM_FIBER_PARKED) &&
            e->top_frame) {
            visitor(e->top_frame, userdata);
        }
    }
}

void rxvm_fiber_cleanup_execution(rxvm_context *context) {
    rxvm_fiber_table *tbl = context ? context->fibers : NULL;
    if (!tbl) return;
    for (uint32_t i = 0u; i < tbl->count; ++i) {
        rxvm_fiber_entry *e = &tbl->entries[i];
        if ((e->state == RXVM_FIBER_RUNNABLE || e->state == RXVM_FIBER_PARKED) &&
            e->top_frame) {
            stack_frame *f = e->top_frame;
            while (f) {
                stack_frame *parent = f->parent;
                if (!parent && !e->is_primary) {
                    rxvm_fiber_host_free_root_args(f);
                }
                rxvm_fiber_host_free_frame(f);
                f = parent;
            }
        }
        e->top_frame = NULL;
        e->root_frame = NULL;
        e->state = RXVM_FIBER_TERMINATED;
    }
    free(tbl->entries);
    free(tbl);
    context->fibers = NULL;
}
