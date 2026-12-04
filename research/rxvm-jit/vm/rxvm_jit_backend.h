/* Private, versioned interface between the research loader and the LLVM module. */
#ifndef RXVM_JIT_BACKEND_H
#define RXVM_JIT_BACKEND_H

#include "rxvm_jit_region.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rxvm_jit_object_identity {
    unsigned char runtime[RXVM_JIT_IMAGE_DIGEST_SIZE];
    unsigned char image[RXVM_JIT_IMAGE_DIGEST_SIZE];
    uint64_t kind, pc;
} rxvm_jit_object_identity;

typedef struct rxvm_jit_object_request {
    const char *output;
    rxvm_jit_object_identity identity;
} rxvm_jit_object_request;

#define RXVM_JIT_ENTRY_SYMBOL "rxvm_hot_region"
#define RXVM_JIT_OBJECT_IDENTITY_SYMBOL "rxvm_jit_prebuilt_identity_v1"

/* V8 adds local jump-table targets and optional recursive checkpoint profiling. */
typedef struct rxvm_jit_backend_v8 {
    size_t region_size;
    size_t method_size;
    size_t state_size;
    size_t program_size;
    size_t general_node_size;
    size_t general_frame_size;
    size_t recursive_size;
    size_t recursive_procedure_size;
    size_t recursive_node_counts_size;
    int (*compile)(const rxvm_jit_region *region, rxvm_jit_program *program,
                   int reusable, const rxvm_jit_object_request *object);
    void (*dispose)(rxvm_jit_program *program);
} rxvm_jit_backend_v8;

#define RXVM_JIT_BACKEND_SYMBOL "rxvm_jit_get_backend_v8"
typedef const rxvm_jit_backend_v8 *(*rxvm_jit_get_backend_fn)(void);

const rxvm_jit_backend_v8 *rxvm_jit_get_backend_v8(void);

#ifdef __cplusplus
}
#endif

#endif
