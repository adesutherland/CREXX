/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * RXBIN 009 ("cReXx009") Universal Compressed Halfword & 8-Byte-Aligned XIP Codec:
 *   - Section 1 (RXM9, Hot XIP): Module directory (88 B rows) + NUL-terminated names
 *   - Section 2 (RXQ9, Hot XIP): uint16_t width-flagged halfword bytecode & native hw_pc
 *   - Section 3 (RXC9, Hot XIP): O(1) pool_first[] + slot_off[] directory + 8B-aligned
 *     NUL-terminated literals, hw_pc PROC_CONST.start, and hw_pc .jtable targets
 *   - Section 4 (RXD9, Cold LZSS): Canonical metadata (hw_pc address) & RXI1 capsules
 *   - Section 5 (RXG9, Hot XIP): 8B-aligned semantic graph facts
 *   - Section 6 (RXI9, Cold LZSS): Semantic graph search/hash indexes
 */

#include "rxbin.h"
#include "rxbin_records_private.h"
#include "rxjtable.h"
#include "rxsha256.h"

#include <limits.h>
#include <stdarg.h>

typedef struct rxbin009_pool_entry {
    size_t offset;
    chameleon_constant *entry;
    uint64_t mapped_hw;
    unsigned char has_mapped_hw;
    const int64_t *jtable_map;
    size_t jtable_map_limit;
} rxbin009_pool_entry;

typedef struct rxbin009_pool {
    unsigned char *data;
    size_t size;
    rxbin009_pool_entry *entries;
    uint32_t entry_count;
    uint32_t entry_capacity;
} rxbin009_pool;

typedef struct rxbin009_module_write {
    module_file *module;
    uint32_t pool_index;
    uint64_t instruction_offset;
    uint64_t instruction_size;
    int64_t *word_to_hw;
    size_t word_count;
    size_t hw_count;
} rxbin009_module_write;

typedef struct rxbin009_section {
    uint32_t kind;
    uint32_t flags;
    uint32_t alignment;
    rxbin_byte_buffer bytes;
    uint64_t file_offset;
    uint64_t expanded_size;
} rxbin009_section;

#define RXBIN009_LZSS_WINDOW 4096u
#define RXBIN009_LZSS_HASH_SIZE 8192u
#define RXBIN009_LZSS_MIN_MATCH 3u
#define RXBIN009_LZSS_MAX_MATCH 18u
#define RXBIN009_LZSS_MAX_CHAIN 64u
#define RXBIN009_LZSS_PREV_SIZE (RXBIN009_LZSS_WINDOW + 1u)

#if defined(CREXX_VM_SINGLE_THREADED)
#define RXBIN_ERROR_THREAD_LOCAL
#elif defined(_MSC_VER)
#define RXBIN_ERROR_THREAD_LOCAL __declspec(thread)
#else
#define RXBIN_ERROR_THREAD_LOCAL __thread
#endif

static RXBIN_ERROR_THREAD_LOCAL char rxbin009_error[512];

static void rxbin009_set_error(const char *format, ...) {
    va_list args;

    va_start(args, format);
    vsnprintf(rxbin009_error, sizeof(rxbin009_error), format, args);
    va_end(args);
}

const char *rxbin_last_error(void) {
    return rxbin009_error[0] ? rxbin009_error : 0;
}

static void rxbin009_clear_error(void) {
    rxbin009_error[0] = 0;
}

static int rxbin009_u16(rxbin_byte_buffer *buffer, uint16_t value) {
    unsigned char bytes[2];

    bytes[0] = (unsigned char)(value & 0xffu);
    bytes[1] = (unsigned char)((value >> 8u) & 0xffu);
    return rxbin_byte_buffer_append_bytes(buffer, bytes, sizeof(bytes));
}

static int rxbin009_u32(rxbin_byte_buffer *buffer, uint32_t value) {
    unsigned char bytes[4];

    bytes[0] = (unsigned char)(value & 0xffu);
    bytes[1] = (unsigned char)((value >> 8u) & 0xffu);
    bytes[2] = (unsigned char)((value >> 16u) & 0xffu);
    bytes[3] = (unsigned char)((value >> 24u) & 0xffu);
    return rxbin_byte_buffer_append_bytes(buffer, bytes, sizeof(bytes));
}

static int rxbin009_u64(rxbin_byte_buffer *buffer, uint64_t value) {
    unsigned char bytes[8];
    unsigned int i;

    for (i = 0u; i < 8u; i++) {
        bytes[i] = (unsigned char)((value >> (i * 8u)) & UINT64_C(0xff));
    }
    return rxbin_byte_buffer_append_bytes(buffer, bytes, sizeof(bytes));
}

static int rxbin009_i32(rxbin_byte_buffer *buffer, int32_t value) {
    return rxbin009_u32(buffer, (uint32_t)value);
}

static int rxbin009_byte(rxbin_byte_buffer *buffer, unsigned char value) {
    return rxbin_byte_buffer_append_bytes(buffer, &value, 1u);
}

static unsigned int rxbin009_lzss_hash(const unsigned char *input) {
    return (unsigned int)(((unsigned int)input[0] * 251u +
                           (unsigned int)input[1] * 11u +
                           (unsigned int)input[2]) & (RXBIN009_LZSS_HASH_SIZE - 1u));
}

static size_t rxbin009_lzss_match_length(const unsigned char *input,
                                         size_t input_size,
                                         size_t left,
                                         size_t right) {
    size_t max_length;
    size_t length;

    max_length = input_size - right;
    if (max_length > RXBIN009_LZSS_MAX_MATCH) max_length = RXBIN009_LZSS_MAX_MATCH;
    length = 0u;
    while (length < max_length && input[left + length] == input[right + length]) length++;
    return length;
}

static void rxbin009_lzss_index_position(const unsigned char *input,
                                         size_t input_size,
                                         size_t position,
                                         size_t *last_positions,
                                         size_t *previous_positions) {
    unsigned int hash;
    size_t slot;

    slot = position % RXBIN009_LZSS_PREV_SIZE;
    if (position + RXBIN009_LZSS_MIN_MATCH > input_size) {
        previous_positions[slot] = SIZE_MAX;
        return;
    }
    hash = rxbin009_lzss_hash(input + position);
    previous_positions[slot] = last_positions[hash];
    last_positions[hash] = position;
}

static int rxbin009_lzss_compress(const unsigned char *input,
                                  size_t input_size,
                                  rxbin_byte_buffer *output) {
    size_t *previous_positions;
    size_t *last_positions;
    size_t position;
    size_t control_index;
    unsigned char control;
    unsigned int control_bit;
    int group_open;
    unsigned int i;

    if (!input_size) return 1;
    /* Keep the hash table off constrained native application stacks. */
    last_positions = (size_t *)malloc(sizeof(size_t) * RXBIN009_LZSS_HASH_SIZE);
    previous_positions = (size_t *)malloc(sizeof(size_t) * RXBIN009_LZSS_PREV_SIZE);
    if (!last_positions || !previous_positions) {
        free(last_positions);
        free(previous_positions);
        return 0;
    }
    for (i = 0u; i < RXBIN009_LZSS_HASH_SIZE; i++) last_positions[i] = SIZE_MAX;
    for (i = 0u; i < RXBIN009_LZSS_PREV_SIZE; i++) previous_positions[i] = SIZE_MAX;
    position = 0u;
    control_index = 0u;
    control = 0u;
    control_bit = 0u;
    group_open = 0;

    while (position < input_size) {
        size_t best_length;
        size_t best_distance;

        best_length = 0u;
        best_distance = 0u;
        if (!group_open) {
            if (!rxbin009_byte(output, 0u)) goto error;
            control_index = output->size - 1u;
            control = 0u;
            control_bit = 0u;
            group_open = 1;
        }
        if (position + RXBIN009_LZSS_MIN_MATCH <= input_size) {
            unsigned int hash;
            size_t candidate;
            unsigned int chain;

            hash = rxbin009_lzss_hash(input + position);
            candidate = last_positions[hash];
            chain = 0u;
            while (candidate != SIZE_MAX && position > candidate &&
                   position - candidate <= RXBIN009_LZSS_WINDOW &&
                   chain < RXBIN009_LZSS_MAX_CHAIN) {
                size_t candidate_length;

                candidate_length = rxbin009_lzss_match_length(input,
                                                               input_size,
                                                               candidate,
                                                               position);
                if (candidate_length >= RXBIN009_LZSS_MIN_MATCH &&
                    candidate_length > best_length) {
                    best_length = candidate_length;
                    best_distance = position - candidate;
                    if (best_length == RXBIN009_LZSS_MAX_MATCH) break;
                }
                candidate = previous_positions[candidate % RXBIN009_LZSS_PREV_SIZE];
                chain++;
            }
        }
        if (best_length >= RXBIN009_LZSS_MIN_MATCH) {
            unsigned char token_a;
            unsigned char token_b;
            size_t offset;

            token_a = (unsigned char)(((best_length - RXBIN009_LZSS_MIN_MATCH) << 4u) |
                                      (((best_distance - 1u) >> 8u) & 0x0fu));
            token_b = (unsigned char)((best_distance - 1u) & 0xffu);
            control |= (unsigned char)(1u << control_bit);
            if (!rxbin009_byte(output, token_a) || !rxbin009_byte(output, token_b)) goto error;
            for (offset = 0u; offset < best_length; offset++) {
                rxbin009_lzss_index_position(input,
                                             input_size,
                                             position + offset,
                                             last_positions,
                                             previous_positions);
            }
            position += best_length;
        } else {
            if (!rxbin009_byte(output, input[position])) goto error;
            rxbin009_lzss_index_position(input,
                                         input_size,
                                         position,
                                         last_positions,
                                         previous_positions);
            position++;
        }
        control_bit++;
        if (control_bit == 8u) {
            output->data[control_index] = control;
            group_open = 0;
        }
    }
    if (group_open) output->data[control_index] = control;
    free(last_positions);
    free(previous_positions);
    return 1;

error:
    free(last_positions);
    free(previous_positions);
    return 0;
}

static int rxbin009_lzss_decompress(const unsigned char *input,
                                    size_t input_size,
                                    unsigned char *output,
                                    size_t output_size) {
    size_t input_position;
    size_t output_position;

    input_position = 0u;
    output_position = 0u;
    while (output_position < output_size) {
        unsigned char control;
        unsigned int bit;

        if (input_position >= input_size) return 0;
        control = input[input_position++];
        for (bit = 0u; bit < 8u && output_position < output_size; bit++) {
            if (control & (unsigned char)(1u << bit)) {
                size_t length;
                size_t distance;
                size_t copied;

                if (input_size - input_position < 2u) return 0;
                length = (size_t)((input[input_position] >> 4u) + RXBIN009_LZSS_MIN_MATCH);
                distance = (size_t)((((size_t)input[input_position] & 0x0fu) << 8u) |
                                    input[input_position + 1u]) + 1u;
                input_position += 2u;
                if (!distance || distance > output_position ||
                    length > output_size - output_position) return 0;
                for (copied = 0u; copied < length; copied++) {
                    output[output_position] = output[output_position - distance];
                    output_position++;
                }
            } else {
                if (input_position >= input_size) return 0;
                output[output_position++] = input[input_position++];
            }
        }
    }
    return input_position == input_size;
}

static int rxbin009_align(rxbin_byte_buffer *buffer, size_t alignment) {
    static const unsigned char zeros[8] = {0};
    size_t padding;

    if (!alignment || (alignment & (alignment - 1u))) return 0;
    padding = (alignment - (buffer->size & (alignment - 1u))) & (alignment - 1u);
    return rxbin_byte_buffer_append_bytes(buffer, zeros, padding);
}

static uint16_t rxbin009_read_u16_at(const unsigned char *data) {
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8u));
}

static uint32_t rxbin009_read_u32_at(const unsigned char *data) {
    return (uint32_t)data[0] |
           ((uint32_t)data[1] << 8u) |
           ((uint32_t)data[2] << 16u) |
           ((uint32_t)data[3] << 24u);
}

static uint64_t rxbin009_read_u64_at(const unsigned char *data) {
    uint64_t value;
    unsigned int i;

    value = 0u;
    for (i = 0u; i < 8u; i++) value |= ((uint64_t)data[i]) << (i * 8u);
    return value;
}

static void rxbin009_write_u32_at(unsigned char *data, uint32_t value) {
    data[0] = (unsigned char)(value & 0xffu);
    data[1] = (unsigned char)((value >> 8u) & 0xffu);
    data[2] = (unsigned char)((value >> 16u) & 0xffu);
    data[3] = (unsigned char)((value >> 24u) & 0xffu);
}

static int rxbin009_is_metadata(enum const_pool_type type) {
    return type >= META_FUNC && type <= META_EXTENDS;
}

static int rxbin009_is_jtable_opcode(int opcode, size_t *jtable_operand_out) {
    switch (opcode) {
        case OP_JUMPS_REG_BINARY:
        case OP_JUMPB_REG_BINARY:
        case OP_JUMPI_REG_BINARY:
        case OP_JUMPR_REG_BINARY:
        case OP_JUMPN_REG_BINARY:
            if (jtable_operand_out) *jtable_operand_out = 1u;
            return 1;
        case OP_JUMPBS_REG_REG_BINARY:
            if (jtable_operand_out) *jtable_operand_out = 2u;
            return 1;
        default:
            return 0;
    }
}

/* Remap valid explicit-LE u32 jump-table targets between word_pc and hw_pc.
 * Malformed headers/bounds or sentinel out-of-bounds targets (such as negative
 * corruption tests produced by mutate_jtable_rxbin) are intentionally left
 * untouched so runtime VM corruption traps continue to see the mutated bytes. */
static void rxbin009_remap_jtable_blob(unsigned char *blob,
                                       size_t blob_len,
                                       const int64_t *pc_map,
                                       size_t map_limit) {
    unsigned char alg;
    uint16_t hdr_sz;
    uint32_t case_cnt;

    if (!blob || !pc_map || blob_len < RX_JTABLE_HEADER_SIZE) return;
    alg = blob[0];
    hdr_sz = rxbin009_read_u16_at(blob + 2u);
    case_cnt = rxbin009_read_u32_at(blob + 8u);

    if (alg == RX_JTABLE_ALG_LINEAR) {
        uint32_t i;
        if (hdr_sz != RX_JTABLE_HEADER_SIZE ||
            (uint64_t)hdr_sz + (uint64_t)case_cnt * RX_JTABLE_LINEAR_ENTRY_SIZE > blob_len) {
            return;
        }
        for (i = 0u; i < case_cnt; i++) {
            size_t eo = (size_t)hdr_sz + (size_t)i * RX_JTABLE_LINEAR_ENTRY_SIZE;
            uint32_t tgt = rxbin009_read_u32_at(blob + eo + 8u);
            if ((size_t)tgt <= map_limit && pc_map[tgt] >= 0 &&
                (uint64_t)pc_map[tgt] <= UINT32_MAX) {
                rxbin009_write_u32_at(blob + eo + 8u, (uint32_t)pc_map[tgt]);
            }
        }
        return;
    }

    if (alg == RX_JTABLE_ALG_OPENHASH) {
        uint32_t slot_cnt;
        uint32_t i;
        if (hdr_sz != RX_JTABLE_OPEN_HEADER_SIZE || blob_len < 16u) return;
        slot_cnt = rxbin009_read_u32_at(blob + 12u);
        if (slot_cnt == 0u || (slot_cnt & (slot_cnt - 1u)) != 0u ||
            (uint64_t)hdr_sz + (uint64_t)slot_cnt * RX_JTABLE_OPEN_SLOT_SIZE > blob_len) {
            return;
        }
        for (i = 0u; i < slot_cnt; i++) {
            size_t so = (size_t)hdr_sz + (size_t)i * RX_JTABLE_OPEN_SLOT_SIZE;
            uint32_t koff = rxbin009_read_u32_at(blob + so + 4u);
            if (koff != RX_JTABLE_OPEN_EMPTY) {
                uint32_t tgt = rxbin009_read_u32_at(blob + so + 12u);
                if ((size_t)tgt <= map_limit && pc_map[tgt] >= 0 &&
                    (uint64_t)pc_map[tgt] <= UINT32_MAX) {
                    rxbin009_write_u32_at(blob + so + 12u, (uint32_t)pc_map[tgt]);
                }
            }
        }
        return;
    }

    if (alg == RX_JTABLE_ALG_ACPH) {
        uint32_t root_off;
        uint32_t *stack = 0;
        unsigned char *visited = 0;
        size_t stack_len = 0u;
        size_t stack_cap = 0u;
        size_t bitmap_bytes;

        if (hdr_sz != RX_JTABLE_ACPH_HEADER_SIZE || blob_len < 16u) return;
        root_off = rxbin009_read_u32_at(blob + 12u);
        if ((uint64_t)root_off + RX_JTABLE_ACPH_NODE_SIZE > blob_len) return;
        bitmap_bytes = (blob_len + 7u) / 8u;
        visited = (unsigned char *)calloc(1u, bitmap_bytes ? bitmap_bytes : 1u);
        stack_cap = 32u;
        stack = (uint32_t *)malloc(stack_cap * sizeof(*stack));
        if (!visited || !stack) {
            free(visited);
            free(stack);
            return;
        }
        visited[root_off >> 3u] |= (unsigned char)(1u << (root_off & 7u));
        stack[stack_len++] = root_off;

        while (stack_len > 0u) {
            uint32_t noff = stack[--stack_len];
            uint16_t scnt;
            uint16_t s;

            if ((uint64_t)noff + RX_JTABLE_ACPH_NODE_SIZE > blob_len) continue;
            scnt = rxbin009_read_u16_at(blob + noff + 4u);
            if (scnt == 0u || scnt > RX_JTABLE_ACPH_SYMBOL_COUNT ||
                (uint64_t)noff + RX_JTABLE_ACPH_NODE_SIZE + (uint64_t)scnt * 8u > blob_len) {
                continue;
            }
            for (s = 0u; s < scnt; s++) {
                size_t soff = (size_t)noff + RX_JTABLE_ACPH_NODE_SIZE + (size_t)s * 8u;
                unsigned char skind = blob[soff + 2u];
                uint32_t voff = rxbin009_read_u32_at(blob + soff + 4u);
                if (skind == 1u) { /* LEAF */
                    if ((uint64_t)voff + 12u <= blob_len &&
                        !(visited[voff >> 3u] & (unsigned char)(1u << (voff & 7u)))) {
                        uint32_t tgt = rxbin009_read_u32_at(blob + voff + 8u);
                        visited[voff >> 3u] |= (unsigned char)(1u << (voff & 7u));
                        if ((size_t)tgt <= map_limit && pc_map[tgt] >= 0 &&
                            (uint64_t)pc_map[tgt] <= UINT32_MAX) {
                            rxbin009_write_u32_at(blob + voff + 8u, (uint32_t)pc_map[tgt]);
                        }
                    }
                } else if (skind == 2u) { /* CHILD */
                    if ((uint64_t)voff + RX_JTABLE_ACPH_NODE_SIZE <= blob_len &&
                        !(visited[voff >> 3u] & (unsigned char)(1u << (voff & 7u)))) {
                        if (stack_len == stack_cap) {
                            size_t ncap = stack_cap * 2u;
                            uint32_t * grown = (uint32_t *)realloc(stack, ncap * sizeof(*grown));
                            if (!grown) break;
                            stack = grown;
                            stack_cap = ncap;
                        }
                        visited[voff >> 3u] |= (unsigned char)(1u << (voff & 7u));
                        stack[stack_len++] = voff;
                    }
                }
            }
        }
        free(visited);
        free(stack);
    }
}

