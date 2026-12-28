/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Zero-.bss Nano-Forge AOT Runtime Bridge ABI (NFG-AC-03 / NFG-AC-04).
 * Pure ISO C90 header shared by:
 *   1. Generated ISO C90 AOT translation units (-std=c90 -pedantic clean)
 *   2. Direct LLVM rxvm_jit_orc Nano-layout object emission
 *   3. librxnano.a runtime bridge (rxnano_forge_rt.c & rxnano_forge_interp.c)
 */

#ifndef CREXX_RXNANO_FORGE_RT_H
#define CREXX_RXNANO_FORGE_RT_H

#include <stddef.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Strict ISO C90 fixed-width scalar types (zero -Wlong-long under -std=c90 -pedantic) */
typedef unsigned char  rxn_u8;
typedef signed char    rxn_i8;
typedef unsigned short rxn_u16;
typedef short          rxn_i16;
typedef unsigned int   rxn_u32;
typedef int            rxn_i32;

#if defined(__LP64__) || defined(_LP64)
typedef long           rxn_i64;
typedef unsigned long  rxn_u64;
#define RXNF_I64_C(x)  x##L
#define RXNF_U64_C(x)  x##UL
#elif defined(_MSC_VER)
typedef __int64          rxn_i64;
typedef unsigned __int64 rxn_u64;
#define RXNF_I64_C(x)  x##i64
#define RXNF_U64_C(x)  x##ui64
#elif defined(__GNUC__) || defined(__clang__)
__extension__ typedef long long          rxn_i64;
__extension__ typedef unsigned long long rxn_u64;
#define RXNF_I64_C(x)  (__extension__ x##LL)
#define RXNF_U64_C(x)  (__extension__ x##ULL)
#else
typedef long long          rxn_i64;
typedef unsigned long long rxn_u64;
#define RXNF_I64_C(x)  x##LL
#define RXNF_U64_C(x)  x##ULL
#endif

#define RXNF_I64_MIN (-RXNF_I64_C(9223372036854775807) - RXNF_I64_C(1))
#define RXNF_I64_MAX RXNF_I64_C(9223372036854775807)

typedef char rxnf_u32_chk[sizeof(rxn_u32) == 4u ? 1 : -1];
typedef char rxnf_u64_chk[sizeof(rxn_u64) == 8u ? 1 : -1];

/* Return status codes matching rxvm_jit_auto.h */
#define RXNF_OK           ((rxn_u64)0u)
#define RXNF_DEOPT        ((rxn_u64)1u)
#define RXNF_HELPER_DEOPT (-1)
#define RXNF_MAX_DEPTH    128u
#define RXNF_MAX_ARGS     32u

/* Primary nano_value kind tags matching enum rxnano_val_kind in rxnano.h */
#define RXNF_KIND_NONE       0u
#define RXNF_KIND_INT64      1u
#define RXNF_KIND_FLOAT64    2u
#define RXNF_KIND_DEC_INLINE 3u
#define RXNF_KIND_CSTR       4u
#define RXNF_KIND_STR        5u
#define RXNF_KIND_BIN        6u
#define RXNF_KIND_OBJ        7u
#define RXNF_KIND_DEC_HEAP   8u
#define RXNF_KIND_REF        9u
#define RXNF_KIND_COMPOSITE  10u
#define RXNF_KIND_STEM       11u

/* Public & private nano_value.status masks matching rxflags.h & rxnano_internal.h */
#define RXNF_PRIV_ASCII      ((rxn_u32)0x00000004u)
#define RXNF_PRIV_HAS_REF    ((rxn_u32)0x00000008u)
#define RXNF_PRIV_MASK       ((rxn_u32)0x000000FFu)
#define RXNF_OBJ_UNINIT      ((rxn_u32)0x00000080u)
#define RXNF_PUBLIC_MASK     ((rxn_u32)0x7FFF0300u)
#define RXNF_READABLE_MASK   ((rxn_u32)0x7FFFFFFFu)
#define RXNF_HEAP_HANDLE     ((rxn_u32)0x00800000u)

/* Warm-frame dirty tracking bits */
#define RXNF_WF_DIRTY_HEAP   0x01u
#define RXNF_WF_DIRTY_REF    0x02u
#define RXNF_WF_DIRTY_HANDLE 0x04u

