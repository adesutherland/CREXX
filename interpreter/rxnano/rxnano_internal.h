/*
 * cREXX License (MIT)
 *
 * Internal structures & freestanding helpers for rxnano.
 * Written in the portable C89/C99 common subset with strict alignment safety.
 */

#ifndef CREXX_RXNANO_INTERNAL_H
#define CREXX_RXNANO_INTERNAL_H

#include <string.h>
#include "rxnano.h"
#include "../../binutils/include/rxdefs.h"
#include "../../binutils/include/rxflags.h"
#include "../../binutils/include/rxjtable.h"
#include "../rxsignal.h"

/* Endianness detection */
#if !defined(RXNANO_BIG_ENDIAN)
#if (defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && \
     __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__) || \
    defined(__s390__) || defined(__s390x__) || defined(__zarch__) || \
    defined(__MVS__) || defined(__CMS__) || defined(__mc68000__)
#define RXNANO_BIG_ENDIAN 1
#else
#define RXNANO_BIG_ENDIAN 0
#endif
#endif

/* Selectable decimal backend identifier (__CREXX_VM_DECIMAL) */
#if defined(RXNANO_DEC_BACKEND_FULL)
#define RXNANO_DECIMAL_NAME "nano_decnumber"
#elif defined(RXNANO_DEC_BACKEND_BCD370)
#define RXNANO_DECIMAL_NAME "nano_bcd370"
#else
#ifndef RXNANO_DEC_BACKEND_NANO
#define RXNANO_DEC_BACKEND_NANO 1
#endif
#define RXNANO_DECIMAL_NAME "nano_dec"
#endif

/* VM-private flag bits inside RXFLAG_VM_PRIVATE_MASK (0x000000FF) */
#define NANO_PRIV_ASCII   UINT32_C(0x00000004)
#define NANO_PRIV_HAS_REF UINT32_C(0x00000008)

/* Numeric context constants matching RXAS 1.0 */
#define NANO_NUM_FORM_SCI    1u
#define NANO_NUM_FORM_ENG    2u
#define NANO_NUM_CASE_LOWER  1u
#define NANO_NUM_CASE_UPPER  2u
#define NANO_NUM_STD_COMMON  1u
#define NANO_NUM_STD_CLASSIC 2u

/* Signal action policies */
#define NANO_SIG_POL_DEFAULT 0u
#define NANO_SIG_POL_IGNORE  1u
#define NANO_SIG_POL_HALT    2u
#define NANO_SIG_POL_SHALT   3u
#define NANO_SIG_POL_BR      4u
#define NANO_SIG_POL_CATCH   5u
#define NANO_SIG_POL_CALL    6u
#define NANO_SIG_POL_CALLBR  7u
#define NANO_SIG_POL_TRAP    8u

#if defined(_MSC_VER)
#define NANO_INLINE static __inline
#elif defined(__GNUC__) || defined(__clang__) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
#define NANO_INLINE static inline
#else
#define NANO_INLINE static
#endif

#ifdef RXNANO_XIP_ONLY
#define NANO_DIAG_STR(s) ""
#else
#define NANO_DIAG_STR(s) (s)
#endif

NANO_INLINE int nano_is_space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

/* Unaligned-safe byte-wise little-endian readers/writers */
NANO_INLINE uint16_t nano_read_le16(const unsigned char *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8u));
}

NANO_INLINE uint32_t nano_read_le32(const unsigned char *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8u) |
           ((uint32_t)p[2] << 16u) |
           ((uint32_t)p[3] << 24u);
}

NANO_INLINE uint64_t nano_read_le64(const unsigned char *p) {
    return (uint64_t)nano_read_le32(p) |
           ((uint64_t)nano_read_le32(p + 4u) << 32u);
}

NANO_INLINE void nano_write_le16(unsigned char *p, uint16_t v) {
    p[0] = (unsigned char)(v & 0xffu);
    p[1] = (unsigned char)((v >> 8u) & 0xffu);
}

NANO_INLINE void nano_write_le32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v & 0xffu);
    p[1] = (unsigned char)((v >> 8u) & 0xffu);
    p[2] = (unsigned char)((v >> 16u) & 0xffu);
    p[3] = (unsigned char)((v >> 24u) & 0xffu);
}

NANO_INLINE void nano_write_le64(unsigned char *p, uint64_t v) {
    nano_write_le32(p, (uint32_t)(v & UINT32_C(0xffffffff)));
    nano_write_le32(p + 4u, (uint32_t)(v >> 32u));
}

NANO_INLINE uint16_t nano_bswap16(uint16_t v) {
    return (uint16_t)((v >> 8u) | (v << 8u));
}

NANO_INLINE uint32_t nano_bswap32(uint32_t v) {
    return ((v & UINT32_C(0x000000ff)) << 24u) |
           ((v & UINT32_C(0x0000ff00)) << 8u)  |
           ((v & UINT32_C(0x00ff0000)) >> 8u)  |
           ((v & UINT32_C(0xff000000)) >> 24u);
}

