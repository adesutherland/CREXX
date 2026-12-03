/* Private, versioned interface between the research loader and the LLVM module. */
#ifndef RXVM_JIT_BACKEND_H
#define RXVM_JIT_BACKEND_H

#include "rxvm_jit_region.h"

#ifdef __cplusplus
extern "C" {
#endif

/* V3 emits the current reference-flag and copying RET contracts. */
typedef struct rxvm_jit_backend_v3 {
    size_t region_size;
    size_t method_size;
    size_t state_size;
    size_t program_size;
    size_t general_node_size;
    size_t general_frame_size;
    int (*compile)(const rxvm_jit_region *region, rxvm_jit_program *program);
    void (*dispose)(rxvm_jit_program *program);
} rxvm_jit_backend_v3;

#define RXVM_JIT_BACKEND_SYMBOL "rxvm_jit_get_backend_v3"
typedef const rxvm_jit_backend_v3 *(*rxvm_jit_get_backend_fn)(void);

const rxvm_jit_backend_v3 *rxvm_jit_get_backend_v3(void);

#ifdef __cplusplus
}
#endif

#endif
