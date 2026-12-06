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

#define SMALLEST_STRING_BUFFER_LENGTH 32

/*
 * Stable RXVM register ABI selected by PERF3-13 Gate C. Strings and decimal
 * payloads are sidecars; only logical string metrics are 32-bit. Allocation
 * capacities and binary lengths remain native-width.
 */
#define RXVM_VALUE_ABI_VERSION 2u
#define RXVM_VALUE_LAYOUT_NAME "L32SDH"
typedef uint32_t rxvm_string_metric;

/* The default number of digits. This constant is also the point at which integers and floating numbers are
 * truncated. If it is lower than 18, then integers are floats are rounded, if 18 or higher they are not rounded (for performance).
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
    void *owner;
    uint64_t owner_generation;
    const char *debug_name;
    rxvm_reference_context *context;
    rxvm_reference_cell *next_active;
    rxvm_reference_cell *next_free;
};

struct rxvm_reference_context {
    uint64_t next_reference_id;
    rxvm_reference_cell *active_buckets[RXVM_REFERENCE_ROOT_BUCKETS];
    rxvm_reference_cell *free_list;
    size_t active_count;
    size_t free_count;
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

struct value {
    /* bit field to store value status - these are explicitly set (not automatic at all) */
    value_type status;

    /* Value */
    rxinteger int_value;
    double float_value;
    void *decimal_value;
    char *string_value;
    /* Allocation capacity stays native-width; only logical metrics narrow. */
    size_t string_buffer_length;
    rxvm_string_metric string_length;
#ifndef NUTF8
    rxvm_string_metric string_chars;
    /* VM-private UTF-8 character lookup cache; never an RXAS-visible cursor. */
    rxvm_string_metric string_cache_byte_pos;
    rxvm_string_metric string_cache_char_pos;
#endif
    char *binary_value; // Must be malloced
    size_t binary_length; // binary_value length
    size_t binary_buffer_length; // binary_value buffer length
    const rxvm_native_payload_ops *native_payload_ops; // Shared native payload operations, or NULL
    unsigned int native_payload_flags;
    rxvm_reference_cell *reference_identity; // This value is a reference target
    rxvm_reference_cell *reference_payload; // This value is itself a reference
    const struct RxGraphTypeRef *object_type; // Stable immutable runtime type descriptor
    value **attributes;
    value **unlinked_attributes;
    value **attribute_buffers;
    size_t max_num_attributes;
    size_t num_attributes;
    size_t num_attribute_buffers;
};

/* The normal UTF-8 64-bit product is the selected 176-byte representation.
 * NUTF8 omits three private cache metrics and is correspondingly 168 bytes. */
#if UINTPTR_MAX == UINT64_MAX
#ifndef NUTF8
typedef char rxvm_value_must_be_176_bytes[sizeof(value) == 176u ? 1 : -1];
#else
typedef char rxvm_value_nutf8_must_be_168_bytes[
        sizeof(value) == 168u ? 1 : -1];
#endif
typedef char rxvm_decimal_header_must_be_16_bytes[
        sizeof(rxvm_decimal_metadata) == 16u ? 1 : -1];
#endif

static inline rxvm_decimal_metadata *
rxvm_value_decimal_header_from_data(const void *data) {
    return data
            ? ((rxvm_decimal_metadata *)data) - 1
            : 0;
}

static inline void *rxvm_value_decimal_data(const value *v) {
    return v ? v->decimal_value : 0;
}

static inline size_t rxvm_value_decimal_length(const value *v) {
    rxvm_decimal_metadata *header = v
            ? rxvm_value_decimal_header_from_data(v->decimal_value)
            : 0;
    return header ? header->length : 0u;
}

static inline size_t rxvm_value_decimal_capacity(const value *v) {
    rxvm_decimal_metadata *header = v
            ? rxvm_value_decimal_header_from_data(v->decimal_value)
            : 0;
    return header ? header->capacity : 0u;
}

static inline void rxvm_value_set_decimal_length(value *v, size_t length) {
    if (!v) return;
    rxvm_decimal_metadata *header =
            rxvm_value_decimal_header_from_data(v->decimal_value);
    if (header) header->length = length;
}

static inline const rxvm_native_payload_ops *
rxvm_value_native_ops(const value *v) {
    return v ? v->native_payload_ops : 0;
}

static inline unsigned int rxvm_value_native_flags(const value *v) {
    return v ? v->native_payload_flags : 0u;
}

static inline value **rxvm_value_attribute_buffers(const value *v) {
    return v ? v->attribute_buffers : 0;
}

static inline size_t rxvm_value_max_attributes(const value *v) {
    return v ? v->max_num_attributes : 0u;
}

static inline size_t rxvm_value_attribute_buffer_count(const value *v) {
    return v ? v->num_attribute_buffers : 0u;
}

#define RXVM_VALUE_STRING_IS_ALLOCATED(value_) ((value_)->string_value != 0)


#endif //CREXX_VALUE_H
