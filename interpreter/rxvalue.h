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

//
// Created by Adrian Sutherland on 16/09/2024.
// Defined the value / register structure for the interpreter
//

#ifndef CREXX_VALUE_H
#define CREXX_VALUE_H

#include <stddef.h>
#include <stdint.h>
#include "../platform/rxinteger.h"

#if !defined(__GNUC__) && !defined(__clang__) && !defined(__builtin_expect)
#define __builtin_expect(expr_, expected_) (expr_)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define SMALLEST_STRING_BUFFER_LENGTH 32

/*
 * UOR-STEP-03 Prototype 1 (UOR64) exact 64-byte 1-cache-line single-domain union:
 *   - 64 bytes exact on 64-bit & 32-bit (1 CPU cache line, index << 6)
 *   - Inline OBJ descriptor (0 rxvm_obj_box heap allocations / 0 double indirection)
 *   - Inline 43-byte Short-String Optimization (RXVM_VAL_SSO) + inline UTF-8 cursor
 *   - Zero-cost lazy ITOS <-> STOI memo cache in unused scalar/SSO cache-line bytes
 */
#define RXVM_VALUE_ABI_VERSION 4u
#define RXVM_VALUE_LAYOUT_NAME "UOR64"
#define RXVM_SSO_MAX_LEN 43u
typedef uint32_t rxvm_string_metric;

/* The default number of digits. This constant is also the point at which integers and floating numbers are
 * truncated. If it is lower than 18, then integers and floats are rounded, if 18 or higher they are not rounded (for performance).
 * However, when displaying numbers, the digit number is always honored */
#define DIGITS_STRIKE_POINT 18

/* Default numeric context values */
#define DEFAULT_NUMERIC_DIGITS DIGITS_STRIKE_POINT
#define DEFAULT_NUMERIC_FUZZ 0
#define DEFAULT_NUMERIC_FORM NUMERIC_FORM_SCIENTIFIC
#define DEFAULT_NUMERIC_CASE CASE_LOWER
#define DEFAULT_NUMERIC_STANDARD NUMERIC_STANDARD_COMMON

/* Minimum value for digits */
#define DIGITS_MINIMUM 1

/* Enumeration of numeric display format "form" types - scientific or engineering */
typedef enum {
    NUMERIC_FORM_INHERIT = 0,
    NUMERIC_FORM_SCIENTIFIC,
    NUMERIC_FORM_ENGINEERING
} numeric_form;

/* Enumeration of case types for numeric display */
typedef enum {
    CASE_INHERIT = 0,
    CASE_LOWER,
    CASE_UPPER
} case_type;

/* Enumeration of the numeric standards */
typedef enum {
    NUMERIC_STANDARD_INHERIT = 0,
    NUMERIC_STANDARD_COMMON,
    NUMERIC_STANDARD_CLASSIC
} numeric_standard;

/* Structure to hold the numeric context (digits, fuzz, form, etc.) */
typedef struct numeric_context {
    int digits;             /* Significant digits, -1 = inherited */
    int fuzz;               /* Fuzz factor, -1 = inherited */
    numeric_form form;      /* NUMERIC_FORM_INHERIT, NUMERIC_FORM_SCIENTIFIC, NUMERIC_FORM_ENGINEERING */
    case_type casetype;     /* CASE_INHERIT, CASE_LOWER, CASE_UPPER */
    numeric_standard standard; /* NUMERIC_STANDARD_INHERIT, NUMERIC_STANDARD_COMMON, NUMERIC_STANDARD_CLASSIC */
} numeric_context;

typedef struct value value;
typedef struct rxvm_reference_cell rxvm_reference_cell;
typedef struct rxvm_reference_context rxvm_reference_context;
struct rxvm_stem_box;

#define RXVM_REFERENCE_ROOT_BUCKETS 64
#define RXVM_REFERENCE_FREE_LIST_SOFT_LIMIT 1024

typedef enum rxvm_ref_state {
    RXVM_REF_INVALID = 0,
    RXVM_REF_VALID = 1
} rxvm_ref_state;

typedef enum rxvm_ref_owner_kind {
    RXVM_REF_OWNER_NONE = 0,
    RXVM_REF_LOCAL,
    RXVM_REF_ARGUMENT,
    RXVM_REF_GLOBAL,
    RXVM_REF_ATTRIBUTE
} rxvm_ref_owner_kind;

