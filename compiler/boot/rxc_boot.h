/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/*
 * rxc_boot.h - Zero-lemon / zero-re2c ISO C99 Stage-0 Level B seed compiler.
 */
#ifndef CREXX_RXC_BOOT_H
#define CREXX_RXC_BOOT_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "platform.h"
#include "rxbin.h"
#include "rxcontract.h"
#include "rxdefs.h"

/* UTF-8 section sign U+00A7 (0xC2 0xA7) used for factory/match/qualified RXAS labels */
#define RXC_SEC "\xc2\xa7"

/* --- Bump Arena --- */
typedef struct RxcArenaChunk {
    struct RxcArenaChunk *next;
    size_t used;
    size_t cap;
    unsigned char data[1];
} RxcArenaChunk;

typedef struct RxcArena {
    RxcArenaChunk *head;
} RxcArena;

void rxc_arena_init(RxcArena *a);
void rxc_arena_free(RxcArena *a);
void *rxc_arena_alloc(RxcArena *a, size_t size);
char *rxc_arena_strndup(RxcArena *a, const char *s, size_t n);
char *rxc_arena_strdup(RxcArena *a, const char *s);
char *rxc_arena_lower_strndup(RxcArena *a, const char *s, size_t n);
char *rxc_arena_printf(RxcArena *a, const char *fmt, ...);

/* --- Dynamic Byte/Text Buffer --- */
typedef struct RxcBuf {
    char *data;
    size_t len;
    size_t cap;
} RxcBuf;

void rxc_buf_init(RxcBuf *b);
void rxc_buf_free(RxcBuf *b);
void rxc_buf_clear(RxcBuf *b);
void rxc_buf_append_mem(RxcBuf *b, const void *src, size_t n);
void rxc_buf_append_str(RxcBuf *b, const char *s);
void rxc_buf_append_ch(RxcBuf *b, char c);
void rxc_buf_printf(RxcBuf *b, const char *fmt, ...);

/* --- Open-Addressed FNV-1a String -> Int Map (0 means absent) --- */
typedef struct RxcMap {
    size_t cap;
    size_t count;
    size_t *slots;      /* 1-based entry index, 0 = empty */
    const char **keys;  /* 1-based [1..count] */
    uint32_t *hashes;   /* 1-based [1..count] */
    int *values;        /* 1-based [1..count] */
    RxcArena *arena;    /* optional arena for key copies */
} RxcMap;

void rxc_map_init(RxcMap *m, RxcArena *arena);
void rxc_map_free(RxcMap *m);
void rxc_map_reset(RxcMap *m);
int rxc_map_get(const RxcMap *m, const char *key);
void rxc_map_put(RxcMap *m, const char *key, int value);