static size_t rxbin009_bounded_strlen(const char *text, size_t available) {
    const void *end;

    if (!text) return SIZE_MAX;
    end = memchr(text, 0, available);
    return end ? (size_t)((const char *)end - text) : SIZE_MAX;
}

static void rxbin009_free_pools(rxbin009_pool *pools, uint32_t pool_count) {
    uint32_t i;

    if (!pools) return;
    for (i = 0u; i < pool_count; i++) free(pools[i].entries);
    free(pools);
}

static int rxbin009_pool_add_entry(rxbin009_pool *pool,
                                   size_t offset,
                                   chameleon_constant *entry) {
    rxbin009_pool_entry *entries;
    uint32_t capacity;

    if (pool->entry_count == pool->entry_capacity) {
        capacity = pool->entry_capacity ? pool->entry_capacity * 2u : 32u;
        if (capacity < pool->entry_count ||
            (size_t)capacity > SIZE_MAX / sizeof(*entries)) return 0;
        entries = (rxbin009_pool_entry *)realloc(pool->entries,
                                                 (size_t)capacity * sizeof(*entries));
        if (!entries) return 0;
        pool->entries = entries;
        pool->entry_capacity = capacity;
    }
    memset(&pool->entries[pool->entry_count], 0, sizeof(pool->entries[0]));
    pool->entries[pool->entry_count].offset = offset;
    pool->entries[pool->entry_count].entry = entry;
    pool->entry_count++;
    return 1;
}

static int rxbin009_scan_pool(rxbin009_pool *pool, const char *context) {
    size_t offset;

    offset = 0u;
    if (!pool->size) return 1;
    if (!pool->data) {
        rxbin009_set_error("RXBIN 009 %s has a null constant pool", context);
        return 0;
    }
    while (offset < pool->size) {
        chameleon_constant *entry;
        size_t minimum;

        if (pool->size - offset < sizeof(chameleon_constant)) {
            rxbin009_set_error("RXBIN 009 %s constant pool is truncated at offset %lu",
                               context, (unsigned long)offset);
            return 0;
        }
        entry = (chameleon_constant *)(pool->data + offset);
        minimum = sizeof(chameleon_constant);
        if (entry->type < STRING_CONST || entry->type > META_EXTENDS ||
            entry->size_in_pool < minimum || (entry->size_in_pool & 7u) ||
            entry->size_in_pool > pool->size - offset) {
            rxbin009_set_error("RXBIN 009 %s has an invalid constant entry at offset %lu",
                               context, (unsigned long)offset);
            return 0;
        }
        if (pool->entry_count == UINT32_MAX ||
            !rxbin009_pool_add_entry(pool, offset, entry)) {
            rxbin009_set_error("RXBIN 009 cannot index the %s constant pool", context);
            return 0;
        }
        offset += entry->size_in_pool;
    }
    return offset == pool->size;
}

static int rxbin009_pool_find_id(const rxbin009_pool *pool,
                                 size_t offset,
                                 uint32_t *id) {
    uint32_t left;
    uint32_t right;

    if (!id) return 0;
    if (offset == SIZE_MAX) {
        *id = RXBIN009_NONE;
        return 1;
    }
    left = 0u;
    right = pool ? pool->entry_count : 0u;
    while (left < right) {
        uint32_t mid;
        mid = left + ((right - left) >> 1u);
        if (pool->entries[mid].offset < offset) left = mid + 1u;
        else right = mid;
    }
    if (pool && left < pool->entry_count && pool->entries[left].offset == offset) {
        *id = left;
        return 1;
    }
    return 0;
}

static int rxbin009_pool_find_int_id(const rxbin009_pool *pool,
                                     int offset,
                                     uint32_t *id) {
    if (offset == -1) {
        *id = RXBIN009_NONE;
        return 1;
    }
    return offset >= 0 && rxbin009_pool_find_id(pool, (size_t)offset, id);
}

typedef struct rxbin009_task_binding_patch {
    string_constant *constant;
    unsigned char binding[RX_GRAPH_TASK_BINDING_SIZE];
} rxbin009_task_binding_patch;

static int rxbin009_record_task_binding_patch(
        rxbin009_task_binding_patch **patches,
        size_t *patch_count,
        size_t *patch_capacity,
        string_constant *binding,
        const unsigned char expected[RX_GRAPH_TASK_BINDING_SIZE]) {
    size_t prior;

    for (prior = 0u; prior < *patch_count; prior++) {
        if ((*patches)[prior].constant == binding) break;
    }
    if (prior < *patch_count) {
        if (memcmp((*patches)[prior].binding, expected,
                   RX_GRAPH_TASK_BINDING_SIZE) != 0) {
            rxbin009_set_error(
                    "RXBIN 009 task relocations alias incompatible targets");
            return 0;
        }
        return 1;
    }
    if (*patch_count == *patch_capacity) {
        rxbin009_task_binding_patch *grown;
        size_t capacity;

        capacity = *patch_capacity ? *patch_capacity * 2u : 8u;
        if (capacity < *patch_count ||
            capacity > SIZE_MAX / sizeof(*grown)) {
            rxbin009_set_error(
                    "RXBIN 009 cannot record task-target relocations");
            return 0;
        }
        grown = (rxbin009_task_binding_patch *)realloc(
                *patches, capacity * sizeof(*grown));
        if (!grown) {
            rxbin009_set_error(
                    "RXBIN 009 cannot allocate task-target relocations");
            return 0;
        }
        *patches = grown;
        *patch_capacity = capacity;
    }
    (*patches)[*patch_count].constant = binding;
    memcpy((*patches)[*patch_count].binding, expected,
           RX_GRAPH_TASK_BINDING_SIZE);
    (*patch_count)++;
    return 1;
}

static int rxbin009_materialize_task_bindings(rxbin009_pool *pools,
                                              uint32_t pool_count,
                                              const RxGraph *graph) {
    rxbin009_task_binding_patch *patches;
    size_t patch_count;
    size_t patch_capacity;
    size_t patch;
    uint32_t pool_index;

    patches = 0;
    patch_count = 0u;
    patch_capacity = 0u;
    for (pool_index = 0u; pool_index < pool_count; pool_index++) {
        rxbin009_pool *pool;
        uint32_t record;

        pool = &pools[pool_index];
        for (record = 0u; record < pool->entry_count; record++) {
            meta_task_target_constant *target;
            string_constant *symbol;
            string_constant *binding;
            unsigned char expected[RX_GRAPH_TASK_BINDING_SIZE];
            uint32_t symbol_id;
            uint32_t binding_id;
            size_t symbol_available;
            size_t binding_available;
            unsigned char placeholder[RX_GRAPH_TASK_BINDING_SIZE];
            uint32_t candidate_pool_index;

            if (pool->entries[record].entry->type != META_TASK_TARGET) continue;
            target = (meta_task_target_constant *)pool->entries[record].entry;
            if (target->base.base.size_in_pool < sizeof(*target) ||
                target->kind < 1u || target->kind > 3u ||
                !rxbin009_pool_find_id(pool, target->symbol, &symbol_id) ||
                !rxbin009_pool_find_id(pool, target->binding, &binding_id)) {
                rxbin009_set_error("RXBIN 009 has an invalid task-target relocation in pool %u record %u",
                                   pool_index, record);
                free(patches);
                return 0;
            }
            symbol = (string_constant *)pool->entries[symbol_id].entry;
            binding = (string_constant *)pool->entries[binding_id].entry;
            symbol_available = symbol->base.size_in_pool - offsetof(string_constant, string);
            binding_available = binding->base.size_in_pool - offsetof(string_constant, string);
            if (symbol->base.type != STRING_CONST ||
                binding->base.type != BINARY_CONST ||
                symbol->string_len >= symbol_available ||
                symbol->string[symbol->string_len] != 0 ||
                binding->string_len != RX_GRAPH_TASK_BINDING_SIZE ||
                binding_available < RX_GRAPH_TASK_BINDING_SIZE ||
                !rx_graph_task_binding(graph,
                                       symbol->string,
                                       target->kind,
                                       expected)) {
                rxbin009_set_error("RXBIN 009 cannot resolve task target in pool %u record %u",
                                   pool_index, record);
                free(patches);
                return 0;
            }
            if (!rxbin009_record_task_binding_patch(
                    &patches, &patch_count, &patch_capacity,
                    binding, expected)) {
                free(patches);
                return 0;
            }

            rx_graph_task_placeholder(symbol->string, placeholder);
            for (candidate_pool_index = 0u;
                 candidate_pool_index < pool_count;
                 candidate_pool_index++) {
                rxbin009_pool *candidate_pool = &pools[candidate_pool_index];
                uint32_t candidate_record;

                for (candidate_record = 0u;
                     candidate_record < candidate_pool->entry_count;
                     candidate_record++) {
                    chameleon_constant *candidate_entry =
                            candidate_pool->entries[candidate_record].entry;
                    string_constant *candidate;
                    size_t candidate_available;

                    if (candidate_entry->type != BINARY_CONST) continue;
                    candidate = (string_constant *)candidate_entry;
                    candidate_available = candidate->base.size_in_pool -
                                          offsetof(string_constant, string);
                    if (candidate->string_len != RX_GRAPH_TASK_BINDING_SIZE ||
                        candidate_available < RX_GRAPH_TASK_BINDING_SIZE ||
                        memcmp(candidate->string, placeholder,
                               RX_GRAPH_TASK_BINDING_SIZE) != 0) continue;
                    if (!rxbin009_record_task_binding_patch(
                            &patches, &patch_count, &patch_capacity,
                            candidate, expected)) {
                        free(patches);
                        return 0;
                    }
                }
            }
        }
    }
    for (patch = 0u; patch < patch_count; patch++) {
        memcpy(patches[patch].constant->string,
               patches[patch].binding,
               RX_GRAPH_TASK_BINDING_SIZE);
    }
    free(patches);
    return 1;
}

static int rxbin009_put_u32(rxbin_byte_buffer *buffer, size_t offset, uint32_t value) {
    if (!buffer || offset > buffer->size || buffer->size - offset < 4u) return 0;
    buffer->data[offset] = (unsigned char)(value & 0xffu);
    buffer->data[offset + 1u] = (unsigned char)((value >> 8u) & 0xffu);
    buffer->data[offset + 2u] = (unsigned char)((value >> 16u) & 0xffu);
    buffer->data[offset + 3u] = (unsigned char)((value >> 24u) & 0xffu);
    return 1;
}

static int rxbin009_put_u64(rxbin_byte_buffer *buffer, size_t offset, uint64_t value) {
    unsigned int i;
    if (!buffer || offset > buffer->size || buffer->size - offset < 8u) return 0;
    for (i = 0u; i < 8u; i++) {
        buffer->data[offset + i] =
            (unsigned char)((value >> (i * 8u)) & UINT64_C(0xff));
    }
    return 1;
}

static int rxbin009_payload_string(rxbin_byte_buffer *payload,
                                   const rxbin009_pool_entry *indexed,
                                   int append_nul) {
    const string_constant *entry = (const string_constant *)indexed->entry;
    size_t header_size;
    size_t available;

    header_size = offsetof(string_constant, string);
    if (entry->base.size_in_pool < header_size + 1u) return 0;
    available = entry->base.size_in_pool - header_size;
    if (entry->string_len > available ||
        (entry->string_len < available && entry->string[entry->string_len] != 0)) return 0;
    if (!rxbin009_u64(payload, (uint64_t)entry->string_len)) return 0;
#ifndef NUTF8
    if (!rxbin009_u64(payload, (uint64_t)entry->string_chars)) return 0;
#else
    if (!rxbin009_u64(payload, (uint64_t)entry->string_len)) return 0;
#endif
    if (!rxbin_byte_buffer_append_bytes(payload,
                                        (const unsigned char *)entry->string,
                                        entry->string_len)) return 0;
    if (!append_nul && indexed->jtable_map && payload->size >= 16u + RX_JTABLE_HEADER_SIZE) {
        rxbin009_remap_jtable_blob(payload->data + 16u,
                                   entry->string_len,
                                   indexed->jtable_map,
                                   indexed->jtable_map_limit);
    }
    if (append_nul && !rxbin009_byte(payload, 0u)) return 0;
    return 1;
}

static int rxbin009_payload_named_nul(rxbin_byte_buffer *payload,
                                      const char *name,
                                      size_t available) {
    size_t length;

    length = rxbin009_bounded_strlen(name, available);
    if (length == SIZE_MAX || length > UINT32_MAX) return 0;
    return rxbin009_u32(payload, (uint32_t)length) &&
           rxbin_byte_buffer_append_bytes(payload,
                                          (const unsigned char *)name,
                                          length) &&
           rxbin009_byte(payload, 0u);
}

static int rxbin009_payload_meta_base(rxbin_byte_buffer *payload,
                                      const rxbin009_pool *pool,
                                      const rxbin009_pool_entry *indexed) {
    const meta_entry *entry = (const meta_entry *)indexed->entry;
    uint32_t previous;
    uint32_t next;
    uint64_t wire_address;

    if (entry->address == SIZE_MAX) {
        wire_address = UINT64_MAX;
    } else if (indexed->has_mapped_hw) {
        wire_address = indexed->mapped_hw;
    } else {
        wire_address = (uint64_t)entry->address;
    }
    return rxbin009_pool_find_int_id(pool, entry->prev, &previous) &&
           rxbin009_pool_find_int_id(pool, entry->next, &next) &&
           rxbin009_u32(payload, previous) &&
           rxbin009_u32(payload, next) &&
           rxbin009_u64(payload, wire_address);
}

static int rxbin009_payload_ref(rxbin_byte_buffer *payload,
                                const rxbin009_pool *pool,
                                size_t offset) {
    uint32_t id;

    return rxbin009_pool_find_id(pool, offset, &id) && rxbin009_u32(payload, id);
}

static int rxbin009_encode_entry_payload(const rxbin009_pool *pool,
                                         const rxbin009_pool_entry *indexed,
                                         rxbin_byte_buffer *payload) {
    chameleon_constant *base;

    base = indexed->entry;
    switch (base->type) {
        case STRING_CONST:
        case DECIMAL_CONST:
            return rxbin009_payload_string(payload, indexed, 1);
        case BINARY_CONST:
            return rxbin009_payload_string(payload, indexed, 0);
        case FLOAT_CONST: {
            uint64_t bits;
            memcpy(&bits, &((const float_constant *)base)->double_value, sizeof(bits));
            return rxbin009_u64(payload, bits);
        }
        case PROC_CONST: {
            const proc_constant *entry = (const proc_constant *)base;
            uint32_t next;
            uint32_t exposed;
            uint64_t wire_start;
            size_t header_size = offsetof(proc_constant, name);
            if (base->size_in_pool < header_size + 1u ||
                !rxbin009_pool_find_int_id(pool, entry->next, &next) ||
                !rxbin009_pool_find_id(pool, entry->exposed, &exposed)) return 0;
            if (entry->start == SIZE_MAX || entry->locals < 0) {
                wire_start = UINT64_MAX;
            } else if (indexed->has_mapped_hw) {
                wire_start = indexed->mapped_hw;
            } else {
                wire_start = (uint64_t)entry->start;
            }
            return rxbin009_u32(payload, next) &&
                   rxbin009_i32(payload, entry->locals) &&
                   rxbin009_u64(payload, wire_start) &&
                   rxbin009_u32(payload, exposed) &&
                   rxbin009_payload_named_nul(payload,
                                              entry->name,
                                              base->size_in_pool - header_size);
        }
        case EXPOSE_REG_CONST: {
            const expose_reg_constant *entry = (const expose_reg_constant *)base;
            uint32_t next;
            size_t header_size = offsetof(expose_reg_constant, index);
            if (base->size_in_pool < header_size + 1u ||
                !rxbin009_pool_find_int_id(pool, entry->next, &next)) return 0;
            return rxbin009_u32(payload, next) &&
                   rxbin009_i32(payload, entry->global_reg) &&
                   rxbin009_payload_named_nul(payload,
                                              entry->index,
                                              base->size_in_pool - header_size);
        }
        case EXPOSE_PROC_CONST: {
            const expose_proc_constant *entry = (const expose_proc_constant *)base;
            uint32_t next;
            uint32_t procedure;
            size_t header_size = offsetof(expose_proc_constant, index);
            if (base->size_in_pool < header_size + 1u ||
                !rxbin009_pool_find_int_id(pool, entry->next, &next) ||
                !rxbin009_pool_find_id(pool, entry->procedure, &procedure)) return 0;
            return rxbin009_u32(payload, next) &&
                   rxbin009_u32(payload, procedure) &&
                   rxbin009_u32(payload, entry->imported ? 1u : 0u) &&
                   rxbin009_payload_named_nul(payload,
                                              entry->index,
                                              base->size_in_pool - header_size);
        }
        default:
            break;
    }

    if (!rxbin009_is_metadata(base->type) ||
        !rxbin009_payload_meta_base(payload, pool, indexed)) return 0;
    switch (base->type) {
        case META_FUNC: {
            const meta_func_constant *entry = (const meta_func_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->option) &&
                   rxbin009_payload_ref(payload, pool, entry->type) &&
                   rxbin009_payload_ref(payload, pool, entry->func) &&
                   rxbin009_payload_ref(payload, pool, entry->args);
        }
        case META_REG: {
            const meta_reg_constant *entry = (const meta_reg_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->option) &&
                   rxbin009_payload_ref(payload, pool, entry->type) &&
                   rxbin009_u64(payload, (uint64_t)entry->reg);
        }
        case META_CONST: {
            const meta_const_constant *entry = (const meta_const_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->option) &&
                   rxbin009_payload_ref(payload, pool, entry->type) &&
                   rxbin009_payload_ref(payload, pool, entry->constant);
        }
        case META_CLEAR:
            return rxbin009_payload_ref(payload,
                                        pool,
                                        ((const meta_clear_constant *)base)->symbol);
        case META_CLASS: {
            const meta_class_constant *entry = (const meta_class_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->option) &&
                   rxbin009_payload_ref(payload, pool, entry->type);
        }
        case META_ATTR: {
            const meta_attr_constant *entry = (const meta_attr_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->option) &&
                   rxbin009_payload_ref(payload, pool, entry->type) &&
                   rxbin009_u64(payload, (uint64_t)entry->reg);
        }
        case META_INTERFACE: {
            const meta_interface_constant *entry = (const meta_interface_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->option) &&
                   rxbin009_payload_ref(payload, pool, entry->type);
        }
        case META_IMPLEMENTS: {
            const meta_implements_constant *entry = (const meta_implements_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->interface_symbol);
        }
        case META_MEMBER: {
            const meta_member_constant *entry = (const meta_member_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->owner) &&
                   rxbin009_payload_ref(payload, pool, entry->kind) &&
                   rxbin009_payload_ref(payload, pool, entry->member) &&
                   rxbin009_payload_ref(payload, pool, entry->type) &&
                   rxbin009_payload_ref(payload, pool, entry->args);
        }
        case META_INLINE: {
            const meta_inline_constant *entry = (const meta_inline_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->payload);
        }
        case META_TASK_TARGET: {
            const meta_task_target_constant *entry =
                (const meta_task_target_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->binding) &&
                   rxbin009_u32(payload, entry->kind);
        }
        case META_PROVIDER: {
            const meta_provider_constant *entry =
                (const meta_provider_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->provider) &&
                   rxbin009_u32(payload, entry->flags);
        }
        case META_INITIALIZER: {
            const meta_initializer_constant *entry =
                (const meta_initializer_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->function);
        }
        case META_AUTOLOAD: {
            const meta_autoload_constant *entry =
                (const meta_autoload_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->artifact);
        }
        case META_EXTENDS: {
            const meta_extends_constant *entry =
                (const meta_extends_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->parent_symbol);
        }
        case META_SOURCE_STEP: {
            const meta_source_step_constant *entry = (const meta_source_step_constant *)base;
            return rxbin009_payload_ref(payload, pool, entry->file) &&
                   rxbin009_payload_ref(payload, pool, entry->source_line) &&
                   rxbin009_u32(payload, entry->step_id) &&
                   rxbin009_u32(payload, entry->clause_id) &&
                   rxbin009_u32(payload, entry->line) &&
                   rxbin009_u32(payload, entry->active_start_column) &&
                   rxbin009_u32(payload, entry->active_end_column) &&
                   rxbin009_u32(payload, entry->flags);
        }
        case META_TRACE_EVENT: {
            const meta_trace_event_constant *entry = (const meta_trace_event_constant *)base;
            uint32_t value_constant_id;
            uint64_t value_ref;
            if (entry->value_source == RXBIN_TRACE_VALUE_CONSTANT &&
                entry->value_ref != RXBIN_TRACE_REF_NONE) {
                if (!rxbin009_pool_find_id(pool,
                                           entry->value_ref,
                                           &value_constant_id)) return 0;
                value_ref = value_constant_id;
            } else {
                value_ref = entry->value_ref == RXBIN_TRACE_REF_NONE
                    ? UINT64_MAX : (uint64_t)entry->value_ref;
            }
            return rxbin009_u32(payload,
                                (uint32_t)entry->kind |
                                ((uint32_t)entry->value_source << 8u) |
                                ((uint32_t)entry->value_type << 16u) |
                                ((uint32_t)entry->register_type << 24u)) &&
                   rxbin009_u32(payload, entry->mode_mask) &&
                   rxbin009_u32(payload, entry->flags) &&
                   rxbin009_u64(payload, value_ref) &&
                   rxbin009_payload_ref(payload, pool, entry->symbol) &&
                   rxbin009_payload_ref(payload, pool, entry->resolved_name) &&
                   rxbin009_u32(payload, entry->source_step_id) &&
                   rxbin009_u32(payload, entry->clause_id);
        }
        default:
            return 0;
    }
}

