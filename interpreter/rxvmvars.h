/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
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

/* CREXX
 * RUNTIME Variable Support (UOR64 64B 1-Cache-Line Single-Domain Tagged Union)
 */

#ifndef CREXX_RXVMVARS_H
#define CREXX_RXVMVARS_H

#include "platform.h"
#include "rxbin.h"
#ifndef NUTF8
#include "utf.h"
#endif
#include "../binutils/include/rxflags.h"
#include "../binutils/include/rxnumparse.h"
#include "rxvmmemory.h"
#include "rxvmref.h"
#include "rxpacompat.h"

#include <assert.h>
#include <stdlib.h>
#include <math.h>
#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define RXVM_VARS_COLD_NOINLINE static __attribute__((noinline, unused))
#elif defined(_MSC_VER)
#define RXVM_VARS_COLD_NOINLINE static __declspec(noinline)
#else
#define RXVM_VARS_COLD_NOINLINE static
#endif

/* Tests may replace the failure-atomic slice allocation boundary. */
#ifdef RXVM_VALUE_MALLOC
#define RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR 1
#else
#define RXVM_VALUE_MALLOC(size_) rxvm_memory_alloc_bytes(0, (size_))
#endif

#ifndef RXVM_VALUE_FREE
#ifdef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
#define RXVM_VALUE_FREE(pointer_) free((pointer_))
#else
#define RXVM_VALUE_FREE(pointer_) ((void)rxvm_memory_release((pointer_)))
#endif
#endif

#ifndef RXVM_VALUE_RESIZE
#ifdef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
#define RXVM_VALUE_RESIZE(pointer_, copy_size_, new_size_) \
    realloc((pointer_), (new_size_))
#else
#define RXVM_VALUE_RESIZE(pointer_, copy_size_, new_size_) \
    rxvm_memory_resize_bytes(0, (pointer_), (copy_size_), (new_size_))
#endif
#endif

#ifndef RXVM_VALUE_ALLOC_VALUES
#ifdef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
#define RXVM_VALUE_ALLOC_VALUES(count_) \
    RXVM_VALUE_MALLOC(sizeof(value) * (count_))
#else
#define RXVM_VALUE_ALLOC_VALUES(count_) \
    rxvm_memory_alloc_values(0, (count_))
#endif
#endif

/* Associative stem sidecar owned by RXVM_VAL_STEM (4 embedded union values). */
typedef struct rxvm_stem_box {
    value table_bin; /* STH1 hash/entry byte directory (COW-shareable BIN) */
    value keys;      /* Insertion-ordered key array (OBJ) */
    value values;    /* Insertion-ordered value array (OBJ) */
    value def_val;   /* Current stem default string value */
} rxvm_stem_box;

#ifdef CREXX_VM_PROFILING
#include "rxvmprofile.h"
#define RXVM_PROFILE_RECORD_ALLOCATION(kind_, bytes_, value_slots_) \
    rxvm_profile_record_allocation((kind_), (bytes_), (value_slots_))
#define RXVM_PROFILE_RECORD_VALUE(operation_, payload_) \
    rxvm_profile_record_value_operation((operation_), (payload_))
#define RXVM_PANEL_COUNT(metric_, count_, bytes_) \
    rxvm_profile_panel_metric((metric_), (count_), (bytes_))
#define RXVM_PANEL_COPY_BYTES(bytes_) rxvm_profile_panel_copy_bytes((bytes_))
#define RXVM_PANEL_COPY_ROLE(role_) rxvm_profile_panel_copy_role((role_))
#define RXVM_PANEL_COPY_CANDIDATE(dest_, source_) rxvm_profile_panel_candidate((dest_), (source_))
#define RXVM_PROFILE_REGISTER_VALUE(payload_) \
    rxvm_profile_register_value((payload_))
#define RXVM_PROFILE_MARK_VALUE_ORIGIN(payload_, origin_) \
    rxvm_profile_mark_value_origin((payload_), (origin_))
#define RXVM_PROFILE_RECORD_VALUE_STORAGE(payload_) \
    rxvm_profile_record_value_storage((payload_))
#define RXVM_PROFILE_RECORD_VALUE_STORAGE_IF_REGISTERED(payload_) \
    rxvm_profile_record_value_storage_if_registered((payload_))
#else
#define RXVM_PROFILE_RECORD_ALLOCATION(kind_, bytes_, value_slots_) ((void)0)
#define RXVM_PROFILE_RECORD_VALUE(operation_, payload_) ((void)0)
#define RXVM_PANEL_COUNT(metric_, count_, bytes_) ((void)0)
#define RXVM_PANEL_COPY_BYTES(bytes_) ((void)0)
#define RXVM_PANEL_COPY_ROLE(role_) ((void)0)
#define RXVM_PANEL_COPY_CANDIDATE(dest_, source_) ((void)0)
#define RXVM_PROFILE_REGISTER_VALUE(payload_) ((void)0)
#define RXVM_PROFILE_MARK_VALUE_ORIGIN(payload_, origin_) ((void)0)
#define RXVM_PROFILE_RECORD_VALUE_STORAGE(payload_) ((void)0)
#define RXVM_PROFILE_RECORD_VALUE_STORAGE_IF_REGISTERED(payload_) ((void)0)
#endif

/* Forward declarations */
static void extract_double_decimal(numeric_context *num_context, value *coefficient, value *exponent, double value);
static void extract_integer_decimal(numeric_context *num_context, value *coefficient, value *exponent, rxinteger value);
static void RexxDecimalFormat(numeric_context *num_context, value *coefficient_value, value *exponent_value, value *formatted_output_value);
RX_MOSTLYINLINE void clear_value_contents(value *v);
RX_MOSTLYINLINE void reset_value_storage_for_reuse(value *v);
RX_MOSTLYINLINE void destroy_value_storage(value *v);
RX_MOSTLYINLINE void clear_value(value *v);
RX_MOSTLYINLINE void release_value_reference_lifetime(value *v);
RX_MOSTLYINLINE void copy_value(value *dest, value *source);
RX_INLINE void move_value(value *dest, value *source);
RX_MOSTLYINLINE void reclaim_attribute_storage(value *v);
RXVM_VARS_COLD_NOINLINE void clear_binary_payload(value *v);

#define RXVM_COW_MIN_BYTES ((size_t)64u)

#define RXVM_VALUE_STRING_IS_COW(value_) \
    ((value_) && (value_)->kind == RXVM_VAL_STR && \
     ((value_)->val_flags & RXVM_VAL_FLAG_COW_SHARED) != 0u)
#define RXVM_VALUE_BINARY_IS_COW(value_) \
    ((value_) && (value_)->kind == RXVM_VAL_BIN && \
     ((value_)->val_flags & RXVM_VAL_FLAG_COW_SHARED) != 0u)

#define RXVM_VALUE_STRING_CAPACITY(value_) rxvm_str_capacity((value_))
#define RXVM_VALUE_BINARY_CAPACITY(value_) rxvm_bin_capacity((value_))

/* Returns the underlying COW-tracked worker allocation base pointer for STR / BIN. */
RX_INLINE void *rxvm_str_alloc_base(const value *v) {
    return (v && v->kind == RXVM_VAL_STR) ? (void *)v->u.str : 0;
}

RX_INLINE void *rxvm_bin_alloc_base(const value *v) {
    return (v && v->kind == RXVM_VAL_BIN) ? (void *)v->u.bin.box : 0;
}

/*
 * Returns required buffer size - the smallest power of two that's greater or
 * equal to a given value. A minimum size is enforced.
 */
RX_INLINE size_t power_of_two_size(size_t val) {
    if (val == 0) return 0;
    size_t new_size = val > 8 ? val : 8;
    new_size--;
    new_size |= new_size >> 1;
    new_size |= new_size >> 2;
    new_size |= new_size >> 4;
    new_size |= new_size >> 8;
    new_size |= new_size >> 16;
#if UINTPTR_MAX == UINT64_MAX
    new_size |= new_size >> 32;
#endif
    new_size++;
    return new_size;
}

RX_INLINE size_t buffer_size(size_t val) {
    if (val <= SMALLEST_STRING_BUFFER_LENGTH)
        return SMALLEST_STRING_BUFFER_LENGTH;
    return power_of_two_size(val);
}

/* Maximum attribute count whose power-of-two capacity fits without size_t wrap. */
#define RXVM_MAX_ATTRIBUTES ((SIZE_MAX / sizeof(value)) >> 1)

static void rxvm_vars_free_wrapper(void *ptr) {
    if (ptr) RXVM_VALUE_FREE(ptr);
}

static void rxvm_vars_destroy_slot_wrapper(value *slot) {
    if (slot) destroy_value_storage(slot);
}

/* Release all child attribute storage owned by an inline rxvm_obj_box.
 * When changing type during execution, retain linked slabs while an ATTRLINK
 * alias may still point into them. The outermost exit drains any remainder. */
RXVM_VARS_COLD_NOINLINE void rxvm_clear_obj_inline_ex(rxvm_obj_box *box,
                                                      int allow_quarantine) {
    size_t i;
    if (!box) return;
    if (allow_quarantine &&
        (box->reserved & RXVM_OBJ_FLAG_HAS_ATTRLINK) != 0u &&
        rxvm_attrlink_quarantine_try_defer(box, rxvm_vars_destroy_slot_wrapper,
                                           rxvm_vars_free_wrapper)) {
        if (box->native_payload) {
            RXVM_VALUE_FREE(box->native_payload);
            box->native_payload = 0;
        }
        memset(box, 0, sizeof(*box));
        return;
    }
    if (box->attributes) {
        for (i = 0; i < box->max_num_attributes; i++) {
            if (box->attributes[i]) {
                destroy_value_storage(box->attributes[i]);
            }
        }
    }
    if (box->attribute_buffers) {
        for (i = 0; i < box->num_attribute_buffers; i++) {
            if (box->attribute_buffers[i]) {
                RXVM_VALUE_FREE(box->attribute_buffers[i]);
            }
        }
        RXVM_VALUE_FREE(box->attribute_buffers);
    }
    if (box->attributes) {
        RXVM_VALUE_FREE(box->attributes);
    }
    if (box->native_payload) {
        RXVM_VALUE_FREE(box->native_payload);
        box->native_payload = 0;
    }
    memset(box, 0, sizeof(*box));
}

RXVM_VARS_COLD_NOINLINE void rxvm_clear_obj_inline(rxvm_obj_box *box) {
    rxvm_clear_obj_inline_ex(box, 0);
}

/* Release an owned stem box and all 4 embedded values. */
RXVM_VARS_COLD_NOINLINE void rxvm_free_stem_box(rxvm_stem_box *stem) {
    if (!stem) return;
    destroy_value_storage(&stem->table_bin);
    destroy_value_storage(&stem->keys);
    destroy_value_storage(&stem->values);
    destroy_value_storage(&stem->def_val);
    RXVM_VALUE_FREE(stem);
}

/* Release any active heap sidecar on `v`, preserving status flags and HAS_REF_TARGET,
 * and optionally migrating any active object_type into non-OBJ interned metadata. */
RXVM_VARS_COLD_NOINLINE void rxvm_release_active_domain_slow(
        value *v, int preserve_object_type) {
    const struct RxGraphTypeRef *keep_type =
            preserve_object_type ? rxvm_value_object_type(v) : 0;
    uint8_t keep_persistent = (uint8_t)(v->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);

    if (rxvm_val_has_diag(v)) {
        rxvm_value_clear_diag_attachment(v);
    }

    switch (v->kind) {
        case RXVM_VAL_STR:
            if (v->u.str) RXVM_VALUE_FREE(v->u.str);
            break;
        case RXVM_VAL_BIN:
            clear_binary_payload(v);
            break;
        case RXVM_VAL_OBJ:
            if (v->u.obj_inline.native_payload) {
                clear_binary_payload(v);
            }
            rxvm_clear_obj_inline_ex(&v->u.obj_inline, 1);
            break;
        case RXVM_VAL_DEC_HEAP:
            if (v->u.decimal_value) {
                rxvm_decimal_metadata *hdr =
                        rxvm_value_decimal_header_from_data(v->u.decimal_value);
                RXVM_VALUE_FREE(hdr);
            }
            break;
        case RXVM_VAL_DEC_FAST:
            rxvm_clear_dec_fast_type_override(v);
            break;
        case RXVM_VAL_REF:
            if (v->u.reference_payload) {
                rxvm_reference_cell_release(v->u.reference_payload);
            }
            break;
        case RXVM_VAL_STEM:
            rxvm_free_stem_box(v->u.stem);
            break;
        default:
            break;
    }

    v->kind = RXVM_VAL_NONE;
    v->val_flags = keep_persistent;
    v->meta_i16 = 0;
    v->u.int_value = 0;

    if (keep_type) {
        uint16_t tid = rxvm_intern_non_obj_type(keep_type);
        if (tid) {
            v->val_flags |= RXVM_VAL_FLAG_TYPED_NON_OBJ;
            v->meta_i16 = (int16_t)tid;
        }
    }
}

#define RXVM_IS_OWNING_CONTAINER(v_) \
    ((v_) && ((v_)->kind == RXVM_VAL_OBJ || (v_)->kind == RXVM_VAL_STEM))

/* Detach an active OBJ or STEM container from `dest` into `retired` before
 * copying from a `source` value that may reside inside `dest`'s own child
 * attribute/stem storage, then destroy `retired` once `dest` is populated. */
RXVM_VARS_COLD_NOINLINE void rxvm_detach_owned_container_slow(
        value *dest, value *retired, int preserve_object_type) {
    const struct RxGraphTypeRef *keep_type =
            preserve_object_type ? rxvm_value_object_type(dest) : 0;
    uint8_t keep_flags = (uint8_t)(dest->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK |
             (rxvm_val_has_diag(dest) ? RXVM_VAL_FLAG_HAS_DIAG : 0u)));

    memset(retired, 0, sizeof(*retired));
    retired->kind = dest->kind;
    retired->u = dest->u;

    dest->kind = RXVM_VAL_NONE;
    dest->val_flags = keep_flags;
    dest->meta_i16 = 0;
    dest->u.int_value = 0;

    if (keep_type) {
        uint16_t tid = rxvm_intern_non_obj_type(keep_type);
        if (tid) {
            dest->val_flags |= RXVM_VAL_FLAG_TYPED_NON_OBJ;
            dest->meta_i16 = (int16_t)tid;
        }
    }
}

RXVM_VARS_COLD_NOINLINE void rxvm_finalize_detached_container(value *retired) {
    if (!retired || retired->kind == RXVM_VAL_NONE) return;
    destroy_value_storage(retired);
}

/* --- Decimal Heap & Fast Inline Storage --- */
RX_INLINE void rxvm_dec_fast_store(value *v, uint64_t coeff, int16_t exp,
                                   uint8_t digits, int is_neg) {
    const struct RxGraphTypeRef *keep_type;
    if (!v) return;
    keep_type = (v->kind != RXVM_VAL_DEC_FAST && rxvm_val_has_non_obj_type(v))
            ? rxvm_value_object_type(v) : 0;
    if (__builtin_expect(v->kind > RXVM_VAL_CSTR || rxvm_val_has_diag(v), 0)) {
        if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
        if (v->kind > RXVM_VAL_CSTR) {
            keep_type = rxvm_value_object_type(v);
            rxvm_release_active_domain_slow(v, 0);
        }
    }
    v->kind = RXVM_VAL_DEC_FAST;
    v->val_flags = rxvm_dec_fast_pack_flags(v->val_flags, digits, is_neg);
    v->meta_i16 = exp;
    v->u.dec_fast_coeff = coeff;
    if (__builtin_expect(keep_type != 0, 0)) {
        rxvm_set_dec_fast_type_override(v, keep_type);
    }
}

RX_MOSTLYINLINE void *rxvm_value_reserve_decimal(value *v, size_t size) {
    rxvm_decimal_metadata *header = 0;
    rxvm_decimal_metadata *replacement;
    size_t allocation_size;
    size_t allocation_capacity;
    size_t copy_size;

    if (!v || size > SIZE_MAX - sizeof(*header)) return 0;
    if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
    /* size == 0u allows decimal plugins without rxvmvars.h linkage to release
     * any active non-scalar heap sidecar before installing inline DEC_FAST. */
    if (size == 0u) {
        if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(v, 1);
        }
        return 0;
    }
    if (v->kind != RXVM_VAL_DEC_HEAP) {
        if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(v, 1);
        } else {
            uint16_t keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
            uint8_t keep_flags = (uint8_t)(v->val_flags &
                    (RXVM_VAL_FLAG_PERSISTENT_MASK |
                     (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
            v->val_flags = keep_flags;
            v->meta_i16 = (int16_t)keep_tid;
        }
        v->kind = RXVM_VAL_DEC_HEAP;
        v->u.decimal_value = 0;
    } else {
        header = rxvm_value_decimal_header_from_data(v->u.decimal_value);
    }

    if (!header || size > header->capacity) {
        allocation_size = sizeof(*header) + size;
        copy_size = header ? sizeof(*header) + header->length : 0u;
        replacement = (rxvm_decimal_metadata *)RXVM_VALUE_RESIZE(
                header, copy_size, allocation_size);
        if (!replacement) return 0;
#ifdef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
        allocation_capacity = allocation_size;
#else
        allocation_capacity = rxvm_memory_capacity(replacement);
#endif
        replacement->capacity = allocation_capacity > sizeof(*replacement)
                ? allocation_capacity - sizeof(*replacement)
                : size;
        header = replacement;
        v->u.decimal_value = header + 1;
    }
    header->length = size;
    return v->u.decimal_value;
}

RX_MOSTLYINLINE void rxvm_value_release_decimal_storage(value *v) {
    if (!v) return;
    if (v->kind == RXVM_VAL_DEC_FAST) {
        rxvm_clear_dec_fast_type_override(v);
        v->kind = RXVM_VAL_NONE;
        v->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
        v->meta_i16 = 0;
        v->u.int_value = 0;
        return;
    }
    if (v->kind == RXVM_VAL_DEC_HEAP) {
        if (v->u.decimal_value) {
            rxvm_decimal_metadata *header =
                    rxvm_value_decimal_header_from_data(v->u.decimal_value);
            RXVM_VALUE_FREE(header);
        }
        v->kind = RXVM_VAL_NONE;
        v->val_flags &= (uint8_t)(RXVM_VAL_FLAG_PERSISTENT_MASK |
                                  RXVM_VAL_FLAG_HAS_DIAG |
                                  RXVM_VAL_FLAG_TYPED_NON_OBJ);
        if (!(v->val_flags & RXVM_VAL_FLAG_TYPED_NON_OBJ)) v->meta_i16 = 0;
        v->u.int_value = 0;
    }
}

RX_MOSTLYINLINE int rxvm_value_copy_decimal(value *dest, const value *source) {
    value retired;
    int had_retired = 0;
    int rc = 0;
    if (dest == source) return 0;
    if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(dest), 0)) {
        rxvm_detach_owned_container_slow(dest, &retired, 1);
        had_retired = 1;
    }
    if (rxvm_value_is_fast_decimal(source)) {
        rxvm_dec_fast_store(dest,
                            rxvm_dec_fast_coeff(source),
                            rxvm_dec_fast_exp(source),
                            rxvm_dec_fast_digits(source),
                            rxvm_dec_fast_is_neg(source));
    } else {
        size_t len = rxvm_value_heap_decimal_length(source);
        const void *src_data = rxvm_value_decimal_data(source);
        void *storage;
        if (!src_data || len == 0u) {
            rxvm_value_set_decimal_length(dest, 0u);
        } else {
            storage = rxvm_value_reserve_decimal(dest, len);
            if (!storage) {
                rc = -1;
            } else {
                memcpy(storage, src_data, len);
            }
        }
    }
    if (__builtin_expect(had_retired, 0)) {
        rxvm_finalize_detached_container(&retired);
    }
    return rc;
}

/* --- String Metric & UTF-8 Helpers --- */
RX_INLINE int rxvm_value_string_metric_fits(size_t metric) {
    return metric <= (size_t)UINT32_MAX;
}

#if defined(__clang__) || defined(__GNUC__)
__attribute__((cold, noinline, noreturn))
#elif defined(_MSC_VER)
__declspec(noinline)
#endif
static void rxvm_value_string_metric_overflow(void) {
    abort();
}

RX_INLINE rxvm_string_metric rxvm_value_narrow_string_metric_or_fail(
        size_t metric) {
    if (metric > (size_t)UINT32_MAX)
        rxvm_value_string_metric_overflow();
    return (rxvm_string_metric)metric;
}

RX_INLINE rxvm_string_metric rxvm_value_string_size_add_or_fail(
        size_t left, size_t right) {
    size_t result;
    if (left > (size_t)UINT32_MAX ||
        right > (size_t)UINT32_MAX - left)
        rxvm_value_string_metric_overflow();
    result = left + right;
    return (rxvm_string_metric)result;
}

#ifndef NUTF8
RX_INLINE rxvm_string_metric rxvm_str_chars(const value *v) {
    if (!v) return 0u;
    if (v->kind == RXVM_VAL_SSO) return (rxvm_string_metric)v->u.sso.char_len;
    if (v->kind == RXVM_VAL_STR && v->u.str) return v->u.str->char_len;
    if (v->kind == RXVM_VAL_CSTR) {
#if UINTPTR_MAX == UINT64_MAX
        return v->u.cstr.char_len;
#else
        if ((v->status.all_type_flags & RXFLAG_LANG_NORMAL_FORM_MASK) != 0u)
            return v->u.cstr.byte_len;
        return (rxvm_string_metric)utf8nlen(
                v->u.cstr.ptr ? v->u.cstr.ptr : "", v->u.cstr.byte_len);
#endif
    }
    return 0u;
}

RX_INLINE rxvm_string_metric rxvm_str_cache_byte_pos(const value *v) {
    if (!v) return 0u;
    if (v->kind == RXVM_VAL_SSO) return (rxvm_string_metric)v->u.sso.cache_byte_pos;
    if (v->kind == RXVM_VAL_STR && v->u.str && !rxvm_val_is_cow_shared(v)) {
        return v->u.str->cache_byte_pos;
    }
#if UINTPTR_MAX == UINT64_MAX
    if (v->kind == RXVM_VAL_CSTR) return v->u.cstr.cache_byte_pos;
#endif
    if (v->kind == RXVM_VAL_CSTR || rxvm_val_is_cow_shared(v)) {
        rxvm_string_metric bpos = 0u;
        rxvm_cstr_cache_get(v, rxvm_str_ptr(v), rxvm_str_len(v), &bpos, 0);
        return bpos;
    }
    return 0u;
}

RX_INLINE rxvm_string_metric rxvm_str_cache_char_pos(const value *v) {
    if (!v) return 0u;
    if (v->kind == RXVM_VAL_SSO) return (rxvm_string_metric)v->u.sso.cache_char_pos;
    if (v->kind == RXVM_VAL_STR && v->u.str && !rxvm_val_is_cow_shared(v)) {
        return v->u.str->cache_char_pos;
    }
#if UINTPTR_MAX == UINT64_MAX
    if (v->kind == RXVM_VAL_CSTR) return v->u.cstr.cache_char_pos;
#endif
    if (v->kind == RXVM_VAL_CSTR || rxvm_val_is_cow_shared(v)) {
        rxvm_string_metric cpos = 0u;
        rxvm_cstr_cache_get(v, rxvm_str_ptr(v), rxvm_str_len(v), 0, &cpos);
        return cpos;
    }
    return 0u;
}
#endif

RX_INLINE void clear_vm_private_flags(value *v) {
    v->status.all_type_flags &= ~RXFLAG_VM_PRIVATE_MASK;
}

RX_INLINE void set_vm_private_flags(value *v, uint32_t flags) {
    v->status.all_type_flags = (v->status.all_type_flags & ~RXFLAG_VM_PRIVATE_MASK) |
                               (flags & RXFLAG_VM_PRIVATE_MASK);
}

RX_INLINE void copy_vm_private_flags(value *dest, const value *source) {
    set_vm_private_flags(dest, source->status.all_type_flags);
}

RX_INLINE void clear_string_normalization_certificates(value *v) {
    v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
}

RX_INLINE void mark_string_normalization_certificates(value *v,
                                                       uint32_t flags) {
    v->status.all_type_flags |= flags & RXFLAG_LANG_NORMAL_FORM_MASK;
}

RX_INLINE void copy_string_normalization_certificates(
        value *dest, const value *source) {
    dest->status.all_type_flags =
            (dest->status.all_type_flags & ~RXFLAG_LANG_NORMAL_FORM_MASK) |
            (source->status.all_type_flags & RXFLAG_LANG_NORMAL_FORM_MASK);
}

RX_INLINE int has_string_normalization_certificate(const value *v,
                                                   uint32_t flag) {
    uint32_t requested = flag & RXFLAG_LANG_NORMAL_FORM_MASK;
    return requested &&
           (v->status.all_type_flags & requested) == requested;
}

RX_INLINE int value_is_uninitialized_object(const value *v) {
    return v &&
           (v->status.all_type_flags & RXFLAG_VM_OBJECT_UNINITIALIZED) != 0;
}

RX_INLINE void mark_value_uninitialized_object(value *v) {
    if (!v) return;
    set_vm_private_flags(v, v->status.all_type_flags | RXFLAG_VM_OBJECT_UNINITIALIZED);
}

RX_INLINE void clear_value_uninitialized_object(value *v) {
    if (!v) return;
    set_vm_private_flags(v, v->status.all_type_flags & ~RXFLAG_VM_OBJECT_UNINITIALIZED);
}

RX_INLINE void clear_utf8_flags(value *v) {
    v->status.all_type_flags &= ~RXFLAG_VM_UTF8_MASK;
}

