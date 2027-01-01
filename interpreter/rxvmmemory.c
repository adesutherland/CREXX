/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 */

#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif
#endif

#include "rxvmmemory.h"
#include "rxvalue.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define RXVM_MEMORY_HAS_ASAN 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) && !defined(RXVM_MEMORY_HAS_ASAN)
#define RXVM_MEMORY_HAS_ASAN 1
#endif
#ifdef RXVM_MEMORY_HAS_ASAN
#include <sanitizer/asan_interface.h>
#endif

#if defined(CREXX_VM_SINGLE_THREADED)
#define RXVM_MEMORY_THREAD_LOCAL
#elif defined(_MSC_VER)
#define RXVM_MEMORY_THREAD_LOCAL __declspec(thread)
#else
#define RXVM_MEMORY_THREAD_LOCAL __thread
#endif

#if defined(CREXX_VM_SINGLE_THREADED)
/* No other execution thread or asynchronous callback exists in this build. */
typedef unsigned char rxvm_memory_mutex;
static void rxvm_memory_mutex_init(rxvm_memory_mutex *mutex) {
    *mutex = 0;
}
static void rxvm_memory_mutex_destroy(rxvm_memory_mutex *mutex) { (void)mutex; }
static void rxvm_memory_mutex_lock(rxvm_memory_mutex *mutex) { (void)mutex; }
static void rxvm_memory_mutex_unlock(rxvm_memory_mutex *mutex) { (void)mutex; }
#elif defined(_WIN32)
#include <malloc.h>
#include <windows.h>
typedef CRITICAL_SECTION rxvm_memory_mutex;
static void rxvm_memory_mutex_init(rxvm_memory_mutex *mutex) {
    InitializeCriticalSection(mutex);
}
static void rxvm_memory_mutex_destroy(rxvm_memory_mutex *mutex) {
    DeleteCriticalSection(mutex);
}
static void rxvm_memory_mutex_lock(rxvm_memory_mutex *mutex) {
    EnterCriticalSection(mutex);
}
static void rxvm_memory_mutex_unlock(rxvm_memory_mutex *mutex) {
    LeaveCriticalSection(mutex);
}
#else
#include <pthread.h>
typedef pthread_mutex_t rxvm_memory_mutex;
static void rxvm_memory_mutex_init(rxvm_memory_mutex *mutex) {
    (void)pthread_mutex_init(mutex, 0);
}
static void rxvm_memory_mutex_destroy(rxvm_memory_mutex *mutex) {
    (void)pthread_mutex_destroy(mutex);
}
static void rxvm_memory_mutex_lock(rxvm_memory_mutex *mutex) {
    (void)pthread_mutex_lock(mutex);
}
static void rxvm_memory_mutex_unlock(rxvm_memory_mutex *mutex) {
    (void)pthread_mutex_unlock(mutex);
}
#endif

#define RXVM_MEMORY_SLAB_MAGIC UINT32_C(0x52584d53)
#define RXVM_MEMORY_EXTENT_MAGIC UINT32_C(0x52584d45)
#define RXVM_MEMORY_HEADER_VERSION 2u
#define RXVM_MEMORY_SLAB_HEADER_SIZE 80u
#define RXVM_MEMORY_ALIGNMENT 16u
#define RXVM_MEMORY_DEPOT_PER_CLASS_LIMIT 2u
#define RXVM_MEMORY_DEPOT_GLOBAL_LIMIT 32u
#define RXVM_MEMORY_CLASS_REFERENCE 18u
#define RXVM_MEMORY_SLAB_FLAG_AVAILABLE 0x01u
#define RXVM_MEMORY_SLAB_FLAG_EMPTY 0x02u

_Static_assert(sizeof(rxinteger) == 8u,
               "Release 1 packed int requires 64-bit rxinteger");
_Static_assert(sizeof(double) == 8u,
               "Release 1 packed float requires 64-bit rxfloat");
_Static_assert(RXVM_MEMORY_ALIGNMENT % _Alignof(rxinteger) == 0u,
               "VM binary allocation must align rxinteger");
_Static_assert(RXVM_MEMORY_ALIGNMENT % _Alignof(double) == 0u,
               "VM binary allocation must align rxfloat");
_Static_assert(RXVM_MEMORY_SLAB_HEADER_SIZE % RXVM_MEMORY_ALIGNMENT == 0u,
               "VM slab payload must retain 16-byte alignment");

typedef struct rxvm_memory_slab rxvm_memory_slab;
typedef struct rxvm_memory_extent rxvm_memory_extent;

typedef struct rxvm_memory_class_state {
    rxvm_memory_slab *available;
    rxvm_memory_slab *empty;
    uint64_t allocation_calls;
    uint64_t live_allocations;
    uint64_t peak_live_allocations;
} rxvm_memory_class_state;

struct rxvm_memory_slab {
    rxvm_memory_context *context;
    rxvm_memory_worker *owner;
    rxvm_memory_slab *owner_prev;
    rxvm_memory_slab *owner_next;
    rxvm_memory_slab *class_prev;
    rxvm_memory_slab *class_next;
    void *local_free;
    uint32_t magic;
    uint32_t owner_generation;
    uint32_t slot_size;
    uint16_t slot_count;
    uint16_t bump_count;
    uint16_t live_count;
    uint8_t class_id;
    uint8_t flags;
    uint16_t version_reserved;
    uint16_t cow_table_slot; /* 0 = none; 1-based index into owner->cow_tables[] */
#if UINTPTR_MAX == UINT32_MAX
    /* Seven 32-bit pointers plus 24 scalar bytes need 28 padding bytes. */
    uint32_t pointer_padding[7];
#endif
};

typedef char rxvm_memory_slab_header_must_be_80_bytes[
        sizeof(rxvm_memory_slab) == RXVM_MEMORY_SLAB_HEADER_SIZE ? 1 : -1];
typedef char rxvm_memory_slab_size_must_be_power_of_two[
        RXVM_MEMORY_SLAB_SIZE != 0u &&
        (RXVM_MEMORY_SLAB_SIZE & (RXVM_MEMORY_SLAB_SIZE - 1u)) == 0u ? 1 : -1];
typedef char rxvm_memory_standard_size_must_be_power_of_two[
        RXVM_MEMORY_MAX_STANDARD_SIZE >= RXVM_MEMORY_ALIGNMENT &&
        RXVM_MEMORY_MAX_STANDARD_SIZE <= 16384u &&
        (RXVM_MEMORY_MAX_STANDARD_SIZE &
        (RXVM_MEMORY_MAX_STANDARD_SIZE - 1u)) == 0u ? 1 : -1];
typedef char rxvm_memory_standard_slot_must_fit_slab[
        RXVM_MEMORY_SLAB_SIZE > RXVM_MEMORY_SLAB_HEADER_SIZE &&
        RXVM_MEMORY_MAX_STANDARD_SIZE <=
            RXVM_MEMORY_SLAB_SIZE - RXVM_MEMORY_SLAB_HEADER_SIZE ? 1 : -1];
typedef char rxvm_memory_reference_slot_must_fit_slab[
        sizeof(rxvm_reference_cell) <=
            RXVM_MEMORY_SLAB_SIZE - RXVM_MEMORY_SLAB_HEADER_SIZE ? 1 : -1];
typedef char rxvm_memory_smallest_slot_count_must_fit_header[
        (RXVM_MEMORY_SLAB_SIZE - RXVM_MEMORY_SLAB_HEADER_SIZE) /
        RXVM_MEMORY_ALIGNMENT <= UINT16_MAX ? 1 : -1];

struct rxvm_memory_extent {
    uint32_t magic;
    uint32_t cow_extra;
    rxvm_memory_worker *owner;
    rxvm_memory_context *context;
    rxvm_memory_extent *previous;
    rxvm_memory_extent *next;
    void *system_pointer;
    size_t requested_size;
    size_t capacity;
};

typedef struct rxvm_memory_addr_set {
    uintptr_t *keys;
    uint32_t cap;
    uint32_t live;
    uint32_t used;
} rxvm_memory_addr_set;

typedef struct rxvm_memory_extent_map {
    uintptr_t *keys;
    rxvm_memory_extent **values;
    uint32_t cap;
    uint32_t live;
    uint32_t used;
} rxvm_memory_extent_map;

#define RXVM_MEMORY_RECENT_SLAB_SLOTS 16u
#define RXVM_MEMORY_RECENT_SLAB_IDX(base) \
    ((uint32_t)(((((uintptr_t)(base) / (uintptr_t)RXVM_MEMORY_SLAB_SIZE)) ^ \
                 (((uintptr_t)(base) / (uintptr_t)RXVM_MEMORY_SLAB_SIZE) >> 4u)) & \
                (RXVM_MEMORY_RECENT_SLAB_SLOTS - 1u)))

struct rxvm_memory_worker {
    rxvm_memory_context *context;
    rxvm_memory_worker *context_next;
    rxvm_memory_slab *owned_slabs;
    rxvm_memory_extent *oversized;
    uintptr_t recent_slabs[RXVM_MEMORY_RECENT_SLAB_SLOTS];
    rxvm_memory_addr_set slab_set;
    rxvm_memory_extent_map extent_map;
    rxvm_memory_class_state classes[RXVM_MEMORY_CLASS_COUNT];
    rxvm_memory_stats stats;
    uint32_t **cow_tables;
    uint16_t *cow_free_slots;
    uint32_t cow_tables_count;
    uint32_t cow_tables_cap;
    uint32_t cow_free_count;
    uint32_t id;
    uint32_t generation;
    uintptr_t owner_thread_token;
};

struct rxvm_memory_context {
    rxvm_memory_mutex mutex;
    rxvm_memory_worker *workers;
    rxvm_memory_slab *reserve[RXVM_MEMORY_CLASS_COUNT];
    uint32_t reserve_count[RXVM_MEMORY_CLASS_COUNT];
    uint32_t reserve_total;
    uint32_t next_worker_id;
    uint32_t next_generation;
    uint64_t standard_slabs_from_system;
    uint64_t standard_slabs_to_system;
    uint64_t depot_refills;
    uint64_t depot_returns;
    uint64_t depot_hits;
    uint64_t trim_calls;
    uint64_t wrong_owner_allocations;
    uint64_t wrong_owner_resizes;
    uint64_t wrong_owner_frees;
};

