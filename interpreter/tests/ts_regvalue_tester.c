//
// Created by Adrian Sutherland on 28/06/2025.
//
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "platform.h"
#include "rxbin.h"
#include "rxvalue.h"

static size_t test_value_alloc_fail_after = SIZE_MAX;
static size_t test_value_malloc_calls;
static size_t test_value_resize_calls;
static size_t test_value_release_calls;
static void *test_value_malloc(size_t length);
static void *test_value_resize(void *pointer, size_t copy_size, size_t length);
static void test_value_free(void *pointer);
#define RXVM_VALUE_MALLOC test_value_malloc
#define RXVM_VALUE_RESIZE test_value_resize
#define RXVM_VALUE_FREE test_value_free
#include "rxvmvars.h" // Value functions to be tested
#undef RXVM_VALUE_MALLOC
#undef RXVM_VALUE_RESIZE
#undef RXVM_VALUE_FREE
#include "rxvmref.h"
#include "utf.h"      // Your utf8 helper header

static void *test_value_malloc(size_t length) {
    ++test_value_malloc_calls;
    if (test_value_alloc_fail_after == 0) return 0;
    if (test_value_alloc_fail_after != SIZE_MAX) test_value_alloc_fail_after--;
    return malloc(length);
}

static void *test_value_resize(void *pointer, size_t copy_size, size_t length) {
    (void)copy_size;
    ++test_value_resize_calls;
    if (test_value_alloc_fail_after == 0) return 0;
    if (test_value_alloc_fail_after != SIZE_MAX) test_value_alloc_fail_after--;
    return realloc(pointer, length);
}

static void test_value_free(void *pointer) {
    if (pointer) ++test_value_release_calls;
    free(pointer);
}

/*
 * Verifies the internal consistency of a value's string members.
 * The private UTF lookup cache may point immediately after the final
 * character, but it must always describe a valid byte/character pair.
 */
void check_value_state(value* v, const char* file, int line) {
    size_t cpos = (size_t)rxvm_str_cache_char_pos(v);
    size_t bpos = (size_t)rxvm_str_cache_byte_pos(v);
    size_t schars = (size_t)rxvm_str_chars(v);
    size_t slen = (size_t)rxvm_str_len(v);
    const char *sptr = rxvm_str_ptr(v);

    // 1. Check if char_pos is valid. It can be from 0 to string_chars.
    if (cpos > schars) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): string_cache_char_pos (%zu) is out of bounds for string_chars (%zu)\n",
                file, line, cpos, schars);
        exit(1);
    }

    // 2. Verify that string_chars is correct by recalculating it.
    size_t calculated_chars = utf8nlen(sptr, slen);
    if (schars != calculated_chars) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): string_chars is %zu but should be %zu\n",
                file, line, schars, calculated_chars);
        exit(1);
    }

    // 3. Verify that the private byte position matches its character position.
    if (cpos <= schars) {
        size_t calculated_pos = 0;
        size_t i = 0;
        for (i = 0; i < cpos; ++i) {
            if (calculated_pos >= slen) break;
            calculated_pos += utf8codepointcalcsize(sptr + calculated_pos);
        }
        if (bpos != calculated_pos) {
            fprintf(stderr, "VERIFY FAIL (%s:%d): string_cache_byte_pos (%zu) does not match string_cache_char_pos (%zu). Expected pos: %zu\n",
                    file, line, bpos, cpos, calculated_pos);
            exit(1);
        }
    }
}

// The macro remains the same
#define CHECK_STATE(v) check_value_state(v, __FILE__, __LINE__)

void check_status_mask(value* v, uint32_t mask, uint32_t expected, const char* file, int line) {
    uint32_t actual = v->status.all_type_flags & mask;
    if (actual != expected) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): status mask 0x%08x is 0x%08x but should be 0x%08x\n",
                file, line, mask, actual, expected);
        exit(1);
    }
}

#define CHECK_STATUS(v, mask, expected) check_status_mask(v, mask, expected, __FILE__, __LINE__)

void check_rc_zero(int rc, const char* expression, const char* file, int line) {
    if (rc != 0) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): %s returned %d\n",
                file, line, expression, rc);
        exit(1);
    }
}

#define CHECK_RC_ZERO(expression) check_rc_zero((expression), #expression, __FILE__, __LINE__)

void check_size_equal(size_t actual, size_t expected, const char* message, const char* file, int line) {
    if (actual != expected) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): %s is %zu but should be %zu\n",
                file, line, message, actual, expected);
        exit(1);
    }
}

#define CHECK_SIZE_EQUAL(actual, expected, message) check_size_equal((actual), (expected), (message), __FILE__, __LINE__)

void check_int_equal(int actual, int expected, const char* message, const char* file, int line) {
    if (actual != expected) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): %s is %d but should be %d\n",
                file, line, message, actual, expected);
        exit(1);
    }
}

#define CHECK_INT_EQUAL(actual, expected, message) check_int_equal((actual), (expected), (message), __FILE__, __LINE__)

void check_pointer_equal(const void* actual, const void* expected, const char* message, const char* file, int line) {
    if (actual != expected) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): %s is %p but should be %p\n",
                file, line, message, actual, expected);
        exit(1);
    }
}

#define CHECK_POINTER_EQUAL(actual, expected, message) check_pointer_equal((actual), (expected), (message), __FILE__, __LINE__)

void check_pointer_not_null(const void* actual, const char* message, const char* file, int line) {
    if (!actual) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): %s is null\n",
                file, line, message);
        exit(1);
    }
}

#define CHECK_POINTER_NOT_NULL(actual, message) check_pointer_not_null((actual), (message), __FILE__, __LINE__)

void check_binary_bytes(value* v, const unsigned char* expected, size_t length, const char* file, int line) {
    if (rxvm_bin_len(v) != length) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): binary_length is %zu but should be %zu\n",
                file, line, rxvm_bin_len(v), length);
        exit(1);
    }
    if (length && memcmp(rxvm_bin_ptr(v), expected, length) != 0) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): binary bytes did not match expected data\n",
                file, line);
        exit(1);
    }
}

#define CHECK_BINARY(v, expected, length) check_binary_bytes(v, expected, length, __FILE__, __LINE__)

void test_string_cache() {
    value v;
    value_init(&v);

    const char* test_str = "Hello © world with α, β, γ and 𐍈."; // Mixed 1, 2, and 4-byte chars
    printf("--- Testing String: \"%s\" ---\n", test_str);

    set_null_string(&v, test_str);
    CHECK_STATE(&v);

    if (rxvm_str_chars(&v) == 0) return;

    printf("Testing forward iteration...\n");
    for (size_t i = 0; i < rxvm_str_chars(&v); ++i) {
        string_cache_seek_char(&v, i);
        CHECK_STATE(&v);
    }

    printf("Testing backward iteration...\n");
    for (size_t i = rxvm_str_chars(&v) - 1; ; --i) {
        string_cache_seek_char(&v, i);
        CHECK_STATE(&v);
        if (i == 0) break;
    }

    printf("Testing random jumps...\n");
    string_cache_seek_char(&v, 5);  CHECK_STATE(&v);
    string_cache_seek_char(&v, 15); CHECK_STATE(&v);
    string_cache_seek_char(&v, 2);  CHECK_STATE(&v);
    string_cache_seek_char(&v, rxvm_str_chars(&v) - 1); CHECK_STATE(&v);
    string_cache_seek_char(&v, 0);  CHECK_STATE(&v);

    printf("Testing string modifications...\n");
    value v2;
    value_init(&v2);
    set_null_string(&v2, " APPENDED");
    string_append(&v, &v2);
    CHECK_STATE(&v); // CRITICAL: Check state after modification

    // Re-run cache-seek tests on the modified string
    for (size_t i = 0; i < rxvm_str_chars(&v); ++i) {
        string_cache_seek_char(&v, i);
        CHECK_STATE(&v);
    }

    clear_value(&v);
    clear_value(&v2);
    printf("--- Test Passed ---\n");
}

/*
 * This test specifically probes boundary conditions that can corrupt the value's state.
 */
void test_boundary_conditions() {
    printf("\n--- Running Boundary Condition Tests ---\n");
    value v;
    value_init(&v);

    // A test string with a multi-byte character near the end.
    // string: "abc€" -> string_length=6, string_chars=4
    const char* test_str = "abc€";
    set_null_string(&v, test_str);
    printf("Testing with string: \"%s\" (length: %zu, chars: %zu)\n",
           test_str, (size_t)rxvm_str_len(&v), (size_t)rxvm_str_chars(&v));
    CHECK_STATE(&v);

    // Test 1: Seek to the position right after the last character (char_pos == string_chars).
    printf("  Testing seek to end position (pos %zu)...\n",
           (size_t)rxvm_str_chars(&v));
    string_cache_seek_char(&v, rxvm_str_chars(&v));
    CHECK_STATE(&v);
    CHECK_SIZE_EQUAL(rxvm_str_cache_byte_pos(&v), rxvm_str_len(&v),
                     "private byte cache at end position");

    // Test 2: Seek ONE position beyond the end.
    printf("  Testing seek one-past-end (pos %zu)...\n",
           (size_t)rxvm_str_chars(&v) + 1u);
    string_cache_seek_char(&v, rxvm_str_chars(&v) + 1);
    printf("  Cache after one-past-end seek: byte=%zu, char=%zu\n",
           (size_t)rxvm_str_cache_byte_pos(&v),
           (size_t)rxvm_str_cache_char_pos(&v));
    CHECK_STATE(&v);

    // Reset for the next test
    value_zero(&v);
    set_null_string(&v, test_str);

    // Test 3: Seek MANY positions beyond the end.
    printf("  Testing seek many-past-end (pos %zu)...\n",
           (size_t)rxvm_str_chars(&v) + 5u);
    string_cache_seek_char(&v, rxvm_str_chars(&v) + 5);
    printf("  Cache after many-past-end seek: byte=%zu, char=%zu\n",
           (size_t)rxvm_str_cache_byte_pos(&v),
           (size_t)rxvm_str_cache_char_pos(&v));
    CHECK_STATE(&v);

    clear_value(&v);
    printf("--- Boundary Tests Finished ---\n");
}

/*
 * This test is designed to trigger the flawed optimization logic by jumping
 * from a position near the end of the string to an invalid position.
 */