/* Allocate a fresh co-allocated rxvm_str_box with `capacity` usable bytes + 1 NUL byte. */
RX_INLINE rxvm_str_box *rxvm_alloc_str_box(size_t capacity) {
    size_t alloc_bytes;
    rxvm_str_box *box;
    if (capacity > SIZE_MAX - sizeof(rxvm_str_box) - 1u) return 0;
    alloc_bytes = sizeof(rxvm_str_box) + capacity + 1u;
    box = (rxvm_str_box *)RXVM_VALUE_MALLOC(alloc_bytes);
    if (!box) return 0;
    RXVM_PROFILE_RECORD_ALLOCATION(
            RXVM_PROFILE_ALLOC_STRING_BUFFER, alloc_bytes, 0);
    box->capacity = capacity;
    box->byte_len = 0u;
#ifndef NUTF8
    box->char_len = 0u;
    box->cache_byte_pos = 0u;
    box->cache_char_pos = 0u;
#endif
    rxvm_str_box_data(box)[0] = '\0';
    return box;
}

/* Guard-free stores for values already owning a writable SSO or RXVM_VAL_STR. */
RX_INLINE void rxvm_value_set_string_length_known(
        value *v, rxvm_string_metric length) {
    v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
    if (v->kind == RXVM_VAL_SSO) {
        v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_MEMO_INT;
        v->u.sso.byte_len = (uint8_t)length;
    } else if (v->kind == RXVM_VAL_STR && v->u.str) {
        v->u.str->byte_len = length;
    } else if (v->kind == RXVM_VAL_CSTR) {
        v->u.cstr.byte_len = length;
    }
}

#ifndef NUTF8
RX_INLINE void rxvm_value_set_string_chars_known(
        value *v, rxvm_string_metric chars) {
    if (v->kind == RXVM_VAL_SSO) {
        v->u.sso.char_len = (uint8_t)chars;
    } else if (v->kind == RXVM_VAL_STR && v->u.str) {
        v->u.str->char_len = chars;
    }
#if UINTPTR_MAX == UINT64_MAX
    else if (v->kind == RXVM_VAL_CSTR) {
        v->u.cstr.char_len = chars;
    }
#endif
}
#endif

RX_INLINE void prep_string_buffer_metric(value *v, rxvm_string_metric length);

RX_INLINE int rxvm_value_try_set_string_length(value *v, size_t length) {
    if (!rxvm_value_string_metric_fits(length)) return -1;
    v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
    if (v->kind == RXVM_VAL_SSO && length <= RXVM_SSO_MAX_LEN) {
        v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_MEMO_INT;
        v->u.sso.byte_len = (uint8_t)length;
    } else if (v->kind == RXVM_VAL_STR && v->u.str && !rxvm_val_is_cow_shared(v) &&
        length <= v->u.str->capacity) {
        v->u.str->byte_len = (rxvm_string_metric)length;
    } else if (v->kind == RXVM_VAL_CSTR && length <= (size_t)v->u.cstr.byte_len) {
        v->u.cstr.byte_len = (rxvm_string_metric)length;
    } else {
        rxvm_str_box *box = (v->kind == RXVM_VAL_STR && v->u.str && !rxvm_val_is_cow_shared(v))
                ? v->u.str : 0;
        if (!box) {
            box = rxvm_alloc_str_box(SMALLEST_STRING_BUFFER_LENGTH);
            if (!box) return -1;
            if (v->kind > RXVM_VAL_CSTR) rxvm_release_active_domain_slow(v, 1);
            v->kind = RXVM_VAL_STR;
            v->val_flags &= (uint8_t)~(RXVM_VAL_FLAG_COW_SHARED | RXVM_VAL_FLAG_RXPA_SIGNAL | RXVM_VAL_FLAG_MEMO_INT);
            v->u.str = box;
        }
        v->u.str->byte_len = (rxvm_string_metric)length;
    }
    return 0;
}

#ifndef NUTF8
RX_INLINE int rxvm_value_try_set_string_chars(value *v, size_t chars) {
    if (!rxvm_value_string_metric_fits(chars)) return -1;
    if (v->kind == RXVM_VAL_SSO && chars <= RXVM_SSO_MAX_LEN) {
        v->u.sso.char_len = (uint8_t)chars;
        return 0;
    }
    if (v->kind != RXVM_VAL_STR || !v->u.str || rxvm_val_is_cow_shared(v)) {
        size_t req = rxvm_str_len(v);
        if (req <= RXVM_SSO_MAX_LEN) req = RXVM_SSO_MAX_LEN + 1u;
        if (rxvm_value_try_set_string_length(v, req) != 0) return -1;
    }
    if (v->kind == RXVM_VAL_STR && v->u.str) {
        v->u.str->char_len = (rxvm_string_metric)chars;
    }
    return 0;
}

RX_INLINE int rxvm_value_try_set_string_cache_byte_pos(value *v, size_t pos) {
    if (!rxvm_value_string_metric_fits(pos)) return -1;
    if (v->kind == RXVM_VAL_SSO && pos <= RXVM_SSO_MAX_LEN) {
        v->u.sso.cache_byte_pos = (uint8_t)pos;
        return 0;
    }
    if (v->kind != RXVM_VAL_STR || !v->u.str || rxvm_val_is_cow_shared(v)) {
        size_t req = rxvm_str_len(v);
        if (req <= RXVM_SSO_MAX_LEN) req = RXVM_SSO_MAX_LEN + 1u;
        if (rxvm_value_try_set_string_length(v, req) != 0) return -1;
    }
    if (v->kind == RXVM_VAL_STR && v->u.str) {
        v->u.str->cache_byte_pos = (rxvm_string_metric)pos;
    }
    return 0;
}

RX_INLINE int rxvm_value_try_set_string_cache_char_pos(value *v, size_t pos) {
    if (!rxvm_value_string_metric_fits(pos)) return -1;
    if (v->kind == RXVM_VAL_SSO && pos <= RXVM_SSO_MAX_LEN) {
        v->u.sso.cache_char_pos = (uint8_t)pos;
        return 0;
    }
    if (v->kind != RXVM_VAL_STR || !v->u.str || rxvm_val_is_cow_shared(v)) {
        size_t req = rxvm_str_len(v);
        if (req <= RXVM_SSO_MAX_LEN) req = RXVM_SSO_MAX_LEN + 1u;
        if (rxvm_value_try_set_string_length(v, req) != 0) return -1;
    }
    if (v->kind == RXVM_VAL_STR && v->u.str) {
        v->u.str->cache_char_pos = (rxvm_string_metric)pos;
    }
    return 0;
}

RX_INLINE void string_cache_reset(value *v) {
    if (!v) return;
    if (v->kind == RXVM_VAL_SSO) {
        v->u.sso.cache_byte_pos = 0u;
        v->u.sso.cache_char_pos = 0u;
    } else if (v->kind == RXVM_VAL_STR && v->u.str && !rxvm_val_is_cow_shared(v)) {
        v->u.str->cache_byte_pos = 0u;
        v->u.str->cache_char_pos = 0u;
#if UINTPTR_MAX == UINT64_MAX
    } else if (v->kind == RXVM_VAL_CSTR) {
        v->u.cstr.cache_byte_pos = 0u;
        v->u.cstr.cache_char_pos = 0u;
#endif
    } else if (v->kind == RXVM_VAL_CSTR || rxvm_val_is_cow_shared(v)) {
        rxvm_cstr_cache_reset(v);
    }
}

RX_INLINE int has_utf8_valid_count(const value *v) {
    return (v->status.all_type_flags & RXFLAG_VM_UTF8_MASK) ==
           RXFLAG_VM_UTF8_MASK;
}

RX_INLINE int has_utf8_valid_count_or_empty(const value *v) {
    return rxvm_str_len(v) == 0u || has_utf8_valid_count(v);
}

RX_INLINE void mark_utf8_valid_count(value *v) {
    v->status.all_type_flags |= RXFLAG_VM_UTF8_MASK;
}

RX_INLINE void mark_ascii_string_valid_count(value *v) {
    rxvm_value_set_string_chars_known(v, rxvm_str_len(v));
    string_cache_reset(v);
    mark_utf8_valid_count(v);
    mark_string_normalization_certificates(v, RXFLAG_LANG_NORMAL_FORM_MASK);
}

RX_INLINE void refresh_utf8_flags(value *v) {
    size_t chars = 0;
    const char *ptr = rxvm_str_ptr(v);
    rxvm_string_metric len = rxvm_str_len(v);
    if (!utf8nvalid_count(ptr, len, &chars)) {
        rxvm_value_set_string_chars_known(v, (rxvm_string_metric)chars);
        if (chars == (size_t)len) mark_ascii_string_valid_count(v);
        else mark_utf8_valid_count(v);
    } else {
        rxvm_value_set_string_chars_known(
                v, (rxvm_string_metric)utf8nlen(ptr, len));
        clear_utf8_flags(v);
    }
}

/* Validate up to three UTF-8 register inputs before committing any lazy UTF-8
 * cache or ASCII normalization-certificate flags so a failing UNICODE_ERROR
 * leaves every operand's readable status flags untouched (BEFORE_WRITES). */
RX_INLINE int ensure_valid_utf8_registers(value *r1, value *r2, value *r3) {
    size_t c1 = 0, c2 = 0, c3 = 0;
    int need1 = r1 && !has_utf8_valid_count_or_empty(r1);
    int need2 = r2 && !has_utf8_valid_count_or_empty(r2);
    int need3 = r3 && !has_utf8_valid_count_or_empty(r3);
    if (need1 && utf8nvalid_count(rxvm_str_ptr(r1), rxvm_str_len(r1), &c1))
        return 0;
    if (need2 && utf8nvalid_count(rxvm_str_ptr(r2), rxvm_str_len(r2), &c2))
        return 0;
    if (need3 && utf8nvalid_count(rxvm_str_ptr(r3), rxvm_str_len(r3), &c3))
        return 0;
    if (need1) {
        rxvm_value_set_string_chars_known(r1, (rxvm_string_metric)c1);
        if (c1 == (size_t)rxvm_str_len(r1)) mark_ascii_string_valid_count(r1);
        else mark_utf8_valid_count(r1);
    }
    if (need2) {
        rxvm_value_set_string_chars_known(r2, (rxvm_string_metric)c2);
        if (c2 == (size_t)rxvm_str_len(r2)) mark_ascii_string_valid_count(r2);
        else mark_utf8_valid_count(r2);
    }
    if (need3) {
        rxvm_value_set_string_chars_known(r3, (rxvm_string_metric)c3);
        if (c3 == (size_t)rxvm_str_len(r3)) mark_ascii_string_valid_count(r3);
        else mark_utf8_valid_count(r3);
    }
    return 1;
}

RX_INLINE void set_utf8_known_concat_flags(value *dest, int left_known, int right_known) {
    if (left_known && right_known) {
        if (rxvm_str_chars(dest) == rxvm_str_len(dest))
            mark_ascii_string_valid_count(dest);
        else mark_utf8_valid_count(dest);
    } else {
        clear_utf8_flags(dest);
    }
}

RX_INLINE int validate_utf8_bytes(const void *bytes, size_t length, size_t *chars) {
    size_t local_chars = 0;
    const void *source = bytes ? bytes : "";

    if (!bytes && length != 0) return -1;
    if (utf8nvalid_count(source, length, &local_chars)) return -1;
    if (chars) *chars = local_chars;
    return 0;
}

RX_INLINE int is_valid_unicode_scalar(rxinteger codepoint) {
    return codepoint >= 0 && codepoint <= 0x10ffff &&
           !(codepoint >= 0xd800 && codepoint <= 0xdfff);
}
#else
RX_INLINE void string_cache_reset(value *v) {
    (void)v;
}
#endif

RX_INLINE void finish_terminated_string_write(value *v, size_t length) {
    rxvm_value_set_string_length_known(v, (rxvm_string_metric)length);
    string_cache_reset(v);
#ifndef NUTF8
    refresh_utf8_flags(v);
#else
    clear_utf8_flags(v);
#endif
    RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
}

RX_INLINE void finish_string_write(value *v, size_t length) {
    if (v->kind == RXVM_VAL_SSO) {
        v->u.sso.data[length] = '\0';
    } else if (v->kind == RXVM_VAL_STR && v->u.str) {
        rxvm_str_box_data(v->u.str)[length] = '\0';
    }
    finish_terminated_string_write(v, length);
}

RX_INLINE void finish_ascii_string_write(value *v, size_t length) {
    rxvm_value_set_string_length_known(v, (rxvm_string_metric)length);
    if (v->kind == RXVM_VAL_SSO) {
        v->u.sso.data[length] = '\0';
    } else if (v->kind == RXVM_VAL_STR && v->u.str) {
        rxvm_str_box_data(v->u.str)[length] = '\0';
    }
    string_cache_reset(v);
#ifndef NUTF8
    mark_ascii_string_valid_count(v);
#else
    clear_utf8_flags(v);
#endif
    RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
}

/* Clears the binary payload and runs native cleanup if the payload owns native resources. */
RXVM_VARS_COLD_NOINLINE void clear_binary_payload(value *v) {
    rxvm_bin_box *box;
    const rxvm_native_payload_ops *ops;
    if (!v) return;
    if (v->kind == RXVM_VAL_OBJ) {
        if (!v->u.obj_inline.native_payload) return;
        box = v->u.obj_inline.native_payload;
        ops = box->ops;
        if (ops && ops->finalize) {
            rxvm_native_payload_finalize_call(ops, v);
            RXVM_PANEL_COUNT(RXVM_PANEL_NATIVE_FINALIZE, 1, 0);
        }
        box = (v->kind == RXVM_VAL_OBJ) ? v->u.obj_inline.native_payload : 0;
        if (box) {
            v->u.obj_inline.native_payload = 0;
            RXVM_PANEL_COUNT(RXVM_PANEL_BINARY_RELEASE, 1, box->capacity);
            RXVM_VALUE_FREE(box);
        }
        return;
    }
    if (v->kind != RXVM_VAL_BIN) return;
    box = v->u.bin.box;
    ops = box ? box->ops : 0;
    if (ops && ops->finalize) {
        rxvm_native_payload_finalize_call(ops, v);
        RXVM_PANEL_COUNT(RXVM_PANEL_NATIVE_FINALIZE, 1, 0);
    }
    /* Re-read box in case finalize mutated nothing, then free. */
    box = (v->kind == RXVM_VAL_BIN) ? v->u.bin.box : 0;
    if (box) {
        RXVM_PANEL_COUNT(RXVM_PANEL_BINARY_RELEASE, 1, box->capacity);
        RXVM_VALUE_FREE(box);
    }
    if (v->kind == RXVM_VAL_BIN) {
        uint16_t keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
        uint8_t keep_flags = (uint8_t)(v->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                 (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
        v->kind = RXVM_VAL_NONE;
        v->val_flags = keep_flags;
        v->meta_i16 = (int16_t)keep_tid;
        v->u.int_value = 0;
    }
}

/* Retired frame backing stays dirty and reusable, but cannot keep ownership of
 * a native payload with a finalizer. Every attribute slot is owned storage. */
RX_MOSTLYINLINE void finalize_retired_native_payloads(value *v) {
    size_t i;
    const rxvm_native_payload_ops *ops;

    if (!v) return;
    if (__builtin_expect(rxvm_val_has_diag(v), 0)) {
        rxvm_value_clear_diag_attachment(v);
    }
    if (v->kind <= RXVM_VAL_STR) return;
    if (v->kind == RXVM_VAL_OBJ) {
        if (v->u.obj_inline.attributes) {
            for (i = 0; i < v->u.obj_inline.max_num_attributes; i++) {
                value *child = v->u.obj_inline.attributes[i];
                if (child && (child->kind > RXVM_VAL_STR || rxvm_val_has_diag(child))) {
                    finalize_retired_native_payloads(child);
                }
            }
        }
        if (v->u.obj_inline.native_payload &&
            v->u.obj_inline.native_payload->ops &&
            v->u.obj_inline.native_payload->ops->finalize) {
            clear_binary_payload(v);
        }
        return;
    }
    if (v->kind == RXVM_VAL_STEM && v->u.stem) {
        finalize_retired_native_payloads(&v->u.stem->table_bin);
        finalize_retired_native_payloads(&v->u.stem->keys);
        finalize_retired_native_payloads(&v->u.stem->values);
        finalize_retired_native_payloads(&v->u.stem->def_val);
        return;
    }
    if (v->kind == RXVM_VAL_BIN && v->u.bin.box) {
        ops = v->u.bin.box->ops;
        if (ops && ops->finalize) clear_binary_payload(v);
    }
}

RXVM_VARS_COLD_NOINLINE void rxvm_value_zero_heap_slow(value *v, uint8_t keep_ref) {
    size_t i;
    if (rxvm_val_has_diag(v)) {
        rxvm_value_clear_diag_attachment(v);
    }
    switch (v->kind) {
        case RXVM_VAL_DEC_FAST:
            rxvm_clear_dec_fast_type_override(v);
            v->kind = RXVM_VAL_NONE;
            v->val_flags = keep_ref;
            v->meta_i16 = 0;
            v->u.int_value = 0;
            break;
        case RXVM_VAL_STR:
            if (!v->u.str || (v->val_flags & RXVM_VAL_FLAG_COW_SHARED) != 0u) {
                if (v->u.str) RXVM_VALUE_FREE(v->u.str);
                v->kind = RXVM_VAL_NONE;
                v->val_flags = keep_ref;
                v->meta_i16 = 0;
                v->u.int_value = 0;
            } else {
                /* Keep private string buffer sticky for same-domain reuse. */
                v->val_flags = keep_ref;
                v->meta_i16 = 0;
                v->u.str->byte_len = 0u;
#ifndef NUTF8
                v->u.str->char_len = 0u;
                v->u.str->cache_byte_pos = 0u;
                v->u.str->cache_char_pos = 0u;
#endif
                rxvm_str_box_data(v->u.str)[0] = '\0';
            }
            break;
        case RXVM_VAL_BIN:
            if (!v->u.bin.box || v->u.bin.box->ops != 0 ||
                (v->val_flags & RXVM_VAL_FLAG_COW_SHARED) != 0u) {
                clear_binary_payload(v);
                v->kind = RXVM_VAL_NONE;
                v->val_flags = keep_ref;
                v->meta_i16 = 0;
                v->u.int_value = 0;
            } else {
                /* Keep private binary buffer sticky for same-domain reuse. */
                v->val_flags = keep_ref;
                v->meta_i16 = 0;
                v->u.bin.box->length = 0u;
                v->u.bin.box->payload_flags |= RXVM_BIN_BOX_FLAG_ZEROED;
                v->u.bin.cursor = 0;
            }
            break;
        case RXVM_VAL_OBJ: {
            rxvm_obj_box *box = &v->u.obj_inline;
            if (box->native_payload) {
                clear_binary_payload(v);
            }
            if (box->num_attributes && box->attributes) {
                for (i = 0; i < box->num_attributes; i++) {
                    if (box->attributes[i]) {
                        reset_value_storage_for_reuse(box->attributes[i]);
                    }
                }
            }
            box->num_attributes = 0u;
            box->object_type = 0;
            v->val_flags = keep_ref;
            v->meta_i16 = 0;
            break;
        }
        case RXVM_VAL_DEC_HEAP:
            if (v->u.decimal_value) {
                rxvm_decimal_metadata *hdr =
                        rxvm_value_decimal_header_from_data(v->u.decimal_value);
                if (hdr) hdr->length = 0u;
                v->val_flags = keep_ref;
                v->meta_i16 = 0;
            } else {
                v->kind = RXVM_VAL_NONE;
                v->val_flags = keep_ref;
                v->meta_i16 = 0;
                v->u.int_value = 0;
            }
            break;
        case RXVM_VAL_REF:
            rxvm_reference_value_release_payload(v);
            v->val_flags = keep_ref;
            v->meta_i16 = 0;
            break;
        case RXVM_VAL_STEM:
            rxvm_free_stem_box(v->u.stem);
            v->kind = RXVM_VAL_NONE;
            v->val_flags = keep_ref;
            v->meta_i16 = 0;
            v->u.int_value = 0;
            break;
        default:
            v->kind = RXVM_VAL_NONE;
            v->val_flags = keep_ref;
            v->meta_i16 = 0;
            v->u.int_value = 0;
            break;
    }
}

/* Zeros a register value in a single 64-byte cache line (UOR64). */
RX_INLINE void value_zero(value *v) {
    uint8_t keep_ref = (uint8_t)(v->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);

    RXVM_PROFILE_RECORD_VALUE_STORAGE_IF_REGISTERED(v);

    if (__builtin_expect(v->kind <= RXVM_VAL_CSTR &&
                         v->kind != RXVM_VAL_DEC_FAST &&
                         !rxvm_val_has_diag(v), 1)) {
        v->kind = RXVM_VAL_NONE;
        v->val_flags = keep_ref;
        v->meta_i16 = 0;
        v->u.int_value = 0;
    } else {
        rxvm_value_zero_heap_slow(v, keep_ref);
    }

#ifndef NUTF8
    v->status.all_type_flags = RXFLAG_LANG_NORMAL_FORM_MASK;
#else
    v->status.all_type_flags = 0u;
#endif
    RXVM_PROFILE_RECORD_VALUE_STORAGE_IF_REGISTERED(v);
}

/* Setup a new value structure */
RX_INLINE void value_init(value *v) {
    v->status.all_type_flags = 0u;
    v->kind = RXVM_VAL_NONE;
    v->val_flags = 0u;
    v->meta_i16 = 0;
    v->u.int_value = 0;
#if UINTPTR_MAX == UINT64_MAX
    v->u.cstr.byte_len = 0u;
    v->u.cstr.char_len = 0u;
#endif
    value_zero(v);
    RXVM_PROFILE_REGISTER_VALUE(v);
}

/* Value factory uses the exact typed silo when a worker is supplied/entered. */
RX_INLINE value *value_f_in(rxvm_memory_worker *worker) {
    value *val = (value *)rxvm_memory_alloc_values(worker, 1u);
    if (!val) RX_PANIC_OOM("allocate worker value", sizeof(value), 0);
    RXVM_PROFILE_RECORD_ALLOCATION(
            RXVM_PROFILE_ALLOC_VALUE, sizeof(value), 1);
    value_init(val);
    RXVM_PROFILE_MARK_VALUE_ORIGIN(
            val, RXVM_PROFILE_VALUE_ORIGIN_STANDALONE);
    return val;
}

RX_INLINE value *value_f(void) {
    rxvm_memory_worker *worker = rxvm_memory_current_worker();
    value *val;
    if (worker) return value_f_in(worker);

    val = (value *)malloc(sizeof(value));
    if (!val) RX_PANIC_OOM("malloc standalone value", sizeof(value), 0);
    RXVM_PROFILE_RECORD_ALLOCATION(
            RXVM_PROFILE_ALLOC_VALUE, sizeof(value), 1);
    value_init(val);
    RXVM_PROFILE_MARK_VALUE_ORIGIN(
            val, RXVM_PROFILE_VALUE_ORIGIN_STANDALONE);
    return val;
}

RX_INLINE void value_free(value *v) {
    if (!v) return;
    clear_value(v);
    (void)rxvm_memory_release(v);
}

/* Ensure `v` is in inline RXVM_VAL_OBJ domain (0 heap allocations for box!). */
RX_INLINE rxvm_obj_box *rxvm_ensure_obj_box(value *v) {
    const struct RxGraphTypeRef *keep_type;
    rxvm_bin_box *keep_native = 0;
    uint8_t keep_flags;
    if (__builtin_expect(v->kind == RXVM_VAL_OBJ, 1)) return &v->u.obj_inline;
    keep_type = rxvm_value_object_type(v);
    if (v->kind == RXVM_VAL_BIN && v->u.bin.box && v->u.bin.box->ops != 0) {
        keep_native = v->u.bin.box;
        v->u.bin.box = 0;
        v->kind = RXVM_VAL_NONE;
    }
    keep_flags = (uint8_t)(v->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK |
             (rxvm_val_has_diag(v) ? RXVM_VAL_FLAG_HAS_DIAG : 0u)));
    if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
        rxvm_release_active_domain_slow(v, 0);
    }
    memset(&v->u.obj_inline, 0, sizeof(v->u.obj_inline));
    v->u.obj_inline.object_type = keep_type;
    v->u.obj_inline.native_payload = keep_native;
    v->kind = RXVM_VAL_OBJ;
    v->val_flags = keep_flags;
    v->meta_i16 = 0;
    return &v->u.obj_inline;
}

/* Sets up the required number of attributes. */
RXVM_VARS_COLD_NOINLINE void rxvm_set_num_attributes_slow(value *v, size_t num) {
    size_t i;
    value *a;
    rxvm_obj_box *box;
    size_t cur_num = rxvm_num_attrs(v);

    if (num == cur_num) return;

    if (num == 0u && v->kind != RXVM_VAL_OBJ) return;

    box = rxvm_ensure_obj_box(v);
    if (!box) RX_PANIC_OOM("allocate object attribute box", sizeof(rxvm_obj_box), "object");

    if (num < box->num_attributes) {
        for (i = num; i < box->num_attributes; i++) {
            reset_value_storage_for_reuse(box->attributes[i]);
        }
        box->num_attributes = num;
        RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
        return;
    }

    if (num <= box->max_num_attributes) {
        for (i = box->num_attributes; i < num; i++) {
            reset_value_storage_for_reuse(box->attributes[i]);
        }
        box->num_attributes = num;
        RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
        return;
    }

    for (i = box->num_attributes; i < box->max_num_attributes; i++) {
        reset_value_storage_for_reuse(box->attributes[i]);
    }

    {
        size_t new_max = power_of_two_size(num);
        size_t old_capacity;
        size_t new_capacity;

        if (box->attributes) {
            box->attributes = (value **)RXVM_VALUE_RESIZE(
                    box->attributes, sizeof(value *) * box->max_num_attributes,
                    sizeof(value *) * new_max);
        } else {
            box->attributes = (value **)RXVM_VALUE_MALLOC(sizeof(value *) * new_max);
        }
        if (!box->attributes) {
            RX_PANIC_OOM("allocate object attribute pointer table",
                         sizeof(value *) * new_max, "object");
        }
        RXVM_PROFILE_RECORD_ALLOCATION(
                RXVM_PROFILE_ALLOC_ATTRIBUTE_POINTERS,
                sizeof(value *) * new_max, 0);

        old_capacity = power_of_two_size(box->num_attribute_buffers);
        box->num_attribute_buffers++;
        new_capacity = power_of_two_size(box->num_attribute_buffers);

        if (new_capacity > old_capacity) {
            if (box->attribute_buffers) {
                box->attribute_buffers = (value **)RXVM_VALUE_RESIZE(
                        box->attribute_buffers, sizeof(value *) * old_capacity,
                        sizeof(value *) * new_capacity);
            } else {
                box->attribute_buffers = (value **)RXVM_VALUE_MALLOC(
                        sizeof(value *) * new_capacity);
            }
            if (!box->attribute_buffers) {
                RX_PANIC_OOM("allocate object attribute buffer table",
                             sizeof(value *) * new_capacity, "object");
            }
            RXVM_PROFILE_RECORD_ALLOCATION(
                    RXVM_PROFILE_ALLOC_ATTRIBUTE_POINTERS,
                    sizeof(value *) * new_capacity, 0);
        }

        box->attribute_buffers[box->num_attribute_buffers - 1] =
                (value *)RXVM_VALUE_ALLOC_VALUES(new_max - box->max_num_attributes);
        if (!box->attribute_buffers[box->num_attribute_buffers - 1]) {
            RX_PANIC_OOM("allocate object attribute value slab",
                         sizeof(value) * (new_max - box->max_num_attributes), "object");
        }
        RXVM_PROFILE_RECORD_ALLOCATION(
                RXVM_PROFILE_ALLOC_ATTRIBUTE_VALUES,
                sizeof(value) * (new_max - box->max_num_attributes),
                new_max - box->max_num_attributes);

        a = box->attribute_buffers[box->num_attribute_buffers - 1];
        for (i = box->max_num_attributes; i < new_max; i++, a++) {
            value_init(a);
            RXVM_PROFILE_MARK_VALUE_ORIGIN(
                    a, RXVM_PROFILE_VALUE_ORIGIN_ATTRIBUTE);
            box->attributes[i] = a;
        }

        box->num_attributes = num;
        box->max_num_attributes = new_max;
    }
    RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
}

