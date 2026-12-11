/* cREXX License (MIT), Copyright (c) 2026 the cREXX contributors. */
#include "rxvmmetaindex.h"
#include <stdio.h>
#include <string.h>

static int failures, fail_allocation;
static size_t allocation_calls, live_count;
static void *live_allocations[4];

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL: line %d: %s\n", __LINE__, #condition); ++failures; \
} } while (0)

static void *test_calloc(rxvm_memory_worker *worker, size_t count, size_t size) {
    void *result;
    ++allocation_calls;
    if (fail_allocation) return NULL;
    result = rxvm_memory_calloc_bytes(worker, count, size);
    if (result) {
        CHECK(live_count < 4u);
        if (live_count < 4u) live_allocations[live_count++] = result;
        CHECK(rxvm_memory_owner(result) == worker);
    }
    return result;
}

static rxvm_memory_result test_release(void *pointer) {
    size_t i;
    rxvm_memory_result result;
    for (i = 0u; i < live_count && live_allocations[i] != pointer; ++i) {}
    CHECK(i < live_count);
    result = rxvm_memory_release(pointer);
    CHECK(result == RXVM_MEMORY_OK);
    if (i < live_count && result == RXVM_MEMORY_OK)
        live_allocations[i] = live_allocations[--live_count];
    return result;
}

/* Intercept only this component, with no production fault-injection API. */
#define rxvm_memory_calloc_bytes test_calloc
#define rxvm_memory_release test_release
#include "../rxvmmetaindex.c"
#undef rxvm_memory_calloc_bytes
#undef rxvm_memory_release

static int canonical(const module *owner, rxinteger address) {
    int offset;
    if (address < 0) return -1;
    for (offset = owner->meta_head; offset != -1;) {
        const meta_entry *entry = (const meta_entry *)(owner->segment.const_pool + offset);
        if (entry->address >= (uintmax_t)address)
            return entry->address == (uintmax_t)address ? offset : -1;
        offset = entry->next;
    }
    return -1;
}

static void source_prefix_cases(rxvm_memory_worker *worker) {
    static const size_t addresses[6] = { 0u, 2u, 2u, 5u, 8u, 10u };
    meta_source_step_constant records[6];
    module owner, other;
    rxvm_meta_index *index;
    size_t i;
    int within, offset;

    memset(&owner, 0, sizeof(owner)); memset(records, 0, sizeof(records));
    owner.memory_worker = worker; owner.meta_head = 0;
    owner.segment.const_pool = (unsigned char *)records;
    owner.segment.const_size = sizeof(records); owner.segment.inst_size = 10u;
    for (i = 0u; i < 6u; ++i) {
        meta_entry *entry = &records[i].base;
        entry->base.type = i == 1u || i == 2u || i == 4u ? META_SOURCE_STEP : META_CLEAR;
        entry->base.size_in_pool = sizeof(records[i]);
        entry->address = addresses[i];
        entry->prev = i ? (int)((i - 1u) * sizeof(records[i])) : -1;
        entry->next = i == 5u ? -1 : (int)((i + 1u) * sizeof(records[i]));
        records[i].step_id = i == 2u ? 0u : (uint32_t)(i + 10u);
    }
    /* The second source at PC2 is an explicit clear, not a missing source. */
    records[2].flags = RXBIN_SOURCE_GENERATED | RXBIN_SOURCE_SYNTHETIC;
    index = rxvm_meta_index_build(&owner);
    CHECK(index != NULL);
#if SIZE_MAX == UINT64_MAX
    CHECK(sizeof(rxvm_meta_address) == 16u);
#endif
    CHECK(rxvm_meta_index_source(&owner, index, 0u, 0u, &within) == -1 && !within);
    offset = rxvm_meta_index_source(&owner, index, 2u, 2u, &within);
    CHECK(offset == (int)(2u * sizeof(records[0])) && within);
    if (offset == (int)(2u * sizeof(records[0])))
        CHECK(((const meta_source_step_constant *)(owner.segment.const_pool + offset))->step_id == 0u);
    CHECK(rxvm_meta_index_source(&owner, index, 5u, 3u, &within) == offset && !within);
    CHECK(rxvm_meta_index_source(&owner, index, 5u, 2u, &within) == offset && within);
    CHECK(rxvm_meta_index_source(&owner, NULL, 5u, 3u, &within) == offset && !within);
    CHECK(rxvm_meta_index_source(&owner, index, 8u, 6u, &within) ==
          (int)(4u * sizeof(records[0])) && within);
    CHECK(rxvm_meta_index_source(&owner, index, SIZE_MAX, 9u, &within) ==
          (int)(4u * sizeof(records[0])) && !within);
    other = owner; other.meta_head = (int)(3u * sizeof(records[0]));
    CHECK(rxvm_meta_index_source(&other, index, 2u, 0u, &within) == -1 && !within);
    rxvm_meta_index_free(index);

    /* LAST can be below the bound although an earlier source was within it. */
    records[0].base.base.type = META_SOURCE_STEP; records[0].base.address = 8u;
    records[1].base.address = 2u;
    records[2].base.base.type = META_CLEAR; records[2].base.address = 10u;
    records[2].base.next = -1;
    CHECK(!rxvm_meta_index_build(&owner));
    CHECK(rxvm_meta_index_source(&owner, NULL, 9u, 5u, &within) ==
          (int)sizeof(records[0]) && within);
    CHECK(rxvm_meta_index_source(&owner, NULL, 5u, 0u, &within) == -1 && !within);
    CHECK(!live_count);
}