static RXVM_MEMORY_THREAD_LOCAL rxvm_memory_worker *rxvm_memory_tls_worker;
static RXVM_MEMORY_THREAD_LOCAL unsigned char rxvm_memory_thread_marker;

#if !defined(CREXX_VM_SINGLE_THREADED) && !defined(_WIN32)
static uintptr_t g_primary_thread_token = 0u;
static rxvm_memory_worker *g_primary_tls_worker = 0;
static pthread_once_t g_primary_key_once = PTHREAD_ONCE_INIT;
static pthread_key_t g_primary_cleanup_key;
static int g_primary_key_ready = 0;

static void rxvm_memory_primary_thread_exit(void *arg) {
    uintptr_t tok = (uintptr_t)arg;
    if (tok != 0u &&
        __atomic_load_n(&g_primary_thread_token, __ATOMIC_RELAXED) == tok) {
        __atomic_store_n(&g_primary_tls_worker, (rxvm_memory_worker *)0,
                         __ATOMIC_RELAXED);
        __atomic_store_n(&g_primary_thread_token, (uintptr_t)0u,
                         __ATOMIC_RELEASE);
    }
}

static void rxvm_memory_init_primary_key(void) {
    if (pthread_key_create(&g_primary_cleanup_key,
                           rxvm_memory_primary_thread_exit) == 0) {
        g_primary_key_ready = 1;
    }
}
#endif

/* Authoritative allocation directory (SAN-016): tracks every live aligned slab
 * base and every live oversized/detached extent payload in allocator-initialised
 * tables so pointer classification never speculatively reads uninitialised slab
 * bytes before `pointer` or unowned pages at `pointer & ~(SLAB_SIZE - 1)`. */
static rxvm_memory_addr_set rxvm_memory_global_slabs;
static rxvm_memory_extent_map rxvm_memory_global_extents;
uint8_t rxvm_memory_cow_admitted_flag = 0u;

static inline void rxvm_memory_note_cow_admitted(void) {
#if defined(__GNUC__) || defined(__clang__)
    if (!__atomic_load_n(&rxvm_memory_cow_admitted_flag, __ATOMIC_RELAXED)) {
        __atomic_store_n(&rxvm_memory_cow_admitted_flag, 1u, __ATOMIC_RELAXED);
    }
#else
    if (!rxvm_memory_cow_admitted_flag) rxvm_memory_cow_admitted_flag = 1u;
#endif
}
#if defined(CREXX_VM_SINGLE_THREADED)
static void rxvm_memory_dir_lock(void) {}
static void rxvm_memory_dir_unlock(void) {}
#elif defined(_WIN32)
static INIT_ONCE rxvm_memory_dir_once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION rxvm_memory_dir_cs;
static BOOL CALLBACK rxvm_memory_dir_init_cb(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once; (void)param; (void)ctx;
    InitializeCriticalSection(&rxvm_memory_dir_cs);
    return TRUE;
}
static void rxvm_memory_dir_lock(void) {
    InitOnceExecuteOnce(&rxvm_memory_dir_once, rxvm_memory_dir_init_cb, 0, 0);
    EnterCriticalSection(&rxvm_memory_dir_cs);
}
static void rxvm_memory_dir_unlock(void) {
    LeaveCriticalSection(&rxvm_memory_dir_cs);
}
#else
static pthread_mutex_t rxvm_memory_dir_mutex = PTHREAD_MUTEX_INITIALIZER;
static void rxvm_memory_dir_lock(void) {
    (void)pthread_mutex_lock(&rxvm_memory_dir_mutex);
}
static void rxvm_memory_dir_unlock(void) {
    (void)pthread_mutex_unlock(&rxvm_memory_dir_mutex);
}
#endif

#define RXVM_MEMORY_TOMBSTONE ((uintptr_t)1u)

static uint32_t rxvm_memory_hash_addr(uintptr_t key) {
    uint64_t x = (uint64_t)key;
    x ^= x >> 33u;
    x *= UINT64_C(0xff51afd7ed558ccd);
    x ^= x >> 33u;
    return (uint32_t)x;
}

static int rxvm_memory_addr_set_reserve(rxvm_memory_addr_set *set) {
    uint32_t new_cap;
    uint32_t i;
    uintptr_t *new_keys;

    if (set->cap && (uint64_t)(set->used + 1u) * 2u <= (uint64_t)set->cap) {
        return 1;
    }
    if (!set->cap) {
        new_cap = 32u;
    } else if ((uint64_t)set->live * 4u > (uint64_t)set->cap) {
        if (set->cap > (UINT32_MAX / 2u)) return 0;
        new_cap = set->cap * 2u;
    } else {
        new_cap = set->cap;
    }
    new_keys = (uintptr_t *)calloc(new_cap, sizeof(*new_keys));
    if (!new_keys) return 0;
    for (i = 0; i < set->cap; i++) {
        uintptr_t k = set->keys[i];
        if (k > RXVM_MEMORY_TOMBSTONE) {
            uint32_t mask = new_cap - 1u;
            uint32_t idx = rxvm_memory_hash_addr(k) & mask;
            while (new_keys[idx] != 0u) idx = (idx + 1u) & mask;
            new_keys[idx] = k;
        }
    }
    free(set->keys);
    set->keys = new_keys;
    set->cap = new_cap;
    set->used = set->live;
    return 1;
}

static void rxvm_memory_addr_set_insert_reserved(rxvm_memory_addr_set *set,
                                                 uintptr_t key) {
    uint32_t mask = set->cap - 1u;
    uint32_t idx = rxvm_memory_hash_addr(key) & mask;
    uint32_t first_tomb = UINT32_MAX;

    for (;;) {
        uintptr_t cur = set->keys[idx];
        if (cur == key) return;
        if (cur == 0u) {
            if (first_tomb != UINT32_MAX) {
                set->keys[first_tomb] = key;
            } else {
                set->keys[idx] = key;
                set->used++;
            }
            set->live++;
            return;
        }
        if (cur == RXVM_MEMORY_TOMBSTONE && first_tomb == UINT32_MAX) {
            first_tomb = idx;
        }
        idx = (idx + 1u) & mask;
    }
}

static int rxvm_memory_addr_set_contains(const rxvm_memory_addr_set *set,
                                         uintptr_t key) {
    uint32_t mask;
    uint32_t idx;

    if (!set->cap || key <= RXVM_MEMORY_TOMBSTONE) return 0;
    mask = set->cap - 1u;
    idx = rxvm_memory_hash_addr(key) & mask;
    for (;;) {
        uintptr_t cur = set->keys[idx];
        if (cur == key) return 1;
        if (cur == 0u) return 0;
        idx = (idx + 1u) & mask;
    }
}

static void rxvm_memory_addr_set_remove(rxvm_memory_addr_set *set,
                                        uintptr_t key,
                                        int free_when_empty) {
    uint32_t mask;
    uint32_t idx;

    if (!set->cap || key <= RXVM_MEMORY_TOMBSTONE) return;
    mask = set->cap - 1u;
    idx = rxvm_memory_hash_addr(key) & mask;
    for (;;) {
        uintptr_t cur = set->keys[idx];
        if (cur == key) {
            set->keys[idx] = RXVM_MEMORY_TOMBSTONE;
            if (set->live) set->live--;
            if (free_when_empty && set->live == 0u) {
                free(set->keys);
                set->keys = 0;
                set->cap = 0u;
                set->used = 0u;
            }
            return;
        }
        if (cur == 0u) return;
        idx = (idx + 1u) & mask;
    }
}

static int rxvm_memory_extent_map_reserve(rxvm_memory_extent_map *map) {
    uint32_t new_cap;
    uint32_t i;
    uintptr_t *new_keys;
    rxvm_memory_extent **new_values;

    if (map->cap && (uint64_t)(map->used + 1u) * 2u <= (uint64_t)map->cap) {
        return 1;
    }
    if (!map->cap) {
        new_cap = 16u;
    } else if ((uint64_t)map->live * 4u > (uint64_t)map->cap) {
        if (map->cap > (UINT32_MAX / 2u)) return 0;
        new_cap = map->cap * 2u;
    } else {
        new_cap = map->cap;
    }
    new_keys = (uintptr_t *)calloc(new_cap, sizeof(*new_keys));
    new_values = (rxvm_memory_extent **)calloc(new_cap, sizeof(*new_values));
    if (!new_keys || !new_values) {
        free(new_keys);
        free(new_values);
        return 0;
    }
    for (i = 0; i < map->cap; i++) {
        uintptr_t k = map->keys[i];
        if (k > RXVM_MEMORY_TOMBSTONE) {
            uint32_t mask = new_cap - 1u;
            uint32_t idx = rxvm_memory_hash_addr(k) & mask;
            while (new_keys[idx] != 0u) idx = (idx + 1u) & mask;
            new_keys[idx] = k;
            new_values[idx] = map->values[i];
        }
    }
    free(map->keys);
    free(map->values);
    map->keys = new_keys;
    map->values = new_values;
    map->cap = new_cap;
    map->used = map->live;
    return 1;
}

static void rxvm_memory_extent_map_insert_reserved(rxvm_memory_extent_map *map,
                                                   uintptr_t key,
                                                   rxvm_memory_extent *extent) {
    uint32_t mask = map->cap - 1u;
    uint32_t idx = rxvm_memory_hash_addr(key) & mask;
    uint32_t first_tomb = UINT32_MAX;

    for (;;) {
        uintptr_t cur = map->keys[idx];
        if (cur == key) {
            map->values[idx] = extent;
            return;
        }
        if (cur == 0u) {
            uint32_t dst = (first_tomb != UINT32_MAX) ? first_tomb : idx;
            if (first_tomb == UINT32_MAX) map->used++;
            map->keys[dst] = key;
            map->values[dst] = extent;
            map->live++;
            return;
        }
        if (cur == RXVM_MEMORY_TOMBSTONE && first_tomb == UINT32_MAX) {
            first_tomb = idx;
        }
        idx = (idx + 1u) & mask;
    }
}

