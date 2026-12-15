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
static void *test_value_malloc(size_t length);
static void *test_value_resize(void *pointer, size_t copy_size, size_t length);
#define RXVM_VALUE_MALLOC test_value_malloc
#define RXVM_VALUE_RESIZE test_value_resize
#include "rxvmvars.h" // Value functions to be tested
#undef RXVM_VALUE_MALLOC
#undef RXVM_VALUE_RESIZE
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

/*
 * Verifies the internal consistency of a value's string members.
 * The private UTF lookup cache may point immediately after the final
 * character, but it must always describe a valid byte/character pair.
 */
void check_value_state(value* v, const char* file, int line) {
    // 1. Check if char_pos is valid. It can be from 0 to string_chars.
    if (v->string_cache_char_pos > v->string_chars) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): v->string_cache_char_pos (%zu) is out of bounds for v->string_chars (%zu)\n",
                file, line, (size_t)v->string_cache_char_pos,
                (size_t)v->string_chars);
        exit(1);
    }

    // 2. Verify that string_chars is correct by recalculating it.
    size_t calculated_chars = utf8nlen(v->string_value, v->string_length);
    if (v->string_chars != calculated_chars) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): v->string_chars is %zu but should be %zu\n",
                file, line, (size_t)v->string_chars, calculated_chars);
        exit(1);
    }

    // 3. Verify that the private byte position matches its character position.
    //    (Only if the char_pos is within the string itself, not at the very end)
    if (v->string_cache_char_pos <= v->string_chars) {
        size_t calculated_pos = 0;
        size_t i = 0;
        for (i = 0; i < v->string_cache_char_pos; ++i) {
            // Protect against reading past the end if state is already corrupt
            if (calculated_pos >= v->string_length) break;
            calculated_pos += utf8codepointcalcsize(v->string_value + calculated_pos);
        }
        if (v->string_cache_byte_pos != calculated_pos) {
            fprintf(stderr, "VERIFY FAIL (%s:%d): v->string_cache_byte_pos (%zu) does not match v->string_cache_char_pos (%zu). Expected pos: %zu\n",
                    file, line, (size_t)v->string_cache_byte_pos,
                    (size_t)v->string_cache_char_pos, calculated_pos);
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
    if (v->binary_length != length) {
        fprintf(stderr, "VERIFY FAIL (%s:%d): binary_length is %zu but should be %zu\n",
                file, line, v->binary_length, length);
        exit(1);
    }
    if (length && memcmp(v->binary_value, expected, length) != 0) {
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

    if (v.string_chars == 0) return;

    printf("Testing forward iteration...\n");
    for (size_t i = 0; i < v.string_chars; ++i) {
        string_cache_seek_char(&v, i);
        CHECK_STATE(&v);
    }

    printf("Testing backward iteration...\n");
    for (size_t i = v.string_chars - 1; ; --i) {
        string_cache_seek_char(&v, i);
        CHECK_STATE(&v);
        if (i == 0) break;
    }

    printf("Testing random jumps...\n");
    string_cache_seek_char(&v, 5);  CHECK_STATE(&v);
    string_cache_seek_char(&v, 15); CHECK_STATE(&v);
    string_cache_seek_char(&v, 2);  CHECK_STATE(&v);
    string_cache_seek_char(&v, v.string_chars - 1); CHECK_STATE(&v);
    string_cache_seek_char(&v, 0);  CHECK_STATE(&v);

    printf("Testing string modifications...\n");
    value v2;
    value_init(&v2);
    set_null_string(&v2, " APPENDED");
    string_append(&v, &v2);
    CHECK_STATE(&v); // CRITICAL: Check state after modification

    // Re-run cache-seek tests on the modified string
    for (size_t i = 0; i < v.string_chars; ++i) {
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
           test_str, (size_t)v.string_length, (size_t)v.string_chars);
    CHECK_STATE(&v);

    // Test 1: Seek to the position right after the last character (char_pos == string_chars).
    // This should be a valid operation.
    printf("  Testing seek to end position (pos %zu)...\n",
           (size_t)v.string_chars);
    string_cache_seek_char(&v, v.string_chars);
    CHECK_STATE(&v);
    CHECK_SIZE_EQUAL(v.string_cache_byte_pos, v.string_length,
                     "private byte cache at end position");

    // Test 2: Seek ONE position beyond the end.
    // THIS IS THE KEY TEST. The original code will read past the buffer, corrupting its
    // internal state. The subsequent CHECK_STATE catches that regression.
    printf("  Testing seek one-past-end (pos %zu)...\n",
           (size_t)v.string_chars + 1u);
    string_cache_seek_char(&v, v.string_chars + 1);
    printf("  Cache after one-past-end seek: byte=%zu, char=%zu\n",
           (size_t)v.string_cache_byte_pos,
           (size_t)v.string_cache_char_pos);
    CHECK_STATE(&v); // <-- EXPECTED TO FAIL ON ORIGINAL CODE

    // Reset for the next test
    value_zero(&v);
    set_null_string(&v, test_str);

    // Test 3: Seek MANY positions beyond the end.
    printf("  Testing seek many-past-end (pos %zu)...\n",
           (size_t)v.string_chars + 5u);
    string_cache_seek_char(&v, v.string_chars + 5);
    printf("  Cache after many-past-end seek: byte=%zu, char=%zu\n",
           (size_t)v.string_cache_byte_pos,
           (size_t)v.string_cache_char_pos);
    CHECK_STATE(&v); // <-- EXPECTED TO FAIL ON ORIGINAL CODE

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

    // Use a longer string to make the optimization more likely to be triggered.
    const char* test_str = "a long string to test the seeking logic"; // All ASCII
    set_null_string(&v, test_str);
    printf("Testing with string of length %zu\n", (size_t)v.string_chars);
    CHECK_STATE(&v);

    // Position the private cache near the end of the string.
    size_t near_end_pos = v.string_chars - 3;
    string_cache_seek_char(&v, near_end_pos);
    printf("  Positioned at char %zu. Seeking to invalid pos %zu...\n",
           near_end_pos, (size_t)v.string_chars + 1u);
    CHECK_STATE(&v);

    // Now, from this high position, jump to an invalid position.
    // A historical unsigned-underflow check here could seek past the buffer.
    string_cache_seek_char(&v, v.string_chars + 1);

    printf("  Cache after high-to-invalid seek: byte=%zu, char=%zu\n",
           (size_t)v.string_cache_byte_pos,
           (size_t)v.string_cache_char_pos);
    CHECK_STATE(&v); // <-- EXPECTED TO FAIL ON ORIGINAL CODE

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
            &transformed, transformed.string_length);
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
    CHECK_STATUS(&transformed, all_forms, RXFLAG_LANG_NORMAL_NFD);

    CHECK_RC_ZERO(set_string_validated(&transformed, "validated", 9u));
    CHECK_STATUS(&transformed, all_forms, all_forms);

    numeric.int_value = 42;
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
    const char *large_string = "0123456789012345678901234567890123456789";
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
    CHECK_SIZE_EQUAL(v.binary_length, capacity - 1, "binary_length after logical resize inside capacity");
    CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&v), capacity,
                     "binary capacity after logical resize inside capacity");
    CHECK_RC_ZERO(prep_binary_buffer(&v, capacity + 1));
    grown_capacity = buffer_size(capacity + 1);
    CHECK_SIZE_EQUAL(v.binary_length, capacity + 1, "binary_length after logical resize beyond capacity");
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
    CHECK_SIZE_EQUAL(concat.binary_length, 0, "binary_length after out-of-range slice");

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
    CHECK_SIZE_EQUAL(retained_dest.string_length, 4,
                     "string slice destination length after allocation failure");
    CHECK_INT_EQUAL(memcmp(retained_dest.string_value, "keep", 4), 0,
                    "string slice destination bytes after allocation failure");

    CHECK_RC_ZERO(set_binary(&other, 0, 0));
    CHECK_RC_ZERO(concat_binary(&other, &other, &other));
    CHECK_SIZE_EQUAL(other.binary_length, 0, "binary_length after empty self concat");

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
    CHECK_POINTER_EQUAL(local.reference_identity, 0, "new value reference_identity");
    CHECK_POINTER_EQUAL(local.reference_payload, 0, "new value reference_payload");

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
    CHECK_POINTER_EQUAL(target.reference_identity, cell, "target identity pointer");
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
    CHECK_POINTER_EQUAL(target.reference_identity, cell, "identity pointer after invalidate");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 0, "identity validity after invalidate");

    same_cell = rxvm_reference_identity_for(&target, RXVM_REF_LOCAL, 0, 12, "local");
    CHECK_POINTER_EQUAL(same_cell, cell, "reused identity cell after invalidate");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 1, "identity validity after reuse");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(cell), &target, "identity target after reuse");

    rxvm_reference_identity_release(&target);
    CHECK_POINTER_EQUAL(target.reference_identity, 0, "identity pointer after release");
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
    CHECK_POINTER_EQUAL(ref.reference_payload, cell, "reference payload pointer");
    CHECK_SIZE_EQUAL(cell->retain_count, 2, "retain_count after setting payload");

    copy_value(&copy, &ref);
    CHECK_POINTER_EQUAL(copy.reference_payload, cell, "copied reference payload pointer");
    CHECK_POINTER_EQUAL(copy.reference_identity, 0, "copy does not inherit source identity");
    CHECK_SIZE_EQUAL(cell->retain_count, 3, "retain_count after copying payload");

    value_zero(&ref);
    CHECK_POINTER_EQUAL(ref.reference_payload, 0, "payload released by value_zero");
    CHECK_SIZE_EQUAL(cell->retain_count, 2, "retain_count after zeroing payload value");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 1, "target still valid after payload zero");

    clear_value(&copy);
    CHECK_POINTER_EQUAL(copy.reference_payload, 0, "payload released by clear_value");
    CHECK_SIZE_EQUAL(cell->retain_count, 1, "retain_count after clearing payload copy");

    rxvm_reference_value_set_payload(&ref, cell);
    CHECK_SIZE_EQUAL(cell->retain_count, 2, "retain_count after resetting payload");
    set_null_string(&ref, "plain-value");
    CHECK_POINTER_EQUAL(ref.reference_payload, 0, "string assignment releases reference payload");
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
    CHECK_POINTER_EQUAL(dest.reference_identity, dest_identity, "destination identity before copy");

    copy_value(&dest, &source);
    CHECK_POINTER_EQUAL(dest.reference_identity, dest_identity, "destination identity preserved by copy");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(dest_identity), &dest, "destination identity target after copy");
    CHECK_POINTER_EQUAL(source.reference_identity, source_identity, "source identity preserved by copy");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(source_identity), &source, "source identity target after copy");
    CHECK_POINTER_EQUAL(dest.reference_payload, source.reference_payload, "ordinary copy has no reference payload");
    CHECK_SIZE_EQUAL(dest.string_length, source.string_length, "copied string length");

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
    CHECK_POINTER_EQUAL(source.reference_identity, source_identity, "source identity before move");
    CHECK_POINTER_EQUAL(dest.reference_identity, dest_identity, "dest identity before move");

    move_value(&dest, &source);
    CHECK_POINTER_EQUAL(source.reference_identity, 0, "source identity cleared by move");
    CHECK_POINTER_EQUAL(source.reference_payload, 0, "source payload cleared by move");
    CHECK_POINTER_EQUAL(dest.reference_identity, source_identity, "source identity transferred to dest");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(source_identity), &dest, "transferred identity retargeted to dest");
    CHECK_POINTER_EQUAL(dest.reference_payload, payload_cell, "payload moved to dest");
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
    first = array.attributes[0];
    second = array.attributes[1];
    third = array.attributes[2];

    first_cell = rxvm_reference_identity_for(first, RXVM_REF_ATTRIBUTE, &array, 50, "first");
    second_cell = rxvm_reference_identity_for(second, RXVM_REF_ATTRIBUTE, &array, 50, "second");
    third_cell = rxvm_reference_identity_for(third, RXVM_REF_ATTRIBUTE, &array, 50, "third");
    rxvm_reference_cell_retain(first_cell);
    rxvm_reference_cell_retain(second_cell);
    rxvm_reference_cell_retain(third_cell);

    delete_attributes(&array, 0, 1);
    CHECK_SIZE_EQUAL(array.num_attributes, 2, "attribute count after delete");
    CHECK_POINTER_EQUAL(array.attributes[0], second, "second physical storage moved to first logical slot");
    CHECK_POINTER_EQUAL(array.attributes[1], third, "third physical storage moved to second logical slot");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(first_cell), 0, "deleted first storage invalidated");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(second_cell), 1, "second storage remains valid after delete");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(third_cell), 1, "third storage remains valid after delete");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(second_cell), second, "second reference follows physical storage");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(third_cell), third, "third reference follows physical storage");

    set_num_attributes(&array, 1);
    CHECK_SIZE_EQUAL(array.num_attributes, 1, "attribute count after shrink");
    CHECK_POINTER_EQUAL(array.attributes[0], second, "remaining physical storage after shrink");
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
    large_capacity = array.max_num_attributes;
    old_first = array.attributes[0];
    old_removed = array.attributes[64];

    first_cell = rxvm_reference_identity_for(old_first, RXVM_REF_ATTRIBUTE, &array, 70, "trim-first");
    removed_cell = rxvm_reference_identity_for(old_removed, RXVM_REF_ATTRIBUTE, &array, 70, "trim-removed");
    rxvm_reference_cell_retain(first_cell);
    rxvm_reference_cell_retain(removed_cell);

    set_num_attributes(&array, 4);
    CHECK_SIZE_EQUAL(array.num_attributes, 4, "trimmed attribute count");
    CHECK_SIZE_EQUAL(array.max_num_attributes, large_capacity, "ordinary shrink retains capacity");
    CHECK_POINTER_EQUAL(array.attributes[0], old_first, "ordinary shrink retains active storage");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(first_cell), 1, "active storage remains valid after shrink");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(first_cell), old_first, "active reference stays in retained storage");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(removed_cell), 0, "removed storage invalidated by shrink");

    reclaim_attribute_storage(&array);
    CHECK_INT_EQUAL(array.max_num_attributes < large_capacity, 1, "explicit reclamation trims capacity");
    CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(first_cell), 1, "active storage remains valid after reclamation");
    CHECK_POINTER_EQUAL(rxvm_reference_cell_target(first_cell), array.attributes[0], "active reference retargeted after reclamation");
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
    attr_cell = rxvm_reference_identity_for(root.attributes[0], RXVM_REF_ATTRIBUTE, &root, 80, "lifetime-attr");
    payload_cell = rxvm_reference_identity_for(&target, RXVM_REF_LOCAL, 0, 80, "lifetime-payload");

    rxvm_reference_cell_retain(root_cell);
    rxvm_reference_cell_retain(attr_cell);
    rxvm_reference_cell_retain(payload_cell);
    rxvm_reference_value_set_payload(root.attributes[0], payload_cell);

    CHECK_SIZE_EQUAL(payload_cell->retain_count, 3, "payload retain before lifetime release");
    release_value_reference_lifetime(&root);

    CHECK_POINTER_EQUAL(root.reference_identity, 0, "root identity released by lifetime release");
    CHECK_POINTER_EQUAL(root.attributes[0]->reference_identity, 0, "attribute identity released by lifetime release");
    CHECK_POINTER_EQUAL(root.attributes[0]->reference_payload, 0, "attribute payload released by lifetime release");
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
    value v;
    char *ordinary_string;
    void *ordinary_decimal;
    void *ordinary_binary;
    char *oversized_string;
    void *oversized_decimal;
    void *oversized_binary;
    value *oversized_attributes;

    printf("\n--- Running Oversized Reuse Policy Tests ---\n");

    value_init(&v);
    prep_string_buffer(&v, 8000u);
    CHECK_POINTER_NOT_NULL(v.string_value, "ordinary string allocation");
    ordinary_string = v.string_value;
    ordinary_decimal = rxvm_value_reserve_decimal(&v, 8000u);
    CHECK_POINTER_NOT_NULL(ordinary_decimal, "ordinary decimal allocation");
    rxvm_value_set_decimal_length(&v, 1u);
    CHECK_RC_ZERO(prep_binary_buffer(&v, 8000u));
    ordinary_binary = v.binary_value;

    value_zero(&v);
    CHECK_POINTER_EQUAL(v.string_value, ordinary_string,
                        "ordinary string capacity remains sticky");
    CHECK_POINTER_EQUAL(rxvm_value_decimal_data(&v), ordinary_decimal,
                        "ordinary decimal capacity remains sticky");
    CHECK_POINTER_EQUAL(v.binary_value, ordinary_binary,
                        "ordinary binary capacity remains sticky");

    prep_string_buffer(&v, RXVM_MEMORY_MAX_STANDARD_SIZE + 1u);
    CHECK_INT_EQUAL(RXVM_VALUE_STRING_CAPACITY(&v) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "string grows into oversized extent");
    CHECK_POINTER_NOT_NULL(
            rxvm_value_reserve_decimal(
                    &v, RXVM_MEMORY_MAX_STANDARD_SIZE + 1u),
            "oversized decimal allocation");
    rxvm_value_set_decimal_length(&v, 1u);
    CHECK_RC_ZERO(prep_binary_buffer(
            &v, RXVM_MEMORY_MAX_STANDARD_SIZE + 1u));
    CHECK_INT_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&v) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "binary grows into oversized extent");
    set_num_attributes(&v, 128u);
    CHECK_SIZE_EQUAL(rxvm_value_max_attributes(&v), 128u,
                     "attribute storage grows beyond typed silos");
    oversized_string = v.string_value;
    oversized_decimal = rxvm_value_decimal_data(&v);
    oversized_binary = v.binary_value;
    oversized_attributes = rxvm_value_attribute_buffers(&v)[0];

    value_zero(&v);
    CHECK_POINTER_EQUAL(v.string_value, oversized_string,
                        "oversized string capacity remains sticky");
    CHECK_INT_EQUAL(RXVM_VALUE_STRING_CAPACITY(&v) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "oversized string capacity survives logical reset");
    CHECK_POINTER_EQUAL(rxvm_value_decimal_data(&v), oversized_decimal,
                        "oversized decimal capacity remains sticky");
    CHECK_INT_EQUAL(rxvm_value_decimal_capacity(&v) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "oversized decimal capacity survives logical reset");
    CHECK_POINTER_EQUAL(v.binary_value, oversized_binary,
                        "oversized binary capacity remains sticky");
    CHECK_INT_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&v) >
                            RXVM_MEMORY_MAX_STANDARD_SIZE, 1,
                    "oversized binary capacity survives logical reset");
    CHECK_SIZE_EQUAL(rxvm_value_max_attributes(&v), 128u,
                     "oversized attribute capacity survives logical reset");
    CHECK_POINTER_EQUAL(rxvm_value_attribute_buffers(&v)[0],
                        oversized_attributes,
                        "oversized attribute storage remains sticky");

    clear_value(&v);
    printf("--- Oversized Reuse Policy Tests Finished ---\n");
}

