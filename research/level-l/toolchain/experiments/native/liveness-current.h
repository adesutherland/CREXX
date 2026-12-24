/* cREXX License (MIT). Private current-pass input, capture and native control.
 * No installed API. Owning algorithm: lltargetcleanup.liveness and its helpers.
 */
#ifndef CREXX_RESEARCH_LIVENESS_CURRENT_H
#define CREXX_RESEARCH_LIVENESS_CURRENT_H
#include "liveness-current-graph.h"
#include <stddef.h>
#include <stdint.h>

/* C0 is the default; C1 changes only binding-query demand in liveness. */
#ifndef LC_BINDING_DEMAND
#define LC_BINDING_DEMAND 0
#endif

#ifndef LC_TYPED_CATALOG
#define LC_TYPED_CATALOG 0
#endif
#if LC_TYPED_CATALOG && !LC_BINDING_DEMAND
#error C2 typed catalogue is layered on the checked binding-demand variant
#endif
#if LCG_TRUSTED_TRAVERSAL && !LC_TYPED_CATALOG
#error C3 trusted traversal is layered on the checked typed-catalogue variant
#endif
#ifndef LC_PHASE_TIMERS
#define LC_PHASE_TIMERS 0
#endif

typedef struct { unsigned char *p; size_t n; } lc_bytes;
/* Separately loaded immutable generated input. Never serialized in packets;
 * shared by fresh owner states and released after those states are gone. */
typedef struct {
    lc_bytes bytes;
    uint32_t opcode_count, rawrows_bytes, vector_offset, vector_count;
    const char *error;
    int valid;
} lc_typed_catalog;
typedef struct { lc_bytes *v; lcg_int n; } lc_blobs;
/* Logical vectors/objects are one based. Strings are owned NUL-terminated
 * copies of length-checked, NUL-free admitted text; binary operands are bytes.
 * Native getters must keep current validation, decoding and copy roles.
 */
#define LC_SOURCE(tag,path,owner)
#define LC_BEGIN(tag) typedef struct lc_##tag { int _capture_present;
#define LC_END(tag) } lc_##tag;
#define LC_I(name) lcg_int name;
#define LC_S(name) char *name;
#define LC_B(name) lc_bytes name;
#define LC_V(name) lcg_vec name;
#define LC_T(name) lcg_strings name;
#define LC_Y(name) lc_blobs name;
#define LC_O(name,type) lc_##type name;
#define LC_R(name,type) lc_##type name;
#define LC_A(name,type) struct { lc_##type *v; lcg_int n; } name;
#include "liveness-current-fields.def"
#undef LC_SOURCE
#undef LC_BEGIN
#undef LC_END
#undef LC_I
#undef LC_S
#undef LC_B
#undef LC_V
#undef LC_T
#undef LC_Y
#undef LC_O
#undef LC_R
#undef LC_A

/* Raw link facts, not prevalidated provider/analysis answers. The decoder
 * admits the known common-owner topology and creates actual pointer links.
 */
enum {
    LC_PROFILE_OWNER_VALID=1, LC_PROFILE_OWNER_SAME,
    LC_PROFILE_GRAPH_VALID, LC_PROFILE_GRAPH_SAME,
    LC_CFG_OWNER_VALID, LC_CFG_OWNER_SAME,
    LC_CFG_PROFILE_VALID, LC_CFG_PROFILE_SAME,
    LC_INDEX_OWNER_VALID, LC_INDEX_OWNER_SAME,
    LC_INDEX_EDGES_VALID, LC_INDEX_EDGES_SAME,
    LC_FLOW_OWNER_VALID, LC_FLOW_OWNER_SAME,
    LC_FLOW_PROFILE_VALID, LC_FLOW_PROFILE_SAME,
    LC_FLOW_CFG_VALID, LC_FLOW_CFG_SAME,
    LC_BINDING_COUNT=18
};