void test_flawed_optimization_trigger() {
    printf("\n--- Running Flawed Optimization Trigger Tests ---\n");
    value v;
    value_init(&v);

    const char* test_str = "a long string to test the seeking logic"; // All ASCII
    set_null_string(&v, test_str);
    printf("Testing with string of length %zu\n", (size_t)rxvm_str_chars(&v));
    CHECK_STATE(&v);

    size_t near_end_pos = rxvm_str_chars(&v) - 3;
    string_cache_seek_char(&v, near_end_pos);
    printf("  Positioned at char %zu. Seeking to invalid pos %zu...\n",
           near_end_pos, (size_t)rxvm_str_chars(&v) + 1u);
    CHECK_STATE(&v);

    string_cache_seek_char(&v, rxvm_str_chars(&v) + 1);

    printf("  Cache after high-to-invalid seek: byte=%zu, char=%zu\n",
           (size_t)rxvm_str_cache_byte_pos(&v),
           (size_t)rxvm_str_cache_char_pos(&v));
    CHECK_STATE(&v);

    clear_value(&v);
    printf("--- Flawed Optimization Tests Finished ---\n");
}

void test_utf_status_flags() {
#ifndef NUTF8
    const uint32_t utf_known = RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID;
    value valid;
    value copy;
    value appended;
    value concatenated;
    value bad;
    char invalid_bytes[] = { 'o', 'k', (char)0xff };

    printf("\n--- Running UTF Status Flag Tests ---\n");

    value_init(&valid);
    value_init(&copy);
    value_init(&appended);
    value_init(&concatenated);
    value_init(&bad);

    set_null_string(&valid, "Hello ©");
    CHECK_STATUS(&valid, utf_known, utf_known);
    CHECK_STATE(&valid);

    copy_string_value(&copy, &valid);
    CHECK_STATUS(&copy, utf_known, utf_known);
    CHECK_STATE(&copy);

    set_null_string(&appended, "prefix ");
    string_append(&appended, &valid);
    CHECK_STATUS(&appended, utf_known, utf_known);
    CHECK_STATE(&appended);

    string_concat(&concatenated, &valid, &copy);
    CHECK_STATUS(&concatenated, utf_known, utf_known);
    CHECK_STATE(&concatenated);

    set_string(&bad, invalid_bytes, sizeof(invalid_bytes));
    CHECK_STATUS(&bad, utf_known, 0);

    string_append(&bad, &valid);
    CHECK_STATUS(&bad, utf_known, 0);

    clear_value(&valid);
    clear_value(&copy);
    clear_value(&appended);
    clear_value(&concatenated);
    clear_value(&bad);

    printf("--- UTF Status Flag Tests Finished ---\n");
#endif
}

void test_normalization_certificates() {
#ifndef NUTF8
    const uint32_t all_forms = RXFLAG_LANG_NORMAL_FORM_MASK;
    const uint32_t selected_forms =
            RXFLAG_LANG_NORMAL_NFC | RXFLAG_LANG_NORMAL_NFD;
    numeric_context context = {
            DEFAULT_NUMERIC_DIGITS, DEFAULT_NUMERIC_FUZZ,
            DEFAULT_NUMERIC_FORM, DEFAULT_NUMERIC_CASE,
            NUMERIC_STANDARD_COMMON
    };
    value source;
    value string_copy;
    value whole_copy;
    value moved;
    value transformed;
    value slice;
    value suffix;
    value numeric_temp;
    value numeric;

    printf("\n--- Running Normalization Certificate Tests ---\n");

    value_init(&source);
    value_init(&string_copy);
    value_init(&whole_copy);
    value_init(&moved);
    value_init(&transformed);
    value_init(&slice);
    value_init(&suffix);
    value_init(&numeric_temp);
    value_init(&numeric);

    CHECK_STATUS(&source, all_forms, all_forms);

    set_null_string(&source, "ASCII");
    CHECK_STATUS(&source, all_forms, all_forms);

    set_null_string(&source, "\xc3\xa9");
    CHECK_STATUS(&source, all_forms, 0);
    mark_string_normalization_certificates(&source, selected_forms);
    CHECK_STATUS(&source, all_forms, selected_forms);

    copy_string_value(&string_copy, &source);
    CHECK_STATUS(&string_copy, all_forms, selected_forms);

    copy_value(&whole_copy, &source);
    CHECK_STATUS(&whole_copy, all_forms, selected_forms);

    set_value_string(&transformed, &source);
    CHECK_STATUS(&transformed, all_forms, selected_forms);

    move_value(&moved, &whole_copy);
    CHECK_STATUS(&moved, all_forms, selected_forms);
    CHECK_STATUS(&whole_copy, all_forms, all_forms);

    rxvm_value_set_string_length_known(
            &transformed, rxvm_str_len(&transformed));
    CHECK_STATUS(&transformed, all_forms, 0);

    mark_string_normalization_certificates(&source, all_forms);
    CHECK_RC_ZERO(string_slice_at(&slice, &source, 0u, 1u));
    CHECK_STATUS(&slice, all_forms, 0);

    mark_string_normalization_certificates(&transformed, all_forms);
    set_null_string(&suffix, "x");
    string_append(&transformed, &suffix);
    CHECK_STATUS(&transformed, all_forms, 0);

    mark_string_normalization_certificates(
            &transformed, RXFLAG_LANG_NORMAL_NFD);
    CHECK_RC_ZERO(set_binary(&transformed, "x", 1u));

    CHECK_RC_ZERO(set_string_validated(&transformed, "validated", 9u));
    CHECK_STATUS(&transformed, all_forms, all_forms);

    set_int(&numeric, 42);
    int_to_string(&context, &numeric_temp, &numeric);
    CHECK_STATUS(&numeric, all_forms, all_forms);

    source.status.all_type_flags =
            RXFLAG_VM_UTF8_VALID | RXFLAG_LANG_NORMAL_NFC |
            REGTP_NOTSYM | UINT32_C(0x00010000);
    source.status.all_type_flags = RXFLAGS_PUBLIC_WRITE(
            source.status.all_type_flags, REGTP_VAL);
    CHECK_STATUS(&source, RXFLAG_LANG_NORMAL_FORM_MASK,
                 RXFLAG_LANG_NORMAL_NFC);
    CHECK_STATUS(&source, RXFLAG_COMPILER_ABI_MASK, REGTP_VAL);
    CHECK_STATUS(&source, RXFLAG_LIBRARY_MASK, UINT32_C(0x00010000));
    source.status.all_type_flags = RXFLAGS_PUBLIC_WRITE(
            source.status.all_type_flags, 0u);
    CHECK_STATUS(&source,
                 RXFLAG_VM_PRIVATE_MASK | RXFLAG_LANGUAGE_MASK,
                 RXFLAG_VM_UTF8_VALID | RXFLAG_LANG_NORMAL_NFC);

    clear_value(&source);
    clear_value(&string_copy);
    clear_value(&whole_copy);
    clear_value(&moved);
    clear_value(&transformed);
    clear_value(&slice);
    clear_value(&suffix);
    clear_value(&numeric_temp);
    clear_value(&numeric);

    printf("--- Normalization Certificate Tests Finished ---\n");
#endif
}

void test_binary_buffers() {
    value v;
    value copy;
    value other;
    value concat;
    value slice;
    unsigned char initial[] = { 0x00, 0x41, 0xff };
    unsigned char smaller[] = { 0x10, 0x20 };
    unsigned char extra[] = { 0x30, 0x40, 0x50 };
    unsigned char appended[] = { 0x10, 0x20, 0x30, 0x40, 0x50 };
    unsigned char doubled[] = { 0x10, 0x20, 0x30, 0x40, 0x50, 0x10, 0x20, 0x30, 0x40, 0x50 };
    unsigned char prefix[] = { 0xaa };
    unsigned char prefix_appended[] = { 0xaa, 0x10, 0x20, 0x30, 0x40, 0x50 };
    unsigned char combined[] = { 0xaa, 0x10, 0x20, 0x30, 0x40, 0x50, 0x10, 0x20, 0x30, 0x40, 0x50 };
    unsigned char sliced[] = { 0x10, 0x20, 0x30 };
    unsigned char large_binary[40];
    unsigned char retained_binary[] = { 0xde, 0xad };
    const char *large_string = "01234567890123456789012345678901234567890123456789";
    value large_source;
    value retained_dest;
    size_t capacity;
    size_t grown_capacity;

    printf("\n--- Running Binary Buffer Tests ---\n");

    value_init(&v);
    value_init(&copy);
    value_init(&other);
    value_init(&concat);
    value_init(&slice);
    value_init(&large_source);
    value_init(&retained_dest);

    memset(large_binary, 0x5a, sizeof(large_binary));

    CHECK_RC_ZERO(set_binary(&v, initial, sizeof(initial)));
    CHECK_BINARY(&v, initial, sizeof(initial));
    capacity = RXVM_VALUE_BINARY_CAPACITY(&v);

    CHECK_RC_ZERO(set_binary(&v, smaller, sizeof(smaller)));
    CHECK_BINARY(&v, smaller, sizeof(smaller));
    CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&v), capacity,
                     "binary capacity after smaller binary write");

    CHECK_RC_ZERO(prep_binary_buffer(&v, capacity - 1));
    CHECK_SIZE_EQUAL(rxvm_bin_len(&v), capacity - 1, "binary_length after logical resize inside capacity");
    CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&v), capacity,
                     "binary capacity after logical resize inside capacity");
    CHECK_RC_ZERO(prep_binary_buffer(&v, capacity + 1));
    grown_capacity = buffer_size(capacity + 1);
    CHECK_SIZE_EQUAL(rxvm_bin_len(&v), capacity + 1, "binary_length after logical resize beyond capacity");
    CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&v), grown_capacity,
                     "binary capacity after logical resize beyond capacity");
    CHECK_RC_ZERO(set_binary(&v, smaller, sizeof(smaller)));

    CHECK_RC_ZERO(append_binary(&v, extra, sizeof(extra)));
    CHECK_BINARY(&v, appended, sizeof(appended));

    copy_value(&copy, &v);
    CHECK_BINARY(&copy, appended, sizeof(appended));

    copy.status.all_type_flags = 0x00010000;
    v.status.all_type_flags = 0x00020000;
    copy_binary_value(&copy, &v);
    CHECK_BINARY(&copy, appended, sizeof(appended));
    CHECK_STATUS(&copy, 0x00ff0000, 0x00010000);

    CHECK_RC_ZERO(append_binary_value(&v, &v));
    CHECK_BINARY(&v, doubled, sizeof(doubled));

    CHECK_RC_ZERO(set_binary(&other, prefix, sizeof(prefix)));
    CHECK_RC_ZERO(concat_binary(&concat, &other, &v));
    CHECK_BINARY(&concat, combined, sizeof(combined));

    CHECK_RC_ZERO(concat_binary(&other, &other, &copy));
    CHECK_BINARY(&other, prefix_appended, sizeof(prefix_appended));

    CHECK_RC_ZERO(slice_binary(&slice, &concat, 1, 3));
    CHECK_BINARY(&slice, sliced, sizeof(sliced));

    CHECK_RC_ZERO(slice_binary(&concat, &concat, 50, 8));
    CHECK_SIZE_EQUAL(rxvm_bin_len(&concat), 0, "binary_length after out-of-range slice");

    CHECK_RC_ZERO(set_binary(&large_source, large_binary, sizeof(large_binary)));
    CHECK_RC_ZERO(set_binary(&retained_dest, retained_binary, sizeof(retained_binary)));
    test_value_alloc_fail_after = 0;
    CHECK_INT_EQUAL(slice_binary(&retained_dest, &large_source, 0,
                                 sizeof(large_binary)), -1,
                    "binary slice allocation failure result");
    test_value_alloc_fail_after = SIZE_MAX;
    CHECK_BINARY(&retained_dest, retained_binary, sizeof(retained_binary));

    set_null_string(&large_source, large_string);
    set_null_string(&retained_dest, "keep");
    test_value_alloc_fail_after = 0;
    CHECK_INT_EQUAL(string_slice_at(&retained_dest, &large_source, 0,
                                    strlen(large_string)), -1,
                    "string slice allocation failure result");
    test_value_alloc_fail_after = SIZE_MAX;
    CHECK_SIZE_EQUAL(rxvm_str_len(&retained_dest), 4,
                     "string slice destination length after allocation failure");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&retained_dest), "keep", 4), 0,
                    "string slice destination bytes after allocation failure");

    CHECK_RC_ZERO(set_binary(&other, 0, 0));
    CHECK_RC_ZERO(concat_binary(&other, &other, &other));
    CHECK_SIZE_EQUAL(rxvm_bin_len(&other), 0, "binary_length after empty self concat");

    clear_value(&v);
    clear_value(&copy);
    clear_value(&other);
    clear_value(&concat);
    clear_value(&slice);
    clear_value(&large_source);
    clear_value(&retained_dest);

    printf("--- Binary Buffer Tests Finished ---\n");
}