/* Strict-alignment-safe halfword immediate decoders (host halfword order) */
NANO_INLINE int32_t nano_fetch_i32(const uint16_t **pc_ref) {
    const uint16_t *p = *pc_ref;
    uint32_t u;
    *pc_ref = p + 2;
#if RXNANO_BIG_ENDIAN
    u = ((uint32_t)p[0] << 16u) | (uint32_t)p[1];
#else
    u = (uint32_t)p[0] | ((uint32_t)p[1] << 16u);
#endif
    return (int32_t)u;
}

NANO_INLINE uint64_t nano_fetch_u64(const uint16_t **pc_ref) {
    const uint16_t *p = *pc_ref;
    uint32_t hi, lo;
    *pc_ref = p + 4;
#if RXNANO_BIG_ENDIAN
    hi = ((uint32_t)p[0] << 16u) | (uint32_t)p[1];
    lo = ((uint32_t)p[2] << 16u) | (uint32_t)p[3];
#else
    lo = (uint32_t)p[0] | ((uint32_t)p[1] << 16u);
    hi = (uint32_t)p[2] | ((uint32_t)p[3] << 16u);
#endif
    return ((uint64_t)hi << 32u) | (uint64_t)lo;
}

NANO_INLINE double nano_fetch_f64(const uint16_t **pc_ref) {
    uint64_t bits = nano_fetch_u64(pc_ref);
    double d;
    memcpy(&d, &bits, sizeof(d));
    return d;
}

/* Heap value payload structures (always 8-byte aligned on nano_heap).
 * Pure-ASCII nano_str allocations keep an exact 8-byte header (0 B cursor cost).
 * Non-ASCII nano_str allocations set NANO_STR_HAS_UTF8_TAIL in cap and place a
 * 4-byte-aligned 12-byte nano_utf8_cursor after data[cap_bytes + 1], keeping
 * byte_len (+0) and data (+8) offsets invariant across ASCII and UTF-8. */
#define NANO_STR_HAS_UTF8_TAIL UINT32_C(0x80000000)
#define NANO_STR_CAP_MASK      UINT32_C(0x7FFFFFFF)
#define NANO_UTF8_UNCACHED     UINT32_C(0xFFFFFFFF)

typedef struct nano_utf8_cursor {
    uint32_t char_len; /* NANO_UTF8_UNCACHED until validated */
    uint32_t cur_char; /* Cached 0-based rune index */
    uint32_t cur_byte; /* Cached 0-based byte offset */
} nano_utf8_cursor;

#define NANO_UTF8_MRU_SLOTS 4u
typedef struct nano_utf8_mru_slot {
    const char *ptr;
    uint32_t    byte_len;
    uint32_t    char_len;
    uint32_t    cur_char;
    uint32_t    cur_byte;
} nano_utf8_mru_slot;

typedef struct nano_str {
    uint32_t byte_len;
    uint32_t cap;     /* bit 31 = NANO_STR_HAS_UTF8_TAIL, bits 0..30 = capacity */
    char     data[1]; /* flexible: cap_bytes + 1 bytes (+ aligned nano_utf8_cursor if non-ASCII) */
} nano_str;

typedef struct nano_bin {
    uint32_t                       byte_len;
    uint32_t                       cap;
    const rxvm_native_payload_ops *ops;
    uint32_t                       payload_flags;
    uint32_t                       reserved;
    unsigned char                  data[1];
} nano_bin;

#define NANO_OBJ_INLINE_ATTRS 4u
#define NANO_OBJ_MAX_CHUNKS   24u

/* Pointer-stable chunked attribute storage so ATTRLINK & REFMAKE pointers
 * never move when SETATTRS / MINATTRS / ATTRINS / ATTRDEL grow an object. */
typedef struct nano_obj {
    int64_t     int_slot;       /* Coexisting integer slot (e.g. RXFLAG_HEAP_HANDLE) */
    uint16_t    graph_mod_idx;  /* Module owning RXG8 type definition (UINT16_MAX = custom/none) */
    uint16_t    num_chunks;
    uint32_t    type_id;        /* RXG8 type ID (UINT32_MAX = none / custom_type_name) */
    const char *custom_type;    /* Optional NUL-terminated canonical type name from RXPA SETOBJECTTYPE */
    uint32_t    num_attrs;
    uint32_t    max_attrs;
    nano_value **attrs;         /* Pointer directory (points into inline_vals or chunks[k]) */
    nano_value  *inline_ptrs[NANO_OBJ_INLINE_ATTRS];
    nano_value   inline_vals[NANO_OBJ_INLINE_ATTRS];
    nano_value  *chunks[NANO_OBJ_MAX_CHUNKS];
    uint32_t     chunk_caps[NANO_OBJ_MAX_CHUNKS];
} nano_obj;

