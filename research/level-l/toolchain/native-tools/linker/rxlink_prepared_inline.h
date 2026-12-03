/* cREXX License (MIT). Compiler-prepared, one-generation native splicing. */
#ifndef CREXX_RXLINK_PREPARED_INLINE_H
#define CREXX_RXLINK_PREPARED_INLINE_H

#include "rxbin.h"

typedef struct rxlink_prepared_report rxlink_prepared_report;

/* linked[] is unpublished output after ordinary constant/graph relocation.
 * source[] is the corresponding immutable selected input, whose optional LP1
 * records remain available even when normal output strips META_INLINE.
 * The caller owns the shared pool and every module. A failure publishes no
 * image; the caller discards these unpublished output modules and pool.
 * One logical adapter ledger covers its scans, buffers and a reserved envelope
 * for the existing codec's prepublication validation. The ordinary common
 * graph rebuild and writer retain their separate existing ownership. Never
 * and default-without-hot-sites make no image inventory or optional query.
 * No input module, native compiler, VM or external inline service is invoked. */
int rxlink_prepared_inline(module_file *const *linked,
        const module_file *const *source, size_t count,
        rxbin_byte_buffer *shared_pool, const char *policy,
        rxlink_prepared_report **report);
void rxlink_prepared_report_emit(const rxlink_prepared_report *report);
void rxlink_prepared_report_free(rxlink_prepared_report *report);
int rxlink_prepared_report_changed(const rxlink_prepared_report *report);

#endif
