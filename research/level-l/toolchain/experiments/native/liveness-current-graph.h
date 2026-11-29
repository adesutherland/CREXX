/* cREXX License (MIT). Faithful private llirgraph control; no installed ABI. */
#ifndef CREXX_RESEARCH_LIVENESS_CURRENT_GRAPH_H
#define CREXX_RESEARCH_LIVENESS_CURRENT_GRAPH_H
#include <stddef.h>
#include <stdint.h>

/* C3 is an opt-in closed census/live traversal; C2 remains the default.
 * Public accessors retain their checked contract in both builds. */
#ifndef LCG_TRUSTED_TRAVERSAL
#define LCG_TRUSTED_TRAVERSAL 0
#endif

/* All integer vectors are one based; n is the Rexx array's element zero.
 * Physical capacity is private allocation bookkeeping, never logical usage.
 * This bounded control admits NUL-free canonical ASCII profile/domain keys.
 * The packet decoder must check lengths before producing C strings.
 * Input graph tables and referenced stamps
 * must outlive their access/census/live consumers. Expire stamps before release.
 * Graph construction is common pre-pass work, not a native liveness result.
 */
typedef int64_t lcg_int;
typedef struct { lcg_int *v, n, capacity; } lcg_vec;
typedef struct { char **v; lcg_int n, capacity; } lcg_strings;
typedef struct {
    uint64_t graph_calls, owner_checks, bounds_checks, allowance_checks;
    uint64_t record_visits, edge_visits, domain_visits, linear_probes;
    uint64_t vector_copies, copied_bytes, materialized_rows, allocation_growths;
    uint64_t queue_pushes, queue_pops, writer_visits, block_visits, cell_visits;
    /* Exact prepared-solver diagnostic units; all writes compile out normally. */
    uint64_t solver_solve_calls, solver_spend_checks, solver_initial_blocks;
    uint64_t solver_operations, solver_access_rows, solver_queue_initial_pushes;
    uint64_t solver_queue_pops, solver_domain_visits, solver_successor_domain_visits;
    uint64_t solver_queue_requeues, solver_edgehas_calls, solver_edgehas_probes;
} lcg_counts;
typedef struct {
    char *name;
    lcg_int limit, used, count, width, observed;
    int inherited;
} lcg_warning;
typedef struct {
    lcg_int next_identity;
    const char *fault;
    lcg_counts counts;
    int advisory, emit_warnings, identities_exhausted;
    lcg_warning *warnings;
    size_t warning_count, warning_capacity;
    uint64_t warnings_emitted;
} lcg_context;
typedef struct {
    int alive;
    lcg_int identity, revision, schema;
    const char *error;
} lcg_stamp;
typedef struct {
    lcg_context *context;
    lcg_stamp *stamp, *module, *edgeprofile;
    lcg_int module_identity, edgeprofile_identity;
    int typed, admitted;
    lcg_int functions, blocks, operations, slots;
    lcg_vec blockfn, opblock, opcode, opslot, firstop, lastop, nextop;
    lcg_vec succstart, succcount, edgeto, predstart, predcount, preds;
    lcg_vec reachable, rpo, slotfn, pinned;
    /* Complete/sourceop rows of the existing typed edge profile, same order. */
    lcg_vec profilecomplete, profilesourceop;
} lcg_graph;
enum { LCG_BUILDING, LCG_OK, LCG_LIMIT, LCG_INVALID };

typedef struct {
    lcg_context *context;
    lcg_graph *owner;
    lcg_int indexid, revision, schema, identity;
    char *profile;
    int status, sealed, prepared, alive;
    const char *message;
    lcg_int entries, bytes, work, entrylimit, bytelimit, worklimit;
    lcg_int operations, functions, core, domains;
    lcg_vec domainfn, known, start, count, accessdomain, accesskind;
    lcg_strings keys;
    lcg_vec pinned, fnstart, fncount, members;
    lcg_vec edgestart, edgecount, edgeknown, edgedomain, edgekind;
    lcg_vec boundarystart, boundarycount, boundaryknown, boundarydomain;
} lcg_access;
typedef struct {
    lcg_context *context;
    lcg_graph *owner;
    lcg_access *access;
    lcg_int identity, accessid;
    int status, prepared;
    const char *message;
    lcg_int work, bytes, worklimit, bytelimit;
    lcg_vec counts, readerxor, start, count, reads;
    lcg_vec writerhead, writernext, writerop, retired, queued, queue;
    lcg_int head, queuecap;
} lcg_census;
typedef struct {
    lcg_context *context;
    lcg_graph *owner;
    lcg_access *projection;
    lcg_int identity, accessid;
    char *profile;
    int status;
    const char *message;
    lcg_int work, bytes, worklimit, bytelimit, blocks, slots;
    unsigned char *in, *out;
    size_t cells;
} lcg_live;

/* The context fault is the C equivalent of a source bad()/allocation failure.
 * It is separate from ordinary analysis status; callers must stop on a fault.
 * Empty profile/message strings are represented by "", not NULL.
 */
/* next_identity is the next result to allocate, after common preparation. */
void lcg_context_init(lcg_context *, lcg_int next_identity);
void lcg_context_release(lcg_context *);
int lcg_context_inherit_warning(lcg_context *, const char *name);
int lcg_allowance(lcg_context *, lcg_int value);
int lcg_admit(lcg_context *, const char *metric, lcg_int limit, lcg_int used,
              lcg_int count, lcg_int width);
