/* cREXX License (MIT), Copyright (c) 2026 the cREXX contributors. */
#include "rxvmmetaindex.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct rxvm_meta_address {
    size_t address;
    int first;
    int last_source;
} rxvm_meta_address;

struct rxvm_meta_index {
    const module *owner;
    const unsigned char *pool;
    size_t pool_size;
    size_t instruction_size;
    int head;
    size_t count;
    rxvm_meta_address groups[1];
};

static int rxvm_meta_header(const module *owner, int offset, meta_entry *entry) {
    size_t remaining;
    if (offset < 0 || (size_t)offset > owner->segment.const_size) return 0;
    remaining = owner->segment.const_size - (size_t)offset;
    if (remaining < sizeof(*entry)) return 0;
    memcpy(entry, owner->segment.const_pool + (size_t)offset, sizeof(*entry));
    return entry->base.size_in_pool >= sizeof(*entry) &&
           entry->base.size_in_pool <= remaining &&
           entry->address <= owner->segment.inst_size;
}

rxvm_meta_index *rxvm_meta_index_build(module *owner) {
    rxvm_meta_index *index;
    meta_entry entry;
    size_t visits = 0u, groups = 0u, last = 0u, limit, bytes, used;
    int offset, previous = -1, last_source = -1;

    if (!owner || !owner->segment.const_pool || owner->meta_head == -1) return NULL;
    limit = owner->segment.const_size / sizeof(meta_entry);
    offset = owner->meta_head;
    while (offset != -1) {
        if (visits >= limit || !rxvm_meta_header(owner, offset, &entry) ||
            entry.prev != previous || (visits && entry.address < last)) return NULL;
        if (!visits || entry.address != last) ++groups;
        ++visits; last = entry.address; previous = offset; offset = entry.next;
    }
    if (!groups || groups > (SIZE_MAX - offsetof(rxvm_meta_index, groups)) /
                             sizeof(rxvm_meta_address)) return NULL;
    bytes = offsetof(rxvm_meta_index, groups) + groups * sizeof(rxvm_meta_address);
    index = rxvm_memory_calloc_bytes(owner->memory_worker, 1u, bytes);
    if (!index) return NULL;
    index->owner = owner; index->pool = owner->segment.const_pool;
    index->pool_size = owner->segment.const_size;
    index->instruction_size = owner->segment.inst_size;
    index->head = owner->meta_head;
    offset = owner->meta_head; visits = 0u; used = 0u; previous = -1;
    while (offset != -1) {
        if (visits >= limit || !rxvm_meta_header(owner, offset, &entry) ||
            entry.prev != previous || (visits && entry.address < last)) {
            rxvm_meta_index_free(index); return NULL;
        }
        if (!visits || entry.address != last) {
            if (used >= groups) { rxvm_meta_index_free(index); return NULL; }
            index->groups[used].address = entry.address;
            index->groups[used++].first = offset;
        }
        if (entry.base.type == META_SOURCE_STEP) last_source = offset;
        /* Finish each group after its last row, including same-PC clears. */
        index->groups[used - 1u].last_source = last_source;
        ++visits; last = entry.address; previous = offset; offset = entry.next;
    }
    if (used != groups) { rxvm_meta_index_free(index); return NULL; }
    index->count = groups;
    return index;
}

void rxvm_meta_index_free(rxvm_meta_index *index) {
    if (index) (void)rxvm_memory_release(index);
}

static int rxvm_meta_index_matches(const module *owner, const rxvm_meta_index *index) {
    return owner && index && index->owner == owner &&
           index->pool == owner->segment.const_pool &&
           index->pool_size == owner->segment.const_size && index->head == owner->meta_head &&
           index->instruction_size == owner->segment.inst_size;
}

int rxvm_meta_index_first(const module *owner, const rxvm_meta_index *index,
                         rxinteger address) {
    size_t low = 0u, high, target;
    int offset;
    if (!owner || !owner->segment.const_pool || address < 0 ||
        (uintmax_t)address > (uintmax_t)SIZE_MAX) return -1;
    target = (size_t)address;
    if (rxvm_meta_index_matches(owner, index)) {
        high = index->count;
        while (low < high) {
            size_t middle = low + (high - low) / 2u;
            if (index->groups[middle].address < target) low = middle + 1u;
            else high = middle;
        }
        return low < index->count && index->groups[low].address == target
                ? index->groups[low].first : -1;
    }
    /* Keep canonical early-stop behavior, even for an unsorted old chain. */
    offset = owner->meta_head;
    while (offset != -1) {
        const meta_entry *entry = (const meta_entry *)(owner->segment.const_pool + offset);
        if (entry->address < target) offset = entry->next;
        else return entry->address == target ? offset : -1;
    }
    return -1;
}

int rxvm_meta_index_source(const module *owner, const rxvm_meta_index *index,
                          size_t address, size_t lower_bound, int *within) {
    size_t low = 0u, high;
    int offset, last_source = -1;
    if (within) *within = 0;
    if (!owner || !owner->segment.const_pool) return -1;
    if (rxvm_meta_index_matches(owner, index)) {
        high = index->count;
        while (low < high) {
            size_t middle = low + (high - low) / 2u;
            if (index->groups[middle].address <= address) low = middle + 1u;
            else high = middle;
        }
        if (low) last_source = index->groups[low - 1u].last_source;
        if (within && last_source != -1) {
            const meta_entry *entry = (const meta_entry *)(owner->segment.const_pool + last_source);
            *within = entry->address >= lower_bound;
        }
        return last_source;
    }
    /* In a descending old chain, LAST and ANY-within are independent facts. */
    offset = owner->meta_head;
    while (offset != -1) {
        const meta_entry *entry = (const meta_entry *)(owner->segment.const_pool + offset);
        if (entry->address > address) break;
        if (entry->base.type == META_SOURCE_STEP) {
            last_source = offset;
            if (within && entry->address >= lower_bound) *within = 1;
        }
        offset = entry->next;
    }
    return last_source;
}
