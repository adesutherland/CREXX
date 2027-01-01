/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include <stdlib.h>
#include <string.h>
#include "rxvmref.h"
#include "rxvmmemory.h"
#include "rxpacompat.h"
#include "rxvmvars.h"

#if defined(CREXX_VM_SINGLE_THREADED)
static void rxvm_aux_lock(void) {}
static void rxvm_aux_unlock(void) {}
#elif defined(_WIN32)
#include <windows.h>
static INIT_ONCE rxvm_aux_once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION rxvm_aux_cs;
static BOOL CALLBACK rxvm_aux_init_cb(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once; (void)param; (void)ctx;
    InitializeCriticalSection(&rxvm_aux_cs);
    return TRUE;
}
static void rxvm_aux_lock(void) {
    InitOnceExecuteOnce(&rxvm_aux_once, rxvm_aux_init_cb, 0, 0);
    EnterCriticalSection(&rxvm_aux_cs);
}
static void rxvm_aux_unlock(void) {
    LeaveCriticalSection(&rxvm_aux_cs);
}
#else
#include <pthread.h>
static pthread_mutex_t rxvm_aux_mutex = PTHREAD_MUTEX_INITIALIZER;
static uintptr_t rxvm_aux_owner_tok = 0u;
static uint32_t rxvm_aux_depth = 0u;
static unsigned char rxvm_aux_thread_marker;

static inline uintptr_t rxvm_aux_thread_token(void) {
#if defined(__APPLE__) && defined(__aarch64__)
    uintptr_t tp = 0u;
    __asm__("mrs %0, tpidrro_el0" : "=r"(tp));
    tp &= ~(uintptr_t)7u;
    return tp ? tp : (uintptr_t)&rxvm_aux_thread_marker;
#elif defined(__linux__) && defined(__aarch64__)
    uintptr_t tp = 0u;
    __asm__("mrs %0, tpidr_el0" : "=r"(tp));
    return tp ? tp : (uintptr_t)&rxvm_aux_thread_marker;
#elif defined(__linux__) && defined(__x86_64__)
    uintptr_t tp = 0u;
    __asm__("movq %%fs:0, %0" : "=r"(tp));
    return tp ? tp : (uintptr_t)&rxvm_aux_thread_marker;
#else
    uintptr_t tok = (uintptr_t)pthread_self();
    return tok ? tok : (uintptr_t)&rxvm_aux_thread_marker;
#endif
}

static inline void rxvm_aux_lock(void) {
    uintptr_t tok = rxvm_aux_thread_token();
    if (__builtin_expect(__atomic_load_n(&rxvm_aux_owner_tok, __ATOMIC_RELAXED) == tok, 0)) {
        rxvm_aux_depth++;
        return;
    }
    if (pthread_mutex_lock(&rxvm_aux_mutex) != 0) abort();
    __atomic_store_n(&rxvm_aux_owner_tok, tok, __ATOMIC_RELAXED);
    rxvm_aux_depth = 1u;
}
static inline void rxvm_aux_unlock(void) {
    if (--rxvm_aux_depth > 0u) return;
    __atomic_store_n(&rxvm_aux_owner_tok, 0u, __ATOMIC_RELAXED);
    if (pthread_mutex_unlock(&rxvm_aux_mutex) != 0) abort();
}
#endif

/* ============================================================================
 * 1. Target-Pointer Reference Identity Directory (Gated on HAS_REF_TARGET)
 * ============================================================================ */
#define RXVM_REF_TARGET_BUCKETS 256u

static rxvm_reference_cell *g_target_buckets[RXVM_REF_TARGET_BUCKETS];
uint8_t rxvm_references_ever_created = 0u;

static inline void rxvm_note_reference_created(void) {
#if defined(__GNUC__) || defined(__clang__)
    if (__builtin_expect(!__atomic_load_n(&rxvm_references_ever_created, __ATOMIC_RELAXED), 0)) {
        __atomic_store_n(&rxvm_references_ever_created, 1u, __ATOMIC_RELAXED);
    }
#else
    if (!rxvm_references_ever_created) rxvm_references_ever_created = 1u;
#endif
}

static size_t rxvm_target_bucket_index(const value *target) {
    uint64_t x = (uint64_t)(uintptr_t)target;
    x ^= x >> 33u;
    x *= UINT64_C(0xff51afd7ed558ccd);
    x ^= x >> 33u;
    return (size_t)(x & (RXVM_REF_TARGET_BUCKETS - 1u));
}

static void rxvm_target_table_bind_locked(value *target, rxvm_reference_cell *cell) {
    size_t bucket;
    if (!target || !cell) return;
    rxvm_note_reference_created();
    bucket = rxvm_target_bucket_index(target);
    cell->identity_slot = target;
    cell->next_target = g_target_buckets[bucket];
    g_target_buckets[bucket] = cell;
    target->val_flags |= RXVM_VAL_FLAG_HAS_REF_TARGET;
}

static rxvm_reference_cell *rxvm_target_table_unbind_locked(value *target) {
    size_t bucket;
    rxvm_reference_cell **cursor;
    rxvm_reference_cell *found = 0;

    if (!target) return 0;
    bucket = rxvm_target_bucket_index(target);
    cursor = &g_target_buckets[bucket];
    while (*cursor) {
        if ((*cursor)->identity_slot == target) {
            found = *cursor;
            *cursor = found->next_target;
            if (found->context && found->context->mru_target_cell == found) {
                found->context->mru_target_slot = 0;
                found->context->mru_target_cell = 0;
            }
            found->next_target = 0;
            found->identity_slot = 0;
            break;
        }
        cursor = &(*cursor)->next_target;
    }
    target->val_flags &= (uint8_t)~RXVM_VAL_FLAG_HAS_REF_TARGET;
    return found;
}