#ifdef RXNANO_FORGE_C90_CODEGEN
/* Pure C90 binary-compatible mirror of nano_value, nano_str, nano_bin, nano_obj, nano_ref_cell */
struct rxnf_str_view {
    rxn_u32 byte_len;
    rxn_u32 cap;
    char    data[1];
};

struct rxnf_bin_view {
    rxn_u32        byte_len;
    rxn_u32        cap;
    const void    *ops;
    rxn_u32        payload_flags;
    rxn_u32        reserved;
    unsigned char  data[1];
};

typedef struct rxnf_value {
    rxn_u32 status;
    rxn_u8  kind;
    rxn_u8  dec_meta;
    rxn_i16 meta_i16;
    union {
        rxn_i64 i64;
        double  f64;
        rxn_u64 dec_u64;
        struct {
            const char *ptr;
            rxn_u32     len;
        } cstr;
        struct rxnf_str_view *str;
        struct rxnf_bin_view *bin;
        struct rxnf_obj_view *obj;
        struct rxnf_ref_view *ref;
        void                 *any_ptr;
    } u;
} rxnf_value;

struct rxnf_obj_view {
    rxn_i64      int_slot;
    rxn_u16      graph_mod_idx;
    rxn_u16      num_chunks;
    rxn_u32      type_id;
    const char  *custom_type;
    rxn_u32      num_attrs;
    rxn_u32      max_attrs;
    rxnf_value **attrs;
};

struct rxnf_ref_view {
    rxnf_value           *target;
    void                 *owner;
    struct rxnf_ref_view *next_active;
    rxn_u32               refcount;
    rxn_u8                owner_kind;
    rxn_u8                valid;
    rxn_u16               reserved;
};

typedef char rxnf_val_size_guard[
    (sizeof(void *) == 4u)
        ? (sizeof(rxnf_value) == 16u ? 1 : -1)
        : (sizeof(rxnf_value) <= 24u ? 1 : -1)];
#else
#include "rxnano.h"
typedef nano_value rxnf_value;
#endif

struct rxnano_vm;
struct nano_frame;
struct rxnano_forge_rt;
struct rxnano_forge_pkg;

/* Universal 7-argument AOT procedure entry signature (matches rxvm_auto_fn 1:1) */
typedef rxn_u64 (*rxnano_forge_fn)(
    void *rt,
    void *ret_cell,
    rxn_u64 argc,
    void *a0,
    void *a1,
    void *a2,
    void *a3
);

/* Compact cached warm frame for procedures with needs_warm_frame != 0 */
typedef struct rxnano_forge_wf {
    rxnf_value **baselocals; /* +0: [0..nominal_slots-1] base slot pointers */
    rxnf_value  *owned;      /* +1*P: [0..owned_locals] owned local + a0 cells */
    rxn_u32      proc_id;    /* +2*P */
    rxn_u16      owned_cnt;  /* +2*P + 4 */
    rxn_u8       ref_flags;  /* +2*P + 6 */
    rxn_u8       pad;
} rxnano_forge_wf;

/* Byte offset of the pointer suffix in rxnano_forge_rt (invariant across ILP32 & LP64) */
#define RXNANO_FORGE_RT_PTR_BASE 56u

/* Zero-.bss dynamic AOT runtime state (exact proc_count tables allocated in arena) */
typedef struct rxnano_forge_rt {
    rxn_u32          call_depth;      /* +0 */
    rxn_u32          proc_count;      /* +4 */
    rxn_i64          helper_int_out;  /* +8 */
    rxn_i64          ret_int_out;     /* +16 */
    double           ret_float_out;   /* +24 */
    rxn_u64          num_lo;          /* +32: digits | (uint64(fuzz) << 32) */
    rxn_u32          num_hi;          /* +40: form | (casetype << 8) | (standard << 16) */
    volatile rxn_u32 attn_pending;    /* +44 */
    rxn_u64          global_epoch;    /* +48 */
    /* Pointer block starting at +56 (RXNANO_FORGE_RT_PTR_BASE): */
    struct rxnano_vm          *vm;             /* +56 + 0*P */
    rxnf_value                *omitted_arg;    /* +56 + 1*P */
    const rxnano_forge_fn     *proc_entries;   /* +56 + 2*P */
    rxn_u32                   *proc_depth;     /* +56 + 3*P */
    rxnano_forge_wf         ***warm_frames;    /* +56 + 4*P */
    rxnf_value              ***fixed_slots;    /* +56 + 5*P */
    rxnf_value                *extra_args[32]; /* +56 + 6*P .. +56 + 37*P */
    /* Internal bridge state (opaque to generated code): */
    const struct rxnano_forge_pkg *pkg;
    rxnf_value               **mod_globals;
    rxnf_value              ***mod_global_ptrs;
    rxn_i32                   *native_slot_map;
    rxnf_value                 omitted_storage;
    int                        unhandled_sig;
    int                        exit_requested;
    int                        exit_code;
    struct nano_frame         *deopt_bottom;
    struct nano_frame         *deopt_top;
    struct nano_frame         *pending_child;
    rxn_u32                    deopt_leaf_hw_pc;
    int                        deopt_oom;
    int                        deopt_signalled;
    rxn_u32                    deopt_resume_hw_pc;
} rxnano_forge_rt;