void test_value_layout_and_string_sidecar() {
    value source;
    value copy;
    value moved;
    char *sticky_buffer;

    printf("\n--- Running Value Layout and String Sidecar Tests ---\n");

    value_init(&source);
    value_init(&copy);
    value_init(&moved);

    {
#ifndef NUTF8
        size_t expected_size = 168u;
#else
        size_t expected_size = 160u;
#endif
        CHECK_SIZE_EQUAL(sizeof(value), expected_size,
                         "L32SDH value layout size");
        CHECK_INT_EQUAL(offsetof(value, dec_fast_coeff) < 64u, 1,
                        "inline 62-bit fast decimal coefficient stays in Cache Line 0");
    }
    CHECK_POINTER_EQUAL(source.string_value, 0,
                        "L32SDH starts without a string sidecar");
    CHECK_SIZE_EQUAL(RXVM_VALUE_STRING_CAPACITY(&source), 0u,
                     "L32SDH starts with zero string capacity");
    CHECK_SIZE_EQUAL(sizeof(source.string_buffer_length), sizeof(size_t),
                     "L32S keeps string allocation capacity native-width");
    CHECK_SIZE_EQUAL(sizeof(source.binary_buffer_length), sizeof(size_t),
                     "L32S keeps binary allocation capacity native-width");
    CHECK_SIZE_EQUAL(sizeof(source.binary_length), sizeof(size_t),
                     "L32S keeps binary actual length native-width");
    CHECK_SIZE_EQUAL(sizeof(source.string_length), sizeof(uint32_t),
                     "L32S string logical length is 32-bit");
#ifndef NUTF8
    CHECK_SIZE_EQUAL(sizeof(source.string_chars), sizeof(uint32_t),
                     "L32S string character count is 32-bit");
    CHECK_SIZE_EQUAL(sizeof(source.string_cache_byte_pos), sizeof(uint32_t),
                     "L32S UTF byte cache is 32-bit");
    CHECK_SIZE_EQUAL(sizeof(source.string_cache_char_pos), sizeof(uint32_t),
                     "L32S UTF character cache is 32-bit");
#endif
    CHECK_INT_EQUAL(
            offsetof(value, string_buffer_length) <
            offsetof(value, string_length),
            1,
            "L32S keeps direct string capacity before packed metrics");
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_length(&source, (size_t)UINT32_MAX),
            0,
            "L32S accepts its maximum logical string length");
    CHECK_SIZE_EQUAL(source.string_length, (size_t)UINT32_MAX,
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
    CHECK_SIZE_EQUAL(source.string_length, (size_t)UINT32_MAX,
                     "rejected L32S string length leaves the field unchanged");
    CHECK_INT_EQUAL(
            set_string_validated(
                    &source, "", (size_t)UINT32_MAX + 1u),
            -1,
            "validated L32S ingress rejects an over-wide logical length");
    CHECK_SIZE_EQUAL(source.string_length, (size_t)UINT32_MAX,
                     "rejected validated ingress does not mutate the value");
#ifndef NUTF8
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_chars(
                    &source, (size_t)UINT32_MAX + 1u),
            -1,
            "L32S rejects an over-wide character count");
    CHECK_SIZE_EQUAL(source.string_chars, (size_t)UINT32_MAX,
                     "rejected L32S character count is failure-atomic");
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_cache_byte_pos(
                    &source, (size_t)UINT32_MAX + 1u),
            -1,
            "L32S rejects an over-wide UTF byte cache position");
    CHECK_SIZE_EQUAL(source.string_cache_byte_pos, (size_t)UINT32_MAX,
                     "rejected L32S byte cache position is failure-atomic");
    CHECK_INT_EQUAL(
            rxvm_value_try_set_string_cache_char_pos(
                    &source, (size_t)UINT32_MAX + 1u),
            -1,
            "L32S rejects an over-wide UTF character cache position");
    CHECK_SIZE_EQUAL(source.string_cache_char_pos, (size_t)UINT32_MAX,
                     "rejected L32S character cache position is failure-atomic");
