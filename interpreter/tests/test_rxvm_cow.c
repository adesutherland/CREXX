/*
 * White-box unit & allocator-ownership tests for Intra-Worker COW String/Binary
 * Buffers and Fast Facet-Mask copy_value() (Workstream 3: VM-COPY-01a/b).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "rxbin.h"
#include "rxvalue.h"
#include "rxvmvars.h"
#include "rxvmstem.h"

#define CHECK(condition, message) do {                                      \
    if (!(condition)) {                                                     \
        fprintf(stderr, "FAIL line %d: %s\n", __LINE__, (message));        \
        failures++;                                                         \
    }                                                                       \
} while (0)

static int failures;

static int text_is_bytes(const value *v, const char *bytes, size_t len) {
    return rxvm_str_len(v) == len &&
           (len == 0u || memcmp(rxvm_str_ptr(v), bytes, len) == 0);
}

static int text_is(const value *v, const char *text) {
    return text_is_bytes(v, text, strlen(text));
}

static int bin_is(const value *v, const unsigned char *bytes, size_t len) {
    return rxvm_bin_len(v) == len &&
           (len == 0u || memcmp(rxvm_bin_ptr(v), bytes, len) == 0);
}

static void fill_pattern(unsigned char *buf, size_t len, unsigned char seed) {
    size_t i;
    for (i = 0; i < len; i++) {
        buf[i] = (unsigned char)(((i * 73u + seed) % 94u) + 33u);
    }
}

static void test_small_cutoff_and_cow_sharing(rxvm_memory_context *ctx) {
    value small_s, small_s_copy;
    value small_b, small_b_copy;
    value cow_s, s_c1, s_c2, s_c3, s_c4, s_slice;
    value cow_b, b_c1, b_c2, b_slice;
    value big_s, big_s_copy;
    value big_b, big_b_copy;
    unsigned char pattern256[256];
    unsigned char *big_buf;
    const size_t big_len = 40000u; /* > 16 KiB oversized extent */
    rxvm_memory_stats stats_before, stats_after;
    int i;

    fill_pattern(pattern256, sizeof(pattern256), 17u);
    big_buf = (unsigned char *)malloc(big_len);
    CHECK(big_buf != 0, "malloc big_buf succeeds");
    if (!big_buf) return;
    fill_pattern(big_buf, big_len, 41u);

    /* 1. <= 64-byte (single cache line) cutoff: deep-copied sticky private buffers, never marked COW */
    value_init(&small_s);
    value_init(&small_s_copy);
    set_string(&small_s, "0123456789abcdef", 16u);
    copy_string_value(&small_s_copy, &small_s);
    CHECK(rxvm_str_ptr(&small_s_copy) != rxvm_str_ptr(&small_s),
          "small string <=64B allocates private sticky buffer");
    CHECK(!RXVM_VALUE_STRING_IS_COW(&small_s) && !RXVM_VALUE_STRING_IS_COW(&small_s_copy),
          "small string <=64B is not marked COW");
    CHECK(text_is(&small_s_copy, "0123456789abcdef"), "small string copy matches");

    value_init(&small_b);
    value_init(&small_b_copy);
    set_binary(&small_b,
               "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
               64u);
    copy_binary_value(&small_b_copy, &small_b);
    CHECK(rxvm_bin_ptr(&small_b_copy) != rxvm_bin_ptr(&small_b),
          "64B boundary binary allocates private sticky buffer");
    CHECK(!RXVM_VALUE_BINARY_IS_COW(&small_b) && !RXVM_VALUE_BINARY_IS_COW(&small_b_copy),
          "64B boundary binary is not marked COW");

    clear_value(&small_s);
    clear_value(&small_s_copy);
    clear_value(&small_b);
    clear_value(&small_b_copy);

    /* 2. > 64-byte standard slab COW string & binary sharing */
    value_init(&cow_s);
    value_init(&s_c1);
    value_init(&s_c2);
    value_init(&s_c3);
    value_init(&s_c4);
    value_init(&s_slice);

    set_string(&cow_s, (char *)pattern256, sizeof(pattern256));
    rxvm_memory_get_stats(ctx, &stats_before);

    for (i = 0; i < 40; i++) {
        copy_string_value(&s_c1, &cow_s);
        copy_value(&s_c2, &cow_s);
        copy_string_component(&s_c3, &cow_s);
        set_value_string(&s_c4, &cow_s);
    }
    CHECK(string_slice_at(&s_slice, &cow_s, 0u, rxvm_str_chars(&cow_s)) == 0,
          "full-range string_slice_at succeeds");

    rxvm_memory_get_stats(ctx, &stats_after);
    CHECK(stats_after.live_allocations == stats_before.live_allocations,
          "40 COW string copies allocate zero additional slab slots");
    CHECK(rxvm_str_ptr(&s_c1) == rxvm_str_ptr(&cow_s) &&
          rxvm_str_ptr(&s_c2) == rxvm_str_ptr(&cow_s) &&
          rxvm_str_ptr(&s_c3) == rxvm_str_ptr(&cow_s) &&
          rxvm_str_ptr(&s_c4) == rxvm_str_ptr(&cow_s) &&
          rxvm_str_ptr(&s_slice) == rxvm_str_ptr(&cow_s),
          "all string copy routes share identical payload pointer");
    CHECK(RXVM_VALUE_STRING_IS_COW(&cow_s) &&
          RXVM_VALUE_STRING_IS_COW(&s_c1) &&
          RXVM_VALUE_STRING_IS_COW(&s_c2) &&
          RXVM_VALUE_STRING_IS_COW(&s_c3) &&
          RXVM_VALUE_STRING_IS_COW(&s_c4) &&
          RXVM_VALUE_STRING_IS_COW(&s_slice),
          "COW shared bit set on source and all string copies");

    value_init(&cow_b);
    value_init(&b_c1);
    value_init(&b_c2);
    value_init(&b_slice);
    set_binary(&cow_b, pattern256, sizeof(pattern256));
    rxvm_memory_get_stats(ctx, &stats_before);
    for (i = 0; i < 40; i++) {
        copy_binary_value(&b_c1, &cow_b);
        copy_value(&b_c2, &cow_b);
    }
    CHECK(slice_binary(&b_slice, &cow_b, 0, (rxinteger)rxvm_bin_len(&cow_b)) == 0,
          "full-range slice_binary succeeds");
    rxvm_memory_get_stats(ctx, &stats_after);
    CHECK(stats_after.live_allocations == stats_before.live_allocations,
          "40 COW binary copies allocate zero additional slab slots");
    CHECK(rxvm_bin_ptr(&b_c1) == rxvm_bin_ptr(&cow_b) &&
          rxvm_bin_ptr(&b_c2) == rxvm_bin_ptr(&cow_b) &&
          rxvm_bin_ptr(&b_slice) == rxvm_bin_ptr(&cow_b),
          "all binary copy routes share identical payload pointer");

    /* 3. > 16 KiB oversized extent COW string & binary sharing */
    value_init(&big_s);
    value_init(&big_s_copy);
    value_init(&big_b);
    value_init(&big_b_copy);
    set_string(&big_s, (char *)big_buf, big_len);
    set_binary(&big_b, big_buf, big_len);
    rxvm_memory_get_stats(ctx, &stats_before);
    copy_value(&big_s_copy, &big_s);
    copy_value(&big_b_copy, &big_b);
    rxvm_memory_get_stats(ctx, &stats_after);
    CHECK(rxvm_str_ptr(&big_s_copy) == rxvm_str_ptr(&big_s) &&
          rxvm_bin_ptr(&big_b_copy) == rxvm_bin_ptr(&big_b),
          "oversized >16KiB extent buffers share via COW");
    CHECK(stats_after.oversized_live_allocations == stats_before.oversized_live_allocations,
          "oversized COW copies allocate zero extra extents");

    clear_value(&cow_s);
    clear_value(&s_c1);
    clear_value(&s_c2);
    clear_value(&s_c3);
    clear_value(&s_c4);
    clear_value(&s_slice);
    clear_value(&cow_b);
    clear_value(&b_c1);
    clear_value(&b_c2);
    clear_value(&b_slice);
    clear_value(&big_s);
    clear_value(&big_s_copy);
    clear_value(&big_b);
    clear_value(&big_b_copy);
    free(big_buf);
}

