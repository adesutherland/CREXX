/* Private ABI for the opt-in RXVM hot-region research backend. */
#ifndef RXVM_JIT_REGION_H
#define RXVM_JIT_REGION_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The VM validates this canonical sequence and its external entries.
 *
 * header: iadd IV,IV,step
 * branch: bne latch,IV,signal_at
 * signal: signal literal_name,IV
 * latch:  blt header,IV,limit
 * exit:   next canonical instruction
 *
 * Coordinates are canonical instruction word indices. Signal name and full
 * payload stay in the VM. A SIGNAL exit identifies the original signal PC;
 * the VM commits IV and delivers that signal with continuation at latch.
 */
typedef struct rxvm_jit_region {
    size_t header_pc;
    size_t branch_pc;
    size_t signal_pc;
    size_t latch_pc;
    size_t exit_pc;
    size_t iv_reg;
    int64_t step;
    int64_t signal_at;
    int64_t limit;
} rxvm_jit_region;

typedef enum rxvm_jit_exit {
    RXVM_JIT_EXIT_RESUME,
    RXVM_JIT_EXIT_INTERRUPT,
    RXVM_JIT_EXIT_SIGNAL,
    RXVM_JIT_EXIT_GUARD
} rxvm_jit_exit;

/*
 * The caller supplies IV. Native code returns IV, the number of committed
 * increments in this entry, and the canonical exit PC. A GUARD or INTERRUPT
 * exit precedes that instruction. RESUME identifies the first instruction
 * outside the region.
 */
typedef struct rxvm_jit_state {
    int64_t iv;
    uint64_t iterations;
    size_t exit_pc;
} rxvm_jit_state;

typedef int (*rxvm_jit_poll_fn)(void *opaque, size_t canonical_pc);
typedef uint32_t (*rxvm_jit_entry_fn)(
        rxvm_jit_state *state, rxvm_jit_poll_fn poll, void *opaque);

typedef struct rxvm_jit_program {
    void *owner;
    rxvm_jit_entry_fn entry;
} rxvm_jit_program;

/* Supply an empty program. Failure leaves it empty and interpretation viable.
 * The entry is valid until disposal and must not race with disposal.
 */
int rxvm_jit_compile(const rxvm_jit_region *region, rxvm_jit_program *program);
void rxvm_jit_dispose(rxvm_jit_program *program);

#ifdef __cplusplus
}
#endif

#endif