struct rxvm_reference_cell {
    uint64_t id;
    unsigned int retain_count;
    rxvm_ref_state state;
    rxvm_ref_owner_kind owner_kind;
    value *target;
    value *identity_slot;
    void *owner;
    uint64_t owner_generation;
    const char *debug_name;
    rxvm_reference_context *context;
    rxvm_reference_cell *next_active;
    rxvm_reference_cell *next_target;
    rxvm_reference_cell *next_free;
};

struct rxvm_reference_context {
    uint64_t next_reference_id;
    rxvm_reference_cell *active_buckets[RXVM_REFERENCE_ROOT_BUCKETS];
    rxvm_reference_cell *free_list;
    size_t active_count;
    size_t free_count;
    value *mru_target_slot;
    rxvm_reference_cell *mru_target_cell;
};

#ifndef RXVM_NATIVE_PAYLOAD_OPS_DEFINED
#define RXVM_NATIVE_PAYLOAD_OPS_DEFINED
#define RXVM_NATIVE_PAYLOAD_FLAG_BITCOPY_SAFE 0x00000001u

typedef struct rxvm_native_payload_ops {
    const char *type_name;
    /* Transparent value clone/retain into destination-owned payload storage.
     * Private allocation/refcounts are allowed; source/other program state,
     * ordinary value components, Rexx reentry and queued/catchable signals are
     * not. Programs must not observe or depend on the number of COPY hooks.
     * Preserve the payload type's value/handle semantics, including sharing.
     * Full COPY preserves source value flags across destination installation;
     * standalone set_native_payload and BCOPY keep their own flag semantics. */
    void (*copy)(void *dest_value, void *source_value);
    /* Last-resort release in an unspecified Rexx context. No Rexx reentry or
     * catchable/resumable signal; ordered release belongs in explicit APIs. */
    void (*finalize)(void *value);
} rxvm_native_payload_ops;
#endif

#define RXVM_BIN_BOX_FLAG_ZEROED 0x80000000u

/* The decimal header is co-allocated immediately before decimal_value. */
typedef struct rxvm_decimal_metadata {
    size_t length;
    size_t capacity;
} rxvm_decimal_metadata;

struct RxGraphTypeRef;

typedef union {
    /* Register/value status flags. Masks are centralized in binutils/include/rxflags.h. */
    uint32_t all_type_flags;
} value_type;

/* Active single-domain union tag stored in value.kind.
 * Kinds <= RXVM_VAL_CSTR (0..5, including inline SSO) own zero heap sidecars. */
typedef enum rxvm_val_kind {
    RXVM_VAL_NONE     = 0,
    RXVM_VAL_INT64    = 1,
    RXVM_VAL_FLOAT64  = 2,
    RXVM_VAL_DEC_FAST = 3,
    RXVM_VAL_SSO      = 4,
    RXVM_VAL_CSTR     = 5,
    RXVM_VAL_STR      = 6,
    RXVM_VAL_BIN      = 7,
    RXVM_VAL_OBJ      = 8,
    RXVM_VAL_DEC_HEAP = 9,
    RXVM_VAL_REF      = 10,
    RXVM_VAL_STEM     = 11
} rxvm_val_kind;

/* Fast inline decimal bit layout in value.val_flags when kind == RXVM_VAL_DEC_FAST:
 *   bit 0     (0x01): RXVM_DEC_FAST_ACTIVE
 *   bits 1..5 (0x3E): (digits & 0x1Fu) << 1  (1..18 significant digits)
 *   bit 6     (0x40): RXVM_VAL_FLAG_HAS_REF_TARGET (storage-slot bit, preserved)
 *   bit 7     (0x80): RXVM_DEC_FAST_NEG
 */
#define RXVM_DEC_FAST_ACTIVE            0x01u
#define RXVM_DEC_FAST_DIGITS_SHIFT      1u
#define RXVM_DEC_FAST_DIGITS_MASK       0x3Eu
#define RXVM_DEC_FAST_NEG               0x80u
#define RXVM_DEC_FAST_EXP_MIN           (-16000)
#define RXVM_DEC_FAST_EXP_MAX           (16000)