static int rxbin009_encode_pool_sections(const rxbin009_pool *pools,
                                         uint32_t pool_count,
                                         rxbin_byte_buffer *constants,
                                         rxbin_byte_buffer *metadata) {
    uint64_t constant_count = 0u;
    uint64_t metadata_count = 0u;
    uint64_t total_slots = 0u;
    uint32_t pool_index;
    size_t slot_off_base;
    uint32_t *pool_first = 0;

    pool_first = (uint32_t *)calloc((size_t)pool_count + 1u, sizeof(*pool_first));
    if (!pool_first) return 0;
    for (pool_index = 0u; pool_index < pool_count; pool_index++) {
        uint32_t id;
        pool_first[pool_index] = (uint32_t)total_slots;
        if (pools[pool_index].entry_count > UINT32_MAX - total_slots) {
            free(pool_first);
            return 0;
        }
        total_slots += pools[pool_index].entry_count;
        for (id = 0u; id < pools[pool_index].entry_count; id++) {
            if (rxbin009_is_metadata(pools[pool_index].entries[id].entry->type)) metadata_count++;
            else constant_count++;
        }
    }
    pool_first[pool_count] = (uint32_t)total_slots;
    if (constant_count > UINT32_MAX || metadata_count > UINT32_MAX) {
        free(pool_first);
        return 0;
    }
    if (!rxbin_byte_buffer_append_bytes(constants, (const unsigned char *)"RXC9", 4u) ||
        !rxbin009_u32(constants, 1u) ||
        !rxbin009_u32(constants, pool_count) ||
        !rxbin009_u32(constants, (uint32_t)constant_count) ||
        !rxbin_byte_buffer_append_bytes(metadata, (const unsigned char *)"RXD9", 4u) ||
        !rxbin009_u32(metadata, 1u) ||
        !rxbin009_u32(metadata, pool_count) ||
        !rxbin009_u32(metadata, (uint32_t)metadata_count)) {
        free(pool_first);
        return 0;
    }

    /* Emit O(1) XIP Slot Directory in RXC9: pool_first[pool_count + 1] + slot_off[total_slots] */
    for (pool_index = 0u; pool_index <= pool_count; pool_index++) {
        if (!rxbin009_u32(constants, pool_first[pool_index])) {
            free(pool_first);
            return 0;
        }
    }
    slot_off_base = constants->size;
    {
        uint64_t s;
        for (s = 0u; s < total_slots; s++) {
            if (!rxbin009_u32(constants, 0u)) {
                free(pool_first);
                return 0;
            }
        }
    }
    if (!rxbin009_align(constants, 8u)) {
        free(pool_first);
        return 0;
    }

    for (pool_index = 0u; pool_index < pool_count; pool_index++) {
        uint32_t id;
        for (id = 0u; id < pools[pool_index].entry_count; id++) {
            const rxbin009_pool_entry *entry;
            rxbin_byte_buffer payload;
            rxbin_byte_buffer *section;
            int is_meta;

            entry = &pools[pool_index].entries[id];
            is_meta = rxbin009_is_metadata(entry->entry->type);
            section = is_meta ? metadata : constants;
            if (!is_meta) {
                if (section->size > UINT32_MAX ||
                    !rxbin009_put_u32(constants,
                                      slot_off_base + (size_t)(pool_first[pool_index] + id) * 4u,
                                      (uint32_t)section->size)) {
                    free(pool_first);
                    return 0;
                }
            }
            rxbin_byte_buffer_init(&payload);
            if (!rxbin009_encode_entry_payload(&pools[pool_index], entry, &payload) ||
                !rxbin009_u32(section, pool_index) ||
                !rxbin009_u32(section, id) ||
                !rxbin009_u32(section, (uint32_t)entry->entry->type) ||
                !rxbin009_u32(section, 0u) ||
                !rxbin009_u64(section, (uint64_t)payload.size) ||
                !rxbin_byte_buffer_append_bytes(section, payload.data, payload.size) ||
                !rxbin009_align(section, 8u)) {
                rxbin_byte_buffer_free(&payload);
                free(pool_first);
                rxbin009_set_error("RXBIN 009 cannot encode pool %u record %u (kind %u, native offset %lu)",
                                   pool_index,
                                   id,
                                   (unsigned int)entry->entry->type,
                                   (unsigned long)entry->offset);
                return 0;
            }
            rxbin_byte_buffer_free(&payload);
        }
    }
    free(pool_first);
    return 1;
}

static int rxbin009_pool_operand_type(OperandType type) {
    return type == OP_FUNC || type == OP_FLOAT || type == OP_STRING ||
           type == OP_DECIMAL || type == OP_BINARY;
}

static int rxbin009_retired_opcode(int opcode) {
    (void)opcode;
    return 0;
}

static unsigned int rxbin009_width_i64(rxinteger v) {
    if (v >= -32768 && v <= 32767) return 0u;
    if (v >= -INT64_C(2147483648) && v <= INT64_C(2147483647)) return 1u;
    return 2u;
}

static unsigned int rxbin009_width_u32(uint32_t v) {
    return (v <= 65535u) ? 0u : 1u;
}

static unsigned int rxbin009_wc_halfwords(unsigned int wc) {
    if (wc == 0u) return 1u;
    if (wc == 1u) return 2u;
    return 4u;
}

static int rxbin009_emit_operand_hw(rxbin_byte_buffer *out,
                                    unsigned int wc,
                                    int is_signed,
                                    rxinteger sval,
                                    uint32_t uval) {
    if (wc == 0u) {
        uint16_t hw = is_signed ? (uint16_t)(int16_t)sval : (uint16_t)uval;
        return rxbin009_u16(out, hw);
    }
    if (wc == 1u) {
        uint32_t w = is_signed ? (uint32_t)(int32_t)sval : uval;
        return rxbin009_u16(out, (uint16_t)(w & 0xffffu)) &&
               rxbin009_u16(out, (uint16_t)((w >> 16u) & 0xffffu));
    }
    {
        uint64_t q = (uint64_t)(int64_t)sval;
        return rxbin009_u16(out, (uint16_t)(q & 0xffffu)) &&
               rxbin009_u16(out, (uint16_t)((q >> 16u) & 0xffffu)) &&
               rxbin009_u16(out, (uint16_t)((q >> 32u) & 0xffffu)) &&
               rxbin009_u16(out, (uint16_t)((q >> 48u) & 0xffffu));
    }
}

static int rxbin009_resolve_write_operand(const module_file *module,
                                          const rxbin009_pool *pool,
                                          const RxGraph *graph,
                                          int opcode,
                                          OpFormat format,
                                          size_t operand_index,
                                          const bin_code *operand,
                                          int *is_label_out,
                                          int *is_signed_out,
                                          rxinteger *sval_out,
                                          uint32_t *uval_out) {
    OperandType otype = rxop_format_operand_type(format, operand_index);
    RxGraphOperandKind graph_kind = rx_graph_operand_kind(opcode, (unsigned int)operand_index);

    *is_label_out = 0;
    *is_signed_out = 0;
    *sval_out = 0;
    *uval_out = 0u;

    if (graph_kind != RX_GRAPH_OPERAND_NONE) {
        uint32_t graph_id;
        const char *text;
        uint32_t constant_id;
        char *graph_error;

        if (!graph || otype != OP_STRING) {
            rxbin009_set_error("RXBIN 009 graph operand %d:%zu has no semantic graph",
                               opcode, operand_index);
            return 0;
        }
        if (module->graph_operands) {
            char *graph_text;
            if (operand->index > UINT32_MAX) {
                rxbin009_set_error("RXBIN 009 graph operand %d:%zu is out of range",
                                   opcode, operand_index);
                return 0;
            }
            graph_id = (uint32_t)operand->index;
            graph_text = rx_graph_operand_text(graph,
                                               opcode,
                                               (unsigned int)operand_index,
                                               graph_id);
            if (!graph_text) {
                rxbin009_set_error("RXBIN 009 graph operand %d:%zu has invalid ID %u",
                                   opcode, operand_index, graph_id);
                return 0;
            }
            free(graph_text);
            *uval_out = graph_id;
            return 1;
        }
        if (!rxbin009_pool_find_id(pool, operand->index, &constant_id) ||
            constant_id >= pool->entry_count ||
            pool->entries[constant_id].entry->type != STRING_CONST) {
            rxbin009_set_error("RXBIN 009 graph operand %d:%zu is not a string constant",
                               opcode, operand_index);
            return 0;
        }
        text = ((const string_constant *)pool->entries[constant_id].entry)->string;
        graph_error = 0;
        if (!rx_graph_resolve_operand(graph,
                                      opcode,
                                      (unsigned int)operand_index,
                                      text,
                                      &graph_id,
                                      &graph_error)) {
            rxbin009_set_error("RXBIN 009 cannot resolve graph operand %d:%zu: %s",
                               opcode,
                               operand_index,
                               graph_error ? graph_error : "unknown graph error");
            free(graph_error);
            return 0;
        }
        free(graph_error);
        *uval_out = graph_id;
        return 1;
    }

    if (rxbin009_pool_operand_type(otype)) {
        uint32_t constant_id;
        if (!rxbin009_pool_find_id(pool, operand->index, &constant_id)) {
            rxbin009_set_error("RXBIN 009 instruction has an invalid constant offset");
            return 0;
        }
        *uval_out = constant_id;
        return 1;
    }

    if (otype == OP_INT) {
        *is_signed_out = 1;
        *sval_out = operand->iconst;
        return 1;
    }

    if (otype == OP_CHAR) {
        *uval_out = (uint32_t)(unsigned char)operand->cconst;
        return 1;
    }

    if (otype == OP_ID) {
        if (operand->index >= module->header.instruction_size) {
            rxbin009_set_error("RXBIN 009 branch target %lu is out of bounds",
                               (unsigned long)operand->index);
            return 0;
        }
        *is_label_out = 1;
        *uval_out = (uint32_t)operand->index;
        return 1;
    }

    if (operand->index > UINT32_MAX) {
        rxbin009_set_error("RXBIN 009 unsigned operand %lu exceeds 32-bit range",
                           (unsigned long)operand->index);
        return 0;
    }
    *uval_out = (uint32_t)operand->index;
    return 1;
}