void test_reference_cells() {
    value local;
    value attribute;
    rxvm_reference_cell *cell;

    printf("\n--- Running Reference Cell Tests ---\n");

    value_init(&local);
    value_init(&attribute);
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&local), 0, "new value reference_identity");
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&local), 0, "new value reference_payload");

    cell = rxvm_reference_cell_create(RXVM_REF_LOCAL, &local, 0, 1, "local");
    CHECK_POINTER_NOT_NULL(cell, "created reference cell");
    CHECK_SIZE_EQUAL(cell->retain_count, 1, "initial retain_count");
    CHECK_INT_EQUAL(cell->state, RXVM_REF_VALID, "initial reference state");
    CHECK_INT_EQUAL(cell->owner_kind, RXVM_REF_LOCAL, "initial owner kind");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(cell), &local, "initial reference target");
    CHECK_SIZE_EQUAL(cell->owner_generation, 1, "initial owner generation");

    rxvm_reference_cell_retain(cell);
    CHECK_SIZE_EQUAL(cell->retain_count, 2, "retain_count after retain");

    rxvm_reference_cell_invalidate(cell);
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 0, "invalidated reference validity");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(cell), 0, "invalidated reference target");
    CHECK_SIZE_EQUAL(cell->retain_count, 2, "retain_count after invalidate");

    rxvm_reference_cell_retarget(cell, RXVM_REF_ATTRIBUTE, &attribute, &local, 2, "attr");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 1, "retargeted reference validity");
    CHECK_INT_EQUAL(cell->owner_kind, RXVM_REF_ATTRIBUTE, "retargeted owner kind");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(cell), &attribute, "retargeted reference target");
    CHECK_POINTER_EQUAL(cell->owner, &local, "retargeted owner");
    CHECK_SIZE_EQUAL(cell->owner_generation, 2, "retargeted owner generation");

    rxvm_reference_cell_release(cell);
    CHECK_SIZE_EQUAL(cell->retain_count, 1, "retain_count after release");
    rxvm_reference_cell_release(cell);

    clear_value(&local);
    clear_value(&attribute);
    printf("--- Reference Cell Tests Finished ---\n");
}

void test_reference_identity_helpers() {
    value target;
    value other;
    rxvm_reference_cell *cell;
    rxvm_reference_cell *same_cell;
    uint64_t original_id;

    printf("\n--- Running Reference Identity Helper Tests ---\n");

    value_init(&target);
    value_init(&other);

    cell = rxvm_reference_identity_for(&target, RXVM_REF_ARGUMENT, 0, 10, "arg");
    CHECK_POINTER_NOT_NULL(cell, "created identity cell");
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&target), cell, "target identity pointer");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(cell), &target, "identity target");
    CHECK_SIZE_EQUAL(cell->retain_count, 1, "identity retain_count");
    CHECK_INT_EQUAL(cell->owner_kind, RXVM_REF_ARGUMENT, "identity owner kind");
    original_id = cell->id;

    same_cell = rxvm_reference_identity_for(&target, RXVM_REF_GLOBAL, &other, 11, "global");
    CHECK_POINTER_EQUAL(same_cell, cell, "canonical identity cell");
    CHECK_SIZE_EQUAL(cell->id, original_id, "canonical identity id");
    CHECK_INT_EQUAL(cell->owner_kind, RXVM_REF_GLOBAL, "retargeted identity owner kind");
    CHECK_POINTER_EQUAL(cell->owner, &other, "retargeted identity owner");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(cell), &target, "retargeted identity target");

    rxvm_reference_cell_retain(cell);
    CHECK_SIZE_EQUAL(cell->retain_count, 2, "identity retain_count after payload retain");

    rxvm_reference_identity_invalidate(&target);
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&target), cell, "identity pointer after invalidate");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 0, "identity validity after invalidate");

    same_cell = rxvm_reference_identity_for(&target, RXVM_REF_LOCAL, 0, 12, "local");
    CHECK_POINTER_EQUAL(same_cell, cell, "reused identity cell after invalidate");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 1, "identity validity after reuse");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(cell), &target, "identity target after reuse");

    rxvm_reference_identity_release(&target);
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&target), 0, "identity pointer after release");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 0, "identity validity after release");
    CHECK_SIZE_EQUAL(cell->retain_count, 1, "identity retain_count after storage release");
    rxvm_reference_cell_release(cell);

    clear_value(&target);
    clear_value(&other);
    printf("--- Reference Identity Helper Tests Finished ---\n");
}

void test_reference_context_allocator() {
    rxvm_reference_context refs;
    value target;
    value other;
    rxvm_reference_cell *cell;
    rxvm_reference_cell *reused_cell;
    uint64_t first_id;

    printf("\n--- Running Reference Context Allocator Tests ---\n");

    rxvm_reference_context_init(&refs);
    value_init(&target);
    value_init(&other);

    cell = rxvm_reference_identity_for_context(&refs, &target, RXVM_REF_LOCAL, 0, 60, "ctx-target");
    CHECK_POINTER_NOT_NULL(cell, "context identity cell");
    CHECK_SIZE_EQUAL(cell->id, 1, "first context reference id");
    CHECK_POINTER_EQUAL(cell->context, &refs, "reference context pointer");
    CHECK_SIZE_EQUAL(refs.active_count, 1, "active count after context create");
    CHECK_SIZE_EQUAL(refs.free_count, 0, "free count after context create");
    CHECK_POINTER_EQUAL(rxvm_reference_context_find(&refs, cell->id), cell, "context root lookup");
    first_id = cell->id;

    rxvm_reference_cell_retain(cell);
    rxvm_reference_identity_release(&target);
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 0, "context cell invalid after identity release");
    CHECK_SIZE_EQUAL(refs.active_count, 1, "retained invalid cell remains active");
    CHECK_SIZE_EQUAL(refs.free_count, 0, "retained invalid cell not on free list");

    rxvm_reference_cell_release(cell);
    CHECK_SIZE_EQUAL(refs.active_count, 0, "active count after last release");
    CHECK_SIZE_EQUAL(refs.free_count, 1, "free count after last release");
    CHECK_POINTER_EQUAL(rxvm_reference_context_find(&refs, first_id), 0, "released cell removed from root lookup");

    reused_cell = rxvm_reference_identity_for_context(&refs, &other, RXVM_REF_GLOBAL, 0, 61, "ctx-other");
    CHECK_POINTER_EQUAL(reused_cell, cell, "context free-list cell reused");
    CHECK_SIZE_EQUAL(reused_cell->id, 2, "reused cell gets fresh context id");
    CHECK_SIZE_EQUAL(refs.active_count, 1, "active count after reuse");
    CHECK_SIZE_EQUAL(refs.free_count, 0, "free count after reuse");

    clear_value(&other);
    CHECK_SIZE_EQUAL(refs.active_count, 0, "active count after clearing reused target");
    CHECK_SIZE_EQUAL(refs.free_count, 1, "free count after clearing reused target");

    rxvm_reference_context_free(&refs);
    CHECK_SIZE_EQUAL(refs.active_count, 0, "active count after context free");
    CHECK_SIZE_EQUAL(refs.free_count, 0, "free count after context free");

    clear_value(&target);
    printf("--- Reference Context Allocator Tests Finished ---\n");
}

void test_reference_payload_copy_and_clear() {
    value target;
    value ref;
    value copy;
    rxvm_reference_cell *cell;

    printf("\n--- Running Reference Payload Copy/Clear Tests ---\n");

    value_init(&target);
    value_init(&ref);
    value_init(&copy);

    cell = rxvm_reference_identity_for(&target, RXVM_REF_LOCAL, 0, 20, "payload-target");
    CHECK_POINTER_NOT_NULL(cell, "payload target identity");
    rxvm_reference_value_set_payload(&ref, cell);
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&ref), cell, "reference payload pointer");
    CHECK_SIZE_EQUAL(cell->retain_count, 2, "retain_count after setting payload");

    copy_value(&copy, &ref);
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&copy), cell, "copied reference payload pointer");
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&copy), 0, "copy does not inherit source identity");
    CHECK_SIZE_EQUAL(cell->retain_count, 3, "retain_count after copying payload");

    value_zero(&ref);
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&ref), 0, "payload released by value_zero");
    CHECK_SIZE_EQUAL(cell->retain_count, 2, "retain_count after zeroing payload value");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 1, "target still valid after payload zero");

    clear_value(&copy);
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&copy), 0, "payload released by clear_value");
    CHECK_SIZE_EQUAL(cell->retain_count, 1, "retain_count after clearing payload copy");

    rxvm_reference_value_set_payload(&ref, cell);
    CHECK_SIZE_EQUAL(cell->retain_count, 2, "retain_count after resetting payload");
    set_null_string(&ref, "plain-value");
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&ref), 0, "string assignment releases reference payload");
    CHECK_SIZE_EQUAL(cell->retain_count, 1, "retain_count after scalar assignment");

    rxvm_reference_cell_retain(cell);
    clear_value(&target);
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 0, "target identity invalidated by clear_value");
    CHECK_SIZE_EQUAL(cell->retain_count, 1, "retain_count after clearing target storage");
    rxvm_reference_cell_release(cell);

    clear_value(&ref);
    printf("--- Reference Payload Copy/Clear Tests Finished ---\n");
}