/* Non-DEC_FAST value.val_flags bits (bits 0..5, 7) + storage-persistent bit 6: */
#define RXVM_VAL_FLAG_MEMO_STR          0x01u /* kind==INT64: formatted ASCII cached in u.sso */
#define RXVM_VAL_FLAG_BIN_CURSOR        0x02u
#define RXVM_VAL_FLAG_TYPED_NON_OBJ     0x04u
#define RXVM_VAL_FLAG_HAS_DIAG          0x08u
#define RXVM_VAL_FLAG_RXPA_SIGNAL       0x10u
#define RXVM_VAL_FLAG_COW_SHARED        0x20u
#define RXVM_VAL_FLAG_HAS_REF_TARGET    0x40u
#define RXVM_VAL_FLAG_MEMO_INT          0x80u /* kind==SSO: parsed int64 cached in u.sso.memo_int */

#define RXVM_VAL_FLAG_PERSISTENT_MASK   (RXVM_VAL_FLAG_HAS_REF_TARGET)
#define RXVM_VAL_FLAG_OVERWRITE_SLOW_MASK \
    (RXVM_VAL_FLAG_TYPED_NON_OBJ | RXVM_VAL_FLAG_HAS_DIAG)

/* Zero-copy immutable constant-pool string slice (owns zero heap storage). */
typedef struct rxvm_cstr_view {
    const char *ptr;
    rxvm_string_metric byte_len;
#if UINTPTR_MAX == UINT64_MAX
    rxvm_string_metric char_len;
    rxvm_string_metric cache_byte_pos;
    rxvm_string_metric cache_char_pos;
#endif
} rxvm_cstr_view;

/* Co-allocated heap string box; payload bytes immediately follow at (char *)(box + 1). */
typedef struct rxvm_str_box {
    size_t capacity; /* Usable byte capacity excluding trailing safety NUL byte */
    rxvm_string_metric byte_len;
#ifndef NUTF8
    rxvm_string_metric char_len;
    rxvm_string_metric cache_byte_pos;
    rxvm_string_metric cache_char_pos;
#if UINTPTR_MAX == UINT32_MAX
    uint32_t align_pad;
#endif
#elif UINTPTR_MAX == UINT64_MAX
    uint32_t align_pad;
#endif
} rxvm_str_box;

/* Co-allocated heap binary box; payload bytes immediately follow at (char *)(box + 1). */
typedef struct rxvm_bin_box {
    size_t capacity;
    size_t length;
    const rxvm_native_payload_ops *ops;
    unsigned int payload_flags;
#if UINTPTR_MAX == UINT32_MAX
    uint32_t align_pad[2];
#else
    uint32_t align_pad;
#endif
} rxvm_bin_box;

/* Inline 43-byte Short-String Optimization + inline UTF-8 cursor + int64 memo (56 B exact). */
typedef struct rxvm_sso_str {
    rxinteger memo_int;     /* +8..+15: overlaps u.int_value for zero-copy ITOS<->STOI memo */
    uint8_t byte_len;       /* +16: 0..43 */
    uint8_t char_len;       /* +17: 0..43 */
    uint8_t cache_byte_pos; /* +18: 0..43 (low byte of memo_digits when kind == INT64) */
    uint8_t cache_char_pos; /* +19: 0..43 (high byte of memo_digits when kind == INT64) */
    char data[44];          /* +20..+63: up to 43 UTF-8 bytes + trailing '\0' */
} rxvm_sso_str;

#define RXVM_OBJ_FLAG_HAS_ATTRLINK 0x00000001u

typedef struct rxvm_obj_box {
    const struct RxGraphTypeRef *object_type;
    rxvm_bin_box *native_payload;
    value **attributes;
    value **attribute_buffers;
    size_t num_attributes;
    size_t max_num_attributes;
    uint32_t num_attribute_buffers;
    uint32_t reserved; /* bit 0: RXVM_OBJ_FLAG_HAS_ATTRLINK */
} rxvm_obj_box;

struct value {
    /* Bit field to store explicit value status (never automatic domain bits) */
    value_type status;
    uint8_t kind;      /* rxvm_val_kind active domain discriminator */
    uint8_t val_flags; /* DEC_FAST flags/digits or MEMO/COW/REF_TARGET/DIAG/SIGNAL/TYPED bits */
    int16_t meta_i16;  /* DEC_FAST exponent, RXPA signal code, or interned non-OBJ type ID */
    union {
        rxinteger int_value;
        double float_value;
        uint64_t dec_fast_coeff;
        void *decimal_value;
        rxvm_sso_str sso;
        rxvm_cstr_view cstr;
        rxvm_str_box *str;
        struct {
            rxvm_bin_box *box;
            ptrdiff_t cursor;
        } bin;
        rxvm_obj_box obj_inline;
        rxvm_reference_cell *reference_payload;
        struct rxvm_stem_box *stem;
    } u;
};