static int rxbin009_encode_instructions(rxbin009_module_write *mod_write,
                                        rxbin009_pool *pool,
                                        const RxGraph *graph,
                                        rxbin_byte_buffer *output) {
    const module_file *module = mod_write->module;
    const bin_code *instructions;
    size_t words;
    size_t index;
    uint64_t hw_if_l16 = 0u;
    unsigned int l_wc;
    uint64_t cur_hw;
    int64_t *word_to_hw;

    if (!module ||
        (module->header.instruction_size && !module->instructions)) return 0;
    words = module->header.instruction_size;
    instructions = (const bin_code *)module->instructions;
    if (words > (SIZE_MAX - 1u) / sizeof(*word_to_hw)) return 0;
    word_to_hw = (int64_t *)malloc((words + 1u) * sizeof(*word_to_hw));
    if (!word_to_hw) return 0;
    for (index = 0u; index <= words; index++) word_to_hw[index] = -1;

    /* Pass 1: validate instruction stream and compute hw_if_l16 */
    index = 0u;
    while (index < words) {
        OpFormat format;
        int opcode = instructions[index].instruction.opcode;
        size_t operand_count;
        size_t a;
        size_t jtable_op = 0u;
        int is_jtable;

        if (opcode < 0 || opcode >= OP_MAX_INSTRUCTIONS) goto error;
        if (rxbin009_retired_opcode(opcode)) {
            rxbin009_set_error("RXBIN 009 retired opcode %d", opcode);
            goto error;
        }
        format = rxbin_opcode_format(opcode);
        operand_count = rxop_format_operand_count(format);
        if (operand_count > 8u ||
            (size_t)instructions[index].instruction.no_ops != operand_count ||
            index + operand_count >= words) goto error;
        word_to_hw[index] = 0; /* mark valid instruction boundary */
        hw_if_l16 += (operand_count >= 4u) ? 2u : 1u;
        is_jtable = rxbin009_is_jtable_opcode(opcode, &jtable_op);

        for (a = 0u; a < operand_count; a++) {
            int is_lbl, is_sgn;
            rxinteger sval;
            uint32_t uval;
            unsigned int wc;
            if (!rxbin009_resolve_write_operand(module, pool, graph, opcode, format, a,
                                                &instructions[index + a + 1u],
                                                &is_lbl, &is_sgn, &sval, &uval)) {
                goto error;
            }
            if (is_lbl) wc = 0u;
            else if (is_sgn) wc = rxbin009_width_i64(sval);
            else wc = rxbin009_width_u32(uval);
            hw_if_l16 += rxbin009_wc_halfwords(wc);

            if (is_jtable && a == jtable_op && uval < pool->entry_count &&
                pool->entries[uval].entry->type == BINARY_CONST) {
                pool->entries[uval].jtable_map = word_to_hw;
                pool->entries[uval].jtable_map_limit = words;
            }
        }
        index += operand_count + 1u;
    }

    l_wc = (hw_if_l16 <= 65535u) ? 0u : 1u;

    /* Compute exact word_to_hw[] table with locked l_wc */
    cur_hw = 0u;
    index = 0u;
    while (index < words) {
        int opcode = instructions[index].instruction.opcode;
        OpFormat format = rxbin_opcode_format(opcode);
        size_t operand_count = rxop_format_operand_count(format);
        size_t a;

        word_to_hw[index] = (int64_t)cur_hw;
        cur_hw += (operand_count >= 4u) ? 2u : 1u;
        for (a = 0u; a < operand_count; a++) {
            int is_lbl, is_sgn;
            rxinteger sval;
            uint32_t uval;
            unsigned int wc;
            (void)rxbin009_resolve_write_operand(module, pool, graph, opcode, format, a,
                                                 &instructions[index + a + 1u],
                                                 &is_lbl, &is_sgn, &sval, &uval);
            if (is_lbl) wc = l_wc;
            else if (is_sgn) wc = rxbin009_width_i64(sval);
            else wc = rxbin009_width_u32(uval);
            cur_hw += rxbin009_wc_halfwords(wc);
        }
        index += operand_count + 1u;
    }
    if (cur_hw > UINT32_MAX) goto error;
    word_to_hw[words] = (int64_t)cur_hw;

    /* Pass 2: emit uint16_t width-flagged RXQ9 halfwords */
    index = 0u;
    while (index < words) {
        int opcode = instructions[index].instruction.opcode;
        OpFormat format = rxbin_opcode_format(opcode);
        size_t operand_count = rxop_format_operand_count(format);
        unsigned int wcs[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        int is_sgns[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        rxinteger svals[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        uint32_t uvals[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        size_t a;

        for (a = 0u; a < operand_count; a++) {
            int is_lbl = 0;
            (void)rxbin009_resolve_write_operand(module, pool, graph, opcode, format, a,
                                                 &instructions[index + a + 1u],
                                                 &is_lbl, &is_sgns[a], &svals[a], &uvals[a]);
            if (is_lbl) {
                if (uvals[a] >= words || word_to_hw[uvals[a]] < 0) {
                    rxbin009_set_error("RXBIN 009 branch target %u is not an instruction boundary",
                                       uvals[a]);
                    goto error;
                }
                uvals[a] = (uint32_t)word_to_hw[uvals[a]];
                wcs[a] = l_wc;
            } else if (is_sgns[a]) {
                wcs[a] = rxbin009_width_i64(svals[a]);
            } else {
                wcs[a] = rxbin009_width_u32(uvals[a]);
            }
        }

        if (operand_count <= 3u) {
            uint16_t hdr = (uint16_t)(((unsigned int)opcode & 0x03ffu) |
                                      (wcs[0] << 10u) |
                                      (wcs[1] << 12u) |
                                      (wcs[2] << 14u));
            if (!rxbin009_u16(output, hdr)) goto error;
        } else {
            uint16_t hdr = (uint16_t)(((unsigned int)opcode & 0x03ffu) | (3u << 10u));
            uint16_t esc = 0u;
            for (a = 0u; a < operand_count; a++) {
                esc |= (uint16_t)((wcs[a] & 3u) << (2u * a));
            }
            if (!rxbin009_u16(output, hdr) || !rxbin009_u16(output, esc)) goto error;
        }

        for (a = 0u; a < operand_count; a++) {
            if (!rxbin009_emit_operand_hw(output, wcs[a], is_sgns[a], svals[a], uvals[a])) {
                goto error;
            }
        }
        index += operand_count + 1u;
    }

    mod_write->word_to_hw = word_to_hw;
    mod_write->word_count = words;
    mod_write->hw_count = (size_t)cur_hw;
    return 1;

error:
    free(word_to_hw);
    return 0;
}

static int rxbin009_bind_module_pool_pcs(const rxbin009_module_write *mod_write,
                                         rxbin009_pool *pool) {
    const module_file *module = mod_write->module;
    const int64_t *word_to_hw = mod_write->word_to_hw;
    size_t words = mod_write->word_count;
    int cur;
    size_t steps;

    /* Map PROC_CONST.start on module's proc_head chain from word_pc to hw_pc */
    cur = module->header.proc_head;
    steps = 0u;
    while (cur != -1) {
        uint32_t id;
        const proc_constant *proc;
        if (steps++ > pool->entry_count ||
            !rxbin009_pool_find_int_id(pool, cur, &id) ||
            id >= pool->entry_count ||
            pool->entries[id].entry->type != PROC_CONST) return 0;
        proc = (const proc_constant *)pool->entries[id].entry;
        if (proc->locals >= 0 && proc->start != SIZE_MAX) {
            uint64_t hw;
            if (proc->start > words || word_to_hw[proc->start] < 0) {
                rxbin009_set_error("RXBIN 009 procedure '%s' start %lu is not a valid instruction boundary",
                                   proc->name, (unsigned long)proc->start);
                return 0;
            }
            hw = (uint64_t)word_to_hw[proc->start];
            if (pool->entries[id].has_mapped_hw && pool->entries[id].mapped_hw != hw) {
                rxbin009_set_error("RXBIN 009 shared procedure record %u has conflicting start addresses", id);
                return 0;
            }
            pool->entries[id].mapped_hw = hw;
            pool->entries[id].has_mapped_hw = 1u;
        }
        cur = proc->next;
    }

    /* Map meta_entry.address on module's meta_head chain from word_pc to hw_pc */
    cur = module->header.meta_head;
    steps = 0u;
    while (cur != -1) {
        uint32_t id;
        const meta_entry *meta;
        if (steps++ > pool->entry_count ||
            !rxbin009_pool_find_int_id(pool, cur, &id) ||
            id >= pool->entry_count ||
            !rxbin009_is_metadata(pool->entries[id].entry->type)) return 0;
        meta = (const meta_entry *)pool->entries[id].entry;
        if (meta->address != SIZE_MAX) {
            uint64_t hw;
            if (meta->address > words || word_to_hw[meta->address] < 0) {
                rxbin009_set_error("RXBIN 009 metadata record %u address %lu is not a valid instruction boundary",
                                   id, (unsigned long)meta->address);
                return 0;
            }
            hw = (uint64_t)word_to_hw[meta->address];
            if (pool->entries[id].has_mapped_hw && pool->entries[id].mapped_hw != hw) {
                rxbin009_set_error("RXBIN 009 shared metadata record %u has conflicting addresses", id);
                return 0;
            }
            pool->entries[id].mapped_hw = hw;
            pool->entries[id].has_mapped_hw = 1u;
        }
        cur = meta->next;
    }
    return 1;
}

static int rxbin009_build_module_section(rxbin009_module_write *modules,
                                         size_t module_count,
                                         const rxbin009_pool *pools,
                                         uint32_t pool_count,
                                         rxbin_byte_buffer *section) {
    static const unsigned char zeros[88] = {0};
    size_t records_offset;
    size_t i;

    if (!rxbin_byte_buffer_append_bytes(section, (const unsigned char *)"RXM9", 4u) ||
        !rxbin009_u32(section, 1u) ||
        !rxbin009_u32(section, (uint32_t)module_count) ||
        !rxbin009_u32(section, pool_count)) return 0;
    records_offset = section->size;
    for (i = 0u; i < module_count; i++) {
        if (!rxbin_byte_buffer_append_bytes(section, zeros, sizeof(zeros))) return 0;
    }
    for (i = 0u; i < module_count; i++) {
        module_file *module;
        const rxbin009_pool *pool;
        size_t record;
        size_t name_size;
        size_t description_size;
        uint64_t name_offset;
        uint64_t description_offset;
        uint32_t proc_head;
        uint32_t expose_head;
        uint32_t meta_head;

        module = modules[i].module;
        pool = &pools[modules[i].pool_index];
        name_size = module->name ? strlen(module->name) + 1u : 1u;
        description_size = module->description ? strlen(module->description) + 1u : 1u;
        if (name_size > (size_t)16u * 1024u * 1024u ||
            description_size > (size_t)16u * 1024u * 1024u ||
            !rxbin009_pool_find_int_id(pool, module->header.proc_head, &proc_head) ||
            !rxbin009_pool_find_int_id(pool, module->header.expose_head, &expose_head) ||
            !rxbin009_pool_find_int_id(pool, module->header.meta_head, &meta_head)) {
            rxbin009_set_error("RXBIN 009 module %lu has invalid text or pool heads",
                               (unsigned long)i);
            return 0;
        }
        name_offset = section->size;
        if (!rxbin_byte_buffer_append_bytes(section,
                                            (const unsigned char *)(module->name
                                                ? module->name : ""),
                                            name_size)) return 0;
        description_offset = section->size;
        if (!rxbin_byte_buffer_append_bytes(section,
                                            (const unsigned char *)(module->description
                                                ? module->description : ""),
                                            description_size)) return 0;
        record = records_offset + i * 88u;
        if (!rxbin009_put_u64(section, record, name_offset) ||
            !rxbin009_put_u64(section, record + 8u, name_size) ||
            !rxbin009_put_u64(section, record + 16u, description_offset) ||
            !rxbin009_put_u64(section, record + 24u, description_size) ||
            !rxbin009_put_u64(section, record + 32u, modules[i].instruction_offset) ||
            !rxbin009_put_u64(section, record + 40u, modules[i].instruction_size) ||
            !rxbin009_put_u64(section,
                              record + 48u,
                              (uint64_t)module->header.instruction_size) ||
            !rxbin009_put_u32(section, record + 56u, modules[i].pool_index) ||
            !rxbin009_put_u32(section, record + 60u, module->native ? 1u : 0u) ||
            !rxbin009_put_u32(section, record + 64u, (uint32_t)module->header.globals) ||
            !rxbin009_put_u32(section, record + 68u, proc_head) ||
            !rxbin009_put_u32(section, record + 72u, expose_head) ||
            !rxbin009_put_u32(section, record + 76u, meta_head)) return 0;
    }
    return rxbin009_align(section, 8u);
}

static void rxbin009_free_sections(rxbin009_section *sections) {
    uint32_t i;
    if (!sections) return;
    for (i = 0u; i < RXBIN009_SECTION_COUNT; i++) {
        rxbin_byte_buffer_free(&sections[i].bytes);
    }
}

/* Default cReXx009 compression policy:
 * Hot runtime sections 1 (RXM9), 2 (RXQ9), 3 (RXC9), and 5 (RXG9) remain raw
 * 8-byte-aligned XIP (flags = 0) by default; cold toolchain/debug sections
 * 4 (RXD9) and 6 (RXI9) use LZSS when smaller on disk. */
static int rxbin009_pack_sections(rxbin009_section *sections) {
    uint32_t i;

    for (i = 0u; i < RXBIN009_SECTION_COUNT; i++) {
        rxbin_byte_buffer packed;
        uint32_t kind = sections[i].kind;

        sections[i].expanded_size = sections[i].bytes.size;
        if (!sections[i].bytes.size) continue;
        if (kind != RXBIN009_SECTION_METADATA &&
            kind != RXBIN009_SECTION_GRAPH_INDEXES) {
            continue;
        }
        rxbin_byte_buffer_init(&packed);
        if (!rxbin009_lzss_compress(sections[i].bytes.data,
                                    sections[i].bytes.size,
                                    &packed)) {
            rxbin_byte_buffer_free(&packed);
            rxbin009_set_error("out of memory compressing RXBIN 009 section %lu",
                               (unsigned long)sections[i].kind);
            return 0;
        }
        if (packed.size < sections[i].bytes.size) {
            rxbin_byte_buffer_free(&sections[i].bytes);
            sections[i].bytes = packed;
            sections[i].flags = RXBIN009_SECTION_LZSS;
        } else {
            rxbin_byte_buffer_free(&packed);
        }
    }
    return 1;
}

static int rxbin009_build_container(rxbin009_section *sections,
                                    size_t module_count,
                                    rxbin_byte_buffer *result,
                                    size_t limit) {
    rxbin_byte_buffer output;
    static const unsigned char zeros[304] = {0};
    uint64_t file_size;
    uint32_t i;

    rxbin_byte_buffer_init(&output);
    if (!rxbin009_pack_sections(sections)) goto error;
    file_size = sizeof(zeros);
    for (i = 0u; i < RXBIN009_SECTION_COUNT; i++) {
        uint64_t padding = (8u - (file_size & 7u)) & 7u;
        if (file_size > UINT64_MAX - padding ||
            sections[i].bytes.size > UINT64_MAX - file_size - padding) goto error;
        file_size += padding + sections[i].bytes.size;
    }
    if (file_size > limit) {
        rxbin009_set_error("RXBIN_LIMIT: encoded output exceeds the explicit byte limit");
        goto error;
    }
    if (!rxbin_byte_buffer_append_bytes(&output, zeros, sizeof(zeros))) goto error;
    for (i = 0u; i < RXBIN009_SECTION_COUNT; i++) {
        if (!rxbin009_align(&output, sections[i].alignment)) goto error;
        sections[i].file_offset = output.size;
        if (!rxbin_byte_buffer_append_bytes(&output,
                                            sections[i].bytes.data,
                                            sections[i].bytes.size)) goto error;
    }
    file_size = output.size;
    memcpy(output.data, RXBIN009_MAGIC, 8u);
    if (!rxbin009_put_u32(&output, 8u, RXBIN009_HEADER_SIZE) ||
        !rxbin009_put_u32(&output, 12u, 0u) ||
        !rxbin009_put_u64(&output, 16u, file_size) ||
        !rxbin009_put_u32(&output, 24u, RXBIN009_SECTION_COUNT) ||
        !rxbin009_put_u32(&output, 28u, (uint32_t)module_count) ||
        !rxbin009_put_u64(&output, 32u, RXBIN009_HEADER_SIZE)) goto error;
    for (i = 0u; i < RXBIN009_SECTION_COUNT; i++) {
        size_t row;
        row = RXBIN009_HEADER_SIZE + (size_t)i * RXBIN009_DIRECTORY_ENTRY_SIZE;
        if (!rxbin009_put_u32(&output, row, sections[i].kind) ||
            !rxbin009_put_u32(&output, row + 4u, sections[i].flags) ||
            !rxbin009_put_u32(&output, row + 8u, sections[i].alignment) ||
            !rxbin009_put_u64(&output, row + 16u, sections[i].file_offset) ||
            !rxbin009_put_u64(&output, row + 24u, sections[i].bytes.size) ||
            !rxbin009_put_u64(&output, row + 32u, sections[i].expanded_size)) goto error;
    }
    *result = output;
    return 1;

error:
    rxbin_byte_buffer_free(&output);
    if (!rxbin009_error[0]) rxbin009_set_error("RXBIN 009 cannot assemble the output container");
    return 0;
}

static int rxbin009_write_container(rxbin009_section *sections,
                                    size_t module_count,
                                    FILE *file) {
    rxbin_byte_buffer output;
    if (!rxbin009_build_container(sections, module_count,
                                  &output, SIZE_MAX)) return 0;
    if (fwrite(output.data, 1u, output.size, file) != output.size) {
        rxbin009_set_error("RXBIN 009 cannot write the output container");
        rxbin_byte_buffer_free(&output);
        return 0;
    }
    rxbin_byte_buffer_free(&output);
    return 1;
}

static void rxbin009_free_module_writes(rxbin009_module_write *modules, size_t count) {
    size_t i;
    if (!modules) return;
    for (i = 0u; i < count; i++) free(modules[i].word_to_hw);
    free(modules);
}

static int rxbin009_encode_modules(module_file *const *input_modules,
                                   size_t module_count,
                                   RxGraph *semantic_graph,
                                   FILE *outFile,
                                   rxbin_byte_buffer *outBuffer,
                                   size_t limit) {
    rxbin009_module_write *modules;
    rxbin009_pool *pools;
    uint32_t pool_count;
    rxbin009_section sections[RXBIN009_SECTION_COUNT];
    RxGraph *built_graph;
    unsigned char *graph_facts;
    unsigned char *graph_indexes;
    size_t graph_facts_size;
    size_t graph_indexes_size;
    size_t i;
    int ok;

    rxbin009_clear_error();
    if (!input_modules || !module_count || module_count > UINT32_MAX || (!outFile && !outBuffer)) {
        rxbin009_set_error("RXBIN 009 writer requires one or more modules and an output file");
        return 1;
    }
    modules = (rxbin009_module_write *)calloc(module_count, sizeof(*modules));
    pools = (rxbin009_pool *)calloc(module_count, sizeof(*pools));
    if (!modules || !pools) {
        free(modules);
        free(pools);
        rxbin009_set_error("out of memory preparing RXBIN 009 image");
        return 1;
    }
    pool_count = 0u;
    for (i = 0u; i < module_count; i++) {
        uint32_t pool_index;
        module_file *module;

        module = input_modules[i];
        if (!module) {
            rxbin009_set_error("RXBIN 009 module %lu is null", (unsigned long)i);
            goto error;
        }
        for (pool_index = 0u; pool_index < pool_count; pool_index++) {
            if (pools[pool_index].data == (unsigned char *)module->constant &&
                pools[pool_index].size == module->header.constant_size) break;
        }
        if (pool_index == pool_count) {
            pools[pool_index].data = (unsigned char *)module->constant;
            pools[pool_index].size = module->header.constant_size;
            if (!rxbin009_scan_pool(&pools[pool_index],
                                    module->name ? module->name : "<unnamed>")) goto error;
            pool_count++;
        }
        modules[i].module = module;
        modules[i].pool_index = pool_index;
    }

    built_graph = 0;
    if (!semantic_graph && module_count == 1u && input_modules[0]->semantic_graph) {
        semantic_graph = input_modules[0]->semantic_graph;
    }
    if (!semantic_graph) {
        char *graph_error = 0;
        built_graph = rx_graph_build_crexx(input_modules, module_count, &graph_error);
        if (!built_graph) {
            rxbin009_set_error("RXBIN 009 cannot build semantic graph: %s",
                               graph_error ? graph_error : "unknown graph error");
            free(graph_error);
            goto error;
        }
        free(graph_error);
        semantic_graph = built_graph;
    }
    if (!rxbin009_materialize_task_bindings(pools, pool_count, semantic_graph)) {
        rx_graph_release(&built_graph);
        goto error;
    }

    memset(sections, 0, sizeof(sections));
    for (i = 0u; i < RXBIN009_SECTION_COUNT; i++) {
        sections[i].kind = (uint32_t)i + 1u;
        sections[i].alignment = 8u;
        rxbin_byte_buffer_init(&sections[i].bytes);
    }
    if (!rxbin_byte_buffer_append_bytes(&sections[1].bytes,
                                        (const unsigned char *)"RXQ9",
                                        4u) ||
        !rxbin009_u32(&sections[1].bytes, 1u)) goto section_error;
    for (i = 0u; i < module_count; i++) {
        modules[i].instruction_offset = sections[1].bytes.size;
        if (!rxbin009_encode_instructions(&modules[i],
                                          &pools[modules[i].pool_index],
                                          semantic_graph,
                                          &sections[1].bytes) ||
            !rxbin009_bind_module_pool_pcs(&modules[i],
                                           &pools[modules[i].pool_index])) {
            goto section_error;
        }
        modules[i].instruction_size = sections[1].bytes.size -
                                      (size_t)modules[i].instruction_offset;
    }
    if (!rxbin009_build_module_section(modules,
                                       module_count,
                                       pools,
                                       pool_count,
                                       &sections[0].bytes) ||
        !rxbin009_encode_pool_sections(pools,
                                       pool_count,
                                       &sections[2].bytes,
                                       &sections[3].bytes)) goto section_error;
    graph_facts = 0;
    graph_indexes = 0;
    graph_facts_size = 0u;
    graph_indexes_size = 0u;
    if (!rx_graph_serialize_sections(semantic_graph,
                                     &graph_facts,
                                     &graph_facts_size,
                                     &graph_indexes,
                                     &graph_indexes_size) ||
        !rxbin_byte_buffer_append_bytes(&sections[4].bytes,
                                        graph_facts,
                                        graph_facts_size) ||
        !rxbin_byte_buffer_append_bytes(&sections[5].bytes,
                                        graph_indexes,
                                        graph_indexes_size)) {
        free(graph_facts);
        free(graph_indexes);
        goto section_error;
    }
    free(graph_facts);
    free(graph_indexes);
    if (outBuffer) ok = rxbin009_build_container(sections,
                                                 module_count,
                                                 outBuffer, limit);
    else ok = rxbin009_write_container(sections,
                                       module_count,
                                       outFile);
    rxbin009_free_sections(sections);
    rx_graph_release(&built_graph);
    rxbin009_free_pools(pools, pool_count);
    rxbin009_free_module_writes(modules, module_count);
    return ok ? 0 : 1;

section_error:
    if (!rxbin009_error[0]) rxbin009_set_error("RXBIN 009 cannot encode image sections");
    rxbin009_free_sections(sections);
    rx_graph_release(&built_graph);
error:
    rxbin009_free_pools(pools, pool_count);
    rxbin009_free_module_writes(modules, module_count);
    return 1;
}

int write_modules(module_file *const *input_modules,
                  size_t module_count,
                  RxGraph *semantic_graph,
                  FILE *outFile) {
    return rxbin009_encode_modules(input_modules, module_count, semantic_graph,
                                   outFile, NULL, SIZE_MAX);
}

int write_module(module_file *module, FILE *outFile) {
    module_file *modules[1];
    modules[0] = module;
    return write_modules(modules,
                         1u,
                         module ? module->semantic_graph : 0,
                         outFile);
}

typedef struct rxbin009_record_view {
    uint32_t type;
    const unsigned char *payload;
    size_t payload_size;
    unsigned char present;
    unsigned char pc_remapped;
} rxbin009_record_view;

typedef struct rxbin009_pool_read {
    rxbin009_record_view *records;
    uint32_t record_count;
    uint32_t record_capacity;
    uint32_t expected_slots;
    const unsigned char *slot_off_bytes;
    size_t *offsets;
    rxbin_shared_constant_pool *shared;
} rxbin009_pool_read;

typedef struct rxbin009_image_state {
    module_file **modules;
    size_t module_count;
} rxbin009_image_state;

typedef struct rxbin009_reader_cursor {
    const unsigned char *cursor;
    const unsigned char *end;
} rxbin009_reader_cursor;

typedef struct rxbin009_section_view {
    const unsigned char *data;
    size_t size;
    unsigned char *owned_data;
} rxbin009_section_view;

static void rxbin009_free_section_views(rxbin009_section_view *sections) {
    uint32_t i;

    if (!sections) return;
    for (i = 0u; i < RXBIN009_SECTION_COUNT; i++) free(sections[i].owned_data);
}

typedef enum rxbin009_ref_kind {
    RXBIN009_REF_ANY,
    RXBIN009_REF_STRING,
    RXBIN009_REF_BINARY,
    RXBIN009_REF_STRING_OR_BINARY,
    RXBIN009_REF_VALUE,
    RXBIN009_REF_PROCEDURE,
    RXBIN009_REF_EXPOSE,
    RXBIN009_REF_METADATA
} rxbin009_ref_kind;

static int rxbin009_zero_bytes(const unsigned char *data, size_t size) {
    while (size) {
        if (*data++) return 0;
        size--;
    }
    return 1;
}

static int rxbin009_reader_take(rxbin009_reader_cursor *reader,
                                void *destination,
                                size_t size) {
    if (!reader || size > (size_t)(reader->end - reader->cursor)) return 0;
    if (destination && size) memcpy(destination, reader->cursor, size);
    reader->cursor += size;
    return 1;
}

static int rxbin009_reader_u32(rxbin009_reader_cursor *reader, uint32_t *value) {
    if (!reader || !value || reader->end - reader->cursor < 4) return 0;
    *value = rxbin009_read_u32_at(reader->cursor);
    reader->cursor += 4;
    return 1;
}

static int rxbin009_reader_u64(rxbin009_reader_cursor *reader, uint64_t *value) {
    if (!reader || !value || reader->end - reader->cursor < 8) return 0;
    *value = rxbin009_read_u64_at(reader->cursor);
    reader->cursor += 8;
    return 1;
}

static int rxbin009_payload_done(const rxbin009_reader_cursor *reader) {
    return reader && reader->cursor == reader->end;
}

static int rxbin009_pool_read_grow(rxbin009_pool_read *pool, uint32_t needed) {
    rxbin009_record_view *records;
    uint32_t capacity;

    if (needed <= pool->record_capacity) return 1;
    capacity = pool->record_capacity ? pool->record_capacity : 32u;
    while (capacity < needed) {
        if (capacity > UINT32_MAX / 2u) {
            capacity = needed;
            break;
        }
        capacity *= 2u;
    }
    if ((size_t)capacity > SIZE_MAX / sizeof(*records)) return 0;
    records = (rxbin009_record_view *)realloc(pool->records,
                                              (size_t)capacity * sizeof(*records));
    if (!records) {
        rxbin009_set_error("out of memory growing RXBIN 009 record table (%lu bytes)",
                           (unsigned long)((size_t)capacity * sizeof(*records)));
        return 0;
    }
    memset(records + pool->record_capacity,
           0,
           (size_t)(capacity - pool->record_capacity) * sizeof(*records));
    pool->records = records;
    pool->record_capacity = capacity;
    return 1;
}

static void rxbin009_free_pool_reads(rxbin009_pool_read *pools,
                                     uint32_t pool_count) {
    uint32_t i;

    if (!pools) return;
    for (i = 0u; i < pool_count; i++) {
        free(pools[i].records);
        free(pools[i].offsets);
        if (pools[i].shared) {
            if (pools[i].shared->refcount) pools[i].shared->refcount--;
            if (!pools[i].shared->refcount) {
                free(pools[i].shared->data);
                free(pools[i].shared);
            }
        }
    }
    free(pools);
}

static int rxbin009_parse_record_section(const rxbin009_section_view *section,
                                         const char magic[4],
                                         int metadata,
                                         uint32_t maximum_pools,
                                         uint32_t maximum_records,
                                         rxbin009_pool_read **pools_ref,
                                         uint32_t *pool_count_ref) {
    rxbin009_reader_cursor reader;
    unsigned char actual_magic[4];
    uint32_t version;
    uint32_t pool_count;
    uint32_t record_count;
    uint32_t i;
    rxbin009_pool_read *pools;

    if (!section || section->size < 16u) return 0;
    reader.cursor = section->data;
    reader.end = section->data + section->size;
    if (!rxbin009_reader_take(&reader, actual_magic, sizeof(actual_magic)) ||
        memcmp(actual_magic, magic, 4u) != 0 ||
        !rxbin009_reader_u32(&reader, &version) || version != 1u ||
        !rxbin009_reader_u32(&reader, &pool_count) ||
        !rxbin009_reader_u32(&reader, &record_count) || !pool_count ||
        pool_count > maximum_pools || record_count > maximum_records) return 0;
    if (!*pools_ref) {
        pools = (rxbin009_pool_read *)calloc(pool_count, sizeof(*pools));
        if (!pools) {
            rxbin009_set_error("out of memory allocating RXBIN 009 record pools");
            return 0;
        }
        *pools_ref = pools;
        *pool_count_ref = pool_count;
    } else if (*pool_count_ref != pool_count) {
        return 0;
    }
    pools = *pools_ref;

    /* RXC9 begins with the O(1) XIP Slot Directory: pool_first[pool_count + 1] + slot_off[total_slots] */
    if (!metadata) {
        uint32_t p;
        uint32_t prev_first = 0u;
        uint32_t total_slots;
        size_t raw_dir_end;
        size_t dir_end;

        if ((size_t)(pool_count + 1u) > (section->size - 16u) / 4u) return 0;
        for (p = 0u; p <= pool_count; p++) {
            uint32_t pf = rxbin009_read_u32_at(section->data + 16u + (size_t)p * 4u);
            if (p == 0u) {
                if (pf != 0u) return 0;
            } else {
                if (pf < prev_first) return 0;
                pools[p - 1u].expected_slots = pf - prev_first;
            }
            prev_first = pf;
        }
        total_slots = prev_first;
        if (total_slots > maximum_records ||
            (uint64_t)(pool_count + 1u) + (uint64_t)total_slots > (section->size - 16u) / 4u) {
            return 0;
        }
        raw_dir_end = 16u + ((size_t)pool_count + 1u + (size_t)total_slots) * 4u;
        dir_end = (raw_dir_end + 7u) & ~(size_t)7u;
        if (dir_end > section->size ||
            !rxbin009_zero_bytes(section->data + raw_dir_end, dir_end - raw_dir_end)) {
            return 0;
        }
        prev_first = 0u;
        for (p = 0u; p < pool_count; p++) {
            pools[p].slot_off_bytes = section->data + 16u +
                                      ((size_t)pool_count + 1u + (size_t)prev_first) * 4u;
            prev_first += pools[p].expected_slots;
        }
        reader.cursor = section->data + dir_end;
    }

    for (i = 0u; i < record_count; i++) {
        size_t record_header_off = (size_t)(reader.cursor - section->data);
        uint32_t pool_index;
        uint32_t id;
        uint32_t type;
        uint32_t flags;
        uint64_t payload_size;
        size_t consumed;
        size_t padding;
        rxbin009_record_view *record;

        if ((record_header_off & 7u) != 0u ||
            !rxbin009_reader_u32(&reader, &pool_index) ||
            !rxbin009_reader_u32(&reader, &id) ||
            !rxbin009_reader_u32(&reader, &type) ||
            !rxbin009_reader_u32(&reader, &flags) ||
            !rxbin009_reader_u64(&reader, &payload_size) ||
            pool_index >= pool_count || id == RXBIN009_NONE || id >= maximum_records ||
            id >= pools[pool_index].expected_slots ||
            type > META_EXTENDS || flags ||
            metadata != rxbin009_is_metadata((enum const_pool_type)type) ||
            payload_size > (uint64_t)(reader.end - reader.cursor) ||
            !rxbin009_pool_read_grow(&pools[pool_index], id + 1u)) return 0;
        if (!metadata) {
            if (record_header_off > UINT32_MAX ||
                rxbin009_read_u32_at(pools[pool_index].slot_off_bytes + (size_t)id * 4u) !=
                    (uint32_t)record_header_off) {
                return 0;
            }
        } else {
            if (rxbin009_read_u32_at(pools[pool_index].slot_off_bytes + (size_t)id * 4u) != 0u) {
                return 0;
            }
        }
        record = &pools[pool_index].records[id];
        if (record->present) return 0;
        record->type = type;
        record->payload = reader.cursor;
        record->payload_size = (size_t)payload_size;
        record->present = 1u;
        record->pc_remapped = 0u;
        if (pools[pool_index].record_count <= id) pools[pool_index].record_count = id + 1u;
        reader.cursor += (size_t)payload_size;
        consumed = (size_t)(reader.cursor - section->data);
        padding = (8u - (consumed & 7u)) & 7u;
        if (padding > (size_t)(reader.end - reader.cursor)) return 0;
        while (padding) {
            if (*reader.cursor++ != 0u) return 0;
            padding--;
        }
    }
    if (reader.cursor != reader.end) return 0;

    if (!metadata) {
        uint32_t p;
        for (p = 0u; p < pool_count; p++) {
            uint32_t s;
            for (s = 0u; s < pools[p].expected_slots; s++) {
                int present = (s < pools[p].record_count && pools[p].records[s].present);
                if (!present &&
                    rxbin009_read_u32_at(pools[p].slot_off_bytes + (size_t)s * 4u) != 0u) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static size_t rxbin009_native_size(const rxbin009_record_view *record) {
    rxbin009_reader_cursor reader;
    uint64_t byte_length;
    uint64_t ignored;
    uint32_t name_length;
    size_t base_size;
    size_t result;

    if (!record || !record->present) return 0u;
    reader.cursor = record->payload;
    reader.end = record->payload + record->payload_size;
    switch ((enum const_pool_type)record->type) {
        case STRING_CONST:
        case DECIMAL_CONST:
            if (!rxbin009_reader_u64(&reader, &byte_length) ||
                !rxbin009_reader_u64(&reader, &ignored) ||
                (uint64_t)(reader.end - reader.cursor) < 1u ||
                byte_length != (uint64_t)(reader.end - reader.cursor) - 1u ||
                reader.cursor[byte_length] != 0u ||
                byte_length > SIZE_MAX - offsetof(string_constant, string) - 1u) return 0u;
            result = offsetof(string_constant, string) + (size_t)byte_length + 1u;
            break;
        case BINARY_CONST:
            if (!rxbin009_reader_u64(&reader, &byte_length) ||
                !rxbin009_reader_u64(&reader, &ignored) ||
                byte_length != (uint64_t)(reader.end - reader.cursor) ||
                byte_length > SIZE_MAX - offsetof(string_constant, string) - 1u) return 0u;
            result = offsetof(string_constant, string) + (size_t)byte_length + 1u;
            break;
        case FLOAT_CONST:
            if (record->payload_size != 8u) return 0u;
            result = sizeof(float_constant);
            break;
        case PROC_CONST:
            if (record->payload_size < 25u) return 0u;
            reader.cursor += 20u;
            if (!rxbin009_reader_u32(&reader, &name_length) ||
                (size_t)name_length + 1u != (size_t)(reader.end - reader.cursor) ||
                reader.cursor[name_length] != 0u ||
                (size_t)name_length > SIZE_MAX - offsetof(proc_constant, name) - 1u) return 0u;
            result = offsetof(proc_constant, name) + (size_t)name_length + 1u;
            break;
        case EXPOSE_REG_CONST:
            if (record->payload_size < 13u) return 0u;
            reader.cursor += 8u;
            if (!rxbin009_reader_u32(&reader, &name_length) ||
                (size_t)name_length + 1u != (size_t)(reader.end - reader.cursor) ||
                reader.cursor[name_length] != 0u ||
                (size_t)name_length > SIZE_MAX - offsetof(expose_reg_constant, index) - 1u) return 0u;
            result = offsetof(expose_reg_constant, index) + (size_t)name_length + 1u;
            break;
        case EXPOSE_PROC_CONST:
            if (record->payload_size < 17u) return 0u;
            reader.cursor += 12u;
            if (!rxbin009_reader_u32(&reader, &name_length) ||
                (size_t)name_length + 1u != (size_t)(reader.end - reader.cursor) ||
                reader.cursor[name_length] != 0u ||
                (size_t)name_length > SIZE_MAX - offsetof(expose_proc_constant, index) - 1u) return 0u;
            result = offsetof(expose_proc_constant, index) + (size_t)name_length + 1u;
            break;
        case META_FUNC: base_size = sizeof(meta_func_constant); goto metadata;
        case META_REG: base_size = sizeof(meta_reg_constant); goto metadata;
        case META_CONST: base_size = sizeof(meta_const_constant); goto metadata;
        case META_CLEAR: base_size = sizeof(meta_clear_constant); goto metadata;
        case META_CLASS: base_size = sizeof(meta_class_constant); goto metadata;
        case META_ATTR: base_size = sizeof(meta_attr_constant); goto metadata;
        case META_INTERFACE: base_size = sizeof(meta_interface_constant); goto metadata;
        case META_IMPLEMENTS: base_size = sizeof(meta_implements_constant); goto metadata;
        case META_MEMBER: base_size = sizeof(meta_member_constant); goto metadata;
        case META_INLINE: base_size = sizeof(meta_inline_constant); goto metadata;
        case META_SOURCE_STEP: base_size = sizeof(meta_source_step_constant); goto metadata;
        case META_TRACE_EVENT: base_size = sizeof(meta_trace_event_constant); goto metadata;
        case META_TASK_TARGET: base_size = sizeof(meta_task_target_constant); goto metadata;
        case META_PROVIDER: base_size = sizeof(meta_provider_constant); goto metadata;
        case META_INITIALIZER: base_size = sizeof(meta_initializer_constant); goto metadata;
        case META_AUTOLOAD: base_size = sizeof(meta_autoload_constant); goto metadata;
        case META_EXTENDS: base_size = sizeof(meta_extends_constant); goto metadata;
        default:
            return 0u;
metadata:
            result = base_size;
            break;
    }
    if (result > SIZE_MAX - 7u) return 0u;
    return (result + 7u) & ~(size_t)7u;
}

static int rxbin009_record_matches_ref_kind(const rxbin009_record_view *record,
                                            rxbin009_ref_kind kind) {
    enum const_pool_type type;

    if (!record || !record->present) return 0;
    type = (enum const_pool_type)record->type;
    switch (kind) {
        case RXBIN009_REF_ANY:
            return 1;
        case RXBIN009_REF_STRING:
            return type == STRING_CONST;
        case RXBIN009_REF_BINARY:
            return type == BINARY_CONST;
        case RXBIN009_REF_STRING_OR_BINARY:
            return type == STRING_CONST || type == BINARY_CONST;
        case RXBIN009_REF_VALUE:
            return type == STRING_CONST || type == BINARY_CONST ||
                   type == DECIMAL_CONST || type == FLOAT_CONST;
        case RXBIN009_REF_PROCEDURE:
            return type == PROC_CONST;
        case RXBIN009_REF_EXPOSE:
            return type == EXPOSE_REG_CONST || type == EXPOSE_PROC_CONST;
        case RXBIN009_REF_METADATA:
            return rxbin009_is_metadata(type);
        default:
            return 0;
    }
}

static int rxbin009_id_offset_kind(const rxbin009_pool_read *pool,
                                   uint32_t id,
                                   rxbin009_ref_kind kind,
                                   int allow_none,
                                   size_t *offset) {
    if (!offset) return 0;
    if (id == RXBIN009_NONE) {
        if (!allow_none) return 0;
        *offset = SIZE_MAX;
        return 1;
    }
    if (!pool || id >= pool->record_count ||
        !rxbin009_record_matches_ref_kind(&pool->records[id], kind)) return 0;
    *offset = pool->offsets[id];
    return 1;
}

static int rxbin009_id_int_offset_kind(const rxbin009_pool_read *pool,
                                       uint32_t id,
                                       rxbin009_ref_kind kind,
                                       int allow_none,
                                       int *offset) {
    size_t value;
    if (!rxbin009_id_offset_kind(pool, id, kind, allow_none, &value) ||
        (value != SIZE_MAX && value > INT_MAX)) return 0;
    *offset = value == SIZE_MAX ? -1 : (int)value;
    return 1;
}

static int rxbin009_reader_ref_kind(rxbin009_reader_cursor *reader,
                                    const rxbin009_pool_read *pool,
                                    rxbin009_ref_kind kind,
                                    int allow_none,
                                    size_t *offset) {
    uint32_t id;
    return rxbin009_reader_u32(reader, &id) &&
           rxbin009_id_offset_kind(pool, id, kind, allow_none, offset);
}

static int rxbin009_fill_meta_base(rxbin009_reader_cursor *reader,
                                   const rxbin009_pool_read *pool,
                                   meta_entry *entry) {
    uint32_t previous;
    uint32_t next;
    uint64_t address;

    if (!rxbin009_reader_u32(reader, &previous) ||
        !rxbin009_reader_u32(reader, &next) ||
        !rxbin009_reader_u64(reader, &address) ||
        (address != UINT64_MAX && address > SIZE_MAX) ||
        !rxbin009_id_int_offset_kind(pool, previous, RXBIN009_REF_METADATA, 1,
                                     &entry->prev) ||
        !rxbin009_id_int_offset_kind(pool, next, RXBIN009_REF_METADATA, 1,
                                     &entry->next)) return 0;
    entry->address = address == UINT64_MAX ? SIZE_MAX : (size_t)address;
    return 1;
}

static int rxbin009_fill_record(rxbin009_pool_read *pool, uint32_t id) {
    const rxbin009_record_view *record;
    rxbin009_reader_cursor reader;
    unsigned char *destination;
    chameleon_constant *base;
    size_t native_size;

    record = &pool->records[id];
    native_size = rxbin009_native_size(record);
    if (!native_size) return 0;
    destination = pool->shared->data + pool->offsets[id];
    base = (chameleon_constant *)destination;
    base->size_in_pool = native_size;
    base->type = (enum const_pool_type)record->type;
    reader.cursor = record->payload;
    reader.end = record->payload + record->payload_size;

    switch (base->type) {
        case STRING_CONST:
        case DECIMAL_CONST: {
            string_constant *entry = (string_constant *)base;
            uint64_t byte_length;
            uint64_t char_length;
            if (!rxbin009_reader_u64(&reader, &byte_length) ||
                !rxbin009_reader_u64(&reader, &char_length) ||
                byte_length > SIZE_MAX || char_length > SIZE_MAX ||
                (uint64_t)(reader.end - reader.cursor) != byte_length + 1u ||
                reader.cursor[byte_length] != 0u) return 0;
            entry->string_len = (size_t)byte_length;
#ifndef NUTF8
            entry->string_chars = (size_t)char_length;
#endif
            memcpy(entry->string, reader.cursor, (size_t)byte_length);
            entry->string[byte_length] = 0;
            return 1;
        }
        case BINARY_CONST: {
            string_constant *entry = (string_constant *)base;
            uint64_t byte_length;
            uint64_t char_length;
            if (!rxbin009_reader_u64(&reader, &byte_length) ||
                !rxbin009_reader_u64(&reader, &char_length) ||
                byte_length > SIZE_MAX || char_length > SIZE_MAX ||
                byte_length != (uint64_t)(reader.end - reader.cursor)) return 0;
            entry->string_len = (size_t)byte_length;
#ifndef NUTF8
            entry->string_chars = (size_t)char_length;
#endif
            memcpy(entry->string, reader.cursor, (size_t)byte_length);
            entry->string[byte_length] = 0;
            reader.cursor += (size_t)byte_length;
            return rxbin009_payload_done(&reader);
        }
        case FLOAT_CONST: {
            uint64_t bits;
            if (!rxbin009_reader_u64(&reader, &bits) || !rxbin009_payload_done(&reader)) return 0;
            memcpy(&((float_constant *)base)->double_value, &bits, sizeof(bits));
            return 1;
        }
        case PROC_CONST: {
            proc_constant *entry = (proc_constant *)base;
            uint32_t next;
            uint32_t locals;
            uint64_t start;
            uint32_t exposed;
            uint32_t name_length;
            size_t exposed_offset;
            if (!rxbin009_reader_u32(&reader, &next) ||
                !rxbin009_reader_u32(&reader, &locals) ||
                !rxbin009_reader_u64(&reader, &start) ||
                (start != UINT64_MAX && start > SIZE_MAX) ||
                !rxbin009_reader_u32(&reader, &exposed) ||
                !rxbin009_reader_u32(&reader, &name_length) ||
                (size_t)name_length + 1u != (size_t)(reader.end - reader.cursor) ||
                reader.cursor[name_length] != 0u ||
                !rxbin009_id_int_offset_kind(pool, next, RXBIN009_REF_PROCEDURE, 1,
                                             &entry->next) ||
                !rxbin009_id_offset_kind(pool, exposed, RXBIN009_REF_EXPOSE, 1,
                                         &exposed_offset)) return 0;
            entry->locals = (int32_t)locals;
            entry->start = start == UINT64_MAX ||
                ((int32_t)locals == -1 && start == UINT32_MAX)
                ? SIZE_MAX : (size_t)start;
            entry->exposed = exposed_offset;
            memcpy(entry->name, reader.cursor, name_length);
            entry->name[name_length] = 0;
            return 1;
        }
        case EXPOSE_REG_CONST: {
            expose_reg_constant *entry = (expose_reg_constant *)base;
            uint32_t next;
            uint32_t global_reg;
            uint32_t name_length;
            if (!rxbin009_reader_u32(&reader, &next) ||
                !rxbin009_reader_u32(&reader, &global_reg) ||
                !rxbin009_reader_u32(&reader, &name_length) ||
                (size_t)name_length + 1u != (size_t)(reader.end - reader.cursor) ||
                reader.cursor[name_length] != 0u ||
                !rxbin009_id_int_offset_kind(pool, next, RXBIN009_REF_EXPOSE, 1,
                                             &entry->next)) return 0;
            entry->global_reg = (int32_t)global_reg;
            memcpy(entry->index, reader.cursor, name_length);
            entry->index[name_length] = 0;
            return 1;
        }
        case EXPOSE_PROC_CONST: {
            expose_proc_constant *entry = (expose_proc_constant *)base;
            uint32_t next;
            uint32_t procedure;
            uint32_t imported;
            uint32_t name_length;
            size_t procedure_offset;
            if (!rxbin009_reader_u32(&reader, &next) ||
                !rxbin009_reader_u32(&reader, &procedure) ||
                !rxbin009_reader_u32(&reader, &imported) || imported > 1u ||
                !rxbin009_reader_u32(&reader, &name_length) ||
                (size_t)name_length + 1u != (size_t)(reader.end - reader.cursor) ||
                reader.cursor[name_length] != 0u ||
                !rxbin009_id_int_offset_kind(pool, next, RXBIN009_REF_EXPOSE, 1,
                                             &entry->next) ||
                !rxbin009_id_offset_kind(pool, procedure, RXBIN009_REF_PROCEDURE, 0,
                                         &procedure_offset)) return 0;
            entry->procedure = procedure_offset;
            entry->imported = imported ? 1u : 0u;
            memcpy(entry->index, reader.cursor, name_length);
            entry->index[name_length] = 0;
            return 1;
        }
        default:
            break;
    }

    if (!rxbin009_fill_meta_base(&reader, pool, (meta_entry *)base)) return 0;
    switch (base->type) {
        case META_FUNC: {
            meta_func_constant *entry = (meta_func_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->symbol) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->option) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->type) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_PROCEDURE, 0,
                                            &entry->func) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->args) &&
                   rxbin009_payload_done(&reader);
        }
        case META_REG: {
            meta_reg_constant *entry = (meta_reg_constant *)base;
            uint64_t reg;
            if (!rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->symbol) ||
                !rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->option) ||
                !rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->type) ||
                !rxbin009_reader_u64(&reader, &reg) || reg > SIZE_MAX ||
                !rxbin009_payload_done(&reader)) return 0;
            entry->reg = (size_t)reg;
            return 1;
        }
        case META_CONST: {
            meta_const_constant *entry = (meta_const_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->symbol) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->option) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->type) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_VALUE, 0,
                                            &entry->constant) &&
                   rxbin009_payload_done(&reader);
        }
        case META_CLEAR:
            return rxbin009_reader_ref_kind(&reader,
                                            pool,
                                            RXBIN009_REF_STRING,
                                            0,
                                            &((meta_clear_constant *)base)->symbol) &&
                   rxbin009_payload_done(&reader);
        case META_CLASS: {
            meta_class_constant *entry = (meta_class_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->symbol) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->option) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->type) &&
                   rxbin009_payload_done(&reader);
        }
        case META_ATTR: {
            meta_attr_constant *entry = (meta_attr_constant *)base;
            uint64_t reg;
            if (!rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->symbol) ||
                !rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->option) ||
                !rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->type) ||
                !rxbin009_reader_u64(&reader, &reg) || reg > SIZE_MAX ||
                !rxbin009_payload_done(&reader)) return 0;
            entry->reg = (size_t)reg;
            return 1;
        }
        case META_INTERFACE: {
            meta_interface_constant *entry = (meta_interface_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->symbol) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->option) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->type) &&
                   rxbin009_payload_done(&reader);
        }
        case META_IMPLEMENTS: {
            meta_implements_constant *entry = (meta_implements_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->symbol) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->interface_symbol) &&
                   rxbin009_payload_done(&reader);
        }
        case META_MEMBER: {
            meta_member_constant *entry = (meta_member_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->owner) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->kind) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->member) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->type) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->args) &&
                   rxbin009_payload_done(&reader);
        }
        case META_INLINE: {
            meta_inline_constant *entry = (meta_inline_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                            &entry->symbol) &&
                   rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING_OR_BINARY, 0,
                                            &entry->payload) &&
                   rxbin009_payload_done(&reader);
        }
        case META_TASK_TARGET: {
            meta_task_target_constant *entry = (meta_task_target_constant *)base;
            if (!rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->symbol) ||
                !rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_BINARY, 0,
                                          &entry->binding) ||
                !rxbin009_reader_u32(&reader, &entry->kind) ||
                entry->kind < 1u || entry->kind > 3u ||
                !rxbin009_payload_done(&reader)) return 0;
            return 1;
        }
        case META_PROVIDER: {
            meta_provider_constant *entry = (meta_provider_constant *)base;
            if (!rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->symbol) ||
                !rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->provider) ||
                !rxbin009_reader_u32(&reader, &entry->flags) ||
                (entry->flags & ~RXBIN_PROVIDER_KNOWN_FLAGS) != 0u ||
                !rxbin009_payload_done(&reader)) return 0;
            return 1;
        }
        case META_INITIALIZER: {
            meta_initializer_constant *entry =
                (meta_initializer_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool,
                                            RXBIN009_REF_STRING, 0,
                                            &entry->symbol) &&
                   rxbin009_reader_ref_kind(&reader, pool,
                                            RXBIN009_REF_PROCEDURE, 0,
                                            &entry->function) &&
                   rxbin009_payload_done(&reader);
        }
        case META_AUTOLOAD: {
            meta_autoload_constant *entry =
                (meta_autoload_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool,
                                            RXBIN009_REF_STRING, 0,
                                            &entry->symbol) &&
                   rxbin009_reader_ref_kind(&reader, pool,
                                            RXBIN009_REF_STRING, 0,
                                            &entry->artifact) &&
                   rxbin009_payload_done(&reader);
        }
        case META_EXTENDS: {
            meta_extends_constant *entry =
                (meta_extends_constant *)base;
            return rxbin009_reader_ref_kind(&reader, pool,
                                            RXBIN009_REF_STRING, 0,
                                            &entry->symbol) &&
                   rxbin009_reader_ref_kind(&reader, pool,
                                            RXBIN009_REF_STRING, 0,
                                            &entry->parent_symbol) &&
                   rxbin009_payload_done(&reader);
        }
        case META_SOURCE_STEP: {
            meta_source_step_constant *entry = (meta_source_step_constant *)base;
            if (!rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->file) ||
                !rxbin009_reader_ref_kind(&reader, pool, RXBIN009_REF_STRING, 0,
                                          &entry->source_line) ||
                !rxbin009_reader_u32(&reader, &entry->step_id) ||
                !rxbin009_reader_u32(&reader, &entry->clause_id) ||
                !rxbin009_reader_u32(&reader, &entry->line) ||
                !rxbin009_reader_u32(&reader, &entry->active_start_column) ||
                !rxbin009_reader_u32(&reader, &entry->active_end_column) ||
                !rxbin009_reader_u32(&reader, &entry->flags)) return 0;
            return rxbin009_payload_done(&reader);
        }
        case META_TRACE_EVENT: {
            meta_trace_event_constant *entry = (meta_trace_event_constant *)base;
            uint32_t packed;
            uint64_t value_ref;
            uint32_t symbol;
            uint32_t resolved_name;
            size_t value_offset;
            if (!rxbin009_reader_u32(&reader, &packed) ||
                !rxbin009_reader_u32(&reader, &entry->mode_mask) ||
                !rxbin009_reader_u32(&reader, &entry->flags) ||
                !rxbin009_reader_u64(&reader, &value_ref) ||
                !rxbin009_reader_u32(&reader, &symbol) ||
                !rxbin009_reader_u32(&reader, &resolved_name) ||
                !rxbin009_reader_u32(&reader, &entry->source_step_id) ||
                !rxbin009_reader_u32(&reader, &entry->clause_id) ||
                !rxbin009_payload_done(&reader) ||
                !rxbin009_id_offset_kind(pool, symbol, RXBIN009_REF_STRING, 1,
                                         &entry->symbol) ||
                !rxbin009_id_offset_kind(pool, resolved_name, RXBIN009_REF_STRING, 1,
                                         &entry->resolved_name)) return 0;
            entry->kind = (uint8_t)(packed & 0xffu);
            entry->value_source = (uint8_t)((packed >> 8u) & 0xffu);
            entry->value_type = (uint8_t)((packed >> 16u) & 0xffu);
            entry->register_type = (uint8_t)((packed >> 24u) & 0xffu);
            if (value_ref == UINT64_MAX) {
                entry->value_ref = RXBIN_TRACE_REF_NONE;
            } else if (entry->value_source == RXBIN_TRACE_VALUE_CONSTANT) {
                if (value_ref > UINT32_MAX ||
                    !rxbin009_id_offset_kind(pool,
                                             (uint32_t)value_ref,
                                             RXBIN009_REF_VALUE,
                                             0,
                                             &value_offset)) return 0;
                entry->value_ref = value_offset;
            } else {
                if (value_ref > SIZE_MAX) return 0;
                entry->value_ref = (size_t)value_ref;
            }
            return 1;
        }
        default:
            return 0;
    }
}

