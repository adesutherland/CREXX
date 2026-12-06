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
    RXVM_JIT_FUSED_LOOP,
    RXVM_JIT_GENERAL_LOOP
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
    RXVM_JIT_FUSED_ASSERT, RXVM_JIT_FUSED_NUMSCI, RXVM_JIT_FUSED_RET,
    RXVM_JIT_FUSED_SWEEP_CALL, RXVM_JIT_FUSED_SWEEP_SWAP, RXVM_JIT_FUSED_SWEEP_RET
} rxvm_jit_fused_step;

enum {
    RXVM_JIT_SWEEP_DIRECT_MKREF = 1u << 0,
    RXVM_JIT_SWEEP_DIRECT_RET = 1u << 1
};

typedef enum rxvm_jit_sweep_op {
    RXVM_JIT_SWEEP_LOAD, RXVM_JIT_SWEEP_LINKATTR, RXVM_JIT_SWEEP_IADD,
    RXVM_JIT_SWEEP_UNLINK, RXVM_JIT_SWEEP_UNLINK2, RXVM_JIT_SWEEP_ISETATTR,
    RXVM_JIT_SWEEP_IGT, RXVM_JIT_SWEEP_ILT, RXVM_JIT_SWEEP_IEQ,
    RXVM_JIT_SWEEP_BRF, RXVM_JIT_SWEEP_BGE, RXVM_JIT_SWEEP_BNE, RXVM_JIT_SWEEP_BR,
    RXVM_JIT_SWEEP_ISUB, RXVM_JIT_SWEEP_ICOPY, RXVM_JIT_SWEEP_IGETUNLINK,
    RXVM_JIT_SWEEP_SWAPCALL, RXVM_JIT_SWEEP_SWAP, RXVM_JIT_SWEEP_NUMSCI,
    RXVM_JIT_SWEEP_SIGNAL, RXVM_JIT_SWEEP_RET,
    RXVM_JIT_SWEEP_BNE_REG, RXVM_JIT_SWEEP_ISUB_REG
} rxvm_jit_sweep_op;

typedef struct rxvm_jit_sweep_node {
    rxvm_jit_sweep_op op;
    size_t pc;
    size_t operands[4];
    int64_t literal;
    size_t edges[2]; /* Decoded indices: branch taken, then fallthrough. */
    size_t arm;
} rxvm_jit_sweep_node;

enum {
    RXVM_JIT_SWEEP_ARMS = 4, RXVM_JIT_SWEEP_MAX_METHOD = 128,
    RXVM_JIT_SWEEP_MAX_ABS = 24
};

typedef struct rxvm_jit_fused_sweep {
    const void *abs_procedure;
    size_t abs_entry_pc, abs_locals_count, abs_argument_reg;
    size_t method_count, abs_count;
    size_t arm_call_pcs[RXVM_JIT_SWEEP_ARMS];
    rxvm_jit_sweep_node method[RXVM_JIT_SWEEP_MAX_METHOD];
    rxvm_jit_sweep_node abs[RXVM_JIT_SWEEP_MAX_ABS];
} rxvm_jit_fused_sweep;

typedef struct rxvm_jit_fused {
    const void *callee;
    size_t callee_entry_pc, callee_numeric_pc, callee_body_pc, callee_ret_pc;
    size_t callee_return_reg, callee_locals, return_pc;
    size_t mkref_reg, unlink_selected_pc, unlink_argument_pc, linkref_pc;
    size_t argument_reg, settype_pc, status_offset;
    uint32_t type_flags, type_preserve;
    int test_poll, header_poll;
    size_t max_unpolled;
    int fast_mkref, fast_ret, profile_fast_paths;
    unsigned sweep_direct;
    size_t direct_value_size;
    const rxvm_jit_fused_sweep *sweep;
} rxvm_jit_fused;

/* Operation-specific VM library helper, bound during canonical decode.
 * Return RETIRED, GUARD before any effects, or SIGNAL with VM-owned fault
 * state and the interpreter's effects (including any partial writes). */
enum {
    RXVM_JIT_GENERAL_HELPER_SIGNAL = -1,
    RXVM_JIT_GENERAL_HELPER_GUARD = 0,
    RXVM_JIT_GENERAL_HELPER_RETIRED = 1,
    RXVM_JIT_GENERAL_WARM_CALL1_RETIRED = 2
};
typedef int (*rxvm_jit_general_helper)(void *opaque, size_t canonical_pc);

