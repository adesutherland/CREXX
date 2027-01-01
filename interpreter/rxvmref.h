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

#ifndef CREXX_RXVMREF_H
#define CREXX_RXVMREF_H

#include "rxvalue.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Keep cheap reference operations local to hot VM value paths. If platform.h
 * has already supplied RX_INLINE we use it; otherwise fall back to static for
 * C90-ish helper targets.
 */
#ifdef RX_INLINE
#define RXVM_REF_INLINE RX_INLINE
#else
#define RXVM_REF_INLINE static inline
#endif

extern uint8_t rxvm_dec_fast_types_nonempty;
extern uint8_t rxvm_references_ever_created;

RXVM_REF_INLINE int rxvm_val_is_fast_overwrite_clean(const value *v) {
    return v->kind <= RXVM_VAL_CSTR &&
           v->kind != RXVM_VAL_DEC_FAST &&
           (v->val_flags & RXVM_VAL_FLAG_OVERWRITE_SLOW_MASK) == 0u;
}

RXVM_REF_INLINE const struct RxGraphTypeRef *rxvm_value_object_type(const value *v) {
    if (!v) return 0;
    if (v->kind == RXVM_VAL_OBJ) return v->u.obj_inline.object_type;
    if (rxvm_val_has_non_obj_type(v)) return rxvm_lookup_non_obj_type((uint16_t)v->meta_i16);
    if (v->kind == RXVM_VAL_DEC_FAST &&
        __builtin_expect(rxvm_dec_fast_types_nonempty != 0u, 0)) {
        return rxvm_get_dec_fast_type_override(v);
    }
    return 0;
}

RXVM_REF_INLINE void rxvm_value_set_object_type(value *v,
                                                const struct RxGraphTypeRef *type_ref) {
    if (!v) return;
    if (v->kind == RXVM_VAL_OBJ) {
        v->u.obj_inline.object_type = type_ref;
        return;
    }
    if (v->kind == RXVM_VAL_DEC_FAST) {
        rxvm_set_dec_fast_type_override(v, type_ref);
        return;
    }
    if (!type_ref) {
        v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_TYPED_NON_OBJ;
        if (!rxvm_val_has_rxpa_signal(v)) v->meta_i16 = 0;
        return;
    }
    {
        uint16_t tid = rxvm_intern_non_obj_type(type_ref);
        v->val_flags = (uint8_t)((v->val_flags & (uint8_t)~RXVM_VAL_FLAG_RXPA_SIGNAL) |
                                 (tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u));
        v->meta_i16 = (int16_t)tid;
    }
}

void rxvm_reference_context_init(rxvm_reference_context *context);
void rxvm_reference_context_free(rxvm_reference_context *context);
rxvm_reference_cell *rxvm_reference_context_find(rxvm_reference_context *context,
                                                 uint64_t id);

rxvm_reference_cell *rxvm_reference_cell_create(rxvm_ref_owner_kind owner_kind,
                                                value *target,
                                                void *owner,
                                                uint64_t owner_generation,
                                                const char *debug_name);
rxvm_reference_cell *rxvm_reference_cell_create_in_context(rxvm_reference_context *context,
                                                           rxvm_ref_owner_kind owner_kind,
                                                           value *target,
                                                           void *owner,
                                                           uint64_t owner_generation,
                                                           const char *debug_name);
void rxvm_reference_cell_release_slow(rxvm_reference_cell *cell);

RXVM_REF_INLINE void rxvm_reference_cell_retain(rxvm_reference_cell *cell) {
    if (cell) cell->retain_count++;
}

RXVM_REF_INLINE void rxvm_reference_cell_release(rxvm_reference_cell *cell) {
    if (cell) rxvm_reference_cell_release_slow(cell);
}

RXVM_REF_INLINE void rxvm_reference_cell_invalidate(rxvm_reference_cell *cell) {
    if (!cell) return;
    cell->state = RXVM_REF_INVALID;
    cell->target = 0;
}

RXVM_REF_INLINE void rxvm_reference_cell_retarget(rxvm_reference_cell *cell,
                                                  rxvm_ref_owner_kind owner_kind,
                                                  value *target,
                                                  void *owner,
                                                  uint64_t owner_generation,
                                                  const char *debug_name) {
    if (!cell) return;
    cell->state = target ? RXVM_REF_VALID : RXVM_REF_INVALID;
    cell->owner_kind = owner_kind;
    cell->target = target;
    cell->owner = owner;
    cell->owner_generation = owner_generation;
    cell->debug_name = debug_name;
}

RXVM_REF_INLINE int rxvm_reference_cell_is_valid(const rxvm_reference_cell *cell) {
    return cell && cell->state == RXVM_REF_VALID && cell->target;
}

RXVM_REF_INLINE value *rxvm_reference_cell_target(const rxvm_reference_cell *cell) {
    return rxvm_reference_cell_is_valid(cell) ? cell->target : 0;
}