void test_reference_copy_preserves_destination_identity() {
    value source;
    value dest;
    rxvm_reference_cell *source_identity;
    rxvm_reference_cell *dest_identity;

    printf("\n--- Running Reference Copy Destination Identity Tests ---\n");

    value_init(&source);
    value_init(&dest);

    set_null_string(&source, "source");
    source_identity = rxvm_reference_identity_for(&source, RXVM_REF_LOCAL, 0, 30, "source");
    dest_identity = rxvm_reference_identity_for(&dest, RXVM_REF_LOCAL, 0, 31, "dest");

    CHECK_POINTER_NOT_NULL(source_identity, "source identity");
    CHECK_POINTER_NOT_NULL(dest_identity, "dest identity");
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&dest), dest_identity, "destination identity before copy");

    copy_value(&dest, &source);
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&dest), dest_identity, "destination identity preserved by copy");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(dest_identity), &dest, "destination identity target after copy");
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&source), source_identity, "source identity preserved by copy");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(source_identity), &source, "source identity target after copy");
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&dest), rxvm_reference_value_payload(&source), "ordinary copy has no reference payload");
    CHECK_SIZE_EQUAL(rxvm_str_len(&dest), rxvm_str_len(&source), "copied string length");

    clear_value(&source);
    clear_value(&dest);
    printf("--- Reference Copy Destination Identity Tests Finished ---\n");
}

void test_reference_move_transfers_identity_and_payload() {
    value target;
    value source;
    value dest;
    rxvm_reference_cell *payload_cell;
    rxvm_reference_cell *source_identity;
    rxvm_reference_cell *dest_identity;

    printf("\n--- Running Reference Move Identity/Payload Tests ---\n");

    value_init(&target);
    value_init(&source);
    value_init(&dest);

    payload_cell = rxvm_reference_identity_for(&target, RXVM_REF_GLOBAL, 0, 40, "payload");
    source_identity = rxvm_reference_identity_for(&source, RXVM_REF_LOCAL, 0, 41, "source");
    dest_identity = rxvm_reference_identity_for(&dest, RXVM_REF_LOCAL, 0, 42, "dest");
    rxvm_reference_cell_retain(dest_identity);
    rxvm_reference_value_set_payload(&source, payload_cell);

    CHECK_SIZE_EQUAL(payload_cell->retain_count, 2, "payload retain_count before move");
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&source), source_identity, "source identity before move");
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&dest), dest_identity, "dest identity before move");

    move_value(&dest, &source);
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&source), 0, "source identity cleared by move");
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&source), 0, "source payload cleared by move");
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&dest), source_identity, "source identity transferred to dest");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(source_identity), &dest, "transferred identity retargeted to dest");
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&dest), payload_cell, "payload moved to dest");
    CHECK_SIZE_EQUAL(payload_cell->retain_count, 2, "payload retain_count unchanged by move");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(dest_identity), 0, "old dest identity invalidated by move");
    CHECK_SIZE_EQUAL(dest_identity->retain_count, 1, "old dest identity retained only by test");
    rxvm_reference_cell_release(dest_identity);

    clear_value(&dest);
    CHECK_SIZE_EQUAL(payload_cell->retain_count, 1, "payload retain_count after clearing moved dest");
    clear_value(&target);
    clear_value(&source);
    printf("--- Reference Move Identity/Payload Tests Finished ---\n");
}

void test_reference_attribute_storage_lifecycle() {
    value array;
    value *first;
    value *second;
    value *third;
    rxvm_reference_cell *first_cell;
    rxvm_reference_cell *second_cell;
    rxvm_reference_cell *third_cell;

    printf("\n--- Running Reference Attribute Storage Lifecycle Tests ---\n");

    value_init(&array);
    set_num_attributes(&array, 3);
    first = rxvm_attr_at(&array, 0);
    second = rxvm_attr_at(&array, 1);
    third = rxvm_attr_at(&array, 2);

    first_cell = rxvm_reference_identity_for(first, RXVM_REF_ATTRIBUTE, &array, 50, "first");
    second_cell = rxvm_reference_identity_for(second, RXVM_REF_ATTRIBUTE, &array, 50, "second");
    third_cell = rxvm_reference_identity_for(third, RXVM_REF_ATTRIBUTE, &array, 50, "third");
    rxvm_reference_cell_retain(first_cell);
    rxvm_reference_cell_retain(second_cell);
    rxvm_reference_cell_retain(third_cell);

    delete_attributes(&array, 0, 1);
    CHECK_SIZE_EQUAL(rxvm_num_attrs(&array), 2, "attribute count after delete");
    CHECK_POINTER_EQUAL(rxvm_attr_at(&array, 0), second, "second physical storage moved to first logical slot");
    CHECK_POINTER_EQUAL(rxvm_attr_at(&array, 1), third, "third physical storage moved to second logical slot");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(first_cell), 0, "deleted first storage invalidated");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(second_cell), 1, "second storage remains valid after delete");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(third_cell), 1, "third storage remains valid after delete");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(second_cell), second, "second reference follows physical storage");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(third_cell), third, "third reference follows physical storage");

    set_num_attributes(&array, 1);
    CHECK_SIZE_EQUAL(rxvm_num_attrs(&array), 1, "attribute count after shrink");
    CHECK_POINTER_EQUAL(rxvm_attr_at(&array, 0), second, "remaining physical storage after shrink");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(second_cell), 1, "remaining storage stays valid after shrink");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(third_cell), 0, "shrunk-away storage invalidated");

    clear_value(&array);
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(second_cell), 0, "remaining storage invalidated by parent clear");
    CHECK_SIZE_EQUAL(first_cell->retain_count, 1, "first test retain after parent clear");
    CHECK_SIZE_EQUAL(second_cell->retain_count, 1, "second test retain after parent clear");
    CHECK_SIZE_EQUAL(third_cell->retain_count, 1, "third test retain after parent clear");
    rxvm_reference_cell_release(first_cell);
    rxvm_reference_cell_release(second_cell);
    rxvm_reference_cell_release(third_cell);

    printf("--- Reference Attribute Storage Lifecycle Tests Finished ---\n");
}

void test_reference_attribute_trim_policy() {
    value array;
    value *old_first;
    value *old_removed;
    rxvm_reference_cell *first_cell;
    rxvm_reference_cell *removed_cell;
    size_t large_capacity;

    printf("\n--- Running Reference Attribute Trim Policy Tests ---\n");

    value_init(&array);
    set_num_attributes(&array, 128);
    large_capacity = rxvm_value_max_attributes(&array);
    old_first = rxvm_attr_at(&array, 0);
    old_removed = rxvm_attr_at(&array, 64);

    first_cell = rxvm_reference_identity_for(old_first, RXVM_REF_ATTRIBUTE, &array, 70, "trim-first");
    removed_cell = rxvm_reference_identity_for(old_removed, RXVM_REF_ATTRIBUTE, &array, 70, "trim-removed");
    rxvm_reference_cell_retain(first_cell);
    rxvm_reference_cell_retain(removed_cell);

    set_num_attributes(&array, 4);
    CHECK_SIZE_EQUAL(rxvm_num_attrs(&array), 4, "trimmed attribute count");
    CHECK_SIZE_EQUAL(rxvm_value_max_attributes(&array), large_capacity, "ordinary shrink retains capacity");
    CHECK_POINTER_EQUAL(rxvm_attr_at(&array, 0), old_first, "ordinary shrink retains active storage");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(first_cell), 1, "active storage remains valid after shrink");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(first_cell), old_first, "active reference stays in retained storage");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(removed_cell), 0, "removed storage invalidated by shrink");

    reclaim_attribute_storage(&array);
    CHECK_INT_EQUAL(rxvm_value_max_attributes(&array) < large_capacity, 1, "explicit reclamation trims capacity");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(first_cell), 1, "active storage remains valid after reclamation");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(first_cell), rxvm_attr_at(&array, 0), "active reference retargeted after reclamation");
    CHECK_INT_EQUAL(rxvm_reference_cell_target(first_cell) != old_first, 1, "active reference moved by reclamation");

    clear_value(&array);
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(first_cell), 0, "trimmed active storage invalidated by clear");
    CHECK_SIZE_EQUAL(first_cell->retain_count, 1, "first trim test retain after clear");
    CHECK_SIZE_EQUAL(removed_cell->retain_count, 1, "removed trim test retain after clear");
    rxvm_reference_cell_release(first_cell);
    rxvm_reference_cell_release(removed_cell);

    printf("--- Reference Attribute Trim Policy Tests Finished ---\n");
}

void test_reference_lifetime_release_helper() {
    value root;
    value target;
    rxvm_reference_cell *root_cell;
    rxvm_reference_cell *attr_cell;
    rxvm_reference_cell *payload_cell;

    printf("\n--- Running Reference Lifetime Release Helper Tests ---\n");

    value_init(&root);
    value_init(&target);
    set_num_attributes(&root, 1);

    root_cell = rxvm_reference_identity_for(&root, RXVM_REF_LOCAL, 0, 80, "lifetime-root");
    attr_cell = rxvm_reference_identity_for(rxvm_attr_at(&root, 0), RXVM_REF_ATTRIBUTE, &root, 80, "lifetime-attr");
    payload_cell = rxvm_reference_identity_for(&target, RXVM_REF_LOCAL, 0, 80, "lifetime-payload");

    rxvm_reference_cell_retain(root_cell);
    rxvm_reference_cell_retain(attr_cell);
    rxvm_reference_cell_retain(payload_cell);
    rxvm_reference_value_set_payload(rxvm_attr_at(&root, 0), payload_cell);

    CHECK_SIZE_EQUAL(payload_cell->retain_count, 3, "payload retain before lifetime release");
    release_value_reference_lifetime(&root);

    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&root), 0, "root identity released by lifetime release");
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(rxvm_attr_at(&root, 0)), 0, "attribute identity released by lifetime release");
    CHECK_POINTER_EQUAL(rxvm_reference_value_payload(rxvm_attr_at(&root, 0)), 0, "attribute payload released by lifetime release");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(root_cell), 0, "root cell invalid after lifetime release");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(attr_cell), 0, "attribute cell invalid after lifetime release");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(payload_cell), 1, "payload target remains valid after lifetime release");
    CHECK_SIZE_EQUAL(payload_cell->retain_count, 2, "payload retain after lifetime release");

    clear_value(&root);
    clear_value(&target);
    rxvm_reference_cell_release(root_cell);
    rxvm_reference_cell_release(attr_cell);
    rxvm_reference_cell_release(payload_cell);

    printf("--- Reference Lifetime Release Helper Tests Finished ---\n");
}