typedef enum rxvm_jit_general_op {
    RXVM_JIT_G_UNSUPPORTED_OP, RXVM_JIT_G_JUMP, RXVM_JIT_G_BRANCH,
    RXVM_JIT_G_LOAD, RXVM_JIT_G_COPY,
    RXVM_JIT_G_ADD, RXVM_JIT_G_SUB, RXVM_JIT_G_MUL, RXVM_JIT_G_COMPARE,
    RXVM_JIT_G_INC, RXVM_JIT_G_DEC, RXVM_JIT_G_COUNT_UP,
    RXVM_JIT_G_COUNT_POSITIVE, RXVM_JIT_G_COUNT_NONNEGATIVE,
    RXVM_JIT_G_COUNT_ZERO, RXVM_JIT_G_TYPE_BRANCH, RXVM_JIT_G_DIV_LITERAL,
    RXVM_JIT_G_BOOL_INT, RXVM_JIT_G_BIT_AND, RXVM_JIT_G_BIT_XOR,
    RXVM_JIT_G_HELPER, RXVM_JIT_G_STRLEN, RXVM_JIT_G_JUMPR,
    RXVM_JIT_G_CALL, RXVM_JIT_G_RETURN, RXVM_JIT_G_MKREF,
    RXVM_JIT_G_LINKATTR, RXVM_JIT_G_MINLINKATTR, RXVM_JIT_G_ISETATTR,
    RXVM_JIT_G_UNLINK, RXVM_JIT_G_UNLINK2, RXVM_JIT_G_IGETUNLINK,
    RXVM_JIT_G_SETTYPE, RXVM_JIT_G_LINKREF, RXVM_JIT_G_ASSERT_INITIALIZED,
    RXVM_JIT_G_NUMSCI, RXVM_JIT_G_IGETATTR,
    RXVM_JIT_G_GETATTRS, RXVM_JIT_G_UNLINKBR,
    RXVM_JIT_G_ISETUNLINK2, RXVM_JIT_G_ILOADSETUNLINK2
} rxvm_jit_general_op;

typedef enum rxvm_jit_general_predicate {
    RXVM_JIT_G_EQ, RXVM_JIT_G_NE, RXVM_JIT_G_LT,
    RXVM_JIT_G_LE, RXVM_JIT_G_GT, RXVM_JIT_G_GE
} rxvm_jit_general_predicate;

typedef enum rxvm_jit_general_exit_reason {
    RXVM_JIT_G_EDGE, RXVM_JIT_G_UNSUPPORTED, RXVM_JIT_G_POLL, RXVM_JIT_G_LAYOUT,
    RXVM_JIT_G_OVERFLOW, RXVM_JIT_G_HELPER_GUARD, RXVM_JIT_G_HELPER_SIGNAL,
    RXVM_JIT_G_CALL_GUARD, RXVM_JIT_G_RETURN_GUARD,
    RXVM_JIT_G_EXIT_REASON_COUNT
} rxvm_jit_general_exit_reason;

typedef struct rxvm_jit_general_operand {
    char kind; /* The canonical operand code, excluding branch labels. */
    union { size_t reg; int64_t literal; } value;
} rxvm_jit_general_operand;

typedef struct rxvm_jit_general_edge {
    size_t pc;
    size_t node; /* SIZE_MAX for a canonical exit. */
    rxvm_jit_general_exit_reason reason;
} rxvm_jit_general_edge;

typedef enum rxvm_jit_stack_helper {
    RXVM_JIT_STACK_HELPER_NONE, RXVM_JIT_STACK_HELPER_NULL, RXVM_JIT_STACK_HELPER_COMPARE_STRING
} rxvm_jit_stack_helper;

typedef struct rxvm_jit_general_node {
    size_t pc;
    size_t frame;
    rxvm_jit_general_op op;
    rxvm_jit_general_predicate predicate;
    size_t operand_count, edge_count;
    rxvm_jit_general_operand operands[8];
    rxvm_jit_general_edge edges[2]; /* taken/sole edge, then false edge */
    rxvm_jit_general_helper helper;
    size_t reference_source; /* Optional immediate MINLINKATTR predecessor. */
    uint32_t type_flags, type_preserve;
    size_t recursive_callee, recursive_arity; /* SIZE_MAX checks the live argument count. */
    unsigned recursive_call_form;
    int recursive_entry, recursive_table_target;
    rxvm_jit_stack_helper stack_helper;
    int recursive_owner_frame;
} rxvm_jit_general_node;