static void test_unique_owner_zero_copy_promotion_and_detach(void) {
    unsigned char pat[120];
    value s_orig, s_alias, s_mut;
    value b_orig, b_alias, b_mut;
    rxvm_str_box *orig_s_box;
    const char *orig_s_ptr;
    rxvm_bin_box *orig_b_box;
    const char *orig_b_ptr;

    fill_pattern(pat, sizeof(pat), 7u);

    /* Unique-owner O(1) promotion: 120B sits in a 256B slab slot.
     * Dropping the alias via value_zero() leaves s_orig unique, so appending 4 chars
     * promotes s_orig back to private writable ownership IN PLACE without reallocating! */
    value_init(&s_orig);
    value_init(&s_alias);
    set_string(&s_orig, (char *)pat, sizeof(pat));
    orig_s_box = s_orig.u.str;
    orig_s_ptr = rxvm_str_ptr(&s_orig);
    copy_string_value(&s_alias, &s_orig);
    CHECK(rxvm_str_ptr(&s_alias) == orig_s_ptr && RXVM_VALUE_STRING_IS_COW(&s_orig),
          "s_orig and s_alias share COW buffer");

    value_zero(&s_alias);
    CHECK(s_alias.kind == RXVM_VAL_NONE && !RXVM_VALUE_STRING_IS_COW(&s_alias),
          "value_zero drops COW reference on s_alias");
    CHECK(rxvm_memory_cow_is_unique(orig_s_box) == 1,
          "surviving owner s_orig is now uniquely owned");

    string_append_chars(&s_orig, "TAIL", 4u);
    CHECK(rxvm_str_ptr(&s_orig) == orig_s_ptr,
          "unique surviving COW string promotes in-place with zero reallocation");
    CHECK(!RXVM_VALUE_STRING_IS_COW(&s_orig),
          "promoted string clears RXVM_COW_SHARED_BIT");
    CHECK(rxvm_str_len(&s_orig) == sizeof(pat) + 4u &&
          memcmp(rxvm_str_ptr(&s_orig), pat, sizeof(pat)) == 0 &&
          memcmp(rxvm_str_ptr(&s_orig) + sizeof(pat), "TAIL", 4u) == 0,
          "in-place promoted string content is exact");

    /* Multi-owner detach-on-mutate across string mutators */
    set_string(&s_orig, (char *)pat, sizeof(pat));
    orig_s_ptr = rxvm_str_ptr(&s_orig);
    value_init(&s_mut);
    copy_value(&s_mut, &s_orig);
    CHECK(rxvm_str_ptr(&s_mut) == orig_s_ptr, "s_mut shares s_orig before mutation");
    string_append_chars(&s_mut, "XYZ", 3u);
    CHECK(rxvm_str_ptr(&s_mut) != orig_s_ptr && !RXVM_VALUE_STRING_IS_COW(&s_mut),
          "mutated COW string detaches to private buffer");
    CHECK(rxvm_str_ptr(&s_orig) == orig_s_ptr &&
          text_is_bytes(&s_orig, (const char *)pat, sizeof(pat)),
          "s_orig remains untouched after s_mut append");

    /* In-place partial slice detach (dest == source) */
    copy_value(&s_mut, &s_orig);
    CHECK(string_slice_at(&s_mut, &s_mut, 4u, 10u) == 0, "in-place slice on COW copy succeeds");
    CHECK(rxvm_str_ptr(&s_mut) != rxvm_str_ptr(&s_orig) &&
          text_is_bytes(&s_mut, (const char *)pat + 4, 10u) &&
          text_is_bytes(&s_orig, (const char *)pat, sizeof(pat)),
          "in-place string_slice_at detaches without mutating s_orig");

    /* Null-termination detach */
    copy_value(&s_mut, &s_orig);
    null_terminate_string_buffer(&s_mut);
    rxvm_mutable_str_ptr(&s_mut)[0] = '!';
    CHECK(rxvm_str_ptr(&s_orig)[0] == (char)pat[0],
          "null_terminate_string_buffer detaches shared COW string before writing");

    /* Binary unique promotion & multi-owner detach */
    value_init(&b_orig);
    value_init(&b_alias);
    value_init(&b_mut);
    set_binary(&b_orig, pat, sizeof(pat));
    orig_b_box = b_orig.u.bin.box;
    orig_b_ptr = rxvm_bin_ptr(&b_orig);
    copy_binary_value(&b_alias, &b_orig);
    value_zero(&b_alias);
    CHECK(rxvm_memory_cow_is_unique(orig_b_box) == 1,
          "surviving binary owner is unique after value_zero");
    rxvm_binary_ensure_writable(&b_orig);
    CHECK(rxvm_bin_ptr(&b_orig) == orig_b_ptr && !RXVM_VALUE_BINARY_IS_COW(&b_orig),
          "unique binary promotes in-place without reallocation");

    copy_value(&b_mut, &b_orig);
    CHECK(rxvm_bin_ptr(&b_mut) == rxvm_bin_ptr(&b_orig), "b_mut shares b_orig");
    rxvm_binary_ensure_writable(&b_mut);
    rxvm_mutable_bin_ptr(&b_mut)[0] = (char)(pat[0] ^ 0x55u);
    CHECK(rxvm_bin_ptr(&b_mut) != rxvm_bin_ptr(&b_orig) &&
          bin_is(&b_orig, pat, sizeof(pat)),
          "rxvm_binary_ensure_writable detaches b_mut and preserves b_orig");

    copy_value(&b_mut, &b_orig);
    CHECK(slice_binary(&b_mut, &b_mut, 5, 16) == 0, "in-place slice_binary on COW copy succeeds");
    CHECK(rxvm_bin_ptr(&b_mut) != rxvm_bin_ptr(&b_orig) &&
          bin_is(&b_mut, pat + 5, 16u) &&
          bin_is(&b_orig, pat, sizeof(pat)),
          "in-place slice_binary detaches and preserves b_orig");

    clear_value(&s_orig);
    clear_value(&s_alias);
    clear_value(&s_mut);
    clear_value(&b_orig);
    clear_value(&b_alias);
    clear_value(&b_mut);
}