/*
 * Fast inline reuse when object already owns sufficient attribute capacity.
 */
RX_MOSTLYINLINE void set_num_attributes(value *v, size_t num) {
    if (__builtin_expect(v->kind == RXVM_VAL_OBJ &&
                         num <= v->u.obj_inline.max_num_attributes, 1)) {
        size_t cur = v->u.obj_inline.num_attributes;
        size_t i;
        if (num == cur) return;
        if (num < cur) {
            for (i = num; i < cur; i++) {
                reset_value_storage_for_reuse(v->u.obj_inline.attributes[i]);
            }
        } else {
            for (i = cur; i < num; i++) {
                reset_value_storage_for_reuse(v->u.obj_inline.attributes[i]);
            }
        }
        v->u.obj_inline.num_attributes = num;
        RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
        return;
    }
    if (num == 0u && v->kind != RXVM_VAL_OBJ) return;
    rxvm_set_num_attributes_slow(v, num);
}

RX_MOSTLYINLINE int try_set_num_attributes(value *v, size_t num) {
    size_t i;
    value *a;
    rxvm_obj_box tmp_box;
    rxvm_obj_box *box;
    int freshly_initialized_box = 0;

    if (!v) return -1;
    if (num == 0u && v->kind != RXVM_VAL_OBJ) return 0;

    if (v->kind != RXVM_VAL_OBJ) {
        if (num == 0u) return 0;
        memset(&tmp_box, 0, sizeof(tmp_box));
        box = &tmp_box;
        freshly_initialized_box = 1;
    } else {
        box = &v->u.obj_inline;
    }

    if (num <= box->num_attributes) {
        for (i = num; i < box->num_attributes; i++) {
            reset_value_storage_for_reuse(box->attributes[i]);
        }
        box->num_attributes = num;
        RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
        return 0;
    }

    if (num <= box->max_num_attributes) {
        for (i = box->num_attributes; i < num; i++) {
            reset_value_storage_for_reuse(box->attributes[i]);
        }
        box->num_attributes = num;
        RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
        return 0;
    }

    {
        size_t new_max = power_of_two_size(num);
        size_t new_value_count;
        size_t old_buffer_capacity;
        size_t new_buffer_count;
        size_t new_buffer_capacity;
        value **new_attributes;
        value **new_attribute_buffers;
        value *new_storage;

        if (new_max < num || new_max > SIZE_MAX / sizeof(value *)) {
            return -1;
        }
        new_value_count = new_max - box->max_num_attributes;
        if (new_value_count > SIZE_MAX / sizeof(value) ||
            box->num_attribute_buffers == UINT32_MAX) {
            return -1;
        }

        old_buffer_capacity = power_of_two_size(box->num_attribute_buffers);
        new_buffer_count = (size_t)box->num_attribute_buffers + 1u;
        new_buffer_capacity = power_of_two_size(new_buffer_count);
        if (new_buffer_capacity < new_buffer_count ||
            new_buffer_capacity > SIZE_MAX / sizeof(value *)) {
            return -1;
        }

        new_attributes = (value **)RXVM_VALUE_MALLOC(sizeof(value *) * new_max);
        if (!new_attributes) {
            return -1;
        }
        new_storage = (value *)RXVM_VALUE_ALLOC_VALUES(new_value_count);
        if (!new_storage) {
            RXVM_VALUE_FREE(new_attributes);
            return -1;
        }

        new_attribute_buffers = box->attribute_buffers;
        if (new_buffer_capacity > old_buffer_capacity) {
            new_attribute_buffers = (value **)RXVM_VALUE_MALLOC(
                    sizeof(value *) * new_buffer_capacity);
            if (!new_attribute_buffers) {
                RXVM_VALUE_FREE(new_storage);
                RXVM_VALUE_FREE(new_attributes);
                return -1;
            }
            if (box->num_attribute_buffers) {
                memcpy(new_attribute_buffers, box->attribute_buffers,
                       sizeof(value *) * box->num_attribute_buffers);
            }
        }

        if (box->max_num_attributes) {
            memcpy(new_attributes, box->attributes,
                   sizeof(value *) * box->max_num_attributes);
        }

        if (freshly_initialized_box) {
            box = rxvm_ensure_obj_box(v);
        }

        for (i = box->num_attributes; i < box->max_num_attributes; i++) {
            reset_value_storage_for_reuse(new_attributes[i]);
        }

        a = new_storage;
        for (i = box->max_num_attributes; i < new_max; i++, a++) {
            value_init(a);
            RXVM_PROFILE_MARK_VALUE_ORIGIN(
                    a, RXVM_PROFILE_VALUE_ORIGIN_ATTRIBUTE);
            new_attributes[i] = a;
        }
        new_attribute_buffers[new_buffer_count - 1] = new_storage;

        RXVM_PROFILE_RECORD_ALLOCATION(
                RXVM_PROFILE_ALLOC_ATTRIBUTE_POINTERS,
                sizeof(value *) * new_max, 0);
        if (new_buffer_capacity > old_buffer_capacity) {
            RXVM_PROFILE_RECORD_ALLOCATION(
                    RXVM_PROFILE_ALLOC_ATTRIBUTE_POINTERS,
                    sizeof(value *) * new_buffer_capacity, 0);
        }
        RXVM_PROFILE_RECORD_ALLOCATION(
                RXVM_PROFILE_ALLOC_ATTRIBUTE_VALUES,
                sizeof(value) * new_value_count, new_value_count);

        if (box->attributes) RXVM_VALUE_FREE(box->attributes);
        if (new_attribute_buffers != box->attribute_buffers && box->attribute_buffers)
            RXVM_VALUE_FREE(box->attribute_buffers);

        box->attributes = new_attributes;
        box->attribute_buffers = new_attribute_buffers;
        box->num_attribute_buffers = (uint32_t)new_buffer_count;
        box->num_attributes = num;
        box->max_num_attributes = new_max;
        RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
        return 0;
    }
}

/* --- Binary Box Allocation, COW & Mutation --- */
RX_INLINE rxvm_bin_box *rxvm_alloc_bin_box(size_t capacity) {
    size_t alloc_bytes;
    rxvm_bin_box *box;
    if (capacity > SIZE_MAX - sizeof(rxvm_bin_box)) return 0;
    alloc_bytes = sizeof(rxvm_bin_box) + (capacity ? capacity : 1u);
    box = (rxvm_bin_box *)RXVM_VALUE_MALLOC(alloc_bytes);
    if (!box) return 0;
    RXVM_PROFILE_RECORD_ALLOCATION(
            RXVM_PROFILE_ALLOC_BINARY_BUFFER, alloc_bytes, 0);
    box->capacity = capacity;
    box->length = 0u;
    box->ops = 0;
    box->payload_flags = 0u;
    return box;
}

RXVM_VARS_COLD_NOINLINE int rxvm_binary_detach_cow_slow(value *v) {
    rxvm_bin_box *old_box;
    rxvm_bin_box *new_box;
    size_t keep_len;
    size_t new_cap;

    if (v->kind != RXVM_VAL_BIN || !v->u.bin.box) {
        v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
        return 0;
    }
    old_box = v->u.bin.box;
#ifndef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
    if (rxvm_memory_cow_is_unique(old_box)) {
        v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
        return 0;
    }
#endif
    keep_len = old_box->length;
    new_cap = buffer_size(keep_len ? keep_len : 1u);
    if (new_cap < keep_len) return -1;
    new_box = rxvm_alloc_bin_box(new_cap);
    if (!new_box) return -1;
    new_box->length = keep_len;
    if (keep_len) {
        memcpy(rxvm_bin_box_data(new_box), rxvm_bin_box_data(old_box), keep_len);
    }
    RXVM_VALUE_FREE(old_box);
    v->u.bin.box = new_box;
    v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
    return 0;
}