typedef char rxnf_rt_off_guard[
    offsetof(rxnano_forge_rt, vm) == RXNANO_FORGE_RT_PTR_BASE ? 1 : -1];

/* Immutable .rodata descriptors emitted in forged packages */
typedef struct rxnano_forge_mod_meta {
    const char *name;
    rxn_u16     num_globals;
    rxn_u16     init_proc_id; /* 0xFFFF if none or cold */
    rxn_u16     exp_global_begin;
    rxn_u16     exp_global_count;
} rxnano_forge_mod_meta;

typedef struct rxnano_forge_exp_global {
    const char *sym;
    rxn_u16     mod_idx;
    rxn_u16     global_idx;
} rxnano_forge_exp_global;

typedef struct rxnano_forge_proc_meta {
    const char *name;
    const char *expose_sym;   /* NULL if not exposed */
    rxn_u16     mod_idx;
    rxn_u16     mod_proc_idx; /* Procedure index in rxnano_module->procs[] */
    rxn_u16     owned_locals;
    rxn_u16     globals_count;
    rxn_u16     arg_reg;
    rxn_u16     nominal_slots;
    rxn_u32     start_word_pc;
    rxn_u8      needs_warm_frame;
    rxn_u8      has_explicit_deopt;
    rxn_u8      is_compiled;
    rxn_u8      pad;
} rxnano_forge_proc_meta;

typedef struct rxnano_forge_native_import {
    rxn_u16     mod_idx;
    rxn_u16     pad;
    rxn_u32     local_proc;   /* local_proc passed by AUTO_OP_CALL_NATIVE */
    const char *sym;          /* Canonical RXPA procedure name, e.g. "rxfs.isfile" */
} rxnano_forge_native_import;

typedef struct rxnano_forge_helper_site {
    rxn_u16     mod_idx;
    rxn_u16     opcode;
    rxn_u32     pc;           /* Original word PC in module */
    rxn_i64     c1;           /* Immediate 1 / string 1 byte length */
    rxn_i64     c2;           /* Immediate 2 / string 2 byte length */
    const char *s1;           /* Optional .rodata literal 1 (string/binary/jtable/plan) */
    const char *s2;           /* Optional .rodata literal 2 */
} rxnano_forge_helper_site;

typedef struct rxnano_forge_pc_map {
    rxn_u16 mod_idx;
    rxn_u16 pad;
    rxn_u32 word_pc;
    rxn_u32 hw_pc;
} rxnano_forge_pc_map;

/* Optional interpreter fallback vtable (NULL in deopt-free -s packages -> dead-strips nano_exec_loop!) */
typedef struct rxnano_forge_interp_vtable {
    int     (*mount_and_link)(rxnano_forge_rt *rt);
    int     (*run_cold_inits)(rxnano_forge_rt *rt);
    rxn_u64 (*call_cold)(rxnano_forge_rt *rt, rxn_u32 caller_pid, rxn_u32 return_word_pc,
                         rxn_u32 callee_pid, rxnf_value *ret_cell, rxn_u64 argc,
                         rxnf_value *a0, rxnf_value *a1, rxnf_value *a2, rxnf_value *a3);
    void   *(*alloc_deopt_frame)(rxnano_forge_rt *rt, rxn_u32 proc_id, rxn_u32 word_pc,
                                 rxn_u32 argc, rxn_u64 num_lo, rxn_u32 num_hi,
                                 int is_caller, rxn_u32 caller_arg_base);
    void    (*bind_deopt_return)(rxnano_forge_rt *rt, void *caller_frame, rxn_u32 ret_reg_idx);
    int     (*resume_deopt)(rxnano_forge_rt *rt, int *out_exit_rc);
    int     (*poll_checkpoint)(rxnano_forge_rt *rt);
} rxnano_forge_interp_vtable;