void test_oversized_reuse_policy() {
    value vs, vd, vb, vo;
    const char *ordinary_string;
    void *ordinary_decimal;
    const void *ordinary_binary;
    const char *oversized_string;
    void *oversized_decimal;
    const void *oversized_binary;
    value *oversized_attributes;

    printf("\n--- Running Oversized Reuse Policy Tests ---\n");

    value_init(&vs);
    value_init(&vd);
    value_init(&vb);
    value_init(&vo);
    prep_string_buffer(&vs, 8000u);
    CHECK_INT_EQUAL(vs.kind == RXVM_VAL_STR && vs.u.str != 0, 1, "ordinary string allocation");
    ordinary_string = rxvm_str_ptr(&vs);
    ordinary_decimal = rxvm_value_reserve_decimal(&vd, 8000u);
    CHECK_POINTER_NOT_NULL(ordinary_decimal, "ordinary decimal allocation");
    rxvm_value_set_decimal_length(&vd, 1u);
    CHECK_RC_ZERO(prep_binary_buffer(&vb, 8000u));
    ordinary_binary = rxvm_bin_ptr(&vb);

    value_zero(&vs);
    value_zero(&vd);
    value_zero(&vb);
    CHECK_POINTER_EQUAL(rxvm_str_ptr(&vs), ordinary_string,
                        "ordinary string capacity remains sticky");
    CHECK_POINTER_EQUAL(rxvm_value_decimal_data(&vd), ordinary_decimal,
                        "ordinary decimal capacity remains sticky");
    CHECK_POINTER_EQUAL(rxvm_bin_ptr(&vb), ordinary_binary,
                        "ordinary binary capacity remains sticky");

    prep_string_buffer(&vs, RXVM_MEMORY_MAX_STANDARD_SIZE + 1u);
    CHECK_INT_EQUAL(RXVM_VALUE_STRING_CAPACITY(&vs) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "string grows into oversized extent");
    CHECK_POINTER_NOT_NULL(
            rxvm_value_reserve_decimal(
                    &vd, RXVM_MEMORY_MAX_STANDARD_SIZE + 1u),
            "oversized decimal allocation");
    rxvm_value_set_decimal_length(&vd, 1u);
    CHECK_RC_ZERO(prep_binary_buffer(
            &vb, RXVM_MEMORY_MAX_STANDARD_SIZE + 1u));
    CHECK_INT_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&vb) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "binary grows into oversized extent");
    set_num_attributes(&vo, 128u);
    CHECK_SIZE_EQUAL(rxvm_value_max_attributes(&vo), 128u,
                     "attribute storage grows beyond typed silos");
    oversized_string = rxvm_str_ptr(&vs);
    oversized_decimal = rxvm_value_decimal_data(&vd);
    oversized_binary = rxvm_bin_ptr(&vb);
    oversized_attributes = rxvm_value_attribute_buffers(&vo)[0];

    value_zero(&vs);
    value_zero(&vd);
    value_zero(&vb);
    value_zero(&vo);
    CHECK_POINTER_EQUAL(rxvm_str_ptr(&vs), oversized_string,
                        "oversized string capacity remains sticky");
    CHECK_INT_EQUAL(RXVM_VALUE_STRING_CAPACITY(&vs) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "oversized string capacity survives logical reset");
    CHECK_POINTER_EQUAL(rxvm_value_decimal_data(&vd), oversized_decimal,
                        "oversized decimal capacity remains sticky");
    CHECK_INT_EQUAL(rxvm_value_decimal_capacity(&vd) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "oversized decimal capacity survives logical reset");
    CHECK_POINTER_EQUAL(rxvm_bin_ptr(&vb), oversized_binary,
                        "oversized binary capacity remains sticky");
    CHECK_INT_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&vb) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "oversized binary capacity survives logical reset");
    CHECK_SIZE_EQUAL(rxvm_value_max_attributes(&vo), 128u,
                     "oversized attribute capacity survives logical reset");
    CHECK_POINTER_EQUAL(rxvm_value_attribute_buffers(&vo)[0],
                        oversized_attributes,
                        "oversized attribute storage remains sticky");

    clear_value(&vs);
    clear_value(&vd);
    clear_value(&vb);
    clear_value(&vo);
    printf("--- Oversized Reuse Policy Tests Finished ---\n");
}

void test_value_layout_and_string_sidecar() {
    value source;
    value copy;
    value moved;
    const char *sticky_buffer;

    printf("\n--- Running Value Layout and String Sidecar Tests ---\n");

    value_init(&source);
    value_init(&copy);
    value_init(&moved);

    {
        size_t expected_size = 64u;
        CHECK_SIZE_EQUAL(sizeof(value), expected_size,
                         "UOR64 single-domain union value layout size");
        CHECK_INT_EQUAL(offsetof(value, u.dec_fast_coeff) < expected_size, 1,
                        "inline 62-bit fast decimal coefficient stays inside 64B value");
    }
    CHECK_INT_EQUAL(source.kind, RXVM_VAL_NONE,
                    "UOR24 starts in RXVM_VAL_NONE without a heap sidecar");
    CHECK_SIZE_EQUAL(RXVM_VALUE_STRING_CAPACITY(&source), 0u,
                     "UOR24 starts with zero string capacity");
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_length(&source, (size_t)UINT32_MAX),
            0,
            "L32S accepts its maximum logical string length");
    CHECK_SIZE_EQUAL(rxvm_str_len(&source), (size_t)UINT32_MAX,
                     "L32S stores its maximum logical string length exactly");
#ifndef NUTF8
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_chars(&source, (size_t)UINT32_MAX),
            0,
            "L32S accepts its maximum string character count");
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_cache_byte_pos(
                    &source, (size_t)UINT32_MAX),
            0,
            "L32S accepts its maximum UTF byte cache position");
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_cache_char_pos(
                    &source, (size_t)UINT32_MAX),
            0,
            "L32S accepts its maximum UTF character cache position");
#endif
#if SIZE_MAX > UINT32_MAX
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_length(
                    &source, (size_t)UINT32_MAX + 1u),
            -1,
            "L32S rejects an over-wide string length");
    CHECK_SIZE_EQUAL(rxvm_str_len(&source), (size_t)UINT32_MAX,
                     "rejected L32S string length leaves the field unchanged");
    CHECK_INT_EQUAL(
            set_string_validated(
                    &source, "", (size_t)UINT32_MAX + 1u),
            -1,
            "validated L32S ingress rejects an over-wide logical length");
    CHECK_SIZE_EQUAL(rxvm_str_len(&source), (size_t)UINT32_MAX,
                     "rejected validated ingress does not mutate the value");
#ifndef NUTF8
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_chars(
                    &source, (size_t)UINT32_MAX + 1u),
            -1,
            "L32S rejects an over-wide character count");
    CHECK_SIZE_EQUAL(rxvm_str_chars(&source), (size_t)UINT32_MAX,
                     "rejected L32S character count is failure-atomic");
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_cache_byte_pos(
                    &source, (size_t)UINT32_MAX + 1u),
            -1,
            "L32S rejects an over-wide UTF byte cache position");
    CHECK_SIZE_EQUAL(rxvm_str_cache_byte_pos(&source), (size_t)UINT32_MAX,
                     "rejected L32S byte cache position is failure-atomic");
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_cache_char_pos(
                    &source, (size_t)UINT32_MAX + 1u),
            -1,
            "L32S rejects an over-wide UTF character cache position");
    CHECK_SIZE_EQUAL(rxvm_str_cache_char_pos(&source), (size_t)UINT32_MAX,
                     "rejected L32S character cache position is failure-atomic");
#endif
#endif
#ifndef NUTF8
    source.u.str->byte_len = 0;
    source.u.str->char_len = UINT32_MAX;
    source.u.str->cache_byte_pos = 0;
    source.u.str->cache_char_pos = UINT32_MAX - 2u;
    string_cache_seek_char(&source, (size_t)UINT32_MAX - 1u);
    CHECK_SIZE_EQUAL(rxvm_str_cache_char_pos(&source),
                     (size_t)UINT32_MAX - 1u,
                     "L32S UTF seek handles positions above INT_MAX");
    string_cache_seek_char(&source, (size_t)UINT32_MAX - 3u);
    CHECK_SIZE_EQUAL(rxvm_str_cache_char_pos(&source),
                     (size_t)UINT32_MAX - 3u,
                     "L32S UTF reverse seek avoids signed-difference overflow");
#endif
    clear_value(&source);

    set_string(&source, "", 0u);
    CHECK_INT_EQUAL(RXVM_VALUE_STRING_IS_ALLOCATED(&source), 1,
                    "first zero-length string prepares inline SSO storage");
    CHECK_SIZE_EQUAL(RXVM_VALUE_STRING_CAPACITY(&source),
                     RXVM_SSO_MAX_LEN,
                     "first string uses inline 43B SSO capacity");
    sticky_buffer = rxvm_str_ptr(&source);

    set_null_string(&source, "sticky");
    CHECK_POINTER_EQUAL(rxvm_str_ptr(&source), sticky_buffer,
                        "small string reuses inline SSO buffer");
    value_zero(&source);
    CHECK_INT_EQUAL(source.kind, RXVM_VAL_NONE,
                    "logical reset clears inline SSO in O(1) without heap retention");

    {
        char field[RXVM_SSO_MAX_LEN + 2u];
        memset(field, 'a', sizeof(field));
        field[sizeof(field) - 1u] = '\0';
        set_known_utf8_string(&source, field, RXVM_SSO_MAX_LEN, RXVM_SSO_MAX_LEN);
        CHECK_INT_EQUAL(source.kind, RXVM_VAL_SSO, "last inline PARSE field size");
        CHECK_INT_EQUAL(rxvm_str_ptr(&source)[RXVM_SSO_MAX_LEN], 0,
                        "inline field has space for its terminator");
        set_known_utf8_string(&source, field, sizeof(field) - 1u, sizeof(field) - 1u);
        CHECK_INT_EQUAL(source.kind, RXVM_VAL_STR, "first heap PARSE field size");
        sticky_buffer = rxvm_str_ptr(&source);
        set_null_string(&source, sticky_buffer);
        CHECK_POINTER_EQUAL(rxvm_str_ptr(&source), sticky_buffer,
                            "self-assignment keeps the existing heap buffer");
        CHECK_SIZE_EQUAL(rxvm_str_len(&source), sizeof(field) - 1u,
                         "self-assignment keeps the heap length");
        CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&source), field, sizeof(field)), 0,
                        "self-assignment keeps all bytes including the terminator");
        clear_value(&source);
    }

    set_null_string(&source, "moved");
    copy_string_value(&copy, &source);
    CHECK_SIZE_EQUAL(rxvm_str_len(&copy), rxvm_str_len(&source),
                     "string copy preserves length");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&copy), rxvm_str_ptr(&source),
                           rxvm_str_len(&source)),
                    0, "string copy preserves bytes");
    CHECK_INT_EQUAL(rxvm_str_ptr(&copy) != rxvm_str_ptr(&source), 1,
                    "<=64B copy retains destination-owned storage");

    move_value(&moved, &source);
    CHECK_SIZE_EQUAL(rxvm_str_len(&moved), 5u,
                     "string move preserves length");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&moved), "moved", 5u),
                    0, "string move preserves bytes");
    CHECK_POINTER_EQUAL(rxvm_str_ptr(&moved), moved.u.sso.data,
                        "SSO move lands in destination's inline SSO buffer");
    CHECK_INT_EQUAL(source.kind, RXVM_VAL_NONE,
                    "source loses the transferred sidecar");
    CHECK_SIZE_EQUAL(RXVM_VALUE_STRING_CAPACITY(&source), 0u,
                     "source resets to zero string capacity");

    clear_value(&source);
    clear_value(&copy);
    clear_value(&moved);
    CHECK_INT_EQUAL(moved.kind, RXVM_VAL_NONE,
                    "destruction releases the string sidecar");
    CHECK_SIZE_EQUAL(RXVM_VALUE_STRING_CAPACITY(&moved), 0u,
                     "destruction restores zero string capacity");

    printf("--- Value Layout and String Sidecar Tests Finished ---\n");
}