#endif
#endif
#ifndef NUTF8
    source.string_length = 0;
    source.string_chars = UINT32_MAX;
    source.string_cache_byte_pos = 0;
    source.string_cache_char_pos = UINT32_MAX - 2u;
    string_cache_seek_char(&source, (size_t)UINT32_MAX - 1u);
    CHECK_SIZE_EQUAL(source.string_cache_char_pos,
                     (size_t)UINT32_MAX - 1u,
                     "L32S UTF seek handles positions above INT_MAX");
    string_cache_seek_char(&source, (size_t)UINT32_MAX - 3u);
    CHECK_SIZE_EQUAL(source.string_cache_char_pos,
                     (size_t)UINT32_MAX - 3u,
                     "L32S UTF reverse seek avoids signed-difference overflow");
#endif
    source.string_length = 0;
    string_cache_reset(&source);
#ifndef NUTF8
    source.string_chars = 0;
#endif

    set_string(&source, "", 0u);
    CHECK_POINTER_NOT_NULL(source.string_value,
                           "first zero-length string prepares storage");
    CHECK_SIZE_EQUAL(RXVM_VALUE_STRING_CAPACITY(&source),
                     SMALLEST_STRING_BUFFER_LENGTH,
                     "first string uses the minimum power-of-two class");
    sticky_buffer = source.string_value;

    set_null_string(&source, "sticky");
    CHECK_POINTER_EQUAL(source.string_value, sticky_buffer,
                        "small string reuses its first buffer");
    value_zero(&source);
    CHECK_POINTER_EQUAL(source.string_value, sticky_buffer,
                        "logical reset keeps the string buffer sticky");
    CHECK_SIZE_EQUAL(RXVM_VALUE_STRING_CAPACITY(&source),
                     SMALLEST_STRING_BUFFER_LENGTH,
                     "logical reset keeps minimum string capacity");

    set_null_string(&source, "moved");
    copy_string_value(&copy, &source);
    CHECK_SIZE_EQUAL(copy.string_length, source.string_length,
                     "string copy preserves length");
    CHECK_INT_EQUAL(memcmp(copy.string_value, source.string_value,
                           source.string_length),
                    0, "string copy preserves bytes");
    CHECK_INT_EQUAL(copy.string_value != source.string_value, 1,
                    "V1 copy retains destination-owned storage");

    move_value(&moved, &source);
    CHECK_SIZE_EQUAL(moved.string_length, 5u,
                     "string move preserves length");
    CHECK_INT_EQUAL(memcmp(moved.string_value, "moved", 5u),
                    0, "string move preserves bytes");
    CHECK_POINTER_EQUAL(moved.string_value, sticky_buffer,
                        "V1 move transfers the sidecar without copying");
    CHECK_POINTER_EQUAL(source.string_value, 0,
                        "V1 source loses the transferred sidecar");
    CHECK_SIZE_EQUAL(RXVM_VALUE_STRING_CAPACITY(&source), 0u,
                     "V1 source resets to zero string capacity");

    clear_value(&source);
    clear_value(&copy);
    clear_value(&moved);
    CHECK_POINTER_EQUAL(moved.string_value, 0,
                        "V1 destruction releases the string sidecar");
    CHECK_SIZE_EQUAL(RXVM_VALUE_STRING_CAPACITY(&moved), 0u,
                     "V1 destruction restores zero string capacity");

    printf("--- Value Layout and String Sidecar Tests Finished ---\n");
}