typedef char rxvm_value_must_be_64_bytes[sizeof(value) == 64u ? 1 : -1];
typedef char rxvm_sso_must_be_56_bytes[sizeof(rxvm_sso_str) == 56u ? 1 : -1];
#if UINTPTR_MAX == UINT64_MAX
typedef char rxvm_obj_inline_must_be_56_bytes[sizeof(rxvm_obj_box) == 56u ? 1 : -1];
typedef char rxvm_decimal_header_must_be_16_bytes[
        sizeof(rxvm_decimal_metadata) == 16u ? 1 : -1];
#endif
typedef char rxvm_str_box_must_be_8b_aligned[(sizeof(rxvm_str_box) % 8u) == 0u ? 1 : -1];
typedef char rxvm_bin_box_must_be_8b_aligned[(sizeof(rxvm_bin_box) % 8u) == 0u ? 1 : -1];

#if defined(NDEBUG) && !defined(__OPTIMIZE_SIZE__) && (defined(__clang__) || defined(__GNUC__))
#define RXVM_VAL_INLINE static inline __attribute__((always_inline))
#elif defined(NDEBUG) && !defined(__OPTIMIZE_SIZE__) && defined(_MSC_VER)
#define RXVM_VAL_INLINE static __forceinline
#else
#define RXVM_VAL_INLINE static inline
#endif

RXVM_VAL_INLINE int rxvm_val_is_string(const value *v) {
    return v && v->kind >= RXVM_VAL_SSO && v->kind <= RXVM_VAL_STR;
}

RXVM_VAL_INLINE rxvm_obj_box *rxvm_obj_ptr(const value *v) {
    return (v && v->kind == RXVM_VAL_OBJ) ? (rxvm_obj_box *)&v->u.obj_inline : 0;
}

/* --- Safe val_flags predicates (always guard against RXVM_VAL_DEC_FAST) --- */
RXVM_VAL_INLINE int rxvm_val_has_ref_target(const value *v) {
    return v && (v->val_flags & RXVM_VAL_FLAG_HAS_REF_TARGET) != 0u;
}

RXVM_VAL_INLINE int rxvm_val_has_non_obj_type(const value *v) {
    return v && v->kind != RXVM_VAL_DEC_FAST &&
           (v->val_flags & RXVM_VAL_FLAG_TYPED_NON_OBJ) != 0u;
}

RXVM_VAL_INLINE int rxvm_val_has_diag(const value *v) {
    return v && v->kind != RXVM_VAL_DEC_FAST &&
           (v->val_flags & RXVM_VAL_FLAG_HAS_DIAG) != 0u;
}

RXVM_VAL_INLINE int rxvm_val_has_rxpa_signal(const value *v) {
    return v && v->kind != RXVM_VAL_DEC_FAST &&
           (v->val_flags & RXVM_VAL_FLAG_RXPA_SIGNAL) != 0u;
}

RXVM_VAL_INLINE int rxvm_val_has_bin_cursor(const value *v) {
    return v && v->kind == RXVM_VAL_BIN &&
           (v->val_flags & RXVM_VAL_FLAG_BIN_CURSOR) != 0u;
}

RXVM_VAL_INLINE int rxvm_val_is_cow_shared(const value *v) {
    return v && (v->kind == RXVM_VAL_STR || v->kind == RXVM_VAL_BIN) &&
           (v->val_flags & RXVM_VAL_FLAG_COW_SHARED) != 0u;
}

/* --- Non-OBJ type interning & out-of-band diagnostic attachment (rxvmref.c) --- */
uint16_t rxvm_intern_non_obj_type(const struct RxGraphTypeRef *type_ref);
const struct RxGraphTypeRef *rxvm_lookup_non_obj_type(uint16_t id);

void rxvm_set_dec_fast_type_override(value *v, const struct RxGraphTypeRef *type_ref);
const struct RxGraphTypeRef *rxvm_get_dec_fast_type_override(const value *v);
void rxvm_clear_dec_fast_type_override(const value *v);