/* --- ASCII & UTF-8 Helpers --- */
static inline unsigned char rxc_ascii_lower(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? (unsigned char)(c + ('a' - 'A')) : c;
}
static inline unsigned char rxc_ascii_upper(unsigned char c) {
    return (c >= 'a' && c <= 'z') ? (unsigned char)(c - ('a' - 'A')) : c;
}
static inline int rxc_is_digit(unsigned char c) {
    return c >= '0' && c <= '9';
}
static inline int rxc_is_hex(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
static inline int rxc_is_id_start(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           c == '_' || c == '!' || c == '#' || c == '$' || c == '@' || c >= 0x80u;
}
static inline int rxc_is_id_cont(unsigned char c) {
    return rxc_is_id_start(c) || rxc_is_digit(c) || c == '?';
}

int rxc_stricmp(const char *a, const char *b);
int rxc_strnicmp(const char *a, const char *b, size_t n);
int rxc_utf8_valid(const unsigned char *buf, size_t len, size_t *bad_offset);
void rxc_append_rxas_quoted(RxcBuf *out, const unsigned char *bytes, size_t len);
char *rxc_quote_arena(RxcArena *a, const char *text);
char *rxc_replace_colons(RxcArena *a, const char *lower_text);
int rxc_valid_wire_name(const char *name);
const OpInfo *rxc_find_opcode(const char *mnemonic, const OperandType *ops, size_t nops);
int rxc_signal_code(const char *upper_name);
const char *rxc_signal_name(int code);
const char *rxc_signal_off_op(const char *upper_name);

/* --- Lexical & Clause Structures (1-based indexing matching llbfront) --- */
typedef enum RxcTokKind {
    RXC_TK_NONE = 0,
    RXC_TK_ID = 1,
    RXC_TK_NUMBER = 2,
    RXC_TK_STRING = 3,
    RXC_TK_SEP = 4,
    RXC_TK_TYPE = 5,
    RXC_TK_PRESENCE = 6,
    RXC_TK_OP = 7
} RxcTokKind;

typedef enum RxcClauseKind {
    RXC_CL_OPTIONS = 1,
    RXC_CL_NAMESPACE,
    RXC_CL_IMPORT,
    RXC_CL_CLASS,
    RXC_CL_INTERFACE,
    RXC_CL_ROUTINE,
    RXC_CL_ARGUMENTS,
    RXC_CL_STATEMENT
} RxcClauseKind;

typedef enum RxcRole {
    RXC_ROLE_PROC = 1,
    RXC_ROLE_METHOD,
    RXC_ROLE_FACTORY,
    RXC_ROLE_MATCH,
    RXC_ROLE_INIT
} RxcRole;

typedef struct RxcToken {
    RxcTokKind kind;
    size_t first;       /* 0-based start byte offset */
    size_t last;        /* 0-based end byte offset (exclusive) */
    size_t paired;      /* 1-based matching '(' / ')' or '[' / ']', else 0 */
    size_t end_clause;  /* 1-based token index of clause's trailing SEP */
    const char *raw;    /* exact source spelling (NUL-terminated in arena) */
    const char *text;   /* lowercase normalized (:: -> ..) or raw for string */
} RxcToken;

typedef struct RxcClause {
    RxcClauseKind kind;
    size_t first_tok;   /* 1-based token index */
    size_t next_hdr;    /* 1-based clause index of next class/interface/routine */
    const char *scope_owner; /* canonical class type e.g. ".ns..cls" or "" */
} RxcClause;

typedef struct RxcClass {
    const char *owner;  /* canonical type spelling e.g. ".ns..cls" or ".cls" */
    int is_iface;
    int is_local;
    int max_slot;
} RxcClass;

typedef enum RxcAttrView {
    RXC_VIEW_NONE = 0,
    RXC_VIEW_VALUE,     /* register.N.{int,float,string,decimal,binary,object} */
    RXC_VIEW_FLAGS      /* register.N.flags.{vm,compiler,language,library,user,public,readable} */
} RxcAttrView;

typedef struct RxcAttr {
    const char *owner;
    const char *name;
    const char *type;
    int slot;           /* 1-based stored slot, or 0 for register.0.<view> */
    RxcAttrView view_kind;
    const char *view_transport; /* "icopy", "fcopy", "scopy", "dcopy", "bcopy", "copy" */
    uint32_t flag_mask;
    int flag_writable;
} RxcAttr;

typedef struct RxcImpl {
    const char *owner;
    const char *contract;
    size_t decl_tok;
} RxcImpl;

typedef struct RxcCand {
    const char *candidate_class;
    int next_edge;      /* 1-based next edge, 0 = end */
} RxcCand;

typedef struct RxcParam {
    const char *name;
    const char *type;
    int is_optional;
    int is_exposed;
    int is_vararg;
    size_t def_start;   /* 1-based token start of default expr, 0 if none */
    size_t def_end;     /* 1-based token stop (exclusive) of default expr */
} RxcParam;

typedef struct RxcProc {
    const char *name;
    RxcRole role;
    const char *owner;
    const char *symbol;     /* RXAS label without () */
    const char *identity;   /* Metadata FQN e.g. ns.func or ns.cls.member */
    const char *exported;   /* Exported FQN or "" */
    const char *result;     /* Canonical semantic return type */
    const char *wire_result;/* Wire return type */
    const char *wire_args;  /* Wire formal signature string */
    const char *native_prov;/* Native provider ID or "" */
    int prov_required;
    int is_abstract;
    int is_external;
    size_t param_base;      /* 0-based offset into unit->params (1-based array) */
    size_t argc;            /* Fixed formal count (excludes implicit receiver & ...) */
    int is_vararg;
    size_t body_tok;        /* 1-based first body token */
    size_t stop_tok;        /* 1-based stop body token (exclusive) */
    int next_iface_member;  /* 1-based linked list of interface members */
    int next_overload;      /* 1-based linked list of colliding external callables */
} RxcProc;

typedef struct RxcGlobal {
    const char *fq_name;    /* ns.var */
    const char *type;       /* canonical type */
    const char *wire_type;  /* declared wire type */
} RxcGlobal;

typedef struct RxcImportRow {
    int kind;               /* RXBIN const_pool_type: 7, 8, 11, 12, 13, 14, 15, 19 */
    const char *ns;         /* lowercase namespace */
    const char *name;
    const char *second;
    const char *third;
    const char *fourth;
    const char *fifth;
    int slot;
} RxcImportRow;

typedef struct RxcImportTable {
    RxcArena *arena;
    RxcMap index;
    const char **wanted_ns; /* 1-based */
    size_t nwanted;
    size_t cap_wanted;
    size_t pending;
    RxcImportRow *rows;     /* 1-based */
    size_t nrows;
    size_t cap_rows;
    int import_rxas;
    const char *primary_file;
    const char *primary_dir;
    const char *source_roots;
    char *error;
} RxcImportTable;

typedef struct RxcConfig {
    const char *source_path;
    const char *display_name;
    const char *output_spec;
    const char *location;
    const char *import_roots;
    const char *source_roots;
    int import_rxas;
    int no_exe_import;
    int parse_only;
    int debug_mode;
} RxcConfig;

typedef struct RxcUnit {
    RxcArena arena;
    RxcMap index;

    const unsigned char *source;
    size_t length;
    const char *filename;
    const char *source_path;
    const char *source_dir;
    const char *import_roots;
    const char *source_roots;
    int import_rxas;
    int header_only;

    const char *ns;         /* explicit namespace or "" */
    const char *module;     /* explicit namespace or sanitized filename stem */
    int numeric_classic;
    int floats_decimal;
    int float_mode;         /* 0 = default, 1 = floats_decimal, 2 = floats_binary */
    size_t script_clause;   /* 1-based clause index of implicit main, else 0 */
    size_t script_proc;     /* 1-based proc index of implicit main, else 0 */

    /* 1-based dynamic arrays */
    RxcToken *tokens;
    size_t ntokens;
    size_t cap_tokens;

    RxcClause *clauses;
    size_t nclauses;
    size_t cap_clauses;

    size_t *headers;
    size_t nheaders;
    size_t cap_headers;

    const char **publics;
    size_t npublics;
    size_t cap_publics;

    RxcClass *classes;
    size_t nclasses;
    size_t cap_classes;

    RxcAttr *attrs;
    size_t nattrs;
    size_t cap_attrs;

    RxcImpl *impls;
    size_t nimpls;
    size_t cap_impls;

    RxcCand *cands;
    size_t ncands;
    size_t cap_cands;

    RxcProc *procs;
    size_t nprocs;
    size_t cap_procs;
    size_t nbodies;

    RxcParam *params;
    size_t nparams;
    size_t cap_params;

    RxcGlobal *globals;
    size_t nglobals;
    size_t cap_globals;

    int shared_constants;

    RxcBuf meta_buf;
    RxcBuf reg_meta_buf;
    RxcBuf out_buf;
    RxcBuf warn_buf;
    size_t nwarnings;

    /* First located error */
    char *error;
    size_t error_offset;
} RxcUnit;

void rxc_unit_init(RxcUnit *u, const unsigned char *source, size_t length,
                   const char *filename, const char *source_path,
                   const char *source_dir);
void rxc_unit_free(RxcUnit *u);
void rxc_unit_fail(RxcUnit *u, size_t tok_idx, const char *detail);
void rxc_unit_fail_offset(RxcUnit *u, size_t byte_offset, const char *code_and_msg);
void rxc_unit_warn_disjoint(RxcUnit *u, size_t use_tok, size_t prior_tok);
char *rxc_unit_format_diagnostic(RxcUnit *u);

/* Phases */
int rxc_boot_scan(RxcUnit *u);
void rxc_imports_init(RxcImportTable *imp, RxcArena *arena,
                      const char *primary_file, const char *primary_dir,
                      const char *source_roots, int import_rxas);
void rxc_imports_free(RxcImportTable *imp);
void rxc_imports_want(RxcImportTable *imp, const char *ns);
int rxc_imports_found(const RxcImportTable *imp, const char *ns);
void rxc_imports_read(RxcImportTable *imp, const char *roots);

int rxc_boot_bind(RxcUnit *u);
const char *rxc_unit_actualtype(RxcUnit *u, const char *name, const char *provider);
const char *rxc_unit_classid(RxcUnit *u, const char *name);
const char *rxc_unit_classref(RxcUnit *u, const char *identity);
const char *rxc_unit_wiretype_of(RxcUnit *u, const char *t);
int rxc_unit_known_type(RxcUnit *u, const char *name);
int rxc_unit_is_iface(RxcUnit *u, const char *name);
int rxc_unit_implements(RxcUnit *u, const char *owner, const char *contract);
int rxc_unit_max_attrs(RxcUnit *u, const char *owner);
const RxcAttr *rxc_unit_find_attr(RxcUnit *u, const char *owner, const char *name);
int rxc_unit_global_id(RxcUnit *u, size_t proc_id, const char *name);
const char *rxc_unit_global_type(RxcUnit *u, size_t proc_id, const char *name);
void rxc_unit_register_global(RxcUnit *u, const char *name, const char *type,
                              const char *external_fqn, const char *declared_wire);
int rxc_unit_shared_constant(RxcUnit *u, const char *name);
int rxc_unit_lookup_proc(RxcUnit *u, const char *name, const char *owner);
size_t rxc_unit_resolve(RxcUnit *u, const char *name, const char *owner);
size_t rxc_unit_resolve_arity(RxcUnit *u, const char *name, const char *owner, int call_arity);
void rxc_unit_meta_line(RxcUnit *u, const char *line);
const char *rxc_role_name(RxcRole r);

int rxc_boot_emit_bodies(RxcUnit *u);
int rxc_boot_compile_file(const RxcConfig *cfg);

#endif /* CREXX_RXC_BOOT_H */
