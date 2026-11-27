/* cREXX License (MIT). Bounded ownership algorithm experiment.
 * The contract and independent cell oracle are in ../common/ownership-contract.md.
 * No production target decoding, catalogue, provider or LLVM dependency.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { I = 0, P, V, W, C, FACETS };
enum { ALIAS = 1, NODE, PAYLOAD, COPY };
typedef struct { int kind, d, s; } Task;
typedef struct {
    int size, roots, fixture, worklist, dense, counts, timers;
    int count, task_count, alias_count, payload_count, copy_count;
    int *bank, *index, *owned, *state, *map, *snapshot;
    Task *tasks;
    int *head, *dep_task, *dep_next, dep_count, dep_capacity;
    int *queue, *pending, qhead, qtail, qsize;
    uint64_t census_probes, edge_probes, root_creates, root_lookups;
    uint64_t dependency_arcs, node_apps, alias_apps, payload_apps, copy_apps;
    uint64_t exposed_probes, changes, sweeps, pushes, pops, dedups, dep_visits;
    uint64_t snapshot_cells, digest;
    uint64_t census_ns, edges_ns, deps_ns, closure_ns, snapshot_ns, oracle_ns;
    int phase, changed, failures;
} Kernel;

static uint64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) exit(2);
    return (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
}
static uint64_t kernel_clock(const Kernel *k) {
    return k->timers ? now_ns() : 0;
}
static void *cells(size_t count, size_t bytes) {
    void *p = calloc(count, bytes);
    if (!p) { fputs("ownership allocation failed\n", stderr); exit(2); }
    return p;
}
static int cell(int root, int facet) { return (root - 1) * FACETS + facet + 1; }
static int at(const Kernel *k, int root, int facet) { return k->state[cell(root, facet)]; }
static int maximum(int a, int b) { return a > b ? a : b; }
static void key(const Kernel *k, int ordinal, int *bank, int *index) {
    *bank = 1; *index = ordinal - 1;
    if (k->fixture == 2 && ordinal == k->roots) { *bank = 3; *index = 0; }
    else if (k->fixture == 2 && (ordinal - 1) % 8 == 6) {
        *bank = 2; *index = (ordinal - 1) / 8;
    }
}
static int rootnode(Kernel *k, int bank, int index) {
    int r, slot = (bank - 1) * k->size + index + 1;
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
    r = ++k->count;
    k->bank[r] = bank; k->index[r] = index; k->owned[r] = bank == 1;
    /* Frozen projection: owned roots are explicitly prefix-cleared. */
    k->state[cell(r, V)] = bank == 1 ? 0 : 2;
    k->state[cell(r, C)] = bank == 1 ? 0 : 2;
    if (k->dense) k->map[slot] = r;
    if (k->counts) k->root_creates++;
    return r;
}
static int lookup(Kernel *k, int ordinal) {
    int bank, index;
    key(k, ordinal, &bank, &index);
    return rootnode(k, bank, index);
}
static void task(Kernel *k, int kind, int destination, int source) {
    Task *t = &k->tasks[++k->task_count];
    t->kind = kind; t->d = destination; t->s = source;
}
static void edge(Kernel *k, int kind, int destination, int source) {
    int d = lookup(k, destination), s = lookup(k, source);
    task(k, kind, d, s);
}
static void prepare(Kernel *k) {
    int i, b, bank, index;
    uint64_t started = kernel_clock(k), marked;
    k->phase = 1;
    k->bank = cells(k->roots + 1, sizeof(int));
    k->index = cells(k->roots + 1, sizeof(int));
    k->owned = cells(k->roots + 1, sizeof(int));
    k->state = cells(k->roots * FACETS + 1, sizeof(int));
    if (k->dense) k->map = cells(k->size * 3 + 1, sizeof(int));
    for (i = 1; i <= k->roots; i++) { key(k, i, &bank, &index); (void)rootnode(k, bank, index); }
    if (k->fixture == 2) {
        for (b = 0; b < k->size; b += 8) {
            k->state[cell(b + 1, I)] = 1;
            k->state[cell(b + 7, I)] = 1;
        }
        k->state[cell(k->roots, I)] = 2;
        k->state[cell(k->roots, P)] = 1;
        k->state[cell(k->roots, W)] = 1;
    } else {
        k->state[cell(1, P)] = 1; k->state[cell(1, C)] = 2;
    }
    marked = kernel_clock(k); k->census_ns = marked - started; started = marked;
    k->phase = 2;
    k->tasks = cells(k->roots * 4 + 1, sizeof(Task));
    if (k->fixture == 2) for (b = 0; b < k->size; b += 8) {
        edge(k, ALIAS, b + 1, b + 2);
        edge(k, ALIAS, b + 4, b + 5);
        edge(k, ALIAS, b + 7, b + 6);
    }
    k->alias_count = k->task_count;
    for (i = 1; i <= k->roots; i++) task(k, NODE, i, 0);
    if (k->fixture == 2) for (b = 0; b < k->size; b += 8) {
        edge(k, PAYLOAD, b + 3, b + 2);
        edge(k, PAYLOAD, b + 3, k->roots);
        edge(k, PAYLOAD, b + 1, b + 3);
    } else for (i = 1; i < k->size; i++) {
        int s = k->fixture == 1 ? k->size - i : i;
        edge(k, PAYLOAD, s + 1, s);
    }
    k->payload_count = k->task_count - k->alias_count - k->roots;
    if (k->fixture == 2) for (b = 0; b < k->size; b += 8) {
        edge(k, COPY, b + 4, b + 3);
        edge(k, COPY, b + 4, k->roots);
        edge(k, COPY, b + 1, b + 2);
    } else for (i = 1; i < k->size; i++) {
        int s = k->fixture == 1 ? k->size - i : i;
        edge(k, COPY, s + 1, s);
    }
    k->copy_count = k->task_count - k->alias_count - k->roots - k->payload_count;
    k->edges_ns = kernel_clock(k) - started;
}
static void dependency(Kernel *k, int root, int facet, int t) {
    int c = cell(root, facet), a = ++k->dep_count;
    if (a > k->dep_capacity) { fputs("ownership dependency bound failed\n", stderr); exit(2); }
    k->dep_task[a] = t; k->dep_next[a] = k->head[c]; k->head[c] = a;
    if (k->counts) k->dependency_arcs++;
}
static void dependencies(Kernel *k) {
    int t, j;
    uint64_t started = kernel_clock(k);
    if (!k->worklist) return;
    /* At most 7A + 2N + 3O + 3 + P + C, with one exposed root. */
    k->dep_capacity = k->roots * 16 + 16;
    k->head = cells(k->roots * FACETS + 1, sizeof(int));
    k->dep_task = cells(k->dep_capacity + 1, sizeof(int));
    k->dep_next = cells(k->dep_capacity + 1, sizeof(int));
    k->queue = cells(k->task_count, sizeof(int));
    k->pending = cells(k->task_count + 1, sizeof(int));
    for (t = 1; t <= k->task_count; t++) {
        Task x = k->tasks[t];
        if (x.kind == ALIAS) {
            dependency(k,x.d,I,t); dependency(k,x.d,P,t); dependency(k,x.s,P,t);
            dependency(k,x.s,V,t); dependency(k,x.d,W,t); dependency(k,x.s,W,t); dependency(k,x.s,C,t);
        } else if (x.kind == NODE) {
            dependency(k,x.d,P,t); dependency(k,x.d,W,t);
            if (k->bank[x.d] == 3) {
                dependency(k,x.d,I,t);
                for (j = 1; j <= k->roots; j++) if (k->owned[j]) {
                    dependency(k,j,I,t); dependency(k,j,V,t); dependency(k,j,C,t);
                }
            }
        } else dependency(k,x.s,x.kind == PAYLOAD ? V : C,t);
    }
    k->deps_ns = kernel_clock(k) - started;
}
static void enqueue(Kernel *k, int t) {
    if (k->pending[t]) { if (k->counts) k->dedups++; return; }
    if (k->qsize == k->task_count) { fputs("ownership queue bound failed\n", stderr); exit(2); }
    k->queue[k->qtail] = t; k->qtail = (k->qtail + 1) % k->task_count;
    k->qsize++; k->pending[t] = 1; if (k->counts) k->pushes++;
}
static void join(Kernel *k, int root, int facet, int value) {
    int c = cell(root, facet), a;
    if (value <= k->state[c]) return;
    k->state[c] = value; k->changed = 1;
    if (k->counts) k->changes++;
    if (k->worklist) for (a = k->head[c]; a; a = k->dep_next[a]) {
        if (k->counts) k->dep_visits++;
        enqueue(k, k->dep_task[a]);
    }
}
static void apply(Kernel *k, int t) {
    Task x = k->tasks[t]; int d = x.d, s = x.s, j;
    if (x.kind == ALIAS) {
        if (k->counts) k->alias_apps++;
        join(k,s,I,at(k,d,I)); join(k,s,P,at(k,d,P));
        join(k,d,V,maximum(at(k,s,V),at(k,s,P)));
        join(k,s,W,at(k,d,W)); join(k,d,C,maximum(at(k,s,C),at(k,s,W)));
    } else if (x.kind == NODE) {
        if (k->counts) k->node_apps++;
        join(k,d,V,at(k,d,P)); join(k,d,C,at(k,d,W));
        if (k->bank[d] != 3) return;
        for (j = 1; j <= k->roots; j++) {
            if (k->counts) k->exposed_probes++;
            if (!k->owned[j] || !at(k,j,I)) continue;
            join(k,j,I,at(k,d,I)); join(k,j,P,at(k,d,P)); join(k,d,V,at(k,j,V));
            join(k,j,W,at(k,d,W)); join(k,d,C,at(k,j,C));
        }
    } else if (x.kind == PAYLOAD) {
        if (k->counts) k->payload_apps++;
        join(k,d,P,at(k,s,V));
    } else {
        if (k->counts) k->copy_apps++;
        join(k,d,W,at(k,s,C));
    }
}
static void closure(Kernel *k) {
    int t; uint64_t started = kernel_clock(k);
    if (k->worklist) {
        /* Nodes first deliberately exercise late exposed-identity activation. */
        for (t = k->alias_count + 1; t <= k->alias_count + k->roots; t++) enqueue(k,t);
        for (t = 1; t <= k->alias_count; t++) enqueue(k,t);
        for (t = k->alias_count + k->roots + 1; t <= k->task_count; t++) enqueue(k,t);
        while (k->qsize) {
            t = k->queue[k->qhead]; k->qhead = (k->qhead + 1) % k->task_count;
            k->qsize--; k->pending[t] = 0; if (k->counts) k->pops++;
            apply(k,t);
        }
    } else do {
        k->changed = 0; if (k->counts) k->sweeps++;
        for (t = 1; t <= k->task_count; t++) apply(k,t);
    } while (k->changed);
    k->closure_ns = kernel_clock(k) - started;
}
static int expected(const Kernel *k, int root, int facet) {
    static const int mixed[8][5] = {
        {2,2,2,1,1}, {2,2,2,1,1}, {0,2,2,0,0}, {0,0,0,2,2},
        {0,0,0,2,2}, {2,1,1,1,1}, {1,0,2,0,2}, {0,0,0,0,0}
    };
    static const int exposed[5] = {2,1,2,1,2};
    if (k->fixture == 2) return root == k->roots ? exposed[facet] : mixed[(root-1)%8][facet];
    if (facet == I) return 0;
    if (facet == P || facet == V) return 1;
    if (facet == W && root == 1) return 0;
    return 2;
}
static void snapshot(Kernel *k) {
    int r, f, c; uint64_t expected_digest = 0, started = kernel_clock(k);
    k->snapshot = cells(k->roots * FACETS + 1, sizeof(int));
    for (r = 1; r <= k->roots; r++) for (f = 0; f < FACETS; f++) {
        c = cell(r,f); k->snapshot[c] = k->state[c];
        if (k->counts) k->snapshot_cells++;
    }
    k->snapshot_ns = kernel_clock(k) - started; started = kernel_clock(k);
    for (r = 1; r <= k->roots; r++) for (f = 0; f < FACETS; f++) {
        c = cell(r,f);
        if (k->snapshot[c] != expected(k,r,f)) k->failures++;
        k->digest = (k->digest * 131 + (uint64_t)k->snapshot[c] + 1) % 1000000007;
        expected_digest = (expected_digest * 131 + (uint64_t)expected(k,r,f) + 1) % 1000000007;
    }
    if (k->digest != expected_digest) k->failures++;
    /* A real cell copy must survive a later mutation of its source. */
    c = cell(1,I); k->state[c] = 2 - k->state[c];
    if (k->snapshot[c] != expected(k,1,I)) k->failures++;
    k->oracle_ns = kernel_clock(k) - started;
}
static void release(Kernel *k) {
    free(k->bank); free(k->index); free(k->owned); free(k->state); free(k->map);
    free(k->snapshot); free(k->tasks); free(k->head); free(k->dep_task); free(k->dep_next);
    free(k->queue); free(k->pending);
}
static int number(const char *text) {
    char *end; long n = strtol(text,&end,10);
    if (!*text || *end || n < 0 || n > 4096) return -1;
    return (int)n;
}
int main(int argc, char **argv) {
    Kernel k = {0}, config; int a, iteration, iterations = 1, failures = 0;
    uint64_t started, clean_started, batch_started, batch_elapsed, timings[8] = {0}; double divisor;
    char report[4096];
    const char *fixture = "forward", *algorithm = "sweep", *index = "linear";
    k.size = 32; k.counts = 1; k.timers = 1;
    for (a = 1; a < argc; a += 2) {
        if (a + 1 == argc) goto usage;
        if (!strcmp(argv[a],"--size")) k.size = number(argv[a+1]);
        else if (!strcmp(argv[a],"--case")) fixture = argv[a+1];
        else if (!strcmp(argv[a],"--algorithm")) algorithm = argv[a+1];
        else if (!strcmp(argv[a],"--index")) index = argv[a+1];
        else if (!strcmp(argv[a],"--counts")) k.counts = number(argv[a+1]);
        else if (!strcmp(argv[a],"--iterations")) iterations = number(argv[a+1]);
        else if (!strcmp(argv[a],"--timers")) k.timers = number(argv[a+1]);
        else goto usage;
    }
    if (!strcmp(fixture,"forward")) k.fixture = 0;
    else if (!strcmp(fixture,"reverse")) k.fixture = 1;
    else if (!strcmp(fixture,"feedback")) k.fixture = 2;
    else goto usage;
    if (!strcmp(algorithm,"worklist")) k.worklist = 1;
    else if (strcmp(algorithm,"sweep")) goto usage;
    if (!strcmp(index,"dense")) k.dense = 1;
    else if (strcmp(index,"linear")) goto usage;
    if (k.size < 8 || k.size > 2048 || (k.fixture == 2 && k.size % 8) || k.counts < 0 || k.counts > 1 || iterations < 1 || k.timers < 0 || k.timers > 1) goto usage;
    k.roots = k.size + (k.fixture == 2);
    config = k;
    batch_started = now_ns();
    for (iteration = 0; iteration < iterations; iteration++) {
        k = config;
        started = kernel_clock(&k); prepare(&k); dependencies(&k); closure(&k); snapshot(&k);
        timings[6] += kernel_clock(&k) - started;
        timings[0] += k.census_ns; timings[1] += k.edges_ns; timings[2] += k.deps_ns;
        timings[3] += k.closure_ns; timings[4] += k.snapshot_ns; timings[5] += k.oracle_ns;
        failures += k.failures;
        if (iteration + 1 == iterations) (void)snprintf(report, sizeof(report),"OWNERSHIP_KERNEL|engine=C|status=%s|case=%s|size=%d|algorithm=%s|index=%s|counts=%d|timers=%d|iterations=%d|counter.scope=owner|time.scope=mean"
           "|roots=%d|aliases=%d|payloads=%d|copies=%d|tasks=%d|dependencies=%d"
           "|root.probes.census=%llu|root.probes.edges=%llu|root.lookups=%llu|root.creates=%llu"
           "|node.applications=%llu|alias.applications=%llu|payload.applications=%llu|copy.applications=%llu"
           "|exposed.probes=%llu|facet.changes=%llu|sweeps=%llu|queue.pushes=%llu|queue.pops=%llu"
           "|queue.dedups=%llu|dependency.visits=%llu|snapshot.cells=%llu|digest=%llu|failures=%d",
           failures ? "failed" : "ok", fixture,k.size,algorithm,index,k.counts,k.timers,iterations,
           k.roots,k.alias_count,k.payload_count,k.copy_count,k.task_count,k.dep_count,
           (unsigned long long)k.census_probes,(unsigned long long)k.edge_probes,
           (unsigned long long)k.root_lookups,(unsigned long long)k.root_creates,
           (unsigned long long)k.node_apps,(unsigned long long)k.alias_apps,
           (unsigned long long)k.payload_apps,(unsigned long long)k.copy_apps,
           (unsigned long long)k.exposed_probes,(unsigned long long)k.changes,(unsigned long long)k.sweeps,
           (unsigned long long)k.pushes,(unsigned long long)k.pops,(unsigned long long)k.dedups,
           (unsigned long long)k.dep_visits,(unsigned long long)k.snapshot_cells,(unsigned long long)k.digest,k.failures);
        clean_started = kernel_clock(&k); release(&k); timings[7] += kernel_clock(&k) - clean_started;
    }
    batch_elapsed = now_ns() - batch_started;
    divisor = (double)iterations * 1000.0;
    printf("%s|census.us=%.3f|edges.us=%.3f|dependencies.us=%.3f|closure.us=%.3f|snapshot.us=%.3f"
           "|oracle.us=%.3f|total.us=%.3f|cleanup.us=%.3f|batch.failures=%d|batch.wall.us=%.3f|batch.wall.scope=batch\n",
           report,timings[0]/divisor,timings[1]/divisor,timings[2]/divisor,timings[3]/divisor,
           timings[4]/divisor,timings[5]/divisor,timings[6]/divisor,timings[7]/divisor,failures,
           (double)batch_elapsed/1000.0);
    return failures ? 1 : 0;
usage:
    fputs("usage: ownership-kernel [--size 8..2048] [--case forward|reverse|feedback] [--algorithm sweep|worklist] [--index linear|dense] [--counts 0|1] [--timers 0|1] [--iterations 1..4096]\n",stderr);
    return 2;
}