enum {
    RXVM_JIT_GENERAL_SAME_FRAME_NODES = 256,
    RXVM_JIT_GENERAL_MAX_NODES = 320,
    RXVM_JIT_GENERAL_MAX_FRAMES = 16,
    RXVM_JIT_GENERAL_MAX_DEPTH = 2,
    RXVM_JIT_CALL_REGION_MAX_DEPTH = 3,
    RXVM_JIT_GENERAL_MAX_REBOUND_SLOTS = 16
};

#ifndef CREXX_RXVM_JIT_CALL_FORM_DEFINED
#define CREXX_RXVM_JIT_CALL_FORM_DEFINED 1
enum {
    RXVM_JIT_REFERENCE_DIRTY = 1u
};
typedef enum rxvm_jit_general_call_form {
    RXVM_JIT_FIXED_CALL = 0,
    RXVM_JIT_COUNTED_CALL,
    RXVM_JIT_SWAPPED_CALL,
    RXVM_JIT_TYPED_SWAPPED_CALL,
    RXVM_JIT_TYPED_COUNTED_CALL
} rxvm_jit_general_call_form;
#endif

typedef struct rxvm_jit_general_frame_reset {
    size_t rebound_count, permuted_count;
    uint32_t rebound[RXVM_JIT_GENERAL_MAX_REBOUND_SLOTS];
    uint32_t permuted[RXVM_JIT_GENERAL_MAX_REBOUND_SLOTS];
    int full;
} rxvm_jit_general_frame_reset;

/* Each frame is a separate static call context. Procedure/image identity
 * remains valid only within the execution-image lifetime of the site. */
typedef struct rxvm_jit_general_frame {
    const void *procedure, *canonical, *execution;
    size_t entry_pc, locals_count, owned_locals;
    size_t parent, call_node, continuation_node, continuation_pc, argument_reg;
    size_t argument_count;
    rxvm_jit_general_call_form call_form;
    rxvm_jit_general_frame_reset reset;
    const void *warm_call1_pc; /* Prepared instruction of an eligible caller. */
    size_t warm_argument, warm_result;
} rxvm_jit_general_frame;

struct rxvm_jit_state;
typedef int (*rxvm_jit_general_call1_fn)(void *opaque, struct rxvm_jit_state *,
        const rxvm_jit_general_frame *, uint32_t child);

typedef struct rxvm_jit_general_live_frame {
    void *locals;
    const void *base_locals;
    void *return_reg;
    unsigned char *reference_lifetimes;
    void *numeric;
} rxvm_jit_general_live_frame;

typedef struct rxvm_jit_general_frame_counts {
    size_t module_id;
    uint64_t calls, returns;
} rxvm_jit_general_frame_counts;

typedef struct rxvm_jit_general {
    const rxvm_jit_general_node *nodes; /* Header at index zero. */
    const rxvm_jit_general_frame *frames; /* Root at index zero; NULL in the control. */
    rxvm_jit_general_frame_counts *frame_counts; /* Profiled selected regions only. */
    size_t count, direct_nodes, helper_nodes, exit_edges;
    size_t frame_count, vm_step_nodes;
    size_t locals_count;
    size_t int_offset, reference_payload_offset, native_ops_offset;
    size_t strlen_nodes, string_length_offset, string_chars_offset, status_offset;
    uint32_t utf8_valid_count_mask;
    int profile, test_poll, warm_call1;
} rxvm_jit_general;

enum {
    RXVM_JIT_RECURSIVE_MAX_PROCEDURES = 40,
    RXVM_JIT_RECURSIVE_MAX_NODES = 1024,
    RXVM_JIT_RECURSIVE_MAX_ARGS = 10,
    /* The VM can continue the same recursion when the native stack is full. */
    RXVM_JIT_RECURSIVE_MAX_DEPTH = 128
};

typedef struct rxvm_jit_direct_pair_counts {
    uint64_t admitted, returns, fallbacks, exits;
} rxvm_jit_direct_pair_counts;

typedef struct rxvm_jit_recursive_node_counts {
    uint64_t calls, returns, rejoined_returns;
    rxvm_jit_direct_pair_counts direct_pair;
} rxvm_jit_recursive_node_counts;

typedef struct rxvm_jit_recursive_body_counts {
    uint64_t entries, direct, helpers, returns;
} rxvm_jit_recursive_body_counts;