const char *lcg_status_name(int status);
int lcg_vec_set(lcg_context *, lcg_vec *, lcg_int index, lcg_int value);
void lcg_vec_release(lcg_vec *);
/* Check imported common table shape/ranges once before use; this is import
 * admission, not repeated graph.valid() work or pass work. */
int lcg_graph_admit(lcg_graph *);
int lcg_graph_valid(lcg_graph *);
int lcg_graph_require(lcg_graph *);
lcg_int lcg_graph_opcode(lcg_graph *, lcg_int op);

void lcg_access_init(lcg_access *, lcg_graph *, const char *profile,
                     lcg_int entries, lcg_int bytes, lcg_int work);
void lcg_access_release(lcg_access *);
void lcg_access_prepare(lcg_access *);
lcg_int lcg_access_domain(lcg_access *, lcg_int function, const char *key);
/* Vector VALUE captures are performed inside these put APIs. */
void lcg_access_put(lcg_access *, lcg_int op, const lcg_vec *reads,
                    const lcg_vec *observations, const lcg_vec *writes,
                    const lcg_vec *kills);
void lcg_access_edgeput(lcg_access *, lcg_int op, lcg_int ordinal,
                        const lcg_vec *reads, const lcg_vec *observations,
                        const lcg_vec *writes, const lcg_vec *kills);
void lcg_access_boundaryput(lcg_access *, lcg_int op, const lcg_vec *observations);
void lcg_access_pincontinuation(lcg_access *, lcg_int op);
int lcg_access_seal(lcg_access *);
int lcg_access_spend(lcg_access *, lcg_int amount);
int lcg_access_valid(lcg_access *);
int lcg_access_matches(lcg_access *, lcg_graph *);
int lcg_access_status(lcg_access *);
const char *lcg_access_message(lcg_access *);
lcg_int lcg_access_domains(lcg_access *);
lcg_int lcg_access_domainfunction(lcg_access *, lcg_int domain);
lcg_int lcg_access_functiondomains(lcg_access *, lcg_int function);
lcg_int lcg_access_functiondomain(lcg_access *, lcg_int function, lcg_int ordinal);
int lcg_access_complete(lcg_access *, lcg_int function);
lcg_int lcg_access_known(lcg_access *, lcg_int op);
lcg_int lcg_access_accesses(lcg_access *, lcg_int op);
lcg_int lcg_access_accessdomain(lcg_access *, lcg_int op, lcg_int ordinal);
lcg_int lcg_access_accesskind(lcg_access *, lcg_int op, lcg_int ordinal);
int lcg_access_has(lcg_access *, lcg_int op, lcg_int domain, lcg_int kind);
lcg_int lcg_access_edgeaccesses(lcg_access *, lcg_int op, lcg_int successor);
lcg_int lcg_access_edgeaccessdomain(lcg_access *, lcg_int op, lcg_int successor, lcg_int ordinal);
lcg_int lcg_access_edgeaccesskind(lcg_access *, lcg_int op, lcg_int successor, lcg_int ordinal);
int lcg_access_edgehas(lcg_access *, lcg_int op, lcg_int successor, lcg_int domain, lcg_int kind);
lcg_int lcg_access_boundaryaccesses(lcg_access *, lcg_int op);
lcg_int lcg_access_boundarydomain(lcg_access *, lcg_int op, lcg_int ordinal);
int lcg_access_boundaryobserves(lcg_access *, lcg_int op, lcg_int domain);

void lcg_census_init(lcg_census *, lcg_graph *, lcg_access *, lcg_int work, lcg_int bytes);
void lcg_census_release(lcg_census *);
void lcg_census_build(lcg_census *);
/* First construction only; the borrowed mask has one cell per function. */
void lcg_census_build_scoped(lcg_census *, const lcg_vec *functions);
int lcg_census_valid(lcg_census *);
int lcg_census_status(lcg_census *);
const char *lcg_census_message(lcg_census *);
int lcg_census_needed(lcg_census *, lcg_int domain);
int lcg_census_neededwithout(lcg_census *, lcg_int op, lcg_int domain);
lcg_int lcg_census_next(lcg_census *);
int lcg_census_retire(lcg_census *, lcg_int op);

/* Projected access-liveness only; no core-only or value-interval solver. */
void lcg_live_init(lcg_live *, lcg_graph *, lcg_access *, lcg_int work, lcg_int bytes);
void lcg_live_release(lcg_live *);
void lcg_live_run(lcg_live *);
int lcg_live_valid(lcg_live *);
int lcg_live_status(lcg_live *);
const char *lcg_live_message(lcg_live *);
int lcg_live_complete(lcg_live *, lcg_int function);
int lcg_live_domainin(lcg_live *, lcg_int block, lcg_int domain);
int lcg_live_domainout(lcg_live *, lcg_int block, lcg_int domain);
int lcg_live_domainpoint(lcg_live *, lcg_int op, lcg_int domain, int after);
int lcg_live_domainedge(lcg_live *, lcg_int op, lcg_int successor, lcg_int domain);
#endif
