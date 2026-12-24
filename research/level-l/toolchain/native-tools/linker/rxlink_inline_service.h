/* cREXX License (MIT). Frozen selection adapter to the shared B/L service. */
#ifndef CREXX_RXLINK_INLINE_SERVICE_H
#define CREXX_RXLINK_INLINE_SERVICE_H

#include <stddef.h>
#include "rxbin.h"

typedef struct rxlink_inline_options {
    const char *service;
    const char *policy;
    const char *location;
    char *const *runtime;
    size_t runtime_count;
    const char *const *selectors;
} rxlink_inline_options;

/* Owned successful-request diagnostics. The final linker output owner emits
 * these only after every publication output succeeds, or frees them silently. */
typedef struct rxlink_inline_messages rxlink_inline_messages;
void rxlink_inline_messages_emit(const rxlink_inline_messages *messages);
void rxlink_inline_messages_free(rxlink_inline_messages *messages);

/* Returns a fully validated ordered candidate array, or leaves it NULL.
 * NULL candidate entries mean retain that original selected module. Caller
 * publishes the whole array together and marks its final image seals. Owned
 * messages publish alongside the candidate array; both outputs stay NULL on
 * failure. Their emission belongs to the final linker publication owner. */
int rxlink_inline_service(module_file *const *selected, size_t count,
                         const rxlink_inline_options *options,
                         module_file ***candidates_out,
                         rxlink_inline_messages **messages_out);

/* Internal validation seam shared with the focused metadata controls. */
int rxlink_inline_metadata_equal(const module_file *original,
                                const module_file *candidate);

#endif
