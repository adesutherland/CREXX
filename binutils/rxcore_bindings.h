/* cREXX License (MIT). Private mandatory VM-core declaration catalogue. */
#ifndef CREXX_RXCORE_BINDINGS_H
#define CREXX_RXCORE_BINDINGS_H
#include <stddef.h>

enum rx_core_binding_class {
    RX_CORE_BINDING_ERROR = -2,
    RX_CORE_BINDING_CONFLICT = -1,
    RX_CORE_BINDING_EXTERNAL = 0,
    RX_CORE_BINDING_MANDATORY = 1
};

/* Classify an exact native id/callable/signature. A claimed core provider or
 * core callable with a conflicting contract must never become an external
 * archive dependency or be silently removed from the requirements file. */
enum rx_core_binding_class rx_core_binding_classify(
        const char *provider, const char *symbol, const char *options,
        const char *type, const char *args);

/* Platform-independent RXPA artifact stem [A-Za-z0-9][A-Za-z0-9._-]*. */
int rx_provider_id_valid(const char *provider_id);

enum rx_provider_status {
    RX_PROVIDER_OK = 0,
    RX_PROVIDER_CONFLICT = RX_CORE_BINDING_CONFLICT,
    RX_PROVIDER_OOM = RX_CORE_BINDING_ERROR,
    RX_PROVIDER_INVALID_ID = -3,
    RX_PROVIDER_MISSING_FUNCTION = -4,
    RX_PROVIDER_MALFORMED = -5,
    RX_PROVIDER_VISITOR_FAILED = -6
};

typedef struct rx_provider_binding {
    const char *provider_id, *symbol, *options, *type, *args;
    const struct meta_func_constant *function;
    unsigned int flags;
    enum rx_core_binding_class classification;
} rx_provider_binding;

/* Walk one immutable native RXBIN pool's metadata in chain order. Pair each
 * META_PROVIDER with the first matching META_FUNC, optionally folding ASCII
 * letter case for symbol lookup. Catalogue identity stays exact. No scratch
 * allocation is needed when there are no providers. All fields borrow the
 * pool. The optional visitor returns nonzero to continue. On failure, detail
 * (if supplied) contains the safely decoded fields of the failing binding.
 * Earlier visits may already have completed. */
enum rx_provider_status rx_provider_bindings_visit(
        const void *const_pool, size_t const_size, int meta_head,
        int ignore_symbol_case, int (*visit)(const rx_provider_binding *, void *),
        void *context, rx_provider_binding *detail);

#endif