/* Base-10^4 arbitrary-precision decimal sidecar (> 18 digits or wide exponent) */
typedef struct nano_dec {
    int32_t  exp;         /* Base-10 exponent of least-significant digit */
    uint16_t digits;      /* Significant base-10 digit count */
    uint16_t num_limbs;   /* Number of base-10000 limbs (little-endian: limbs[0] = LSDs) */
    uint8_t  neg;         /* 1 if negative, 0 if non-negative */
    uint8_t  special;     /* 0 = finite, 1 = NaN, 2 = Inf */
    uint16_t limbs[1];    /* Flexible array of uint16_t (0..9999 each) */
} nano_dec;

enum nano_ref_owner_kind {
    NANO_REF_NONE   = 0,
    NANO_REF_LOCAL  = 1,
    NANO_REF_ARG    = 2,
    NANO_REF_GLOBAL = 3,
    NANO_REF_ATTR   = 4
};

typedef struct nano_ref_cell {
    nano_value           *target;
    void                 *owner;
    struct nano_ref_cell *next_active;
    uint32_t              refcount;
    uint8_t               owner_kind;
    uint8_t               valid;
    uint16_t              reserved;
} nano_ref_cell;

/* Rare multi-facet sidecar used only when a component-only write adds a second
 * simultaneous facet to an already-populated register (e.g. ITOS_REG r1). */
#define NANO_FACET_INT   0x01u
#define NANO_FACET_FLOAT 0x02u
#define NANO_FACET_DEC   0x04u
#define NANO_FACET_STR   0x08u
#define NANO_FACET_BIN   0x10u
#define NANO_FACET_OBJ   0x20u
#define NANO_FACET_REF   0x40u

typedef struct nano_composite {
    uint8_t        facets;
    uint8_t        dec_is_heap;
    uint8_t        dec_meta;
    uint8_t        str_is_cstr;
    int16_t        dec_exp_i16;
    uint16_t       reserved;
    int64_t        i64;
    double         f64;
    uint64_t       dec_u64;
    nano_dec      *dec_heap;
    const char    *cstr_ptr;
    uint32_t       cstr_len;
    uint32_t       pad32;
    nano_str      *str;
    nano_bin      *bin;
    nano_obj      *obj;
    nano_ref_cell *ref;
} nano_composite;

/* Compact associative stem (STEMINIT..STEMVALUEAT) */
typedef struct nano_stem_entry {
    uint32_t hash;
    uint32_t next; /* 1-based index, 0 = end */
    uint64_t gen;
    nano_str *key;
    nano_value val;
} nano_stem_entry;

#define NANO_STEM_BUCKETS 64u
typedef struct nano_stem {
    uint64_t         gen;
    uint32_t         count;
    uint32_t         cap;
    nano_value       def_val;
    uint32_t         buckets[NANO_STEM_BUCKETS];
    nano_stem_entry *entries;
} nano_stem;

/* Numeric context (8 bytes packed) */
typedef struct nano_num_ctx {
    int32_t  digits;
    int16_t  fuzz;
    uint8_t  form;
    uint8_t  casetype;
    uint8_t  standard;
    uint8_t  pad[3];
} nano_num_ctx;

/* Sparse signal handler entry */
typedef struct nano_sig_entry {
    uint8_t  policy;      /* NANO_SIG_POL_* */
    uint8_t  sig_code;    /* 1..31 */
    uint16_t catch_reg;   /* For SIGCATCH / SIGCATCHM */
    uint32_t target_pc;   /* Branch halfword target for SIGBR / SIGCATCH / SIGCALLBR */
    uint32_t proc_handle; /* Global 1-based procedure handle for SIGCALL / SIGCALLBR / SIGTRAP */
} nano_sig_entry;

typedef struct nano_sig_node {
    nano_sig_entry        entry;
    struct nano_sig_node *next;
} nano_sig_node;

typedef struct nano_sig_push_node {
    nano_sig_entry             saved;
    uint8_t                    had_override;
    uint8_t                    sig_code;
    uint16_t                   pad;
    struct nano_sig_push_node *next;
} nano_sig_push_node;

/* Immutable module / XIP descriptors (fixed-width 32-bit fields for .rxnbin XIP) */
#define NANO_STR_ASCII_FLAG UINT32_C(0x80000000)
#define NANO_STR_LEN_MASK   UINT32_C(0x7FFFFFFF)

typedef struct rxnano_str_desc {
    uint32_t byte_off;
    uint32_t len_and_flags; /* bit 31 = NANO_STR_ASCII_FLAG, bits 0..30 = byte_len */
} rxnano_str_desc;

#define NANO_PROC_FLG_IMPORTED 0x0001u
#define NANO_PROC_FLG_EXPOSED  0x0002u

