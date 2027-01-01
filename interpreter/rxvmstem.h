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

#ifndef CREXX_RXVMSTEM_H
#define CREXX_RXVMSTEM_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "rxvmvars.h"

#ifndef RXSTEM_PREP_BINARY_BUFFER
#define RXSTEM_PREP_BINARY_BUFFER prep_binary_buffer
#endif
#ifndef RXSTEM_RESERVE_BINARY_BUFFER
#define RXSTEM_RESERVE_BINARY_BUFFER reserve_binary_buffer
#endif
#ifndef RXSTEM_TRY_SET_NUM_ATTRIBUTES
#define RXSTEM_TRY_SET_NUM_ATTRIBUTES try_set_num_attributes
#endif
#ifdef RXSTEM_MALLOC
#define RXSTEM_EXTERNAL_TEST_ALLOCATOR 1
#else
#define RXSTEM_MALLOC RXVM_VALUE_MALLOC
#endif
#ifndef RXSTEM_FREE
#define RXSTEM_FREE RXVM_VALUE_FREE
#endif

/*
 * Private mutable stem representation (UOR-STEP-03 single-domain RXVM_VAL_STEM).
 *
 * The receiver's RXVM_VAL_STEM union arm owns an rxvm_stem_box sidecar holding:
 *   table_bin: STH1 hash/entry binary directory (COW-shareable across copy_value)
 *   keys:      insertion-ordered key array (RXVM_VAL_OBJ)
 *   values:    insertion-ordered value array (RXVM_VAL_OBJ)
 *   def_val:   current stem default string
 */

enum rxstem_result {
    RXSTEM_OK = 0,
    RXSTEM_OUT_OF_MEMORY = -1,
    RXSTEM_CORRUPT = -2,
    RXSTEM_OVERFLOW = -3,
    RXSTEM_INVALID_INDEX = -4
};

enum {
    RXSTEM_HEADER_SIZE = 64,
    RXSTEM_BUCKET_COUNT = 256,
    RXSTEM_BUCKET_BYTES = RXSTEM_BUCKET_COUNT * 4,
    RXSTEM_ENTRY_SIZE = 16,
    RXSTEM_INITIAL_CAPACITY = 16,
    RXSTEM_KEYS_ATTRIBUTE = 0,
    RXSTEM_VALUES_ATTRIBUTE = 1,
    RXSTEM_DEFAULT_ATTRIBUTE = 2,
    RXSTEM_ATTRIBUTE_COUNT = 3
};

#define RXSTEM_MAGIC UINT32_C(0x31485453) /* "STH1" */
#define RXSTEM_VERSION UINT32_C(1)

typedef struct rxstem_header {
    uint64_t generation;
    uint32_t count;
    uint32_t capacity;
} rxstem_header;

typedef struct rxstem_entry {
    uint32_t hash;
    uint32_t next;
    uint64_t generation;
} rxstem_entry;

typedef struct rxstem_key_parts {
    const char *left;
    size_t left_length;
    const char *right;
    size_t right_length;
    int segmented;
} rxstem_key_parts;

