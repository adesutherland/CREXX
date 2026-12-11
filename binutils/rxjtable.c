/* cREXX License (MIT) */

#include "rxjtable.h"

#include <stdlib.h>

static uint16_t read_u16le(const unsigned char *bytes) {
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8u));
}

static uint32_t read_u32le(const unsigned char *bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8u) |
           ((uint32_t)bytes[2] << 16u) | ((uint32_t)bytes[3] << 24u);
}

static int range_valid(size_t total, size_t offset, size_t length) {
    return offset <= total && length <= total - offset;
}

static int compare_offsets(const void *left, const void *right) {
    const uint32_t a = *(const uint32_t *)left;
    const uint32_t b = *(const uint32_t *)right;
    return (a > b) - (a < b);
}

int rx_jtable_visit_acph(const unsigned char *payload, size_t payload_length,
                        size_t instruction_count, rx_jtable_case_visitor visit,
                        void *context) {
    if (!payload || !visit || payload_length < RX_JTABLE_ACPH_HEADER_SIZE ||
        payload[0] != RX_JTABLE_ALG_ACPH ||
        read_u16le(payload + 2u) != RX_JTABLE_ACPH_HEADER_SIZE) return 0;

    const uint32_t case_count = read_u32le(payload + 8u);
    if (!case_count ||
        case_count > (payload_length - RX_JTABLE_ACPH_HEADER_SIZE) / RX_JTABLE_ACPH_LEAF_SIZE)
        return 0;

    /* Visited offsets grow up from the start and pending nodes down from the
     * end. The case count bounds both, including a walk through a cycle. */
    const size_t capacity = (size_t)case_count + 1u;
    uint32_t *nodes = malloc(capacity * sizeof(*nodes));
    if (!nodes) return 0;

    size_t visited = 0;
    size_t pending = capacity;
    size_t found = 0;
    nodes[--pending] = read_u32le(payload + 12u);
    while (pending < capacity) {
        const size_t node_offset = nodes[pending++];
        if (node_offset < RX_JTABLE_ACPH_HEADER_SIZE ||
            !range_valid(payload_length, node_offset, RX_JTABLE_ACPH_NODE_SIZE)) goto invalid;
        nodes[visited++] = (uint32_t)node_offset;

        const unsigned char *node = payload + node_offset;
        const uint16_t slot_count = read_u16le(node + 4u);
        const uint8_t prime = node[6];
        if (!slot_count || slot_count > RX_JTABLE_ACPH_SYMBOL_COUNT ||
            (slot_count != RX_JTABLE_ACPH_SYMBOL_COUNT && !prime) ||
            !range_valid(payload_length, node_offset, RX_JTABLE_ACPH_NODE_SIZE +
                         (size_t)slot_count * RX_JTABLE_ACPH_SLOT_SIZE)) goto invalid;

        for (size_t i = 0; i < slot_count; i++) {
            const unsigned char *slot = node + RX_JTABLE_ACPH_NODE_SIZE +
                                        i * RX_JTABLE_ACPH_SLOT_SIZE;
            const unsigned char kind = slot[2];
            if (kind == RX_JTABLE_ACPH_SLOT_EMPTY) continue;
            const uint16_t symbol = read_u16le(slot);
            if (symbol > RX_JTABLE_ACPH_END_SYMBOL ||
                rx_jtable_acph_hash(symbol, prime, slot_count) != i) goto invalid;

            const uint32_t value_offset = read_u32le(slot + 4u);
            if (value_offset < RX_JTABLE_ACPH_HEADER_SIZE) goto invalid;
            if (kind == RX_JTABLE_ACPH_SLOT_CHILD) {
                if (pending == visited) goto invalid;
                nodes[--pending] = value_offset;
            } else if (kind == RX_JTABLE_ACPH_SLOT_LEAF) {
                if (found == case_count ||
                    !range_valid(payload_length, value_offset, RX_JTABLE_ACPH_LEAF_SIZE)) goto invalid;
                const unsigned char *leaf = payload + value_offset;
                const uint32_t key_offset = read_u32le(leaf);
                const uint32_t key_length = read_u32le(leaf + 4u);
                const uint32_t target = read_u32le(leaf + 8u);
                if (!range_valid(payload_length, key_offset, key_length) ||
                    target >= instruction_count ||
                    !visit(context, payload + key_offset, key_length, target)) goto invalid;
                found++;
            } else {
                goto invalid;
            }
        }
    }

    if (found != case_count) goto invalid;
    /* Detect multiple references to a node without scanning the visited list
     * on every edge. The walk preserves the disassembler's case order. */
    qsort(nodes, visited, sizeof(*nodes), compare_offsets);
    for (size_t i = 1; i < visited; i++) {
        if (nodes[i - 1] == nodes[i]) goto invalid;
    }
    free(nodes);
    return 1;

invalid:
    free(nodes);
    return 0;
}
