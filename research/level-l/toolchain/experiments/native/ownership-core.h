/* cREXX License (MIT). Private research ownership core; no installed ABI. */
#ifndef CREXX_RESEARCH_OWNERSHIP_CORE_H
#define CREXX_RESEARCH_OWNERSHIP_CORE_H
#include <stddef.h>
#include <stdint.h>
enum { OWNERSHIP_OK = 0, OWNERSHIP_INVALID, OWNERSHIP_NOMEM, OWNERSHIP_SYSTEM };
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
    int phase, changed, failures, error;
} Kernel;


uint64_t ownership_clock(Kernel *k);
void *ownership_cells(Kernel *k, size_t count, size_t bytes);
int ownership_cell(int root, int facet);
int ownership_at(const Kernel *k, int root, int facet);
int ownership_rootnode(Kernel *k, int bank, int index);
void ownership_task(Kernel *k, int kind, int destination, int source);
void ownership_dependencies(Kernel *k);
void ownership_closure(Kernel *k);
void ownership_release(Kernel *k);
#endif