RX_INLINE int rxvm_binary_ensure_writable(value *v) {
    if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
    if (v->kind != RXVM_VAL_BIN || !v->u.bin.box) {
        rxvm_bin_box *box = rxvm_alloc_bin_box(SMALLEST_STRING_BUFFER_LENGTH);
        uint16_t keep_tid;
        uint8_t keep_flags;
        if (!box) return -1;
        if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(v, 1);
        }
        keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
        keep_flags = (uint8_t)(v->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK |
                 (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
        v->kind = RXVM_VAL_BIN;
        v->val_flags = keep_flags;
        v->meta_i16 = (int16_t)keep_tid;
        v->u.bin.box = box;
        v->u.bin.cursor = 0;
        return 0;
    }
    if (__builtin_expect(!RXVM_VALUE_BINARY_IS_COW(v), 1)) return 0;
    return rxvm_binary_detach_cow_slow(v);
}

/* --- String Box Materialization, COW & Mutation --- */
RXVM_VARS_COLD_NOINLINE void rxvm_string_ensure_writable_slow(value *v) {
    if (v->kind == RXVM_VAL_STR && v->u.str) {
        rxvm_str_box *old_box = v->u.str;
        rxvm_str_box *new_box;
        size_t keep_len;
        size_t new_cap;
        if (!RXVM_VALUE_STRING_IS_COW(v)) return;
#ifndef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
        if (rxvm_memory_cow_is_unique(old_box)) {
            v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
            return;
        }
#endif
        keep_len = old_box->byte_len;
        new_cap = buffer_size(keep_len);
        new_box = rxvm_alloc_str_box(new_cap);
        if (!new_box) RX_PANIC_OOM("detach COW string buffer", new_cap, "string");
        new_box->byte_len = old_box->byte_len;
#ifndef NUTF8
        new_box->char_len = old_box->char_len;
#endif
        if (keep_len) {
            memcpy(rxvm_str_box_data(new_box), rxvm_str_box_data(old_box), keep_len);
        }
        rxvm_str_box_data(new_box)[keep_len] = '\0';
        RXVM_VALUE_FREE(old_box);
        v->u.str = new_box;
        v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
        return;
    }

    /* Materialize CSTR (or empty non-string domain) into inline SSO (<=43 B) or rxvm_str_box. */
    {
        const char *src_ptr = (v->kind == RXVM_VAL_CSTR && v->u.cstr.ptr) ? v->u.cstr.ptr : "";
        rxvm_string_metric src_len = (v->kind == RXVM_VAL_CSTR) ? v->u.cstr.byte_len : 0u;
#ifndef NUTF8
        rxvm_string_metric src_chars = (v->kind == RXVM_VAL_CSTR) ? rxvm_str_chars(v) : 0u;
#endif
        uint16_t keep_tid;
        uint8_t keep_flags;
        if (src_len <= RXVM_SSO_MAX_LEN) {
            char tmp_sso[RXVM_SSO_MAX_LEN + 1u];
            if (src_len) memcpy(tmp_sso, src_ptr, src_len);
            tmp_sso[src_len] = '\0';
            if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
                rxvm_release_active_domain_slow(v, 1);
            }
            keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
            keep_flags = (uint8_t)(v->val_flags &
                    (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                     (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
            v->kind = RXVM_VAL_SSO;
            v->val_flags = keep_flags;
            v->meta_i16 = (int16_t)keep_tid;
            v->u.sso.byte_len = (uint8_t)src_len;
#ifndef NUTF8
            v->u.sso.char_len = (uint8_t)src_chars;
#else
            v->u.sso.char_len = (uint8_t)src_len;
#endif
            v->u.sso.cache_byte_pos = 0u;
            v->u.sso.cache_char_pos = 0u;
            memcpy(v->u.sso.data, tmp_sso, (size_t)src_len + 1u);
            return;
        }
        {
            size_t new_cap = buffer_size(src_len);
            rxvm_str_box *new_box = rxvm_alloc_str_box(new_cap);
            if (!new_box) RX_PANIC_OOM("materialize string buffer", new_cap, "string");
            new_box->byte_len = src_len;
#ifndef NUTF8
            new_box->char_len = src_chars;
#endif
            if (src_len) memcpy(rxvm_str_box_data(new_box), src_ptr, src_len);
            rxvm_str_box_data(new_box)[src_len] = '\0';
            if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
                rxvm_release_active_domain_slow(v, 1);
            }
            keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
            keep_flags = (uint8_t)(v->val_flags &
                    (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                     (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
            v->kind = RXVM_VAL_STR;
            v->val_flags = keep_flags;
            v->meta_i16 = (int16_t)keep_tid;
            v->u.str = new_box;
        }
    }
}

RX_INLINE void rxvm_string_ensure_writable(value *v) {
    if (__builtin_expect(v->kind == RXVM_VAL_SSO, 1)) {
        v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_MEMO_INT;
        return;
    }
    if (__builtin_expect(v->kind == RXVM_VAL_STR && v->u.str != 0 &&
                         !RXVM_VALUE_STRING_IS_COW(v), 1)) {
        return;
    }
    rxvm_string_ensure_writable_slow(v);
}

#ifndef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
RXVM_VARS_COLD_NOINLINE int rxvm_cow_share_string_slow(value *dest, value *source) {
    rxvm_str_box *src_box;
    uint16_t keep_tid;
    uint8_t keep_flags;

    if (source->kind != RXVM_VAL_STR || !source->u.str) return 0;
    if (rxvm_val_has_diag(dest)) rxvm_value_clear_diag_attachment(dest);
    src_box = source->u.str;
    if (dest->kind == RXVM_VAL_STR && dest->u.str == src_box &&
        RXVM_VALUE_STRING_IS_COW(dest) && RXVM_VALUE_STRING_IS_COW(source)) {
        return 1;
    }
    if (!rxvm_memory_cow_retain(src_box)) return 0;
    source->val_flags |= RXVM_VAL_FLAG_COW_SHARED;
    if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
        rxvm_release_active_domain_slow(dest, 1);
    }
    keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
    keep_flags = (uint8_t)(dest->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK |
             (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
    dest->kind = RXVM_VAL_STR;
    dest->val_flags = (uint8_t)(keep_flags | RXVM_VAL_FLAG_COW_SHARED);
    dest->meta_i16 = (int16_t)keep_tid;
    dest->u.str = src_box;
    return 1;
}

RXVM_VARS_COLD_NOINLINE int rxvm_cow_share_binary_slow(value *dest, value *source) {
    rxvm_bin_box *src_box;
    uint16_t keep_tid;
    uint8_t keep_flags;

    if (source->kind != RXVM_VAL_BIN || !source->u.bin.box ||
        source->u.bin.box->ops != 0) {
        return 0;
    }
    if (rxvm_val_has_diag(dest)) rxvm_value_clear_diag_attachment(dest);
    src_box = source->u.bin.box;
    if (dest->kind == RXVM_VAL_BIN && dest->u.bin.box == src_box &&
        RXVM_VALUE_BINARY_IS_COW(dest) && RXVM_VALUE_BINARY_IS_COW(source)) {
        dest->u.bin.cursor = 0;
        dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_BIN_CURSOR;
        return 1;
    }
    if (!rxvm_memory_cow_retain(src_box)) return 0;
    source->val_flags |= RXVM_VAL_FLAG_COW_SHARED;
    if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
        rxvm_release_active_domain_slow(dest, 1);
    }
    keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
    keep_flags = (uint8_t)(dest->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK |
             (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
    dest->kind = RXVM_VAL_BIN;
    dest->val_flags = (uint8_t)(keep_flags | RXVM_VAL_FLAG_COW_SHARED);
    dest->meta_i16 = (int16_t)keep_tid;
    dest->u.bin.box = src_box;
    dest->u.bin.cursor = 0;
    return 1;
}
#endif

RX_INLINE int rxvm_try_cow_share_string_payload(value *dest, value *source) {
#ifdef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
    (void)dest;
    (void)source;
    return 0;
#else
    if (__builtin_expect(source->kind != RXVM_VAL_STR ||
                         rxvm_str_len(source) <= RXVM_COW_MIN_BYTES, 1))
        return 0;
    return rxvm_cow_share_string_slow(dest, source);
#endif
}

RX_INLINE int rxvm_try_cow_share_binary_payload(value *dest, value *source) {
#ifdef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
    (void)dest;
    (void)source;
    return 0;
#else
    if (__builtin_expect(source->kind != RXVM_VAL_BIN ||
                         rxvm_bin_len(source) <= RXVM_COW_MIN_BYTES, 1))
        return 0;
    return rxvm_cow_share_binary_slow(dest, source);
#endif
}

RXVM_VARS_COLD_NOINLINE int rxvm_reserve_binary_buffer_slow(value *v, size_t length) {
    rxvm_bin_box *box;
    size_t capacity;
    uint16_t keep_tid;
    uint8_t keep_flags;

    if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
    if (v->kind == RXVM_VAL_BIN && v->u.bin.box && v->u.bin.box->ops != 0) {
        clear_binary_payload(v);
    }

    if (v->kind != RXVM_VAL_BIN || !v->u.bin.box) {
        size_t req_cap = buffer_size(length ? length : 1u);
        if (req_cap < length) return -1;
        box = rxvm_alloc_bin_box(req_cap);
        if (!box) return -1;
        if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(v, 1);
        }
        keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
        keep_flags = (uint8_t)(v->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK |
                 (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
        v->kind = RXVM_VAL_BIN;
        v->val_flags = keep_flags;
        v->meta_i16 = (int16_t)keep_tid;
        v->u.bin.box = box;
        v->u.bin.cursor = 0;
        RXVM_PANEL_COUNT(RXVM_PANEL_BINARY_GROWTH, 1, req_cap);
        return 0;
    }

    box = v->u.bin.box;
    if (RXVM_VALUE_BINARY_IS_COW(v)) {
        size_t req_cap = buffer_size(length ? length : 1u);
        if (req_cap < length) return -1;
#ifndef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
        if (rxvm_memory_cow_is_unique(box)) {
            v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
        } else
#endif
        {
            rxvm_bin_box *new_box = rxvm_alloc_bin_box(req_cap);
            size_t copy_len = box->length < req_cap ? box->length : req_cap;
            if (!new_box) return -1;
            new_box->length = box->length;
            if (copy_len) {
                memcpy(rxvm_bin_box_data(new_box), rxvm_bin_box_data(box), copy_len);
            }
            RXVM_VALUE_FREE(box);
            v->u.bin.box = new_box;
            v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
            return 0;
        }
    }

    capacity = box->capacity;
    if (length > capacity) {
        size_t new_cap = buffer_size(length);
        size_t new_alloc;
        rxvm_bin_box *new_box;
#ifdef CREXX_VM_PROFILING
        uintptr_t old_address = (uintptr_t)box;
#endif
        if (new_cap < length || new_cap > SIZE_MAX - sizeof(rxvm_bin_box)) return -1;
        new_alloc = sizeof(rxvm_bin_box) + new_cap;
        new_box = (rxvm_bin_box *)RXVM_VALUE_RESIZE(
                box, sizeof(rxvm_bin_box) + box->length, new_alloc);
        if (!new_box) return -1;
        new_box->capacity = new_cap;
        RXVM_PANEL_COUNT(RXVM_PANEL_BINARY_GROWTH, 1, new_cap - capacity);
#ifdef CREXX_VM_PROFILING
        if (old_address && old_address != (uintptr_t)new_box)
            rxvm_profile_panel_metric(RXVM_PANEL_BINARY_RELOCATE, 1, new_box->length);
#endif
        RXVM_PROFILE_RECORD_ALLOCATION(
                RXVM_PROFILE_ALLOC_BINARY_BUFFER, new_alloc, 0);
        v->u.bin.box = new_box;
    } else if (length) {
        RXVM_PANEL_COUNT(RXVM_PANEL_BINARY_REUSE, 1, length);
    }
    return 0;
}

RX_INLINE int reserve_binary_buffer(value *v, size_t length) {
    if (__builtin_expect(v->kind == RXVM_VAL_BIN &&
                         v->u.bin.box != 0 &&
                         v->u.bin.box->ops == 0 &&
                         !RXVM_VALUE_BINARY_IS_COW(v) &&
                         !rxvm_val_has_diag(v) &&
                         length <= v->u.bin.box->capacity, 1)) {
        if (length) RXVM_PANEL_COUNT(RXVM_PANEL_BINARY_REUSE, 1, length);
        return 0;
    }
    return rxvm_reserve_binary_buffer_slow(v, length);
}

RX_INLINE int prep_binary_buffer(value *v, size_t length) {
    if (reserve_binary_buffer(v, length) != 0) return -1;
    v->u.bin.box->length = length;
    v->u.bin.box->payload_flags &= (unsigned int)~RXVM_BIN_BOX_FLAG_ZEROED;
    RXVM_PROFILE_RECORD_VALUE_STORAGE(v);
    return 0;
}

RX_MOSTLYINLINE int set_binary(value *v, const void *data, size_t length) {
    if (__builtin_expect(v->kind == RXVM_VAL_REF, 0)) {
        rxvm_reference_value_release_payload(v);
    }
    if (__builtin_expect(RXVM_VALUE_BINARY_IS_COW(v), 0)) {
        rxvm_bin_box *box = v->u.bin.box;
        const char *bptr = rxvm_bin_box_data(box);
        if (!box ||
            (data && (uintptr_t)data >= (uintptr_t)bptr &&
             (uintptr_t)data - (uintptr_t)bptr < box->capacity)) {
            if (rxvm_binary_ensure_writable(v) != 0) return -1;
        } else {
#ifndef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
            if (rxvm_memory_cow_is_unique(box)) {
                v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
            } else
#endif
            {
                RXVM_VALUE_FREE(box);
                v->u.bin.box = 0;
                v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
            }
        }
    }
    if (prep_binary_buffer(v, length) != 0) return -1;
    v->u.bin.cursor = 0;
    v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_BIN_CURSOR;
    if (length && data) memcpy(rxvm_mutable_bin_ptr(v), data, length);
    else if (length) memset(rxvm_mutable_bin_ptr(v), 0, length);
    clear_vm_private_flags(v);
    return 0;
}

RX_INLINE int set_buffer_binary(value *v, char *buffer, size_t length, size_t buffer_length) {
    int rc;
    (void)buffer_length;
    rc = set_binary(v, buffer, length);
    if (buffer) RXVM_VALUE_FREE(buffer);
    return rc;
}

RX_INLINE int append_binary(value *v, const void *data, size_t length) {
    size_t start = rxvm_bin_len(v);
    if (prep_binary_buffer(v, start + length) != 0) return -1;
    if (length && data) memcpy(rxvm_mutable_bin_ptr(v) + start, data, length);
    else if (length) memset(rxvm_mutable_bin_ptr(v) + start, 0, length);
    clear_vm_private_flags(v);
    return 0;
}

RX_MOSTLYINLINE int concat_binary(value *dest, value *left, value *right) {
    size_t left_length = rxvm_bin_len(left);
    size_t right_length = rxvm_bin_len(right);
    size_t total_length = left_length + right_length;

    if (total_length == 0) return set_binary(dest, 0, 0);

    if (dest == left || dest == right) {
        size_t cap = buffer_size(total_length);
        rxvm_bin_box *new_box = rxvm_alloc_bin_box(cap);
        uint16_t keep_tid;
        uint8_t keep_flags;
        if (!new_box) return -1;
        new_box->length = total_length;
        if (left_length)
            memcpy(rxvm_bin_box_data(new_box), rxvm_bin_ptr(left), left_length);
        if (right_length)
            memcpy(rxvm_bin_box_data(new_box) + left_length, rxvm_bin_ptr(right), right_length);
        if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(dest, 1);
        }
        keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        keep_flags = (uint8_t)(dest->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                 (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
        dest->kind = RXVM_VAL_BIN;
        dest->val_flags = keep_flags;
        dest->meta_i16 = (int16_t)keep_tid;
        dest->u.bin.box = new_box;
        dest->u.bin.cursor = 0;
        clear_vm_private_flags(dest);
        return 0;
    }

    if (prep_binary_buffer(dest, total_length) != 0) return -1;
    dest->u.bin.cursor = 0;
    dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_BIN_CURSOR;
    if (left_length) memcpy(rxvm_mutable_bin_ptr(dest), rxvm_bin_ptr(left), left_length);
    if (right_length) memcpy(rxvm_mutable_bin_ptr(dest) + left_length, rxvm_bin_ptr(right), right_length);
    clear_vm_private_flags(dest);
    return 0;
}

RXVM_VARS_COLD_NOINLINE int rxvm_append_native_binary(value *dest, value *source) {
    value result;
    int status;
    uint16_t keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
    value_init(&result);
    status = concat_binary(&result, dest, source);
    clear_binary_payload(dest);
    if (status) {
        clear_value(&result);
        return status;
    }
    dest->kind = RXVM_VAL_BIN;
    dest->u.bin.box = result.u.bin.box;
    dest->u.bin.cursor = 0;
    result.kind = RXVM_VAL_NONE;
    result.u.int_value = 0;
    if (keep_tid) {
        dest->val_flags |= RXVM_VAL_FLAG_TYPED_NON_OBJ;
        dest->meta_i16 = (int16_t)keep_tid;
    }
    clear_vm_private_flags(dest);
    return 0;
}

RX_INLINE int append_binary_value(value *dest, value *source) {
    size_t source_length = rxvm_bin_len(source);
    if (__builtin_expect(rxvm_value_native_ops(dest) != NULL, 0))
        return rxvm_append_native_binary(dest, source);
    if (dest == source) {
        if (prep_binary_buffer(dest, source_length * 2) != 0) return -1;
        if (source_length) {
            char *bp = rxvm_mutable_bin_ptr(dest);
            memcpy(bp + source_length, bp, source_length);
        }
        clear_vm_private_flags(dest);
        return 0;
    }
    return append_binary(dest, rxvm_bin_ptr(source), source_length);
}

RX_MOSTLYINLINE int slice_binary(value *dest, value *source, size_t offset, size_t length) {
    size_t src_len = rxvm_bin_len(source);
    const char *src_ptr = rxvm_bin_ptr(source);
    size_t actual_length;

    if (offset >= src_len) actual_length = 0u;
    else {
        actual_length = src_len - offset;
        if (length < actual_length) actual_length = length;
    }

    if (dest != source && offset == 0u &&
        actual_length == src_len && actual_length > 0u &&
        !rxvm_value_native_ops(dest) && !rxvm_value_native_ops(source) &&
        rxvm_try_cow_share_binary_payload(dest, source)) {
        clear_vm_private_flags(dest);
        return 0;
    }

    if (dest == source) {
        if (rxvm_value_native_ops(dest)) {
            value staged;
            int rc;
            value_init(&staged);
            rc = actual_length ? set_binary(&staged, src_ptr + offset, actual_length) : 0;
            if (rc != 0) {
                clear_value(&staged);
                return -1;
            }
            clear_binary_payload(dest);
            if (actual_length) {
                dest->kind = RXVM_VAL_BIN;
                dest->u.bin.box = staged.u.bin.box;
                dest->u.bin.cursor = 0;
                staged.kind = RXVM_VAL_NONE;
                staged.u.int_value = 0;
            }
            clear_vm_private_flags(dest);
            return 0;
        }
        if (actual_length) {
            if (rxvm_binary_ensure_writable(dest) != 0) return -1;
            memmove(rxvm_mutable_bin_ptr(dest),
                    rxvm_mutable_bin_ptr(dest) + offset, actual_length);
            dest->u.bin.box->length = actual_length;
        } else if (RXVM_VALUE_BINARY_IS_COW(dest)) {
            RXVM_VALUE_FREE(dest->u.bin.box);
            dest->kind = RXVM_VAL_NONE;
            dest->val_flags &= (uint8_t)~(RXVM_VAL_FLAG_COW_SHARED | RXVM_VAL_FLAG_BIN_CURSOR);
            dest->u.int_value = 0;
        } else if (dest->kind == RXVM_VAL_BIN && dest->u.bin.box) {
            dest->u.bin.box->length = 0u;
        }
        if (dest->kind == RXVM_VAL_BIN) {
            dest->u.bin.cursor = 0;
            dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_BIN_CURSOR;
        }
        clear_vm_private_flags(dest);
        return 0;
    }

    if (actual_length == 0u) {
        if (rxvm_value_native_ops(dest)) clear_binary_payload(dest);
        else if (RXVM_VALUE_BINARY_IS_COW(dest)) {
            RXVM_VALUE_FREE(dest->u.bin.box);
            dest->kind = RXVM_VAL_NONE;
            dest->val_flags &= (uint8_t)~(RXVM_VAL_FLAG_COW_SHARED | RXVM_VAL_FLAG_BIN_CURSOR);
            dest->u.int_value = 0;
        } else if (dest->kind == RXVM_VAL_BIN && dest->u.bin.box) {
            dest->u.bin.box->length = 0u;
            dest->u.bin.cursor = 0;
            dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_BIN_CURSOR;
        } else if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(dest, 1);
        } else {
            uint16_t keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
            uint8_t keep_flags = (uint8_t)(dest->val_flags &
                    (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                     (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
            dest->kind = RXVM_VAL_NONE;
            dest->val_flags = keep_flags;
            dest->meta_i16 = (int16_t)keep_tid;
            dest->u.int_value = 0;
        }
        clear_vm_private_flags(dest);
        return 0;
    }

    return set_binary(dest, src_ptr + offset, actual_length);
}

/* --- String Buffer Preparation & Growth --- */
RXVM_VARS_COLD_NOINLINE void rxvm_prep_string_buffer_slow(
        value *v, rxvm_string_metric length) {
    rxvm_str_box *box;
    uint16_t keep_tid;
    uint8_t keep_flags;

    if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
    if (v->kind == RXVM_VAL_STR && v->u.str) {
        box = v->u.str;
        if (RXVM_VALUE_STRING_IS_COW(v)) {
#ifndef RXVM_VALUE_EXTERNAL_TEST_ALLOCATOR
            if (rxvm_memory_cow_is_unique(box)) {
                v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
            } else
#endif
            {
                RXVM_VALUE_FREE(box);
                v->u.str = 0;
                v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
                box = 0;
            }
        }
        if (box && (size_t)length <= box->capacity) {
            v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
            v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_RXPA_SIGNAL;
            if (!rxvm_val_has_non_obj_type(v)) v->meta_i16 = 0;
            box->byte_len = length;
            return;
        }
        if (box) {
            size_t new_cap = buffer_size(length);
            size_t new_alloc = sizeof(rxvm_str_box) + new_cap + 1u;
            rxvm_str_box *grown = (rxvm_str_box *)RXVM_VALUE_RESIZE(
                    box, sizeof(rxvm_str_box), new_alloc);
            if (!grown) RX_PANIC_OOM("resize string buffer", new_alloc, "string");
            RXVM_PROFILE_RECORD_ALLOCATION(
                    RXVM_PROFILE_ALLOC_STRING_BUFFER, new_alloc, 0);
            grown->capacity = new_cap;
            grown->byte_len = length;
#ifndef NUTF8
            grown->char_len = 0u;
            grown->cache_byte_pos = 0u;
            grown->cache_char_pos = 0u;
#endif
            rxvm_str_box_data(grown)[length] = '\0';
            v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
            v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_RXPA_SIGNAL;
            if (!rxvm_val_has_non_obj_type(v)) v->meta_i16 = 0;
            v->u.str = grown;
            return;
        }
    } else if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
        rxvm_release_active_domain_slow(v, 1);
    }

    keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
    keep_flags = (uint8_t)(v->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK |
             (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
    if (length <= RXVM_SSO_MAX_LEN) {
        v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
        v->kind = RXVM_VAL_SSO;
        v->val_flags = keep_flags;
        v->meta_i16 = (int16_t)keep_tid;
        v->u.sso.byte_len = (uint8_t)length;
        v->u.sso.char_len = (uint8_t)length;
        v->u.sso.cache_byte_pos = 0u;
        v->u.sso.cache_char_pos = 0u;
        v->u.sso.data[length] = '\0';
        return;
    }

    box = rxvm_alloc_str_box(buffer_size(length));
    if (!box) RX_PANIC_OOM("allocate string buffer", buffer_size(length), "string");
    box->byte_len = length;
    v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
    v->kind = RXVM_VAL_STR;
    v->val_flags = keep_flags;
    v->meta_i16 = (int16_t)keep_tid;
    v->u.str = box;
}

RX_INLINE void prep_string_buffer_metric(value *v, rxvm_string_metric length) {
    if (__builtin_expect(length <= RXVM_SSO_MAX_LEN &&
                         rxvm_val_is_fast_overwrite_clean(v) &&
                         !rxvm_val_has_rxpa_signal(v), 1)) {
        v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
        v->kind = RXVM_VAL_SSO;
        v->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
        v->meta_i16 = 0;
        v->u.sso.byte_len = (uint8_t)length;
        v->u.sso.char_len = (uint8_t)length;
        v->u.sso.cache_byte_pos = 0u;
        v->u.sso.cache_char_pos = 0u;
        v->u.sso.data[length] = '\0';
        return;
    }
    if (__builtin_expect(v->kind == RXVM_VAL_STR && v->u.str != 0 &&
                         !RXVM_VALUE_STRING_IS_COW(v) &&
                         !rxvm_val_has_rxpa_signal(v) &&
                         !rxvm_val_has_diag(v) &&
                         (size_t)length <= v->u.str->capacity, 1)) {
        v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
        v->u.str->byte_len = length;
        return;
    }
    rxvm_prep_string_buffer_slow(v, length);
}

RX_INLINE void prep_string_buffer(value *v, size_t length) {
    prep_string_buffer_metric(
            v, rxvm_value_narrow_string_metric_or_fail(length));
}

RXVM_VARS_COLD_NOINLINE void rxvm_extend_string_buffer_slow(
        value *v, rxvm_string_metric length) {
    size_t old_length;
    rxvm_str_box *box;

    rxvm_string_ensure_writable(v);
    if (v->kind == RXVM_VAL_SSO) {
        if (length <= RXVM_SSO_MAX_LEN) {
            v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
            v->u.sso.byte_len = (uint8_t)length;
            v->u.sso.data[length] = '\0';
            return;
        }
        {
            uint8_t old_len = v->u.sso.byte_len;
#ifndef NUTF8
            uint8_t old_chars = v->u.sso.char_len;
#endif
            size_t new_cap = buffer_size(length);
            rxvm_str_box *promoted = rxvm_alloc_str_box(new_cap);
            if (!promoted) RX_PANIC_OOM("promote SSO string buffer", new_cap, "string");
            if (old_len) memcpy(rxvm_str_box_data(promoted), v->u.sso.data, old_len);
            promoted->byte_len = length;
#ifndef NUTF8
            promoted->char_len = old_chars;
#endif
            rxvm_str_box_data(promoted)[length] = '\0';
            v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
            v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_MEMO_INT;
            v->kind = RXVM_VAL_STR;
            v->u.str = promoted;
            return;
        }
    }
    box = v->u.str;
    old_length = box->byte_len;
    if ((size_t)length > box->capacity) {
        size_t new_cap = buffer_size(length);
        size_t new_alloc = sizeof(rxvm_str_box) + new_cap + 1u;
        rxvm_str_box *grown = (rxvm_str_box *)RXVM_VALUE_RESIZE(
                box, sizeof(rxvm_str_box) + old_length + 1u, new_alloc);
        if (!grown) RX_PANIC_OOM("extend string buffer", new_alloc, "string");
        RXVM_PROFILE_RECORD_ALLOCATION(
                RXVM_PROFILE_ALLOC_STRING_BUFFER, new_alloc, 0);
        grown->capacity = new_cap;
        v->u.str = grown;
        box = grown;
    }
    v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
    box->byte_len = length;
    rxvm_str_box_data(box)[length] = '\0';
}

RX_INLINE void extend_string_buffer_metric(value *v, rxvm_string_metric length) {
    if (__builtin_expect(v->kind == RXVM_VAL_SSO && length <= RXVM_SSO_MAX_LEN, 1)) {
        v->val_flags &= (uint8_t)~RXVM_VAL_FLAG_MEMO_INT;
        v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
        v->u.sso.byte_len = (uint8_t)length;
        v->u.sso.data[length] = '\0';
        return;
    }
    if (__builtin_expect(v->kind == RXVM_VAL_STR && v->u.str != 0 &&
                         !RXVM_VALUE_STRING_IS_COW(v) &&
                         (size_t)length <= v->u.str->capacity, 1)) {
        v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
        v->u.str->byte_len = length;
        rxvm_str_box_data(v->u.str)[length] = '\0';
        return;
    }
    rxvm_extend_string_buffer_slow(v, length);
}

RX_INLINE void extend_string_buffer(value *v, size_t length) {
    extend_string_buffer_metric(
            v, rxvm_value_narrow_string_metric_or_fail(length));
}

/* Detaches shared COW or zero-copy CSTR into a private NUL-terminated buffer so
 * callers may safely pass rxvm_mutable_str_ptr(v) to C APIs or mutate bytes. */
RX_INLINE void null_terminate_string_buffer(value *v) {
    rxvm_string_ensure_writable(v);
    if (v->kind == RXVM_VAL_SSO) {
        v->u.sso.data[v->u.sso.byte_len] = '\0';
    } else {
        rxvm_str_box_data(v->u.str)[v->u.str->byte_len] = '\0';
    }
}

/* Releases reference identities/payload retains for storage whose lifetime ended. */
#ifdef CREXX_VM_PROFILING
static void rxvm_reference_lifetime_walk(value *v,
                                         rxvm_profile_reference_walk *counts) {
    size_t i;
    if (!v) return;
#else
RX_MOSTLYINLINE void release_value_reference_lifetime(value *v) {
    size_t i;
    if (!v || __builtin_expect(!rxvm_references_ever_created, 1)) return;
#endif
    if (rxvm_val_has_ref_target(v)) {
#ifdef CREXX_VM_PROFILING
        if (counts) counts->identities_released++;
#endif
        rxvm_reference_identity_release_slow(v);
    }
    if (v->kind == RXVM_VAL_REF && v->u.reference_payload) {
#ifdef CREXX_VM_PROFILING
        if (counts) counts->payloads_released++;
#endif
        rxvm_reference_value_release_payload(v);
        return;
    }
    if (v->kind == RXVM_VAL_OBJ && v->u.obj_inline.attributes) {
        rxvm_obj_box *box = &v->u.obj_inline;
#ifdef CREXX_VM_PROFILING
        if (counts) {
            counts->capacity_slots += box->max_num_attributes;
            counts->active_slots += box->num_attributes;
        }
#endif
        for (i = 0; i < box->max_num_attributes; i++) {
#ifdef CREXX_VM_PROFILING
            rxvm_reference_lifetime_walk(box->attributes[i], counts);
#else
            release_value_reference_lifetime(box->attributes[i]);
#endif
        }
        return;
    }
    if (v->kind == RXVM_VAL_STEM && v->u.stem) {
#ifdef CREXX_VM_PROFILING
        rxvm_reference_lifetime_walk(&v->u.stem->table_bin, counts);
        rxvm_reference_lifetime_walk(&v->u.stem->keys, counts);
        rxvm_reference_lifetime_walk(&v->u.stem->values, counts);
        rxvm_reference_lifetime_walk(&v->u.stem->def_val, counts);
#else
        release_value_reference_lifetime(&v->u.stem->table_bin);
        release_value_reference_lifetime(&v->u.stem->keys);
        release_value_reference_lifetime(&v->u.stem->values);
        release_value_reference_lifetime(&v->u.stem->def_val);
#endif
    }
}

#ifdef CREXX_VM_PROFILING
RX_MOSTLYINLINE void release_value_reference_lifetime(value *v) {
    rxvm_profile_state *profile = rxvm_profile_reference_cleanup_scope();
    if (!profile) {
        rxvm_reference_lifetime_walk(v, NULL);
        return;
    }
    {
        rxvm_profile_reference_walk counts = {0};
        rxvm_reference_lifetime_walk(v, &counts);
        rxvm_profile_record_reference_walk(profile, &counts);
    }
}
#endif

/* Clears a value's contents (freeing all sidecar buffers) while preserving its
 * own storage reference identity bit (HAS_REF_TARGET). */
RX_MOSTLYINLINE void clear_value_contents(value *v) {
    uint8_t keep_ref;
    if (!v) return;
    keep_ref = (uint8_t)(v->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);

    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_CLEAR_CONTENTS, v);

    if (rxvm_val_has_diag(v)) {
        rxvm_value_clear_diag_attachment(v);
    }
    if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
        rxvm_release_active_domain_slow(v, 0);
    }
    v->kind = RXVM_VAL_NONE;
    v->val_flags = keep_ref;
    v->meta_i16 = 0;
    v->u.int_value = 0;
    value_zero(v);
}

/* REFMAKE borrows the identity from its target. Replacing the destination
 * can retire that target (e.g. one of its own attributes). Transfer an
 * owned reference across teardown, even if the cell becomes invalid. */
RX_INLINE void rxvm_bind_reference(value *destination, rxvm_reference_cell *cell) {
    rxvm_reference_cell_retain(cell);
    clear_value_contents(destination);
    destination->kind = RXVM_VAL_REF;
    destination->u.reference_payload = cell;
}

/* Resets a storage location for later reuse without freeing sticky buffers. */
RX_MOSTLYINLINE void reset_value_storage_for_reuse(value *v) {
    if (!v) return;
    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_RESET_REUSE, v);
    if (rxvm_val_has_ref_target(v)) rxvm_reference_identity_release_slow(v);
    value_zero(v);
}

/* Destroys a storage location, invalidating references to that location. */
RX_MOSTLYINLINE void destroy_value_storage(value *v) {
    if (!v) return;
    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_DESTROY, v);
    if (rxvm_val_has_ref_target(v)) rxvm_reference_identity_release_slow(v);
    clear_value_contents(v);
}

/* Backward-compatible storage teardown helper. */
RX_MOSTLYINLINE void clear_value(value *v) {
    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_CLEAR, v);
    destroy_value_storage(v);
}

RX_INLINE void reverse_attribute_pointers(value **items, size_t start, size_t count) {
    size_t left, right;
    if (!items || count < 2) return;
    left = start;
    right = start + count - 1;
    while (left < right) {
        value *tmp = items[left];
        items[left] = items[right];
        items[right] = tmp;
        left++;
        right--;
    }
}

RX_INLINE void rotate_attribute_pointer_blocks(value **items, size_t start, size_t left_count, size_t right_count) {
    if (!items || left_count == 0 || right_count == 0) return;
    reverse_attribute_pointers(items, start, left_count);
    reverse_attribute_pointers(items, start + left_count, right_count);
    reverse_attribute_pointers(items, start, left_count + right_count);
}

RX_MOSTLYINLINE void insert_attributes(value *v, size_t index, size_t count) {
    size_t old_num, i;
    rxvm_obj_box *box;
    if (!v || count == 0) return;

    old_num = rxvm_num_attrs(v);
    set_num_attributes(v, old_num + count);
    box = &v->u.obj_inline;

    if (index < old_num) {
        rotate_attribute_pointer_blocks(box->attributes, index, old_num - index, count);
    }
    for (i = index; i < index + count; i++) {
        reset_value_storage_for_reuse(box->attributes[i]);
    }
}

RX_MOSTLYINLINE void delete_attributes(value *v, size_t index, size_t count) {
    size_t old_num, new_num, tail_count, i;
    rxvm_obj_box *box;
    if (!v || count == 0 || v->kind != RXVM_VAL_OBJ) return;

    box = &v->u.obj_inline;
    old_num = box->num_attributes;
    if (index > old_num) return;
    tail_count = old_num - index;
    if (count > tail_count) return;
    tail_count -= count;

    if (tail_count > 0) {
        rotate_attribute_pointer_blocks(box->attributes, index, count, tail_count);
    }

    new_num = old_num - count;
    for (i = new_num; i < old_num; i++) {
        reset_value_storage_for_reuse(box->attributes[i]);
    }
    box->num_attributes = new_num;
}

/* --- Primary Scalar & String Setters --- */
RXVM_VARS_COLD_NOINLINE void rxvm_set_int_slow(value *v, rxinteger val) {
    uint16_t keep_tid;
    uint8_t keep_flags;

    if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);

    if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
        rxvm_release_active_domain_slow(v, 1);
    }
    keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
    keep_flags = (uint8_t)(v->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK |
             (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
    v->kind = RXVM_VAL_INT64;
    v->val_flags = keep_flags;
    v->meta_i16 = (int16_t)keep_tid;
    v->u.int_value = val;
}

RX_INLINE void set_int(value *v, rxinteger val) {
#if (defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
     __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) || defined(_WIN32)
    uint16_t hdr16;
    memcpy(&hdr16, &v->kind, sizeof(hdr16));
    if (__builtin_expect(hdr16 == (uint16_t)RXVM_VAL_INT64, 1)) {
        v->u.int_value = val;
        return;
    }
    if (__builtin_expect((uint8_t)hdr16 <= RXVM_VAL_CSTR &&
                         (uint8_t)hdr16 != RXVM_VAL_DEC_FAST &&
                         (hdr16 & (uint16_t)(RXVM_VAL_FLAG_OVERWRITE_SLOW_MASK << 8u)) == 0u, 1)) {
        v->kind = RXVM_VAL_INT64;
        v->val_flags = (uint8_t)((hdr16 >> 8u) & RXVM_VAL_FLAG_PERSISTENT_MASK);
        v->meta_i16 = 0;
        v->u.int_value = val;
        return;
    }
#else
    if (__builtin_expect(v->kind == RXVM_VAL_INT64 && v->val_flags == 0u, 1)) {
        v->u.int_value = val;
        return;
    }
    if (__builtin_expect(rxvm_val_is_fast_overwrite_clean(v), 1)) {
        v->kind = RXVM_VAL_INT64;
        v->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
        v->meta_i16 = 0;
        v->u.int_value = val;
        return;
    }
#endif
    rxvm_set_int_slow(v, val);
}

/* Used exclusively by OP_LOAD_REG_INT and OP_ICOPY_REG_REG so setting a
 * BMOVE/BMEMMOVE byte-offset cursor on an active (non-zeroed) .binary register
 * preserves its raw buffer while all other integer writes produce RXVM_VAL_INT64. */
RX_INLINE void set_int_or_bin_cursor(value *v, rxinteger val) {
#if (defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
     __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) || defined(_WIN32)
    uint16_t hdr16;
    memcpy(&hdr16, &v->kind, sizeof(hdr16));
    if (__builtin_expect(hdr16 == (uint16_t)RXVM_VAL_INT64, 1)) {
        v->u.int_value = val;
        return;
    }
#else
    if (__builtin_expect(v->kind == RXVM_VAL_INT64 && v->val_flags == 0u, 1)) {
        v->u.int_value = val;
        return;
    }
#endif
    if (__builtin_expect(v->kind == RXVM_VAL_BIN && v->u.bin.box != 0 &&
                         v->u.bin.box->ops == 0 &&
                         (v->u.bin.box->payload_flags & RXVM_BIN_BOX_FLAG_ZEROED) == 0u &&
                         (rxinteger)(ptrdiff_t)val == val, 0)) {
        if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
        v->u.bin.cursor = (ptrdiff_t)val;
        v->val_flags |= RXVM_VAL_FLAG_BIN_CURSOR;
        return;
    }
    set_int(v, val);
}

RXVM_VARS_COLD_NOINLINE void rxvm_set_float_slow(value *v, double val) {
    uint16_t keep_tid;
    uint8_t keep_flags;

    if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
    if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
        rxvm_release_active_domain_slow(v, 1);
    }
    keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
    keep_flags = (uint8_t)(v->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK |
             (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
    v->kind = RXVM_VAL_FLOAT64;
    v->val_flags = keep_flags;
    v->meta_i16 = (int16_t)keep_tid;
    v->u.float_value = val;
}

RX_INLINE void set_float(value *v, double val) {
#if (defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
     __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) || defined(_WIN32)
    uint16_t hdr16;
    memcpy(&hdr16, &v->kind, sizeof(hdr16));
    if (__builtin_expect(hdr16 == (uint16_t)RXVM_VAL_FLOAT64, 1)) {
        v->u.float_value = val;
        return;
    }
    if (__builtin_expect((uint8_t)hdr16 <= RXVM_VAL_CSTR &&
                         (uint8_t)hdr16 != RXVM_VAL_DEC_FAST &&
                         (hdr16 & (uint16_t)(RXVM_VAL_FLAG_OVERWRITE_SLOW_MASK << 8u)) == 0u, 1)) {
        v->kind = RXVM_VAL_FLOAT64;
        v->val_flags = (uint8_t)((hdr16 >> 8u) & RXVM_VAL_FLAG_PERSISTENT_MASK);
        v->meta_i16 = 0;
        v->u.float_value = val;
        return;
    }
#else
    if (__builtin_expect(v->kind == RXVM_VAL_FLOAT64 && v->val_flags == 0u, 1)) {
        v->u.float_value = val;
        return;
    }
    if (__builtin_expect(rxvm_val_is_fast_overwrite_clean(v), 1)) {
        v->kind = RXVM_VAL_FLOAT64;
        v->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
        v->meta_i16 = 0;
        v->u.float_value = val;
        return;
    }
#endif
    rxvm_set_float_slow(v, val);
}

RX_MOSTLYINLINE void set_string_metric(value *v, const char *str,
                                 rxvm_string_metric length) {
    /* Guard against self-aliasing slice writes into v's own string buffer. */
    if (((v->kind == RXVM_VAL_STR && v->u.str) || v->kind == RXVM_VAL_SSO) &&
        str && length > 0u) {
        const char *base = rxvm_str_ptr(v);
        size_t cap = rxvm_str_capacity(v);
        if ((uintptr_t)str >= (uintptr_t)base &&
            (uintptr_t)str <= (uintptr_t)(base + cap)) {
            if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
            rxvm_string_ensure_writable(v);
            memmove(rxvm_mutable_str_ptr(v), str, length);
            rxvm_mutable_str_ptr(v)[length] = '\0';
            rxvm_value_set_string_length_known(v, length);
            RXVM_PANEL_COPY_BYTES(length);
            string_cache_reset(v);
#ifndef NUTF8
            refresh_utf8_flags(v);
#else
            clear_vm_private_flags(v);
#endif
            return;
        }
    }
    prep_string_buffer_metric(v, length);
    if (length && str) memcpy(rxvm_mutable_str_ptr(v), str, length);
    rxvm_mutable_str_ptr(v)[length] = '\0';
    RXVM_PANEL_COPY_BYTES(length);
    string_cache_reset(v);
#ifndef NUTF8
    refresh_utf8_flags(v);
#else
    clear_vm_private_flags(v);
#endif
}

RX_INLINE void set_string(value *v, const char *str, size_t length) {
    set_string_metric(
            v, str, rxvm_value_narrow_string_metric_or_fail(length));
}

RX_INLINE void set_known_utf8_string(value *v, const char *str,
                                     size_t length, size_t chars) {
    rxvm_string_metric metric_length =
            rxvm_value_narrow_string_metric_or_fail(length);
    prep_string_buffer_metric(v, metric_length);
    if (metric_length && str) memcpy(rxvm_mutable_str_ptr(v), str, metric_length);
    rxvm_mutable_str_ptr(v)[metric_length] = '\0';
    RXVM_PANEL_COPY_BYTES(metric_length);
    string_cache_reset(v);
#ifndef NUTF8
    rxvm_value_set_string_chars_known(v, (rxvm_string_metric)chars);
    if (chars == (size_t)metric_length) mark_ascii_string_valid_count(v);
    else mark_utf8_valid_count(v);
#else
    (void)chars;
    clear_vm_private_flags(v);
#endif
}

RX_INLINE void set_null_string(value *v, const char *from) {
    const char *src = from ? from : "";
    size_t length = strlen(src);
    rxvm_string_metric metric_length =
            rxvm_value_narrow_string_metric_or_fail(length);
    if (v->kind == RXVM_VAL_STR && v->u.str && !RXVM_VALUE_STRING_IS_COW(v) &&
        rxvm_str_box_data_const(v->u.str) == src) {
        if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
        /* strlen already found the terminator in this very buffer. */
        finish_terminated_string_write(v, metric_length);
        return;
    }
    set_string_metric(v, src, metric_length);
}

RX_INLINE int set_string_validated(value *v, const char *from, size_t length) {
#ifndef NUTF8
    size_t chars = 0;
#endif
    if (!from && length != 0) return -1;
    if (!rxvm_value_string_metric_fits(length)) return -1;
#ifndef NUTF8
    if (validate_utf8_bytes(from, length, &chars) != 0) return -1;
    if (!rxvm_value_string_metric_fits(chars)) return -1;
    set_known_utf8_string(v, from ? from : "", length, chars);
#else
    set_string_metric(v, from ? from : "", (rxvm_string_metric)length);
#endif
    return 0;
}

RX_INLINE int set_null_string_validated(value *v, const char *from) {
    const char *text = from ? from : "";
    return set_string_validated(v, text, strlen(text));
}

/* Zero-copy constant-pool string assignment (RXVM_VAL_CSTR), keeping any
 * existing private writable rxvm_str_box sticky so accumulator reset loops
 * (`buf = ""`) reuse their grown heap buffer without free/malloc churn. */
RX_MOSTLYINLINE void set_const_string(value *v, string_constant *from) {
    rxvm_string_metric length =
            rxvm_value_narrow_string_metric_or_fail(from->string_len);
    uint16_t keep_tid = 0u;
    uint8_t keep_flags;

    if (v->kind == RXVM_VAL_STR && v->u.str != 0 &&
        !RXVM_VALUE_STRING_IS_COW(v) &&
        (v->val_flags & (RXVM_VAL_FLAG_OVERWRITE_SLOW_MASK |
                         RXVM_VAL_FLAG_RXPA_SIGNAL)) == 0u &&
        (size_t)length <= v->u.str->capacity) {
        rxvm_str_box *box = v->u.str;
        if (length) memcpy(rxvm_str_box_data(box), from->string, length);
        rxvm_str_box_data(box)[length] = '\0';
        box->byte_len = length;
#ifndef NUTF8
        box->char_len = (rxvm_string_metric)from->string_chars;
        box->cache_byte_pos = 0u;
        box->cache_char_pos = 0u;
#endif
        v->status.all_type_flags &= ~(RXFLAG_VM_PRIVATE_MASK | RXFLAG_LANG_NORMAL_FORM_MASK);
#ifndef NUTF8
        mark_utf8_valid_count(v);
        if (from->string_chars == from->string_len) {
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
    v->u.cstr.ptr = from->string;
    v->u.cstr.byte_len = length;
#if UINTPTR_MAX == UINT64_MAX
#ifndef NUTF8
    v->u.cstr.char_len = (rxvm_string_metric)from->string_chars;
#else
    v->u.cstr.char_len = length;
#endif
    v->u.cstr.cache_byte_pos = 0u;
    v->u.cstr.cache_char_pos = 0u;
#endif
    v->status.all_type_flags &= ~(RXFLAG_VM_PRIVATE_MASK | RXFLAG_LANG_NORMAL_FORM_MASK);
#ifndef NUTF8
#if UINTPTR_MAX != UINT64_MAX
    rxvm_cstr_cache_reset(v);
#endif
    if (from->string_chars == from->string_len) {
        mark_utf8_valid_count(v);
        mark_string_normalization_certificates(v, RXFLAG_LANG_NORMAL_FORM_MASK);
    } else {
        mark_utf8_valid_count(v);
    }
#endif
}

RX_MOSTLYINLINE void set_value_string(value *v, value *from) {
    value retired;
    int had_retired = 0;
    if (v == from) return;
    if (__builtin_expect(from->kind == RXVM_VAL_SSO &&
                         rxvm_val_is_fast_overwrite_clean(v) &&
                         !rxvm_val_has_rxpa_signal(v), 1)) {
        v->kind = RXVM_VAL_SSO;
        v->val_flags = (uint8_t)((v->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK) |
                                 (from->val_flags & RXVM_VAL_FLAG_MEMO_INT));
        v->meta_i16 = 0;
        v->u.sso = from->u.sso;
        v->u.sso.cache_byte_pos = 0u;
        v->u.sso.cache_char_pos = 0u;
#ifndef NUTF8
        copy_vm_private_flags(v, from);
        copy_string_normalization_certificates(v, from);
#else
        clear_vm_private_flags(v);
#endif
        return;
    }
    if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
    if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(v), 0)) {
        rxvm_detach_owned_container_slow(v, &retired, 1);
        had_retired = 1;
    }
    if (from->kind == RXVM_VAL_CSTR) {
        uint16_t keep_tid = 0u;
        uint8_t keep_flags;
        if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(v, 1);
        }
        keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
        keep_flags = (uint8_t)(v->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK |
                 (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
        v->kind = RXVM_VAL_CSTR;
        v->val_flags = keep_flags;
        v->meta_i16 = (int16_t)keep_tid;
        v->u.cstr = from->u.cstr;
#ifndef NUTF8
#if UINTPTR_MAX == UINT64_MAX
        v->u.cstr.cache_byte_pos = 0u;
        v->u.cstr.cache_char_pos = 0u;
#else
        rxvm_cstr_cache_reset(v);
#endif
        copy_vm_private_flags(v, from);
        copy_string_normalization_certificates(v, from);
#else
        clear_vm_private_flags(v);
#endif
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
        return;
    }
    if (!rxvm_try_cow_share_string_payload(v, from)) {
        rxvm_string_metric len = rxvm_str_len(from);
        prep_string_buffer_metric(v, len);
        if (len) memcpy(rxvm_mutable_str_ptr(v), rxvm_str_ptr(from), len);
        rxvm_mutable_str_ptr(v)[len] = '\0';
#ifndef NUTF8
        rxvm_value_set_string_chars_known(v, rxvm_str_chars(from));
#endif
    }
    string_cache_reset(v);
#ifndef NUTF8
    copy_vm_private_flags(v, from);
    copy_string_normalization_certificates(v, from);
#else
    clear_vm_private_flags(v);
#endif
    if (__builtin_expect(had_retired, 0)) {
        rxvm_finalize_detached_container(&retired);
    }
}

RX_INLINE void set_string_from_validated_binary(value *v, size_t chars) {
    value text;
    value_init(&text);
    set_known_utf8_string(&text, rxvm_bin_ptr(v), rxvm_bin_len(v), chars);
    set_value_string(v, &text);
    clear_value(&text);
}

RX_INLINE void set_buffer_string(
        value *v,
        char *buffer,
        size_t length,
        size_t buffer_length
#ifndef NUTF8
        , size_t string_chars
#endif
) {
    (void)buffer_length;
#ifndef NUTF8
    set_known_utf8_string(v, buffer ? buffer : "", length, string_chars);
#else
    set_string(v, buffer ? buffer : "", length);
#endif
    if (buffer) RXVM_VALUE_FREE(buffer);
    clear_vm_private_flags(v);
}

/* Install a pre-populated rxvm_str_box directly without copying. */
RX_INLINE void rxvm_install_str_box(
        value *v,
        rxvm_str_box *box,
        rxvm_string_metric length
#ifndef NUTF8
        , rxvm_string_metric chars
#endif
) {
    uint16_t keep_tid;
    uint8_t keep_flags;
    box->byte_len = length;
#ifndef NUTF8
    box->char_len = chars;
    box->cache_byte_pos = 0u;
    box->cache_char_pos = 0u;
#endif
    rxvm_str_box_data(box)[length] = '\0';
    if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);
    if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
        rxvm_release_active_domain_slow(v, 1);
    }
    keep_tid = rxvm_val_has_non_obj_type(v) ? (uint16_t)v->meta_i16 : 0u;
    keep_flags = (uint8_t)(v->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK |
             (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
    v->status.all_type_flags &= ~RXFLAG_LANG_NORMAL_FORM_MASK;
    v->kind = RXVM_VAL_STR;
    v->val_flags = keep_flags;
    v->meta_i16 = (int16_t)keep_tid;
    v->u.str = box;
}

RX_MOSTLYINLINE int set_native_payload(value *v,
                                 const void *payload,
                                 size_t length,
                                 const rxvm_native_payload_ops *ops,
                                 unsigned int flags) {
    if (!v) return -1;
    rxvm_native_payload_note_ops(ops);
    if (rxvm_val_has_diag(v)) rxvm_value_clear_diag_attachment(v);

    if (v->kind == RXVM_VAL_OBJ) {
        if (v->u.obj_inline.native_payload) {
            clear_binary_payload(v);
        }
        if (length || ops || flags) {
            size_t req_cap = buffer_size(length ? length : 1u);
            rxvm_bin_box *nbox;
            if (req_cap < length) return -1;
            nbox = rxvm_alloc_bin_box(req_cap);
            if (!nbox) return -1;
            nbox->length = length;
            nbox->ops = ops;
            nbox->payload_flags = flags;
            if (length && payload) memcpy(rxvm_bin_box_data(nbox), payload, length);
            else if (length) memset(rxvm_bin_box_data(nbox), 0, length);
            v->u.obj_inline.native_payload = nbox;
        }
        return 0;
    }

    if (v->kind == RXVM_VAL_BIN) {
        clear_binary_payload(v);
    } else if (v->kind > RXVM_VAL_CSTR || v->kind == RXVM_VAL_DEC_FAST) {
        rxvm_release_active_domain_slow(v, 1);
    }
    if (length || ops || flags) {
        if (set_binary(v, payload, length) != 0) return -1;
        v->u.bin.box->ops = ops;
        v->u.bin.box->payload_flags = flags;
    }
    return 0;
}

RX_INLINE void *get_native_payload(value *v,
                                   size_t *out_length,
                                   const rxvm_native_payload_ops **out_ops,
                                   unsigned int *out_flags) {
    rxvm_bin_box *box = rxvm_value_bin_box(v);
    if (out_length) *out_length = box ? box->length : 0u;
    if (out_ops) *out_ops = box ? box->ops : 0;
    if (out_flags) *out_flags = box ? box->payload_flags : 0u;
    return (box && (box->length != 0u || box->ops == 0))
            ? rxvm_bin_box_data(box)
            : 0;
}

/* Return 1 only when `source` resides inside `dest`'s active child attribute
 * or stem subtree, allowing disjoint OBJ->OBJ and STEM->STEM copies (including
 * zeroed sticky `num_attributes == 0` recycled registers) to reuse their
 * pre-allocated attribute buffers in place with zero heap churn. */
RXVM_VARS_COLD_NOINLINE int rxvm_container_owns_source_slow(
        const value *dest, const value *source) {
    size_t i;
    if (!dest || !source || dest == source) return 0;
    if (dest->kind == RXVM_VAL_OBJ) {
        const rxvm_obj_box *box = &dest->u.obj_inline;
        if (box->num_attributes == 0u || !box->attributes) return 0;
        if (box->num_attribute_buffers == 1u && box->attribute_buffers &&
            box->attribute_buffers[0]) {
            const value *buf0 = box->attribute_buffers[0];
            if ((uintptr_t)source >= (uintptr_t)buf0 &&
                (uintptr_t)source < (uintptr_t)(buf0 + box->max_num_attributes)) {
                return 1;
            }
        } else {
            for (i = 0u; i < box->max_num_attributes; i++) {
                if (box->attributes[i] == source) return 1;
            }
        }
        for (i = 0u; i < box->num_attributes; i++) {
            const value *child = box->attributes[i];
            if (child && RXVM_IS_OWNING_CONTAINER(child) &&
                rxvm_container_owns_source_slow(child, source)) {
                return 1;
            }
        }
        return 0;
    }
    if (dest->kind == RXVM_VAL_STEM) {
        const rxvm_stem_box *s = dest->u.stem;
        if (!s) return 0;
        if (source == &s->table_bin || source == &s->keys ||
            source == &s->values || source == &s->def_val) {
            return 1;
        }
        return rxvm_container_owns_source_slow(&s->keys, source) ||
               rxvm_container_owns_source_slow(&s->values, source) ||
               rxvm_container_owns_source_slow(&s->def_val, source);
    }
    return 0;
}

/* --- Whole-Value Copy & Move (UOR64 64 B Single-Cache-Line Tagged Union) --- */
RX_INLINE void copy_value_noalias(value *dest, value *source);

RXVM_VARS_COLD_NOINLINE void rxvm_copy_value_slow_impl(
        value *dest, value *source, int check_alias) {
    size_t i;
    value retired;
    int had_retired = 0;
    uint8_t keep_ref = (uint8_t)(dest->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);

    /* Clear any prior out-of-band diagnostic attachment on dest before domain
     * helpers run, then copy source's attachment (if any) once dest is settled. */
    if (rxvm_val_has_diag(dest)) {
        rxvm_value_clear_diag_attachment(dest);
    }
    if (RXVM_IS_OWNING_CONTAINER(dest)) {
        int need_detach = 0;
        if (dest->kind != source->kind) {
            /* Domain is leaving OBJ/STEM anyway; detach before reading source
             * unless dest is an empty sticky OBJ (`num_attributes == 0`). */
            if (dest->kind != RXVM_VAL_OBJ || dest->u.obj_inline.num_attributes > 0u) {
                need_detach = 1;
            }
        } else if (check_alias && rxvm_container_owns_source_slow(dest, source)) {
            need_detach = 1;
        }
        if (need_detach) {
            rxvm_detach_owned_container_slow(dest, &retired, 0);
            had_retired = 1;
        }
    }

    switch (source->kind) {
        case RXVM_VAL_NONE:
        case RXVM_VAL_INT64:
        case RXVM_VAL_FLOAT64:
        case RXVM_VAL_SSO:
        case RXVM_VAL_CSTR: {
            uint16_t src_tid = rxvm_val_has_non_obj_type(source) ? (uint16_t)source->meta_i16 : 0u;
            uint8_t sig_bit = rxvm_val_has_rxpa_signal(source) ? RXVM_VAL_FLAG_RXPA_SIGNAL : 0u;
            uint8_t memo_bits = (uint8_t)(source->val_flags & (RXVM_VAL_FLAG_MEMO_STR | RXVM_VAL_FLAG_MEMO_INT));
            if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
                rxvm_release_active_domain_slow(dest, 0);
                keep_ref = (uint8_t)(dest->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);
            }
            dest->status = source->status;
            dest->kind = source->kind;
            dest->val_flags = (uint8_t)(keep_ref | sig_bit | memo_bits |
                    (src_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u));
            dest->meta_i16 = (sig_bit || src_tid) ? source->meta_i16 : 0;
            dest->u = source->u;
#ifndef NUTF8
            if (dest->kind == RXVM_VAL_CSTR) rxvm_cstr_cache_reset(dest);
            else if (dest->kind == RXVM_VAL_SSO) {
                dest->u.sso.cache_byte_pos = 0u;
                dest->u.sso.cache_char_pos = 0u;
            }
#endif
            RXVM_PANEL_COPY_BYTES(sizeof(value));
            break;
        }

        case RXVM_VAL_DEC_FAST: {
            const struct RxGraphTypeRef *dec_type = rxvm_get_dec_fast_type_override(source);
            if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
                rxvm_release_active_domain_slow(dest, 0);
            }
            dest->status = source->status;
            dest->kind = RXVM_VAL_DEC_FAST;
            dest->val_flags = (uint8_t)((dest->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK) |
                    (source->val_flags & (uint8_t)~RXVM_VAL_FLAG_PERSISTENT_MASK));
            dest->meta_i16 = source->meta_i16;
            dest->u.dec_fast_coeff = source->u.dec_fast_coeff;
            if (dec_type) rxvm_set_dec_fast_type_override(dest, dec_type);
            RXVM_PANEL_COPY_BYTES(sizeof(value));
            break;
        }

        case RXVM_VAL_STR: {
            uint16_t src_tid = rxvm_val_has_non_obj_type(source) ? (uint16_t)source->meta_i16 : 0u;
            uint8_t sig_bit = rxvm_val_has_rxpa_signal(source) ? RXVM_VAL_FLAG_RXPA_SIGNAL : 0u;
            rxvm_string_metric len = rxvm_str_len(source);
            if (!rxvm_try_cow_share_string_payload(dest, source)) {
                prep_string_buffer_metric(dest, len);
                if (len) memcpy(rxvm_mutable_str_ptr(dest), rxvm_str_ptr(source), len);
                rxvm_mutable_str_ptr(dest)[len] = '\0';
                RXVM_PANEL_COPY_BYTES(len);
#ifndef NUTF8
                rxvm_value_set_string_chars_known(dest, rxvm_str_chars(source));
#endif
            }
            dest->status = source->status;
            dest->val_flags = (uint8_t)((dest->val_flags &
                    (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_COW_SHARED)) |
                    sig_bit | (src_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u));
            dest->meta_i16 = (sig_bit || src_tid) ? source->meta_i16 : 0;
            string_cache_reset(dest);
            break;
        }

        case RXVM_VAL_BIN: {
            const rxvm_native_payload_ops *ops = rxvm_value_native_ops(source);
            uint16_t src_tid = rxvm_val_has_non_obj_type(source) ? (uint16_t)source->meta_i16 : 0u;
            uint8_t cur_bit = rxvm_val_has_bin_cursor(source) ? RXVM_VAL_FLAG_BIN_CURSOR : 0u;
            if (ops) rxvm_native_payload_note_ops(ops);
            if (dest->kind == RXVM_VAL_BIN && rxvm_value_native_ops(dest)) {
                clear_binary_payload(dest);
            } else if (dest->kind != RXVM_VAL_BIN &&
                       (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST)) {
                rxvm_release_active_domain_slow(dest, 0);
            }
            if (ops && ops->copy) {
                rxvm_native_payload_copy_call(ops, dest, source);
                RXVM_PANEL_COUNT(RXVM_PANEL_NATIVE_COPY, 1, 0);
            } else if (rxvm_bin_len(source)) {
                if (!rxvm_try_cow_share_binary_payload(dest, source)) {
                    size_t blen = rxvm_bin_len(source);
                    if (prep_binary_buffer(dest, blen) != 0) abort();
                    memcpy(rxvm_mutable_bin_ptr(dest), rxvm_bin_ptr(source), blen);
                    RXVM_PANEL_COPY_BYTES(blen);
                    dest->u.bin.box->ops = ops;
                    dest->u.bin.box->payload_flags = rxvm_value_native_flags(source);
                }
            } else {
                if (prep_binary_buffer(dest, 0u) != 0) abort();
                dest->u.bin.box->ops = ops;
                dest->u.bin.box->payload_flags = rxvm_value_native_flags(source);
            }
            dest->status = source->status;
            if (dest->kind == RXVM_VAL_BIN) {
                dest->u.bin.cursor = cur_bit ? source->u.bin.cursor : 0;
                dest->val_flags = (uint8_t)((dest->val_flags &
                        (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_COW_SHARED)) |
                        cur_bit | (src_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u));
                dest->meta_i16 = src_tid ? (int16_t)src_tid : 0;
            }
            break;
        }

        case RXVM_VAL_OBJ: {
            rxvm_obj_box *src_box = &source->u.obj_inline;
            rxvm_obj_box *dst_box;
            if (dest->kind == RXVM_VAL_OBJ && dest->u.obj_inline.native_payload) {
                clear_binary_payload(dest);
            } else if (dest->kind != RXVM_VAL_OBJ &&
                       (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST)) {
                rxvm_release_active_domain_slow(dest, 0);
            }
            dst_box = rxvm_ensure_obj_box(dest);
            set_num_attributes(dest, src_box->num_attributes);
            dst_box = &dest->u.obj_inline;
            dst_box->object_type = src_box->object_type;
            dest->status = source->status;
            for (i = 0; i < dst_box->num_attributes; i++) {
                copy_value_noalias(dst_box->attributes[i], src_box->attributes[i]);
                if (dst_box->attributes[i]->status.all_type_flags & RXFLAG_HEAP_HANDLE) {
                    dest->status.all_type_flags |= RXFLAG_HEAP_HANDLE;
                }
            }
            if (src_box->native_payload) {
                const rxvm_native_payload_ops *ops = src_box->native_payload->ops;
                if (ops) rxvm_native_payload_note_ops(ops);
                if (ops && ops->copy) {
                    rxvm_native_payload_copy_call(ops, dest, source);
                    RXVM_PANEL_COUNT(RXVM_PANEL_NATIVE_COPY, 1, 0);
                } else {
                    size_t blen = src_box->native_payload->length;
                    if (set_native_payload(dest,
                                           rxvm_bin_box_data(src_box->native_payload),
                                           blen, ops,
                                           src_box->native_payload->payload_flags) != 0) {
                        abort();
                    }
                }
            }
            break;
        }

        case RXVM_VAL_DEC_HEAP: {
            uint16_t src_tid = rxvm_val_has_non_obj_type(source) ? (uint16_t)source->meta_i16 : 0u;
            size_t dec_len = rxvm_value_heap_decimal_length(source);
            if (dest->kind != RXVM_VAL_DEC_HEAP &&
                (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST)) {
                rxvm_release_active_domain_slow(dest, 0);
            }
            if (dec_len) {
                void *decimal = rxvm_value_reserve_decimal(dest, dec_len);
                if (!decimal) RX_PANIC_OOM("copy decimal sidecar payload", dec_len, "decimal value");
                memcpy(decimal, rxvm_value_decimal_data(source), dec_len);
                RXVM_PANEL_COPY_BYTES(dec_len);
            } else {
                rxvm_value_set_decimal_length(dest, 0u);
            }
            dest->status = source->status;
            dest->val_flags = (uint8_t)((dest->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK) |
                    (src_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u));
            dest->meta_i16 = src_tid ? (int16_t)src_tid : 0;
            break;
        }

        case RXVM_VAL_REF: {
            uint16_t src_tid = rxvm_val_has_non_obj_type(source) ? (uint16_t)source->meta_i16 : 0u;
            rxvm_reference_cell *cell = source->u.reference_payload;
            if (cell) rxvm_reference_cell_retain(cell);
            if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
                rxvm_release_active_domain_slow(dest, 0);
            }
            dest->status = source->status;
            dest->kind = RXVM_VAL_REF;
            dest->val_flags = (uint8_t)((dest->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK) |
                    (src_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u));
            dest->meta_i16 = src_tid ? (int16_t)src_tid : 0;
            dest->u.reference_payload = cell;
            break;
        }

        case RXVM_VAL_STEM: {
            rxvm_stem_box *src_stem = source->u.stem;
            rxvm_stem_box *dst_stem;
            uint16_t src_tid = rxvm_val_has_non_obj_type(source) ? (uint16_t)source->meta_i16 : 0u;
            if (dest->kind == RXVM_VAL_STEM && dest->u.stem) {
                dst_stem = dest->u.stem;
            } else {
                dst_stem = (rxvm_stem_box *)RXVM_VALUE_MALLOC(sizeof(rxvm_stem_box));
                if (!dst_stem) RX_PANIC_OOM("copy stem box", sizeof(rxvm_stem_box), "stem");
                value_init(&dst_stem->table_bin);
                value_init(&dst_stem->keys);
                value_init(&dst_stem->values);
                value_init(&dst_stem->def_val);
                if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
                    rxvm_release_active_domain_slow(dest, 0);
                }
                dest->kind = RXVM_VAL_STEM;
                dest->u.stem = dst_stem;
            }
            dest->val_flags = (uint8_t)((dest->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK) |
                    (src_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u));
            dest->meta_i16 = src_tid ? (int16_t)src_tid : 0;
            dest->status = source->status;
            if (src_stem) {
                copy_value_noalias(&dst_stem->table_bin, &src_stem->table_bin);
                copy_value_noalias(&dst_stem->keys, &src_stem->keys);
                copy_value_noalias(&dst_stem->values, &src_stem->values);
                copy_value_noalias(&dst_stem->def_val, &src_stem->def_val);
            }
            break;
        }
    }

    if (rxvm_val_has_diag(source) && dest->kind != RXVM_VAL_DEC_FAST) {
        rxvm_value_copy_diag_attachment(dest, source);
    }
    if (had_retired) {
        rxvm_finalize_detached_container(&retired);
    }
}

RXVM_VARS_COLD_NOINLINE void rxvm_copy_value_slow(value *dest, value *source) {
    rxvm_copy_value_slow_impl(dest, source, 1);
}

RX_INLINE void copy_value_noalias(value *dest, value *source) {
    if (dest == source) return;
    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_COPY, source);
    if (__builtin_expect(rxvm_val_is_fast_overwrite_clean(dest) &&
                         rxvm_val_is_fast_overwrite_clean(source), 1)) {
        uint8_t keep_ref = (uint8_t)(dest->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);
        dest->status = source->status;
        dest->kind = source->kind;
        dest->val_flags = (uint8_t)(keep_ref |
                (source->val_flags & (uint8_t)~RXVM_VAL_FLAG_PERSISTENT_MASK));
        dest->meta_i16 = source->meta_i16;
        if (source->kind <= RXVM_VAL_DEC_FAST &&
            (source->kind == RXVM_VAL_DEC_FAST ||
             (source->val_flags & RXVM_VAL_FLAG_MEMO_STR) == 0u)) {
            dest->u.int_value = source->u.int_value;
        } else if (source->kind == RXVM_VAL_CSTR) {
            dest->u.cstr = source->u.cstr;
#ifndef NUTF8
#if UINTPTR_MAX == UINT64_MAX
            dest->u.cstr.cache_byte_pos = 0u;
            dest->u.cstr.cache_char_pos = 0u;
#else
            rxvm_cstr_cache_reset(dest);
#endif
#endif
        } else {
            dest->u.sso = source->u.sso;
#ifndef NUTF8
            if (source->kind == RXVM_VAL_SSO) {
                dest->u.sso.cache_byte_pos = 0u;
                dest->u.sso.cache_char_pos = 0u;
            }
#endif
        }
        RXVM_PANEL_COPY_BYTES(sizeof(value));
        return;
    }
    rxvm_copy_value_slow_impl(dest, source, 0);
}

RX_MOSTLYINLINE void copy_value(value *dest, value *source) {
    if (dest == source) return;

    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_COPY, source);

    /* O(1) single-cache-line fast path for all heap-free union domains
     * (NONE, INT64, FLOAT64, DEC_FAST, inline SSO, and zero-copy CSTR literals). */
    if (__builtin_expect(rxvm_val_is_fast_overwrite_clean(dest) &&
                         rxvm_val_is_fast_overwrite_clean(source), 1)) {
        uint8_t keep_ref = (uint8_t)(dest->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK);
        dest->status = source->status;
        dest->kind = source->kind;
        dest->val_flags = (uint8_t)(keep_ref |
                (source->val_flags & (uint8_t)~RXVM_VAL_FLAG_PERSISTENT_MASK));
        dest->meta_i16 = source->meta_i16;
        if (source->kind <= RXVM_VAL_DEC_FAST &&
            (source->kind == RXVM_VAL_DEC_FAST ||
             (source->val_flags & RXVM_VAL_FLAG_MEMO_STR) == 0u)) {
            dest->u.int_value = source->u.int_value;
        } else if (source->kind == RXVM_VAL_CSTR) {
            dest->u.cstr = source->u.cstr;
#ifndef NUTF8
#if UINTPTR_MAX == UINT64_MAX
            dest->u.cstr.cache_byte_pos = 0u;
            dest->u.cstr.cache_char_pos = 0u;
#else
            rxvm_cstr_cache_reset(dest);
#endif
#endif
        } else {
            dest->u.sso = source->u.sso;
#ifndef NUTF8
            if (source->kind == RXVM_VAL_SSO) {
                dest->u.sso.cache_byte_pos = 0u;
                dest->u.sso.cache_char_pos = 0u;
            }
#endif
        }
        RXVM_PANEL_COPY_BYTES(sizeof(value));
        return;
    }

    rxvm_copy_value_slow(dest, source);
}

/* Move a value (transferring ownership & target reference identity in O(1)). */
RX_INLINE void move_value(value *dest, value *source) {
    const struct RxGraphTypeRef *dec_type = 0;

    if (dest == source) return;

    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_MOVE, source);

    /* Destroy destination storage (including any reference identity targeting dest). */
    destroy_value_storage(dest);

    if (source->kind == RXVM_VAL_DEC_FAST) {
        dec_type = rxvm_get_dec_fast_type_override(source);
        if (dec_type) rxvm_clear_dec_fast_type_override(source);
    }

    /* Transfer diagnostic attachment if present on source. */
    if (rxvm_val_has_diag(source)) {
        rxvm_value_move_diag_attachment(dest, source);
    }

    /* Transfer target reference identity from source to dest before resetting source. */
    if (rxvm_val_has_ref_target(source)) {
        rxvm_reference_identity_move_slow(dest, source);
    }

    dest->status = source->status;
    dest->kind = source->kind;
    dest->val_flags = (uint8_t)((dest->val_flags &
            (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG)) |
            (source->val_flags & (uint8_t)~(RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG)));
    dest->meta_i16 = source->meta_i16;
    dest->u = source->u;

    if (dec_type) {
        rxvm_set_dec_fast_type_override(dest, dec_type);
    }

#ifndef NUTF8
    if (dest->kind == RXVM_VAL_CSTR || rxvm_val_is_cow_shared(dest)) {
        rxvm_cstr_cache_reset(dest);
    }
#endif

    RXVM_PANEL_COUNT(RXVM_PANEL_VALUE_MOVE, 1, sizeof(value));

    /* Reset source without releasing transferred heap pointers. */
    source->kind = RXVM_VAL_NONE;
    source->val_flags = 0u;
    source->meta_i16 = 0;
    source->u.int_value = 0;
    value_init(source);
}