static void rxvm_target_table_remove_cell_locked(rxvm_reference_cell *cell) {
    value *slot;
    size_t bucket;
    rxvm_reference_cell **cursor;

    if (!cell || !cell->identity_slot) return;
    slot = cell->identity_slot;
    bucket = rxvm_target_bucket_index(slot);
    cursor = &g_target_buckets[bucket];
    while (*cursor) {
        if (*cursor == cell) {
            *cursor = cell->next_target;
            break;
        }
        cursor = &(*cursor)->next_target;
    }
    if (cell->context && cell->context->mru_target_cell == cell) {
        cell->context->mru_target_slot = 0;
        cell->context->mru_target_cell = 0;
    }
    cell->next_target = 0;
    cell->identity_slot = 0;
    slot->val_flags &= (uint8_t)~RXVM_VAL_FLAG_HAS_REF_TARGET;
}

static uint64_t rxvm_next_context_reference_id(rxvm_reference_context *context,
                                               rxvm_reference_cell *cell) {
    uint64_t id;

    if (!context) {
        id = (uint64_t)(uintptr_t)cell;
        return id ? id : 1u;
    }

    if (context->next_reference_id == 0) context->next_reference_id = 1;
    id = context->next_reference_id++;
    if (context->next_reference_id == 0) context->next_reference_id = 1;
    return id;
}

static size_t rxvm_reference_bucket_index(uint64_t id) {
    return (size_t)(id % RXVM_REFERENCE_ROOT_BUCKETS);
}

static void rxvm_reference_context_add_active(rxvm_reference_context *context,
                                              rxvm_reference_cell *cell) {
    size_t bucket;

    if (!context || !cell) return;

    bucket = rxvm_reference_bucket_index(cell->id);
    cell->next_active = context->active_buckets[bucket];
    context->active_buckets[bucket] = cell;
    context->active_count++;
}

static void rxvm_reference_context_remove_active(rxvm_reference_cell *cell) {
    rxvm_reference_context *context;
    rxvm_reference_cell **cursor;
    size_t bucket;

    if (!cell || !cell->context) return;

    context = cell->context;
    bucket = rxvm_reference_bucket_index(cell->id);
    cursor = &context->active_buckets[bucket];
    while (*cursor) {
        if (*cursor == cell) {
            *cursor = cell->next_active;
            if (context->active_count) context->active_count--;
            break;
        }
        cursor = &(*cursor)->next_active;
    }
    cell->next_active = 0;
}

static void rxvm_reference_context_push_free(rxvm_reference_context *context,
                                             rxvm_reference_cell *cell) {
    if (!context || !cell ||
        context->free_count >= RXVM_REFERENCE_FREE_LIST_SOFT_LIMIT) {
        (void)rxvm_memory_release(cell);
        return;
    }

    cell->state = RXVM_REF_INVALID;
    cell->target = 0;
    cell->identity_slot = 0;
    cell->owner_kind = RXVM_REF_OWNER_NONE;
    cell->owner = 0;
    cell->owner_generation = 0;
    cell->debug_name = 0;
    cell->next_target = 0;
    cell->next_free = context->free_list;
    context->free_list = cell;
    context->free_count++;
}

static rxvm_reference_cell *rxvm_reference_context_pop_free(rxvm_reference_context *context) {
    rxvm_reference_cell *cell;

    if (!context || !context->free_list) return 0;

    cell = context->free_list;
    context->free_list = cell->next_free;
    cell->next_free = 0;
    if (context->free_count) context->free_count--;
    return cell;
}

static void rxvm_reference_cell_setup(rxvm_reference_cell *cell,
                                      rxvm_reference_context *context,
                                      rxvm_ref_owner_kind owner_kind,
                                      value *target,
                                      void *owner,
                                      uint64_t owner_generation,
                                      const char *debug_name) {
    cell->id = rxvm_next_context_reference_id(context, cell);
    cell->retain_count = 1;
    cell->state = target ? RXVM_REF_VALID : RXVM_REF_INVALID;
    cell->owner_kind = owner_kind;
    cell->target = target;
    cell->identity_slot = 0;
    cell->owner = owner;
    cell->owner_generation = owner_generation;
    cell->debug_name = debug_name;
    cell->context = context;
    cell->next_active = 0;
    cell->next_target = 0;
    cell->next_free = 0;
    rxvm_note_reference_created();
}

#if defined(CREXX_VM_SINGLE_THREADED)
#define RXVM_QUARANTINE_TLS
#elif defined(_MSC_VER)
#define RXVM_QUARANTINE_TLS __declspec(thread)
#else
#define RXVM_QUARANTINE_TLS __thread
#endif

typedef struct rxvm_quarantined_obj_node {
    struct rxvm_quarantined_obj_node *next;
    value **attributes;
    value **attribute_buffers;
    size_t max_num_attributes;
    uint32_t num_attribute_buffers;
    void (*destroy_slot_fn)(value *);
    void (*free_fn)(void *);
} rxvm_quarantined_obj_node;

static RXVM_QUARANTINE_TLS uint32_t rxvm_tls_quarantine_depth = 0u;
static RXVM_QUARANTINE_TLS rxvm_quarantined_obj_node *rxvm_tls_quarantine_head = 0;
static RXVM_QUARANTINE_TLS rxvm_attrlink_liveness_fn rxvm_tls_liveness_fn = 0;
static RXVM_QUARANTINE_TLS size_t rxvm_tls_quarantine_count = 0u;
static RXVM_QUARANTINE_TLS size_t rxvm_tls_quarantine_sweep_at = 32u;
static RXVM_QUARANTINE_TLS uint8_t rxvm_tls_quarantine_sweeping = 0u;