#ifndef NUTF8
void rxvm_cstr_cache_seek(const value *v,
                          const char *ptr,
                          rxvm_string_metric byte_len,
                          rxvm_string_metric char_len,
                          size_t target_char,
                          rxvm_string_metric *out_byte_pos,
                          rxvm_string_metric *out_char_pos);
void rxvm_cstr_cache_get(const value *v,
                         const char *ptr,
                         rxvm_string_metric byte_len,
                         rxvm_string_metric *out_byte_pos,
                         rxvm_string_metric *out_char_pos);
#if UINTPTR_MAX == UINT64_MAX
static inline void rxvm_cstr_cache_reset(const value *v) {
    if (v && v->kind == RXVM_VAL_CSTR) {
        value *mv = (value *)v;
        mv->u.cstr.cache_byte_pos = 0u;
        mv->u.cstr.cache_char_pos = 0u;
    }
}
#else
void rxvm_cstr_cache_reset(const value *v);
#endif
#endif

int rxvm_value_set_diag_attachment(value *container,
                                   const void *payload,
                                   size_t length,
                                   const rxvm_native_payload_ops *ops,
                                   unsigned int flags);
void *rxvm_value_get_diag_attachment(const value *container,
                                     size_t *out_length,
                                     const rxvm_native_payload_ops **out_ops,
                                     unsigned int *out_flags);
void rxvm_value_clear_diag_attachment(value *container);
void rxvm_value_copy_diag_attachment(value *dest, const value *source);
void rxvm_value_move_diag_attachment(value *dest, value *source);

/* Note: rxvm_value_object_type() and rxvm_value_set_object_type() live in
 * rxvmref.h so standalone dynamic .rxvmplugin shared libraries compiling only
 * against rxvalue.h emit zero references to host-VM rxvmref symbols. */

#if defined(__GNUC__) || defined(__clang__)
#define RXVM_VALUE_COLD_NOINLINE static __attribute__((noinline, unused))
#elif defined(_MSC_VER)
#define RXVM_VALUE_COLD_NOINLINE static __declspec(noinline)
#else
#define RXVM_VALUE_COLD_NOINLINE static
#endif

/* --- Scalar Read Helpers --- */
RXVM_VALUE_COLD_NOINLINE rxinteger rxvm_get_int_slow(const value *v) {
    if (!v) return 0;
    if (rxvm_val_has_bin_cursor(v)) return (rxinteger)v->u.bin.cursor;
    if (rxvm_val_has_rxpa_signal(v)) return (rxinteger)v->meta_i16;
    return 0;
}

RXVM_VAL_INLINE rxinteger rxvm_get_int(const value *v) {
    if (!v) return 0;
    if (__builtin_expect(v->kind <= RXVM_VAL_INT64, 1)) return v->u.int_value;
    if (__builtin_expect((v->val_flags & (RXVM_VAL_FLAG_BIN_CURSOR | RXVM_VAL_FLAG_RXPA_SIGNAL)) == 0u, 1)) {
        return 0;
    }
    return rxvm_get_int_slow(v);
}

RXVM_VAL_INLINE double rxvm_get_float(const value *v) {
    return (v && __builtin_expect(v->kind == RXVM_VAL_FLOAT64, 1)) ? v->u.float_value : 0.0;
}

/* --- String, SSO & CSTR Read Helpers --- */
RXVM_VAL_INLINE char *rxvm_str_box_data(rxvm_str_box *box) {
    return box ? (char *)(box + 1) : 0;
}

RXVM_VAL_INLINE const char *rxvm_str_box_data_const(const rxvm_str_box *box) {
    return box ? (const char *)(box + 1) : "";
}

RXVM_VAL_INLINE const char *rxvm_str_ptr(const value *v) {
    if (!v) return "";
    if (v->kind == RXVM_VAL_SSO) return v->u.sso.data;
    if (v->kind == RXVM_VAL_STR && v->u.str) return (const char *)(v->u.str + 1);
    if (v->kind == RXVM_VAL_CSTR) return v->u.cstr.ptr ? v->u.cstr.ptr : "";
    return "";
}

RXVM_VAL_INLINE char *rxvm_mutable_str_ptr(value *v) {
    if (!v) return 0;
    if (v->kind == RXVM_VAL_SSO) return v->u.sso.data;
    return (v->kind == RXVM_VAL_STR && v->u.str) ? (char *)(v->u.str + 1) : 0;
}

