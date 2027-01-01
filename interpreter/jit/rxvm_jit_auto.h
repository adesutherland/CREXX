/* Shared ABI for RXVM Frontier automatic --jit and rxforge native/wasm32 AOT packages. */
#ifndef CREXX_RXVM_JIT_AUTO_H
#define CREXX_RXVM_JIT_AUTO_H

#include <stddef.h>
#include <stdint.h>
#include <signal.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CREXX_RXVM_JIT_CALL_FORM_DEFINED
#define CREXX_RXVM_JIT_CALL_FORM_DEFINED 1
enum {
    RXVM_JIT_REFERENCE_DIRTY = 1u,
    RXVM_JIT_HEAP_HANDLE_DIRTY = 4u
};
typedef enum rxvm_jit_general_call_form {
    RXVM_JIT_FIXED_CALL = 0,
    RXVM_JIT_COUNTED_CALL,
    RXVM_JIT_TYPED_COUNTED_CALL
} rxvm_jit_general_call_form;
#endif

enum {
    RXVM_AUTO_OK = 0,
    RXVM_AUTO_DEOPT = 1,
    RXVM_AUTO_HELPER_DEOPT = -1,
    RXVM_AUTO_MAX_PROCS = 16384,
    RXVM_AUTO_MAX_DEPTH = 128,
    RXVM_AUTO_MAX_ARGS = 32,
    RXVM_AUTO_MEMO_SLOTS = 64,
    RXVM_AUTO_REG_UNBOXED = 1u << 0,
    RXVM_AUTO_REG_USED = 1u << 1,
    RXVM_AUTO_REG_CONST_PTR = 1u << 2,
    RXVM_AUTO_REG_UNBOXED_F64 = 1u << 3
};

enum {
    AUTO_MEMO_NONE = 0,
    AUTO_MEMO_PURE_SCALAR = 1,
    AUTO_MEMO_PURE_READONLY = 2
};

enum {
    AUTO_PARAM_UNUSED = 0,
    AUTO_PARAM_INT = 1,
    AUTO_PARAM_OBJ = 2
};

/* Reserved exec_helper selector. A compact poll has no replay instruction. */
#define RXVM_AUTO_POLL_COMPACT UINT32_MAX

/* Universal 64-bit scalar status return (identical ABI across ARM64, SysV x86-64, and Win64);
 * unboxed integer return values are passed via rxvm_auto_runtime_abi::ret_int_out. */
typedef uint64_t (*rxvm_auto_fn)(
    void *rt,
    void *ret_cell,
    uint64_t argc,
    void *a0,
    void *a1,
    void *a2,
    void *a3
);

typedef struct rxvm_auto_memo_entry {
    uint64_t tag_valid; /* 0 = empty; else (argc + 1) | (version << 8) */
    int64_t k0;
    int64_t k1;
    int64_t k2;
    int64_t k3;
    int64_t val;
} rxvm_auto_memo_entry;

typedef struct rxvm_auto_memo_table {
    uint64_t probes;
    uint64_t hits;
    uint32_t disabled;
    uint32_t pad0;
    rxvm_auto_memo_entry entries[RXVM_AUTO_MEMO_SLOTS];
} rxvm_auto_memo_table;

