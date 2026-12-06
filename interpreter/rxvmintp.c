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

/*
 * Created by adrian on 29/03/2021.
 */

/*
 * ===================================================================
 * LEVEL C COMPATIBILITY & DESIGN NOTES (StrictAnsiArithmetic Flag)
 * ===================================================================
 * This section documents the arithmetic behaviour that must change when
 * the `StrictAnsiArithmetic` flag is enabled for Level C compatibility.
 *
 * -------------------------------------------------------------------
 * 1. Decimal Arithmetic (% and // operators on `.decimal` type)
 * -------------------------------------------------------------------
 * For Level C, the ANSI "Integer Magnitude-Precision Constraint"
 * must be enforced.
 *
 * CHECK: After calculating the intermediate division result, but
 * before finalizing it, the following check is required:
 *
 * IF LENGTH(TRUNC(intermediate_result)) > DIGITS() THEN
 * RAISE SYNTAX Error 26.11
 *
 * -------------------------------------------------------------------
 * 2. Float Arithmetic (% and // operators on `.float` and `.decimal` types)
 * -------------------------------------------------------------------
 * The current design implements a "Float-First" model:
 *
 * 1. Perform the division using native floating-point arithmetic.
 * 2. Truncate the final result to its integer part.
 *
 * This was chosen over an "Integer-First" model where operands
 * would be truncated to integers *before* the division.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rxsignature.h"
#include "rxvmlinkindex.h"
#include "rxvmmetaindex.h"
#include "rxvmfile.h"
#include "rxvmparse.h"
#include "rxinline_recipe.h"
#include <ctype.h>
#include <limits.h>
#include <locale.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#endif
#ifdef __APPLE__
#include <mach/thread_policy.h>
#include <dlfcn.h>
#endif
#ifndef _MSC_VER
#include <sys/time.h>
#endif
#include <time.h>
#include <stdint.h>
#include <signal.h>
#include "platform.h"
#include "rxas.h"
#include "../binutils/include/rxdefs.h"
#include "../binutils/include/rxflags.h"
#include "../binutils/include/rxjtable.h"
#include "rxastree.h"
#include "rxvmintp.h"
#include "rxvm.h"
#include "rxvmentry.h"
#include "rxvmchannel.h"
/* #include <complex.h> */
#include <signal.h>


#include "rxvmvars.h"
#include "rxvmstem.h"
#include "rxvmplugin_framework.h"
#include "rxvmsock.h"

#if !defined(CREXX_VM_PROFILING) && !defined(CREXX_VM_INSTRUMENTATION_TEST) && \
    !defined(CREXX_VM_SINGLE_THREADED)
#define RXVM_AUTO_JIT 1
#include "jit/rxvm_jit_auto.h"
#endif

#if defined(CREXX_RXVM_JIT_TEST) && defined(NTHREADED) && defined(RXVM_AUTO_JIT)
#define RXVM_RESEARCH_JIT_SWITCH 1
#if !defined(CREXX_RXVM_JIT_DISPATCH_REQUEST) && !defined(CREXX_RXVM_JIT_NO_REQUEST)
#define RXVM_JIT_TRANSITION_REQUEST 1
#endif
#include "../research/rxvm-jit/vm/rxvm_jit_sites.h"
#endif

#ifndef CREXX_VM_NO_CLOCK
#ifdef _MSC_VER
typedef struct rxvm_timeval {
    time_t tv_sec;
    long tv_usec;
} rxvm_timeval;

static int rxvm_get_timeval(rxvm_timeval *time_value) {
    FILETIME file_time;
    ULARGE_INTEGER ticks;
    uint64_t unix_ticks;

    GetSystemTimePreciseAsFileTime(&file_time);
    ticks.LowPart = file_time.dwLowDateTime;
    ticks.HighPart = file_time.dwHighDateTime;
    unix_ticks = ticks.QuadPart - UINT64_C(116444736000000000);
    time_value->tv_sec = (time_t) (unix_ticks / UINT64_C(10000000));
    time_value->tv_usec = (long) ((unix_ticks % UINT64_C(10000000)) / UINT64_C(10));
    return 0;
}

static int rxvm_timezone_seconds(long *seconds) {
    _tzset();
    return _get_timezone(seconds) == 0 ? 0 : -1;
}
static int rxvm_localtime(const time_t *time_value, struct tm *result) {
    return localtime_s(result, time_value) == 0 ? 0 : -1;
}
#define RXVM_TZNAME _tzname
#else
typedef struct timeval rxvm_timeval;

static int rxvm_get_timeval(rxvm_timeval *time_value) {
    return gettimeofday(time_value, NULL);
}

static int rxvm_timezone_seconds(long *seconds) {
    tzset();
    *seconds = timezone;
    return 0;
}
static int rxvm_localtime(const time_t *time_value, struct tm *result) {
#ifdef _WIN32
    return localtime_s(result, time_value) == 0 ? 0 : -1;
#else
    return localtime_r(time_value, result) ? 0 : -1;
#endif
}
#define RXVM_TZNAME tzname
#endif
#endif

typedef char rxvm_execution_slot_must_hold_pointer[
        sizeof(bin_code) >= sizeof(void *) ? 1 : -1];

#if defined(__has_attribute)
#  if __has_attribute(noinline)
#    define RXVM_LABEL_OWNER_NOINLINE __attribute__((noinline))
#  else
#    define RXVM_LABEL_OWNER_NOINLINE
#  endif
#  if __has_attribute(noclone)
#    define RXVM_LABEL_OWNER_NOCLONE __attribute__((noclone))
#  else
#    define RXVM_LABEL_OWNER_NOCLONE
#  endif
#elif defined(__GNUC__)
#  define RXVM_LABEL_OWNER_NOINLINE __attribute__((noinline))
#  define RXVM_LABEL_OWNER_NOCLONE __attribute__((noclone))
#else
#  define RXVM_LABEL_OWNER_NOINLINE
#  define RXVM_LABEL_OWNER_NOCLONE
#endif

#define RXVM_LABEL_OWNER RXVM_LABEL_OWNER_NOINLINE RXVM_LABEL_OWNER_NOCLONE

#if defined(_MSC_VER)
#  define RXVM_HELPER_NOINLINE __declspec(noinline)
#  define RXVM_HELPER_COLD
#  ifndef __builtin_expect
#    define __builtin_expect(expr_, val_) (expr_)
#  endif
#else
#  define RXVM_HELPER_NOINLINE RXVM_LABEL_OWNER_NOINLINE
#  if defined(__has_attribute)
#    if __has_attribute(cold)
#      define RXVM_HELPER_COLD __attribute__((cold))
#    else
#      define RXVM_HELPER_COLD
#    endif
#  elif defined(__GNUC__)
#    define RXVM_HELPER_COLD __attribute__((cold))
#  else
#    define RXVM_HELPER_COLD
#  endif
#endif

#if CREXX_VM_HANDLER_PANEL == 0 || \
        (defined(__GNUC__) && !defined(__clang__) && !defined(_MSC_VER))
#define RXVM_HANDLER_USE_POINTER_FACADE 1
#else
#define RXVM_HANDLER_USE_POINTER_FACADE 0
#endif

#include "rxvmhandlerpolicy.h"

int rxvm_link(rxvm_context *ctx);

#define RXVM_FFORMAT_MAX_FIELD 1000

typedef struct rxvm_parse_span {
    size_t start;
    size_t length;
} rxvm_parse_span;

static void rxvm_parse_words3_spans(const value *source,
                                    rxvm_parse_span spans[3]) {
    const char *text = source->string_value;
    size_t length = source->string_length;
    size_t cursor = 0;
    size_t field;

    for (field = 0; field < 2; field++) {
        while (cursor < length && text[cursor] == ' ') cursor++;
        spans[field].start = cursor;
        while (cursor < length && text[cursor] != ' ') cursor++;
        spans[field].length = cursor - spans[field].start;
        if (cursor < length) cursor++;
    }
    spans[2].start = cursor;
    spans[2].length = length - cursor;
}

static void rxvm_parse_words3_drop_spans(const value *source,
                                         rxvm_parse_span spans[3]) {
    const char *text = source->string_value;
    size_t length = source->string_length;
    size_t cursor = 0;
    size_t field;

    for (field = 0; field < 3; field++) {
        while (cursor < length && text[cursor] == ' ') cursor++;
        spans[field].start = cursor;
        while (cursor < length && text[cursor] != ' ') cursor++;
        spans[field].length = cursor - spans[field].start;
        if (cursor < length) cursor++;
    }
}

static void rxvm_parse_set_span_bytes(value *target,
                                      const char *source,
                                      const rxvm_parse_span *span) {
    set_string(target, (char *)source + span->start, span->length);
}

static size_t rxvm_parse_byte_offset(const value *source, size_t character_offset) {
#ifndef NUTF8
    size_t byte_offset = 0;
    size_t current_character = 0;

    if (character_offset >= source->string_chars) return source->string_length;
#if ASCII_FAST_PATH
    if (source->string_chars == source->string_length) return character_offset;
#endif
    while (current_character < character_offset && byte_offset < source->string_length) {
        byte_offset += utf8codepointcalcsize(source->string_value + byte_offset);
        current_character++;
    }
    return byte_offset;
#else
    return character_offset < source->string_length ? character_offset : source->string_length;
#endif
}

static void rxvm_parse_position2_spans(const value *source,
                                       rxinteger split,
                                       rxvm_parse_span spans[2]) {
    const char *text = source->string_value;
    size_t length = source->string_length;
    size_t character_offset = split > 0 ? (size_t)split : 0;
    size_t cursor = rxvm_parse_byte_offset(source, character_offset);

    spans[0].start = 0;
    spans[0].length = cursor;
    while (cursor < length && text[cursor] == ' ') cursor++;
    spans[1].start = cursor;
    while (cursor < length && text[cursor] != ' ') cursor++;
    spans[1].length = cursor - spans[1].start;
}

static int rxvm_padded_string_compare(const char *left, size_t left_len, const char *right, size_t right_len) {
    size_t max_len = left_len > right_len ? left_len : right_len;
    size_t i;

    for (i = 0; i < max_len; i++) {
        unsigned char left_ch = i < left_len ? (unsigned char) left[i] : (unsigned char) ' ';
        unsigned char right_ch = i < right_len ? (unsigned char) right[i] : (unsigned char) ' ';
        if (left_ch != right_ch) return left_ch > right_ch ? 1 : -1;
    }

    return 0;
}

static int rxvm_trimmed_space_equal(const char *left, size_t left_len, const char *right, size_t right_len) {
    while (left_len > 0 && left[left_len - 1] == ' ') left_len--;
    while (right_len > 0 && right[right_len - 1] == ' ') right_len--;
    while (left_len > 0 && *left == ' ') {
        left++;
        left_len--;
    }
    while (right_len > 0 && *right == ' ') {
        right++;
        right_len--;
    }
    return left_len == right_len && memcmp(left, right, left_len) == 0;
}

/*
 * Reject only a leading byte that cannot begin a strtod subject in the active
 * locale. Numeric and uncertain spans retain the exact current converter.
 * Keep this helper out of line so the loose comparator remains inlineable.
 */
static RXVM_HELPER_NOINLINE int rxvm_loose_string2float(
        double *out, const char *text, size_t length) {
    unsigned char first;
    struct lconv *numeric_locale;

    if (length == 0) return 1;
    first = (unsigned char) text[0];
    if (first >= 0x80 || isspace(first) ||
        (first >= '0' && first <= '9') || first == '+' || first == '-' ||
        first == '.' || first == ',' || first == 'i' || first == 'I' ||
        first == 'n' || first == 'N') {
        return string2float(out, (char *) text, length);
    }

    numeric_locale = localeconv();
    if (numeric_locale && numeric_locale->decimal_point &&
        numeric_locale->decimal_point[0] != '\0' &&
        first == (unsigned char) numeric_locale->decimal_point[0]) {
        return string2float(out, (char *) text, length);
    }
    return 1;
}

static int rxvm_loose_compare_text(const char *left, size_t left_len, const char *right, size_t right_len) {
    double left_number;
    double right_number;
    int left_numeric = rxvm_loose_string2float(&left_number, left, left_len) == 0;
    int right_numeric = rxvm_loose_string2float(&right_number, right, right_len) == 0;

    if (left_numeric && right_numeric) {
        if (left_number > right_number) return 1;
        if (left_number < right_number) return -1;
        return 0;
    }

    return rxvm_padded_string_compare(left, left_len, right, right_len);
}

static int rxvm_loose_compare_values(value *left, value *right) {
    return rxvm_loose_compare_text(left->string_value, left->string_length,
                                   right->string_value, right->string_length);
}

static int rxvm_loose_compare_value_const(value *left, string_constant *right) {
    return rxvm_loose_compare_text(left->string_value, left->string_length,
                                   right->string, right->string_len);
}

static int rxvm_loose_compare_const_value(string_constant *left, value *right) {
    return rxvm_loose_compare_text(left->string, left->string_len,
                                   right->string_value, right->string_length);
}

static char *rxvm_format_buffer_at(char *buffer, size_t buffer_len, size_t used) {
    if (buffer_len == 0) return buffer;
    return buffer + (used < buffer_len ? used : buffer_len - 1);
}

static size_t rxvm_format_buffer_remaining(size_t buffer_len, size_t used) {
    return used < buffer_len ? buffer_len - used : 0;
}

static size_t rxvm_format_append_literal(char *buffer, size_t buffer_len, size_t used, const char *text, size_t text_len) {
    if (buffer_len > 0) {
        size_t offset = used < buffer_len ? used : buffer_len - 1;
        size_t writable = buffer_len - offset;
        if (writable > 0) {
            size_t copy_len;
            writable--;
            copy_len = text_len < writable ? text_len : writable;
            if (copy_len > 0) memcpy(buffer + offset, text, copy_len);
            buffer[offset + copy_len] = 0;
        }
    }
    return used + text_len;
}

static int rxvm_checked_size_add(size_t left, size_t right, size_t *result) {
    if (left > (size_t)-1 - right) return 0;
    *result = left + right;
    return 1;
}

static int rxvm_checked_size_mul(size_t left, size_t right, size_t *result) {
    if (left != 0 && right > (size_t)-1 / left) return 0;
    *result = left * right;
    return 1;
}

static int rxvm_memory_range(size_t length, rxinteger offset_value, size_t width, size_t *offset) {
    size_t local_offset;

    if (offset_value < 0) return 0;
    if ((uintmax_t)offset_value > (uintmax_t)SIZE_MAX) return 0;

    local_offset = (size_t)offset_value;
    if (local_offset > length) return 0;
    if (width > length - local_offset) return 0;

    if (offset) *offset = local_offset;
    return 1;
}

static int rxvm_binary_range(value *buffer, rxinteger offset_value, size_t width, size_t *offset) {
    return rxvm_memory_range(buffer->binary_length, offset_value, width, offset);
}

static int rxvm_rxinteger_to_size(rxinteger value, size_t *result) {
    if (value < 0) return 0;
    if ((uintmax_t)value > (uintmax_t)SIZE_MAX) return 0;
    if (result) *result = (size_t)value;
    return 1;
}

static int rxvm_packed_range(value *buffer,
                             rxinteger item_index,
                             size_t item_width,
                             size_t *offset) {
    size_t index;
    size_t byte_offset;

    if (!rxvm_rxinteger_to_size(item_index, &index)) return 0;
    if (!rxvm_checked_size_mul(index, item_width, &byte_offset)) return 0;
    if (byte_offset > buffer->binary_length) return 0;
    if (item_width > buffer->binary_length - byte_offset) return 0;
    if (offset) *offset = byte_offset;
    return 1;
}

static uint16_t rxvm_bswap16(uint16_t value) {
    return (uint16_t)((value >> 8) | (value << 8));
}

static uint32_t rxvm_bswap32(uint32_t value) {
    return ((value & UINT32_C(0x000000ff)) << 24) |
           ((value & UINT32_C(0x0000ff00)) << 8) |
           ((value & UINT32_C(0x00ff0000)) >> 8) |
           ((value & UINT32_C(0xff000000)) >> 24);
}

static uint64_t rxvm_bswap64(uint64_t value) {
    return ((value & UINT64_C(0x00000000000000ff)) << 56) |
           ((value & UINT64_C(0x000000000000ff00)) << 40) |
           ((value & UINT64_C(0x0000000000ff0000)) << 24) |
           ((value & UINT64_C(0x00000000ff000000)) << 8) |
           ((value & UINT64_C(0x000000ff00000000)) >> 8) |
           ((value & UINT64_C(0x0000ff0000000000)) >> 24) |
           ((value & UINT64_C(0x00ff000000000000)) >> 40) |
           ((value & UINT64_C(0xff00000000000000)) >> 56);
}

#if defined(_WIN32) || defined(__LITTLE_ENDIAN__) || \
    (defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
#define RXVM_HOST_LITTLE_ENDIAN 1
#elif defined(__BIG_ENDIAN__) || \
      (defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define RXVM_HOST_BIG_ENDIAN 1
#endif

static uint64_t rxvm_binary_read_le_bytes(const unsigned char *bytes, size_t offset, size_t width) {
    const unsigned char *source = bytes + offset;
    uint64_t result = 0;
    size_t i;

    if (width == 1) return source[0];
#if defined(RXVM_HOST_LITTLE_ENDIAN)
    if (width == 2) {
        uint16_t value;
        memcpy(&value, source, sizeof(value));
        return value;
    }
    if (width == 4) {
        uint32_t value;
        memcpy(&value, source, sizeof(value));
        return value;
    }
    if (width == 8) {
        uint64_t value;
        memcpy(&value, source, sizeof(value));
        return value;
    }
#elif defined(RXVM_HOST_BIG_ENDIAN)
    if (width == 2) {
        uint16_t value;
        memcpy(&value, source, sizeof(value));
        return rxvm_bswap16(value);
    }
    if (width == 4) {
        uint32_t value;
        memcpy(&value, source, sizeof(value));
        return rxvm_bswap32(value);
    }
    if (width == 8) {
        uint64_t value;
        memcpy(&value, source, sizeof(value));
        return rxvm_bswap64(value);
    }
#endif

    for (i = 0; i < width; i++) {
        result |= ((uint64_t)source[i]) << (i * 8);
    }
    return result;
}

/* The whole opcode is a synchronous driver of the same checked event engine
 * exposed by rxparse.cursor. Its external vector remains live until success;
 * only result slots are written, and dropped spans allocate no strings. */
static rxvm_parse_diagnostic rxvm_parse_plan_execute(value *result,
                                                    value *source,
                                                    const string_constant *plan) {
    rxvm_parse_cursor *cursor;
    rxvm_parse_diagnostic diagnostic;
    size_t results, dynamics, slot, length;
    const char *text;
    int status, classic_numeric;

    /* Section-mode v3 belongs only to the incremental cursor. Refuse before
     * constructing state or changing the whole-opcode result vector. */
    if (plan->string_len >= 2u && (unsigned char)plan->string[1] == 3u)
        return rxvm_parse_diagnose(RXVM_PARSE_INVALID, 0);
    cursor = rxvm_parse_create(source->string_value, source->string_length,
                               (const unsigned char *)plan->string,
                               plan->string_len, &status);
    if (!cursor) return rxvm_parse_diagnose(status, 0);
    results = rxvm_parse_result_count(cursor);
    dynamics = rxvm_parse_external_count(cursor);
    if (dynamics && (results > SIZE_MAX - dynamics ||
                      result->num_attributes < results + dynamics)) {
        status = RXVM_PARSE_INVALID;
        goto done;
    }
    if (!dynamics) set_num_attributes(result, results);
    for (;;) {
        status = rxvm_parse_next(cursor);
        if (status == RXVM_PARSE_FIELD) {
            slot = rxvm_parse_slot(cursor);
            if (slot) {
                status = rxvm_parse_text(cursor, &text, &length);
                if (status < 0) break;
                set_string(result->attributes[slot - 1u], (char *)text, length);
            }
        } else if (status == RXVM_PARSE_INPUT) {
            value *operand = result->attributes[results + rxvm_parse_slot(cursor) - 1u];
            status = rxvm_parse_supply(cursor, operand->string_value, operand->string_length);
            if (status < 0) break;
        } else break;
    }
    if (status == RXVM_PARSE_DONE && result->num_attributes != results)
        set_num_attributes(result, results);
done:
    classic_numeric = rxvm_parse_classic_numeric(cursor);
    rxvm_parse_destroy(cursor);
    if (status < 0) return rxvm_parse_diagnose(status, classic_numeric);
    diagnostic.signal = RXSIGNAL_NONE;
    diagnostic.message = "";
    return diagnostic;
}

static uint64_t rxvm_binary_read_le(const value *buffer, size_t offset, size_t width) {
    return rxvm_binary_read_le_bytes((const unsigned char *)buffer->binary_value, offset, width);
}

static void rxvm_binary_write_le(value *buffer, size_t offset, size_t width, uint64_t data) {
    unsigned char *bytes = (unsigned char *)buffer->binary_value + offset;
    size_t i;

    if (width == 1) {
        bytes[0] = (unsigned char)(data & 0xffu);
        clear_vm_private_flags(buffer);
        return;
    }
#if defined(RXVM_HOST_LITTLE_ENDIAN)
    if (width == 2) {
        uint16_t value = (uint16_t)data;
        memcpy(bytes, &value, sizeof(value));
        clear_vm_private_flags(buffer);
        return;
    }
    if (width == 4) {
        uint32_t value = (uint32_t)data;
        memcpy(bytes, &value, sizeof(value));
        clear_vm_private_flags(buffer);
        return;
    }
    if (width == 8) {
        uint64_t value = data;
        memcpy(bytes, &value, sizeof(value));
        clear_vm_private_flags(buffer);
        return;
    }
#elif defined(RXVM_HOST_BIG_ENDIAN)
    if (width == 2) {
        uint16_t value = rxvm_bswap16((uint16_t)data);
        memcpy(bytes, &value, sizeof(value));
        clear_vm_private_flags(buffer);
        return;
    }
    if (width == 4) {
        uint32_t value = rxvm_bswap32((uint32_t)data);
        memcpy(bytes, &value, sizeof(value));
        clear_vm_private_flags(buffer);
        return;
    }
    if (width == 8) {
        uint64_t value = rxvm_bswap64(data);
        memcpy(bytes, &value, sizeof(value));
        clear_vm_private_flags(buffer);
        return;
    }
#endif

    for (i = 0; i < width; i++) {
        bytes[i] = (unsigned char)((data >> (i * 8)) & 0xffu);
    }
    clear_vm_private_flags(buffer);
}

static rxinteger rxvm_sign_extend_le_value(uint64_t value, unsigned int bits) {
    uint64_t sign_bit = UINT64_C(1) << (bits - 1);
    uint64_t mask = (UINT64_C(1) << bits) - 1;

    value &= mask;
    if ((value & sign_bit) == 0) return (rxinteger)value;
    return -(rxinteger)((~value & mask) + 1);
}

static uintmax_t rxvm_rxinteger_positive_max(void) {
    size_t bits = sizeof(rxinteger) * CHAR_BIT;
    size_t uintmax_bits = sizeof(uintmax_t) * CHAR_BIT;

    if (bits >= uintmax_bits) return UINTMAX_MAX >> 1;
    return (((uintmax_t)1) << (bits - 1)) - 1;
}

static int rxvm_uint32_fits_rxinteger(uint32_t value) {
    return (uintmax_t)value <= rxvm_rxinteger_positive_max();
}

static int rxvm_i64_raw_to_rxinteger(uint64_t raw, rxinteger *result) {
    uintmax_t positive_max = rxvm_rxinteger_positive_max();

    if ((raw & UINT64_C(0x8000000000000000)) == 0) {
        if ((uintmax_t)raw > positive_max) return 0;
        *result = (rxinteger)raw;
        return 1;
    }

    {
        uint64_t magnitude = (~raw) + UINT64_C(1);
        uintmax_t negative_max = positive_max + 1;

        if ((uintmax_t)magnitude > negative_max) return 0;
        if ((uintmax_t)magnitude == negative_max) {
            *result = -((rxinteger)(magnitude - 1)) - 1;
        }
        else {
            *result = -(rxinteger)magnitude;
        }
        return 1;
    }
}

static double rxvm_binary_read_f32_le_bytes(const unsigned char *bytes, size_t offset) {
    uint32_t bits = (uint32_t)rxvm_binary_read_le_bytes(bytes, offset, 4);
    float result;

    memcpy(&result, &bits, sizeof(result));
    return (double)result;
}

static int rxvm_binary_write_f32_le(value *buffer, size_t offset, double value) {
    uint32_t bits;
    float narrowed;

    if (sizeof(narrowed) != sizeof(bits)) return -1;
    narrowed = (float)value;
    memcpy(&bits, &narrowed, sizeof(bits));
    rxvm_binary_write_le(buffer, offset, 4, bits);
    return 0;
}

static double rxvm_binary_read_f64_le(const value *buffer, size_t offset) {
    uint64_t bits = rxvm_binary_read_le(buffer, offset, 8);
    double result;

    memcpy(&result, &bits, sizeof(result));
    return result;
}

static int rxvm_binary_write_f64_le(value *buffer, size_t offset, double value) {
    uint64_t bits;

    if (sizeof(value) != sizeof(bits)) return -1;
    memcpy(&bits, &value, sizeof(bits));
    rxvm_binary_write_le(buffer, offset, 8, bits);
    return 0;
}

static double rxvm_binary_read_f64_le_bytes(const unsigned char *bytes, size_t offset) {
    uint64_t bits = rxvm_binary_read_le_bytes(bytes, offset, 8);
    double result;

    memcpy(&result, &bits, sizeof(result));
    return result;
}

static int rxvm_find_nul_field(const unsigned char *bytes, size_t length, rxinteger offset_value,
                               size_t *offset, size_t *field_length) {
    size_t local_offset;
    size_t i;

    if (!rxvm_memory_range(length, offset_value, 0, &local_offset)) return 0;
    for (i = local_offset; i < length; i++) {
        if (bytes[i] == 0) {
            if (offset) *offset = local_offset;
            if (field_length) *field_length = i - local_offset;
            return 1;
        }
    }
    return 0;
}

static int rxvm_compare_bytes(const unsigned char *left, size_t left_len,
                              const unsigned char *right, size_t right_len) {
    size_t common = left_len < right_len ? left_len : right_len;
    int cmp = common ? memcmp(left, right, common) : 0;

    if (cmp < 0) return -1;
    if (cmp > 0) return 1;
    if (left_len < right_len) return -1;
    if (left_len > right_len) return 1;
    return 0;
}

static int rxvm_jtable_read_header(string_constant *table, unsigned char *algorithm,
                                   uint32_t *key_length, uint32_t *case_count,
                                   uint16_t *header_size) {
    const unsigned char *bytes;

    if (!table || table->string_len < RX_JTABLE_HEADER_SIZE) return 0;
    bytes = (const unsigned char *)table->string;
    *algorithm = bytes[0];
    if (*algorithm < RX_JTABLE_ALG_LINEAR || *algorithm > RX_JTABLE_ALG_ACPH) return 0;
    *header_size = (uint16_t)rxvm_binary_read_le_bytes(bytes, 2, 2);
    if (*header_size < RX_JTABLE_HEADER_SIZE || *header_size > table->string_len) return 0;
    *key_length = (uint32_t)rxvm_binary_read_le_bytes(bytes, 4, 4);
    *case_count = (uint32_t)rxvm_binary_read_le_bytes(bytes, 8, 4);
    if (*case_count == 0) return 0;
    return 1;
}

static int rxvm_jtable_lookup_linear(string_constant *table, const unsigned char *key,
                                     size_t key_length, uint32_t fixed_key_length,
                                     uint32_t case_count, uint16_t header_size,
                                     size_t *target_out) {
    const unsigned char *bytes;
    size_t entries_length;
    size_t entry_offset;
    uint32_t i;

    if (header_size != RX_JTABLE_HEADER_SIZE) return -1;
    if ((size_t)case_count > SIZE_MAX / RX_JTABLE_LINEAR_ENTRY_SIZE) return -1;
    entries_length = (size_t)case_count * RX_JTABLE_LINEAR_ENTRY_SIZE;
    if ((size_t)header_size > SIZE_MAX - entries_length ||
        (size_t)header_size + entries_length > table->string_len) return -1;
    if (fixed_key_length != 0 && key_length != fixed_key_length) return 0;

    bytes = (const unsigned char *)table->string;
    entry_offset = header_size;
    for (i = 0; i < case_count; i++) {
        uint32_t key_offset;
        uint32_t entry_key_length;
        uint32_t target;

        key_offset = (uint32_t)rxvm_binary_read_le_bytes(bytes, entry_offset, 4);
        entry_key_length = (uint32_t)rxvm_binary_read_le_bytes(bytes, entry_offset + 4, 4);
        target = (uint32_t)rxvm_binary_read_le_bytes(bytes, entry_offset + 8, 4);
        if ((size_t)key_offset > table->string_len ||
            (size_t)entry_key_length > table->string_len - (size_t)key_offset) {
            return -1;
        }
        if ((size_t)entry_key_length == key_length &&
            (key_length == 0 || memcmp(bytes + key_offset, key, key_length) == 0)) {
            *target_out = (size_t)target;
            return 1;
        }
        entry_offset += RX_JTABLE_LINEAR_ENTRY_SIZE;
    }
    return 0;
}

static int rxvm_jtable_lookup_openhash(string_constant *table, const unsigned char *key,
                                       size_t key_length, uint32_t fixed_key_length,
                                       uint32_t case_count, uint16_t header_size,
                                       size_t *target_out) {
    const unsigned char *bytes = (const unsigned char *)table->string;
    uint32_t slot_count;
    uint32_t hash;
    size_t slots_length;
    size_t slot;
    size_t probes;

    if (header_size != RX_JTABLE_OPEN_HEADER_SIZE) return -1;
    slot_count = (uint32_t)rxvm_binary_read_le_bytes(bytes, 12, 4);
    if (slot_count < 2u || (slot_count & (slot_count - 1u)) != 0 ||
        case_count > slot_count / 2u) return -1;
    if ((size_t)slot_count > SIZE_MAX / RX_JTABLE_OPEN_SLOT_SIZE) return -1;
    slots_length = (size_t)slot_count * RX_JTABLE_OPEN_SLOT_SIZE;
    if ((size_t)header_size > SIZE_MAX - slots_length ||
        (size_t)header_size + slots_length > table->string_len) return -1;
    if (fixed_key_length != 0 && key_length != fixed_key_length) return 0;

    hash = rx_jtable_hash_bytes(key, key_length);
    slot = hash & (slot_count - 1u);
    for (probes = 0; probes < slot_count; probes++) {
        size_t slot_offset = header_size + slot * RX_JTABLE_OPEN_SLOT_SIZE;
        uint32_t stored_hash = (uint32_t)rxvm_binary_read_le_bytes(bytes, slot_offset, 4);
        uint32_t key_offset = (uint32_t)rxvm_binary_read_le_bytes(bytes, slot_offset + 4, 4);
        uint32_t stored_key_length;

        if (key_offset == RX_JTABLE_OPEN_EMPTY) return 0;
        stored_key_length = (uint32_t)rxvm_binary_read_le_bytes(bytes, slot_offset + 8, 4);
        if ((size_t)key_offset > table->string_len ||
            (size_t)stored_key_length > table->string_len - (size_t)key_offset) return -1;
        if (stored_hash == hash && (size_t)stored_key_length == key_length &&
            (key_length == 0 || memcmp(bytes + key_offset, key, key_length) == 0)) {
            *target_out = (size_t)rxvm_binary_read_le_bytes(bytes, slot_offset + 12, 4);
            return 1;
        }
        slot = (slot + 1u) & (slot_count - 1u);
    }
    return -1;
}

static int rxvm_jtable_lookup_acph(string_constant *table, const unsigned char *key,
                                   size_t key_length, uint32_t fixed_key_length,
                                   uint32_t case_count, uint16_t header_size,
                                   size_t *target_out) {
    const unsigned char *bytes = (const unsigned char *)table->string;
    uint32_t node_offset;
    uint32_t depth;

    if (header_size != RX_JTABLE_ACPH_HEADER_SIZE) return -1;
    if (fixed_key_length != 0 && key_length != fixed_key_length) return 0;
    node_offset = (uint32_t)rxvm_binary_read_le_bytes(bytes, 12, 4);

    for (depth = 0; depth < case_count; depth++) {
        uint32_t column;
        uint16_t slot_count;
        unsigned char prime;
        uint16_t symbol;
        size_t node_length;
        size_t slot_index;
        size_t slot_offset;
        uint16_t stored_symbol;
        unsigned char kind;
        uint32_t value_offset;

        if ((size_t)node_offset > table->string_len ||
            RX_JTABLE_ACPH_NODE_SIZE > table->string_len - (size_t)node_offset) return -1;
        column = (uint32_t)rxvm_binary_read_le_bytes(bytes, node_offset, 4);
        slot_count = (uint16_t)rxvm_binary_read_le_bytes(bytes, node_offset + 4, 2);
        prime = bytes[node_offset + 6];
        if (slot_count == 0 || slot_count > RX_JTABLE_ACPH_SYMBOL_COUNT ||
            (slot_count != RX_JTABLE_ACPH_SYMBOL_COUNT && prime == 0)) return -1;
        node_length = RX_JTABLE_ACPH_NODE_SIZE + (size_t)slot_count * RX_JTABLE_ACPH_SLOT_SIZE;
        if (node_length > table->string_len - (size_t)node_offset) return -1;

        symbol = (size_t)column < key_length ? key[column] : RX_JTABLE_ACPH_END_SYMBOL;
        slot_index = rx_jtable_acph_hash(symbol, prime, slot_count);
        slot_offset = (size_t)node_offset + RX_JTABLE_ACPH_NODE_SIZE +
                      slot_index * RX_JTABLE_ACPH_SLOT_SIZE;
        stored_symbol = (uint16_t)rxvm_binary_read_le_bytes(bytes, slot_offset, 2);
        kind = bytes[slot_offset + 2];
        value_offset = (uint32_t)rxvm_binary_read_le_bytes(bytes, slot_offset + 4, 4);
        if (kind == RX_JTABLE_ACPH_SLOT_EMPTY) return 0;
        if (stored_symbol > RX_JTABLE_ACPH_END_SYMBOL) return -1;
        if (stored_symbol != symbol) return 0;

        if (kind == RX_JTABLE_ACPH_SLOT_LEAF) {
            uint32_t key_offset;
            uint32_t stored_key_length;

            if ((size_t)value_offset > table->string_len ||
                RX_JTABLE_ACPH_LEAF_SIZE > table->string_len - (size_t)value_offset) return -1;
            key_offset = (uint32_t)rxvm_binary_read_le_bytes(bytes, value_offset, 4);
            stored_key_length = (uint32_t)rxvm_binary_read_le_bytes(bytes, value_offset + 4, 4);
            if ((size_t)key_offset > table->string_len ||
                (size_t)stored_key_length > table->string_len - (size_t)key_offset) return -1;
            if ((size_t)stored_key_length != key_length ||
                (key_length != 0 && memcmp(bytes + key_offset, key, key_length) != 0)) return 0;
            *target_out = (size_t)rxvm_binary_read_le_bytes(bytes, value_offset + 8, 4);
            return 1;
        }
        if (kind != RX_JTABLE_ACPH_SLOT_CHILD) return -1;
        node_offset = value_offset;
    }
    return -1;
}

static int rxvm_jtable_lookup_parsed(string_constant *table, const unsigned char *key,
                                     size_t key_length, size_t *target_out,
                                     unsigned char algorithm, uint32_t fixed_key_length,
                                     uint32_t case_count, uint16_t header_size) {
    switch (algorithm) {
        case RX_JTABLE_ALG_LINEAR:
            return rxvm_jtable_lookup_linear(table, key, key_length, fixed_key_length,
                                             case_count, header_size, target_out);
        case RX_JTABLE_ALG_OPENHASH:
            return rxvm_jtable_lookup_openhash(table, key, key_length, fixed_key_length,
                                               case_count, header_size, target_out);
        case RX_JTABLE_ALG_ACPH:
            return rxvm_jtable_lookup_acph(table, key, key_length, fixed_key_length,
                                           case_count, header_size, target_out);
        default:
            return -1;
    }
}

static int rxvm_jtable_lookup(string_constant *table, const unsigned char *key,
                              size_t key_length, size_t *target_out) {
    unsigned char algorithm;
    uint32_t fixed_key_length;
    uint32_t case_count;
    uint16_t header_size;

    if (!rxvm_jtable_read_header(table, &algorithm, &fixed_key_length, &case_count, &header_size)) return -1;
    return rxvm_jtable_lookup_parsed(table, key, key_length, target_out, algorithm,
                                     fixed_key_length, case_count, header_size);
}

static int rxvm_binary_field_is_valid_utf8(const void *bytes, size_t length) {
#ifndef NUTF8
    return validate_utf8_bytes(bytes, length, 0) == 0;
#else
    (void)bytes;
    (void)length;
    return 1;
#endif
}

static int rxvm_utf8_is_boundary(const char *bytes, size_t length, size_t offset) {
#ifndef NUTF8
    if (offset > length) return 0;
    if (offset == length) return 1;
    return (((unsigned char)bytes[offset] & 0xc0u) != 0x80u);
#else
    (void)bytes;
    return offset <= length;
#endif
}

static int rxvm_string_const_slice(string_constant *source, rxinteger offset_value, size_t requested_chars,
                                  size_t *offset, size_t *byte_length) {
    size_t local_offset;

    if (!rxvm_memory_range(source->string_len, offset_value, 0, &local_offset)) return 0;

#ifndef NUTF8
    if (!rxvm_utf8_is_boundary(source->string, source->string_len, local_offset)) return -1;

    {
        size_t pos = local_offset;
        size_t i;

        for (i = 0; i < requested_chars; i++) {
            size_t step;
            if (pos >= source->string_len) return 0;
            step = utf8codepointcalcsize(source->string + pos);
            if (step > source->string_len - pos) return -1;
            pos += step;
        }

        if (offset) *offset = local_offset;
        if (byte_length) *byte_length = pos - local_offset;
        return 1;
    }
#else
    if (requested_chars > source->string_len - local_offset) return 0;
    if (offset) *offset = local_offset;
    if (byte_length) *byte_length = requested_chars;
    return 1;
#endif
}

static int rxvm_format_parse_field_number(const char **cursor, const char *end, int *present, int *value) {
    const char *p = *cursor;
    int parsed_value = 0;

    *present = 0;
    while (p < end && *p >= '0' && *p <= '9') {
        int digit = *p - '0';
        *present = 1;
        if (parsed_value <= (RXVM_FFORMAT_MAX_FIELD - digit) / 10) {
            parsed_value = parsed_value * 10 + digit;
        }
        else {
            parsed_value = RXVM_FFORMAT_MAX_FIELD;
        }
        p++;
    }
    *value = parsed_value;
    *cursor = p;
    return 1;
}

static int rxvm_format_is_float_conversion(char ch) {
    return ch == 'a' || ch == 'A' ||
           ch == 'e' || ch == 'E' ||
           ch == 'f' || ch == 'F' ||
           ch == 'g' || ch == 'G';
}

static int rxvm_format_parse_float_conversion(const char *format,
                                              size_t format_len,
                                              size_t percent_index,
                                              size_t *next_index,
                                              int *width_present,
                                              int *width,
                                              int *precision_present,
                                              int *precision,
                                              char *conversion) {
    const char *p = format + percent_index + 1;
    const char *end = format + format_len;

    if (p >= end) return 0;
    if (*p == '*') return 0;

    rxvm_format_parse_field_number(&p, end, width_present, width);

    if (p < end && *p == '.') {
        p++;
        *precision_present = 1;
        *precision = 0;
        if (p < end && *p == '*') return 0;
        rxvm_format_parse_field_number(&p, end, precision_present, precision);
        *precision_present = 1;
    }
    else {
        *precision_present = 0;
        *precision = 0;
    }

    if (p >= end || !rxvm_format_is_float_conversion(*p)) return 0;
    *conversion = *p++;
    *next_index = (size_t)(p - format);
    return 1;
}

static size_t rxvm_format_append_double(char *buffer,
                                        size_t buffer_len,
                                        size_t used,
                                        int width_present,
                                        int width,
                                        int precision_present,
                                        int precision,
                                        char conversion,
                                        double value) {
    char *out = rxvm_format_buffer_at(buffer, buffer_len, used);
    size_t remaining = rxvm_format_buffer_remaining(buffer_len, used);
    int written = -1;

#define RXVM_APPEND_DOUBLE_CASE(ch, no_width, with_width, with_precision, with_width_precision) \
    case ch: \
        if (width_present && precision_present) written = snprintf(out, remaining, with_width_precision, width, precision, value); \
        else if (width_present) written = snprintf(out, remaining, with_width, width, value); \
        else if (precision_present) written = snprintf(out, remaining, with_precision, precision, value); \
        else written = snprintf(out, remaining, no_width, value); \
        break

    switch (conversion) {
        RXVM_APPEND_DOUBLE_CASE('a', "%a", "%*a", "%.*a", "%*.*a");
        RXVM_APPEND_DOUBLE_CASE('A', "%A", "%*A", "%.*A", "%*.*A");
        RXVM_APPEND_DOUBLE_CASE('e', "%e", "%*e", "%.*e", "%*.*e");
        RXVM_APPEND_DOUBLE_CASE('E', "%E", "%*E", "%.*E", "%*.*E");
        RXVM_APPEND_DOUBLE_CASE('f', "%f", "%*f", "%.*f", "%*.*f");
        RXVM_APPEND_DOUBLE_CASE('F', "%F", "%*F", "%.*F", "%*.*F");
        RXVM_APPEND_DOUBLE_CASE('g', "%g", "%*g", "%.*g", "%*.*g");
        RXVM_APPEND_DOUBLE_CASE('G', "%G", "%*G", "%.*G", "%*.*G");
        default:
            break;
    }

#undef RXVM_APPEND_DOUBLE_CASE

    return written < 0 ? used : used + (size_t)written;
}

static size_t rxvm_format_float_with_checked_format(char *buffer,
                                                    size_t buffer_len,
                                                    const char *format,
                                                    double value) {
    size_t format_len;
    size_t i = 0;
    size_t used = 0;
    int converted = 0;

    if (buffer_len > 0) buffer[0] = 0;
    if (!format) return 0;

    format_len = strlen(format);
    while (i < format_len) {
        if (format[i] != '%') {
            used = rxvm_format_append_literal(buffer, buffer_len, used, format + i, 1);
            i++;
            continue;
        }

        if (i + 1 < format_len && format[i + 1] == '%') {
            used = rxvm_format_append_literal(buffer, buffer_len, used, "%", 1);
            i += 2;
            continue;
        }

        if (!converted) {
            size_t next_index;
            int width_present;
            int width;
            int precision_present;
            int precision;
            char conversion;

            if (rxvm_format_parse_float_conversion(format,
                                                   format_len,
                                                   i,
                                                   &next_index,
                                                   &width_present,
                                                   &width,
                                                   &precision_present,
                                                   &precision,
                                                   &conversion)) {
                used = rxvm_format_append_double(buffer,
                                                 buffer_len,
                                                 used,
                                                 width_present,
                                                 width,
                                                 precision_present,
                                                 precision,
                                                 conversion,
                                                 value);
                converted = 1;
                i = next_index;
                continue;
            }
        }

        used = rxvm_format_append_literal(buffer, buffer_len, used, format + i, format_len - i);
        break;
    }

    return used;
}

static int rxvm_insert_attributes_checked(value *array, rxinteger index, rxinteger count) {
    size_t insert_index;
    size_t insert_count;

    if (!array || index < 0 || count < 0) return -1;

    insert_index = (size_t)index;
    insert_count = (size_t)count;
    if (insert_index > array->num_attributes) return -1;
    if (insert_count > SIZE_MAX - array->num_attributes) return -1;

    insert_attributes(array, insert_index, insert_count);
    return 0;
}

static int rxvm_insert_attributes1_checked(value *array, rxinteger index, rxinteger count) {
    if (index <= 0) return -1;
    return rxvm_insert_attributes_checked(array, index - 1, count);
}

static int rxvm_delete_attributes_checked(value *array, rxinteger index, rxinteger count) {
    size_t delete_index;
    size_t delete_count;

    if (!array || index < 0 || count < 0) return -1;

    delete_index = (size_t)index;
    delete_count = (size_t)count;
    if (delete_count == 0) {
        if (delete_index > array->num_attributes) return -1;
        return 0;
    }
    if (delete_index >= array->num_attributes) return -1;
    if (delete_count > array->num_attributes - delete_index) return -1;

    delete_attributes(array, delete_index, delete_count);
    return 0;
}

static int rxvm_delete_attributes1_checked(value *array, rxinteger index, rxinteger count) {
    if (index <= 0) return -1;
    return rxvm_delete_attributes_checked(array, index - 1, count);
}

enum {
    RXVM_FRAME_REFERENCE_DIRTY = 1u,
    RXVM_FRAME_REFERENCE_CHAIN_COVERED = 2u
};

static void rxvm_mark_reference_lifetime_ancestors(stack_frame *frame) {
#ifdef CREXX_VM_PROFILING
    size_t writes = 0;
#endif
    /* Borrowed storage can belong to any active ancestor. A covered frame
     * already has its whole parent chain marked for owned-backing retirement.
     * Parent links are fixed for each activation and retirement is LIFO. */
    while (frame && !(frame->reference_lifetime_flags & RXVM_FRAME_REFERENCE_CHAIN_COVERED)) {
        frame->reference_lifetime_flags =
                RXVM_FRAME_REFERENCE_DIRTY | RXVM_FRAME_REFERENCE_CHAIN_COVERED;
#ifdef CREXX_VM_PROFILING
        writes++;
#endif
        frame = frame->parent;
    }
#ifdef CREXX_VM_PROFILING
    rxvm_profile_record_reference_ancestors(writes, frame != NULL);
#endif
}

static rxvm_ref_owner_kind rxvm_reference_owner_kind_for_storage(stack_frame *frame,
                                                                 size_t register_index,
                                                                 value *storage,
                                                                 void **owner) {
    size_t i;
    size_t locals;
    size_t globals;
    int found_base_storage = 0;

    if (owner) *owner = frame;
    if (!frame || !storage || !frame->procedure) return RXVM_REF_OWNER_NONE;

    locals = (size_t)frame->procedure->locals;
    globals = frame->procedure->binarySpace ? (size_t)frame->procedure->binarySpace->globals : 0;

    for (i = 0; i < frame->number_locals; i++) {
        if (frame->baselocals[i] == storage) {
            register_index = i;
            found_base_storage = 1;
            break;
        }
    }

    if (!found_base_storage) {
        if (owner) *owner = 0;
        return RXVM_REF_ATTRIBUTE;
    }

    if (register_index < locals) {
        size_t owned = (size_t)rxvm_owned_local_count(frame->procedure);
        if (register_index >= owned) {
            const proc_runtime *definition = rxvm_private_binding_owner(frame->procedure);
            if (owner) *owner = definition->inlined_private[register_index - owned].provider;
            return RXVM_REF_GLOBAL;
        }
        return RXVM_REF_LOCAL;
    }
    if (register_index < locals + globals) {
        if (owner) *owner = frame->procedure->binarySpace ? frame->procedure->binarySpace->module : 0;
        return RXVM_REF_GLOBAL;
    }
    if (register_index < frame->number_locals) return RXVM_REF_ARGUMENT;

    return RXVM_REF_ATTRIBUTE;
}

static rxvm_reference_cell *rxvm_reference_payload_cell(value *reference_value) {
    if (!reference_value) return 0;
    return reference_value->reference_payload;
}

static void rxvm_release_frame_reference_lifetimes(stack_frame *frame) {
    size_t i;
    size_t globals;
    size_t a0_index;
#ifdef CREXX_VM_PROFILING
    rxvm_profile_state *profile = rxvm_profile_reference_cleanup_scope();
    rxvm_profile_reference_walk counts = {0};
    rxvm_profile_reference_walk *walk = profile ? &counts : NULL;
#endif

    if (!frame || !frame->procedure ||
        !(frame->reference_lifetime_flags & RXVM_FRAME_REFERENCE_DIRTY)) {
#ifdef CREXX_VM_PROFILING
        if (profile && frame && frame->procedure)
            rxvm_profile_record_reference_frame(profile, NULL, 0, NULL);
#endif
        return;
    }

    for (i = 0; i < (size_t)rxvm_owned_local_count(frame->procedure); i++) {
#ifdef CREXX_VM_PROFILING
        rxvm_reference_lifetime_walk(frame->baselocals[i], walk);
#else
        release_value_reference_lifetime(frame->baselocals[i]);
#endif
    }

    globals = frame->procedure->binarySpace ? (size_t)frame->procedure->binarySpace->globals : 0;
    a0_index = (size_t)frame->procedure->locals + globals;
    if (a0_index < frame->number_locals) {
#ifdef CREXX_VM_PROFILING
        rxvm_reference_lifetime_walk(frame->baselocals[a0_index], walk);
#else
        release_value_reference_lifetime(frame->baselocals[a0_index]);
#endif
    }
#ifdef CREXX_VM_PROFILING
    if (profile)
        rxvm_profile_record_reference_frame(profile, frame->procedure,
                                            i + (a0_index < frame->number_locals), walk);
#endif

    frame->reference_lifetime_flags = 0;
}

#ifdef RXVM_RESEARCH_JIT_SWITCH
RX_INLINE void rxvm_bind_reference_cell(stack_frame *frame, value *destination,
                                         rxvm_reference_cell *cell, int frame_owner) {
    if (frame_owner) frame->reference_lifetime_flags |= RXVM_FRAME_REFERENCE_DIRTY;
    else rxvm_mark_reference_lifetime_ancestors(frame);
    clear_value_contents(destination);
    rxvm_reference_value_set_payload(destination, cell);
}
#define RXVM_BIND_MKREF(frame_, destination_, cell_, frame_owner_)             \
    rxvm_bind_reference_cell(frame_, destination_, cell_, frame_owner_);
#else
#define RXVM_BIND_MKREF(frame_, destination_, cell_, frame_owner_)             \
    if (frame_owner_) {                                                        \
        frame_->reference_lifetime_flags |= RXVM_FRAME_REFERENCE_DIRTY;        \
    } else {                                                                  \
        rxvm_mark_reference_lifetime_ancestors(frame_);                         \
    }                                                                         \
    clear_value_contents(destination_);                                        \
    rxvm_reference_value_set_payload(destination_, cell_);
#endif

/* This defines the expected max number of args - if a call has more args than
 * this then an oversized block will be malloced
 * In terms of memory usage / waste each one is only 2 x pointer size */
#define NOMINAL_NUM_ARGS 20

/* Define this to use a safe stack frame recycling mechanism - zeros registers in the stack frame */
/*#define SAFE_RECYCLED_STACKFRAMES*/
#undef SAFE_RECYCLED_STACKFRAMES
#if defined(SAFE_RECYCLED_STACKFRAMES) || RXOP_CALL_FRAME_REUSED_LOCALS_CLEAR != 0
#error "Update the native CALL frame-preparation contract for recycled local clearing"
#endif

/* Misc. Utilities here */
static string_constant *get_runtime_string_constant(module *mod, size_t offset);

static void *rxvm_internal_alloc(size_t size) {
    return rxvm_memory_alloc_bytes(0, size);
}

static void rxvm_internal_free(void *pointer) {
    (void)rxvm_memory_release(pointer);
}

static value *decimal_literal_value(decplugin *decimal, const char *literal) {
    value *literal_value = value_f();
    decimal->decimalFromString(decimal, literal_value, literal);
    return literal_value;
}

static void free_decimal_literal_value(value *literal_value) {
    value_free(literal_value);
}

/* Integer arithmetic must truncate an unrounded quotient, not DDIV's
 * rounded value. Use the existing opaque plugin API and a temporary context;
 * no plugin ABI/opcode changes and no backend representation assumptions. */
static value *decimal_integer_literal_value(decplugin *decimal, const char *text) {
    numeric_context *saved = decimal->num_context;
    numeric_context work;
    value *number;
    size_t length = strlen(text);
    if (!saved || saved->standard != NUMERIC_STANDARD_CLASSIC || length > INT_MAX)
        return decimal_literal_value(decimal, text);
    work = *saved;
    if ((size_t)work.digits < length) work.digits = (int)length;
    decimal->num_context = &work;
    decimal->syncNumericContext(decimal);
    number = decimal_literal_value(decimal, text);
    decimal->num_context = saved;
    decimal->syncNumericContext(decimal);
    return number;
}

static int decimal_integer_guard_value(decplugin *decimal, value *prepared,
                                       const value *input, int digits) {
    size_t capacity = decimal->getRequiredStringSize(decimal, input);
    char *coefficient;
    char *text;
    rxinteger exponent;
    size_t i, out = 0, count = 0;
    if (capacity > SIZE_MAX - 48) RX_PANIC_OOM("decimal integer operand", capacity, "guard digits");
    coefficient = malloc(capacity);
    text = malloc(capacity + 48);
    if (!coefficient || !text) RX_PANIC_OOM("decimal integer operand", capacity, "guard digits");
    decimal->decimalExtract(decimal, coefficient, &exponent, (value *)input);
    if (decimal->base.signal_number) goto done;
    i = 0;
    if (coefficient[i] == '-' || coefficient[i] == '+') text[out++] = coefficient[i++];
    while (coefficient[i] && count < (size_t)digits + 1) {
        unsigned char ch = (unsigned char)coefficient[i++];
        if (ch == '.') continue;
        if (ch < '0' || ch > '9') {
            decimal->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
            decimal->base.signal_string = "Non-finite Classic integer operand";
            goto done;
        }
        if (count == 1) text[out++] = '.';
        text[out++] = (char)ch;
        count++;
    }
    snprintf(text + out, capacity + 48 - out, "E%lld", (long long)exponent);
    decimal->decimalFromString(decimal, prepared, text);
 done:
    free(coefficient);
    free(text);
    return decimal->base.signal_number == 0;
}

static void decimal_integer_arithmetic(decplugin *decimal, value *result,
                                       const value *left, const value *right,
                                       int remainder) {
    numeric_context *saved = decimal->num_context;
    numeric_context work_context;
    int classic = saved && saved->standard == NUMERIC_STANDARD_CLASSIC;
    value *prepared_left = NULL, *prepared_right = NULL;
    value *quotient = value_f(), *product = value_f(), *zero = value_f();
    int original_digits = saved ? saved->digits : (int)decimal->getDigits(decimal);
    decimal->base.signal_number = 0;
    decimal->base.signal_string = NULL;
    if (classic) {
        work_context = *saved;
        if (original_digits > (INT_MAX - 3) / 2) {
            decimal->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
            decimal->base.signal_string = "Classic integer work precision exceeds supported range";
            goto done;
        }
        work_context.digits = original_digits * 2 + 3;
        work_context.fuzz = 0;
        decimal->num_context = &work_context;
        decimal->syncNumericContext(decimal);
        prepared_left = value_f();
        prepared_right = value_f();
        if (!decimal_integer_guard_value(decimal, prepared_left, left, original_digits) ||
            !decimal_integer_guard_value(decimal, prepared_right, right, original_digits)) goto done;
        left = prepared_left;
        right = prepared_right;
    }
    decimal->decimalDiv(decimal, quotient, left, right);
    /* Preserve the first error; a later truncate/multiply must not erase it. */
    if (decimal->base.signal_number) goto done;
    decimal->decimalTruncate(decimal, quotient, quotient);
    if (decimal->base.signal_number) goto done;
    if (classic) {
        size_t capacity = decimal->getRequiredStringSize(decimal, quotient);
        char *coefficient = malloc(capacity);
        rxinteger exponent;
        if (!coefficient) RX_PANIC_OOM("decimal integer result", capacity, "DIGITS limit");
        decimal->decimalExtract(decimal, coefficient, &exponent, quotient);
        free(coefficient);
        if (decimal->base.signal_number) goto done;
        if (!decimal->decimalIsZero(decimal, quotient) && exponent >= original_digits) {
            decimal->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
            decimal->base.signal_string = "Classic integer quotient exceeds NUMERIC DIGITS";
            goto done;
        }
    }
    if (remainder) {
        decimal->decimalMul(decimal, product, quotient, right);
        if (decimal->base.signal_number) goto done;
        decimal->decimalSub(decimal, quotient, left, product);
        if (decimal->base.signal_number) goto done;
    }
    decimal->num_context = saved;
    decimal->syncNumericContext(decimal);
    decimal->decimalFromInt(decimal, zero, 0);
    decimal->decimalAdd(decimal, result, quotient, zero);
 done:
    decimal->num_context = saved;
    decimal->syncNumericContext(decimal);
    if (prepared_left) value_free(prepared_left);
    if (prepared_right) value_free(prepared_right);
    value_free(quotient);
    value_free(product);
    value_free(zero);
}

static char *build_runtime_member_name(const char *class_name, size_t class_name_length,
                                       const char *member_name, size_t member_name_length) {
    char *proc_name;

    proc_name = rxvm_internal_alloc(
            class_name_length + member_name_length + 2);
    if (!proc_name) return 0;

    memcpy(proc_name, class_name, class_name_length);
    proc_name[class_name_length] = '.';
    memcpy(proc_name + class_name_length + 1, member_name, member_name_length);
    proc_name[class_name_length + member_name_length + 1] = 0;

    return proc_name;
}

static int compare_runtime_name(const char *left, size_t left_length,
                                const char *right, size_t right_length) {
    size_t min_length;
    int cmp;

    if (!left && !right) return 0;
    if (!left) return -1;
    if (!right) return 1;

    min_length = left_length < right_length ? left_length : right_length;
    cmp = memcmp(left, right, min_length);
    if (cmp) return cmp;
    if (left_length < right_length) return -1;
    if (left_length > right_length) return 1;
    return 0;
}

static char *dup_runtime_name(const char *name, size_t name_length) {
    char *copy;

    copy = rxvm_internal_alloc(name_length + 1);
    if (!copy) return 0;

    memcpy(copy, name, name_length);
    copy[name_length] = 0;
    return copy;
}

static char *build_interface_factory_error(const char *prefix,
                                           const char *interface_name,
                                           size_t interface_name_length) {
    size_t prefix_length;
    char *buffer;

    prefix_length = strlen(prefix);
    buffer = rxvm_internal_alloc(prefix_length + interface_name_length + 1);
    if (!buffer) return 0;

    memcpy(buffer, prefix, prefix_length);
    memcpy(buffer + prefix_length, interface_name, interface_name_length);
    buffer[prefix_length + interface_name_length] = 0;
    return buffer;
}

static int runtime_type_name_is_builtin(const char *type_name, size_t type_name_length) {
    static const char *builtins[] = {
            ".boolean", ".int", ".float", ".decimal", ".string",
            ".binary", ".object", ".void", ".unknown", 0
    };
    size_t i;

    if (!type_name) return 0;

    for (i = 0; builtins[i]; i++) {
        if (strlen(builtins[i]) == type_name_length &&
            memcmp(builtins[i], type_name, type_name_length) == 0) {
            return 1;
        }
    }

    return 0;
}

static int runtime_type_name_is_object_contract(const char *type_name, size_t type_name_length) {
    static const char object_name[] = ".object";
    size_t i;

    if (!type_name || type_name_length != sizeof(object_name) - 1) return 0;
    for (i = 0; i < sizeof(object_name) - 1; i++) {
        if (tolower((unsigned char)type_name[i]) != object_name[i]) return 0;
    }
    return 1;
}

static char *runtime_normalize_type_name(const char *type_name, size_t type_name_length) {
    size_t i;
    size_t out_length;
    char *normalized;
    size_t out_index;
    size_t start;

    if (!type_name) return 0;
    if (runtime_type_name_is_object_contract(type_name, type_name_length)) {
        return dup_runtime_name(".object", sizeof(".object") - 1u);
    }
    if (runtime_type_name_is_builtin(type_name, type_name_length)) {
        return dup_runtime_name(type_name, type_name_length);
    }

    start = (type_name_length > 0 && type_name[0] == '.') ? 1 : 0;
    normalized = rxvm_internal_alloc(type_name_length + 1);
    if (!normalized) return 0;

    out_index = 0;
    for (i = start; i < type_name_length; i++) {
        if (i + 1 < type_name_length &&
            ((type_name[i] == ':' && type_name[i + 1] == ':') ||
             (type_name[i] == '.' && type_name[i + 1] == '.'))) {
            normalized[out_index++] = '.';
            i++;
        } else {
            normalized[out_index++] = type_name[i];
        }
    }

    out_length = out_index;
    normalized[out_length] = 0;
    return normalized;
}

static char *runtime_internal_type_to_source_name(const char *type_name, size_t type_name_length) {
    size_t dots = 0;
    size_t i;
    char *source_name;
    size_t out_index;

    if (!type_name) return 0;
    if (runtime_type_name_is_builtin(type_name, type_name_length)) {
        return dup_runtime_name(type_name, type_name_length);
    }

    for (i = 0; i < type_name_length; i++) {
        if (type_name[i] == '.') dots++;
    }

    source_name = rxvm_internal_alloc(type_name_length + dots + 2);
    if (!source_name) return 0;

    out_index = 0;
    source_name[out_index++] = '.';
    for (i = 0; i < type_name_length; i++) {
        if (type_name[i] == '.') {
            source_name[out_index++] = '.';
            source_name[out_index++] = '.';
        } else {
            source_name[out_index++] = type_name[i];
        }
    }
    source_name[out_index] = 0;

    return source_name;
}

static const char *runtime_value_type_name(const value *object_value,
                                           size_t *type_name_length) {
    if (type_name_length) *type_name_length = 0u;
    if (!object_value || !object_value->object_type) return 0;
    if (type_name_length) {
        *type_name_length = object_value->object_type->name_length;
    }
    return object_value->object_type->name;
}

typedef enum runtime_contract_kind {
    RUNTIME_CONTRACT_UNKNOWN = 0,
    RUNTIME_CONTRACT_CLASS,
    RUNTIME_CONTRACT_INTERFACE
} runtime_contract_kind;

static runtime_contract_kind runtime_lookup_contract_kind(rxvm_context *context,
                                                          const char *type_name,
                                                          size_t type_name_length) {
    size_t mod_index;

    if (!context || !type_name || !type_name_length) return RUNTIME_CONTRACT_UNKNOWN;

    for (mod_index = 0; mod_index < context->num_modules; mod_index++) {
        module *mod = context->modules[mod_index];
        int meta_ix = mod->meta_head;

        while (meta_ix != -1) {
            meta_entry *meta = (meta_entry *) (mod->segment.const_pool + meta_ix);

            if (meta->base.type == META_CLASS || meta->base.type == META_INTERFACE) {
                size_t symbol_index = 0;
                string_constant *symbol_name;

                if (meta->base.type == META_CLASS) {
                    symbol_index = ((meta_class_constant *) meta)->symbol;
                } else {
                    symbol_index = ((meta_interface_constant *) meta)->symbol;
                }

                symbol_name = get_runtime_string_constant(mod, symbol_index);
                if (symbol_name &&
                    symbol_name->string_len == type_name_length &&
                    memcmp(symbol_name->string, type_name, type_name_length) == 0) {
                    return meta->base.type == META_CLASS ? RUNTIME_CONTRACT_CLASS : RUNTIME_CONTRACT_INTERFACE;
                }
            }

            meta_ix = meta->next;
        }
    }

    return RUNTIME_CONTRACT_UNKNOWN;
}

static int runtime_value_matches_object_type(rxvm_context *context,
                                             value *object_value,
                                             const char *type_name,
                                             size_t type_name_length) {
    char *normalized_type_name;
    const char *object_type_name;
    size_t object_type_name_length;
    runtime_contract_kind kind;
    int matches;

    if (!object_value || !type_name || !type_name_length) return 0;
    if (context->link_dirty || context->interface_method_registry_dirty || context->interface_factory_registry_dirty) {
        rxvm_link(context);
    }

    normalized_type_name = runtime_normalize_type_name(type_name, type_name_length);
    if (!normalized_type_name) return 0;

    if (runtime_type_name_is_object_contract(normalized_type_name, strlen(normalized_type_name))) {
        rxvm_internal_free(normalized_type_name);
        return object_value->object_type != 0;
    }

    if (runtime_type_name_is_builtin(normalized_type_name, strlen(normalized_type_name))) {
        rxvm_internal_free(normalized_type_name);
        return 0;
    }

    matches = 0;
    object_type_name = runtime_value_type_name(object_value,
                                               &object_type_name_length);
    if (object_type_name && object_type_name_length > 0) {
        kind = runtime_lookup_contract_kind(context, normalized_type_name, strlen(normalized_type_name));
        if (kind == RUNTIME_CONTRACT_INTERFACE) {
            matches = rxvm_link_index_class_implements(context, 0,
                                                         object_type_name,
                                                         object_type_name_length,
                                                         normalized_type_name,
                                                         strlen(normalized_type_name));
        } else {
            matches = (object_type_name_length == strlen(normalized_type_name) &&
                       memcmp(object_type_name, normalized_type_name,
                              object_type_name_length) == 0);
        }
    }

    rxvm_internal_free(normalized_type_name);
    return matches;
}

static char *build_runtime_cast_error(value *object_value,
                                      const char *target_type_name,
                                      size_t target_type_name_length) {
    char *target_source_name;
    char *source_type_name;
    char *buffer;
    size_t buffer_length;
    const char *object_type_name;
    size_t object_type_name_length;

    target_source_name = runtime_internal_type_to_source_name(target_type_name, target_type_name_length);
    if (!target_source_name) return 0;

    object_type_name = runtime_value_type_name(object_value,
                                               &object_type_name_length);
    if (object_type_name && object_type_name_length > 0) {
        source_type_name = runtime_internal_type_to_source_name(object_type_name,
                                                                object_type_name_length);
    } else {
        source_type_name = dup_runtime_name(
                ".object", sizeof(".object") - 1u);
    }

    if (!source_type_name) {
        rxvm_internal_free(target_source_name);
        return 0;
    }

    buffer_length = strlen("Cannot cast ") + strlen(source_type_name) + strlen(" to ") + strlen(target_source_name) + 1;
    buffer = rxvm_internal_alloc(buffer_length);
    if (buffer) {
        snprintf(buffer, buffer_length, "Cannot cast %s to %s", source_type_name, target_source_name);
    }
    rxvm_internal_free(source_type_name);
    rxvm_internal_free(target_source_name);
    return buffer;
}

static char *build_runtime_uninitialized_object_error(value *object_value) {
    char *source_type_name;
    char *buffer;
    size_t buffer_length;
    const char *object_type_name;
    size_t object_type_name_length;

    object_type_name = runtime_value_type_name(object_value,
                                               &object_type_name_length);
    if (object_type_name && object_type_name_length > 0) {
        source_type_name = runtime_internal_type_to_source_name(object_type_name,
                                                                object_type_name_length);
    } else {
        source_type_name = dup_runtime_name(
                ".object", sizeof(".object") - 1u);
    }
    if (!source_type_name) return 0;

    buffer_length = strlen("Object ") + strlen(source_type_name) + strlen(" is not initialized") + 1;
    buffer = rxvm_internal_alloc(buffer_length);
    if (buffer) {
        snprintf(buffer, buffer_length, "Object %s is not initialized", source_type_name);
    }
    rxvm_internal_free(source_type_name);
    return buffer;
}

static void clear_runtime_interface_factories(rxvm_context *context) {
    size_t i;

    if (!context || !context->interface_factories) {
        if (context) {
            context->num_interface_factories = 0;
            context->interface_factory_capacity = 0;
        }
        return;
    }

    for (i = 0; i < context->num_interface_factories; i++) {
        rxvm_internal_free(context->interface_factories[i].interface_name);
        rxvm_internal_free(context->interface_factories[i].factory_name);
        rxvm_internal_free(context->interface_factories[i].descriptor);
        rx_sig_free(&context->interface_factories[i].signature);
        rxvm_internal_free(context->interface_factories[i].class_name);
    }

    (void)rxvm_memory_release(context->interface_factories);
    context->interface_factories = 0;
    context->num_interface_factories = 0;
    context->interface_factory_capacity = 0;
}

static void clear_runtime_interface_methods(rxvm_context *context) {
    size_t i;

    if (!context || !context->interface_methods) {
        if (context) {
            context->num_interface_methods = 0;
            context->interface_method_capacity = 0;
        }
        return;
    }

    for (i = 0; i < context->num_interface_methods; i++) {
        rxvm_internal_free(context->interface_methods[i].class_name);
        rxvm_internal_free(context->interface_methods[i].descriptor);
    }

    (void)rxvm_memory_release(context->interface_methods);
    context->interface_methods = 0;
    context->num_interface_methods = 0;
    context->interface_method_capacity = 0;
}

static int compare_runtime_interface_method_entries(const void *left_value,
                                                    const void *right_value) {
    const rxvm_interface_method_entry *left = left_value;
    const rxvm_interface_method_entry *right = right_value;
    int result;

    result = compare_runtime_name(left->class_name, left->class_name_length,
                                  right->class_name, right->class_name_length);
    if (result) return result;
    return compare_runtime_name(left->descriptor, left->descriptor_length,
                                right->descriptor, right->descriptor_length);
}

static int compare_runtime_interface_method_key(const char *class_name,
                                                size_t class_name_length,
                                                const char *descriptor,
                                                size_t descriptor_length,
                                                const rxvm_interface_method_entry *entry) {
    int result;

    result = compare_runtime_name(class_name, class_name_length,
                                  entry->class_name, entry->class_name_length);
    if (result) return result;
    return compare_runtime_name(descriptor, descriptor_length,
                                entry->descriptor, entry->descriptor_length);
}

static int compare_runtime_interface_factory_entries(const void *left_value,
                                                     const void *right_value) {
    const rxvm_interface_factory_entry *left = left_value;
    const rxvm_interface_factory_entry *right = right_value;
    int result;

    result = compare_runtime_name(left->interface_name, left->interface_name_length,
                                  right->interface_name, right->interface_name_length);
    if (result) return result;
    result = compare_runtime_name(left->factory_name, left->factory_name_length,
                                  right->factory_name, right->factory_name_length);
    if (result) return result;
    result = compare_runtime_name(left->class_name, left->class_name_length,
                                  right->class_name, right->class_name_length);
    if (result) return result;
    return compare_runtime_name(left->descriptor, left->descriptor_length,
                                right->descriptor, right->descriptor_length);
}

static int compare_runtime_interface_factory_key(const char *interface_name,
                                                 size_t interface_name_length,
                                                 const char *factory_name,
                                                 size_t factory_name_length,
                                                 const rxvm_interface_factory_entry *entry) {
    int result;

    result = compare_runtime_name(interface_name, interface_name_length,
                                  entry->interface_name, entry->interface_name_length);
    if (result) return result;
    return compare_runtime_name(factory_name, factory_name_length,
                                entry->factory_name, entry->factory_name_length);
}

static int runtime_member_kind_is_method(const string_constant *kind_symbol) {
    if (!kind_symbol || kind_symbol->string_len < 6) return 0;
    return memcmp(kind_symbol->string, "method", 6) == 0 ||
           (kind_symbol->string_len == 12 &&
            memcmp(kind_symbol->string, "final method", 12) == 0);
}

static int runtime_member_kind_is_final(const string_constant *kind_symbol) {
    static const char final_flag[] = "final";
    size_t i;

    if (!runtime_member_kind_is_method(kind_symbol)) return 0;
    if (kind_symbol->string_len < sizeof(final_flag) - 1) return 0;

    for (i = 0; i + (sizeof(final_flag) - 1) <= kind_symbol->string_len; i++) {
        if (memcmp(kind_symbol->string + i, final_flag, sizeof(final_flag) - 1) == 0) {
            return 1;
        }
    }

    return 0;
}

static string_constant *get_runtime_string_constant(module *mod, size_t offset) {
    string_constant *entry;

    if (!mod || offset >= mod->segment.const_size) return 0;
    entry = (string_constant *) (mod->segment.const_pool + offset);
    if (entry->base.type != STRING_CONST) return 0;
    return entry;
}

static char *runtime_metadata_type_to_contract_name(const char *type_name) {
    size_t in_index;
    size_t out_index;
    size_t length;
    char *normalized;

    if (!type_name || !*type_name || type_name[0] != '.') return 0;

    length = strlen(type_name);
    normalized = rxvm_internal_alloc(length + 1);
    if (!normalized) return 0;

    out_index = 0;
    for (in_index = 1; in_index < length; in_index++) {
        if (type_name[in_index] == '.' &&
            in_index + 1 < length &&
            type_name[in_index + 1] == '.') {
            normalized[out_index++] = '.';
            in_index++;
        } else {
            normalized[out_index++] = type_name[in_index];
        }
    }
    normalized[out_index] = 0;

    return normalized;
}

static int runtime_signature_type_assignable_with_index(rxvm_context *context,
                                                        const rxvm_link_index *index,
                                                        const char *actual_type,
                                                        const char *expected_type) {
    char *actual_contract;
    char *expected_contract;
    int result;

    if (!context || !actual_type || !expected_type) return 0;
    if (actual_type[0] == '.' && strcmp(actual_type, expected_type) == 0) return 1;

    actual_contract = runtime_metadata_type_to_contract_name(actual_type);
    expected_contract = runtime_metadata_type_to_contract_name(expected_type);
    if (!actual_contract || !expected_contract) {
        if (actual_contract) rxvm_internal_free(actual_contract);
        if (expected_contract) rxvm_internal_free(expected_contract);
        return 0;
    }

    if (strcmp(actual_contract, expected_contract) == 0) {
        result = 1;
    } else {
        result = rxvm_link_index_class_implements(context, index,
                                                 actual_contract,
                                                 strlen(actual_contract),
                                                 expected_contract,
                                                 strlen(expected_contract));
    }
    rxvm_internal_free(actual_contract);
    rxvm_internal_free(expected_contract);
    return result;
}

typedef struct runtime_signature_scope {
    rxvm_context *context;
    const rxvm_link_index *index;
} runtime_signature_scope;

static int runtime_signature_type_assignable(void *userdata,
                                             const char *actual_type,
                                             const char *expected_type) {
    return runtime_signature_type_assignable_with_index(userdata, 0, actual_type, expected_type);
}

static int runtime_signature_scope_type_assignable(void *userdata,
                                                   const char *actual_type,
                                                   const char *expected_type) {
    const runtime_signature_scope *scope = userdata;

    return runtime_signature_type_assignable_with_index(scope->context, scope->index,
                                                        actual_type, expected_type);
}

static int runtime_type_matches_contract_name(const char *type_name,
                                              const char *contract_name,
                                              size_t contract_name_length) {
    char *normalized;
    const char *short_name;
    size_t normalized_length;
    size_t short_name_length;
    size_t i;
    int matches;

    if (!type_name || !contract_name || !contract_name_length) return 0;

    normalized = runtime_metadata_type_to_contract_name(type_name);
    if (!normalized) return 0;

    normalized_length = strlen(normalized);
    matches = normalized_length == contract_name_length &&
              memcmp(normalized, contract_name, contract_name_length) == 0;
    if (!matches) {
        short_name = 0;
        for (i = contract_name_length; i > 0; i--) {
            if (contract_name[i - 1] == '.') {
                short_name = contract_name + i;
                break;
            }
        }
        if (short_name && *short_name) {
            short_name_length = (size_t) ((contract_name + contract_name_length) - short_name);
            matches = normalized_length == short_name_length &&
                      memcmp(normalized, short_name, short_name_length) == 0;
        }
    }

    rxvm_internal_free(normalized);
    return matches;
}

static int runtime_proc_matches_signature(rxvm_context *context,
                                          const rxvm_link_index *index,
                                          proc_runtime *proc,
                                          const rx_callable_signature *expected) {
    module *mod;
    meta_func_constant *func_meta;
    string_constant *type_symbol;
    string_constant *args_symbol;
    rx_callable_signature actual;
    rx_callable_compare_options options;
    runtime_signature_scope scope;
    int matches;

    if (!context || !proc || !expected) return 0;
    func_meta = rxvm_link_index_find_function(context, index, proc, &mod);
    if (!func_meta) return 0;
    type_symbol = get_runtime_string_constant(mod, func_meta->type);
    args_symbol = get_runtime_string_constant(mod, func_meta->args);
    if (!type_symbol || !args_symbol) return 0;
    if (!rx_sig_init_from_parts(&actual, expected->name ? expected->name : "",
                                type_symbol->string, args_symbol->string)) return 0;

    scope.context = context;
    scope.index = index;
    memset(&options, 0, sizeof(options));
    options.allow_return_covariance = 1;
    options.type_assignable = runtime_signature_scope_type_assignable;
    options.userdata = &scope;
    matches = rx_sig_matches_contract(expected, &actual, &options);
    rx_sig_free(&actual);
    return matches;
}

static char *build_runtime_member_descriptor(const string_constant *member_symbol,
                                             const string_constant *type_symbol,
                                             const string_constant *args_symbol) {
    if (!member_symbol || !type_symbol || !args_symbol) return 0;
    return rx_sig_build_descriptor(member_symbol->string,
                                   type_symbol->string,
                                   args_symbol->string);
}

static char *build_runtime_factory_selector_name(const string_constant *interface_symbol,
                                                 const string_constant *factory_symbol) {
    if (!interface_symbol || !factory_symbol) return 0;
    if (factory_symbol->string_len == 1 && factory_symbol->string[0] == '*') {
        return dup_runtime_name(interface_symbol->string, interface_symbol->string_len);
    }
    {
        char *selector;
        selector = rxvm_internal_alloc(
                interface_symbol->string_len + 2 +
                factory_symbol->string_len + 1);
        if (!selector) return 0;
        memcpy(selector, interface_symbol->string, interface_symbol->string_len);
        selector[interface_symbol->string_len] = '.';
        selector[interface_symbol->string_len + 1] = '.';
        memcpy(selector + interface_symbol->string_len + 2,
               factory_symbol->string,
               factory_symbol->string_len);
        selector[interface_symbol->string_len + 2 + factory_symbol->string_len] = 0;
        return selector;
    }
}

static char *build_runtime_factory_descriptor(const string_constant *interface_symbol,
                                              const string_constant *factory_symbol,
                                              const string_constant *type_symbol,
                                              const string_constant *args_symbol) {
    char *selector;
    char *descriptor;

    if (!interface_symbol || !factory_symbol || !type_symbol || !args_symbol) return 0;

    selector = build_runtime_factory_selector_name(interface_symbol, factory_symbol);
    if (!selector) return 0;
    descriptor = rx_sig_build_descriptor(selector, type_symbol->string, args_symbol->string);
    rxvm_internal_free(selector);
    return descriptor;
}

/*
 * R2a keeps the canonical LINKATTR1/COPY/UNLINK RXBIN stream immutable and
 * selects a process-private execution handler only for this exact shape:
 *
 *   linkattr1 temporary, object, immediate_attribute
 *   copy      destination, temporary
 *   unlink    temporary
 *
 * The private handler still checks the runtime payload before taking the
 * reference-descriptor path.  This recognizer is deliberately structural and
 * makes no source-name, procedure-name or benchmark assumption.
 */
enum {
    RXVM_PRIVATE_R2_COPYATTR1_REG_REG_INT = OP_MAX_INSTRUCTIONS,
    RXVM_PRIVATE_R1_RELINK_REG_REG
#ifdef RXVM_RESEARCH_JIT_SWITCH
    , RXVM_PRIVATE_JIT_LOOP
#endif
};

#ifdef RXVM_RESEARCH_JIT_SWITCH
static void rxvm_restore_jit_image(module *mod) {
    if (!mod->execution_image || !mod->segment.binary) return;
    for (size_t pc = 0; pc < mod->segment.inst_size; ) {
        const bin_code *canonical = &mod->segment.binary[pc];
        bin_code *word = &mod->execution_image[pc];
        if (word->instruction.opcode == RXVM_PRIVATE_JIT_LOOP) *word = *canonical;
        const int operands = canonical->instruction.no_ops;
        if (operands < 0 || (size_t)operands >= mod->segment.inst_size - pc) break;
        pc += (size_t)operands + 1;
    }
}
#endif

static int rxvm_private_r2_copyattr1_candidate(const module *mod,
                                               size_t instruction_index) {
    const bin_code *code;
    size_t temporary;
    size_t object;
    size_t destination;

    if (!mod || !mod->segment.binary ||
            instruction_index > mod->segment.inst_size ||
            mod->segment.inst_size - instruction_index < 9u)
        return 0;

    code = mod->segment.binary + instruction_index;
    if (code[0].instruction.opcode != OP_LINKATTR1_REG_REG_INT ||
            code[0].instruction.no_ops != 3 ||
            code[4].instruction.opcode != OP_COPY_REG_REG ||
            code[4].instruction.no_ops != 2 ||
            code[7].instruction.opcode != OP_UNLINK_REG ||
            code[7].instruction.no_ops != 1)
        return 0;

    temporary = code[1].index;
    object = code[2].index;
    destination = code[5].index;
    return code[6].index == temporary && code[8].index == temporary &&
           temporary != object && temporary != destination &&
           object != destination;
}

/*
 * R1a recognizes only the exact canonical local-relink shape:
 *
 *   unlink  destination
 *   linkref destination, source_reference
 *
 * The source must be distinct so unlinking the destination cannot change the
 * value subsequently validated by LINKREF.  The serialized instruction stream
 * remains canonical; only the process-local execution image is specialized.
 */
static int rxvm_private_r1_relink_candidate(const module *mod,
                                             size_t instruction_index) {
    const bin_code *code;
    size_t destination;

    if (!mod || !mod->segment.binary ||
            instruction_index > mod->segment.inst_size ||
            mod->segment.inst_size - instruction_index < 5u)
        return 0;

    code = mod->segment.binary + instruction_index;
    if (code[0].instruction.opcode != OP_UNLINK_REG ||
            code[0].instruction.no_ops != 1 ||
            code[2].instruction.opcode != OP_LINKREF_REG_REG ||
            code[2].instruction.no_ops != 2)
        return 0;

    destination = code[1].index;
    return code[3].index == destination && code[4].index != destination;
}

typedef struct rxvm_source_context {
    string_constant *file;
    string_constant *source;
    size_t line;
    size_t column;
    size_t active_end_column;
    uint32_t step_id;
    uint32_t clause_id;
    uint32_t flags;
} rxvm_source_context;

static void resolve_runtime_source_context(module *mod, size_t address,
        size_t lower_bound, int *within, rxvm_source_context *source_context) {
    int meta_ix;

    source_context->file = 0;
    source_context->source = 0;
    source_context->line = 0;
    source_context->column = 0;
    source_context->active_end_column = 0;
    source_context->step_id = 0;
    source_context->clause_id = 0;
    source_context->flags = 0;

    if (within) *within = 0;
    if (!mod) return;

    meta_ix = rxvm_meta_index_source(mod, mod->metadata_index, address, lower_bound, within);
    if (meta_ix != -1) {
        const meta_source_step_constant *step_meta =
                (const meta_source_step_constant *)(mod->segment.const_pool + meta_ix);
        source_context->file = get_runtime_string_constant(mod, step_meta->file);
        source_context->source = get_runtime_string_constant(mod, step_meta->source_line);
        source_context->line = step_meta->line;
        source_context->column = step_meta->active_start_column;
        source_context->active_end_column = step_meta->active_end_column;
        source_context->step_id = step_meta->step_id;
        source_context->clause_id = step_meta->clause_id;
        source_context->flags = step_meta->flags;
    }
}

static void print_runtime_source_bytes(const char *cursor, size_t remaining) {
    while (remaining) {
        const char *nul = memchr(cursor, 0, remaining);
        size_t count = nul ? (size_t)(nul - cursor) : remaining;
        if (count) fwrite(cursor, 1, count, stderr);
        cursor += count;
        remaining -= count;
        if (nul) {
            fputs("\\0", stderr);
            cursor++;
            remaining--;
        }
    }
}

static void print_runtime_source_line(const string_constant *source) {
    print_runtime_source_bytes(source->string, source->string_len);
}

static int runtime_procedure_contains(const module *mod,
                                       const proc_runtime *procedure, size_t address) {
    if (!mod || !procedure || procedure->binarySpace != &mod->segment ||
        address < procedure->start || address >= mod->segment.inst_size)
        return 0;
    return address < procedure->end;
}

static void print_runtime_panic_location(rxvm_context *context, rxinteger module_number, rxinteger address) {
    module *mod;
    rxvm_source_context source_context;
    size_t module_index;
    size_t instruction_address;

    if (!context || module_number <= 0 || address < 0) return;

    module_index = (size_t) module_number - 1;
    if (module_index >= context->num_modules) return;

    mod = context->modules[module_index];
    instruction_address = (size_t) address;

    fprintf(stderr, "  at module %zu", (size_t) module_number);
    if (mod && mod->name) fprintf(stderr, " (%s)", mod->name);
    fprintf(stderr, " address %zu (0x%zx)\n", instruction_address, instruction_address);

    resolve_runtime_source_context(mod, instruction_address, 0u, NULL, &source_context);
    if (source_context.source) {
        fprintf(stderr, "  source: ");
        if (source_context.file) {
            fprintf(stderr, "%.*s:", (int) source_context.file->string_len, source_context.file->string);
        }
        fprintf(stderr, "%zu:%zu: ",
                source_context.line,
                source_context.column);
        print_runtime_source_line(source_context.source);
        fputc('\n', stderr);
    }
}

static int runtime_caller_address(const stack_frame *frame,
                                  module **module_out, size_t *address_out) {
    const stack_frame *caller;
    module *mod;
    uintptr_t base;
    uintptr_t return_address;
    size_t byte_offset;
    size_t address;

    if (!frame || frame->is_interrupt || !frame->parent || !frame->return_pc) return 0;
    caller = frame->parent;
    if (!caller->procedure || !caller->procedure->binarySpace) return 0;
    mod = caller->procedure->binarySpace->module;
    if (!mod || !mod->execution_image) return 0;

    base = (uintptr_t)mod->execution_image;
    return_address = (uintptr_t)frame->return_pc;
    if (return_address <= base) return 0;
    byte_offset = (size_t)(return_address - base);
    if (byte_offset % sizeof(bin_code) != 0 ||
        byte_offset / sizeof(bin_code) > mod->segment.inst_size) return 0;
    address = byte_offset / sizeof(bin_code) - 1;
    if (!runtime_procedure_contains(mod, caller->procedure, address)) return 0;
    *module_out = mod;
    *address_out = address;
    return 1;
}

static void print_runtime_panic_caller_location(rxvm_context *context,
                                                 const stack_frame *frame,
                                                 size_t address);

/* Diagnostic ownership is private to the raw container, never its payload.
 * Snapshots use the process heap so their immutable copy owner holds no VM,
 * frame, module or allocator pointer after an event has been retained. */
typedef struct rxvm_diagnostic_entry {
    rxinteger module_number;
    size_t address, line, column;
    size_t file_length, source_length;
    size_t module_name_length, procedure_name_length, logical_module_name_length;
    char *module_name, *procedure_name, *file, *source;
    char *logical_module_name;
    unsigned char has_source, logical, origin;
} rxvm_diagnostic_entry;

typedef struct rxvm_diagnostic_owner {
    volatile long references;
    size_t count;
    rxvm_diagnostic_entry entries[];
} rxvm_diagnostic_owner;

static void diagnostic_copy_native(void *, void *);
static void diagnostic_finalize_native(void *);
static const rxvm_native_payload_ops diagnostic_ops = {
    "rxvm.signal.diagnostic", diagnostic_copy_native, diagnostic_finalize_native
};
static const rxvm_native_payload_ops diagnostic_empty_ops = {
    "rxvm.signal.diagnostic.empty", diagnostic_copy_native, NULL
};
static const rxvm_native_payload_ops diagnostic_unavailable_ops = {
    "rxvm.signal.diagnostic.unavailable", diagnostic_copy_native, NULL
};

#ifdef CREXX_VM_INSTRUMENTATION_TEST
#if defined(CREXX_VM_SINGLE_THREADED)
#define RXVM_DIAGNOSTIC_TEST_LOCAL
#elif defined(_MSC_VER)
#define RXVM_DIAGNOSTIC_TEST_LOCAL __declspec(thread)
#else
#define RXVM_DIAGNOSTIC_TEST_LOCAL __thread
#endif
static RXVM_DIAGNOSTIC_TEST_LOCAL size_t diagnostic_failure_after = SIZE_MAX;
static volatile long diagnostic_live_owners;
#undef RXVM_DIAGNOSTIC_TEST_LOCAL
void rxvm_signal_diagnostic_test_fail_after(size_t operations) {
    diagnostic_failure_after = operations;
}
void rxvm_signal_diagnostic_test_reset(void) { diagnostic_failure_after = SIZE_MAX; }
#endif

static int diagnostic_allocation_allowed(void) {
#ifdef CREXX_VM_INSTRUMENTATION_TEST
    if (diagnostic_failure_after != SIZE_MAX) {
        if (!diagnostic_failure_after) return 0;
        --diagnostic_failure_after;
    }
#endif
    return 1;
}

static void *diagnostic_allocate(size_t size) {
    return diagnostic_allocation_allowed() ? calloc(1u, size) : NULL;
}

static int diagnostic_has_owner(const value *container) {
    return container && (container->native_payload_ops == &diagnostic_ops ||
            container->native_payload_ops == &diagnostic_empty_ops ||
            container->native_payload_ops == &diagnostic_unavailable_ops);
}

static rxvm_diagnostic_owner *diagnostic_owner(const value *container) {
    rxvm_diagnostic_owner *owner = NULL;
    if (container && container->native_payload_ops == &diagnostic_ops &&
            container->binary_length == sizeof(owner) && container->binary_value)
        memcpy(&owner, container->binary_value, sizeof(owner));
    return owner;
}

static long diagnostic_atomic_load(volatile long *storage) {
#if defined(CREXX_VM_SINGLE_THREADED)
    return *storage;
#elif defined(_WIN32)
    return InterlockedCompareExchange(storage, 0, 0);
#else
    return __atomic_load_n(storage, __ATOMIC_ACQUIRE);
#endif
}

static int diagnostic_atomic_change(volatile long *storage,
                                        long *expected, long replacement) {
#if defined(CREXX_VM_SINGLE_THREADED)
    if (*storage != *expected) { *expected = *storage; return 0; }
    *storage = replacement;
    return 1;
#elif defined(_WIN32)
    long previous = InterlockedCompareExchange(storage, replacement, *expected);
    if (previous == *expected) return 1;
    *expected = previous;
    return 0;
#else
    return __atomic_compare_exchange_n(storage, expected, replacement,
                                       0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
#endif
}

#ifdef CREXX_VM_INSTRUMENTATION_TEST
static void diagnostic_test_owner_change(long delta) {
    long count = diagnostic_atomic_load(&diagnostic_live_owners);
    do {
        if ((delta > 0 && count == LONG_MAX) || (delta < 0 && count <= 0)) abort();
    } while (!diagnostic_atomic_change(&diagnostic_live_owners, &count, count + delta));
}
size_t rxvm_signal_diagnostic_test_live_owners(void) {
    return (size_t)diagnostic_atomic_load(&diagnostic_live_owners);
}
#endif

static int diagnostic_retain(rxvm_diagnostic_owner *owner) {
    long count = diagnostic_atomic_load(&owner->references);
    do {
        if (count <= 0 || count == LONG_MAX) return 0;
    } while (!diagnostic_atomic_change(&owner->references, &count, count + 1));
    return 1;
}

static void diagnostic_release(rxvm_diagnostic_owner *owner) {
    long count;
    size_t index;
    if (!owner) return;
    count = diagnostic_atomic_load(&owner->references);
    do {
        if (count <= 0) abort();
    } while (!diagnostic_atomic_change(&owner->references, &count, count - 1));
    if (count != 1) return;
    for (index = 0; index < owner->count; ++index) {
        free(owner->entries[index].module_name);
        free(owner->entries[index].procedure_name);
        free(owner->entries[index].logical_module_name);
        free(owner->entries[index].file);
        free(owner->entries[index].source);
    }
#ifdef CREXX_VM_INSTRUMENTATION_TEST
    diagnostic_test_owner_change(-1);
#endif
    free(owner);
}

static void diagnostic_mark(value *container, const rxvm_native_payload_ops *ops) {
    /* A zero-byte private marker needs no allocation, including during OOM. */
    (void)set_native_payload(container, NULL, 0u, ops, 0u);
}

static void diagnostic_publish(value *container, rxvm_diagnostic_owner *owner) {
    rxvm_memory_worker *previous;
    int status = -1;
    if (diagnostic_allocation_allowed()) {
        /* This descriptor can outlive the source worker just like its
         * immutable owner. Reuse the allocator's detached extent service. */
        previous = rxvm_memory_enter(NULL);
        status = set_native_payload(container, &owner, sizeof(owner), &diagnostic_ops, 0u);
        rxvm_memory_leave(previous);
    }
    if (status) {
        diagnostic_release(owner);
        diagnostic_mark(container, &diagnostic_unavailable_ops);
    }
}

void rxvm_signal_diagnostic_copy(value *destination, const value *source) {
    rxvm_diagnostic_owner *owner;
    if (!destination || destination == source) return;
    owner = diagnostic_owner(source);
    if (owner && diagnostic_retain(owner)) {
        diagnostic_publish(destination, owner);
    } else if (diagnostic_has_owner(source)) {
        diagnostic_mark(destination,
                source->native_payload_ops == &diagnostic_empty_ops
                    ? &diagnostic_empty_ops : &diagnostic_unavailable_ops);
    } else if (diagnostic_has_owner(destination)) {
        clear_binary_payload(destination);
    }
}

static void diagnostic_copy_native(void *destination, void *source) {
    rxvm_signal_diagnostic_copy(destination, source);
}

static void diagnostic_finalize_native(void *container) {
    diagnostic_release(diagnostic_owner(container));
}

#ifdef CREXX_VM_INSTRUMENTATION_TEST
int rxvm_signal_diagnostic_test_state(const value *container) {
    if (!diagnostic_has_owner(container)) return 0;
    if (container->native_payload_ops == &diagnostic_unavailable_ops) return 3;
    return diagnostic_owner(container) ? 2 : 1;
}
size_t rxvm_signal_diagnostic_test_count(const value *container) {
    rxvm_diagnostic_owner *owner = diagnostic_owner(container);
    return owner ? owner->count : 0u;
}
#endif

/* Raw event coordinates and source metadata belong to physical instructions.
 * A logical procedure is an additional name, never an invented provider PC. */
typedef struct rxvm_diagnostic_site {
    module *physical_module;
    const proc_runtime *physical_procedure;
    const proc_runtime *logical_procedure;
    const rxvm_inline_diagnostic_frame *logical_inline;
    const meta_source_step_constant *source_step;
    size_t address;
    unsigned char origin, exact_source;
} rxvm_diagnostic_site;

typedef int (*diagnostic_visitor)(const rxvm_diagnostic_site *, void *);

/* Keep one walker/count/build path for static inline metadata and ordinary
 * physical frames. */
static const rxvm_inline_diagnostic_frame *diagnostic_inline_at(
        const stack_frame *frame, size_t address);
static int diagnostic_visit_static_inline(const stack_frame *frame, size_t address,
                                          diagnostic_visitor visit, void *state);
static int diagnostic_visit_origin(const stack_frame *frame, size_t address,
                                    diagnostic_visitor visit, void *state);

static int diagnostic_visit_chain(const stack_frame *frame, size_t live_address,
                                   diagnostic_visitor visit, void *state) {
    for (; frame; frame = frame->parent) {
        module *mod;
        size_t address;
        rxvm_diagnostic_site site;
        if (!diagnostic_visit_static_inline(frame, live_address, visit, state)) return 0;
        if (!runtime_caller_address(frame, &mod, &address)) {
            live_address = SIZE_MAX;
            continue;
        }
        memset(&site, 0, sizeof(site));
        site.physical_module = mod;
        site.physical_procedure = frame->parent->procedure;
        site.logical_procedure = frame->parent->procedure;
        site.logical_inline = diagnostic_inline_at(frame->parent, address);
        site.address = address;
        if (!visit(&site, state)) return 0;
        live_address = address;
    }
    return 1;
}

static int diagnostic_frame_in_chain(const stack_frame *needle, const stack_frame *frame) {
    for (; frame; frame = frame->parent) if (frame == needle) return 1;
    return 0;
}

static int diagnostic_walk(rxvm_context *context, const stack_frame *frame, size_t address,
                            diagnostic_visitor visit, void *state) {
    const rxvm_diagnostic_callout_scope *scope, *prior;
    if (!diagnostic_visit_origin(frame, address, visit, state)) return 0;
    if (!diagnostic_visit_chain(frame, address, visit, state)) return 0;
    for (scope = context->active.diagnostic_callout; scope; scope = scope->previous) {
        int seen = diagnostic_frame_in_chain(scope->frame, frame);
        if (scope->context != context || !scope->frame) continue;
        for (prior = context->active.diagnostic_callout; prior != scope && !seen;
                prior = prior->previous) {
            if (prior->context == context)
                seen = diagnostic_frame_in_chain(scope->frame, prior->frame);
        }
        if (seen) continue;
        if (scope->has_callsite && scope->frame->procedure &&
                scope->frame->procedure->binarySpace && scope->address >= 0) {
            module *mod = scope->frame->procedure->binarySpace->module;
            if (mod && (rxinteger)mod->module_number == scope->module_number &&
                    runtime_procedure_contains(mod, scope->frame->procedure, (size_t)scope->address)) {
                rxvm_diagnostic_site site;
                memset(&site, 0, sizeof(site));
                site.physical_module = mod;
                site.physical_procedure = scope->frame->procedure;
                site.logical_procedure = scope->frame->procedure;
                site.logical_inline = diagnostic_inline_at(scope->frame, (size_t)scope->address);
                site.address = (size_t)scope->address;
                if (!visit(&site, state)) return 0;
            }
        }
        if (!diagnostic_visit_chain(scope->frame,
                scope->has_callsite && scope->address >= 0 ? (size_t)scope->address : SIZE_MAX,
                visit, state)) return 0;
    }
    return 1;
}

static void diagnostic_logical_names(const rxvm_diagnostic_site *site,
        const char **procedure_name, size_t *procedure_length,
        const char **module_name, size_t *module_length) {
    if (site->logical_inline) {
        const rxvm_inline_diagnostic_frame *frame = site->logical_inline;
        *procedure_name = frame->procedure_name->string;
        *procedure_length = frame->procedure_name->string_len;
        *module_name = frame->module_name->string;
        *module_length = frame->module_name->string_len;
    } else {
        const proc_runtime *procedure = site->logical_procedure;
        const module *mod = procedure->binarySpace->module;
        *procedure_name = procedure->name ? procedure->name : "";
        *procedure_length = strlen(*procedure_name);
        *module_name = mod->name ? mod->name : "";
        *module_length = strlen(*module_name);
    }
}

static void diagnostic_source(const rxvm_diagnostic_site *site, rxvm_source_context *source) {
    module *mod = site->physical_module;
    if (site->exact_source) {
        const meta_source_step_constant *step = site->source_step;
        memset(source, 0, sizeof(*source));
        if (step) {
            source->file = get_runtime_string_constant(mod, step->file);
            source->source = get_runtime_string_constant(mod, step->source_line);
            source->line = step->line;
            source->column = step->active_start_column;
        }
    } else {
        int found = 0;
        resolve_runtime_source_context(mod, site->address,
                site->physical_procedure->start, &found, source);
        /* A preceding procedure's last source record is not this caller's. */
        if (!found) memset(source, 0, sizeof(*source));
    }
}

static void diagnostic_print_logical(const char *label,
        const char *procedure, size_t procedure_length,
        const char *mod, size_t module_length) {
    fputs(label, stderr);
    print_runtime_source_bytes(procedure, procedure_length);
    fputs(" (module ", stderr);
    print_runtime_source_bytes(mod, module_length);
    fputs(")\n", stderr);
}

static int diagnostic_print_live_entry(const rxvm_diagnostic_site *site, void *opaque) {
    const char *procedure_name, *module_name;
    size_t procedure_length, module_length;
    rxvm_source_context source;
    module *mod = site->physical_module;
    (void)opaque;
    diagnostic_logical_names(site, &procedure_name, &procedure_length, &module_name, &module_length);
    if (site->origin) {
        diagnostic_print_logical("  logical origin: ", procedure_name, procedure_length, module_name, module_length);
        return 1;
    }
    fputs("  called from:\n", stderr);
    if (site->logical_inline || site->logical_procedure != site->physical_procedure)
        diagnostic_print_logical("  logical caller: ", procedure_name, procedure_length, module_name, module_length);
    fprintf(stderr, "  at module %zu (%s) address %zu (0x%zx)\n",
            mod->module_number, mod->name ? mod->name : "", site->address, site->address);
    diagnostic_source(site, &source);
    if (source.source) {
        fputs("  source: ", stderr);
        if (source.file) {
            print_runtime_source_line(source.file);
            fputc(':', stderr);
        }
        fprintf(stderr, "%zu:%zu: ", source.line, source.column);
        print_runtime_source_line(source.source);
        fputc('\n', stderr);
    }
    return 1;
}

static void print_runtime_panic_caller_location(rxvm_context *context,
                                                 const stack_frame *frame,
                                                 size_t address) {
    (void)diagnostic_walk(context, frame, address, diagnostic_print_live_entry, context);
}

static int diagnostic_count_entry(const rxvm_diagnostic_site *site, void *state) {
    size_t *count = state;
    (void)site;
    if (*count == SIZE_MAX) return 0;
    ++*count;
    return 1;
}

static char *diagnostic_copy_bytes(const char *bytes, size_t length) {
    char *copy;
    if (length == SIZE_MAX || (!bytes && length)) return NULL;
    copy = diagnostic_allocate(length + 1u);
    if (copy && length) memcpy(copy, bytes, length);
    return copy;
}

typedef struct diagnostic_build_state {
    rxvm_diagnostic_owner *owner;
    size_t index;
} diagnostic_build_state;

static int diagnostic_build_entry(const rxvm_diagnostic_site *site, void *opaque) {
    diagnostic_build_state *state = opaque;
    rxvm_diagnostic_entry *entry = &state->owner->entries[state->index++];
    module *mod = site->physical_module;
    const char *procedure_name, *module_name;
    size_t procedure_length, module_length;
    size_t address = site->address;
    rxvm_source_context source;
    diagnostic_logical_names(site, &procedure_name, &procedure_length, &module_name, &module_length);
    entry->origin = site->origin;
    entry->module_number = mod ? (rxinteger)mod->module_number : 0;
    entry->address = address;
    entry->module_name_length = entry->origin ? module_length : (mod->name ? strlen(mod->name) : 0u);
    entry->module_name = diagnostic_copy_bytes(entry->origin ? module_name : (mod->name ? mod->name : ""),
                                               entry->module_name_length);
    entry->procedure_name_length = procedure_length;
    entry->procedure_name = diagnostic_copy_bytes(procedure_name, procedure_length);
    if (entry->origin) return entry->module_name && entry->procedure_name;
    entry->logical = site->logical_inline || site->logical_procedure != site->physical_procedure;
    if (entry->logical) {
        entry->logical_module_name_length = module_length;
        entry->logical_module_name = diagnostic_copy_bytes(module_name, module_length);
        if (!entry->logical_module_name) return 0;
    }
    diagnostic_source(site, &source);
    entry->line = source.line;
    entry->column = source.column;
    entry->has_source = source.source != NULL;
    if (source.file) {
        entry->file_length = source.file->string_len;
        entry->file = diagnostic_copy_bytes(source.file->string, entry->file_length);
    }
    if (source.source) {
        entry->source_length = source.source->string_len;
        entry->source = diagnostic_copy_bytes(source.source->string, entry->source_length);
    }
    return entry->module_name && entry->procedure_name &&
            (!source.file || entry->file) && (!source.source || entry->source);
}

static void diagnostic_capture(rxvm_context *context, const stack_frame *frame, size_t address,
                                value *container) {
    size_t count = 0;
    rxvm_diagnostic_owner *owner;
    diagnostic_build_state state;
    if (diagnostic_has_owner(container)) return;
    if (!diagnostic_walk(context, frame, address, diagnostic_count_entry, &count) ||
            count > (SIZE_MAX - sizeof(*owner)) / sizeof(owner->entries[0])) {
        diagnostic_mark(container, &diagnostic_unavailable_ops);
        return;
    }
    if (!count) { diagnostic_mark(container, &diagnostic_empty_ops); return; }
    owner = diagnostic_allocate(sizeof(*owner) + count * sizeof(owner->entries[0]));
    if (!owner) { diagnostic_mark(container, &diagnostic_unavailable_ops); return; }
    owner->references = 1;
    owner->count = count;
#ifdef CREXX_VM_INSTRUMENTATION_TEST
    diagnostic_test_owner_change(1);
#endif
    state.owner = owner; state.index = 0;
    if (!diagnostic_walk(context, frame, address, diagnostic_build_entry, &state)) {
        diagnostic_release(owner);
        diagnostic_mark(container, &diagnostic_unavailable_ops);
        return;
    }
    diagnostic_publish(container, owner);
}

static void print_runtime_diagnostic_callers(rxvm_context *context,
                                             const stack_frame *frame,
                                             size_t address,
                                             const value *container) {
    rxvm_diagnostic_owner *owner = diagnostic_owner(container);
    size_t index;
    if (!diagnostic_has_owner(container)) {
        print_runtime_panic_caller_location(context, frame, address);
        return;
    }
    if (container->native_payload_ops == &diagnostic_unavailable_ops) {
        fputs("  diagnostic callers unavailable (allocation or retain failure)\n", stderr);
        return;
    }
    if (!owner) return;
    for (index = 0; index < owner->count; ++index) {
        const rxvm_diagnostic_entry *entry = &owner->entries[index];
        if (entry->origin) {
            diagnostic_print_logical("  logical origin: ", entry->procedure_name, entry->procedure_name_length,
                    entry->module_name, entry->module_name_length);
            continue;
        }
        fputs("  called from:\n", stderr);
        if (entry->logical)
            diagnostic_print_logical("  logical caller: ", entry->procedure_name, entry->procedure_name_length,
                    entry->logical_module_name, entry->logical_module_name_length);
        fprintf(stderr, "  at module %zu (%s) address %zu (0x%zx)\n",
                (size_t)entry->module_number, entry->module_name, entry->address, entry->address);
        if (entry->has_source) {
            fputs("  source: ", stderr);
            if (entry->file) { fwrite(entry->file, 1u, entry->file_length, stderr); fputc(':', stderr); }
            fprintf(stderr, "%zu:%zu: ", entry->line, entry->column);
            print_runtime_source_bytes(entry->source, entry->source_length);
            fputc('\n', stderr);
        }
    }
}

static void diagnostic_callout_enter(rxvm_diagnostic_callout_scope *scope,
                                      rxvm_context *context, stack_frame *frame,
                                      rxinteger module_number, rxinteger address,
                                      unsigned char has_callsite) {
    scope->previous = context->active.diagnostic_callout;
    scope->context = context; scope->frame = frame;
    scope->module_number = module_number; scope->address = address;
    scope->has_callsite = has_callsite;
    context->active.diagnostic_callout = scope;
}

static void diagnostic_callout_leave(rxvm_diagnostic_callout_scope *scope) {
    assert(scope->context->active.diagnostic_callout == scope);
    scope->context->active.diagnostic_callout = scope->previous;
}

static int diagnostic_initialize(rxvm_context *context, module *caller,
                                  proc_runtime *target, stack_frame *frame,
                                  rxinteger address) {
    rxvm_diagnostic_callout_scope scope;
    int result;
    diagnostic_callout_enter(&scope, context, frame,
            caller ? (rxinteger)caller->module_number : 0, address, caller != NULL);
    result = rxvm_ensure_callee_initialized(context, caller, target);
    diagnostic_callout_leave(&scope);
    return result;
}

static char *build_runtime_factory_proc_name(const char *class_name,
                                             size_t class_name_length,
                                             const char *factory_name,
                                             size_t factory_name_length) {
    static const char default_factory_name[] = "\xc2\xa7" "factory";
    static const char factory_prefix[] = "\xc2\xa7" "factory.";
    size_t prefix_length;
    char *proc_name;

    if (!class_name || !class_name_length || !factory_name || !factory_name_length) return 0;

    if (factory_name_length == 1 && factory_name[0] == '*') {
        return build_runtime_member_name(class_name, class_name_length,
                                         default_factory_name, sizeof(default_factory_name) - 1);
    }

    prefix_length = sizeof(factory_prefix) - 1;
    proc_name = rxvm_internal_alloc(
            class_name_length + 1 + prefix_length + factory_name_length + 1);
    if (!proc_name) return 0;

    memcpy(proc_name, class_name, class_name_length);
    proc_name[class_name_length] = '.';
    memcpy(proc_name + class_name_length + 1, factory_prefix, prefix_length);
    memcpy(proc_name + class_name_length + 1 + prefix_length, factory_name, factory_name_length);
    proc_name[class_name_length + 1 + prefix_length + factory_name_length] = 0;

    return proc_name;
}

static char *build_runtime_match_proc_name(const char *class_name,
                                           size_t class_name_length,
                                           const char *factory_name,
                                           size_t factory_name_length) {
    static const char default_match_name[] = "\xc2\xa7" "match";
    static const char match_prefix[] = "\xc2\xa7" "match.";
    size_t prefix_length;
    char *proc_name;

    if (!class_name || !class_name_length || !factory_name || !factory_name_length) return 0;

    if (factory_name_length == 1 && factory_name[0] == '*') {
        return build_runtime_member_name(class_name, class_name_length,
                                         default_match_name, sizeof(default_match_name) - 1);
    }

    prefix_length = sizeof(match_prefix) - 1;
    proc_name = rxvm_internal_alloc(
            class_name_length + 1 + prefix_length + factory_name_length + 1);
    if (!proc_name) return 0;

    memcpy(proc_name, class_name, class_name_length);
    proc_name[class_name_length] = '.';
    memcpy(proc_name + class_name_length + 1, match_prefix, prefix_length);
    memcpy(proc_name + class_name_length + 1 + prefix_length, factory_name, factory_name_length);
    proc_name[class_name_length + 1 + prefix_length + factory_name_length] = 0;

    return proc_name;
}

/* C members have no bytecode frame. Invoke through their load-selected RXPA
 * policy, retaining session/legacy reentry and an independent signal cell.
 * These synchronous callbacks are already inside the owning worker's run(). */
static int run_with_signal(rxvm_context *context, int argc, char *argv[],
                           int *callback_signal, value *diagnostic_out,
                           rxvm_captured_signal *capture_out);
static int run_external_diagnostic_status(rxvm_context *, int, char **, value *);

static int invoke_runtime_native_member(rxvm_context *context,
                                         proc_runtime *procedure, int argc,
                                         value **args, value *result,
                                         value *diagnostic_out) {
    value *signal = value_f_in(context->worker.memory_worker);
    int signal_code;
    rxvm_invocation_boundary *saved_boundary = context->active.invocation_boundary;
    if (!signal) return SIGNAL_FAILURE;
    context->active.invocation_boundary = NULL;
    rxvm_call_native_procedure(procedure, argc, args, result, signal);
    context->active.invocation_boundary = saved_boundary;
    signal_code = (int)signal->int_value;
    if (signal_code) rxvm_signal_diagnostic_copy(diagnostic_out, signal);
    value_free(signal);
    return signal_code;
}

static int invoke_runtime_factory_match(rxvm_context *context,
                                        proc_runtime *match_proc,
                                        rxinteger argc,
                                        value **args,
                                        rxinteger *score_out) {
    proc_runtime *saved_ext_proc;
    int saved_ext_argc;
    value **saved_ext_args;
    value *saved_ext_ret;
    value *match_ret;
    int native_failure = 0;
    char *dummy_argv[] = {"rxvm_factory_match"};

    if (score_out) *score_out = 1;
    if (!context || !match_proc) return 1;
    if (match_proc->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT) return 1;

    saved_ext_proc = context->ext_proc;
    saved_ext_argc = context->ext_argc;
    saved_ext_args = context->ext_args;
    saved_ext_ret = context->ext_ret;

    context->ext_proc = match_proc;
    context->ext_argc = (int) argc;
    context->ext_args = args;
    context->ext_ret = value_f_in(context->worker.memory_worker);
    match_ret = context->ext_ret;
    if (!match_ret) {
        context->ext_proc = saved_ext_proc;
        context->ext_argc = saved_ext_argc;
        context->ext_args = saved_ext_args;
        context->ext_ret = saved_ext_ret;
        return 0;
    }

    if (!match_proc->binarySpace) {
        native_failure = invoke_runtime_native_member(context, match_proc,
                (int)argc, args, match_ret, NULL) != SIGNAL_NONE;
    } else {
        run(context, 0, dummy_argv);
    }
    if (score_out) *score_out = match_ret->int_value;

    value_free(match_ret);

    context->ext_proc = saved_ext_proc;
    context->ext_argc = saved_ext_argc;
    context->ext_args = saved_ext_args;
    context->ext_ret = saved_ext_ret;

    return !native_failure;
}

static int add_runtime_interface_factory_entry(rxvm_context *context,
                                               const char *interface_name,
                                               size_t interface_name_length,
                                               const char *factory_name,
                                               size_t factory_name_length,
                                               const char *descriptor,
                                               size_t descriptor_length,
                                               const char *class_name,
                                               size_t class_name_length,
                                               proc_runtime *match_proc,
                                               proc_runtime *factory_proc) {
    rxvm_interface_factory_entry *entry;

    if (!context || !interface_name || !factory_name || !descriptor || !class_name || !factory_proc) return 0;

    if (context->num_interface_factories >= context->interface_factory_capacity) {
        size_t new_capacity;
        rxvm_interface_factory_entry *new_entries;

        new_capacity = context->interface_factory_capacity ? context->interface_factory_capacity * 2 : 16;
        new_entries = rxvm_memory_resize_bytes(
                context->worker.memory_worker, context->interface_factories,
                sizeof(rxvm_interface_factory_entry) *
                    context->num_interface_factories,
                sizeof(rxvm_interface_factory_entry) * new_capacity);
        if (!new_entries) return 0;

        context->interface_factories = new_entries;
        context->interface_factory_capacity = new_capacity;
    }

    entry = &context->interface_factories[context->num_interface_factories];
    memset(entry, 0, sizeof(*entry));

    entry->interface_name = dup_runtime_name(interface_name, interface_name_length);
    entry->factory_name = dup_runtime_name(factory_name, factory_name_length);
    entry->descriptor = dup_runtime_name(descriptor, descriptor_length);
    entry->class_name = dup_runtime_name(class_name, class_name_length);
    if (!entry->interface_name || !entry->factory_name || !entry->descriptor || !entry->class_name ||
        !rx_sig_parse_descriptor(entry->descriptor, &entry->signature)) {
        rxvm_internal_free(entry->interface_name);
        rxvm_internal_free(entry->factory_name);
        rxvm_internal_free(entry->descriptor);
        rx_sig_free(&entry->signature);
        rxvm_internal_free(entry->class_name);
        memset(entry, 0, sizeof(*entry));
        return 0;
    }

    entry->interface_name_length = interface_name_length;
    entry->factory_name_length = factory_name_length;
    entry->descriptor_length = descriptor_length;
    entry->class_name_length = class_name_length;
    entry->match_proc = match_proc;
    entry->factory_proc = factory_proc;
    context->num_interface_factories++;

    return 1;
}

static int add_runtime_interface_method_entry(rxvm_context *context,
                                              const char *class_name,
                                              size_t class_name_length,
                                              const char *descriptor,
                                              size_t descriptor_length,
                                              proc_runtime *method_proc) {
    rxvm_interface_method_entry *entry;
    size_t i;

    if (!context || !class_name || !descriptor || !method_proc) return 0;

    for (i = 0; i < context->num_interface_methods; i++) {
        entry = &context->interface_methods[i];
        if (entry->class_name_length == class_name_length &&
            entry->descriptor_length == descriptor_length &&
            memcmp(entry->class_name, class_name, class_name_length) == 0 &&
            memcmp(entry->descriptor, descriptor, descriptor_length) == 0) {
            return entry->method_proc == method_proc;
        }
    }

    if (context->num_interface_methods >= context->interface_method_capacity) {
        size_t new_capacity;
        rxvm_interface_method_entry *new_entries;

        new_capacity = context->interface_method_capacity ? context->interface_method_capacity * 2 : 32;
        new_entries = rxvm_memory_resize_bytes(
                context->worker.memory_worker, context->interface_methods,
                sizeof(rxvm_interface_method_entry) *
                    context->num_interface_methods,
                sizeof(rxvm_interface_method_entry) * new_capacity);
        if (!new_entries) return 0;

        context->interface_methods = new_entries;
        context->interface_method_capacity = new_capacity;
    }

    entry = &context->interface_methods[context->num_interface_methods];
    memset(entry, 0, sizeof(*entry));

    entry->class_name = dup_runtime_name(class_name, class_name_length);
    entry->descriptor = dup_runtime_name(descriptor, descriptor_length);
    if (!entry->class_name || !entry->descriptor) {
        rxvm_internal_free(entry->class_name);
        rxvm_internal_free(entry->descriptor);
        memset(entry, 0, sizeof(*entry));
        return 0;
    }

    entry->class_name_length = class_name_length;
    entry->descriptor_length = descriptor_length;
    entry->method_proc = method_proc;
    context->num_interface_methods++;

    return 1;
}

void rxvm_rebuild_interface_method_registry(rxvm_context *context) {
    size_t mod_index;
    rxvm_link_index *index;

    if (!context) return;

    index = rxvm_link_index_build(context);
    clear_runtime_interface_methods(context);
    /* A missing optional index selects the original metadata walks. */

    for (mod_index = 0; mod_index < context->num_modules; mod_index++) {
        module *mod;
        int meta_ix;

        mod = context->modules[mod_index];
        meta_ix = mod->meta_head;

        while (meta_ix != -1) {
            meta_entry *meta;

            meta = (meta_entry *) (mod->segment.const_pool + meta_ix);
            if (meta->base.type == META_IMPLEMENTS) {
                meta_implements_constant *impl_meta;
                string_constant *class_symbol;
                string_constant *interface_symbol;
                rxvm_link_member_cursor members;
                module *iface_mod;
                meta_entry *iface_meta;

                impl_meta = (meta_implements_constant *) meta;
                class_symbol = get_runtime_string_constant(mod, impl_meta->symbol);
                interface_symbol = get_runtime_string_constant(mod, impl_meta->interface_symbol);

                if (!class_symbol || !interface_symbol) {
                    meta_ix = meta->next;
                    continue;
                }

                rxvm_link_member_cursor_init(&members, context, index,
                                              interface_symbol->string, interface_symbol->string_len);
                while ((iface_meta = rxvm_link_member_cursor_next(&members, &iface_mod)) != 0) {
                    if (iface_meta->base.type == META_MEMBER) {
                        meta_member_constant *member_meta;
                        string_constant *owner_symbol;
                        string_constant *kind_symbol;
                        string_constant *member_symbol;
                        string_constant *type_symbol;
                        string_constant *args_symbol;

                        member_meta = (meta_member_constant *) iface_meta;
                        owner_symbol = get_runtime_string_constant(iface_mod, member_meta->owner);
                        kind_symbol = get_runtime_string_constant(iface_mod, member_meta->kind);
                        member_symbol = get_runtime_string_constant(iface_mod, member_meta->member);
                        type_symbol = get_runtime_string_constant(iface_mod, member_meta->type);
                        args_symbol = get_runtime_string_constant(iface_mod, member_meta->args);

                        if (owner_symbol && kind_symbol && member_symbol && type_symbol && args_symbol &&
                            runtime_member_kind_is_method(kind_symbol) &&
                            owner_symbol->string_len == interface_symbol->string_len &&
                            memcmp(owner_symbol->string, interface_symbol->string, interface_symbol->string_len) == 0) {
                            char *class_proc_name;
                            char *interface_proc_name;
                            char *descriptor;
                            proc_runtime *class_proc;
                            proc_runtime *interface_proc;
                            proc_runtime *effective_proc;
                            rx_callable_signature expected_signature;

                            class_proc_name = build_runtime_member_name(class_symbol->string,
                                                                        class_symbol->string_len,
                                                                        member_symbol->string,
                                                                        member_symbol->string_len);
                            interface_proc_name = build_runtime_member_name(interface_symbol->string,
                                                                            interface_symbol->string_len,
                                                                            member_symbol->string,
                                                                            member_symbol->string_len);
                            if (!class_proc_name || !interface_proc_name) {
                                if (class_proc_name)
                                    rxvm_internal_free(class_proc_name);
                                if (interface_proc_name)
                                    rxvm_internal_free(interface_proc_name);
                                continue;
                            }

                            descriptor = build_runtime_member_descriptor(member_symbol, type_symbol, args_symbol);
                            if (!descriptor ||
                                !rx_sig_init_from_parts(&expected_signature,
                                                        member_symbol->string,
                                                        type_symbol->string,
                                                        args_symbol->string)) {
                                if (class_proc_name)
                                    rxvm_internal_free(class_proc_name);
                                if (interface_proc_name)
                                    rxvm_internal_free(interface_proc_name);
                                if (descriptor) free(descriptor);
                                continue;
                            }

                            class_proc = rxvm_link_index_resolve_procedure(context, index, class_proc_name, strlen(class_proc_name));
                            interface_proc = rxvm_link_index_resolve_procedure(context, index, interface_proc_name, strlen(interface_proc_name));
                            rxvm_internal_free(class_proc_name);
                            rxvm_internal_free(interface_proc_name);

                            effective_proc = class_proc;
                            if (!effective_proc && runtime_member_kind_is_final(kind_symbol)) {
                                effective_proc = interface_proc;
                            }

                            if (effective_proc &&
                                runtime_proc_matches_signature(context, index, effective_proc, &expected_signature)) {
                                add_runtime_interface_method_entry(context,
                                                                   class_symbol->string,
                                                                   class_symbol->string_len,
                                                                   descriptor,
                                                                   strlen(descriptor),
                                                                   effective_proc);
                            }
                            rx_sig_free(&expected_signature);
                            free(descriptor);
                        }
                    }
                }
            }

            meta_ix = meta->next;
        }
    }

    if (context->num_interface_methods > 1) {
        qsort(context->interface_methods,
              context->num_interface_methods,
              sizeof(*context->interface_methods),
              compare_runtime_interface_method_entries);
    }
    rxvm_link_index_free(index);
}

static proc_runtime *resolve_runtime_method(rxvm_context *context,
                                            const char *class_name,
                                            size_t class_name_length,
                                            const char *descriptor,
                                            size_t descriptor_length) {
    size_t lower;
    size_t upper;
    char *proc_name;
    proc_runtime *called_function;
    char *descriptor_text;
    rx_callable_signature expected_signature;

    if (!context || !class_name || !class_name_length || !descriptor || !descriptor_length) return 0;

    if (context->link_dirty || context->interface_method_registry_dirty || context->interface_factory_registry_dirty) {
        rxvm_link(context);
    }

    lower = 0;
    upper = context->num_interface_methods;
    while (lower < upper) {
        size_t middle = lower + (upper - lower) / 2;
        rxvm_interface_method_entry *entry = &context->interface_methods[middle];
        int comparison = compare_runtime_interface_method_key(
                class_name, class_name_length, descriptor, descriptor_length, entry);

        if (comparison < 0) upper = middle;
        else if (comparison > 0) lower = middle + 1;
        else {
            return entry->method_proc;
        }
    }

    descriptor_text = dup_runtime_name(descriptor, descriptor_length);
    if (!descriptor_text) return 0;
    if (!rx_sig_parse_descriptor(descriptor_text, &expected_signature)) {
        rxvm_internal_free(descriptor_text);
        return 0;
    }

    proc_name = build_runtime_member_name(class_name,
                                          class_name_length,
                                          expected_signature.name,
                                          strlen(expected_signature.name));
    if (!proc_name) {
        rx_sig_free(&expected_signature);
        rxvm_internal_free(descriptor_text);
        return 0;
    }
    called_function = rxvm_link_index_resolve_procedure(context, 0, proc_name, strlen(proc_name));
    rxvm_internal_free(proc_name);
    if (called_function &&
        !runtime_proc_matches_signature(context, 0, called_function, &expected_signature)) {
        called_function = 0;
    }
    rx_sig_free(&expected_signature);
    rxvm_internal_free(descriptor_text);
    return called_function;
}

int rxvm_invoke_method_descriptor(rxvm_context *context,
                                  value *receiver,
                                  const char *method_descriptor,
                                  size_t argc,
                                  value **args,
                                  value *result, value *diagnostic_out) {
    const char *class_name;
    size_t class_name_length;
    proc_runtime *method;
    proc_runtime *saved_ext_proc;
    int saved_ext_argc;
    value **saved_ext_args;
    value *saved_ext_ret;
    value **method_args;
    value *method_result;
    char *dummy_argv[] = {"rxpa_callmethod"};
    rx_callable_signature expected_signature;
    size_t index;
    int initialization_rc;
    int run_status;

    if (diagnostic_out) value_zero(diagnostic_out);
    if (!context || !receiver || !method_descriptor || !*method_descriptor ||
        !result || (argc && !args) || argc > (size_t)INT_MAX - 1u) {
        return SIGNAL_INVALID_ARGUMENTS;
    }
    if (value_is_uninitialized_object(receiver)) {
        return SIGNAL_OBJECT_NOT_INITIALIZED;
    }
    if (!rx_sig_parse_descriptor(method_descriptor, &expected_signature)) {
        return SIGNAL_INVALID_ARGUMENTS;
    }
    rx_sig_free(&expected_signature);

    class_name = runtime_value_type_name(receiver, &class_name_length);
    if (!class_name || !class_name_length) {
        return SIGNAL_INVALID_ARGUMENTS;
    }
    method = resolve_runtime_method(context,
                                    class_name,
                                    class_name_length,
                                    method_descriptor,
                                    strlen(method_descriptor));
    if (!method) return SIGNAL_FUNCTION_NOT_FOUND;
    if (method->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT)
        return SIGNAL_INVALID_ARGUMENTS;

    method_args = rxvm_memory_alloc_bytes(
            context->worker.memory_worker,
            sizeof(*method_args) * (argc + 1u));
    if (!method_args) return SIGNAL_FAILURE;
    method_args[0] = receiver;
    for (index = 0; index < argc; index++) {
        if (!args[index]) {
            (void)rxvm_memory_release(method_args);
            return SIGNAL_INVALID_ARGUMENTS;
        }
        method_args[index + 1u] = args[index];
    }

    method_result = value_f_in(context->worker.memory_worker);
    if (!method_result) {
        (void)rxvm_memory_release(method_args);
        return SIGNAL_FAILURE;
    }

    saved_ext_proc = context->ext_proc;
    saved_ext_argc = context->ext_argc;
    saved_ext_args = context->ext_args;
    saved_ext_ret = context->ext_ret;

    context->ext_proc = method;
    context->ext_argc = (int)argc + 1;
    context->ext_args = method_args;
    context->ext_ret = method_result;

    initialization_rc = context->initializer_depth != 0u
            ? 0 : rxvm_initialize(context);
    if ((context->initializer_depth != 0u || initialization_rc != 0) &&
        rxvm_ensure_callee_initialized(context, 0, method) != 0) {
        context->ext_proc = saved_ext_proc;
        context->ext_argc = saved_ext_argc;
        context->ext_args = saved_ext_args;
        context->ext_ret = saved_ext_ret;
        value_free(method_result);
        (void)rxvm_memory_release(method_args);
        return SIGNAL_FAILURE;
    }

    /* Rexx callbacks recursively enter the owning worker; C callbacks use
     * their loaded RXPA policy. Neither the integer result nor a cached integer
     * field in a non-integer result is an execution status. */
    run_status = method->binarySpace
            ? run_external_diagnostic_status(context, 0, dummy_argv, diagnostic_out)
            : invoke_runtime_native_member(context, method, (int)argc + 1,
                                            method_args, method_result, diagnostic_out);
    if (run_status != 0) {
        context->ext_proc = saved_ext_proc;
        context->ext_argc = saved_ext_argc;
        context->ext_args = saved_ext_args;
        context->ext_ret = saved_ext_ret;
        value_free(method_result);
        (void)rxvm_memory_release(method_args);
        if (run_status > RXSIGNAL_NONE && run_status < RXSIGNAL_MAX) {
            return run_status;
        }
        return SIGNAL_FAILURE;
    }
    copy_value(result, method_result);

    context->ext_proc = saved_ext_proc;
    context->ext_argc = saved_ext_argc;
    context->ext_args = saved_ext_args;
    context->ext_ret = saved_ext_ret;
    value_free(method_result);
    (void)rxvm_memory_release(method_args);
    return SIGNAL_NONE;
}

void rxvm_rebuild_interface_factory_registry(rxvm_context *context) {
    size_t mod_index;
    rxvm_link_index *index;

    if (!context) return;

    index = rxvm_link_index_build(context);
    clear_runtime_interface_factories(context);
    /* A missing optional index selects the original metadata walks. */

    for (mod_index = 0; mod_index < context->num_modules; mod_index++) {
        module *mod;
        int meta_ix;

        mod = context->modules[mod_index];
        meta_ix = mod->meta_head;

        while (meta_ix != -1) {
            meta_entry *meta;

            meta = (meta_entry *) (mod->segment.const_pool + meta_ix);
            if (meta->base.type == META_IMPLEMENTS) {
                meta_implements_constant *impl_meta;
                string_constant *class_symbol;
                string_constant *interface_symbol;
                rxvm_link_member_cursor members;
                module *iface_mod;
                meta_entry *iface_meta;

                impl_meta = (meta_implements_constant *) meta;
                class_symbol = get_runtime_string_constant(mod, impl_meta->symbol);
                interface_symbol = get_runtime_string_constant(mod, impl_meta->interface_symbol);

                if (!class_symbol || !interface_symbol) {
                    meta_ix = meta->next;
                    continue;
                }

                rxvm_link_member_cursor_init(&members, context, index,
                                              interface_symbol->string, interface_symbol->string_len);
                while ((iface_meta = rxvm_link_member_cursor_next(&members, &iface_mod)) != 0) {
                    if (iface_meta->base.type == META_MEMBER) {
                        meta_member_constant *member_meta;
                        string_constant *owner_symbol;
                        string_constant *kind_symbol;
                        string_constant *member_symbol;
                        string_constant *type_symbol;
                        string_constant *args_symbol;

                        member_meta = (meta_member_constant *) iface_meta;
                        owner_symbol = get_runtime_string_constant(iface_mod, member_meta->owner);
                        kind_symbol = get_runtime_string_constant(iface_mod, member_meta->kind);
                        member_symbol = get_runtime_string_constant(iface_mod, member_meta->member);
                        type_symbol = get_runtime_string_constant(iface_mod, member_meta->type);
                        args_symbol = get_runtime_string_constant(iface_mod, member_meta->args);

                        if (owner_symbol && kind_symbol && member_symbol && type_symbol && args_symbol &&
                            kind_symbol->string_len == 7 &&
                            memcmp(kind_symbol->string, "factory", 7) == 0 &&
                            owner_symbol->string_len == interface_symbol->string_len &&
                            memcmp(owner_symbol->string, interface_symbol->string, interface_symbol->string_len) == 0) {
                            char *factory_proc_name;
                            char *match_proc_name;
                            char *selector_name;
                            char *descriptor;
                            proc_runtime *factory_proc;
                            proc_runtime *match_proc;
                            rx_callable_signature expected_factory;
                            rx_callable_signature expected_match;
                            int factory_signature_ready;
                            int match_signature_ready;

                            factory_proc_name = build_runtime_factory_proc_name(class_symbol->string,
                                                                                class_symbol->string_len,
                                                                                member_symbol->string,
                                                                                member_symbol->string_len);
                            match_proc_name = build_runtime_match_proc_name(class_symbol->string,
                                                                           class_symbol->string_len,
                                                                           member_symbol->string,
                                                                           member_symbol->string_len);
                            if (!factory_proc_name) {
                                if (match_proc_name)
                                    rxvm_internal_free(match_proc_name);
                                continue;
                            }

                            descriptor = build_runtime_factory_descriptor(interface_symbol,
                                                                          member_symbol,
                                                                          type_symbol,
                                                                          args_symbol);
                            selector_name = build_runtime_factory_selector_name(interface_symbol,
                                                                               member_symbol);
                            rx_sig_init_empty(&expected_factory);
                            rx_sig_init_empty(&expected_match);
                            factory_signature_ready = descriptor && selector_name &&
                                                      rx_sig_init_from_parts(&expected_factory,
                                                                             selector_name,
                                                                             type_symbol->string,
                                                                             args_symbol->string);
                            match_signature_ready = factory_signature_ready &&
                                                    rx_sig_init_from_parts(&expected_match,
                                                                           "",
                                                                           ".int",
                                                                           args_symbol->string);
                            if (!descriptor || !factory_signature_ready || !match_signature_ready) {
                                rx_sig_free(&expected_factory);
                                rx_sig_free(&expected_match);
                                if (descriptor) free(descriptor);
                                if (selector_name)
                                    rxvm_internal_free(selector_name);
                                rxvm_internal_free(factory_proc_name);
                                if (match_proc_name)
                                    rxvm_internal_free(match_proc_name);
                                continue;
                            }

                            factory_proc = rxvm_link_index_resolve_procedure(context, index, factory_proc_name, strlen(factory_proc_name));
                            match_proc = match_proc_name ?
                                         rxvm_link_index_resolve_procedure(context, index, match_proc_name, strlen(match_proc_name)) :
                                         0;
                            rxvm_internal_free(factory_proc_name);
                            if (match_proc_name)
                                rxvm_internal_free(match_proc_name);

                            if (factory_proc &&
                                runtime_proc_matches_signature(context, index, factory_proc, &expected_factory) &&
                                (!match_proc || runtime_proc_matches_signature(context, index, match_proc, &expected_match))) {
                                add_runtime_interface_factory_entry(context,
                                                                    interface_symbol->string,
                                                                    interface_symbol->string_len,
                                                                    member_symbol->string,
                                                                    member_symbol->string_len,
                                                                    descriptor,
                                                                    strlen(descriptor),
                                                                    class_symbol->string,
                                                                    class_symbol->string_len,
                                                                    match_proc,
                                                                    factory_proc);
                            }
                            rx_sig_free(&expected_factory);
                            rx_sig_free(&expected_match);
                            rxvm_internal_free(selector_name);
                            free(descriptor);
                        }
                    }
                }
            }

            meta_ix = meta->next;
        }
    }

    if (context->num_interface_factories > 1) {
        qsort(context->interface_factories,
              context->num_interface_factories,
              sizeof(*context->interface_factories),
              compare_runtime_interface_factory_entries);
    }
    rxvm_link_index_free(index);
}

static void parse_runtime_factory_selector(const char *selector,
                                           size_t selector_length,
                                           const char **interface_name,
                                           size_t *interface_name_length,
                                           const char **factory_name,
                                           size_t *factory_name_length) {
    const char *selector_start;
    const char *selector_end;
    const char *sep;

    if (interface_name) *interface_name = selector;
    if (interface_name_length) *interface_name_length = selector_length;
    if (factory_name) *factory_name = "*";
    if (factory_name_length) *factory_name_length = 1;

    if (!selector || !selector_length) return;

    selector_start = selector;
    selector_end = selector_start + selector_length;
    sep = 0;
    while (!sep && selector + 1 < selector_end) {
        if ((selector[0] == ':' && selector[1] == ':') ||
            (selector[0] == '.' && selector[1] == '.')) {
            sep = selector;
            break;
        }
        selector++;
    }
    if (!sep) return;

    if (interface_name) *interface_name = selector_start;
    if (interface_name_length) *interface_name_length = (size_t) (sep - selector_start);
    if (factory_name) *factory_name = sep + 2;
    if (factory_name_length) *factory_name_length = selector_length - ((size_t) (sep - selector_start) + 2);
}

static int runtime_factory_descriptor_matches(rxvm_context *context,
                                              const rx_callable_signature *expected_signature,
                                              const rx_callable_signature *registered_signature,
                                              const char *interface_name,
                                              size_t interface_name_length) {
    rx_callable_compare_options options;
    int matches;

    if (!context || !expected_signature || !registered_signature ||
        !interface_name || !interface_name_length) {
        return 0;
    }

    memset(&options, 0, sizeof(options));
    options.allow_return_covariance = 1;
    options.type_assignable = runtime_signature_type_assignable;
    options.userdata = context;

    matches = rx_sig_matches_contract(expected_signature, registered_signature, &options);
    if (!matches &&
        expected_signature->name && registered_signature->name &&
        strcmp(expected_signature->name, registered_signature->name) == 0 &&
        rx_sig_args_match(expected_signature, registered_signature) &&
        runtime_type_matches_contract_name(expected_signature->return_type,
                                           interface_name,
                                           interface_name_length) &&
        runtime_type_matches_contract_name(registered_signature->return_type,
                                           interface_name,
                                           interface_name_length)) {
        matches = 1;
    }

    return matches;
}

static int resolve_runtime_factory(rxvm_context *context,
                                   const char *descriptor,
                                   size_t descriptor_length,
                                   rxinteger argc,
                                   value **args,
                                   proc_runtime **factory_out,
                                   char **error_out) {
    char *descriptor_text;
    rx_callable_signature expected_signature;
    const char *selector;
    size_t selector_length;
    const char *interface_name;
    size_t interface_name_length;
    const char *factory_name;
    size_t factory_name_length;
    size_t entry_index;
    proc_runtime *best_factory;
    rxinteger best_score;
    char *best_class_name;
    size_t best_class_name_length;
    int saw_candidate;
    int saw_positive_score;
    size_t bucket_start;
    size_t bucket_end;

    if (factory_out) *factory_out = 0;
    if (error_out) *error_out = 0;
    if (!context || !descriptor || !descriptor_length || !factory_out) return 0;

    if (context->link_dirty || context->interface_factory_registry_dirty) {
        rxvm_link(context);
    }

    descriptor_text = dup_runtime_name(descriptor, descriptor_length);
    if (!descriptor_text) return 0;
    if (!rx_sig_parse_descriptor(descriptor_text, &expected_signature)) {
        if (error_out) *error_out = build_interface_factory_error("Invalid interface factory descriptor ", descriptor, descriptor_length);
        rxvm_internal_free(descriptor_text);
        return 0;
    }

    selector = expected_signature.name;
    selector_length = strlen(selector);
    parse_runtime_factory_selector(selector, selector_length,
                                   &interface_name, &interface_name_length,
                                   &factory_name, &factory_name_length);
    if (!interface_name_length || !factory_name_length) {
        if (error_out) *error_out = build_interface_factory_error("No interface factory providers for ", selector, selector_length);
        rx_sig_free(&expected_signature);
        rxvm_internal_free(descriptor_text);
        return 0;
    }

    bucket_start = 0;
    bucket_end = context->num_interface_factories;
    while (bucket_start < bucket_end) {
        size_t middle = bucket_start + (bucket_end - bucket_start) / 2;
        int comparison = compare_runtime_interface_factory_key(
                interface_name, interface_name_length,
                factory_name, factory_name_length,
                &context->interface_factories[middle]);

        if (comparison > 0) bucket_start = middle + 1;
        else bucket_end = middle;
    }

    best_factory = 0;
    best_score = 0;
    best_class_name = 0;
    best_class_name_length = 0;
    saw_candidate = 0;
    saw_positive_score = 0;

    for (entry_index = bucket_start;
         entry_index < context->num_interface_factories;
         entry_index++) {
        rxvm_interface_factory_entry *entry;
        rxinteger score;

        entry = &context->interface_factories[entry_index];
        if (compare_runtime_interface_factory_key(
                interface_name, interface_name_length,
                factory_name, factory_name_length, entry) != 0) break;

        saw_candidate = 1;
        if (!runtime_factory_descriptor_matches(context,
                                                &expected_signature,
                                                &entry->signature,
                                                interface_name,
                                                interface_name_length)) {
            continue;
        }

        score = 1;
        if (entry->match_proc &&
            !invoke_runtime_factory_match(context, entry->match_proc, argc, args, &score)) {
            if (error_out) *error_out = build_interface_factory_error("Failed to evaluate interface factory match for ", selector, selector_length);
            if (best_class_name) rxvm_internal_free(best_class_name);
            rx_sig_free(&expected_signature);
            rxvm_internal_free(descriptor_text);
            return 0;
        }
        if (score > 0) {
            saw_positive_score = 1;
            if (!best_factory ||
                score > best_score ||
                (score == best_score &&
                 compare_runtime_name(entry->class_name, entry->class_name_length,
                                      best_class_name, best_class_name_length) < 0)) {
                char *new_best_name;

                new_best_name = dup_runtime_name(entry->class_name, entry->class_name_length);
                if (!new_best_name) {
                    if (error_out) *error_out = build_interface_factory_error("Failed to resolve factory provider for ", selector, selector_length);
                    if (best_class_name) rxvm_internal_free(best_class_name);
                    rx_sig_free(&expected_signature);
                    rxvm_internal_free(descriptor_text);
                    return 0;
                }

                if (best_class_name) rxvm_internal_free(best_class_name);
                best_class_name = new_best_name;
                best_class_name_length = entry->class_name_length;
                best_score = score;
                best_factory = entry->factory_proc;
            }
        }
    }

    if (best_class_name) rxvm_internal_free(best_class_name);

    if (!saw_candidate) {
        if (error_out) *error_out = build_interface_factory_error("No interface factory providers for ", selector, selector_length);
        rx_sig_free(&expected_signature);
        rxvm_internal_free(descriptor_text);
        return 0;
    }

    if (!saw_positive_score || !best_factory) {
        if (error_out) *error_out = build_interface_factory_error("No matching interface factory provider for ", selector, selector_length);
        rx_sig_free(&expected_signature);
        rxvm_internal_free(descriptor_text);
        return 0;
    }

    *factory_out = best_factory;
    rx_sig_free(&expected_signature);
    rxvm_internal_free(descriptor_text);
    return 1;
}

static RxGraph *runtime_module_graph(module *mod) {
    return mod && mod->file ? mod->file->semantic_graph : 0;
}

static proc_runtime *runtime_graph_procedure_unbound(rxvm_context *context,
                                                     const RxGraph *graph,
                                                     RxCallableId callable) {
    RxGraphCallableView view;
    size_t module_index;

    if (!context || !graph || callable == RX_GRAPH_NONE ||
        !rx_graph_callable(graph, callable, &view)) return 0;
    for (module_index = 0u; module_index < context->num_modules; module_index++) {
        module *mod;
        size_t proc_index;

        mod = context->modules[module_index];
        if (!mod || !mod->file || mod->file->semantic_graph != graph ||
            mod->file->semantic_module_index != view.procedure.module_index) continue;
        for (proc_index = 0u; proc_index < mod->procedure_count; proc_index++) {
            if (mod->procedures[proc_index].start == view.procedure.procedure_offset) {
                return &mod->procedures[proc_index];
            }
        }
        return 0;
    }
    return 0;
}

static int runtime_graph_factory_entry_matches(
        rxvm_context *context,
        const rx_callable_signature *expected_signature,
        const char *interface_name,
        size_t interface_name_length,
        const rxvm_interface_factory_entry *entry) {
    if (!context || !expected_signature || !interface_name ||
        !interface_name_length || !entry ||
        !rx_sig_args_match(expected_signature, &entry->signature)) return 0;
    if (expected_signature->return_type && entry->signature.return_type &&
        strcmp(expected_signature->return_type,
               entry->signature.return_type) == 0) return 1;
    if (runtime_signature_type_assignable(context,
                                          entry->signature.return_type,
                                          expected_signature->return_type)) return 1;
    return runtime_type_matches_contract_name(expected_signature->return_type,
                                              interface_name,
                                              interface_name_length) &&
           runtime_type_matches_contract_name(entry->signature.return_type,
                                              interface_name,
                                              interface_name_length);
}

static size_t rxvm_bind_graph_factory(
        rxvm_context *context,
        rxvm_graph_binding *binding,
        RxFactoryId factory,
        rxvm_graph_provider_binding *providers,
        size_t provider_capacity) {
    RxGraphFactoryView factory_view;
    RxGraphMemberView member_view;
    rxvm_graph_factory_binding *factory_binding;
    rx_callable_signature expected_signature;
    const char *interface_name;
    size_t interface_name_length;
    size_t bucket_start;
    size_t bucket_end;
    size_t entry_index;
    size_t provider_count;

    if (!context || !binding || factory >= binding->factory_count ||
        !binding->factory_bindings ||
        !rx_graph_factory(binding->graph, factory, &factory_view) ||
        !rx_graph_member(binding->graph, factory_view.member, &member_view)) {
        return 0u;
    }
    factory_binding = &binding->factory_bindings[factory];
    interface_name = rx_graph_type_name(binding->graph,
                                        factory_view.interface_type);
    if (!interface_name || !member_view.name || !member_view.descriptor) return 0u;
    interface_name_length = strlen(interface_name);
    factory_binding->interface_name = interface_name;
    factory_binding->member_name = member_view.name;

    if (!rx_sig_parse_descriptor(member_view.descriptor,
                                 &expected_signature)) return 0u;
    bucket_start = 0u;
    bucket_end = context->num_interface_factories;
    while (bucket_start < bucket_end) {
        size_t middle;
        int comparison;

        middle = bucket_start + (bucket_end - bucket_start) / 2u;
        comparison = compare_runtime_interface_factory_key(
            interface_name, interface_name_length,
            member_view.name, strlen(member_view.name),
            &context->interface_factories[middle]);
        if (comparison > 0) bucket_start = middle + 1u;
        else bucket_end = middle;
    }

    provider_count = 0u;
    for (entry_index = bucket_start;
         entry_index < context->num_interface_factories;
         entry_index++) {
        const rxvm_interface_factory_entry *entry;
        rxvm_graph_provider_binding *provider;

        entry = &context->interface_factories[entry_index];
        if (compare_runtime_interface_factory_key(
                interface_name, interface_name_length,
                member_view.name, strlen(member_view.name), entry) != 0) break;
        if (!runtime_graph_factory_entry_matches(context,
                                                 &expected_signature,
                                                 interface_name,
                                                 interface_name_length,
                                                 entry)) continue;
        if (providers && provider_count < provider_capacity) {
            provider = &providers[provider_count];
            provider->class_name = entry->class_name;
            provider->factory_target = entry->factory_proc;
            provider->match_target = entry->match_proc;
            provider->requires_match = entry->match_proc != 0;
        }
        provider_count++;
    }
    rx_sig_free(&expected_signature);

    if (providers && provider_count <= provider_capacity) {
        factory_binding->providers = provider_count ? providers : 0;
        factory_binding->provider_count = provider_count;
        if (provider_count == 1u && !providers[0].requires_match) {
            factory_binding->direct_target = providers[0].factory_target;
        }
    }
    return provider_count;
}

void rxvm_free_graph_bindings(rxvm_context *context) {
    size_t binding_index;
    size_t module_index;

    if (!context) return;
    for (module_index = 0u; module_index < context->num_modules; module_index++) {
        if (context->modules[module_index]) {
            context->modules[module_index]->graph_binding = 0;
        }
    }
    for (binding_index = 0u;
         binding_index < context->graph_binding_count;
         binding_index++) {
        rxvm_graph_binding *binding;
        binding = context->graph_bindings[binding_index];
        if (!binding) continue;
        (void)rxvm_memory_release(binding->callable_targets);
        (void)rxvm_memory_release(binding->factory_bindings);
        (void)rxvm_memory_release(binding->provider_bindings);
        (void)rxvm_memory_release(binding);
    }
    (void)rxvm_memory_release(context->graph_bindings);
    context->graph_bindings = 0;
    context->graph_binding_count = 0u;
    context->graph_binding_capacity = 0u;
}

void rxvm_rebuild_graph_bindings(rxvm_context *context) {
    size_t module_index;
    size_t binding_index;

    if (!context) return;
#ifdef RXVM_RESEARCH_JIT_SWITCH
    for (module_index = 0; module_index < context->num_modules; ++module_index)
        rxvm_restore_jit_image(context->modules[module_index]);
#endif
    rxvm_free_graph_bindings(context);
    for (module_index = 0u; module_index < context->num_modules; module_index++) {
        module *mod;
        RxGraph *graph;
        rxvm_graph_binding *binding;

        mod = context->modules[module_index];
        graph = runtime_module_graph(mod);
        if (!graph) continue;
        binding = 0;
        for (binding_index = 0u;
             binding_index < context->graph_binding_count;
             binding_index++) {
            if (context->graph_bindings[binding_index]->graph == graph) {
                binding = context->graph_bindings[binding_index];
                break;
            }
        }
        if (!binding) {
            size_t callable_count;
            size_t factory_count;
            if (context->graph_binding_count == context->graph_binding_capacity) {
                size_t new_capacity;
                rxvm_graph_binding **new_bindings;
                new_capacity = context->graph_binding_capacity
                    ? context->graph_binding_capacity * 2u : 4u;
                if (new_capacity < context->graph_binding_count ||
                    new_capacity > SIZE_MAX / sizeof(*new_bindings)) {
                    RX_PANIC_OOM("size rxvm graph bindings", (size_t)-1, mod->name);
                }
                new_bindings = (rxvm_graph_binding **)rxvm_memory_resize_bytes(
                    context->worker.memory_worker, context->graph_bindings,
                    context->graph_binding_count * sizeof(*new_bindings),
                    new_capacity * sizeof(*new_bindings));
                if (!new_bindings) {
                    RX_PANIC_OOM("realloc rxvm graph bindings",
                                 new_capacity * sizeof(*new_bindings),
                                 mod->name);
                }
                context->graph_bindings = new_bindings;
                context->graph_binding_capacity = new_capacity;
            }
            binding = (rxvm_graph_binding *)rxvm_memory_calloc_bytes(
                    context->worker.memory_worker, 1u, sizeof(*binding));
            if (!binding) {
                RX_PANIC_OOM("calloc rxvm graph binding", sizeof(*binding), mod->name);
            }
            callable_count = rx_graph_callable_count(graph);
            factory_count = rx_graph_factory_count(graph);
            binding->graph = graph;
            binding->callable_count = callable_count;
            binding->factory_count = factory_count;
            if (callable_count) {
                if (callable_count > SIZE_MAX / sizeof(*binding->callable_targets)) {
                    RX_PANIC_OOM("size rxvm callable bindings", (size_t)-1, mod->name);
                }
                binding->callable_targets = (proc_runtime **)
                    rxvm_memory_calloc_bytes(
                        context->worker.memory_worker, callable_count,
                        sizeof(*binding->callable_targets));
                if (!binding->callable_targets) {
                    RX_PANIC_OOM("calloc rxvm callable bindings",
                                 callable_count * sizeof(*binding->callable_targets),
                                 mod->name);
                }
            }
            if (factory_count) {
                if (factory_count > SIZE_MAX / sizeof(*binding->factory_bindings)) {
                    RX_PANIC_OOM("size rxvm factory bindings", (size_t)-1, mod->name);
                }
                binding->factory_bindings = (rxvm_graph_factory_binding *)
                    rxvm_memory_calloc_bytes(
                        context->worker.memory_worker, factory_count,
                        sizeof(*binding->factory_bindings));
                if (!binding->factory_bindings) {
                    RX_PANIC_OOM("calloc rxvm factory bindings",
                                 factory_count * sizeof(*binding->factory_bindings),
                                 mod->name);
                }
            }
            context->graph_bindings[context->graph_binding_count++] = binding;
        }
        mod->graph_binding = binding;
    }
    for (binding_index = 0u;
         binding_index < context->graph_binding_count;
         binding_index++) {
        rxvm_graph_binding *binding;
        RxCallableId callable;
        binding = context->graph_bindings[binding_index];
        for (callable = 0u; callable < binding->callable_count; callable++) {
            binding->callable_targets[callable] =
                runtime_graph_procedure_unbound(context,
                                                binding->graph,
                                                callable);
        }
        if (binding->factory_count) {
            size_t provider_offset;
            RxFactoryId factory;

            binding->provider_count = 0u;
            for (factory = 0u; factory < binding->factory_count; factory++) {
                size_t count;
                count = rxvm_bind_graph_factory(context,
                                                binding,
                                                factory,
                                                0,
                                                0u);
                if (count > SIZE_MAX - binding->provider_count) {
                    RX_PANIC_OOM("size rxvm provider bindings", (size_t)-1, 0);
                }
                binding->provider_count += count;
            }
            if (binding->provider_count) {
                if (binding->provider_count >
                    SIZE_MAX / sizeof(*binding->provider_bindings)) {
                    RX_PANIC_OOM("size rxvm provider bindings", (size_t)-1, 0);
                }
                binding->provider_bindings =
                    (rxvm_graph_provider_binding *)rxvm_memory_calloc_bytes(
                        context->worker.memory_worker, binding->provider_count,
                        sizeof(*binding->provider_bindings));
                if (!binding->provider_bindings) {
                    RX_PANIC_OOM("calloc rxvm provider bindings",
                                 binding->provider_count *
                                     sizeof(*binding->provider_bindings),
                                 0);
                }
            }
            provider_offset = 0u;
            for (factory = 0u; factory < binding->factory_count; factory++) {
                size_t count;
                if (provider_offset > binding->provider_count) {
                    RX_PANIC_OOM("validate rxvm provider bindings", (size_t)-1, 0);
                }
                count = rxvm_bind_graph_factory(
                    context,
                    binding,
                    factory,
                    binding->provider_bindings
                        ? binding->provider_bindings + provider_offset : 0,
                    binding->provider_count - provider_offset);
                if (count > binding->provider_count - provider_offset) {
                    RX_PANIC_OOM("validate rxvm provider bindings", (size_t)-1, 0);
                }
                provider_offset += count;
            }
        }
    }
    context->semantic_generation = context->semantic_generation == UINT64_MAX
        ? 1u : context->semantic_generation + 1u;
}

static proc_runtime *resolve_runtime_graph_method(
                                                  const rxvm_graph_binding *binding,
                                                  value *object_value,
                                                  RxMemberId member) {
    RxCallableId callable;

    if (!object_value || !object_value->object_type ||
        !object_value->object_type->graph) return 0;
    if (!binding || binding->graph != object_value->object_type->graph) return 0;
    callable = rx_graph_type_ref_dispatch(object_value->object_type, member);
    return rxvm_bound_graph_callable(binding, callable);
}

RX_INLINE proc_runtime *resolve_runtime_graph_method_cached(
        rxvm_context *context,
        const rxvm_graph_binding *binding,
        rxvm_dynamic_site_cache *cache,
        value *object_value,
        RxMemberId member) {
    proc_runtime *target;
    uint32_t way;

    if (!cache) {
        RXVM_PANEL_COUNT(RXVM_PANEL_METHOD_CACHE_BYPASS, 1, 0);
        return resolve_runtime_graph_method(binding, object_value, member);
    }
    if (cache->generation != context->semantic_generation) {
        memset(&cache->value, 0, sizeof(cache->value));
        cache->generation = context->semantic_generation;
    }
    for (way = 0u; way < RXVM_METHOD_CACHE_WAYS; way++) {
        if (cache->value.method.types[way] == object_value->object_type) {
            RXVM_PANEL_COUNT(RXVM_PANEL_METHOD_CACHE_HIT, 1, 0);
            return cache->value.method.targets[way];
        }
    }
    RXVM_PANEL_COUNT(RXVM_PANEL_METHOD_CACHE_MISS, 1, 0);
    target = resolve_runtime_graph_method(binding, object_value, member);
    if (target) {
        way = cache->value.method.next_way++ % RXVM_METHOD_CACHE_WAYS;
        cache->value.method.types[way] = object_value->object_type;
        cache->value.method.targets[way] = target;
    }
    return target;
}

static char *build_runtime_graph_factory_error(
        const char *prefix,
        const rxvm_graph_factory_binding *binding) {
    const char *member_name;
    size_t interface_length;
    size_t member_length;
    char *selector;
    char *message;

    if (!prefix || !binding || !binding->interface_name) return 0;
    member_name = binding->member_name;
    interface_length = strlen(binding->interface_name);
    if (!member_name || strcmp(member_name, "*") == 0) {
        return build_interface_factory_error(prefix,
                                             binding->interface_name,
                                             interface_length);
    }
    member_length = strlen(member_name);
    if (interface_length > SIZE_MAX - member_length - 3u) return 0;
    selector = (char *)rxvm_internal_alloc(
            interface_length + member_length + 3u);
    if (!selector) return 0;
    memcpy(selector, binding->interface_name, interface_length);
    selector[interface_length] = '.';
    selector[interface_length + 1u] = '.';
    memcpy(selector + interface_length + 2u, member_name, member_length + 1u);
    message = build_interface_factory_error(prefix,
                                            selector,
                                            interface_length + member_length + 2u);
    rxvm_internal_free(selector);
    return message;
}

static int resolve_runtime_graph_factory(rxvm_context *context,
                                         const rxvm_graph_factory_binding *binding,
                                         rxinteger argc,
                                         value **args,
                                         proc_runtime **factory_out,
                                         char **error_out) {
    size_t position;
    proc_runtime *best_factory;
    rxinteger best_score;
    const char *best_class_name;
    int saw_positive_score;

    if (factory_out) *factory_out = 0;
    if (error_out) *error_out = 0;
    if (!context || !binding || !factory_out ||
        !binding->provider_count) return -1;
    best_factory = 0;
    best_score = 0;
    best_class_name = 0;
    saw_positive_score = 0;
    for (position = 0u; position < binding->provider_count; position++) {
        const rxvm_graph_provider_binding *provider;
        rxinteger score;

        provider = &binding->providers[position];
        if (!provider->factory_target) continue;
        score = 1;
        if (provider->requires_match &&
            (!provider->match_target ||
             !invoke_runtime_factory_match(context,
                                           provider->match_target,
                                           argc,
                                           args,
                                           &score))) {
            if (error_out) {
                *error_out = build_runtime_graph_factory_error(
                    "Failed to evaluate interface factory match for ", binding);
            }
            return 0;
        }
        if (score <= 0) continue;
        saw_positive_score = 1;
        if (!best_factory || score > best_score ||
            (score == best_score && provider->class_name && best_class_name &&
             strcmp(provider->class_name, best_class_name) < 0)) {
            best_factory = provider->factory_target;
            best_score = score;
            best_class_name = provider->class_name;
        }
    }
    if (!saw_positive_score || !best_factory) {
        if (error_out) {
            *error_out = build_runtime_graph_factory_error(
                "No matching interface factory provider for ", binding);
        }
        return 0;
    }
    *factory_out = best_factory;
    return 1;
}

static int runtime_value_matches_graph_type(rxvm_context *context,
                                            value *object_value,
                                            const RxGraph *target_graph,
                                            RxGraphId target_type) {
    const char *target_name;
    const RxGraphTypeRef *target_type_ref;

    if (!object_value || !target_graph) return 0;
    target_type_ref = rx_graph_type_ref(target_graph, target_type);
    if (!target_type_ref) return 0;
    target_name = target_type_ref->name;
    if (runtime_type_name_is_object_contract(target_name, strlen(target_name))) {
        return object_value->object_type != 0;
    }
    if (object_value->object_type &&
        object_value->object_type->graph == target_graph) {
        return rx_graph_type_ref_supports(object_value->object_type,
                                          target_type_ref);
    }
    return runtime_value_matches_object_type(context,
                                             object_value,
                                             target_name,
                                             strlen(target_name));
}

/* Convert the compiler's "Mmm dd yyyy" date to yyyymmdd. */
static void rxvm_format_compile_date(char compile_date[9]) {
    const char *source_date = __DATE__;

    compile_date[0] = source_date[7];
    compile_date[1] = source_date[8];
    compile_date[2] = source_date[9];
    compile_date[3] = source_date[10];
    compile_date[4] =
            (source_date[0] == 'O' || source_date[0] == 'N' || source_date[0] == 'D')
            ? '1' : '0';
    compile_date[5] =
            source_date[0] == 'J' ? (source_date[1] == 'a' ? '1' :
                                     (source_date[2] == 'n' ? '6' : '7')) :
            source_date[0] == 'F' ? '2' :
            source_date[0] == 'M' ? (source_date[2] == 'r' ? '3' : '5') :
            source_date[0] == 'A' ? (source_date[1] == 'p' ? '4' : '8') :
            source_date[0] == 'S' ? '9' :
            source_date[0] == 'O' ? '0' :
            source_date[0] == 'N' ? '1' :
            source_date[0] == 'D' ? '2' : '0';
    compile_date[6] = source_date[4] == ' ' ? '0' : source_date[4];
    compile_date[7] = source_date[5];
    compile_date[8] = '\0';
}

/* Function to convert an interrupt to a string: interrupt_entry -> Code Description Massage */
const char *interrupt_to_string(unsigned char interrupt) {
    switch (interrupt) {
        case RXSIGNAL_KILL:
            return "KILL";
        case RXSIGNAL_ERROR:
            return "ERROR";
        case RXSIGNAL_OVERFLOW_UNDERFLOW:
            return"OVERFLOW_UNDERFLOW";
        case RXSIGNAL_CONVERSION_ERROR:
            return "CONVERSION_ERROR";
        case RXSIGNAL_UNKNOWN_INSTRUCTION:
            return "UNKNOWN_INSTRUCTION";
        case RXSIGNAL_FUNCTION_NOT_FOUND:
            return "FUNCTION_NOT_FOUND";
        case RXSIGNAL_NOT_IMPLEMENTED:
            return "NOT_IMPLEMENTED";
        case RXSIGNAL_INVALID_SIGNAL_CODE:
            return "INVALID_SIGNAL_CODE";
        case RXSIGNAL_REFERENCE_INVALID:
            return "REFERENCE_INVALID";
        case RXSIGNAL_OBJECT_NOT_INITIALIZED:
            return "OBJECT_NOT_INITIALIZED";
        case RXSIGNAL_RXBIN_CORRUPTION:
            return "RXBIN_CORRUPTION";
        case RXSIGNAL_CANCEL:
            return "CANCEL";
        case RXSIGNAL_OUT_OF_RANGE:
            return "OUT_OF_RANGE";
        case RXSIGNAL_FAILURE:
            return "FAILURE";
        case RXSIGNAL_QUIT:
            return "QUIT";
        case RXSIGNAL_TERM:
            return "TERM";
        case RXSIGNAL_NOTREADY:
            return "NOTREADY";
        case RXSIGNAL_INVALID_ARGUMENTS:
            return "INVALID_ARGUMENTS";
        case RXSIGNAL_DIVISION_BY_ZERO:
            return "DIVISION_BY_ZERO";
        case RXSIGNAL_UNICODE_ERROR:
            return "UNICODE_ERROR";
        case RXSIGNAL_POSIX_HUP:
            return "POSIX_HUP";
        case RXSIGNAL_POSIX_INT:
            return "POSIX_INT";
        case RXSIGNAL_POSIX_USR1:
            return "POSIX_USR1";
        case RXSIGNAL_POSIX_USR2:
            return "POSIX_USR2";;
        case RXSIGNAL_POSIX_CHLD:
            return "POSIX_CHLD";
        case RXSIGNAL_CHANNEL_ERROR:
            return "CHANNEL_ERROR";
        case RXSIGNAL_TASK_FAILURE:
            return "TASK_FAILURE";
        case RXSIGNAL_CLASSIC_SYNTAX:
            return "CLASSIC_SYNTAX";
        case RXSIGNAL_CLASSIC_CONDITION:
            return "CLASSIC_CONDITION";
        case RXSIGNAL_BREAKPOINT:
            return "BREAKPOINT";
        case RXSIGNAL_OTHER:
            return "OTHER";
        default:
            return 0; // Invalid Signal Code
    }
}

/* Function to convert a string to an interrupt: Code Description Massage -> interrupt_entry */
unsigned char string_to_interrupt(const char *interrupt) {
    if (strcmp(interrupt, "KILL") == 0) return RXSIGNAL_KILL;
    if (strcmp(interrupt, "ERROR") == 0) return RXSIGNAL_ERROR;
    if (strcmp(interrupt, "OVERFLOW_UNDERFLOW") == 0) return RXSIGNAL_OVERFLOW_UNDERFLOW;
    if (strcmp(interrupt, "CONVERSION_ERROR") == 0) return RXSIGNAL_CONVERSION_ERROR;
    if (strcmp(interrupt, "UNKNOWN_INSTRUCTION") == 0) return RXSIGNAL_UNKNOWN_INSTRUCTION;
    if (strcmp(interrupt, "FUNCTION_NOT_FOUND") == 0) return RXSIGNAL_FUNCTION_NOT_FOUND;
    if (strcmp(interrupt, "NOT_IMPLEMENTED") == 0) return RXSIGNAL_NOT_IMPLEMENTED;
    if (strcmp(interrupt, "INVALID_SIGNAL_CODE") == 0) return RXSIGNAL_INVALID_SIGNAL_CODE;
    if (strcmp(interrupt, "REFERENCE_INVALID") == 0) return RXSIGNAL_REFERENCE_INVALID;
    if (strcmp(interrupt, "OBJECT_NOT_INITIALIZED") == 0) return RXSIGNAL_OBJECT_NOT_INITIALIZED;
    if (strcmp(interrupt, "RXBIN_CORRUPTION") == 0) return RXSIGNAL_RXBIN_CORRUPTION;
    if (strcmp(interrupt, "CANCEL") == 0) return RXSIGNAL_CANCEL;
    if (strcmp(interrupt, "OUT_OF_RANGE") == 0) return RXSIGNAL_OUT_OF_RANGE;
    if (strcmp(interrupt, "FAILURE") == 0) return RXSIGNAL_FAILURE;
    if (strcmp(interrupt, "QUIT") == 0) return RXSIGNAL_QUIT;
    if (strcmp(interrupt, "TERM") == 0) return RXSIGNAL_TERM;
    if (strcmp(interrupt, "NOTREADY") == 0) return RXSIGNAL_NOTREADY;
    if (strcmp(interrupt, "INVALID_ARGUMENTS") == 0) return RXSIGNAL_INVALID_ARGUMENTS;
    if (strcmp(interrupt, "DIVISION_BY_ZERO") == 0) return RXSIGNAL_DIVISION_BY_ZERO;
    if (strcmp(interrupt, "UNICODE_ERROR") == 0) return RXSIGNAL_UNICODE_ERROR;
    if (strcmp(interrupt, "POSIX_HUP") == 0) return RXSIGNAL_POSIX_HUP;
    if (strcmp(interrupt, "POSIX_INT") == 0) return RXSIGNAL_POSIX_INT;
    if (strcmp(interrupt, "POSIX_USR1") == 0) return RXSIGNAL_POSIX_USR1;
    if (strcmp(interrupt, "POSIX_USR2") == 0) return RXSIGNAL_POSIX_USR2;
    if (strcmp(interrupt, "POSIX_CHLD") == 0) return RXSIGNAL_POSIX_CHLD;
    if (strcmp(interrupt, "CHANNEL_ERROR") == 0) return RXSIGNAL_CHANNEL_ERROR;
    if (strcmp(interrupt, "TASK_FAILURE") == 0) return RXSIGNAL_TASK_FAILURE;
    if (strcmp(interrupt, "CLASSIC_SYNTAX") == 0) return RXSIGNAL_CLASSIC_SYNTAX;
    if (strcmp(interrupt, "CLASSIC_CONDITION") == 0) return RXSIGNAL_CLASSIC_CONDITION;
    if (strcmp(interrupt, "BREAKPOINT") == 0) return RXSIGNAL_BREAKPOINT;
    if (strcmp(interrupt, "OTHER") == 0) return RXSIGNAL_OTHER;
    return RXSIGNAL_MAX; // Invalid Signal Code
}

typedef enum rxsignal_handler_action {
    RXSIGNAL_HANDLER_ACTION_NONE = 0,
    RXSIGNAL_HANDLER_ACTION_SKIP,
    RXSIGNAL_HANDLER_ACTION_FAIL
} rxsignal_handler_action;

/* Signal operands are byte strings: an embedded NUL never truncates a tag. */
static unsigned char rxsignal_operand_code(const char *name, size_t length) {
    unsigned char sig;
    if (!name) return RXSIGNAL_MAX;
    for (sig = 1; sig < RXSIGNAL_MAX; ++sig) {
        const char *known = interrupt_to_string(sig);
        if (strlen(known) == length && !memcmp(known, name, length)) return sig;
    }
    return RXSIGNAL_MAX;
}

static int rxsignal_valid_handler(const proc_runtime *procedure) {
    return procedure && procedure->start != SIZE_MAX &&
           procedure->entry_state_kind != RXBIN_ENTRY_PROGRAM_DEFAULT;
}

static rxsignal_handler_action rxsignal_read_handler_action(value *action) {
    if (!action || action->string_length <= 0) return RXSIGNAL_HANDLER_ACTION_NONE;

    null_terminate_string_buffer(action);
    if (strcmp(action->string_value, "__rxsignal_skip") == 0) return RXSIGNAL_HANDLER_ACTION_SKIP;
    if (strcmp(action->string_value, "__rxsignal_fail") == 0) return RXSIGNAL_HANDLER_ACTION_FAIL;
    return RXSIGNAL_HANDLER_ACTION_NONE;
}

static value *rxsignal_handler_payload(stack_frame *handler_frame) {
    size_t arg_index;
    value *arg;

    if (!handler_frame || !handler_frame->procedure || !handler_frame->procedure->binarySpace) return NULL;
    arg_index = handler_frame->procedure->binarySpace->globals + handler_frame->procedure->locals + 1;
    if (arg_index >= handler_frame->number_locals) return NULL;
    arg = handler_frame->baselocals[arg_index];
    if (!arg || arg->num_attributes < 5 || !arg->attributes) return NULL;
    return arg->attributes[4];
}

static int rxsignal_apply_native_interrupt_mode(unsigned char sig, interrupt_entry *entry) {
    if (!entry || sig == 0 || sig >= RXSIGNAL_MAX) return -1;
    if (entry->response == RXSIGNAL_RESPONSE_IGNORE) {
        return sig != RXSIGNAL_KILL ? ignore_interrupt((int)sig) : 0;
    } else {
        return enable_interrupt((int)sig);
    }
}

/* Native dispositions follow the surviving real frame after a child discards
 * its private policy. This is a cold retirement operation, never a dispatch
 * check. Unsaved child setters have no stack node to restore their mode. */
static void rxsignal_restore_native_interrupt_modes(stack_frame *frame) {
    unsigned char sig;
    if (!frame || !frame->interrupt_table) return;
    for (sig = 1; sig < RXSIGNAL_MAX; ++sig)
        rxsignal_apply_native_interrupt_mode(sig, &frame->interrupt_table[sig - 1]);
}

#ifdef CREXX_VM_INSTRUMENTATION_TEST
#if defined(CREXX_VM_SINGLE_THREADED)
#define RXVM_SIGNAL_TEST_LOCAL
#elif defined(_MSC_VER)
#define RXVM_SIGNAL_TEST_LOCAL __declspec(thread)
#else
#define RXVM_SIGNAL_TEST_LOCAL __thread
#endif
static RXVM_SIGNAL_TEST_LOCAL size_t signal_allocation_failure_after = SIZE_MAX;
static RXVM_SIGNAL_TEST_LOCAL void (*signal_failure_observer)(const stack_frame *, void *);
static RXVM_SIGNAL_TEST_LOCAL void *signal_failure_userdata;
#undef RXVM_SIGNAL_TEST_LOCAL
void rxvm_signal_instruction_test_fail_after(size_t allocations) {
    signal_allocation_failure_after = allocations;
}
void rxvm_signal_instruction_test_reset(void) {
    signal_allocation_failure_after = SIZE_MAX;
    signal_failure_observer = NULL;
    signal_failure_userdata = NULL;
}
void rxvm_signal_instruction_test_observe(
        void (*observer)(const stack_frame *, void *), void *userdata) {
    signal_failure_observer = observer;
    signal_failure_userdata = userdata;
}
#endif

static void rxsignal_observe_instruction_failure(const stack_frame *frame) {
#ifdef CREXX_VM_INSTRUMENTATION_TEST
    if (signal_failure_observer) signal_failure_observer(frame, signal_failure_userdata);
#else
    (void)frame;
#endif
}

static void *rxsignal_allocate_policy(stack_frame *frame, size_t size) {
#ifdef CREXX_VM_INSTRUMENTATION_TEST
    if (signal_allocation_failure_after != SIZE_MAX) {
        if (!signal_allocation_failure_after) {
            rxsignal_observe_instruction_failure(frame);
            return NULL;
        }
        --signal_allocation_failure_after;
    }
#else
    (void)frame;
#endif
    return rxvm_memory_alloc_bytes(0, size);
}

static RXVM_LABEL_OWNER_NOINLINE int rxsignal_ensure_private_interrupt_table(stack_frame *frame) {
    interrupt_entry *private_table;

    if (!frame || !frame->interrupt_table) return 0;
    if (frame->interrupt_table_owned) return 1;

    private_table = rxsignal_allocate_policy(frame, sizeof(interrupt_entry) * RXSIGNAL_MAX);
    if (!private_table) return 0;
    memcpy(private_table, frame->interrupt_table,
           sizeof(interrupt_entry) * RXSIGNAL_MAX);
    frame->interrupt_table = private_table;
    frame->interrupt_table_owned = 1;
    return 1;
}

static void rxsignal_release_private_interrupt_table(stack_frame *frame) {
    if (!frame) return;
    if (frame->interrupt_table_owned)
        (void)rxvm_memory_release(frame->interrupt_table);
    frame->interrupt_table = 0;
    frame->interrupt_table_owned = 0;
}

static int rxsignal_push_handler(stack_frame *frame, unsigned char sig) {
    interrupt_saved_entry *saved;

    if (!frame || sig == 0 || sig >= RXSIGNAL_MAX) return 0;

    saved = rxsignal_allocate_policy(frame, sizeof(interrupt_saved_entry));
    if (!saved) return 0;
    saved->signal = sig;
    saved->entry = frame->interrupt_table[sig - 1];
    saved->next = frame->interrupt_stack;
    frame->interrupt_stack = saved;
    return 1;
}

typedef enum rxsignal_pop_result {
    RXSIGNAL_POP_NOT_FOUND = 0,
    RXSIGNAL_POP_RESTORED = 1,
    RXSIGNAL_POP_NO_MEMORY = -1,
    RXSIGNAL_POP_NATIVE_ERROR = -2
} rxsignal_pop_result;

/* A removed saved entry no longer names a live stack boundary. Move all
 * same-frame references to the next older boundary before releasing it.
 * Only younger snapshots can refer to the removed entry: each snapshot was
 * captured before its own node was linked, and rebasing only moves older.
 * The node is already unlinked, so its successor ends that younger prefix.
 * Head removal therefore scans no snapshots and keeps branch unwind linear. */
static void rxsignal_rebase_handler_stack_markers(
        stack_frame *frame, interrupt_saved_entry *removed) {
    interrupt_saved_entry *replacement = removed->next;
    interrupt_saved_entry *saved;
    size_t i;

    assert(frame->interrupt_table_owned);
    for (i = 0; i < RXSIGNAL_MAX; i++) {
        interrupt_entry *entry = &frame->interrupt_table[i];
        if (entry->frame == frame && entry->stack_marker == removed)
            entry->stack_marker = replacement;
    }
    for (saved = frame->interrupt_stack;
         saved && saved != replacement; saved = saved->next) {
        if (saved->entry.frame == frame && saved->entry.stack_marker == removed)
            saved->entry.stack_marker = replacement;
    }
}

static rxsignal_pop_result rxsignal_pop_handler(stack_frame *frame, unsigned char sig) {
    interrupt_saved_entry *saved;
    interrupt_saved_entry *previous;

    if (!frame || sig == 0 || sig >= RXSIGNAL_MAX) return RXSIGNAL_POP_NOT_FOUND;

    previous = 0;
    saved = frame->interrupt_stack;
    while (saved) {
        if (saved->signal == sig) {
            if (!rxsignal_ensure_private_interrupt_table(frame)) return RXSIGNAL_POP_NO_MEMORY;
            if (rxsignal_apply_native_interrupt_mode(sig, &saved->entry) != 0)
                return RXSIGNAL_POP_NATIVE_ERROR;
            frame->interrupt_table[sig - 1] = saved->entry;
            if (previous) previous->next = saved->next;
            else frame->interrupt_stack = saved->next;
            rxsignal_rebase_handler_stack_markers(frame, saved);
            (void)rxvm_memory_release(saved);
            return RXSIGNAL_POP_RESTORED;
        }
        previous = saved;
        saved = saved->next;
    }

    return RXSIGNAL_POP_NOT_FOUND;
}

/* Restore handler registrations installed after the branch target's protected
 * block was entered.  The target block's own saved entries remain in place;
 * generated handler entry code pops those after control reaches the label. */
static int rxsignal_unwind_handler_stack_to(
        stack_frame *frame, interrupt_saved_entry *marker) {
    interrupt_saved_entry *saved;

    if (!frame) return marker == 0;
    while (frame->interrupt_stack != marker) {
        saved = frame->interrupt_stack;
        if (!saved) return 0;
        if (!rxsignal_ensure_private_interrupt_table(frame)) return 0;
        if (rxsignal_apply_native_interrupt_mode(saved->signal, &saved->entry) != 0) return 0;
        frame->interrupt_stack = saved->next;
        frame->interrupt_table[saved->signal - 1] = saved->entry;
        rxsignal_rebase_handler_stack_markers(frame, saved);
        (void)rxvm_memory_release(saved);
    }
    return 1;
}

static void rxsignal_clear_handler_stack(stack_frame *frame) {
    interrupt_saved_entry *saved;

    if (!frame) return;
    while (frame->interrupt_stack) {
        saved = frame->interrupt_stack;
        frame->interrupt_stack = saved->next;
        rxsignal_apply_native_interrupt_mode(saved->signal, &saved->entry);
        (void)rxvm_memory_release(saved);
    }
}

static const rxvm_inline_diagnostic_frame *diagnostic_inline_at(
        const stack_frame *frame, size_t address) {
    const module *mod;
    size_t low = 0u, high;
    if (!frame || !frame->procedure || !frame->procedure->binarySpace) return NULL;
    mod = frame->procedure->binarySpace->module;
    if (!mod || !runtime_procedure_contains(mod, frame->procedure, address)) return NULL;
    high = mod->inline_diagnostic_map_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2u;
        const rxvm_inline_diagnostic_map *map = &mod->inline_diagnostic_maps[middle];
        if (address < map->definition->start) high = middle;
        else if (address >= map->definition->end) low = middle + 1u;
        else return map->frame;
    }
    return NULL;
}

static int diagnostic_visit_origin(const stack_frame *frame, size_t address,
                                    diagnostic_visitor visit, void *state) {
    rxvm_diagnostic_site site;
    if (!frame) return 1;
    memset(&site, 0, sizeof(site));
    site.logical_inline = diagnostic_inline_at(frame, address);
    if (!site.logical_inline) return 1;
    site.logical_procedure = frame->procedure;
    if (!site.logical_procedure || !site.logical_procedure->binarySpace ||
        !site.logical_procedure->binarySpace->module) return 0;
    site.origin = 1;
    return visit(&site, state);
}

static int diagnostic_visit_static_inline(const stack_frame *frame, size_t address,
                                          diagnostic_visitor visit, void *state) {
    const rxvm_inline_diagnostic_frame *logical = diagnostic_inline_at(frame, address);
    for (; logical; logical = logical->parent) {
        rxvm_diagnostic_site site;
        memset(&site, 0, sizeof(site));
        site.physical_module = frame->procedure->binarySpace->module;
        site.physical_procedure = frame->procedure;
        site.logical_procedure = frame->procedure;
        site.logical_inline = logical->parent;
        site.address = logical->definition->base.address;
        site.source_step = logical->callsite;
        site.exact_source = 1;
        if (!runtime_procedure_contains(site.physical_module, site.physical_procedure, site.address) ||
                !visit(&site, state)) return 0;
    }
    return 1;
}

/* Counted bytecode calls capture this value after initializer reentry. Check
 * the original caller window before frame allocation can run recycled-a0
 * cleanup; argument binding must use the same snapshot afterward. */
RX_INLINE int rxvm_call_count_fits(const stack_frame *caller,
                                  rxinteger count, size_t argument_base) {
    return caller && count >= 0 && count <= INT_MAX &&
            argument_base <= (size_t)caller->number_locals &&
            (size_t)count <= (size_t)caller->number_locals - argument_base;
}

/* A borrowed decimal instance follows the live frame, even when its effective
 * settings match the departing child's. Later setters and decimal operations
 * read num_context directly, so equal settings never justify a stale pointer. */
RX_INLINE void rxvm_restore_frame_numeric_context(stack_frame *frame) {
    if (frame && frame->decimal) {
        frame->decimal->num_context = &frame->num_context;
        frame->decimal->syncNumericContext(frame->decimal);
    }
}

/* Stack Frame Factory */
#ifdef RXVM_AUTO_JIT
RX_INLINE stack_frame *frame_f_prepare(
#else
RX_INLINE stack_frame *frame_f(
#endif
                    proc_runtime *procedure,
                    int no_args,
                    stack_frame *parent,
                    bin_code *return_pc,
                    value *return_reg
#ifdef RXVM_AUTO_JIT
                    , int sync_decimal
#endif
                    ) {
    stack_frame *this;
    size_t num_locals;
    size_t nominal_num_locals;
    size_t local_count;
    size_t owned_count;
    const proc_runtime *binding_owner;
    size_t global_count = 0;
    size_t arg_count;
    size_t pointer_count;
    size_t pointer_bytes;
    size_t value_count;
    size_t value_bytes;
    size_t identity_bytes;
    int i, j;
    size_t frame_size;
    value *value_buffer;
    int reused_frame = 0;
#ifdef CREXX_VM_PROFILING
    uint64_t profile_phase_start;
    int profile_reused_frame = 0;
#endif

    if (!procedure || procedure->locals < 0 || no_args < 0) return 0;
    if (procedure->binarySpace && procedure->binarySpace->globals < 0) return 0;

    local_count = (size_t)procedure->locals;
    owned_count = (size_t)rxvm_owned_local_count(procedure);
    binding_owner = rxvm_private_binding_owner(procedure);
    if (owned_count > local_count || binding_owner->inlined_private_count != local_count - owned_count) return 0;
    arg_count = (size_t)no_args;
    if (procedure->binarySpace) global_count = (size_t)procedure->binarySpace->globals;

    if (!rxvm_checked_size_add(local_count, global_count, &num_locals) ||
        !rxvm_checked_size_add(num_locals, arg_count, &num_locals) ||
        !rxvm_checked_size_add(num_locals, 1, &num_locals) ||
        !rxvm_checked_size_add(local_count, global_count, &nominal_num_locals) ||
        !rxvm_checked_size_add(nominal_num_locals, NOMINAL_NUM_ARGS, &nominal_num_locals) ||
        !rxvm_checked_size_add(nominal_num_locals, 1, &nominal_num_locals)) {
        return 0;
    }

    if (num_locals > (size_t)INT_MAX || nominal_num_locals > (size_t)INT_MAX) return 0;

    /* Do we need an oversized block */
    if (num_locals > nominal_num_locals) nominal_num_locals = num_locals;

    if (*procedure->frame_free_list &&
        (*procedure->frame_free_list)->nominal_number_locals >= num_locals) {

        /* We can reuse this stack frame */
        this = *procedure->frame_free_list;
        *procedure->frame_free_list = this->prev_free;
        this->prev_free = 0;
        reused_frame = 1;
        this->is_interrupt_action = 0;
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_activation(1, 0, 0);
        profile_reused_frame = 1;
#endif

        /* Reset Local Registers */
#ifdef CREXX_VM_PROFILING
        profile_phase_start = rxvm_profile_frame_phase_begin();
#endif
        for (i = 0; i < (int)owned_count; i++) {
            this->locals[i] = this->baselocals[i];
#ifdef SAFE_RECYCLED_STACKFRAMES
            value_zero(this->locals[i]);
#endif
        }
        for (; i < procedure->locals; i++)
            this->locals[i] = this->baselocals[i] = binding_owner->inlined_private[(size_t)i - owned_count].storage;
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_phase(
                RXVM_PROFILE_FRAME_LOCAL_RELINK, 1, profile_phase_start,
                local_count);
#endif
        /* Make sure global registers are linked correctly */
#ifdef CREXX_VM_PROFILING
        profile_phase_start = rxvm_profile_frame_phase_begin();
#endif
        if (procedure->binarySpace) {
            for (j = 0; j < procedure->binarySpace->globals; i++, j++) {
                this->locals[i] = this->baselocals[i];
            }
        }
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_phase(
                RXVM_PROFILE_FRAME_GLOBAL_RELINK, 1, profile_phase_start,
                global_count);
#endif
        /* Reset register a0 - number of arguments */
#ifdef CREXX_VM_PROFILING
        profile_phase_start = rxvm_profile_frame_phase_begin();
#endif
        this->locals[i] = this->baselocals[i];
        value_zero(this->locals[i]);
        this->locals[i]->int_value = no_args;
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_phase(
                RXVM_PROFILE_FRAME_ARGUMENT_COUNT_RESET, 1,
                profile_phase_start, 1);
#endif
    }
    else {
        /* Need a new stack frame - allocate all the memory in one go */
        if (!rxvm_checked_size_mul(nominal_num_locals, 2, &pointer_count) ||
            !rxvm_checked_size_mul(sizeof(value*), pointer_count, &pointer_bytes) ||
            !rxvm_checked_size_add(owned_count, 1, &value_count) ||
            !rxvm_checked_size_mul(sizeof(value), value_count, &value_bytes) ||
            !rxvm_checked_size_mul(sizeof(uint32_t), nominal_num_locals, &identity_bytes) ||
            !rxvm_checked_size_add(sizeof(stack_frame), pointer_bytes, &frame_size) ||
            !rxvm_checked_size_add(frame_size, value_bytes, &frame_size) ||
            !rxvm_checked_size_add(frame_size, identity_bytes, &frame_size)) {
            return 0;
        }

        this = (stack_frame *)rxvm_memory_alloc_bytes(0, frame_size);
        if (!this) return 0;
        this->is_interrupt_action = 0;
        this->reaper_grace_seen = 0;
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_activation(0, frame_size, value_count);
#endif
        this->prev_free = 0;

        this->baselocals = (value**)(this + 1);
        this->locals = this->baselocals + nominal_num_locals;
        value_buffer = (value*)(this->locals + nominal_num_locals);
        /* value contains uint32_t members, so its array's end also aligns the
         * identity array. Keep values at their existing alignment/offset. */
        this->local_identity = (uint32_t*)(value_buffer + value_count);

        /* Link Locals */
#ifdef CREXX_VM_PROFILING
        profile_phase_start = rxvm_profile_frame_phase_begin();
#endif
        for (i = 0; i < (int)owned_count; i++, value_buffer++) {
            value_init(value_buffer);
#ifdef CREXX_VM_PROFILING
            rxvm_profile_mark_value_origin(
                    value_buffer, RXVM_PROFILE_VALUE_ORIGIN_FRAME);
#endif
            this->locals[i] = value_buffer;
            this->baselocals[i] = value_buffer;
        }
        for (; i < procedure->locals; i++)
            this->locals[i] = this->baselocals[i] = binding_owner->inlined_private[(size_t)i - owned_count].storage;
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_phase(
                RXVM_PROFILE_FRAME_LOCAL_RELINK, 0, profile_phase_start,
                local_count);
#endif

        /* Link Globals */
#ifdef CREXX_VM_PROFILING
        profile_phase_start = rxvm_profile_frame_phase_begin();
#endif
        if (procedure->binarySpace) {
            for (j = 0; j < procedure->binarySpace->globals; i++, j++) {
                this->baselocals[i] =  procedure->binarySpace->module->globals[j];
                this->locals[i] = procedure->binarySpace->module->globals[j];
            }
        }
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_phase(
                RXVM_PROFILE_FRAME_GLOBAL_RELINK, 0, profile_phase_start,
                global_count);
#endif

        /* Link a0 */
#ifdef CREXX_VM_PROFILING
        profile_phase_start = rxvm_profile_frame_phase_begin();
#endif
        value_init(value_buffer);
#ifdef CREXX_VM_PROFILING
        rxvm_profile_mark_value_origin(
                value_buffer, RXVM_PROFILE_VALUE_ORIGIN_FRAME);
#endif
        this->locals[i] = value_buffer;
        this->baselocals[i] = value_buffer;
        this->locals[i]->int_value = no_args;
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_phase(
                RXVM_PROFILE_FRAME_ARGUMENT_COUNT_RESET, 0,
                profile_phase_start, 1);
#endif

        this->nominal_number_locals = nominal_num_locals;
    }
    this->parent = parent;
    this->interrupt_table = 0;
    this->interrupt_table_owned = 0;
    if (parent) {
#ifdef CREXX_VM_PROFILING
        profile_phase_start = rxvm_profile_frame_phase_begin();
#endif
        /* Inherit the parent's immutable policy.  A frame-local signal
         * instruction takes a private copy before its first mutation. */
        this->interrupt_table = parent->interrupt_table;
        this->is_interrupt = parent->is_interrupt;

        /* VM Plugins */
        this->unicode = parent->unicode;
        this->decimal = parent->decimal;

        /* Copy the numeric context */
        this->num_context = parent->num_context;

        // Set the numeric context of the decimal plugin
#ifdef RXVM_AUTO_JIT
        if (this->decimal && sync_decimal) {
#else
        if (this->decimal) {
#endif
            this->decimal->num_context = &this->num_context;
            this->decimal->syncNumericContext(this->decimal);
        }
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_phase(
                RXVM_PROFILE_FRAME_INHERITED_CONTEXT,
                profile_reused_frame,
                profile_phase_start, 1);
#endif
    }
    else {
#ifdef CREXX_VM_PROFILING
        profile_phase_start = rxvm_profile_frame_phase_begin();
#endif
        this->interrupt_table = rxvm_memory_alloc_bytes(
                0, sizeof(interrupt_entry) * RXSIGNAL_MAX);
        if (!this->interrupt_table) {
#ifdef CREXX_VM_PROFILING
            rxvm_profile_record_frame_release();
#endif
            if (reused_frame) {
                this->prev_free = *procedure->frame_free_list;
                *procedure->frame_free_list = this;
            }
            else (void)rxvm_memory_release(this);
            return 0;
        }
        this->interrupt_table_owned = 1;
        for (i = 0; i < RXSIGNAL_MAX; i++) {
            this->interrupt_table[i].response = RXSIGNAL_RESPONSE_IGNORE;
            this->interrupt_table[i].function = 0;
            this->interrupt_table[i].jump = 0;
            this->interrupt_table[i].frame = 0;
            this->interrupt_table[i].value_register = 0;
            this->interrupt_table[i].stack_marker = 0;
        }

        /* Every valid response comes from the VM-owned entry inventory.
         * The initial fill above also initializes the unused sentinel slot. */
#define RXVM_ENTRY_SIGNAL(name, response_name) \
        this->interrupt_table[RXSIGNAL_##name - 1].response = RXSIGNAL_RESPONSE_##response_name;
        RXVM_PROGRAM_DEFAULT_SIGNALS(RXVM_ENTRY_SIGNAL)
#undef RXVM_ENTRY_SIGNAL
        this->is_interrupt = 0; // No signals pending

        /* VM Plugins */
        this->unicode = 0;
        this->decimal = 0;

        /* Default numeric context */
#define RXVM_ENTRY_NUMERIC(member, domain, default_value) this->num_context.member = default_value;
        RXVM_PROGRAM_DEFAULT_NUMERIC(RXVM_ENTRY_NUMERIC)
#undef RXVM_ENTRY_NUMERIC
#ifdef CREXX_VM_PROFILING
        rxvm_profile_record_frame_phase(
                RXVM_PROFILE_FRAME_ROOT_CONTEXT,
                profile_reused_frame,
                profile_phase_start, 1);
#endif
    }
#ifdef CREXX_VM_PROFILING
    profile_phase_start = rxvm_profile_frame_phase_begin();
#endif
    this->invocation = 0;
    this->interrupt_stack = 0;
    this->signal_parent_address = SIZE_MAX;
    this->decimal_loaded_here = 0;
    this->unicode_loaded_here = 0;
    this->return_pc = return_pc;
    this->number_locals = num_locals;
    this->number_args = no_args;
    this->return_reg = return_reg;
    this->procedure = procedure;
    this->reference_lifetime_flags = 0;
    this->caller_arg_base = UINT32_MAX;
    /* Both complete frame extents were checked against INT_MAX above. Reset
     * every active slot on reuse, including globals, a0 and incoming aliases. */
    for (i = 0; i < num_locals; i++) this->local_identity[i] = (uint32_t)i;
#ifdef CREXX_VM_PROFILING
    rxvm_profile_record_frame_phase(
            RXVM_PROFILE_FRAME_FINALIZE,
            profile_reused_frame,
            profile_phase_start, 1);
#endif

    return this;
}

#ifdef RXVM_AUTO_JIT
RX_INLINE stack_frame *frame_f(proc_runtime *procedure, int no_args, stack_frame *parent,
                               bin_code *return_pc, value *return_reg) {
    return frame_f_prepare(procedure, no_args, parent, return_pc, return_reg, 1);
}
#endif

/* Clear Stack Frame - deallocating register contents and plugins */
RX_INLINE void clear_frame(stack_frame *frame) {
    int i, offset;
    if (frame->invocation) {
        rxvm_invoke_abandon(frame->invocation); rxvm_invoke_unpin(frame->invocation);
        frame->invocation = NULL;
    }
    rxsignal_clear_handler_stack(frame);
    rxsignal_release_private_interrupt_table(frame);
    /* Reset Local Registers and a0 */
    for (i = 0; i < rxvm_owned_local_count(frame->procedure); i++) {
        clear_value(frame->baselocals[i]);
    }
    offset = frame->procedure->locals;
    if (frame->procedure->binarySpace) offset += frame->procedure->binarySpace->globals;
    clear_value(frame->baselocals[offset]);
    if (frame->decimal_loaded_here) {
        frame->decimal->base.free((rxvm_plugin*)frame->decimal);
        frame->decimal_loaded_here = 0;
    }
    if (frame->unicode_loaded_here) {
        frame->unicode->base.free((rxvm_plugin*)frame->unicode);
        frame->unicode_loaded_here = 0;
    }
}

/* Free Stack Frame */
RX_INLINE void free_frame(stack_frame *frame) {
    size_t i;
    size_t a0_index;
    int restore_native_modes = frame->parent && frame->interrupt_table_owned;
#ifdef CREXX_VM_PROFILING
    rxvm_profile_record_frame_release();
#endif
    rxsignal_clear_handler_stack(frame);
    rxsignal_release_private_interrupt_table(frame);
    /* Saved entries can restore intermediate child policy. Reapply the full
     * surviving policy after releasing an unsaved child-private table too. */
    if (restore_native_modes) rxsignal_restore_native_interrupt_modes(frame->parent);
    rxvm_release_frame_reference_lifetimes(frame);
    if (frame->invocation) {
        rxvm_invoke_abandon(frame->invocation);
        rxvm_invoke_unpin(frame->invocation);
        frame->invocation = 0;
    }
    /* Return results have already been assigned to their destination.
     * Only the frame's own backing is retired here; globals, foreign private
     * bindings and incoming argument pointers remain with their owners. */
    if (rxvm_native_payload_scan_required()) {
        for (i = 0; i < (size_t)rxvm_owned_local_count(frame->procedure); i++) {
            finalize_retired_native_payloads(frame->baselocals[i]);
        }
        a0_index = (size_t)frame->procedure->locals +
                   (frame->procedure->binarySpace ?
                    (size_t)frame->procedure->binarySpace->globals : 0);
        finalize_retired_native_payloads(frame->baselocals[a0_index]);
    }
    /* Add to free list */
    frame->prev_free = *(frame->procedure->frame_free_list);
    *(frame->procedure->frame_free_list) = frame;
#ifdef CREXX_VM_PROFILING
    rxvm_profile_panel_frame_released(frame);
#endif
}

/* Exceptional/terminal paths account retirements without collecting mid-unwind. */
static void rxvm_reaper_defer_retirements(rxvm_context *context, size_t count) {
    uint32_t remaining;
    if (!count) return;
    remaining = RXVM_REAPER_COUNTDOWN(context);
    assert(remaining && remaining <= RXVM_REAPER_RETIREMENT_INTERVAL);
    if (count < remaining) {
        RXVM_REAPER_COUNTDOWN(context) = remaining - (uint32_t)count;
    } else {
        count -= remaining;
        RXVM_REAPER_COUNTDOWN(context) = RXVM_REAPER_RETIREMENT_INTERVAL -
                (uint32_t)(count % RXVM_REAPER_RETIREMENT_INTERVAL);
        context->reaper.pending = 1;
    }
}

static void free_external_entry_arguments(stack_frame *frame) {
    size_t i;
    size_t j;

    if (!frame || frame->parent || !frame->procedure || !frame->procedure->binarySpace) return;

    j = (size_t)frame->procedure->binarySpace->globals + (size_t)frame->procedure->locals + 1;
    for (i = 0; i < frame->number_args; i++, j++) {
        value *arg = frame->baselocals[j];
        if (!arg) continue;
        value_free(arg);
        frame->baselocals[j] = 0;
        frame->locals[j] = 0;
    }
}

/* Normal root returns preserve explicit external argument copyback.
 * Cleanup uses captured extent, never mutable a0. */
static void complete_root_arguments(rxvm_context *context, stack_frame *frame) {
    if (context->ext_proc && context->ext_args) {
        size_t first = (size_t)frame->procedure->binarySpace->globals +
                       (size_t)frame->procedure->locals + 1u;
        int nargs = (int)frame->baselocals[first - 1u]->int_value;
        int i;
        for (i = 0; i < nargs && i < context->ext_argc; ++i) {
            copy_value(context->ext_args[i], frame->locals[first + (size_t)i]);
        }
    }
    free_external_entry_arguments(frame);
}

/* Reverse canonical compiler call-window swaps using unique slot identities.
 * LINK/UNLINK rebind a slot without changing its permutation identity; SWAP
 * moves that identity with the binding. Value pointers can be duplicated or
 * replace owned bases, so they cannot identify the inverse permutation.
 * Values are not copied or reset: arg expose and reference mutations survive. */
static int rxvm_restore_call_argument_mapping(
        stack_frame *caller, size_t arg_base, size_t arg_count
#ifdef CREXX_VM_PROFILING
        , size_t *restored_slots
#endif
        ) {
    size_t arg;
    size_t source;

#ifdef CREXX_VM_PROFILING
    if (restored_slots) *restored_slots = 0;
#endif
    if (!caller || !arg_count) return 1;
    if (arg_base > caller->number_locals ||
        arg_count > caller->number_locals - arg_base) return 0;

    for (arg = 0; arg < arg_count; arg++) {
        size_t slot = arg_base + arg;
        if (caller->local_identity[slot] == slot) continue;

        for (source = 0; source < caller->number_locals; source++) {
            if (caller->local_identity[source] == slot) break;
        }
        if (source == caller->number_locals) return 0;

        {
            value *mapped = caller->locals[slot];
            uint32_t identity = caller->local_identity[slot];
            caller->locals[slot] = caller->locals[source];
            caller->locals[source] = mapped;
            caller->local_identity[slot] = caller->local_identity[source];
            caller->local_identity[source] = identity;
#ifdef CREXX_VM_PROFILING
            if (restored_slots) (*restored_slots)++;
#endif
        }
    }

    return 1;
}

/* A native call has no child frame to carry caller_arg_base.  If a branch
 * handler remains in the interrupted frame, recover the call window from the
 * canonical CALL/DCALL, factory-selector or fused-call count operand on that
 * cold signal path. Factory selection can fail before a child frame exists. */
static int rxsignal_restore_interrupted_call_argument_mapping(
        stack_frame *frame, rxinteger interrupted_module,
        rxinteger interrupted_address
#ifdef CREXX_VM_PROFILING
        , int *window_observed, size_t *restored_slots
#endif
        ) {
    bin_space *space;
    size_t address;
    size_t count_reg;
    rxinteger count;
    int opcode;

#ifdef CREXX_VM_PROFILING
    if (window_observed) *window_observed = 0;
    if (restored_slots) *restored_slots = 0;
#endif
    if (!frame || !frame->procedure || !frame->procedure->binarySpace) return 1;
    space = frame->procedure->binarySpace;
    if (!space->module || interrupted_module != (rxinteger)space->module->module_number) return 1;
    if (interrupted_address < 0) return 1;

    address = (size_t)interrupted_address;
    if (address >= space->inst_size) return 0;
    opcode = space->binary[address].instruction.opcode;
    if (opcode != OP_CALL_REG_FUNC_REG &&
        opcode != OP_SRCFPROCSEL_REG_STRING_REG &&
        opcode != OP_DCALL_REG_REG_REG &&
        opcode != OP_SWAPCALL_REG_FUNC_REG_REG_REG &&
        opcode != OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG &&
        opcode != OP_SETTPCALL_REG_FUNC_REG_REG_INT) return 1;
#ifdef CREXX_VM_PROFILING
    if (window_observed) *window_observed = 1;
#endif
    if (space->inst_size - address < 4) return 0;

    count_reg = space->binary[address + 3].index;
    if (count_reg >= frame->number_locals || !frame->locals[count_reg]) return 0;
    count = frame->locals[count_reg]->int_value;
    if (count < 0 || (uintmax_t)count > (uintmax_t)SIZE_MAX) return 0;

    return rxvm_restore_call_argument_mapping(frame, count_reg + 1,
                                               (size_t)count
#ifdef CREXX_VM_PROFILING
                                               , restored_slots
#endif
                                               );
}

static int rxvm_restore_caller_call_argument_mapping(stack_frame *callee
#ifdef CREXX_VM_PROFILING
        , size_t *restored_slots
#endif
        ) {
#ifdef CREXX_VM_PROFILING
    if (restored_slots) *restored_slots = 0;
#endif
    if (!callee || !callee->parent) return 1;
    if (callee->invocation) {
        int64_t call_module, call_address;
        rxvm_invoke_origin(callee->invocation, &call_module, &call_address);
        /* The owned target window has no caller-register base. Restore the
         * coordinator's interrupted native-service window by its real opcode,
         * including fused forms, using the existing identity permutation owner. */
        return rxsignal_restore_interrupted_call_argument_mapping(
                callee->parent, (rxinteger)call_module, (rxinteger)call_address
#ifdef CREXX_VM_PROFILING
                , NULL, restored_slots
#endif
                );
    }
    if (callee->caller_arg_base == UINT32_MAX) return 1;
    return rxvm_restore_call_argument_mapping(callee->parent,
                                              (size_t)callee->caller_arg_base,
                                              callee->number_args
#ifdef CREXX_VM_PROFILING
                                              ,
                                              restored_slots);
#else
                                              );
#endif
}

static int rxsignal_restore_branch_call_argument_mapping(
        stack_frame *current, const interrupt_entry *handler,
        rxinteger interrupted_module, rxinteger interrupted_address
#ifdef CREXX_VM_PROFILING
        , rxvm_profile_state *profile
#endif
        ) {
    int mapping_restored;
#ifdef CREXX_VM_PROFILING
    int window_observed = 0;
    size_t restored_slots = 0;
#endif

    if (!current || !handler || current != handler->frame) return 1;
    mapping_restored = rxsignal_restore_interrupted_call_argument_mapping(
            current, interrupted_module, interrupted_address
#ifdef CREXX_VM_PROFILING
            ,
            &window_observed, &restored_slots);
#else
            );
#endif
#ifdef CREXX_VM_PROFILING
    if (profile && profile->enabled)
        rxvm_profile_record_signal_native_restore_at(
                profile, window_observed, (uint64_t)restored_slots,
                !mapping_restored);
#endif
    return mapping_restored;
}

static void rxvm_checked_frame_fault(stack_frame *, unsigned char, rxinteger, rxinteger, value *, const value *);

#include "rxvmregions.inc"

static stack_frame *rxsignal_unwind_to_frame(
        rxvm_context *context,
        stack_frame *current, stack_frame *target,
        unsigned char fault, rxinteger fault_module, rxinteger fault_address, value *fault_payload,
        const value *diagnostic
#ifdef CREXX_VM_PROFILING
        , rxvm_profile_state *profile
#endif
        ) {
    stack_frame *discard;
    size_t retirements = 0u;
#ifdef CREXX_VM_PROFILING
    uint64_t frames_discarded = 0;
    uint64_t windows_restored = 0;
    uint64_t slots_restored = 0;
    int restoration_failed = 0;
    uint64_t unwind_time_ns = 0;
#endif

    if (!target) return current;

    while (current && current != target) {
        int mapping_restored;
#ifdef CREXX_VM_PROFILING
        size_t restored_slots = 0;
#endif
        discard = current;
        current = current->parent;
        mapping_restored = rxvm_restore_caller_call_argument_mapping(
                discard
#ifdef CREXX_VM_PROFILING
                , &restored_slots
#endif
                );
#ifdef CREXX_VM_PROFILING
        frames_discarded++;
        if (discard->invocation || discard->caller_arg_base != UINT32_MAX) windows_restored++;
        slots_restored += restored_slots;
        if (!mapping_restored) restoration_failed = 1;
#endif
        assert(mapping_restored);
        (void)mapping_restored;
#ifdef CREXX_VM_PROFILING
        if (profile && profile->enabled) {
            if (!unwind_time_ns) unwind_time_ns = rxvm_profile_timestamp(profile);
            if (profile->panel) rxvm_profile_panel_cancel_return();
            rxvm_profile_frame_unwind_at(profile, discard, unwind_time_ns);
        }
#endif
        rxvm_checked_frame_fault(discard, fault, fault_module, fault_address, fault_payload, diagnostic);
        rxvm_restore_frame_numeric_context(current);
        free_frame(discard);
        retirements++;
    }
    rxvm_reaper_defer_retirements(context, retirements);

#ifdef CREXX_VM_PROFILING
    if (profile && profile->enabled)
        rxvm_profile_record_signal_unwind_at(
                profile, frames_discarded, windows_restored, slots_restored,
                restoration_failed);
#endif

    return current ? current : target;
}

#ifdef CREXX_VM_PROFILING
#define RXVM_PROFILE_UNWIND_STATE , &vm_profile
#else
#define RXVM_PROFILE_UNWIND_STATE
#endif

static void rxsignal_populate_raw_interrupt(value *raw,
                                            unsigned char interrupt,
                                            rxinteger module,
                                            rxinteger address,
                                            value *payload,
                                            const value *diagnostic) {
    value_zero(raw);
    set_num_attributes(raw, 5);
    raw->attributes[0]->int_value = (rxinteger)interrupt;
    raw->attributes[1]->int_value = module;
    raw->attributes[2]->int_value = address;
    set_null_string(raw->attributes[3], interrupt_to_string(interrupt));
    move_value(raw->attributes[4], payload);
    rxvm_signal_diagnostic_copy(raw, diagnostic);
}

static const RxGraphTypeRef rxvm_runtime_signal_type = {
    .name = RXVM_RUNTIME_SIGNAL_TYPE_NAME,
    .name_length = sizeof(RXVM_RUNTIME_SIGNAL_TYPE_NAME) - 1u,
    .id = RX_GRAPH_NONE
};

static int rxsignal_runtime_origin(const value *condition,
                                   rxinteger *module_number,
                                   rxinteger *address) {
    const value *raw;
    if (!condition || condition->object_type != &rxvm_runtime_signal_type ||
        condition->num_attributes < 5 || !condition->attributes ||
        !condition->attributes[0] || condition->attributes[0]->int_value != 1 ||
        !condition->attributes[4]) return 0;
    raw = condition->attributes[4];
    if (raw->num_attributes < 3 || !raw->attributes ||
        !raw->attributes[1] || !raw->attributes[2] ||
        raw->attributes[1]->int_value < 0 ||
        raw->attributes[2]->int_value < 0) return 0;
    *module_number = raw->attributes[1]->int_value;
    *address = raw->attributes[2]->int_value;
    return 1;
}

static void rxsignal_populate_runtime_signal(value *dest, value *raw) {
    value staged_raw = {0};

    /* A payload COPY hook can reach dest through an owned reference and a
     * supported nested VM call. Finish that COPY before publishing the new
     * wrapper, so its type, layout and raw-valid marker are final writes. */
    copy_value(&staged_raw, raw);
    value_zero(dest);
    set_num_attributes(dest, RXVM_RUNTIME_SIGNAL_ATTRIBUTE_COUNT);
    dest->object_type = &rxvm_runtime_signal_type;
    dest->attributes[RXVM_RUNTIME_SIGNAL_VALID_ATTRIBUTE]->int_value = 1;
    move_value(dest->attributes[RXVM_RUNTIME_SIGNAL_RAW_ATTRIBUTE], &staged_raw);
    clear_value(&staged_raw);
}

/* Preserve the existing runtime_signal representation and payload owner. */
void rxvm_invoke_failure_event(value *event, int fault, int64_t fault_module,
                              int64_t fault_address, const value *fault_payload) {
    rxvm_invoke_failure_event_with_diagnostic(event, fault, fault_module,
                                             fault_address, fault_payload, NULL);
}

void rxvm_invoke_failure_event_with_diagnostic(value *event, int fault,
        int64_t fault_module, int64_t fault_address, const value *fault_payload,
        const value *diagnostic) {
    value raw = {0};
    set_num_attributes(&raw, 5);
    raw.attributes[0]->int_value = fault;
    raw.attributes[1]->int_value = (rxinteger)fault_module;
    raw.attributes[2]->int_value = (rxinteger)fault_address;
    set_null_string(raw.attributes[3], interrupt_to_string((unsigned char)fault));
    if (fault_payload) {
        copy_value(raw.attributes[4], (value *)fault_payload);
        /* A native signal cell can carry its immediate callback diagnostic
         * beside the visible payload. That private carrier belongs only to
         * the new raw container; ordinary payload values retain their owners. */
        if (diagnostic == fault_payload)
            rxvm_signal_diagnostic_copy(raw.attributes[4], NULL);
    }
    rxvm_signal_diagnostic_copy(&raw, diagnostic);
    rxsignal_populate_runtime_signal(event, &raw);
    clear_value(&raw);
}

/* Capture only a transfer that actually crosses this target's owning frame. */
static void rxvm_checked_frame_fault(stack_frame *frame, unsigned char fault,
                                    rxinteger fault_module, rxinteger fault_address,
                                    value *fault_payload, const value *diagnostic) {
    value event = {0};
    if (!frame || !frame->invocation || !fault) return;
    rxvm_invoke_failure_event_with_diagnostic(&event, fault, fault_module,
                                             fault_address, fault_payload, diagnostic);
    rxvm_invoke_fail(frame->invocation, &event);
    clear_value(&event);
}

/* A nested native callback may fail and be handled by its initializer. Only
 * the initializer's own run can publish into this scoped failure destination. */
static int rxvm_checked_initializer_fault(rxvm_context *context, int fault,
                                         int64_t origin_module, int64_t origin_address,
                                         const value *payload, const value *diagnostic) {
    value *sink = context->active.invocation_fault_sink;
    if (!sink || !context->active.invocation_fault_entry ||
        context->ext_proc != context->active.invocation_fault_entry)
        return 0;
    if (!sink->num_attributes)
        rxvm_invoke_failure_event_with_diagnostic(sink, fault, origin_module,
                                                 origin_address, payload, diagnostic);
    return 1;
}

static int rxvm_checked_initialize(rxvm_context *context, module *caller,
                                  proc_runtime *target, value *event,
                                  int64_t origin_module, int64_t origin_address,
                                  stack_frame *frame) {
    value *previous_sink = context->active.invocation_fault_sink;
    proc_runtime *previous_entry = context->active.invocation_fault_entry;
    int status;
    context->active.invocation_fault_sink = event;
    context->active.invocation_fault_entry = NULL;
    status = diagnostic_initialize(context, caller, target, frame, (rxinteger)origin_address);
    context->active.invocation_fault_sink = previous_sink;
    context->active.invocation_fault_entry = previous_entry;
    if (!status && !event->num_attributes) return 0;
    if (!event->num_attributes) {
        value payload = {0}, diagnostic = {0};
        set_null_string(&payload, "Checked invocation initialization failed");
        diagnostic_capture(context, frame, origin_address >= 0 ? (size_t)origin_address : SIZE_MAX, &diagnostic);
        rxvm_invoke_failure_event_with_diagnostic(event, RXSIGNAL_FAILURE,
                origin_module, origin_address, &payload, &diagnostic);
        clear_value(&diagnostic);
        clear_value(&payload);
    }
    return -1;
}

static void rxvm_checked_entry_failure(rxvm_context *context, stack_frame *frame,
                                     rxvm_invocation *request, int fault,
                                     int64_t origin_module, int64_t origin_address,
                                     const char *message) {
    value event = {0}, payload = {0}, diagnostic = {0};
    set_null_string(&payload, message);
    diagnostic_capture(context, frame, origin_address >= 0 ? (size_t)origin_address : SIZE_MAX, &diagnostic);
    rxvm_invoke_failure_event_with_diagnostic(&event, fault, origin_module,
                                             origin_address, &payload, &diagnostic);
    rxvm_invoke_fail(request, &event);
    clear_value(&event); clear_value(&payload); clear_value(&diagnostic);
    rxvm_invoke_abandon(request); rxvm_invoke_unpin(request);
}

void completely_free_frame(stack_frame *frame) {
    clear_frame(frame);
    (void)rxvm_memory_release(frame);
}

/* The collector owns no value pointers between passes. Scratch is a depth-first
 * cursor stack, so wide arrays do not require a breadth-sized work list. */
struct rxvm_reaper_cursor {
    const value *owned;
    size_t next_child;
};

static void rxvm_reaper_add(uint64_t *total, uint64_t amount) {
    *total = amount > UINT64_MAX - *total ? UINT64_MAX : *total + amount;
}

static uint64_t rxvm_reaper_deadline(uint64_t now, uint64_t delay) {
    return delay > UINT64_MAX - now ? UINT64_MAX : now + delay;
}

int rxvm_reaper_counter_ns(uint64_t ticks, uint64_t frequency, uint64_t *out) {
    uint64_t seconds, remainder, fraction;
    if (!out || !frequency) return 0;
    seconds = ticks / frequency;
    remainder = ticks % frequency;
    if (seconds > UINT64_MAX / UINT64_C(1000000000)) return 0;
    if (remainder <= UINT64_MAX / UINT64_C(1000000000)) {
        fraction = remainder * UINT64_C(1000000000) / frequency;
    } else {
        /* Rare synthetic/high-frequency input: the ratio remains below 1e9,
         * so conversion is bounded even where the integer product overflows. */
        long double scaled = (long double)remainder * 1000000000.0L /
                             (long double)frequency;
        /* A double-width long double may round a ratio just below one up.
         * Clamp that fractional endpoint instead of producing a second. */
        fraction = scaled >= 1000000000.0L ? UINT64_C(999999999) :
                                            (uint64_t)scaled;
    }
    seconds *= UINT64_C(1000000000);
    if (fraction > UINT64_MAX - seconds) return 0;
    *out = seconds + fraction;
    return 1;
}

static uint64_t rxvm_reaper_clock(rxvm_reaper_state *reaper) {
    if (reaper->clock_ns) return reaper->clock_ns(reaper->clock_data);
#if defined(CREXX_VM_NO_CLOCK)
    return 0u;
#elif defined(_WIN32)
    {
        DWORD saved_error = GetLastError();
        LARGE_INTEGER counter, frequency;
        uint64_t now = 0u;
        if (QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0 &&
            QueryPerformanceCounter(&counter) && counter.QuadPart >= 0 &&
            !rxvm_reaper_counter_ns((uint64_t)counter.QuadPart,
                                    (uint64_t)frequency.QuadPart, &now)) {
            now = 0u;
        }
        SetLastError(saved_error);
        return now;
    }
#else
    {
        int saved_errno = errno;
        struct timespec now;
        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
            errno = saved_errno;
            return 0u;
        }
        errno = saved_errno;
        return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
               (uint64_t)now.tv_nsec;
    }
#endif
}

static int rxvm_reaper_push(rxvm_reaper_state *reaper, size_t *depth,
                            const value *owned) {
    size_t capacity;
    struct rxvm_reaper_cursor *replacement;

    if (!owned || (reaper->scratch_limit &&
                   *depth >= reaper->scratch_limit)) return 0;
    if (*depth == reaper->scratch_capacity) {
        capacity = reaper->scratch_capacity ? reaper->scratch_capacity : 16u;
        if (reaper->scratch_capacity) {
            if (capacity > SIZE_MAX / 2u) return 0;
            capacity *= 2u;
        }
        if (reaper->scratch_limit && capacity > reaper->scratch_limit)
            capacity = reaper->scratch_limit;
        if (capacity <= *depth ||
            capacity > SIZE_MAX / sizeof(*replacement)) return 0;
        replacement = realloc(reaper->scratch, capacity * sizeof(*replacement));
        if (!replacement) return 0;
        reaper->scratch = replacement;
        reaper->scratch_capacity = capacity;
    }
    reaper->scratch[*depth].owned = owned;
    reaper->scratch[*depth].next_child = 0u;
    (*depth)++;
    return 1;
}

/* 1 = inert, 0 = native pin, -1 = incomplete/uncertain classification. */
static int rxvm_reaper_inert_root(rxvm_reaper_state *reaper,
                                  const value *root, uint64_t *visited) {
    size_t depth = 0u;
    if (!root) return -1;
    (*visited)++;
    if (rxvm_value_native_ops(root)) return 0;
    if (!root->max_num_attributes) return 1;
    if (!root->unlinked_attributes ||
        !rxvm_reaper_push(reaper, &depth, root)) return -1;
    while (depth) {
        struct rxvm_reaper_cursor *cursor = &reaper->scratch[depth - 1u];
        const value *owned = cursor->owned;
        if (owned->max_num_attributes && !owned->unlinked_attributes) return -1;
        if (cursor->next_child < owned->max_num_attributes) {
            const value *child = owned->unlinked_attributes[cursor->next_child++];
            if (!child) return -1;
            (*visited)++;
            if (rxvm_value_native_ops(child)) return 0;
            if (child->max_num_attributes &&
                (!child->unlinked_attributes ||
                 !rxvm_reaper_push(reaper, &depth, child))) return -1;
        } else {
            depth--;
        }
    }
    return 1;
}

static int rxvm_reaper_inert_frame(rxvm_reaper_state *reaper,
                                   const stack_frame *frame) {
    size_t i;
    size_t a0;
    uint64_t visited = 0u;
    int result = -1;
    for (i = 0u; i < (size_t)frame->procedure->locals; i++) {
        result = rxvm_reaper_inert_root(reaper, frame->baselocals[i], &visited);
        if (result != 1) goto classified;
    }
    a0 = (size_t)frame->procedure->locals;
    if (frame->procedure->binarySpace) {
        if (frame->procedure->binarySpace->globals < 0 ||
            (size_t)frame->procedure->binarySpace->globals > SIZE_MAX - a0)
            goto uncertain;
        a0 += (size_t)frame->procedure->binarySpace->globals;
    }
    if (a0 >= frame->number_locals) goto uncertain;
    result = rxvm_reaper_inert_root(reaper, frame->baselocals[a0], &visited);
    goto classified;
uncertain:
    result = -1;
classified:
    rxvm_reaper_add(&reaper->metrics.values_examined, visited);
    return result;
}

/* The roster is finite: only this cold pass can enrol fresh physical frames.
 * No frame, link or owned-value pointer is retained between chunks. */
static int rxvm_reaper_roster(rxvm_context *context) {
    rxvm_reaper_state *reaper = &context->reaper;
    size_t m, p;
    reaper->roster_tag = reaper->roster_tag == RXVM_REAPER_ROSTER_A
            ? RXVM_REAPER_ROSTER_B : RXVM_REAPER_ROSTER_A;
    reaper->rotor_module = reaper->rotor_procedure = 0u;
    reaper->round_had_item = 0;
    reaper->cycle_generation = context->semantic_generation;
    reaper->cycle_module_count = context->num_modules;
    for (m = 0u; m < context->num_modules; m++) {
        module *mod = context->modules[m];
        if (!mod) continue;
        for (p = 0u; p < mod->procedure_count; p++) {
            proc_runtime *proc = &mod->procedures[p];
            stack_frame *frame;
            if (proc->frame_free_list != &proc->frame_free_list_head) continue;
            for (frame = proc->frame_free_list_head; frame; frame = frame->prev_free) {
                rxvm_reaper_add(&reaper->metrics.header_visits, 1u);
                if (rxvm_memory_owner(frame) != context->worker.memory_worker) {
                    rxvm_reaper_add(&reaper->metrics.state_skips, 1u);
                    reaper->cycle_incomplete = 1;
                    return 0;
                }
                if (!frame->procedure ||
                    frame->procedure->frame_free_list != proc->frame_free_list) {
                    rxvm_reaper_add(&reaper->metrics.state_skips, 1u);
                    reaper->cycle_incomplete = 1;
                    continue;
                }
                frame->reaper_grace_seen = (unsigned char)(
                        (frame->reaper_grace_seen & ~RXVM_REAPER_ROSTER_MASK) |
                        reaper->roster_tag);
                rxvm_reaper_add(&reaper->metrics.roster_frames, 1u);
            }
        }
    }
    return 1;
}

/* Fresh catalogue/list lookup each time. A full round with no matching cached
 * item completes the roster; one item rotates to the next procedure. Searching
 * a long processed prefix is itself an admitted soft-budget overrun. */
static stack_frame **rxvm_reaper_next(rxvm_context *context,
                                      proc_runtime **owner) {
    rxvm_reaper_state *reaper = &context->reaper;
    for (;;) {
        module *mod;
        proc_runtime *proc;
        stack_frame **link;
        if (reaper->rotor_module >= context->num_modules) {
            reaper->rotor_module = reaper->rotor_procedure = 0u;
            if (!reaper->round_had_item) return NULL;
            reaper->round_had_item = 0;
        }
        if (!context->num_modules) return NULL;
        mod = context->modules[reaper->rotor_module];
        if (!mod || reaper->rotor_procedure >= mod->procedure_count) {
            reaper->rotor_module++;
            reaper->rotor_procedure = 0u;
            continue;
        }
        proc = &mod->procedures[reaper->rotor_procedure++];
        if (proc->frame_free_list != &proc->frame_free_list_head) continue;
        for (link = proc->frame_free_list; *link; link = &(*link)->prev_free) {
            stack_frame *frame = *link;
            rxvm_reaper_add(&reaper->metrics.header_visits, 1u);
            if ((frame->reaper_grace_seen & RXVM_REAPER_ROSTER_MASK) !=
                    reaper->roster_tag) continue;
            reaper->round_had_item = 1;
            *owner = proc;
            return link;
        }
    }
}

static void rxvm_reaper_end_cycle(rxvm_reaper_state *reaper, uint64_t live,
                                  uint64_t completion, int complete) {
    uint64_t delay = RXVM_REAPER_BASE_COOLDOWN_NS;
    rxvm_reaper_add(complete ? &reaper->metrics.completed_cycles :
                               &reaper->metrics.aborted_cycles, 1u);
    if (completion && completion >= reaper->cycle_started_ns) {
        uint64_t elapsed = completion - reaper->cycle_started_ns;
        rxvm_reaper_add(&reaper->metrics.cycle_wall_time_ns, elapsed);
        if (elapsed > reaper->metrics.maximum_cycle_wall_time_ns)
            reaper->metrics.maximum_cycle_wall_time_ns = elapsed;
    }
    if (live <= RXVM_REAPER_LOW_BYTES) {
        reaper->pressure_active = 0;
        reaper->no_yield_level = 0;
    } else if (complete) {
        if (reaper->cycle_released_bytes || reaper->cycle_grace_granted) {
            reaper->no_yield_level = 0;
        } else {
            if (reaper->no_yield_level < 2u) reaper->no_yield_level++;
            rxvm_reaper_add(&reaper->metrics.no_yield_collections, 1u);
        }
        delay <<= reaper->no_yield_level;
    }
    reaper->next_base_ns = rxvm_reaper_deadline(
            completion, RXVM_REAPER_BASE_COOLDOWN_NS);
    reaper->next_retry_ns = rxvm_reaper_deadline(completion, delay);
    reaper->last_completion_live_bytes = live;
    reaper->cycle_active = 0;
    reaper->next_slice_ns = 0u;
}

/* Called only at completed semantic boundaries, including the outlined-handler
 * facade. In particular free_frame() itself never invokes this service. */
static RXVM_HELPER_NOINLINE RXVM_HELPER_COLD
void rxvm_reaper_service(rxvm_context *context) {
    rxvm_worker *worker;
    rxvm_reaper_state *reaper;
    decplugin *decimal;
    uniplugin *unicode;
    uint64_t live, start, completion, deadline;
    uint64_t released = 0u;
    size_t work_items = 0u;
    int complete = 0, aborted = 0, clock_failed = 0;

    if (!context) return;
    worker = &context->worker;
    reaper = &context->reaper;
    if (!reaper->pending) return;
    if (reaper->collecting || reaper->jit_pin_depth || worker->execution_depth != 1u ||
        worker->state != RXVM_WORKER_RUNNING ||
        context->active.diagnostic_callout || context->active.invocation_boundary ||
        !rxvm_worker_is_current_thread_owner(worker)) {
        rxvm_reaper_add(&reaper->metrics.deferred_polls, 1u);
        return;
    }
    RXVM_REAPER_COUNTDOWN(context) = RXVM_REAPER_RETIREMENT_INTERVAL;
    reaper->pending = 0;
    rxvm_reaper_add(&reaper->metrics.polls, 1u);
    rxvm_reaper_add(&reaper->metrics.timer_polls, 1u);
    start = rxvm_reaper_clock(reaper);
    if (!start) {
        rxvm_reaper_add(&reaper->metrics.clock_failures, 1u);
        if (reaper->cycle_active) {
            rxvm_reaper_end_cycle(reaper, reaper->last_completion_live_bytes, 0u, 0);
            reaper->clock_recovery = 1;
        }
        return;
    }
    if (reaper->clock_recovery) {
        reaper->clock_recovery = 0;
        reaper->next_base_ns = rxvm_reaper_deadline(
                start, RXVM_REAPER_BASE_COOLDOWN_NS);
        reaper->next_retry_ns = reaper->next_base_ns;
    }
    if (reaper->cycle_active) {
        if (start < reaper->next_slice_ns) {
            rxvm_reaper_add(&reaper->metrics.duty_polls, 1u);
            return;
        }
        rxvm_reaper_add(&reaper->metrics.continuation_polls, 1u);
        rxvm_reaper_add(&reaper->metrics.pressure_checks, 1u);
        if (!rxvm_memory_worker_pressure(worker->memory_worker, &live, NULL)) {
            rxvm_reaper_add(&reaper->metrics.state_skips, 1u);
            rxvm_reaper_end_cycle(reaper, reaper->last_completion_live_bytes, start, 0);
            return;
        }
        if (live <= RXVM_REAPER_LOW_BYTES) {
            rxvm_reaper_add(&reaper->metrics.low_cancellations, 1u);
            rxvm_reaper_end_cycle(reaper, live, start, 0);
            return;
        }
        if (reaper->cycle_generation != context->semantic_generation ||
            reaper->cycle_module_count != context->num_modules) {
            rxvm_reaper_add(&reaper->metrics.catalogue_aborts, 1u);
            rxvm_reaper_end_cycle(reaper, live, start, 0);
            return;
        }
    } else {
        if (start < reaper->next_base_ns) {
            rxvm_reaper_add(&reaper->metrics.cooldown_polls, 1u);
            return;
        }
        /* Every new-cycle probe is timer-first, including low/backoff probes. */
        reaper->next_base_ns = rxvm_reaper_deadline(
                start, RXVM_REAPER_BASE_COOLDOWN_NS);
        rxvm_reaper_add(&reaper->metrics.pressure_checks, 1u);
        if (!rxvm_memory_worker_pressure(worker->memory_worker, &live, NULL)) {
            rxvm_reaper_add(&reaper->metrics.state_skips, 1u);
            return;
        }
        if (live <= RXVM_REAPER_LOW_BYTES) {
            reaper->pressure_active = 0;
            reaper->no_yield_level = 0;
            reaper->next_retry_ns = reaper->next_base_ns;
        } else if (live >= RXVM_REAPER_HIGH_BYTES) {
            reaper->pressure_active = 1;
        }
        if (!reaper->pressure_active) {
            rxvm_reaper_add(&reaper->metrics.below_pressure_polls, 1u);
            return;
        }
        if (start < reaper->next_retry_ns) {
            if (live < reaper->last_completion_live_bytes ||
                live - reaper->last_completion_live_bytes < RXVM_REAPER_GROWTH_BYTES) {
                rxvm_reaper_add(&reaper->metrics.backoff_polls, 1u);
                return;
            }
            rxvm_reaper_add(&reaper->metrics.growth_overrides, 1u);
        }
    }

    reaper->collecting = 1;
    rxvm_reaper_add(&reaper->metrics.collections, 1u);
    deadline = rxvm_reaper_deadline(start, RXVM_REAPER_SLICE_NS);
    if (!reaper->cycle_active) {
        reaper->cycle_active = 1;
        reaper->cycle_started_ns = start;
        reaper->cycle_released_bytes = 0u;
        reaper->cycle_grace_granted = 0;
        reaper->cycle_incomplete = 0;
        rxvm_reaper_add(&reaper->metrics.cycles_started, 1u);
        if (!rxvm_reaper_roster(context)) {
            aborted = 1;
            goto chunk_finished;
        }
    }
    decimal = (decplugin *)rxvmplugin_instance_set_get(
            &context->plugin_instances, RXVM_PLUGIN_DECIMAL);
    unicode = (uniplugin *)rxvmplugin_instance_set_get(
            &context->plugin_instances, RXVM_PLUGIN_UNICODE);

    for (;;) {
        proc_runtime *procedure = NULL;
        stack_frame **link = rxvm_reaper_next(context, &procedure);
        stack_frame *frame;
        int inert;
        uint64_t now;
        if (!link) {
            aborted = reaper->cycle_incomplete != 0;
            complete = !aborted;
            break;
        }
        if (work_items) {
            /* A later search may exhaust the remaining budget. Leave its
             * matching item rostered for a fresh lookup in a later chunk. */
            now = rxvm_reaper_clock(reaper);
            if (!now || now < start) {
                aborted = clock_failed = 1;
                break;
            }
            if (now >= deadline) break;
        }
        frame = *link;
        if (rxvm_memory_owner(frame) != worker->memory_worker) {
            rxvm_reaper_add(&reaper->metrics.state_skips, 1u);
            reaper->cycle_incomplete = 1;
            aborted = 1;
            break;
        }
        frame->reaper_grace_seen &= (unsigned char)~RXVM_REAPER_ROSTER_MASK;
        work_items++;
        rxvm_reaper_add(&reaper->metrics.frames_examined, 1u);
        if (!frame->procedure || frame->procedure->locals < 0 ||
            !frame->baselocals ||
            (size_t)frame->procedure->locals >= frame->number_locals ||
            frame->number_locals > frame->nominal_number_locals ||
            frame->procedure->frame_free_list != procedure->frame_free_list ||
            frame->invocation || frame->interrupt_stack ||
            frame->interrupt_table_owned || frame->reference_lifetime_flags) {
            rxvm_reaper_add(&reaper->metrics.state_skips, 1u);
            reaper->cycle_incomplete = 1;
        } else if (!(frame->reaper_grace_seen & RXVM_REAPER_GRACE_FLAG)) {
            frame->reaper_grace_seen |= RXVM_REAPER_GRACE_FLAG;
            reaper->cycle_grace_granted = 1;
            rxvm_reaper_add(&reaper->metrics.grace_skips, 1u);
        } else if (frame->decimal_loaded_here || frame->unicode_loaded_here ||
                   (frame->decimal && frame->decimal != decimal) ||
                   (frame->unicode && frame->unicode != unicode)) {
            rxvm_reaper_add(&reaper->metrics.plugin_skips, 1u);
        } else if (decimal && decimal->num_context == &frame->num_context) {
            rxvm_reaper_add(&reaper->metrics.decimal_context_skips, 1u);
        } else {
            inert = rxvm_reaper_inert_frame(reaper, frame);
            if (inert != 1) {
                rxvm_reaper_add(inert == 0 ? &reaper->metrics.native_skips :
                                           &reaper->metrics.scratch_skips, 1u);
                if (inert < 0) reaper->cycle_incomplete = 1;
            } else {
                uint64_t before = live;
                uint64_t destruction_start = rxvm_reaper_clock(reaper);
                uint64_t destruction_end;
                *link = frame->prev_free;
                frame->prev_free = NULL;
                completely_free_frame(frame);
                destruction_end = rxvm_reaper_clock(reaper);
                if (destruction_end >= destruction_start && destruction_start) {
                    uint64_t duration = destruction_end - destruction_start;
                    rxvm_reaper_add(&reaper->metrics.destruction_time_ns, duration);
                    if (duration > reaper->metrics.maximum_destruction_time_ns)
                        reaper->metrics.maximum_destruction_time_ns = duration;
                }
                rxvm_reaper_add(&reaper->metrics.frames_evicted, 1u);
                rxvm_reaper_add(&reaper->metrics.pressure_checks, 1u);
                if (!rxvm_memory_worker_pressure(worker->memory_worker, &live, NULL)) {
                    live = before;
                    rxvm_reaper_add(&reaper->metrics.state_skips, 1u);
                    aborted = 1;
                }
                if (live <= before) rxvm_reaper_add(&released, before - live);
            }
        }
        /* At least one whole work item is allowed even after roster/search
         * uses the budget. No inspection proof crosses this boundary. */
        now = rxvm_reaper_clock(reaper);
        if (!now || now < start) {
            aborted = 1;
            clock_failed = 1;
            break;
        }
        if (aborted || live <= RXVM_REAPER_LOW_BYTES) {
            if (reaper->cycle_incomplete) aborted = 1;
            complete = !aborted;
            break;
        }
        if (now >= deadline) break;
    }
chunk_finished:
    rxvm_reaper_add(&reaper->metrics.bytes_released, released);
    rxvm_reaper_add(&reaper->cycle_released_bytes, released);
    completion = rxvm_reaper_clock(reaper);
    if (clock_failed || !completion || completion < start) {
        rxvm_reaper_add(&reaper->metrics.clock_failures, 1u);
        rxvm_reaper_end_cycle(reaper, live, 0u, 0);
        reaper->clock_recovery = 1;
        reaper->next_base_ns = reaper->next_retry_ns = UINT64_MAX;
    } else {
        uint64_t duration = completion - start;
        uint64_t delay = duration > UINT64_MAX / 19u
                ? UINT64_MAX : duration * 19u;
        if (delay < RXVM_REAPER_MIN_SLICE_GAP_NS)
            delay = RXVM_REAPER_MIN_SLICE_GAP_NS;
        rxvm_reaper_add(&reaper->metrics.collection_time_ns, duration);
        if (duration > reaper->metrics.maximum_collection_time_ns)
            reaper->metrics.maximum_collection_time_ns = duration;
        if (duration > RXVM_REAPER_SLICE_NS)
            rxvm_reaper_add(&reaper->metrics.slice_overruns, 1u);
        if (complete || aborted) {
            uint64_t recovery = rxvm_reaper_deadline(completion, delay);
            rxvm_reaper_end_cycle(reaper, live, completion, complete);
            /* Finishing a cycle must not bypass recovery from its final
             * atomic overrun. Growth cannot bypass this new-cycle floor. */
            if (reaper->next_base_ns < recovery) reaper->next_base_ns = recovery;
            if (reaper->next_retry_ns < recovery) reaper->next_retry_ns = recovery;
        } else {
            reaper->next_slice_ns = rxvm_reaper_deadline(completion, delay);
            reaper->last_completion_live_bytes = live;
            rxvm_reaper_add(&reaper->metrics.slice_yields, 1u);
        }
    }
    /* Scratch capacity is reusable, but stale cursor contents are never read:
     * each root classification starts at depth zero and overwrites its stack. */
    reaper->collecting = 0;
}

RXVM_HELPER_NOINLINE RXVM_HELPER_COLD
void rxvm_reaper_safe_point(rxvm_context *context) {
#ifdef _WIN32
    DWORD saved_last_error = GetLastError();
#endif
    int saved_errno = errno;
    /* Optional reclamation must not replace a just-returned native error. */
    rxvm_reaper_service(context);
    errno = saved_errno;
#ifdef _WIN32
    SetLastError(saved_last_error);
#endif
}

RXVM_HELPER_NOINLINE RXVM_HELPER_COLD
void rxvm_reaper_retirement_due(rxvm_context *context) {
    RXVM_REAPER_COUNTDOWN(context) = RXVM_REAPER_RETIREMENT_INTERVAL;
    context->reaper.pending = 1;
    rxvm_reaper_safe_point(context);
}

/* Bytecode initializer callouts use this one cold owner, in all handler
 * placements. The initializer and checked-submission algorithms stay intact. */
#define rxvm_ensure_callee_initialized(context_, caller_, target_) \
    diagnostic_initialize((context_), (caller_), (target_), current_frame, \
                          (rxinteger)VM_CANONICAL_INDEX(pc))

// Function to set an interrupt
void raise_signal(unsigned char signal) {
    rxvm_context *context = rxvm_active_context_current();
    if (context) {
        if (context->active.pending_interrupts)
            rxvm_signal_pending_or(context->active.pending_interrupts,
                                   rxsignal_mask(signal));
        return;
    }
    rxvm_signal_raise_process_main(signal);
}

// Function to clear an interrupt
void clear_signal(unsigned char signal) {
    rxvm_context *context = rxvm_active_context_current();
    if (context) {
        if (context->active.pending_interrupts)
            rxvm_signal_pending_and(context->active.pending_interrupts,
                                    ~rxsignal_mask(signal));
        return;
    }
    rxvm_signal_clear_process_main(signal);
}

/* Instruction misuse cannot be handled by the policy it was trying to change.
 * Finish through the ordinary run cleanup, including nested embedding state. */
#define RXVM_SIGNAL_INSTRUCTION_ERROR(code_, message_)                        \
    do {                                                                     \
        rc = (code_);                                                        \
        rxsignal_observe_instruction_failure(current_frame);                 \
        fprintf(stderr, "VM ERROR: %s (%s)\n", (message_),                   \
                interrupt_to_string((unsigned char)rc));                     \
        print_runtime_panic_location(context, current_module->module_number, \
                                     (rxinteger)VM_CANONICAL_INDEX(pc));      \
        RXVM_HANDLER_FINISH();                                               \
    } while (0)

#define RXVM_JIT_STAGE_SYNC_SIGNAL(signal_, message_)
#define RXVM_JIT_STAGE_SYNC_CODE(signal_)

// Macro to detect and throw a signal if a RXVM plugin-raised error is present
#define RXSIGNAL_IF_RXVM_PLUGIN_ERROR(signal) \
if ((signal)->base.signal_number > RXSIGNAL_NONE && (signal)->base.signal_number < RXSIGNAL_MAX) { \
if (!current_frame->is_interrupt) interrupted_pc = pc; \
RXVM_JIT_STAGE_SYNC_SIGNAL((signal)->base.signal_number, (signal)->base.signal_string) \
rxvm_signal_pending_or(&pending_interrupts, \
        rxsignal_mask((signal)->base.signal_number)); \
value_zero(&diagnostic_owners[(signal)->base.signal_number]); \
value_zero(interrupt_object[(signal)->base.signal_number]); \
set_null_string(interrupt_object[(signal)->base.signal_number], (signal)->base.signal_string); \
}

// Macro to throw a signal
#define SET_SIGNAL(signal) \
{if (!current_frame->is_interrupt) interrupted_pc = pc; \
RXVM_JIT_STAGE_SYNC_CODE(signal) \
rxvm_signal_pending_or(&pending_interrupts, rxsignal_mask(signal)); \
value_zero(&diagnostic_owners[(signal)]); \
value_zero(interrupt_object[(signal)]);}

// Macro to throw a signal with a message
#define SET_SIGNAL_MSG(signal, message) \
{if (!current_frame->is_interrupt) interrupted_pc = pc; \
RXVM_JIT_STAGE_SYNC_SIGNAL((signal), (message)) \
rxvm_signal_pending_or(&pending_interrupts, rxsignal_mask(signal)); \
value_zero(&diagnostic_owners[(signal)]); \
value_zero(interrupt_object[(signal)]); \
set_null_string(interrupt_object[(signal)], (message));}

// Macro to throw a signal with a payload
#define SET_SIGNAL_PAYLOAD(signal, payload) \
{if (!current_frame->is_interrupt) interrupted_pc = pc; \
rxvm_signal_pending_or(&pending_interrupts, rxsignal_mask(signal)); \
value_zero(&diagnostic_owners[(signal)]); \
copy_value(interrupt_object[(signal)], (payload));}

#define SET_SIGNAL_FROM_NAME(name, length) \
{ unsigned char signal__ = rxsignal_operand_code((name), (length)); \
if (signal__ == RXSIGNAL_MAX) { RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid SIGNAL name"); } \
else { SET_SIGNAL(signal__); } }

#define SET_SIGNAL_MSG_FROM_NAME(name, length, message) \
{ unsigned char signal__ = rxsignal_operand_code((name), (length)); \
if (signal__ == RXSIGNAL_MAX) { RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid SIGNAL name"); } \
else { SET_SIGNAL_MSG(signal__, (message)); } }

#define SET_SIGNAL_PAYLOAD_FROM_NAME(name, length, payload) \
{ unsigned char signal__ = rxsignal_operand_code((name), (length)); \
if (signal__ == RXSIGNAL_MAX) { RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid SIGNAL name"); } \
else { SET_SIGNAL_PAYLOAD(signal__, (payload)); } }

#ifndef NUTF8
#define REQUIRE_VALID_UTF8_REGISTER(reg) \
do { \
    if (!has_utf8_valid_count_or_empty((reg))) refresh_utf8_flags((reg)); \
    if (!has_utf8_valid_count_or_empty((reg))) { \
        SET_SIGNAL_MSG(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string operand"); \
        DISPATCH; \
    } \
} while (0)
#else
#define REQUIRE_VALID_UTF8_REGISTER(reg) do { } while (0)
#endif

// Macro and function to detect and throw a signal if a RXPA plugin-raised error is present
#define INTERRUPT_FROM_RXPA_SIGNAL(signal) if ((signal)->int_value || (signal)->string_length) { if (!current_frame->is_interrupt) interrupted_pc = pc; interrupt_from_rxpa_signal(signal,interrupt_object,diagnostic_owners); }

static unsigned char rxvm_rxpa_signal_number(value *signal) {
    unsigned char code;
    if (signal->int_value>RXSIGNAL_NONE && signal->int_value<RXSIGNAL_MAX)
        return (unsigned char)signal->int_value;
    null_terminate_string_buffer(signal);
    code=string_to_interrupt(signal->string_value);
    return code==RXSIGNAL_MAX ? RXSIGNAL_OTHER : code;
}

static void interrupt_from_rxpa_signal(value *signal, value* interrupt_object[RXSIGNAL_MAX],
                                       value diagnostic_owners[RXSIGNAL_MAX]) {
    size_t int_num;

    if (signal->int_value < 1 || signal->int_value >= RXSIGNAL_MAX) {
        null_terminate_string_buffer(signal);
        int_num = string_to_interrupt(signal->string_value);
        if (int_num == RXSIGNAL_MAX) {
            int_num = rxvm_rxpa_signal_number(signal);
            value_zero(interrupt_object[int_num]);
            set_null_string(interrupt_object[int_num], signal->string_value);
        }
        else {
            value_zero(interrupt_object[int_num]);
        }
    } else {
        int_num = rxvm_rxpa_signal_number(signal);
        value_zero(interrupt_object[int_num]);
        if (signal->string_length) {
            /* RXPA value strings are length-delimited and need not carry a
             * trailing NUL.  Preserve the explicit length rather than using
             * strlen() past the provider-owned buffer. */
            set_string(interrupt_object[int_num], signal->string_value,
                       signal->string_length);
        }
    }

    value_zero(&diagnostic_owners[int_num]);
    rxvm_signal_diagnostic_copy(&diagnostic_owners[int_num], signal);
    diagnostic_owners[int_num].int_value = diagnostic_has_owner(signal);

    // Set the interrupt
    {
        rxvm_context *context = rxvm_active_context_current();
        if (context) {
            if (context->active.pending_interrupts)
                rxvm_signal_pending_or(context->active.pending_interrupts,
                                       rxsignal_mask((int)int_num));
        } else {
            rxvm_signal_raise_process_main((unsigned char)int_num);
        }
    }
}

/* A callback's outer caller still has the opportunity to handle this signal.
 * Record it separately from a numeric result and defer terminal diagnostics. */
static int rxvm_capture_callback_signal(rxvm_context *context, int code,
                                        const value *diagnostic,
                                        const value *payload,
                                        rxinteger module_number, rxinteger address) {
    rxvm_captured_signal *capture;
    if (!context->active.callback_signal) return 0;
    *context->active.callback_signal = code;
    capture = context->active.callback_capture;
    if (capture) {
        size_t length = payload && payload->string_value
                ? (size_t)payload->string_length : 0u;
        memset(capture, 0, sizeof(*capture));
        capture->code = code;
        if (module_number > 0 && (size_t)module_number <= context->num_modules &&
            address >= 0 && (size_t)address <
                context->modules[module_number - 1]->segment.inst_size) {
            capture->module_number = module_number;
            capture->address = address;
            capture->has_location = 1;
        }
        if (length > RXVM_CAPTURE_MESSAGE_BYTES) {
            length = RXVM_CAPTURE_MESSAGE_BYTES;
            capture->message_truncated = 1;
            /* Do not cut a UTF-8 scalar in a bounded text prefix. */
            while (length &&
                   ((unsigned char)payload->string_value[length] & 0xc0u) == 0x80u)
                --length;
        }
        if (length) memcpy(capture->message, payload->string_value, length);
        capture->message[length] = '\0';
        capture->message_length = length;
    }
    rxvm_signal_diagnostic_copy(context->active.callback_diagnostic, diagnostic);
    return 1;
}

#define HANDLE_INTERRUPT_ACTION_RETURN() \
if (is_interrupt && temp_frame->is_interrupt_action) { \
    rxsignal_handler_action action__ = rxsignal_read_handler_action(interrupt_action_value); \
    if (action__ != RXSIGNAL_HANDLER_ACTION_SKIP) { \
        value *payload__ = rxsignal_handler_payload(temp_frame); \
        diagnostic_capture(context, temp_frame, SIZE_MAX, &diagnostic_owners[is_interrupt]); \
        if (!rxvm_capture_callback_signal(context, (int)is_interrupt, &diagnostic_owners[is_interrupt], payload__, last_interrupted_module[is_interrupt], last_interrupted_address[is_interrupt]) && \
            !rxvm_checked_initializer_fault(context, is_interrupt, last_interrupted_module[is_interrupt], last_interrupted_address[is_interrupt], payload__, &diagnostic_owners[is_interrupt])) { \
            if (payload__ && payload__->string_length) { \
                fprintf(stderr, "PANIC: %.*s (SIGNAL %s)\n", (int)(payload__->string_length), payload__->string_value, interrupt_to_string(is_interrupt)); \
            } else { \
                fprintf(stderr, "PANIC: (SIGNAL %s)\n", interrupt_to_string(is_interrupt)); \
            } \
            print_runtime_panic_location(context, last_interrupted_module[is_interrupt], last_interrupted_address[is_interrupt]); \
            print_runtime_diagnostic_callers(context, temp_frame, SIZE_MAX, &diagnostic_owners[is_interrupt]); \
        } \
        value_zero(interrupt_action_value); \
        rc = (int)is_interrupt; \
        free_frame(temp_frame); \
        rxvm_reaper_defer_retirements(context, 1u); \
        RXVM_HANDLER_FINISH(); \
    } \
    value_zero(interrupt_action_value); \
} \
if (is_interrupt) value_zero(&diagnostic_owners[is_interrupt]);

#define IS_UNICODE_WHITESPACE(cp) ( \
    (cp) == 0x0009 || /* Tab */       \
    (cp) == 0x000A || /* Line Feed */ \
    (cp) == 0x000B || /* Vertical Tab */ \
    (cp) == 0x000C || /* Form Feed */ \
    (cp) == 0x000D || /* Carriage Return */ \
    (cp) == 0x0020 || /* Space */     \
    (cp) == 0x0085 || /* Next Line */ \
    (cp) == 0x00A0 || /* No-Break Space */ \
    (cp) == 0x1680 || \
    ((cp) >= 0x2000 && (cp) <= 0x200A) || \
    (cp) == 0x2028 || \
    (cp) == 0x2029 || \
    (cp) == 0x202F || \
    (cp) == 0x205F || \
    (cp) == 0x3000 )

/* -------------------------------------------------------------------------
 * Inline helper: forward ASCII non-blank scan.
 * Returns index (0-based) of first non-blank, or -len if none found.
 * -------------------------------------------------------------------------
 */
#define ASCII_FAST_PATH 1    // 1. activate ASCII fast path, 0: run normal mode
#if  ASCII_FAST_PATH
RX_INLINE rxinteger ascii_fwd_nonblank(const unsigned char *s, rxinteger start, rxinteger len) {
    rxinteger i;
    int ch;
    for (i = start; i < len; i++) {
        ch = (unsigned char)s[i];
       if (!IS_UNICODE_WHITESPACE(ch)) return i;
    }
    return -1;  /* Not found in forward scan */
}
RX_INLINE rxinteger ascii_back_nonblank( unsigned char *s, rxinteger start, rxinteger len) {
    rxinteger i;
    int ch;
    if (len <= 0) return -1;
    for (i = start; i >= 0; --i) {
        ch = (unsigned char)s[i];
        if (!IS_UNICODE_WHITESPACE(ch)) return i;
    }
    return -1;  /* Not found in reverse scan */
}

RX_INLINE rxinteger ascii_fwd_blank(const unsigned char *s, rxinteger start, rxinteger len) {
    rxinteger i;
    int ch;
    for (i = start; i < len; i++) {
        ch = (unsigned char)s[i];
        if (IS_UNICODE_WHITESPACE(ch)) return i;
    }
    return -1;  /* Not found in forward scan */
}
RX_INLINE rxinteger ascii_back_blank( unsigned char *s, rxinteger start, rxinteger len) {
    rxinteger i;
    int ch;
    if (len <= 0) return -1;
    for (i = start; i >= 0; --i) {
        ch = (unsigned char)s[i];
        if (IS_UNICODE_WHITESPACE(ch)) return i;
    }
    return -1;  /* Not found in reverse scan */
}
#endif

static const Instruction rxvm_instruction_meta_map[OP_MAX_INSTRUCTIONS] = {
#define X(NAME, OPCODE, FMT, FLOW, FLAGS, DESC) \
    { OPCODE, #NAME, DESC, sizeof(FMT) - 1u, FMT },
#include "../binutils/include/rxops.h"
#undef X
};

#define meta_map rxvm_instruction_meta_map

/* Both engines use the same execution-image preparation helper. The threaded
 * owner supplies its local label table and private-label addresses; the switch
 * engine stores numeric private opcodes instead. */
static proc_runtime *rxvm_qualified_procedure(
        rxvm_context *context, module *caller,
        const rxinl_qualified_proc_view *qualified) {
    size_t i;
    if (!context || !caller || !caller->file || !qualified ||
        !qualified->sealed) return NULL;
    for (i = 0u; i < context->num_modules; ++i) {
        module *provider = context->modules[i];
        int offset;
        uint32_t ordinal;
        if (!provider || !provider->file ||
            provider->file->semantic_graph != caller->file->semantic_graph ||
            provider->file->semantic_module_index != qualified->image_module)
            continue;
        offset = provider->proc_head;
        ordinal = 0u;
        while (offset != -1 && ordinal < qualified->provider_procedure) {
            const proc_constant *proc;
            if ((size_t)offset >= provider->segment.const_size) return NULL;
            proc = (const proc_constant *)(provider->segment.const_pool + (size_t)offset);
            if (proc->base.type != PROC_CONST) return NULL;
            offset = proc->next;
            ++ordinal;
        }
        return offset == -1 ? NULL :
            rxvm_get_module_runtime_procedure(provider, (size_t)offset);
    }
    return NULL;
}

static int rxvm_prepare_execution_image(
        rxvm_context *context, module *vm_module__, const void *const *handler_address_map__,
        void *private_r2_handler__, void *private_r1_handler__) {
    size_t vm_bytes__;
    size_t vm_i__ = 0;
    int vm_new_image__ = vm_module__->execution_image == 0;
    const char *fusion_env__ = getenv("CREXX_VM_DISABLE_STATIC_FUSION");
    int enable_r1__ = 1;
    int enable_r2__ = 1;
    if (fusion_env__ && *fusion_env__) {
        if (strcmp(fusion_env__, "all") == 0 || strcmp(fusion_env__, "1") == 0) {
            enable_r1__ = 0;
            enable_r2__ = 0;
        } else if (strcmp(fusion_env__, "r1") == 0) {
            enable_r1__ = 0;
        } else if (strcmp(fusion_env__, "r2") == 0) {
            enable_r2__ = 0;
        }
    }

    if (!vm_module__->segment.inst_size) return 1;
    if (vm_new_image__) {
        if (!rxvm_checked_size_mul(sizeof(bin_code),
                                   vm_module__->segment.inst_size,
                                   &vm_bytes__)) {
            RX_PANIC_OOM("size rxvm execution image", (size_t)-1,
                         vm_module__->name);
        }
        vm_module__->execution_image = rxvm_memory_alloc_bytes(
                vm_module__->memory_worker, vm_bytes__);
        if (!vm_module__->execution_image) {
            RX_PANIC_OOM("malloc rxvm execution image", vm_bytes__,
                         vm_module__->name);
        }
        memcpy(vm_module__->execution_image, vm_module__->segment.binary,
               vm_bytes__);
    }
    while (vm_i__ < vm_module__->segment.inst_size) {
        size_t vm_instruction__ = vm_i__;
        size_t vm_operand_count__ =
                vm_module__->segment.binary[vm_instruction__].instruction.no_ops;
        unsigned int vm_opcode__ =
                vm_module__->segment.binary[vm_instruction__].instruction.opcode;
        size_t vm_operand__;
        vm_i__ += vm_operand_count__ + 1;
        if (!vm_new_image__ && vm_operand_count__) {
            memcpy(vm_module__->execution_image + vm_instruction__ + 1,
                   vm_module__->segment.binary + vm_instruction__ + 1,
                   sizeof(bin_code) * vm_operand_count__);
        }
        if (vm_opcode__ < OP_MAX_INSTRUCTIONS) {
            for (vm_operand__ = 0; vm_operand__ < vm_operand_count__;
                 vm_operand__++) {
                if (rxop_format_operand_type(meta_map[vm_opcode__].format,
                                             vm_operand__) == OP_FUNC) {
                    size_t vm_offset__ = vm_module__->segment.binary[
                            vm_instruction__ + vm_operand__ + 1].index;
                    proc_runtime *bound__ = NULL;
                    if (vm_offset__ >= vm_module__->segment.const_size) goto invalid_image;
                    if (((chameleon_constant *)(vm_module__->segment.const_pool + vm_offset__))->type == BINARY_CONST) {
                        const string_constant *entry__ = (const string_constant *)(
                            vm_module__->segment.const_pool + vm_offset__);
                        rxinl_qualified_proc_view qualified__;
                        if (!rxinl_qualified_proc_decode(entry__->string,
                                                         entry__->string_len,
                                                         &qualified__)) goto invalid_image;
                        bound__ = rxvm_qualified_procedure(context, vm_module__,
                                                           &qualified__);
                        if (!bound__) goto invalid_image;
                    } else {
                        bound__ = rxvm_get_module_runtime_procedure(vm_module__, vm_offset__);
                    }
                    vm_module__->execution_image[
                            vm_instruction__ + vm_operand__ + 1].handler = (void *)bound__;
                }
            }
        }
#ifdef NTHREADED
        (void)handler_address_map__;
        (void)private_r2_handler__;
        (void)private_r1_handler__;
#ifdef RXVM_RESEARCH_JIT_SWITCH
        if (vm_module__->execution_image[vm_instruction__].instruction.opcode ==
                RXVM_PRIVATE_JIT_LOOP)
            vm_module__->execution_image[vm_instruction__] = vm_module__->segment.binary[vm_instruction__];
#endif
#else
        vm_module__->execution_image[vm_instruction__].handler =
                vm_opcode__ < OP_MAX_INSTRUCTIONS
                    ? (void *)handler_address_map__[vm_opcode__]
                    : (void *)handler_address_map__[OP_IUNKNOWN];
#endif
        if (enable_r2__ && rxvm_private_r2_copyattr1_candidate(vm_module__, vm_instruction__)) {
#ifdef NTHREADED
            vm_module__->execution_image[vm_instruction__].instruction.opcode =
                    RXVM_PRIVATE_R2_COPYATTR1_REG_REG_INT;
#else
            vm_module__->execution_image[vm_instruction__].handler =
                    private_r2_handler__;
#endif
        }
        if (enable_r1__ && rxvm_private_r1_relink_candidate(vm_module__, vm_instruction__)) {
#ifdef NTHREADED
            vm_module__->execution_image[vm_instruction__].instruction.opcode =
                    RXVM_PRIVATE_R1_RELINK_REG_REG;
#else
            vm_module__->execution_image[vm_instruction__].handler =
                    private_r1_handler__;
#endif
        }
    }
    return 1;
invalid_image:
    if (vm_new_image__) {
        (void)rxvm_memory_release(vm_module__->execution_image);
        vm_module__->execution_image = NULL;
    }
    return 0;
}

typedef int instructions;

#define VM_PREPARE_EXECUTION_IMAGE(module_)                                    \
    rxvm_prepare_execution_image(context, (module_), address_map,              \
                                 private_r2_handler, private_r1_handler)

#ifdef RXVM_RESEARCH_JIT_SWITCH
RX_INLINE void rxvm_jit_swap_frame_slots(stack_frame *frame, size_t first, size_t second) {
    value *saved_value = frame->locals[first];
    uint32_t saved_identity = frame->local_identity[first];
    frame->locals[first] = frame->locals[second];
    frame->locals[second] = saved_value;
    frame->local_identity[first] = frame->local_identity[second];
    frame->local_identity[second] = saved_identity;
}

#define RXVM_SWAP_PAIR(first_, second_)                                        \
    do {                                                                       \
        rxvm_jit_swap_frame_slots(current_frame, REG_IDX(first_), REG_IDX(second_)); \
        RXVM_INSTRUMENTATION_SWAP(current_frame, REG_IDX(first_),               \
                                  REG_IDX(second_));                            \
    } while (0)
#else
#define RXVM_SWAP_PAIR(first_, second_)                                        \
    do {                                                                       \
        value *swap_value__ = REG_OP(first_);                                  \
        uint32_t swap_identity__ =                                             \
                current_frame->local_identity[REG_IDX(first_)];                \
        REG_OP(first_) = REG_OP(second_);                                      \
        REG_OP(second_) = swap_value__;                                        \
        current_frame->local_identity[REG_IDX(first_)] =                       \
                current_frame->local_identity[REG_IDX(second_)];               \
        current_frame->local_identity[REG_IDX(second_)] = swap_identity__;      \
        RXVM_INSTRUMENTATION_SWAP(current_frame, REG_IDX(first_),               \
                                  REG_IDX(second_));                            \
    } while (0)
#endif

typedef enum rxvm_handler_result {
    RXVM_HANDLER_RESULT_DISPATCH = 0,
    RXVM_HANDLER_RESULT_INTERRUPT,
    RXVM_HANDLER_RESULT_RESUME,
    RXVM_HANDLER_RESULT_INTERRUPT_TABLE_OOM,
    RXVM_HANDLER_RESULT_FINISHED,
#ifdef RXVM_JIT_TRANSITION_REQUEST
    RXVM_HANDLER_RESULT_JIT_REQUEST,
#endif
} rxvm_handler_result;

/* Use inside a handler block with a frame identifier and simple operands.
 * Read each operand in its original assignment, including the stock opNI. */
#define RXVM_SET_SCIENTIFIC_CONTEXT(frame_, digits_, casetype_, standard_)      \
    frame_->num_context.digits = digits_;                                      \
    frame_->num_context.fuzz = 0;                                               \
    frame_->num_context.form = 1;                                               \
    frame_->num_context.casetype = (int)casetype_;                              \
    frame_->num_context.standard = (int)standard_;

#define RXVM_APPLY_SCIENTIFIC_CONTEXT(frame_, digits_, casetype_, standard_)    \
    RXVM_SET_SCIENTIFIC_CONTEXT(frame_, digits_, casetype_, standard_)          \
    if (frame_->decimal) {                                                      \
        frame_->decimal->syncNumericContext(frame_->decimal);                  \
    }

#define RXVM_METHOD_ENTRY_SAFEPOINT() ((void)0)
#define RXVM_CALL1_HANDOFF_SAFEPOINT() ((void)0)
#define RXVM_CALLER_LOOP_SAFEPOINT() ((void)0)
#define RXVM_NATIVE_CALL_ENTRY(...) ((void)0)
#define RXVM_AUTO_CALL_ENTRY(...) ((void)0)
#define RXVM_AUTO_SUBCALL_RETURN_CHECK() ((void)0)

#ifdef RXVM_JIT_TRANSITION_REQUEST
/* Local to one handler invocation. Only request-producing transitions set
 * this, so every other handler dispatches without inspecting request state. */
#define RXVM_JIT_HANDLER_LOCAL()                                               \
    int jit_request_selected = 0;                                             \
    (void)jit_request_selected;
#define RXVM_JIT_REQUEST_SELECTED() (jit_request_selected = 1)
#define RXVM_JIT_OUTLINED_RESULT()                                              \
    (jit_request_selected ? RXVM_HANDLER_RESULT_JIT_REQUEST                    \
                          : RXVM_HANDLER_RESULT_DISPATCH)
#else
#define RXVM_JIT_HANDLER_LOCAL()
#define RXVM_JIT_REQUEST_SELECTED() ((void)0)
#define RXVM_JIT_OUTLINED_RESULT() RXVM_HANDLER_RESULT_DISPATCH
#endif

#ifdef RXVM_AUTO_JIT
typedef struct {
    unsigned char code;
    unsigned char has_message;
    value payload;
} rxvm_jit_general_fault;

#define RXVM_JIT_AUTO_TRY_CALL(auto_, target_, result_, count_, args_, base_, form_) \
    do {                                                                        \
        rxvm_jit_auto_state *auto__ = (auto_);                                  \
        if (__builtin_expect(auto__ != NULL, 0)) {                              \
            stack_frame *ares_frame__ = NULL;                                   \
            bin_code *ares_pc__ = NULL;                                         \
            int ataken__ = rxvm_jit_auto_try_call(auto__, context,              \
                    current_frame, (target_), pc, next_pc, (result_),           \
                    (int64_t)(count_), (args_), (size_t)(base_), (form_),       \
                    &ares_frame__, &ares_pc__);                                 \
            if (ataken__) {                                                     \
                if (ataken__ < 0) {                                             \
                    fprintf(stderr, "PANIC - Invalid auto JIT continuation\n"); \
                    rc = RXSIGNAL_FAILURE;                                      \
                    RXVM_HANDLER_FINISH();                                      \
                }                                                               \
                if (ares_frame__ && ares_frame__ != current_frame)              \
                    VM_ACTIVATE_FRAME(ares_frame__, RXVM_TRANSITION_CALL);      \
                VM_SELECT_POINTER(ares_pc__, RXVM_TRANSITION_SEQUENTIAL);       \
                DISPATCH;                                                       \
            }                                                                   \
        }                                                                       \
    } while (0)

#define RXVM_JIT_AUTO_SELECT_BACKEDGE(auto_, target_, reason_)                  \
    do {                                                                        \
        if ((reason_) == RXVM_TRANSITION_BRANCH &&                              \
            __builtin_expect((auto_) != NULL, 0)) {                             \
            const bin_code *asel__ = (target_);                                 \
            if ((uintptr_t)asel__ <= (uintptr_t)pc &&                           \
                (uintptr_t)asel__ >= (uintptr_t)current_execution_base) {       \
                rxvm_jit_auto_on_backedge((auto_), context,                     \
                                          current_frame->procedure);            \
            }                                                                   \
        }                                                                       \
    } while (0)
#endif

#ifdef RXVM_RESEARCH_JIT_SWITCH
typedef struct {
    const bin_code *target;
    const bin_code *image;
    const bin_code *call_source;
    const stack_frame *frame;
    size_t source_pc;
    rxvm_jit_rejected_edge *rejected;
    uint64_t reject_generation;
    size_t reject_module_count;
    rxvm_jit_recursive_probe *recursive_probes;
    int observe_recursive_calls;
    int observe_backedges;
} rxvm_jit_entry_request;

typedef enum {
    RXVM_JIT_RECURSIVE_OBSERVE_NONE,
    RXVM_JIT_RECURSIVE_OBSERVE_PROFILE,
    RXVM_JIT_RECURSIVE_OBSERVE_FIRST_ENTRY
} rxvm_jit_recursive_observation;

typedef struct {
    rxvm_jit_sites *sites;
    rxvm_jit_entry_request *request;
    const rxvm_jit_site *method;
    const rxvm_jit_site *caller;
    const proc_runtime *caller_procedure;
    const bin_code *caller_image;
    const bin_code *caller_return;
    uint64_t generation;
    size_t module_count;
    int profile_enabled;
    rxvm_jit_recursive_observation recursive_observation;
    int *recursive_witness;
    struct rxvm_jit_virtual_bank *virtual_bank;
    rxvm_jit_call_entry_cache *native_entries;
    const bin_code *native_call_filter;
} rxvm_jit_call_boundary;

#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
typedef struct {
    stack_frame *frame;
    bin_code *instruction;
} rxvm_jit_call_resume;

static RXVM_HELPER_NOINLINE int rxvm_jit_enter_native_call(
        rxvm_jit_call_boundary *, const rxvm_jit_site *, rxvm_context *,
        stack_frame *, proc_runtime *, bin_code *, bin_code *, value *, rxinteger,
        value *const *, size_t, unsigned, volatile sig_atomic_t *,
        rxvm_jit_call_resume *);

#define RXVM_JIT_NATIVE_CALL(auto_, boundary_, target_, result_, count_, args_, base_, form_) \
    do {                                                                        \
        RXVM_JIT_AUTO_TRY_CALL((auto_), (target_), (result_), (count_), (args_), (base_), (form_)); \
        rxvm_jit_call_boundary *boundary__ = (boundary_);                       \
        if (boundary__ && (!boundary__->native_call_filter || pc == boundary__->native_call_filter) && \
            boundary__->native_entries->published &&                            \
            ((form_) != RXVM_JIT_SWAPPED_CALL || boundary__->native_entries->report) && \
            boundary__->generation == context->semantic_generation &&           \
            boundary__->module_count == context->num_modules && !context->link_dirty) { \
            rxvm_jit_call_entry_cache *cache__ = boundary__->native_entries;     \
            const rxvm_jit_call_entry *entry__ = cache__->selected;              \
            if (!entry__) {                                                      \
                entry__ = rxvm_jit_call_entry_slot(cache__, (target_));          \
                if (boundary__->native_call_filter && entry__ && entry__->site) \
                    cache__->selected = entry__;                                \
            }                                                                    \
            if (entry__ && entry__->site && entry__->procedure == (target_)) {  \
                rxvm_jit_call_resume resume__ = {0};                             \
                int taken__ = rxvm_jit_enter_native_call(boundary__, entry__->site, \
                        context, current_frame, (target_), pc, next_pc,          \
                        (result_), (count_), (args_), (base_), (form_),          \
                        &pending_interrupts, &resume__);                         \
                if (taken__) {                                                   \
                    if (resume__.frame && resume__.frame != current_frame)      \
                        VM_ACTIVATE_FRAME(resume__.frame, RXVM_TRANSITION_CALL); \
                    if (taken__ < 0) {                                           \
                        fprintf(stderr, "PANIC - Invalid native RXVM call continuation\n"); \
                        rc = RXSIGNAL_FAILURE;                                   \
                        RXVM_HANDLER_FINISH();                                   \
                    }                                                            \
                    VM_SELECT_POINTER(resume__.instruction, RXVM_TRANSITION_SEQUENTIAL); \
                    DISPATCH;                                                    \
                }                                                                \
            }                                                                    \
        }                                                                        \
    } while (0)
#endif

static RXVM_HELPER_NOINLINE bin_code *rxvm_jit_call1_handoff(
        rxvm_jit_call_boundary *boundary, rxvm_context *vm, stack_frame *frame,
        bin_code *image, bin_code *entry, volatile sig_atomic_t *pending);
static RXVM_HELPER_NOINLINE bin_code *rxvm_jit_run_caller_loop(
        rxvm_jit_call_boundary *boundary, rxvm_context *vm, const stack_frame *frame,
        const module *mod, bin_code *image, bin_code *entry,
        volatile sig_atomic_t *pending);

RX_INLINE rxvm_jit_rejected_edge *rxvm_jit_rejected_slot(
        rxvm_jit_entry_request *request, size_t source_pc, size_t target_pc) {
    size_t slot = (source_pc ^ (13u * target_pc)) % RXVM_JIT_REJECTED_SLOTS;
    return &request->rejected[slot];
}

RX_INLINE rxvm_jit_recursive_probe *rxvm_jit_recursive_probe_slot(
        rxvm_jit_entry_request *request, const proc_runtime *procedure)
{
    size_t slot = ((uintptr_t)procedure / _Alignof(proc_runtime)) % RXVM_JIT_RECURSIVE_PROBE_SLOTS;
    return &request->recursive_probes[slot];
}

/* Expanded only at interpreted transition selection. Use address arithmetic
 * before recording coordinates so unrelated code pointers are never ordered
 * or subtracted as C pointers. The graph owns canonical branch validation. */
#define RXVM_JIT_SELECT_BACKEDGE(auto_, edge_, target_, reason_)              \
    do {                                                                      \
        if ((reason_) == RXVM_TRANSITION_BRANCH &&                            \
            __builtin_expect((auto_) != NULL, 0)) {                           \
            const bin_code *asel__ = (target_);                               \
            if ((uintptr_t)asel__ <= (uintptr_t)pc &&                         \
                (uintptr_t)asel__ >= (uintptr_t)current_execution_base) {     \
                rxvm_jit_auto_on_backedge((auto_), context,                   \
                                          current_frame->procedure);          \
            }                                                                 \
        }                                                                     \
        if ((reason_) == RXVM_TRANSITION_CALL && (edge_) &&                   \
            (edge_)->recursive_probes && current_frame->parent &&            \
            (target_) == current_execution_base + current_frame->procedure->start && \
            (target_)->instruction.opcode != RXVM_PRIVATE_JIT_LOOP) {        \
            rxvm_jit_entry_request *edge__ = (edge_);                         \
            const proc_runtime *callee__ = current_frame->procedure;         \
            rxvm_jit_recursive_probe *probe__ = rxvm_jit_recursive_probe_slot(edge__, callee__); \
            if (probe__->procedure == callee__ && probe__->skip) {           \
                if (probe__->skip != UINT32_MAX) --probe__->skip;            \
                break;                                                        \
            }                                                                 \
            edge__->call_source = pc;                                        \
            edge__->image = current_execution_base;                          \
            edge__->frame = current_frame;                                   \
            edge__->target = (target_);                                      \
            RXVM_JIT_REQUEST_SELECTED();                                     \
        } else if ((reason_) == RXVM_TRANSITION_BRANCH && (edge_) &&          \
                   (edge_)->observe_backedges) {                              \
            const bin_code *selected__ = (target_);                           \
            uintptr_t source__ = (uintptr_t)pc;                              \
            uintptr_t target__ = (uintptr_t)selected__;                      \
            uintptr_t base__ = (uintptr_t)current_execution_base;            \
            if (target__ <= source__ && target__ >= base__) {                 \
                rxvm_jit_entry_request *edge__ = (edge_);                     \
                size_t source_pc__ = (source__ - base__) / sizeof(bin_code);  \
                if (edge__->rejected) {                                       \
                    size_t target_pc__ = (target__ - base__) / sizeof(bin_code); \
                    const rxvm_jit_rejected_edge *rejected__ =                \
                        rxvm_jit_rejected_slot(edge__, source_pc__, target_pc__); \
                    if (rejected__->latch == pc && rejected__->target == selected__ && \
                        rejected__->image == current_execution_base &&         \
                        rejected__->procedure == current_frame->procedure &&   \
                        edge__->reject_generation == context->semantic_generation && \
                        edge__->reject_module_count == context->num_modules && \
                        !context->link_dirty)                                   \
                        break;                                                \
                }                                                             \
                edge__->source_pc = source_pc__;                              \
                edge__->call_source = NULL;                                  \
                edge__->image = current_execution_base;                      \
                edge__->frame = current_frame;                               \
                edge__->target = selected__;                                 \
                RXVM_JIT_REQUEST_SELECTED();                                 \
            }                                                                 \
        }                                                                     \
    } while (0)

/* Only the successful NUMSCI in the method prologue selects an entry. The
 * decoder checks what precedes this instruction and the complete trace. */
#define RXVM_JIT_SELECT_METHOD_ENTRY(request_)                               \
    do {                                                                      \
        if ((request_) && VM_CANONICAL_INDEX(pc) ==                           \
                current_frame->procedure->start + 2u) {                       \
            rxvm_jit_entry_request *request__ = (request_);                   \
            request__->image = current_execution_base;                        \
            request__->frame = current_frame;                                 \
            request__->target = next_pc;                                      \
            RXVM_JIT_REQUEST_SELECTED();                                      \
        }                                                                     \
    } while (0)

#define RXVM_JIT_TRY_CALL1_HANDOFF(boundary_)                                  \
    do {                                                                       \
        if ((boundary_) && !pending_interrupts && !context->debug_mode &&      \
                !current_frame->is_interrupt) {                                \
            bin_code *resume__ = rxvm_jit_call1_handoff((boundary_), context,    \
                    current_frame, current_execution_base, next_pc,             \
                    &pending_interrupts);                                       \
            if (resume__ != next_pc) VM_SELECT_POINTER(resume__, RXVM_TRANSITION_CALL); \
            RXVM_JIT_MARK_CALL_HANDOFF(boundary_);                               \
        }                                                                      \
    } while (0)

#ifdef RXVM_JIT_TRANSITION_REQUEST
#define RXVM_JIT_MARK_CALL_HANDOFF(boundary_)                                   \
    do {                                                                      \
        if ((boundary_)->method) RXVM_JIT_REQUEST_SELECTED();                 \
    } while (0)
#else
#define RXVM_JIT_MARK_CALL_HANDOFF(boundary_) ((void)0)
#endif

#define RXVM_JIT_TRY_CALLER_LOOP(boundary_)                                     \
    do {                                                                       \
        if ((boundary_) && !is_interrupt && !current_frame->is_interrupt &&     \
                !pending_interrupts && !context->debug_mode) {                 \
            bin_code *resume__ = rxvm_jit_run_caller_loop((boundary_), context,  \
                    current_frame, current_module, current_execution_base,      \
                    next_pc, &pending_interrupts);                               \
            if (!resume__) {                                                    \
                rc = RXSIGNAL_FAILURE;                                          \
                RXVM_HANDLER_FINISH();                                          \
            }                                                                  \
            if (resume__ != next_pc) VM_SELECT_POINTER(resume__, RXVM_TRANSITION_RETURN); \
        }                                                                      \
    } while (0)
#endif

#if RXVM_HANDLER_USE_POINTER_FACADE
/* Preserve the R2 all-inline source shape exactly. Although this facade is
 * optimized away when every handler expands in the owner, deleting it changes
 * threaded compiler heuristics and generated layout measurably. */
typedef struct rxvm_handler_state {
    rxvm_context *context;
    int *rc;
    unsigned int *initSeed;
    char *hasSeed;
    bin_code **pc;
    bin_code **next_pc;
    bin_code **interrupted_pc;
    int *mod_index;
    value **signal_value;
    value **interrupt_action_value;
    value **arguments_array;
    value **interrupt_object;
    rxinteger *last_interrupted_address;
    rxinteger *last_interrupted_module;
    unsigned char *origin_override;
    value *diagnostic_owners;
    stack_frame **current_frame;
    stack_frame **temp_frame;
    bin_space **current_binary_space;
    bin_code **current_execution_base;
    bin_code **current_canonical_base;
    unsigned char **current_const_pool;
    value ***current_locals;
    value **work1;
    module **current_module;
    volatile sig_atomic_t *pending_interrupts;
#ifdef RXVM_RESEARCH_JIT_SWITCH
    rxvm_jit_entry_request *jit_backedge;
    rxvm_jit_entry_request *jit_method_entry;
    rxvm_jit_call_boundary *jit_call_handoff;
    rxvm_jit_call_boundary *jit_caller_loop;
    rxvm_jit_call_boundary *jit_native_call_entry;
#endif
#ifdef RXVM_AUTO_JIT
    rxvm_jit_general_fault *jit_general_fault;
    rxvm_jit_auto_state *jit_auto;
#endif
    const void *const *address_map;
    void *private_r2_handler;
    void *private_r1_handler;
#ifndef NTHREADED
    void **next_inst;
#endif
#ifdef CREXX_VM_PROFILING
    rxvm_profile_state *profile;
    rxvm_sequence_state *sequence;
#endif
#ifdef CREXX_VM_INSTRUMENTATION_TEST
    rxvm_test_instrumentation_state *test_instrumentation;
#endif
} rxvm_handler_state;
#else
/* Snapshot used only on an outlined-handler edge. Keeping scalar values in the
 * snapshot avoids making the hot run() locals addressable merely because one
 * or more cold instruction handlers are outlined. */
typedef struct rxvm_handler_state {
    rxvm_context *context;
    int rc;
    unsigned int initSeed;
    char hasSeed;
    bin_code *pc;
    bin_code *next_pc;
    bin_code *interrupted_pc;
    int mod_index;
    value *signal_value;
    value *interrupt_action_value;
    value *arguments_array;
    value **interrupt_object;
    rxinteger *last_interrupted_address;
    rxinteger *last_interrupted_module;
    unsigned char *origin_override;
    value *diagnostic_owners;
    stack_frame *current_frame;
    stack_frame *temp_frame;
    bin_space *current_binary_space;
    bin_code *current_execution_base;
    bin_code *current_canonical_base;
    unsigned char *current_const_pool;
    value **current_locals;
    value *work1;
    module *current_module;
    volatile sig_atomic_t *pending_interrupts;
#ifdef RXVM_RESEARCH_JIT_SWITCH
    rxvm_jit_entry_request *jit_backedge;
    rxvm_jit_entry_request *jit_method_entry;
    rxvm_jit_call_boundary *jit_call_handoff;
    rxvm_jit_call_boundary *jit_caller_loop;
    rxvm_jit_call_boundary *jit_native_call_entry;
#endif
#ifdef RXVM_AUTO_JIT
    rxvm_jit_general_fault *jit_general_fault;
    rxvm_jit_auto_state *jit_auto;
#endif
    const void *const *address_map;
    void *private_r2_handler;
    void *private_r1_handler;
#ifndef NTHREADED
    void *next_inst;
#endif
#ifdef CREXX_VM_PROFILING
    rxvm_profile_state *profile;
    rxvm_sequence_state *sequence;
#endif
#ifdef CREXX_VM_INSTRUMENTATION_TEST
    rxvm_test_instrumentation_state *test_instrumentation;
#endif
} rxvm_handler_state;

#ifndef NTHREADED
#define RXVM_HANDLER_STATE_SNAPSHOT_THREADED(state_) \
    (state_).next_inst = next_inst
#define RXVM_HANDLER_STATE_COMMIT_THREADED(state_) \
    next_inst = (state_).next_inst
#else
#define RXVM_HANDLER_STATE_SNAPSHOT_THREADED(state_) ((void)0)
#define RXVM_HANDLER_STATE_COMMIT_THREADED(state_) ((void)0)
#endif

#ifdef CREXX_VM_PROFILING
#define RXVM_HANDLER_STATE_SNAPSHOT_PROFILE(state_) \
    do {                                             \
        (state_).profile = &vm_profile;              \
        (state_).sequence = &vm_sequence;            \
    } while (0)
#else
#define RXVM_HANDLER_STATE_SNAPSHOT_PROFILE(state_) ((void)0)
#endif

#ifdef CREXX_VM_INSTRUMENTATION_TEST
#define RXVM_HANDLER_STATE_SNAPSHOT_INSTRUMENTATION(state_) \
    (state_).test_instrumentation = &vm_instrumentation
#else
#define RXVM_HANDLER_STATE_SNAPSHOT_INSTRUMENTATION(state_) ((void)0)
#endif

#define RXVM_HANDLER_STATE_SNAPSHOT(state_)                                 \
    do {                                                                    \
        (state_).context = context;                                         \
        (state_).rc = rc;                                                   \
        (state_).initSeed = initSeed;                                       \
        (state_).hasSeed = hasSeed;                                         \
        (state_).pc = pc;                                                   \
        (state_).next_pc = next_pc;                                         \
        (state_).interrupted_pc = interrupted_pc;                           \
        (state_).mod_index = mod_index;                                     \
        (state_).signal_value = signal_value;                               \
        (state_).interrupt_action_value = interrupt_action_value;           \
        (state_).arguments_array = arguments_array;                         \
        (state_).interrupt_object = interrupt_object;                       \
        (state_).last_interrupted_address = last_interrupted_address;       \
        (state_).last_interrupted_module = last_interrupted_module;         \
        (state_).origin_override = origin_override;                         \
        (state_).diagnostic_owners = diagnostic_owners;                     \
        (state_).current_frame = current_frame;                             \
        (state_).temp_frame = temp_frame;                                   \
        (state_).current_binary_space = current_binary_space;               \
        (state_).current_execution_base = current_execution_base;           \
        (state_).current_canonical_base = current_canonical_base;           \
        (state_).current_const_pool = current_const_pool;                   \
        (state_).current_locals = current_locals;                           \
        (state_).work1 = work1;                                             \
        (state_).current_module = current_module;                           \
        (state_).pending_interrupts = &pending_interrupts;                  \
        (state_).address_map = address_map;                                 \
        (state_).private_r2_handler = private_r2_handler;                   \
        (state_).private_r1_handler = private_r1_handler;                   \
        RXVM_HANDLER_STATE_SNAPSHOT_THREADED(state_);                       \
        RXVM_HANDLER_STATE_SNAPSHOT_PROFILE(state_);                        \
        RXVM_HANDLER_STATE_SNAPSHOT_INSTRUMENTATION(state_);                \
    } while (0)

#define RXVM_HANDLER_STATE_COMMIT(state_)                                   \
    do {                                                                    \
        rc = (state_).rc;                                                   \
        initSeed = (state_).initSeed;                                       \
        hasSeed = (state_).hasSeed;                                         \
        pc = (state_).pc;                                                   \
        next_pc = (state_).next_pc;                                         \
        interrupted_pc = (state_).interrupted_pc;                           \
        mod_index = (state_).mod_index;                                     \
        signal_value = (state_).signal_value;                               \
        interrupt_action_value = (state_).interrupt_action_value;           \
        arguments_array = (state_).arguments_array;                         \
        current_frame = (state_).current_frame;                             \
        temp_frame = (state_).temp_frame;                                   \
        current_binary_space = (state_).current_binary_space;               \
        current_execution_base = (state_).current_execution_base;           \
        current_canonical_base = (state_).current_canonical_base;           \
        current_const_pool = (state_).current_const_pool;                   \
        current_locals = (state_).current_locals;                           \
        work1 = (state_).work1;                                             \
        current_module = (state_).current_module;                           \
        RXVM_HANDLER_STATE_COMMIT_THREADED(state_);                         \
    } while (0)

typedef rxvm_handler_result (*rxvm_handler_function)(rxvm_handler_state *);

static RXVM_HELPER_NOINLINE RXVM_HELPER_COLD rxvm_handler_result
rxvm_invoke_outlined_handler(rxvm_handler_function function,
                             rxvm_handler_state *state) {
    return function(state);
}
#endif

#define context (rxvm_state->context)
#if RXVM_HANDLER_USE_POINTER_FACADE
#define rc (*rxvm_state->rc)
#define initSeed (*rxvm_state->initSeed)
#define hasSeed (*rxvm_state->hasSeed)
#define pc (*rxvm_state->pc)
#define next_pc (*rxvm_state->next_pc)
#define interrupted_pc (*rxvm_state->interrupted_pc)
#define mod_index (*rxvm_state->mod_index)
#define signal_value (*rxvm_state->signal_value)
#define interrupt_action_value (*rxvm_state->interrupt_action_value)
#define arguments_array (*rxvm_state->arguments_array)
#define interrupt_object (rxvm_state->interrupt_object)
#define last_interrupted_address (rxvm_state->last_interrupted_address)
#define last_interrupted_module (rxvm_state->last_interrupted_module)
#define origin_override (rxvm_state->origin_override)
#define diagnostic_owners (rxvm_state->diagnostic_owners)
#define current_frame (*rxvm_state->current_frame)
#define temp_frame (*rxvm_state->temp_frame)
#define current_binary_space (*rxvm_state->current_binary_space)
#define current_execution_base (*rxvm_state->current_execution_base)
#define current_canonical_base (*rxvm_state->current_canonical_base)
#define current_const_pool (*rxvm_state->current_const_pool)
#define current_locals (*rxvm_state->current_locals)
#define work1 (*rxvm_state->work1)
#define current_module (*rxvm_state->current_module)
#ifndef NTHREADED
#define next_inst (*rxvm_state->next_inst)
#endif
#else
#define rc (rxvm_state->rc)
#define initSeed (rxvm_state->initSeed)
#define hasSeed (rxvm_state->hasSeed)
#define pc (rxvm_state->pc)
#define next_pc (rxvm_state->next_pc)
#define interrupted_pc (rxvm_state->interrupted_pc)
#define mod_index (rxvm_state->mod_index)
#define signal_value (rxvm_state->signal_value)
#define interrupt_action_value (rxvm_state->interrupt_action_value)
#define arguments_array (rxvm_state->arguments_array)
#define interrupt_object (rxvm_state->interrupt_object)
#define last_interrupted_address (rxvm_state->last_interrupted_address)
#define last_interrupted_module (rxvm_state->last_interrupted_module)
#define origin_override (rxvm_state->origin_override)
#define diagnostic_owners (rxvm_state->diagnostic_owners)
#define current_frame (rxvm_state->current_frame)
#define temp_frame (rxvm_state->temp_frame)
#define current_binary_space (rxvm_state->current_binary_space)
#define current_execution_base (rxvm_state->current_execution_base)
#define current_canonical_base (rxvm_state->current_canonical_base)
#define current_const_pool (rxvm_state->current_const_pool)
#define current_locals (rxvm_state->current_locals)
#define work1 (rxvm_state->work1)
#define current_module (rxvm_state->current_module)
#ifndef NTHREADED
#define next_inst (rxvm_state->next_inst)
#endif
#endif
#define pending_interrupts (*rxvm_state->pending_interrupts)
#define address_map (rxvm_state->address_map)
#define private_r2_handler (rxvm_state->private_r2_handler)
#define private_r1_handler (rxvm_state->private_r1_handler)
#ifdef CREXX_VM_PROFILING
#define vm_profile (*rxvm_state->profile)
#define vm_sequence (*rxvm_state->sequence)
#endif
#ifdef CREXX_VM_INSTRUMENTATION_TEST
#define vm_instrumentation (*rxvm_state->test_instrumentation)
#endif

/* Handler bodies are passed through RXVM_HANDLER as macro arguments. Keep all
 * build selection outside those arguments: preprocessing directives inside a
 * function-like macro invocation are undefined and MSVC leaves them in the
 * expanded C source. */
#ifdef NUTF8
#define RXVM_UTF8_ONLY(...)
#define RXVM_BYTE_ONLY(...) __VA_ARGS__
#else
#define RXVM_UTF8_ONLY(...) __VA_ARGS__
#define RXVM_BYTE_ONLY(...)
#endif

#if ASCII_FAST_PATH
#define RXVM_ASCII_FAST_ONLY(...) __VA_ARGS__
#else
#define RXVM_ASCII_FAST_ONLY(...)
#endif

#ifdef _WIN32
#define RXVM_WINDOWS_ONLY(...) __VA_ARGS__
#define RXVM_NONWINDOWS_ONLY(...)
#else
#define RXVM_WINDOWS_ONLY(...)
#define RXVM_NONWINDOWS_ONLY(...) __VA_ARGS__
#endif

#if defined(CREXX_PLATFORM_TSO)
#define RXVM_PLATFORM_NAME "tso"
#elif defined(CREXX_PLATFORM_CMS)
#define RXVM_PLATFORM_NAME "cms"
#elif defined(__linux__)
#define RXVM_PLATFORM_NAME "linux"
#elif defined(_WIN32)
#define RXVM_PLATFORM_NAME "windows"
#elif defined(__APPLE__)
#define RXVM_PLATFORM_NAME "macOS"
#else
#define RXVM_PLATFORM_NAME "unknown"
#endif

/* Every ordinary native-call spelling shares this scoped boundary. The C
 * callback has returned before a checked child can be entered. */
#define RXVM_SCOPED_NATIVE_CALL(procedure_, count_, args_, result_, signal_)     \
    do {                                                                        \
        rxvm_invocation_boundary boundary__ = {0};                              \
        rxvm_diagnostic_callout_scope diagnostic_scope__;                       \
        rxvm_invocation *request__;                                            \
        proc_runtime *target__;                                                \
        boundary__.previous = context->active.invocation_boundary;             \
        boundary__.owner_context = context;                                          \
        boundary__.procedure = (procedure_);                                   \
        boundary__.parent = current_frame;                                     \
        boundary__.generation = context->semantic_generation;                  \
        boundary__.origin_module = current_module->module_number;              \
        boundary__.origin_address = (int64_t)VM_CANONICAL_INDEX(pc);              \
        context->active.invocation_boundary = &boundary__;                     \
        diagnostic_callout_enter(&diagnostic_scope__, context, current_frame, \
                (rxinteger)boundary__.origin_module, (rxinteger)boundary__.origin_address, 1); \
        rxvm_call_native_procedure((procedure_), (count_), (args_),             \
                                   (result_), (signal_));                      \
        diagnostic_callout_leave(&diagnostic_scope__);                          \
        context->active.invocation_boundary = boundary__.previous;             \
        request__ = boundary__.request;                                        \
        if (!request__) break;                                                 \
        if ((signal_)->int_value || (signal_)->string_length) {                            \
            rxvm_invoke_fail(request__, (signal_));                             \
            rxvm_invoke_abandon(request__); rxvm_invoke_unpin(request__);        \
            break;                                                              \
        }                                                                       \
        target__ = rxvm_invoke_target(request__);                               \
        if (target__->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT) {       \
            rxvm_checked_entry_failure(context, current_frame, request__,     \
                    RXSIGNAL_INVALID_ARGUMENTS, boundary__.origin_module,     \
                    boundary__.origin_address,                                 \
                    "Program entry cannot be invoked as a child");           \
            SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS,                        \
                           "Program entry cannot be invoked as a child")      \
            DISPATCH;                                                           \
        }                                                                       \
        if (!target__->binarySpace) {                                           \
            rxvm_invocation_boundary *saved__ = context->active.invocation_boundary; \
            context->active.invocation_boundary = NULL;                        \
            diagnostic_callout_enter(&diagnostic_scope__, context, current_frame, \
                    (rxinteger)boundary__.origin_module, (rxinteger)boundary__.origin_address, 1); \
            rxvm_call_native_procedure(target__, (int)rxvm_invoke_count(request__), \
                    rxvm_invoke_arguments(request__), rxvm_invoke_return(request__), (signal_)); \
            diagnostic_callout_leave(&diagnostic_scope__);                      \
            context->active.invocation_boundary = saved__;                     \
            if ((signal_)->int_value || (signal_)->string_length) {                        \
                value event__ = {0};                                            \
                diagnostic_capture(context, current_frame, VM_CANONICAL_INDEX(pc), (signal_)); \
                rxvm_invoke_failure_event_with_diagnostic(&event__, rxvm_rxpa_signal_number((signal_)), \
                        boundary__.origin_module, boundary__.origin_address, (signal_), (signal_)); \
                rxvm_invoke_fail(request__, &event__);                          \
                clear_value(&event__);                                         \
            } else rxvm_invoke_complete(request__, 1);                          \
            rxvm_invoke_abandon(request__); rxvm_invoke_unpin(request__);        \
            break;                                                              \
        }                                                                       \
        if (context->initialized_module_count != context->num_modules) {       \
            value entry_event__ = {0};                                         \
            if (rxvm_checked_initialize(context, current_module, target__, &entry_event__, \
                    boundary__.origin_module, boundary__.origin_address, current_frame)) { \
                value *raw__ = entry_event__.attributes[4];                    \
                unsigned char code__ = (unsigned char)raw__->attributes[0]->int_value; \
                rxvm_invoke_fail(request__, &entry_event__);                    \
                SET_SIGNAL_PAYLOAD(code__, raw__->attributes[4]);               \
                rxvm_signal_diagnostic_copy(&diagnostic_owners[code__], raw__); \
                if (!diagnostic_has_owner(&diagnostic_owners[code__]))         \
                    diagnostic_mark(&diagnostic_owners[code__], &diagnostic_empty_ops); \
                diagnostic_owners[code__].int_value = 1;                       \
                last_interrupted_module[code__] = raw__->attributes[1]->int_value; \
                last_interrupted_address[code__] = raw__->attributes[2]->int_value; \
                origin_override[code__] = 1;                                   \
                clear_value(&entry_event__);                                   \
                rxvm_invoke_abandon(request__); rxvm_invoke_unpin(request__);    \
                DISPATCH;                                                       \
            }                                                                   \
            clear_value(&entry_event__);                                       \
        }                                                                       \
        temp_frame = frame_f(target__, (int)rxvm_invoke_count(request__),       \
                             current_frame, next_pc, rxvm_invoke_return(request__)); \
        if (!temp_frame) {                                                      \
            rxvm_checked_entry_failure(context, current_frame, request__, RXSIGNAL_FAILURE, \
                    boundary__.origin_module, boundary__.origin_address, "Cannot allocate checked invocation frame"); \
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Cannot allocate checked invocation frame") \
            DISPATCH;                                                           \
        }                                                                       \
        temp_frame->invocation = request__;                                    \
        {                                                                       \
            size_t i__, base__ = (size_t)target__->binarySpace->globals + target__->locals + 1; \
            value **arguments__ = rxvm_invoke_arguments(request__);             \
            for (i__ = 0; i__ < rxvm_invoke_count(request__); ++i__)              \
                temp_frame->baselocals[base__ + i__] = temp_frame->locals[base__ + i__] = arguments__[i__]; \
        }                                                                       \
        VM_ACTIVATE_FRAME(temp_frame, RXVM_TRANSITION_CALL);                    \
        VM_SELECT_INDEX(target__->start, RXVM_TRANSITION_CALL);                 \
    } while (0)

#ifdef RXVM_AUTO_JIT
#undef RXVM_JIT_STAGE_SYNC_SIGNAL
#undef RXVM_JIT_STAGE_SYNC_CODE
/* Only admitted helpers use this sink. Defer replacing any previous owner
 * payload, which can invoke provider cleanup, until after the native exit. */
#define RXVM_JIT_STAGE_SYNC_SIGNAL(signal_, message_)                           \
    if (rxvm_state->jit_general_fault) {                                        \
        rxvm_state->jit_general_fault->code = (signal_);                        \
        rxvm_state->jit_general_fault->has_message = 1;                         \
        set_null_string(&rxvm_state->jit_general_fault->payload, (message_));   \
        null_terminate_string_buffer(&rxvm_state->jit_general_fault->payload);  \
        return RXVM_HANDLER_RESULT_INTERRUPT;                                  \
    }
#define RXVM_JIT_STAGE_SYNC_CODE(signal_)                                       \
    if (rxvm_state->jit_general_fault) {                                        \
        rxvm_state->jit_general_fault->code = (signal_);                        \
        return RXVM_HANDLER_RESULT_INTERRUPT;                                  \
    }
#endif

#if defined(RXVM_RESEARCH_JIT_SWITCH) && defined(CREXX_RXVM_JIT_ASYNC_TEST)
/* The generated region observes test events at its next canonical boundary. */
#define RXVM_JIT_HELPER_DISPATCH()                                              \
    if (rxvm_state->jit_general_fault) {                                        \
        pc = next_pc;                                                            \
        return RXVM_HANDLER_RESULT_DISPATCH;                                     \
    }
#else
#define RXVM_JIT_HELPER_DISPATCH()
#endif

#undef DISPATCH
#define DISPATCH                                                               \
    do {                                                                       \
        RXVM_JIT_HELPER_DISPATCH()                                              \
        RXVM_DISPATCH_PREPARE();                                               \
        if (pending_interrupts && !current_frame->is_interrupt)                \
            return RXVM_HANDLER_RESULT_INTERRUPT;                              \
        return RXVM_JIT_OUTLINED_RESULT();                                      \
    } while (0)
#undef VM_RESUME_INTERRUPTED
#define VM_RESUME_INTERRUPTED(signal_)                                         \
    do {                                                                       \
        RXVM_RESUME_INTERRUPTED_PREPARE(signal_);                              \
        return RXVM_HANDLER_RESULT_RESUME;                                     \
    } while (0)
#undef RXVM_HANDLER_FINISH
#define RXVM_HANDLER_FINISH() return RXVM_HANDLER_RESULT_FINISHED
#undef RXVM_HANDLER_INTERRUPT_TABLE_OOM
#define RXVM_HANDLER_INTERRUPT_TABLE_OOM()                                    \
    return RXVM_HANDLER_RESULT_INTERRUPT_TABLE_OOM
#define RXVM_HANDLER(name_, ...)                                               \
    static RXVM_HELPER_NOINLINE rxvm_handler_result                            \
            rxvm_handler_##name_(rxvm_handler_state *rxvm_state) {             \
        RXVM_JIT_HANDLER_LOCAL()                                               \
        __VA_ARGS__                                                            \
    }
#define RXVM_PRIVATE_HANDLER(name_, dispatch_opcode_, profile_opcode_, ...)     \
    RXVM_HANDLER(name_, __VA_ARGS__)

#ifdef RXVM_RESEARCH_JIT_SWITCH
#ifndef CREXX_RXVM_JIT_NO_BACKEDGE
#undef RXVM_CONTROL_FLOW_SAFEPOINT
#define RXVM_CONTROL_FLOW_SAFEPOINT(target_, reason_)                         \
    RXVM_JIT_SELECT_BACKEDGE(rxvm_state->jit_auto, rxvm_state->jit_backedge, target_, reason_)
#endif
#undef RXVM_METHOD_ENTRY_SAFEPOINT
#define RXVM_METHOD_ENTRY_SAFEPOINT()                                        \
    RXVM_JIT_SELECT_METHOD_ENTRY(rxvm_state->jit_method_entry)
#undef RXVM_CALL1_HANDOFF_SAFEPOINT
#define RXVM_CALL1_HANDOFF_SAFEPOINT() RXVM_JIT_TRY_CALL1_HANDOFF(rxvm_state->jit_call_handoff)
#undef RXVM_CALLER_LOOP_SAFEPOINT
#define RXVM_CALLER_LOOP_SAFEPOINT() RXVM_JIT_TRY_CALLER_LOOP(rxvm_state->jit_caller_loop)
#undef RXVM_AUTO_CALL_ENTRY
#define RXVM_AUTO_CALL_ENTRY(...) RXVM_JIT_AUTO_TRY_CALL(rxvm_state->jit_auto, __VA_ARGS__)
#undef RXVM_AUTO_SUBCALL_RETURN_CHECK
#define RXVM_AUTO_SUBCALL_RETURN_CHECK() do { if (__builtin_expect(!current_frame->locals, 0)) { rxvm_reaper_defer_retirements(context, 1u); RXVM_HANDLER_FINISH(); } } while (0)
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
#undef RXVM_NATIVE_CALL_ENTRY
#define RXVM_NATIVE_CALL_ENTRY(...) RXVM_JIT_NATIVE_CALL(rxvm_state->jit_auto, rxvm_state->jit_native_call_entry, __VA_ARGS__)
#endif
#elif defined(RXVM_AUTO_JIT)
#undef RXVM_CONTROL_FLOW_SAFEPOINT
#define RXVM_CONTROL_FLOW_SAFEPOINT(target_, reason_)                         \
    RXVM_JIT_AUTO_SELECT_BACKEDGE(rxvm_state->jit_auto, target_, reason_)
#undef RXVM_AUTO_CALL_ENTRY
#define RXVM_AUTO_CALL_ENTRY(...) RXVM_JIT_AUTO_TRY_CALL(rxvm_state->jit_auto, __VA_ARGS__)
#undef RXVM_NATIVE_CALL_ENTRY
#define RXVM_NATIVE_CALL_ENTRY(...) RXVM_JIT_AUTO_TRY_CALL(rxvm_state->jit_auto, __VA_ARGS__)
#undef RXVM_AUTO_SUBCALL_RETURN_CHECK
#define RXVM_AUTO_SUBCALL_RETURN_CHECK() do { if (__builtin_expect(!current_frame->locals, 0)) { rxvm_reaper_defer_retirements(context, 1u); RXVM_HANDLER_FINISH(); } } while (0)
#endif

#include "rxvmhandlers_core.inc"
#include "rxvmhandlers_control.inc"
#include "rxvmhandlers_numeric.inc"
#include "rxvmhandlers_string.inc"
#include "rxvmhandlers_system.inc"
#include "rxvmhandlers_channel.inc"

#if defined(RXVM_RESEARCH_JIT_SWITCH) || defined(RXVM_AUTO_JIT)
#undef RXVM_CONTROL_FLOW_SAFEPOINT
#define RXVM_CONTROL_FLOW_SAFEPOINT(target_, reason_)                         \
    do {                                                                      \
        (void)(target_);                                                       \
        (void)(reason_);                                                       \
    } while (0)
#undef RXVM_METHOD_ENTRY_SAFEPOINT
#define RXVM_METHOD_ENTRY_SAFEPOINT() ((void)0)
#undef RXVM_CALL1_HANDOFF_SAFEPOINT
#define RXVM_CALL1_HANDOFF_SAFEPOINT() ((void)0)
#undef RXVM_CALLER_LOOP_SAFEPOINT
#define RXVM_CALLER_LOOP_SAFEPOINT() ((void)0)
#undef RXVM_NATIVE_CALL_ENTRY
#define RXVM_NATIVE_CALL_ENTRY(...) ((void)0)
#undef RXVM_AUTO_CALL_ENTRY
#define RXVM_AUTO_CALL_ENTRY(...) ((void)0)
#undef RXVM_AUTO_SUBCALL_RETURN_CHECK
#define RXVM_AUTO_SUBCALL_RETURN_CHECK() ((void)0)
#endif

#undef RXVM_PRIVATE_HANDLER
#undef RXVM_HANDLER
#undef RXVM_JIT_HELPER_DISPATCH
#ifdef RXVM_AUTO_JIT
#undef RXVM_JIT_STAGE_SYNC_SIGNAL
#undef RXVM_JIT_STAGE_SYNC_CODE
#define RXVM_JIT_STAGE_SYNC_SIGNAL(signal_, message_)
#define RXVM_JIT_STAGE_SYNC_CODE(signal_)
#endif

#if !RXVM_HANDLER_USE_POINTER_FACADE
#define RXVM_HANDLER_FUNCTION_INLINE(name_) 0
#define RXVM_HANDLER_FUNCTION_OUTLINE(name_) rxvm_handler_ ## name_
#define RXVM_HANDLER_FUNCTION_SELECT_INNER(policy_) \
    RXVM_HANDLER_FUNCTION_ ## policy_
#define RXVM_HANDLER_FUNCTION_SELECT(policy_) \
    RXVM_HANDLER_FUNCTION_SELECT_INNER(policy_)
#define RXVM_HANDLER_FUNCTION(name_) \
    RXVM_HANDLER_FUNCTION_SELECT(RXVM_HANDLER_POLICY(name_))(name_)

static rxvm_handler_function const
rxvm_outlined_handler_functions[RXVM_PRIVATE_R1_RELINK_REG_REG + 1] = {
#define RXVM_HANDLER(name_, ...) \
    [OP_ ## name_] = RXVM_HANDLER_FUNCTION(name_),
#define RXVM_PRIVATE_HANDLER(name_, dispatch_opcode_, profile_opcode_, ...) \
    [dispatch_opcode_] = RXVM_HANDLER_FUNCTION(name_),
#include "rxvmhandlers_core.inc"
#include "rxvmhandlers_control.inc"
#include "rxvmhandlers_numeric.inc"
#include "rxvmhandlers_string.inc"
#include "rxvmhandlers_system.inc"
#include "rxvmhandlers_channel.inc"
#undef RXVM_PRIVATE_HANDLER
#undef RXVM_HANDLER
};

#ifdef CREXX_VM_PROFILING
static const unsigned char
rxvm_handler_inline_placements[RXVM_PRIVATE_R1_RELINK_REG_REG + 1] = {
#define RXVM_HANDLER(name_, ...) \
    [OP_ ## name_] = RXVM_HANDLER_IS_INLINE(name_),
#define RXVM_PRIVATE_HANDLER(name_, dispatch_opcode_, profile_opcode_, ...) \
    [dispatch_opcode_] = RXVM_HANDLER_IS_INLINE(name_),
#include "rxvmhandlers_core.inc"
#include "rxvmhandlers_control.inc"
#include "rxvmhandlers_numeric.inc"
#include "rxvmhandlers_string.inc"
#include "rxvmhandlers_system.inc"
#include "rxvmhandlers_channel.inc"
#undef RXVM_PRIVATE_HANDLER
#undef RXVM_HANDLER
};
#define RXVM_HANDLER_EFFECTIVE_INLINE(dispatch_opcode_)                       \
    ((dispatch_opcode_) <                                                    \
                    sizeof(rxvm_handler_inline_placements) /                  \
                    sizeof(rxvm_handler_inline_placements[0])                 \
            ? rxvm_handler_inline_placements[(dispatch_opcode_)]             \
            : RXVM_HANDLER_IS_INLINE(IUNKNOWN))
#else
#define RXVM_HANDLER_EFFECTIVE_INLINE(dispatch_opcode_) 0
#endif

#undef RXVM_HANDLER_FUNCTION
#undef RXVM_HANDLER_FUNCTION_SELECT
#undef RXVM_HANDLER_FUNCTION_SELECT_INNER
#undef RXVM_HANDLER_FUNCTION_OUTLINE
#undef RXVM_HANDLER_FUNCTION_INLINE
#endif

#undef RXVM_HANDLER_INTERRUPT_TABLE_OOM
#define RXVM_HANDLER_INTERRUPT_TABLE_OOM() goto interrupt_table_oom
#undef RXVM_HANDLER_FINISH
#define RXVM_HANDLER_FINISH() goto interprt_finished
#undef VM_RESUME_INTERRUPTED
#define VM_RESUME_INTERRUPTED(signal_) RXVM_OWNER_RESUME_INTERRUPTED(signal_)
#undef DISPATCH
#define DISPATCH RXVM_OWNER_DISPATCH()

#ifdef CREXX_VM_INSTRUMENTATION_TEST
#undef vm_instrumentation
#endif
#ifdef CREXX_VM_PROFILING
#undef vm_sequence
#undef vm_profile
#endif
#ifndef NTHREADED
#undef next_inst
#endif
#undef pending_interrupts
#undef private_r1_handler
#undef private_r2_handler
#undef address_map
#undef current_module
#undef work1
#undef current_locals
#undef current_const_pool
#undef current_canonical_base
#undef current_execution_base
#undef current_binary_space
#undef temp_frame
#undef current_frame
#undef last_interrupted_module
#undef last_interrupted_address
#undef origin_override
#undef diagnostic_owners
#undef interrupt_object
#undef arguments_array
#undef interrupt_action_value
#undef signal_value
#undef mod_index
#undef interrupted_pc
#undef next_pc
#undef pc
#undef hasSeed
#undef initSeed
#undef rc
#undef context

RX_INLINE sig_atomic_t rxvm_compatibility_pending_load(
        volatile sig_atomic_t *pending) {
#if defined(CREXX_VM_SINGLE_THREADED)
    return *pending;
#elif defined(_WIN32) && defined(_MSC_VER)
    typedef char rxvm_compatibility_pending_must_match_long[
            sizeof(sig_atomic_t) == sizeof(LONG) ? 1 : -1];
    (void)sizeof(rxvm_compatibility_pending_must_match_long);
    return (sig_atomic_t)ReadAcquire((LONG const volatile *)pending);
#elif defined(__GNUC__) || defined(__clang__)
    return __atomic_load_n(pending, __ATOMIC_ACQUIRE);
#else
    return *pending;
#endif
}

#ifdef RXVM_RESEARCH_JIT_SWITCH
RX_INLINE int rxvm_jit_owned_decimal_provider(const rxvm_context *vm,
        const stack_frame *frame) {
    /* Dynamic providers can have effects beyond the VM's decimal operations. */
    const rxvmplugin_instance *decimal = &vm->plugin_instances.entries[RXVM_PLUGIN_DECIMAL];
    return frame->decimal && decimal->plugin == &frame->decimal->base &&
           decimal->descriptor && !decimal->descriptor->library &&
           decimal->descriptor->decimal_sync_contract == RXVM_DECIMAL_SYNC_CONTRACT_V1 &&
           strcmp(decimal->descriptor->name, "decnumber") == 0 &&
           frame->decimal->base.version &&
           strcmp(frame->decimal->base.version, "Plugin:0.1 Library:3.64") == 0;
}

typedef struct {
    volatile sig_atomic_t *pending;
} rxvm_jit_poll_state;

static int rxvm_jit_poll_pending(void *opaque, size_t canonical_pc) {
    const rxvm_jit_poll_state *poll = opaque;
    (void)canonical_pc;
    RXVM_JIT_ASYNC_OPCODE_POLL(poll->pending, canonical_pc, 1)
    return rxvm_compatibility_pending_load(poll->pending) != 0;
}

static value *rxvm_jit_locate_owned_integer(const stack_frame *frame,
                                            size_t index) {
    value *iv;

    if (index >= (size_t)rxvm_owned_local_count(frame->procedure) ||
        index >= frame->number_locals) {
        return NULL;
    }
    iv = frame->locals[index];
    if (!iv || iv != frame->baselocals[index] || iv->reference_identity ||
        iv->reference_payload || rxvm_value_native_ops(iv)) {
        return NULL;
    }
    return iv;
}

/* Borrow the live attribute table only for this entry. The native poll reads
 * the pending word and cannot run a handler or mutate the observed array. */
static value *rxvm_jit_prepare_attribute_prefix(const stack_frame *frame,
        const rxvm_jit_region *region, rxvm_jit_state *state) {
    value *condition = rxvm_jit_locate_owned_integer(frame,
                                                    region->condition_reg);
    if (!condition || region->condition_reg == region->destination_reg ||
        region->iv_reg >= frame->number_locals ||
        region->bound_reg >= frame->number_locals ||
        region->object_reg >= frame->number_locals ||
        region->destination_reg >= frame->number_locals) {
        return NULL;
    }

    value *index = frame->locals[region->iv_reg];
    value *bound = frame->locals[region->bound_reg];
    value *object = frame->locals[region->object_reg];
    /* IGT runs before MINLINKATTR1 and must not invalidate a snapshot. */
    if (!index || !bound || !object || condition == index || condition == bound ||
        condition == object) {
        return NULL;
    }
#if SIZE_MAX > INT64_MAX
    if (object->num_attributes > (size_t)INT64_MAX) return NULL;
#endif
    state->iv = index->int_value;
    state->bound = bound->int_value;
    state->attribute_count = (int64_t)object->num_attributes;
    state->attributes = object->attributes;
    return condition;
}

static int rxvm_jit_valid_attribute_exit(const rxvm_jit_region *region,
        uint32_t outcome, const rxvm_jit_state *state) {
    if (state->iterations || (state->condition != 0 && state->condition != 1) ||
        (state->completed == 3) != (state->selected != NULL)) {
        return 0;
    }

    size_t exit_pc = state->exit_pc;
    switch (outcome) {
        case RXVM_JIT_EXIT_RESUME:
            if (exit_pc == region->taken_pc) {
                return state->completed == 2 && state->condition == 1;
            }
            return exit_pc == region->exit_pc && state->completed == 3 &&
                   state->condition == 0;
        case RXVM_JIT_EXIT_INTERRUPT:
            if (exit_pc == region->header_pc) return state->completed == 0;
            if (exit_pc == region->branch_pc) return state->completed == 1;
            /* fall through */
        case RXVM_JIT_EXIT_GUARD:
            if (exit_pc == region->header_pc) return state->completed == 0;
            return exit_pc == region->attribute_pc && state->completed == 2 &&
                   state->condition == 0;
        default:
            return 0;
    }
}

static int rxvm_jit_valid_exit(const rxvm_jit_region *region, uint32_t outcome,
                              size_t exit_pc) {
    switch (outcome) {
        case RXVM_JIT_EXIT_RESUME:
            return exit_pc == region->exit_pc;
        case RXVM_JIT_EXIT_INTERRUPT:
            return exit_pc == region->header_pc || exit_pc == region->branch_pc ||
                   exit_pc == region->signal_pc || exit_pc == region->latch_pc;
        case RXVM_JIT_EXIT_SIGNAL:
            return exit_pc == region->signal_pc;
        case RXVM_JIT_EXIT_GUARD:
            return exit_pc == region->header_pc;
        default:
            return 0;
    }
}

/* The validated trace can change local bindings and write existing integer
 * fields. It cannot replace the receiver or resize its attribute table. */
static int rxvm_jit_prepare_method(const stack_frame *frame,
        const rxvm_jit_method *method, rxvm_jit_state *state,
        const volatile sig_atomic_t *pending) {
    if (!method || !method->count ||
        method->count > sizeof(method->ops) / sizeof(method->ops[0]) ||
        method->max_reg >= frame->number_locals ||
        method->receiver_reg >= frame->number_locals ||
        !frame->locals || !frame->baselocals) {
        return 0;
    }

    value *receiver = frame->locals[method->receiver_reg];
    if (!receiver || value_is_uninitialized_object(receiver) ||
        !receiver->attributes || method->max_attr > receiver->num_attributes) {
        return 0;
    }
#if SIZE_MAX > INT64_MAX
    if (receiver->num_attributes > (size_t)INT64_MAX) return 0;
#endif
    state->locals = frame->locals;
    state->base_locals = frame->baselocals;
    state->attributes = receiver->attributes;
    state->attribute_count = (int64_t)receiver->num_attributes;
    state->pending = pending;
    return 1;
}

static int rxvm_jit_valid_method_exit(const rxvm_jit_region *region,
        uint32_t outcome, const rxvm_jit_state *state) {
    const rxvm_jit_method *method = region->method;
    size_t completed = state->completed;

    switch (outcome) {
        case RXVM_JIT_EXIT_RESUME:
            if (completed > method->count) {
                return method->side_count == completed - method->count &&
                       state->exit_pc == method->side_resume_pc;
            }
            if (completed == method->count && state->exit_pc == region->exit_pc) {
                return 1;
            }
            return completed && method->ops[completed - 1].opcode == RXVM_JIT_M_BRFALSE &&
                   state->exit_pc == method->ops[completed - 1].c;
        case RXVM_JIT_EXIT_GUARD:
        case RXVM_JIT_EXIT_INTERRUPT: {
            if (completed < method->count) {
                return state->exit_pc == method->ops[completed].pc;
            }
            size_t side_completed = completed - method->count;
            return side_completed < method->side_count &&
                   side_completed < sizeof(method->side_ops) / sizeof(method->side_ops[0]) &&
                   state->exit_pc == method->side_ops[side_completed].pc;
        }
        default:
            return 0;
    }
}

static int rxvm_jit_current_call_boundary(const rxvm_jit_call_boundary *boundary,
                                          const rxvm_context *vm) {
    return boundary->sites && boundary->generation == vm->semantic_generation &&
           boundary->module_count == vm->num_modules && !vm->link_dirty;
}

static RXVM_HELPER_NOINLINE bin_code *rxvm_jit_call1_handoff(
        rxvm_jit_call_boundary *boundary, rxvm_context *vm, stack_frame *frame,
        bin_code *image, bin_code *entry, volatile sig_atomic_t *pending) {
    if (!rxvm_jit_current_call_boundary(boundary, vm)) return entry;

    const proc_runtime *procedure = frame->procedure;
    const size_t start = procedure->start;
    if (start >= procedure->binarySpace->inst_size ||
        procedure->binarySpace->inst_size - start <= 6 ||
        entry != image + start) {
        return entry;
    }
    const size_t body = start + 6;
    const rxvm_jit_site *site = rxvm_jit_method_find_cached_call(
            boundary->sites, frame->return_pc, procedure, body);
    if (!site) return entry;

    const rxvm_jit_method *method = site->region.method;
    if (!method || method->receiver_reg >= frame->number_locals) return entry;
    const value *receiver = frame->locals[method->receiver_reg];
    if (!receiver || value_is_uninitialized_object(receiver)) return entry;

    /* The cache proved both canonical prologue opcodes. If NUMSCI would
     * reject its operands, let the ordinary handler raise its diagnostic. */
    bin_code *numeric = image + start + 2;
    rxinteger digits = numeric[1].iconst;
    rxinteger casetype = numeric[2].iconst;
    rxinteger standard = numeric[3].iconst;
    if (digits < 5 || casetype < 1 || casetype > 2 ||
        standard < 1 || standard > 2) {
        return entry;
    }

    RXVM_JIT_ASYNC_OPCODE_POLL(pending, start, 0)
    if (*pending) return entry;
    /* The successful receiver check leaves its value and binding alone. */
    RXVM_JIT_ASYNC_OPCODE_POLL(pending, start + 2, 0)
    if (*pending) return numeric;
    RXVM_APPLY_SCIENTIFIC_CONTEXT(frame, digits, casetype, standard)

    boundary->method = site;
    boundary->request->image = image;
    boundary->request->frame = frame;
    boundary->request->target = image + body;
    return image + body;
}

static RXVM_HELPER_NOINLINE bin_code *rxvm_jit_run_caller_loop(
        rxvm_jit_call_boundary *boundary, rxvm_context *vm, const stack_frame *frame,
        const module *mod, bin_code *image, bin_code *entry,
        volatile sig_atomic_t *pending) {
    if (!rxvm_jit_current_call_boundary(boundary, vm)) return entry;

    const rxvm_jit_site *site = boundary->caller;
    if (!site || frame->procedure != boundary->caller_procedure ||
        entry != boundary->caller_return || image != boundary->caller_image) {
        uintptr_t selected = (uintptr_t)entry;
        uintptr_t base = (uintptr_t)image;
        if (selected < base) return entry;
        uintptr_t offset = selected - base;
        if (offset % sizeof(*image) || offset / sizeof(*image) >= mod->segment.inst_size)
            return entry;
        site = rxvm_jit_caller_visit(boundary->sites, mod, frame->procedure,
                                     offset / sizeof(*image));
        if (!site) return entry;
        /* Profiling keeps counting every visit through the owning site table. */
        if (!boundary->profile_enabled) {
            boundary->caller_procedure = frame->procedure;
            boundary->caller_image = image;
            boundary->caller_return = entry;
            boundary->caller = site;
        }
    }
    if (*pending) return entry;

    const rxvm_jit_region *region = &site->region;
    if (region->kind != RXVM_JIT_CALLER_LOOP || !region->caller ||
        region->caller->max_reg >= frame->number_locals || !frame->locals) {
        if (boundary->profile_enabled) rxvm_jit_site_guard(site);
        return entry;
    }

    /* The caller entry reads only these inputs. Every generated exit writes
     * exit_pc, completed and iterations before returning to the VM. */
    rxvm_jit_state state;
    state.locals = frame->locals;
    state.pending = pending;
    rxvm_jit_poll_state poll = { pending };
    uint32_t outcome = site->program.entry(&state, rxvm_jit_poll_pending, &poll);
    if (state.exit_pc >= mod->segment.inst_size ||
        !rxvm_jit_valid_caller_exit(region, outcome, &state)) {
        if (boundary->profile_enabled)
            rxvm_jit_site_record(site, RXVM_JIT_EXIT_GUARD, NULL);
        fprintf(stderr, "PANIC - Invalid native RXVM caller continuation\n");
        return NULL;
    }
    if (boundary->profile_enabled) rxvm_jit_site_record(site, outcome, &state);
    return image + state.exit_pc;
}

typedef struct {
    rxvm_context *vm;
    stack_frame *caller;
    stack_frame *callee;
    stack_frame *abs;
    const rxvm_jit_region *region;
    int in_callee;
    int reference_oom;
} rxvm_jit_fused_run;

/* The loop may release ordinary buffers and reference retains. Native
 * payload callbacks, including callbacks on owned children, stay in the VM. */
static int rxvm_jit_fused_can_discard(const value *v) {
    return v && !v->native_payload_ops && !v->attributes && !v->unlinked_attributes &&
           !v->attribute_buffers;
}

/* A recycled register may have backing storage even when its logical value
 * is empty or scalar. The full VM operation still owns those buffers. */
static int rxvm_jit_fused_has_buffers(const value *v) {
    return v->string_value || v->decimal_value || v->binary_value;
}

static int rxvm_jit_fused_make_reference(rxvm_jit_fused_run *run, rxvm_jit_state *state) {
    const rxvm_jit_region *region = run->region;
    stack_frame *caller = run->caller;
    value *root = caller->locals[region->object_reg];
    value *target = caller->locals[region->destination_reg];
    value *destination = caller->locals[region->fused->mkref_reg];
    rxinteger index;
    if (!root || !target || root != caller->baselocals[region->object_reg] ||
        !rxinteger_checked_add(caller->locals[region->iv_reg]->int_value, region->offset, &index) ||
        index < 1 || (size_t)index > root->num_attributes ||
        !root->attributes || !root->unlinked_attributes ||
        root->attributes[index - 1] != target || root->unlinked_attributes[index - 1] != target ||
        !rxvm_jit_fused_can_discard(destination) ||
        (region->fused->header_poll && !target->reference_identity)) return 0;

    rxvm_reference_cell *cell = target->reference_identity;
    if (region->fused->fast_mkref && destination != target &&
        !rxvm_jit_fused_has_buffers(destination) &&
        rxvm_reference_cell_target(cell) == target) {
        rxvm_reference_cell_retarget(cell, RXVM_REF_ATTRIBUTE, target, NULL,
                                     region->destination_reg, NULL);
        /* A destination with no backing storage can be reset in place. Keep
         * existing references to its storage and keep the outgoing retain
         * when the old reference already selects this cell. */
        rxvm_reference_cell *identity = destination->reference_identity;
        if (destination->reference_payload != cell) {
            rxvm_reference_value_release_payload(destination);
            rxvm_reference_cell_retain(cell);
        }
        value_init(destination);
        destination->reference_identity = identity;
        destination->reference_payload = cell;
        caller->reference_lifetime_flags |= RXVM_FRAME_REFERENCE_DIRTY;
        if (region->fused->profile_fast_paths) ++state->fused_fast_mkref;
        return 1;
    }

    cell = rxvm_reference_identity_for_context(
            &run->vm->references, target, RXVM_REF_ATTRIBUTE, NULL,
            region->destination_reg, NULL);
    if (!cell) {
        run->reference_oom = 1;
        return 0;
    }
    rxvm_bind_reference_cell(caller, destination, cell, 1);
    return 1;
}

static int rxvm_jit_fused_copy_scalar(value *destination, value *source) {
    if (source == destination || !rxvm_jit_fused_can_discard(source) ||
        rxvm_jit_fused_has_buffers(source) || rxvm_jit_fused_has_buffers(destination) ||
        source->string_length || source->binary_length || source->num_attributes ||
        source->reference_identity || source->reference_payload ||
        destination->reference_identity || destination->reference_payload)
        return 0;

    /* RET assigns the value. Both cells keep their existing storage. */
    destination->status = source->status;
    destination->int_value = source->int_value;
    destination->float_value = source->float_value;
    destination->object_type = source->object_type;
    destination->string_length = 0;
    string_cache_reset(destination);
#ifndef NUTF8
    destination->string_chars = 0;
#endif
    destination->binary_length = 0;
    destination->native_payload_flags = 0;
    return 1;
}

static int rxvm_jit_fused_can_return(const stack_frame *frame, const value *source) {
    /* A reference-bearing frame must retire through the ordinary RET. The
     * fused loop retains its borrowed frame for the next iteration. */
    return !(frame->reference_lifetime_flags & RXVM_FRAME_REFERENCE_DIRTY) &&
           rxvm_jit_fused_can_discard(source) &&
           rxvm_jit_fused_can_discard(frame->return_reg) &&
           !source->reference_identity && !source->reference_payload && !source->num_attributes;
}

/* A signal diagnostic can invalidate the thread's no-finalizer shortcut.
 * A borrowed frame can still skip retirement scanning if its owned backing
 * has neither provider descriptors nor attribute storage and its compiled
 * operations cannot install provider descriptors. Callers check a0 separately. */
static int rxvm_jit_can_borrow_frame_payloads(const stack_frame *frame) {
    if (!rxvm_native_payload_scan_required()) return 1;
    const size_t owned = (size_t)rxvm_owned_local_count(frame->procedure);
    for (size_t i = 0; i < owned; ++i) {
        if (!rxvm_jit_fused_can_discard(frame->baselocals[i])) return 0;
    }
    return 1;
}

RX_INLINE stack_frame *rxvm_jit_fused_borrow_frame(proc_runtime *procedure, stack_frame *parent,
        size_t argument_reg, bin_code *return_pc, rxvm_jit_fused_guard_reason *reason) {
    stack_frame *spare = *procedure->frame_free_list;
    *reason = RXVM_JIT_FUSED_NO_RECYCLED_FRAME;
    if (!spare || spare->nominal_number_locals <= argument_reg) return NULL;
    value *arg_count = spare->baselocals[argument_reg - 1];
    *reason = RXVM_JIT_FUSED_ARGUMENT_LIFETIME;
    if (!rxvm_jit_fused_can_discard(arg_count) || arg_count->reference_payload ||
        arg_count->reference_identity) return NULL;

    /* The canonical CALL owns allocation and its failure if the recycler has
     * no available frame. A borrowed frame can stay inactive across trips. */
    *reason = RXVM_JIT_FUSED_FRAME_LAYOUT;
    if (!rxvm_jit_can_borrow_frame_payloads(spare)) return NULL;
    return frame_f_prepare(procedure, 1, parent, return_pc, NULL, 0);
}

static int rxvm_jit_sweep_call_abs(rxvm_jit_fused_run *run, rxvm_jit_state *state, size_t pc) {
    const rxvm_jit_fused_sweep *sweep = run->region->fused->sweep;
    stack_frame *bounce = run->callee;
    if (!sweep || run->in_callee != 1) return 0;

    bin_code *call = bounce->procedure->binarySpace->module->execution_image + pc;
    size_t count = call[3].index, source = call[4].index, window = call[5].index;
    if (!bounce->locals[count] || bounce->locals[count]->int_value != 1 ||
        !bounce->locals[source]) return 0;
    if (!run->abs) {
        rxvm_jit_fused_guard_reason reason;
        run->abs = rxvm_jit_fused_borrow_frame((proc_runtime *)sweep->abs_procedure,
                bounce, sweep->abs_argument_reg, call + 6, &reason);
        if (!run->abs) return 0;
        state->fused_abs_locals = run->abs->locals;
        state->fused_abs_base_locals = run->abs->baselocals;
    }

    /* SWAPCALL takes both the result and borrowed argument after the swap.
     * Preserve the identity permutation for handler-requested call unwinds. */
    stack_frame *abs = run->abs;
    rxvm_jit_swap_frame_slots(bounce, source, window);
    abs->return_pc = call + 6;
    abs->return_reg = bounce->locals[call[1].index];
    abs->caller_arg_base = (uint32_t)window;
    abs->num_context = bounce->num_context;
    abs->locals[sweep->abs_argument_reg] = abs->baselocals[sweep->abs_argument_reg] =
            bounce->locals[window];
    run->in_callee = 2;
    return 1;
}

static int rxvm_jit_sweep_return_abs(rxvm_jit_fused_run *run, size_t pc) {
    stack_frame *abs = run->abs;
    if (run->in_callee != 2) return 0;
    size_t reg = abs->procedure->binarySpace->binary[pc + 1].index;
    value *source = abs->locals[reg];
    value *destination = abs->return_reg;
    if (!rxvm_jit_fused_can_return(abs, source)) return 0;

    if (!run->region->fused->fast_ret || !rxvm_jit_fused_copy_scalar(destination, source))
        copy_value(destination, source);
    run->in_callee = 1;
    return 1;
}

static void rxvm_jit_sweep_record_ball(rxvm_jit_state *state, rxinteger result) {
    uint64_t arms = 0;
    for (size_t i = 0; i < RXVM_JIT_SWEEP_ARMS; ++i) arms += state->fused_sweep_collisions[i];
    if (result) ++state->fused_sweep_collided_balls;
    if (arms - state->fused_sweep_finished_collision_arms > 1) ++state->fused_sweep_corner_balls;
    state->fused_sweep_finished_collision_arms = arms;
}

static int rxvm_jit_fused_step_vm(void *opaque, rxvm_jit_state *state,
                                 uint32_t step, size_t pc) {
    rxvm_jit_fused_run *run = opaque;
    stack_frame *caller = run->caller;
    stack_frame *callee = run->callee;
    const rxvm_jit_region *region = run->region;
    const rxvm_jit_fused *fused = region->fused;
    const size_t recv_reg = region->method->receiver_reg;
    switch (step) {
    case RXVM_JIT_FUSED_MKREF:
        return !run->in_callee && pc == region->exit_pc && rxvm_jit_fused_make_reference(run, state);
    case RXVM_JIT_FUSED_LINKREF: {
        if (run->in_callee || pc != fused->linkref_pc) return 0;
        value *target = rxvm_reference_cell_target(
                rxvm_reference_payload_cell(caller->locals[fused->mkref_reg]));
        if (!target) return 0;
        caller->locals[fused->argument_reg] = target;
        return 1;
    }
    case RXVM_JIT_FUSED_CALL:
        if (run->in_callee || pc != region->caller->call_pc) return 0;
        memcpy(callee->locals, callee->baselocals, fused->callee_locals * sizeof(*callee->locals));
        callee->locals[recv_reg] = callee->baselocals[recv_reg] = caller->locals[fused->argument_reg];
        callee->return_reg = caller->locals[region->caller->result_reg];
        callee->num_context = caller->num_context;
        state->fused_attributes = NULL;
        run->in_callee = 1;
        return 1;
    case RXVM_JIT_FUSED_ASSERT: {
        if (run->in_callee != 1 || pc != fused->callee_entry_pc) return 0;
        value *receiver = callee->locals[recv_reg];
        if (!receiver || value_is_uninitialized_object(receiver) || !receiver->attributes ||
            receiver->num_attributes < region->method->max_attr) return 0;
        state->fused_attributes = receiver->attributes;
        return 1;
    }
    case RXVM_JIT_FUSED_NUMSCI: {
        if (!run->in_callee) return 0;
        stack_frame *active = run->in_callee == 2 ? run->abs : callee;
        size_t numeric_pc = run->in_callee == 2 ? fused->sweep->abs_entry_pc :
                                                fused->callee_numeric_pc;
        if (pc != numeric_pc) return 0;
        const bin_code *numeric = active->procedure->binarySpace->binary + pc;
        rxinteger digits = numeric[1].iconst;
        rxinteger casetype = numeric[2].iconst;
        rxinteger standard = numeric[3].iconst;
        if (digits < 5 || casetype < 1 || casetype > 2 || standard < 1 || standard > 2)
            return 0;
        RXVM_SET_SCIENTIFIC_CONTEXT(active, digits, casetype, standard)
        return 1;
    }
    case RXVM_JIT_FUSED_RET: {
        if (run->in_callee != 1 || pc != fused->callee_ret_pc) return 0;
        value *source = callee->locals[fused->callee_return_reg];
        value *destination = callee->return_reg;
        if (source != callee->baselocals[fused->callee_return_reg] ||
            !rxvm_jit_fused_can_return(callee, source)) return 0;
        if (fused->sweep && fused->profile_fast_paths)
            rxvm_jit_sweep_record_ball(state, source->int_value);
        if (fused->fast_ret && rxvm_jit_fused_copy_scalar(destination, source)) {
            if (fused->profile_fast_paths) ++state->fused_fast_ret;
        } else {
            copy_value(destination, source);
        }
        run->in_callee = 0;
        return 1;
    }
    case RXVM_JIT_FUSED_SWEEP_CALL:
        return rxvm_jit_sweep_call_abs(run, state, pc);
    case RXVM_JIT_FUSED_SWEEP_SWAP: {
        if (!fused->sweep || run->in_callee != 1) return 0;
        const bin_code *swap = callee->procedure->binarySpace->binary + pc;
        rxvm_jit_swap_frame_slots(callee, swap[1].index, swap[2].index);
        return 1;
    }
    case RXVM_JIT_FUSED_SWEEP_RET:
        return rxvm_jit_sweep_return_abs(run, pc);
    default:
        return 0;
    }
}

static stack_frame *rxvm_jit_fused_reserve(rxvm_context *vm, stack_frame *caller,
        const rxvm_jit_region *region, bin_code *image, rxvm_jit_fused_guard_reason *reason) {
    *reason = RXVM_JIT_FUSED_FRAME_LAYOUT;
#ifdef SAFE_RECYCLED_STACKFRAMES
    return NULL;
#endif
    const rxvm_jit_fused *fused = region->fused;
    if (!fused || !region->caller || !region->method ||
        region->caller->max_reg >= caller->number_locals || !caller->locals || !caller->baselocals ||
        region->object_reg >= (size_t)rxvm_owned_local_count(caller->procedure))
        return NULL;
    *reason = RXVM_JIT_FUSED_MODULE_INITIALIZATION;
    if (vm->initialized_module_count != vm->num_modules) return NULL;
    *reason = RXVM_JIT_FUSED_CALLEE_CHANGED;
    if (image[region->caller->call_pc + 2].handler != fused->callee) return NULL;

    /* The verified static decNumber provider's sync only caches its current
     * digits, clamp and rounding. No native operation in the fused region
     * uses it. The caller keeps that cache until a real child is activated. */
    *reason = RXVM_JIT_FUSED_DECIMAL_PROVIDER;
    if (!rxvm_jit_owned_decimal_provider(vm, caller)) return NULL;

    proc_runtime *procedure = (proc_runtime *)fused->callee;
    const size_t recv_reg = region->method->receiver_reg;
    *reason = RXVM_JIT_FUSED_FRAME_LAYOUT;
    if (!procedure->binarySpace || procedure->binarySpace->module->state < RXVM_MOD_THREADED ||
        !procedure->frame_free_list || !recv_reg ||
        procedure->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT ||
        rxvm_owned_local_count(procedure) != procedure->locals) return NULL;
    if (fused->sweep) {
        const rxvm_jit_fused_sweep *sweep = fused->sweep;
        const proc_runtime *abs = sweep->abs_procedure;
        if (!abs || !abs->binarySpace || abs->binarySpace->module->state < RXVM_MOD_THREADED ||
            !abs->frame_free_list || abs->start != sweep->abs_entry_pc || !sweep->abs_argument_reg ||
            abs->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT ||
            rxvm_owned_local_count(abs) != abs->locals)
            return NULL;
        *reason = RXVM_JIT_FUSED_CALLEE_CHANGED;
        const bin_code *method_image = procedure->binarySpace->module->execution_image;
        for (size_t arm = 0; arm < RXVM_JIT_SWEEP_ARMS; ++arm)
            if (method_image[sweep->arm_call_pcs[arm] + 2].handler != abs) return NULL;
    }
    return rxvm_jit_fused_borrow_frame(procedure, caller, recv_reg,
                                      image + fused->return_pc, reason);
}

#include "../research/rxvm-jit/vm/rxvm_jit_general_vm.inc"
#endif

#ifdef RXVM_AUTO_JIT
RX_INLINE int rxvm_auto_can_replace(const value *v) {
    return !v->reference_payload && !rxvm_value_native_ops(v);
}

static int rxvm_auto_can_recycle(const value *v) {
    if (!rxvm_auto_can_replace(v)) return 0;
    for (size_t i = 0; i < v->max_num_attributes; ++i) {
        const value *child = v->unlinked_attributes[i];
        if (child && !rxvm_auto_can_recycle(child)) return 0;
    }
    return 1;
}

static int rxvm_auto_can_resize_stem_attributes(const value *v, size_t count) {
    if (v->num_attributes > count) return 0;
    if (count > v->max_num_attributes) count = v->max_num_attributes;
    for (size_t i = v->num_attributes; i < count; ++i) {
        if (!rxvm_auto_can_recycle(v->unlinked_attributes[i])) return 0;
    }
    return 1;
}

static int rxvm_auto_can_set_stem(value *stem, const value *key) {
    if (!rxvm_auto_can_replace(stem)) return 0;
    if (!stem->binary_length) {
        return !stem->num_attributes &&
               rxvm_auto_can_resize_stem_attributes(stem, RXSTEM_ATTRIBUTE_COUNT);
    }
    rxstem_header header;
    if (rxstem_load(stem, &header) != RXSTEM_OK) return 0;
    uint32_t found;
    const rxstem_key_parts parts = rxstem_one_part(key);
    if (rxstem_find(stem, &header, &parts, rxstem_hash_parts(&parts), &found) != RXSTEM_OK)
        return 0;
    const value *values = stem->attributes[RXSTEM_VALUES_ATTRIBUTE];
    if (found != UINT32_MAX) return rxvm_auto_can_replace(values->attributes[found]);
    if (header.count == UINT32_MAX) return 1;
    const value *keys = stem->attributes[RXSTEM_KEYS_ATTRIBUTE];
    return keys->num_attributes == header.count && values->num_attributes == header.count &&
           rxvm_auto_can_resize_stem_attributes(keys, (size_t)header.count + 1) &&
           rxvm_auto_can_resize_stem_attributes(values, (size_t)header.count + 1);
}

static stack_frame *rxvm_auto_hook_alloc_frame(proc_runtime *proc, int argc,
                                               stack_frame *parent) {
    return frame_f_prepare(proc, argc, parent, NULL, NULL, 0);
}

static void rxvm_auto_hook_free_frame(stack_frame *frame) {
    if (frame) free_frame(frame);
}

static void rxvm_auto_hook_clean_warm_frame(stack_frame *frame) {
    if (!frame) return;
    rxvm_release_frame_reference_lifetimes(frame);
    if (rxvm_native_payload_scan_required() && frame->procedure) {
        size_t owned = (size_t)rxvm_owned_local_count(frame->procedure);
        for (size_t i = 0; i < owned; ++i) {
            finalize_retired_native_payloads(frame->baselocals[i]);
        }
    }
    frame->reference_lifetime_flags = 0;
}

static void rxvm_auto_hook_mark_ref_ancestors(stack_frame *frame) {
    if (frame) rxvm_mark_reference_lifetime_ancestors(frame);
}

static int rxvm_auto_hook_string2float_check(const char *s, size_t len) {
    double dummy = 0.0;
    return rxvm_loose_string2float(&dummy, s, len);
}

static int rxvm_auto_hook_exec_vm_op(rxvm_context *ctx, module *mod,
                                     proc_runtime *proc, uint32_t pc_idx,
                                     uint32_t opcode, value *v0, value *v1,
                                     value *v2, value *v3) {
    if (!ctx || !mod || !proc || !mod->execution_image || pc_idx >= mod->segment.inst_size)
        return -1;
    bin_code *inst = mod->execution_image + pc_idx;
    if (opcode != OP_BCHECKRANGE_REG_REG_REG && opcode != OP_STRLEN_REG_REG &&
        opcode != OP_ASSERTTYPE_REG_STRING && opcode != OP_SETOBJUNINIT_REG_STRING &&
        opcode != OP_INSATTRS1_REG_REG_REG && opcode != OP_INSATTRS1_REG_REG_INT &&
        opcode != OP_DELATTRS_REG_REG_REG && opcode != OP_DELATTRS_REG_REG_INT &&
        opcode != OP_DELATTRS1_REG_REG_REG && opcode != OP_DELATTRS1_REG_REG_INT) {
        if (!v0 || !rxvm_auto_can_replace(v0)) return -1;
    }
    if (opcode == OP_ISTYPE_REG_REG_STRING) {
        if (!v0 || !v1 || v0 == v1 || v0->num_attributes) return -1;
    } else if (opcode == OP_SETOBJTYPE_REG_STRING || opcode == OP_ASSERTTYPE_REG_STRING ||
               opcode == OP_SETOBJUNINIT_REG_STRING || opcode == OP_INSATTRS1_REG_REG_REG ||
               opcode == OP_INSATTRS1_REG_REG_INT || opcode == OP_DELATTRS_REG_REG_REG ||
               opcode == OP_DELATTRS_REG_REG_INT || opcode == OP_DELATTRS1_REG_REG_REG ||
               opcode == OP_DELATTRS1_REG_REG_INT) {
        if (!v0 || v0->reference_payload || rxvm_value_native_ops(v0)) return -1;
    } else if (opcode == OP_STEMSET_REG_REG_REG) {
        if (!v1 || !v2 || !rxvm_auto_can_set_stem(v0, v1)) return -1;
    } else if (opcode == OP_STEMGET_REG_REG_REG) {
        if (!v1 || !v2 || !v1->binary_length || !rxvm_auto_can_replace(v1)) return -1;
    } else if (opcode == OP_PADSTR_REG_REG_REG) {
        if (!v1 || !v2 || v1->int_value < 0 || v1->int_value > 0x10ffff) return -1;
    }

    value *tmp_locals[1024];
    const char *fmt = meta_map[opcode].format;
    value *vals[4] = {v0, v1, v2, v3};
    size_t r_ord = 0;
    for (size_t k = 0; fmt && fmt[k] && r_ord < 4; ++k) {
        if (fmt[k] == 'R') {
            size_t ridx = inst[k + 1u].index;
            if (ridx >= 1024 || !vals[r_ord]) return -1;
            tmp_locals[ridx] = vals[r_ord++];
        }
    }

    bin_space *space = proc->binarySpace;
    bin_code *image = mod->execution_image;
    bin_code *canonical = space->binary;
    unsigned char *cpool = space->const_pool;
    value **locals_ptr = tmp_locals;
    bin_code *pc_var = inst;
    bin_code *next_pc_var = inst;
    bin_code *fault_pc_var = NULL;
    value *scratch_var = NULL;
    stack_frame dummy_frame = {0};
    dummy_frame.procedure = proc;
    dummy_frame.locals = tmp_locals;
    dummy_frame.baselocals = tmp_locals;
    dummy_frame.number_locals = 1024;
    stack_frame *frame_ptr = &dummy_frame;
    volatile sig_atomic_t dummy_pending = 0;
    rxvm_jit_general_fault fault = {0};

    rxvm_handler_state hs = {
#if RXVM_HANDLER_USE_POINTER_FACADE
        .pc = &pc_var, .next_pc = &next_pc_var, .interrupted_pc = &fault_pc_var,
        .current_binary_space = &space, .current_execution_base = &image,
        .current_frame = &frame_ptr, .current_canonical_base = &canonical,
        .current_module = &mod, .current_locals = &locals_ptr,
        .current_const_pool = &cpool, .work1 = &scratch_var,
#else
        .pc = pc_var, .next_pc = next_pc_var, .interrupted_pc = NULL,
        .current_binary_space = space, .current_execution_base = image,
        .current_frame = frame_ptr, .current_canonical_base = canonical,
        .current_module = mod, .current_locals = locals_ptr,
        .current_const_pool = cpool, .work1 = NULL,
#endif
        .context = ctx, .pending_interrupts = &dummy_pending,
        .jit_general_fault = &fault,
    };

    switch ((instructions)opcode) {
        case OP_STRLEN_REG_REG: rxvm_handler_STRLEN_REG_REG(&hs); break;
        case OP_FNDBLNK_REG_REG_REG: rxvm_handler_FNDBLNK_REG_REG_REG(&hs); break;
        case OP_FNDNBLNK_REG_REG_REG: rxvm_handler_FNDNBLNK_REG_REG_REG(&hs); break;
        case OP_SUBSTRING_REG_REG_REG_REG: rxvm_handler_SUBSTRING_REG_REG_REG_REG(&hs); break;
        case OP_STRCHAR_REG_REG_REG: rxvm_handler_STRCHAR_REG_REG_REG(&hs); break;
        case OP_POSCHAR_REG_REG_REG: rxvm_handler_POSCHAR_REG_REG_REG(&hs); break;
        case OP_STRPOS_REG_REG_REG: rxvm_handler_STRPOS_REG_REG_REG(&hs); break;
        case OP_PADSTR_REG_REG_REG: rxvm_handler_PADSTR_REG_REG_REG(&hs); break;
        case OP_APPENDCHAR_REG_REG: rxvm_handler_APPENDCHAR_REG_REG(&hs); break;
        case OP_APPEND_REG_REG: rxvm_handler_APPEND_REG_REG(&hs); break;
        case OP_CONCAT_REG_REG_STRING: rxvm_handler_CONCAT_REG_REG_STRING(&hs); break;
        case OP_CONCAT_REG_REG_REG: rxvm_handler_CONCAT_REG_REG_REG(&hs); break;
        case OP_CONCAT_REG_STRING_REG: rxvm_handler_CONCAT_REG_STRING_REG(&hs); break;
        case OP_STRLOWER_REG_REG: rxvm_handler_STRLOWER_REG_REG(&hs); break;
        case OP_STRUPPER_REG_REG: rxvm_handler_STRUPPER_REG_REG(&hs); break;
        case OP_BRESIZE_REG_REG: rxvm_handler_BRESIZE_REG_REG(&hs); break;
        case OP_BCOPY_REG_BINARY_REG: rxvm_handler_BCOPY_REG_BINARY_REG(&hs); break;
        case OP_BCOPY_REG_REG_REG: rxvm_handler_BCOPY_REG_REG_REG(&hs); break;
        case OP_BSLICE_REG_REG_REG_REG: rxvm_handler_BSLICE_REG_REG_REG_REG(&hs); break;
        case OP_BUPDATE_REG_REG_REG: rxvm_handler_BUPDATE_REG_REG_REG(&hs); break;
        case OP_BINTOS_REG: rxvm_handler_BINTOS_REG(&hs); break;
        case OP_STOBIN_REG: rxvm_handler_STOBIN_REG(&hs); break;
        case OP_BCHECKRANGE_REG_REG_REG: rxvm_handler_BCHECKRANGE_REG_REG_REG(&hs); break;
        case OP_BINEQ_REG_REG_REG: rxvm_handler_BINEQ_REG_REG_REG(&hs); break;
        case OP_BINNE_REG_REG_REG: rxvm_handler_BINNE_REG_REG_REG(&hs); break;
        case OP_BGETU16_REG_BINARY_REG: rxvm_handler_BGETU16_REG_BINARY_REG(&hs); break;
        case OP_BGETU32_REG_BINARY_REG: rxvm_handler_BGETU32_REG_BINARY_REG(&hs); break;
        case OP_BGETI32_REG_BINARY_REG: rxvm_handler_BGETI32_REG_BINARY_REG(&hs); break;
        case OP_BSETU8_REG_REG_REG: rxvm_handler_BSETU8_REG_REG_REG(&hs); break;
        case OP_BSETU16_REG_REG_REG: rxvm_handler_BSETU16_REG_REG_REG(&hs); break;
        case OP_BSETU32_REG_REG_REG: rxvm_handler_BSETU32_REG_REG_REG(&hs); break;
        case OP_BSETI32_REG_REG_REG: rxvm_handler_BSETI32_REG_REG_REG(&hs); break;
        case OP_BSETI64_REG_REG_REG: rxvm_handler_BSETI64_REG_REG_REG(&hs); break;
        case OP_STEMGET_REG_REG_REG: rxvm_handler_STEMGET_REG_REG_REG(&hs); break;
        case OP_STEMSET_REG_REG_REG: rxvm_handler_STEMSET_REG_REG_REG(&hs); break;
        case OP_ISTYPE_REG_REG_STRING: rxvm_handler_ISTYPE_REG_REG_STRING(&hs); break;
        case OP_SETOBJTYPE_REG_STRING: rxvm_handler_SETOBJTYPE_REG_STRING(&hs); break;
        case OP_SETOBJUNINIT_REG_STRING: rxvm_handler_SETOBJUNINIT_REG_STRING(&hs); break;
        case OP_ASSERTTYPE_REG_STRING: rxvm_handler_ASSERTTYPE_REG_STRING(&hs); break;
        case OP_INSATTRS1_REG_REG_REG: rxvm_handler_INSATTRS1_REG_REG_REG(&hs); break;
        case OP_INSATTRS1_REG_REG_INT: rxvm_handler_INSATTRS1_REG_REG_INT(&hs); break;
        case OP_DELATTRS_REG_REG_REG: rxvm_handler_DELATTRS_REG_REG_REG(&hs); break;
        case OP_DELATTRS_REG_REG_INT: rxvm_handler_DELATTRS_REG_REG_INT(&hs); break;
        case OP_DELATTRS1_REG_REG_REG: rxvm_handler_DELATTRS1_REG_REG_REG(&hs); break;
        case OP_DELATTRS1_REG_REG_INT: rxvm_handler_DELATTRS1_REG_REG_INT(&hs); break;
        default: return -1;
    }

#if RXVM_HANDLER_USE_POINTER_FACADE
    int had_fault = (fault.code != 0 || fault_pc_var != NULL);
#else
    int had_fault = (fault.code != 0 || hs.interrupted_pc != NULL);
#endif
    clear_value(&fault.payload);
    return had_fault ? -1 : 0;
}

typedef struct rxvm_auto_host_env {
    rxvm_context *context;
    rxvm_jit_auto_state *jit_auto;
    volatile sig_atomic_t *active_pending;
    value **interrupt_object;
    rxinteger *last_interrupted_address;
    rxinteger *last_interrupted_module;
    unsigned char *origin_override;
    value *diagnostic_owners;
    unsigned int *initSeed;
    char *hasSeed;
    uint32_t subcall_depth;
    value *scratch_pool[128][6];
} rxvm_auto_host_env;

typedef struct rxvm_auto_subcall {
    rxvm_auto_host_env *env;
    stack_frame *child_frame;
    stack_frame *sentinel_parent;
    stack_frame *unwound_bottom;
    bin_code *unwound_pc;
    int needs_deopt;
} rxvm_auto_subcall;

static RXVM_LABEL_OWNER RX_FLATTEN int rxvm_run_owned_core(
        rxvm_context *context, int argc, char *argv[]
#ifdef RXVM_RESEARCH_JIT_SWITCH
        , rxvm_jit_recursive_comparison *jit_recursive_comparison
#endif
#ifdef RXVM_AUTO_JIT
        , rxvm_auto_subcall *auto_subcall
#endif
);

static int rxvm_auto_hook_run_cold_frame(void *raw_env, stack_frame *child_frame,
                                         stack_frame *sentinel_parent,
                                         stack_frame **out_bottom, bin_code **out_pc) {
    rxvm_auto_host_env *env = (rxvm_auto_host_env *)raw_env;
    if (!env || !child_frame || !sentinel_parent || env->subcall_depth >= 128u)
        return -1;
    uint32_t d = env->subcall_depth;
    if (!env->scratch_pool[d][0]) {
        for (int k = 0; k < 6; ++k) {
            env->scratch_pool[d][k] = value_f();
            if (!env->scratch_pool[d][k]) return -1;
        }
    }
#ifdef RXVM_RESEARCH_JIT_SWITCH
    rxvm_jit_recursive_comparison dummy_cmp = {0};
#endif
    rxvm_auto_subcall sub = {
        .env = env,
        .child_frame = child_frame,
        .sentinel_parent = sentinel_parent,
        .unwound_bottom = NULL,
        .unwound_pc = NULL,
        .needs_deopt = 0,
    };
    volatile sig_atomic_t *prev_pending = env->active_pending;
    env->subcall_depth = d + 1u;
#ifdef RXVM_RESEARCH_JIT_SWITCH
    (void)rxvm_run_owned_core(env->context, 0, NULL, &dummy_cmp, &sub);
#else
    (void)rxvm_run_owned_core(env->context, 0, NULL, &sub);
#endif
    env->subcall_depth = d;
    env->active_pending = prev_pending;
    rxvm_jit_auto_set_host_env(env->jit_auto, env, prev_pending);
    if (sub.needs_deopt) {
        if (out_bottom) *out_bottom = sub.unwound_bottom;
        if (out_pc) *out_pc = sub.unwound_pc;
        return 1;
    }
    return 0;
}

static const rxvm_auto_vm_hooks g_rxvm_auto_vm_hooks = {
    .alloc_frame = rxvm_auto_hook_alloc_frame,
    .free_frame_fn = rxvm_auto_hook_free_frame,
    .clean_warm_frame = rxvm_auto_hook_clean_warm_frame,
    .mark_ref_ancestors = rxvm_auto_hook_mark_ref_ancestors,
    .loose_cmp_text = rxvm_loose_compare_text,
    .string_to_float_check = rxvm_auto_hook_string2float_check,
    .jtable_lookup = rxvm_jtable_lookup,
    .exec_vm_op = rxvm_auto_hook_exec_vm_op,
    .run_cold_frame = rxvm_auto_hook_run_cold_frame,
};
#endif

typedef enum rxvm_sparse_safepoint_kind {
    RXVM_SPARSE_SAFEPOINT_NONE = 0,
    RXVM_SPARSE_SAFEPOINT_BACKEDGE,
    RXVM_SPARSE_SAFEPOINT_BOUNDARY
} rxvm_sparse_safepoint_kind;

/* This table is consulted only after an outlined sparse-owner handler. Inline
 * handlers use the compile-time VM_SELECT_* hook below. Keep the cases aligned
 * with the semantic audit in PERF3-13-E5-NATIVE-DOORBELL-DESIGN.md. */
static const unsigned char
rxvm_sparse_safepoint_kinds[RXVM_PRIVATE_R1_RELINK_REG_REG + 1] = {
#define RXVM_SPARSE_BACKEDGE(op_) [OP_ ## op_] = RXVM_SPARSE_SAFEPOINT_BACKEDGE
#define RXVM_SPARSE_BOUNDARY(op_) [OP_ ## op_] = RXVM_SPARSE_SAFEPOINT_BOUNDARY
    RXVM_SPARSE_BACKEDGE(BR_ID),
    RXVM_SPARSE_BACKEDGE(BRT_ID_REG),
    RXVM_SPARSE_BACKEDGE(BRF_ID_REG),
    RXVM_SPARSE_BACKEDGE(BRTF_ID_ID_REG),
    RXVM_SPARSE_BACKEDGE(BEQ_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BEQ_ID_REG_INT),
    RXVM_SPARSE_BACKEDGE(BNE_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BNE_ID_REG_INT),
    RXVM_SPARSE_BACKEDGE(UNLINKBR_REG_ID),
    RXVM_SPARSE_BACKEDGE(FGTBR_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(FLTBR_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(IGTBR_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(ILTBR_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BCT_ID_REG),
    RXVM_SPARSE_BACKEDGE(BCT_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BCTNM_ID_REG),
    RXVM_SPARSE_BACKEDGE(BCTNM_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BCTP_ID_REG),
    RXVM_SPARSE_BACKEDGE(BCF_ID_REG),
    RXVM_SPARSE_BACKEDGE(BCF_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BGT_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BGT_ID_REG_INT),
    RXVM_SPARSE_BACKEDGE(BGE_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BGE_ID_REG_INT),
    RXVM_SPARSE_BACKEDGE(BLT_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BLT_ID_REG_INT),
    RXVM_SPARSE_BACKEDGE(BLE_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BLE_ID_REG_INT),
    RXVM_SPARSE_BACKEDGE(DGTBR_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(DLTBR_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(DEQBR_ID_REG_REG),
    RXVM_SPARSE_BACKEDGE(BRTPT_ID_REG),
    RXVM_SPARSE_BACKEDGE(BRTPANDT_ID_REG_INT),
    RXVM_SPARSE_BACKEDGE(JUMPS_REG_BINARY),
    RXVM_SPARSE_BACKEDGE(JUMPB_REG_BINARY),
    RXVM_SPARSE_BACKEDGE(JUMPBS_REG_REG_BINARY),
    RXVM_SPARSE_BACKEDGE(JUMPI_REG_BINARY),
    RXVM_SPARSE_BACKEDGE(JUMPR_REG_BINARY),
    RXVM_SPARSE_BACKEDGE(JUMPN_REG_BINARY),
    RXVM_SPARSE_BOUNDARY(CALL_FUNC),
    RXVM_SPARSE_BOUNDARY(CALL_REG_FUNC),
    RXVM_SPARSE_BOUNDARY(CALL_REG_FUNC_REG),
    RXVM_SPARSE_BOUNDARY(DCALL_REG_REG_REG),
    RXVM_SPARSE_BOUNDARY(SWAPCALL_REG_FUNC_REG_REG_REG),
    RXVM_SPARSE_BOUNDARY(SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG),
    RXVM_SPARSE_BOUNDARY(SETTPCALL_REG_FUNC_REG_REG_INT),
    RXVM_SPARSE_BOUNDARY(CALL1_REG_FUNC_REG),
    RXVM_SPARSE_BOUNDARY(CALL2_REG_FUNC_REG_REG),
    RXVM_SPARSE_BOUNDARY(CALL3_REG_FUNC_REG_REG_REG),
    RXVM_SPARSE_BOUNDARY(CALL4_REG_FUNC_REG_REG_REG_REG),
    RXVM_SPARSE_BOUNDARY(RET),
    RXVM_SPARSE_BOUNDARY(RET_REG),
    RXVM_SPARSE_BOUNDARY(RET_INT),
    RXVM_SPARSE_BOUNDARY(RET_FLOAT),
    RXVM_SPARSE_BOUNDARY(RET_STRING)
#undef RXVM_SPARSE_BOUNDARY
#undef RXVM_SPARSE_BACKEDGE
};

/* INTERRUPT is a dispatch pseudo-op owned by run(), not an RXVM_HANDLER body. */
#define RXVM_HANDLER_LABEL_INLINE(name_) &&name_
#define RXVM_HANDLER_LABEL_OUTLINE(name_) &&rxvm_handler_call
#define RXVM_HANDLER_LABEL_SELECT_INNER(policy_) RXVM_HANDLER_LABEL_ ## policy_
#define RXVM_HANDLER_LABEL_SELECT(policy_) \
    RXVM_HANDLER_LABEL_SELECT_INNER(policy_)
#define RXVM_HANDLER_LABEL(name_) \
    RXVM_HANDLER_LABEL_SELECT(RXVM_HANDLER_POLICY(name_))(name_)
#define RXVM_PRIVATE_HANDLER_LABEL_INLINE(name_) &&name_
#define RXVM_PRIVATE_HANDLER_LABEL_OUTLINE(name_) \
    &&rxvm_handler_ ## name_ ## _call
#define RXVM_PRIVATE_HANDLER_LABEL_SELECT_INNER(policy_) \
    RXVM_PRIVATE_HANDLER_LABEL_ ## policy_
#define RXVM_PRIVATE_HANDLER_LABEL_SELECT(policy_) \
    RXVM_PRIVATE_HANDLER_LABEL_SELECT_INNER(policy_)
#define RXVM_PRIVATE_HANDLER_LABEL(name_) \
    RXVM_PRIVATE_HANDLER_LABEL_SELECT(RXVM_HANDLER_POLICY(name_))(name_)

/* Sparse compatibility observation is emitted only in the separately selected
 * targetable owner. The accepted E4 owner never expands this macro. */
#define RXVM_SPARSE_OBSERVE()                                                  \
    do {                                                                       \
        sig_atomic_t rxvm_sparse_pending__ =                                  \
                context->active.external_mailbox_claim                        \
                ? context->active.external_mailbox_claim(                     \
                        context->active.external_mailbox_owner)                \
                : (rxvm_compatibility_pending_load(                           \
                        compatibility_interrupts) &                            \
                   rxsignal_mask(RXSIGNAL_CANCEL));                            \
        pending_interrupts |= rxvm_sparse_pending__;                          \
    } while (0)

#ifdef NTHREADED
#define RXVM_SPARSE_DISPATCH_TARGET() goto rxvm_sparse_CASE_START
#else
#define RXVM_SPARSE_DISPATCH_TARGET() VM_DISPATCH_TARGET()
#endif

#define RXVM_SPARSE_OWNER_DISPATCH()                                           \
    do {                                                                       \
        RXVM_DISPATCH_PREPARE();                                               \
        if (pending_interrupts && !current_frame->is_interrupt)                \
            goto INTERRUPT;                                                    \
        RXVM_SPARSE_DISPATCH_TARGET();                                         \
    } while (0)

#ifdef RXVM_RESEARCH_JIT_SWITCH
/* The regular owner's selected dispatch executes this instruction before it
 * observes a second queued event. A private header would poll first. */
#define RXVM_JIT_KEEP_SELECTED_INSTRUCTION()                                    \
    do {                                                                        \
        if ((jit_fused || jit_general) && pending_interrupts &&                  \
            pc->instruction.opcode == RXVM_PRIVATE_JIT_LOOP) {                  \
            const rxvm_jit_site *site__ = rxvm_jit_loop_installed(              \
                    jit_sites, current_frame->procedure, pc);                   \
            if (site__) rxvm_jit_loop_restore(site__);                           \
        }                                                                       \
    } while (0);
#undef RXVM_OWNER_RESUME_INTERRUPTED
#define RXVM_OWNER_RESUME_INTERRUPTED(signal_)                                   \
    do {                                                                        \
        RXVM_RESUME_INTERRUPTED_PREPARE(signal_);                               \
        RXVM_JIT_KEEP_SELECTED_INSTRUCTION()                                    \
        VM_DISPATCH_TARGET();                                                   \
    } while (0)
#else
#define RXVM_JIT_KEEP_SELECTED_INSTRUCTION()
#endif

#if defined(RXVM_JIT_TRANSITION_REQUEST) || \
        (defined(RXVM_RESEARCH_JIT_SWITCH) && defined(CREXX_RXVM_JIT_NO_REQUEST))
#undef VM_DISPATCH_TARGET
#define VM_DISPATCH_TARGET() goto rxvm_jit_interpret
#endif

#if defined(RXVM_JIT_TRANSITION_REQUEST)
/* The cold interrupt path may still have a request if all events were ignored. */
#define RXVM_SELECTED_DISPATCH_TARGET()                                        \
    do {                                                                      \
        if (jit_request.target) goto rxvm_jit_deliver_request;                 \
        VM_DISPATCH_TARGET();                                                 \
    } while (0)
#elif defined(RXVM_RESEARCH_JIT_SWITCH) && defined(CREXX_RXVM_JIT_NO_REQUEST)
#define RXVM_SELECTED_DISPATCH_TARGET() goto CASE_START
#else
#define RXVM_SELECTED_DISPATCH_TARGET() VM_DISPATCH_TARGET()
#endif

/* This selector is used only at execution entry and after taking the existing
 * cold interrupt route. Ordinary/native handler dispatch still expands
 * RXVM_OWNER_DISPATCH() directly and has no owner-mode branch. */
#define RXVM_SELECTED_DISPATCH()                                               \
    do {                                                                       \
        RXVM_DISPATCH_PREPARE();                                               \
        if (compatibility_interrupts) {                                        \
            RXVM_SPARSE_OBSERVE();                                             \
            if (pending_interrupts && !current_frame->is_interrupt)            \
                goto INTERRUPT;                                                \
            RXVM_SPARSE_DISPATCH_TARGET();                                     \
        }                                                                      \
        RXVM_JIT_KEEP_SELECTED_INSTRUCTION()                                    \
        RXVM_SELECTED_DISPATCH_TARGET();                                        \
    } while (0)
#define RXVM_SELECTED_TARGET()                                                 \
    do {                                                                       \
        if (compatibility_interrupts) {                                        \
            RXVM_SPARSE_OBSERVE();                                             \
            if (pending_interrupts && !current_frame->is_interrupt)            \
                goto INTERRUPT;                                                \
            RXVM_SPARSE_DISPATCH_TARGET();                                     \
        }                                                                      \
        RXVM_JIT_KEEP_SELECTED_INSTRUCTION()                                    \
        RXVM_SELECTED_DISPATCH_TARGET();                                        \
    } while (0)

/* Interpreter */
static RXVM_LABEL_OWNER RX_FLATTEN int rxvm_run_owned_core(
        rxvm_context *context, int argc, char *argv[]
#ifdef RXVM_RESEARCH_JIT_SWITCH
        , rxvm_jit_recursive_comparison *jit_recursive_comparison
#endif
#ifdef RXVM_AUTO_JIT
        , rxvm_auto_subcall *auto_subcall
#endif
) {
    proc_runtime *procedure = 0;
    proc_runtime *step_handler = 0;
    int rc = 0;
    unsigned int initSeed = 0;   /* keep last seed for Random function within REXX run */
    char hasSeed = 0; /* no seed set */
    bin_code *pc = 0, *next_pc = 0;
    bin_code *interrupted_pc = 0;
#if RXVM_HANDLER_USE_POINTER_FACADE
    int mod_index;
#else
    int mod_index = 0;
#endif
    value *interrupt_arg;
    value *signal_value;
    value *interrupt_action_value;
    unsigned char signal_code = 0;
    value *arguments_array = 0;                /* note that the needs mallocing / freeing */
    unsigned char last_interrupt = 0; /* Interrupt being handled */
    /* Array of objects attached to raised interrupts */
    value *interrupt_object[RXSIGNAL_MAX];
    /* Array of addresses that were last interrupted by interrupt number */
    rxinteger last_interrupted_address[RXSIGNAL_MAX] = {0};
    /* Array of modules that were last interrupted by interrupt number */
    rxinteger last_interrupted_module[RXSIGNAL_MAX] = {0};
    /* Explicit origin for a source-preserving re-raise, scoped to this run. */
    unsigned char origin_override[RXSIGNAL_MAX] = {0};
    /* A nonzero int field is a one-delivery witness restored from a particular
     * event. The scan consumes it; fresh raises clear the cell before capture. */
    value diagnostic_owners[RXSIGNAL_MAX] = {{0}};
#if RXVM_HANDLER_USE_POINTER_FACADE
    stack_frame *current_frame = 0, *temp_frame;
#else
    stack_frame *current_frame = 0, *temp_frame = 0;
#endif
    bin_space *current_binary_space = 0;
    bin_code *current_execution_base = 0;
    bin_code *current_canonical_base = 0;
    unsigned char *current_const_pool = 0;
    value **current_locals = 0;
    /* 3 Work Registers */
    value *work1;
    value *work2;
    value *work3;
    module *current_module = 0;
    rxvm_memory_worker *previous_memory_worker = 0;
    volatile sig_atomic_t pending_interrupts = 0;
#ifdef RXVM_AUTO_JIT
    int had_interrupt_visit = 0;
#endif
    volatile sig_atomic_t *previous_pending_interrupts = 0;
    volatile sig_atomic_t *compatibility_interrupts =
            context->active.compatibility_interrupts;
#ifdef RXVM_AUTO_JIT
    rxvm_auto_host_env *auto_host_env_box = NULL;
    rxvm_jit_auto_state *jit_auto = NULL;
#endif
#ifdef RXVM_RESEARCH_JIT_SWITCH
    rxvm_jit_sites *jit_sites = NULL;
    int jit_request_armed = 0;
    const rxvm_jit_site *jit_site;
    rxvm_jit_entry_request jit_request = {0};
#ifndef CREXX_RXVM_JIT_REJECT_STORAGE
    rxvm_jit_rejected_edge jit_rejected[RXVM_JIT_REJECTED_SLOTS];
#endif
    rxvm_jit_entry_request *jit_backedge = NULL;
    rxvm_jit_entry_request *jit_method_entry = NULL;
    rxvm_jit_call_boundary jit_call_boundary = {0};
    rxvm_jit_call_boundary *jit_call_handoff = NULL;
    rxvm_jit_call_boundary *jit_caller_loop = NULL;
    rxvm_jit_call_boundary *jit_native_call_entry = NULL;
    int jit_method_from_call = 0;
    int jit_method_cache = 0;
    int jit_fused = 0;
    int jit_general = 0;
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
    int jit_general_header = 0;
    int jit_call_region = 0;
    const rxvm_jit_site *jit_recursive_return_site = NULL;
    rxvm_jit_recursive_node_counts *jit_recursive_return_edge = NULL;
#endif
    uint64_t jit_generation = 0;
    size_t jit_module_count = 0;
    rxvm_jit_poll_state jit_poll = { &pending_interrupts };
#endif
    rxvm_handler_state handler_state;
    unsigned int sparse_dispatch_opcode = OP_IUNKNOWN;
    size_t sparse_source_index = 0;
    int sparse_source_module = 0;
#if !RXVM_HANDLER_USE_POINTER_FACADE
    rxvm_handler_function handler_function = 0;
#endif
    rxvm_handler_result handler_result = RXVM_HANDLER_RESULT_DISPATCH;
#ifdef NTHREADED
    void *next_inst = 0;
    const void **address_map = 0;
    void *private_r2_handler = 0;
    void *private_r1_handler = 0;
#else
#if RXVM_HANDLER_USE_POINTER_FACADE
    void *next_inst = compatibility_interrupts
            ? &&rxvm_sparse_IUNKNOWN : &&IUNKNOWN;
    const void *regular_address_map[OP_MAX_INSTRUCTIONS] = {
#define X(NAME, OPCODE, FMT, FLOW, FLAGS, DESC) &&NAME,
#include "../binutils/include/rxops.h"
#undef X
    };
    const void *sparse_address_map[OP_MAX_INSTRUCTIONS] = {
#define X(NAME, OPCODE, FMT, FLOW, FLAGS, DESC) &&rxvm_sparse_ ## NAME,
#include "../binutils/include/rxops.h"
#undef X
    };
#else
    void *next_inst = compatibility_interrupts
            ? &&rxvm_sparse_IUNKNOWN
            : RXVM_HANDLER_LABEL(IUNKNOWN);
    static const void *regular_address_map[OP_MAX_INSTRUCTIONS] = {
#define X(NAME, OPCODE, FMT, FLOW, FLAGS, DESC) RXVM_HANDLER_LABEL(NAME),
#include "../binutils/include/rxops.h"
#undef X
    };
    static const void *sparse_address_map[OP_MAX_INSTRUCTIONS] = {
#define X(NAME, OPCODE, FMT, FLOW, FLAGS, DESC) &&rxvm_sparse_ ## NAME,
#include "../binutils/include/rxops.h"
#undef X
    };
#endif
    const void *const *address_map = compatibility_interrupts
            ? sparse_address_map : regular_address_map;
#if RXVM_HANDLER_USE_POINTER_FACADE
    void *private_r2_handler = compatibility_interrupts
            ? &&rxvm_sparse_PRIVATE_R2_COPYATTR1 : &&PRIVATE_R2_COPYATTR1;
    void *private_r1_handler = compatibility_interrupts
            ? &&rxvm_sparse_PRIVATE_R1_RELINK : &&PRIVATE_R1_RELINK;
#else
    void *private_r2_handler = compatibility_interrupts
            ? &&rxvm_sparse_PRIVATE_R2_COPYATTR1
            : RXVM_PRIVATE_HANDLER_LABEL(PRIVATE_R2_COPYATTR1);
    void *private_r1_handler = compatibility_interrupts
            ? &&rxvm_sparse_PRIVATE_R1_RELINK
            : RXVM_PRIVATE_HANDLER_LABEL(PRIVATE_R1_RELINK);
#endif
#endif
#ifdef RXVM_AUTO_JIT
    if (!auto_subcall)
#endif
    {
        if (rxvm_signal_enter_execution(
                context, &pending_interrupts,
                &previous_pending_interrupts) != 0) {
            abort();
        }
        previous_memory_worker =
                rxvm_memory_enter(context->worker.memory_worker);
    }
    RXVM_INSTRUMENTATION_STATE();
#if RXVM_HANDLER_USE_POINTER_FACADE
    handler_state.context = context;
    handler_state.rc = &rc;
    handler_state.initSeed = &initSeed;
    handler_state.hasSeed = &hasSeed;
    handler_state.pc = &pc;
    handler_state.next_pc = &next_pc;
    handler_state.interrupted_pc = &interrupted_pc;
    handler_state.mod_index = &mod_index;
    handler_state.signal_value = &signal_value;
    handler_state.interrupt_action_value = &interrupt_action_value;
    handler_state.arguments_array = &arguments_array;
    handler_state.interrupt_object = interrupt_object;
    handler_state.last_interrupted_address = last_interrupted_address;
    handler_state.last_interrupted_module = last_interrupted_module;
    handler_state.origin_override = origin_override;
    handler_state.diagnostic_owners = diagnostic_owners;
    handler_state.current_frame = &current_frame;
    handler_state.temp_frame = &temp_frame;
    handler_state.current_binary_space = &current_binary_space;
    handler_state.current_execution_base = &current_execution_base;
    handler_state.current_canonical_base = &current_canonical_base;
    handler_state.current_const_pool = &current_const_pool;
    handler_state.current_locals = &current_locals;
    handler_state.work1 = &work1;
    handler_state.current_module = &current_module;
    handler_state.pending_interrupts = &pending_interrupts;
    handler_state.address_map = address_map;
    handler_state.private_r2_handler = private_r2_handler;
    handler_state.private_r1_handler = private_r1_handler;
#ifndef NTHREADED
    handler_state.next_inst = &next_inst;
#endif
#ifdef CREXX_VM_PROFILING
    handler_state.profile = &vm_profile;
    handler_state.sequence = &vm_sequence;
#endif
#ifdef CREXX_VM_INSTRUMENTATION_TEST
    handler_state.test_instrumentation = &vm_instrumentation;
#endif
#endif
    RXVM_INSTRUMENTATION_VM_BEGIN(context);

#ifdef RXVM_AUTO_JIT
    if (auto_subcall) {
        rxvm_auto_host_env *aenv = auto_subcall->env;
        uint32_t sdepth = aenv->subcall_depth - 1u;
        work1 = aenv->scratch_pool[sdepth][0];
        work2 = aenv->scratch_pool[sdepth][1];
        work3 = aenv->scratch_pool[sdepth][2];
        signal_value = aenv->scratch_pool[sdepth][3];
        interrupt_action_value = aenv->scratch_pool[sdepth][4];
        interrupt_arg = aenv->scratch_pool[sdepth][5];
        memcpy(interrupt_object, aenv->interrupt_object, sizeof(interrupt_object));
        initSeed = *aenv->initSeed;
        hasSeed = *aenv->hasSeed;
        jit_auto = aenv->jit_auto;
        if (*aenv->active_pending) {
            pending_interrupts |= *aenv->active_pending;
            *aenv->active_pending = 0;
        }
#ifdef RXVM_RESEARCH_JIT_SWITCH
        handler_state.jit_backedge = NULL;
        handler_state.jit_method_entry = NULL;
        handler_state.jit_call_handoff = NULL;
        handler_state.jit_caller_loop = NULL;
        handler_state.jit_native_call_entry = NULL;
#endif
        handler_state.jit_general_fault = NULL;
        handler_state.jit_auto = jit_auto;
        VM_ACTIVATE_FRAME(auto_subcall->child_frame, RXVM_TRANSITION_CALL);
        rxvm_restore_frame_numeric_context(current_frame);
        VM_SELECT_INDEX(current_frame->procedure->start, RXVM_TRANSITION_CALL);
        if (pending_interrupts && !current_frame->is_interrupt) goto INTERRUPT;
        RXVM_SELECTED_DISPATCH();
    }
#endif

    signal_value = value_f();
    interrupt_action_value = value_f();
    work1 = value_f();
    work2 = value_f();
    work3 = value_f();
#ifdef CREXX_VM_PROFILING
    rxvm_profile_mark_value_origin(
            signal_value, RXVM_PROFILE_VALUE_ORIGIN_SCRATCH);
    rxvm_profile_mark_value_origin(
            interrupt_action_value, RXVM_PROFILE_VALUE_ORIGIN_SCRATCH);
    rxvm_profile_mark_value_origin(work1, RXVM_PROFILE_VALUE_ORIGIN_SCRATCH);
    rxvm_profile_mark_value_origin(work2, RXVM_PROFILE_VALUE_ORIGIN_SCRATCH);
    rxvm_profile_mark_value_origin(work3, RXVM_PROFILE_VALUE_ORIGIN_SCRATCH);
#endif

    /* Set up the interrupt object array */
    {
        size_t i;
        for (i = 0; i < RXSIGNAL_MAX; i++) {
            interrupt_object[i] = value_f();
#ifdef CREXX_VM_PROFILING
            rxvm_profile_mark_value_origin(
                    interrupt_object[i], RXVM_PROFILE_VALUE_ORIGIN_SCRATCH);
#endif
        }
    }
    /* Initialize the native signal handler system */
    initialize_vm_signals();

    /*
     * Instruction database - loaded from a generated header file
     */
    /* Allocate Interrupt Arg */
    interrupt_arg = value_f();
#ifdef CREXX_VM_PROFILING
    rxvm_profile_mark_value_origin(
            interrupt_arg, RXVM_PROFILE_VALUE_ORIGIN_SCRATCH);
#endif

#ifdef CREXX_VM_PROFILING
    if (!vm_profile.panel_suspended && !context->initializer_depth && context->profile_panel_error) {
        rc = RXSIGNAL_INVALID_ARGUMENTS;
        goto interprt_finished;
    }
#endif

    /* Thread code - we need to do it here because address_map is only valid
     * in this run() function */
    DEBUG("Threading/Preparing\n");
    for (mod_index = 0; mod_index < context->num_modules; mod_index++) {
        /* Idempotent check */
        if (context->modules[mod_index]->state >= RXVM_MOD_THREADED) continue;

        if (!VM_PREPARE_EXECUTION_IMAGE(context->modules[mod_index])) {
            fprintf(stderr, "Invalid or unsealed qualified procedure operand in RXBIN image\n");
            rc = RXSIGNAL_RXBIN_CORRUPTION;
            goto interprt_finished;
        }
        context->modules[mod_index]->state = RXVM_MOD_THREADED;
    }

    if (context->prepare_only) {
        /* We are only here to thread, return success */
        rc = 0;
        goto interprt_finished;
    }

#ifdef RXVM_AUTO_JIT
    handler_state.jit_general_fault = NULL;
    handler_state.jit_auto = NULL;
    if (!compatibility_interrupts && !context->active.external_mailbox_claim &&
        !context->debug_mode && !context->ext_proc && !previous_pending_interrupts) {
        const char *enabled = getenv("CREXX_RXVM_JIT");
        int force_off = (context->jit_mode == 1u) ||
                        (enabled && (strcmp(enabled, "0") == 0 || strcmp(enabled, "off") == 0));
        int want_auto = !force_off &&
                        ((context->jit_mode == 2u) ||
                         (enabled && (strcmp(enabled, "auto") == 0 || strcmp(enabled, "on") == 0)));
        const char *explicit_bundle = (!force_off && !context->no_native)
                ? context->native_bundle_path : NULL;
        const char *sidecar_bundle = NULL;
        if (!force_off && !context->no_native && !explicit_bundle &&
            context->native_sidecar_path && *context->native_sidecar_path) {
            FILE *sf = fopen(context->native_sidecar_path, "rb");
            if (sf) {
                fclose(sf);
                sidecar_bundle = context->native_sidecar_path;
            }
        }
        if (want_auto || explicit_bundle || sidecar_bundle) {
            jit_auto = rxvm_jit_auto_create(context, &pending_interrupts, &g_rxvm_auto_vm_hooks);
            if (jit_auto) {
                if (!want_auto) rxvm_jit_auto_set_aot_only(jit_auto, 1);
                if (explicit_bundle) {
                    if (rxvm_jit_auto_load_native_bundle(jit_auto, context, explicit_bundle, 1) < 0) {
                        rxvm_jit_auto_destroy(jit_auto);
                        jit_auto = NULL;
                        rc = 2;
                        goto interprt_finished;
                    }
                } else if (sidecar_bundle) {
                    int loaded = rxvm_jit_auto_load_native_bundle(jit_auto, context, sidecar_bundle, 0);
                    if (loaded <= 0 && !want_auto) {
                        rxvm_jit_auto_destroy(jit_auto);
                        jit_auto = NULL;
                    }
                }
            }
            if (jit_auto) {
                auto_host_env_box = (rxvm_auto_host_env *)calloc(1, sizeof(*auto_host_env_box));
                if (auto_host_env_box) {
                    auto_host_env_box->context = context;
                    auto_host_env_box->jit_auto = jit_auto;
                    auto_host_env_box->active_pending = &pending_interrupts;
                    auto_host_env_box->interrupt_object = interrupt_object;
                    auto_host_env_box->last_interrupted_address = last_interrupted_address;
                    auto_host_env_box->last_interrupted_module = last_interrupted_module;
                    auto_host_env_box->origin_override = origin_override;
                    auto_host_env_box->diagnostic_owners = diagnostic_owners;
                    auto_host_env_box->initSeed = &initSeed;
                    auto_host_env_box->hasSeed = &hasSeed;
                    rxvm_jit_auto_set_host_env(jit_auto, auto_host_env_box, &pending_interrupts);
                }
            }
        }
    }
    handler_state.jit_auto = jit_auto;
#endif

#ifdef RXVM_RESEARCH_JIT_SWITCH
    if (!compatibility_interrupts && !context->active.external_mailbox_claim &&
        !context->debug_mode && !context->ext_proc) {
        const char *enabled = getenv("CREXX_RXVM_JIT");
        const char *caller = getenv("CREXX_RXVM_JIT_CALLER_LOOP");
        int caller_loop = caller && strcmp(caller, "1") == 0;
        int loops = enabled && strcmp(enabled, "1") == 0;
        if (jit_auto) {
            caller_loop = 0;
        } else if (enabled && (strcmp(enabled, "fused") == 0 || strcmp(enabled, "sweep") == 0)) {
            jit_fused = !previous_pending_interrupts;
            caller_loop = 0;
        } else if (enabled && strcmp(enabled, "general") == 0) {
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
            jit_general = !previous_pending_interrupts;
            const char *header = getenv("CREXX_RXVM_JIT_GENERAL_HEADER");
            jit_general_header = !header || strcmp(header, "0") != 0;
#endif
            caller_loop = 0;
        } else if (enabled && strcmp(enabled, "call-region") == 0) {
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
            jit_call_region = jit_general = !previous_pending_interrupts;
#endif
            caller_loop = 0;
        } else if (enabled && strcmp(enabled, "recursive") == 0) {
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
            jit_general = !previous_pending_interrupts;
            jit_request.observe_recursive_calls = jit_general;
            const char *backedges = getenv("CREXX_RXVM_JIT_RECURSIVE_BACKEDGES");
            jit_general_header = backedges && strcmp(backedges, "1") == 0;
#endif
            caller_loop = 0;
        }
        jit_method_cache = enabled && strcmp(enabled, "methods") == 0;
        int methods = jit_method_cache ||
                      (enabled && strcmp(enabled, "methods-uncached") == 0);
        if (methods || loops || caller_loop || jit_fused || jit_general) {
            jit_sites = rxvm_jit_sites_create(jit_recursive_comparison);
            jit_generation = context->semantic_generation;
            jit_module_count = context->num_modules;
            if (jit_sites) {
                if (methods) jit_method_entry = &jit_request;
                jit_request.observe_backedges = loops || jit_fused || jit_general;
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
                if (jit_request.observe_recursive_calls)
                    jit_request.observe_backedges = jit_general_header;
                if (jit_request.observe_recursive_calls)
                    jit_request.recursive_probes = rxvm_jit_recursive_probes(jit_sites);
#endif
                if (jit_request.observe_backedges || jit_request.observe_recursive_calls)
                    jit_backedge = &jit_request;
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
                if (jit_call_region) {
                    jit_method_entry = &jit_request;
                    jit_backedge = NULL;
                }
#endif

                const char *handoff = getenv("CREXX_RXVM_JIT_CALL_HANDOFF");
                const char *profile = getenv("CREXX_RXVM_JIT_PROFILE");
                const char *reject_cache = getenv("CREXX_RXVM_JIT_REJECT_CACHE");
                if ((jit_fused || jit_general) && (!profile || !*profile) &&
                    (!reject_cache || strcmp(reject_cache, "0") != 0)) {
#ifdef CREXX_RXVM_JIT_REJECT_STORAGE
                    jit_request.rejected = rxvm_jit_sites_rejected_edges(jit_sites);
#else
                    memset(jit_rejected, 0, sizeof(jit_rejected));
                    jit_request.rejected = jit_rejected;
#endif
                    jit_request.reject_generation = jit_generation;
                    jit_request.reject_module_count = jit_module_count;
                }
                jit_call_boundary = (rxvm_jit_call_boundary) {
                    .sites = jit_sites, .request = &jit_request,
                    .generation = jit_generation, .module_count = jit_module_count,
                    .profile_enabled = profile && *profile,
                    .recursive_observation = profile && *profile
                        ? RXVM_JIT_RECURSIVE_OBSERVE_PROFILE : RXVM_JIT_RECURSIVE_OBSERVE_NONE,
                };
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
                if (jit_request.observe_recursive_calls)
                    jit_call_boundary.virtual_bank = rxvm_jit_virtual_create();
                jit_call_boundary.native_entries = rxvm_jit_call_entries(jit_sites);
                if (jit_call_boundary.virtual_bank && jit_call_boundary.native_entries) {
                    const rxvm_jit_call_entry_cache *cache = jit_call_boundary.native_entries;
                    if (!cache->filter_site) {
                        jit_native_call_entry = &jit_call_boundary;
                    } else if (cache->caller_module && cache->caller_module <= context->num_modules) {
                        const module *mod = context->modules[cache->caller_module - 1];
                        if (mod->execution_image && cache->call_pc < mod->segment.inst_size) {
                            jit_call_boundary.native_call_filter = mod->execution_image + cache->call_pc;
                            jit_native_call_entry = &jit_call_boundary;
                        }
                    }
                }
#endif
                if (caller_loop) jit_caller_loop = &jit_call_boundary;
                if (jit_method_cache && handoff && strcmp(handoff, "1") == 0)
                    jit_call_handoff = &jit_call_boundary;
            }
        }
    }
    jit_request_armed = (jit_backedge != NULL || jit_method_entry != NULL);
    handler_state.jit_backedge = jit_backedge;
    handler_state.jit_method_entry = jit_method_entry;
    handler_state.jit_call_handoff = jit_call_handoff;
    handler_state.jit_caller_loop = jit_caller_loop;
    handler_state.jit_native_call_entry = jit_native_call_entry;
    handler_state.jit_general_fault = NULL;
    handler_state.jit_auto = jit_auto;
#endif

    /* Find the program's entry point */
    DEBUG("Find program entry point\n");
    if (context->ext_proc) {
        procedure = context->ext_proc;
    } else {
        proc_runtime *unmarked_main = 0;
        for (mod_index = 0; mod_index < context->num_modules; mod_index++) {
            int i = context->modules[mod_index]->proc_head;
            while (i != -1) {
                proc_constant *definition =
                        (proc_constant *) (context->modules[mod_index]->segment.const_pool +
                                           i);
                if (definition->base.type == PROC_CONST &&
                    strcmp(definition->name, "main") == 0) {
                    proc_runtime *candidate = rxvm_get_module_runtime_procedure(
                            context->modules[mod_index], (size_t)i);
                    if (candidate && candidate->entry_state_kind ==
                                     RXBIN_ENTRY_PROGRAM_DEFAULT)
                        procedure = candidate;
                    else if (!unmarked_main) unmarked_main = candidate;
                    break;
                }
                i = definition->next;
            }
            if (procedure) break;
        }
        if (!procedure) procedure = unmarked_main;
    }

    if (!procedure) {
        DEBUG("main() not found\n");
        goto interprt_finished;
    }

    if (procedure->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT) {
        if (!context->program_entry_pending ||
            context->program_entry_depth != context->worker.execution_depth) {
            fprintf(stderr,
                    "ERROR: marked main requires checked program entry\n");
            rc = RXSIGNAL_INVALID_ARGUMENTS;
            goto interprt_finished;
        }
        context->program_entry_pending = 0;
    }

    DEBUG("Create first Stack Frame\n");
    if (context->ext_proc) {
        temp_frame = frame_f(procedure, context->ext_argc, 0, 0, context->ext_ret);
        if (!temp_frame) {
            fprintf(stderr, "PANIC - Unable to allocate stack frame\n");
            rc = RXSIGNAL_FAILURE;
            goto interprt_finished;
        }
        RXVM_INSTRUMENTATION_CALL(
                RXVM_PROFILE_CALL_EXTERNAL_ROOT, procedure, context->ext_argc,
                RXVM_PROFILE_FRAME_LAST_ACTIVATION, RXVM_PROFILE_CALL_SUCCESS,
                0, procedure->binarySpace->module->module_number,
                procedure->start, 0, 0);
        VM_ACTIVATE_FRAME(temp_frame, RXVM_TRANSITION_EXTERNAL_ENTRY);
        /* Arguments (passed as individual objects) */
        {
            int i;
            int a1 = procedure->binarySpace->globals + procedure->locals + 1;
            for (i = 0; i < context->ext_argc; i++) {
                current_frame->baselocals[a1 + i] = value_f();
#ifdef CREXX_VM_PROFILING
                rxvm_profile_mark_value_origin(
                        current_frame->baselocals[a1 + i],
                        RXVM_PROFILE_VALUE_ORIGIN_SCRATCH);
#endif
                current_locals[a1 + i] = current_frame->baselocals[a1 + i];
                RXVM_PANEL_COPY_ROLE(RXVM_PANEL_EXTERNAL_ARG_COPY);
                copy_value(current_frame->baselocals[a1 + i], context->ext_args[i]);
                RXVM_PANEL_COPY_ROLE(RXVM_PANEL_BODY_COPY);
            }
        }
    } else {
        temp_frame = frame_f(procedure, 1, 0, 0, 0);
        if (!temp_frame) {
            fprintf(stderr, "PANIC - Unable to allocate stack frame\n");
            rc = RXSIGNAL_FAILURE;
            goto interprt_finished;
        }
        RXVM_INSTRUMENTATION_CALL(
                RXVM_PROFILE_CALL_EXTERNAL_ROOT, procedure, 1,
                RXVM_PROFILE_FRAME_LAST_ACTIVATION, RXVM_PROFILE_CALL_SUCCESS,
                0, procedure->binarySpace->module->module_number,
                procedure->start, 0, 0);
        VM_ACTIVATE_FRAME(temp_frame, RXVM_TRANSITION_EXTERNAL_ENTRY);
        /* Arguments (passed in an array) */
        /* a0 is already set by frame_f() */
        /* a1 is the array  */
        {
            int i;
            int a1 = procedure->binarySpace->globals + procedure->locals + 1;
            arguments_array = value_f();
#ifdef CREXX_VM_PROFILING
            rxvm_profile_mark_value_origin(
                    arguments_array, RXVM_PROFILE_VALUE_ORIGIN_SCRATCH);
#endif
            current_frame->baselocals[a1] = arguments_array;
            current_locals[a1] = current_frame->baselocals[a1];
            set_num_attributes(current_frame->baselocals[a1], argc);

            for (i = 0; i < argc; i++) {
                RXVM_PANEL_COPY_ROLE(RXVM_PANEL_EXTERNAL_ARG_COPY);
                set_null_string(current_frame->baselocals[a1]->attributes[i], argv[i]);
                RXVM_PANEL_COPY_ROLE(RXVM_PANEL_BODY_COPY);
            }
        }
    }

    /* Load VM Plugins */
    DEBUG("Load VM Plugins\n");
    current_frame->decimal = (decplugin*)rxvmplugin_instance_set_get(
            &context->plugin_instances, RXVM_PLUGIN_DECIMAL);
    if (!current_frame->decimal) {
        printf("PANIC - No default decimal plugin\n");
        exit(255); // Documented 255 is for missing decimal plugin
    }
    current_frame->decimal_loaded_here = 0;

    // Set the numeric context of the decimal plugin
    current_frame->decimal->num_context = &current_frame->num_context;
    current_frame->decimal->syncNumericContext(current_frame->decimal);

    /* Start */
    DEBUG("Starting inst# %s-0x%x\n", procedure->binarySpace->module->name, (int) procedure->start);
    VM_SELECT_INDEX(procedure->start, RXVM_TRANSITION_EXTERNAL_ENTRY);
    if (procedure->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT ||
        context->initializer_entry_procedure == procedure) {
        /* The checked root must observe pending external events under its
         * freshly installed default policy before its first instruction can
         * change that policy. This is a one-time entry check, not a hot-loop
         * dispatch branch. */
        if (context->active.external_mailbox_claim)
            pending_interrupts |= context->active.external_mailbox_claim(
                    context->active.external_mailbox_owner);
        if (pending_interrupts && !current_frame->is_interrupt) goto INTERRUPT;
    }
    RXVM_SELECTED_DISPATCH();

    /* Instruction implementations */
    /* ----------------------------------------------------------------------------
     * The following shortcut macros are used in the instruction implementation
     *      op1R   address the first register operand
     *      op2R   address the second register operand
     *      op3R   address the third  register operand
     *      op4R   address the fourth register operand
     *
     *      op1RI  integer of first register operand
     *      op2RI  integer of second register operand
     *      op3RI  integer of third register operand
     *      op4RI  integer of fourth register operand
     *
     *      op1RF  float of first register operand
     *      op2RF  float of second register operand
     *      op3RF  float of third register operand
     *
     *      op1I   integer value of first operand (non-register value)
     *      op2I   integer value of second operand (non-register value)
     *      op3I   integer value of third  operand (non-register value)
     *
     *      op1F   float value of first operand (non-register value)
     *      op2F   float value of second operand (non-register value)
     *      op3F   float value of third  operand (non-register value)
     *
     *      CONV2INT(integer-result-variable,value-to-be-converted)
     *      CONV2FLOAT(float-result-variable,value-to-be-converted)
     * ----------------------------------------------------------------------------
     */

    /* Signal Interrupt Support - this is only used/called when interrupts are pending */
    START_INTERRUPT;
#ifdef RXVM_AUTO_JIT
    had_interrupt_visit = 1;
#endif
#if defined(RXVM_RESEARCH_JIT_SWITCH) && !defined(CREXX_RXVM_JIT_NO_GENERAL_ENTRY)
    /* A signal can replace the selected continuation, including by unwind. */
    jit_recursive_return_edge = NULL;
#endif
    if (context->active.external_mailbox_claim) {
        pending_interrupts |= context->active.external_mailbox_claim(
                context->active.external_mailbox_owner);
    }
    DEBUG("TRACE - SIGNAL FIRED - CHECK HANDLER\n");

    /* Also clear any pending signals that are ignored and also find the first signal which */
    /* is masked and pending - the first one is the highest priority */
    last_interrupt = 0;
    size_t diagnostic_address = SIZE_MAX;
    for (signal_code = 0; signal_code < RXSIGNAL_MAX - 1; signal_code++) {
        sig_atomic_t signal_mask = rxsignal_mask(signal_code + 1);
        if (pending_interrupts & signal_mask) {
            bin_code *signal_pc = (interrupted_pc && signal_code + 1 != RXSIGNAL_BREAKPOINT) ? interrupted_pc : pc;
            if (origin_override[signal_code + 1]) {
                origin_override[signal_code + 1] = 0;
            } else {
                last_interrupted_module[signal_code + 1] =
                        (rxinteger) current_module->module_number;
                last_interrupted_address[signal_code + 1] =
                        (rxinteger) VM_CANONICAL_INDEX(signal_pc);
            }
            if (diagnostic_owners[signal_code + 1].int_value)
                diagnostic_owners[signal_code + 1].int_value = 0;
            else value_zero(&diagnostic_owners[signal_code + 1]);
            if (current_frame->interrupt_table[signal_code].response == RXSIGNAL_RESPONSE_IGNORE) {
                DEBUG("TRACE - INTR IGNORE %s\n", interrupt_to_string(signal_code + 1));
                rxvm_signal_pending_and(&pending_interrupts, ~signal_mask);
                value_zero(&diagnostic_owners[signal_code + 1]);
            } else {
                last_interrupt = signal_code + 1;
                diagnostic_address = VM_CANONICAL_INDEX(signal_pc);
                break;
            }
        }
    }
    interrupted_pc = 0;

    if (!last_interrupt || last_interrupt >= RXSIGNAL_MAX) {
        /* No un-ignored interrupts pending */
        RXVM_INSTRUMENTATION_INTERRUPT_RESUME(0, current_module->module_number,
                                              VM_CANONICAL_INDEX(pc));
        RXVM_SELECTED_TARGET();
    }

#ifdef RXVM_AUTO_JIT
    if (auto_subcall) {
        rxvm_auto_host_env *aenv = auto_subcall->env;
        aenv->last_interrupted_module[last_interrupt] = last_interrupted_module[last_interrupt];
        aenv->last_interrupted_address[last_interrupt] = last_interrupted_address[last_interrupt];
        aenv->origin_override[last_interrupt] = 1;
        copy_value(&aenv->diagnostic_owners[last_interrupt], &diagnostic_owners[last_interrupt]);
        aenv->diagnostic_owners[last_interrupt].int_value = 1;
        clear_value(&diagnostic_owners[last_interrupt]);
        auto_subcall->child_frame->parent = NULL;
        auto_subcall->unwound_bottom = current_frame;
        auto_subcall->unwound_pc = pc;
        auto_subcall->needs_deopt = 1;
        goto auto_subcall_exit;
    }
#endif
#ifdef RXVM_RESEARCH_JIT_SWITCH
    /* An ignored signal kept the selected target. A delivered signal can
     * redirect or unwind it, so discard the unconsumed interpreted edge. */
    jit_request.target = NULL;
    jit_call_boundary.method = NULL;
#endif

    // Clear the interrupt
    if (last_interrupt != RXSIGNAL_BREAKPOINT) {
        // Breakpoints are not cleared
        rxvm_signal_pending_and(&pending_interrupts,
                                ~rxsignal_mask(last_interrupt));
    }

    // Handle the interrupt
    RXVM_INSTRUMENTATION_INTERRUPT_SELECT(last_interrupt,
                                          current_module->module_number,
                                          VM_CANONICAL_INDEX(pc));
    RXVM_INSTRUMENTATION_INTERRUPT_ENTRY(last_interrupt,
                                         current_module->module_number,
                                         VM_CANONICAL_INDEX(pc));
    interrupt_entry signal_handler = current_frame->interrupt_table[last_interrupt - 1];
    if ((signal_handler.response == RXSIGNAL_RESPONSE_CALL ||
         signal_handler.response == RXSIGNAL_RESPONSE_CALL_ACTION ||
         signal_handler.response == RXSIGNAL_RESPONSE_CALL_BRANCH) &&
        signal_handler.function &&
        signal_handler.function->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS,
                       "Program entry cannot be called as a signal handler")
        RXVM_SELECTED_DISPATCH();
    }
    /* CALL handlers can retain their raw argument and relay it later, just as
     * BRV handlers retain the wrapper. Capture before either can publish it. */
    diagnostic_capture(context, current_frame, diagnostic_address, &diagnostic_owners[last_interrupt]);
    if (signal_handler.response == RXSIGNAL_RESPONSE_BRANCH ||
        signal_handler.response == RXSIGNAL_RESPONSE_BRANCH_VALUE ||
        signal_handler.response == RXSIGNAL_RESPONSE_CALL_BRANCH) {
        rxvm_region_departure departure;
        if (!rxvm_region_departure_prepare(current_frame, signal_handler.frame,
                current_module->module_number, diagnostic_address,
                signal_handler.jump, &departure)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_RXBIN_CORRUPTION,
                                          "Invalid inline signal departure");
        }
        if (!rxsignal_restore_branch_call_argument_mapping(
                current_frame, &signal_handler, (rxinteger)current_module->module_number,
                (rxinteger)diagnostic_address RXVM_PROFILE_UNWIND_STATE)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_RXBIN_CORRUPTION,
                                          "Invalid interrupted call mapping");
        }
        VM_ACTIVATE_FRAME(rxsignal_unwind_to_frame(context, current_frame, signal_handler.frame,
                last_interrupt, last_interrupted_module[last_interrupt],
                last_interrupted_address[last_interrupt], interrupt_object[last_interrupt],
                &diagnostic_owners[last_interrupt] RXVM_PROFILE_UNWIND_STATE),
                          RXVM_TRANSITION_INTERRUPT_ENTRY);
        if (!rxsignal_unwind_handler_stack_to(current_frame, signal_handler.stack_marker)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_RXBIN_CORRUPTION,
                                          "Invalid signal save marker");
        }
        rxvm_region_departure_apply(current_frame, &departure);
    }
    switch (signal_handler.response) {

        case RXSIGNAL_RESPONSE_HALT:
            /* Halt */
            DEBUG("TRACE - INTR HANDLER -> HALT %s\n", interrupt_to_string(last_interrupt));
            /* Print error message to stderr */
            if (!rxvm_capture_callback_signal(context, (int)last_interrupt,
                                               &diagnostic_owners[last_interrupt],
                                               interrupt_object[last_interrupt],
                                               last_interrupted_module[last_interrupt],
                                               last_interrupted_address[last_interrupt]) &&
                !rxvm_checked_initializer_fault(context, last_interrupt,
                    last_interrupted_module[last_interrupt],
                    last_interrupted_address[last_interrupt], interrupt_object[last_interrupt],
                    &diagnostic_owners[last_interrupt])) {
                if (interrupt_object[last_interrupt]->string_length) {
                    fprintf(stderr, "PANIC: %.*s (SIGNAL %s)\n", (int)(interrupt_object[last_interrupt]->string_length), interrupt_object[last_interrupt]->string_value, interrupt_to_string(last_interrupt));
                } else {
                    fprintf(stderr, "PANIC: (SIGNAL %s)\n", interrupt_to_string(last_interrupt));
                }
                print_runtime_panic_location(context,
                                             last_interrupted_module[last_interrupt],
                                             last_interrupted_address[last_interrupt]);
                print_runtime_diagnostic_callers(context, current_frame, diagnostic_address, &diagnostic_owners[last_interrupt]);
            }
            rc = (int)last_interrupt;
            RXVM_INSTRUMENTATION_INTERRUPT_TERMINAL(last_interrupt,
                                                    current_module->module_number,
                                                    VM_CANONICAL_INDEX(pc));
            goto interprt_finished;

        case RXSIGNAL_RESPONSE_SILENT_HALT:
            rxvm_checked_initializer_fault(context, last_interrupt,
                    last_interrupted_module[last_interrupt],
                    last_interrupted_address[last_interrupt], interrupt_object[last_interrupt],
                    &diagnostic_owners[last_interrupt]);
            /* Silent Halt */
            DEBUG("TRACE - INTR HANDLER -> SILENT HALT %s\n", interrupt_to_string(last_interrupt));
            rc = 0;
            RXVM_INSTRUMENTATION_INTERRUPT_TERMINAL(last_interrupt,
                                                    current_module->module_number,
                                                    VM_CANONICAL_INDEX(pc));
            goto interprt_finished;

        case RXSIGNAL_RESPONSE_CALL_BRANCH:
            DEBUG("TRACE - INTR HANDLER -> SET BRANCH FOR CALL RETURN ");
            VM_SELECT_INDEX(signal_handler.jump, RXVM_TRANSITION_INTERRUPT_ENTRY);
            pc = next_pc;
            // Fall through to CALL

        case RXSIGNAL_RESPONSE_CALL_ACTION:
        case RXSIGNAL_RESPONSE_CALL: {
            /* Call */
            proc_runtime *intr_function = signal_handler.function;
            char action_aware = signal_handler.response == RXSIGNAL_RESPONSE_CALL_ACTION;
            DEBUG("TRACE - INTR HANDLER -> CALL %s->%s()\n", interrupt_to_string(last_interrupt), intr_function->name);

            if (intr_function->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT) {
                SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS,
                               "Program entry cannot be called as a signal handler")
                RXVM_SELECTED_DISPATCH();
            }

            if (intr_function->start == SIZE_MAX) {
                RXVM_INSTRUMENTATION_CALL(
                        intr_function->binarySpace
                            ? RXVM_PROFILE_CALL_SIGNAL_BYTECODE
                            : RXVM_PROFILE_CALL_SIGNAL_NATIVE,
                        intr_function, 1, RXVM_PROFILE_FRAME_NONE_FAILED,
                        RXVM_PROFILE_CALL_UNRESOLVED, current_frame,
                        current_module->module_number, VM_CANONICAL_INDEX(pc),
                        0, 0);
                SET_SIGNAL_MSG(RXSIGNAL_FUNCTION_NOT_FOUND, "Exception handler not exposed/linked")
                RXVM_SELECTED_DISPATCH();
            }

            /* Populate the interrupt argument object */
            rxsignal_populate_raw_interrupt(interrupt_arg,
                                            last_interrupt,
                                            last_interrupted_module[last_interrupt],
                                            last_interrupted_address[last_interrupt],
                                            interrupt_object[last_interrupt],
                                            &diagnostic_owners[last_interrupt]);

            if (intr_function->binarySpace == 0) {
                /* This is a native plugin function */
                RXVM_INSTRUMENTATION_CALL(
                        RXVM_PROFILE_CALL_SIGNAL_NATIVE, intr_function, 1,
                        RXVM_PROFILE_FRAME_NO_CHILD_NATIVE,
                        RXVM_PROFILE_CALL_SUCCESS, current_frame,
                        current_module->module_number, VM_CANONICAL_INDEX(pc),
                        0, 0);
                RXVM_INSTRUMENTATION_NATIVE_BEGIN(intr_function);
                {
                    rxvm_invocation_boundary *saved_boundary = context->active.invocation_boundary;
                    rxvm_diagnostic_callout_scope diagnostic_scope;
                    context->active.invocation_boundary = NULL;
                    diagnostic_callout_enter(&diagnostic_scope, context, current_frame,
                            (rxinteger)current_module->module_number,
                            (rxinteger)VM_CANONICAL_INDEX(pc), 0);
                    rxvm_call_native_procedure(intr_function, 1, &interrupt_arg,
                                               0, signal_value);
                    diagnostic_callout_leave(&diagnostic_scope);
                    context->active.invocation_boundary = saved_boundary;
                }
                RXVM_INSTRUMENTATION_NATIVE_END();
                value_zero(&diagnostic_owners[last_interrupt]);
                if (signal_value->int_value > RXSIGNAL_NONE && signal_value->int_value < RXSIGNAL_MAX) {
                    if (signal_value->string_length) {
                        SET_SIGNAL_MSG(signal_value->int_value, signal_value->string_value)
                    } else {
                        SET_SIGNAL(signal_value->int_value)
                    }
                    rxvm_signal_diagnostic_copy(&diagnostic_owners[signal_value->int_value], signal_value);
                    diagnostic_owners[signal_value->int_value].int_value = diagnostic_has_owner(signal_value);
                }
                RXVM_REAPER_SAFEPOINT();
                RXVM_SELECTED_DISPATCH();
            } else {
                /* A CREXX Procedure */
                if (action_aware) value_zero(interrupt_action_value);
                temp_frame = frame_f(intr_function, 1, current_frame, pc, action_aware ? interrupt_action_value : 0);
                if (!temp_frame) {
                    RXVM_INSTRUMENTATION_CALL(
                            RXVM_PROFILE_CALL_SIGNAL_BYTECODE, intr_function, 1,
                            RXVM_PROFILE_FRAME_NONE_FAILED,
                            RXVM_PROFILE_CALL_FRAME_FAILED, current_frame,
                            current_module->module_number,
                            VM_CANONICAL_INDEX(pc), 0, 0);
                    SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Unable to allocate stack frame")
                    RXVM_SELECTED_DISPATCH();
                }
                RXVM_INSTRUMENTATION_CALL(
                        RXVM_PROFILE_CALL_SIGNAL_BYTECODE, intr_function,
                        temp_frame->number_args,
                        RXVM_PROFILE_FRAME_LAST_ACTIVATION,
                        RXVM_PROFILE_CALL_SUCCESS, current_frame,
                        current_module->module_number, VM_CANONICAL_INDEX(pc),
                        0, 0);
                /* Prepare dispatch to procedure as early as possible */
                VM_ACTIVATE_FRAME(temp_frame, RXVM_TRANSITION_INTERRUPT_ENTRY);
                VM_SELECT_INDEX(intr_function->start, RXVM_TRANSITION_INTERRUPT_ENTRY);


                /* Interrupt being handled */
                current_frame->is_interrupt = last_interrupt;
                current_frame->is_interrupt_action = action_aware;
                current_frame->signal_parent_address =
                        signal_handler.response == RXSIGNAL_RESPONSE_CALL_BRANCH
                        ? signal_handler.jump : diagnostic_address;

                /* Argument */
                size_t arg_index = intr_function->binarySpace->globals + intr_function->locals + 1;
                current_frame->baselocals[arg_index] = current_locals[arg_index] = interrupt_arg;

                /* DISPATCH goes the interrupt handler */
                RXVM_SELECTED_DISPATCH();
            }
        }

        case RXSIGNAL_RESPONSE_BRANCH:
            DEBUG("TRACE - INTR HANDLER -> BRANCH %s\n", interrupt_to_string(last_interrupt));
            VM_SELECT_INDEX(signal_handler.jump, RXVM_TRANSITION_INTERRUPT_ENTRY);
            value_zero(&diagnostic_owners[last_interrupt]);
            RXVM_SELECTED_DISPATCH();

        case RXSIGNAL_RESPONSE_BRANCH_VALUE:
            DEBUG("TRACE - INTR HANDLER -> BRANCH VALUE %s\n", interrupt_to_string(last_interrupt));
            rxsignal_populate_raw_interrupt(interrupt_arg,
                                            last_interrupt,
                                            last_interrupted_module[last_interrupt],
                                            last_interrupted_address[last_interrupt],
                                            interrupt_object[last_interrupt],
                                            &diagnostic_owners[last_interrupt]);
            rxsignal_populate_runtime_signal(current_locals[signal_handler.value_register], interrupt_arg);
            value_zero(&diagnostic_owners[last_interrupt]);
            VM_SELECT_INDEX(signal_handler.jump, RXVM_TRANSITION_INTERRUPT_ENTRY);
            RXVM_SELECTED_DISPATCH();

        case RXSIGNAL_RESPONSE_IGNORE:
            /* Ignore - Should never get here */
            DEBUG("*ERROR* TRACE INTR HANDLER -> IGNORE (SHOULD NOT GET HERE) %s\n", interrupt_to_string(last_interrupt));
            RXVM_SELECTED_TARGET();
    }

    /* Should never get here */
    RXVM_SELECTED_TARGET();

#ifdef RXVM_RESEARCH_JIT_SWITCH
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
rxvm_jit_enter_general:
    {
        rxvm_jit_general_result resume = {0};
        const int recursive = jit_site->region.recursive != NULL;
        rxvm_jit_general_result_kind result = recursive ?
                rxvm_jit_execute_recursive(jit_site, context, current_frame, &jit_poll,
                    interrupt_object, diagnostic_owners, work1, &jit_call_boundary, &resume) :
                rxvm_jit_execute_general(jit_site, context, current_frame, &jit_poll, interrupt_object,
                    diagnostic_owners, work1, jit_call_boundary.profile_enabled, &resume);
        if (jit_recursive_return_edge) {
            if (jit_recursive_return_site == jit_site && result == RXVM_JIT_GENERAL_FINISHED &&
                resume.profiled_work && jit_recursive_return_edge->rejoined_returns < UINT64_MAX)
                ++jit_recursive_return_edge->rejoined_returns;
            jit_recursive_return_edge = NULL;
        }
        if (result == RXVM_JIT_GENERAL_RETRY) {
            if (jit_call_boundary.profile_enabled) rxvm_jit_site_guard(jit_site);
            rxvm_jit_loop_restore(jit_site);
            goto rxvm_jit_interpret;
        }
        if (result == RXVM_JIT_GENERAL_INVALID) {
            if (resume.frame && resume.frame != current_frame)
                VM_ACTIVATE_FRAME(resume.frame, RXVM_TRANSITION_CALL);
            fprintf(stderr, "PANIC - Invalid native RXVM general continuation\n");
            rc = RXSIGNAL_FAILURE;
            goto interprt_finished;
        }
        if (resume.frame != current_frame) {
            if (resume.outcome == RXVM_JIT_RECURSIVE_RETURNED) {
                VM_ACTIVATE_FRAME(resume.frame, RXVM_TRANSITION_RETURN);
            } else {
                VM_ACTIVATE_FRAME(resume.frame, RXVM_TRANSITION_CALL);
            }
        } else if (resume.outcome == RXVM_JIT_EXIT_GUARD &&
                   resume.pc == jit_site->region.header_pc) {
            rxvm_jit_loop_restore(jit_site);
        }
        if (resume.retry_instruction) {
            bin_code *retry = VM_EXECUTION_POINTER(resume.pc);
            if (retry->instruction.opcode == RXVM_PRIVATE_JIT_LOOP) {
                const rxvm_jit_site *installed =
                        rxvm_jit_loop_installed(jit_sites, current_frame->procedure, retry);
                if (installed) rxvm_jit_loop_restore(installed);
            }
        }
        if (resume.outcome == RXVM_JIT_EXIT_SIGNAL) {
            /* Apply the already executed helper's fault before selecting its
             * successor. This can release any previous signal payload. */
            pc = resume.fault_pc;
            VM_SELECT_POINTER(resume.next_pc, RXVM_TRANSITION_SEQUENTIAL);
            if (resume.fault.has_message) {
                SET_SIGNAL_MSG(resume.fault.code, resume.fault.payload.string_value);
            } else {
                SET_SIGNAL(resume.fault.code);
            }
            clear_value(&resume.fault.payload);
        } else if (resume.outcome == RXVM_JIT_RECURSIVE_RETURNED) {
            VM_SELECT_INDEX(resume.pc, RXVM_TRANSITION_RETURN);
            if (jit_call_boundary.profile_enabled &&
                next_pc->instruction.opcode == RXVM_PRIVATE_JIT_LOOP) {
                jit_recursive_return_site = rxvm_jit_loop_installed(jit_sites,
                        current_frame->procedure, next_pc);
                jit_recursive_return_edge = rxvm_jit_recursive_return_edge(jit_site,
                        jit_recursive_return_site);
            }
        } else {
            VM_SELECT_INDEX(resume.pc, RXVM_TRANSITION_SEQUENTIAL);
        }
        RXVM_OWNER_DISPATCH();
    }
#endif

rxvm_jit_enter_method:
    {
        const rxvm_jit_region *region = &jit_site->region;
        rxvm_jit_state state = {0};
        int prepared = region->kind == RXVM_JIT_METHOD_TRACE &&
                rxvm_jit_prepare_method(current_frame, region->method, &state,
                                       &pending_interrupts);
        if (jit_method_from_call && jit_call_boundary.profile_enabled)
            rxvm_jit_method_record_handoff(jit_site, prepared);
        if (!prepared) {
            rxvm_jit_site_guard(jit_site);
            goto rxvm_jit_interpret;
        }

        uint32_t outcome = jit_site->program.entry(
                &state, rxvm_jit_poll_pending, &jit_poll);
        if (state.exit_pc >= current_binary_space->inst_size ||
            !rxvm_jit_valid_method_exit(region, outcome, &state)) {
            /* The generated code wrote live frame storage. There is no
             * rollback or replay after an invalid continuation. */
            rxvm_jit_site_record(jit_site, RXVM_JIT_EXIT_GUARD, NULL);
            fprintf(stderr, "PANIC - Invalid native RXVM method continuation\n");
            rc = RXSIGNAL_FAILURE;
            goto interprt_finished;
        }
        rxvm_jit_site_record(jit_site, outcome, &state);
        VM_SELECT_INDEX(state.exit_pc, RXVM_TRANSITION_BRANCH);
        RXVM_OWNER_DISPATCH();
    }

rxvm_jit_enter:
    {
        const rxvm_jit_region *region = &jit_site->region;
        int attribute_prefix = region->kind == RXVM_JIT_ATTRIBUTE_PREFIX;
        rxvm_jit_state state = {0};
        value *written = NULL;

        if (attribute_prefix) {
            written = rxvm_jit_prepare_attribute_prefix(current_frame, region,
                                                       &state);
        } else if (region->kind == RXVM_JIT_SIGNAL_LOOP) {
            written = rxvm_jit_locate_owned_integer(current_frame,
                                                  region->iv_reg);
            if (written) state.iv = written->int_value;
        }
        if (!written) {
            rxvm_jit_site_guard(jit_site);
            goto rxvm_jit_interpret;
        }

        uint32_t outcome = jit_site->program.entry(
                &state, rxvm_jit_poll_pending, &jit_poll);
        int valid = attribute_prefix
                ? rxvm_jit_valid_attribute_exit(region, outcome, &state)
                : rxvm_jit_valid_exit(region, outcome, state.exit_pc);
        if (!valid) {
            rxvm_jit_site_record(jit_site, RXVM_JIT_EXIT_GUARD, NULL);
            goto rxvm_jit_interpret;
        }
        rxvm_jit_site_record(jit_site, outcome, &state);
        if (attribute_prefix) {
            if (state.completed) set_int(written, state.condition);
            if (state.completed == 3) {
                /* MINLINKATTR1 rebinds the live register only. The canonical
                 * MKREF that follows owns the identity and lifetime checks. */
                current_locals[region->destination_reg] = state.selected;
            }
        } else if (state.iterations) {
            set_int(written, state.iv);
        }

        /* The edge was consumed before entry. This handoff is outside the
         * interpreted branch hook, including a guard back to the header. */
        if (outcome == RXVM_JIT_EXIT_SIGNAL) {
            pc = VM_EXECUTION_POINTER(state.exit_pc);
            VM_ADVANCE(2);
            SET_SIGNAL_PAYLOAD_FROM_NAME(op1S->string, op1S->string_len, op2R);
        } else {
            VM_SELECT_INDEX(state.exit_pc, RXVM_TRANSITION_BRANCH);
        }
        RXVM_OWNER_DISPATCH();
    }

rxvm_jit_retire:
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
    jit_recursive_return_edge = NULL;
#endif
    /* Any installed opcode is restored before releasing its native entry. */
    if (jit_recursive_comparison->path)
        rxvm_jit_recursive_comparison_retire(jit_sites, jit_recursive_comparison, 1);
    else
        rxvm_jit_sites_destroy(jit_sites);
    jit_sites = NULL;
    jit_request.target = NULL;
    jit_request.rejected = NULL;
    jit_request.recursive_probes = NULL;
    jit_backedge = NULL;
    jit_method_entry = NULL;
    jit_call_boundary.sites = NULL;
    jit_call_boundary.method = NULL;
    jit_call_boundary.caller = NULL;
    jit_call_handoff = NULL;
    jit_caller_loop = NULL;
    jit_native_call_entry = NULL;
    jit_fused = 0;
    jit_general = 0;
    jit_request_armed = 0;
    if (jit_auto) {
        rxvm_jit_auto_destroy(jit_auto);
        jit_auto = NULL;
    }
    handler_state.jit_backedge = NULL;
    handler_state.jit_method_entry = NULL;
    handler_state.jit_call_handoff = NULL;
    handler_state.jit_caller_loop = NULL;
    handler_state.jit_native_call_entry = NULL;
    handler_state.jit_auto = NULL;
    goto rxvm_jit_interpret;

#ifdef RXVM_JIT_TRANSITION_REQUEST
rxvm_jit_deliver_request:
#else
CASE_START:
    if (__builtin_expect(jit_request_armed, 0) && jit_request.target)
#endif
    {
        const bin_code *selected = jit_request.target;
        const rxvm_jit_site *handoff = jit_call_handoff ? jit_call_boundary.method : NULL;
        jit_request.target = NULL;
        if (handoff) jit_call_boundary.method = NULL;

        if (jit_generation != context->semantic_generation ||
            jit_module_count != context->num_modules || context->link_dirty) {
            goto rxvm_jit_retire;
        } else if (selected == pc && jit_request.frame == current_frame &&
                   jit_request.image == current_execution_base &&
                   !current_frame->is_interrupt && !context->debug_mode) {
            if (pending_interrupts) goto INTERRUPT;
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
            if (jit_request.call_source) {
                const bin_code *call_source = jit_request.call_source;
                jit_request.call_source = NULL;
                rxvm_jit_recursive_probe *probe =
                        rxvm_jit_recursive_probe_slot(&jit_request, current_frame->procedure);
                probe->procedure = current_frame->procedure;
                probe->skip = rxvm_jit_recursive_visit(jit_sites, current_frame,
                        call_source, RXVM_PRIVATE_JIT_LOOP, &jit_request.recursive_probes);
                if (!jit_request.recursive_probes && jit_recursive_comparison->patches) {
                    jit_call_boundary.recursive_observation = RXVM_JIT_RECURSIVE_OBSERVE_FIRST_ENTRY;
                    jit_call_boundary.recursive_witness = &jit_recursive_comparison->entered;
                }
                if (pending_interrupts) goto INTERRUPT;
                goto rxvm_jit_interpret;
            }
            if (jit_call_region) {
                if (current_frame->parent &&
                    rxvm_jit_call_region_visit(jit_sites, current_frame->parent->procedure,
                            current_frame->procedure, current_frame->return_pc, RXVM_PRIVATE_JIT_LOOP)) {
                    jit_method_entry = NULL;
                    handler_state.jit_method_entry = NULL;
                }
                if (pending_interrupts) goto INTERRUPT;
                goto rxvm_jit_interpret;
            }
#endif
            if (jit_method_entry) {
                jit_method_from_call = handoff != NULL;
                if (handoff) {
                    jit_site = handoff;
                } else if (jit_method_cache && current_frame->parent) {
                    jit_site = rxvm_jit_method_visit_at_call(jit_sites,
                            current_frame->parent->procedure, current_frame->return_pc,
                            current_module, current_frame->procedure,
                            VM_CANONICAL_INDEX(pc));
                } else {
                    jit_site = rxvm_jit_method_visit(jit_sites, current_module,
                            current_frame->procedure, VM_CANONICAL_INDEX(pc));
                }
            } else if (pc->instruction.opcode != RXVM_PRIVATE_JIT_LOOP) {
                size_t target_pc = VM_CANONICAL_INDEX(pc);
                int refused = 0;
                jit_site = rxvm_jit_site_visit(jit_sites, current_module,
                        current_frame->procedure, jit_request.source_pc,
                        target_pc, jit_request.rejected ? &refused : NULL);
                if (refused) {
                    rxvm_jit_rejected_edge *slot = rxvm_jit_rejected_slot(
                            &jit_request, jit_request.source_pc, target_pc);
                    *slot = (rxvm_jit_rejected_edge) {
                        .procedure = current_frame->procedure,
                        .image = current_execution_base,
                        .latch = VM_EXECUTION_POINTER(jit_request.source_pc),
                        .target = pc,
                    };
                }
            } else goto rxvm_jit_interpret;
            /* A signal can arrive while compiling a newly hot site. */
            if (pending_interrupts) goto INTERRUPT;
            if (jit_site) {
                if (jit_method_entry) goto rxvm_jit_enter_method;
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
                if (jit_general) {
                    if (jit_general_header &&
                        rxvm_jit_loop_install(jit_sites, jit_site, pc, RXVM_PRIVATE_JIT_LOOP))
                        goto rxvm_jit_interpret;
                    goto rxvm_jit_enter_general;
                }
#endif
                if (jit_fused) {
                    rxvm_jit_loop_install(jit_sites, jit_site, pc, RXVM_PRIVATE_JIT_LOOP);
                    goto rxvm_jit_interpret;
                }
                goto rxvm_jit_enter;
            }
        }
    }
rxvm_jit_interpret:
    switch ((instructions)(pc->instruction.opcode)) {
    case RXVM_PRIVATE_JIT_LOOP: {
        if ((jit_fused || jit_general) && !rxvm_jit_current_call_boundary(&jit_call_boundary, context))
            goto rxvm_jit_retire;
        const rxvm_jit_site *site = (jit_fused || jit_general) ?
                rxvm_jit_loop_installed(jit_sites, current_frame->procedure, pc) : NULL;
        if (!site) {
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
            jit_recursive_return_edge = NULL;
#endif
            /* A nested run can encounter the outer owner's patched word. */
            *pc = *VM_CANONICAL_POINTER(VM_CANONICAL_INDEX(pc));
            goto rxvm_jit_interpret;
        }
        if (current_frame->is_interrupt || context->debug_mode) {
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
            jit_recursive_return_edge = NULL;
#endif
            rxvm_jit_loop_restore(site);
            goto rxvm_jit_interpret;
        }
        if (pending_interrupts) goto INTERRUPT;

        const rxvm_jit_region *region = &site->region;
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
        if (region->kind == RXVM_JIT_GENERAL_LOOP) {
            jit_site = site;
            goto rxvm_jit_enter_general;
        }
#endif
        rxvm_jit_fused_guard_reason guard_reason;
        stack_frame *callee = rxvm_jit_fused_reserve(context, current_frame, region,
                                                   current_execution_base, &guard_reason);
        if (!callee) {
            rxvm_jit_fused_guard(site, guard_reason);
            rxvm_jit_loop_restore(site);
            goto rxvm_jit_interpret;
        }
        rxvm_jit_fused_run run = {
            .vm = context, .caller = current_frame, .callee = callee, .region = region,
        };
        rxvm_jit_state state = {
            .locals = current_locals, .base_locals = current_frame->baselocals,
            .pending = &pending_interrupts, .fused_locals = callee->locals,
            .fused_base_locals = callee->baselocals, .fused_opaque = &run,
            .fused_step = rxvm_jit_fused_step_vm,
            .fused_caller_reference_lifetimes = &current_frame->reference_lifetime_flags,
            .fused_active_depth = &run.in_callee,
        };
        uint32_t outcome = site->program.entry(&state, rxvm_jit_poll_pending, &jit_poll);
        stack_frame *resume_frame = run.in_callee == 2 ? run.abs :
                run.in_callee == 1 ? callee : current_frame;
        if (!resume_frame || state.fused_in_callee != (unsigned)run.in_callee ||
            state.exit_pc >= resume_frame->procedure->binarySpace->inst_size ||
            !rxvm_jit_valid_fused_exit(region, outcome, &state) ||
            (run.reference_oom && (run.in_callee || outcome != RXVM_JIT_EXIT_GUARD ||
                                   state.exit_pc != region->exit_pc))) {
            if (run.abs) free_frame(run.abs);
            free_frame(callee);
            rxvm_jit_fused_record(site, RXVM_JIT_EXIT_GUARD, NULL, 0);
            fprintf(stderr, "PANIC - Invalid native RXVM fused continuation\n");
            rc = RXSIGNAL_FAILURE;
            goto interprt_finished;
        }
        if (jit_call_boundary.profile_enabled)
            rxvm_jit_fused_record(site, run.reference_oom ? RXVM_JIT_EXIT_SIGNAL : outcome,
                                  &state, run.in_callee);
        if (run.abs && run.in_callee < 2) free_frame(run.abs);
        if (run.in_callee) {
            VM_ACTIVATE_FRAME(resume_frame, RXVM_TRANSITION_CALL);
            rxvm_restore_frame_numeric_context(resume_frame);
        } else {
            free_frame(callee);
            /* A pending event leaves via the owner before this header can run
             * again. A representation guard needs an interpreted retry. */
            if (outcome == RXVM_JIT_EXIT_GUARD && state.exit_pc == region->header_pc)
                rxvm_jit_loop_restore(site);
        }
        if (run.reference_oom) {
            /* The failed allocator ran once. Deliver the original MKREF
             * signal before its successor without retrying the mutation. */
            pc = VM_EXECUTION_POINTER(state.exit_pc);
            VM_ADVANCE(2);
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
        } else {
            VM_SELECT_INDEX(state.exit_pc, RXVM_TRANSITION_SEQUENTIAL);
        }
        RXVM_OWNER_DISPATCH();
    }
#else
START_OF_INSTRUCTIONS
#endif

#ifdef NTHREADED
#undef END_OF_INSTRUCTIONS
#if RXVM_HANDLER_USE_POINTER_FACADE
#define END_OF_INSTRUCTIONS \
    default: SET_SIGNAL(RXSIGNAL_UNKNOWN_INSTRUCTION); DISPATCH; }
#else
#define END_OF_INSTRUCTIONS default: goto rxvm_handler_call; }
#endif
#endif

#ifdef RXVM_JIT_TRANSITION_REQUEST
#undef DISPATCH
/* Retire the originating instruction before delivering the request. The
 * normal interrupt route owns any pending event and the selected bytecode. */
#define DISPATCH                                                               \
    do {                                                                       \
        RXVM_DISPATCH_PREPARE();                                               \
        if (pending_interrupts && !current_frame->is_interrupt)                \
            goto INTERRUPT;                                                    \
        if (jit_request_selected) goto rxvm_jit_deliver_request;                \
        VM_DISPATCH_TARGET();                                                  \
    } while (0)
#endif

#if RXVM_HANDLER_USE_POINTER_FACADE
#define RXVM_HANDLER(name_, ...)                                               \
        START_INSTRUCTION(name_)                                              \
        RXVM_EMIT_HANDLER(name_, RXVM_JIT_HANDLER_LOCAL() __VA_ARGS__);
#ifdef NTHREADED
#define RXVM_PRIVATE_HANDLER(name_, dispatch_opcode_, profile_opcode_, ...)     \
        case dispatch_opcode_:                                                 \
            RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(                            \
                    current_module->module_number, VM_CANONICAL_INDEX(pc),      \
                    profile_opcode_, RXVM_HANDLER_IS_INLINE(name_));            \
            RXVM_EMIT_HANDLER(name_, RXVM_JIT_HANDLER_LOCAL() __VA_ARGS__);
#else
#define RXVM_PRIVATE_HANDLER(name_, dispatch_opcode_, profile_opcode_, ...)     \
        name_:                                                                 \
            RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(                            \
                    current_module->module_number, VM_CANONICAL_INDEX(pc),      \
                    profile_opcode_, RXVM_HANDLER_IS_INLINE(name_));            \
            RXVM_EMIT_HANDLER(name_, RXVM_JIT_HANDLER_LOCAL() __VA_ARGS__);
#endif
#else
#define RXVM_OWNER_HANDLER_INLINE(name_, ...)                                 \
        START_INSTRUCTION(name_)                                              \
        RXVM_HANDLER_EMIT_INLINE(name_, RXVM_JIT_HANDLER_LOCAL() __VA_ARGS__);
#define RXVM_OWNER_HANDLER_OUTLINE(name_, ...)
#define RXVM_OWNER_HANDLER_SELECT_INNER(policy_) \
        RXVM_OWNER_HANDLER_ ## policy_
#define RXVM_OWNER_HANDLER_SELECT(policy_) \
        RXVM_OWNER_HANDLER_SELECT_INNER(policy_)
#define RXVM_OWNER_HANDLER(name_, ...)                                        \
        RXVM_OWNER_HANDLER_SELECT(RXVM_HANDLER_POLICY(name_))(name_, __VA_ARGS__)

#define RXVM_HANDLER(name_, ...)                                               \
        RXVM_OWNER_HANDLER(name_, __VA_ARGS__)
#ifdef NTHREADED
#define RXVM_OWNER_PRIVATE_INLINE(name_, dispatch_opcode_, profile_opcode_, ...) \
        case dispatch_opcode_:                                                 \
            RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(                            \
                    current_module->module_number, VM_CANONICAL_INDEX(pc),      \
                    profile_opcode_, RXVM_HANDLER_IS_INLINE(name_));            \
            RXVM_HANDLER_EMIT_INLINE(name_, RXVM_JIT_HANDLER_LOCAL() __VA_ARGS__);
#else
#define RXVM_OWNER_PRIVATE_INLINE(name_, dispatch_opcode_, profile_opcode_, ...) \
        name_:                                                                 \
            RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(                            \
                    current_module->module_number, VM_CANONICAL_INDEX(pc),      \
                    profile_opcode_, RXVM_HANDLER_IS_INLINE(name_));            \
            RXVM_HANDLER_EMIT_INLINE(name_, RXVM_JIT_HANDLER_LOCAL() __VA_ARGS__);
#endif
#define RXVM_OWNER_PRIVATE_OUTLINE(name_, dispatch_opcode_, profile_opcode_, ...)
#define RXVM_OWNER_PRIVATE_SELECT_INNER(policy_) \
        RXVM_OWNER_PRIVATE_ ## policy_
#define RXVM_OWNER_PRIVATE_SELECT(policy_) \
        RXVM_OWNER_PRIVATE_SELECT_INNER(policy_)
#define RXVM_PRIVATE_HANDLER(name_, dispatch_opcode_, profile_opcode_, ...)     \
        RXVM_OWNER_PRIVATE_SELECT(RXVM_HANDLER_POLICY(name_))(                  \
                name_, dispatch_opcode_, profile_opcode_, __VA_ARGS__)
#endif

#ifdef RXVM_RESEARCH_JIT_SWITCH
#ifndef CREXX_RXVM_JIT_NO_BACKEDGE
#undef RXVM_CONTROL_FLOW_SAFEPOINT
#define RXVM_CONTROL_FLOW_SAFEPOINT(target_, reason_)                         \
    RXVM_JIT_SELECT_BACKEDGE(jit_auto, jit_backedge, target_, reason_)
#endif
#undef RXVM_METHOD_ENTRY_SAFEPOINT
#define RXVM_METHOD_ENTRY_SAFEPOINT() RXVM_JIT_SELECT_METHOD_ENTRY(jit_method_entry)
#undef RXVM_CALL1_HANDOFF_SAFEPOINT
#define RXVM_CALL1_HANDOFF_SAFEPOINT() RXVM_JIT_TRY_CALL1_HANDOFF(jit_call_handoff)
#undef RXVM_CALLER_LOOP_SAFEPOINT
#define RXVM_CALLER_LOOP_SAFEPOINT() RXVM_JIT_TRY_CALLER_LOOP(jit_caller_loop)
#undef RXVM_AUTO_CALL_ENTRY
#define RXVM_AUTO_CALL_ENTRY(...) RXVM_JIT_AUTO_TRY_CALL(jit_auto, __VA_ARGS__)
#undef RXVM_AUTO_SUBCALL_RETURN_CHECK
#define RXVM_AUTO_SUBCALL_RETURN_CHECK() do { if (__builtin_expect(!current_frame->locals, 0)) { rxvm_reaper_defer_retirements(context, 1u); RXVM_HANDLER_FINISH(); } } while (0)
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
#undef RXVM_NATIVE_CALL_ENTRY
#define RXVM_NATIVE_CALL_ENTRY(...) RXVM_JIT_NATIVE_CALL(jit_auto, jit_native_call_entry, __VA_ARGS__)
#endif
#elif defined(RXVM_AUTO_JIT)
#undef RXVM_CONTROL_FLOW_SAFEPOINT
#define RXVM_CONTROL_FLOW_SAFEPOINT(target_, reason_)                         \
    RXVM_JIT_AUTO_SELECT_BACKEDGE(jit_auto, target_, reason_)
#undef RXVM_AUTO_CALL_ENTRY
#define RXVM_AUTO_CALL_ENTRY(...) RXVM_JIT_AUTO_TRY_CALL(jit_auto, __VA_ARGS__)
#undef RXVM_NATIVE_CALL_ENTRY
#define RXVM_NATIVE_CALL_ENTRY(...) RXVM_JIT_AUTO_TRY_CALL(jit_auto, __VA_ARGS__)
#undef RXVM_AUTO_SUBCALL_RETURN_CHECK
#define RXVM_AUTO_SUBCALL_RETURN_CHECK() do { if (__builtin_expect(!current_frame->locals, 0)) { rxvm_reaper_defer_retirements(context, 1u); RXVM_HANDLER_FINISH(); } } while (0)
#endif

#include "rxvmhandlers_core.inc"
#include "rxvmhandlers_control.inc"
#include "rxvmhandlers_numeric.inc"
#include "rxvmhandlers_string.inc"
#include "rxvmhandlers_system.inc"
#include "rxvmhandlers_channel.inc"

#if defined(RXVM_RESEARCH_JIT_SWITCH) || defined(RXVM_AUTO_JIT)
#undef RXVM_CONTROL_FLOW_SAFEPOINT
#define RXVM_CONTROL_FLOW_SAFEPOINT(target_, reason_)                         \
    do {                                                                      \
        (void)(target_);                                                       \
        (void)(reason_);                                                       \
    } while (0)
#undef RXVM_METHOD_ENTRY_SAFEPOINT
#define RXVM_METHOD_ENTRY_SAFEPOINT() ((void)0)
#undef RXVM_CALL1_HANDOFF_SAFEPOINT
#define RXVM_CALL1_HANDOFF_SAFEPOINT() ((void)0)
#undef RXVM_CALLER_LOOP_SAFEPOINT
#define RXVM_CALLER_LOOP_SAFEPOINT() ((void)0)
#undef RXVM_NATIVE_CALL_ENTRY
#define RXVM_NATIVE_CALL_ENTRY(...) ((void)0)
#undef RXVM_AUTO_CALL_ENTRY
#define RXVM_AUTO_CALL_ENTRY(...) ((void)0)
#undef RXVM_AUTO_SUBCALL_RETURN_CHECK
#define RXVM_AUTO_SUBCALL_RETURN_CHECK() ((void)0)
#endif

#undef RXVM_PRIVATE_HANDLER
#undef RXVM_HANDLER
#if !RXVM_HANDLER_USE_POINTER_FACADE
#undef RXVM_OWNER_PRIVATE_SELECT
#undef RXVM_OWNER_PRIVATE_SELECT_INNER
#undef RXVM_OWNER_PRIVATE_OUTLINE
#undef RXVM_OWNER_PRIVATE_INLINE
#undef RXVM_OWNER_HANDLER
#undef RXVM_OWNER_HANDLER_SELECT
#undef RXVM_OWNER_HANDLER_SELECT_INNER
#undef RXVM_OWNER_HANDLER_OUTLINE
#undef RXVM_OWNER_HANDLER_INLINE
#endif

#ifdef RXVM_JIT_TRANSITION_REQUEST
#undef DISPATCH
#define DISPATCH RXVM_OWNER_DISPATCH()
#endif

    END_OF_INSTRUCTIONS

    /* The compatibility owner is selected once before rxvm_prepare(). It has
     * the same inline/outline placement as the accepted E4 owner, but owns a
     * distinct direct-threaded label map (or switch). Its normal DISPATCH does
     * not read the external flag. Observation is injected only at semantic
     * progress points: calls, returns, native/plugin returns, and taken
     * backward/self branches. No executing worker can jump between owners. */
#undef RXVM_CONTROL_FLOW_SAFEPOINT
#define RXVM_CONTROL_FLOW_SAFEPOINT(target_, reason_)                           \
    do {                                                                        \
        int rxvm_sparse_reason__ = (int)(reason_);                              \
        if (rxvm_sparse_reason__ == RXVM_TRANSITION_CALL ||                     \
                rxvm_sparse_reason__ == RXVM_TRANSITION_RETURN) {               \
            RXVM_SPARSE_OBSERVE();                                              \
        } else if (rxvm_sparse_reason__ == RXVM_TRANSITION_BRANCH) {            \
            bin_code *rxvm_sparse_target__ = (target_);                         \
            if (VM_CANONICAL_INDEX(rxvm_sparse_target__) <=                     \
                    VM_CANONICAL_INDEX(pc)) {                                   \
                RXVM_SPARSE_OBSERVE();                                          \
            }                                                                   \
        }                                                                       \
    } while (0)
#undef RXVM_EXTERNAL_SAFEPOINT
#define RXVM_EXTERNAL_SAFEPOINT()                                              \
    do { RXVM_REAPER_SAFEPOINT(); RXVM_SPARSE_OBSERVE(); } while (0)
#undef DISPATCH
#define DISPATCH RXVM_SPARSE_OWNER_DISPATCH()

#define RXVM_SPARSE_CAPTURE_SOURCE(dispatch_opcode_)                            \
    do {                                                                        \
        sparse_dispatch_opcode = (unsigned int)(dispatch_opcode_);              \
        sparse_source_index = VM_CANONICAL_INDEX(pc);                           \
        sparse_source_module = current_module->module_number;                   \
    } while (0)

#define RXVM_SPARSE_EMIT_INLINE(name_, dispatch_opcode_, ...)                   \
    RXVM_HANDLER_EMIT_INLINE(name_, __VA_ARGS__)
#if RXVM_HANDLER_USE_POINTER_FACADE
#define RXVM_SPARSE_EMIT_OUTLINE(name_, dispatch_opcode_, ...)                  \
    do {                                                                        \
        RXVM_SPARSE_CAPTURE_SOURCE(dispatch_opcode_);                           \
        handler_result = rxvm_handler_ ## name_(&handler_state);                \
        goto rxvm_sparse_handler_result;                                        \
    } while (0)
#else
#define RXVM_SPARSE_EMIT_OUTLINE(name_, dispatch_opcode_, ...)                  \
    do {                                                                        \
        RXVM_SPARSE_CAPTURE_SOURCE(dispatch_opcode_);                           \
        handler_function = rxvm_handler_ ## name_;                             \
        goto rxvm_sparse_handler_state_call;                                    \
    } while (0)
#endif
#define RXVM_SPARSE_EMIT_SELECT_INNER(policy_) RXVM_SPARSE_EMIT_ ## policy_
#define RXVM_SPARSE_EMIT_SELECT(policy_) RXVM_SPARSE_EMIT_SELECT_INNER(policy_)
#define RXVM_SPARSE_EMIT(name_, dispatch_opcode_, ...)                          \
    RXVM_SPARSE_EMIT_SELECT(RXVM_HANDLER_POLICY(name_))(                        \
            name_, dispatch_opcode_, __VA_ARGS__)

#ifdef NTHREADED
    rxvm_sparse_CASE_START:
    switch ((instructions)(pc->instruction.opcode)) {
#define RXVM_SPARSE_START_PUBLIC(name_, profile_opcode_)                        \
        case OP_ ## name_:                                                      \
            RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(                            \
                    current_module->module_number, VM_CANONICAL_INDEX(pc),      \
                    profile_opcode_, RXVM_HANDLER_IS_INLINE(name_));
#define RXVM_SPARSE_START_PRIVATE(name_, dispatch_opcode_, profile_opcode_)     \
        case dispatch_opcode_:                                                  \
            RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(                            \
                    current_module->module_number, VM_CANONICAL_INDEX(pc),      \
                    profile_opcode_, RXVM_HANDLER_IS_INLINE(name_));
#else
#define RXVM_SPARSE_START_PUBLIC(name_, profile_opcode_)                        \
        rxvm_sparse_ ## name_:                                                  \
            RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(                            \
                    current_module->module_number, VM_CANONICAL_INDEX(pc),      \
                    profile_opcode_, RXVM_HANDLER_IS_INLINE(name_));
#define RXVM_SPARSE_START_PRIVATE(name_, dispatch_opcode_, profile_opcode_)     \
        rxvm_sparse_ ## name_:                                                  \
            RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(                            \
                    current_module->module_number, VM_CANONICAL_INDEX(pc),      \
                    profile_opcode_, RXVM_HANDLER_IS_INLINE(name_));
#endif

#define RXVM_HANDLER(name_, ...)                                                \
        RXVM_SPARSE_START_PUBLIC(name_, OP_ ## name_)                           \
        RXVM_SPARSE_EMIT(name_, OP_ ## name_, __VA_ARGS__);
#define RXVM_PRIVATE_HANDLER(name_, dispatch_opcode_, profile_opcode_, ...)     \
        RXVM_SPARSE_START_PRIVATE(name_, dispatch_opcode_, profile_opcode_)     \
        RXVM_SPARSE_EMIT(name_, dispatch_opcode_, __VA_ARGS__);

#ifndef NTHREADED
    rxvm_sparse_INTERRUPT:
        goto INTERRUPT;
#endif

#include "rxvmhandlers_core.inc"
#include "rxvmhandlers_control.inc"
#include "rxvmhandlers_numeric.inc"
/* The sparse worker shares this function with ordinary dispatch. C labels
 * have function scope, so namespace the string handlers' local labels here. */
#define hexm2 rxvm_sparse_hexm2
#define hexm3 rxvm_sparse_hexm3
#define hexdispatch rxvm_sparse_hexdispatch
#define blankfound rxvm_sparse_blankfound
#include "rxvmhandlers_string.inc"
#undef blankfound
#undef hexdispatch
#undef hexm3
#undef hexm2
#include "rxvmhandlers_system.inc"
#include "rxvmhandlers_channel.inc"

#undef RXVM_PRIVATE_HANDLER
#undef RXVM_HANDLER
#undef RXVM_SPARSE_START_PRIVATE
#undef RXVM_SPARSE_START_PUBLIC
#ifdef NTHREADED
        default:
            SET_SIGNAL(RXSIGNAL_UNKNOWN_INSTRUCTION);
            DISPATCH;
    }
#endif
#undef RXVM_SPARSE_EMIT
#undef RXVM_SPARSE_EMIT_SELECT
#undef RXVM_SPARSE_EMIT_SELECT_INNER
#undef RXVM_SPARSE_EMIT_OUTLINE
#undef RXVM_SPARSE_EMIT_INLINE
#undef RXVM_SPARSE_CAPTURE_SOURCE

#if !RXVM_HANDLER_USE_POINTER_FACADE
    rxvm_sparse_handler_state_call:
        RXVM_HANDLER_STATE_SNAPSHOT(handler_state);
        handler_result =
                rxvm_invoke_outlined_handler(handler_function, &handler_state);
        RXVM_HANDLER_STATE_COMMIT(handler_state);
#endif

    rxvm_sparse_handler_result:
        switch (handler_result) {
#ifdef RXVM_JIT_TRANSITION_REQUEST
            case RXVM_HANDLER_RESULT_JIT_REQUEST:
                /* Sparse execution never enables JIT sites. */
                abort();
#endif
            case RXVM_HANDLER_RESULT_DISPATCH:
            case RXVM_HANDLER_RESULT_RESUME:
                {
                    rxvm_sparse_safepoint_kind safepoint =
                            sparse_dispatch_opcode <
                                    sizeof(rxvm_sparse_safepoint_kinds) /
                                    sizeof(rxvm_sparse_safepoint_kinds[0])
                            ? (rxvm_sparse_safepoint_kind)
                                    rxvm_sparse_safepoint_kinds[
                                            sparse_dispatch_opcode]
                            : RXVM_SPARSE_SAFEPOINT_NONE;
                    if (safepoint == RXVM_SPARSE_SAFEPOINT_BOUNDARY) {
                        RXVM_SPARSE_OBSERVE();
                    } else if (safepoint == RXVM_SPARSE_SAFEPOINT_BACKEDGE &&
                            current_module &&
                            current_module->module_number ==
                                    sparse_source_module &&
                            VM_CANONICAL_INDEX(pc) <= sparse_source_index) {
                        RXVM_SPARSE_OBSERVE();
                    }
                }
                if (pending_interrupts && !current_frame->is_interrupt)
                    goto INTERRUPT;
                RXVM_SPARSE_DISPATCH_TARGET();
            case RXVM_HANDLER_RESULT_INTERRUPT:
                goto INTERRUPT;
            case RXVM_HANDLER_RESULT_INTERRUPT_TABLE_OOM:
                goto interrupt_table_oom;
            case RXVM_HANDLER_RESULT_FINISHED:
                goto interprt_finished;
        }
        abort();

#undef DISPATCH
#define DISPATCH RXVM_OWNER_DISPATCH()
#undef RXVM_EXTERNAL_SAFEPOINT
#define RXVM_EXTERNAL_SAFEPOINT() do { } while (0)
#undef RXVM_CONTROL_FLOW_SAFEPOINT
#define RXVM_CONTROL_FLOW_SAFEPOINT(target_, reason_)                           \
    do {                                                                        \
        (void)(target_);                                                        \
        (void)(reason_);                                                        \
    } while (0)

#if !RXVM_HANDLER_USE_POINTER_FACADE
    rxvm_handler_call:
        {
#ifdef NTHREADED
            unsigned int dispatch_opcode = pc->instruction.opcode;
#else
            unsigned int dispatch_opcode =
                    VM_CANONICAL_POINTER(VM_CANONICAL_INDEX(pc))
                            ->instruction.opcode;
#endif
            unsigned int profile_opcode = dispatch_opcode;
            if (dispatch_opcode == RXVM_PRIVATE_R2_COPYATTR1_REG_REG_INT) {
                profile_opcode = OP_LINKATTR1_REG_REG_INT;
            } else if (dispatch_opcode == RXVM_PRIVATE_R1_RELINK_REG_REG) {
                profile_opcode = OP_UNLINK_REG;
            }
            if (dispatch_opcode <
                    sizeof(rxvm_outlined_handler_functions) /
                    sizeof(rxvm_outlined_handler_functions[0]) &&
                    rxvm_outlined_handler_functions[dispatch_opcode]) {
                handler_function =
                        rxvm_outlined_handler_functions[dispatch_opcode];
            } else {
                handler_function = rxvm_outlined_handler_functions[OP_IUNKNOWN];
                profile_opcode = OP_IUNKNOWN;
            }
            RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(
                    current_module->module_number, VM_CANONICAL_INDEX(pc),
                    profile_opcode,
                    RXVM_HANDLER_EFFECTIVE_INLINE(dispatch_opcode));
        }
        goto rxvm_handler_state_call;

#ifndef NTHREADED
    rxvm_handler_PRIVATE_R2_COPYATTR1_call:
        handler_function = rxvm_outlined_handler_functions[
                RXVM_PRIVATE_R2_COPYATTR1_REG_REG_INT];
        RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(
                current_module->module_number, VM_CANONICAL_INDEX(pc),
                OP_LINKATTR1_REG_REG_INT,
                RXVM_HANDLER_IS_INLINE(PRIVATE_R2_COPYATTR1));
        goto rxvm_handler_state_call;

    rxvm_handler_PRIVATE_R1_RELINK_call:
        handler_function = rxvm_outlined_handler_functions[
                RXVM_PRIVATE_R1_RELINK_REG_REG];
        RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(
                current_module->module_number, VM_CANONICAL_INDEX(pc),
                OP_UNLINK_REG, RXVM_HANDLER_IS_INLINE(PRIVATE_R1_RELINK));
#endif

    rxvm_handler_state_call:
        RXVM_HANDLER_STATE_SNAPSHOT(handler_state);
        handler_result =
                rxvm_invoke_outlined_handler(handler_function, &handler_state);
        RXVM_HANDLER_STATE_COMMIT(handler_state);
#endif

    rxvm_normal_handler_result:
        switch (handler_result) {
            case RXVM_HANDLER_RESULT_DISPATCH:
                VM_DISPATCH_TARGET();
#ifdef RXVM_JIT_TRANSITION_REQUEST
            case RXVM_HANDLER_RESULT_JIT_REQUEST:
                goto rxvm_jit_deliver_request;
#endif
            case RXVM_HANDLER_RESULT_INTERRUPT:
                goto INTERRUPT;
            case RXVM_HANDLER_RESULT_RESUME:
                RXVM_JIT_KEEP_SELECTED_INSTRUCTION()
                VM_DISPATCH_TARGET();
            case RXVM_HANDLER_RESULT_INTERRUPT_TABLE_OOM:
                goto interrupt_table_oom;
            case RXVM_HANDLER_RESULT_FINISHED:
                goto interprt_finished;
        }
        abort();

    interrupt_table_oom:
        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE,
                                      "Unable to allocate signal policy or save");

    interprt_finished:

#ifdef RXVM_AUTO_JIT
    if (auto_subcall) {
        if (current_frame && current_frame->locals != NULL) {
            auto_subcall->child_frame->parent = NULL;
            auto_subcall->unwound_bottom = current_frame;
            auto_subcall->unwound_pc = pc;
            auto_subcall->needs_deopt = 1;
        }
        goto auto_subcall_exit;
    }
#endif
#ifdef RXVM_RESEARCH_JIT_SWITCH
    if (jit_recursive_comparison->path) {
        rxvm_jit_recursive_comparison_finish(jit_recursive_comparison);
        if (jit_sites)
            rxvm_jit_recursive_comparison_retire(jit_sites, jit_recursive_comparison, 0);
    } else if (jit_sites) {
        rxvm_jit_sites_destroy(jit_sites);
    }
#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
    rxvm_jit_virtual_destroy(jit_call_boundary.virtual_bank);
#endif
#endif
#ifdef RXVM_AUTO_JIT
    if (jit_auto) {
        rxvm_jit_auto_destroy(jit_auto);
        jit_auto = NULL;
    }
#endif

    if (current_module && pc) {
        RXVM_INSTRUMENTATION_INSTRUCTION_TERMINAL(current_module->module_number,
                                                  VM_CANONICAL_INDEX(pc),
                                                  RXVM_TRANSITION_TERMINAL);
    }

    /* Unwind any stack frames */
    while (current_frame) {
        rxvm_checked_frame_fault(current_frame, last_interrupt,
                last_interrupted_module[last_interrupt],
                last_interrupted_address[last_interrupt], interrupt_object[last_interrupt],
                &diagnostic_owners[last_interrupt]);
        temp_frame = current_frame->parent;
        if (context->ext_proc && !current_frame->parent) {
            free_external_entry_arguments(current_frame);
        }
        free_frame(current_frame);
        rxvm_reaper_defer_retirements(context, 1u);
        current_frame = temp_frame;
    }

    /* Scoped signal-policy restoration may reapply native modes while frames
     * unwind. Remove process handlers only after the final active scope. */
    cleanup_vm_signals();

    /* Deallocate Frames */
    /* We need to loop through each procedure in each module */
    DEBUG("Deallocating Frames and Registers\n");
    for (mod_index = 0; mod_index < context->num_modules; mod_index++) {
        size_t i;
        for (i = 0; i < context->modules[mod_index]->procedure_count; i++) {
            proc_runtime *runtime_proc = &context->modules[mod_index]->procedures[i];
            if (runtime_proc->frame_free_list == &runtime_proc->frame_free_list_head) {
                /* Free frames in the procedures free list */
                while (*(runtime_proc->frame_free_list)) {
                    temp_frame = *(runtime_proc->frame_free_list);
                    *(runtime_proc->frame_free_list) = temp_frame->prev_free;
                    clear_frame(temp_frame);
                    (void)rxvm_memory_release(temp_frame);
                }
            }
        }
    }

    /* Free signal value */
    value_free(signal_value);

    /* Free interrupt action value */
    value_free(interrupt_action_value);

    /* Free work registers */
    value_free(work1);
    value_free(work2);
    value_free(work3);

    /* Free interrupt argument */
    value_free(interrupt_arg);

    /* Free array of interrupt objects - interrupt_object[] */
    {
        size_t i;
        for (i = 0; i < RXSIGNAL_MAX; i++) {
            value_free(interrupt_object[i]);
            clear_value(&diagnostic_owners[i]);
        }
    }
#ifdef RXVM_AUTO_JIT
    if (auto_host_env_box) {
        for (size_t d = 0; d < 128u; ++d) {
            for (int k = 0; k < 6; ++k) {
                if (auto_host_env_box->scratch_pool[d][k]) {
                    value_free(auto_host_env_box->scratch_pool[d][k]);
                }
            }
        }
        free(auto_host_env_box);
        auto_host_env_box = NULL;
    }
#endif

    /* Free arguments array */
    if (arguments_array) {
        value_free(arguments_array);
    }

#ifdef RXVM_AUTO_JIT
    if (0) {
    auto_subcall_exit:
        *auto_subcall->env->active_pending |= pending_interrupts;
        *auto_subcall->env->initSeed = initSeed;
        *auto_subcall->env->hasSeed = hasSeed;
        if (had_interrupt_visit) {
            for (size_t i = 0; i < RXSIGNAL_MAX; ++i) {
                clear_value(&diagnostic_owners[i]);
            }
        }
    }
#endif

#ifndef NDEBUG
    if (context->debug_mode) rxvm_mprintf("Interpreter Finished with rc=%d\n", rc);
#endif

    RXVM_INSTRUMENTATION_VM_END(context, rc);

#ifdef RXVM_AUTO_JIT
    if (!auto_subcall)
#endif
    {
        rxvm_memory_leave(previous_memory_worker);

        if (rxvm_signal_leave_execution(
                context, &pending_interrupts,
                previous_pending_interrupts) != 0) {
            abort();
        }
    }

    return rc;
}

#undef RXVM_SELECTED_TARGET
#undef RXVM_SELECTED_DISPATCH
#undef RXVM_JIT_KEEP_SELECTED_INSTRUCTION
#undef rxvm_ensure_callee_initialized

#ifdef CREXX_VM_INSTRUMENTATION_TEST
#undef vm_instrumentation
#endif
#ifdef CREXX_VM_PROFILING
#undef vm_sequence
#undef vm_profile
#endif
#ifndef NTHREADED
#undef next_inst
#endif
#undef pending_interrupts
#undef current_module
#undef work1
#undef current_locals
#undef current_const_pool
#undef current_canonical_base
#undef current_execution_base
#undef current_binary_space
#undef temp_frame
#undef current_frame
#undef last_interrupted_module
#undef last_interrupted_address
#undef origin_override
#undef diagnostic_owners
#undef interrupt_object
#undef arguments_array
#undef interrupt_action_value
#undef signal_value
#undef mod_index
#undef interrupted_pc
#undef next_pc
#undef pc
#undef hasSeed
#undef initSeed
#undef rc
#undef context

static void rxvm_reaper_promote_pending(rxvm_context *context) {
    /* The enclosing payload/native callback may still be live. Do not collect
     * here; its next completed outer return can take the existing zero edge. */
    if (context->worker.execution_depth == 1u && context->reaper.pending)
        RXVM_REAPER_COUNTDOWN(context) = 1u;
}

static int run_with_signal(rxvm_context *context, int argc, char *argv[],
                           int *callback_signal, value *diagnostic_out,
                           rxvm_captured_signal *capture_out) {
    rxvm_worker_transition_result transition;
    decplugin *shared_decimal;
    numeric_context *outer_numeric_context;
    rxvm_context *previous_active_context;
    int *previous_callback_signal;
    rxvm_captured_signal *previous_capture;
    value *previous_diagnostic;
    int rc;

    if (callback_signal) *callback_signal = SIGNAL_NONE;
    if (diagnostic_out) value_zero(diagnostic_out);
    if (capture_out) memset(capture_out, 0, sizeof(*capture_out));

    transition = rxvm_worker_begin_execution(&context->worker);

    if (transition != RXVM_WORKER_TRANSITION_OK) {
        fprintf(stderr,
                "RXVM worker execution rejected: %s (%s)\n",
                transition == RXVM_WORKER_TRANSITION_WRONG_THREAD
                    ? "wrong owner thread" : "invalid lifecycle state",
                rxvm_worker_state_name(
                        rxvm_worker_get_state(&context->worker)));
        return 1;
    }
    if (context->ext_proc && context->ext_proc->binarySpace &&
        context->ext_proc->binarySpace->module &&
        context->ext_proc->binarySpace->module->initializer_state ==
                RXVM_INIT_INITIALIZING &&
        (context->ext_proc != context->initializer_entry_procedure ||
         context->worker.execution_depth != context->initializer_entry_depth ||
         context->current_initializer_module !=
                 context->ext_proc->binarySpace->module)) {
        fprintf(stderr, "ERROR: public entry to initializing module rejected\n");
        if (rxvm_worker_end_execution(&context->worker) !=
                RXVM_WORKER_TRANSITION_OK) abort();
        return 1;
    }
    rxpa_compatibility_execution_enter(&context->rxpa_compatibility);

    if (rxvmplugin_instance_set_prepare(
            &context->plugin_instances, RXVM_PLUGIN_DECIMAL) != 0) {
        fprintf(stderr, "PANIC - No default decimal plugin\n");
        rxpa_compatibility_execution_leave(&context->rxpa_compatibility);
        if (rxvm_worker_end_execution(&context->worker) !=
                RXVM_WORKER_TRANSITION_OK) {
            abort();
        }
        rxvm_reaper_promote_pending(context);
        return 255;
    }
    shared_decimal = (decplugin *)rxvmplugin_instance_set_get(
            &context->plugin_instances, RXVM_PLUGIN_DECIMAL);
    outer_numeric_context = context->worker.execution_depth > 1u &&
            shared_decimal ? shared_decimal->num_context : NULL;

    previous_active_context = rxvm_active_context_enter(context);
    previous_callback_signal = context->active.callback_signal;
    previous_capture = context->active.callback_capture;
    previous_diagnostic = context->active.callback_diagnostic;
    context->active.callback_signal = callback_signal;
    context->active.callback_capture = capture_out;
    context->active.callback_diagnostic = diagnostic_out;
#ifdef RXVM_RESEARCH_JIT_SWITCH
    rxvm_jit_recursive_comparison jit_recursive_comparison = {0};
    rc = rxvm_run_owned_core(context, argc, argv, &jit_recursive_comparison, NULL);
#elif defined(RXVM_AUTO_JIT)
    rc = rxvm_run_owned_core(context, argc, argv, NULL);
#else
    rc = rxvm_run_owned_core(context, argc, argv);
#endif
    /* A nested root temporarily points the shared decimal provider at its
     * own frame. Restore the live outer frame before the callback resumes;
     * after a top-level run do not retain a pointer to a freed root frame. */
    if (shared_decimal) {
        shared_decimal->num_context = outer_numeric_context;
        shared_decimal->syncNumericContext(shared_decimal);
    }
    context->active.callback_signal = previous_callback_signal;
    context->active.callback_capture = previous_capture;
    context->active.callback_diagnostic = previous_diagnostic;
    rxvm_active_context_leave(previous_active_context);
    rxpa_compatibility_execution_leave(&context->rxpa_compatibility);
    if (rxvm_worker_end_execution(&context->worker) !=
            RXVM_WORKER_TRANSITION_OK) {
        abort();
    }
#ifdef RXVM_RESEARCH_JIT_SWITCH
    if (jit_recursive_comparison.path)
        rxvm_jit_recursive_comparison_report(&jit_recursive_comparison, rc);
#endif
    rxvm_reaper_promote_pending(context);
    return rc;
}

int run(rxvm_context *context, int argc, char *argv[]) {
    return run_with_signal(context, argc, argv, NULL, NULL, NULL);
}

int rxvm_compile_aot(rxvm_context *context, const char *output_path, int opt_level) {
    if (!context || !output_path || !*output_path) return 2;
#ifdef RXVM_AUTO_JIT
    if (rxvm_link(context) != 0 || rxvm_prepare(context) != 0) {
        fprintf(stderr, "ERROR: failed to link and prepare RXBIN image for --compile-aot\n");
        return 2;
    }
    rxvm_memory_worker *prev = rxvm_memory_enter(context->worker.memory_worker);
    int rc = rxvm_jit_auto_compile_aot(context, &g_rxvm_auto_vm_hooks, output_path, opt_level);
    rxvm_memory_leave(prev);
    return rc;
#else
    (void)opt_level;
    fprintf(stderr, "ERROR: --compile-aot is not supported in profiling/single-threaded VM builds\n");
    return 2;
#endif
}

int rxvm_run_capturing_signal(rxvm_context *context, int argc, char *argv[],
                              int *signal_out, rxvm_captured_signal *capture_out) {
    return run_with_signal(context, argc, argv, signal_out, NULL, capture_out);
}

int rxvm_run_external_status(rxvm_context *context, int argc, char *argv[]) {
    return run_external_diagnostic_status(context, argc, argv, NULL);
}

static int run_external_diagnostic_status(rxvm_context *context, int argc,
                                          char *argv[], value *diagnostic_out) {
    int signal = SIGNAL_NONE;
    int status = run_with_signal(context, argc, argv, &signal, diagnostic_out, NULL);
    if (signal != SIGNAL_NONE) return signal;
    /* RET historically publishes the physical integer field as process status,
     * even for a string/object return. Preserve run()'s process contract while
     * giving typed calls an independent success/failure result. A failed setup
     * or nonzero EXIT leaves the fresh external return cell untouched. */
    if (status && (!context->ext_ret || (int)context->ext_ret->int_value != status)) return status;
    return 0;
}