RXVM_VAL_INLINE rxvm_string_metric rxvm_str_len(const value *v) {
    if (!v) return 0u;
    if (v->kind == RXVM_VAL_SSO) return (rxvm_string_metric)v->u.sso.byte_len;
    if (v->kind == RXVM_VAL_STR && v->u.str) return v->u.str->byte_len;
    if (v->kind == RXVM_VAL_CSTR) return v->u.cstr.byte_len;
    return 0u;
}

RXVM_VAL_INLINE size_t rxvm_str_capacity(const value *v) {
    if (!v) return 0u;
    if (v->kind == RXVM_VAL_SSO) return RXVM_SSO_MAX_LEN;
    return (v->kind == RXVM_VAL_STR && v->u.str) ? v->u.str->capacity : 0u;
}

#define RXVM_VALUE_STRING_IS_ALLOCATED(value_) \
    ((value_) && ((value_)->kind == RXVM_VAL_SSO || \
                  ((value_)->kind == RXVM_VAL_STR && (value_)->u.str != 0)))

/* --- Binary Read Helpers --- */
RXVM_VALUE_COLD_NOINLINE rxvm_bin_box *rxvm_value_obj_bin_box_slow(const value *v) {
    return (v && v->kind == RXVM_VAL_OBJ) ? v->u.obj_inline.native_payload : 0;
}

RXVM_VAL_INLINE rxvm_bin_box *rxvm_value_bin_box(const value *v) {
    if (!v) return 0;
    if (__builtin_expect(v->kind == RXVM_VAL_BIN, 1)) return v->u.bin.box;
    if (__builtin_expect(v->kind == RXVM_VAL_OBJ, 0)) return rxvm_value_obj_bin_box_slow(v);
    return 0;
}

RXVM_VAL_INLINE char *rxvm_bin_box_data(rxvm_bin_box *box) {
    return box ? (char *)(box + 1) : 0;
}

RXVM_VAL_INLINE const char *rxvm_bin_ptr(const value *v) {
    rxvm_bin_box *box = rxvm_value_bin_box(v);
    return box ? (const char *)(box + 1) : 0;
}

RXVM_VAL_INLINE char *rxvm_mutable_bin_ptr(value *v) {
    rxvm_bin_box *box = rxvm_value_bin_box(v);
    return box ? (char *)(box + 1) : 0;
}

RXVM_VAL_INLINE size_t rxvm_bin_len(const value *v) {
    rxvm_bin_box *box = rxvm_value_bin_box(v);
    return box ? box->length : 0u;
}

RXVM_VAL_INLINE size_t rxvm_bin_capacity(const value *v) {
    rxvm_bin_box *box = rxvm_value_bin_box(v);
    return box ? box->capacity : 0u;
}

RXVM_VAL_INLINE const rxvm_native_payload_ops *
rxvm_value_native_ops(const value *v) {
    rxvm_bin_box *box = rxvm_value_bin_box(v);
    return box ? box->ops : 0;
}

RXVM_VAL_INLINE unsigned int rxvm_value_native_flags(const value *v) {
    rxvm_bin_box *box = rxvm_value_bin_box(v);
    return box ? box->payload_flags : 0u;
}

/* --- Fast & Heap Decimal Helpers --- */
RXVM_VAL_INLINE rxvm_decimal_metadata *
rxvm_value_decimal_header_from_data(const void *data) {
    return data
            ? ((rxvm_decimal_metadata *)data) - 1
            : 0;
}

RXVM_VAL_INLINE int rxvm_value_is_fast_decimal(const value *v) {
    return v && v->kind == RXVM_VAL_DEC_FAST &&
           (v->val_flags & RXVM_DEC_FAST_ACTIVE) != 0u;
}

RXVM_VAL_INLINE int rxvm_dec_fast_is_neg(const value *v) {
    return v && v->kind == RXVM_VAL_DEC_FAST &&
           (v->val_flags & RXVM_DEC_FAST_NEG) != 0u;
}

RXVM_VAL_INLINE uint8_t rxvm_dec_fast_digits(const value *v) {
    return (v && v->kind == RXVM_VAL_DEC_FAST)
            ? (uint8_t)((v->val_flags & RXVM_DEC_FAST_DIGITS_MASK) >> RXVM_DEC_FAST_DIGITS_SHIFT)
            : 0u;
}