int main(void) {
    static const size_t addresses[6] = { 0u, 2u, 2u, 5u, 5u, 10u };
    rxvm_memory_context *context = rxvm_memory_context_create();
    rxvm_memory_worker *worker;
    module owner, other;
    meta_entry records[6];
    rxvm_meta_index *index, *second;
    rxinteger address;
    size_t i, before;

    if (!context) return 1;
    worker = rxvm_memory_worker_create(context);
    if (!worker) { (void)rxvm_memory_context_destroy(context); return 1; }
    memset(&owner, 0, sizeof(owner)); memset(records, 0, sizeof(records));
    owner.memory_worker = worker; owner.meta_head = 0;
    owner.segment.const_pool = (unsigned char *)records;
    owner.segment.const_size = sizeof(records); owner.segment.inst_size = 10u;
    for (i = 0u; i < 6u; ++i) {
        records[i].base.type = i % 2u ? META_TRACE_EVENT : META_SOURCE_STEP;
        records[i].base.size_in_pool = sizeof(meta_entry);
        records[i].address = addresses[i];
        records[i].prev = i ? (int)((i - 1u) * sizeof(meta_entry)) : -1;
        records[i].next = i == 5u ? -1 : (int)((i + 1u) * sizeof(meta_entry));
    }
    index = rxvm_meta_index_build(&owner);
    CHECK(index != NULL && allocation_calls == 1u && live_count == 1u);
    for (address = -1; address <= 12; ++address) {
        CHECK(rxvm_meta_index_first(&owner, index, address) == canonical(&owner, address));
        CHECK(rxvm_meta_index_first(&owner, NULL, address) == canonical(&owner, address));
    }
    CHECK(rxvm_meta_index_first(&owner, index, 2) == (int)sizeof(meta_entry));
    CHECK(rxvm_meta_index_first(&owner, index, INT64_MAX) == -1);
#if SIZE_MAX < INT64_MAX
    CHECK(rxvm_meta_index_first(&owner, index, (rxinteger)SIZE_MAX + 1) == -1);
#endif
    CHECK(records[1].next == (int)(2u * sizeof(meta_entry)));
    other = owner; other.meta_head = (int)(2u * sizeof(meta_entry));
    CHECK(rxvm_meta_index_first(&other, index, 2) == other.meta_head);
    owner.meta_head = (int)sizeof(meta_entry);
    CHECK(rxvm_meta_index_first(&owner, index, 0) == -1);
    owner.meta_head = 0;
    second = rxvm_meta_index_build(&owner);
    CHECK(second != NULL && live_count == 2u);
    rxvm_meta_index_free(second); rxvm_meta_index_free(index);
    CHECK(live_count == 0u);

    before = allocation_calls; fail_allocation = 1;
    index = rxvm_meta_index_build(&owner); fail_allocation = 0;
    CHECK(!index && allocation_calls == before + 1u && !live_count);
    CHECK(rxvm_meta_index_first(&owner, index, 5) == canonical(&owner, 5));
    before = allocation_calls;
    records[3].address = 1u;
    CHECK(!rxvm_meta_index_build(&owner) && allocation_calls == before);
    CHECK(rxvm_meta_index_first(&owner, NULL, 1) == canonical(&owner, 1));
    records[3].address = addresses[3];
    records[5].next = 0;
    CHECK(!rxvm_meta_index_build(&owner) && allocation_calls == before);
    records[5].next = -1;
    records[5].base.size_in_pool = sizeof(records) + 1u;
    CHECK(!rxvm_meta_index_build(&owner) && allocation_calls == before);
    records[5].base.size_in_pool = sizeof(meta_entry);
    owner.meta_head = (int)sizeof(records);
    CHECK(!rxvm_meta_index_build(&owner) && allocation_calls == before);
    owner.meta_head = -1;
    CHECK(!rxvm_meta_index_build(&owner) && allocation_calls == before);
    CHECK(rxvm_meta_index_first(&owner, NULL, 0) == -1);
    CHECK(!live_count);
    source_prefix_cases(worker);
    CHECK(rxvm_memory_worker_destroy(worker) == 0u);
    CHECK(rxvm_memory_context_destroy(context) == 0u);
    if (!failures) puts("PASS: metadata address index and fallback");
    return failures != 0;
}