static void rxvm_attrlink_free_quarantined_node(rxvm_quarantined_obj_node *node) {
    size_t i;
    if (!node) return;
    if (node->attributes && node->destroy_slot_fn) {
        for (i = 0u; i < node->max_num_attributes; i++) {
            if (node->attributes[i]) {
                node->destroy_slot_fn(node->attributes[i]);
            }
        }
    }
    if (node->attribute_buffers && node->free_fn) {
        for (i = 0u; i < node->num_attribute_buffers; i++) {
            if (node->attribute_buffers[i]) {
                node->free_fn(node->attribute_buffers[i]);
            }
        }
        node->free_fn(node->attribute_buffers);
    }
    if (node->attributes && node->free_fn) {
        node->free_fn(node->attributes);
    }
    free(node);
}

static void rxvm_attrlink_quarantine_drain_now(void) {
    rxvm_quarantined_obj_node *node;
    while ((node = rxvm_tls_quarantine_head) != 0) {
        rxvm_tls_quarantine_head = node->next;
        rxvm_attrlink_free_quarantined_node(node);
    }
    rxvm_tls_quarantine_count = 0u;
    rxvm_tls_quarantine_sweep_at = 32u;
}

static void rxvm_attrlink_quarantine_sweep_dead(void) {
    rxvm_quarantined_obj_node **pp;
    rxvm_quarantined_obj_node *dead_head = 0;
    size_t before_count;

    if (!rxvm_tls_liveness_fn || rxvm_tls_quarantine_sweeping) return;
    rxvm_tls_quarantine_sweeping = 1u;
    before_count = rxvm_tls_quarantine_count;

    pp = &rxvm_tls_quarantine_head;
    while (*pp) {
        rxvm_quarantined_obj_node *cur = *pp;
        if (!rxvm_tls_liveness_fn(cur->attributes,
                                  cur->max_num_attributes,
                                  cur->attribute_buffers,
                                  cur->num_attribute_buffers)) {
            *pp = cur->next;
            cur->next = dead_head;
            dead_head = cur;
            if (rxvm_tls_quarantine_count > 0u) rxvm_tls_quarantine_count--;
        } else {
            pp = &cur->next;
        }
    }

    while (dead_head) {
        rxvm_quarantined_obj_node *next_dead = dead_head->next;
        rxvm_attrlink_free_quarantined_node(dead_head);
        dead_head = next_dead;
    }

    if (rxvm_tls_quarantine_count < 16u) {
        rxvm_tls_quarantine_sweep_at = 32u;
    } else if (rxvm_tls_quarantine_count * 2u >= before_count) {
        size_t doubled = rxvm_tls_quarantine_count <= (SIZE_MAX / 2u)
                ? (rxvm_tls_quarantine_count * 2u) : SIZE_MAX;
        rxvm_tls_quarantine_sweep_at = doubled >= 32u ? doubled : 32u;
    } else if (rxvm_tls_quarantine_sweep_at <= rxvm_tls_quarantine_count) {
        rxvm_tls_quarantine_sweep_at = rxvm_tls_quarantine_count + 32u;
    }

    rxvm_tls_quarantine_sweeping = 0u;
}

void rxvm_attrlink_quarantine_enter(void) {
    rxvm_tls_quarantine_depth++;
}

void rxvm_attrlink_quarantine_leave(void) {
    if (rxvm_tls_quarantine_depth > 0u) {
        rxvm_tls_quarantine_depth--;
    }
    if (rxvm_tls_quarantine_depth == 0u && rxvm_tls_quarantine_head != 0) {
        rxvm_attrlink_quarantine_drain_now();
    }
}

int rxvm_attrlink_quarantine_is_active(void) {
    return rxvm_tls_quarantine_depth != 0u;
}

void rxvm_attrlink_set_liveness_fn(rxvm_attrlink_liveness_fn fn) {
    rxvm_tls_liveness_fn = fn;
}

int rxvm_attrlink_box_is_live(const rxvm_obj_box *box) {
    if (rxvm_tls_quarantine_depth == 0u || !box ||
        (!box->attributes && !box->attribute_buffers)) {
        return 0;
    }
    if (!rxvm_tls_liveness_fn) return 1;
    return rxvm_tls_liveness_fn(box->attributes,
                                box->max_num_attributes,
                                box->attribute_buffers,
                                box->num_attribute_buffers);
}

int rxvm_attrlink_quarantine_try_defer(rxvm_obj_box *box,
                                       void (*destroy_slot_fn)(value *),
                                       void (*free_fn)(void *)) {
    rxvm_quarantined_obj_node *node;
    size_t i;
    if (rxvm_tls_quarantine_depth == 0u || !box ||
        (!box->attributes && !box->attribute_buffers)) {
        return 0;
    }
    if (rxvm_tls_liveness_fn) {
        if (!rxvm_tls_quarantine_sweeping &&
            rxvm_tls_quarantine_count >= rxvm_tls_quarantine_sweep_at) {
            rxvm_attrlink_quarantine_sweep_dead();
        }
        if (!rxvm_tls_liveness_fn(box->attributes,
                                  box->max_num_attributes,
                                  box->attribute_buffers,
                                  box->num_attribute_buffers)) {
            return 0;
        }
    }
    node = (rxvm_quarantined_obj_node *)malloc(sizeof(*node));
    /* Returning zero would let the caller free storage still in use by ATTRLINK. */
    if (!node) RX_PANIC_OOM("retain ATTRLINK storage", sizeof(*node), "object");
    /* Expire any MKREF identity immediately while retaining value storage
     * while an active ATTRLINK register still borrows a direct slot. */
    if (box->attributes && __builtin_expect(rxvm_references_ever_created != 0u, 0)) {
        for (i = 0u; i < box->max_num_attributes; i++) {
            value *slot = box->attributes[i];
            if (slot && rxvm_val_has_ref_target(slot)) {
                rxvm_reference_identity_release_slow(slot);
            }
        }
    }
    node->attributes = box->attributes;
    node->attribute_buffers = box->attribute_buffers;
    node->max_num_attributes = box->max_num_attributes;
    node->num_attribute_buffers = box->num_attribute_buffers;
    node->destroy_slot_fn = destroy_slot_fn;
    node->free_fn = free_fn;
    node->next = rxvm_tls_quarantine_head;
    rxvm_tls_quarantine_head = node;
    rxvm_tls_quarantine_count++;

    box->attributes = 0;
    box->attribute_buffers = 0;
    box->max_num_attributes = 0u;
    box->num_attribute_buffers = 0u;
    box->num_attributes = 0u;
    return 1;
}