static int typed_string_finalizations;

static void typed_string_finalize(void *raw) {
    (void)raw;
    ++typed_string_finalizations;
}

/* Under single-domain union registers (UOR-STEP-03), typed string setters
 * transition the destination to RXVM_VAL_STR/CSTR (retiring any prior active
 * domain) while preserving public/library status flags, interned object_type,
 * and destination reference_identity. */
static void test_typed_string_components(void) {
    static const char text[] = { 'A', '\0', (char)0xc2, (char)0xa9 };
    static const char literal_text[] = { 'B', '\0', (char)0xc3, (char)0xa9 };
    static const unsigned char payload[] = { 0x12, 0x34 };
    static const rxvm_native_payload_ops payload_ops = {
            "typed-string-test", 0, typed_string_finalize
    };
    static const RxGraphTypeRef box_type = {
            "typed-string.box", 16u, 0, 0, 0, RX_GRAPH_NONE, 0, 0
    };
    const uint32_t retained_flags =
            REGTP_NOTSYM | UINT32_C(0x01014000) |
            RXFLAG_VM_OBJECT_UNINITIALIZED;
    const uint32_t string_flags = RXFLAG_VM_UTF8_VALID |
            RXFLAG_VM_UTF8_COUNT_VALID | RXFLAG_LANG_NORMAL_FORM_MASK;
    value source, dest, target;
    rxvm_reference_cell *identity, *payload_cell;
    string_constant *literal;

    printf("\n--- Running Typed String Component Tests ---\n");
    value_init(&source);
    value_init(&dest);
    value_init(&target);
    set_string(&source, (char *)text, sizeof(text));
    mark_string_normalization_certificates(&source, RXFLAG_LANG_NORMAL_NFC);
    source.status.all_type_flags |= REGTP_VAL | UINT32_C(0x02020000);
    typed_string_finalizations = 0;
    CHECK_RC_ZERO(set_native_payload(&dest, payload, sizeof(payload),
                                     &payload_ops,
                                     RXVM_NATIVE_PAYLOAD_FLAG_BITCOPY_SAFE));
    rxvm_value_set_object_type(&dest, &box_type);
    identity = rxvm_reference_identity_for(
            &dest, RXVM_REF_LOCAL, 0, 1u, "typed-string-dest");
    dest.status.all_type_flags = retained_flags | RXFLAG_LANG_NORMAL_FORM_MASK;

    copy_string_component(&dest, &source);
    CHECK_INT_EQUAL(typed_string_finalizations, 1,
                    "transitioning native payload to string finalizes prior payload");
    CHECK_SIZE_EQUAL(rxvm_str_len(&dest), sizeof(text), "typed string byte length");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&dest), text, sizeof(text)), 0,
                    "typed string exact embedded-NUL bytes");
    CHECK_INT_EQUAL(rxvm_str_ptr(&dest) != rxvm_str_ptr(&source), 1,
                    "typed string owns its destination storage");
    CHECK_STATUS(&dest, ~string_flags, retained_flags);
    CHECK_STATUS(&dest, RXFLAG_LANG_NORMAL_FORM_MASK, RXFLAG_LANG_NORMAL_NFC);
#ifndef NUTF8
    CHECK_SIZE_EQUAL(rxvm_str_chars(&dest), 3u, "typed string character length");
    CHECK_SIZE_EQUAL(rxvm_str_cache_byte_pos(&dest), 0u, "typed string resets byte cursor");
    CHECK_SIZE_EQUAL(rxvm_str_cache_char_pos(&dest), 0u, "typed string resets character cursor");
    CHECK_STATUS(&dest, RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID, 3u);
#endif
    CHECK_POINTER_EQUAL(rxvm_value_object_type(&dest), &box_type, "typed string preserves type");
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&dest), identity, "typed string preserves identity");

    /* Also verify reference payload release when copy_string_component overwrites RXVM_VAL_REF. */
    payload_cell = rxvm_reference_identity_for(
            &target, RXVM_REF_LOCAL, 0, 1u, "typed-string-payload");
    rxvm_reference_value_set_payload(&dest, payload_cell);
    rxvm_value_set_object_type(&dest, &box_type);
    CHECK_SIZE_EQUAL(payload_cell->retain_count, 2u, "reference payload retained before string overwrite");

    /* Source object state must not be imported into an initialized destination. */
    clear_value_uninitialized_object(&dest);
    mark_value_uninitialized_object(&source);
    copy_string_component(&dest, &source);
    CHECK_SIZE_EQUAL(payload_cell->retain_count, 1u, "string overwrite releases reference payload");
    CHECK_INT_EQUAL(value_is_uninitialized_object(&dest), 0,
                    "typed string does not import source initialization state");
    copy_string_component(&dest, &dest);
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&dest), text, sizeof(text)), 0,
                    "typed string self-copy preserves bytes");

    literal = malloc(offsetof(string_constant, string) + sizeof(literal_text) + 1u);
    CHECK_POINTER_NOT_NULL(literal, "typed string literal allocation");
    memset(literal, 0, offsetof(string_constant, string));
    literal->base.type = STRING_CONST;
    literal->string_len = sizeof(literal_text);
#ifndef NUTF8
    literal->string_chars = 3u;
#endif
    memcpy(literal->string, literal_text, sizeof(literal_text));
    literal->string[sizeof(literal_text)] = 0;
    dest.status.all_type_flags = retained_flags | RXFLAG_LANG_NORMAL_FORM_MASK;
    copy_const_string_component(&dest, literal);
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&dest), literal_text, sizeof(literal_text)), 0,
                    "typed literal string exact bytes");
    CHECK_STATUS(&dest, ~string_flags, retained_flags);
    CHECK_STATUS(&dest, RXFLAG_LANG_NORMAL_FORM_MASK, 0u);
#ifndef NUTF8
    CHECK_SIZE_EQUAL(rxvm_str_chars(&dest), 3u, "typed literal complete character span");
    CHECK_SIZE_EQUAL(rxvm_str_cache_byte_pos(&dest), 0u, "typed literal resets byte cursor");
    CHECK_SIZE_EQUAL(rxvm_str_cache_char_pos(&dest), 0u, "typed literal resets character cursor");
#endif
    free(literal);

    value_zero(&source);
    copy_string_component(&dest, &source);
    CHECK_SIZE_EQUAL(rxvm_str_len(&dest), 0u, "typed empty string clears logical byte span");
#ifndef NUTF8
    CHECK_SIZE_EQUAL(rxvm_str_chars(&dest), 0u, "typed empty string clears character span");
#endif
    CHECK_STATUS(&dest, ~string_flags, retained_flags);
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&dest), identity, "typed empty string preserves identity");

    /* Destination-owns-source regression: copying a child SSO/STR/OBJ attribute
     * directly onto its owning parent object must read the child before
     * tearing down the parent's attribute array. */
    set_num_attributes(&dest, 2u);
    set_string(rxvm_attr_at(&dest, 0u), "left", 4u);
    set_string(rxvm_attr_at(&dest, 1u), "right", 5u);
    copy_string_component(&dest, rxvm_attr_at(&dest, 1u));
    CHECK_SIZE_EQUAL(rxvm_num_attrs(&dest), 0u, "parent string overwrite leaves single-domain string");
    CHECK_SIZE_EQUAL(rxvm_str_len(&dest), 5u, "parent SSO child overwrite preserves child length");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&dest), "right", 5u), 0,
                    "parent SSO child overwrite preserves child bytes");

    set_num_attributes(&dest, 2u);
    set_string(rxvm_attr_at(&dest, 1u),
               "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", 64u);
    copy_string_component(&dest, rxvm_attr_at(&dest, 1u));
    CHECK_SIZE_EQUAL(rxvm_str_len(&dest), 64u, "parent heap-STR child overwrite preserves length");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&dest),
                           "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", 64u), 0,
                    "parent heap-STR child overwrite preserves bytes");

    set_num_attributes(&dest, 1u);
    set_num_attributes(rxvm_attr_at(&dest, 0u), 1u);
    set_int(rxvm_attr_at(rxvm_attr_at(&dest, 0u), 0u), 73);
    copy_value(&dest, rxvm_attr_at(&dest, 0u));
    CHECK_SIZE_EQUAL(rxvm_num_attrs(&dest), 1u, "parent whole-value child OBJ overwrite preserves child attrs");
    CHECK_INT_EQUAL((int)rxvm_get_int(rxvm_attr_at(&dest, 0u)), 73,
                    "parent whole-value child OBJ overwrite preserves nested value");

    /* Un-unlinked ATTRLINK quarantine regression (tests_reflection ASan UAF):
     * overwriting an RXVM_OBJ_FLAG_HAS_ATTRLINK parent register mid-execution
     * must defer slab teardown until rxvm_attrlink_quarantine_leave() so
     * writes/reads through surviving ATTRLINK aliases remain memory-safe. */
    rxvm_attrlink_quarantine_enter();
    set_num_attributes(&dest, 2u);
    set_string(rxvm_attr_at(&dest, 0u), "linked_mod", 10u);
    dest.u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
    {
        value *dangling_alias = rxvm_attr_at(&dest, 0u);
        set_int(&dest, 1);
        CHECK_INT_EQUAL((int)rxvm_get_int(&dest), 1,
                        "parent OBJ transitioned cleanly to INT64");
        CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(dangling_alias), "linked_mod", 10u), 0,
                        "quarantined ATTRLINK slot retains pre-overwrite string");
        set_int_or_bin_cursor(dangling_alias, 0);
        CHECK_INT_EQUAL((int)rxvm_get_int(dangling_alias), 0,
                        "quarantined ATTRLINK slot accepts post-overwrite scalar write");
        set_string(dangling_alias,
                   "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", 64u);
    }
    rxvm_attrlink_quarantine_leave();

    clear_value(&dest);
    clear_value(&source);
    clear_value(&target);
    printf("--- Typed String Component Tests Finished ---\n");
}