/*
 * Compact inactive attribute capacity at an explicit quiescent reclamation
 * point. Ordinary shrink/delete paths deliberately retain reusable storage.
 */
RX_MOSTLYINLINE void reclaim_attribute_storage(value *v) {
    rxvm_obj_box *box;
    value **old_attributes;
    value **old_attribute_buffers;
    value **new_attributes;
    value **new_attribute_buffers;
    value *new_storage;
    size_t old_max;
    size_t old_buffer_count;
    size_t new_max;
    size_t i;

    if (!v || v->kind != RXVM_VAL_OBJ) return;
    box = &v->u.obj_inline;
    if ((box->reserved & RXVM_OBJ_FLAG_HAS_ATTRLINK) != 0u &&
        rxvm_attrlink_box_is_live(box)) {
        return;
    }
    if (box->max_num_attributes <= 64) return;
    if (box->num_attributes &&
        box->max_num_attributes <= box->num_attributes * 4) return;

    old_max = box->max_num_attributes;
    old_attributes = box->attributes;
    old_attribute_buffers = box->attribute_buffers;
    old_buffer_count = box->num_attribute_buffers;

    if (box->num_attributes == 0) {
        if (old_attributes) {
            for (i = 0; i < old_max; i++) {
                if (old_attributes[i]) clear_value_contents(old_attributes[i]);
            }
        }
        if (old_attribute_buffers) {
            for (i = 0; i < old_buffer_count; i++) {
                if (old_attribute_buffers[i])
                    RXVM_VALUE_FREE(old_attribute_buffers[i]);
            }
            RXVM_VALUE_FREE(old_attribute_buffers);
        }
        if (old_attributes) RXVM_VALUE_FREE(old_attributes);
        box->attributes = 0;
        box->attribute_buffers = 0;
        box->num_attribute_buffers = 0;
        box->max_num_attributes = 0;
        return;
    }

    new_max = power_of_two_size(box->num_attributes);
    if (new_max >= old_max) return;

    new_attributes = (value **)RXVM_VALUE_MALLOC(sizeof(value *) * new_max);
    new_attribute_buffers = (value **)RXVM_VALUE_MALLOC(sizeof(value *));
    new_storage = (value *)RXVM_VALUE_ALLOC_VALUES(new_max);
    if (new_attributes) RXVM_PROFILE_RECORD_ALLOCATION(
            RXVM_PROFILE_ALLOC_ATTRIBUTE_POINTERS,
            sizeof(value *) * new_max, 0);
    if (new_attribute_buffers) RXVM_PROFILE_RECORD_ALLOCATION(
            RXVM_PROFILE_ALLOC_ATTRIBUTE_POINTERS, sizeof(value *), 0);
    if (new_storage) RXVM_PROFILE_RECORD_ALLOCATION(
            RXVM_PROFILE_ALLOC_ATTRIBUTE_VALUES,
            sizeof(value) * new_max, new_max);
    if (!new_attributes || !new_attribute_buffers || !new_storage) {
        if (new_attributes) RXVM_VALUE_FREE(new_attributes);
        if (new_attribute_buffers) RXVM_VALUE_FREE(new_attribute_buffers);
        if (new_storage) RXVM_VALUE_FREE(new_storage);
        return;
    }

    for (i = 0; i < new_max; i++) {
        value_init(&new_storage[i]);
        RXVM_PROFILE_MARK_VALUE_ORIGIN(
                &new_storage[i], RXVM_PROFILE_VALUE_ORIGIN_ATTRIBUTE);
        new_attributes[i] = &new_storage[i];
    }

    for (i = 0; i < box->num_attributes; i++) {
        move_value(&new_storage[i], old_attributes[i]);
    }

    if (old_attributes) {
        for (i = 0; i < old_max; i++) {
            if (old_attributes[i]) clear_value_contents(old_attributes[i]);
        }
    }
    if (old_attribute_buffers) {
        for (i = 0; i < old_buffer_count; i++) {
            if (old_attribute_buffers[i])
                RXVM_VALUE_FREE(old_attribute_buffers[i]);
        }
        RXVM_VALUE_FREE(old_attribute_buffers);
    }
    if (old_attributes) RXVM_VALUE_FREE(old_attributes);

    new_attribute_buffers[0] = new_storage;
    box->attributes = new_attributes;
    box->attribute_buffers = new_attribute_buffers;
    box->num_attribute_buffers = 1;
    box->max_num_attributes = new_max;
}