typedef enum rxvm_auto_op {
    AUTO_OP_NOP = 0,
    /* Control flow */
    AUTO_OP_JUMP,
    AUTO_OP_BRF,
    AUTO_OP_BRT,
    AUTO_OP_BRTF,
    AUTO_OP_BR_CMP_RR,
    AUTO_OP_BR_CMP_RI,
    AUTO_OP_BCTP,
    AUTO_OP_BCF,
    AUTO_OP_BRTPANDT,
    AUTO_OP_BRTPT,
    AUTO_OP_UNLINKBR,
    AUTO_OP_JUMP_TABLE,
    /* Returns */
    AUTO_OP_RET_VOID,
    AUTO_OP_RET_INT,
    AUTO_OP_RET_REG,
    AUTO_OP_RET_STR,
    /* Integer / Boolean ALU */
    AUTO_OP_LOAD_INT,
    AUTO_OP_ICOPY,
    AUTO_OP_BTOI,
    AUTO_OP_NOT,
    AUTO_OP_INC_IMM,
    AUTO_OP_ALU_RRR,
    AUTO_OP_ALU_RRI,
    AUTO_OP_ALU_RIR,
    AUTO_OP_CMP_RRR,
    AUTO_OP_CMP_RRI,
    AUTO_OP_CMP_RIR,
    AUTO_OP_ICHKRNG,
    /* Object attributes, links, references, flags */
    AUTO_OP_ASSERT_INIT,
    AUTO_OP_IS_INIT,
    AUTO_OP_LINKATTR1,
    AUTO_OP_MINLINKATTR1,
    AUTO_OP_MINLINKATTR1_IMM,
    AUTO_OP_UNLINK,
    AUTO_OP_UNLINK2,
    AUTO_OP_ISETATTR1,
    AUTO_OP_IGETATTR1,
    AUTO_OP_IGETUNLINK,
    AUTO_OP_ISETUNLINK,
    AUTO_OP_ISETUNLINK2,
    AUTO_OP_ILOADSETUNLINK2,
    AUTO_OP_GETATTRS,
    AUTO_OP_MINATTRS,
    AUTO_OP_SETATTRS,
    AUTO_OP_ELIDED_LINKREF,
    AUTO_OP_LINK,
    AUTO_OP_LINKREF,
    AUTO_OP_REFVALID,
    AUTO_OP_REFSAME,
    AUTO_OP_SETTP,
    AUTO_OP_GETANDTP,
    AUTO_OP_NULL_INT,
    AUTO_OP_NULL_BOXED,
    AUTO_OP_LOAD_STR,
    AUTO_OP_SCOPY,
    AUTO_OP_COPY,
    AUTO_OP_NUMSCI,
    AUTO_OP_NUMENG,
    AUTO_OP_SETNUM,
    AUTO_OP_GETNUM,
    /* Unboxed IEEE-754 f64 float, math, and float attribute/binary ops */
    AUTO_OP_RET_FLOAT,
    AUTO_OP_LOAD_FLOAT,
    AUTO_OP_NULL_FLOAT,
    AUTO_OP_FCOPY,
    AUTO_OP_ITOF,
    AUTO_OP_FTOI,
    AUTO_OP_FALU_RRR,
    AUTO_OP_FALU_RRF,
    AUTO_OP_FALU_FRR,
    AUTO_OP_FCMP_RRR,
    AUTO_OP_FCMP_RRF,
    AUTO_OP_FCMP_FRR,
    AUTO_OP_BR_FCMP_RR,
    AUTO_OP_FSETATTR1,
    AUTO_OP_FGETATTR1,
    AUTO_OP_PGETF,
    AUTO_OP_PSETF,
    AUTO_OP_BGETF,
    AUTO_OP_BGETF_CONST,
    AUTO_OP_BSETF,
    AUTO_OP_FMATH,
    /* CAP_DECIMAL arbitrary-precision & inline 62-bit fast decimal ops */
    AUTO_OP_DCOPY,
    AUTO_OP_DEC_UNARY,
    AUTO_OP_DEC_RRR,
    AUTO_OP_DEC_LIT,
    AUTO_OP_BR_DEC_RR,
    /* Inline string / binary fast paths */
    AUTO_OP_SEQ_CONST,
    AUTO_OP_REQ_FAST_CONST,
    AUTO_OP_STRLEN,
    AUTO_OP_BLEN_REG,
    AUTO_OP_BGET,
    AUTO_OP_BGET_CONST,
    AUTO_OP_BSET,
    AUTO_OP_PGETI,
    AUTO_OP_PSETI,
    /* Direct call, dynamic PIC call, VM helper, and cold deopt */
    AUTO_OP_CALL_DIRECT,
    AUTO_OP_CALL_NATIVE,
    AUTO_OP_CALL_DYNAMIC,
    AUTO_OP_VM_HELPER,
    AUTO_OP_DEOPT
} rxvm_auto_op;

typedef enum rxvm_auto_alu {
    AUTO_ALU_ADD = 0,
    AUTO_ALU_SUB,
    AUTO_ALU_MUL,
    AUTO_ALU_DIV,
    AUTO_ALU_MOD,
    AUTO_ALU_AND,
    AUTO_ALU_OR,
    AUTO_ALU_XOR,
    AUTO_ALU_SHL,
    AUTO_ALU_SHR,
    AUTO_ALU_USHR,
    AUTO_ALU_SEXT,
    AUTO_ALU_ADDW,
    AUTO_ALU_SUBW,
    AUTO_ALU_MULW,
    AUTO_ALU_LAND,
    AUTO_ALU_LOR
} rxvm_auto_alu;

typedef enum rxvm_auto_cmp {
    AUTO_CMP_EQ = 0,
    AUTO_CMP_NE,
    AUTO_CMP_LT,
    AUTO_CMP_LE,
    AUTO_CMP_GT,
    AUTO_CMP_GE
} rxvm_auto_cmp;

typedef enum rxvm_auto_falu {
    AUTO_FALU_ADD = 0,
    AUTO_FALU_SUB,
    AUTO_FALU_MUL,
    AUTO_FALU_DIV,
    AUTO_FALU_IDIV,
    AUTO_FALU_MOD,
    AUTO_FALU_POW
} rxvm_auto_falu;

typedef enum rxvm_auto_fmath_op {
    AUTO_FMATH_SQRT = 0,
    AUTO_FMATH_FABS,
    AUTO_FMATH_ACOS,
    AUTO_FMATH_ASIN,
    AUTO_FMATH_ATAN,
    AUTO_FMATH_COS,
    AUTO_FMATH_COSH,
    AUTO_FMATH_EXP,
    AUTO_FMATH_EXP2,
    AUTO_FMATH_EXPM1,
    AUTO_FMATH_LOG,
    AUTO_FMATH_LOG2,
    AUTO_FMATH_LOG10,
    AUTO_FMATH_LOG1P,
    AUTO_FMATH_CEIL,
    AUTO_FMATH_FLOOR,
    AUTO_FMATH_ROUND,
    AUTO_FMATH_TRUNC,
    AUTO_FMATH_SIN,
    AUTO_FMATH_SINH,
    AUTO_FMATH_CBRT,
    AUTO_FMATH_TAN,
    AUTO_FMATH_TANH,
    AUTO_FMATH_ERF,
    AUTO_FMATH_ERFC,
    AUTO_FMATH_TGAMMA,
    AUTO_FMATH_LGAMMA,
    AUTO_FMATH_ASINH,
    AUTO_FMATH_ACOSH,
    AUTO_FMATH_ATANH,
    AUTO_FMATH_POW,
    AUTO_FMATH_FMOD,
    AUTO_FMATH_HYPOT,
    AUTO_FMATH_ATAN2,
    AUTO_FMATH_POW10,
    AUTO_FMATH_PI,
    AUTO_FMATH_EULER,
    AUTO_FMATH_FIDIV
} rxvm_auto_fmath_op;