static void test_fast_facet_mask_and_stem_cow(void) {
    static const char k1[] = "stem-long-cow-key-0123456789-abcdefghijklmnopqrstuvwxyz-cacheline-64+";
    static const char v1[] = "stem-long-cow-val-0123456789-abcdefghijklmnopqrstuvwxyz-cacheline-64+";
    static const char v2[] = "stem-mutated-copy-val-9876543210-zyxwvutsrqponmlkjihgfedcba-cache-64+";
    static const char d1[] = "stem-long-default-0123456789-abcdefghijklmnopqrstuvwxyz-cacheline-64+";
    static const char d2[] = "stem-new-default-9876543210-zyxwvutsrqponmlkjihgfedcba-cacheline-64+";
    value src, dst;
    value stem1, stem2, key, val_in, val_out, def_v;
    rxstem_key_parts parts;
    int idx;

    /* Fast 24B union copy_value with inline 62-bit decimal / scalar + COW overwrite */
    value_init(&src);
    value_init(&dst);
    set_string(&dst,
               "existing-long-cow-destination-string-0123456789-abcdefghijklmnopqrstuvwxyz-COW!",
               79u);
    {
        value extra;
        value_init(&extra);
        copy_value(&extra, &dst);
        CHECK(RXVM_VALUE_STRING_IS_COW(&dst), "dst holds COW string before scalar overwrite");

        rxvm_dec_fast_store(&src, 123456789012345678ULL, -6, 18u, 1);
        copy_value(&dst, &src);
        CHECK(rxvm_value_is_fast_decimal(&dst) &&
              rxvm_dec_fast_coeff(&dst) == 123456789012345678ULL &&
              rxvm_dec_fast_exp(&dst) == -6 &&
              rxvm_dec_fast_digits(&dst) == 18u &&
              rxvm_dec_fast_is_neg(&dst) &&
              rxvm_str_len(&dst) == 0u &&
              !RXVM_VALUE_STRING_IS_COW(&dst),
              "fast union copy_value copies inline decimal and releases COW string");
        set_int(&src, -9876543210LL);
        copy_value(&dst, &src);
        CHECK(rxvm_get_int(&dst) == -9876543210LL && !rxvm_value_is_fast_decimal(&dst),
              "fast union copy_value overwrites inline decimal with int64");
        CHECK(text_is(&extra,
                      "existing-long-cow-destination-string-0123456789-abcdefghijklmnopqrstuvwxyz-COW!"),
              "surviving COW owner extra remains intact after dst scalar overwrite");
        clear_value(&extra);
    }
    clear_value(&src);
    clear_value(&dst);

    /* Stem COW sharing & mutation isolation */
    value_init(&stem1);
    value_init(&stem2);
    value_init(&key);
    value_init(&val_in);
    value_init(&val_out);
    value_init(&def_v);

    set_null_string(&def_v, d1);
    CHECK(rxstem_reset(&stem1, &def_v) == RXSTEM_OK, "stem1 reset succeeds");
    for (idx = 0; idx < 12; idx++) {
        char kbuf[128];
        snprintf(kbuf, sizeof(kbuf), "%s-%02d", k1, idx);
        set_null_string(&key, kbuf);
        set_null_string(&val_in, v1);
        parts = rxstem_one_part(&key);
        CHECK(rxstem_set_parts(&stem1, &parts, &val_in) == RXSTEM_OK, "stem1 insert succeeds");
    }

    copy_value(&stem2, &stem1);
    CHECK(stem2.kind == RXVM_VAL_STEM && stem1.kind == RXVM_VAL_STEM &&
          rxvm_bin_ptr(&stem2.u.stem->table_bin) == rxvm_bin_ptr(&stem1.u.stem->table_bin) &&
          RXVM_VALUE_BINARY_IS_COW(&stem2.u.stem->table_bin),
          "copy_value shares packed stem directory binary via COW");

    /* Mutating stem2 detaches its directory and leaf values without touching stem1 */
    {
        char kbuf[128];
        snprintf(kbuf, sizeof(kbuf), "%s-00", k1);
        set_null_string(&key, kbuf);
        set_null_string(&val_in, v2);
        parts = rxstem_one_part(&key);
        CHECK(rxstem_set_parts(&stem2, &parts, &val_in) == RXSTEM_OK, "stem2 update succeeds");

        snprintf(kbuf, sizeof(kbuf), "%s-new", k1);
        set_null_string(&key, kbuf);
        parts = rxstem_one_part(&key);
        CHECK(rxstem_set_parts(&stem2, &parts, &val_in) == RXSTEM_OK, "stem2 new insert succeeds");

        snprintf(kbuf, sizeof(kbuf), "%s-00", k1);
        set_null_string(&key, kbuf);
        parts = rxstem_one_part(&key);
        CHECK(rxstem_get_parts(&val_out, &stem1, &parts) == RXSTEM_OK &&
              text_is(&val_out, v1),
              "stem1 leaf 00 remains untouched after stem2 update");
        CHECK(rxstem_get_parts(&val_out, &stem2, &parts) == RXSTEM_OK &&
              text_is(&val_out, v2),
              "stem2 leaf 00 reflects updated value");

        set_null_string(&def_v, d2);
        CHECK(rxstem_reset(&stem2, &def_v) == RXSTEM_OK, "stem2 reset detaches directory");
        CHECK(rxstem_get_parts(&val_out, &stem1, &parts) == RXSTEM_OK &&
              text_is(&val_out, v1),
              "stem1 survives stem2 reset untouched");
        CHECK(rxstem_get_parts(&val_out, &stem2, &parts) == RXSTEM_OK &&
              text_is(&val_out, d2),
              "stem2 returns new default after reset");
    }

    clear_value(&stem1);
    clear_value(&stem2);
    clear_value(&key);
    clear_value(&val_in);
    clear_value(&val_out);
    clear_value(&def_v);
}