/* --- String & Binary Component Copy Helpers --- */
RX_INLINE void copy_string_value(value *dest, value *source) {
    if (dest == source) return;
    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_STRING_COPY, source);
    set_value_string(dest, source);
}

RX_INLINE void copy_string_component(value *dest, const value *source) {
    uint32_t saved_non_str;
    uint32_t src_str_flags;
    if (dest == source) return;
    saved_non_str = dest->status.all_type_flags & ~RXFLAG_STRING_COMPONENT_MASK;
    src_str_flags = source->status.all_type_flags & RXFLAG_STRING_COMPONENT_MASK;
    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_STRING_COPY, (value *)source);
    set_value_string(dest, (value *)source);
    dest->status.all_type_flags = saved_non_str | src_str_flags;
}

RX_INLINE void copy_const_string_component(value *dest,
                                           const string_constant *source) {
    uint32_t saved_non_str = dest->status.all_type_flags & ~RXFLAG_STRING_COMPONENT_MASK;
    set_const_string(dest, (string_constant *)source);
    dest->status.all_type_flags = saved_non_str |
            (dest->status.all_type_flags & RXFLAG_STRING_COMPONENT_MASK);
}

RX_MOSTLYINLINE void copy_binary_value(value *dest, value *source) {
    const rxvm_native_payload_ops *ops;
    uint32_t saved_status;
    value retired;
    int had_retired = 0;
    if (dest == source) return;

    RXVM_PROFILE_RECORD_VALUE(RXVM_PROFILE_VALUE_BINARY_COPY, source);
    saved_status = dest->status.all_type_flags;
    ops = rxvm_value_native_ops(source);

    if (dest->kind == RXVM_VAL_STEM ||
        (dest->kind == RXVM_VAL_OBJ && !(ops && ops->copy))) {
        rxvm_detach_owned_container_slow(dest, &retired, 1);
        had_retired = 1;
    } else if ((dest->kind == RXVM_VAL_BIN || dest->kind == RXVM_VAL_OBJ) &&
               rxvm_value_native_ops(dest)) {
        clear_binary_payload(dest);
    } else if (dest->kind != RXVM_VAL_BIN &&
               dest->kind != RXVM_VAL_OBJ &&
               (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST)) {
        rxvm_release_active_domain_slow(dest, 1);
    }

    if (ops) {
        rxvm_native_payload_note_ops(ops);
        if (ops->copy) {
            rxvm_native_payload_copy_call(ops, dest, source);
            RXVM_PANEL_COUNT(RXVM_PANEL_NATIVE_COPY, 1, 0);
            dest->status.all_type_flags = saved_status;
            if (__builtin_expect(had_retired, 0)) {
                rxvm_finalize_detached_container(&retired);
            }
            return;
        }
    }
    if (rxvm_bin_len(source)) {
        if (!rxvm_try_cow_share_binary_payload(dest, source)) {
            size_t blen = rxvm_bin_len(source);
            if (prep_binary_buffer(dest, blen) != 0) abort();
            memcpy(rxvm_mutable_bin_ptr(dest), rxvm_bin_ptr(source), blen);
            RXVM_PANEL_COPY_BYTES(blen);
            dest->u.bin.box->ops = ops;
            dest->u.bin.box->payload_flags = rxvm_value_native_flags(source);
            dest->u.bin.cursor = 0;
            dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_BIN_CURSOR;
        }
    } else if (ops) {
        if (prep_binary_buffer(dest, 0u) != 0) abort();
        dest->u.bin.box->ops = ops;
        dest->u.bin.box->payload_flags = rxvm_value_native_flags(source);
        dest->u.bin.cursor = 0;
        dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_BIN_CURSOR;
    } else {
        if (RXVM_VALUE_BINARY_IS_COW(dest)) {
            RXVM_VALUE_FREE(dest->u.bin.box);
            dest->kind = RXVM_VAL_NONE;
            dest->val_flags &= (uint8_t)~(RXVM_VAL_FLAG_COW_SHARED | RXVM_VAL_FLAG_BIN_CURSOR);
            dest->u.int_value = 0;
        } else if (dest->kind == RXVM_VAL_BIN && dest->u.bin.box) {
            dest->u.bin.box->length = 0u;
            dest->u.bin.box->ops = 0;
            dest->u.bin.box->payload_flags = 0u;
            dest->u.bin.cursor = 0;
            dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_BIN_CURSOR;
        }
    }
    dest->status.all_type_flags = saved_status;
    if (__builtin_expect(had_retired, 0)) {
        rxvm_finalize_detached_container(&retired);
    }
}

#define MIN(a, b) (((a) < (b)) ? (a) : (b))

#ifndef NUTF8
RX_MOSTLYINLINE void string_cache_seek_char(value *v, size_t char_pos);
RX_INLINE size_t string_seek_char_byte_pos(value *v, size_t char_pos);
RX_INLINE int string_get_codepoint_at(value *v, size_t char_pos);

RX_INLINE void string_set_lengths(value *v, size_t byte_length, size_t char_length) {
    rxvm_value_set_string_length_known(v, (rxvm_string_metric)byte_length);
    rxvm_value_set_string_chars_known(v, (rxvm_string_metric)char_length);
    string_cache_reset(v);
}

RX_INLINE void string_set_ascii_length(value *v, size_t length) {
    string_set_lengths(v, length, length);
}

RX_MOSTLYINLINE int string_slice_at(value *dest, value *source,
                              size_t char_start, size_t char_count) {
    size_t byte_pos;
    size_t src_chars = rxvm_str_chars(source);
    size_t src_bytes = rxvm_str_len(source);
    const char *src_ptr = rxvm_str_ptr(source);
    size_t actual_chars;
    size_t byte_length;

    if (char_start >= src_chars) {
        byte_pos = src_bytes;
        actual_chars = 0u;
    } else if (src_chars == src_bytes) {
        byte_pos = char_start;
        actual_chars = MIN(char_count, src_chars - char_start);
    } else {
        byte_pos = string_seek_char_byte_pos(source, char_start);
        actual_chars = MIN(char_count, src_chars - char_start);
    }
    byte_length = actual_chars;

    if (actual_chars == 0u) {
        if (RXVM_VALUE_STRING_IS_COW(dest)) {
            RXVM_VALUE_FREE(dest->u.str);
            dest->kind = RXVM_VAL_NONE;
            dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
            dest->u.int_value = 0;
            prep_string_buffer_metric(dest, 0u);
        } else if (dest->kind == RXVM_VAL_STR && dest->u.str) {
            dest->u.str->byte_len = 0u;
            dest->u.str->char_len = 0u;
            dest->u.str->cache_byte_pos = 0u;
            dest->u.str->cache_char_pos = 0u;
            rxvm_str_box_data(dest->u.str)[0] = '\0';
        } else {
            prep_string_buffer_metric(dest, 0u);
        }
        mark_ascii_string_valid_count(dest);
        return 0;
    }

#if ASCII_FAST_PATH
    if (src_chars != src_bytes)
#endif
    {
        size_t end_pos = byte_pos;
        size_t i;
        for (i = 0; i < actual_chars; ++i) {
            end_pos += utf8codepointcalcsize(src_ptr + end_pos);
        }
        byte_length = end_pos >= byte_pos ? end_pos - byte_pos : 0u;
    }

    if (byte_length == SIZE_MAX || !rxvm_value_string_metric_fits(byte_length))
        return -1;

    if (dest != source && byte_pos == 0u && byte_length == src_bytes) {
        if (source->kind == RXVM_VAL_CSTR) {
            set_value_string(dest, source);
            return 0;
        }
        if (rxvm_try_cow_share_string_payload(dest, source)) {
            if (has_utf8_valid_count(source)) {
                if (rxvm_str_chars(dest) == rxvm_str_len(dest))
                    mark_ascii_string_valid_count(dest);
                else mark_utf8_valid_count(dest);
            } else {
                clear_vm_private_flags(dest);
            }
            return 0;
        }
    }

    if (dest == source) {
        int was_valid = has_utf8_valid_count(source);
        rxvm_string_ensure_writable(dest);
        memmove(rxvm_mutable_str_ptr(dest),
                rxvm_mutable_str_ptr(dest) + byte_pos, byte_length);
        rxvm_mutable_str_ptr(dest)[byte_length] = '\0';
        string_set_lengths(dest, byte_length, actual_chars);
        if (was_valid) {
            if (actual_chars == byte_length) mark_ascii_string_valid_count(dest);
            else mark_utf8_valid_count(dest);
        } else {
            clear_vm_private_flags(dest);
        }
        return 0;
    }

    if (!dest) return -1;
    {
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(dest), 0)) {
            rxvm_detach_owned_container_slow(dest, &retired, 1);
            had_retired = 1;
        }
        if (byte_length <= RXVM_SSO_MAX_LEN &&
            (dest->kind != RXVM_VAL_STR || !dest->u.str || RXVM_VALUE_STRING_IS_COW(dest))) {
            prep_string_buffer_metric(dest, (rxvm_string_metric)byte_length);
            memcpy(rxvm_mutable_str_ptr(dest), src_ptr + byte_pos, byte_length);
            rxvm_mutable_str_ptr(dest)[byte_length] = '\0';
            string_set_lengths(dest, byte_length, actual_chars);
        } else if (dest->kind != RXVM_VAL_STR || !dest->u.str ||
                   RXVM_VALUE_STRING_IS_COW(dest) ||
                   byte_length + 1u > dest->u.str->capacity) {
            size_t new_cap = buffer_size(byte_length + 1u);
            rxvm_str_box *new_box = rxvm_alloc_str_box(new_cap);
            if (!new_box) {
                if (__builtin_expect(had_retired, 0)) {
                    rxvm_finalize_detached_container(&retired);
                }
                return -1;
            }
            memcpy(rxvm_str_box_data(new_box), src_ptr + byte_pos, byte_length);
            rxvm_install_str_box(dest, new_box,
                                 (rxvm_string_metric)byte_length,
                                 (rxvm_string_metric)actual_chars);
        } else {
            memcpy(rxvm_mutable_str_ptr(dest), src_ptr + byte_pos, byte_length);
            rxvm_mutable_str_ptr(dest)[byte_length] = '\0';
            string_set_lengths(dest, byte_length, actual_chars);
        }

        if (has_utf8_valid_count(source)) {
            if (actual_chars == byte_length) mark_ascii_string_valid_count(dest);
            else mark_utf8_valid_count(dest);
        } else {
            clear_vm_private_flags(dest);
        }
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
    }
    return 0;
}

RX_MOSTLYINLINE void string_truncate_chars(value *v, size_t char_count) {
    int was_valid = has_utf8_valid_count_or_empty(v);
    size_t byte_length;
    size_t actual_chars;

    rxvm_string_ensure_writable(v);
    string_cache_seek_char(v, char_count);
    byte_length = rxvm_str_cache_byte_pos(v);
    actual_chars = rxvm_str_cache_char_pos(v);
    string_set_lengths(v, byte_length, actual_chars);
    rxvm_mutable_str_ptr(v)[byte_length] = '\0';
    if (was_valid || byte_length == 0u) {
        if (actual_chars == byte_length) mark_ascii_string_valid_count(v);
        else mark_utf8_valid_count(v);
    } else {
        clear_vm_private_flags(v);
    }
}
#else
RX_INLINE void string_set_lengths(value *v, size_t byte_length, size_t char_length) {
    (void)char_length;
    rxvm_value_set_string_length_known(v, (rxvm_string_metric)byte_length);
}

RX_INLINE void string_set_ascii_length(value *v, size_t length) {
    string_set_lengths(v, length, length);
}

RX_MOSTLYINLINE int string_slice_at(value *dest, value *source,
                              size_t char_start, size_t char_count) {
    size_t src_bytes = rxvm_str_len(source);
    const char *src_ptr = rxvm_str_ptr(source);
    size_t byte_pos = MIN(char_start, src_bytes);
    size_t byte_length = MIN(char_count, src_bytes - byte_pos);

    if (byte_length == 0u) {
        prep_string_buffer_metric(dest, 0u);
        rxvm_mutable_str_ptr(dest)[0] = '\0';
        clear_vm_private_flags(dest);
        return 0;
    }
    if (byte_length == SIZE_MAX || !rxvm_value_string_metric_fits(byte_length))
        return -1;

    if (dest != source && byte_pos == 0u && byte_length == src_bytes) {
        if (source->kind == RXVM_VAL_CSTR) {
            set_value_string(dest, source);
            clear_vm_private_flags(dest);
            return 0;
        }
        if (rxvm_try_cow_share_string_payload(dest, source)) {
            clear_vm_private_flags(dest);
            return 0;
        }
    }

    if (dest == source) {
        rxvm_string_ensure_writable(dest);
        memmove(rxvm_mutable_str_ptr(dest),
                rxvm_mutable_str_ptr(dest) + byte_pos, byte_length);
        rxvm_mutable_str_ptr(dest)[byte_length] = '\0';
        string_set_ascii_length(dest, byte_length);
        clear_vm_private_flags(dest);
        return 0;
    }

    if (!dest) return -1;
    if (byte_length <= RXVM_SSO_MAX_LEN &&
        (dest->kind != RXVM_VAL_STR || !dest->u.str || RXVM_VALUE_STRING_IS_COW(dest))) {
        prep_string_buffer_metric(dest, (rxvm_string_metric)byte_length);
        memcpy(rxvm_mutable_str_ptr(dest), src_ptr + byte_pos, byte_length);
        rxvm_mutable_str_ptr(dest)[byte_length] = '\0';
        string_set_ascii_length(dest, byte_length);
    } else if (dest->kind != RXVM_VAL_STR || !dest->u.str ||
               RXVM_VALUE_STRING_IS_COW(dest) ||
               byte_length + 1u > dest->u.str->capacity) {
        size_t new_cap = buffer_size(byte_length + 1u);
        rxvm_str_box *new_box = rxvm_alloc_str_box(new_cap);
        if (!new_box) return -1;
        memcpy(rxvm_str_box_data(new_box), src_ptr + byte_pos, byte_length);
        rxvm_install_str_box(dest, new_box, (rxvm_string_metric)byte_length);
    } else {
        memcpy(rxvm_mutable_str_ptr(dest), src_ptr + byte_pos, byte_length);
        rxvm_mutable_str_ptr(dest)[byte_length] = '\0';
        string_set_ascii_length(dest, byte_length);
    }
    clear_vm_private_flags(dest);
    return 0;
}

RX_MOSTLYINLINE void string_truncate_chars(value *v, size_t char_count) {
    size_t new_length = MIN(char_count, rxvm_str_len(v));
    rxvm_string_ensure_writable(v);
    string_set_ascii_length(v, new_length);
    rxvm_mutable_str_ptr(v)[new_length] = '\0';
    clear_vm_private_flags(v);
}
#endif

RX_INLINE int string_cmp(const char *value1, size_t length1,
                         const char *value2, size_t length2) {
    int ret = 0;
    size_t min_len = MIN(length1, length2);
    if (min_len) ret = memcmp(value1, value2, min_len);
    if (!ret) {
        if (length1 > length2) ret = 1;
        else if (length1 < length2) ret = -1;
    }
    return ret > 0 ? 1 : (ret < 0 ? -1 : 0);
}

RX_INLINE int string_eq(const char *value1, size_t length1,
                        const char *value2, size_t length2) {
    if (length1 != length2) return 0;
    return length1 == 0 || memcmp(value1, value2, length1) == 0;
}

RX_INLINE int string_cmp_value(const value *v1, const value *v2) {
    return string_cmp(rxvm_str_ptr(v1), rxvm_str_len(v1),
                      rxvm_str_ptr(v2), rxvm_str_len(v2));
}

RX_INLINE int string_eq_value(const value *v1, const value *v2) {
    return string_eq(rxvm_str_ptr(v1), rxvm_str_len(v1),
                     rxvm_str_ptr(v2), rxvm_str_len(v2));
}

RX_INLINE int string_cmp_const(const value *v1, const string_constant *v2) {
    return string_cmp(rxvm_str_ptr(v1), rxvm_str_len(v1),
                      v2->string, v2->string_len);
}

RX_INLINE int string_eq_const(const value *v1, const string_constant *v2) {
    return string_eq(rxvm_str_ptr(v1), rxvm_str_len(v1),
                     v2->string, v2->string_len);
}