/* Out-of-line slow paths for target-identity hash table operations (gated on
 * RXVM_VAL_FLAG_HAS_REF_TARGET in Cache Line 0). */
rxvm_reference_cell *rxvm_reference_identity_lookup_slow(const value *target);
void rxvm_reference_identity_invalidate_slow(value *target);
void rxvm_reference_identity_release_slow(value *target);
void rxvm_reference_identity_move_slow(value *dest, value *source);

rxvm_reference_cell *rxvm_reference_identity_for(value *target,
                                                 rxvm_ref_owner_kind owner_kind,
                                                 void *owner,
                                                 uint64_t owner_generation,
                                                 const char *debug_name);
rxvm_reference_cell *rxvm_reference_identity_for_context(rxvm_reference_context *context,
                                                         value *target,
                                                         rxvm_ref_owner_kind owner_kind,
                                                         void *owner,
                                                         uint64_t owner_generation,
                                                         const char *debug_name);

RXVM_REF_INLINE rxvm_reference_cell *rxvm_reference_value_identity(const value *target) {
    if (!rxvm_val_has_ref_target(target)) return 0;
    return rxvm_reference_identity_lookup_slow(target);
}

RXVM_REF_INLINE void rxvm_reference_identity_invalidate(value *target) {
    if (rxvm_val_has_ref_target(target)) {
        rxvm_reference_identity_invalidate_slow(target);
    }
}

RXVM_REF_INLINE void rxvm_reference_identity_release(value *target) {
    if (rxvm_val_has_ref_target(target)) {
        rxvm_reference_identity_release_slow(target);
    }
}

RXVM_REF_INLINE void rxvm_reference_identity_move(value *dest, value *source) {
    if (!dest || !source || dest == source) return;
    if (rxvm_val_has_ref_target(dest) || rxvm_val_has_ref_target(source)) {
        rxvm_reference_identity_move_slow(dest, source);
    }
}

/* Reference-value payload accessors (active when v->kind == RXVM_VAL_REF). */
RXVM_REF_INLINE rxvm_reference_cell *rxvm_reference_value_payload(const value *v) {
    return (v && v->kind == RXVM_VAL_REF) ? v->u.reference_payload : 0;
}

RXVM_REF_INLINE void rxvm_reference_value_release_payload(value *target) {
    rxvm_reference_cell *cell;
    if (!target || target->kind != RXVM_VAL_REF) return;
    cell = target->u.reference_payload;
    target->kind = RXVM_VAL_NONE;
    target->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
    target->meta_i16 = 0;
    target->u.int_value = 0;
    if (cell) rxvm_reference_cell_release(cell);
}

void rxvm_reference_value_prepare_slot_for_ref(value *target);

RXVM_REF_INLINE void rxvm_reference_value_set_payload(value *target, rxvm_reference_cell *cell) {
    if (!target) return;
    if (cell) rxvm_reference_cell_retain(cell);
    rxvm_reference_value_prepare_slot_for_ref(target);
    if (cell) {
        target->kind = RXVM_VAL_REF;
        target->u.reference_payload = cell;
    } else {
        target->kind = RXVM_VAL_NONE;
        target->u.int_value = 0;
    }
}

RXVM_REF_INLINE void rxvm_reference_value_copy_payload(value *dest, const value *source) {
    rxvm_reference_cell *src_cell = rxvm_reference_value_payload(source);
    rxvm_reference_value_set_payload(dest, src_cell);
}

RXVM_REF_INLINE void rxvm_reference_value_move_payload(value *dest, value *source) {
    rxvm_reference_cell *src_cell;
    if (!dest || !source || dest == source) return;
    src_cell = rxvm_reference_value_payload(source);
    rxvm_reference_value_prepare_slot_for_ref(dest);
    if (src_cell) {
        dest->kind = RXVM_VAL_REF;
        dest->u.reference_payload = src_cell;
        source->kind = RXVM_VAL_NONE;
        source->u.int_value = 0;
    } else {
        dest->kind = RXVM_VAL_NONE;
        dest->u.int_value = 0;
    }
}

typedef int (*rxvm_attrlink_liveness_fn)(value *const *attributes,
                                         size_t max_num_attributes,
                                         value *const *attribute_buffers,
                                         uint32_t num_attribute_buffers);

void rxvm_attrlink_quarantine_enter(void);
void rxvm_attrlink_quarantine_leave(void);
int rxvm_attrlink_quarantine_is_active(void);
void rxvm_attrlink_set_liveness_fn(rxvm_attrlink_liveness_fn fn);
int rxvm_attrlink_box_is_live(const rxvm_obj_box *box);
int rxvm_attrlink_quarantine_try_defer(rxvm_obj_box *box,
                                       void (*destroy_slot_fn)(value *),
                                       void (*free_fn)(void *));

#ifdef __cplusplus
}
#endif

#endif