static void test_cross_worker_and_unentered_isolation(rxvm_memory_context *ctx,
                                                      rxvm_memory_worker *w1) {
    rxvm_memory_worker *w2 = rxvm_memory_worker_create(ctx);
    rxvm_memory_worker *prev;
    unsigned char pat[128];
    unsigned char *big;
    const size_t big_len = 32768u;
    value w1_val, w1_big, unent_val, unent_big, w2_val, w2_big;

    CHECK(w2 != 0, "second worker creation succeeds");
    if (!w2) return;

    fill_pattern(pat, sizeof(pat), 99u);
    big = (unsigned char *)malloc(big_len);
    CHECK(big != 0, "malloc big cross-worker buffer succeeds");
    if (!big) {
        (void)rxvm_memory_worker_destroy(w2);
        return;
    }
    fill_pattern(big, big_len, 53u);

    /* Currently entered on w1 */
    {
        value w1_bin, unent_bin, w2_bin, w1_big_bin, unent_big_bin, w2_big_bin;
        value_init(&w1_val);
        value_init(&w1_bin);
        value_init(&w1_big);
        value_init(&w1_big_bin);
        set_string(&w1_val, (char *)pat, sizeof(pat));
        set_binary(&w1_bin, pat, sizeof(pat));
        set_string(&w1_big, (char *)big, big_len);
        set_binary(&w1_big_bin, big, big_len);

        /* Unentered copy must materialize detached system-heap copies (never COW-share w1!) */
        prev = rxvm_memory_enter(0);
        CHECK(prev == w1, "leaving w1 returns w1");
        value_init(&unent_val);
        value_init(&unent_bin);
        value_init(&unent_big);
        value_init(&unent_big_bin);
        copy_value(&unent_val, &w1_val);
        copy_value(&unent_bin, &w1_bin);
        copy_value(&unent_big, &w1_big);
        copy_value(&unent_big_bin, &w1_big_bin);
        CHECK(rxvm_str_ptr(&unent_val) != rxvm_str_ptr(&w1_val) &&
              rxvm_bin_ptr(&unent_bin) != rxvm_bin_ptr(&w1_bin) &&
              !RXVM_VALUE_STRING_IS_COW(&unent_val) &&
              !RXVM_VALUE_BINARY_IS_COW(&unent_bin),
              "unentered slab copy materializes owned deep copy");
        CHECK(rxvm_memory_owner(unent_val.u.str) == 0 &&
              rxvm_memory_owner(unent_big.u.str) == 0 &&
              rxvm_memory_owner(unent_bin.u.bin.box) == 0 &&
              rxvm_memory_owner(unent_big_bin.u.bin.box) == 0,
              "unentered copies have NULL worker owner");

        /* Cross-worker copy on w2 must materialize w2-owned copies (never COW-share w1!) */
        (void)rxvm_memory_enter(w2);
        value_init(&w2_val);
        value_init(&w2_bin);
        value_init(&w2_big);
        value_init(&w2_big_bin);
        copy_value(&w2_val, &w1_val);
        copy_value(&w2_bin, &w1_bin);
        copy_value(&w2_big, &w1_big);
        copy_value(&w2_big_bin, &w1_big_bin);
        CHECK(rxvm_str_ptr(&w2_val) != rxvm_str_ptr(&w1_val) &&
              rxvm_bin_ptr(&w2_bin) != rxvm_bin_ptr(&w1_bin) &&
              !RXVM_VALUE_STRING_IS_COW(&w2_val) &&
              !RXVM_VALUE_BINARY_IS_COW(&w2_bin),
              "cross-worker copy materializes w2-owned deep copy");
        CHECK(rxvm_memory_owner(w2_val.u.str) == w2 &&
              rxvm_memory_owner(w2_bin.u.bin.box) == w2 &&
              rxvm_memory_owner(w2_big.u.str) == w2 &&
              rxvm_memory_owner(w2_big_bin.u.bin.box) == w2,
              "cross-worker copies belong strictly to w2");

        clear_value(&w2_val);
        clear_value(&w2_bin);
        clear_value(&w2_big);
        clear_value(&w2_big_bin);
        (void)rxvm_memory_enter(0);

        clear_value(&unent_val);
        clear_value(&unent_bin);
        clear_value(&unent_big);
        clear_value(&unent_big_bin);
        CHECK(rxvm_memory_worker_destroy(w2) == 0u, "w2 teardown is leak-free");

        (void)rxvm_memory_enter(w1);
        clear_value(&w1_val);
        clear_value(&w1_bin);
        clear_value(&w1_big);
        clear_value(&w1_big_bin);
    }
    free(big);
}