typedef struct {
    uint64_t module_prepare, record_require, table_get, table_bounds;
    uint64_t attributes, schema_probes, operand_decodes, operand_probes;
    uint64_t catalog_fields, catalog_rowbytes, catalog_words, catalog_scanbytes;
    uint64_t utf8_validations, utf8_bytes, utf8_chars;
    uint64_t typed_queries, descriptor_reads, descriptor_bytes, typed_stringbytes;
    uint64_t profile_getters, cfg_getters, frame_getters, helper_calls;
    uint64_t vector_copies, logical_copies, logical_copybytes;
    uint64_t source_visits, set_probes, discard_hits, discard_misses;
    uint64_t settle_calls, charge_calls;
} lc_counts;

typedef struct {
    /* data is a fresh owned decode of ONE raw pre-state; never a B post-answer.
     * request/cache/frame fields mutate in place. Common target/profile/CFG
     * fields stay input-owned, as in the live Rexx consumer.
     */
    lc_snapshot data;
    lcg_context context;
    lcg_stamp index_stamp, module_stamp, edge_stamp;
    lcg_graph graph;
    lcg_access access;
    lcg_census census;
    lcg_live live;
    lc_counts counts;
    const lc_typed_catalog *typed_catalog;
#if LC_PHASE_TIMERS
    uint64_t phase_ns[5];
    unsigned phase_completed;
#endif
    const char *error;
    size_t imported_bytes;
    uint64_t imported_cells;
    int bound, returned;
    int typed_bound;
    int access_reached, census_reached, live_reached;
} lc_state;

/* Packet v1 is ordered by fields.def: eight-byte LCLIVE01 magic, then the length-prefixed exact schema layout
 * spelling shared with B capture, then signed i64 little-endian integers. Binary/string values and every vector
 * start with an i64 nonnegative count; object arrays have an i64 count then
 * objects in ordinal order. Every object begins with i64 presence 0/1; absent
 * typed placeholders have no fields. Object fields have no pointer/address payload.
 * String bytes exclude their native decoder's trailing NUL. All lengths and
 * allocations are checked before use. Limit each packet to 64 MiB and each
 * logical array to 1,048,576 cells; pass admission further bounds dimensions.
 * Pre and post have the same schema, separate immutable files. Returned=-1
 * identifies pre-state; post stores the original liveness result.
 */
/* Raw captured children own their buffers independently of native graph owners.
 * Fullpass releases/replaces them only at the corresponding original factory.
 */
void lc_access_release(lc_access *);
void lc_census_release(lc_census *);
void lc_live_release(lc_live *);
int lc_packet_read(lc_state *, const char *path);
int lc_packet_write(const lc_snapshot *, const char *path);
void lc_snapshot_release(lc_snapshot *);
int lc_snapshot_equal(const lc_snapshot *, const lc_snapshot *, const char **first_difference);
void lc_state_release(lc_state *);
/* Bind/admit common imported owners and current policy before the timed pass.
 * Incoming warm answers are never created by admission. Unsupported new lazy
 * demand is refused when reached; no unknown/false answer substitutes for it.
 */
int lc_state_bind(lc_state *);
/* Prepared-solver control: import existing sealed access rows once; never build them. */
int lc_state_bind_prepared(lc_state *);
int lc_state_prepared_unchanged(lc_state *);
int lc_prepared_input_equal(const lc_snapshot *,const lc_snapshot *,const char **first_difference);
/* Read into a fresh descriptor; rejected/truncated input owns no allocation. */
int lc_typed_catalog_read(lc_typed_catalog *, const char *path);
void lc_typed_catalog_release(lc_typed_catalog *);
int lc_typed_catalog_admit(lc_state *);
/* Native worker owns this full current-pass implementation. */
int lc_current_run(lc_state *);
/* Copy completed native graph outputs to raw snapshot fields for comparison.
 * Report/verification work is separate from current-pass time.
 */
int lc_state_export(lc_state *);
int lc_reject(lc_state *, const char *reason);

#ifndef LC_COUNTS
#define LC_COUNTS 0
#endif
#if LC_COUNTS
#define LC_COUNT(s,field,amount) ((s)->counts.field += (uint64_t)(amount))
#else
#define LC_COUNT(s,field,amount) ((void)(s))
#endif
#endif