static rxvm_memory_extent *rxvm_memory_extent_map_find(
        const rxvm_memory_extent_map *map,
        uintptr_t key) {
    uint32_t mask;
    uint32_t idx;

    if (!map->cap || key <= RXVM_MEMORY_TOMBSTONE) return 0;
    mask = map->cap - 1u;
    idx = rxvm_memory_hash_addr(key) & mask;
    for (;;) {
        uintptr_t cur = map->keys[idx];
        if (cur == key) return map->values[idx];
        if (cur == 0u) return 0;
        idx = (idx + 1u) & mask;
    }
}

static void rxvm_memory_extent_map_remove(rxvm_memory_extent_map *map,
                                          uintptr_t key,
                                          int free_when_empty) {
    uint32_t mask;
    uint32_t idx;

    if (!map->cap || key <= RXVM_MEMORY_TOMBSTONE) return;
    mask = map->cap - 1u;
    idx = rxvm_memory_hash_addr(key) & mask;
    for (;;) {
        uintptr_t cur = map->keys[idx];
        if (cur == key) {
            map->keys[idx] = RXVM_MEMORY_TOMBSTONE;
            map->values[idx] = 0;
            if (map->live) map->live--;
            if (free_when_empty && map->live == 0u) {
                free(map->keys);
                free(map->values);
                map->keys = 0;
                map->values = 0;
                map->cap = 0u;
                map->used = 0u;
            }
            return;
        }
        if (cur == 0u) return;
        idx = (idx + 1u) & mask;
    }
}