typedef struct rxnano_proc_desc {
    uint32_t code_hw_off;   /* Entry index in mod->code[] (UINT32_MAX if imported) */
    uint32_t name_off;      /* Offset in mod->ro_blob */
    uint32_t expose_off;    /* Offset in mod->ro_blob (UINT32_MAX if not exposed) */
    int32_t  num_locals;    /* -1 if imported */
    uint16_t flags;
    uint16_t pad;
} rxnano_proc_desc;

typedef struct rxnano_expose_reg_desc {
    uint32_t index_off;     /* Exported symbol offset in mod->ro_blob */
    uint32_t global_reg;    /* 0-based global slot in mod->globals[] */
} rxnano_expose_reg_desc;

typedef struct rxnano_line_desc {
    uint16_t hw_pc;
    uint16_t line;
} rxnano_line_desc;

/* Pre-packed .rxnbin file header (80 bytes, 8-byte aligned) */
typedef struct rxnano_rxnbin_hdr {
    char     magic[4];         /* "RXNL" (LE) or "RXNB" (BE) */
    uint32_t version;          /* 1 */
    uint32_t total_bytes;
    uint32_t module_count;
    uint32_t rxg8_off;
    uint32_t rxg8_len;
    uint32_t mod_dir_off;
    uint32_t reserved;
} rxnano_rxnbin_hdr;

/* Per-module directory entry in .rxnbin (80 bytes = 20 x uint32_t, 8-byte aligned) */
typedef struct rxnano_rxnbin_mod_dir {
    uint32_t name_off;
    uint32_t ro_blob_off;
    uint32_t ro_blob_len;
    uint32_t code_off;
    uint32_t code_hw_len;
    uint32_t strs_off;
    uint32_t num_strs;
    uint32_t bins_off;
    uint32_t num_bins;
    uint32_t floats_off;
    uint32_t num_floats;
    uint32_t procs_off;
    uint32_t num_procs;
    uint32_t exp_regs_off;
    uint32_t num_exp_regs;
    uint32_t lines_off;
    uint32_t num_lines;
    uint32_t providers_off;
    uint32_t num_providers;
    uint32_t globals_and_init; /* low 16 = num_globals, high 16 = init_proc_idx (0xFFFF if none) */
} rxnano_rxnbin_mod_dir;

/* Runtime module view (works identically for RAM-transcoded .rxbin and XIP .rxnbin) */
typedef struct rxnano_module {
    const char                   *name;
    const uint16_t               *code;
    const rxnano_str_desc        *strs;
    const rxnano_str_desc        *bins;
    const double                 *floats;
    const rxnano_proc_desc       *procs;
    const rxnano_expose_reg_desc *exp_regs;
    const rxnano_line_desc       *lines;
    const unsigned char          *ro_blob;
    const unsigned char          *rxg8;
    uint32_t                      rxg8_len;
    uint32_t                      ro_blob_len;
    uint32_t                      code_hw_len;
    uint32_t                      num_strs;
    uint32_t                      num_bins;
    uint32_t                      num_floats;
    uint32_t                      num_procs;
    uint32_t                      num_exp_regs;
    uint16_t                      num_lines;
    uint16_t                      num_globals;
    uint16_t                      init_proc_idx;
    const uint16_t               *extra_init_procs;
    uint16_t                      num_extra_inits;
    uint8_t                       is_xip;
    uint8_t                       initialized;
    uint8_t                       initializing;

    /* Required RXPA provider names extracted from RXD8 META_PROVIDER */
    uint32_t                     *provider_name_offs;
    uint16_t                      num_providers;
    uint16_t                      mod_index;

    /* Mutable SRAM state */
    nano_value                   *globals;         /* num_globals slots (may alias shared exposed globals) */
    nano_value                  **global_ptrs;     /* indirection for cross-module exposed globals */
    uint32_t                     *resolved_procs;  /* num_procs -> global 1-based proc_handle (or native bit) */
    void                         *owned_block;     /* Single RAM allocation when is_xip == 0 */
} rxnano_module;

/* Procedure resolution handle encoding (32-bit pointer-width-neutral):
 *   0                      = unresolved
 *   bit 31 == 0 (1..0x7FFFFFFF): bytecode proc -> mod_idx = (h - 1) >> 16, proc_idx = (h - 1) & 0xFFFF
 *   bit 31 == 1 (0x80000000 | idx): native RXPA binding index idx (0-based)
 */
#define NANO_PROC_NATIVE_BIT UINT32_C(0x80000000)
#define NANO_MAKE_BC_HANDLE(mod_idx, proc_idx) \
    ((uint32_t)((((uint32_t)(mod_idx)) << 16u) | ((uint32_t)(proc_idx) & 0xFFFFu)) + 1u)
#define NANO_HANDLE_MOD(h)  (((uint32_t)((h) - 1u)) >> 16u)
#define NANO_HANDLE_PROC(h) (((uint32_t)((h) - 1u)) & 0xFFFFu)