static int rxbin009_materialize_pool(rxbin009_pool_read *pool) {
    size_t total_size;
    uint32_t id;

    if (!pool || pool->record_count != pool->expected_slots) return 0;
    for (id = 0u; id < pool->record_count; id++) {
        if (!pool->records[id].present) return 0;
    }
    pool->offsets = pool->record_count
        ? (size_t *)calloc(pool->record_count, sizeof(*pool->offsets)) : 0;
    if (pool->record_count && !pool->offsets) return 0;
    total_size = 0u;
    for (id = 0u; id < pool->record_count; id++) {
        size_t native_size;
        native_size = rxbin009_native_size(&pool->records[id]);
        if (!native_size || total_size > SIZE_MAX - native_size) return 0;
        pool->offsets[id] = total_size;
        total_size += native_size;
    }
    pool->shared = (rxbin_shared_constant_pool *)calloc(1u, sizeof(*pool->shared));
    if (!pool->shared) return 0;
    pool->shared->refcount = 1u; /* pool-read table's construction anchor */
    pool->shared->data = total_size ? (unsigned char *)calloc(total_size, 1u) : 0;
    if (total_size && !pool->shared->data) return 0;
    pool->shared->size = total_size;
    pool->shared->stored_size = total_size;
    for (id = 0u; id < pool->record_count; id++) {
        if (!rxbin009_fill_record(pool, id)) {
            rxbin009_set_error("RXBIN 009 cannot materialize record %u (kind %u)",
                               (unsigned)id, (unsigned)pool->records[id].type);
            return 0;
        }
    }
    return 1;
}

