/* cREXX License (MIT). One maintained ownership algorithm shared by the
 * original CLI and private bulk provider. Import/fixture/oracle stay outside. */
#define _POSIX_C_SOURCE 200809L
#include "ownership-core.h"
#include <stdlib.h>
#include <time.h>

uint64_t ownership_clock(Kernel *k) {
    struct timespec t;
    if (!k->timers) return 0;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) { k->error = OWNERSHIP_SYSTEM; return 0; }
    return (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
}
void *ownership_cells(Kernel *k, size_t count, size_t bytes) {
    void *p;
    if (k->error) return NULL;
    if (!bytes || count > SIZE_MAX / bytes) { k->error = OWNERSHIP_INVALID; return NULL; }
    p = calloc(count ? count : 1, bytes);
    if (!p) k->error = OWNERSHIP_NOMEM;
    return p;
}
int ownership_cell(int root, int facet) { return (root - 1) * FACETS + facet + 1; }
int ownership_at(const Kernel *k, int root, int facet) { return k->state[ownership_cell(root, facet)]; }
static int ownership_maximum(int a, int b) { return a > b ? a : b; }
int ownership_rootnode(Kernel *k, int bank, int index) {
    int r, slot = (bank - 1) * k->size + index + 1;
    if (k->error) return 0;
    if (k->counts) k->root_lookups++;
    if (k->dense) {
        if (k->counts) { if (k->phase == 1) k->census_probes++; else k->edge_probes++; }
        if (k->map[slot]) return k->map[slot];
    } else {
        for (r = 1; r <= k->count; r++) {
            if (k->counts) { if (k->phase == 1) k->census_probes++; else k->edge_probes++; }
            if (k->bank[r] == bank && k->index[r] == index) return r;
        }
    }
    if (k->count >= k->roots) { k->error = OWNERSHIP_INVALID; return 0; }
    r = ++k->count;
    k->bank[r] = bank; k->index[r] = index; k->owned[r] = bank == 1;
    /* Frozen projection: owned roots are explicitly prefix-cleared. */
    k->state[ownership_cell(r, V)] = bank == 1 ? 0 : 2;
    k->state[ownership_cell(r, C)] = bank == 1 ? 0 : 2;
    if (k->dense) k->map[slot] = r;
    if (k->counts) k->root_creates++;
    return r;
}
void ownership_task(Kernel *k, int kind, int destination, int source) {
    Task *t;
    if (k->error) return;
    if (k->task_count >= 4 * k->roots) { k->error = OWNERSHIP_INVALID; return; }
    t = &k->tasks[++k->task_count];
    t->kind = kind; t->d = destination; t->s = source;
}
static void ownership_dependency(Kernel *k, int root, int facet, int t) {
    int c = ownership_cell(root, facet), a = k->dep_count + 1;
    if (k->error) return;
    if (a > k->dep_capacity) { k->error = OWNERSHIP_INVALID; return; }
    k->dep_count = a;
    k->dep_task[a] = t; k->dep_next[a] = k->head[c]; k->head[c] = a;
    if (k->counts) k->dependency_arcs++;
}
void ownership_dependencies(Kernel *k) {
    int t, j;
    uint64_t started = ownership_clock(k);
    if (k->error || !k->worklist) return;
    /* Exact admitted bound: 7A + 2R + E*(1 + 3O) + P + C; E <= 1. */
    k->dep_capacity = k->roots * 16 + 16;
    k->head = ownership_cells(k, k->roots * FACETS + 1, sizeof(int));
    k->dep_task = ownership_cells(k, k->dep_capacity + 1, sizeof(int));
    k->dep_next = ownership_cells(k, k->dep_capacity + 1, sizeof(int));
    k->queue = ownership_cells(k, k->task_count, sizeof(int));
    k->pending = ownership_cells(k, k->task_count + 1, sizeof(int));
    if (k->error) return;
    for (t = 1; t <= k->task_count && !k->error; t++) {
        Task x = k->tasks[t];
        if (x.kind == ALIAS) {
            ownership_dependency(k,x.d,I,t); ownership_dependency(k,x.d,P,t); ownership_dependency(k,x.s,P,t);
            ownership_dependency(k,x.s,V,t); ownership_dependency(k,x.d,W,t); ownership_dependency(k,x.s,W,t); ownership_dependency(k,x.s,C,t);
        } else if (x.kind == NODE) {
            ownership_dependency(k,x.d,P,t); ownership_dependency(k,x.d,W,t);
            if (k->bank[x.d] == 3) {
                ownership_dependency(k,x.d,I,t);
                for (j = 1; j <= k->roots; j++) if (k->owned[j]) {
                    ownership_dependency(k,j,I,t); ownership_dependency(k,j,V,t); ownership_dependency(k,j,C,t);
                }
            }
        } else ownership_dependency(k,x.s,x.kind == PAYLOAD ? V : C,t);
    }
    k->deps_ns = ownership_clock(k) - started;
}
static void ownership_enqueue(Kernel *k, int t) {
    if (k->error) return;
    if (k->pending[t]) { if (k->counts) k->dedups++; return; }
    if (k->qsize == k->task_count) { k->error = OWNERSHIP_INVALID; return; }
    k->queue[k->qtail] = t; k->qtail = (k->qtail + 1) % k->task_count;
    k->qsize++; k->pending[t] = 1; if (k->counts) k->pushes++;
}
static void ownership_join(Kernel *k, int root, int facet, int value) {
    int c = ownership_cell(root, facet), a;
    if (k->error || value <= k->state[c]) return;
    k->state[c] = value; k->changed = 1;
    if (k->counts) k->changes++;
    if (k->worklist) for (a = k->head[c]; a; a = k->dep_next[a]) {
        if (k->counts) k->dep_visits++;
        ownership_enqueue(k, k->dep_task[a]);
    }
}
static void ownership_apply(Kernel *k, int t) {
    Task x = k->tasks[t]; int d = x.d, s = x.s, j;
    if (k->error) return;
    if (x.kind == ALIAS) {
        if (k->counts) k->alias_apps++;
        ownership_join(k,s,I,ownership_at(k,d,I)); ownership_join(k,s,P,ownership_at(k,d,P));
        ownership_join(k,d,V,ownership_maximum(ownership_at(k,s,V),ownership_at(k,s,P)));
        ownership_join(k,s,W,ownership_at(k,d,W)); ownership_join(k,d,C,ownership_maximum(ownership_at(k,s,C),ownership_at(k,s,W)));
    } else if (x.kind == NODE) {
        if (k->counts) k->node_apps++;
        ownership_join(k,d,V,ownership_at(k,d,P)); ownership_join(k,d,C,ownership_at(k,d,W));
        if (k->bank[d] != 3) return;
        for (j = 1; j <= k->roots && !k->error; j++) {
            if (k->counts) k->exposed_probes++;
            if (!k->owned[j] || !ownership_at(k,j,I)) continue;
            ownership_join(k,j,I,ownership_at(k,d,I)); ownership_join(k,j,P,ownership_at(k,d,P)); ownership_join(k,d,V,ownership_at(k,j,V));
            ownership_join(k,j,W,ownership_at(k,d,W)); ownership_join(k,d,C,ownership_at(k,j,C));
        }
    } else if (x.kind == PAYLOAD) {
        if (k->counts) k->payload_apps++;
        ownership_join(k,d,P,ownership_at(k,s,V));
    } else {
        if (k->counts) k->copy_apps++;
        ownership_join(k,d,W,ownership_at(k,s,C));
    }
}
void ownership_closure(Kernel *k) {
    int t; uint64_t started = ownership_clock(k);
    if (k->error) return;
    if (k->worklist) {
        /* Nodes first deliberately exercise late exposed-identity activation. */
        for (t = k->alias_count + 1; t <= k->alias_count + k->roots; t++) ownership_enqueue(k,t);
        for (t = 1; t <= k->alias_count; t++) ownership_enqueue(k,t);
        for (t = k->alias_count + k->roots + 1; t <= k->task_count; t++) ownership_enqueue(k,t);
        while (k->qsize && !k->error) {
            t = k->queue[k->qhead]; k->qhead = (k->qhead + 1) % k->task_count;
            k->qsize--; k->pending[t] = 0; if (k->counts) k->pops++;
            ownership_apply(k,t);
        }
    } else do {
        k->changed = 0; if (k->counts) k->sweeps++;
        for (t = 1; t <= k->task_count && !k->error; t++) ownership_apply(k,t);
    } while (k->changed && !k->error);
    k->closure_ns = ownership_clock(k) - started;
}
void ownership_release(Kernel *k) {
    free(k->bank); free(k->index); free(k->owned); free(k->state); free(k->map);
    free(k->snapshot); free(k->tasks); free(k->head); free(k->dep_task); free(k->dep_next);
    free(k->queue); free(k->pending);
    k->bank = k->index = k->owned = k->state = k->map = k->snapshot = NULL;
    k->tasks = NULL; k->head = k->dep_task = k->dep_next = NULL;
    k->queue = k->pending = NULL;
}