/* Call frame allocated contiguously in active LIFO frame stack arena */
typedef struct nano_frame {
    struct nano_frame    *parent;
    rxnano_module        *mod;
    uint32_t              proc_idx;
    uint32_t              return_pc;     /* Halfword offset in parent->mod->code */
    uint32_t              current_pc;    /* Current instruction halfword offset */
    nano_value           *return_reg;    /* Destination register in caller, or NULL */
    nano_value          **caller_args;   /* Pointer to caller's argument pointer slice */
    uint16_t              num_locals;    /* L */
    uint16_t              num_globals;   /* G */
    uint16_t              argc;          /* Actual passed argument count */
    uint16_t              total_regs;    /* L + G + 1 + max_arg_slots */
    uint16_t              owned_count;   /* L + 1 + extra_owned_args */
    uint8_t               is_interrupt;  /* Non-zero signal code if interrupt/trap frame */
    uint8_t               c_pin_root;    /* 1 if entered across C callback boundary */
    size_t                arena_mark;    /* Byte offset in arena chunk before this frame */
    struct nano_fiber_chunk *arena_chunk;/* NULL = main arena, non-NULL = fiber chunk */
    nano_num_ctx          num_ctx;
    nano_sig_node        *sig_overrides;
    nano_sig_push_node   *sig_pushes;
    nano_value          **locals;        /* Points immediately past struct nano_frame */
    nano_value           *owned;         /* Points immediately past locals[total_regs] */
} nano_frame;

/* Chained stack arena chunk for cooperative rxfiber child/detached fibers */
#define NANO_FIBER_CHUNK_DEFAULT_BYTES 2048u
typedef struct nano_fiber_chunk {
    struct nano_fiber_chunk *prev;
    size_t                   used;
    size_t                   cap;
    unsigned char            data[1];
} nano_fiber_chunk;

enum nano_fiber_state {
    NANO_FIBER_RUNNABLE = 0,
    NANO_FIBER_RUNNING  = 1,
    NANO_FIBER_PARKED   = 2,
    NANO_FIBER_DONE     = 3
};

typedef struct nano_fiber {
    uint32_t           fiber_id;
    uint8_t            state;
    uint8_t            is_main;
    uint8_t            has_deadline;
    uint8_t            timed_out;
    int64_t            wake_tag;
    int64_t            deadline_us;
    nano_frame        *top_frame;
    uint32_t           resume_pc;
    nano_value        *status_reg;
    nano_fiber_chunk  *top_chunk;
    struct nano_fiber *next_queue;
    struct nano_fiber *next_all;
} nano_fiber;

/* Registered RXPA native plugin session & procedure bindings */
#ifndef RXNANO_NO_LEGACY_RXPA
typedef struct rxnano_plugin_session {
    char                        plugin_id[48];
    rxpa_plugin_manifest_v2     manifest;
    void                       *session_ptr;
    uint8_t                     has_v2;
} rxnano_plugin_session;
#endif

typedef struct rxnano_native_entry {
    char            *name;
    rxnano_native_fn direct_fn;
#ifndef RXNANO_NO_LEGACY_RXPA
    rxpa_libfunc     legacy_fn;
#endif
    int16_t          session_idx; /* -1 if stateless */
    uint16_t         pad;
    uint32_t         proc_caps;
} rxnano_native_entry;

/* Transient GETSTRING copy-out node freed at native call exit */
typedef struct rxnano_copyout_node {
    struct rxnano_copyout_node *next;
    char                        str[1];
} rxnano_copyout_node;

/* Heap allocator structures */
#define NANO_HEAP_CLASSES 6u

typedef struct nano_free_blk {
    uint32_t              total_bytes; /* Low bit 0 = free */
    uint32_t              magic;
    struct nano_free_blk *next;
} nano_free_blk;

typedef struct nano_ext_slab {
    struct nano_ext_slab *next;
    size_t                alloc_bytes;
    unsigned char        *base;
    size_t                frontier; /* Grows downward from alloc_bytes */
} nano_ext_slab;

/* Complete self-contained rxnano VM instance */
struct rxnano_vm {
    rxnano_host_ops       host;
    unsigned char        *arena_raw;
    size_t                arena_raw_bytes;
    unsigned char        *stack_base;
    size_t                stack_sp;       /* Main fiber frame stack offset from stack_base */
    size_t                stack_peak;
    size_t                heap_frontier;  /* Offset from stack_base growing downward */
    size_t                arena_usable;   /* Aligned usable bytes from stack_base */
    size_t                heap_live_bytes;
    size_t                heap_peak_bytes;
    nano_free_blk        *small_free[NANO_HEAP_CLASSES];
    nano_free_blk        *large_free;
    nano_ext_slab        *ext_slabs;

    /* Loaded modules */
    rxnano_module       **modules;
    uint16_t              num_modules;
    uint16_t              cap_modules;
    uint8_t               keep_lines;
    uint8_t               linked;