typedef enum rxvm_auto_call_kind {
    AUTO_CALL_FIXED = 0,
    AUTO_CALL_COUNTED,
    AUTO_CALL_TYPED_COUNTED
} rxvm_auto_call_kind;

typedef enum rxvm_auto_dec_subop {
    AUTO_DEC_NONE = 0,
    AUTO_DEC_LOAD_LIT,
    AUTO_DEC_ITOD,
    AUTO_DEC_BTOD,
    AUTO_DEC_DTOI,
    AUTO_DEC_DTOB,
    AUTO_DEC_ADD,
    AUTO_DEC_SUB,
    AUTO_DEC_MUL,
    AUTO_DEC_EQ,
    AUTO_DEC_NE,
    AUTO_DEC_GT,
    AUTO_DEC_GTE,
    AUTO_DEC_LT,
    AUTO_DEC_LTE
} rxvm_auto_dec_subop;

typedef struct rxvm_auto_inst {
    uint16_t op;
    uint8_t subop;
    uint8_t flags;
    uint32_t pc;
    uint32_t r0, r1, r2, r3;
    uint32_t target0, target1;
    int64_t imm;
    const char *str_ptr;  /* string payload bytes (for hashing & <=8B inline literal folding) */
    uint32_t str_len;
    uint32_t cpool_off;   /* byte offset into proc_cpools[proc_id] for ASLR-independent IR */
    uint32_t aux;         /* callee proc_id, opcode id, or jump-table index */
} rxvm_auto_inst;

typedef struct rxvm_auto_jump_table {
    uint32_t count;
    const uint32_t *target_insts;
    const uint32_t *target_pcs;
    uint8_t is_int_switch;
    uint32_t default_inst;
    uint32_t default_pc;
    uint32_t case_count;
    const int64_t *case_keys;
    const uint32_t *case_target_insts;
    const uint32_t *case_target_pcs;
} rxvm_auto_jump_table;

/* Only compact native snapshot bodies encode a synchronous guard failure in
 * the high five bits. Ordinary JIT and retained instructions keep raw PCs. */
#define RXVM_AUTO_FAULT_PC_SHIFT 27u
#define RXVM_AUTO_FAULT_PC_MASK ((UINT32_C(1) << RXVM_AUTO_FAULT_PC_SHIFT) - 1u)
#define RXVM_AUTO_FAULT_PC(sig, pc) (((uint32_t)(sig) << RXVM_AUTO_FAULT_PC_SHIFT) | (uint32_t)(pc))

typedef struct rxvm_auto_proc_desc {
    uint32_t proc_id;
    uint32_t start_pc;
    uint32_t bytecode_span;
    uint32_t owned_locals;
    uint32_t globals_count;
    uint32_t arg_reg;        /* owned_locals + placeholder + globals + 1 */
    uint32_t min_args;       /* max referenced formal arg ordinal (0..16) */
    uint32_t min_written_args; /* max written/linked formal arg ordinal (0..16) */
    uint32_t nominal_slots;  /* total slots in warm stack_frame */
    uint8_t needs_warm_frame;
    uint8_t pure_int_return;
    uint8_t small_inlineable;
    uint8_t has_explicit_deopt;
    uint8_t memo_kind;        /* AUTO_MEMO_NONE | AUTO_MEMO_PURE_SCALAR | AUTO_MEMO_PURE_READONLY */
    uint8_t memo_bucket_mask; /* 8-bit attribute bucket mask for AUTO_MEMO_PURE_READONLY */
    uint8_t overrides_num_ctx; /* 1 if entry prefix unconditionally executes NUMSCI/NUMENG */
    uint8_t param_kinds[4];   /* AUTO_PARAM_* for formal parameters 0..3 */
    uint8_t has_guard_tokens; /* only a stripped native snapshot can opt in */
    uint32_t init_num_hi;     /* Static entry num_hi when overrides_num_ctx == 1 */
    uint64_t init_num_lo;     /* Static entry num_lo when overrides_num_ctx == 1 */
    const uint8_t *reg_flags; /* RXVM_AUTO_REG_UNBOXED | RXVM_AUTO_REG_USED | RXVM_AUTO_REG_CONST_PTR */
    const uint8_t *slot_write_buckets; /* 0 = unlinked local, 1..254 = bucket mask, 255 = global_epoch */
    void *const *fixed_slot_ptrs;
    void **warm_frame_row;
    uint32_t inst_count;
    const rxvm_auto_inst *insts;
    uint32_t jump_table_count;
    const rxvm_auto_jump_table *jump_tables;
} rxvm_auto_proc_desc;

/* Reserved procedure ID partition inside RXVM_AUTO_MAX_PROCS (16384):
 *   0    .. 8191  : Application / dynamically loaded modules
 *   8192 .. 16383 : Canonical pre-forged standard-library packages (librxstdlib_forge.a)
 */