void rxvm_reference_context_init(rxvm_reference_context *context) {
    if (!context) return;
    memset(context, 0, sizeof(*context));
    context->next_reference_id = 1;
}

void rxvm_reference_context_free(rxvm_reference_context *context) {
    size_t i;
    rxvm_reference_cell *cell;

    if (!context) return;

    rxvm_aux_lock();
    for (i = 0; i < RXVM_REFERENCE_ROOT_BUCKETS; i++) {
        cell = context->active_buckets[i];
        while (cell) {
            rxvm_reference_cell *next = cell->next_active;
            if (cell->identity_slot) {
                rxvm_target_table_remove_cell_locked(cell);
            }
            rxvm_reference_cell_invalidate(cell);
            (void)rxvm_memory_release(cell);
            cell = next;
        }
        context->active_buckets[i] = 0;
    }
    rxvm_aux_unlock();

    cell = context->free_list;
    while (cell) {
        rxvm_reference_cell *next = cell->next_free;
        (void)rxvm_memory_release(cell);
        cell = next;
    }

    context->free_list = 0;
    context->active_count = 0;
    context->free_count = 0;
    context->mru_target_slot = 0;
    context->mru_target_cell = 0;
    context->next_reference_id = 1;
    if (rxvm_tls_quarantine_depth == 0u && rxvm_tls_quarantine_head != 0) {
        rxvm_attrlink_quarantine_drain_now();
    }
}

rxvm_reference_cell *rxvm_reference_context_find(rxvm_reference_context *context,
                                                 uint64_t id) {
    rxvm_reference_cell *cell;

    if (!context || id == 0) return 0;

    cell = context->active_buckets[rxvm_reference_bucket_index(id)];
    while (cell) {
        if (cell->id == id) return cell;
        cell = cell->next_active;
    }
    return 0;
}

rxvm_reference_cell *rxvm_reference_cell_create(rxvm_ref_owner_kind owner_kind,
                                                value *target,
                                                void *owner,
                                                uint64_t owner_generation,
                                                const char *debug_name) {
    return rxvm_reference_cell_create_in_context(0, owner_kind, target, owner,
                                                 owner_generation, debug_name);
}

rxvm_reference_cell *rxvm_reference_cell_create_in_context(rxvm_reference_context *context,
                                                           rxvm_ref_owner_kind owner_kind,
                                                           value *target,
                                                           void *owner,
                                                           uint64_t owner_generation,
                                                           const char *debug_name) {
    rxvm_reference_cell *cell;

    cell = rxvm_reference_context_pop_free(context);
    if (!cell) {
        cell = (rxvm_reference_cell *)rxvm_memory_alloc_reference_cell(
                rxvm_memory_current_worker());
        if (!cell) return 0;
    }

    rxvm_reference_cell_setup(cell, context, owner_kind, target, owner,
                              owner_generation, debug_name);
    rxvm_reference_context_add_active(context, cell);
    return cell;
}

void rxvm_reference_cell_release_slow(rxvm_reference_cell *cell) {
    rxvm_reference_context *context;

    if (!cell || cell->retain_count == 0) return;

    cell->retain_count--;
    if (cell->retain_count != 0) return;

    if (cell->identity_slot) {
        rxvm_aux_lock();
        if (cell->identity_slot) {
            rxvm_target_table_remove_cell_locked(cell);
        }
        rxvm_aux_unlock();
    }

    context = cell->context;
    rxvm_reference_context_remove_active(cell);
    rxvm_reference_context_push_free(context, cell);
}

rxvm_reference_cell *rxvm_reference_identity_lookup_slow(const value *target) {
    size_t bucket;
    rxvm_reference_cell *cell;

    if (!rxvm_val_has_ref_target(target)) return 0;
    rxvm_aux_lock();
    bucket = rxvm_target_bucket_index(target);
    cell = g_target_buckets[bucket];
    while (cell) {
        if (cell->identity_slot == target) break;
        cell = cell->next_target;
    }
    rxvm_aux_unlock();
    return cell;
}

void rxvm_reference_identity_invalidate_slow(value *target) {
    rxvm_reference_cell *cell = rxvm_reference_identity_lookup_slow(target);
    if (cell) rxvm_reference_cell_invalidate(cell);
}

void rxvm_reference_identity_release_slow(value *target) {
    rxvm_reference_cell *cell;
    if (!rxvm_val_has_ref_target(target)) return;
    rxvm_aux_lock();
    cell = rxvm_target_table_unbind_locked(target);
    rxvm_aux_unlock();
    if (cell) {
        rxvm_reference_cell_invalidate(cell);
        rxvm_reference_cell_release(cell);
    }
}