RX_INLINE uint32_t rxstem_load_u32(const unsigned char *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

RX_INLINE uint64_t rxstem_load_u64(const unsigned char *p) {
    return (uint64_t)rxstem_load_u32(p) |
           ((uint64_t)rxstem_load_u32(p + 4) << 32);
}

RX_INLINE void rxstem_store_u32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

RX_INLINE void rxstem_store_u64(unsigned char *p, uint64_t v) {
    rxstem_store_u32(p, (uint32_t)v);
    rxstem_store_u32(p + 4, (uint32_t)(v >> 32));
}

RX_INLINE size_t rxstem_entries_base(void) {
    return RXSTEM_HEADER_SIZE + RXSTEM_BUCKET_BYTES;
}

RX_INLINE int rxstem_layout_size(uint32_t capacity, size_t *total) {
    size_t base = rxstem_entries_base();
    if ((size_t)capacity > (SIZE_MAX - base) / RXSTEM_ENTRY_SIZE)
        return RXSTEM_OVERFLOW;
    *total = base + (size_t)capacity * RXSTEM_ENTRY_SIZE;
    return RXSTEM_OK;
}

RX_INLINE void rxstem_store_header(rxvm_stem_box *box, const rxstem_header *header) {
    unsigned char *p = (unsigned char *)rxvm_mutable_bin_ptr(&box->table_bin);
    rxstem_store_u32(p + 0, RXSTEM_MAGIC);
    rxstem_store_u32(p + 4, RXSTEM_VERSION);
    rxstem_store_u64(p + 8, header->generation);
    rxstem_store_u32(p + 16, header->count);
    rxstem_store_u32(p + 20, header->capacity);
    rxstem_store_u32(p + 24, RXSTEM_BUCKET_COUNT);
    rxstem_store_u32(p + 28, RXSTEM_ENTRY_SIZE);
}

RX_INLINE void rxstem_load_header_fields(const rxvm_stem_box *box, rxstem_header *header) {
    const unsigned char *p = (const unsigned char *)rxvm_bin_ptr(&box->table_bin);
    header->generation = rxstem_load_u64(p + 8);
    header->count = rxstem_load_u32(p + 16);
    header->capacity = rxstem_load_u32(p + 20);
}

RX_INLINE uint32_t rxstem_bucket_get(const rxvm_stem_box *box, uint32_t bucket) {
    return rxstem_load_u32((const unsigned char *)rxvm_bin_ptr(&box->table_bin) +
                           RXSTEM_HEADER_SIZE + (size_t)bucket * 4);
}

RX_INLINE void rxstem_bucket_set(rxvm_stem_box *box, uint32_t bucket, uint32_t raw) {
    rxstem_store_u32((unsigned char *)rxvm_mutable_bin_ptr(&box->table_bin) +
                     RXSTEM_HEADER_SIZE + (size_t)bucket * 4, raw);
}

RX_INLINE void rxstem_entry_load(const rxvm_stem_box *box, uint32_t index,
                                 rxstem_entry *entry) {
    const unsigned char *p = (const unsigned char *)rxvm_bin_ptr(&box->table_bin) +
                             rxstem_entries_base() +
                             (size_t)index * RXSTEM_ENTRY_SIZE;
    entry->hash = rxstem_load_u32(p + 0);
    entry->next = rxstem_load_u32(p + 4);
    entry->generation = rxstem_load_u64(p + 8);
}

RX_INLINE void rxstem_entry_store(rxvm_stem_box *box, uint32_t index,
                                  const rxstem_entry *entry) {
    unsigned char *p = (unsigned char *)rxvm_mutable_bin_ptr(&box->table_bin) +
                       rxstem_entries_base() +
                       (size_t)index * RXSTEM_ENTRY_SIZE;
    rxstem_store_u32(p + 0, entry->hash);
    rxstem_store_u32(p + 4, entry->next);
    rxstem_store_u64(p + 8, entry->generation);
}

RX_INLINE rxstem_key_parts rxstem_one_part(const value *key) {
    rxstem_key_parts parts;
    parts.left = rxvm_str_ptr(key);
    parts.left_length = rxvm_str_len(key);
    parts.right = 0;
    parts.right_length = 0;
    parts.segmented = 0;
    return parts;
}

RX_INLINE rxstem_key_parts rxstem_two_parts(const value *left,
                                            const value *right) {
    rxstem_key_parts parts;
    parts.left = rxvm_str_ptr(left);
    parts.left_length = rxvm_str_len(left);
    parts.right = rxvm_str_ptr(right);
    parts.right_length = rxvm_str_len(right);
    parts.segmented = 1;
    return parts;
}

RX_INLINE int rxstem_parts_length(const rxstem_key_parts *parts,
                                  size_t *length) {
    size_t separator = parts->segmented ? 1u : 0u;
    if (parts->left_length > SIZE_MAX - separator) return RXSTEM_OVERFLOW;
    if (parts->right_length >
        SIZE_MAX - parts->left_length - separator) return RXSTEM_OVERFLOW;
    *length = parts->left_length + separator + parts->right_length;
    return RXSTEM_OK;
}

RX_INLINE uint32_t rxstem_hash_parts(const rxstem_key_parts *parts) {
    uint32_t hash = UINT32_C(2166136261);
    size_t i;

    for (i = 0; i < parts->left_length; i++) {
        hash ^= (uint8_t)parts->left[i];
        hash *= UINT32_C(16777619);
    }
    if (parts->segmented) {
        hash ^= (uint8_t)'.';
        hash *= UINT32_C(16777619);
        for (i = 0; i < parts->right_length; i++) {
            hash ^= (uint8_t)parts->right[i];
            hash *= UINT32_C(16777619);
        }
    }
    return hash;
}

RX_INLINE int rxstem_parts_equal(const rxstem_key_parts *parts,
                                 const char *stored,
                                 size_t stored_length) {
    size_t length;
    if (rxstem_parts_length(parts, &length) != RXSTEM_OK ||
        length != stored_length) return 0;
    if (parts->left_length &&
        memcmp(parts->left, stored, parts->left_length) != 0) return 0;
    if (!parts->segmented) return 1;
    if (stored[parts->left_length] != '.') return 0;
    return !parts->right_length ||
           memcmp(parts->right,
                  stored + parts->left_length + 1,
                  parts->right_length) == 0;
}

RX_INLINE rxvm_str_box *rxstem_alloc_str_box(size_t capacity) {
    size_t alloc_bytes;
    rxvm_str_box *box;
    if (capacity > SIZE_MAX - sizeof(rxvm_str_box) - 1u) return 0;
    alloc_bytes = sizeof(rxvm_str_box) + capacity + 1u;
    box = (rxvm_str_box *)RXSTEM_MALLOC(alloc_bytes);
    if (!box) return 0;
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

RX_INLINE int rxstem_set_parts_string(value *dest,
                                      const rxstem_key_parts *parts) {
    size_t length;
    size_t cap;
    rxvm_str_box *box = 0;
    rxvm_str_box *new_box = 0;
    char *buffer;
    int dest_is_cow;
    int result = rxstem_parts_length(parts, &length);
    if (result != RXSTEM_OK) return result;
    if (!rxvm_value_string_metric_fits(length)) return RXSTEM_OVERFLOW;

    if (length <= RXVM_SSO_MAX_LEN &&
        (dest->kind != RXVM_VAL_STR || !dest->u.str || RXVM_VALUE_STRING_IS_COW(dest))) {
        uint16_t keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        uint8_t keep_flags;
        if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(dest, 1);
            keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        }
        keep_flags = (uint8_t)(dest->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                 (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
        dest->kind = RXVM_VAL_SSO;
        dest->val_flags = keep_flags;
        dest->meta_i16 = (int16_t)keep_tid;
        dest->u.sso.byte_len = (uint8_t)length;
        dest->u.sso.char_len = (uint8_t)length;
        dest->u.sso.cache_byte_pos = 0u;
        dest->u.sso.cache_char_pos = 0u;
        buffer = dest->u.sso.data;
        if (parts->left_length) memcpy(buffer, parts->left, parts->left_length);
        if (parts->segmented) {
            buffer[parts->left_length] = '.';
            if (parts->right_length)
                memcpy(buffer + parts->left_length + 1, parts->right, parts->right_length);
        }
        buffer[length] = '\0';
        finish_string_write(dest, length);
        return RXSTEM_OK;
    }

    dest_is_cow = RXVM_VALUE_STRING_IS_COW(dest);
#ifndef RXSTEM_EXTERNAL_TEST_ALLOCATOR
    if (dest_is_cow && dest->u.str && rxvm_memory_cow_is_unique(dest->u.str)) {
        dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
        dest_is_cow = 0;
    }
#endif
    if (!dest_is_cow && dest->kind == RXVM_VAL_STR && dest->u.str) {
        box = dest->u.str;
    }
    cap = box ? box->capacity : 0u;

    if (dest_is_cow || !box || length > cap) {
        cap = buffer_size(length);
        if (cap < length) return RXSTEM_OVERFLOW;
        new_box = rxstem_alloc_str_box(cap);
        if (!new_box) return RXSTEM_OUT_OF_MEMORY;
        buffer = rxvm_str_box_data(new_box);
    } else {
        buffer = rxvm_str_box_data(box);
    }

    if (parts->left_length)
        memcpy(buffer, parts->left, parts->left_length);
    if (parts->segmented) {
        buffer[parts->left_length] = '.';
        if (parts->right_length)
            memcpy(buffer + parts->left_length + 1,
                   parts->right,
                   parts->right_length);
    }
    buffer[length] = '\0';

    if (new_box) {
        uint16_t keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        uint8_t keep_flags;
        if (dest->kind == RXVM_VAL_STR && dest->u.str) {
            RXSTEM_FREE(dest->u.str);
            dest->u.str = 0;
        } else if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(dest, 1);
            keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        }
        keep_flags = (uint8_t)(dest->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                 (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
        dest->kind = RXVM_VAL_STR;
        dest->val_flags = keep_flags;
        dest->meta_i16 = (int16_t)keep_tid;
        dest->u.str = new_box;
    }
    finish_string_write(dest, length);
    return RXSTEM_OK;
}

RX_INLINE int rxstem_set_value_string(value *dest, const value *source) {
    size_t length;
    size_t cap;
    rxvm_str_box *box = 0;
    rxvm_str_box *new_box = 0;
    int dest_is_cow;

    if (dest == source) return RXSTEM_OK;

    if (source->kind == RXVM_VAL_CSTR || source->kind == RXVM_VAL_SSO) {
        set_value_string(dest, (value *)source);
        return RXSTEM_OK;
    }

    length = rxvm_str_len(source);
#ifndef RXSTEM_EXTERNAL_TEST_ALLOCATOR
    if (length > RXVM_COW_MIN_BYTES && source->kind == RXVM_VAL_STR) {
        if (rxvm_try_cow_share_string_payload(dest, (value *)source)) {
            string_cache_reset(dest);
#ifndef NUTF8
            copy_vm_private_flags(dest, source);
            copy_string_normalization_certificates(dest, source);
#else
            clear_vm_private_flags(dest);
#endif
            return RXSTEM_OK;
        }
    }
#endif

    if (length <= RXVM_SSO_MAX_LEN &&
        (dest->kind != RXVM_VAL_STR || !dest->u.str || RXVM_VALUE_STRING_IS_COW(dest))) {
        uint16_t keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        uint8_t keep_flags;
        const char *src_p = rxvm_str_ptr(source);
        value retired;
        int had_retired = 0;
        if (__builtin_expect(RXVM_IS_OWNING_CONTAINER(dest), 0)) {
            rxvm_detach_owned_container_slow(dest, &retired, 1);
            had_retired = 1;
            keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        } else if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(dest, 1);
            keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        }
        keep_flags = (uint8_t)(dest->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                 (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
        dest->kind = RXVM_VAL_SSO;
        dest->val_flags = keep_flags;
        dest->meta_i16 = (int16_t)keep_tid;
        dest->u.sso.byte_len = (uint8_t)length;
#ifndef NUTF8
        dest->u.sso.char_len = (uint8_t)rxvm_str_chars(source);
#else
        dest->u.sso.char_len = (uint8_t)length;
#endif
        dest->u.sso.cache_byte_pos = 0u;
        dest->u.sso.cache_char_pos = 0u;
        if (length) memcpy(dest->u.sso.data, src_p, length);
        dest->u.sso.data[length] = '\0';
#ifndef NUTF8
        copy_vm_private_flags(dest, source);
        copy_string_normalization_certificates(dest, source);
#else
        clear_vm_private_flags(dest);
#endif
        if (__builtin_expect(had_retired, 0)) {
            rxvm_finalize_detached_container(&retired);
        }
        return RXSTEM_OK;
    }

    dest_is_cow = RXVM_VALUE_STRING_IS_COW(dest);
#ifndef RXSTEM_EXTERNAL_TEST_ALLOCATOR
    if (dest_is_cow && dest->u.str &&
        dest->u.str != (source->kind == RXVM_VAL_STR ? source->u.str : 0) &&
        rxvm_memory_cow_is_unique(dest->u.str)) {
        dest->val_flags &= (uint8_t)~RXVM_VAL_FLAG_COW_SHARED;
        dest_is_cow = 0;
    }
#endif
    if (!dest_is_cow && dest->kind == RXVM_VAL_STR && dest->u.str) {
        box = dest->u.str;
    }
    cap = box ? box->capacity : 0u;

    if (dest_is_cow || !box || length > cap) {
        if (length == 0u && (dest_is_cow || !box)) {
            uint16_t keep_tid;
            uint8_t keep_flags;
            if (dest->kind == RXVM_VAL_STR && dest->u.str) {
                RXSTEM_FREE(dest->u.str);
                dest->u.str = 0;
            } else if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
                rxvm_release_active_domain_slow(dest, 1);
            }
            keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
            keep_flags = (uint8_t)(dest->val_flags &
                    (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                     (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
            dest->kind = RXVM_VAL_NONE;
            dest->val_flags = keep_flags;
            dest->meta_i16 = (int16_t)keep_tid;
            dest->u.int_value = 0;
#ifndef NUTF8
            copy_vm_private_flags(dest, source);
            copy_string_normalization_certificates(dest, source);
#else
            clear_vm_private_flags(dest);
#endif
            return RXSTEM_OK;
        }
        cap = buffer_size(length);
        if (cap < length) return RXSTEM_OVERFLOW;
        new_box = rxstem_alloc_str_box(cap);
        if (!new_box) return RXSTEM_OUT_OF_MEMORY;
        if (length) memcpy(rxvm_str_box_data(new_box), rxvm_str_ptr(source), length);
        rxvm_str_box_data(new_box)[length] = '\0';
    }

    if (new_box) {
        uint16_t keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        uint8_t keep_flags;
        if (dest->kind == RXVM_VAL_STR && dest->u.str) {
            RXSTEM_FREE(dest->u.str);
            dest->u.str = 0;
        } else if (dest->kind > RXVM_VAL_CSTR || dest->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(dest, 1);
            keep_tid = rxvm_val_has_non_obj_type(dest) ? (uint16_t)dest->meta_i16 : 0u;
        }
        keep_flags = (uint8_t)(dest->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG |
                 (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u)));
        dest->kind = RXVM_VAL_STR;
        dest->val_flags = keep_flags;
        dest->meta_i16 = (int16_t)keep_tid;
        dest->u.str = new_box;
    } else if (length) {
        memmove(rxvm_mutable_str_ptr(dest), rxvm_str_ptr(source), length);
        rxvm_mutable_str_ptr(dest)[length] = '\0';
    } else if (box) {
        rxvm_str_box_data(box)[0] = '\0';
    }
    rxvm_value_set_string_length_known(dest, (rxvm_string_metric)length);
    string_cache_reset(dest);
#ifndef NUTF8
    rxvm_value_set_string_chars_known(dest, rxvm_str_chars(source));
    copy_vm_private_flags(dest, source);
    copy_string_normalization_certificates(dest, source);
#else
    clear_vm_private_flags(dest);
#endif
    return RXSTEM_OK;
}

RX_INLINE int rxstem_init(value *stem) {
    rxstem_header header;
    rxvm_stem_box *box;
    size_t total;
    int result;

    if (!stem) return RXSTEM_CORRUPT;
    /* Reject re-initializing an active stem or populated raw binary register. */
    if (stem->kind == RXVM_VAL_STEM || rxvm_bin_len(stem) != 0u)
        return RXSTEM_CORRUPT;

    result = rxstem_layout_size(RXSTEM_INITIAL_CAPACITY, &total);
    if (result != RXSTEM_OK) return result;

    box = (rxvm_stem_box *)RXSTEM_MALLOC(sizeof(rxvm_stem_box));
    if (!box) return RXSTEM_OUT_OF_MEMORY;
    value_init(&box->table_bin);
    value_init(&box->keys);
    value_init(&box->values);
    value_init(&box->def_val);

    if (RXSTEM_PREP_BINARY_BUFFER(&box->table_bin, total) != 0) {
        destroy_value_storage(&box->table_bin);
        RXSTEM_FREE(box);
        return RXSTEM_OUT_OF_MEMORY;
    }
    memset(rxvm_mutable_bin_ptr(&box->table_bin), 0, total);

    /* Validate attribute-allocator availability with the same failure-injection
     * boundary expected by test_rxvmstem.c. */
    if (RXSTEM_TRY_SET_NUM_ATTRIBUTES(&box->keys, 1u) != 0) {
        destroy_value_storage(&box->table_bin);
        RXSTEM_FREE(box);
        return RXSTEM_OUT_OF_MEMORY;
    }
    set_num_attributes(&box->keys, 0u);

    header.generation = 0;
    header.count = 0;
    header.capacity = RXSTEM_INITIAL_CAPACITY;
    rxstem_store_header(box, &header);

    {
        uint16_t keep_tid = 0u;
        uint8_t keep_flags;
        if (stem->kind > RXVM_VAL_CSTR || stem->kind == RXVM_VAL_DEC_FAST) {
            rxvm_release_active_domain_slow(stem, 1);
        }
        keep_tid = rxvm_val_has_non_obj_type(stem) ? (uint16_t)stem->meta_i16 : 0u;
        keep_flags = (uint8_t)((stem->val_flags &
                (RXVM_VAL_FLAG_PERSISTENT_MASK | RXVM_VAL_FLAG_HAS_DIAG)) |
                (keep_tid ? RXVM_VAL_FLAG_TYPED_NON_OBJ : 0u));
        stem->kind = RXVM_VAL_STEM;
        stem->val_flags = keep_flags;
        stem->meta_i16 = (int16_t)keep_tid;
        stem->u.stem = box;
    }
    return RXSTEM_OK;
}

RX_INLINE int rxstem_load(value *stem, rxstem_header *header) {
    rxvm_stem_box *box;
    const unsigned char *p;
    size_t total;
    size_t blen;

    if (!stem || !header) return RXSTEM_CORRUPT;
    if (stem->kind != RXVM_VAL_STEM) {
        int result;
        /* Uninitialized registers and freshly constructed Level B .stem()
         * objects auto-initialize on first stem op; populated raw binary
         * registers return RXSTEM_CORRUPT. */
        if (rxvm_bin_len(stem) != 0u)
            return RXSTEM_CORRUPT;
        result = rxstem_init(stem);
        if (result != RXSTEM_OK) return result;
    }
    box = stem->u.stem;
    if (!box) return RXSTEM_CORRUPT;
    blen = rxvm_bin_len(&box->table_bin);
    if (blen < RXSTEM_HEADER_SIZE) return RXSTEM_CORRUPT;
    p = (const unsigned char *)rxvm_bin_ptr(&box->table_bin);
    if (rxstem_load_u32(p + 0) != RXSTEM_MAGIC ||
        rxstem_load_u32(p + 4) != RXSTEM_VERSION ||
        rxstem_load_u32(p + 24) != RXSTEM_BUCKET_COUNT ||
        rxstem_load_u32(p + 28) != RXSTEM_ENTRY_SIZE)
        return RXSTEM_CORRUPT;

    rxstem_load_header_fields(box, header);
    if (header->capacity < RXSTEM_INITIAL_CAPACITY ||
        header->count > header->capacity ||
        rxstem_layout_size(header->capacity, &total) != RXSTEM_OK ||
        total != blen ||
        rxvm_num_attrs(&box->keys) < header->count ||
        rxvm_num_attrs(&box->values) < header->count)
        return RXSTEM_CORRUPT;
    return RXSTEM_OK;
}

RX_INLINE int rxstem_ensure_capacity(rxvm_stem_box *box,
                                     rxstem_header *header,
                                     uint32_t needed) {
    uint32_t old_capacity = header->capacity;
    uint32_t new_capacity = old_capacity;
    size_t total;

    while (new_capacity < needed) {
        if (new_capacity > UINT32_MAX / 2) return RXSTEM_OVERFLOW;
        new_capacity *= 2;
    }
    if (new_capacity == old_capacity) return RXSTEM_OK;
    if (rxstem_layout_size(new_capacity, &total) != RXSTEM_OK)
        return RXSTEM_OVERFLOW;
    if (RXSTEM_RESERVE_BINARY_BUFFER(&box->table_bin, total) != 0)
        return RXSTEM_OUT_OF_MEMORY;

    memset(rxvm_mutable_bin_ptr(&box->table_bin) + rxstem_entries_base() +
               (size_t)old_capacity * RXSTEM_ENTRY_SIZE,
           0,
           (size_t)(new_capacity - old_capacity) * RXSTEM_ENTRY_SIZE);
    box->table_bin.u.bin.box->length = total;
    header->capacity = new_capacity;
    rxstem_store_header(box, header);
    return RXSTEM_OK;
}

RX_INLINE int rxstem_find(const rxvm_stem_box *box,
                          const rxstem_header *header,
                          const rxstem_key_parts *parts,
                          uint32_t hash,
                          uint32_t *found) {
    uint32_t raw = rxstem_bucket_get(box, hash & 255u);
    uint32_t traversed = 0;
    size_t keys_count = rxvm_num_attrs(&box->keys);
    value **key_attrs = rxvm_attrs(&box->keys);

    *found = UINT32_MAX;
    while (raw) {
        uint32_t index = raw - 1;
        rxstem_entry entry;
        value *key;

        if (++traversed > header->count ||
            index >= header->count || index >= keys_count || !key_attrs)
            return RXSTEM_CORRUPT;
        rxstem_entry_load(box, index, &entry);
        key = key_attrs[index];
        if (entry.hash == hash &&
            rxstem_parts_equal(parts, rxvm_str_ptr(key), rxvm_str_len(key))) {
            *found = index;
            return RXSTEM_OK;
        }
        raw = entry.next;
    }
    return RXSTEM_OK;
}

RX_INLINE int rxstem_copy_out_safe(value *out, value *stem, const value *source) {
    if (out == stem) {
        value staged;
        int rc;
        value_init(&staged);
        rc = rxstem_set_value_string(&staged, source);
        if (rc != RXSTEM_OK) {
            clear_value(&staged);
            return rc;
        }
        /* Preserve out's storage reference identity across self-overwrite! */
        set_value_string(out, &staged);
        clear_value(&staged);
        return RXSTEM_OK;
    }
    return rxstem_set_value_string(out, source);
}

RX_INLINE int rxstem_get_parts(value *out,
                               value *stem,
                               const rxstem_key_parts *parts) {
    rxstem_header header;
    rxstem_entry entry;
    uint32_t hash;
    uint32_t found;
    rxvm_stem_box *box;
    const value *source;
    int result = rxstem_load(stem, &header);

    if (result != RXSTEM_OK) return result;
    box = stem->u.stem;
    hash = rxstem_hash_parts(parts);
    result = rxstem_find(box, &header, parts, hash, &found);
    if (result != RXSTEM_OK) return result;

    source = &box->def_val;
    if (found != UINT32_MAX) {
        rxstem_entry_load(box, found, &entry);
        if (entry.generation == header.generation) {
            source = rxvm_attr_at(&box->values, found);
        }
    }
    return rxstem_copy_out_safe(out, stem, source);
}

RX_INLINE int rxstem_set_parts(value *stem,
                               const rxstem_key_parts *parts,
                               value *new_value) {
    rxstem_header header;
    rxstem_entry entry;
    uint32_t hash;
    uint32_t found;
    size_t key_length;
    rxvm_stem_box *box;
    int result = rxstem_load(stem, &header);

    if (result != RXSTEM_OK) return result;
    result = rxstem_parts_length(parts, &key_length);
    if (result != RXSTEM_OK || key_length > UINT32_MAX)
        return RXSTEM_OVERFLOW;

    box = stem->u.stem;
    hash = rxstem_hash_parts(parts);
    result = rxstem_find(box, &header, parts, hash, &found);
    if (result != RXSTEM_OK) return result;
    if (RXVM_VALUE_BINARY_IS_COW(&box->table_bin) &&
        rxvm_binary_ensure_writable(&box->table_bin) != 0)
        return RXSTEM_OUT_OF_MEMORY;

    if (found == UINT32_MAX) {
        if (header.count == UINT32_MAX) return RXSTEM_OVERFLOW;
        result = rxstem_ensure_capacity(box, &header, header.count + 1);
        if (result != RXSTEM_OK) return result;

        if (RXSTEM_TRY_SET_NUM_ATTRIBUTES(&box->keys, (size_t)header.count + 1) != 0)
            return RXSTEM_OUT_OF_MEMORY;
        if (RXSTEM_TRY_SET_NUM_ATTRIBUTES(&box->values, (size_t)header.count + 1) != 0) {
            set_num_attributes(&box->keys, header.count);
            return RXSTEM_OUT_OF_MEMORY;
        }
        result = rxstem_set_parts_string(rxvm_attr_at(&box->keys, header.count), parts);
        if (result != RXSTEM_OK) {
            set_num_attributes(&box->values, header.count);
            set_num_attributes(&box->keys, header.count);
            return result;
        }
        result = rxstem_set_value_string(rxvm_attr_at(&box->values, header.count), new_value);
        if (result != RXSTEM_OK) {
            set_num_attributes(&box->values, header.count);
            set_num_attributes(&box->keys, header.count);
            return result;
        }

        entry.hash = hash;
        entry.next = rxstem_bucket_get(box, hash & 255u);
        entry.generation = header.generation;
        found = header.count;
        rxstem_entry_store(box, found, &entry);
        rxstem_bucket_set(box, hash & 255u, found + 1);
        header.count++;
        rxstem_store_header(box, &header);
        return RXSTEM_OK;
    }

    rxstem_entry_load(box, found, &entry);
    result = rxstem_set_value_string(rxvm_attr_at(&box->values, found), new_value);
    if (result != RXSTEM_OK) return result;
    entry.generation = header.generation;
    rxstem_entry_store(box, found, &entry);
    return RXSTEM_OK;
}

RX_INLINE int rxstem_reset(value *stem, value *new_default) {
    rxstem_header header;
    rxvm_stem_box *box;
    int result = rxstem_load(stem, &header);
    if (result != RXSTEM_OK) return result;
    if (header.generation == UINT64_MAX) return RXSTEM_OVERFLOW;
    box = stem->u.stem;
    if (RXVM_VALUE_BINARY_IS_COW(&box->table_bin) &&
        rxvm_binary_ensure_writable(&box->table_bin) != 0)
        return RXSTEM_OUT_OF_MEMORY;

    result = rxstem_set_value_string(&box->def_val, new_default);
    if (result != RXSTEM_OK) return result;
    header.generation++;
    rxstem_store_header(box, &header);
    return RXSTEM_OK;
}

RX_INLINE int rxstem_size(rxinteger *size, value *stem) {
    rxstem_header header;
    int result = rxstem_load(stem, &header);
    if (result != RXSTEM_OK) return result;
    *size = (rxinteger)header.count;
    return RXSTEM_OK;
}

RX_INLINE int rxstem_key_at(value *out, value *stem, rxinteger one_based) {
    rxstem_header header;
    uint32_t index;
    int result = rxstem_load(stem, &header);
    if (result != RXSTEM_OK) return result;
    if (one_based < 1 || (uint64_t)one_based > header.count)
        return RXSTEM_INVALID_INDEX;

    index = (uint32_t)(one_based - 1);
    return rxstem_copy_out_safe(out, stem, rxvm_attr_at(&stem->u.stem->keys, index));
}

RX_INLINE int rxstem_value_at(value *out, value *stem, rxinteger one_based) {
    rxstem_header header;
    rxstem_entry entry;
    uint32_t index;
    rxvm_stem_box *box;
    const value *source;
    int result = rxstem_load(stem, &header);
    if (result != RXSTEM_OK) return result;
    if (one_based < 1 || (uint64_t)one_based > header.count)
        return RXSTEM_INVALID_INDEX;

    box = stem->u.stem;
    index = (uint32_t)(one_based - 1);
    rxstem_entry_load(box, index, &entry);
    source = &box->def_val;
    if (entry.generation == header.generation)
        source = rxvm_attr_at(&box->values, index);
    return rxstem_copy_out_safe(out, stem, source);
}

#endif