enum {
    RXVM_FORGE_STDLIB_BASE           = 8192u,
    RXVM_FORGE_PKG_LIBRARY_BASE      = 8192u,  /* cap 768  */
    RXVM_FORGE_PKG_CLASSLIB_BASE     = 8960u,  /* cap 768  */
    RXVM_FORGE_PKG_CLASSLIB_NAT_BASE = 9728u,  /* cap 128  */
    RXVM_FORGE_PKG_RXFNSC_BASE       = 9856u,  /* cap 1024 */
    RXVM_FORGE_PKG_RXFNSG_BASE       = 10880u, /* cap 640  */
    RXVM_FORGE_PKG_RXFNSL_BASE       = 11520u, /* cap 1856 */
    RXVM_FORGE_PKG_REXXSCRIPT_BASE   = 13376u  /* cap 256  */
};

/* Hot runtime state accessed directly by generated code via fixed offsets.
 * Scalar fixed-width fields precede pointer arrays so scalar offsets are identical across
 * 32-bit wasm32 and 64-bit native targets, and pointer offsets scale cleanly by ptr_size. */
#define RXVM_AUTO_ABI_PTR_BASE_OFFSET 65624u

typedef struct rxvm_auto_runtime_abi {
    uint32_t call_depth;
    uint32_t pad0;
    int64_t helper_int_out;
    int64_t ret_int_out;
    double ret_float_out;
    uint64_t num_lo;      /* uint32_t(digits) | (uint64_t(uint32_t(fuzz)) << 32) */
    uint32_t num_hi;      /* form | (casetype << 8) | (standard << 16) */
    uint8_t is_builtin_mc; /* 1 when active decimal provider is built-in mc_decimal */
    uint8_t num_pad[3];
    uint64_t global_epoch;
    uint32_t epoch_buckets[8];
    uint32_t proc_depth[RXVM_AUTO_MAX_PROCS];
    /* Pointer suffix starting at byte offset RXVM_AUTO_ABI_PTR_BASE_OFFSET (65624): */
    volatile sig_atomic_t *pending;
    void *omitted_arg_cell;
    rxvm_auto_fn proc_entries[RXVM_AUTO_MAX_PROCS];
    void **warm_frames[RXVM_AUTO_MAX_PROCS];
    void *const *fixed_slots[RXVM_AUTO_MAX_PROCS];
    const unsigned char *proc_cpools[RXVM_AUTO_MAX_PROCS];
    rxvm_auto_memo_table *memo_tables[RXVM_AUTO_MAX_PROCS];
    void *extra_args[RXVM_AUTO_MAX_ARGS];
} rxvm_auto_runtime_abi;

#ifdef __cplusplus
static_assert(offsetof(rxvm_auto_runtime_abi, pending) == RXVM_AUTO_ABI_PTR_BASE_OFFSET,
              "rxvm_auto_runtime_abi scalar prefix size");
#else
_Static_assert(offsetof(rxvm_auto_runtime_abi, pending) == RXVM_AUTO_ABI_PTR_BASE_OFFSET,
               "rxvm_auto_runtime_abi scalar prefix size");
#endif

enum {
    RXVM_AUTO_CALLBACK_COUNT = 29
};

typedef struct rxvm_auto_callbacks {
    void *(*acquire_warm_frame)(void *rt, uint32_t proc_id, uint32_t depth);
    void (*release_warm_frame_slow)(void *rt, void *wf);
    int32_t (*exec_helper)(void *rt, uint32_t proc_id, uint32_t pc, uint32_t opcode,
                           void *v0, void *v1, void *v2, void *v3, int64_t imm);
    void (*store_boxed_return)(void *rt, void *ret_cell, void *src_cell, void *wf_or_null);
    void (*store_scalar_return)(void *ret_cell, int64_t val);
    int32_t (*seq_const_slow)(const void *val_cell, const char *str, uint32_t len);
    int32_t (*req_const_slow)(const void *val_cell, const char *str, uint32_t len, int32_t non_num);
    uint64_t (*call_cold)(void *rt, uint32_t caller_proc_id, uint32_t call_pc,
                          uint32_t callee_id, void *ret_cell, uint64_t argc,
                          void *a0, void *a1, void *a2, void *a3);
    void *(*deopt_leaf)(void *rt, uint32_t proc_id, uint32_t pc, uint32_t argc,
                        void *wf_or_null, uint64_t num_lo, uint32_t num_hi);
    void *(*deopt_caller)(void *rt, uint32_t proc_id, uint32_t return_pc,
                          uint32_t caller_arg_base, uint32_t argc,
                          void *wf_or_null, uint64_t num_lo, uint32_t num_hi);
    void (*deopt_bind_return)(void *rt, void *caller_frame, uint32_t ret_reg_idx);
    void (*null_reg)(void *rt, void *val_cell);
    void (*load_const_str)(void *rt, void *val_cell, const void *const_str_ptr);
    void (*scopy_reg)(void *rt, void *dst_cell, void *src_cell);
    void (*copy_reg)(void *rt, uint32_t proc_id, void *dst_cell, void *src_cell);
    void (*set_int_slow)(void *rt, void *val_cell, int64_t val);
    void *(*minlink_grow)(void *rt, void *root_cell, int64_t one_based);
    void (*store_float_return)(void *ret_cell, double val);
    void (*set_float_slow)(void *rt, void *val_cell, double val);
    double (*fmath)(uint32_t math_op, double x, double y);
    void (*dcopy_reg)(void *rt, void *dst_cell, void *src_cell);
    int32_t (*dec_unary)(void *rt, uint32_t opcode, void *v0, const char *lit);
    int32_t (*dec_rrr)(void *rt, uint32_t proc_id, uint32_t pc, uint32_t packed_opcode,
                       void *v0, void *v1, void *v2);
    int32_t (*dec_lit)(void *rt, uint32_t proc_id, uint32_t pc, uint32_t packed_opcode,
                       void *v0, void *v1, const char *lit);
    int32_t (*cow_detach_binary)(void *val_cell);
    int32_t (*call_native)(void *rt, uint32_t caller_id, uint32_t pc, uint32_t next_pc,
                           uint32_t local_proc, void *result, uint32_t argc, void *argv,
                           uint32_t clear_result);
    int64_t (*get_int_slow)(const void *val_cell);
    uint64_t (*dcall)(void *rt, uint32_t caller_proc_id, uint32_t call_pc,
                      uint32_t return_pc, int64_t fn_ptr_val, void *ret_cell,
                      uint64_t argc, void *a0, void *a1, void *a2, void *a3);
    void (*set_int_cursor_slow)(void *rt, void *val_cell, int64_t val);
} rxvm_auto_callbacks;

