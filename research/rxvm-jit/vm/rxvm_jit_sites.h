/* Image-local recognition, selection and ownership for the RXVM experiment. */
#ifndef RXVM_JIT_SITES_H
#define RXVM_JIT_SITES_H

#include "rxvm_jit_region.h"

struct module;
struct proc_runtime;
union bin_code;
typedef struct rxvm_jit_sites rxvm_jit_sites;

enum { RXVM_JIT_REJECTED_SLOTS = 64 };

typedef struct {
    const struct proc_runtime *procedure;
    const union bin_code *image;
    const union bin_code *latch;
    const union bin_code *target;
} rxvm_jit_rejected_edge;

typedef struct rxvm_jit_site {
    rxvm_jit_region region;
    rxvm_jit_program program;
    size_t recursive_procedure, recursive_node;
} rxvm_jit_site;

enum { RXVM_JIT_CALL_ENTRY_SLOTS = 64 };
typedef struct rxvm_jit_call_entry {
    const struct proc_runtime *procedure;
    const rxvm_jit_site *site;
} rxvm_jit_call_entry;

typedef struct rxvm_jit_call_entry_cache {
    rxvm_jit_call_entry slots[RXVM_JIT_CALL_ENTRY_SLOTS];
    const rxvm_jit_call_entry *selected;
    size_t published;
    size_t caller_module, call_pc;
    int filter_site, probe_only;
    struct rxvm_jit_call_entry_report *report;
} rxvm_jit_call_entry_cache;

/* Only called after checking the slot owner's execution generation. */
static inline const rxvm_jit_call_entry *rxvm_jit_call_entry_slot(
        const rxvm_jit_call_entry_cache *cache, const struct proc_runtime *procedure)
{
    size_t slot = ((uintptr_t)procedure >> 4) % RXVM_JIT_CALL_ENTRY_SLOTS;
    for (size_t probe = 0; probe < RXVM_JIT_CALL_ENTRY_SLOTS; ++probe) {
        const rxvm_jit_call_entry *entry =
                &cache->slots[(slot + probe) % RXVM_JIT_CALL_ENTRY_SLOTS];
        if (!entry->procedure || entry->procedure == procedure) return entry;
    }
    return NULL;
}

rxvm_jit_call_entry_cache *rxvm_jit_call_entries(rxvm_jit_sites *);

typedef enum {
    RXVM_JIT_CALL_ENTRY_UNSUPPORTED,
    RXVM_JIT_CALL_ENTRY_ARGUMENTS,
    RXVM_JIT_CALL_ENTRY_STATE,
    RXVM_JIT_CALL_ENTRY_SPARE,
    RXVM_JIT_CALL_ENTRY_PROBE,
    RXVM_JIT_CALL_ENTRY_RETURNED,
    RXVM_JIT_CALL_ENTRY_GUARD,
    RXVM_JIT_CALL_ENTRY_INTERRUPT,
    RXVM_JIT_CALL_ENTRY_INVALID,
    RXVM_JIT_CALL_ENTRY_OUTCOMES
} rxvm_jit_call_entry_outcome;

void rxvm_jit_call_entry_record(rxvm_jit_call_entry_cache *, const rxvm_jit_site *,
        const struct proc_runtime *caller, size_t pc, unsigned opcode,
        rxvm_jit_call_entry_outcome, unsigned materialized);

int rxvm_jit_reusable_identity(const struct module *mod, const rxvm_jit_region *region,
                               unsigned char digest[RXVM_JIT_IMAGE_DIGEST_SIZE]);

/* A single scoped decision in an owned VM request. Keep the witness alive
 * through VM and JIT retirement, including early execution-image invalidation. */
typedef struct rxvm_jit_recursive_comparison {
    const char *path, *decision;
    int install, clock, compiled, entered, retired_early;
    size_t module, procedure_pc, call_module, call_pc, members, bodies, patches;
    uint64_t heat, threshold;
    uint64_t armed, decided, compiled_at, resumed, finished, retirement_ns;
} rxvm_jit_recursive_comparison;

/* Instantiate only for the opted-in, owned switch VM run. Destroy before
 * permitting an entry from a different execution-image generation. */
rxvm_jit_sites *rxvm_jit_sites_create(rxvm_jit_recursive_comparison *);
void rxvm_jit_sites_destroy(rxvm_jit_sites *sites);
void rxvm_jit_recursive_comparison_finish(rxvm_jit_recursive_comparison *);
void rxvm_jit_recursive_comparison_retire(rxvm_jit_sites *,
        rxvm_jit_recursive_comparison *, int early);
void rxvm_jit_recursive_comparison_report(const rxvm_jit_recursive_comparison *, int rc);
#ifdef CREXX_RXVM_JIT_REJECT_STORAGE
/* Use the zero-initialized table owned by this execution's site allocation. */
rxvm_jit_rejected_edge *rxvm_jit_sites_rejected_edges(rxvm_jit_sites *sites);
#endif

/* from_pc must be the preceding instruction in this same interpreted frame.
 * Only a taken edge from this site's canonical latch increments its heat.
 * When requested, report a permanent refusal for this execution image. */
const rxvm_jit_site *rxvm_jit_site_visit(rxvm_jit_sites *sites,
        const struct module *mod, const struct proc_runtime *procedure,
        size_t from_pc, size_t pc, int *refused);

