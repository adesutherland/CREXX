#ifndef CREXX_RXVM_H
#define CREXX_RXVM_H

#include <stddef.h>

/* Forward declarations for opaque handles */
struct rxvm_context;
struct module;

/* --- Phase 0: Lifecycle --- */
/* Creates a new VM context. Returns NULL on failure. */
struct rxvm_context* rxvm_create();

/* Replaces the trusted, semicolon-separated provider-manifest search path.
 * An empty or NULL path disables dynamic provider discovery; statically linked
 * providers remain available. Returns 0 on success. */
int rxvm_set_provider_path(struct rxvm_context* ctx, const char* path);
int rxvm_set_autoload(struct rxvm_context* ctx, int enabled);

/* Destroys a VM context and frees all associated memory. */
void rxvm_destroy(struct rxvm_context* ctx);

/* --- Phase 1: Loading --- */
/* Loads a module from a .rxbin file. Returns module handle or NULL on error. */
struct module* rxvm_load(struct rxvm_context* ctx, char* filename);
struct module* rxvm_load_file(struct rxvm_context* ctx, char* filename);

/* --- Phase 2: Linking --- */
/* Resolves imports/exports across all loaded modules in the context. */
/* Returns 0 on success, non-zero on error. */
int rxvm_link(struct rxvm_context* ctx);

/* --- Phase 3: Optional eager preparation (Threading) --- */
/* Prepare all linked modules for dispatch. Ordinary calls prepare on demand. */
/* This operation is non-destructive and idempotent (guarded by state flags). */
/* Returns 0 on success, non-zero on error. */
int rxvm_prepare(struct rxvm_context* ctx);

/* --- Phase 4: Module initialization --- */
/* Runs each declared initializer once for this mutable module instance. */
/* Returns 0 on success, non-zero on failure. */
int rxvm_initialize(struct rxvm_context* ctx);

/* --- Phase 5: Execution --- */
/* Executes a specific procedure by name (usually "main") within the context. */
/* Returns the return code from the procedure. */
int rxvm_call(struct rxvm_context* ctx, char* proc_name, int argc, char** argv);

/* --- Backward Compatibility --- */
/* Links and initializes the context, then calls "main" with lazy preparation. */
int rxvm_run(struct rxvm_context* ctx, int argc, char** argv);

#endif /* CREXX_RXVM_H */