static int rxbin009_pool_id_has_type(const rxbin009_pool_read *pool,
                                     uint32_t id,
                                     enum const_pool_type type) {
    return pool && id < pool->record_count && pool->records[id].present &&
           pool->records[id].type == (uint32_t)type;
}

static int rxbin009_pool_operand_id_valid(const rxbin009_pool_read *pool,
                                          OperandType operand_type,
                                          uint32_t id) {
    enum const_pool_type expected;

    switch (operand_type) {
        case OP_FUNC: expected = PROC_CONST; break;
        case OP_FLOAT: expected = FLOAT_CONST; break;
        case OP_STRING: expected = STRING_CONST; break;
        case OP_DECIMAL: expected = DECIMAL_CONST; break;
        case OP_BINARY: expected = BINARY_CONST; break;
        default: return 0;
    }
    return rxbin009_pool_id_has_type(pool, id, expected);
}

static int rxbin009_graph_id_valid(const RxGraph *graph,
                                   int opcode,
                                   unsigned int operand_index,
                                   uint32_t id) {
    char *text;

    text = rx_graph_operand_text(graph, opcode, operand_index, id);
    if (!text) return 0;
    free(text);
    return 1;
}

static int rxbin009_decode_instructions(const unsigned char *data,
                                        size_t byte_size,
                                        size_t word_count,
                                        rxbin009_pool_read *pool,
                                        const RxGraph *graph,
                                        bin_code **instructions_out,
                                        int64_t **hw_to_word_out,
                                        size_t *hw_len_out) {
    bin_code *instructions = 0;
    int64_t *hw_to_word = 0;
    size_t hw_len;
    size_t hw;
    size_t cur_word;

    if (!instructions_out || !hw_to_word_out || !hw_len_out ||
        (byte_size && !data) || (byte_size & 1u) != 0u ||
        word_count > SIZE_MAX / sizeof(*instructions)) return 0;
    *instructions_out = 0;
    *hw_to_word_out = 0;
    *hw_len_out = 0u;
    hw_len = byte_size / 2u;
    if (hw_len > (SIZE_MAX - 1u) / sizeof(*hw_to_word)) return 0;

    hw_to_word = (int64_t *)malloc((hw_len + 1u) * sizeof(*hw_to_word));
    if (!hw_to_word) return 0;
    for (hw = 0u; hw <= hw_len; hw++) hw_to_word[hw] = -1;

    /* Pass 1: validate halfword framing & build hw_to_word[0..hw_len] */
    hw = 0u;
    cur_word = 0u;
    while (hw < hw_len) {
        uint16_t hdr = rxbin009_read_u16_at(data + hw * 2u);
        uint16_t opcode = (uint16_t)(hdr & 0x03ffu);
        OpFormat format;
        size_t arity;
        unsigned int wcs[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        size_t a;

        if (opcode >= OP_MAX_INSTRUCTIONS) goto error;
        if (rxbin009_retired_opcode((int)opcode)) {
            rxbin009_set_error("RXBIN 009 retired opcode %u", (unsigned int)opcode);
            goto error;
        }
        format = rxbin_opcode_format((int)opcode);
        arity = rxop_format_operand_count(format);
        if (arity > 8u || arity > INT_MAX || cur_word + arity >= word_count) goto error;
        hw_to_word[hw] = (int64_t)cur_word;

        if (arity <= 3u) {
            if (((hdr >> 10u) & 3u) == 3u) goto error;
            wcs[0] = (hdr >> 10u) & 3u;
            wcs[1] = (hdr >> 12u) & 3u;
            wcs[2] = (hdr >> 14u) & 3u;
            for (a = arity; a < 3u; a++) {
                if (wcs[a] != 0u) goto error;
            }
            hw += 1u;
        } else {
            uint16_t esc;
            if (((hdr >> 10u) & 3u) != 3u || (hdr >> 12u) != 0u || hw + 1u >= hw_len) {
                goto error;
            }
            esc = rxbin009_read_u16_at(data + (hw + 1u) * 2u);
            if (arity < 8u && (esc >> (2u * arity)) != 0u) goto error;
            for (a = 0u; a < arity; a++) wcs[a] = (esc >> (2u * a)) & 3u;
            hw += 2u;
        }

        for (a = 0u; a < arity; a++) {
            OperandType otype = rxop_format_operand_type(format, a);
            unsigned int max_wc = (otype == OP_INT) ? 2u : 1u;
            size_t step;
            if (wcs[a] > max_wc) goto error;
            step = rxbin009_wc_halfwords(wcs[a]);
            if (hw + step > hw_len) goto error;
            hw += step;
        }
        cur_word += arity + 1u;
    }
    if (hw != hw_len || cur_word != word_count) goto error;
    hw_to_word[hw_len] = (int64_t)word_count;

    /* Pass 2: expand RXQ9 halfwords into 8-byte bin_code cells */
    instructions = word_count
        ? (bin_code *)calloc(word_count, sizeof(*instructions)) : 0;
    if (word_count && !instructions) goto error;

    hw = 0u;
    cur_word = 0u;
    while (hw < hw_len) {
        uint16_t hdr = rxbin009_read_u16_at(data + hw * 2u);
        int opcode = (int)(hdr & 0x03ffu);
        OpFormat format = rxbin_opcode_format(opcode);
        size_t arity = rxop_format_operand_count(format);
        unsigned int wcs[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        size_t a;
        size_t jtable_op = 0u;
        int is_jtable = rxbin009_is_jtable_opcode(opcode, &jtable_op);

        instructions[cur_word].instruction.opcode = opcode;
        instructions[cur_word].instruction.no_ops = (int)arity;
        if (arity <= 3u) {
            wcs[0] = (hdr >> 10u) & 3u;
            wcs[1] = (hdr >> 12u) & 3u;
            wcs[2] = (hdr >> 14u) & 3u;
            hw += 1u;
        } else {
            uint16_t esc = rxbin009_read_u16_at(data + (hw + 1u) * 2u);
            for (a = 0u; a < arity; a++) wcs[a] = (esc >> (2u * a)) & 3u;
            hw += 2u;
        }

        for (a = 0u; a < arity; a++) {
            bin_code *operand = &instructions[cur_word + a + 1u];
            OperandType otype = rxop_format_operand_type(format, a);
            RxGraphOperandKind gkind = rx_graph_operand_kind(opcode, (unsigned int)a);
            unsigned int wc = wcs[a];

            if (otype == OP_INT) {
                rxinteger sval;
                if (wc == 0u) {
                    sval = (rxinteger)(int16_t)rxbin009_read_u16_at(data + hw * 2u);
                    hw += 1u;
                } else if (wc == 1u) {
                    uint32_t w = (uint32_t)rxbin009_read_u16_at(data + hw * 2u) |
                                 ((uint32_t)rxbin009_read_u16_at(data + (hw + 1u) * 2u) << 16u);
                    sval = (rxinteger)(int32_t)w;
                    hw += 2u;
                } else {
                    uint64_t q = (uint64_t)rxbin009_read_u16_at(data + hw * 2u) |
                                 ((uint64_t)rxbin009_read_u16_at(data + (hw + 1u) * 2u) << 16u) |
                                 ((uint64_t)rxbin009_read_u16_at(data + (hw + 2u) * 2u) << 32u) |
                                 ((uint64_t)rxbin009_read_u16_at(data + (hw + 3u) * 2u) << 48u);
                    sval = (rxinteger)(int64_t)q;
                    hw += 4u;
                }
                operand->iconst = sval;
            } else {
                uint32_t uval;
                if (wc == 0u) {
                    uval = (uint32_t)rxbin009_read_u16_at(data + hw * 2u);
                    hw += 1u;
                } else {
                    uval = (uint32_t)rxbin009_read_u16_at(data + hw * 2u) |
                           ((uint32_t)rxbin009_read_u16_at(data + (hw + 1u) * 2u) << 16u);
                    hw += 2u;
                }

                if (gkind != RX_GRAPH_OPERAND_NONE) {
                    if (!rxbin009_graph_id_valid(graph, opcode, (unsigned int)a, uval)) {
                        goto error;
                    }
                    operand->index = (size_t)uval;
                } else if (rxbin009_pool_operand_type(otype)) {
                    if (!rxbin009_pool_operand_id_valid(pool, otype, uval)) goto error;
                    operand->index = pool->offsets[uval];
                    if (is_jtable && a == jtable_op && !pool->records[uval].pc_remapped) {
                        string_constant *jbin =
                            (string_constant *)(pool->shared->data + pool->offsets[uval]);
                        pool->records[uval].pc_remapped = 1u;
                        rxbin009_remap_jtable_blob((unsigned char *)jbin->string,
                                                   jbin->string_len,
                                                   hw_to_word,
                                                   hw_len);
                    }
                } else if (otype == OP_CHAR) {
                    if (uval > UCHAR_MAX) goto error;
                    operand->cconst = (char)(unsigned char)uval;
                } else if (otype == OP_ID) {
                    if ((size_t)uval >= hw_len || hw_to_word[uval] < 0 ||
                        (uint64_t)hw_to_word[uval] > SIZE_MAX) {
                        goto error;
                    }
                    operand->index = (size_t)hw_to_word[uval];
                } else {
                    if ((uint64_t)uval > SIZE_MAX) goto error;
                    operand->index = (size_t)uval;
                }
            }
        }
        cur_word += arity + 1u;
    }

    *instructions_out = instructions;
    *hw_to_word_out = hw_to_word;
    *hw_len_out = hw_len;
    return 1;

error:
    free(instructions);
    free(hw_to_word);
    return 0;
}

static int rxbin009_find_pool_id_by_native_offset(const rxbin009_pool_read *pool,
                                                  size_t offset,
                                                  uint32_t *id_out) {
    uint32_t lo = 0u;
    uint32_t hi = pool ? pool->record_count : 0u;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1u);
        if (pool->offsets[mid] < offset) lo = mid + 1u;
        else hi = mid;
    }
    if (pool && lo < pool->record_count && pool->offsets[lo] == offset) {
        *id_out = lo;
        return 1;
    }
    return 0;
}

