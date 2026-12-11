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

#include "ownership-core.h"

static uint64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) exit(2);
    return (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
}
static void key(const Kernel *k, int ordinal, int *bank, int *index) {
    *bank = 1; *index = ordinal - 1;
    if (k->fixture == 2 && ordinal == k->roots) { *bank = 3; *index = 0; }
    else if (k->fixture == 2 && (ordinal - 1) % 8 == 6) {
        *bank = 2; *index = (ordinal - 1) / 8;
    }
}
static int lookup(Kernel *k, int ordinal) {
    int bank, index;
    key(k, ordinal, &bank, &index);
    return ownership_rootnode(k, bank, index);
}
static void edge(Kernel *k, int kind, int destination, int source) {
    int d = lookup(k, destination), s = lookup(k, source);
    ownership_task(k, kind, d, s);
}
static void prepare(Kernel *k) {
    int i, b, bank, index;
    uint64_t started = ownership_clock(k), marked;
    k->phase = 1;
    k->bank = ownership_cells(k, k->roots + 1, sizeof(int));
    k->index = ownership_cells(k, k->roots + 1, sizeof(int));
    k->owned = ownership_cells(k, k->roots + 1, sizeof(int));
    k->state = ownership_cells(k, k->roots * FACETS + 1, sizeof(int));
    if (k->dense) k->map = ownership_cells(k, k->size * 3 + 1, sizeof(int));
    if (k->error) return;
    for (i = 1; i <= k->roots; i++) { key(k, i, &bank, &index); (void)ownership_rootnode(k, bank, index); }
    if (k->fixture == 2) {
        for (b = 0; b < k->size; b += 8) {
            k->state[ownership_cell(b + 1, I)] = 1;
            k->state[ownership_cell(b + 7, I)] = 1;
        }
        k->state[ownership_cell(k->roots, I)] = 2;
        k->state[ownership_cell(k->roots, P)] = 1;
        k->state[ownership_cell(k->roots, W)] = 1;
    } else {
        k->state[ownership_cell(1, P)] = 1; k->state[ownership_cell(1, C)] = 2;
    }
    marked = ownership_clock(k); k->census_ns = marked - started; started = marked;
    k->phase = 2;
    k->tasks = ownership_cells(k, k->roots * 4 + 1, sizeof(Task));
    if (k->error) return;
    if (k->fixture == 2) for (b = 0; b < k->size; b += 8) {
        edge(k, ALIAS, b + 1, b + 2);
        edge(k, ALIAS, b + 4, b + 5);
        edge(k, ALIAS, b + 7, b + 6);
    }
    k->alias_count = k->task_count;
    for (i = 1; i <= k->roots; i++) ownership_task(k, NODE, i, 0);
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
    k->edges_ns = ownership_clock(k) - started;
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
    int r, f, c; uint64_t expected_digest = 0, started = ownership_clock(k);
    if (k->error) return;
    k->snapshot = ownership_cells(k, k->roots * FACETS + 1, sizeof(int));
    if (k->error) return;
    for (r = 1; r <= k->roots; r++) for (f = 0; f < FACETS; f++) {
        c = ownership_cell(r,f); k->snapshot[c] = k->state[c];
        if (k->counts) k->snapshot_cells++;
    }
    k->snapshot_ns = ownership_clock(k) - started; started = ownership_clock(k);
    for (r = 1; r <= k->roots; r++) for (f = 0; f < FACETS; f++) {
        c = ownership_cell(r,f);
        if (k->snapshot[c] != expected(k,r,f)) k->failures++;
        k->digest = (k->digest * 131 + (uint64_t)k->snapshot[c] + 1) % 1000000007;
        expected_digest = (expected_digest * 131 + (uint64_t)expected(k,r,f) + 1) % 1000000007;
    }
    if (k->digest != expected_digest) k->failures++;
    /* A real cell copy must survive a later mutation of its source. */
    c = ownership_cell(1,I); k->state[c] = 2 - k->state[c];
    if (k->snapshot[c] != expected(k,1,I)) k->failures++;
    k->oracle_ns = ownership_clock(k) - started;
}
static int number(const char *text) {
    char *end; long n = strtol(text,&end,10);
    if (!*text || *end || n < 0 || n > 4096) return -1;
    return (int)n;
}
int main(int argc, char **argv) {
    Kernel k = {0}, config; int a, iteration, iterations = 1, failures = 0;
    uint64_t started, clean_started, batch_started, batch_elapsed, timings[8] = {0}; double divisor;
    char report[4096] = {0};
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
    if (k.size < 8 || k.size > 4096 || (k.fixture == 2 && k.size % 8) || k.counts < 0 || k.counts > 1 || iterations < 1 || k.timers < 0 || k.timers > 1) goto usage;
    k.roots = k.size + (k.fixture == 2);
    config = k;
    batch_started = now_ns();
    for (iteration = 0; iteration < iterations; iteration++) {
        k = config;
        started = ownership_clock(&k); prepare(&k); ownership_dependencies(&k); ownership_closure(&k); snapshot(&k);
        timings[6] += ownership_clock(&k) - started;
        timings[0] += k.census_ns; timings[1] += k.edges_ns; timings[2] += k.deps_ns;
        timings[3] += k.closure_ns; timings[4] += k.snapshot_ns; timings[5] += k.oracle_ns;
        failures += k.failures + (k.error != OWNERSHIP_OK);
        if (iteration + 1 == iterations || k.error) (void)snprintf(report, sizeof(report),"OWNERSHIP_KERNEL|engine=C|status=%s|case=%s|size=%d|algorithm=%s|index=%s|counts=%d|timers=%d|iterations=%d|counter.scope=owner|time.scope=mean"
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
        clean_started = ownership_clock(&k); ownership_release(&k); timings[7] += ownership_clock(&k) - clean_started;
        if (k.error) break;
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
    fputs("usage: ownership-kernel [--size 8..4096] [--case forward|reverse|feedback] [--algorithm sweep|worklist] [--index linear|dense] [--counts 0|1] [--timers 0|1] [--iterations 1..4096]\n",stderr);
    return 2;
}