extern const rxnano_forge_interp_vtable rxnano_forge_interp_ops;
int rxnano_rxpa_replay_static(struct rxnano_vm *vm);

#define RXNANO_FORGE_PKG_STRIPPED   0x0001u
#define RXNANO_FORGE_PKG_DEOPT_FREE 0x0002u

typedef struct rxnano_forge_pkg {
    rxn_u32                            flags;
    rxn_u32                            module_count;
    rxn_u32                            exp_global_count;
    rxn_u32                            proc_count;
    rxn_u32                            main_proc_id;
    rxn_u32                            native_import_count;
    rxn_u32                            helper_site_count;
    rxn_u32                            pc_map_count;
    const rxnano_forge_mod_meta       *modules;
    const rxnano_forge_exp_global     *exp_globals;
    const rxnano_forge_proc_meta      *procs;
    const rxnano_forge_fn             *fns;
    const rxnano_forge_native_import  *native_imports;
    const rxnano_forge_helper_site    *helper_sites;
    const rxnano_forge_pc_map         *pc_maps;
    const unsigned char               *rxg8_data;
    size_t                             rxg8_size;
    const unsigned char               *rxnbin_data;
    size_t                             rxnbin_size;
    const rxnano_forge_interp_vtable  *interp_ops;
    int                              (*replay_static_rxpa)(struct rxnano_vm *vm);
} rxnano_forge_pkg;

/* Standalone executable launcher */
int rxnano_forge_entry_main(int argc, char **argv, const rxnano_forge_pkg *pkg);

/* Runtime callbacks shared by C90 and LLVM Nano-Forge codegen */
void   *rxnano_forge_cb_acquire_warm_frame(void *rt, rxn_u32 proc_id, rxn_u32 depth);
void    rxnano_forge_cb_release_warm_frame_slow(void *rt, void *wf);
rxn_i32 rxnano_forge_cb_poll(void *rt, rxn_u32 proc_id, rxn_u32 pc);
rxn_i32 rxnano_forge_cb_exec_helper(void *rt, rxn_u32 proc_id, rxn_u32 site_or_pc,
                                    rxn_u32 packed_opcode, void *v0, void *v1,
                                    void *v2, void *v3, rxn_i64 imm);
void    rxnano_forge_cb_store_boxed_return(void *rt, void *ret_cell, void *src_cell, void *wf_or_null);
void    rxnano_forge_cb_store_scalar_return(void *rt, void *ret_cell, rxn_i64 val);
void    rxnano_forge_cb_store_float_return(void *rt, void *ret_cell, double val);
rxn_i32 rxnano_forge_cb_seq_const_slow(const void *val_cell, const char *str, rxn_u32 len);
rxn_i32 rxnano_forge_cb_req_const_slow(void *rt, const void *val_cell, const char *str,
                                       rxn_u32 len, rxn_i32 non_num);
rxn_u64 rxnano_forge_cb_call_cold(void *rt, rxn_u32 caller_proc_id, rxn_u32 return_pc,
                                  rxn_u32 callee_id, void *ret_cell, rxn_u64 argc,
                                  void *a0, void *a1, void *a2, void *a3);
rxn_i32 rxnano_forge_cb_call_native(void *rt, rxn_u32 caller_id, rxn_u32 pc, rxn_u32 next_pc,
                                    rxn_u32 local_proc, void *result, rxn_u32 argc,
                                    void *argv, rxn_u32 clear_result);
void   *rxnano_forge_cb_deopt_leaf(void *rt, rxn_u32 proc_id, rxn_u32 pc, rxn_u32 argc,
                                   void *wf_or_null, rxn_u64 num_lo, rxn_u32 num_hi);
void   *rxnano_forge_cb_deopt_caller(void *rt, rxn_u32 proc_id, rxn_u32 return_pc,
                                     rxn_u32 caller_arg_base, rxn_u32 argc,
                                     void *wf_or_null, rxn_u64 num_lo, rxn_u32 num_hi);
void    rxnano_forge_cb_deopt_bind_return(void *rt, void *caller_frame, rxn_u32 ret_reg_idx);
void    rxnano_forge_cb_mat_store_slot(void *rt, void *deopt_frame, rxn_u32 reg_idx,
                                       void *src_ptr, rxn_i64 unboxed_i, double unboxed_f,
                                       rxn_u32 mode);