enum { RXVM_JIT_STRETCH_MAX_POINTS = 8 };
typedef struct rxvm_jit_stretch_cursor {
    uint64_t next, start_work;
} rxvm_jit_stretch_cursor;

typedef struct rxvm_jit_recursive_stretch {
    void (*visit)(struct rxvm_jit_recursive_stretch *, rxvm_jit_stretch_cursor *,
                  const struct rxvm_jit_state *, size_t point);
    size_t count, pcs[RXVM_JIT_STRETCH_MAX_POINTS];
    uint64_t reached[RXVM_JIT_STRETCH_MAX_POINTS], total_work, min_work, max_work;
} rxvm_jit_recursive_stretch;

/* One graph and native function per procedure, regardless of activation depth.
 * Descriptors are private to the current, generation-checked execution image. */
enum {
    RXVM_JIT_OWNER_INIT_IDENTITIES = 1,
    RXVM_JIT_OWNER_INIT_ARGUMENT_BASES = 2
};

typedef struct rxvm_jit_recursive_procedure {
    rxvm_jit_general general;
    rxvm_jit_general_frame frame;
    size_t entry_node;
    rxvm_jit_recursive_node_counts *node_counts;
    rxvm_jit_recursive_body_counts body_counts;
    rxvm_jit_recursive_stretch *stretch;
    unsigned owner_frame_init;
} rxvm_jit_recursive_procedure;

enum {
    RXVM_JIT_DIRECT_PAIR_SITES = 2,
    RXVM_JIT_DIRECT_PAIR_OPS = 13,
    RXVM_JIT_DIRECT_PAIR_LOCALS = 12
};

typedef struct rxvm_jit_direct_pair {
    size_t caller, callee;
    size_t calls[RXVM_JIT_DIRECT_PAIR_SITES];
    size_t body[RXVM_JIT_DIRECT_PAIR_OPS];
} rxvm_jit_direct_pair;

typedef struct rxvm_jit_direct_pair_spill {
    uint32_t written;
    int64_t integers[RXVM_JIT_DIRECT_PAIR_LOCALS];
} rxvm_jit_direct_pair_spill;

struct rxvm_jit_owner_inline;

typedef struct rxvm_jit_recursive {
    struct rxvm_jit_owner_inline *owner_inline;
    const rxvm_jit_recursive_procedure *procedures;
    size_t count, root_node, cycle_count;
    int stack_mode;
    rxvm_jit_direct_pair *direct_pair;
} rxvm_jit_recursive;

enum { RXVM_JIT_NATIVE_STACK_LOCALS = 40 };

typedef enum rxvm_jit_stack_action {
    RXVM_JIT_STACK_ENTER,
    RXVM_JIT_STACK_LEAF_VALUE,
    RXVM_JIT_STACK_STRING_EQUAL,
    RXVM_JIT_STACK_RETURN,
    RXVM_JIT_STACK_MATERIALIZE,
    RXVM_JIT_DIRECT_PAIR_GUARD,
    RXVM_JIT_DIRECT_PAIR_RESUME,
    RXVM_JIT_INLINE_BEGIN, RXVM_JIT_INLINE_OPCODE, RXVM_JIT_INLINE_COPY,
    RXVM_JIT_INLINE_CLEAR, RXVM_JIT_INLINE_SWAP
} rxvm_jit_stack_action;

typedef struct rxvm_jit_stack_spill {
    int64_t integers[RXVM_JIT_NATIVE_STACK_LOCALS];
    uint32_t statuses[RXVM_JIT_NATIVE_STACK_LOCALS];
    void *linked[RXVM_JIT_NATIVE_STACK_LOCALS];
    uint64_t linked_mask;
    uint32_t leaf_node, leaf_progress;
} rxvm_jit_stack_spill;

struct rxvm_jit_state;
typedef uintptr_t (*rxvm_jit_stack_control_fn)(void *, struct rxvm_jit_state *,
        uint32_t action, size_t first, uint64_t second, void *data);