typedef struct rxvm_auto_layout {
    uint32_t ptr_size;
    uint32_t sig_atomic_bits;
    uint32_t value_size;
    uint32_t int_offset;
    uint32_t float_offset;
    uint32_t status_offset;
    uint32_t kind_offset;
    uint32_t val_flags_offset;
    uint32_t meta_i16_offset;
    uint32_t dec_fast_exp_offset;
    uint32_t dec_fast_digits_offset;
    uint32_t dec_fast_flags_offset;
    uint32_t dec_fast_coeff_offset;
    uint32_t decimal_value_offset;
    uint32_t string_value_offset;
    uint32_t string_length_offset;
    uint32_t string_chars_offset;
    uint32_t str_box_byte_len_offset;
    uint32_t str_box_char_len_offset;
    uint32_t str_box_data_offset;
    uint32_t sso_byte_len_offset;
    uint32_t sso_char_len_offset;
    uint32_t sso_data_offset;
    uint32_t binary_value_offset;
    uint32_t bin_cursor_offset;
    uint32_t binary_length_offset;
    uint32_t binary_buffer_length_offset;
    uint32_t bin_box_ops_offset;
    uint32_t bin_box_data_offset;
    uint32_t attributes_offset;
    uint32_t num_attributes_offset;
    uint32_t obj_reserved_offset;
    uint32_t ref_payload_offset;
    uint32_t native_ops_offset;
    uint32_t ref_cell_state_offset;
    uint32_t ref_cell_target_offset;
    uint32_t frame_baselocals_offset;
    uint32_t frame_locals_offset;
    uint32_t frame_ref_flags_offset;
    uint32_t ref_valid_state;
    uint32_t flag_obj_uninit;
    uint32_t flag_public_mask;
    uint32_t flag_readable_mask;
    uint32_t flag_private_mask;
    uint32_t utf8_valid_count_mask;
} rxvm_auto_layout;

typedef struct rxvm_auto_batch {
    const rxvm_auto_layout *layout;
    const rxvm_auto_callbacks *callbacks;
    uint32_t proc_count;
    const rxvm_auto_proc_desc *procs;
    /* Indexed by proc_id (0..RXVM_AUTO_MAX_PROCS-1): non-null if already compiled. */
    const rxvm_auto_fn *existing_entries;
    const uint8_t *existing_has_deopt;
    const uint8_t *callee_overrides_num;
    int opt_level;
    const char *dump_object_path;
    const char *cache_dir;
    int *out_cache_hit;
    const volatile int *abort_flag;
} rxvm_auto_batch;

/* Direct C callbacks linked into zero-LLVM rxforge executables and librxstdlib_forge.a. */
void *rxvm_auto_cb_acquire_warm_frame(void *rt, uint32_t proc_id, uint32_t depth);
void rxvm_auto_cb_release_warm_frame_slow(void *rt, void *wf);
int32_t rxvm_auto_cb_exec_helper(void *rt, uint32_t proc_id, uint32_t pc, uint32_t opcode,
                                 void *v0, void *v1, void *v2, void *v3, int64_t imm);
void rxvm_auto_cb_store_boxed_return(void *rt, void *ret_cell, void *src_cell, void *wf_or_null);
void rxvm_auto_cb_store_scalar_return(void *ret_cell, int64_t val);
int32_t rxvm_auto_cb_seq_const_slow(const void *val_cell, const char *str, uint32_t len);
int32_t rxvm_auto_cb_req_const_slow(const void *val_cell, const char *str, uint32_t len, int32_t non_num);
uint64_t rxvm_auto_cb_call_cold(void *rt, uint32_t caller_proc_id, uint32_t call_pc,
                                uint32_t callee_id, void *ret_cell, uint64_t argc,
                                void *a0, void *a1, void *a2, void *a3);
uint64_t rxvm_auto_cb_dcall(void *rt, uint32_t caller_proc_id, uint32_t call_pc,
                            uint32_t return_pc, int64_t fn_ptr_val, void *ret_cell,
                            uint64_t argc, void *a0, void *a1, void *a2, void *a3);