#if !defined(CREXX_VM_SINGLE_THREADED)
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#elif defined(_MSC_VER)
__declspec(noinline)
#endif
static uintptr_t rxvm_memory_thread_token_fallback(void) {
    return (uintptr_t)&rxvm_memory_thread_marker;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#elif defined(_MSC_VER)
__declspec(noinline)
#endif
static rxvm_memory_worker *rxvm_memory_tls_worker_fallback(void) {
    return rxvm_memory_tls_worker;
}
#endif

static inline uintptr_t rxvm_memory_current_thread_token(void) {
#if defined(CREXX_VM_SINGLE_THREADED)
    return (uintptr_t)1u;
#elif defined(__APPLE__) && defined(__aarch64__)
    uintptr_t tp = 0u;
    __asm__("mrs %0, tpidrro_el0" : "=r"(tp));
    tp &= ~(uintptr_t)7u;
    if (__builtin_expect(tp != 0u, 1)) return tp;
    return rxvm_memory_thread_token_fallback();
#elif defined(__linux__) && defined(__aarch64__)
    uintptr_t tp = 0u;
    __asm__("mrs %0, tpidr_el0" : "=r"(tp));
    if (__builtin_expect(tp != 0u, 1)) return tp;
    return rxvm_memory_thread_token_fallback();
#elif defined(__linux__) && defined(__x86_64__)
    uintptr_t tp = 0u;
    __asm__("movq %%fs:0, %0" : "=r"(tp));
    if (__builtin_expect(tp != 0u, 1)) return tp;
    return rxvm_memory_thread_token_fallback();
#elif defined(_WIN32)
    uintptr_t tid = (uintptr_t)GetCurrentThreadId();
    if (__builtin_expect(tid != 0u, 1)) return tid;
    return rxvm_memory_thread_token_fallback();
#else
    uintptr_t tok = (uintptr_t)pthread_self();
    if (__builtin_expect(tok != 0u, 1)) return tok;
    return rxvm_memory_thread_token_fallback();
#endif
}

static inline rxvm_memory_worker *rxvm_memory_tls_for_token(uintptr_t tok) {
#if defined(CREXX_VM_SINGLE_THREADED)
    (void)tok;
    return rxvm_memory_tls_worker;
#elif !defined(_WIN32)
    if (__builtin_expect(
            tok != 0u &&
            tok == __atomic_load_n(&g_primary_thread_token, __ATOMIC_RELAXED), 1)) {
        return __atomic_load_n(&g_primary_tls_worker, __ATOMIC_RELAXED);
    }
    return rxvm_memory_tls_worker_fallback();
#else
    (void)tok;
    return rxvm_memory_tls_worker_fallback();
#endif
}

typedef enum rxvm_memory_wrong_owner_operation {
    RXVM_MEMORY_WRONG_OWNER_ALLOCATION = 0,
    RXVM_MEMORY_WRONG_OWNER_RESIZE = 1,
    RXVM_MEMORY_WRONG_OWNER_FREE = 2
} rxvm_memory_wrong_owner_operation;

static void rxvm_memory_record_wrong_owner(
        rxvm_memory_worker *worker,
        rxvm_memory_wrong_owner_operation operation) {
    rxvm_memory_context *context;

    if (!worker || !worker->context) return;
    context = worker->context;
    rxvm_memory_mutex_lock(&context->mutex);
    if (operation == RXVM_MEMORY_WRONG_OWNER_ALLOCATION) {
        context->wrong_owner_allocations++;
    } else if (operation == RXVM_MEMORY_WRONG_OWNER_RESIZE) {
        context->wrong_owner_resizes++;
    } else {
        context->wrong_owner_frees++;
    }
    rxvm_memory_mutex_unlock(&context->mutex);
}

static const uint32_t rxvm_memory_byte_sizes[RXVM_MEMORY_BYTE_CLASS_COUNT] = {
    16u, 32u, 64u, 128u, 256u, 512u,
    1024u, 2048u, 4096u, 8192u, 16384u
};

static void rxvm_memory_asan_unpoison(void *pointer, size_t size) {
#ifdef RXVM_MEMORY_HAS_ASAN
    __asan_unpoison_memory_region(pointer, size);
#else
    (void)pointer;
    (void)size;
#endif
}

static void rxvm_memory_asan_poison(void *pointer, size_t size) {
#ifdef RXVM_MEMORY_HAS_ASAN
    __asan_poison_memory_region(pointer, size);
#else
    (void)pointer;
    (void)size;
#endif
}

static void *rxvm_memory_system_slab_allocate(void) {
#ifdef CREXX_VM_PORTABLE_ALLOC
    /* ISO C allocation plus explicit power-of-two alignment. Keep the original
     * pointer outside the slab so normal ownership and free remain unchanged. */
    void *base = malloc(2u * RXVM_MEMORY_SLAB_SIZE - 1u + sizeof(void *));
    uintptr_t aligned;
    if (!base) return 0;
    aligned = ((uintptr_t)base + sizeof(void *) + RXVM_MEMORY_SLAB_SIZE - 1u)
              & ~(uintptr_t)(RXVM_MEMORY_SLAB_SIZE - 1u);
    ((void **)aligned)[-1] = base;
    return (void *)aligned;
#elif defined(_WIN32)
    return _aligned_malloc(RXVM_MEMORY_SLAB_SIZE, RXVM_MEMORY_SLAB_SIZE);
#else
    void *pointer = 0;
    if (posix_memalign(&pointer, RXVM_MEMORY_SLAB_SIZE,
                       RXVM_MEMORY_SLAB_SIZE) != 0) {
        return 0;
    }
    return pointer;
#endif
}

static void rxvm_memory_system_slab_free(void *pointer) {
    rxvm_memory_asan_unpoison(pointer, RXVM_MEMORY_SLAB_SIZE);
#ifdef CREXX_VM_PORTABLE_ALLOC
    free(((void **)pointer)[-1]);
#elif defined(_WIN32)
    _aligned_free(pointer);
#else
    free(pointer);
#endif
}

static int rxvm_memory_size_add_overflows(size_t left,
                                          size_t right,
                                          size_t *result) {
    if (left > SIZE_MAX - right) return 1;
    *result = left + right;
    return 0;
}

static int rxvm_memory_size_multiply_overflows(size_t left,
                                               size_t right,
                                               size_t *result) {
    if (left && right > SIZE_MAX / left) return 1;
    *result = left * right;
    return 0;
}

static uintptr_t rxvm_memory_align_up(uintptr_t value, size_t alignment) {
    return (value + alignment - 1u) & ~((uintptr_t)alignment - 1u);
}

static uint32_t rxvm_memory_class_slot_size(uint8_t class_id) {
    size_t count;
    size_t result;

    if (class_id < RXVM_MEMORY_BYTE_CLASS_COUNT) {
        return rxvm_memory_byte_sizes[class_id];
    }
    if (class_id < RXVM_MEMORY_CLASS_REFERENCE) {
        count = (size_t)1u << (class_id - RXVM_MEMORY_BYTE_CLASS_COUNT);
        result = sizeof(value) * count;
        return result <= UINT32_MAX ? (uint32_t)result : 0u;
    }
    if (class_id == RXVM_MEMORY_CLASS_REFERENCE) {
        return (uint32_t)sizeof(rxvm_reference_cell);
    }
    return 0u;
}

static inline int rxvm_memory_byte_class(size_t size, uint8_t *class_id) {
    size_t wanted = size ? size : 1u;

    if (wanted > RXVM_MEMORY_MAX_STANDARD_SIZE) return 0;
#if (defined(__GNUC__) || defined(__clang__)) && (RXVM_MEMORY_BYTE_CLASS_COUNT == 11u)
    if (wanted <= 16u) {
        *class_id = 0u;
        return 1;
    }
    *class_id = (uint8_t)(60u - (unsigned)__builtin_clzll((unsigned long long)(wanted - 1u)));
    return 1;
#else
    {
        uint8_t index;
        for (index = 0; index < RXVM_MEMORY_BYTE_CLASS_COUNT; index++) {
            if (wanted <= rxvm_memory_byte_sizes[index]) {
                *class_id = index;
                return 1;
            }
        }
        return 0;
    }
#endif
}

static inline int rxvm_memory_value_class(size_t count, uint8_t *class_id) {
    size_t wanted = count ? count : 1u;

    if (wanted > RXVM_MEMORY_MAX_STANDARD_SIZE / sizeof(value)) return 0;
#if defined(__GNUC__) || defined(__clang__)
    if (wanted <= 1u) {
        *class_id = (uint8_t)RXVM_MEMORY_BYTE_CLASS_COUNT;
        return 1;
    }
    {
        uint8_t index = (uint8_t)(64u - (unsigned)__builtin_clzll((unsigned long long)(wanted - 1u)));
        if (index >= RXVM_MEMORY_VALUE_CLASS_COUNT) return 0;
        *class_id = (uint8_t)(RXVM_MEMORY_BYTE_CLASS_COUNT + index);
        return 1;
    }
#else
    {
        uint8_t index = 0;
        size_t capacity = 1u;
        while (capacity < wanted && index + 1u < RXVM_MEMORY_VALUE_CLASS_COUNT) {
            capacity <<= 1u;
            index++;
        }
        if (capacity < wanted) return 0;
        *class_id = (uint8_t)(RXVM_MEMORY_BYTE_CLASS_COUNT + index);
        return 1;
    }
#endif
}

static unsigned char *rxvm_memory_slab_payload(rxvm_memory_slab *slab) {
    return (unsigned char *)slab + RXVM_MEMORY_SLAB_HEADER_SIZE;
}

static void rxvm_memory_worker_add_owned_slab(rxvm_memory_worker *worker,
                                               rxvm_memory_slab *slab) {
    slab->owner_prev = 0;
    slab->owner_next = worker->owned_slabs;
    if (slab->owner_next) slab->owner_next->owner_prev = slab;
    worker->owned_slabs = slab;
    worker->stats.standard_slabs_owned++;
    rxvm_memory_addr_set_insert_reserved(&worker->slab_set, (uintptr_t)slab);
    worker->recent_slabs[RXVM_MEMORY_RECENT_SLAB_IDX(slab)] = (uintptr_t)slab;
}

static void rxvm_memory_worker_remove_owned_slab(rxvm_memory_worker *worker,
                                                  rxvm_memory_slab *slab) {
    uint32_t si;
    if (slab->owner_prev) {
        slab->owner_prev->owner_next = slab->owner_next;
    } else {
        worker->owned_slabs = slab->owner_next;
    }
    if (slab->owner_next) slab->owner_next->owner_prev = slab->owner_prev;
    slab->owner_prev = 0;
    slab->owner_next = 0;
    if (worker->stats.standard_slabs_owned) {
        worker->stats.standard_slabs_owned--;
    }
    rxvm_memory_addr_set_remove(&worker->slab_set, (uintptr_t)slab, 0);
    si = RXVM_MEMORY_RECENT_SLAB_IDX(slab);
    if (worker->recent_slabs[si] == (uintptr_t)slab) {
        worker->recent_slabs[si] = 0u;
    }
}

static void rxvm_memory_class_add_available(rxvm_memory_worker *worker,
                                            rxvm_memory_slab *slab) {
    rxvm_memory_class_state *state = &worker->classes[slab->class_id];
    if (slab->flags & RXVM_MEMORY_SLAB_FLAG_AVAILABLE) return;
    slab->class_prev = 0;
    slab->class_next = state->available;
    if (slab->class_next) slab->class_next->class_prev = slab;
    state->available = slab;
    slab->flags |= RXVM_MEMORY_SLAB_FLAG_AVAILABLE;
}

static void rxvm_memory_class_remove_available(rxvm_memory_worker *worker,
                                               rxvm_memory_slab *slab) {
    rxvm_memory_class_state *state = &worker->classes[slab->class_id];
    if (!(slab->flags & RXVM_MEMORY_SLAB_FLAG_AVAILABLE)) return;
    if (slab->class_prev) {
        slab->class_prev->class_next = slab->class_next;
    } else {
        state->available = slab->class_next;
    }
    if (slab->class_next) slab->class_next->class_prev = slab->class_prev;
    slab->flags &= (uint8_t)~RXVM_MEMORY_SLAB_FLAG_AVAILABLE;
    slab->class_prev = 0;
    slab->class_next = 0;
}

static void rxvm_memory_slab_prepare(rxvm_memory_slab *slab,
                                     rxvm_memory_context *context,
                                     rxvm_memory_worker *worker,
                                     uint8_t class_id) {
    uint32_t slot_size = rxvm_memory_class_slot_size(class_id);

    rxvm_memory_asan_unpoison(slab, RXVM_MEMORY_SLAB_SIZE);
    memset(slab, 0, sizeof(*slab));
    slab->context = context;
    slab->owner = worker;
    slab->magic = RXVM_MEMORY_SLAB_MAGIC;
    slab->owner_generation = worker->generation;
    slab->slot_size = slot_size;
    slab->slot_count = (uint16_t)((RXVM_MEMORY_SLAB_SIZE -
                                  RXVM_MEMORY_SLAB_HEADER_SIZE) / slot_size);
    slab->class_id = class_id;
    slab->version_reserved = RXVM_MEMORY_HEADER_VERSION;
}

static rxvm_memory_slab *rxvm_memory_depot_acquire(rxvm_memory_worker *worker,
                                                    uint8_t class_id) {
    rxvm_memory_context *context = worker->context;
    rxvm_memory_slab *slab;

    if (!rxvm_memory_addr_set_reserve(&worker->slab_set)) return 0;

    rxvm_memory_mutex_lock(&context->mutex);
    context->depot_refills++;
    slab = context->reserve[class_id];
    if (slab) {
        context->reserve[class_id] = slab->class_next;
        slab->class_next = 0;
        context->reserve_count[class_id]--;
        context->reserve_total--;
        context->depot_hits++;
    }
    rxvm_memory_mutex_unlock(&context->mutex);

    if (!slab) {
        int registered = 0;
        slab = (rxvm_memory_slab *)rxvm_memory_system_slab_allocate();
        if (!slab) return 0;
        rxvm_memory_dir_lock();
        if (rxvm_memory_addr_set_reserve(&rxvm_memory_global_slabs)) {
            rxvm_memory_addr_set_insert_reserved(&rxvm_memory_global_slabs,
                                                 (uintptr_t)slab);
            registered = 1;
        }
        rxvm_memory_dir_unlock();
        if (!registered) {
            rxvm_memory_system_slab_free(slab);
            return 0;
        }
        rxvm_memory_mutex_lock(&context->mutex);
        context->standard_slabs_from_system++;
        rxvm_memory_mutex_unlock(&context->mutex);
    }

    rxvm_memory_slab_prepare(slab, context, worker, class_id);
    rxvm_memory_worker_add_owned_slab(worker, slab);
    rxvm_memory_class_add_available(worker, slab);
    return slab;
}

static void rxvm_memory_slab_release_cow_table(rxvm_memory_worker *worker,
                                               rxvm_memory_slab *slab) {
    uint16_t slot;
    if (!worker || !slab || slab->cow_table_slot == 0u) return;
    slot = slab->cow_table_slot;
    slab->cow_table_slot = 0u;
    if ((uint32_t)(slot - 1u) < worker->cow_tables_count) {
        free(worker->cow_tables[slot - 1u]);
        worker->cow_tables[slot - 1u] = 0;
        if (worker->cow_free_slots &&
            worker->cow_free_count < worker->cow_tables_cap) {
            worker->cow_free_slots[worker->cow_free_count++] = slot;
        }
    }
}

static uint32_t *rxvm_memory_slab_ensure_cow_table(rxvm_memory_worker *worker,
                                                   rxvm_memory_slab *slab) {
    uint16_t slot;
    uint32_t *table;
    if (slab->cow_table_slot != 0u) {
        return worker->cow_tables[slab->cow_table_slot - 1u];
    }
    if (worker->cow_free_count > 0u) {
        slot = worker->cow_free_slots[--worker->cow_free_count];
    } else {
        if (worker->cow_tables_count >= (uint32_t)(UINT16_MAX - 1u)) return 0;
        if (worker->cow_tables_count == worker->cow_tables_cap) {
            uint32_t new_cap = worker->cow_tables_cap
                    ? worker->cow_tables_cap * 2u : 16u;
            uint32_t **new_tables;
            uint16_t *new_free;
            if (new_cap > (uint32_t)UINT16_MAX) new_cap = (uint32_t)UINT16_MAX;
            new_tables = (uint32_t **)realloc(
                    worker->cow_tables, (size_t)new_cap * sizeof(*new_tables));
            if (!new_tables) return 0;
            worker->cow_tables = new_tables;
            new_free = (uint16_t *)realloc(
                    worker->cow_free_slots, (size_t)new_cap * sizeof(*new_free));
            if (!new_free) return 0;
            worker->cow_free_slots = new_free;
            worker->cow_tables_cap = new_cap;
        }
        slot = (uint16_t)(++worker->cow_tables_count);
        worker->cow_tables[slot - 1u] = 0;
    }
    table = (uint32_t *)calloc(slab->slot_count, sizeof(uint32_t));
    if (!table) {
        if (worker->cow_free_slots &&
            worker->cow_free_count < worker->cow_tables_cap) {
            worker->cow_free_slots[worker->cow_free_count++] = slot;
        }
        return 0;
    }
    worker->cow_tables[slot - 1u] = table;
    slab->cow_table_slot = slot;
    return table;
}

static void rxvm_memory_depot_return(rxvm_memory_worker *worker,
                                     rxvm_memory_slab *slab) {
    rxvm_memory_context *context = worker->context;
    uint8_t class_id = slab->class_id;
    int retain;

    rxvm_memory_slab_release_cow_table(worker, slab);
    rxvm_memory_class_remove_available(worker, slab);
    if (worker->classes[class_id].empty == slab) {
        worker->classes[class_id].empty = 0;
    }
    rxvm_memory_worker_remove_owned_slab(worker, slab);

    slab->owner = 0;
    slab->owner_generation = 0;
    slab->local_free = 0;
    slab->bump_count = 0;
    slab->live_count = 0;
    slab->flags = 0;
    /* The depot reuses class_next as an unowned singly linked chain. */
    slab->class_prev = 0;

    rxvm_memory_mutex_lock(&context->mutex);
    context->depot_returns++;
    retain = context->reserve_count[class_id] <
                     RXVM_MEMORY_DEPOT_PER_CLASS_LIMIT &&
             context->reserve_total < RXVM_MEMORY_DEPOT_GLOBAL_LIMIT;
    if (retain) {
        slab->class_next = context->reserve[class_id];
        context->reserve[class_id] = slab;
        context->reserve_count[class_id]++;
        context->reserve_total++;
    } else {
        context->standard_slabs_to_system++;
    }
    rxvm_memory_mutex_unlock(&context->mutex);

    if (!retain) {
        rxvm_memory_dir_lock();
        rxvm_memory_addr_set_remove(&rxvm_memory_global_slabs,
                                    (uintptr_t)slab, 1);
        rxvm_memory_dir_unlock();
        rxvm_memory_system_slab_free(slab);
    }
}

static void rxvm_memory_stats_allocate(rxvm_memory_worker *worker,
                                       uint8_t class_id,
                                       size_t requested,
                                       size_t capacity,
                                       int oversized) {
    rxvm_memory_class_state *state = 0;
    rxvm_memory_stats *stats = &worker->stats;

    stats->allocation_calls++;
    stats->cumulative_requested_bytes += requested;
    stats->cumulative_capacity_bytes += capacity;
    stats->live_allocations++;
    stats->live_capacity_bytes += capacity;
    if (stats->live_allocations > stats->peak_live_allocations) {
        stats->peak_live_allocations = stats->live_allocations;
    }
    if (stats->live_capacity_bytes > stats->peak_live_capacity_bytes) {
        stats->peak_live_capacity_bytes = stats->live_capacity_bytes;
    }
    if (oversized) {
        stats->oversized_live_allocations++;
        stats->oversized_live_bytes += capacity;
#ifdef CREXX_VM_MEMORY_CENSUS
        {
            size_t bucket = 0;
            size_t upper = 0;
            stats->oversized_allocation_calls++;
            stats->cumulative_oversized_requested_bytes += requested;
            if (requested > stats->maximum_oversized_request_bytes)
                stats->maximum_oversized_request_bytes = requested;
            if (stats->oversized_live_allocations >
                    stats->peak_oversized_live_allocations)
                stats->peak_oversized_live_allocations =
                        stats->oversized_live_allocations;
            if (stats->oversized_live_bytes >
                    stats->peak_oversized_live_bytes)
                stats->peak_oversized_live_bytes =
                        stats->oversized_live_bytes;
            if (requested) {
                bucket = 1u;
                upper = 1u;
                while (upper < requested &&
                        bucket + 1u < RXVM_MEMORY_SIZE_HISTOGRAM_BUCKETS) {
                    if (upper > SIZE_MAX / 2u) {
                        bucket = RXVM_MEMORY_SIZE_HISTOGRAM_BUCKETS - 1u;
                        break;
                    }
                    upper <<= 1u;
                    bucket++;
                }
            }
            stats->oversized_request_histogram[bucket]++;
        }
#endif
        return;
    }
    state = &worker->classes[class_id];
    state->allocation_calls++;
    state->live_allocations++;
    if (state->live_allocations > state->peak_live_allocations) {
        state->peak_live_allocations = state->live_allocations;
    }
}

static void rxvm_memory_stats_free(rxvm_memory_worker *worker,
                                   uint8_t class_id,
                                   size_t capacity,
                                   int oversized) {
    rxvm_memory_stats *stats = &worker->stats;
    stats->free_calls++;
    if (stats->live_allocations) stats->live_allocations--;
    if (stats->live_capacity_bytes >= capacity) {
        stats->live_capacity_bytes -= capacity;
    } else {
        stats->live_capacity_bytes = 0;
    }
    if (oversized) {
        if (stats->oversized_live_allocations) {
            stats->oversized_live_allocations--;
        }
        if (stats->oversized_live_bytes >= capacity) {
            stats->oversized_live_bytes -= capacity;
        } else {
            stats->oversized_live_bytes = 0;
        }
        return;
    }
    if (worker->classes[class_id].live_allocations) {
        worker->classes[class_id].live_allocations--;
    }
}

static void *rxvm_memory_alloc_standard_checked(rxvm_memory_worker *worker,
                                                uint8_t class_id,
                                                size_t requested,
                                                int owner_verified) {
    rxvm_memory_class_state *state;
    rxvm_memory_slab *slab;
    void *result;

    if (!worker || class_id >= RXVM_MEMORY_CLASS_COUNT) return 0;
    if (!owner_verified && !rxvm_memory_worker_is_current_thread_owner(worker)) {
        rxvm_memory_record_wrong_owner(
                worker, RXVM_MEMORY_WRONG_OWNER_ALLOCATION);
        return 0;
    }
    state = &worker->classes[class_id];
    slab = state->available;
    if (!slab) {
        slab = rxvm_memory_depot_acquire(worker, class_id);
        if (!slab) {
            worker->stats.allocation_failures++;
            return 0;
        }
    }

    if (slab->local_free) {
        result = slab->local_free;
        rxvm_memory_asan_unpoison(result, sizeof(void *));
        slab->local_free = *(void **)result;
        rxvm_memory_asan_unpoison(result, slab->slot_size);
    } else {
        result = rxvm_memory_slab_payload(slab) +
                 (size_t)slab->bump_count * slab->slot_size;
        slab->bump_count++;
    }

    if (state->empty == slab) state->empty = 0;
    slab->flags &= (uint8_t)~RXVM_MEMORY_SLAB_FLAG_EMPTY;
    slab->live_count++;
    if (slab->live_count == slab->slot_count) {
        rxvm_memory_class_remove_available(worker, slab);
    }
    rxvm_memory_stats_allocate(worker, class_id, requested,
                               slab->slot_size, 0);
    return result;
}

static void *rxvm_memory_alloc_standard(rxvm_memory_worker *worker,
                                        uint8_t class_id,
                                        size_t requested) {
    return rxvm_memory_alloc_standard_checked(worker, class_id, requested, 0);
}

static void *rxvm_memory_alloc_oversized(rxvm_memory_worker *worker,
                                         size_t size) {
    size_t total;
    void *system_pointer;
    uintptr_t aligned;
    rxvm_memory_extent *extent;
    size_t wanted = size ? size : 1u;

    if (worker && !rxvm_memory_worker_is_current_thread_owner(worker)) {
        rxvm_memory_record_wrong_owner(
                worker, RXVM_MEMORY_WRONG_OWNER_ALLOCATION);
        return 0;
    }
    if (rxvm_memory_size_add_overflows(sizeof(*extent),
                                       RXVM_MEMORY_ALIGNMENT - 1u, &total) ||
        rxvm_memory_size_add_overflows(total, wanted, &total)) {
        if (worker) worker->stats.allocation_failures++;
        return 0;
    }
    if (worker && !rxvm_memory_extent_map_reserve(&worker->extent_map)) {
        worker->stats.allocation_failures++;
        return 0;
    }
    system_pointer = malloc(total);
    if (!system_pointer) {
        if (worker) worker->stats.allocation_failures++;
        return 0;
    }
    aligned = rxvm_memory_align_up((uintptr_t)system_pointer + sizeof(*extent),
                                   RXVM_MEMORY_ALIGNMENT);
    extent = (rxvm_memory_extent *)(aligned - sizeof(*extent));
    {
        int registered = 0;
        rxvm_memory_dir_lock();
        if (rxvm_memory_extent_map_reserve(&rxvm_memory_global_extents)) {
            rxvm_memory_extent_map_insert_reserved(&rxvm_memory_global_extents,
                                                   aligned, extent);
            registered = 1;
        }
        rxvm_memory_dir_unlock();
        if (!registered) {
            free(system_pointer);
            if (worker) worker->stats.allocation_failures++;
            return 0;
        }
    }
    memset(extent, 0, sizeof(*extent));
    extent->magic = RXVM_MEMORY_EXTENT_MAGIC;
    extent->owner = worker;
    extent->context = worker ? worker->context : 0;
    extent->system_pointer = system_pointer;
    extent->requested_size = wanted;
    extent->capacity = wanted;
    if (worker) {
        extent->next = worker->oversized;
        if (worker->oversized) worker->oversized->previous = extent;
        worker->oversized = extent;
        rxvm_memory_extent_map_insert_reserved(&worker->extent_map,
                                               aligned, extent);
        rxvm_memory_stats_allocate(worker, 0, wanted, wanted, 1);
    }
    return (void *)aligned;
}

static inline rxvm_memory_slab *rxvm_memory_validate_slab_slot(
        rxvm_memory_slab *slab,
        uintptr_t address) {
    uintptr_t payload;
    uintptr_t offset;
    uint32_t slot_sz;

    if (!slab ||
        slab->magic != RXVM_MEMORY_SLAB_MAGIC ||
        slab->version_reserved != RXVM_MEMORY_HEADER_VERSION ||
        !(slot_sz = slab->slot_size) ||
        slab->class_id >= RXVM_MEMORY_CLASS_COUNT) {
        return 0;
    }
    payload = (uintptr_t)rxvm_memory_slab_payload(slab);
    if (address < payload || address >= (uintptr_t)slab + RXVM_MEMORY_SLAB_SIZE) {
        return 0;
    }
    offset = address - payload;
    if (__builtin_expect((slot_sz & (slot_sz - 1u)) == 0u, 1)) {
        if ((offset & (uintptr_t)(slot_sz - 1u)) != 0u ||
            offset >= (uintptr_t)slab->slot_count * (uintptr_t)slot_sz) {
            return 0;
        }
    } else if (offset % slot_sz != 0u ||
               offset / slot_sz >= slab->slot_count) {
        return 0;
    }
    return slab;
}

static int rxvm_memory_classify_fast(const void *pointer,
                                     uintptr_t tok,
                                     rxvm_memory_worker *tls,
                                     rxvm_memory_slab **out_slab,
                                     rxvm_memory_extent **out_extent) {
    uintptr_t address;
    uintptr_t base;

    *out_slab = 0;
    *out_extent = 0;
    if (!pointer) return 0;
    address = (uintptr_t)pointer;
    if ((address & (sizeof(void *) - 1u)) != 0u) return 0;
    base = address & ~((uintptr_t)RXVM_MEMORY_SLAB_SIZE - 1u);

    /* Lock-free fast path on the owning worker's initialised tables. */
    if (tls && tls->owner_thread_token == tok && tok != 0u) {
        uint32_t si = RXVM_MEMORY_RECENT_SLAB_IDX(base);
        if (base != 0u &&
            (base == tls->recent_slabs[si] ||
             rxvm_memory_addr_set_contains(&tls->slab_set, base))) {
            rxvm_memory_slab *slab = rxvm_memory_validate_slab_slot(
                    (rxvm_memory_slab *)base, address);
            if (!slab) return 0;
            tls->recent_slabs[si] = base;
            *out_slab = slab;
            return 1;
        }
        if (tls->oversized) {
            rxvm_memory_extent *extent =
                    rxvm_memory_extent_map_find(&tls->extent_map, address);
            if (extent && extent->magic == RXVM_MEMORY_EXTENT_MAGIC) {
                *out_extent = extent;
                return 1;
            }
        }
    }

    /* Authoritative slow path for unentered threads, detached extents,
     * depot slabs, cross-worker ownership checks, and invalid pointers. */
    rxvm_memory_dir_lock();
    if (rxvm_memory_addr_set_contains(&rxvm_memory_global_slabs, base)) {
        rxvm_memory_slab *slab = rxvm_memory_validate_slab_slot(
                (rxvm_memory_slab *)base, address);
        rxvm_memory_dir_unlock();
        if (!slab) return 0;
        *out_slab = slab;
        return 1;
    }
    {
        rxvm_memory_extent *extent =
                rxvm_memory_extent_map_find(&rxvm_memory_global_extents, address);
        if (extent && extent->magic != RXVM_MEMORY_EXTENT_MAGIC) extent = 0;
        rxvm_memory_dir_unlock();
        if (!extent) return 0;
        *out_extent = extent;
        return 1;
    }
}

static int rxvm_memory_classify(const void *pointer,
                                rxvm_memory_slab **out_slab,
                                rxvm_memory_extent **out_extent) {
    uintptr_t tok = rxvm_memory_current_thread_token();
    rxvm_memory_worker *tls = rxvm_memory_tls_for_token(tok);
    return rxvm_memory_classify_fast(pointer, tok, tls, out_slab, out_extent);
}

static rxvm_memory_result rxvm_memory_release_standard_fast(
        rxvm_memory_slab *slab,
        void *pointer,
        uintptr_t tok,
        rxvm_memory_worker *tls) {
    rxvm_memory_worker *worker = slab->owner;
    rxvm_memory_class_state *state;

    if (!worker || slab->owner_generation != worker->generation) {
        return RXVM_MEMORY_INVALID_POINTER;
    }
    if (worker->owner_thread_token != tok || tok == 0u ||
        (tls && tls != worker)) {
        rxvm_memory_record_wrong_owner(
                worker, RXVM_MEMORY_WRONG_OWNER_FREE);
        return RXVM_MEMORY_WRONG_OWNER;
    }
    if (!slab->live_count ||
        ((uintptr_t)pointer - (uintptr_t)rxvm_memory_slab_payload(slab)) >=
                (uintptr_t)slab->bump_count * (uintptr_t)slab->slot_size) {
        worker->stats.invalid_frees++;
        return RXVM_MEMORY_INVALID_POINTER;
    }
    if (__builtin_expect(slab->cow_table_slot != 0u, 0)) {
        size_t slot_idx = ((uintptr_t)pointer -
                           (uintptr_t)rxvm_memory_slab_payload(slab)) /
                          slab->slot_size;
        uint32_t *cow_table = worker->cow_tables[slab->cow_table_slot - 1u];
        if (cow_table && cow_table[slot_idx] > 0u) {
            cow_table[slot_idx]--;
            return RXVM_MEMORY_OK;
        }
    }
#ifndef NDEBUG
    {
        void *free_slot = slab->local_free;
        while (free_slot) {
            void *next_free;
            if (free_slot == pointer) {
                worker->stats.invalid_frees++;
                return RXVM_MEMORY_INVALID_POINTER;
            }
            rxvm_memory_asan_unpoison(free_slot, sizeof(void *));
            next_free = *(void **)free_slot;
            rxvm_memory_asan_poison(free_slot, slab->slot_size);
            free_slot = next_free;
        }
    }
#endif

    state = &worker->classes[slab->class_id];
    if (!(slab->flags & RXVM_MEMORY_SLAB_FLAG_AVAILABLE)) {
        rxvm_memory_class_add_available(worker, slab);
    }
    *(void **)pointer = slab->local_free;
    slab->local_free = pointer;
    /* The free-list link lives inside the released slot.  Poison the complete
     * slot so ASan reports stale VM-value writes at their origin; allocation
     * briefly unpoisons the link before returning the storage to its caller. */
    rxvm_memory_asan_poison(pointer, slab->slot_size);
    slab->live_count--;
    rxvm_memory_stats_free(worker, slab->class_id, slab->slot_size, 0);

    if (slab->live_count == 0) {
        slab->flags |= RXVM_MEMORY_SLAB_FLAG_EMPTY;
        if (!state->empty) {
            state->empty = slab;
        } else if (state->empty != slab) {
            rxvm_memory_depot_return(worker, slab);
        }
    }
    return RXVM_MEMORY_OK;
}

static rxvm_memory_result rxvm_memory_release_extent_fast(
        rxvm_memory_extent *extent,
        uintptr_t tok,
        rxvm_memory_worker *tls) {
    rxvm_memory_worker *worker = extent->owner;

    if (!extent->system_pointer) {
        return RXVM_MEMORY_INVALID_POINTER;
    }
    if (worker &&
        (worker->owner_thread_token != tok || tok == 0u ||
         (tls && tls != worker))) {
        rxvm_memory_record_wrong_owner(
                worker, RXVM_MEMORY_WRONG_OWNER_FREE);
        return RXVM_MEMORY_WRONG_OWNER;
    }
    if (__builtin_expect(extent->cow_extra > 0u, 0)) {
        extent->cow_extra--;
        return RXVM_MEMORY_OK;
    }
    {
        uintptr_t payload = (uintptr_t)((unsigned char *)extent + sizeof(*extent));
        if (worker) {
            if (extent->previous) {
                extent->previous->next = extent->next;
            } else {
                worker->oversized = extent->next;
            }
            if (extent->next) extent->next->previous = extent->previous;
            rxvm_memory_extent_map_remove(&worker->extent_map, payload, 0);
            rxvm_memory_stats_free(worker, 0, extent->capacity, 1);
        }
        rxvm_memory_dir_lock();
        rxvm_memory_extent_map_remove(&rxvm_memory_global_extents, payload, 1);
        rxvm_memory_dir_unlock();
    }
    extent->magic = 0;
    free(extent->system_pointer);
    return RXVM_MEMORY_OK;
}

rxvm_memory_context *rxvm_memory_context_create(void) {
    rxvm_memory_context *context =
            (rxvm_memory_context *)calloc(1, sizeof(*context));
    if (!context) return 0;
    rxvm_memory_mutex_init(&context->mutex);
    context->next_worker_id = 1u;
    context->next_generation = 1u;
    return context;
}

rxvm_memory_worker *rxvm_memory_worker_create(rxvm_memory_context *context) {
    rxvm_memory_worker *worker;
    if (!context) return 0;
    worker = (rxvm_memory_worker *)calloc(1, sizeof(*worker));
    if (!worker) return 0;
    worker->context = context;
    worker->owner_thread_token = rxvm_memory_current_thread_token();

    rxvm_memory_mutex_lock(&context->mutex);
    worker->id = context->next_worker_id++;
    if (!context->next_worker_id) context->next_worker_id = 1u;
    worker->generation = context->next_generation++;
    if (!context->next_generation) context->next_generation = 1u;
    worker->context_next = context->workers;
    context->workers = worker;
    rxvm_memory_mutex_unlock(&context->mutex);
    return worker;
}

rxvm_memory_worker *rxvm_memory_enter(rxvm_memory_worker *worker) {
    uintptr_t tok = rxvm_memory_current_thread_token();
    rxvm_memory_worker *previous = rxvm_memory_tls_worker;
    if (worker && worker->owner_thread_token != tok) {
        fprintf(stderr,
                "RXVM memory worker entry rejected: wrong owner thread\n");
        abort();
    }
    rxvm_memory_tls_worker = worker;
#if !defined(CREXX_VM_SINGLE_THREADED) && !defined(_WIN32)
    if (tok != 0u) {
        uintptr_t prim = __atomic_load_n(&g_primary_thread_token, __ATOMIC_RELAXED);
        if (prim == 0u) {
            uintptr_t expected = 0u;
            (void)pthread_once(&g_primary_key_once, rxvm_memory_init_primary_key);
            if (g_primary_key_ready &&
                __atomic_compare_exchange_n(&g_primary_thread_token, &expected, tok,
                                            0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
                (void)pthread_setspecific(g_primary_cleanup_key, (void *)tok);
                prim = tok;
            } else {
                prim = expected;
            }
        }
        if (prim == tok) {
            __atomic_store_n(&g_primary_tls_worker, worker, __ATOMIC_RELAXED);
        }
    }
#endif
    return previous;
}

void rxvm_memory_leave(rxvm_memory_worker *previous_worker) {
#if !defined(CREXX_VM_SINGLE_THREADED) && !defined(_WIN32)
    uintptr_t tok = rxvm_memory_current_thread_token();
    if (tok != 0u &&
        __atomic_load_n(&g_primary_thread_token, __ATOMIC_RELAXED) == tok) {
        __atomic_store_n(&g_primary_tls_worker, previous_worker, __ATOMIC_RELAXED);
    }
#endif
    rxvm_memory_tls_worker = previous_worker;
}

rxvm_memory_worker *rxvm_memory_current_worker(void) {
    return rxvm_memory_tls_for_token(rxvm_memory_current_thread_token());
}

int rxvm_memory_worker_is_current_thread_owner(
        const rxvm_memory_worker *worker) {
    return worker && worker->owner_thread_token != 0u &&
           worker->owner_thread_token == rxvm_memory_current_thread_token();
}

int rxvm_memory_worker_pressure(const rxvm_memory_worker *worker,
                                uint64_t *live_capacity_bytes,
                                uint64_t *oversized_live_bytes) {
    if (!rxvm_memory_worker_is_current_thread_owner(worker)) return 0;
    if (live_capacity_bytes)
        *live_capacity_bytes = worker->stats.live_capacity_bytes;
    if (oversized_live_bytes)
        *oversized_live_bytes = worker->stats.oversized_live_bytes;
    return 1;
}

void *rxvm_memory_alloc_bytes(rxvm_memory_worker *worker, size_t size) {
    uint8_t class_id;
    int verified = 0;
    if (!worker) {
        uintptr_t tok = rxvm_memory_current_thread_token();
        worker = rxvm_memory_tls_for_token(tok);
        if (worker && worker->owner_thread_token == tok && tok != 0u) verified = 1;
    }
    if (!worker) return rxvm_memory_alloc_oversized(0, size);
    if (rxvm_memory_byte_class(size, &class_id)) {
        return rxvm_memory_alloc_standard_checked(worker, class_id,
                                                  size ? size : 1u, verified);
    }
    return rxvm_memory_alloc_oversized(worker, size);
}

void *rxvm_memory_alloc_unowned_bytes(size_t size) {
    return rxvm_memory_alloc_oversized(0, size);
}

void *rxvm_memory_calloc_bytes(rxvm_memory_worker *worker,
                               size_t count,
                               size_t size) {
    size_t total;
    void *result;
    if (rxvm_memory_size_multiply_overflows(count, size, &total)) {
        if (!worker) worker = rxvm_memory_tls_worker;
        if (worker && !rxvm_memory_worker_is_current_thread_owner(worker)) {
            rxvm_memory_record_wrong_owner(
                    worker, RXVM_MEMORY_WRONG_OWNER_ALLOCATION);
        } else if (worker) {
            worker->stats.allocation_failures++;
        }
        return 0;
    }
    result = rxvm_memory_alloc_bytes(worker, total);
    if (result) memset(result, 0, total);
    return result;
}

void *rxvm_memory_alloc_values(rxvm_memory_worker *worker, size_t count) {
    uint8_t class_id;
    size_t requested;
    int verified = 0;
    if (!worker) {
        uintptr_t tok = rxvm_memory_current_thread_token();
        worker = rxvm_memory_tls_for_token(tok);
        if (worker && worker->owner_thread_token == tok && tok != 0u) verified = 1;
    }
    if (!worker) {
        size_t fallback_size;
        if (rxvm_memory_size_multiply_overflows(count ? count : 1u,
                                                sizeof(value),
                                                &fallback_size)) {
            return 0;
        }
        return rxvm_memory_alloc_oversized(0, fallback_size);
    }
    if (rxvm_memory_size_multiply_overflows(count ? count : 1u,
                                            sizeof(value), &requested)) {
        if (!verified && !rxvm_memory_worker_is_current_thread_owner(worker)) {
            rxvm_memory_record_wrong_owner(
                    worker, RXVM_MEMORY_WRONG_OWNER_ALLOCATION);
        } else {
            worker->stats.allocation_failures++;
        }
        return 0;
    }
    if (rxvm_memory_value_class(count, &class_id)) {
        return rxvm_memory_alloc_standard_checked(worker, class_id, requested,
                                                  verified);
    }
    return rxvm_memory_alloc_oversized(worker, requested);
}

void *rxvm_memory_alloc_reference_cell(rxvm_memory_worker *worker) {
    int verified = 0;
    if (!worker) {
        uintptr_t tok = rxvm_memory_current_thread_token();
        worker = rxvm_memory_tls_for_token(tok);
        if (worker && worker->owner_thread_token == tok && tok != 0u) verified = 1;
    }
    if (!worker) return rxvm_memory_alloc_oversized(0,
                                                   sizeof(rxvm_reference_cell));
    return rxvm_memory_alloc_standard_checked(worker, RXVM_MEMORY_CLASS_REFERENCE,
                                              sizeof(rxvm_reference_cell),
                                              verified);
}

void *rxvm_memory_resize_bytes(rxvm_memory_worker *worker,
                               void *pointer,
                               size_t copy_size,
                               size_t new_size) {
    size_t old_capacity;
    void *replacement;
    rxvm_memory_worker *owner;
    rxvm_memory_slab *slab;
    rxvm_memory_extent *extent;

    if (!pointer) return rxvm_memory_alloc_bytes(worker, new_size);
    if (!new_size) {
        (void)rxvm_memory_release(pointer);
        return 0;
    }
    if (!rxvm_memory_classify(pointer, &slab, &extent)) return 0;
    owner = slab ? slab->owner : extent->owner;
    if (!owner) {
        if (!extent) return 0;
        if (new_size <= extent->capacity) return pointer;
        /* Detached/process-global extents must not adopt the active worker. */
        replacement = rxvm_memory_alloc_unowned_bytes(new_size);
        if (!replacement) return 0;
        old_capacity = extent->capacity;
        if (copy_size > old_capacity) copy_size = old_capacity;
        if (copy_size > new_size) copy_size = new_size;
        if (copy_size) memcpy(replacement, pointer, copy_size);
        if (rxvm_memory_release(pointer) != RXVM_MEMORY_OK) {
            (void)rxvm_memory_release(replacement);
            return 0;
        }
        return replacement;
    }
    if (!worker) worker = owner;
    {
        uintptr_t cur_tok = rxvm_memory_current_thread_token();
        rxvm_memory_worker *cur_tls = rxvm_memory_tls_for_token(cur_tok);
        if (owner->owner_thread_token == 0u ||
            owner->owner_thread_token != cur_tok ||
            (cur_tls && cur_tls != owner) ||
            worker != owner) {
            rxvm_memory_record_wrong_owner(
                    owner, RXVM_MEMORY_WRONG_OWNER_RESIZE);
            return 0;
        }
    }
    worker->stats.reallocation_calls++;
    old_capacity = slab ? (size_t)slab->slot_size : extent->capacity;
    if (slab && new_size <= old_capacity) {
        int is_shared = 0;
        if (__builtin_expect(slab->cow_table_slot != 0u, 0)) {
            size_t slot_idx = ((uintptr_t)pointer -
                               (uintptr_t)rxvm_memory_slab_payload(slab)) /
                              slab->slot_size;
            uint32_t *cow_table = owner->cow_tables[slab->cow_table_slot - 1u];
            if (cow_table && cow_table[slot_idx] > 0u) is_shared = 1;
        }
        if (!is_shared) {
            return pointer;
        }
    }
    replacement = rxvm_memory_alloc_bytes(worker, new_size);
    if (!replacement) return 0;
#ifdef CREXX_VM_MEMORY_CENSUS
    if (old_capacity > RXVM_MEMORY_MAX_STANDARD_SIZE) {
        if (new_size > RXVM_MEMORY_MAX_STANDARD_SIZE)
            worker->stats.resize_oversized_to_oversized++;
        else
            worker->stats.resize_oversized_to_standard++;
    } else if (new_size > RXVM_MEMORY_MAX_STANDARD_SIZE) {
        worker->stats.resize_standard_to_oversized++;
    }
#endif
    if (copy_size > old_capacity) copy_size = old_capacity;
    if (copy_size > new_size) copy_size = new_size;
    if (copy_size) memcpy(replacement, pointer, copy_size);
    if (rxvm_memory_release(pointer) != RXVM_MEMORY_OK) {
        (void)rxvm_memory_release(replacement);
        return 0;
    }
    return replacement;
}

int rxvm_memory_cow_retain(void *pointer) {
    uintptr_t address;
    uintptr_t base;
    uintptr_t tok = rxvm_memory_current_thread_token();
    rxvm_memory_worker *tls = rxvm_memory_tls_for_token(tok);
    uint32_t si;

    if (!pointer || !tls || tls->owner_thread_token != tok || tok == 0u)
        return 0;
    address = (uintptr_t)pointer;
    if ((address & (sizeof(void *) - 1u)) != 0u) return 0;
    base = address & ~((uintptr_t)RXVM_MEMORY_SLAB_SIZE - 1u);
    si = RXVM_MEMORY_RECENT_SLAB_IDX(base);

    if (base != 0u &&
        (base == tls->recent_slabs[si] ||
         rxvm_memory_addr_set_contains(&tls->slab_set, base))) {
        rxvm_memory_slab *slab = rxvm_memory_validate_slab_slot(
                (rxvm_memory_slab *)base, address);
        uint32_t *cow_table;
        size_t slot_idx;
        if (!slab || slab->owner != tls ||
            slab->owner_generation != tls->generation || !slab->live_count)
            return 0;
        slot_idx = (address - (uintptr_t)rxvm_memory_slab_payload(slab)) /
                   slab->slot_size;
        if (slot_idx >= slab->bump_count) return 0;
        cow_table = rxvm_memory_slab_ensure_cow_table(tls, slab);
        if (!cow_table || cow_table[slot_idx] == UINT32_MAX) return 0;
        tls->recent_slabs[si] = base;
        cow_table[slot_idx]++;
        rxvm_memory_note_cow_admitted();
        return 1;
    }

    if (tls->oversized) {
        rxvm_memory_extent *extent =
                rxvm_memory_extent_map_find(&tls->extent_map, address);
        if (extent && extent->magic == RXVM_MEMORY_EXTENT_MAGIC &&
            extent->owner == tls && extent->cow_extra < UINT32_MAX) {
            extent->cow_extra++;
            rxvm_memory_note_cow_admitted();
            return 1;
        }
    }
    return 0;
}

int rxvm_memory_cow_is_unique(const void *pointer) {
    uintptr_t address;
    uintptr_t base;
    uintptr_t tok = rxvm_memory_current_thread_token();
    rxvm_memory_worker *tls = rxvm_memory_tls_for_token(tok);
    uint32_t si;

    if (!pointer || !tls || tls->owner_thread_token != tok || tok == 0u)
        return 0;
    address = (uintptr_t)pointer;
    if ((address & (sizeof(void *) - 1u)) != 0u) return 0;
    base = address & ~((uintptr_t)RXVM_MEMORY_SLAB_SIZE - 1u);
    si = RXVM_MEMORY_RECENT_SLAB_IDX(base);

    if (base != 0u &&
        (base == tls->recent_slabs[si] ||
         rxvm_memory_addr_set_contains(&tls->slab_set, base))) {
        rxvm_memory_slab *slab = rxvm_memory_validate_slab_slot(
                (rxvm_memory_slab *)base, address);
        size_t slot_idx;
        uint32_t *cow_table;
        if (!slab || slab->owner != tls ||
            slab->owner_generation != tls->generation || !slab->live_count)
            return 0;
        if (slab->cow_table_slot == 0u) return 1;
        slot_idx = (address - (uintptr_t)rxvm_memory_slab_payload(slab)) /
                   slab->slot_size;
        if (slot_idx >= slab->bump_count) return 0;
        cow_table = tls->cow_tables[slab->cow_table_slot - 1u];
        return !cow_table || cow_table[slot_idx] == 0u;
    }

    if (tls->oversized) {
        rxvm_memory_extent *extent =
                rxvm_memory_extent_map_find(&tls->extent_map, address);
        if (extent && extent->magic == RXVM_MEMORY_EXTENT_MAGIC &&
            extent->owner == tls) {
            return extent->cow_extra == 0u;
        }
    }
    return 0;
}

rxvm_memory_result rxvm_memory_release(void *pointer) {
    rxvm_memory_slab *slab;
    rxvm_memory_extent *extent;
    uintptr_t tok;
    rxvm_memory_worker *tls;
    if (!pointer) return RXVM_MEMORY_OK;
    tok = rxvm_memory_current_thread_token();
    tls = rxvm_memory_tls_for_token(tok);
    if (rxvm_memory_classify_fast(pointer, tok, tls, &slab, &extent)) {
        if (slab) return rxvm_memory_release_standard_fast(slab, pointer, tok, tls);
        return rxvm_memory_release_extent_fast(extent, tok, tls);
    }
    if (tls) tls->stats.invalid_frees++;
    return RXVM_MEMORY_INVALID_POINTER;
}

size_t rxvm_memory_capacity(const void *pointer) {
    rxvm_memory_slab *slab;
    rxvm_memory_extent *extent;
    if (!rxvm_memory_classify(pointer, &slab, &extent)) return 0u;
    return slab ? (size_t)slab->slot_size : extent->capacity;
}

rxvm_memory_worker *rxvm_memory_owner(const void *pointer) {
    rxvm_memory_slab *slab;
    rxvm_memory_extent *extent;
    if (!rxvm_memory_classify(pointer, &slab, &extent)) return 0;
    return slab ? slab->owner : extent->owner;
}

int rxvm_memory_is_owned(const void *pointer) {
    rxvm_memory_slab *slab;
    rxvm_memory_extent *extent;
    return rxvm_memory_classify(pointer, &slab, &extent);
}

void rxvm_memory_trim(rxvm_memory_context *context) {
    rxvm_memory_slab *release = 0;
    uint8_t class_id;
    if (!context) return;

    rxvm_memory_mutex_lock(&context->mutex);
    context->trim_calls++;
    for (class_id = 0; class_id < RXVM_MEMORY_CLASS_COUNT; class_id++) {
        rxvm_memory_slab *slab = context->reserve[class_id];
        while (slab) {
            rxvm_memory_slab *next = slab->class_next;
            slab->class_next = release;
            release = slab;
            slab = next;
            context->standard_slabs_to_system++;
        }
        context->reserve[class_id] = 0;
        context->reserve_count[class_id] = 0;
    }
    context->reserve_total = 0;
    rxvm_memory_mutex_unlock(&context->mutex);

    while (release) {
        rxvm_memory_slab *next = release->class_next;
        rxvm_memory_dir_lock();
        rxvm_memory_addr_set_remove(&rxvm_memory_global_slabs,
                                    (uintptr_t)release, 1);
        rxvm_memory_dir_unlock();
        rxvm_memory_system_slab_free(release);
        release = next;
    }
}

void rxvm_memory_get_stats(const rxvm_memory_context *context_const,
                           rxvm_memory_stats *stats) {
    rxvm_memory_context *context = (rxvm_memory_context *)context_const;
    rxvm_memory_worker *worker;
    uint8_t class_id;
    if (!stats) return;
    memset(stats, 0, sizeof(*stats));
    if (!context) return;

    rxvm_memory_mutex_lock(&context->mutex);
    stats->standard_slabs_reserved = context->reserve_total;
    stats->standard_slabs_from_system = context->standard_slabs_from_system;
    stats->standard_slabs_to_system = context->standard_slabs_to_system;
    stats->depot_refills = context->depot_refills;
    stats->depot_returns = context->depot_returns;
    stats->depot_hits = context->depot_hits;
    stats->trim_calls = context->trim_calls;
    stats->wrong_owner_allocations = context->wrong_owner_allocations;
    stats->wrong_owner_resizes = context->wrong_owner_resizes;
    stats->wrong_owner_frees = context->wrong_owner_frees;
    worker = context->workers;
    while (worker) {
#define RXVM_MEMORY_ADD_STAT(field) stats->field += worker->stats.field
        RXVM_MEMORY_ADD_STAT(allocation_calls);
        RXVM_MEMORY_ADD_STAT(free_calls);
        RXVM_MEMORY_ADD_STAT(reallocation_calls);
        RXVM_MEMORY_ADD_STAT(allocation_failures);
        RXVM_MEMORY_ADD_STAT(invalid_frees);
        RXVM_MEMORY_ADD_STAT(cumulative_requested_bytes);
        RXVM_MEMORY_ADD_STAT(cumulative_capacity_bytes);
        RXVM_MEMORY_ADD_STAT(live_allocations);
        RXVM_MEMORY_ADD_STAT(live_capacity_bytes);
        RXVM_MEMORY_ADD_STAT(oversized_live_allocations);
        RXVM_MEMORY_ADD_STAT(oversized_live_bytes);
#ifdef CREXX_VM_MEMORY_CENSUS
        RXVM_MEMORY_ADD_STAT(oversized_allocation_calls);
        RXVM_MEMORY_ADD_STAT(cumulative_oversized_requested_bytes);
        RXVM_MEMORY_ADD_STAT(resize_standard_to_oversized);
        RXVM_MEMORY_ADD_STAT(resize_oversized_to_standard);
        RXVM_MEMORY_ADD_STAT(resize_oversized_to_oversized);
#endif
        RXVM_MEMORY_ADD_STAT(standard_slabs_owned);
#undef RXVM_MEMORY_ADD_STAT
        if (worker->stats.peak_live_allocations > stats->peak_live_allocations) {
            stats->peak_live_allocations = worker->stats.peak_live_allocations;
        }
        if (worker->stats.peak_live_capacity_bytes >
            stats->peak_live_capacity_bytes) {
            stats->peak_live_capacity_bytes =
                    worker->stats.peak_live_capacity_bytes;
        }
#ifdef CREXX_VM_MEMORY_CENSUS
        if (worker->stats.peak_oversized_live_allocations >
                stats->peak_oversized_live_allocations)
            stats->peak_oversized_live_allocations =
                    worker->stats.peak_oversized_live_allocations;
        if (worker->stats.peak_oversized_live_bytes >
                stats->peak_oversized_live_bytes)
            stats->peak_oversized_live_bytes =
                    worker->stats.peak_oversized_live_bytes;
        if (worker->stats.maximum_oversized_request_bytes >
                stats->maximum_oversized_request_bytes)
            stats->maximum_oversized_request_bytes =
                    worker->stats.maximum_oversized_request_bytes;
        {
            size_t bucket;
            for (bucket = 0;
                 bucket < RXVM_MEMORY_SIZE_HISTOGRAM_BUCKETS; bucket++)
                stats->oversized_request_histogram[bucket] +=
                        worker->stats.oversized_request_histogram[bucket];
        }
#endif
        for (class_id = 0; class_id < RXVM_MEMORY_CLASS_COUNT; class_id++) {
            stats->class_allocation_calls[class_id] +=
                    worker->classes[class_id].allocation_calls;
            stats->class_live_allocations[class_id] +=
                    worker->classes[class_id].live_allocations;
            if (worker->classes[class_id].peak_live_allocations >
                stats->class_peak_live_allocations[class_id]) {
                stats->class_peak_live_allocations[class_id] =
                        worker->classes[class_id].peak_live_allocations;
            }
        }
        worker = worker->context_next;
    }
    rxvm_memory_mutex_unlock(&context->mutex);
}

size_t rxvm_memory_worker_destroy(rxvm_memory_worker *worker) {
    rxvm_memory_context *context;
    rxvm_memory_worker **cursor;
    rxvm_memory_slab *slab;
    rxvm_memory_extent *extent;
    size_t leaks;
    uint32_t ci;
    if (!worker) return 0;
    if (!rxvm_memory_worker_is_current_thread_owner(worker)) {
        fprintf(stderr,
                "RXVM memory worker teardown rejected: wrong owner thread\n");
        abort();
    }
    context = worker->context;
    leaks = (size_t)worker->stats.live_allocations;
    if (rxvm_memory_tls_worker == worker) rxvm_memory_tls_worker = 0;
#if !defined(CREXX_VM_SINGLE_THREADED) && !defined(_WIN32)
    if (__atomic_load_n(&g_primary_tls_worker, __ATOMIC_RELAXED) == worker) {
        __atomic_store_n(&g_primary_tls_worker, (rxvm_memory_worker *)0,
                         __ATOMIC_RELAXED);
    }
#endif

    rxvm_memory_mutex_lock(&context->mutex);
    cursor = &context->workers;
    while (*cursor) {
        if (*cursor == worker) {
            *cursor = worker->context_next;
            break;
        }
        cursor = &(*cursor)->context_next;
    }
    rxvm_memory_mutex_unlock(&context->mutex);

    extent = worker->oversized;
    while (extent) {
        rxvm_memory_extent *next = extent->next;
        uintptr_t payload = (uintptr_t)((unsigned char *)extent + sizeof(*extent));
        rxvm_memory_dir_lock();
        rxvm_memory_extent_map_remove(&rxvm_memory_global_extents, payload, 1);
        rxvm_memory_dir_unlock();
        extent->magic = 0;
        free(extent->system_pointer);
        extent = next;
    }
    worker->oversized = 0;

    while ((slab = worker->owned_slabs) != 0) {
        slab->live_count = 0;
        rxvm_memory_depot_return(worker, slab);
    }
    for (ci = 0u; ci < worker->cow_tables_count; ++ci) {
        free(worker->cow_tables[ci]);
    }
    free(worker->cow_tables);
    free(worker->cow_free_slots);
    free(worker->slab_set.keys);
    free(worker->extent_map.keys);
    free(worker->extent_map.values);
    free(worker);
    return leaks;
}

size_t rxvm_memory_context_destroy(rxvm_memory_context *context) {
    size_t leaks = 0;
    if (!context) return 0;
    while (context->workers) {
        leaks += rxvm_memory_worker_destroy(context->workers);
    }
    rxvm_memory_trim(context);
    rxvm_memory_mutex_destroy(&context->mutex);
    free(context);
    return leaks;
}