static int rxbin009_remap_module_pool_pcs(const module_file *module,
                                          rxbin009_pool_read *pool,
                                          const int64_t *hw_to_word,
                                          size_t hw_len) {
    int cur;
    size_t steps;

    /* Remap PROC_CONST.start on module's proc_head chain from hw_pc to word_pc */
    cur = module->header.proc_head;
    steps = 0u;
    while (cur != -1) {
        uint32_t id;
        proc_constant *proc;
        if (steps++ > pool->record_count || cur < 0 ||
            !rxbin009_find_pool_id_by_native_offset(pool, (size_t)cur, &id) ||
            pool->records[id].type != PROC_CONST) return 0;
        proc = (proc_constant *)(pool->shared->data + pool->offsets[id]);
        if (!pool->records[id].pc_remapped) {
            pool->records[id].pc_remapped = 1u;
            if (proc->locals < 0) {
                if (proc->start != SIZE_MAX) return 0;
            } else if (proc->start != SIZE_MAX) {
                if (proc->start > hw_len || hw_to_word[proc->start] < 0 ||
                    (uint64_t)hw_to_word[proc->start] > SIZE_MAX) {
                    return 0;
                }
                proc->start = (size_t)hw_to_word[proc->start];
            }
        }
        cur = proc->next;
    }

    /* Remap meta_entry.address on module's meta_head chain from hw_pc to word_pc */
    cur = module->header.meta_head;
    steps = 0u;
    while (cur != -1) {
        uint32_t id;
        meta_entry *meta;
        if (steps++ > pool->record_count || cur < 0 ||
            !rxbin009_find_pool_id_by_native_offset(pool, (size_t)cur, &id) ||
            !rxbin009_is_metadata((enum const_pool_type)pool->records[id].type)) return 0;
        meta = (meta_entry *)(pool->shared->data + pool->offsets[id]);
        if (!pool->records[id].pc_remapped) {
            pool->records[id].pc_remapped = 1u;
            if (meta->address != SIZE_MAX) {
                if (meta->address > hw_len || hw_to_word[meta->address] < 0 ||
                    (uint64_t)hw_to_word[meta->address] > SIZE_MAX) {
                    return 0;
                }
                meta->address = (size_t)hw_to_word[meta->address];
            }
        }
        cur = meta->next;
    }
    return 1;
}

static int rxbin009_section_text(const rxbin009_section_view *section,
                                 uint64_t offset,
                                 uint64_t size,
                                 char **text) {
    const unsigned char *source;

    if (!section || !text || !size || size > (uint64_t)16u * 1024u * 1024u ||
        offset > section->size || size > (uint64_t)(section->size - (size_t)offset)) return 0;
    source = section->data + (size_t)offset;
    if (source[(size_t)size - 1u] != 0u ||
        memchr(source, 0, (size_t)size - 1u) != 0) return 0;
    *text = (char *)malloc((size_t)size);
    if (!*text) return 0;
    memcpy(*text, source, (size_t)size);
    return 1;
}

static int rxbin009_head_offset(const rxbin009_pool_read *pool,
                                uint32_t id,
                                rxbin009_ref_kind kind,
                                int *offset) {
    size_t native_offset;

    if (!offset) return 0;
    if (id == RXBIN009_NONE) {
        *offset = -1;
        return 1;
    }
    if (!rxbin009_id_offset_kind(pool, id, kind, 0, &native_offset)) return 0;
    if (native_offset > INT_MAX) return 0;
    *offset = (int)native_offset;
    return 1;
}

typedef struct rxbin009_resolved_view {
    rxbin009_pool_read *pools;
    uint32_t pool_count;
    bin_code *instructions;
    module_file module;
    size_t native_size;
} rxbin009_resolved_view;

static void rxbin009_free_resolved_view(rxbin009_resolved_view *view) {
    if (!view) return;
    free(view->instructions);
    rxbin009_free_pool_reads(view->pools, view->pool_count);
    memset(view, 0, sizeof(*view));
}

static int rxbin009_materialize_resolved(
        const rxbin_resolved_module *input, rxbin009_resolved_view *view,
        size_t *reserved_bytes) {
    rxbin009_section_view constants, metadata;
    rxbin009_pool_read *pools = NULL;
    uint32_t pool_count = 0u, maximum_records, id;
    module_file module;
    bin_code *instructions = NULL;
    size_t words, at, total, native_size = 0u;
    int status = 1;

    rxbin009_clear_error();
    memset(view, 0, sizeof(*view));
    if (reserved_bytes) *reserved_bytes = 0u;
    if (!input || !input->name || input->name_size > 16u * 1024u * 1024u ||
        memchr(input->name, 0, input->name_size) ||
        input->name[input->name_size] != 0 || input->globals < 0 ||
        input->cells_size % 8u || (input->cells_size && !input->cells) ||
        !input->constants || !input->metadata ||
        input->constants_size < 16u || input->metadata_size < 16u ||
        input->constants_size > SIZE_MAX - input->metadata_size) goto done;
    total = input->constants_size + input->metadata_size;
    if (input->cells_size > input->output_limit || total > input->output_limit) {
        status = 2; goto done;
    }
    if (total / 24u > UINT32_MAX) goto done;
    maximum_records = (uint32_t)(total / 24u);
    memset(&constants, 0, sizeof(constants));
    memset(&metadata, 0, sizeof(metadata));
    constants.data = input->constants; constants.size = input->constants_size;
    metadata.data = input->metadata; metadata.size = input->metadata_size;
    if (!rxbin009_parse_record_section(&constants, "RXC9", 0, 1u,
                                       maximum_records, &pools, &pool_count) ||
        !rxbin009_parse_record_section(&metadata, "RXD9", 1, 1u,
                                       maximum_records, &pools, &pool_count) ||
        pool_count != 1u) goto done;
    for (id = 0u; id < pools[0].record_count; id++) {
        size_t width;
        if (!pools[0].records[id].present) goto done;
        width = rxbin009_native_size(&pools[0].records[id]);
        if (!width) goto done;
        if (width > input->output_limit - native_size) { status = 2; goto done; }
        native_size += width;
    }
    if (input->cells_size > input->output_limit - native_size) { status = 2; goto done; }
    native_size += input->cells_size;
    if (reserved_bytes) *reserved_bytes = native_size;
    if (!rxbin009_materialize_pool(&pools[0])) goto done;
    words = input->cells_size / 8u;
    instructions = words ? (bin_code *)calloc(words, sizeof(*instructions)) : NULL;
    if (words && !instructions) { status = 2; goto done; }
    at = 0u;
    while (at < words) {
        uint32_t opcode = rxbin009_read_u32_at(input->cells + at * 8u);
        uint32_t count = rxbin009_read_u32_at(input->cells + at * 8u + 4u);
        OpFormat format;
        size_t operand;
        if (opcode >= OP_MAX_INSTRUCTIONS || rxbin009_retired_opcode((int)opcode)) goto done;
        format = rxbin_opcode_format((int)opcode);
        if (count != rxop_format_operand_count(format) || count >= words - at ||
            count > INT_MAX) goto done;
        instructions[at].instruction.opcode = (int)opcode;
        instructions[at].instruction.no_ops = (int)count;
        for (operand = 0u; operand < count; operand++) {
            uint64_t value = rxbin009_read_u64_at(input->cells + (at + operand + 1u) * 8u);
            OperandType kind = rxop_format_operand_type(format, operand);
            bin_code *cell = &instructions[at + operand + 1u];
            if (rxbin009_pool_operand_type(kind)) {
                if (value > UINT32_MAX ||
                    !rxbin009_pool_operand_id_valid(&pools[0], kind, (uint32_t)value)) goto done;
                cell->index = pools[0].offsets[(uint32_t)value];
            } else if (kind == OP_INT) {
                memcpy(&cell->iconst, &value, sizeof(cell->iconst));
            } else if (kind == OP_CHAR) {
                if (value > UCHAR_MAX) goto done;
                cell->cconst = (char)(unsigned char)value;
            } else {
                if (value > SIZE_MAX) goto done;
                cell->index = (size_t)value;
            }
        }
        at += (size_t)count + 1u;
    }
    init_module(&module);
    module.name = (char *)input->name; module.description = (char *)input->name;
    module.header.name_size = input->name_size + 1u;
    module.header.description_size = input->name_size + 1u;
    module.header.globals = input->globals;
    module.header.instruction_size = words;
    module.header.constant_size = pools[0].shared->size;
    module.instructions = instructions; module.constant = pools[0].shared->data;
    if (!rxbin009_head_offset(&pools[0], input->procedure_head,
                              RXBIN009_REF_PROCEDURE, &module.header.proc_head) ||
        !rxbin009_head_offset(&pools[0], input->exposure_head,
                              RXBIN009_REF_EXPOSE, &module.header.expose_head) ||
        !rxbin009_head_offset(&pools[0], input->metadata_head,
                              RXBIN009_REF_METADATA, &module.header.meta_head)) goto done;
    view->pools = pools; view->pool_count = pool_count;
    view->instructions = instructions; view->module = module;
    view->native_size = native_size;
    pools = NULL; pool_count = 0u; instructions = NULL;
    status = 0;
done:
    free(instructions);
    rxbin009_free_pool_reads(pools, pool_count);
    if (status) {
        if (status == 2 && reserved_bytes && input) *reserved_bytes = input->output_limit;
        if (!rxbin009_error[0]) rxbin009_set_error(status == 2
            ? "RXBIN_LIMIT: resolved materialization exceeds the explicit byte limit"
            : "RXBIN resolved module has invalid records, IDs or physical cells");
    }
    return status;
}

int rxbin_validate_resolved_module(const rxbin_resolved_module *input,
                                   size_t *reserved_bytes) {
    rxbin009_resolved_view view;
    int status = rxbin009_materialize_resolved(input, &view, reserved_bytes);
    if (status && rxbin_last_error() &&
        !strncmp(rxbin_last_error(), "RXBIN_LIMIT:", 12u)) status = 2;
    if (status == 2 && reserved_bytes && input)
        *reserved_bytes = input->output_limit;
    rxbin009_free_resolved_view(&view);
    return status;
}

int rxbin_encode_resolved_module(const rxbin_resolved_module *input,
                                 rxbin_byte_buffer *output,
                                 size_t *reserved_bytes) {
    rxbin009_resolved_view view;
    module_file *modules[1];
    int status;
    if (!output) {
        rxbin009_clear_error();
        if (reserved_bytes) *reserved_bytes = 0u;
        rxbin009_set_error("RXBIN resolved output owner is null");
        return 1;
    }
    rxbin_byte_buffer_init(output);
    status = rxbin009_materialize_resolved(input, &view, reserved_bytes);
    if (!status) {
        modules[0] = &view.module;
        status = rxbin009_encode_modules(modules, 1u, NULL, NULL, output,
                                         input->output_limit - view.native_size);
        if (!status && reserved_bytes)
            *reserved_bytes = view.native_size + output->size;
    }
    if (status && rxbin_last_error() &&
        !strncmp(rxbin_last_error(), "RXBIN_LIMIT:", 12u)) status = 2;
    if (status) {
        rxbin_byte_buffer_free(output);
        if (status == 2 && reserved_bytes && input)
            *reserved_bytes = input->output_limit;
        if (!rxbin009_error[0]) rxbin009_set_error(status == 2
            ? "RXBIN_LIMIT: resolved materialization exceeds the explicit byte limit"
            : "RXBIN resolved module has invalid records, IDs or physical cells");
    }
    rxbin009_free_resolved_view(&view);
    return status;
}

static int rxbin009_parse_modules(const rxbin009_section_view *module_section,
                                  const rxbin009_section_view *instruction_section,
                                  uint32_t expected_module_count,
                                  rxbin009_pool_read *pools,
                                  uint32_t pool_count,
                                  RxGraph *graph,
                                  rxbin009_image_state **state_out) {
    rxbin009_image_state *state;
    uint32_t schema;
    uint32_t module_count;
    uint32_t declared_pool_count;
    uint32_t i;
    size_t record_bytes;

    if (!state_out || !module_section || module_section->size < 16u ||
        !instruction_section || instruction_section->size < 8u ||
        memcmp(module_section->data, "RXM9", 4u) != 0 ||
        memcmp(instruction_section->data, "RXQ9", 4u) != 0) return 0;
    schema = rxbin009_read_u32_at(module_section->data + 4u);
    module_count = rxbin009_read_u32_at(module_section->data + 8u);
    declared_pool_count = rxbin009_read_u32_at(module_section->data + 12u);
    if (schema != 1u || module_count != expected_module_count ||
        declared_pool_count != pool_count ||
        rxbin009_read_u32_at(instruction_section->data + 4u) != 1u ||
        (uint64_t)module_count * 88u > module_section->size - 16u) return 0;
    record_bytes = (size_t)module_count * 88u;
    if (module_section->size < 16u + record_bytes) return 0;
    state = (rxbin009_image_state *)calloc(1u, sizeof(*state));
    if (!state) return 0;
    state->modules = (module_file **)calloc(module_count, sizeof(*state->modules));
    if (!state->modules) {
        free(state);
        return 0;
    }
    state->module_count = module_count;
    for (i = 0u; i < module_count; i++) {
        const unsigned char *record;
        uint64_t name_offset;
        uint64_t name_size;
        uint64_t description_offset;
        uint64_t description_size;
        uint64_t instruction_offset;
        uint64_t instruction_size;
        uint64_t instruction_words;
        uint32_t pool_index;
        uint32_t flags;
        uint32_t globals;
        uint32_t proc_head;
        uint32_t expose_head;
        uint32_t meta_head;
        module_file *module;
        int64_t *hw_to_word = 0;
        size_t hw_len = 0u;

        record = module_section->data + 16u + (size_t)i * 88u;
        name_offset = rxbin009_read_u64_at(record);
        name_size = rxbin009_read_u64_at(record + 8u);
        description_offset = rxbin009_read_u64_at(record + 16u);
        description_size = rxbin009_read_u64_at(record + 24u);
        instruction_offset = rxbin009_read_u64_at(record + 32u);
        instruction_size = rxbin009_read_u64_at(record + 40u);
        instruction_words = rxbin009_read_u64_at(record + 48u);
        pool_index = rxbin009_read_u32_at(record + 56u);
        flags = rxbin009_read_u32_at(record + 60u);
        globals = rxbin009_read_u32_at(record + 64u);
        proc_head = rxbin009_read_u32_at(record + 68u);
        expose_head = rxbin009_read_u32_at(record + 72u);
        meta_head = rxbin009_read_u32_at(record + 76u);
        if (rxbin009_read_u64_at(record + 80u) != 0u || flags & ~1u ||
            pool_index >= pool_count || instruction_offset < 8u ||
            (instruction_offset & 1u) != 0u || (instruction_size & 1u) != 0u ||
            instruction_offset > instruction_section->size ||
            instruction_size > (uint64_t)(instruction_section->size -
                                            (size_t)instruction_offset) ||
            instruction_words > SIZE_MAX) goto error;
        module = (module_file *)calloc(1u, sizeof(*module));
        if (!module) goto error;
        init_module(module);
        module->fromfile = 1u;
        module->native = (unsigned char)(flags & 1u);
        module->graph_operands = 1u;
        module->semantic_module_index = i;
        module->header.record_type = module_count > 1u
            ? RXBIN_RECORD_MODULE_SHARED : RXBIN_RECORD_MODULE_LOCAL;
        module->header.globals = (int)(int32_t)globals;
        module->header.instruction_size = (size_t)instruction_words;
        module->header.instruction_stored_size = (size_t)instruction_size;
        module->header.constant_size = pools[pool_index].shared->size;
        module->header.constant_stored_size = pools[pool_index].shared->stored_size;
        if (!rxbin009_section_text(module_section, name_offset, name_size, &module->name) ||
            !rxbin009_section_text(module_section,
                                   description_offset,
                                   description_size,
                                   &module->description) ||
            !rxbin009_head_offset(&pools[pool_index], proc_head,
                                  RXBIN009_REF_PROCEDURE,
                                  &module->header.proc_head) ||
            !rxbin009_head_offset(&pools[pool_index], expose_head,
                                  RXBIN009_REF_EXPOSE,
                                  &module->header.expose_head) ||
            !rxbin009_head_offset(&pools[pool_index], meta_head,
                                  RXBIN009_REF_METADATA,
                                  &module->header.meta_head) ||
            !rxbin009_decode_instructions(instruction_section->data +
                                              (size_t)instruction_offset,
                                          (size_t)instruction_size,
                                          (size_t)instruction_words,
                                          &pools[pool_index],
                                          graph,
                                          (bin_code **)&module->instructions,
                                          &hw_to_word,
                                          &hw_len) ||
            !rxbin009_remap_module_pool_pcs(module,
                                            &pools[pool_index],
                                            hw_to_word,
                                            hw_len)) {
            free(hw_to_word);
            free_module(module);
            goto error;
        }
        free(hw_to_word);
        module->header.name_size = (size_t)name_size;
        module->header.description_size = (size_t)description_size;
        module->constant = pools[pool_index].shared->data;
        module->shared_constant_pool = pools[pool_index].shared;
        module->shared_constant_pool->refcount++;
        module->semantic_graph = graph;
        rx_graph_retain(graph);
        state->modules[i] = module;
    }
    for (i = 0u; i < pool_count; i++) {
        if (!pools[i].shared || pools[i].shared->refcount <= 1u) goto error;
    }
    *state_out = state;
    return 1;

error:
    for (i = 0u; i < state->module_count; i++) free_module(state->modules[i]);
    free(state->modules);
    free(state);
    return 0;
}