void *rxvm_auto_cb_deopt_leaf(void *rt, uint32_t proc_id, uint32_t pc, uint32_t argc,
                              void *wf_or_null, uint64_t num_lo, uint32_t num_hi);
void *rxvm_auto_cb_deopt_caller(void *rt, uint32_t proc_id, uint32_t return_pc,
                                uint32_t caller_arg_base, uint32_t argc,
                                void *wf_or_null, uint64_t num_lo, uint32_t num_hi);
void rxvm_auto_cb_deopt_bind_return(void *rt, void *caller_frame, uint32_t ret_reg_idx);
void rxvm_auto_cb_null_reg(void *rt, void *val_cell);
void rxvm_auto_cb_load_const_str(void *rt, void *val_cell, const void *const_str_ptr);
void rxvm_auto_cb_load_rodata_str(void *rt, void *val_cell, const char *bytes,
                                  uint32_t byte_len, uint32_t char_len);
void rxvm_auto_cb_scopy_reg(void *rt, void *dst_cell, void *src_cell);
void rxvm_auto_cb_copy_reg(void *rt, uint32_t proc_id, void *dst_cell, void *src_cell);
void rxvm_auto_cb_set_int_slow(void *rt, void *val_cell, int64_t val);
void rxvm_auto_cb_set_int_cursor_slow(void *rt, void *val_cell, int64_t val);
void *rxvm_auto_cb_minlink_grow(void *rt, void *root_cell, int64_t one_based);
void rxvm_auto_cb_store_float_return(void *ret_cell, double val);
void rxvm_auto_cb_set_float_slow(void *rt, void *val_cell, double val);
double rxvm_auto_cb_fmath(uint32_t math_op, double x, double y);
void rxvm_auto_cb_dcopy_reg(void *rt, void *dst_cell, void *src_cell);
int32_t rxvm_auto_cb_dec_unary(void *rt, uint32_t opcode, void *v0, const char *lit);
int32_t rxvm_auto_cb_dec_rrr(void *rt, uint32_t proc_id, uint32_t pc, uint32_t packed_opcode,
                             void *v0, void *v1, void *v2);
int32_t rxvm_auto_cb_dec_lit(void *rt, uint32_t proc_id, uint32_t pc, uint32_t packed_opcode,
                             void *v0, void *v1, const char *lit);
int32_t rxvm_auto_cb_cow_detach_binary(void *val_cell);
int32_t rxvm_auto_cb_call_native(void *rt, uint32_t caller_id, uint32_t pc, uint32_t next_pc,
                                 uint32_t local_proc, void *result, uint32_t argc, void *argv,
                                 uint32_t clear_result);
int64_t rxvm_auto_cb_get_int_slow(const void *val_cell);
int rxvm_jit_auto_links_are_mirrored(const void *raw_st);

/* Static zero-LLVM rxforge AOT package ABI (used by app objects and librxstdlib_forge.a). */
#define RXVM_FORGE_PACKAGE_MAGIC UINT64_C(0x5258464F52473031) /* "RXFORG01" */
#define RXVM_FORGE_ABI_VERSION 2u

typedef enum rxvm_forge_target_kind {
    RXVM_FORGE_TARGET_NATIVE = 0,
    RXVM_FORGE_TARGET_WASM32 = 1
} rxvm_forge_target_kind;

enum {
    RXVM_FORGE_PKG_FLAG_HAS_SNAPSHOT = (1u << 8),
    RXVM_FORGE_PKG_FLAG_STRIPPED = (1u << 9),
    RXVM_FORGE_PKG_FLAG_WF_LINKS = (1u << 10),
    RXVM_FORGE_SNAP_FLAG_HAS_OOP_OR_DYN = (1u << 0),
    RXVM_FORGE_SNAP_FLAG_HAS_INITIALIZER = (1u << 1),
    RXVM_FORGE_SNAP_FLAG_NEEDS_GRAPH_OBJ = (1u << 2),
    RXVM_FORGE_SNAP_MOD_FLAG_HAS_INITIALIZER = (1u << 0),
    RXVM_FORGE_SNAP_PROC_OWNED_BYTECODE = 0u,
    RXVM_FORGE_SNAP_PROC_IMPORTED_BYTECODE = 1u,
    RXVM_FORGE_SNAP_PROC_IMPORTED_NATIVE = 2u,
    RXVM_FORGE_SNAP_PROC_UNRESOLVED = 3u
};

typedef struct rxvm_forge_snap_module {
    uint64_t code_byte_off;
    uint64_t inst_size;
    uint32_t name_off;
    uint32_t desc_off;
    uint32_t pool_idx;
    int32_t graph_idx;
    uint32_t semantic_module_index;
    uint32_t graph_operands;
    int32_t globals;
    int32_t proc_head;
    int32_t expose_head;
    int32_t meta_head;
    uint32_t proc_begin;
    uint32_t proc_count;
    uint32_t global_begin;
    uint32_t flags;
} rxvm_forge_snap_module;

typedef struct rxvm_forge_snap_proc {
    uint64_t cpool_offset;
    uint64_t start;
    uint64_t end;
    uint64_t init_num_lo;
    uint32_t init_num_hi;
    int32_t locals;
    int32_t target_mod_idx;
    int32_t target_proc_idx;
    uint32_t lookup_proc_idx;
    uint8_t kind;
    uint8_t overrides_num_ctx;
    uint8_t has_guard_tokens;
    uint8_t pad;
} rxvm_forge_snap_proc;