    /* Native RXPA bindings & SAY exit */
    rxnano_native_entry  *natives;
    uint32_t              num_natives;
    uint32_t              cap_natives;
#ifndef RXNANO_NO_LEGACY_RXPA
    rxnano_plugin_session *sessions;
    uint16_t              num_sessions;
    uint16_t              cap_sessions;
    int16_t               reg_session_idx;
    const rxpa_plugin_manifest_v2 *reg_manifest;
#endif
    say_exit_bytes_func   say_exit;
    rxnano_copyout_node  *copyout_head;

    /* Exposed cross-module symbol directory */
    struct {
        const char *sym;
        uint32_t    proc_handle;
    }                    *exp_procs;
    uint32_t              num_exp_procs;
    uint32_t              cap_exp_procs;

    struct {
        const char *sym;
        nano_value *slot;
    }                    *exp_globals;
    uint32_t              num_exp_globals;
    uint32_t              cap_exp_globals;

    /* Reference cell tracking & _rxcheckpoint state */
    nano_ref_cell        *active_refs;
    uint32_t              checkpoint_proc_handle;
    char                 *checkpoint_symbol;
    uint8_t               checkpoint_armed;
    uint8_t               checkpoint_running;
    uint8_t               heap_handles_used;
    uint8_t               bpon_enabled;
    uint32_t              bpon_proc_handle;

    /* Cooperative rxfiber scheduler (lazily initialized on first FIBERFORK) */
    nano_fiber            main_fiber;
    nano_fiber           *active_fiber;
    nano_fiber           *run_head;
    nano_fiber           *run_tail;
    nano_fiber           *park_head;
    nano_fiber           *all_fibers;
    uint32_t              next_fiber_id;

    /* Open VFS file handle table (1-based integer file descriptors for FOPEN..FCLOSE) */
    void                **open_files;
    uint16_t              cap_files;
    uint8_t               utf8_mru_hand;
    uint8_t               pad_mru;

    /* 4-slot MRU rune cursor cache for zero-copy PROT_READ / XIP NANO_KIND_CSTR literals */
    nano_utf8_mru_slot    utf8_mru[NANO_UTF8_MRU_SLOTS];

    /* Optional Nano-Forge AOT active-frame root & checkpoint hooks (0 B interpreter coupling) */
    void (*forge_scan_roots)(struct rxnano_vm *vm,
                             void (*visit)(const nano_value *v, void *ud),
                             void *ud);
    void (*forge_on_checkpoint)(void *forge_rt, int armed);
    void *forge_rt_ptr;

    /* Active execution & pending signal state */
    nano_frame           *current_frame;
    int                   pending_sig;
    char                  pending_sig_msg[160];
    nano_value            pending_sig_payload;
    uint8_t               has_sig_payload;
    uint32_t              pending_sig_mod;
    uint32_t              pending_sig_pc;
    int                   has_sig_origin;
    char                  last_error[192];
};

/* --- rxnano_mem.c --- */
void *nano_alloc(rxnano_vm *vm, size_t size);
void *nano_zalloc(rxnano_vm *vm, size_t size);
void *nano_realloc(rxnano_vm *vm, void *ptr, size_t old_size, size_t new_size);
void  nano_free(rxnano_vm *vm, void *ptr);
char *nano_strdup_len(rxnano_vm *vm, const char *s, size_t len);

nano_frame *nano_frame_push(rxnano_vm *vm, rxnano_module *mod, uint32_t proc_idx,
                            uint16_t argc, nano_value **caller_args,
                            nano_value *return_reg, uint32_t return_pc);
void        nano_frame_pop(rxnano_vm *vm, nano_frame *frame);
nano_value *nano_frame_base_slot(nano_frame *frame, uint16_t reg_idx);
nano_frame *nano_frame_detach_to_chunk(rxnano_vm *vm, nano_frame *frame,
                                       nano_fiber_chunk **out_chunk);

/* --- rxnano_value.c --- */
void nano_val_init(nano_value *v);
void nano_val_clear(rxnano_vm *vm, nano_value *v);
void nano_val_reset_whole(rxnano_vm *vm, nano_value *v);
int  nano_val_copy(rxnano_vm *vm, nano_value *dst, const nano_value *src);
void nano_val_move(rxnano_vm *vm, nano_value *dst, nano_value *src);

void nano_set_int(rxnano_vm *vm, nano_value *v, int64_t val);
int  nano_set_int_comp(rxnano_vm *vm, nano_value *v, int64_t val);
int64_t nano_get_int(const nano_value *v);

void nano_set_float(rxnano_vm *vm, nano_value *v, double val);
int  nano_set_float_comp(rxnano_vm *vm, nano_value *v, double val);
double nano_get_float(const nano_value *v);