void rxvm_reference_identity_move_slow(value *dest, value *source) {
    rxvm_reference_cell *cell;
    if (!dest || !source || dest == source) return;

    if (rxvm_val_has_ref_target(dest)) {
        rxvm_reference_identity_release_slow(dest);
    }
    if (!rxvm_val_has_ref_target(source)) return;

    rxvm_aux_lock();
    cell = rxvm_target_table_unbind_locked(source);
    if (cell) {
        rxvm_target_table_bind_locked(dest, cell);
        rxvm_reference_cell_retarget(cell, cell->owner_kind, dest, cell->owner,
                                     cell->owner_generation, cell->debug_name);
    }
    rxvm_aux_unlock();
}

rxvm_reference_cell *rxvm_reference_identity_for(value *target,
                                                 rxvm_ref_owner_kind owner_kind,
                                                 void *owner,
                                                 uint64_t owner_generation,
                                                 const char *debug_name) {
    return rxvm_reference_identity_for_context(0, target, owner_kind, owner,
                                               owner_generation, debug_name);
}

rxvm_reference_cell *rxvm_reference_identity_for_context(rxvm_reference_context *context,
                                                         value *target,
                                                         rxvm_ref_owner_kind owner_kind,
                                                         void *owner,
                                                         uint64_t owner_generation,
                                                         const char *debug_name) {
    rxvm_reference_cell *cell;

    if (!target) return 0;

    if (context &&
        rxvm_val_has_ref_target(target) &&
        context->mru_target_slot == target &&
        context->mru_target_cell &&
        context->mru_target_cell->identity_slot == target) {
        cell = context->mru_target_cell;
        rxvm_reference_cell_retarget(cell, owner_kind, target, owner,
                                     owner_generation, debug_name);
        return cell;
    }

    cell = rxvm_reference_value_identity(target);
    if (!cell) {
        cell = rxvm_reference_cell_create_in_context(context,
                                                     owner_kind,
                                                     target,
                                                     owner,
                                                     owner_generation,
                                                     debug_name);
        if (!cell) return 0;
        rxvm_aux_lock();
        rxvm_target_table_bind_locked(target, cell);
        rxvm_aux_unlock();
    } else {
        rxvm_reference_cell_retarget(cell, owner_kind, target, owner,
                                     owner_generation, debug_name);
    }
    if (context && cell->context == context) {
        context->mru_target_slot = target;
        context->mru_target_cell = cell;
    }

    return cell;
}

void rxvm_reference_value_prepare_slot_for_ref(value *target) {
    if (!target) return;
    if (target->kind == RXVM_VAL_REF) {
        rxvm_reference_value_release_payload(target);
        return;
    }
    if (target->kind > RXVM_VAL_CSTR ||
        (target->val_flags & RXVM_VAL_FLAG_OVERWRITE_SLOW_MASK) != 0u) {
        uint32_t saved_status = target->status.all_type_flags;
        uint16_t saved_type = rxvm_val_has_non_obj_type(target)
                ? (uint16_t)target->meta_i16 : 0u;
        clear_value_contents(target);
        target->status.all_type_flags = saved_status;
        if (saved_type) {
            target->val_flags |= RXVM_VAL_FLAG_TYPED_NON_OBJ;
            target->meta_i16 = (int16_t)saved_type;
        }
    }
}

/* ============================================================================
 * 2. Non-OBJ RxGraphTypeRef Interning & Rare DEC_FAST Type Fallback
 * ============================================================================ */
#define RXVM_MAX_INTERNED_NON_OBJ_TYPES 32767u

static const struct RxGraphTypeRef **g_non_obj_types;
static uint16_t g_non_obj_type_count;
static uint16_t g_non_obj_type_cap;

typedef struct rxvm_dec_fast_type_entry {
    const value *slot;
    const struct RxGraphTypeRef *type_ref;
    struct rxvm_dec_fast_type_entry *next;
} rxvm_dec_fast_type_entry;

static rxvm_dec_fast_type_entry *g_dec_fast_types;

uint16_t rxvm_intern_non_obj_type(const struct RxGraphTypeRef *type_ref) {
    uint16_t i;
    uint16_t id = 0u;
    if (!type_ref) return 0u;
    rxvm_aux_lock();
    for (i = 0u; i < g_non_obj_type_count; i++) {
        if (g_non_obj_types[i] == type_ref) {
            id = (uint16_t)(i + 1u);
            rxvm_aux_unlock();
            return id;
        }
    }
    if (g_non_obj_type_count < RXVM_MAX_INTERNED_NON_OBJ_TYPES) {
        if (g_non_obj_type_count == g_non_obj_type_cap) {
            uint16_t new_cap = g_non_obj_type_cap ? (uint16_t)(g_non_obj_type_cap * 2u) : 32u;
            const struct RxGraphTypeRef **grown;
            if (new_cap > RXVM_MAX_INTERNED_NON_OBJ_TYPES)
                new_cap = RXVM_MAX_INTERNED_NON_OBJ_TYPES;
            grown = (const struct RxGraphTypeRef **)realloc(
                    (void *)g_non_obj_types,
                    (size_t)new_cap * sizeof(*grown));
            if (grown) {
                g_non_obj_types = grown;
                g_non_obj_type_cap = new_cap;
            }
        }
        if (g_non_obj_type_count < g_non_obj_type_cap) {
            g_non_obj_types[g_non_obj_type_count++] = type_ref;
            id = g_non_obj_type_count;
        }
    }
    rxvm_aux_unlock();
    return id;
}

const struct RxGraphTypeRef *rxvm_lookup_non_obj_type(uint16_t id) {
    const struct RxGraphTypeRef *res = 0;
    if (id == 0u) return 0;
    rxvm_aux_lock();
    if (id <= g_non_obj_type_count) {
        res = g_non_obj_types[id - 1u];
    }
    rxvm_aux_unlock();
    return res;
}

uint8_t rxvm_dec_fast_types_nonempty = 0u;

