/* cREXX License (MIT), Copyright (c) 2026 the cREXX contributors. */
#ifndef CREXX_RXVMMETAINDEX_H
#define CREXX_RXVMMETAINDEX_H

#include "rxvmintp.h"

/* Private acceleration over one immutable runtime module's canonical chain.
 * Entries retain addresses and pool offsets, never copied metadata payloads. */
typedef struct rxvm_meta_index rxvm_meta_index;

/* Ineligible input or allocation failure leaves the canonical lookup usable. */
rxvm_meta_index *rxvm_meta_index_build(module *owner);
void rxvm_meta_index_free(rxvm_meta_index *index);
/* NULL/stale/foreign indexes use the original ordered exact-address search. */
int rxvm_meta_index_first(const module *owner, const rxvm_meta_index *index,
                         rxinteger address);
/* Last SOURCE_STEP in the canonical prefix ending at address. If requested,
 * within reports whether any source in that prefix is at/after lower_bound.
 * Explicit source clears participate. This is not Rexx exact-PC sourceinfo. */
int rxvm_meta_index_source(const module *owner, const rxvm_meta_index *index,
                          size_t address, size_t lower_bound, int *within);

#endif