RX_MOSTLYINLINE void string_append(value *v1, value *v2) {
    size_t start = rxvm_str_len(v1);
    size_t append_length = rxvm_str_len(v2);
    rxvm_string_metric result_length = rxvm_value_string_size_add_or_fail(
            start, append_length);
#ifndef NUTF8
    size_t append_chars = rxvm_str_chars(v2);
    rxvm_string_metric result_chars =
            rxvm_str_chars(v1) + (rxvm_string_metric)append_chars;
    int left_known = has_utf8_valid_count_or_empty(v1);
    int right_known = has_utf8_valid_count_or_empty(v2);
#endif

    if (v1 == v2) {
        extend_string_buffer_metric(v1, result_length);
        if (append_length) {
            char *p = rxvm_mutable_str_ptr(v1);
            memcpy(p + start, p, append_length);
            p[result_length] = '\0';
        }
    } else {
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(v1), 0)) {
            rxvm_detach_owned_container_slow(v1, &retired, 1);
            had_retired = 1;
        }
        extend_string_buffer_metric(v1, result_length);
        if (append_length) {
            memcpy(rxvm_mutable_str_ptr(v1) + start, rxvm_str_ptr(v2), append_length);
            rxvm_mutable_str_ptr(v1)[result_length] = '\0';
        }
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
    }
    string_cache_reset(v1);
#ifndef NUTF8
    rxvm_value_set_string_chars_known(v1, result_chars);
    set_utf8_known_concat_flags(v1, left_known, right_known);
#else
    clear_vm_private_flags(v1);
#endif
}

RX_MOSTLYINLINE void string_append_chars(value *v1, const char *chars_ptr, size_t length) {
    size_t start = rxvm_str_len(v1);
    rxvm_string_metric result_length =
            rxvm_value_string_size_add_or_fail(start, length);
#ifndef NUTF8
    rxvm_string_metric old_chars = rxvm_str_chars(v1);
    int had_valid = has_utf8_valid_count_or_empty(v1);
#endif

    extend_string_buffer_metric(v1, result_length);
    if (length && chars_ptr) {
        memcpy(rxvm_mutable_str_ptr(v1) + start, chars_ptr, length);
    }
    rxvm_mutable_str_ptr(v1)[result_length] = '\0';

    string_cache_reset(v1);
#ifndef NUTF8
    {
        size_t chars = 0;
        if (!utf8nvalid_count(rxvm_mutable_str_ptr(v1) + start, length, &chars)) {
            rxvm_value_set_string_chars_known(
                    v1, old_chars + (rxvm_string_metric)chars);
            if (had_valid) {
                if (rxvm_str_chars(v1) == rxvm_str_len(v1))
                    mark_ascii_string_valid_count(v1);
                else mark_utf8_valid_count(v1);
            } else {
                clear_vm_private_flags(v1);
            }
        } else {
            rxvm_value_set_string_chars_known(
                    v1, old_chars + (rxvm_string_metric)
                            utf8nlen(rxvm_mutable_str_ptr(v1) + start, length));
            clear_vm_private_flags(v1);
        }
    }
#else
    clear_vm_private_flags(v1);
#endif
}

RX_MOSTLYINLINE void string_sappend(value *v1, value *v2) {
    size_t start = rxvm_str_len(v1);
    size_t append_length = rxvm_str_len(v2);
    rxvm_string_metric result_length = rxvm_value_string_size_add_or_fail(
            rxvm_value_string_size_add_or_fail(start, append_length), 1u);
#ifndef NUTF8
    size_t append_chars = rxvm_str_chars(v2);
    rxvm_string_metric result_chars = rxvm_str_chars(v1) +
            (rxvm_string_metric)append_chars + 1u;
    int left_known = has_utf8_valid_count_or_empty(v1);
    int right_known = has_utf8_valid_count_or_empty(v2);
#endif

    if (v1 == v2) {
        extend_string_buffer_metric(v1, result_length);
        {
            char *p = rxvm_mutable_str_ptr(v1);
            p[start] = ' ';
            if (append_length) memcpy(p + start + 1u, p, append_length);
            p[result_length] = '\0';
        }
    } else {
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(v1), 0)) {
            rxvm_detach_owned_container_slow(v1, &retired, 1);
            had_retired = 1;
        }
        extend_string_buffer_metric(v1, result_length);
        {
            char *p = rxvm_mutable_str_ptr(v1);
            p[start] = ' ';
            if (append_length) memcpy(p + start + 1u, rxvm_str_ptr(v2), append_length);
            p[result_length] = '\0';
        }
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
    }
    string_cache_reset(v1);
#ifndef NUTF8
    rxvm_value_set_string_chars_known(v1, result_chars);
    set_utf8_known_concat_flags(v1, left_known, right_known);
#else
    clear_vm_private_flags(v1);
#endif
}

RX_MOSTLYINLINE void string_concat(value *v1, value *v2, value *v3) {
    rxvm_string_metric len2;
    rxvm_string_metric len3;
    rxvm_string_metric len;
#ifndef NUTF8
    rxvm_string_metric result_chars;
    int left_known;
    int right_known;
#endif
    if (v1 == v2) {
        if (__builtin_expect(rxvm_val_has_diag(v1), 0)) {
            rxvm_value_clear_diag_attachment(v1);
        }
        string_append(v1, v3);
        return;
    }
    len2 = rxvm_str_len(v2);
    len3 = rxvm_str_len(v3);
    len = rxvm_value_string_size_add_or_fail(len2, len3);
#ifndef NUTF8
    result_chars = (rxvm_string_metric)(rxvm_str_chars(v2) + rxvm_str_chars(v3));
    left_known = has_utf8_valid_count_or_empty(v2);
    right_known = has_utf8_valid_count_or_empty(v3);
#endif
    if (v1 == v3) {
        if (len <= RXVM_SSO_MAX_LEN &&
            (v1->kind != RXVM_VAL_STR || RXVM_VALUE_STRING_IS_COW(v1))) {
            char tmp[RXVM_SSO_MAX_LEN + 1u];
            if (len2) memcpy(tmp, rxvm_str_ptr(v2), len2);
            if (len3) memcpy(tmp + len2, rxvm_str_ptr(v3), len3);
            tmp[len] = '\0';
            prep_string_buffer_metric(v1, len);
            memcpy(rxvm_mutable_str_ptr(v1), tmp, (size_t)len + 1u);
            string_cache_reset(v1);
#ifndef NUTF8
            rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        } else {
            rxvm_str_box *box = rxvm_alloc_str_box(buffer_size(len));
            if (!box) RX_PANIC_OOM("concat string buffer", buffer_size(len), "string");
            if (len2) memcpy(rxvm_str_box_data(box), rxvm_str_ptr(v2), len2);
            if (len3) memcpy(rxvm_str_box_data(box) + len2, rxvm_str_ptr(v3), len3);
#ifdef NUTF8
            rxvm_install_str_box(v1, box, len);
#else
            rxvm_install_str_box(v1, box, len, result_chars);
#endif
        }
    } else {
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(v1), 0)) {
            rxvm_detach_owned_container_slow(v1, &retired, 1);
            had_retired = 1;
        }
        prep_string_buffer_metric(v1, len);
        if (len2) memcpy(rxvm_mutable_str_ptr(v1), rxvm_str_ptr(v2), len2);
        if (len3) memcpy(rxvm_mutable_str_ptr(v1) + len2, rxvm_str_ptr(v3), len3);
        rxvm_mutable_str_ptr(v1)[len] = '\0';
        string_cache_reset(v1);
#ifndef NUTF8
        rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
    }
#ifndef NUTF8
    set_utf8_known_concat_flags(v1, left_known, right_known);
#else
    clear_vm_private_flags(v1);
#endif
}

RX_MOSTLYINLINE void string_sconcat(value *v1, value *v2, value *v3) {
    rxvm_string_metric len2;
    rxvm_string_metric len3;
    rxvm_string_metric len;
#ifndef NUTF8
    rxvm_string_metric result_chars;
    int left_known;
    int right_known;
#endif
    if (v1 == v2) {
        if (__builtin_expect(rxvm_val_has_diag(v1), 0)) {
            rxvm_value_clear_diag_attachment(v1);
        }
        string_sappend(v1, v3);
        return;
    }
    len2 = rxvm_str_len(v2);
    len3 = rxvm_str_len(v3);
    len = rxvm_value_string_size_add_or_fail(
            rxvm_value_string_size_add_or_fail(len2, len3), 1u);
#ifndef NUTF8
    result_chars = (rxvm_string_metric)(rxvm_str_chars(v2) + rxvm_str_chars(v3) + 1u);
    left_known = has_utf8_valid_count_or_empty(v2);
    right_known = has_utf8_valid_count_or_empty(v3);
#endif
    if (v1 == v3) {
        if (len <= RXVM_SSO_MAX_LEN &&
            (v1->kind != RXVM_VAL_STR || RXVM_VALUE_STRING_IS_COW(v1))) {
            char tmp[RXVM_SSO_MAX_LEN + 1u];
            if (len2) memcpy(tmp, rxvm_str_ptr(v2), len2);
            tmp[len2] = ' ';
            if (len3) memcpy(tmp + len2 + 1u, rxvm_str_ptr(v3), len3);
            tmp[len] = '\0';
            prep_string_buffer_metric(v1, len);
            memcpy(rxvm_mutable_str_ptr(v1), tmp, (size_t)len + 1u);
            string_cache_reset(v1);
#ifndef NUTF8
            rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        } else {
            rxvm_str_box *box = rxvm_alloc_str_box(buffer_size(len));
            char *dst;
            if (!box) RX_PANIC_OOM("sconcat string buffer", buffer_size(len), "string");
            dst = rxvm_str_box_data(box);
            if (len2) memcpy(dst, rxvm_str_ptr(v2), len2);
            dst[len2] = ' ';
            if (len3) memcpy(dst + len2 + 1u, rxvm_str_ptr(v3), len3);
#ifdef NUTF8
            rxvm_install_str_box(v1, box, len);
#else
            rxvm_install_str_box(v1, box, len, result_chars);
#endif
        }
    } else {
        char *dst;
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(v1), 0)) {
            rxvm_detach_owned_container_slow(v1, &retired, 1);
            had_retired = 1;
        }
        prep_string_buffer_metric(v1, len);
        dst = rxvm_mutable_str_ptr(v1);
        if (len2) memcpy(dst, rxvm_str_ptr(v2), len2);
        dst[len2] = ' ';
        if (len3) memcpy(dst + len2 + 1u, rxvm_str_ptr(v3), len3);
        dst[len] = '\0';
        string_cache_reset(v1);
#ifndef NUTF8
        rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
    }
#ifndef NUTF8
    set_utf8_known_concat_flags(v1, left_known, right_known);
#else
    clear_vm_private_flags(v1);
#endif
}

RX_MOSTLYINLINE void string_concat_var_const(value *v1, value *v2, string_constant *v3) {
    rxvm_string_metric len2 = rxvm_str_len(v2);
    rxvm_string_metric len = rxvm_value_string_size_add_or_fail(len2, v3->string_len);
#ifndef NUTF8
    rxvm_string_metric result_chars =
            (rxvm_string_metric)(rxvm_str_chars(v2) + v3->string_chars);
    int left_known = has_utf8_valid_count_or_empty(v2);
#endif
    if (v1 == v2) {
        char *dst;
        if (__builtin_expect(rxvm_val_has_diag(v1), 0)) {
            rxvm_value_clear_diag_attachment(v1);
        }
        extend_string_buffer_metric(v1, len);
        dst = rxvm_mutable_str_ptr(v1);
        if (v3->string_len) memcpy(dst + len2, v3->string, v3->string_len);
        dst[len] = '\0';
        string_cache_reset(v1);
#ifndef NUTF8
        rxvm_value_set_string_chars_known(v1, result_chars);
#endif
    } else {
        char *dst;
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(v1), 0)) {
            rxvm_detach_owned_container_slow(v1, &retired, 1);
            had_retired = 1;
        }
        prep_string_buffer_metric(v1, len);
        dst = rxvm_mutable_str_ptr(v1);
        if (len2) memcpy(dst, rxvm_str_ptr(v2), len2);
        if (v3->string_len) memcpy(dst + len2, v3->string, v3->string_len);
        dst[len] = '\0';
        string_cache_reset(v1);
#ifndef NUTF8
        rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
    }
#ifndef NUTF8
    set_utf8_known_concat_flags(v1, left_known, 1);
#else
    clear_vm_private_flags(v1);
#endif
}

RX_MOSTLYINLINE void string_sconcat_var_const(value *v1, value *v2, string_constant *v3) {
    rxvm_string_metric len2 = rxvm_str_len(v2);
    rxvm_string_metric len = rxvm_value_string_size_add_or_fail(
            rxvm_value_string_size_add_or_fail(len2, v3->string_len), 1u);
#ifndef NUTF8
    rxvm_string_metric result_chars =
            (rxvm_string_metric)(rxvm_str_chars(v2) + v3->string_chars + 1u);
    int left_known = has_utf8_valid_count_or_empty(v2);
#endif
    if (v1 == v2) {
        char *dst;
        if (__builtin_expect(rxvm_val_has_diag(v1), 0)) {
            rxvm_value_clear_diag_attachment(v1);
        }
        extend_string_buffer_metric(v1, len);
        dst = rxvm_mutable_str_ptr(v1);
        dst[len2] = ' ';
        if (v3->string_len) memcpy(dst + len2 + 1u, v3->string, v3->string_len);
        dst[len] = '\0';
        string_cache_reset(v1);
#ifndef NUTF8
        rxvm_value_set_string_chars_known(v1, result_chars);
#endif
    } else {
        char *dst;
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(v1), 0)) {
            rxvm_detach_owned_container_slow(v1, &retired, 1);
            had_retired = 1;
        }
        prep_string_buffer_metric(v1, len);
        dst = rxvm_mutable_str_ptr(v1);
        if (len2) memcpy(dst, rxvm_str_ptr(v2), len2);
        dst[len2] = ' ';
        if (v3->string_len) memcpy(dst + len2 + 1u, v3->string, v3->string_len);
        dst[len] = '\0';
        string_cache_reset(v1);
#ifndef NUTF8
        rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
    }
#ifndef NUTF8
    set_utf8_known_concat_flags(v1, left_known, 1);
#else
    clear_vm_private_flags(v1);
#endif
}

RX_MOSTLYINLINE void string_concat_const_var(value *v1, string_constant *v2, value *v3) {
    rxvm_string_metric len3 = rxvm_str_len(v3);
    rxvm_string_metric len = rxvm_value_string_size_add_or_fail(v2->string_len, len3);
#ifndef NUTF8
    rxvm_string_metric result_chars =
            (rxvm_string_metric)(v2->string_chars + rxvm_str_chars(v3));
    int right_known = has_utf8_valid_count_or_empty(v3);
#endif
    if (v1 == v3) {
        if (len <= RXVM_SSO_MAX_LEN &&
            (v1->kind != RXVM_VAL_STR || RXVM_VALUE_STRING_IS_COW(v1))) {
            char tmp[RXVM_SSO_MAX_LEN + 1u];
            if (v2->string_len) memcpy(tmp, v2->string, v2->string_len);
            if (len3) memcpy(tmp + v2->string_len, rxvm_str_ptr(v3), len3);
            tmp[len] = '\0';
            prep_string_buffer_metric(v1, len);
            memcpy(rxvm_mutable_str_ptr(v1), tmp, (size_t)len + 1u);
            string_cache_reset(v1);
#ifndef NUTF8
            rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        } else {
            rxvm_str_box *box = rxvm_alloc_str_box(buffer_size(len));
            char *dst;
            if (!box) RX_PANIC_OOM("concat_const_var string buffer", buffer_size(len), "string");
            dst = rxvm_str_box_data(box);
            if (v2->string_len) memcpy(dst, v2->string, v2->string_len);
            if (len3) memcpy(dst + v2->string_len, rxvm_str_ptr(v3), len3);
#ifdef NUTF8
            rxvm_install_str_box(v1, box, len);
#else
            rxvm_install_str_box(v1, box, len, result_chars);
#endif
        }
    } else {
        char *dst;
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(v1), 0)) {
            rxvm_detach_owned_container_slow(v1, &retired, 1);
            had_retired = 1;
        }
        prep_string_buffer_metric(v1, len);
        dst = rxvm_mutable_str_ptr(v1);
        if (v2->string_len) memcpy(dst, v2->string, v2->string_len);
        if (len3) memcpy(dst + v2->string_len, rxvm_str_ptr(v3), len3);
        dst[len] = '\0';
        string_cache_reset(v1);
#ifndef NUTF8
        rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
    }
#ifndef NUTF8
    set_utf8_known_concat_flags(v1, 1, right_known);
#else
    clear_vm_private_flags(v1);
#endif
}

RX_MOSTLYINLINE void string_sconcat_const_var(value *v1, string_constant *v2, value *v3) {
    rxvm_string_metric len3 = rxvm_str_len(v3);
    rxvm_string_metric len = rxvm_value_string_size_add_or_fail(
            rxvm_value_string_size_add_or_fail(v2->string_len, len3), 1u);
#ifndef NUTF8
    rxvm_string_metric result_chars =
            (rxvm_string_metric)(v2->string_chars + rxvm_str_chars(v3) + 1u);
    int right_known = has_utf8_valid_count_or_empty(v3);
#endif
    if (v1 == v3) {
        if (len <= RXVM_SSO_MAX_LEN &&
            (v1->kind != RXVM_VAL_STR || RXVM_VALUE_STRING_IS_COW(v1))) {
            char tmp[RXVM_SSO_MAX_LEN + 1u];
            if (v2->string_len) memcpy(tmp, v2->string, v2->string_len);
            tmp[v2->string_len] = ' ';
            if (len3) memcpy(tmp + v2->string_len + 1u, rxvm_str_ptr(v3), len3);
            tmp[len] = '\0';
            prep_string_buffer_metric(v1, len);
            memcpy(rxvm_mutable_str_ptr(v1), tmp, (size_t)len + 1u);
            string_cache_reset(v1);
#ifndef NUTF8
            rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        } else {
            rxvm_str_box *box = rxvm_alloc_str_box(buffer_size(len));
            char *dst;
            if (!box) RX_PANIC_OOM("sconcat_const_var string buffer", buffer_size(len), "string");
            dst = rxvm_str_box_data(box);
            if (v2->string_len) memcpy(dst, v2->string, v2->string_len);
            dst[v2->string_len] = ' ';
            if (len3) memcpy(dst + v2->string_len + 1u, rxvm_str_ptr(v3), len3);
#ifdef NUTF8
            rxvm_install_str_box(v1, box, len);
#else
            rxvm_install_str_box(v1, box, len, result_chars);
#endif
        }
    } else {
        char *dst;
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(v1), 0)) {
            rxvm_detach_owned_container_slow(v1, &retired, 1);
            had_retired = 1;
        }
        prep_string_buffer_metric(v1, len);
        dst = rxvm_mutable_str_ptr(v1);
        if (v2->string_len) memcpy(dst, v2->string, v2->string_len);
        dst[v2->string_len] = ' ';
        if (len3) memcpy(dst + v2->string_len + 1u, rxvm_str_ptr(v3), len3);
        dst[len] = '\0';
        string_cache_reset(v1);
#ifndef NUTF8
        rxvm_value_set_string_chars_known(v1, result_chars);
#endif
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
    }
#ifndef NUTF8
    set_utf8_known_concat_flags(v1, 1, right_known);
#else
    clear_vm_private_flags(v1);
#endif
}

#ifndef NUTF8
/* Seek the VM-private UTF-8 cache (heap rxvm_str_box or TLS MRU for CSTR/COW). */
RX_INLINE void string_box_step_forward(rxvm_str_box *box) {
    size_t step, remaining;
    const char *ptr = rxvm_str_box_data_const(box);
    if (box->cache_byte_pos >= box->byte_len) {
        box->cache_byte_pos = box->byte_len;
        return;
    }
    step = utf8codepointcalcsize(ptr + box->cache_byte_pos);
    remaining = box->byte_len - box->cache_byte_pos;
    if (step > remaining) step = remaining;
    box->cache_byte_pos += (rxvm_string_metric)step;
}

RX_INLINE void string_box_step_backward(rxvm_str_box *box) {
    size_t step;
    const char *ptr = rxvm_str_box_data_const(box);
    if (box->cache_byte_pos == 0u) return;
    step = utf8rcodepointcalcsize(ptr + box->cache_byte_pos);
    if (step > box->cache_byte_pos) step = box->cache_byte_pos;
    box->cache_byte_pos -= (rxvm_string_metric)step;
}

RX_MOSTLYINLINE void string_cache_seek_char(value *v, size_t char_pos) {
    rxvm_str_box *box;
    size_t current_char_pos;
    size_t cost_from_current;
    int seek_forward;

    if (!v) return;
    if (v->kind == RXVM_VAL_SSO) {
        uint8_t clen = v->u.sso.char_len;
        uint8_t blen = v->u.sso.byte_len;
        if (char_pos >= clen) {
            v->u.sso.cache_byte_pos = clen ? blen : 0u;
            v->u.sso.cache_char_pos = clen;
            return;
        }
        if (blen == clen) {
            v->u.sso.cache_byte_pos = (uint8_t)char_pos;
            v->u.sso.cache_char_pos = (uint8_t)char_pos;
            return;
        }
        {
            uint8_t bpos = 0u;
            uint8_t cpos = 0u;
            while (cpos < (uint8_t)char_pos && bpos < blen) {
                size_t step = utf8codepointcalcsize(v->u.sso.data + bpos);
                if (step > (size_t)(blen - bpos)) step = (size_t)(blen - bpos);
                bpos = (uint8_t)(bpos + step);
                cpos++;
            }
            v->u.sso.cache_byte_pos = bpos;
            v->u.sso.cache_char_pos = cpos;
        }
        return;
    }
    if (v->kind == RXVM_VAL_CSTR) {
#if UINTPTR_MAX == UINT64_MAX
        rxvm_string_metric bpos = v->u.cstr.cache_byte_pos;
        rxvm_string_metric cpos = v->u.cstr.cache_char_pos;
        rxvm_string_metric blen = v->u.cstr.byte_len;
        rxvm_string_metric clen = v->u.cstr.char_len;
        const char *ptr = v->u.cstr.ptr ? v->u.cstr.ptr : "";
        if (char_pos >= (size_t)clen) {
            v->u.cstr.cache_byte_pos = clen ? blen : 0u;
            v->u.cstr.cache_char_pos = clen ? clen : 0u;
            return;
        }
        if (blen == clen) {
            v->u.cstr.cache_byte_pos = (rxvm_string_metric)char_pos;
            v->u.cstr.cache_char_pos = (rxvm_string_metric)char_pos;
            return;
        }
        if (char_pos < (size_t)cpos) { bpos = 0u; cpos = 0u; }
        while ((size_t)cpos < char_pos && bpos < blen) {
            size_t step = utf8codepointcalcsize(ptr + bpos);
            if (step > (size_t)(blen - bpos)) step = (size_t)(blen - bpos);
            bpos += (rxvm_string_metric)step;
            cpos++;
        }
        v->u.cstr.cache_byte_pos = bpos;
        v->u.cstr.cache_char_pos = cpos;
        return;
#endif
    }
    if (v->kind != RXVM_VAL_STR || !v->u.str || rxvm_val_is_cow_shared(v)) {
        rxvm_cstr_cache_seek(v, rxvm_str_ptr(v), rxvm_str_len(v),
                             rxvm_str_chars(v), char_pos, 0, 0);
        return;
    }

    box = v->u.str;
    assert(box->cache_char_pos <= box->char_len);

    if (char_pos >= box->char_len) {
        if (box->char_len == 0u) {
            box->cache_byte_pos = 0u;
            box->cache_char_pos = 0u;
        } else {
            box->cache_byte_pos = box->byte_len;
            box->cache_char_pos = box->char_len;
        }
        return;
    }

    /* O(1) instant arithmetic when string is ASCII! */
    if (box->byte_len == box->char_len) {
        box->cache_byte_pos = (rxvm_string_metric)char_pos;
        box->cache_char_pos = (rxvm_string_metric)char_pos;
        return;
    }

    current_char_pos = box->cache_char_pos;
    if (char_pos == current_char_pos) return;
    seek_forward = char_pos > current_char_pos;
    cost_from_current = seek_forward ?
            char_pos - current_char_pos : current_char_pos - char_pos;

    if (cost_from_current == 1u) {
        if (seek_forward) {
            string_box_step_forward(box);
            box->cache_char_pos++;
        } else {
            string_box_step_backward(box);
            box->cache_char_pos--;
        }
        return;
    }

    {
        size_t cost_from_start = char_pos;
        size_t cost_from_end = box->char_len - char_pos;

        if (cost_from_start <= cost_from_current && cost_from_start <= cost_from_end) {
            box->cache_byte_pos = 0u;
            box->cache_char_pos = 0u;
            while (box->cache_char_pos < char_pos) {
                string_box_step_forward(box);
                box->cache_char_pos++;
            }
        } else if (cost_from_end < cost_from_current) {
            box->cache_char_pos = box->char_len;
            box->cache_byte_pos = box->byte_len;
            while (box->cache_char_pos > char_pos) {
                string_box_step_backward(box);
                box->cache_char_pos--;
            }
        } else if (seek_forward) {
            while (box->cache_char_pos < char_pos) {
                string_box_step_forward(box);
                box->cache_char_pos++;
            }
        } else {
            while (box->cache_char_pos > char_pos) {
                string_box_step_backward(box);
                box->cache_char_pos--;
            }
        }
    }
}

RXVM_VARS_COLD_NOINLINE size_t string_seek_char_byte_pos_slow(value *v, size_t char_pos) {
    if (!v) return 0u;
    if (v->kind == RXVM_VAL_SSO) {
        string_cache_seek_char(v, char_pos);
        return v->u.sso.cache_byte_pos;
    }
#if UINTPTR_MAX == UINT64_MAX
    if (v->kind == RXVM_VAL_CSTR) {
        string_cache_seek_char(v, char_pos);
        return v->u.cstr.cache_byte_pos;
    }
#endif
    if (v->kind == RXVM_VAL_STR && v->u.str && !rxvm_val_is_cow_shared(v)) {
        string_cache_seek_char(v, char_pos);
        return v->u.str->cache_byte_pos;
    }
    {
        rxvm_string_metric bpos = 0u;
        rxvm_cstr_cache_seek(v, rxvm_str_ptr(v), rxvm_str_len(v),
                             rxvm_str_chars(v), char_pos, &bpos, 0);
        return bpos;
    }
}