typedef struct rxvm_forge_snap_global {
    uint32_t owner_mod_idx;
    uint32_t owner_global_idx;
} rxvm_forge_snap_global;

typedef struct rxvm_forge_snap_callable {
    int32_t mod_idx;
    int32_t proc_idx;
} rxvm_forge_snap_callable;

typedef struct rxvm_forge_snapshot_v1 {
    uint32_t module_count;
    uint32_t pool_count;
    uint32_t graph_count;
    uint32_t proc_count;
    uint32_t global_count;
    uint32_t callable_count;
    uint32_t native_import_count;
    uint32_t flags;
    int32_t main_mod_idx;
    int32_t main_proc_idx;
    uint64_t code_blob_size;
    uint64_t strings_blob_size;
    const uint8_t *const *pool_ptrs;
    const uint64_t *pool_sizes;
    const uint8_t *const *graph_ptrs;
    const uint64_t *graph_sizes;
    const uint32_t *graph_callable_begins;
    const uint32_t *graph_callable_counts;
    const uint8_t *code_blob;
    const char *strings_blob;
    const rxvm_forge_snap_module *modules;
    const rxvm_forge_snap_proc *procs;
    const rxvm_forge_snap_global *globals;
    const rxvm_forge_snap_callable *callables;
    const uint32_t *native_import_sym_offs;
} rxvm_forge_snapshot_v1;

typedef struct rxvm_forge_module_meta {
    uint64_t module_hash_lo;
    uint64_t module_hash_hi;
    uint32_t owned_proc_count;
    uint32_t base_proc_id;
} rxvm_forge_module_meta;

typedef struct rxvm_forge_proc_meta {
    uint32_t proc_id;
    uint32_t start_pc;
    uint32_t inst_len;
    uint8_t needs_warm_frame;
    uint8_t has_explicit_deopt;
    uint8_t memo_kind;
    uint8_t has_fixed_slots;
    uint8_t overrides_num_ctx;
    uint8_t pad[3];
} rxvm_forge_proc_meta;

typedef struct rxvm_forge_package_header {
    uint64_t magic;
    uint32_t abi_version;
    uint32_t module_count;
    uint32_t compiled_proc_count;
    uint32_t flags;
    rxvm_auto_layout layout;
} rxvm_forge_package_header;

typedef struct rxvm_forge_package_v1 {
    const rxvm_forge_package_header *header;
    const rxvm_forge_module_meta *modules;
    const rxvm_forge_proc_meta *procs;
    const rxvm_auto_fn *fns;
    const unsigned char *rxbin_data;
    size_t rxbin_size;
    /* Present iff (header->flags & RXVM_FORGE_PKG_FLAG_HAS_SNAPSHOT) != 0u */
    const rxvm_forge_snapshot_v1 *snapshot;
} rxvm_forge_package_v1;

typedef struct rxvm_forge_object_request {
    const rxvm_auto_batch *batch;
    uint32_t target_kind;       /* RXVM_FORGE_TARGET_NATIVE | RXVM_FORGE_TARGET_WASM32 */
    uint32_t module_count;
    const rxvm_forge_module_meta *modules;
    const unsigned char *rxbin_data;
    size_t rxbin_size;
    const char *package_symbol; /* e.g. "rxforge_pkg_app" or "rxforge_pkg_library" */
    const char *sym_prefix;     /* unique prefix for internal/hidden compiled functions */
    const char *output_object_path;
    int emit_main_entry;        /* 1 = also emit main / __main_argc_argv calling rxvm_forge_entry_main */
    uint32_t extra_pkg_count;
    const char *const *extra_pkg_symbols;
    const rxvm_forge_snapshot_v1 *snapshot;
    int strip_mode;
} rxvm_forge_object_request;

int rxvm_forge_entry_main(int argc, char **argv, uint32_t pkg_count,
                          const rxvm_forge_package_v1 *const *pkgs);

/* v5 understands compact guard PCs. A size check alone cannot reject
 * the earlier backend because has_guard_tokens occupies former padding. */
typedef struct rxvm_auto_backend_v5 {
    size_t layout_size;
    size_t batch_size;
    size_t proc_desc_size;
    size_t inst_size;
    size_t runtime_abi_size;
    size_t forge_request_size;
    uint32_t has_wasm32_target;
    void *(*create_session)(const rxvm_auto_callbacks *callbacks);
    void (*destroy_session)(void *session);
    int (*compile_batch)(void *session, const rxvm_auto_batch *batch, rxvm_auto_fn *out_entries);
    int (*emit_forge_object)(void *session, const rxvm_forge_object_request *request);
    int (*write_static_archive)(const char *archive_path,
                                uint32_t member_count,
                                const char *const *object_paths,
                                uint32_t target_kind);
} rxvm_auto_backend_v5;

#define RXVM_JIT_AUTO_BACKEND_SYMBOL "rxvm_jit_get_auto_backend_v5"
typedef const rxvm_auto_backend_v5 *(*rxvm_jit_get_auto_backend_fn)(void);

#ifdef CREXX_RXVM_JIT_ADJACENT_BACKEND
#ifdef _WIN32
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
#endif
const rxvm_auto_backend_v5 *rxvm_jit_get_auto_backend_v5(void);
int rxvm_jit_auto_backend_available(void);
const char *rxvm_jit_auto_backend_load_error(void);
int rxvm_jit_auto_wasm32_available(void);
void *rxvm_jit_auto_session_create(const rxvm_auto_callbacks *callbacks);
void rxvm_jit_auto_session_destroy(void *session);
int rxvm_jit_auto_compile_batch(void *session, const rxvm_auto_batch *batch,
                                rxvm_auto_fn *out_entries);