static int typed_string_finalizations;

static void typed_string_finalize(void *raw) {
    (void)raw;
    ++typed_string_finalizations;
}

/* The typed attribute family transfers a string component, not whole-value
 * state. Exercise its shared helper with legal independently populated facets
 * whose private cursor/native/reference state is not fully visible in RXAS. */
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
    value *child;
    rxvm_reference_cell *identity, *payload_cell;
    char *binary_storage;
    string_constant *literal;

    printf("\n--- Running Typed String Component Tests ---\n");
    value_init(&source);
    value_init(&dest);
    value_init(&target);
    set_string(&source, (char *)text, sizeof(text));
    mark_string_normalization_certificates(&source, RXFLAG_LANG_NORMAL_NFC);
    source.status.all_type_flags |= REGTP_VAL | UINT32_C(0x02020000);
    set_null_string(&dest, "old text");
    CHECK_RC_ZERO(set_native_payload(&dest, payload, sizeof(payload),
                                     &payload_ops,
                                     RXVM_NATIVE_PAYLOAD_FLAG_BITCOPY_SAFE));
    binary_storage = dest.binary_value;
    dest.int_value = 47;
    dest.float_value = -6.25;
    dest.object_type = &box_type;
    set_num_attributes(&dest, 1u);
    child = dest.attributes[0];
    child->int_value = 73;
    payload_cell = rxvm_reference_identity_for(
            &target, RXVM_REF_LOCAL, 0, 1u, "typed-string-payload");
    rxvm_reference_value_set_payload(&dest, payload_cell);
    identity = rxvm_reference_identity_for(
            &dest, RXVM_REF_LOCAL, 0, 1u, "typed-string-dest");
    dest.status.all_type_flags = retained_flags | RXFLAG_LANG_NORMAL_FORM_MASK;