static void rxbin009_free_image_state(rxbin009_image_state *state) {
    size_t i;

    if (!state) return;
    for (i = 0u; i < state->module_count; i++) free_module(state->modules[i]);
    free(state->modules);
    free(state);
}

static int rxbin009_parse_image(const unsigned char *image,
                                size_t image_size,
                                rxbin009_image_state **state_out) {
    rxbin009_section_view sections[RXBIN009_SECTION_COUNT];
    uint64_t declared_file_size;
    uint64_t directory_offset;
    uint32_t format_flags;
    uint32_t section_count;
    uint32_t module_count;
    size_t previous_end;
    uint32_t i;
    uint32_t constant_records;
    uint32_t metadata_records;
    uint64_t total_records;
    rxbin009_pool_read *pools;
    uint32_t pool_count;
    RxGraph *graph;
    char *graph_error;
    rxbin009_image_state *state;

    if (state_out) *state_out = 0;
    if (!state_out || !image || image_size < RXBIN009_HEADER_SIZE ||
        memcmp(image, RXBIN009_MAGIC, 8u) != 0 ||
        rxbin009_read_u32_at(image + 8u) != RXBIN009_HEADER_SIZE ||
        !rxbin009_zero_bytes(image + 40u, 24u)) return 0;
    format_flags = rxbin009_read_u32_at(image + 12u);
    if ((format_flags & ~RXBIN009_FLAG_STRIPPED) != 0u) {
        rxbin009_set_error("RXBIN 009 header has unsupported format flags 0x%08x",
                           (unsigned int)format_flags);
        return 0;
    }
    declared_file_size = rxbin009_read_u64_at(image + 16u);
    section_count = rxbin009_read_u32_at(image + 24u);
    module_count = rxbin009_read_u32_at(image + 28u);
    directory_offset = rxbin009_read_u64_at(image + 32u);
    if (declared_file_size != image_size || section_count != RXBIN009_SECTION_COUNT ||
        !module_count || directory_offset != RXBIN009_HEADER_SIZE ||
        directory_offset > image_size ||
        RXBIN009_SECTION_COUNT >
            (image_size - (size_t)directory_offset) / RXBIN009_DIRECTORY_ENTRY_SIZE) return 0;
    memset(sections, 0, sizeof(sections));
    pools = 0;
    pool_count = 0u;
    graph = 0;
    graph_error = 0;
    state = 0;
    previous_end = RXBIN009_HEADER_SIZE +
                   RXBIN009_SECTION_COUNT * RXBIN009_DIRECTORY_ENTRY_SIZE;
    for (i = 0u; i < RXBIN009_SECTION_COUNT; i++) {
        const unsigned char *row;
        uint32_t kind;
        uint32_t flags;
        uint32_t alignment;
        uint32_t reserved;
        uint64_t offset;
        uint64_t stored_size;
        uint64_t expanded_size;

        row = image + (size_t)directory_offset +
              (size_t)i * RXBIN009_DIRECTORY_ENTRY_SIZE;
        kind = rxbin009_read_u32_at(row);
        flags = rxbin009_read_u32_at(row + 4u);
        alignment = rxbin009_read_u32_at(row + 8u);
        reserved = rxbin009_read_u32_at(row + 12u);
        offset = rxbin009_read_u64_at(row + 16u);
        stored_size = rxbin009_read_u64_at(row + 24u);
        expanded_size = rxbin009_read_u64_at(row + 32u);
        if (kind != i + 1u ||
            (flags & ~RXBIN009_SECTION_LZSS) ||
            alignment != 8u || reserved ||
            offset > SIZE_MAX || stored_size > SIZE_MAX || expanded_size > SIZE_MAX ||
            (offset & 7u) ||
            offset < previous_end || offset > image_size ||
            stored_size > image_size - (size_t)offset ||
            !rxbin009_zero_bytes(image + previous_end,
                                 (size_t)offset - previous_end)) goto error;
        if (flags & RXBIN009_SECTION_LZSS) {
            if (!stored_size || stored_size >= expanded_size ||
                (stored_size <= UINT64_MAX / RXBIN009_LZSS_MAX_MATCH &&
                 expanded_size > stored_size * RXBIN009_LZSS_MAX_MATCH)) goto error;
            sections[i].owned_data = (unsigned char *)malloc((size_t)expanded_size);
            if (!sections[i].owned_data) {
                rxbin009_set_error("out of memory expanding RXBIN 009 section %lu",
                                   (unsigned long)kind);
                goto error;
            }
            if (!rxbin009_lzss_decompress(image + (size_t)offset,
                                          (size_t)stored_size,
                                          sections[i].owned_data,
                                          (size_t)expanded_size)) {
                rxbin009_set_error("RXBIN 009 section %lu has invalid compressed data",
                                   (unsigned long)kind);
                goto error;
            }
            sections[i].data = sections[i].owned_data;
            sections[i].size = (size_t)expanded_size;
        } else {
            if (stored_size != expanded_size) goto error;
            sections[i].data = image + (size_t)offset;
            sections[i].size = (size_t)stored_size;
        }
        previous_end = (size_t)offset + (size_t)stored_size;
    }
    if (previous_end != image_size || sections[RXBIN009_SECTION_CONSTANTS - 1u].size < 16u ||
        sections[RXBIN009_SECTION_METADATA - 1u].size < 16u) goto error;
    constant_records = rxbin009_read_u32_at(
        sections[RXBIN009_SECTION_CONSTANTS - 1u].data + 12u);
    metadata_records = rxbin009_read_u32_at(
        sections[RXBIN009_SECTION_METADATA - 1u].data + 12u);
    total_records = (uint64_t)constant_records + metadata_records;
    if (total_records > UINT32_MAX) goto error;

    graph = rx_graph_deserialize_sections(
        sections[RXBIN009_SECTION_GRAPH_FACTS - 1u].data,
        sections[RXBIN009_SECTION_GRAPH_FACTS - 1u].size,
        sections[RXBIN009_SECTION_GRAPH_INDEXES - 1u].data,
        sections[RXBIN009_SECTION_GRAPH_INDEXES - 1u].size,
        &graph_error);
    if (!graph) {
        rxbin009_set_error("RXBIN 009 semantic graph is invalid: %s",
                           graph_error ? graph_error : "unknown graph error");
        free(graph_error);
        graph_error = 0;
        goto error;
    }
    free(graph_error);
    graph_error = 0;
    if (!rxbin009_parse_record_section(
            &sections[RXBIN009_SECTION_CONSTANTS - 1u],
            "RXC9",
            0,
            module_count,
            (uint32_t)total_records,
            &pools,
            &pool_count) ||
        !rxbin009_parse_record_section(
            &sections[RXBIN009_SECTION_METADATA - 1u],
            "RXD9",
            1,
            module_count,
            (uint32_t)total_records,
            &pools,
            &pool_count)) {
        if (!rxbin009_error[0])
            rxbin009_set_error("RXBIN 009 constant or metadata record section is invalid");
        goto error;
    }
    for (i = 0u; i < pool_count; i++) {
        if (!rxbin009_materialize_pool(&pools[i])) goto error;
    }
    if (!rxbin009_parse_modules(&sections[RXBIN009_SECTION_MODULES - 1u],
                                &sections[RXBIN009_SECTION_INSTRUCTIONS - 1u],
                                module_count,
                                pools,
                                pool_count,
                                graph,
                                &state)) {
        if (!rxbin009_error[0])
            rxbin009_set_error("RXBIN 009 module directory or instructions are invalid");
        goto error;
    }
    rxbin009_free_pool_reads(pools, pool_count);
    rx_graph_release(&graph);
    rxbin009_free_section_views(sections);
    *state_out = state;
    return 1;

error:
    free(graph_error);
    rxbin009_free_image_state(state);
    rxbin009_free_pool_reads(pools, pool_count);
    rx_graph_release(&graph);
    rxbin009_free_section_views(sections);
    if (!rxbin009_error[0]) rxbin009_set_error("RXBIN 009 container validation failed");
    return 0;
}

static int rxbin009_load_reader_image(rxbin_reader *reader) {
    unsigned char header[RXBIN009_HEADER_SIZE];
    unsigned char *image;
    uint64_t declared_size;
    size_t available;
    size_t read_size;

    if (!reader) return -1;
    rxbin009_clear_error();
    if (reader->from_memory) {
        if (!reader->buffer_cursor || !*reader->buffer_cursor ||
            !reader->buffer_end || *reader->buffer_cursor > reader->buffer_end) return -1;
        available = (size_t)(reader->buffer_end - *reader->buffer_cursor);
        if (!available) return 1;
        if (available < 8u) {
            rxbin009_set_error("RXBIN 009 memory image has a truncated magic");
            return -1;
        }
        if (memcmp(*reader->buffer_cursor, RXBIN009_MAGIC, 8u) != 0) {
            if (memcmp(*reader->buffer_cursor, BIN_HEADER, 5u) == 0) {
                rxbin009_set_error("unsupported RXBIN version '%.3s' (expected " BIN_VERSION ")",
                                   *reader->buffer_cursor + 5);
            } else {
                rxbin009_set_error("invalid RXBIN 009 magic");
            }
            return 2;
        }
        if (available < RXBIN009_HEADER_SIZE) {
            rxbin009_set_error("RXBIN 009 memory image has a truncated header");
            return -1;
        }
        declared_size = rxbin009_read_u64_at(
            (const unsigned char *)*reader->buffer_cursor + 16u);
        if (declared_size < RXBIN009_HEADER_SIZE ||
            declared_size > available || declared_size > SIZE_MAX) {
            rxbin009_set_error("RXBIN 009 memory image has an invalid file size");
            return -1;
        }
        image = (unsigned char *)malloc((size_t)declared_size);
        if (!image) {
            rxbin009_set_error("out of memory reading RXBIN 009 image");
            return -1;
        }
        memcpy(image, *reader->buffer_cursor, (size_t)declared_size);
        *reader->buffer_cursor += (size_t)declared_size;
    } else {
        if (!reader->file) return -1;
        read_size = fread(header, 1u, sizeof(header), reader->file);
        if (!read_size && feof(reader->file)) return 1;
        if (read_size < sizeof(header)) {
            rxbin009_set_error("RXBIN 009 file has a truncated header");
            return -1;
        }
        if (memcmp(header, RXBIN009_MAGIC, 8u) != 0) {
            if (memcmp(header, BIN_HEADER, 5u) == 0) {
                rxbin009_set_error("unsupported RXBIN version '%.3s' (expected " BIN_VERSION ")",
                                   (const char *)header + 5);
            } else {
                rxbin009_set_error("invalid RXBIN 009 magic");
            }
            return 2;
        }
        declared_size = rxbin009_read_u64_at(header + 16u);
        if (declared_size < sizeof(header) || declared_size > SIZE_MAX) {
            rxbin009_set_error("RXBIN 009 file has an invalid file size");
            return -1;
        }
        {
            long current_position;
            current_position = ftell(reader->file);
            if (current_position >= 0 && fseek(reader->file, 0, SEEK_END) == 0) {
                long end_position;
                int restore_failed;
                end_position = ftell(reader->file);
                restore_failed = fseek(reader->file, current_position, SEEK_SET) != 0;
                if (restore_failed || end_position < current_position ||
                    declared_size - sizeof(header) >
                        (uint64_t)(end_position - current_position)) {
                    rxbin009_set_error("RXBIN 009 file is shorter than its declared size");
                    return -1;
                }
            }
        }
        image = (unsigned char *)malloc((size_t)declared_size);
        if (!image) {
            rxbin009_set_error("out of memory reading RXBIN 009 image");
            return -1;
        }
        memcpy(image, header, sizeof(header));
        read_size = (size_t)declared_size - sizeof(header);
        if (read_size && fread(image + sizeof(header), 1u, read_size, reader->file) != read_size) {
            free(image);
            rxbin009_set_error("RXBIN 009 file is shorter than its declared size");
            return -1;
        }
    }
    if (!rxbin009_parse_image(image,
                              (size_t)declared_size,
                              (rxbin009_image_state **)&reader->image_state)) {
        free(image);
        return -1;
    }
    free(image);
    reader->next_module = 0u;
    return 0;
}

void rxbin_reader_init_file(rxbin_reader *reader, FILE *inFile) {
    if (!reader) return;
    memset(reader, 0, sizeof(*reader));
    reader->file = inFile;
}

void rxbin_reader_init_mem(rxbin_reader *reader,
                           char **in_buffer,
                           const char *end_of_buffer) {
    if (!reader) return;
    memset(reader, 0, sizeof(*reader));
    reader->from_memory = 1u;
    reader->buffer_cursor = in_buffer;
    reader->buffer_end = end_of_buffer;
}

void rxbin_reader_close(rxbin_reader *reader) {
    if (!reader) return;
    rxbin009_free_image_state((rxbin009_image_state *)reader->image_state);
    memset(reader, 0, sizeof(*reader));
}

int rxbin_reader_next_module(rxbin_reader *reader, module_file **module) {
    rxbin009_image_state *state;
    int rc;

    if (!reader || !module) return -1;
    *module = 0;
    state = (rxbin009_image_state *)reader->image_state;
    if (state && reader->next_module >= state->module_count) {
        rxbin009_free_image_state(state);
        reader->image_state = 0;
        reader->next_module = 0u;
    }
    if (!reader->image_state) {
        rc = rxbin009_load_reader_image(reader);
        if (rc != 0) return rc;
    }
    state = (rxbin009_image_state *)reader->image_state;
    if (reader->next_module >= state->module_count) return 1;
    *module = state->modules[reader->next_module];
    state->modules[reader->next_module] = 0;
    reader->next_module++;
    return 0;
}

typedef struct rxbin009_file_reader_state {
    FILE *file;
    rxbin_reader reader;
    struct rxbin009_file_reader_state *next;
} rxbin009_file_reader_state;

typedef struct rxbin009_mem_reader_state {
    char **cursor_ref;
    rxbin_reader reader;
    struct rxbin009_mem_reader_state *next;
} rxbin009_mem_reader_state;

static rxbin009_file_reader_state *rxbin009_file_readers;
static rxbin009_mem_reader_state *rxbin009_mem_readers;

static void rxbin009_close_file_reader(FILE *file) {
    rxbin009_file_reader_state **link;

    link = &rxbin009_file_readers;
    while (*link) {
        if ((*link)->file == file) {
            rxbin009_file_reader_state *state;
            state = *link;
            *link = state->next;
            rxbin_reader_close(&state->reader);
            free(state);
            return;
        }
        link = &(*link)->next;
    }
}

static void rxbin009_close_mem_reader(char **cursor_ref) {
    rxbin009_mem_reader_state **link;

    link = &rxbin009_mem_readers;
    while (*link) {
        if ((*link)->cursor_ref == cursor_ref) {
            rxbin009_mem_reader_state *state;
            state = *link;
            *link = state->next;
            rxbin_reader_close(&state->reader);
            free(state);
            return;
        }
        link = &(*link)->next;
    }
}

int read_module(module_file **module, FILE *inFile) {
    rxbin009_file_reader_state *state;
    int rc;

    if (!module || !inFile) return -1;
    state = rxbin009_file_readers;
    while (state && state->file != inFile) state = state->next;
    if (!state) {
        state = (rxbin009_file_reader_state *)calloc(1u, sizeof(*state));
        if (!state) return -1;
        state->file = inFile;
        rxbin_reader_init_file(&state->reader, inFile);
        state->next = rxbin009_file_readers;
        rxbin009_file_readers = state;
    }
    rc = rxbin_reader_next_module(&state->reader, module);
    if (rc != 0) rxbin009_close_file_reader(inFile);
    return rc;
}

int read_module_mem(module_file **module,
                    char **in_buffer,
                    const char *end_of_buffer) {
    rxbin009_mem_reader_state *state;
    int rc;

    if (!module || !in_buffer) return -1;
    state = rxbin009_mem_readers;
    while (state && state->cursor_ref != in_buffer) state = state->next;
    if (!state) {
        state = (rxbin009_mem_reader_state *)calloc(1u, sizeof(*state));
        if (!state) return -1;
        state->cursor_ref = in_buffer;
        rxbin_reader_init_mem(&state->reader, in_buffer, end_of_buffer);
        state->next = rxbin009_mem_readers;
        rxbin009_mem_readers = state;
    }
    state->reader.buffer_end = end_of_buffer;
    rc = rxbin_reader_next_module(&state->reader, module);
    if (rc != 0) rxbin009_close_mem_reader(in_buffer);
    return rc;
}