void rxvm_set_dec_fast_type_override(value *v, const struct RxGraphTypeRef *type_ref) {
    rxvm_dec_fast_type_entry **pp;
    if (!v) return;
    if (!type_ref && !rxvm_dec_fast_types_nonempty) return;
    rxvm_aux_lock();
    pp = &g_dec_fast_types;
    while (*pp) {
        if ((*pp)->slot == v) {
            if (!type_ref) {
                rxvm_dec_fast_type_entry *dead = *pp;
                *pp = dead->next;
                free(dead);
                rxvm_dec_fast_types_nonempty = g_dec_fast_types ? 1u : 0u;
            } else {
                (*pp)->type_ref = type_ref;
            }
            rxvm_aux_unlock();
            return;
        }
        pp = &(*pp)->next;
    }
    if (type_ref) {
        rxvm_dec_fast_type_entry *e = (rxvm_dec_fast_type_entry *)malloc(sizeof(*e));
        if (e) {
            e->slot = v;
            e->type_ref = type_ref;
            e->next = g_dec_fast_types;
            g_dec_fast_types = e;
            rxvm_dec_fast_types_nonempty = 1u;
        }
    }
    rxvm_aux_unlock();
}

const struct RxGraphTypeRef *rxvm_get_dec_fast_type_override(const value *v) {
    const struct RxGraphTypeRef *res = 0;
    const rxvm_dec_fast_type_entry *e;
    if (!v || __builtin_expect(!rxvm_dec_fast_types_nonempty, 1)) return 0;
    rxvm_aux_lock();
    for (e = g_dec_fast_types; e; e = e->next) {
        if (e->slot == v) {
            res = e->type_ref;
            break;
        }
    }
    rxvm_aux_unlock();
    return res;
}

void rxvm_clear_dec_fast_type_override(const value *v) {
    rxvm_dec_fast_type_entry **pp;
    if (!v || __builtin_expect(!rxvm_dec_fast_types_nonempty, 1)) return;
    rxvm_aux_lock();
    pp = &g_dec_fast_types;
    while (*pp) {
        if ((*pp)->slot == v) {
            rxvm_dec_fast_type_entry *dead = *pp;
            *pp = dead->next;
            free(dead);
            rxvm_dec_fast_types_nonempty = g_dec_fast_types ? 1u : 0u;
            break;
        }
        pp = &(*pp)->next;
    }
    rxvm_aux_unlock();
}

/* ============================================================================
 * 3. Out-of-Band Diagnostic Attachment Table (Gated on RXVM_VAL_FLAG_HAS_DIAG)
 * ============================================================================ */
#define RXVM_DIAG_BUCKETS 64u

typedef struct rxvm_diag_entry {
    const value *container;
    const rxvm_native_payload_ops *ops;
    unsigned int flags;
    size_t length;
    void *payload;
    unsigned char finalizing;
    struct rxvm_diag_entry *next;
} rxvm_diag_entry;

static rxvm_diag_entry *g_diag_buckets[RXVM_DIAG_BUCKETS];

static size_t rxvm_diag_bucket_index(const value *container) {
    uint64_t x = (uint64_t)(uintptr_t)container;
    x ^= x >> 33u;
    x *= UINT64_C(0xff51afd7ed558ccd);
    return (size_t)((x >> 33u) & (RXVM_DIAG_BUCKETS - 1u));
}

int rxvm_value_set_diag_attachment(value *container,
                                   const void *payload,
                                   size_t length,
                                   const rxvm_native_payload_ops *ops,
                                   unsigned int flags) {
    void *copy_buf = 0;
    rxvm_diag_entry *entry;
    size_t bucket;

    if (!container || container->kind == RXVM_VAL_DEC_FAST) return -1;
    rxvm_native_payload_note_ops(ops);

    if (rxvm_val_has_diag(container)) {
        rxvm_value_clear_diag_attachment(container);
    }

    if (length) {
        copy_buf = malloc(length);
        if (!copy_buf) return -1;
        if (payload) memcpy(copy_buf, payload, length);
        else memset(copy_buf, 0, length);
    }

    entry = (rxvm_diag_entry *)malloc(sizeof(*entry));
    if (!entry) {
        free(copy_buf);
        return -1;
    }
    entry->container = container;
    entry->ops = ops;
    entry->flags = flags;
    entry->length = length;
    entry->payload = copy_buf;
    entry->finalizing = 0u;

    rxvm_aux_lock();
    bucket = rxvm_diag_bucket_index(container);
    entry->next = g_diag_buckets[bucket];
    g_diag_buckets[bucket] = entry;
    container->val_flags |= RXVM_VAL_FLAG_HAS_DIAG;
    rxvm_aux_unlock();
    return 0;
}

void *rxvm_value_get_diag_attachment(const value *container,
                                     size_t *out_length,
                                     const rxvm_native_payload_ops **out_ops,
                                     unsigned int *out_flags) {
    void *payload = 0;
    size_t length = 0u;
    const rxvm_native_payload_ops *ops = 0;
    unsigned int flags = 0u;

    if (rxvm_val_has_diag(container)) {
        size_t bucket;
        const rxvm_diag_entry *e;
        rxvm_aux_lock();
        bucket = rxvm_diag_bucket_index(container);
        for (e = g_diag_buckets[bucket]; e; e = e->next) {
            if (e->container == container) {
                payload = e->payload;
                length = e->length;
                ops = e->ops;
                flags = e->flags;
                break;
            }
        }
        rxvm_aux_unlock();
    }
    if (out_length) *out_length = length;
    if (out_ops) *out_ops = ops;
    if (out_flags) *out_flags = flags;
    return payload;
}