/* Warm the selected caller window on an observed call into its child. A
 * completed attempt disarms the discovery hook for this execution. */
int rxvm_jit_call_region_visit(rxvm_jit_sites *,
        const struct proc_runtime *caller, const struct proc_runtime *callee,
        const union bin_code *return_pc, int private_opcode);

struct stack_frame;
enum { RXVM_JIT_RECURSIVE_PROBE_SLOTS = 64 };
typedef struct rxvm_jit_recursive_probe {
    const struct proc_runtime *procedure;
    uint32_t skip;
} rxvm_jit_recursive_probe;

rxvm_jit_recursive_probe *rxvm_jit_recursive_probes(rxvm_jit_sites *);

rxvm_jit_recursive_node_counts *rxvm_jit_recursive_return_edge(
        const rxvm_jit_site *child, const rxvm_jit_site *caller);
/* Observe the actual child activation selected by an interpreted direct call. */
uint32_t rxvm_jit_recursive_visit(rxvm_jit_sites *, const struct stack_frame *,
        const union bin_code *call_source, int private_opcode,
        rxvm_jit_recursive_probe **armed_probes);

/* Visit a method at the canonical instruction after its executed prologue. */
const rxvm_jit_site *rxvm_jit_method_visit(rxvm_jit_sites *sites,
        const struct module *mod, const struct proc_runtime *procedure,
        size_t start_pc);

/* Use the observed caller frame's saved return address and resolved callee.
 * Cold, refused and unsupported call sites still use the callee lookup. */
const rxvm_jit_site *rxvm_jit_method_visit_at_call(rxvm_jit_sites *sites,
        const struct proc_runtime *caller, const void *return_pc,
        const struct module *callee_mod, const struct proc_runtime *procedure,
        size_t start_pc);

/* Look only for a ready call-site entry, without heating or compiling it. */
const rxvm_jit_site *rxvm_jit_method_find_cached_call(rxvm_jit_sites *sites,
        const void *return_pc, const struct proc_runtime *procedure, size_t start_pc);
void rxvm_jit_method_record_handoff(const rxvm_jit_site *site, int entered);

/* Visit only the observed continuation of a normal bytecode return. */
const rxvm_jit_site *rxvm_jit_caller_visit(rxvm_jit_sites *sites,
        const struct module *mod, const struct proc_runtime *procedure,
        size_t return_pc);
int rxvm_jit_valid_caller_exit(const rxvm_jit_region *region, uint32_t outcome,
                              const rxvm_jit_state *state);

const char *rxvm_jit_decode_fused(rxvm_jit_sites *, const struct module *,
        const struct proc_runtime *, size_t from_pc, size_t header_pc, int header_poll,
        rxvm_jit_region *, rxvm_jit_caller *, rxvm_jit_method *, rxvm_jit_fused *,
        size_t *blocked_target_pc);
int rxvm_jit_valid_fused_exit(const rxvm_jit_region *, uint32_t outcome,
        const rxvm_jit_state *);
int rxvm_jit_valid_general_exit(const rxvm_jit_region *, uint32_t outcome,
        const rxvm_jit_state *);
typedef enum rxvm_jit_itos_mode {
    RXVM_JIT_ITOS_CANONICAL,
    RXVM_JIT_ITOS_SMALL,
    RXVM_JIT_ITOS_WIDE
} rxvm_jit_itos_mode;

/* Defined by the research switch VM. A null result marks an effect boundary. */
rxvm_jit_general_helper rxvm_jit_general_helper_for(int opcode, rxvm_jit_itos_mode itos_mode, int fast_stoi);
int rxvm_jit_loop_install(rxvm_jit_sites *, const rxvm_jit_site *,
        union bin_code *word, int private_opcode);
const rxvm_jit_site *rxvm_jit_loop_installed(const rxvm_jit_sites *,
        const struct proc_runtime *, const union bin_code *word);
void rxvm_jit_loop_restore(const rxvm_jit_site *);
typedef enum rxvm_jit_fused_guard_reason {
    RXVM_JIT_FUSED_ARGUMENT_LIFETIME,
    RXVM_JIT_FUSED_CALLEE_CHANGED,
    RXVM_JIT_FUSED_DECIMAL_PROVIDER,
    RXVM_JIT_FUSED_FRAME_LAYOUT,
    RXVM_JIT_FUSED_NO_RECYCLED_FRAME,
    RXVM_JIT_FUSED_MODULE_INITIALIZATION,
    RXVM_JIT_FUSED_GUARD_REASON_COUNT
} rxvm_jit_fused_guard_reason;
void rxvm_jit_fused_guard(const rxvm_jit_site *, rxvm_jit_fused_guard_reason);
void rxvm_jit_fused_record(const rxvm_jit_site *, uint32_t outcome,
        const rxvm_jit_state *, int materialized);

/* Call once after each actual native entry. A rejected native result has a
 * guard outcome and no state. */
void rxvm_jit_site_record(const rxvm_jit_site *site, uint32_t outcome,
                          const rxvm_jit_state *state);

/* Record a VM entry guard on a compiled site that stayed in interpretation. */
void rxvm_jit_site_guard(const rxvm_jit_site *site);

#endif