static int binary_failure_finalizations;

static void binary_failure_finalize(void *raw) {
    (void)raw;
    ++binary_failure_finalizations;
}

static int binary_transform_finalizations;

static void binary_transform_finalize(void *raw) {
    value *v = raw;
    if (rxvm_bin_len(v)) memset(rxvm_mutable_bin_ptr(v), 0xee, rxvm_bin_len(v));
    ++binary_transform_finalizations;
}

static void test_native_binary_transforms(void) {
    static const rxvm_native_payload_ops ops = {
        "binary-transform-test", 0, binary_transform_finalize
    };
    static const unsigned char prefix[] = {0xc2, 0xa2, 0, 'Z'};
    static const unsigned char suffix[] = {'x', 'y'};
    static const unsigned char appended[] = {0xc2, 0xa2, 0, 'Z', 'x', 'y'};
    static const unsigned char doubled[] = {0xc2, 0xa2, 0, 'Z', 0xc2, 0xa2, 0, 'Z'};
    value dest, source;
    value_init(&dest);
    value_init(&source);
    binary_transform_finalizations = 0;

    CHECK_RC_ZERO(set_binary(&dest, prefix, sizeof(prefix)));
    set_string_from_validated_binary(&dest, 3u);
    CHECK_BINARY(&dest, NULL, 0);
    CHECK_SIZE_EQUAL(rxvm_str_len(&dest), sizeof(prefix), "ordinary BINTOS string length");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&dest), prefix, sizeof(prefix)), 0, "ordinary BINTOS bytes");

    set_null_string(&dest, "previous string");
    CHECK_RC_ZERO(set_native_payload(&dest, prefix, sizeof(prefix), &ops, 0));
    set_string_from_validated_binary(&dest, 3u);
    CHECK_SIZE_EQUAL(rxvm_str_len(&dest), sizeof(prefix), "native BINTOS string length");
#ifndef NUTF8
    CHECK_SIZE_EQUAL(rxvm_str_chars(&dest), 3u, "native BINTOS characters");
#endif
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&dest), prefix, sizeof(prefix)), 0, "native BINTOS bytes");
    CHECK_BINARY(&dest, NULL, 0);
    CHECK_POINTER_EQUAL(rxvm_value_native_ops(&dest), NULL, "BINTOS retired provider");
    CHECK_INT_EQUAL(binary_transform_finalizations, 1, "BINTOS finalizer count");

    CHECK_RC_ZERO(set_native_payload(&dest, prefix, sizeof(prefix), &ops, 0));
    CHECK_RC_ZERO(set_binary(&source, suffix, sizeof(suffix)));
    rxvm_reference_cell *dest_id = rxvm_reference_identity_for(
            &dest, RXVM_REF_LOCAL, NULL, 0u, "append-dest-id");
    CHECK_POINTER_NOT_NULL(dest_id, "BAPPEND destination identity");
    CHECK_RC_ZERO(append_binary_value(&dest, &source));
    CHECK_BINARY(&dest, appended, sizeof(appended));
    CHECK_BINARY(&source, suffix, sizeof(suffix));
    CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&dest), dest_id, "BAPPEND preserves destination identity");
    CHECK_INT_EQUAL(binary_transform_finalizations, 2, "distinct BAPPEND finalizer count");

    CHECK_RC_ZERO(set_native_payload(&dest, prefix, sizeof(prefix), &ops, 0));
    CHECK_RC_ZERO(append_binary_value(&dest, &dest));
    CHECK_BINARY(&dest, doubled, sizeof(doubled));
    CHECK_POINTER_EQUAL(rxvm_value_native_ops(&dest), NULL, "BAPPEND retired provider");
    CHECK_INT_EQUAL(binary_transform_finalizations, 3, "self BAPPEND finalizer count");

    CHECK_RC_ZERO(set_native_payload(&dest, prefix, sizeof(prefix), &ops, 0));
    test_value_alloc_fail_after = 0;
    int result = append_binary_value(&dest, &source);
    test_value_alloc_fail_after = SIZE_MAX;
    CHECK_INT_EQUAL(result, -1, "native BAPPEND allocation failure");
    CHECK_BINARY(&dest, NULL, 0);
    CHECK_POINTER_EQUAL(rxvm_value_native_ops(&dest), NULL, "failed BAPPEND retired provider");
    clear_value(&dest);
    clear_value(&source);
    CHECK_INT_EQUAL(binary_transform_finalizations, 4, "one finalization per provider");
}

/* Exercise the actual shared allocation boundaries used by LOAD and BRESIZE.
 * Their handlers signal after these helpers return failure; no VM OOM or
 * program-visible finalizer timing is needed to establish the partial state. */
static void test_binary_failure_states(void) {
    static const unsigned char payload[] = { 0xde, 0xad };
    static const unsigned char replacement[] = { 0x10, 0x20, 0x30, 0x40 };
    static const rxvm_native_payload_ops payload_ops = {
            "binary-failure-test", 0, binary_failure_finalize
    };
    const uint32_t flags = REGTP_NOTSYM | UINT32_C(0x01014000) |
            RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID;
    int mode;

    printf("\n--- Running Binary Failure State Tests ---\n");
    /* LOAD R-only; LOAD native; resize native; ordinary resize growth. */
    for (mode = 0; mode < 4; ++mode) {
        value dest, target;
        rxvm_reference_cell *cell = 0, *identity;
        const char *saved_binary;
        size_t saved_capacity;
        int result;

        value_init(&dest);
        value_init(&target);
        if (mode == 0) {
            cell = rxvm_reference_identity_for(
                    &target, RXVM_REF_LOCAL, 0, 1u, "binary-failure-target");
            CHECK_POINTER_NOT_NULL(cell, "binary failure reference target");
            rxvm_reference_value_set_payload(&dest, cell);
        } else if (mode == 1 || mode == 2) {
            CHECK_RC_ZERO(set_native_payload(&dest, payload, sizeof(payload),
                                             &payload_ops,
                                             RXVM_NATIVE_PAYLOAD_FLAG_BITCOPY_SAFE));
        } else if (mode == 3) {
            CHECK_RC_ZERO(set_binary(&dest, payload, sizeof(payload)));
        }
        identity = rxvm_reference_identity_for(
                &dest, RXVM_REF_LOCAL, 0, 1u, "binary-failure-destination");
        CHECK_POINTER_NOT_NULL(identity, "binary failure destination identity");
        dest.status.all_type_flags = flags;
        saved_binary = rxvm_bin_ptr(&dest);
        saved_capacity = RXVM_VALUE_BINARY_CAPACITY(&dest);
        binary_failure_finalizations = 0;
        test_value_malloc_calls = 0;
        test_value_resize_calls = 0;
        test_value_alloc_fail_after = 0;
        if (mode < 2) result = set_binary(&dest, replacement, sizeof(replacement));
        else result = reserve_binary_buffer(&dest,
                mode == 3 ? saved_capacity + 1u : sizeof(replacement));
        test_value_alloc_fail_after = SIZE_MAX;

        CHECK_INT_EQUAL(result, -1, "binary allocation failure is deterministic");
        CHECK_SIZE_EQUAL(test_value_malloc_calls, mode == 3 ? 0u : 1u,
                         "binary failure malloc boundary");
        CHECK_SIZE_EQUAL(test_value_resize_calls, mode == 3 ? 1u : 0u,
                         "binary failure resize boundary");
        if (mode == 0) {
            CHECK_POINTER_EQUAL(rxvm_reference_value_payload(&dest), 0,
                                "LOAD releases reference on failure");
            CHECK_SIZE_EQUAL(cell->retain_count, 1u,
                             "binary failure reference retain count");
            CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 1,
                            "binary failure leaves the referent live");
        }
        CHECK_POINTER_EQUAL(rxvm_reference_value_identity(&dest), identity,
                            "binary failure preserves destination identity");
        CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(identity), 1,
                        "binary failure leaves destination aliases live");
        CHECK_STATUS(&dest, UINT32_MAX, flags);
        CHECK_POINTER_EQUAL(rxvm_value_native_ops(&dest), 0,
                            "failed allocation leaves no native payload");
        CHECK_SIZE_EQUAL(rxvm_value_native_flags(&dest), 0u,
                         "failed allocation clears native payload flags");
        if (mode == 3) {
            CHECK_POINTER_EQUAL(rxvm_bin_ptr(&dest), saved_binary,
                                "ordinary failed growth preserves binary storage");
            CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&dest), saved_capacity,
                             "ordinary failed growth preserves binary capacity");
            CHECK_BINARY(&dest, payload, sizeof(payload));
        } else {
            CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&dest), 0u,
                             "failed LOAD/native resize has no binary capacity");
            CHECK_SIZE_EQUAL(rxvm_bin_len(&dest), 0u,
                             "failed LOAD/native resize has no binary length");
        }
        CHECK_INT_EQUAL(binary_failure_finalizations,
                        mode == 1 || mode == 2 ? 1 : 0,
                        "native payload retires before failed allocation");
        clear_value(&dest);
        clear_value(&target);
        CHECK_INT_EQUAL(binary_failure_finalizations,
                        mode == 1 || mode == 2 ? 1 : 0,
                        "binary failure cleanup does not finalize twice");
    }

    {
        value dest;
        const char *saved_binary;
        size_t saved_capacity, calls;
        int result;
        value_init(&dest);
        CHECK_RC_ZERO(set_binary(&dest, payload, sizeof(payload)));
        saved_binary = rxvm_bin_ptr(&dest);
        saved_capacity = RXVM_VALUE_BINARY_CAPACITY(&dest);
        test_value_malloc_calls = 0;
        test_value_resize_calls = 0;
        test_value_alloc_fail_after = 0;
        result = reserve_binary_buffer(&dest, SIZE_MAX);
        test_value_alloc_fail_after = SIZE_MAX;
        calls = test_value_malloc_calls + test_value_resize_calls;
        CHECK_INT_EQUAL(result, -1, "unrepresentable binary capacity refuses");
        CHECK_POINTER_EQUAL(rxvm_bin_ptr(&dest), saved_binary,
                            "capacity overflow preserves binary storage");
        CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&dest), saved_capacity,
                         "capacity overflow preserves binary capacity");
        CHECK_BINARY(&dest, payload, sizeof(payload));
        clear_value(&dest);
        CHECK_SIZE_EQUAL(calls, 0u, "capacity overflow refuses before the allocator");
    }
    printf("--- Binary Failure State Tests Finished ---\n");
}