void rxvm_value_clear_diag_attachment(value *container) {
    size_t bucket;
    rxvm_diag_entry *found = 0;
    const rxvm_native_payload_ops *ops = 0;

    if (!rxvm_val_has_diag(container)) return;

    rxvm_aux_lock();
    bucket = rxvm_diag_bucket_index(container);
    {
        rxvm_diag_entry *e;
        for (e = g_diag_buckets[bucket]; e; e = e->next) {
            if (e->container == container) {
                if (e->finalizing) {
                    rxvm_aux_unlock();
                    return;
                }
                e->finalizing = 1u;
                found = e;
                ops = e->ops;
                break;
            }
        }
        if (!found) {
            container->val_flags &= (uint8_t)~RXVM_VAL_FLAG_HAS_DIAG;
            rxvm_aux_unlock();
            return;
        }
    }
    rxvm_aux_unlock();

    if (ops && ops->finalize) {
        rxvm_native_payload_finalize_call(ops, container);
    }

    rxvm_aux_lock();
    {
        rxvm_diag_entry **pp = &g_diag_buckets[bucket];
        while (*pp) {
            if (*pp == found) {
                *pp = found->next;
                break;
            }
            pp = &(*pp)->next;
        }
        container->val_flags &= (uint8_t)~RXVM_VAL_FLAG_HAS_DIAG;
    }
    rxvm_aux_unlock();

    free(found->payload);
    free(found);
}

void rxvm_value_copy_diag_attachment(value *dest, const value *source) {
    size_t src_len = 0u;
    const rxvm_native_payload_ops *src_ops = 0;
    unsigned int src_flags = 0u;
    void *src_payload;

    if (!dest || dest == source) return;
    if (rxvm_val_has_diag(dest)) {
        rxvm_value_clear_diag_attachment(dest);
    }
    if (!rxvm_val_has_diag(source)) return;

    src_payload = rxvm_value_get_diag_attachment(source, &src_len, &src_ops, &src_flags);
    if (src_ops && src_ops->copy) {
        rxvm_native_payload_copy_call(src_ops, dest, (value *)source);
        return;
    }
    if (src_ops || src_len) {
        (void)rxvm_value_set_diag_attachment(dest, src_payload, src_len, src_ops, src_flags);
    }
}

void rxvm_value_move_diag_attachment(value *dest, value *source) {
    size_t src_bucket, dst_bucket;
    rxvm_diag_entry **pp;
    rxvm_diag_entry *found = 0;

    if (!dest || !source || dest == source) return;
    if (rxvm_val_has_diag(dest)) {
        rxvm_value_clear_diag_attachment(dest);
    }
    if (!rxvm_val_has_diag(source)) return;

    rxvm_aux_lock();
    src_bucket = rxvm_diag_bucket_index(source);
    pp = &g_diag_buckets[src_bucket];
    while (*pp) {
        if ((*pp)->container == source) {
            found = *pp;
            *pp = found->next;
            break;
        }
        pp = &(*pp)->next;
    }
    source->val_flags &= (uint8_t)~RXVM_VAL_FLAG_HAS_DIAG;
    if (found && dest->kind != RXVM_VAL_DEC_FAST) {
        dst_bucket = rxvm_diag_bucket_index(dest);
        found->container = dest;
        found->next = g_diag_buckets[dst_bucket];
        g_diag_buckets[dst_bucket] = found;
        dest->val_flags |= RXVM_VAL_FLAG_HAS_DIAG;
        rxvm_aux_unlock();
        return;
    }
    rxvm_aux_unlock();

    if (found) {
        free(found->payload);
        free(found);
    }
}

#ifndef NUTF8
/* ============================================================================
 * 4. 4-Slot Thread-Local MRU UTF-8 Cursor Cache for CSTR & COW-Shared Strings
 * ============================================================================ */
#define RXVM_CSTR_MRU_SLOTS 4u

typedef struct rxvm_cstr_mru_slot {
    const value *owner;
    const char *ptr;
    rxvm_string_metric byte_len;
    rxvm_string_metric char_len;
    rxvm_string_metric cache_byte_pos;
    rxvm_string_metric cache_char_pos;
} rxvm_cstr_mru_slot;

#if defined(CREXX_VM_SINGLE_THREADED)
#define RXVM_REF_TLS
#elif defined(_MSC_VER)
#define RXVM_REF_TLS __declspec(thread)
#else
#define RXVM_REF_TLS __thread
#endif

static RXVM_REF_TLS rxvm_cstr_mru_slot g_cstr_mru[RXVM_CSTR_MRU_SLOTS];
static volatile int g_cstr_mru_ever_used = 0;

static void rxvm_cstr_step_fwd(const char *ptr, rxvm_string_metric byte_len,
                               rxvm_string_metric *byte_pos) {
    size_t step, remaining;
    if (*byte_pos >= byte_len) {
        *byte_pos = byte_len;
        return;
    }
    step = utf8codepointcalcsize(ptr + *byte_pos);
    remaining = (size_t)(byte_len - *byte_pos);
    if (step > remaining) step = remaining;
    *byte_pos += (rxvm_string_metric)step;
}

static void rxvm_cstr_step_bwd(const char *ptr, rxvm_string_metric *byte_pos) {
    size_t step;
    if (*byte_pos == 0u) return;
    step = utf8rcodepointcalcsize(ptr + *byte_pos);
    if (step > (size_t)*byte_pos) step = (size_t)*byte_pos;
    *byte_pos -= (rxvm_string_metric)step;
}