#ifndef NUTF8
    string_cache_seek_char(&dest, 4u);
#endif
    typed_string_finalizations = 0;

    copy_string_component(&dest, &source);
    CHECK_SIZE_EQUAL(dest.string_length, sizeof(text), "typed string byte length");
    CHECK_INT_EQUAL(memcmp(dest.string_value, text, sizeof(text)), 0,
                    "typed string exact embedded-NUL bytes");
    CHECK_INT_EQUAL(dest.string_value != source.string_value, 1,
                    "typed string owns its destination storage");
    CHECK_STATUS(&dest, ~string_flags, retained_flags);
    CHECK_STATUS(&dest, RXFLAG_LANG_NORMAL_FORM_MASK, RXFLAG_LANG_NORMAL_NFC);
#ifndef NUTF8
    CHECK_SIZE_EQUAL(dest.string_chars, 3u, "typed string character length");
    CHECK_SIZE_EQUAL(dest.string_cache_byte_pos, 0u, "typed string resets byte cursor");
    CHECK_SIZE_EQUAL(dest.string_cache_char_pos, 0u, "typed string resets character cursor");
    CHECK_STATUS(&dest, RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID, 3u);
#endif
    CHECK_INT_EQUAL(dest.int_value, 47, "typed string preserves integer");
    CHECK_INT_EQUAL(dest.float_value == -6.25, 1, "typed string preserves float");
    CHECK_POINTER_EQUAL(dest.object_type, &box_type, "typed string preserves type");
    CHECK_POINTER_EQUAL(dest.attributes[0], child, "typed string preserves child storage");
    CHECK_SIZE_EQUAL(dest.num_attributes, 1u, "typed string preserves child count");
    CHECK_INT_EQUAL(child->int_value, 73, "typed string preserves child value");
    CHECK_POINTER_EQUAL(dest.native_payload_ops, &payload_ops, "typed string preserves native provider");
    CHECK_POINTER_EQUAL(dest.binary_value, binary_storage, "typed string preserves native storage");
    CHECK_SIZE_EQUAL(dest.native_payload_flags, RXVM_NATIVE_PAYLOAD_FLAG_BITCOPY_SAFE,
                     "typed string preserves native flags");
    CHECK_BINARY(&dest, payload, sizeof(payload));
    CHECK_POINTER_EQUAL(dest.reference_payload, payload_cell, "typed string preserves reference payload");
    CHECK_POINTER_EQUAL(dest.reference_identity, identity, "typed string preserves identity");
    CHECK_SIZE_EQUAL(payload_cell->retain_count, 2u, "typed string does not retain or release references");
    CHECK_INT_EQUAL(typed_string_finalizations, 0, "typed string does not finalize native payload");

    /* Source object state must not be imported into an initialized destination. */
    clear_value_uninitialized_object(&dest);
    mark_value_uninitialized_object(&source);
    copy_string_component(&dest, &source);
    CHECK_INT_EQUAL(value_is_uninitialized_object(&dest), 0,
                    "typed string does not import source initialization state");
    copy_string_component(&dest, &dest);
    CHECK_INT_EQUAL(memcmp(dest.string_value, text, sizeof(text)), 0,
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
    mark_value_uninitialized_object(&dest);
    copy_const_string_component(&dest, literal);
    CHECK_INT_EQUAL(memcmp(dest.string_value, literal_text, sizeof(literal_text)), 0,
                    "typed literal string exact bytes");
    CHECK_STATUS(&dest, ~string_flags, retained_flags);
    CHECK_STATUS(&dest, RXFLAG_LANG_NORMAL_FORM_MASK, 0u);
#ifndef NUTF8
    /* The older general CHECK_STATE oracle stops at NUL; this witness uses
     * the independently authored complete byte span and character count. */
    CHECK_SIZE_EQUAL(dest.string_chars, 3u, "typed literal complete character span");
    CHECK_SIZE_EQUAL(dest.string_cache_byte_pos, 0u, "typed literal resets byte cursor");
    CHECK_SIZE_EQUAL(dest.string_cache_char_pos, 0u, "typed literal resets character cursor");
#endif
    free(literal);

    value_zero(&source);
    copy_string_component(&dest, &source);
    CHECK_SIZE_EQUAL(dest.string_length, 0u, "typed empty string clears logical byte span");
#ifndef NUTF8
    CHECK_SIZE_EQUAL(dest.string_chars, 0u, "typed empty string clears character span");
#endif
    CHECK_STATUS(&dest, ~string_flags, retained_flags);
    CHECK_POINTER_EQUAL(dest.native_payload_ops, &payload_ops, "typed empty string preserves native provider");
    CHECK_POINTER_EQUAL(dest.reference_payload, payload_cell, "typed empty string preserves reference payload");
    CHECK_INT_EQUAL(typed_string_finalizations, 0, "typed literals and empty strings do not finalize");
    clear_value(&dest);
    CHECK_INT_EQUAL(typed_string_finalizations, 1, "normal destruction still finalizes native payload");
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
    memset(v->binary_value, 0xee, v->binary_length);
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
    CHECK_BINARY(&dest, prefix, sizeof(prefix));
    CHECK_SIZE_EQUAL(dest.string_length, sizeof(prefix), "ordinary BINTOS string length");
    CHECK_INT_EQUAL(memcmp(dest.string_value, prefix, sizeof(prefix)), 0, "ordinary BINTOS bytes");

    set_null_string(&dest, "previous string");
    CHECK_RC_ZERO(set_native_payload(&dest, prefix, sizeof(prefix), &ops, 0));
    set_string_from_validated_binary(&dest, 3u);
    CHECK_SIZE_EQUAL(dest.string_length, sizeof(prefix), "native BINTOS string length");
    CHECK_SIZE_EQUAL(dest.string_chars, 3u, "native BINTOS characters");
    CHECK_INT_EQUAL(memcmp(dest.string_value, prefix, sizeof(prefix)), 0, "native BINTOS bytes");
    CHECK_BINARY(&dest, NULL, 0);
    CHECK_POINTER_EQUAL(dest.native_payload_ops, NULL, "BINTOS retired provider");
    CHECK_INT_EQUAL(binary_transform_finalizations, 1, "BINTOS finalizer count");

    CHECK_RC_ZERO(set_native_payload(&dest, prefix, sizeof(prefix), &ops, 0));
    CHECK_RC_ZERO(set_binary(&source, suffix, sizeof(suffix)));
    rxvm_reference_cell *ref = rxvm_reference_identity_for(
            &source, RXVM_REF_LOCAL, NULL, 0u, "append-source");
    CHECK_POINTER_NOT_NULL(ref, "BAPPEND reference target");
    rxvm_reference_value_set_payload(&dest, ref);
    CHECK_RC_ZERO(append_binary_value(&dest, &source));
    CHECK_BINARY(&dest, appended, sizeof(appended));
    CHECK_BINARY(&source, suffix, sizeof(suffix));
    CHECK_POINTER_EQUAL(dest.reference_payload, ref, "BAPPEND preserves destination reference");
    CHECK_INT_EQUAL(binary_transform_finalizations, 2, "distinct BAPPEND finalizer count");

    CHECK_RC_ZERO(set_native_payload(&dest, prefix, sizeof(prefix), &ops, 0));
    CHECK_RC_ZERO(append_binary_value(&dest, &dest));
    CHECK_BINARY(&dest, doubled, sizeof(doubled));
    CHECK_POINTER_EQUAL(dest.native_payload_ops, NULL, "BAPPEND retired provider");
    CHECK_INT_EQUAL(binary_transform_finalizations, 3, "self BAPPEND finalizer count");

    CHECK_RC_ZERO(set_native_payload(&dest, prefix, sizeof(prefix), &ops, 0));
    test_value_alloc_fail_after = 0;
    int result = append_binary_value(&dest, &source);
    test_value_alloc_fail_after = SIZE_MAX;
    CHECK_INT_EQUAL(result, -1, "native BAPPEND allocation failure");
    CHECK_BINARY(&dest, NULL, 0);
    CHECK_POINTER_EQUAL(dest.native_payload_ops, NULL, "failed BAPPEND retired provider");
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
    /* LOAD R-only; LOAD R/native; resize R/native; ordinary resize growth. */
    for (mode = 0; mode < 4; ++mode) {
        value dest, target;
        rxvm_reference_cell *cell, *identity;
        char *saved_binary;
        size_t saved_capacity;
        int result;

        value_init(&dest);
        value_init(&target);
        set_null_string(&dest, "keep");
        if (mode == 1 || mode == 2) {
            CHECK_RC_ZERO(set_native_payload(&dest, payload, sizeof(payload),
                                             &payload_ops,
                                             RXVM_NATIVE_PAYLOAD_FLAG_BITCOPY_SAFE));
        } else if (mode == 3) {
            CHECK_RC_ZERO(set_binary(&dest, payload, sizeof(payload)));
        }
        cell = rxvm_reference_identity_for(
                &target, RXVM_REF_LOCAL, 0, 1u, "binary-failure-target");
        CHECK_POINTER_NOT_NULL(cell, "binary failure reference target");
        rxvm_reference_value_set_payload(&dest, cell);
        identity = rxvm_reference_identity_for(
                &dest, RXVM_REF_LOCAL, 0, 1u, "binary-failure-destination");
        CHECK_POINTER_NOT_NULL(identity, "binary failure destination identity");
        dest.int_value = 91;
        dest.status.all_type_flags = flags;
        saved_binary = dest.binary_value;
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
        CHECK_POINTER_EQUAL(dest.reference_payload, mode < 2 ? 0 : cell,
                            "LOAD releases reference; resize preserves it on failure");
        CHECK_SIZE_EQUAL(cell->retain_count, mode < 2 ? 1u : 2u,
                         "binary failure reference retain count");
        CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(cell), 1,
                        "binary failure leaves the referent live");
        CHECK_POINTER_EQUAL(dest.reference_identity, identity,
                            "binary failure preserves destination identity");
        CHECK_INT_EQUAL(rxvm_reference_cell_is_valid(identity), 1,
                        "binary failure leaves destination aliases live");
        CHECK_INT_EQUAL(dest.int_value == 91, 1, "binary failure preserves integer");
        CHECK_INT_EQUAL(dest.string_length == 4u &&
                        memcmp(dest.string_value, "keep", 4u) == 0, 1,
                        "binary failure preserves string");
        CHECK_STATUS(&dest, UINT32_MAX, flags);
        CHECK_POINTER_EQUAL(dest.native_payload_ops, 0,
                            "failed allocation leaves no native payload");
        CHECK_SIZE_EQUAL(dest.native_payload_flags, 0u,
                         "failed allocation clears native payload flags");
        if (mode == 3) {
            CHECK_POINTER_EQUAL(dest.binary_value, saved_binary,
                                "ordinary failed growth preserves binary storage");
            CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&dest), saved_capacity,
                             "ordinary failed growth preserves binary capacity");
            CHECK_BINARY(&dest, payload, sizeof(payload));
        } else {
            CHECK_POINTER_EQUAL(dest.binary_value, 0,
                                "failed LOAD/native resize has no binary storage");
            CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&dest), 0u,
                             "failed LOAD/native resize has no binary capacity");
            CHECK_SIZE_EQUAL(dest.binary_length, 0u,
                             "failed LOAD/native resize has no binary length");
        }
        CHECK_INT_EQUAL(binary_failure_finalizations,
                        mode == 1 || mode == 2 ? 1 : 0,
                        "native payload retires before failed allocation");
        clear_value(&dest);
        CHECK_SIZE_EQUAL(cell->retain_count, 1u,
                         "binary failure cleanup releases the remaining payload");
        clear_value(&target);
        CHECK_INT_EQUAL(binary_failure_finalizations,
                        mode == 1 || mode == 2 ? 1 : 0,
                        "binary failure cleanup does not finalize twice");
    }

    /* Positive lengths must not round to a zero allocation request. Fail the
     * test allocator anyway, so the old helper is diagnosed without freeing
     * live storage through realloc(pointer, 0) or attempting a huge allocation. */
    {
        value dest;
        char *saved_binary;
        size_t saved_capacity, calls;
        int result;
        value_init(&dest);
        CHECK_RC_ZERO(set_binary(&dest, payload, sizeof(payload)));
        saved_binary = dest.binary_value;
        saved_capacity = RXVM_VALUE_BINARY_CAPACITY(&dest);
        test_value_malloc_calls = 0;
        test_value_resize_calls = 0;
        test_value_alloc_fail_after = 0;
        result = reserve_binary_buffer(&dest, SIZE_MAX);
        test_value_alloc_fail_after = SIZE_MAX;
        calls = test_value_malloc_calls + test_value_resize_calls;
        CHECK_INT_EQUAL(result, -1, "unrepresentable binary capacity refuses");
        CHECK_POINTER_EQUAL(dest.binary_value, saved_binary,
                            "capacity overflow preserves binary storage");
        CHECK_SIZE_EQUAL(RXVM_VALUE_BINARY_CAPACITY(&dest), saved_capacity,
                         "capacity overflow preserves binary capacity");
        CHECK_BINARY(&dest, payload, sizeof(payload));
        clear_value(&dest);
        CHECK_SIZE_EQUAL(calls, 0u, "capacity overflow refuses before the allocator");
    }
    printf("--- Binary Failure State Tests Finished ---\n");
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
    output.int_value = 0;

    int_to_string(&context, &temporary, &output);

    CHECK_POINTER_NOT_NULL(output.string_value,
                           "integer zero conversion prepares string storage");
    CHECK_SIZE_EQUAL(output.string_length, 1u,
                     "integer zero conversion string length");
    CHECK_INT_EQUAL(memcmp(output.string_value, "0", 1u), 0,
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
    test_integer_zero_string_storage();
    // Add more tests with other strings (empty, all-ASCII, all-multibyte, etc.)

    printf("\nAll tests completed.\n");
    return 0;
}