void nano_set_cstr(rxnano_vm *vm, nano_value *v, const char *ptr, uint32_t len, int is_ascii);
int  nano_set_str(rxnano_vm *vm, nano_value *v, const char *ptr, size_t len);
int  nano_set_str_comp(rxnano_vm *vm, nano_value *v, const char *ptr, size_t len);
void nano_get_str_view(const nano_value *v, const char **out_ptr, size_t *out_len, int *out_ascii);

int  nano_set_bin(rxnano_vm *vm, nano_value *v, const void *ptr, size_t len);
nano_bin *nano_ensure_writable_bin(rxnano_vm *vm, nano_value *v, size_t min_cap);
void nano_get_bin_view(const nano_value *v, const unsigned char **out_ptr, size_t *out_len);

nano_obj *nano_ensure_obj(rxnano_vm *vm, nano_value *v);
nano_obj *nano_get_obj(const nano_value *v);
int  nano_obj_set_num_attrs(rxnano_vm *vm, nano_value *v, size_t count);
int  nano_obj_min_attrs(rxnano_vm *vm, nano_value *v, size_t min_count);
int  nano_obj_ins_attrs(rxnano_vm *vm, nano_value *v, size_t one_based_idx, size_t count);
int  nano_obj_del_attrs(rxnano_vm *vm, nano_value *v, size_t one_based_idx, size_t count);

int  nano_ref_make(rxnano_vm *vm, nano_frame *frame, nano_value *dst,
                   nano_value *target_storage, uint16_t reg_idx);
void nano_ref_expire_storage(rxnano_vm *vm, nano_value *storage);
void nano_ref_expire_owner(rxnano_vm *vm, void *owner, uint8_t owner_kind);
nano_ref_cell *nano_get_ref(const nano_value *v);

/* UTF-8 helpers (stateless + VM/header hybrid cursor-cached) */
int    nano_utf8_validate(const char *s, size_t byte_len, size_t *out_chars);
size_t nano_utf8_char_count(const nano_value *v);
size_t nano_utf8_char_to_byte(const char *s, size_t byte_len, int is_ascii, size_t char_idx);
int    nano_utf8_val_chars(rxnano_vm *vm, const nano_value *v, size_t *out_chars);
size_t nano_utf8_val_char_to_byte(rxnano_vm *vm, const nano_value *v, size_t char_idx);
size_t nano_utf8_val_byte_to_char(rxnano_vm *vm, const nano_value *v, size_t byte_off);
uint32_t nano_utf8_decode_at(const char *s, size_t byte_len, size_t *io_byte_pos);
size_t nano_utf8_encode_cp(uint32_t cp, char out[4]);

/* Native Stem helpers */
int nano_stem_init(rxnano_vm *vm, nano_value *v);
int nano_stem_reset(rxnano_vm *vm, nano_value *stem_v, const nano_value *def_v);
int nano_stem_get(rxnano_vm *vm, nano_value *dst, const nano_value *stem_v,
                  const char *k1, size_t l1, const char *k2, size_t l2, int seg);
int nano_stem_set(rxnano_vm *vm, nano_value *stem_v,
                  const char *k1, size_t l1, const char *k2, size_t l2, int seg,
                  const nano_value *src);
int64_t nano_stem_size(const nano_value *stem_v);
int nano_stem_key_at(rxnano_vm *vm, nano_value *dst, const nano_value *stem_v, int64_t idx1);
int nano_stem_val_at(rxnano_vm *vm, nano_value *dst, const nano_value *stem_v, int64_t idx1);

/* --- rxnano_decimal.c --- */
int  nano_dec_from_cstr_ex(rxnano_vm *vm, nano_value *dst, const char *s, size_t len,
                           const nano_num_ctx *ctx, int round_to_ctx, int keep_facets,
                           int *out_sig);
int  nano_dec_from_cstr(rxnano_vm *vm, nano_value *dst, const char *s, size_t len,
                        const nano_num_ctx *ctx, int round_to_ctx, int *out_sig);
int  nano_dec_from_int64_ex(rxnano_vm *vm, nano_value *dst, int64_t val,
                            const nano_num_ctx *ctx, int keep_facets);
int  nano_dec_from_int64(rxnano_vm *vm, nano_value *dst, int64_t val, const nano_num_ctx *ctx);
int  nano_dec_from_double_ex(rxnano_vm *vm, nano_value *dst, double val,
                             const nano_num_ctx *ctx, int keep_facets);
int  nano_dec_from_double(rxnano_vm *vm, nano_value *dst, double val, const nano_num_ctx *ctx);
int  nano_dec_to_str(rxnano_vm *vm, const nano_value *src, const nano_num_ctx *ctx,
                     char *stack_buf, size_t stack_cap, char **out_heap, size_t *out_len);
int  nano_dec_to_int64(rxnano_vm *vm, const nano_value *src, const nano_num_ctx *ctx,
                       int64_t *out_i64, int *out_sig);