RX_INLINE size_t string_seek_char_byte_pos(value *v, size_t char_pos) {
    size_t blen = rxvm_str_len(v);
    size_t clen = rxvm_str_chars(v);
    if (__builtin_expect(blen == clen, 1)) {
        return char_pos < blen ? char_pos : blen;
    }
    return string_seek_char_byte_pos_slow(v, char_pos);
}

RX_INLINE int string_get_codepoint_at(value *v, size_t char_pos) {
    size_t blen = rxvm_str_len(v);
    size_t clen = rxvm_str_chars(v);
    const char *ptr = rxvm_str_ptr(v);
    if (__builtin_expect(blen == clen, 1)) {
        return char_pos < blen ? (int)(unsigned char)ptr[char_pos] : 0;
    }
    {
        int cp = 0;
        size_t bpos = string_seek_char_byte_pos_slow(v, char_pos);
        utf8codepoint(ptr + bpos, &cp);
        return cp;
    }
}
#endif

RX_MOSTLYINLINE void string_concat_char(value *v1, value *v2) {
    rxinteger cp = rxvm_get_int(v2);
    int char_size;
    char *insert_at;
    size_t insert_offset = rxvm_str_len(v1);
    rxvm_string_metric result_length;
#ifndef NUTF8
    rxvm_string_metric old_chars = rxvm_str_chars(v1);
    int was_valid = has_utf8_valid_count_or_empty(v1);
    int scalar_valid = is_valid_unicode_scalar(cp);
#endif

#ifdef NUTF8
    char_size = 1;
#else
    char_size = utf8codepointsize(cp);
#endif

    result_length = rxvm_value_string_size_add_or_fail(
            insert_offset, (size_t)char_size);
    extend_string_buffer_metric(v1, result_length);
    insert_at = rxvm_mutable_str_ptr(v1) + insert_offset;
    string_cache_reset(v1);

#ifdef NUTF8
    *insert_at = (char)(unsigned char)cp;
    insert_at[1] = '\0';
    clear_vm_private_flags(v1);
#else
    rxvm_value_set_string_chars_known(v1, old_chars + 1u);
    utf8catcodepoint(insert_at, cp, char_size);
    rxvm_mutable_str_ptr(v1)[result_length] = '\0';
    set_utf8_known_concat_flags(v1, was_valid, scalar_valid);
#endif
}

/* ****************************************************************************/
/* Functions to support operators for both the interpreter and the optimizer  */
/* ****************************************************************************/

RX_MOSTLYINLINE void int_to_string(numeric_context *cnt, value *temp, value *v) {
    char buf[24];
    char *p = buf + sizeof(buf);
    rxinteger val = rxvm_get_int(v);
    uint64_t uval = val < 0 ? (uint64_t)(-(val + 1)) + 1u : (uint64_t)val;
    size_t digit_count;

    if (__builtin_expect(v->kind == RXVM_VAL_INT64 &&
                         (v->val_flags & RXVM_VAL_FLAG_MEMO_STR) != 0u &&
                         cnt->digits >= DIGITS_STRIKE_POINT &&
                         v->u.sso.cache_byte_pos == 0xFFu, 1)) {
        v->u.sso.cache_byte_pos = 0u;
        v->u.sso.cache_char_pos = 0u;
        v->kind = RXVM_VAL_SSO;
        v->val_flags = (uint8_t)((v->val_flags & (RXVM_VAL_FLAG_PERSISTENT_MASK |
                                                   RXVM_VAL_FLAG_TYPED_NON_OBJ |
                                                   RXVM_VAL_FLAG_HAS_DIAG)) |
                                 RXVM_VAL_FLAG_MEMO_INT);
        v->status.all_type_flags &= ~(RXFLAG_VM_PRIVATE_MASK | RXFLAG_LANG_NORMAL_FORM_MASK);
#ifndef NUTF8
        mark_utf8_valid_count(v);
        mark_string_normalization_certificates(v, RXFLAG_LANG_NORMAL_FORM_MASK);
#endif
        return;
    }

    do {
        *--p = (char)('0' + (uval % 10u));
        uval /= 10u;
    } while (uval != 0u);
    digit_count = (size_t)((buf + sizeof(buf)) - p);

    if (cnt->digits >= DIGITS_STRIKE_POINT ||
        (cnt->digits > 0 && (size_t)cnt->digits >= digit_count)) {
        size_t total_len = digit_count + (val < 0 ? 1u : 0u);
        if (val < 0) *--p = '-';
        prep_string_buffer_metric(v, (rxvm_string_metric)total_len);
        memcpy(rxvm_mutable_str_ptr(v), p, total_len);
        rxvm_mutable_str_ptr(v)[total_len] = '\0';
        rxvm_value_set_string_length_known(v, (rxvm_string_metric)total_len);
        if (v->kind == RXVM_VAL_SSO) {
            v->u.sso.memo_int = val;
            v->val_flags |= RXVM_VAL_FLAG_MEMO_INT;
        }
        string_cache_reset(v);
#ifndef NUTF8
        mark_ascii_string_valid_count(v);
#endif
        return;
    }

    {
        value exp_holder = {{0}, RXVM_VAL_INT64, 0u, 0, {0}};
        extract_integer_decimal(cnt, temp, &exp_holder, val);
        RexxDecimalFormat(cnt, temp, &exp_holder, v);
    }
}

/* Frontier lazy memoized ITOS: reads (and populates) formatted ASCII digits right
 * inside src's unused 64B cache-line bytes, installing an inline SSO + MEMO_INT on dst. */
RX_MOSTLYINLINE void rxvm_itos_reg(numeric_context *cnt, value *temp, value *dst, value *src) {
    if (__builtin_expect(src->kind == RXVM_VAL_INT64 &&
                         !rxvm_val_has_diag(src) &&
                         cnt->digits >= DIGITS_STRIKE_POINT, 1)) {
        if ((src->val_flags & RXVM_VAL_FLAG_MEMO_STR) != 0u &&
            src->u.sso.cache_byte_pos == 0xFFu) {
            if (dst != src) {
                if (!rxvm_val_is_fast_overwrite_clean(dst)) {
                    clear_value_contents(dst);
                }
                dst->u.sso = src->u.sso;
            }
            dst->u.sso.cache_byte_pos = 0u;
            dst->u.sso.cache_char_pos = 0u;
            dst->kind = RXVM_VAL_SSO;
            dst->val_flags = (uint8_t)((dst->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK) |
                                       RXVM_VAL_FLAG_MEMO_INT);
            dst->meta_i16 = 0;
#ifndef NUTF8
            dst->status.all_type_flags = RXFLAG_VM_UTF8_MASK | RXFLAG_LANG_NORMAL_FORM_MASK;
#else
            dst->status.all_type_flags = 0u;
#endif
            return;
        }
        {
            char buf[24];
            char *p = buf + sizeof(buf);
            rxinteger val = src->u.int_value;
            uint64_t uval = val < 0 ? (uint64_t)(-(val + 1)) + 1u : (uint64_t)val;
            size_t digit_count;
            size_t total_len;
            do {
                *--p = (char)('0' + (uval % 10u));
                uval /= 10u;
            } while (uval != 0u);
            digit_count = (size_t)((buf + sizeof(buf)) - p);
            total_len = digit_count + (val < 0 ? 1u : 0u);
            if (val < 0) *--p = '-';

            /* Memoize formatted ASCII onto src (if dst != src) in unused cache-line bytes! */
            if (dst != src) {
                src->u.sso.byte_len = (uint8_t)total_len;
                src->u.sso.char_len = (uint8_t)total_len;
                src->u.sso.cache_byte_pos = 0xFFu;
                src->u.sso.cache_char_pos = 0u;
                memcpy(src->u.sso.data, p, total_len);
                src->u.sso.data[total_len] = '\0';
                src->val_flags |= RXVM_VAL_FLAG_MEMO_STR;

                if (!rxvm_val_is_fast_overwrite_clean(dst)) {
                    clear_value_contents(dst);
                }
            }
            dst->kind = RXVM_VAL_SSO;
            dst->val_flags = (uint8_t)((dst->val_flags & RXVM_VAL_FLAG_PERSISTENT_MASK) |
                                       RXVM_VAL_FLAG_MEMO_INT);
            dst->meta_i16 = 0;
            dst->u.sso.memo_int = val;
            dst->u.sso.byte_len = (uint8_t)total_len;
            dst->u.sso.char_len = (uint8_t)total_len;
            dst->u.sso.cache_byte_pos = 0u;
            dst->u.sso.cache_char_pos = 0u;
            memcpy(dst->u.sso.data, p, total_len);
            dst->u.sso.data[total_len] = '\0';
#ifndef NUTF8
            dst->status.all_type_flags = RXFLAG_VM_UTF8_MASK | RXFLAG_LANG_NORMAL_FORM_MASK;
#else
            dst->status.all_type_flags = 0u;
#endif
            return;
        }
    }
    {
        rxinteger iv = rxvm_get_int(src);
        if (dst != src && !rxvm_val_is_fast_overwrite_clean(dst)) {
            clear_value_contents(dst);
        }
        set_int(dst, iv);
        int_to_string(cnt, temp, dst);
    }
}

RX_MOSTLYINLINE void float_to_string(numeric_context *cnt, value *temp, value *v) {
    double fval = rxvm_get_float(v);
    value exp_holder = {{0}, RXVM_VAL_INT64, 0u, 0, {0}};
    extract_double_decimal(cnt, temp, &exp_holder, fval);
    RexxDecimalFormat(cnt, temp, &exp_holder, v);
}

RX_INLINE void int_from_float(value *v) {
    double fval = rxvm_get_float(v);
    rxinteger ival = (rxinteger)floor(fval);
    if (fval - (double)ival > 0.5) ival++;
    set_int(v, ival);
}

/* Make a malloced null terminated string from a register - needs to be free()d */
RX_MOSTLYINLINE char *reg2nullstring(const value *reg) {
    size_t len = rxvm_str_len(reg);
    char *buffer = (char *)malloc(len + 1u);
    if (!buffer) return 0;
    buffer[len] = '\0';
    if (len) memcpy(buffer, rxvm_str_ptr(reg), len);
    return buffer;
}

/* Convert a string to an integer - returns 1 on error (stack fast-path for <64 B) */
RX_MOSTLYINLINE int string2integer(rxinteger *out, const char *string, size_t length) {
    char stack_buf[64];
    char *buffer = (length < sizeof(stack_buf))
            ? stack_buf : (char *)RXVM_VALUE_MALLOC(length + 1u);
    char *end = buffer;
    int rc = 0;
    rxinteger parsed;

    if (!buffer) return 1;

    buffer[length] = '\0';
    if (length && string) memcpy(buffer, string, length);

    if (rxinteger_parse(buffer, &end, &parsed)) {
        rc = 1;
        goto end_string2integer;
    }

    while (*end != '\0') {
        if (!isspace((unsigned char)*end)) {
            rc = 1;
            goto end_string2integer;
        }
        end++;
    }

    *out = parsed;

end_string2integer:
    if (buffer != stack_buf) RXVM_VALUE_FREE(buffer);
    return rc;
}

/* Frontier lazy memoized STOI: O(1) hit on SSO values carrying MEMO_INT, and
 * populates MEMO_INT on SSO inputs without propagating non-canonical strings
 * into integer MEMO_STR slots. */
RX_MOSTLYINLINE int rxvm_stoi_reg(value *dst, value *src) {
    rxinteger parsed = 0;
    if (__builtin_expect(src->kind == RXVM_VAL_SSO &&
                         (src->val_flags & RXVM_VAL_FLAG_MEMO_INT) != 0u, 1)) {
        parsed = src->u.sso.memo_int;
        if (!rxvm_val_is_fast_overwrite_clean(dst)) {
            clear_value_contents(dst);
        }
        dst->u.int_value = parsed;
        dst->kind = RXVM_VAL_INT64;
        dst->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
        dst->meta_i16 = 0;
#ifndef NUTF8
        dst->status.all_type_flags = RXFLAG_LANG_NORMAL_FORM_MASK;
#else
        dst->status.all_type_flags = 0u;
#endif
        return 0;
    }

    if (string2integer(&parsed, rxvm_str_ptr(src), rxvm_str_len(src)) != 0) {
        return 1;
    }
    if (src != dst && src->kind == RXVM_VAL_SSO && !rxvm_val_has_diag(src)) {
        src->u.sso.memo_int = parsed;
        src->val_flags |= RXVM_VAL_FLAG_MEMO_INT;
    }
    if (!rxvm_val_is_fast_overwrite_clean(dst)) {
        clear_value_contents(dst);
    }
    dst->u.int_value = parsed;
    dst->kind = RXVM_VAL_INT64;
    dst->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
    dst->meta_i16 = 0;
#ifndef NUTF8
    dst->status.all_type_flags = RXFLAG_LANG_NORMAL_FORM_MASK;
#else
    dst->status.all_type_flags = 0u;
#endif
    return 0;
}

/* Convert a string to a float - returns 1 on error */
RX_INLINE int string2float(double *out, const char *string, size_t length) {
    return rx_string_to_double(out, string, length);
}

/* Convert a string to a decimal - returns 1 on error */
RX_MOSTLYINLINE int stringtodecimal(char **out, const char *string, size_t length) {
    size_t i;
    size_t start;
    size_t end;
    int has_digits = 0;

    *out = NULL;
    if (length == 0) return 1;

    for (i = 0; i < length; i++) {
        if (!isspace((unsigned char)string[i])) break;
    }
    start = i;
    if (i < length && string[i] == '+') {
        i++;
        start = i;
    } else if (i < length && string[i] == '-') {
        i++;
    }
    while (i < length && isdigit((unsigned char)string[i])) {
        has_digits = 1;
        i++;
    }
    if (i < length && string[i] == '.') {
        i++;
        while (i < length && isdigit((unsigned char)string[i])) {
            has_digits = 1;
            i++;
        }
    }
    if (i < length && (string[i] == 'e' || string[i] == 'E')) {
        i++;
        if (i < length && (string[i] == '+' || string[i] == '-')) i++;
        if (i < length && isdigit((unsigned char)string[i])) {
            while (i < length && isdigit((unsigned char)string[i])) i++;
        } else {
            return 1;
        }
    }
    end = i;
    if (i < length && string[i] == 'd') i++;
    while (i < length && isspace((unsigned char)string[i])) i++;

    if (i == length && has_digits) {
        *out = (char *)malloc(end - start + 1u);
        if (*out == NULL) {
            fprintf(stderr, "Memory allocation error in stringtodecimal\n");
            exit(EXIT_FAILURE);
        }
        memcpy(*out, string + start, end - start);
        (*out)[end - start] = '\0';
        return 0;
    }
    return 1;
}

static void trim_numeric_trailing_zeros(char *str) {
    size_t len = strlen(str);
    char *dot;
    char *end;
    if (len == 0) return;

    dot = strchr(str, '.');
    if (!dot) return;

    end = str + len - 1;
    while (end > dot && *end == '0') {
        *end = '\0';
        end--;
    }
    if (end == dot) {
        *end = '\0';
    }
}

static void extract_double_decimal(numeric_context *num_context,
                                   value *coefficient,
                                   value *exponent,
                                   double val) {
    size_t digits = (size_t)num_context->digits;
    char *cptr;
    rxinteger exp_out = 0;

    if (digits < DIGITS_MINIMUM) digits = DIGITS_MINIMUM;
    else if (digits > DBL_DIG) digits = DBL_DIG;

    prep_string_buffer(coefficient, digits + 5u);
    cptr = rxvm_mutable_str_ptr(coefficient);

    if (isnan(val)) {
        strcpy(cptr, num_context->casetype == CASE_UPPER ? "NAN" : "nan");
        finish_ascii_string_write(coefficient, 3u);
        if (exponent != coefficient) set_int(exponent, 0);
        else set_int(exponent, 0);
        return;
    }
    if (isinf(val)) {
        if (num_context->casetype == CASE_UPPER)
            strcpy(cptr, signbit(val) ? "-INF" : "INF");
        else
            strcpy(cptr, signbit(val) ? "-inf" : "inf");
        finish_ascii_string_write(coefficient, signbit(val) ? 4u : 3u);
        if (exponent != coefficient) set_int(exponent, 0);
        else set_int(exponent, 0);
        return;
    }

    if (val == 0.0) {
        strcpy(cptr, "0");
        finish_ascii_string_write(coefficient, 1u);
        if (exponent != coefficient) set_int(exponent, 0);
        else set_int(exponent, 0);
        return;
    }

    {
        int is_negative = val < 0.0;
        double abs_value = fabs(val);
        int64_t exp = (int64_t)floor(log10(abs_value));
        double coeff = abs_value / pow(10.0, (double)exp);
        char *abs_start;

        if (coeff >= 10.0) {
            coeff /= 10.0;
            exp += 1;
        }
        if (coeff < 1.0) {
            coeff *= 10.0;
            exp -= 1;
        }
        exp_out = (rxinteger)exp;

        snprintf(cptr, digits + 5u, is_negative ? "-%.*lf" : "%.*lf",
                 (int)(digits - 1u), coeff);

        abs_start = is_negative ? cptr + 1 : cptr;
        if (strncmp(abs_start, "10.", 3) == 0) {
            abs_start[2] = abs_start[1];
            abs_start[1] = '.';
            exp_out++;
        } else if (strncmp(abs_start, "0.", 2) == 0) {
            if (abs_start[2] != '\0') {
                abs_start[0] = abs_start[2];
                memmove(abs_start + 2, abs_start + 3, strlen(abs_start + 3) + 1u);
                exp_out--;
            }
        }

        trim_numeric_trailing_zeros(cptr);
        finish_ascii_string_write(coefficient, strlen(cptr));
        set_int(exponent, exp_out);
    }
}

static size_t number_of_digits(rxinteger n) {
    size_t digits = 0;
    unsigned long long num;
    if (n == 0) return 1;
    if (n < 0) {
        num = (unsigned long long)(-(n + 1)) + 1ULL;
        digits = 1;
    } else {
        num = (unsigned long long)n;
    }
    while (num > 0) {
        num /= 10;
        digits++;
    }
    return digits;
}

static void RexxDecimalFormat(numeric_context *num_context,
                              value *coefficient_value,
                              value *exponent_value,
                              value *formatted_output_value) {
    const char *coef_start;
    size_t digits_in_coef;
    int use_exponential;
    int is_engineering;
    size_t i;
    const char *scientific_format;
    const char *engineering_format;
    rxinteger exponent = rxvm_get_int(exponent_value);
    size_t coef_len = rxvm_str_len(coefficient_value);
    char stack_coef[128];
    char *heap_coef = 0;
    char *coefficient;
    rxvm_string_metric output_buffer_size;
    char *formatted_output_base;
    char *formatted_output;

    /* Copy coefficient bytes safely before prepping formatted_output_value
     * (in case formatted_output_value aliases coefficient_value or coefficient is CSTR). */
    if (coef_len < sizeof(stack_coef)) {
        coefficient = stack_coef;
    } else {
        heap_coef = (char *)RXVM_VALUE_MALLOC(coef_len + 1u);
        if (!heap_coef) RX_PANIC_OOM("format decimal coefficient", coef_len + 1u, "string");
        coefficient = heap_coef;
    }
    if (coef_len) memcpy(coefficient, rxvm_str_ptr(coefficient_value), coef_len);
    coefficient[coef_len] = '\0';

    output_buffer_size = rxvm_value_string_size_add_or_fail(
            rxvm_value_string_size_add_or_fail(coef_len, number_of_digits(exponent)),
            5u);
    prep_string_buffer_metric(formatted_output_value, output_buffer_size);
    formatted_output_base = rxvm_mutable_str_ptr(formatted_output_value);
    formatted_output_base[0] = '\0';
    formatted_output = formatted_output_base;

    if (num_context->casetype == CASE_UPPER) {
        scientific_format = "%sE%+lld";
        engineering_format = "E%+lld";
    } else {
        scientific_format = "%se%+lld";
        engineering_format = "e%+lld";
    }

    if (exponent == 0) {
        strcpy(formatted_output, coefficient);
        if (formatted_output[0] != '\0' &&
            formatted_output[1] != '\0' &&
            formatted_output[1] != '.') {
            if (num_context->casetype == CASE_UPPER) {
                for (i = 0; formatted_output[i] != '\0'; i++)
                    formatted_output[i] = (char)toupper((unsigned char)formatted_output[i]);
            } else {
                for (i = 0; formatted_output[i] != '\0'; i++)
                    formatted_output[i] = (char)tolower((unsigned char)formatted_output[i]);
            }
        }
        finish_ascii_string_write(formatted_output_value, strlen(formatted_output_base));
        if (heap_coef) RXVM_VALUE_FREE(heap_coef);
        return;
    }

    use_exponential = (exponent + 1 > (rxinteger)(num_context->digits)) || (exponent < -6);
    if (use_exponential) {
        is_engineering = (num_context->form == NUMERIC_FORM_ENGINEERING);
        if (!is_engineering) {
            snprintf(formatted_output, output_buffer_size, scientific_format,
                     coefficient, (long long)exponent);
            finish_ascii_string_write(formatted_output_value, strlen(formatted_output_base));
            if (heap_coef) RXVM_VALUE_FREE(heap_coef);
            return;
        }
    }

    if (coefficient[0] == '-') {
        coef_start = coefficient + 1;
        *formatted_output++ = '-';
    } else {
        coef_start = coefficient;
    }
    digits_in_coef = strlen(coef_start);
    if (digits_in_coef > 1) digits_in_coef--;

    if (!use_exponential) {
        if (exponent > 0) {
            if ((size_t)exponent < digits_in_coef) {
                *formatted_output++ = coef_start[0];
                if (coef_start[1] != '\0') {
                    memcpy(formatted_output, coef_start + 2, (size_t)exponent);
                    formatted_output += exponent;
                }
                if (coef_start[exponent + 2] != '\0') {
                    *formatted_output++ = '.';
                    strcpy(formatted_output, coef_start + exponent + 2);
                } else {
                    formatted_output[0] = '\0';
                }
            } else {
                formatted_output[0] = coef_start[0];
                if (coef_start[1] != '\0') {
                    strcpy(formatted_output + 1, coef_start + 2);
                }
                for (i = 0; i < (size_t)exponent - digits_in_coef + 1u; i++) {
                    formatted_output[i + digits_in_coef] = '0';
                }
                formatted_output[i + digits_in_coef] = '\0';
            }
        } else {
            strcpy(formatted_output, "0.");
            for (i = 0; i < (size_t)(-exponent - 1); i++) {
                formatted_output[i + 2] = '0';
            }
            formatted_output[-exponent + 1] = coef_start[0];
            for (i = 1; i < digits_in_coef; i++) {
                formatted_output[-exponent + 1 + (rxinteger)i] = coef_start[i + 1];
            }
            formatted_output[-exponent + 1 + (rxinteger)digits_in_coef] = '\0';
        }
        finish_ascii_string_write(formatted_output_value, strlen(formatted_output_base));
        if (heap_coef) RXVM_VALUE_FREE(heap_coef);
        return;
    }

    {
        int rem = (int)(exponent % 3);
        int k = (rem + 3) % 3;
        rxinteger eng_exp = exponent - k;
        size_t need_int = (size_t)k + 1u;

        if (digits_in_coef <= need_int) {
            formatted_output[0] = coef_start[0];
            if (coef_start[1] != '\0') {
                memcpy(formatted_output + 1, coef_start + 2, digits_in_coef - 1u);
            }
            for (i = digits_in_coef; i < need_int; ++i) {
                formatted_output[i] = '0';
            }
            formatted_output += need_int;
        } else {
            formatted_output[0] = coef_start[0];
            memcpy(formatted_output + 1, coef_start + 2, need_int - 1u);
            formatted_output[need_int] = '.';
            for (i = 0; i < digits_in_coef - need_int; ++i) {
                formatted_output[need_int + 1u + i] = coef_start[need_int + 1u + i];
            }
            formatted_output += 1u + digits_in_coef;
        }

        snprintf(formatted_output,
                 output_buffer_size - (size_t)(formatted_output - formatted_output_base),
                 engineering_format, (long long)eng_exp);
        finish_ascii_string_write(formatted_output_value, strlen(formatted_output_base));
        if (heap_coef) RXVM_VALUE_FREE(heap_coef);
    }
}

static void extract_integer_decimal(numeric_context *num_context,
                                    value *coefficient,
                                    value *exponent,
                                    rxinteger val) {
    char *cptr;
    size_t clen;
    rxinteger exp_out;
    (void)num_context;

    prep_string_buffer(coefficient, SMALLEST_STRING_BUFFER_LENGTH);
    cptr = rxvm_mutable_str_ptr(coefficient);

    if (val == 0) {
        strcpy(cptr, "0");
        finish_ascii_string_write(coefficient, 1u);
        set_int(exponent, 0);
        return;
    }

    {
        int written = snprintf(cptr, SMALLEST_STRING_BUFFER_LENGTH,
                               "%" RXINTEGER_PRI, val);
        if (written < 0) abort();
        clen = (size_t)written;
    }

    if (val > 0) {
        exp_out = (rxinteger)(clen - 1u);
        if (clen > 1u) {
            memmove(cptr + 2, cptr + 1, clen);
            cptr[1] = '.';
            clen++;
            cptr[clen] = '\0';
        }
    } else {
        exp_out = (rxinteger)(clen - 2u);
        if (clen > 2u) {
            memmove(cptr + 3, cptr + 2, clen - 1u);
            cptr[2] = '.';
            clen++;
            cptr[clen] = '\0';
        }
    }

    finish_ascii_string_write(coefficient, clen);
    set_int(exponent, exp_out);
}

#undef RXVM_PROFILE_RECORD_ALLOCATION
#undef RXVM_PROFILE_RECORD_VALUE
#undef RXVM_PROFILE_REGISTER_VALUE
#undef RXVM_PROFILE_MARK_VALUE_ORIGIN
#undef RXVM_PROFILE_RECORD_VALUE_STORAGE
#undef RXVM_PROFILE_RECORD_VALUE_STORAGE_IF_REGISTERED

#endif //CREXX_RXVMVARS_H
