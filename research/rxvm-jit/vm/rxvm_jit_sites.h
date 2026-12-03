/* Image-local recognition, selection and ownership for the RXVM experiment. */
#ifndef RXVM_JIT_SITES_H
#define RXVM_JIT_SITES_H

#include "rxvm_jit_region.h"

struct module;
struct proc_runtime;
typedef struct rxvm_jit_sites rxvm_jit_sites;

typedef struct rxvm_jit_site {
    rxvm_jit_region region;
    rxvm_jit_program program;
} rxvm_jit_site;

/* Instantiate only for the opted-in, owned switch VM run. Destroy before
 * permitting an entry from a different execution-image generation. */
rxvm_jit_sites *rxvm_jit_sites_create(void);
void rxvm_jit_sites_destroy(rxvm_jit_sites *sites);

/* from_pc must be the preceding instruction in this same interpreted frame.
 * Only a taken edge from this site's canonical latch increments its heat. */
const rxvm_jit_site *rxvm_jit_site_visit(rxvm_jit_sites *sites,
        const struct module *mod, const struct proc_runtime *procedure,
        size_t from_pc, size_t pc);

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

/* Call once after each actual native entry. A rejected native result has a
 * guard outcome and no state. */
void rxvm_jit_site_record(const rxvm_jit_site *site, uint32_t outcome,
                          const rxvm_jit_state *state);

/* Record a VM entry guard on a compiled site that stayed in interpretation. */
void rxvm_jit_site_guard(const rxvm_jit_site *site);

#endif