int  nano_dec_to_double(rxnano_vm *vm, const nano_value *src, double *out_f64, int *out_sig);
int  nano_dec_copy_comp(rxnano_vm *vm, nano_value *dst, const nano_value *src);
int  nano_dec_add_sub(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                      const nano_value *b, int subtract, const nano_num_ctx *ctx, int *out_sig);
int  nano_dec_mul(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                  const nano_value *b, const nano_num_ctx *ctx, int *out_sig);
int  nano_dec_div(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                  const nano_value *b, int div_mode, const nano_num_ctx *ctx, int *out_sig);
int  nano_dec_pow(rxnano_vm *vm, nano_value *dst, const nano_value *a,
                  const nano_value *b, const nano_num_ctx *ctx, int *out_sig);
int  nano_dec_compare(rxnano_vm *vm, const nano_value *a, const nano_value *b,
                      const nano_num_ctx *ctx, int *out_cmp, int *out_sig);
int  nano_dec_extract(rxnano_vm *vm, nano_value *coef_dst, nano_value *exp_dst,
                      const nano_value *src, const nano_num_ctx *ctx, int *out_sig);
int  nano_rexx_loose_compare(rxnano_vm *vm, const nano_value *a, const nano_value *b,
                             const nano_num_ctx *ctx, int *out_cmp);
int  nano_dec_canonical_key(rxnano_vm *vm, const nano_value *src, const nano_num_ctx *ctx,
                            char *buf, size_t cap, size_t *out_len);

/* --- rxnano_parse.c --- */
int nano_parseplan_exec(rxnano_vm *vm, nano_value *res_vec, const nano_value *src_str,
                        const char *plan_bytes, size_t plan_len,
                        int *out_sig, const char **out_msg);
int nano_rxpa_register_parse_cursor(rxnano_vm *vm);

/* --- rxnano_load.c --- */
typedef void (*rxnano_pc_map_cb)(void *ud, uint16_t mod_idx,
                                 const uint32_t *word_to_hw, size_t inst_words);
int rxnano_load_rxbin_ex(rxnano_vm *vm, const unsigned char *data, size_t size,
                         rxnano_pc_map_cb pc_cb, void *pc_ud);
int rxnano_serialize_xip(rxnano_vm *vm, int big_endian,
                         unsigned char **out_buf, size_t *out_len);

/* --- rxnano_rxpa.c --- */
#ifndef RXNANO_NO_LEGACY_RXPA
const rxpa_initctx *nano_rxpa_get_initctx(void);
rxnano_vm *nano_rxpa_swap_active_vm(rxnano_vm *vm);
#endif
int  nano_set_object_type(rxnano_vm *vm, nano_value *v, const char *class_name);
void nano_rxpa_payload_copy(rxnano_vm *vm, const rxpa_native_payload_ops *ops,
                            nano_value *dst, const nano_value *src);
void nano_rxpa_payload_finalize(rxnano_vm *vm, const rxpa_native_payload_ops *ops,
                                nano_bin *b);
int  nano_rxpa_register_core_bindings(rxnano_vm *vm);
int  nano_rxpa_invoke(rxnano_vm *vm, uint32_t native_idx, int argc,
                      nano_value **argv, nano_value *ret, nano_value *sig);
void nano_rxpa_destroy_sessions(rxnano_vm *vm);
int  nano_rxg8_find_type_by_name(const unsigned char *rxg8, uint32_t rxg8_len,
                                 const char *canon_name, size_t name_len, uint32_t *out_id);
const char *nano_rxg8_type_name(const unsigned char *rxg8, uint32_t rxg8_len,
                                uint32_t type_id, uint32_t *out_len);
int  nano_rxg8_type_is_a(const unsigned char *rxg8, uint32_t rxg8_len,
                         uint32_t sub_type_id, uint32_t target_type_id);
int  nano_rxg8_resolve_method(const unsigned char *rxg8, uint32_t rxg8_len,
                              uint32_t class_type_id, uint32_t member_id,
                              const char **out_callable_sym, const char **out_member_desc);
uint32_t nano_rxg8_factory_provider_count(const unsigned char *rxg8, uint32_t rxg8_len,
                                          uint32_t factory_id, const char **out_fact_desc);
int  nano_rxg8_factory_get_provider(const unsigned char *rxg8, uint32_t rxg8_len,
                                    uint32_t factory_id, uint32_t match_ordinal,
                                    const char **out_factory_sym, const char **out_match_sym);

/* --- rxnano_exec.c --- */
void nano_set_error(rxnano_vm *vm, const char *msg);
int  nano_ensure_module_initialized(rxnano_vm *vm, rxnano_module *mod);
int  nano_exec_loop(rxnano_vm *vm, nano_frame *stop_below_frame, int *out_exit_rc);
int  nano_exec_call_sync(rxnano_vm *vm, uint32_t proc_handle, int argc,
                         nano_value **argv, nano_value *ret_val, int pin_c_boundary);

#endif /* CREXX_RXNANO_INTERNAL_H */