int main(void) {
    rxvm_memory_context *context = rxvm_memory_context_create();
    rxvm_memory_worker *worker;
    rxvm_memory_worker *previous;
    rxvm_memory_stats stats;

    CHECK(context != 0, "memory context creation succeeds");
    if (!context) return 1;
    worker = rxvm_memory_worker_create(context);
    CHECK(worker != 0, "memory worker creation succeeds");
    if (!worker) {
        (void)rxvm_memory_context_destroy(context);
        return 1;
    }

    previous = rxvm_memory_enter(worker);

    test_small_cutoff_and_cow_sharing(context);
    test_unique_owner_zero_copy_promotion_and_detach();
    test_fast_facet_mask_and_stem_cow();
    test_cross_worker_and_unentered_isolation(context, worker);

    rxvm_memory_get_stats(context, &stats);
    CHECK(stats.live_allocations == 0u,
          "all worker allocations released cleanly");
    CHECK(stats.oversized_live_allocations == 0u,
          "all oversized extents released cleanly");
    CHECK(stats.invalid_frees == 0u,
          "zero invalid_frees across all COW tests");
    CHECK(stats.wrong_owner_frees == 0u,
          "zero wrong_owner_frees across all COW tests");

    rxvm_memory_leave(previous);
    CHECK(rxvm_memory_worker_destroy(worker) == 0u,
          "worker teardown is leak-free");
    CHECK(rxvm_memory_context_destroy(context) == 0u,
          "context teardown is leak-free");

    if (failures) {
        fprintf(stderr, "RXVM_COW|FAIL|failures=%d\n", failures);
        return 1;
    }
    printf("RXVM_COW|PASS|failures=0\n");
    return 0;
}
