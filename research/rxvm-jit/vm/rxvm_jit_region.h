/* Private ABI for the opt-in RXVM hot-region research backend. */
#ifndef RXVM_JIT_REGION_H
#define RXVM_JIT_REGION_H

#include <stddef.h>
#include <stdint.h>
#include <signal.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum rxvm_jit_kind {
    RXVM_JIT_SIGNAL_LOOP,
    RXVM_JIT_ATTRIBUTE_PREFIX,
    RXVM_JIT_METHOD_TRACE,
    RXVM_JIT_CALLER_LOOP,
    RXVM_JIT_FUSED_LOOP
} rxvm_jit_kind;

typedef enum rxvm_jit_method_opcode {
    RXVM_JIT_M_LOAD, RXVM_JIT_M_LINKATTR, RXVM_JIT_M_ADD,
    RXVM_JIT_M_UNLINK2, RXVM_JIT_M_SETATTR, RXVM_JIT_M_GT,
    RXVM_JIT_M_LT, RXVM_JIT_M_UNLINK, RXVM_JIT_M_BRFALSE
} rxvm_jit_method_opcode;

/* Register operands follow the bytecode order. For BRFALSE, a is the
 * condition register, b the predicted target, and c the original fallthrough.
 * LINKATTR and SETATTR carry the one-based field index in literal. */
typedef struct rxvm_jit_method_op {
    rxvm_jit_method_opcode opcode;
    size_t pc, a, b, c;
    int64_t literal;
} rxvm_jit_method_op;

typedef struct rxvm_jit_method {
    size_t count, receiver_reg, max_attr, max_reg;
    size_t int_offset, reference_payload_offset, native_ops_offset;
    int test_poll;
    rxvm_jit_method_op ops[64];

    /* Optional continuation of one BRFALSE fallthrough. The branch is an
     * index into ops. Side exits number their retired ops from count. */
    size_t side_branch, side_count, side_resume_pc;
    rxvm_jit_method_op side_ops[4];
} rxvm_jit_method;

/* One caller trip from a normal CALL1 return through BRF, optional IADD,
 * BCTP, and the next IGT/BRT/MINLINKATTR1 prefix. Frame ownership and MKREF
 * stay with the VM. Register operands and PCs are canonical. */
typedef struct rxvm_jit_caller {
    size_t call_pc, count_pc, loop_head_pc;
    size_t result_reg, count_reg, max_reg;
    int64_t count_step;
    size_t int_offset, reference_payload_offset, native_ops_offset;
    size_t attribute_count_offset, attributes_offset;
    int test_poll;
} rxvm_jit_caller;

typedef enum rxvm_jit_fused_step {
    RXVM_JIT_FUSED_MKREF, RXVM_JIT_FUSED_LINKREF, RXVM_JIT_FUSED_CALL,
    RXVM_JIT_FUSED_ASSERT, RXVM_JIT_FUSED_NUMSCI, RXVM_JIT_FUSED_RET
} rxvm_jit_fused_step;

typedef struct rxvm_jit_fused {
    const void *callee;
    size_t callee_entry_pc, callee_numeric_pc, callee_body_pc, callee_ret_pc;
    size_t callee_return_reg, callee_locals, return_pc;
    size_t mkref_reg, unlink_selected_pc, unlink_argument_pc, linkref_pc;
    size_t argument_reg, settype_pc, status_offset;
    uint32_t type_flags, type_preserve;
    int test_poll, header_poll;
    size_t max_unpolled;
} rxvm_jit_fused;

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

    /* Counted prefix: IGT condition,IV,bound; BRT taken,condition;
     * MINLINKATTR1 destination,object,IV,offset. exit_pc is the original
     * MKREF consuming destination. The latch stays in the interpreter. */
    rxvm_jit_kind kind;
    size_t attribute_pc;
    size_t taken_pc;
    size_t condition_reg;
    size_t bound_reg;
    size_t object_reg;
    size_t destination_reg;
    int64_t offset;
    const rxvm_jit_method *method;
    const rxvm_jit_caller *caller;
    const rxvm_jit_fused *fused;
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
struct rxvm_jit_state;
/* Return one after retiring the canonical helper, zero if it must run in
 * the interpreter. A zero return may not commit any effects of that op. */
typedef int (*rxvm_jit_fused_step_fn)(void *opaque, struct rxvm_jit_state *,
                                     uint32_t step, size_t canonical_pc);

typedef struct rxvm_jit_state {
    int64_t iv;
    uint64_t iterations;
    size_t exit_pc;

    /* The VM lends the object's live attribute-pointer array for this entry.
     * completed counts retired prefix instructions. condition and selected
     * become observable after IGT and MINLINKATTR1 retire, respectively. */
    int64_t bound;
    int64_t attribute_count;
    const void *attributes;
    void *selected;
    uint32_t completed;
    int64_t condition;

    /* Method code updates live frame bindings and value cells in retirement
     * order. The VM resumes at exit_pc with the preceding effects committed. */
    void *locals;
    const void *base_locals;
    const volatile sig_atomic_t *pending;

    /* Borrowed inactive callee storage refreshed by CALL. On exit the VM
     * materializes that frame if fused_in_callee is set. iterations counts
     * successful logical returns; fused_retired includes both procedures. */
    void *fused_locals;
    const void *fused_base_locals;
    const void *fused_attributes;
    void *fused_opaque;
    rxvm_jit_fused_step_fn fused_step;
    uint64_t fused_retired;
    unsigned fused_in_callee;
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