RXVM_VAL_INLINE int16_t rxvm_dec_fast_exp(const value *v) {
    return (v && v->kind == RXVM_VAL_DEC_FAST) ? v->meta_i16 : 0;
}

RXVM_VAL_INLINE uint64_t rxvm_dec_fast_coeff(const value *v) {
    return (v && v->kind == RXVM_VAL_DEC_FAST) ? v->u.dec_fast_coeff : 0u;
}

RXVM_VAL_INLINE uint8_t rxvm_dec_fast_pack_flags(uint8_t keep_persistent,
                                               uint8_t digits,
                                               int is_neg) {
    return (uint8_t)((keep_persistent & RXVM_VAL_FLAG_PERSISTENT_MASK) |
                     RXVM_DEC_FAST_ACTIVE |
                     (((uint8_t)(digits & 0x1Fu)) << RXVM_DEC_FAST_DIGITS_SHIFT) |
                     (is_neg ? RXVM_DEC_FAST_NEG : 0u));
}

RXVM_VAL_INLINE void *rxvm_value_decimal_data(const value *v) {
    return (v && v->kind == RXVM_VAL_DEC_HEAP) ? v->u.decimal_value : 0;
}

RXVM_VAL_INLINE size_t rxvm_value_heap_decimal_length(const value *v) {
    rxvm_decimal_metadata *header = (v && v->kind == RXVM_VAL_DEC_HEAP)
            ? rxvm_value_decimal_header_from_data(v->u.decimal_value)
            : 0;
    return header ? header->length : 0u;
}

RXVM_VAL_INLINE size_t rxvm_value_decimal_length(const value *v) {
    if (!v) return 0u;
    if (rxvm_value_is_fast_decimal(v)) return sizeof(uint64_t);
    return rxvm_value_heap_decimal_length(v);
}

RXVM_VAL_INLINE size_t rxvm_value_decimal_capacity(const value *v) {
    rxvm_decimal_metadata *header = (v && v->kind == RXVM_VAL_DEC_HEAP)
            ? rxvm_value_decimal_header_from_data(v->u.decimal_value)
            : 0;
    return header ? header->capacity : 0u;
}

RXVM_VAL_INLINE void rxvm_value_set_decimal_length(value *v, size_t length) {
    if (!v) return;
    if (length == 0u && v->kind == RXVM_VAL_DEC_FAST) {
        v->kind = RXVM_VAL_NONE;
        v->val_flags &= RXVM_VAL_FLAG_PERSISTENT_MASK;
        v->meta_i16 = 0;
        v->u.int_value = 0;
        return;
    }
    if (v->kind == RXVM_VAL_DEC_HEAP) {
        rxvm_decimal_metadata *header =
                rxvm_value_decimal_header_from_data(v->u.decimal_value);
        if (header) header->length = length;
    }
}

/* --- Object / Array Attribute Read Helpers (Inline 0-Indirection OBJ) --- */
RXVM_VAL_INLINE size_t rxvm_num_attrs(const value *v) {
    return (v && v->kind == RXVM_VAL_OBJ) ? v->u.obj_inline.num_attributes : 0u;
}

RXVM_VAL_INLINE value **rxvm_attrs(const value *v) {
    return (v && v->kind == RXVM_VAL_OBJ) ? v->u.obj_inline.attributes : 0;
}

RXVM_VAL_INLINE value *rxvm_attr_at(const value *v, size_t zero_based) {
    return (v && v->kind == RXVM_VAL_OBJ &&
            zero_based < v->u.obj_inline.num_attributes && v->u.obj_inline.attributes)
            ? v->u.obj_inline.attributes[zero_based]
            : 0;
}

RXVM_VAL_INLINE value **rxvm_value_attribute_buffers(const value *v) {
    return (v && v->kind == RXVM_VAL_OBJ) ? v->u.obj_inline.attribute_buffers : 0;
}

RXVM_VAL_INLINE size_t rxvm_value_max_attributes(const value *v) {
    return (v && v->kind == RXVM_VAL_OBJ) ? v->u.obj_inline.max_num_attributes : 0u;
}

RXVM_VAL_INLINE size_t rxvm_value_attribute_buffer_count(const value *v) {
    return (v && v->kind == RXVM_VAL_OBJ)
            ? (size_t)v->u.obj_inline.num_attribute_buffers
            : 0u;
}

#ifdef __cplusplus
}
#endif

#endif //CREXX_VALUE_H