static const value *test_attrlink_live_ptrs[4];

static int test_attrlink_mock_liveness(value *const *attributes,
                                       size_t max_num_attributes,
                                       value *const *attribute_buffers,
                                       uint32_t num_attribute_buffers) {
    size_t k;
    size_t i;
    for (k = 0u; k < sizeof(test_attrlink_live_ptrs) / sizeof(test_attrlink_live_ptrs[0]); k++) {
        const value *p = test_attrlink_live_ptrs[k];
        if (!p) continue;
        if (num_attribute_buffers == 1u && attribute_buffers && attribute_buffers[0] &&
            max_num_attributes > 0u) {
            uintptr_t addr = (uintptr_t)p;
            uintptr_t lo = (uintptr_t)attribute_buffers[0];
            uintptr_t hi = lo + max_num_attributes * sizeof(value);
            if (hi > lo && addr >= lo && addr < hi) return 1;
            continue;
        }
        if (attributes) {
            for (i = 0u; i < max_num_attributes; i++) {
                if (attributes[i] == p) return 1;
            }
        }
    }
    return 0;
}

static void test_attrlink_liveness_callback_and_sweep(void) {
    value unborrowed;
    value borrowed;
    value nested_parent;
    value pinned_parent;
    value trim_arr;
    value *borrowed_slot;
    value *nested_child;
    value *nested_grandchild;
    value *pinned_slot;
    value *trim_slot;
    size_t large_cap;
    size_t iter;

    printf("\n--- Running ATTRLINK Liveness Callback and Sweep Tests ---\n");

    memset((void *)test_attrlink_live_ptrs, 0, sizeof(test_attrlink_live_ptrs));
    rxvm_attrlink_set_liveness_fn(test_attrlink_mock_liveness);
    rxvm_attrlink_quarantine_enter();
    CHECK_INT_EQUAL(rxvm_attrlink_quarantine_is_active(), 1,
                    "quarantine scope reports active");

    /* (a) Unborrowed HAS_ATTRLINK object reclaims its backing slabs immediately. */
    value_init(&unborrowed);
    set_num_attributes(&unborrowed, 8u);
    unborrowed.u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
    set_null_string(rxvm_attr_at(&unborrowed, 0u), "unborrowed-child");
    CHECK_INT_EQUAL(rxvm_attrlink_box_is_live(&unborrowed.u.obj_inline), 0,
                    "unborrowed HAS_ATTRLINK box reports not live");
    test_value_release_calls = 0u;
    set_int(&unborrowed, 42);
    CHECK_INT_EQUAL(test_value_release_calls >= 2u, 1,
                    "unborrowed HAS_ATTRLINK box frees slabs immediately on domain transition");
    clear_value(&unborrowed);

    /* (b) Borrowed HAS_ATTRLINK slot survives parent domain transitions (SAN-019). */
    value_init(&borrowed);
    set_num_attributes(&borrowed, 4u);
    borrowed.u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
    borrowed_slot = rxvm_attr_at(&borrowed, 1u);
    set_null_string(borrowed_slot, "san019-still-live");
    test_attrlink_live_ptrs[0] = borrowed_slot;
    CHECK_INT_EQUAL(rxvm_attrlink_box_is_live(&borrowed.u.obj_inline), 1,
                    "borrowed HAS_ATTRLINK box reports live");
    test_value_release_calls = 0u;
    set_int(&borrowed, 777);
    CHECK_SIZE_EQUAL(test_value_release_calls, 0u,
                     "borrowed HAS_ATTRLINK box defers slab release while slot is live");
    CHECK_SIZE_EQUAL(rxvm_str_len(borrowed_slot), 17u,
                     "borrowed slot preserves string length across parent overwrite");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(borrowed_slot), "san019-still-live", 17u), 0,
                    "borrowed slot preserves string payload across parent overwrite");
    test_attrlink_live_ptrs[0] = 0;
    clear_value(&borrowed);

    /* (c) Nested parent -> child -> grandchild where child was unlinked and only
     * grandchild remains borrowed: parent frees immediately while child defers. */
    value_init(&nested_parent);
    set_num_attributes(&nested_parent, 2u);
    nested_parent.u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
    nested_child = rxvm_attr_at(&nested_parent, 0u);
    set_num_attributes(nested_child, 2u);
    nested_child->u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
    nested_grandchild = rxvm_attr_at(nested_child, 1u);
    set_null_string(nested_grandchild, "grandchild-survives");
    test_attrlink_live_ptrs[0] = nested_grandchild;
    test_value_release_calls = 0u;
    set_null_string(&nested_parent, "parent-overwritten-with-string");
    CHECK_INT_EQUAL(test_value_release_calls >= 2u, 1,
                    "unborrowed outer parent frees its slabs immediately");
    CHECK_SIZE_EQUAL(rxvm_str_len(nested_grandchild), 19u,
                     "borrowed grandchild survives outer parent destruction");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(nested_grandchild), "grandchild-survives", 19u), 0,
                    "borrowed grandchild bytes remain intact");
    test_attrlink_live_ptrs[0] = 0;
    clear_value(&nested_parent);

    /* (d) Out-of-order live sibling + 256-iteration post-overwrite UNLINK churn
     * triggers amortized water-mark sweeps without disturbing the pinned sibling. */
    value_init(&pinned_parent);
    set_num_attributes(&pinned_parent, 4u);
    pinned_parent.u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
    pinned_slot = rxvm_attr_at(&pinned_parent, 2u);
    set_null_string(pinned_slot, "pinned-across-sweeps");
    test_attrlink_live_ptrs[0] = pinned_slot;
    set_int(&pinned_parent, 1);

    test_value_release_calls = 0u;
    for (iter = 0u; iter < 256u; iter++) {
        value temp_obj;
        value *temp_slot;
        value_init(&temp_obj);
        set_num_attributes(&temp_obj, 8u);
        temp_obj.u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
        temp_slot = rxvm_attr_at(&temp_obj, 3u);
        set_int(temp_slot, (rxinteger)iter);
        test_attrlink_live_ptrs[1] = temp_slot;
        set_int(&temp_obj, 0);
        CHECK_INT_EQUAL((int)rxvm_get_int(temp_slot), (int)iter,
                        "temp borrowed slot valid before post-overwrite unlink");
        test_attrlink_live_ptrs[1] = 0;
        clear_value(&temp_obj);
    }
    CHECK_INT_EQUAL(test_value_release_calls >= 384u, 1,
                    "water-mark sweep reclaims retired quarantined slabs mid-execution");
    CHECK_SIZE_EQUAL(rxvm_str_len(pinned_slot), 20u,
                     "pinned out-of-order sibling length survives sweeps");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(pinned_slot), "pinned-across-sweeps", 20u), 0,
                    "pinned out-of-order sibling bytes survive sweeps");
    test_attrlink_live_ptrs[0] = 0;
    clear_value(&pinned_parent);

    /* (e) reclaim_attribute_storage skips compaction while borrowed, compacts once unlinked. */
    value_init(&trim_arr);
    set_num_attributes(&trim_arr, 128u);
    large_cap = rxvm_value_max_attributes(&trim_arr);
    trim_arr.u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
    trim_slot = rxvm_attr_at(&trim_arr, 0u);
    set_null_string(trim_slot, "keep-in-place");
    test_attrlink_live_ptrs[0] = trim_slot;
    set_num_attributes(&trim_arr, 4u);
    reclaim_attribute_storage(&trim_arr);
    CHECK_SIZE_EQUAL(rxvm_value_max_attributes(&trim_arr), large_cap,
                     "reclaim_attribute_storage preserves slab while borrowed");
    CHECK_POINTER_EQUAL(rxvm_attr_at(&trim_arr, 0u), trim_slot,
                        "borrowed slot address does not move during suppressed trim");
    test_attrlink_live_ptrs[0] = 0;
    reclaim_attribute_storage(&trim_arr);
    CHECK_INT_EQUAL(rxvm_value_max_attributes(&trim_arr) < large_cap, 1,
                    "reclaim_attribute_storage trims capacity once unborrowed");
    clear_value(&trim_arr);

    rxvm_attrlink_quarantine_leave();
    rxvm_attrlink_set_liveness_fn(0);
    CHECK_INT_EQUAL(rxvm_attrlink_quarantine_is_active(), 0,
                    "quarantine scope exits cleanly");

    printf("--- ATTRLINK Liveness Callback and Sweep Tests Finished ---\n");
}

void test_integer_zero_string_storage() {
    numeric_context context = {
            9, DEFAULT_NUMERIC_FUZZ, DEFAULT_NUMERIC_FORM,
            DEFAULT_NUMERIC_CASE, NUMERIC_STANDARD_CLASSIC
    };
    value temporary;
    value output;

    printf("\n--- Running Integer Zero String Storage Test ---\n");

    value_init(&temporary);
    value_init(&output);
    set_int(&output, 0);

    int_to_string(&context, &temporary, &output);

    CHECK_INT_EQUAL(RXVM_VALUE_STRING_IS_ALLOCATED(&output), 1,
                    "integer zero conversion prepares string storage");
    CHECK_SIZE_EQUAL(rxvm_str_len(&output), 1u,
                     "integer zero conversion string length");
    CHECK_INT_EQUAL(memcmp(rxvm_str_ptr(&output), "0", 1u), 0,
                    "integer zero conversion string bytes");

    clear_value(&temporary);
    clear_value(&output);

    printf("--- Integer Zero String Storage Test Finished ---\n");
}

int main() {
    test_string_cache();
    test_boundary_conditions();
    test_flawed_optimization_trigger();
    test_utf_status_flags();
    test_normalization_certificates();
    test_binary_buffers();
    test_reference_cells();
    test_reference_identity_helpers();
    test_reference_context_allocator();
    test_reference_payload_copy_and_clear();
    test_reference_copy_preserves_destination_identity();
    test_reference_move_transfers_identity_and_payload();
    test_reference_attribute_storage_lifecycle();
    test_reference_attribute_trim_policy();
    test_reference_lifetime_release_helper();
    test_oversized_reuse_policy();
    test_value_layout_and_string_sidecar();
    test_typed_string_components();
    test_native_binary_transforms();
    test_binary_failure_states();
    test_attrlink_liveness_callback_and_sweep();
    test_integer_zero_string_storage();
    // Add more tests with other strings (empty, all-ASCII, all-multibyte, etc.)

    printf("\nAll tests completed.\n");
    return 0;
}