void rxvm_cstr_cache_seek(const value *v,
                          const char *ptr,
                          rxvm_string_metric byte_len,
                          rxvm_string_metric char_len,
                          size_t target_char,
                          rxvm_string_metric *out_byte_pos,
                          rxvm_string_metric *out_char_pos) {
    size_t i;
    rxvm_cstr_mru_slot slot;
    int hit = 0;

    if (!g_cstr_mru_ever_used) g_cstr_mru_ever_used = 1;

    if (!ptr) ptr = "";
    for (i = 0u; i < RXVM_CSTR_MRU_SLOTS; i++) {
        if (g_cstr_mru[i].owner == v &&
            g_cstr_mru[i].ptr == ptr &&
            g_cstr_mru[i].byte_len == byte_len &&
            g_cstr_mru[i].char_len == char_len) {
            slot = g_cstr_mru[i];
            while (i > 0u) {
                g_cstr_mru[i] = g_cstr_mru[i - 1u];
                i--;
            }
            g_cstr_mru[0] = slot;
            hit = 1;
            break;
        }
    }
    if (!hit) {
        for (i = RXVM_CSTR_MRU_SLOTS - 1u; i > 0u; i--) {
            g_cstr_mru[i] = g_cstr_mru[i - 1u];
        }
        g_cstr_mru[0].owner = v;
        g_cstr_mru[0].ptr = ptr;
        g_cstr_mru[0].byte_len = byte_len;
        g_cstr_mru[0].char_len = char_len;
        g_cstr_mru[0].cache_byte_pos = 0u;
        g_cstr_mru[0].cache_char_pos = 0u;
    }

    if (target_char >= (size_t)char_len) {
        g_cstr_mru[0].cache_byte_pos = char_len ? byte_len : 0u;
        g_cstr_mru[0].cache_char_pos = char_len ? char_len : 0u;
    } else if (byte_len == char_len) {
        g_cstr_mru[0].cache_byte_pos = (rxvm_string_metric)target_char;
        g_cstr_mru[0].cache_char_pos = (rxvm_string_metric)target_char;
    } else {
        size_t cur_char = (size_t)g_cstr_mru[0].cache_char_pos;
        if (target_char != cur_char) {
            int fwd = target_char > cur_char;
            size_t cost_cur = fwd ? (target_char - cur_char) : (cur_char - target_char);
            if (cost_cur == 1u) {
                if (fwd) {
                    rxvm_cstr_step_fwd(ptr, byte_len, &g_cstr_mru[0].cache_byte_pos);
                    g_cstr_mru[0].cache_char_pos++;
                } else {
                    rxvm_cstr_step_bwd(ptr, &g_cstr_mru[0].cache_byte_pos);
                    g_cstr_mru[0].cache_char_pos--;
                }
            } else {
                size_t cost_start = target_char;
                size_t cost_end = (size_t)char_len - target_char;
                if (cost_start <= cost_cur && cost_start <= cost_end) {
                    g_cstr_mru[0].cache_byte_pos = 0u;
                    g_cstr_mru[0].cache_char_pos = 0u;
                    while ((size_t)g_cstr_mru[0].cache_char_pos < target_char) {
                        rxvm_cstr_step_fwd(ptr, byte_len, &g_cstr_mru[0].cache_byte_pos);
                        g_cstr_mru[0].cache_char_pos++;
                    }
                } else if (cost_end < cost_cur) {
                    g_cstr_mru[0].cache_byte_pos = byte_len;
                    g_cstr_mru[0].cache_char_pos = char_len;
                    while ((size_t)g_cstr_mru[0].cache_char_pos > target_char) {
                        rxvm_cstr_step_bwd(ptr, &g_cstr_mru[0].cache_byte_pos);
                        g_cstr_mru[0].cache_char_pos--;
                    }
                } else if (fwd) {
                    while ((size_t)g_cstr_mru[0].cache_char_pos < target_char) {
                        rxvm_cstr_step_fwd(ptr, byte_len, &g_cstr_mru[0].cache_byte_pos);
                        g_cstr_mru[0].cache_char_pos++;
                    }
                } else {
                    while ((size_t)g_cstr_mru[0].cache_char_pos > target_char) {
                        rxvm_cstr_step_bwd(ptr, &g_cstr_mru[0].cache_byte_pos);
                        g_cstr_mru[0].cache_char_pos--;
                    }
                }
            }
        }
    }

    if (out_byte_pos) *out_byte_pos = g_cstr_mru[0].cache_byte_pos;
    if (out_char_pos) *out_char_pos = g_cstr_mru[0].cache_char_pos;
}

void rxvm_cstr_cache_get(const value *v,
                         const char *ptr,
                         rxvm_string_metric byte_len,
                         rxvm_string_metric *out_byte_pos,
                         rxvm_string_metric *out_char_pos) {
    size_t i;
    if (!g_cstr_mru_ever_used) {
        if (out_byte_pos) *out_byte_pos = 0u;
        if (out_char_pos) *out_char_pos = 0u;
        return;
    }
    if (!ptr) ptr = "";
    for (i = 0u; i < RXVM_CSTR_MRU_SLOTS; i++) {
        if (g_cstr_mru[i].owner == v &&
            g_cstr_mru[i].ptr == ptr &&
            g_cstr_mru[i].byte_len == byte_len) {
            if (out_byte_pos) *out_byte_pos = g_cstr_mru[i].cache_byte_pos;
            if (out_char_pos) *out_char_pos = g_cstr_mru[i].cache_char_pos;
            return;
        }
    }
    if (out_byte_pos) *out_byte_pos = 0u;
    if (out_char_pos) *out_char_pos = 0u;
}

#if UINTPTR_MAX != UINT64_MAX
void rxvm_cstr_cache_reset(const value *v) {
    size_t i;
    if (!g_cstr_mru_ever_used) return;
    for (i = 0u; i < RXVM_CSTR_MRU_SLOTS; i++) {
        if (g_cstr_mru[i].owner == v) {
            g_cstr_mru[i].cache_byte_pos = 0u;
            g_cstr_mru[i].cache_char_pos = 0u;
        }
    }
}
#endif
#endif