rxn_u64 rxnano_forge_cb_panic_signal(void *rt, rxn_u32 proc_id, rxn_u32 pc, rxn_i32 sig_code);

void    rxnano_forge_cb_null_reg(void *rt, void *val_cell);
void    rxnano_forge_cb_load_rodata_str(void *rt, void *val_cell, const char *bytes,
                                        rxn_u32 byte_len, rxn_u32 char_len);
void    rxnano_forge_cb_scopy_reg(void *rt, void *dst_cell, void *src_cell);
void    rxnano_forge_cb_copy_reg(void *rt, rxn_u32 proc_id, void *dst_cell, void *src_cell);

rxn_i64 rxnano_forge_cb_get_int_slow(const void *val_cell);
void    rxnano_forge_cb_set_int_slow(void *rt, void *val_cell, rxn_i64 val, rxn_i32 whole);
double  rxnano_forge_cb_get_float_slow(const void *val_cell);
void    rxnano_forge_cb_set_float_slow(void *rt, void *val_cell, double val, rxn_i32 whole);

void   *rxnano_forge_cb_select_attr_slow(void *root_cell, rxn_i64 one_based);
rxn_i64 rxnano_forge_cb_get_attrs_slow(const void *val_cell);
void   *rxnano_forge_cb_minlink_grow(void *rt, void *root_cell, rxn_i64 one_based);
void   *rxnano_forge_cb_linkref_check(void *ref_cell);
rxn_i64 rxnano_forge_cb_refvalid(const void *ref_cell);
rxn_i64 rxnano_forge_cb_refsame(const void *lhs_cell, const void *rhs_cell);
void    rxnano_forge_cb_settp(void *rt, rxn_u32 proc_id, void *val_cell, rxn_u32 mask);

rxn_i32 rxnano_forge_cb_strlen(void *rt, const void *val_cell, rxn_i64 *out_chars);
rxn_i64 rxnano_forge_cb_blen(const void *val_cell);
rxn_i32 rxnano_forge_cb_bget(const void *val_cell, rxn_i64 off, rxn_u32 width,
                             rxn_u32 is_signed, rxn_i64 *out_val);
rxn_i32 rxnano_forge_cb_bget_const(const char *bp, rxn_u32 blen, rxn_i64 off,
                                   rxn_u32 width, rxn_u32 is_signed, rxn_i64 *out_val);
rxn_i32 rxnano_forge_cb_bset(void *rt, void *val_cell, rxn_i64 off, rxn_i64 val,
                             rxn_u32 width, rxn_u32 is_signed);
rxn_i32 rxnano_forge_cb_bgetf(const void *val_cell, rxn_i64 off, rxn_u32 width, double *out_val);
rxn_i32 rxnano_forge_cb_bgetf_const(const char *bp, rxn_u32 blen, rxn_i64 off,
                                    rxn_u32 width, double *out_val);
rxn_i32 rxnano_forge_cb_bsetf(void *rt, void *val_cell, rxn_i64 off, double val, rxn_u32 width);

double  rxnano_forge_cb_fmath(rxn_u32 math_op, double x, double y);
void    rxnano_forge_cb_dcopy_reg(void *rt, void *dst_cell, void *src_cell);
rxn_i32 rxnano_forge_cb_dec_unary(void *rt, rxn_u32 opcode, void *v0, const char *lit);
rxn_i32 rxnano_forge_cb_dec_rrr(void *rt, rxn_u32 proc_id, rxn_u32 pc, rxn_u32 packed_opcode,
                                void *v0, void *v1, void *v2);
rxn_i32 rxnano_forge_cb_dec_lit(void *rt, rxn_u32 proc_id, rxn_u32 pc, rxn_u32 packed_opcode,
                                void *v0, void *v1, const char *lit);

/* Checked 64-bit integer ALU helpers (strict C90, zero undefined signed overflow) */
rxn_i32 rxnano_forge_iadd_chk(rxn_i64 a, rxn_i64 b, rxn_i64 *out);
rxn_i32 rxnano_forge_isub_chk(rxn_i64 a, rxn_i64 b, rxn_i64 *out);
rxn_i32 rxnano_forge_imul_chk(rxn_i64 a, rxn_i64 b, rxn_i64 *out);

#ifdef __cplusplus
}
#endif

#endif /* CREXX_RXNANO_FORGE_RT_H */