int rxvm_jit_auto_emit_forge_object(void *session, const rxvm_forge_object_request *request);
int rxvm_jit_auto_write_static_archive(const char *archive_path,
                                       uint32_t member_count,
                                       const char *const *object_paths,
                                       uint32_t target_kind);

struct rxvm_context;
struct module;
struct stack_frame;
struct proc_runtime;
struct value;
union bin_code;
struct string_constant;

typedef struct rxvm_auto_vm_hooks {
    struct stack_frame *(*alloc_frame)(struct proc_runtime *proc, int argc,
                                       struct stack_frame *parent);
    void (*free_frame_fn)(struct stack_frame *frame);
    void (*clean_warm_frame)(struct stack_frame *frame);
    void (*mark_ref_ancestors)(struct stack_frame *frame);
    int (*loose_cmp_text)(const char *l, size_t ll, const char *r, size_t rl);
    int (*string_to_float_check)(const char *s, size_t len);
    int (*jtable_lookup)(struct string_constant *tbl, const unsigned char *key,
                         size_t key_len, size_t *target);
    int (*exec_vm_op)(struct rxvm_context *ctx, struct module *mod,
                      struct proc_runtime *proc, uint32_t pc,
                      uint32_t opcode, struct value *v0, struct value *v1,
                      struct value *v2, struct value *v3,
                      struct stack_frame *root_caller,
                      const void *num_ctx,
                      struct value *work_scratch);
    int (*run_cold_frame)(void *host_env, struct stack_frame *child_frame,
                          struct stack_frame *sentinel_parent,
                          struct stack_frame **out_bottom, union bin_code **out_pc);
    int (*ensure_module_prepared)(void *host_env, struct module *mod);
    int (*poll_compact)(void *host_env, const struct stack_frame *caller,
                        const struct module *mod, uint32_t pc);
} rxvm_auto_vm_hooks;

typedef struct rxvm_jit_auto_state rxvm_jit_auto_state;

rxvm_jit_auto_state *rxvm_jit_auto_create(struct rxvm_context *ctx,
                                          volatile sig_atomic_t *pending,
                                          const rxvm_auto_vm_hooks *hooks);
rxvm_jit_auto_state *rxvm_jit_auto_create_ex(struct rxvm_context *ctx,
                                             volatile sig_atomic_t *pending,
                                             const rxvm_auto_vm_hooks *hooks,
                                             int aot_only);
void rxvm_jit_auto_set_host_env(rxvm_jit_auto_state *st, void *host_env,
                                volatile sig_atomic_t *pending);
void rxvm_jit_auto_scan_active_frames(void *raw_st,
                                      void (*visit_frame)(struct stack_frame *frame, void *userdata),
                                      void *userdata);
void rxvm_jit_auto_set_aot_only(rxvm_jit_auto_state *st, int aot_only);
void rxvm_jit_auto_get_bind_stats(const rxvm_jit_auto_state *st,
                                  uint64_t *out_aot_procs,
                                  uint64_t *out_cpool_scans,
                                  uint64_t *out_modules_digested);
void rxvm_jit_auto_destroy(rxvm_jit_auto_state *st);
uint32_t rxvm_forge_canonical_stdlib_base(const char *pkg_stem);
const char *rxvm_forge_canonical_stdlib_symbol(const char *pkg_stem);
int rxvm_jit_auto_forge_compile_unit(struct rxvm_context *ctx,
                                     const rxvm_auto_vm_hooks *hooks,
                                     size_t compile_mod_begin,
                                     size_t compile_mod_end,
                                     uint32_t base_proc_id,
                                     int is_library_pkg,
                                     uint32_t target_kind,
                                     const unsigned char *rxbin_data,
                                     size_t rxbin_size,
                                     const char *package_symbol,
                                     const char *sym_prefix,
                                     const char *output_object_path,
                                     int opt_level,
                                     const uint32_t *module_base_overrides,
                                     int emit_main_entry,
                                     uint32_t extra_pkg_count,
                                     const char *const *extra_pkg_symbols,
                                     int strip_mode);
void rxvm_jit_auto_on_backedge(rxvm_jit_auto_state *st, struct rxvm_context *ctx,
                               struct proc_runtime *proc);
/* A primitive instruction error terminates the VM even under SIGCATCH.
 * Distinguish this from a completed call or a deliverable Rexx signal (1). */
enum { RXVM_JIT_INSTRUCTION_RANGE_ERROR = 2, RXVM_JIT_SELECTED_INTERRUPT = 3 };
int rxvm_jit_auto_try_call(rxvm_jit_auto_state *st, struct rxvm_context *ctx,
                           struct stack_frame *caller, struct proc_runtime *callee,
                           union bin_code *call_pc, union bin_code *return_pc,
                           struct value *result_reg, int64_t count,
                           struct value *const *fixed_args, size_t arg_base,
                           unsigned call_form, struct stack_frame **out_resume_frame,
                           union bin_code **out_resume_pc, union bin_code **out_native_fault_pc,
                           struct value *out_native_signal);

#ifdef __cplusplus
}
#endif

#endif