/*
 * Coordinates are canonical instruction word indices. The original signal
 * loop is IADD at header, conditional branch, SIGNAL, and BLT backedge.
 * Signal name and payload stay in the VM. A SIGNAL exit identifies the
 * original signal PC; the VM commits IV and continues at latch.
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
    const rxvm_jit_general *general;
    const rxvm_jit_recursive *recursive;
} rxvm_jit_region;

typedef enum rxvm_jit_exit {
    RXVM_JIT_EXIT_RESUME,
    RXVM_JIT_EXIT_INTERRUPT,
    RXVM_JIT_EXIT_SIGNAL,
    RXVM_JIT_EXIT_GUARD
} rxvm_jit_exit;

/* Internal outcome. A generated caller takes its normal continuation only
 * after its child reports that the VM return and frame retirement completed. */
enum { RXVM_JIT_RECURSIVE_RETURNED = RXVM_JIT_EXIT_GUARD + 1 };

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
typedef int (*rxvm_jit_general_step_fn)(void *opaque, struct rxvm_jit_state *,
                                       uint32_t node_index);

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
     * materializes the active depth in fused_in_callee. iterations counts
     * successful logical returns; fused_retired includes the callees. */
    void *fused_locals;
    const void *fused_base_locals;
    const void *fused_attributes;
    void *fused_opaque;
    rxvm_jit_fused_step_fn fused_step;
    uint64_t fused_retired;
    unsigned fused_in_callee;
    uint64_t fused_fast_mkref, fused_fast_ret;
    void *fused_abs_locals;
    const void *fused_abs_base_locals;
    uint64_t fused_sweep_collisions[RXVM_JIT_SWEEP_ARMS];
    uint64_t fused_sweep_collided_balls, fused_sweep_corner_balls;

    void *general_opaque;
    uint64_t general_direct, general_helpers;
    uint64_t general_strlen_direct, general_strlen_fallback;
    uint32_t general_exit_reason, general_exit_node;

    unsigned char *fused_caller_reference_lifetimes;
    int *fused_active_depth;
    uint64_t fused_sweep_finished_collision_arms;
    uint64_t fused_direct_mkref, fused_direct_ret;
    uint64_t fused_direct_mkref_fallback, fused_direct_ret_fallback;

    rxvm_jit_general_live_frame *general_frames;
    rxvm_jit_general_step_fn general_step;
    uint32_t general_frame;
    uint64_t general_calls, general_returns;
    uint64_t general_nested_calls, general_nested_returns;
    rxvm_jit_general_call1_fn general_warm_call1;
    uint64_t general_warm_calls;
    /* The reusable lowering addresses these live tables by canonical index. */
    const rxvm_jit_general_node *general_nodes;
    const rxvm_jit_general_frame *general_descriptors;
    rxvm_jit_general_frame_counts *general_frame_counts;

    rxvm_jit_stack_control_fn stack_control;
    uint32_t stack_empty_status;
    const rxvm_jit_recursive_procedure *recursive_procedures;
    const void *recursive_base;
    void *recursive_numeric;
    uint32_t recursive_procedure, recursive_node, recursive_depth;
    uint32_t recursive_peak_depth;
    uint64_t recursive_depth_bailouts;
} rxvm_jit_state;

typedef int (*rxvm_jit_poll_fn)(void *opaque, size_t canonical_pc);
typedef uint32_t (*rxvm_jit_entry_fn)(
        rxvm_jit_state *state, rxvm_jit_poll_fn poll, void *opaque);
typedef uint32_t (*rxvm_jit_stack_entry_fn)(
        rxvm_jit_state *state, rxvm_jit_poll_fn poll, void *opaque, uint32_t node);

typedef struct rxvm_jit_program {
    void *owner;
    rxvm_jit_entry_fn entry;
    int prebuilt;
    rxvm_jit_stack_entry_fn stack_entry;
    size_t stack_procedure;
} rxvm_jit_program;

enum { RXVM_JIT_IMAGE_DIGEST_SIZE = 32 };

/* Supply an empty program. Failure leaves it empty and interpretation viable.
 * The entry is valid until disposal and must not race with disposal.
 */
int rxvm_jit_compile(const rxvm_jit_region *region, rxvm_jit_program *program);
/* This entry is for a lowering whose constants contain no process addresses.
 * The digest covers the canonical input and all lowering choices for this site.
 * Supplying NULL allows ordinary compilation but disables object reuse. */
int rxvm_jit_compile_reusable(const rxvm_jit_region *region,
        const unsigned char image_digest[RXVM_JIT_IMAGE_DIGEST_SIZE], rxvm_jit_program *program);
int rxvm_jit_prebuilt_requested(void);
void rxvm_jit_dispose(rxvm_jit_program *program);

#ifdef __cplusplus
}
#endif

#endif
