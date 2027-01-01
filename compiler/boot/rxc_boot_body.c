/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 */

#include "rxc_boot.h"
#include <stdlib.h>
#include <string.h>

/* Value or storage Place produced by expression evaluation */
typedef struct RxcVal {
    int valid;          /* 0 on error / absent, 1 when valid */
    int is_place;       /* 1 = storage location, 0 = immutable evaluated value */
    int is_prop;        /* 1 = .get/.set property place on prop_owner */
    int prop_has_key;   /* 1 = key in key/prop_key_type, 0 = default property `s.` */
    const char *type;   /* canonical type e.g. ".int", ".string", ".ns..cls", ".void" */
    const char *reg;    /* "rN" or "aN" when direct register cell, else "" */
    const char *base;   /* "gN" or container "rN"/"aN" when indirect/global/prop, else "" */
    const char *key;    /* "1" or "rIdx" when indexed attribute/array/prop key, else "" */
    const char *prop_owner;    /* receiver class/interface type when is_prop */
    const char *prop_key_type; /* evaluated key value type when is_prop && prop_has_key */
    const RxcAttr *attr;/* non-NULL for explicit register view / flag attributes */
    int place_id;       /* >0 index into local_origins/uppers when local array variable */
} RxcVal;

typedef struct RxcLocalVar {
    const char *name;
    const char *type;
    const char *reg;
    long long origin;
    long long upper;
    int scope_id;
    int prev_in_scope;
    int prev_local_id;
    int prev_taken_tok;
    size_t decl_tok;
    int ref_taken;
    int is_taken_entry;
} RxcLocalVar;

typedef struct RxcLoopFrame {
    const char *label_name;
    const char *control_name;
    const char *control_reg;
    const char *control_base;
    int is_repetitive;
    int loop_scope;
    int repeat_lbl;
    int after_lbl;
    size_t deref_depth;
    size_t sig_depth;
} RxcLoopFrame;

typedef struct RxcYieldFrame {
    const char *slot_reg;
    const char *slot_type;
    int parent_scope;
    int merge_lbl;
    size_t deref_depth;
    size_t sig_depth;
} RxcYieldFrame;

typedef struct RxcBody {
    RxcUnit *u;
    size_t proc_id;
    RxcRole role;
    const char *owner;
    const char *result_type;
    size_t pos;
    size_t stop;
    size_t depth;

    int next_reg;
    int *next_lbl_ptr;
    int live;           /* 1 = fallthrough reachable, 0 = after unconditional jump/ret */
    size_t anchor_seq;
    size_t last_anchor_tok;

    /*Numeric prologue settings (0 = unset default 18,1,1; -1 = inherited)*/
    long long num_setting[6];

    RxcVal receiver;
    int has_receiver;

    /* Scoped local symbol table */
    RxcMap local_map;       /* name -> 1-based RxcLocalVar index (0 = not in scope) */
    RxcMap taken_map;       /* name -> 1-based taken token index (0 = not taken in scope) */
    RxcMap closed_map;      /* name -> 1-based decl_tok of expired local/taken binding */
    RxcMap formal_ord;      /* name -> 1-based ABI a<ord> */
    RxcMap formal_pres;     /* "ord" -> pre-captured boolean "rN" for optional expose */
    RxcMap named_const;     /* name -> 1-based const_vals index, or -1 */
    const char **const_vals;/* 1-based folded constant literal strings */
    size_t nconst_vals, cap_const_vals;
    RxcMap *bin_const_names;/* shared across unit: "tok_idx" -> "llbbin<tok>" */
    RxcMap *sigtrap_procs;  /* shared across unit: proc symbol -> 1-based proc id */
    const char *assign_lhs;
    size_t assign_lhs_tok;
    int in_do_header;
    int in_address;

    RxcLocalVar *locals;
    size_t nlocals, cap_locals;
    int next_scope;
    int active_scope;
    int scope_parent[520];
    int scope_head[520];

    /* Temporary link/attrlink borrows (retired at statement end or early exit) */
    const char *borrows[520];
    size_t nborrows;

    /* Lexical dereference links (unlinked on scope/loop/signal/return unwind) */
    const char *derefs[520];
    size_t nderefs;
    const char *all_derefs[2048];
    size_t nall_derefs;

    /* Active DO ... ON SIGNAL stack */
    const char *sig_masks[2048];
    size_t sig_arms[2048];
    size_t nsignals;

    /* Pre-indexed DO -> ON SIGNAL handler chain (indexed by token index) */
    size_t *h_head;
    size_t *h_next;
    size_t *h_last;
    int *h_lbl;
    const char **h_var_reg;

    /* Active loops and DO...LEAVE WITH block expressions */
    RxcLoopFrame loops[256];
    size_t nloops;
    RxcYieldFrame yields[256];
    size_t nyields;

    RxcBuf code;        /* Buffered instructions for current procedure */
} RxcBody;

static void emit_statement(RxcBody *b);
static void emit_statements(RxcBody *b);
static RxcVal eval_expr(RxcBody *b, int min_prec, const char *wanted);

static RxcVal val_invalid(void) {
    RxcVal v;
    memset(&v, 0, sizeof(v));
    v.type = ".void";
    v.reg = "";
    v.base = "";
    v.key = "";
    v.prop_owner = "";
    v.prop_key_type = "";
    return v;
}

static RxcVal val_void(void) {
    RxcVal v = val_invalid();
    v.valid = 1;
    return v;
}

static RxcVal val_rvalue(const char *type, const char *reg) {
    RxcVal v = val_invalid();
    v.valid = 1;
    v.is_place = 0;
    v.type = type;
    v.reg = reg;
    return v;
}

static RxcVal val_reg_place(const char *type, const char *reg, int place_id) {
    RxcVal v = val_invalid();
    v.valid = 1;
    v.is_place = 1;
    v.type = type;
    v.reg = reg;
    v.place_id = place_id;
    return v;
}

static RxcVal val_indirect_place(const char *type, const char *base, const char *key,
                                 const RxcAttr *attr) {
    RxcVal v = val_invalid();
    v.valid = 1;
    v.is_place = 1;
    v.type = type;
    v.base = base;
    v.key = key ? key : "";
    v.attr = attr;
    return v;
}

static const char *alloc_reg(RxcBody *b) {
    int r = b->next_reg++;
    return rxc_arena_printf(&b->u->arena, "r%d", r);
}

static int alloc_lbl(RxcBody *b) {
    return ++(*b->next_lbl_ptr);
}

static void emit_raw_line(RxcBody *b, const char *line) {
    rxc_buf_append_str(&b->code, "   ");
    rxc_buf_append_str(&b->code, line);
    rxc_buf_append_ch(&b->code, '\n');
}

static void emit_inst(RxcBody *b, const char *mnem, const char *ops) {
    if (!b->live) {
        int dead = alloc_lbl(b);
        rxc_buf_printf(&b->code, "lbl%d:\n", dead);
        b->live = 1;
    }
    if (ops && ops[0]) {
        rxc_buf_printf(&b->code, "   %s %s\n", mnem, ops);
    } else {
        rxc_buf_printf(&b->code, "   %s\n", mnem);
    }
}

static void emit_jump(RxcBody *b, int lbl) {
    if (!b->live) return;
    rxc_buf_printf(&b->code, "   br lbl%d\n", lbl);
    b->live = 0;
}

static void emit_mark(RxcBody *b, int lbl) {
    rxc_buf_printf(&b->code, "lbl%d:\n", lbl);
    b->live = 1;
}

static void emit_anchor(RxcBody *b, size_t tok_idx) {
    RxcUnit *u = b->u;
    size_t off, i, line = 1, line_start = 0, line_end, col = 1, end_col = 1;
    size_t end_off;
    RxcBuf qfile, qline;

    if (tok_idx < 1u || tok_idx > u->ntokens || tok_idx == b->last_anchor_tok) return;
    b->last_anchor_tok = tok_idx;
    off = u->tokens[tok_idx].first;
    end_off = u->tokens[tok_idx].last;
    if (off > u->length) off = u->length;
    if (end_off > u->length) end_off = u->length;

    for (i = 0; i < off; i++) {
        unsigned char c = u->source[i];
        if (c == '\r') {
            if (i + 1u < u->length && u->source[i + 1u] == '\n') i++;
            line++;
            line_start = i + 1u;
        } else if (c == '\n') {
            line++;
            line_start = i + 1u;
        }
    }
    line_end = line_start;
    while (line_end < u->length && u->source[line_end] != '\n' && u->source[line_end] != '\r') {
        line_end++;
    }
    for (i = line_start; i < off; i++) {
        unsigned char c = u->source[i];
        if (c < 0x80u || c >= 0xC0u) col++;
    }
    end_col = col;
    for (i = off; i < end_off && i < line_end; i++) {
        unsigned char c = u->source[i];
        if (c < 0x80u || c >= 0xC0u) end_col++;
    }

    rxc_buf_init(&qfile);
    rxc_buf_init(&qline);
    rxc_append_rxas_quoted(&qfile, (const unsigned char *)u->filename, strlen(u->filename));
    rxc_append_rxas_quoted(&qline, u->source + line_start, line_end - line_start);
    b->anchor_seq++;
    rxc_buf_printf(&b->code, "   .srcstep %u 0 17 %s %u %u %u %s\n",
                   (unsigned)b->anchor_seq,
                   qfile.data ? qfile.data : "\"\"",
                   (unsigned)line, (unsigned)col, (unsigned)end_col,
                   qline.data ? qline.data : "\"\"");
    rxc_buf_free(&qfile);
    rxc_buf_free(&qline);
}

static int body_fail(RxcBody *b, const char *msg, size_t where_tok) {
    if (!b->u->error) {
        size_t w = where_tok ? where_tok : b->pos;
        if (w < 1u) w = 1u;
        if (w > b->u->ntokens) w = b->u->ntokens;
        rxc_unit_fail(b->u, w, msg);
    }
    return 0;
}

static const char *cur_tok(const RxcBody *b, int delta) {
    long idx = (long)b->pos + (long)delta;
    if (idx < 1 || (size_t)idx >= b->stop) return "";
    return b->u->tokens[idx].text;
}

static RxcTokKind cur_kind(const RxcBody *b, int delta) {
    long idx = (long)b->pos + (long)delta;
    if (idx < 1 || (size_t)idx >= b->stop) return RXC_TK_NONE;
    return b->u->tokens[idx].kind;
}

static int take_tok(RxcBody *b, const char *wanted) {
    if (strcmp(cur_tok(b, 0), wanted) != 0) return 0;
    b->pos++;
    return 1;
}

static int expect_tok(RxcBody *b, const char *wanted) {
    if (take_tok(b, wanted)) return 1;
    return body_fail(b, rxc_arena_printf(&b->u->arena, "SYNTAX: expected %s", wanted), 0);
}

static void skip_seps(RxcBody *b) {
    while (take_tok(b, ";")) {}
}

static int at_boundary(const RxcBody *b) {
    const char *t = cur_tok(b, 0);
    return t[0] == '\0' || strcmp(t, ";") == 0 || strcmp(t, "else") == 0;
}

static void enter_scope(RxcBody *b) {
    int s = ++b->next_scope;
    if (s >= 518) { body_fail(b, "LIMIT: lexical scope nesting exceeded", 0); return; }
    b->scope_parent[s] = b->active_scope;
    b->scope_head[s] = 0;
    b->active_scope = s;
}

static void expire_scope(RxcBody *b, int scope_id) {
    int n;
    if (scope_id <= 1 || !b->live) return;
    n = b->scope_head[scope_id];
    while (n > 0) {
        if (!b->locals[n].is_taken_entry && b->locals[n].ref_taken && b->locals[n].reg[0] != '\0') {
            emit_inst(b, "refexpire", b->locals[n].reg);
        }
        n = b->locals[n].prev_in_scope;
    }
}

static void expire_scopes_until(RxcBody *b, int stop_scope) {
    int s = b->active_scope;
    while (s > 1 && s != stop_scope) {
        expire_scope(b, s);
        s = b->scope_parent[s];
    }
}

static void exit_scope(RxcBody *b) {
    int n = b->scope_head[b->active_scope];
    while (n > 0) {
        const char *vname = b->locals[n].name;
        if (b->locals[n].is_taken_entry) {
            rxc_map_put(&b->taken_map, vname, b->locals[n].prev_taken_tok >= 0 ? b->locals[n].prev_taken_tok : 0);
        } else {
            rxc_map_put(&b->local_map, vname, b->locals[n].prev_local_id);
            if (b->locals[n].prev_taken_tok >= 0) {
                rxc_map_put(&b->taken_map, vname, b->locals[n].prev_taken_tok);
            }
        }
        if (b->locals[n].decl_tok > 0 &&
            rxc_map_get(&b->local_map, vname) == 0 &&
            rxc_map_get(&b->taken_map, vname) == 0 &&
            rxc_map_get(&b->closed_map, vname) == 0) {
            rxc_map_put(&b->closed_map, vname, (int)b->locals[n].decl_tok);
        }
        n = b->locals[n].prev_in_scope;
    }
    b->active_scope = b->scope_parent[b->active_scope];
}

static void maybe_warn_disjoint_boot(RxcBody *b, const char *name, size_t use_tok) {
    int prior = rxc_map_get(&b->closed_map, name);
    if (prior > 0 && use_tok > 0) {
        rxc_unit_warn_disjoint(b->u, use_tok, (size_t)prior);
    }
}

static void mark_taken_var(RxcBody *b, const char *name, size_t tok) {
    if (rxc_map_get(&b->taken_map, name) == 0) {
        size_t idx;
        if (b->nlocals + 2u > b->cap_locals) {
            size_t ncap = b->cap_locals ? b->cap_locals * 2u : 32u;
            RxcLocalVar *nl = (RxcLocalVar *)realloc(b->locals, ncap * sizeof(RxcLocalVar));
            if (!nl) RX_PANIC_OOM("mark_taken_var", ncap, "locals");
            b->locals = nl;
            b->cap_locals = ncap;
        }
        idx = ++b->nlocals;
        memset(&b->locals[idx], 0, sizeof(b->locals[idx]));
        b->locals[idx].name = rxc_arena_strdup(&b->u->arena, name);
        b->locals[idx].type = ".string";
        b->locals[idx].reg = "";
        b->locals[idx].scope_id = b->active_scope;
        b->locals[idx].prev_in_scope = b->scope_head[b->active_scope];
        b->locals[idx].prev_taken_tok = 0;
        b->locals[idx].decl_tok = tok;
        b->locals[idx].is_taken_entry = 1;
        b->scope_head[b->active_scope] = (int)idx;
        rxc_map_put(&b->taken_map, name, tok > 0 ? (int)tok : 1);
    }
}

static RxcVal add_local_var_ex(RxcBody *b, const char *name, const char *type,
                               const char *fixed_reg, size_t decl_tok, int is_shadow) {
    size_t idx;
    const char *reg = fixed_reg ? fixed_reg : alloc_reg(b);
    int prev_lid = rxc_map_get(&b->local_map, name);
    if (b->nlocals + 2u > b->cap_locals) {
        size_t ncap = b->cap_locals ? b->cap_locals * 2u : 32u;
        RxcLocalVar *nl = (RxcLocalVar *)realloc(b->locals, ncap * sizeof(RxcLocalVar));
        if (!nl) RX_PANIC_OOM("add_local_var", ncap, "locals");
        b->locals = nl;
        b->cap_locals = ncap;
    }
    idx = ++b->nlocals;
    memset(&b->locals[idx], 0, sizeof(b->locals[idx]));
    b->locals[idx].name = rxc_arena_strdup(&b->u->arena, name);
    b->locals[idx].type = rxc_arena_strdup(&b->u->arena, type);
    b->locals[idx].reg = reg;
    b->locals[idx].origin = 1;
    b->locals[idx].upper = 0;
    b->locals[idx].scope_id = b->active_scope;
    b->locals[idx].prev_in_scope = b->scope_head[b->active_scope];
    b->locals[idx].prev_local_id = prev_lid;
    if (is_shadow) {
        b->locals[idx].prev_taken_tok = rxc_map_get(&b->taken_map, name);
        rxc_map_put(&b->taken_map, name, 0);
    } else {
        b->locals[idx].prev_taken_tok = -1;
    }
    b->locals[idx].decl_tok = decl_tok;
    b->scope_head[b->active_scope] = (int)idx;
    rxc_map_put(&b->local_map, name, (int)idx);
    return val_reg_place(b->locals[idx].type, reg, (int)idx);
}

static RxcVal add_local_var(RxcBody *b, const char *name, const char *type, const char *fixed_reg) {
    return add_local_var_ex(b, name, type, fixed_reg, 0, 0);
}

static RxcVal lookup_var(RxcBody *b, const char *name) {
    int lid = rxc_map_get(&b->local_map, name);
    if (lid > 0) {
        return val_reg_place(b->locals[lid].type, b->locals[lid].reg, lid);
    }
    if (b->has_receiver) {
        const RxcAttr *attr;
        if (strcmp(name, "self") == 0) return b->receiver;
        attr = rxc_unit_find_attr(b->u, b->owner, name);
        if (attr) {
            const char *kstr = (attr->slot > 0)
                ? rxc_arena_printf(&b->u->arena, "%d", attr->slot)
                : "";
            RxcVal pv = val_indirect_place(attr->type, b->receiver.reg, kstr,
                                           attr->view_kind != RXC_VIEW_NONE ? attr : NULL);
            pv.place_id = b->receiver.place_id;
            return pv;
        }
    }
    {
        int gid = rxc_unit_global_id(b->u, b->proc_id, name);
        if (gid >= 0) {
            return val_indirect_place(rxc_unit_global_type(b->u, b->proc_id, name),
                                      rxc_arena_printf(&b->u->arena, "g%d", gid),
                                      "", NULL);
        }
    }
    return val_invalid();
}

static const char *scalar_comp(const char *t) {
    if (strcmp(t, ".int") == 0 || strcmp(t, ".boolean") == 0) return "i";
    if (strcmp(t, ".float") == 0) return "f";
    if (strcmp(t, ".string") == 0) return "s";
    return "";
}

static const char *transport_op(const char *t) {
    const char *c;
    if (strcmp(t, ".decimal") == 0) return "dcopy";
    if (strcmp(t, ".binary") == 0) return "bcopy";
    c = scalar_comp(t);
    if (c[0] == 'i') return "icopy";
    if (c[0] == 'f') return "fcopy";
    if (c[0] == 's') return "scopy";
    return "copy";
}

static int is_simple_type(const char *t) {
    return strcmp(t, ".int") == 0 || strcmp(t, ".float") == 0 ||
           strcmp(t, ".string") == 0 || strcmp(t, ".decimal") == 0 ||
           strcmp(t, ".boolean") == 0 || strcmp(t, ".binary") == 0;
}

static void retire_borrows(RxcBody *b, size_t base) {
    while (b->nborrows > base) {
        b->nborrows--;
        emit_inst(b, "unlink", b->borrows[b->nborrows]);
    }
}

static void emit_cleanup(RxcBody *b, size_t deref_base, size_t sig_base) {
    size_t i;
    for (i = b->nderefs; i > deref_base; i--) {
        emit_inst(b, "unlink", b->derefs[i - 1u]);
    }
    for (i = b->nsignals; i > sig_base; i--) {
        emit_inst(b, "sigpop", rxc_quote_arena(&b->u->arena, b->sig_masks[i - 1u]));
    }
}

static size_t resolve_proc_at(RxcBody *b, const char *name, const char *owner, size_t at_tok) {
    size_t p = rxc_unit_resolve(b->u, name, owner);
    if (p == 0 && b->u->error && b->u->error_offset == 0 &&
        at_tok >= 1u && at_tok <= b->u->ntokens) {
        b->u->error_offset = b->u->tokens[at_tok].first;
    }
    return p;
}

static void record_named_const_val(RxcBody *b, const char *name, const char *val_text) {
    int idx;
    if (!val_text) {
        rxc_map_put(&b->named_const, name, -1);
        return;
    }
    if (b->nconst_vals + 2u > b->cap_const_vals) {
        size_t ncap = b->cap_const_vals ? b->cap_const_vals * 2u : 16u;
        const char **nv = (const char **)realloc((void *)b->const_vals, ncap * sizeof(const char *));
        if (!nv) RX_PANIC_OOM("record_named_const_val", ncap, "const_vals");
        b->const_vals = nv;
        b->cap_const_vals = ncap;
    }
    idx = (int)(++b->nconst_vals);
    b->const_vals[idx] = rxc_arena_strdup(&b->u->arena, val_text);
    rxc_map_put(&b->named_const, name, idx);
}

/* Obtain a live register cell addressing storage Place `x` (borrowing via link/attrlink if needed) */
static const char *address_slot(RxcBody *b, RxcVal x) {
    const char *s;
    if (!x.valid || !x.is_place) {
        body_fail(b, "TYPE: a variable is required for an exposed argument", 0);
        return "r0";
    }
    if (x.is_prop) {
        body_fail(b, "TYPE: object property cannot be aliased", 0);
        return "r0";
    }
    if (x.attr && x.attr->view_kind == RXC_VIEW_FLAGS) {
        body_fail(b, "TYPE: register flag view cannot be passed by reference", 0);
        return "r0";
    }
    if (x.place_id > 0 && b->locals[x.place_id].scope_id > 1) {
        b->locals[x.place_id].ref_taken = 1;
    }
    if (x.attr && x.attr->slot == 0) {
        return x.base;
    }
    if (x.reg[0] != '\0') return x.reg;
    s = alloc_reg(b);
    if (x.key[0] == '\0') {
        emit_inst(b, "link", rxc_arena_printf(&b->u->arena, "%s,%s", s, x.base));
    } else {
        emit_inst(b, "attrlink", rxc_arena_printf(&b->u->arena, "%s,%s,%s", s, x.base, x.key));
    }
    if (b->nborrows < 518u) b->borrows[b->nborrows++] = s;
    return s;
}

static const char *place_or_val_operand(RxcBody *b, RxcVal x) {
    if (!x.is_place) return x.reg;
    if (x.reg[0] != '\0') return x.reg;
    if (x.key[0] == '\0' && (!x.attr || x.attr->slot == 0) &&
        (!x.attr || x.attr->view_kind != RXC_VIEW_FLAGS)) {
        return x.base;
    }
    return address_slot(b, x);
}

static RxcVal convert_val(RxcBody *b, RxcVal x, const char *target_t, int is_explicit);

/* Materialize any Place or R-value into an immutable fresh value register */
static RxcVal read_value(RxcBody *b, RxcVal x) {
    const char *dst;
    const char *comp;
    if (!x.valid || b->u->error) return val_invalid();
    if (!x.is_place) return x;

    if (x.is_prop) {
        size_t pget, pk;
        const RxcProc *pr;
        const RxcParam *fp1;
        RxcVal kv;
        if (!x.prop_has_key) {
            body_fail(b, "TYPE: default property assignment cannot be read", 0);
            return val_invalid();
        }
        pget = resolve_proc_at(b, "get", x.prop_owner, b->pos > 1u ? b->pos - 1u : 1u);
        if (b->u->error) return val_invalid();
        if (pget == 0 || b->u->procs[pget].argc < 1u) {
            body_fail(b, rxc_arena_printf(&b->u->arena, "CALL: unknown routine %s.get", x.prop_owner), 0);
            return val_invalid();
        }
        pr = &b->u->procs[pget];
        fp1 = &b->u->params[pr->param_base + 1u];
        kv = convert_val(b, val_rvalue(x.prop_key_type, x.key), fp1->type, 0);
        if (b->u->error || !kv.valid) return val_invalid();
        for (pk = 2u; pk <= pr->argc; pk++) {
            const RxcParam *fpk = &b->u->params[pr->param_base + pk];
            if (!fpk->is_optional) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "CALL: missing argument %s for get", fpk->name), 0);
                return val_invalid();
            }
        }
        if (pr->argc == 1u && !pr->is_vararg && !pr->is_abstract) {
            const char *ktmp;
            dst = alloc_reg(b);
            ktmp = alloc_reg(b);
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,256", x.base));
            emit_inst(b, transport_op(fp1->type), rxc_arena_printf(&b->u->arena, "%s,%s", ktmp, kv.reg));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,%d", ktmp, fp1->is_exposed ? 256 : 768));
            emit_inst(b, "call2", rxc_arena_printf(&b->u->arena, "%s,%s(),%s,%s", dst, pr->symbol, x.base, ktmp));
        } else {
            size_t total_k = pr->argc + 1u, k;
            int wbase = b->next_reg;
            const char *base_reg = rxc_arena_printf(&b->u->arena, "r%d", wbase);
            b->next_reg += (int)(total_k + 1u);
            dst = alloc_reg(b);
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%u", base_reg, (unsigned)total_k));
            emit_inst(b, "link", rxc_arena_printf(&b->u->arena, "r%d,%s", wbase + 1, x.base));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,256", wbase + 1));
            emit_inst(b, transport_op(fp1->type), rxc_arena_printf(&b->u->arena, "r%d,%s", wbase + 2, kv.reg));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,%d", wbase + 2, fp1->is_exposed ? 256 : 768));
            for (k = 3u; k <= total_k; k++) {
                emit_inst(b, "null", rxc_arena_printf(&b->u->arena, "r%d", wbase + (int)k));
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,512", wbase + (int)k));
            }
            if (pr->is_abstract) {
                const char *desc = rxc_arena_printf(&b->u->arena, "rxsig1|get|%s|%s", pr->wire_result, pr->wire_args);
                const char *treg = alloc_reg(b);
                emit_inst(b, "resolvemethod",
                          rxc_arena_printf(&b->u->arena, "%s,%s,%s",
                                           treg, x.base, rxc_quote_arena(&b->u->arena, desc)));
                emit_inst(b, "dcall", rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, treg, base_reg));
            } else {
                emit_inst(b, "call", rxc_arena_printf(&b->u->arena, "%s,%s(),%s", dst, pr->symbol, base_reg));
            }
            emit_inst(b, "unlink", rxc_arena_printf(&b->u->arena, "r%d", wbase + 1));
        }
        if (strcmp(pr->result, ".void") == 0) return val_void();
        return val_rvalue(pr->result, dst);
    }

    dst = alloc_reg(b);
    if (x.attr && x.attr->view_kind == RXC_VIEW_FLAGS) {
        if (x.attr->slot == 0) {
            emit_inst(b, "getflags",
                      rxc_arena_printf(&b->u->arena, "%s,%s,%u", dst, x.base, (unsigned)x.attr->flag_mask));
        } else {
            size_t before = b->nborrows;
            const char *s = address_slot(b, x);
            emit_inst(b, "getflags",
                      rxc_arena_printf(&b->u->arena, "%s,%s,%u", dst, s, (unsigned)x.attr->flag_mask));
            retire_borrows(b, before);
        }
        return val_rvalue(x.type, dst);
    }
    if (x.attr && x.attr->view_kind == RXC_VIEW_VALUE && x.attr->slot == 0) {
        emit_inst(b, x.attr->view_transport, rxc_arena_printf(&b->u->arena, "%s,%s", dst, x.base));
        return val_rvalue(x.type, dst);
    }

    if (x.reg[0] != '\0') {
        emit_inst(b, transport_op(x.type), rxc_arena_printf(&b->u->arena, "%s,%s", dst, x.reg));
        return val_rvalue(x.type, dst);
    }
    if (x.key[0] == '\0') {
        emit_inst(b, transport_op(x.type), rxc_arena_printf(&b->u->arena, "%s,%s", dst, x.base));
        return val_rvalue(x.type, dst);
    }
    comp = scalar_comp(x.type);
    if (comp[0] != '\0' && (!x.attr || x.attr->view_kind == RXC_VIEW_NONE)) {
        emit_inst(b, rxc_arena_printf(&b->u->arena, "attrget%s", comp),
                  rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, x.key, x.base));
        return val_rvalue(x.type, dst);
    }
    {
        size_t before = b->nborrows;
        const char *s = address_slot(b, x);
        const char *cop = (x.attr && x.attr->view_kind == RXC_VIEW_VALUE)
            ? x.attr->view_transport
            : transport_op(x.type);
        emit_inst(b, cop, rxc_arena_printf(&b->u->arena, "%s,%s", dst, s));
        retire_borrows(b, before);
        return val_rvalue(x.type, dst);
    }
}

static RxcVal convert_val(RxcBody *b, RxcVal x, const char *target_t, int is_explicit) {
    RxcVal v;
    const char *from;
    if (b->u->error) return val_invalid();
    if (!x.valid || strcmp(x.type, ".void") == 0) {
        body_fail(b, "TYPE: expression does not produce a value", b->pos > 1u ? b->pos - 1u : 1u);
        return val_invalid();
    }
    v = read_value(b, x);
    if (b->u->error) return val_invalid();
    from = v.type;
    if (!target_t || target_t[0] == '\0' || strcmp(target_t, ".unknown") == 0 ||
        strcmp(target_t, from) == 0) {
        return v;
    }
    if (strncmp(target_t, "reference ", 10u) == 0 &&
        strcmp(rxc_unit_actualtype(b->u, from, ""), rxc_unit_actualtype(b->u, target_t, "")) == 0) {
        return val_rvalue(target_t, v.reg);
    }
    if (is_simple_type(target_t) && is_simple_type(from)) {
        const char *op = NULL;
        if (strcmp(from, ".string") == 0 && strcmp(target_t, ".boolean") == 0) {
            const char *dst = alloc_reg(b);
            emit_inst(b, "stoi", rxc_arena_printf(&b->u->arena, "%s,%s", dst, v.reg));
            emit_inst(b, "itob", rxc_arena_printf(&b->u->arena, "%s,%s", dst, dst));
            return val_rvalue(target_t, dst);
        }
        if (strcmp(target_t, ".binary") == 0 && strcmp(from, ".string") == 0) {
            op = "stobin";
        } else if (strcmp(from, ".binary") == 0 && strcmp(target_t, ".string") == 0 && is_explicit) {
            op = "bintos";
        } else if (strcmp(from, ".binary") != 0 && strcmp(target_t, ".binary") != 0) {
            op = rxc_arena_printf(&b->u->arena, "%cto%c", from[1], target_t[1]);
        }
        if (op) {
            const char *dst = alloc_reg(b);
            emit_inst(b, op, rxc_arena_printf(&b->u->arena, "%s,%s", dst, v.reg));
            return val_rvalue(target_t, dst);
        }
    } else if (!is_simple_type(target_t) && !is_simple_type(from) &&
               strncmp(target_t, "reference ", 10u) != 0 &&
               strncmp(from, "reference ", 10u) != 0) {
        if (strcmp(target_t, ".object") == 0 ||
            strcmp(rxc_unit_actualtype(b->u, target_t, ""), rxc_unit_actualtype(b->u, from, "")) == 0 ||
            rxc_unit_implements(b->u, from, target_t)) {
            return val_rvalue(is_explicit ? target_t : from, v.reg);
        }
        {
            size_t tlen = strlen(target_t);
            if (is_explicit && !(tlen >= 2u && strcmp(target_t + tlen - 2u, "[]") == 0)) {
                emit_inst(b, "checktype",
                          rxc_arena_printf(&b->u->arena, "%s,%s",
                                           v.reg,
                                           rxc_quote_arena(&b->u->arena, rxc_unit_classid(b->u, target_t))));
                return val_rvalue(target_t, v.reg);
            }
        }
    }
    body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: cannot convert %s to %s", from, target_t), 0);
    return val_invalid();
}

static void assign_place(RxcBody *b, RxcVal dest, RxcVal src) {
    RxcVal v;
    const char *comp;
    if (b->u->error) return;
    if (!dest.valid || !dest.is_place) {
        body_fail(b, "TYPE: expected assignable storage", 0);
        return;
    }
    if (dest.is_prop) {
        size_t pset, pk;
        const RxcProc *pr;
        const RxcParam *fp1, *fp2;
        RxcVal val_v, kv = val_invalid();
        const char *ret_reg;
        pset = resolve_proc_at(b, "set", dest.prop_owner, b->pos > 1u ? b->pos - 1u : 1u);
        if (b->u->error) return;
        if (pset == 0 || b->u->procs[pset].argc < 2u) {
            body_fail(b, rxc_arena_printf(&b->u->arena, "CALL: unknown routine %s.set", dest.prop_owner), 0);
            return;
        }
        pr = &b->u->procs[pset];
        fp1 = &b->u->params[pr->param_base + 1u];
        fp2 = &b->u->params[pr->param_base + 2u];
        val_v = convert_val(b, src, fp2->type, 0);
        if (b->u->error || !val_v.valid) return;
        if (!dest.prop_has_key) {
            if (!fp1->is_optional) {
                body_fail(b, "CALL: missing required key argument for set", 0);
                return;
            }
        } else {
            kv = convert_val(b, val_rvalue(dest.prop_key_type, dest.key), fp1->type, 0);
            if (b->u->error || !kv.valid) return;
        }
        for (pk = 3u; pk <= pr->argc; pk++) {
            const RxcParam *fpk = &b->u->params[pr->param_base + pk];
            if (!fpk->is_optional) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "CALL: missing argument %s for set", fpk->name), 0);
                return;
            }
        }
        if (dest.prop_has_key && pr->argc == 2u && !pr->is_vararg && !pr->is_abstract) {
            const char *ktmp = alloc_reg(b);
            const char *vtmp = alloc_reg(b);
            ret_reg = alloc_reg(b);
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,256", dest.base));
            emit_inst(b, transport_op(fp1->type), rxc_arena_printf(&b->u->arena, "%s,%s", ktmp, kv.reg));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,%d", ktmp, fp1->is_exposed ? 256 : 768));
            emit_inst(b, transport_op(fp2->type), rxc_arena_printf(&b->u->arena, "%s,%s", vtmp, val_v.reg));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,%d", vtmp, fp2->is_exposed ? 256 : 768));
            emit_inst(b, "call3", rxc_arena_printf(&b->u->arena, "%s,%s(),%s,%s,%s", ret_reg, pr->symbol, dest.base, ktmp, vtmp));
        } else {
            size_t total_k = pr->argc + 1u, k;
            int wbase = b->next_reg;
            const char *base_reg = rxc_arena_printf(&b->u->arena, "r%d", wbase);
            b->next_reg += (int)(total_k + 1u);
            ret_reg = alloc_reg(b);
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%u", base_reg, (unsigned)total_k));
            emit_inst(b, "link", rxc_arena_printf(&b->u->arena, "r%d,%s", wbase + 1, dest.base));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,256", wbase + 1));
            if (!dest.prop_has_key) {
                emit_inst(b, "null", rxc_arena_printf(&b->u->arena, "r%d", wbase + 2));
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,512", wbase + 2));
            } else {
                emit_inst(b, transport_op(fp1->type), rxc_arena_printf(&b->u->arena, "r%d,%s", wbase + 2, kv.reg));
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,%d", wbase + 2, fp1->is_exposed ? 256 : 768));
            }
            emit_inst(b, transport_op(fp2->type), rxc_arena_printf(&b->u->arena, "r%d,%s", wbase + 3, val_v.reg));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,%d", wbase + 3, fp2->is_exposed ? 256 : 768));
            for (k = 4u; k <= total_k; k++) {
                emit_inst(b, "null", rxc_arena_printf(&b->u->arena, "r%d", wbase + (int)k));
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,512", wbase + (int)k));
            }
            if (pr->is_abstract) {
                const char *desc = rxc_arena_printf(&b->u->arena, "rxsig1|set|%s|%s", pr->wire_result, pr->wire_args);
                const char *treg = alloc_reg(b);
                emit_inst(b, "resolvemethod",
                          rxc_arena_printf(&b->u->arena, "%s,%s,%s",
                                           treg, dest.base, rxc_quote_arena(&b->u->arena, desc)));
                emit_inst(b, "dcall", rxc_arena_printf(&b->u->arena, "%s,%s,%s", ret_reg, treg, base_reg));
            } else {
                emit_inst(b, "call", rxc_arena_printf(&b->u->arena, "%s,%s(),%s", ret_reg, pr->symbol, base_reg));
            }
            emit_inst(b, "unlink", rxc_arena_printf(&b->u->arena, "r%d", wbase + 1));
        }
        return;
    }
    if (dest.attr && dest.attr->view_kind == RXC_VIEW_FLAGS && !dest.attr->flag_writable) {
        body_fail(b, "READ_ONLY_REGISTER_FLAG_VIEW: register flag view is read-only", 0);
        return;
    }
    v = convert_val(b, src, dest.type, 0);
    if (b->u->error || !v.valid) return;

    if (dest.attr && dest.attr->view_kind == RXC_VIEW_FLAGS) {
        if (dest.attr->slot == 0) {
            emit_inst(b, "setflags",
                      rxc_arena_printf(&b->u->arena, "%s,%s,%u",
                                       dest.base, v.reg, (unsigned)dest.attr->flag_mask));
        } else {
            size_t before = b->nborrows;
            const char *s = address_slot(b, dest);
            emit_inst(b, "setflags",
                      rxc_arena_printf(&b->u->arena, "%s,%s,%u",
                                       s, v.reg, (unsigned)dest.attr->flag_mask));
            retire_borrows(b, before);
        }
        return;
    }
    if (dest.attr && dest.attr->view_kind == RXC_VIEW_VALUE && dest.attr->slot == 0) {
        emit_inst(b, dest.attr->view_transport, rxc_arena_printf(&b->u->arena, "%s,%s", dest.base, v.reg));
        return;
    }

    if (dest.reg[0] != '\0') {
        emit_inst(b, transport_op(dest.type), rxc_arena_printf(&b->u->arena, "%s,%s", dest.reg, v.reg));
        return;
    }
    comp = scalar_comp(dest.type);
    if (dest.key[0] != '\0' && comp[0] != '\0' && (!dest.attr || dest.attr->view_kind == RXC_VIEW_NONE)) {
        emit_inst(b, rxc_arena_printf(&b->u->arena, "attrset%s", comp),
                  rxc_arena_printf(&b->u->arena, "%s,%s,%s", dest.base, dest.key, v.reg));
        return;
    }
    {
        size_t before = b->nborrows;
        const char *op_reg = place_or_val_operand(b, dest);
        const char *cop = (dest.attr && dest.attr->view_kind == RXC_VIEW_VALUE)
            ? dest.attr->view_transport
            : transport_op(dest.type);
        emit_inst(b, cop, rxc_arena_printf(&b->u->arena, "%s,%s", op_reg, v.reg));
        retire_borrows(b, before);
    }
}

static RxcVal emit_initial_value(RxcBody *b, const char *t) {
    const char *dst = alloc_reg(b);
    size_t tlen = strlen(t);
    if (strcmp(t, ".string") == 0) {
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,\"\"", dst));
        return val_rvalue(t, dst);
    }
    if (strcmp(t, ".binary") == 0) {
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,0x", dst));
        return val_rvalue(t, dst);
    }
    if (strcmp(t, ".float") == 0) {
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,0.0", dst));
        return val_rvalue(t, dst);
    }
    if (strcmp(t, ".decimal") == 0) {
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,0.0d", dst));
        return val_rvalue(t, dst);
    }
    if (strcmp(t, ".int") == 0 || strcmp(t, ".boolean") == 0) {
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,0", dst));
        return val_rvalue(t, dst);
    }
    if (strcmp(t, ".void") == 0 || !rxc_unit_known_type(b->u, t)) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: unknown value type %s", t),
                  b->pos > 1u ? b->pos - 1u : 1u);
        return val_invalid();
    }
    if ((tlen >= 2u && strcmp(t + tlen - 2u, "[]") == 0) ||
        strncmp(t, "reference ", 10u) == 0) {
        emit_inst(b, "null", dst);
        return val_rvalue(t, dst);
    }
    emit_inst(b, "objuninit",
              rxc_arena_printf(&b->u->arena, "%s,%s",
                               dst, rxc_quote_arena(&b->u->arena,
                                    strcmp(t, ".object") == 0 ? "object" : rxc_unit_classid(b->u, t))));
    return val_rvalue(t, dst);
}

static RxcVal eval_number_lit(RxcBody *b, const char *text, const char *wanted) {
    const char *dst = alloc_reg(b);
    size_t len = strlen(text);

    if (strncmp(text, "0x", 2u) == 0) {
        const char *hex = text + 2;
        size_t hlen = strlen(hex);
        uint64_t uval = 0;
        size_t i;
        char buf[32];
        if (hlen == 0 || hlen > 16u) {
            body_fail(b, "TYPE: invalid hexadecimal integer", b->pos - 1u);
            return val_invalid();
        }
        for (i = 0; i < hlen; i++) {
            unsigned char c = (unsigned char)hex[i];
            uint64_t nib = (c <= '9') ? (uint64_t)(c - '0')
                         : (uint64_t)(rxc_ascii_lower(c) - 'a' + 10);
            uval = (uval << 4) | nib;
        }
        if (hlen == 16u) {
            int64_t sval = (int64_t)uval;
            if (sval == INT64_MIN) strcpy(buf, "-9223372036854775808");
            else snprintf(buf, sizeof(buf), "%lld", (long long)sval);
        } else {
            if (uval > (uint64_t)INT64_MAX) {
                body_fail(b, "TYPE: integer outside signed 64-bit range", b->pos - 1u);
                return val_invalid();
            }
            snprintf(buf, sizeof(buf), "%lld", (long long)uval);
        }
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", dst, buf));
        return val_rvalue(".int", dst);
    }

    if (len > 0 && text[len - 1u] == 'd') {
        if (b->u->float_mode == 2) {
            text = rxc_arena_strndup(&b->u->arena, text, len - 1u);
            len--;
            if (text[0] == '.') {
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,0%s", dst, text));
            } else if (text[0] == '-' && text[1] == '.') {
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,-0%s", dst, text + 1));
            } else if (strchr(text, '.') == NULL && strchr(text, 'e') == NULL) {
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s.0", dst, text));
            } else if (len > 0 && text[len - 1u] == '.') {
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s0", dst, text));
            } else {
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", dst, text));
            }
            return val_rvalue(".float", dst);
        }
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", dst, text));
        return val_rvalue(".decimal", dst);
    }

    if (strchr(text, '.') != NULL || strchr(text, 'e') != NULL) {
        if (b->u->float_mode != 2 &&
            (b->u->floats_decimal || (wanted && strcmp(wanted, ".decimal") == 0) ||
             (strcmp(cur_tok(b, 0), "as") == 0 && strcmp(cur_tok(b, 1), ".decimal") == 0))) {
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%sd", dst, text));
            return val_rvalue(".decimal", dst);
        }
        /* RXAS requires float literals with leading '.' like .5 to have leading 0.5 */
        if (text[0] == '.') {
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,0%s", dst, text));
        } else if (text[0] == '-' && text[1] == '.') {
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,-0%s", dst, text + 1));
        } else if (strchr(text, '.') == NULL && strchr(text, 'e') == NULL) {
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s.0", dst, text));
        } else {
            /* Note: trailing dot like "1." -> "1.0" for RXAS float token */
            if (text[len - 1u] == '.') {
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s0", dst, text));
            } else {
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", dst, text));
            }
        }
        return val_rvalue(".float", dst);
    }

    /* Signed 64-bit decimal integer range check */
    {
        int neg = (text[0] == '-');
        const char *digits = neg ? text + 1 : text;
        const char *bound = neg ? "9223372036854775808" : "9223372036854775807";
        size_t dlen;
        while (*digits == '0' && digits[1] != '\0') digits++;
        dlen = strlen(digits);
        if (dlen > 19u || (dlen == 19u && strcmp(digits, bound) > 0)) {
            body_fail(b, "TYPE: integer outside signed 64-bit range", b->pos - 1u);
            return val_invalid();
        }
        if (neg && strcmp(digits, "0") != 0) {
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,-%s", dst, digits));
        } else {
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", dst, digits));
        }
        return val_rvalue(".int", dst);
    }
}

static int hex_val(unsigned char c) {
    if (c >= '0' && c <= '9') return (int)(c - '0');
    c = rxc_ascii_lower(c);
    if (c >= 'a' && c <= 'f') return 10 + (int)(c - 'a');
    return -1;
}

/* A quoted ASSEMBLER operand carries bytes in an RXAS string, including
 * embedded NUL. Share literal validation but emit neither a load nor a
 * Unicode conversion for that immediate. */
static RxcVal lower_string_lit(RxcBody *b, const char *spelling, const char *wanted,
                               size_t shared_tok, const char **immediate) {
    size_t slen = strlen(spelling);
    char quote = spelling[0];
    char sfx = (char)rxc_ascii_lower((unsigned char)spelling[slen - 1u]);
    size_t body_end = (sfx != quote) ? (slen - 1u) : slen;
    RxcBuf unesc;
    size_t i;

    rxc_buf_init(&unesc);
    for (i = 1u; i + 1u < body_end; i++) {
        if (spelling[i] == quote && i + 2u < body_end && spelling[i + 1u] == quote) {
            rxc_buf_append_ch(&unesc, quote);
            i++;
        } else {
            rxc_buf_append_ch(&unesc, spelling[i]);
        }
    }

    if (sfx == 'x' || sfx == 'b') {
        RxcBuf compact, hex_upper;
        rxc_buf_init(&compact);
        for (i = 0; i < unesc.len; i++) {
            char c = unesc.data[i];
            if (c != ' ' && c != '\t') rxc_buf_append_ch(&compact, c);
        }
        rxc_buf_init(&hex_upper);
        if (sfx == 'b') {
            if ((compact.len % 8u) != 0) {
                rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&hex_upper);
                body_fail(b, "TYPE: expected whole bytes of binary digits", b->pos - 1u);
                return val_invalid();
            }
            for (i = 0; i < compact.len; i += 8u) {
                static const char htab[] = "0123456789ABCDEF";
                unsigned val = 0;
                size_t k;
                for (k = 0; k < 8u; k++) {
                    char bit = compact.data[i + k];
                    if (bit != '0' && bit != '1') {
                        rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&hex_upper);
                        body_fail(b, "TYPE: expected whole bytes of binary digits", b->pos - 1u);
                        return val_invalid();
                    }
                    val = (val << 1) | (unsigned)(bit - '0');
                }
                rxc_buf_append_ch(&hex_upper, htab[(val >> 4) & 0xFu]);
                rxc_buf_append_ch(&hex_upper, htab[val & 0xFu]);
            }
        } else {
            if ((compact.len % 2u) != 0) {
                if (immediate) {
                    rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&hex_upper);
                    body_fail(b, "TYPE: expected whole hexadecimal bytes", b->pos - 1u);
                    return val_invalid();
                }
                rxc_buf_append_ch(&hex_upper, '0');
            }
            for (i = 0; i < compact.len; i++) {
                unsigned char c = (unsigned char)compact.data[i];
                if (!rxc_is_hex(c)) {
                    rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&hex_upper);
                    body_fail(b, "TYPE: expected whole hexadecimal bytes", b->pos - 1u);
                    return val_invalid();
                }
                rxc_buf_append_ch(&hex_upper, (char)rxc_ascii_upper(c));
            }
        }

        if (!immediate && ((wanted && strcmp(wanted, ".binary") == 0) ||
            (strcmp(cur_tok(b, 0), "as") == 0 && strcmp(cur_tok(b, 1), ".binary") == 0))) {
            const char *hstr = hex_upper.data ? hex_upper.data : "";
            if (shared_tok > 0) {
                char *cname = rxc_arena_printf(&b->u->arena, "llbbin%u", (unsigned)shared_tok);
                char *key = rxc_arena_printf(&b->u->arena, "%u", (unsigned)shared_tok);
                rxc_unit_meta_line(b->u, rxc_arena_printf(&b->u->arena, ".const %s binary 0x%s", cname, hstr));
                rxc_map_put(b->bin_const_names, key, (int)shared_tok);
                rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&hex_upper);
                return val_void();
            }
            {
                const char *dst = alloc_reg(b);
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,0x%s", dst, hstr));
                rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&hex_upper);
                return val_rvalue(".binary", dst);
            }
        }

        /* Decode the complete byte sequence before quoting it for RXAS. */
        rxc_buf_clear(&unesc);
        for (i = 0; i < hex_upper.len; i += 2u) {
            int hi = hex_val((unsigned char)hex_upper.data[i]);
            int lo = hex_val((unsigned char)hex_upper.data[i + 1u]);
            rxc_buf_append_ch(&unesc, (char)((hi << 4) | lo));
        }
        rxc_buf_free(&compact);
        rxc_buf_free(&hex_upper);
        if (!immediate && !rxc_utf8_valid((const unsigned char *)(unesc.data ? unesc.data : ""), unesc.len, NULL)) {
            rxc_buf_free(&unesc);
            body_fail(b, "TYPE: invalid UTF-8 text literal, .binary required", b->pos - 1u);
            return val_invalid();
        }
    }

    {
        const char *dst;
        RxcBuf q;
        rxc_buf_init(&q);
        rxc_append_rxas_quoted(&q, (const unsigned char *)(unesc.data ? unesc.data : ""), unesc.len);
        if (immediate) {
            *immediate = rxc_arena_strdup(&b->u->arena, q.data);
            rxc_buf_free(&q);
            rxc_buf_free(&unesc);
            return val_void();
        }
        dst = alloc_reg(b);
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", dst, q.data));
        rxc_buf_free(&q);
        rxc_buf_free(&unesc);
        return val_rvalue(".string", dst);
    }
}

static RxcVal eval_string_lit(RxcBody *b, const char *spelling, const char *wanted, size_t shared_tok) {
    return lower_string_lit(b, spelling, wanted, shared_tok, NULL);
}

static const char *format_i64_arena(RxcArena *a, int64_t v) {
    if (v == INT64_MIN) return rxc_arena_strdup(a, "-9223372036854775808");
    return rxc_arena_printf(a, "%lld", (long long)v);
}

static int64_t parse_int64_const_lit(const char *text, int *ok) {
    const char *t = text;
    int neg = 0;
    *ok = 0;
    if (!t || !*t) return 0;
    if (*t == '-') { neg = 1; t++; }
    else if (*t == '+') { t++; }
    if (strncmp(t, "0x", 2u) == 0 || strncmp(t, "0X", 2u) == 0) {
        const char *hex = t + 2;
        size_t hlen = strlen(hex), i;
        uint64_t uval = 0;
        if (hlen == 0 || hlen > 16u) return 0;
        for (i = 0; i < hlen; i++) {
            int hv = hex_val((unsigned char)hex[i]);
            if (hv < 0) return 0;
            uval = (uval << 4) | (uint64_t)hv;
        }
        if (hlen < 16u && uval > (uint64_t)INT64_MAX && !(neg && uval == (uint64_t)INT64_MAX + 1ULL)) {
            return 0;
        }
        if (neg) {
            if (hlen == 16u && (int64_t)uval == INT64_MIN) return 0;
            *ok = 1;
            return (uval == (uint64_t)INT64_MAX + 1ULL) ? INT64_MIN : -(int64_t)uval;
        }
        *ok = 1;
        return (int64_t)uval;
    }
    {
        size_t len = strlen(t), i, dlen;
        const char *digits;
        const char *bound = neg ? "9223372036854775808" : "9223372036854775807";
        uint64_t acc = 0;
        if (len == 0 || t[len - 1u] == 'd' || strchr(t, '.') != NULL || strchr(t, 'e') != NULL) {
            return 0;
        }
        for (i = 0; i < len; i++) {
            if (!rxc_is_digit((unsigned char)t[i])) return 0;
        }
        digits = t;
        while (*digits == '0' && digits[1] != '\0') digits++;
        dlen = strlen(digits);
        if (dlen > 19u || (dlen == 19u && strcmp(digits, bound) > 0)) return 0;
        for (i = 0; i < dlen; i++) {
            acc = acc * 10ULL + (uint64_t)(digits[i] - '0');
        }
        *ok = 1;
        if (neg) {
            if (acc == 0ULL) return 0;
            if (acc == (uint64_t)INT64_MAX + 1ULL) return INT64_MIN;
            return -(int64_t)acc;
        }
        return (int64_t)acc;
    }
}

static int int_const_prec(const char *op) {
    if (strcmp(op, "<or>") == 0 || strcmp(op, "<set>") == 0) return 1;
    if (strcmp(op, "<xor>") == 0) return 2;
    if (strcmp(op, "<and>") == 0 || strcmp(op, "<clear>") == 0) return 3;
    if (strcmp(op, "<shl>") == 0 || strcmp(op, "<shr>") == 0 || strcmp(op, "<ushr>") == 0) return 4;
    if (strcmp(op, "+") == 0 || strcmp(op, "-") == 0) return 5;
    if (strcmp(op, "*") == 0 || strcmp(op, "%") == 0 || strcmp(op, "//") == 0 ||
        strcmp(op, "<idiv>") == 0 || strcmp(op, "<mod>") == 0 || strcmp(op, "<rem>") == 0) return 6;
    return 0;
}

static int64_t eval_int_const(RxcBody *b, size_t first, size_t last, int *ok, int depth);
static int64_t eval_int_const_bin(RxcBody *b, size_t *cur, size_t last, int min_prec, int *ok, int depth);

static int64_t eval_int_const_atom(RxcBody *b, size_t *cur, size_t last, int *ok, int depth) {
    RxcUnit *u = b->u;
    const char *tok;
    RxcTokKind k;
    int64_t v;

    if (*cur >= last) { *ok = 0; return 0; }
    tok = u->tokens[*cur].text;
    k = u->tokens[*cur].kind;

    if (strcmp(tok, "+") == 0) {
        (*cur)++;
        return eval_int_const_atom(b, cur, last, ok, depth);
    }
    if (strcmp(tok, "-") == 0) {
        (*cur)++;
        if (*cur < last && u->tokens[*cur].kind == RXC_TK_NUMBER &&
            strcmp(u->tokens[*cur].text, "9223372036854775808") == 0) {
            (*cur)++;
            *ok = 1;
            return INT64_MIN;
        }
        v = eval_int_const_atom(b, cur, last, ok, depth);
        if (!*ok || v == INT64_MIN) { *ok = 0; return 0; }
        return -v;
    }
    if (strcmp(tok, "<not>") == 0) {
        (*cur)++;
        v = eval_int_const_atom(b, cur, last, ok, depth);
        if (!*ok) return 0;
        return (int64_t)(~(uint64_t)v);
    }
    if (strcmp(tok, "<min>") == 0 || strcmp(tok, "<max>") == 0 ||
        strcmp(tok, "<abs>") == 0 || strcmp(tok, "<sign>") == 0) {
        const char *iop = tok;
        size_t openp = *cur + 1u;
        size_t closep, icur;
        int64_t acc = 0;
        size_t argc = 0;
        if (openp >= last || strcmp(u->tokens[openp].text, "(") != 0) { *ok = 0; return 0; }
        closep = u->tokens[openp].paired;
        if (closep <= openp + 1u || closep >= last) { *ok = 0; return 0; }
        icur = openp + 1u;
        while (icur < closep) {
            int64_t av = eval_int_const_bin(b, &icur, closep, 1, ok, depth);
            if (!*ok) return 0;
            if (argc == 0u) acc = av;
            else if (strcmp(iop, "<min>") == 0) { if (av < acc) acc = av; }
            else if (strcmp(iop, "<max>") == 0) { if (av > acc) acc = av; }
            argc++;
            if (icur < closep) {
                if (strcmp(u->tokens[icur].text, ",") != 0 || icur + 1u >= closep) { *ok = 0; return 0; }
                icur++;
            }
        }
        if (argc == 0u || ((strcmp(iop, "<abs>") == 0 || strcmp(iop, "<sign>") == 0) && argc != 1u)) {
            *ok = 0;
            return 0;
        }
        if (strcmp(iop, "<abs>") == 0) {
            if (acc == INT64_MIN) { *ok = 0; return 0; }
            if (acc < 0) acc = -acc;
        } else if (strcmp(iop, "<sign>") == 0) {
            acc = (acc > 0) ? 1 : ((acc < 0) ? -1 : 0);
        }
        *cur = closep + 1u;
        return acc;
    }
    if (strcmp(tok, "(") == 0) {
        size_t closep = u->tokens[*cur].paired;
        size_t icur;
        if (closep <= *cur || closep >= last) { *ok = 0; return 0; }
        icur = *cur + 1u;
        v = eval_int_const_bin(b, &icur, closep, 1, ok, depth);
        if (!*ok || icur != closep) { *ok = 0; return 0; }
        *cur = closep + 1u;
        return v;
    }
    if (k == RXC_TK_NUMBER) {
        (*cur)++;
        return parse_int64_const_lit(tok, ok);
    }
    if (k == RXC_TK_ID) {
        int ncid = rxc_map_get(&b->named_const, tok);
        int slit;
        (*cur)++;
        if (ncid > 0 && (size_t)ncid <= b->nconst_vals) {
            return parse_int64_const_lit(b->const_vals[ncid], ok);
        }
        slit = rxc_unit_shared_constant(u, tok);
        if (slit > 0) {
            return eval_int_const(b, (size_t)slit, u->tokens[(size_t)slit].end_clause, ok, depth + 1);
        }
    }
    *ok = 0;
    return 0;
}

static int64_t eval_int_const_bin(RxcBody *b, size_t *cur, size_t last, int min_prec, int *ok, int depth) {
    RxcUnit *u = b->u;
    int64_t lhs = eval_int_const_atom(b, cur, last, ok, depth);
    if (!*ok) return 0;

    while (*cur < last) {
        const char *op = u->tokens[*cur].text;
        int prec = int_const_prec(op);
        int64_t rhs;
        if (prec < min_prec) break;
        (*cur)++;
        rhs = eval_int_const_bin(b, cur, last, prec + 1, ok, depth);
        if (!*ok) return 0;

        if (strcmp(op, "<or>") == 0 || strcmp(op, "<set>") == 0) {
            lhs = (int64_t)((uint64_t)lhs | (uint64_t)rhs);
        } else if (strcmp(op, "<xor>") == 0) {
            lhs = (int64_t)((uint64_t)lhs ^ (uint64_t)rhs);
        } else if (strcmp(op, "<and>") == 0) {
            lhs = (int64_t)((uint64_t)lhs & (uint64_t)rhs);
        } else if (strcmp(op, "<clear>") == 0) {
            lhs = (int64_t)((uint64_t)lhs & ~(uint64_t)rhs);
        } else if (strcmp(op, "<shl>") == 0) {
            if (rhs < 0 || rhs > 63) { *ok = 0; return 0; }
            lhs = (int64_t)((uint64_t)lhs << (unsigned)rhs);
        } else if (strcmp(op, "<shr>") == 0) {
            if (rhs < 0 || rhs > 63) { *ok = 0; return 0; }
            if (lhs >= 0 || rhs == 0) {
                lhs = (int64_t)((uint64_t)lhs >> (unsigned)rhs);
            } else {
                lhs = (int64_t)(((uint64_t)lhs >> (unsigned)rhs) | (~(uint64_t)0 << (64u - (unsigned)rhs)));
            }
        } else if (strcmp(op, "<ushr>") == 0) {
            if (rhs < 0 || rhs > 63) { *ok = 0; return 0; }
            lhs = (int64_t)(((uint64_t)lhs) >> (unsigned)rhs);
        } else if (strcmp(op, "+") == 0) {
            uint64_t ur = (uint64_t)lhs + (uint64_t)rhs;
            int64_t r = (int64_t)ur;
            if (((lhs ^ r) & (rhs ^ r)) < 0) { *ok = 0; return 0; }
            lhs = r;
        } else if (strcmp(op, "-") == 0) {
            uint64_t ur = (uint64_t)lhs - (uint64_t)rhs;
            int64_t r = (int64_t)ur;
            if (((lhs ^ rhs) & (lhs ^ r)) < 0) { *ok = 0; return 0; }
            lhs = r;
        } else if (strcmp(op, "*") == 0) {
            if (lhs == 0 || rhs == 0) {
                lhs = 0;
            } else if ((lhs == -1 && rhs == INT64_MIN) || (rhs == -1 && lhs == INT64_MIN)) {
                *ok = 0; return 0;
            } else {
                uint64_t mag_a = (lhs < 0) ? (0ULL - (uint64_t)lhs) : (uint64_t)lhs;
                uint64_t mag_b = (rhs < 0) ? (0ULL - (uint64_t)rhs) : (uint64_t)rhs;
                int neg = (lhs < 0) != (rhs < 0);
                uint64_t max_mag = neg ? ((uint64_t)INT64_MAX + 1ULL) : (uint64_t)INT64_MAX;
                uint64_t prod;
                if (mag_a > max_mag / mag_b) { *ok = 0; return 0; }
                prod = mag_a * mag_b;
                lhs = neg ? (prod == (uint64_t)INT64_MAX + 1ULL ? INT64_MIN : -(int64_t)prod) : (int64_t)prod;
            }
        } else if (strcmp(op, "<idiv>") == 0 || (strcmp(op, "%") == 0 && u->numeric_classic)) {
            if (rhs == 0 || (lhs == INT64_MIN && rhs == -1)) { *ok = 0; return 0; }
            lhs = lhs / rhs;
        } else if (strcmp(op, "%") == 0 || strcmp(op, "//") == 0 ||
                   strcmp(op, "<mod>") == 0 || strcmp(op, "<rem>") == 0) {
            if (rhs == 0) { *ok = 0; return 0; }
            if (lhs == INT64_MIN && rhs == -1) lhs = 0;
            else lhs = lhs % rhs;
        } else {
            *ok = 0;
            return 0;
        }
    }
    return lhs;
}

static int64_t eval_int_const(RxcBody *b, size_t first, size_t last, int *ok, int depth) {
    size_t cur = first;
    int64_t v;
    *ok = 0;
    if (depth > 16 || first >= last) return 0;
    v = eval_int_const_bin(b, &cur, last, 1, ok, depth);
    if (!*ok || cur != last) { *ok = 0; return 0; }
    return v;
}

static RxcVal eval_shared_const(RxcBody *b, size_t first_tok, int declaring) {
    RxcUnit *u = b->u;
    char *key = rxc_arena_printf(&u->arena, "%u", (unsigned)first_tok);
    size_t last;
    const char *wanted = "";
    RxcBuf joined;
    RxcVal v;

    if (rxc_map_get(b->bin_const_names, key) > 0) {
        const char *dst;
        if (declaring) return val_void();
        dst = alloc_reg(b);
        emit_inst(b, "load", rxc_arena_printf(&u->arena, "%s,llbbin%u", dst, (unsigned)first_tok));
        return val_rvalue(".binary", dst);
    }

    last = u->tokens[first_tok].end_clause;
    if (u->tokens[first_tok].kind == RXC_TK_NUMBER && first_tok + 1u == last) {
        return eval_number_lit(b, u->tokens[first_tok].text, "");
    }
    {
        int cok = 0;
        int64_t cval = eval_int_const(b, first_tok, last, &cok, 0);
        if (cok) {
            return eval_number_lit(b, format_i64_arena(&u->arena, cval), "");
        }
    }
    if (last > first_tok + 2u && strcmp(u->tokens[last - 2u].text, "as") == 0) {
        wanted = u->tokens[last - 1u].text;
        last -= 2u;
    }
    if (u->tokens[first_tok].kind != RXC_TK_STRING) {
        body_fail(b, "TYPE: expected a constant literal", first_tok);
        return val_invalid();
    }

    rxc_buf_init(&joined);
    if (first_tok + 1u == last) {
        rxc_buf_append_str(&joined, u->tokens[first_tok].raw);
    } else {
        char quote = u->tokens[first_tok].raw[0];
        size_t j;
        for (j = first_tok; j < last; j++) {
            const char *part = u->tokens[j].raw;
            size_t plen = strlen(part);
            if (u->tokens[j].kind != RXC_TK_STRING || part[0] != quote) {
                rxc_buf_free(&joined);
                body_fail(b, "TYPE: invalid literal continuation", j);
                return val_invalid();
            }
            if (j + 1u < last) {
                if (part[plen - 1u] != quote) {
                    rxc_buf_free(&joined);
                    body_fail(b, "TYPE: misplaced radix suffix", j);
                    return val_invalid();
                }
                plen--;
            }
            if (j > first_tok) {
                part++;
                plen--;
            }
            rxc_buf_append_mem(&joined, part, plen);
        }
    }

    v = eval_string_lit(b, joined.data ? joined.data : "''", wanted, first_tok);
    rxc_buf_free(&joined);
    if (!v.valid) return val_invalid();
    if (strcmp(v.type, ".void") == 0) {
        const char *dst;
        if (declaring || u->error) return val_void();
        dst = alloc_reg(b);
        emit_inst(b, "load", rxc_arena_printf(&u->arena, "%s,llbbin%u", dst, (unsigned)first_tok));
        return val_rvalue(".binary", dst);
    }
    if (wanted[0] != '\0') return convert_val(b, v, wanted, 1);
    return v;
}

static int has_prop_boot(RxcUnit *u, const char *t) {
    size_t tlen;
    if (!t || !*t) return 0;
    tlen = strlen(t);
    if ((tlen >= 2u && strcmp(t + tlen - 2u, "[]") == 0) ||
        is_simple_type(t) || strcmp(t, ".object") == 0 ||
        strcmp(t, ".void") == 0 || strncmp(t, "reference ", 10u) == 0) {
        return 0;
    }
    return rxc_unit_lookup_proc(u, "get", t) != 0 || rxc_unit_lookup_proc(u, "set", t) != 0;
}

static RxcVal make_prop_place(RxcBody *b, RxcVal receiver, RxcVal key_val, int has_key) {
    const char *t = receiver.type;
    int pget = rxc_unit_lookup_proc(b->u, "get", t);
    int pset = rxc_unit_lookup_proc(b->u, "set", t);
    const char *val_type = ".string";
    const char *rslot;
    RxcVal kv = val_invalid();
    RxcVal p;

    if (pget < 0) {
        (void)resolve_proc_at(b, "get", t, b->pos > 1u ? b->pos - 1u : 1u);
        return val_invalid();
    }
    if (pset < 0) {
        (void)resolve_proc_at(b, "set", t, b->pos > 1u ? b->pos - 1u : 1u);
        return val_invalid();
    }
    if (has_key && pget > 0) {
        val_type = b->u->procs[pget].result;
    } else if (pset > 0 && b->u->procs[pset].argc >= 2u) {
        val_type = b->u->params[b->u->procs[pset].param_base + 2u].type;
    } else {
        body_fail(b, "TYPE: expected method invocation", b->pos > 1u ? b->pos - 1u : 1u);
        return val_invalid();
    }

    if (!receiver.is_place || receiver.is_prop) {
        RxcVal rv = read_value(b, receiver);
        if (b->u->error || !rv.valid) return val_invalid();
        rslot = alloc_reg(b);
        emit_inst(b, transport_op(t), rxc_arena_printf(&b->u->arena, "%s,%s", rslot, rv.reg));
    } else {
        rslot = address_slot(b, receiver);
        if (b->u->error) return val_invalid();
    }

    if (has_key) {
        kv = read_value(b, key_val);
        if (b->u->error || !kv.valid) return val_invalid();
    }

    p = val_invalid();
    p.valid = 1;
    p.is_place = 1;
    p.is_prop = 1;
    p.prop_has_key = has_key;
    p.type = val_type;
    p.base = rslot;
    p.prop_owner = t;
    p.key = has_key ? kv.reg : "";
    p.prop_key_type = has_key ? kv.type : "";
    return p;
}

static void append_prop_segment(RxcBody *b, size_t *seg_count, int *has_const,
                                RxcBuf *const_buf, RxcVal *key_val,
                                int seg_is_const, const char *seg_str, RxcVal seg_val) {
    (*seg_count)++;
    if (*seg_count == 1u) {
        if (seg_is_const) {
            *has_const = 1;
            rxc_buf_clear(const_buf);
            rxc_buf_append_str(const_buf, seg_str);
        } else {
            *key_val = seg_val;
        }
        return;
    }
    if (*has_const && seg_is_const) {
        rxc_buf_append_ch(const_buf, '.');
        rxc_buf_append_str(const_buf, seg_str);
        return;
    }
    if (*has_const) {
        const char *lreg = alloc_reg(b);
        RxcBuf q;
        rxc_buf_init(&q);
        rxc_append_rxas_quoted(&q, (const unsigned char *)(const_buf->data ? const_buf->data : ""), const_buf->len);
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", lreg, q.data));
        rxc_buf_free(&q);
        *key_val = val_rvalue(".string", lreg);
        *has_const = 0;
    }
    if (seg_is_const) {
        const char *lreg = alloc_reg(b);
        const char *dst = alloc_reg(b);
        char *dot_seg = rxc_arena_printf(&b->u->arena, ".%s", seg_str);
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", lreg, rxc_quote_arena(&b->u->arena, dot_seg)));
        emit_inst(b, "concat", rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, key_val->reg, lreg));
        *key_val = val_rvalue(".string", dst);
    } else {
        const char *dreg = alloc_reg(b);
        const char *t1 = alloc_reg(b);
        const char *dst = alloc_reg(b);
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,\".\"", dreg));
        emit_inst(b, "concat", rxc_arena_printf(&b->u->arena, "%s,%s,%s", t1, key_val->reg, dreg));
        emit_inst(b, "concat", rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, t1, seg_val.reg));
        *key_val = val_rvalue(".string", dst);
    }
}

static RxcVal eval_dotted_prop(RxcBody *b, RxcVal receiver, size_t first_tok) {
    RxcUnit *u = b->u;
    const char *raw0 = u->tokens[first_tok].raw;
    int has_const = 0;
    RxcBuf const_buf;
    RxcVal key_val = val_invalid();
    size_t seg_count = 0;
    size_t cur = first_tok;

    if (strcmp(raw0, ".") == 0) {
        if (!(b->pos < b->stop && cur_tok(b, 0)[0] == '.' &&
              u->tokens[b->pos].first == u->tokens[b->pos - 1u].last)) {
            return make_prop_place(b, receiver, val_invalid(), 0);
        }
    }

    rxc_buf_init(&const_buf);
    for (;;) {
        const char *raw = u->tokens[cur].raw;
        const char *low = u->tokens[cur].text;
        RxcTokKind k = u->tokens[cur].kind;

        if (strcmp(raw, ".") == 0) {
            append_prop_segment(b, &seg_count, &has_const, &const_buf, &key_val, 1, "", val_invalid());
        } else if (k == RXC_TK_NUMBER) {
            append_prop_segment(b, &seg_count, &has_const, &const_buf, &key_val, 1, raw + 1, val_invalid());
        } else {
            const char *rcur = raw + 1;
            const char *lcur = low + 1;
            for (;;) {
                const char *rdot = strchr(rcur, '.');
                const char *ldot = strchr(lcur, '.');
                size_t rlen = rdot ? (size_t)(rdot - rcur) : strlen(rcur);
                size_t llen = ldot ? (size_t)(ldot - lcur) : strlen(lcur);
                char *segraw = rxc_arena_strndup(&u->arena, rcur, rlen);
                char *seglow = rxc_arena_strndup(&u->arena, lcur, llen);
                if (llen == 0) {
                    append_prop_segment(b, &seg_count, &has_const, &const_buf, &key_val, 1, "", val_invalid());
                } else {
                    RxcVal vp = lookup_var(b, seglow);
                    if (vp.valid) {
                        RxcVal sv = convert_val(b, vp, ".string", 0);
                        if (u->error) { rxc_buf_free(&const_buf); return val_invalid(); }
                        append_prop_segment(b, &seg_count, &has_const, &const_buf, &key_val, 0, "", sv);
                    } else {
                        int lit = rxc_unit_shared_constant(u, seglow);
                        if (lit > 0) {
                            RxcVal sv = convert_val(b, eval_shared_const(b, (size_t)lit, 0), ".string", 0);
                            if (u->error) { rxc_buf_free(&const_buf); return val_invalid(); }
                            append_prop_segment(b, &seg_count, &has_const, &const_buf, &key_val, 0, "", sv);
                        } else {
                            if (rxc_map_get(&b->taken_map, seglow) == 0) {
                                maybe_warn_disjoint_boot(b, seglow, cur);
                            }
                            mark_taken_var(b, seglow, cur);
                            append_prop_segment(b, &seg_count, &has_const, &const_buf, &key_val, 1, segraw, val_invalid());
                        }
                    }
                }
                if (!rdot || !ldot) break;
                rcur = rdot + 1;
                lcur = ldot + 1;
            }
        }
        if (u->error) {
            rxc_buf_free(&const_buf);
            return val_invalid();
        }
        if (b->pos >= b->stop) break;
        if (cur_tok(b, 0)[0] != '.' || u->tokens[b->pos].first != u->tokens[b->pos - 1u].last) break;
        if (cur_kind(b, 0) == RXC_TK_TYPE && strcmp(cur_tok(b, 1), "(") == 0) break;
        cur = b->pos;
        b->pos++;
    }

    if (has_const) {
        const char *lreg = alloc_reg(b);
        RxcBuf q;
        rxc_buf_init(&q);
        rxc_append_rxas_quoted(&q, (const unsigned char *)(const_buf.data ? const_buf.data : ""), const_buf.len);
        emit_inst(b, "load", rxc_arena_printf(&u->arena, "%s,%s", lreg, q.data));
        rxc_buf_free(&q);
        key_val = val_rvalue(".string", lreg);
    }
    rxc_buf_free(&const_buf);
    return make_prop_place(b, receiver, key_val, 1);
}

static RxcVal eval_indexed(RxcBody *b, RxcVal base, RxcVal index, int literal_zero) {
    size_t tlen = strlen(base.type);
    long long low = 1, high = 0;
    const char *owner_reg;
    RxcVal ix;

    if (tlen < 2u || strcmp(base.type + tlen - 2u, "[]") != 0) {
        if (has_prop_boot(b->u, base.type)) {
            return make_prop_place(b, base, read_value(b, index), 1);
        }
        body_fail(b, "TYPE: indexing requires an array", 0);
        return val_invalid();
    }
    if (base.is_place && base.place_id > 0) {
        low = b->locals[base.place_id].origin;
        high = b->locals[base.place_id].upper;
    }
    owner_reg = place_or_val_operand(b, base);
    if (literal_zero && low == 1) {
        const char *dst = alloc_reg(b);
        emit_inst(b, "getattrs", rxc_arena_printf(&b->u->arena, "%s,%s", dst, owner_reg));
        return val_rvalue(".int", dst);
    }
    ix = convert_val(b, index, ".int", 0);
    if (b->u->error) return val_invalid();
    if (low != 1) {
        const char *adj = alloc_reg(b);
        long long diff = low - 1;
        if (diff >= 0) {
            emit_inst(b, "isub", rxc_arena_printf(&b->u->arena, "%s,%s,%lld", adj, ix.reg, diff));
        } else {
            emit_inst(b, "iadd", rxc_arena_printf(&b->u->arena, "%s,%s,%lld", adj, ix.reg, -diff));
        }
        ix = val_rvalue(".int", adj);
    }
    if (high > 0) {
        emit_inst(b, "ichkrng", rxc_arena_printf(&b->u->arena, "%s,1,%lld", ix.reg, high));
    } else {
        emit_inst(b, "minattrs", rxc_arena_printf(&b->u->arena, "%s,%s", owner_reg, ix.reg));
    }
    {
        RxcVal pv = val_indirect_place(rxc_arena_strndup(&b->u->arena, base.type, tlen - 2u),
                                       owner_reg, ix.reg, NULL);
        if (base.is_place && base.place_id > 0) pv.place_id = base.place_id;
        return pv;
    }
}

static RxcVal eval_span_expr(RxcBody *b, size_t first_tok, size_t stop_tok, const char *wanted) {
    size_t saved_pos = b->pos;
    size_t saved_stop = b->stop;
    int saved_do = b->in_do_header;
    RxcVal v;
    b->pos = first_tok;
    b->stop = stop_tok;
    b->in_do_header = 0;
    v = eval_expr(b, 1, wanted);
    if (!b->u->error && b->pos != stop_tok) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "SYNTAX: unexpected token %s in expression", cur_tok(b, 0)), b->pos);
        v = val_invalid();
    }
    b->pos = saved_pos;
    b->stop = saved_stop;
    b->in_do_header = saved_do;
    return v;
}

static int is_numeric_intrinsic_type(const char *t) {
    return strcmp(t, ".int") == 0 || strcmp(t, ".boolean") == 0 ||
           strcmp(t, ".float") == 0 || strcmp(t, ".decimal") == 0 ||
           strcmp(t, ".string") == 0;
}

static RxcVal emit_numeric_angle_intrinsic(RxcBody *b, const char *op, size_t at) {
    RxcUnit *u = b->u;
    int saved_do = b->in_do_header;
    int is_minmax = (strcmp(op, "<min>") == 0 || strcmp(op, "<max>") == 0);
    int is_max = (strcmp(op, "<max>") == 0);
    size_t cap = 8u, n = 0, k;
    RxcVal *args;
    const char *t = ".int";
    const char *pre = "i";
    const char *copy_op = "icopy";

    if (!expect_tok(b, "(")) return val_invalid();
    if (strcmp(cur_tok(b, 0), ")") == 0) {
        body_fail(b, rxc_arena_printf(&u->arena, "SYNTAX: %s requires at least one argument", op), at);
        return val_invalid();
    }
    args = (RxcVal *)rxc_arena_alloc(&u->arena, cap * sizeof(RxcVal));
    b->in_do_header = 0;
    for (;;) {
        RxcVal av;
        if (strcmp(cur_tok(b, 0), ",") == 0 || strcmp(cur_tok(b, 0), ")") == 0 || at_boundary(b)) {
            b->in_do_header = saved_do;
            body_fail(b, rxc_arena_printf(&u->arena, "SYNTAX: missing argument for %s", op), at);
            return val_invalid();
        }
        av = eval_expr(b, 1, "");
        if (u->error || !av.valid) {
            b->in_do_header = saved_do;
            return val_invalid();
        }
        if (!is_numeric_intrinsic_type(av.type)) {
            b->in_do_header = saved_do;
            body_fail(b, rxc_arena_printf(&u->arena, "TYPE: %s requires numeric operands", op), at);
            return val_invalid();
        }
        if (strcmp(av.type, ".decimal") == 0) {
            t = ".decimal";
        } else if (strcmp(t, ".decimal") != 0 &&
                   (strcmp(av.type, ".float") == 0 || strcmp(av.type, ".string") == 0)) {
            t = ".float";
        }
        if (n >= cap) {
            size_t ncap = cap * 2u;
            RxcVal *na = (RxcVal *)rxc_arena_alloc(&u->arena, ncap * sizeof(RxcVal));
            memcpy(na, args, n * sizeof(RxcVal));
            args = na;
            cap = ncap;
        }
        args[n++] = av;
        if (!take_tok(b, ",")) break;
        if (!is_minmax) {
            b->in_do_header = saved_do;
            body_fail(b, rxc_arena_printf(&u->arena, "SYNTAX: too many arguments for %s", op), at);
            return val_invalid();
        }
    }
    b->in_do_header = saved_do;
    if (!expect_tok(b, ")")) return val_invalid();

    if (strcmp(t, ".decimal") == 0) { pre = "d"; copy_op = "dcopy"; }
    else if (strcmp(t, ".float") == 0) { pre = "f"; copy_op = "fcopy"; }

    for (k = 0; k < n; k++) {
        args[k] = convert_val(b, args[k], t, 0);
        if (u->error || !args[k].valid) return val_invalid();
    }

    if (is_minmax) {
        const char *rOut = alloc_reg(b);
        const char *rCond = (n > 1u || strcmp(t, ".float") == 0) ? alloc_reg(b) : NULL;
        if (strcmp(t, ".float") == 0) {
            for (k = 0; k < n; k++) {
                int ok_lbl = alloc_lbl(b);
                emit_inst(b, "fne", rxc_arena_printf(&u->arena, "%s,%s,%s", rCond, args[k].reg, args[k].reg));
                emit_inst(b, "brf", rxc_arena_printf(&u->arena, "lbl%d,%s", ok_lbl, rCond));
                emit_inst(b, "signal", rxc_arena_printf(&u->arena, "\"INVALID_ARGUMENTS\",\"%s does not accept NaN\"", op));
                emit_mark(b, ok_lbl);
            }
        }
        emit_inst(b, copy_op, rxc_arena_printf(&u->arena, "%s,%s", rOut, args[0].reg));
        for (k = 1u; k < n; k++) {
            int skip_lbl = alloc_lbl(b);
            emit_inst(b, rxc_arena_printf(&u->arena, "%s%s", pre, is_max ? "gt" : "lt"),
                      rxc_arena_printf(&u->arena, "%s,%s,%s", rCond, args[k].reg, rOut));
            emit_inst(b, "brf", rxc_arena_printf(&u->arena, "lbl%d,%s", skip_lbl, rCond));
            emit_inst(b, copy_op, rxc_arena_printf(&u->arena, "%s,%s", rOut, args[k].reg));
            emit_mark(b, skip_lbl);
        }
        return val_rvalue(t, rOut);
    }

    if (strcmp(op, "<sign>") == 0) {
        const char *rOut = alloc_reg(b);
        const char *rCond = alloc_reg(b);
        int done_lbl = alloc_lbl(b);
        RxcVal zlit = (strcmp(t, ".decimal") == 0) ? eval_number_lit(b, "0d", ".decimal")
                    : (strcmp(t, ".float") == 0) ? eval_number_lit(b, "0.0", ".float")
                    : eval_number_lit(b, "0", ".int");
        if (strcmp(t, ".float") == 0) {
            int ok_lbl = alloc_lbl(b);
            emit_inst(b, "fne", rxc_arena_printf(&u->arena, "%s,%s,%s", rCond, args[0].reg, args[0].reg));
            emit_inst(b, "brf", rxc_arena_printf(&u->arena, "lbl%d,%s", ok_lbl, rCond));
            emit_inst(b, "signal", "\"INVALID_ARGUMENTS\",\"<sign> does not accept NaN\"");
            emit_mark(b, ok_lbl);
        }
        emit_inst(b, "load", rxc_arena_printf(&u->arena, "%s,0", rOut));
        emit_inst(b, rxc_arena_printf(&u->arena, "%seq", pre),
                  rxc_arena_printf(&u->arena, "%s,%s,%s", rCond, args[0].reg, zlit.reg));
        emit_inst(b, "brt", rxc_arena_printf(&u->arena, "lbl%d,%s", done_lbl, rCond));
        emit_inst(b, rxc_arena_printf(&u->arena, "%slt", pre),
                  rxc_arena_printf(&u->arena, "%s,%s,%s", rCond, args[0].reg, zlit.reg));
        emit_inst(b, "load", rxc_arena_printf(&u->arena, "%s,1", rOut));
        emit_inst(b, "brf", rxc_arena_printf(&u->arena, "lbl%d,%s", done_lbl, rCond));
        emit_inst(b, "load", rxc_arena_printf(&u->arena, "%s,-1", rOut));
        emit_mark(b, done_lbl);
        return val_rvalue(".int", rOut);
    }

    {
        const char *rOut = alloc_reg(b);
        const char *rCond = alloc_reg(b);
        int pos_lbl = alloc_lbl(b);
        int done_lbl = alloc_lbl(b);
        if (strcmp(t, ".int") == 0) {
            const char *rMin = alloc_reg(b);
            int ok_lbl = alloc_lbl(b);
            emit_inst(b, "load", rxc_arena_printf(&u->arena, "%s,-9223372036854775807", rMin));
            emit_inst(b, "isub", rxc_arena_printf(&u->arena, "%s,%s,1", rMin, rMin));
            emit_inst(b, "ieq", rxc_arena_printf(&u->arena, "%s,%s,%s", rCond, args[0].reg, rMin));
            emit_inst(b, "brf", rxc_arena_printf(&u->arena, "lbl%d,%s", ok_lbl, rCond));
            emit_inst(b, "signal", "\"OVERFLOW_UNDERFLOW\",\"<abs> cannot represent abs(INT64_MIN)\"");
            emit_mark(b, ok_lbl);
            emit_inst(b, "ilt", rxc_arena_printf(&u->arena, "%s,%s,0", rCond, args[0].reg));
            emit_inst(b, "brf", rxc_arena_printf(&u->arena, "lbl%d,%s", pos_lbl, rCond));
            emit_inst(b, "isub", rxc_arena_printf(&u->arena, "%s,0,%s", rOut, args[0].reg));
            emit_jump(b, done_lbl);
            emit_mark(b, pos_lbl);
            emit_inst(b, "icopy", rxc_arena_printf(&u->arena, "%s,%s", rOut, args[0].reg));
            emit_mark(b, done_lbl);
        } else {
            RxcVal zlit = (strcmp(t, ".decimal") == 0) ? eval_number_lit(b, "0d", ".decimal")
                                                       : eval_number_lit(b, "0.0", ".float");
            emit_inst(b, rxc_arena_printf(&u->arena, "%slte", pre),
                      rxc_arena_printf(&u->arena, "%s,%s,%s", rCond, args[0].reg, zlit.reg));
            emit_inst(b, "brf", rxc_arena_printf(&u->arena, "lbl%d,%s", pos_lbl, rCond));
            emit_inst(b, rxc_arena_printf(&u->arena, "%ssub", pre),
                      rxc_arena_printf(&u->arena, "%s,%s,%s", rOut, zlit.reg, args[0].reg));
            emit_jump(b, done_lbl);
            emit_mark(b, pos_lbl);
            emit_inst(b, copy_op, rxc_arena_printf(&u->arena, "%s,%s", rOut, args[0].reg));
            emit_mark(b, done_lbl);
        }
        return val_rvalue(t, rOut);
    }
}

static RxcVal emit_invoke_ex(RxcBody *b, const char *name, const char *owner_in,
                             RxcVal receiver, int has_recv, int parens, int discard_result) {
    RxcUnit *u = b->u;
    size_t before = b->nborrows;
    size_t call_tok = b->pos > 1u ? b->pos - 1u : 1u;
    const char *owner = owner_in ? owner_in : "";
    size_t id = 0;
    const RxcProc *pr;
    size_t shift = 0;
    size_t max_args = 64u;
    const char **arg_regs;
    int *arg_is_expose;
    int *arg_is_omitted;
    const char **arg_types;
    size_t i = 0, total_k, nfixed, k;
    int variadic, more, has_hole = 0, use_window;
    int saved_do = b->in_do_header;
    const char *ret_reg;
    (void)discard_result;

    if (owner[0] == '\0' && b->owner[0] != '\0') {
        id = resolve_proc_at(b, name, b->owner, call_tok);
        if (id > 0) {
            owner = b->owner;
            receiver = b->receiver;
            has_recv = 1;
        } else if (u->error) {
            return val_invalid();
        }
    }
    if (id == 0) id = resolve_proc_at(b, name, owner, call_tok);
    if (u->error) return val_invalid();
    if (id == 0) {
        body_fail(b, rxc_arena_printf(&u->arena, "CALL: unknown routine %s%s", owner, name), call_tok);
        return val_invalid();
    }
    pr = &u->procs[id];
    if (pr->role == RXC_ROLE_INIT) {
        body_fail(b, "CALL: initialiser cannot be called", call_tok);
        return val_invalid();
    }
    if (parens) {
        if (!expect_tok(b, "(")) return val_invalid();
        b->in_do_header = 0;
    }

    nfixed = pr->argc;
    variadic = pr->is_vararg;
    if (nfixed + 16u > max_args) max_args = nfixed + 32u;
    arg_regs = (const char **)calloc(max_args, sizeof(const char *));
    arg_is_expose = (int *)calloc(max_args, sizeof(int));
    arg_is_omitted = (int *)calloc(max_args, sizeof(int));
    arg_types = (const char **)calloc(max_args, sizeof(const char *));
    if (!arg_regs || !arg_is_expose || !arg_is_omitted || !arg_types) {
        RX_PANIC_OOM("emit_invoke", max_args, "call args");
    }

    if (has_recv) {
        const char *rslot;
        shift = 1u;
        if (!receiver.is_place || receiver.is_prop) {
            RxcVal rv = read_value(b, receiver);
            if (u->error || !rv.valid) goto fail_free;
            rslot = alloc_reg(b);
            emit_inst(b, transport_op(owner), rxc_arena_printf(&u->arena, "%s,%s", rslot, rv.reg));
        } else {
            rslot = address_slot(b, receiver);
        }
        arg_regs[1] = rslot;
        arg_is_expose[1] = 1;
        arg_is_omitted[1] = 0;
        arg_types[1] = owner;
    }

    more = 1;
    if ((parens && strcmp(cur_tok(b, 0), ")") == 0) || (!parens && at_boundary(b))) {
        more = 0;
    }

    while (more && !u->error) {
        size_t j, formal_idx;
        const RxcParam *fp;
        i++;
        j = i + shift;
        if (j + 2u >= max_args) {
            size_t nmax = max_args * 2u;
            arg_regs = (const char **)realloc((void *)arg_regs, nmax * sizeof(const char *));
            arg_is_expose = (int *)realloc(arg_is_expose, nmax * sizeof(int));
            arg_is_omitted = (int *)realloc(arg_is_omitted, nmax * sizeof(int));
            arg_types = (const char **)realloc((void *)arg_types, nmax * sizeof(const char *));
            if (!arg_regs || !arg_is_expose || !arg_is_omitted || !arg_types) {
                RX_PANIC_OOM("emit_invoke", nmax, "call args grow");
            }
            memset((void *)(arg_regs + max_args), 0, (nmax - max_args) * sizeof(const char *));
            memset(arg_is_expose + max_args, 0, (nmax - max_args) * sizeof(int));
            memset(arg_is_omitted + max_args, 0, (nmax - max_args) * sizeof(int));
            memset((void *)(arg_types + max_args), 0, (nmax - max_args) * sizeof(const char *));
            max_args = nmax;
        }
        if (i > nfixed && !variadic) {
            body_fail(b, rxc_arena_printf(&u->arena, "CALL: too many arguments for %s", name), 0);
            goto fail_free;
        }
        formal_idx = (i > nfixed) ? (nfixed + 1u) : i;
        fp = &u->params[pr->param_base + formal_idx];

        if (strcmp(cur_tok(b, 0), ",") == 0 ||
            (parens && strcmp(cur_tok(b, 0), ")") == 0) ||
            (!parens && at_boundary(b))) {
            if (i > nfixed) {
                body_fail(b, rxc_arena_printf(&u->arena, "CALL: missing variadic argument for %s", name), 0);
                goto fail_free;
            }
            if (!fp->is_optional) {
                body_fail(b, rxc_arena_printf(&u->arena, "CALL: missing required argument for %s", name), 0);
                goto fail_free;
            }
            arg_is_omitted[j] = 1;
            has_hole = 1;
        } else {
            RxcVal actual = eval_expr(b, 1, fp->type);
            if (u->error || !actual.valid) goto fail_free;
            if (fp->is_exposed) {
                if (strcmp(rxc_unit_actualtype(u, actual.type, ""), rxc_unit_actualtype(u, fp->type, "")) != 0 &&
                    strcmp(fp->type, ".unknown") != 0) {
                    body_fail(b, rxc_arena_printf(&u->arena, "TYPE: exposed argument requires %s", fp->type), 0);
                    goto fail_free;
                }
                if (!actual.is_place && i <= nfixed) {
                    const char *tmp = alloc_reg(b);
                    emit_inst(b, transport_op(actual.type), rxc_arena_printf(&u->arena, "%s,%s", tmp, actual.reg));
                    arg_regs[j] = tmp;
                } else {
                    arg_regs[j] = address_slot(b, actual);
                    if (u->error) goto fail_free;
                }
                arg_is_expose[j] = 1;
                arg_types[j] = fp->type;
            } else {
                RxcVal cv = convert_val(b, actual, fp->type, 0);
                if (u->error || !cv.valid) goto fail_free;
                arg_regs[j] = cv.reg;
                arg_is_expose[j] = 0;
                arg_types[j] = fp->type;
            }
        }
        more = take_tok(b, ",");
    }

    for (k = i + 1u; k <= nfixed; k++) {
        const RxcParam *fp = &u->params[pr->param_base + k];
        if (!fp->is_optional) {
            body_fail(b, rxc_arena_printf(&u->arena, "CALL: missing argument %s for %s", fp->name, name), 0);
            goto fail_free;
        }
        arg_is_omitted[k + shift] = 1;
        has_hole = 1;
    }

    b->in_do_header = saved_do;
    if (parens && !expect_tok(b, ")")) goto fail_free;
    if (u->error) goto fail_free;

    total_k = ((i > nfixed) ? i : nfixed) + shift;
    use_window = (total_k > 4u || has_hole || variadic || pr->is_abstract);
    ret_reg = alloc_reg(b);

    if (!use_window) {
        if (total_k == 0) {
            emit_inst(b, "call", rxc_arena_printf(&u->arena, "%s,%s()", ret_reg, pr->symbol));
        } else {
            RxcBuf cargs;
            rxc_buf_init(&cargs);
            rxc_buf_printf(&cargs, "%s,%s()", ret_reg, pr->symbol);
            for (k = 1; k <= total_k; k++) {
                const char *r = arg_regs[k];
                if (arg_is_expose[k]) {
                    /* REGTP_VAL (256) clears REGTP_NOTSYM (512) without wiping library/user status bands */
                    emit_inst(b, "setflags", rxc_arena_printf(&u->arena, "%s,256", r));
                } else {
                    /* Fresh value copy so setflags never mutates a live local/formal or duplicate arg */
                    const char *vtmp = alloc_reg(b);
                    emit_inst(b, transport_op(arg_types[k]), rxc_arena_printf(&u->arena, "%s,%s", vtmp, r));
                    emit_inst(b, "setflags", rxc_arena_printf(&u->arena, "%s,768", vtmp));
                    r = vtmp;
                }
                rxc_buf_printf(&cargs, ",%s", r);
            }
            emit_inst(b, rxc_arena_printf(&u->arena, "call%u", (unsigned)total_k), cargs.data);
            rxc_buf_free(&cargs);
        }
    } else {
        /* Reserve a contiguous disjoint call window r_base .. r_(base + total_k) */
        int wbase = b->next_reg;
        int *wlinked = (int *)calloc(total_k + 2u, sizeof(int));
        const char *base_reg = rxc_arena_printf(&u->arena, "r%d", wbase);
        if (!wlinked) RX_PANIC_OOM("emit_invoke", total_k + 2u, "wlinked");
        b->next_reg += (int)(total_k + 1u);

        emit_inst(b, "load", rxc_arena_printf(&u->arena, "%s,%u", base_reg, (unsigned)total_k));
        for (k = 1; k <= total_k; k++) {
            const char *cell = rxc_arena_printf(&u->arena, "r%d", wbase + (int)k);
            if (arg_is_omitted[k]) {
                emit_inst(b, "null", cell);
                emit_inst(b, "setflags", rxc_arena_printf(&u->arena, "%s,512", cell));
            } else if (arg_is_expose[k]) {
                emit_inst(b, "link", rxc_arena_printf(&u->arena, "%s,%s", cell, arg_regs[k]));
                emit_inst(b, "setflags", rxc_arena_printf(&u->arena, "%s,256", cell));
                wlinked[k] = 1;
            } else {
                emit_inst(b, transport_op(arg_types[k]), rxc_arena_printf(&u->arena, "%s,%s", cell, arg_regs[k]));
                emit_inst(b, "setflags", rxc_arena_printf(&u->arena, "%s,768", cell));
            }
        }

        if (pr->is_abstract && has_recv) {
            const char *desc = rxc_arena_printf(&u->arena, "rxsig1|%s|%s|%s",
                                                name, pr->wire_result, pr->wire_args);
            const char *treg = alloc_reg(b);
            emit_inst(b, "resolvemethod",
                      rxc_arena_printf(&u->arena, "%s,%s,%s",
                                       treg, arg_regs[1], rxc_quote_arena(&u->arena, desc)));
            emit_inst(b, "dcall", rxc_arena_printf(&u->arena, "%s,%s,%s", ret_reg, treg, base_reg));
        } else if (pr->is_abstract) {
            const char *cid = rxc_unit_classid(u, owner);
            const char *sel = (strcmp(name, "*") == 0)
                ? cid
                : rxc_arena_printf(&u->arena, "%s..%s", cid, name);
            const char *desc = rxc_arena_printf(&u->arena, "rxsig1|%s|%s|%s",
                                                sel, pr->wire_result, pr->wire_args);
            const char *treg = alloc_reg(b);
            emit_inst(b, "resolvefactory",
                      rxc_arena_printf(&u->arena, "%s,%s,%s",
                                       treg, rxc_quote_arena(&u->arena, desc), base_reg));
            emit_inst(b, "dcall", rxc_arena_printf(&u->arena, "%s,%s,%s", ret_reg, treg, base_reg));
        } else {
            emit_inst(b, "call", rxc_arena_printf(&u->arena, "%s,%s(),%s", ret_reg, pr->symbol, base_reg));
        }

        for (k = 1; k <= total_k; k++) {
            if (wlinked[k]) {
                emit_inst(b, "unlink", rxc_arena_printf(&u->arena, "r%d", wbase + (int)k));
            }
        }
        free(wlinked);
    }

    retire_borrows(b, before);
    free((void *)arg_regs);
    free(arg_is_expose);
    free(arg_is_omitted);
    free((void *)arg_types);

    if (strcmp(pr->result, ".void") == 0) return val_void();
    return val_rvalue(pr->result, ret_reg);

fail_free:
    b->in_do_header = saved_do;
    free((void *)arg_regs);
    free(arg_is_expose);
    free(arg_is_omitted);
    free((void *)arg_types);
    return val_invalid();
}

static RxcVal emit_invoke(RxcBody *b, const char *name, const char *owner_in,
                          RxcVal receiver, int has_recv, int parens) {
    return emit_invoke_ex(b, name, owner_in, receiver, has_recv, parens, 0);
}

static RxcVal eval_postfix(RxcBody *b, RxcVal x) {
    while (!b->u->error && b->pos < b->stop && x.valid) {
        if (take_tok(b, "[")) {
            int saved_do = b->in_do_header;
            int zero = (strcmp(cur_tok(b, 0), "0") == 0 && strcmp(cur_tok(b, 1), "]") == 0);
            RxcVal idx;
            b->in_do_header = 0;
            idx = eval_expr(b, 1, ".int");
            b->in_do_header = saved_do;
            if (take_tok(b, ",")) {
                body_fail(b, "PROFILE: multi-dimensional arrays are outside Level B", 0);
                return val_invalid();
            }
            if (!expect_tok(b, "]")) return val_invalid();
            x = eval_indexed(b, x, idx, zero);
        } else if (cur_tok(b, 0)[0] == '.' &&
                   b->u->tokens[b->pos].first == b->u->tokens[b->pos - 1u].last) {
            size_t tokat = b->pos;
            const char *sub = cur_tok(b, 0) + 1;
            RxcTokKind kind = cur_kind(b, 0);
            size_t tlen = strlen(x.type);
            b->pos++;
            if (tlen >= 2u && strcmp(x.type + tlen - 2u, "[]") == 0) {
                if (kind == RXC_TK_NUMBER) {
                    RxcVal nval = eval_number_lit(b, sub, ".int");
                    x = eval_indexed(b, x, nval, strcmp(sub, "0") == 0);
                } else if (strcmp(cur_tok(b, 0), "(") == 0) {
                    if (strcmp(sub, "append") == 0 || strcmp(sub, "insert") == 0 ||
                        strcmp(sub, "remove") == 0 || strcmp(sub, "clear") == 0) {
                        body_fail(b, "PROFILE: mutating array methods are outside Level B", tokat);
                        return val_invalid();
                    }
                    x = emit_invoke(b, sub, x.type, x, 1, 1);
                } else {
                    RxcVal sv;
                    if (sub[0] == '\0') {
                        body_fail(b, "NAME: missing array subscript", tokat);
                        return val_invalid();
                    }
                    sv = lookup_var(b, sub);
                    if (!sv.valid) {
                        body_fail(b, rxc_arena_printf(&b->u->arena, "NAME: unknown array subscript %s", sub),
                                  tokat);
                        return val_invalid();
                    }
                    x = eval_indexed(b, x, sv, 0);
                }
            } else if (kind != RXC_TK_NUMBER && sub[0] != '\0' && strcmp(cur_tok(b, 0), "(") == 0) {
                x = emit_invoke(b, sub, x.type, x, 1, 1);
            } else if (has_prop_boot(b->u, x.type)) {
                x = eval_dotted_prop(b, x, tokat);
            } else {
                body_fail(b, "TYPE: expected method invocation", tokat);
                return val_invalid();
            }
        } else {
            break;
        }
    }
    return x;
}

static RxcVal eval_typename(RxcBody *b, const char *raw_t) {
    const char *t = rxc_unit_actualtype(b->u, raw_t, "");
    const char *mname = "*";
    if (strcmp(cur_tok(b, 0), "[") == 0) {
        b->pos++;
        take_tok(b, "*");
        if (!expect_tok(b, "]")) return val_invalid();
        return emit_initial_value(b, rxc_arena_printf(&b->u->arena, "%s[]", t));
    }
    if (cur_tok(b, 0)[0] == '.' && strcmp(cur_tok(b, 1), "(") == 0) {
        mname = cur_tok(b, 0) + 1;
        b->pos++;
    }
    if (strcmp(cur_tok(b, 0), "(") == 0) {
        if (is_simple_type(t) || strcmp(t, ".object") == 0) {
            int saved_do = b->in_do_header;
            RxcVal inner;
            b->pos++;
            if (take_tok(b, ")")) return emit_initial_value(b, t);
            b->in_do_header = 0;
            inner = eval_expr(b, 1, t);
            b->in_do_header = saved_do;
            if (!expect_tok(b, ")")) return val_invalid();
            return convert_val(b, inner, t, 1);
        }
        if (strcmp(mname, "*") == 0 && !rxc_unit_known_type(b->u, t) &&
            raw_t[0] == '.' && strstr(raw_t + 1, "..") != NULL) {
            if (rxc_unit_lookup_proc(b->u, raw_t + 1, "") != 0) {
                return emit_invoke(b, raw_t + 1, "", val_invalid(), 0, 1);
            }
        }
        return emit_invoke(b, mname, t, val_invalid(), 0, 1);
    }
    return emit_initial_value(b, t);
}

static RxcVal eval_variadic_arg(RxcBody *b, int writing) {
    const RxcProc *pr = &b->u->procs[b->proc_id];
    const char *stop_delim = ")";
    size_t n = pr->argc;
    size_t shift = n + (size_t)(b->role == RXC_ROLE_METHOD ? 1 : 0);
    const char *cnt_reg = alloc_reg(b);
    RxcVal idx;

    if (take_tok(b, "[")) stop_delim = "]";
    else if (!expect_tok(b, "(")) return val_invalid();

    if (pr->is_vararg) {
        emit_inst(b, "icopy", rxc_arena_printf(&b->u->arena, "%s,a0", cnt_reg));
        if (shift > 0) {
            emit_inst(b, "isub", rxc_arena_printf(&b->u->arena, "%s,%s,%u", cnt_reg, cnt_reg, (unsigned)shift));
        }
    } else {
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,0", cnt_reg));
    }

    if (take_tok(b, stop_delim)) return val_rvalue(".int", cnt_reg);
    if (strcmp(cur_tok(b, 0), "0") == 0 && strcmp(cur_tok(b, 1), stop_delim) == 0) {
        b->pos += 2u;
        return val_rvalue(".int", cnt_reg);
    }

    idx = convert_val(b, eval_expr(b, 1, ".int"), ".int", 0);
    if (b->u->error) return val_invalid();

    if (take_tok(b, ",")) {
        const char *mode = cur_tok(b, 0);
        char probe;
        const char *ok_reg;
        b->pos++;
        if (mode[0] == '"' || mode[0] == '\'') mode++;
        probe = (char)rxc_ascii_lower((unsigned char)mode[0]);
        if (probe != 'e' && probe != 'o') {
            body_fail(b, "ARG: expected E or O probe", b->pos - 1u);
            return val_invalid();
        }
        if (!expect_tok(b, ")")) return val_invalid();
        ok_reg = alloc_reg(b);
        emit_inst(b, "igte", rxc_arena_printf(&b->u->arena, "%s,%s,%s", ok_reg, cnt_reg, idx.reg));
        if (probe == 'o') {
            emit_inst(b, "not", rxc_arena_printf(&b->u->arena, "%s,%s", ok_reg, ok_reg));
        }
        return val_rvalue(".boolean", ok_reg);
    }

    if (!expect_tok(b, stop_delim)) return val_invalid();
    if (!pr->is_vararg) {
        body_fail(b, "ARG: variadic arguments required", 0);
        return val_invalid();
    }

    {
        const RxcParam *vp = &b->u->params[pr->param_base + n + 1u];
        const char *s = alloc_reg(b);
        emit_inst(b, "ichkrng", rxc_arena_printf(&b->u->arena, "%s,1,%s", idx.reg, cnt_reg));
        emit_inst(b, "linkarg", rxc_arena_printf(&b->u->arena, "%s,%s,%u", s, idx.reg, (unsigned)shift));
        if (writing || vp->is_exposed) {
            if (b->nborrows < 518u) b->borrows[b->nborrows++] = s;
            return val_reg_place(vp->type, s, 0);
        }
        {
            const char *res = alloc_reg(b);
            emit_inst(b, transport_op(vp->type), rxc_arena_printf(&b->u->arena, "%s,%s", res, s));
            emit_inst(b, "unlink", s);
            return val_rvalue(vp->type, res);
        }
    }
}

static int binary_place_reads_direct(const RxcBody *b, RxcVal x, const char *code) {
    if (!x.is_place) return 0;
    if (x.reg[0] != '\0') return 1;
    if (x.key[0] == '\0' && (!x.attr || x.attr->slot == 0) &&
        (!x.attr || x.attr->view_kind != RXC_VIEW_FLAGS)) {
        return 1;
    }
    return b->nsignals == 0 || (code && strcmp(code, "blen") == 0);
}

static RxcVal emit_binary_read(RxcBody *b, const char *code, const char *ret_t, RxcVal x, const char *idx_reg) {
    const char *dst = alloc_reg(b);
    if (binary_place_reads_direct(b, x, code)) {
        size_t before = b->nborrows;
        const char *op = place_or_val_operand(b, x);
        if (idx_reg && idx_reg[0]) {
            emit_inst(b, code, rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, op, idx_reg));
        } else {
            emit_inst(b, code, rxc_arena_printf(&b->u->arena, "%s,%s", dst, op));
        }
        retire_borrows(b, before);
        return val_rvalue(ret_t, dst);
    }
    {
        RxcVal v = read_value(b, x);
        if (idx_reg && idx_reg[0]) {
            emit_inst(b, code, rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, v.reg, idx_reg));
        } else {
            emit_inst(b, code, rxc_arena_printf(&b->u->arena, "%s,%s", dst, v.reg));
        }
        if (x.is_place) emit_inst(b, "null", v.reg);
        return val_rvalue(ret_t, dst);
    }
}

static RxcVal eval_binary_access(RxcBody *b, const char *op, int writing) {
    RxcVal index, count = val_invalid(), x;
    int has_count = 0;
    const char *t = ".int";
    const char *code = "";
    const char *suffix = "";
    const char *pre = "b";

    if (!expect_tok(b, "(")) return val_invalid();
    index = convert_val(b, eval_expr(b, 1, ".int"), ".int", 0);
    if (take_tok(b, ",")) {
        count = convert_val(b, eval_expr(b, 1, ".int"), ".int", 0);
        has_count = 1;
    }
    if (!expect_tok(b, ")")) return val_invalid();
    if (b->pos >= b->stop) {
        body_fail(b, "SYNTAX: expected a binary operand", 0);
        return val_invalid();
    }
    x = eval_expr(b, 13, ".binary");
    if (b->u->error || !x.valid) return val_invalid();
    if (strcmp(x.type, ".binary") != 0) {
        body_fail(b, "TYPE: binary access requires a binary value", 0);
        return val_invalid();
    }

    if (strncmp(op, "<packed..", 9u) == 0) {
        pre = "p";
        if (strcmp(op, "<packed..int>") == 0) suffix = "i";
        else if (strcmp(op, "<packed..float>") == 0) { t = ".float"; suffix = "f"; }
        else { body_fail(b, "TYPE: unknown packed field type", 0); return val_invalid(); }
    } else {
        size_t olen = strlen(op);
        suffix = rxc_arena_strndup(&b->u->arena, op + 5u, olen - 6u);
        if (strcmp(suffix, "int") == 0) suffix = "i64";
        else if (strcmp(suffix, "float") == 0) suffix = "f64";

        if (strcmp(suffix, "binary") == 0) {
            t = ".binary";
            code = writing ? "bupdate" : "bslice";
            if ((has_count == 0) == (writing == 0)) {
                body_fail(b, "TYPE: binary slice reads require a length and writes omit it", 0);
                return val_invalid();
            }
        } else if (strcmp(suffix, "string") == 0) {
            t = ".string";
            suffix = "s";
        } else if (strcmp(suffix, "f32") == 0 || strcmp(suffix, "f64") == 0) {
            t = ".float";
        } else if (strcmp(suffix, "u8") == 0 || strcmp(suffix, "u16") == 0 ||
                   strcmp(suffix, "u32") == 0 || strcmp(suffix, "i8") == 0 ||
                   strcmp(suffix, "i16") == 0 || strcmp(suffix, "i32") == 0 ||
                   strcmp(suffix, "i64") == 0) {
            /* valid integer width */
        } else {
            body_fail(b, "TYPE: unknown encoded field type", 0);
            return val_invalid();
        }
    }

    if (has_count) {
        const char *slice_reg;
        if (writing || (strcmp(t, ".binary") != 0 && strcmp(t, ".string") != 0)) {
            body_fail(b, "TYPE: length requires a binary or string read", 0);
            return val_invalid();
        }
        if (binary_place_reads_direct(b, x, "bslice")) {
            size_t before = b->nborrows;
            const char *base_op = place_or_val_operand(b, x);
            emit_inst(b, "bcheckrange", rxc_arena_printf(&b->u->arena, "%s,%s,%s", base_op, index.reg, count.reg));
            slice_reg = alloc_reg(b);
            emit_inst(b, "bslice", rxc_arena_printf(&b->u->arena, "%s,%s,%s,%s", slice_reg, base_op, index.reg, count.reg));
            retire_borrows(b, before);
        } else {
            RxcVal base = read_value(b, x);
            emit_inst(b, "bcheckrange", rxc_arena_printf(&b->u->arena, "%s,%s,%s", base.reg, index.reg, count.reg));
            slice_reg = alloc_reg(b);
            emit_inst(b, "bslice", rxc_arena_printf(&b->u->arena, "%s,%s,%s,%s", slice_reg, base.reg, index.reg, count.reg));
            if (x.is_place) emit_inst(b, "null", base.reg);
        }
        return convert_val(b, val_rvalue(".binary", slice_reg), t, 1);
    }

    if (writing) {
        RxcVal v;
        const char *op_reg;
        if (!x.is_place) {
            body_fail(b, "TYPE: binary write requires storage", 0);
            return val_invalid();
        }
        if (!expect_tok(b, "=")) return val_invalid();
        v = convert_val(b, eval_expr(b, 1, t), t, 0);
        if (b->u->error || !v.valid) return val_invalid();
        if (code[0] == '\0') code = rxc_arena_printf(&b->u->arena, "%sset%s", pre, suffix);
        op_reg = place_or_val_operand(b, x);
        emit_inst(b, code, rxc_arena_printf(&b->u->arena, "%s,%s,%s", op_reg, index.reg, v.reg));
        return val_void();
    }

    if (code[0] == '\0') code = rxc_arena_printf(&b->u->arena, "%sget%s", pre, suffix);
    return emit_binary_read(b, code, t, x, index.reg);
}

static RxcVal eval_block_expr(RxcBody *b, const char *wanted) {
    size_t y;
    const char *res_reg;
    const char *res_type;
    if (b->nyields + 1u >= 255u) {
        body_fail(b, "LIMIT: DO expression nesting exceeded", 0);
        return val_invalid();
    }
    y = ++b->nyields;
    b->yields[y].parent_scope = b->active_scope;
    b->yields[y].merge_lbl = alloc_lbl(b);
    b->yields[y].deref_depth = b->nderefs;
    b->yields[y].sig_depth = b->nsignals;
    b->yields[y].slot_reg = (wanted && wanted[0]) ? alloc_reg(b) : "";
    b->yields[y].slot_type = (wanted && wanted[0]) ? wanted : "";

    enter_scope(b);
    emit_statements(b);
    if (!expect_tok(b, "end")) return val_invalid();
    if (b->yields[y].slot_reg[0] == '\0' || b->live) {
        body_fail(b, "DO: block expression requires LEAVE WITH on each path", 0);
        return val_invalid();
    }
    emit_mark(b, b->yields[y].merge_lbl);
    res_reg = b->yields[y].slot_reg;
    res_type = b->yields[y].slot_type;
    b->nderefs = b->yields[y].deref_depth;
    b->nyields--;
    exit_scope(b);
    return val_rvalue(res_type, res_reg);
}

static int op_priority(const char *op) {
    if (strcmp(op, "|") == 0 || strcmp(op, "&&") == 0) return 1;
    if (strcmp(op, "&") == 0) return 2;
    if (strcmp(op, "=") == 0 || strcmp(op, "<>") == 0 || strcmp(op, "\\=") == 0 ||
        strcmp(op, "==") == 0 || strcmp(op, "\\==") == 0 || strcmp(op, "<refsame>") == 0 ||
        strcmp(op, "is") == 0 || strcmp(op, "<") == 0 || strcmp(op, ">") == 0 ||
        strcmp(op, "<=") == 0 || strcmp(op, ">=") == 0 || strcmp(op, "\\<") == 0 ||
        strcmp(op, "\\>") == 0 || strcmp(op, "\\<<") == 0 || strcmp(op, "\\>>") == 0 ||
        strcmp(op, "><") == 0 || strcmp(op, "<<") == 0 ||
        strcmp(op, ">>") == 0 || strcmp(op, "<<=") == 0 || strcmp(op, ">>=") == 0) return 3;
    if (strcmp(op, "||") == 0) return 4;
    if (strcmp(op, "<or>") == 0 || strcmp(op, "<set>") == 0) return 5;
    if (strcmp(op, "<xor>") == 0) return 6;
    if (strcmp(op, "<and>") == 0 || strcmp(op, "<has>") == 0 || strcmp(op, "<clear>") == 0) return 7;
    if (strcmp(op, "<shl>") == 0 || strcmp(op, "<shr>") == 0 || strcmp(op, "<ushr>") == 0) return 8;
    if (strcmp(op, "+") == 0 || strcmp(op, "-") == 0) return 9;
    if (strcmp(op, "*") == 0 || strcmp(op, "/") == 0 || strcmp(op, "%") == 0 ||
        strcmp(op, "//") == 0 || strcmp(op, "<idiv>") == 0 ||
        strcmp(op, "<mod>") == 0 || strcmp(op, "<rem>") == 0) return 10;
    if (strcmp(op, "**") == 0) return 11;
    if (strcmp(op, "as") == 0) return 13;
    return 0;
}

static RxcVal emit_comparison(RxcBody *b, const char *op, RxcVal a, RxcVal rhs) {
    const char *l = a.type;
    const char *r = rhs.type;
    const char *rel, *pre, *want;
    int strict;
    const char *dst;

    if (strcmp(op, "<refsame>") == 0) {
        if (strncmp(l, "reference ", 10u) != 0 || strcmp(l, r) != 0) {
            body_fail(b, "TYPE: <refsame> requires matching references", 0);
            return val_invalid();
        }
        dst = alloc_reg(b);
        emit_inst(b, "refsame", rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, a.reg, rhs.reg));
        return val_rvalue(".boolean", dst);
    }
    if (!is_simple_type(l) || !is_simple_type(r)) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: invalid comparison of %s and %s", l, r), 0);
        return val_invalid();
    }

    if (strcmp(op, "=") == 0 || strcmp(op, "==") == 0) rel = "eq";
    else if (strcmp(op, "<>") == 0 || strcmp(op, "\\=") == 0 ||
             strcmp(op, "\\==") == 0 || strcmp(op, "><") == 0) rel = "ne";
    else if (strcmp(op, ">") == 0 || strcmp(op, ">>") == 0) rel = "gt";
    else if (strcmp(op, "<") == 0 || strcmp(op, "<<") == 0) rel = "lt";
    else if (strcmp(op, ">=") == 0 || strcmp(op, ">>=") == 0 ||
             strcmp(op, "\\<") == 0 || strcmp(op, "\\<<") == 0) rel = "gte";
    else rel = "lte";

    strict = (strcmp(op, "==") == 0 || strcmp(op, "\\==") == 0 ||
              strncmp(op, "<<", 2u) == 0 || strncmp(op, ">>", 2u) == 0 ||
              strcmp(op, "\\<<") == 0 || strcmp(op, "\\>>") == 0);

    if (strcmp(l, ".binary") == 0 || strcmp(r, ".binary") == 0) {
        if (strcmp(rel, "eq") != 0 && strcmp(rel, "ne") != 0) {
            body_fail(b, "TYPE: binary comparison must test equality", 0);
            return val_invalid();
        }
        pre = "bin"; want = ".binary";
    } else if (strict && strcmp(l, ".int") == 0 && strcmp(r, ".int") == 0 &&
               (strcmp(rel, "eq") == 0 || strcmp(rel, "ne") == 0)) {
        pre = "i"; want = ".int";
    } else if (strict) {
        pre = "s"; want = ".string";
    } else if (strcmp(l, ".string") == 0 || strcmp(r, ".string") == 0) {
        pre = "r"; want = ".string";
    } else if (strcmp(l, ".decimal") == 0 || strcmp(r, ".decimal") == 0) {
        pre = "d"; want = ".decimal";
    } else if (strcmp(l, ".float") == 0 || strcmp(r, ".float") == 0) {
        pre = "f"; want = ".float";
    } else {
        pre = "i"; want = ".int";
    }

    a = convert_val(b, a, want, 0);
    rhs = convert_val(b, rhs, want, 0);
    if (b->u->error) return val_invalid();
    dst = alloc_reg(b);
    emit_inst(b, rxc_arena_printf(&b->u->arena, "%s%s", pre, rel),
              rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, a.reg, rhs.reg));
    return val_rvalue(".boolean", dst);
}

static RxcVal emit_combine(RxcBody *b, const char *op, RxcVal a, RxcVal rhs) {
    const char *l = a.type;
    const char *r = rhs.type;
    const char *t, *code, *dst;

    if (b->u->error) return val_invalid();
    if (op_priority(op) == 3) return emit_comparison(b, op, a, rhs);

    if (strcmp(op, "||") == 0 || strcmp(op, " ") == 0) {
        if ((strcmp(l, ".binary") == 0 || strcmp(r, ".binary") == 0) && strcmp(op, "||") == 0) {
            code = "bconcat"; t = ".binary";
        } else {
            code = (strcmp(op, " ") == 0) ? "sconcat" : "concat";
            t = ".string";
        }
        a = convert_val(b, a, t, 0);
        rhs = convert_val(b, rhs, t, 0);
        if (b->u->error) return val_invalid();
        dst = alloc_reg(b);
        emit_inst(b, code, rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, a.reg, rhs.reg));
        return val_rvalue(t, dst);
    }

    if (strcmp(op, "&&") == 0) {
        a = convert_val(b, a, ".boolean", 0);
        rhs = convert_val(b, rhs, ".boolean", 0);
        if (b->u->error) return val_invalid();
        dst = alloc_reg(b);
        emit_inst(b, "ixor", rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, a.reg, rhs.reg));
        return val_rvalue(".boolean", dst);
    }

    t = ".int";
    if (strcmp(op, "+") == 0 || strcmp(op, "-") == 0 || strcmp(op, "*") == 0 ||
        strcmp(op, "/") == 0 || strcmp(op, "%") == 0 || strcmp(op, "//") == 0 ||
        strcmp(op, "**") == 0 || strcmp(op, "<idiv>") == 0 ||
        strcmp(op, "<mod>") == 0 || strcmp(op, "<rem>") == 0) {
        if (strcmp(l, ".decimal") == 0 || strcmp(r, ".decimal") == 0) t = ".decimal";
        else if (strcmp(l, ".float") == 0 || strcmp(r, ".float") == 0 ||
                 strcmp(l, ".string") == 0 || strcmp(r, ".string") == 0 ||
                 (strcmp(op, "/") == 0 && b->u->numeric_classic)) t = ".float";
    }

    a = convert_val(b, a, t, 0);
    rhs = convert_val(b, rhs, t, 0);
    if (b->u->error) return val_invalid();

    if (strcmp(op, "+") == 0) code = "add";
    else if (strcmp(op, "-") == 0) code = "sub";
    else if (strcmp(op, "*") == 0) code = "mult";
    else if (strcmp(op, "/") == 0) code = "div";
    else if (strcmp(op, "**") == 0) code = "pow";
    else if (strcmp(op, "<idiv>") == 0 || (strcmp(op, "%") == 0 && b->u->numeric_classic)) {
        code = (strcmp(t, ".int") == 0) ? "div" : "idiv";
    } else if (strcmp(op, "%") == 0 || strcmp(op, "//") == 0 ||
               strcmp(op, "<mod>") == 0 || strcmp(op, "<rem>") == 0) {
        code = "mod";
    } else if (strcmp(op, "<set>") == 0) {
        code = "or";
    } else if (strcmp(op, "<clear>") == 0) {
        const char *inv = alloc_reg(b);
        emit_inst(b, "inot", rxc_arena_printf(&b->u->arena, "%s,%s", inv, rhs.reg));
        rhs = val_rvalue(".int", inv);
        code = "and";
    } else if (strcmp(op, "<has>") == 0) {
        const char *bits = alloc_reg(b);
        dst = alloc_reg(b);
        emit_inst(b, "iand", rxc_arena_printf(&b->u->arena, "%s,%s,%s", bits, a.reg, rhs.reg));
        emit_inst(b, "ine", rxc_arena_printf(&b->u->arena, "%s,%s,0", dst, bits));
        return val_rvalue(".boolean", dst);
    } else if (op[0] == '<' && strlen(op) > 2u) {
        code = rxc_arena_strndup(&b->u->arena, op + 1u, strlen(op) - 2u);
        if (strcmp(code, "and") != 0 && strcmp(code, "or") != 0 &&
            strcmp(code, "xor") != 0 && strcmp(code, "shl") != 0 &&
            strcmp(code, "shr") != 0 && strcmp(code, "ushr") != 0) {
            body_fail(b, rxc_arena_printf(&b->u->arena, "SYNTAX: unknown operator %s", op), 0);
            return val_invalid();
        }
    } else {
        body_fail(b, rxc_arena_printf(&b->u->arena, "SYNTAX: unknown operator %s", op), 0);
        return val_invalid();
    }

    dst = alloc_reg(b);
    emit_inst(b, rxc_arena_printf(&b->u->arena, "%c%s", t[1], code),
              rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, a.reg, rhs.reg));
    return val_rvalue(t, dst);
}

static RxcVal eval_primary(RxcBody *b, const char *wanted) {
    size_t at = b->pos;
    const char *op;
    RxcTokKind kind;
    RxcVal x = val_invalid();

    if (b->pos >= b->stop) {
        body_fail(b, "SYNTAX: expression expected", 0);
        return val_invalid();
    }
    op = cur_tok(b, 0);
    kind = cur_kind(b, 0);
    b->pos++;

    if (strcmp(op, "(") == 0) {
        int saved_do = b->in_do_header;
        b->in_do_header = 0;
        x = eval_expr(b, 1, wanted);
        b->in_do_header = saved_do;
        if (!expect_tok(b, ")")) return val_invalid();
    } else if (strcmp(op, "do") == 0) {
        int saved_do = b->in_do_header;
        b->in_do_header = 0;
        x = eval_block_expr(b, wanted);
        b->in_do_header = saved_do;
    } else if (strcmp(op, "arg") == 0 && (strcmp(cur_tok(b, 0), "(") == 0 || strcmp(cur_tok(b, 0), "[") == 0)) {
        x = eval_variadic_arg(b, 0);
    } else if (strcmp(op, "+") == 0 || strcmp(op, "-") == 0 ||
               strcmp(op, "\\") == 0 || strcmp(op, "<not>") == 0) {
        RxcVal v;
        if (strcmp(op, "-") == 0 && strcmp(cur_tok(b, 0), "9223372036854775808") == 0 &&
            op_priority(cur_tok(b, 1)) < 11 + b->u->numeric_classic &&
            strcmp(cur_tok(b, 1), "[") != 0 &&
            !(cur_tok(b, 1)[0] == '.' && b->pos + 1u < b->stop &&
              b->u->tokens[b->pos + 1u].first == b->u->tokens[b->pos].last)) {
            b->pos++;
            return eval_number_lit(b, "-9223372036854775808", wanted);
        }
        v = eval_expr(b, 11 + b->u->numeric_classic, wanted);
        if (b->u->error || !v.valid) return val_invalid();
        if (strcmp(op, "\\") == 0) {
            RxcVal cv = convert_val(b, v, ".boolean", 0);
            const char *dst = alloc_reg(b);
            emit_inst(b, "not", rxc_arena_printf(&b->u->arena, "%s,%s", dst, cv.reg));
            return val_rvalue(".boolean", dst);
        }
        if (strcmp(op, "<not>") == 0) {
            RxcVal cv = convert_val(b, v, ".int", 0);
            const char *dst = alloc_reg(b);
            emit_inst(b, "inot", rxc_arena_printf(&b->u->arena, "%s,%s", dst, cv.reg));
            return val_rvalue(".int", dst);
        }
        {
            const char *ut = ".int";
            RxcVal cv;
            if (strcmp(v.type, ".decimal") == 0) ut = ".decimal";
            else if (strcmp(v.type, ".float") == 0 || strcmp(v.type, ".string") == 0) ut = ".float";
            cv = convert_val(b, v, ut, 0);
            if (b->u->error || !cv.valid) return val_invalid();
            if (strcmp(op, "+") == 0) return cv;
            if (strcmp(ut, ".float") == 0) {
                const char *neg1 = alloc_reg(b);
                const char *dst = alloc_reg(b);
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,-1.0", neg1));
                emit_inst(b, "fmult", rxc_arena_printf(&b->u->arena, "%s,%s,%s", dst, cv.reg, neg1));
                return val_rvalue(".float", dst);
            }
            {
                RxcVal zero = emit_initial_value(b, ut);
                return emit_combine(b, "-", zero, cv);
            }
        }
    } else if (strcmp(op, "reference") == 0) {
        if (cur_tok(b, 0)[0] == '.') {
            const char *t = cur_tok(b, 0);
            b->pos++;
            if (take_tok(b, "[")) {
                take_tok(b, "*");
                if (!expect_tok(b, "]")) return val_invalid();
                t = rxc_arena_printf(&b->u->arena, "%s[]", t);
            }
            return emit_initial_value(b, rxc_arena_printf(&b->u->arena, "reference %s",
                                                          rxc_unit_actualtype(b->u, t, "")));
        }
        {
            RxcVal v = eval_expr(b, 13, "");
            const char *dst;
            if (b->u->error || !v.valid) return val_invalid();
            if (!v.is_place || v.is_prop) {
                body_fail(b, "TYPE: reference requires storage", at);
                return val_invalid();
            }
            if (strncmp(v.type, "reference ", 10u) == 0) {
                body_fail(b, "TYPE: nested references are invalid", at);
                return val_invalid();
            }
            if (v.place_id > 0) b->locals[v.place_id].ref_taken = 1;
            dst = alloc_reg(b);
            emit_inst(b, "refmake", rxc_arena_printf(&b->u->arena, "%s,%s", dst, place_or_val_operand(b, v)));
            x = val_rvalue(rxc_arena_printf(&b->u->arena, "reference %s", v.type), dst);
        }
    } else if (strcmp(op, "snapshot") == 0) {
        RxcVal v = eval_expr(b, 13, "");
        const char *dst;
        if (b->u->error || !v.valid) return val_invalid();
        if (strncmp(v.type, "reference ", 10u) != 0) {
            body_fail(b, "TYPE: snapshot requires a reference", at);
            return val_invalid();
        }
        v = read_value(b, v);
        dst = alloc_reg(b);
        emit_inst(b, "refcopy", rxc_arena_printf(&b->u->arena, "%s,%s", dst, v.reg));
        x = val_rvalue(v.type + 10u, dst);
    } else if (strcmp(op, "<min>") == 0 || strcmp(op, "<max>") == 0 ||
               strcmp(op, "<abs>") == 0 || strcmp(op, "<sign>") == 0) {
        x = emit_numeric_angle_intrinsic(b, op, at);
    } else if (strcmp(op, "<blen>") == 0 || strcmp(op, "<refvalid>") == 0 ||
               strcmp(op, "<typeof>") == 0 || strcmp(op, "initialized") == 0 ||
               strcmp(op, "typeof") == 0) {
        RxcVal v;
        if (!expect_tok(b, "(")) return val_invalid();
        v = eval_expr(b, 1, "");
        if (!expect_tok(b, ")")) return val_invalid();
        if (b->u->error || !v.valid) return val_invalid();
        if (strcmp(op, "<blen>") == 0) {
            if (strcmp(v.type, ".binary") != 0) {
                body_fail(b, "TYPE: <blen> requires binary", at);
                return val_invalid();
            }
            x = emit_binary_read(b, "blen", ".int", v, "");
        } else if (strcmp(op, "<refvalid>") == 0) {
            const char *dst;
            if (strncmp(v.type, "reference ", 10u) != 0) {
                body_fail(b, "TYPE: <refvalid> requires a reference", at);
                return val_invalid();
            }
            v = read_value(b, v);
            dst = alloc_reg(b);
            emit_inst(b, "refvalid", rxc_arena_printf(&b->u->arena, "%s,%s", dst, v.reg));
            x = val_rvalue(".boolean", dst);
        } else if (strcmp(op, "initialized") == 0) {
            const char *dst = alloc_reg(b);
            v = read_value(b, v);
            emit_inst(b, "isinit", rxc_arena_printf(&b->u->arena, "%s,%s", dst, v.reg));
            x = val_rvalue(".boolean", dst);
        } else {
            const char *dst = alloc_reg(b);
            v = read_value(b, v);
            emit_inst(b, "typeof", rxc_arena_printf(&b->u->arena, "%s,%s", dst, v.reg));
            x = val_rvalue(".string", dst);
        }
    } else if (strncmp(op, "<sizeof..", 9u) == 0) {
        size_t olen = strlen(op);
        const char *fld = rxc_arena_strndup(&b->u->arena, op + 9u, olen - 10u);
        if (strcmp(fld, "i8") == 0 || strcmp(fld, "u8") == 0) return eval_number_lit(b, "1", ".int");
        if (strcmp(fld, "i16") == 0 || strcmp(fld, "u16") == 0) return eval_number_lit(b, "2", ".int");
        if (strcmp(fld, "i32") == 0 || strcmp(fld, "u32") == 0 || strcmp(fld, "f32") == 0) return eval_number_lit(b, "4", ".int");
        if (strcmp(fld, "int") == 0 || strcmp(fld, "i64") == 0 ||
            strcmp(fld, "float") == 0 || strcmp(fld, "f64") == 0) return eval_number_lit(b, "8", ".int");
        body_fail(b, "TYPE: unknown fixed-width field", at);
        return val_invalid();
    } else if (strcmp(op, "<compare..binary>") == 0) {
        RxcVal mem, off, needle;
        const char *cmp_reg;
        if (!expect_tok(b, "(")) return val_invalid();
        mem = eval_expr(b, 1, ".binary");
        if (!expect_tok(b, ",")) return val_invalid();
        off = convert_val(b, eval_expr(b, 1, ".int"), ".int", 0);
        if (!expect_tok(b, ",")) return val_invalid();
        needle = eval_expr(b, 1, ".binary");
        if (!expect_tok(b, ")")) return val_invalid();
        if (b->u->error) return val_invalid();
        if (strcmp(mem.type, ".binary") != 0 || strcmp(needle.type, ".binary") != 0) {
            body_fail(b, "TYPE: binary comparison requires binary operands", at);
            return val_invalid();
        }
        /* BCMPB overwrites its first register operand; copy offset into a fresh register! */
        cmp_reg = alloc_reg(b);
        emit_inst(b, "icopy", rxc_arena_printf(&b->u->arena, "%s,%s", cmp_reg, off.reg));
        emit_inst(b, "bcmpb",
                  rxc_arena_printf(&b->u->arena, "%s,%s,%s",
                                   cmp_reg, place_or_val_operand(b, mem), place_or_val_operand(b, needle)));
        x = val_rvalue(".int", cmp_reg);
    } else if (strncmp(op, "<at..", 5u) == 0 || strncmp(op, "<packed..", 9u) == 0) {
        x = eval_binary_access(b, op, 0);
    } else if (kind == RXC_TK_STRING) {
        x = eval_string_lit(b, b->u->tokens[at].raw, wanted, 0);
    } else if (kind == RXC_TK_NUMBER) {
        x = eval_number_lit(b, op, wanted);
    } else if (kind == RXC_TK_TYPE) {
        x = eval_typename(b, op);
    } else if (kind == RXC_TK_PRESENCE) {
        int ord = rxc_map_get(&b->formal_ord, op + 1u);
        int pre_reg;
        if (ord <= 0) {
            body_fail(b, rxc_arena_printf(&b->u->arena, "ARG: unknown presence query %s", op), at);
            return val_invalid();
        }
        pre_reg = rxc_map_get(&b->formal_pres, rxc_arena_printf(&b->u->arena, "%d", ord));
        if (pre_reg > 0) {
            const char *dst = alloc_reg(b);
            emit_inst(b, "icopy", rxc_arena_printf(&b->u->arena, "%s,r%d", dst, pre_reg - 1));
            x = val_rvalue(".boolean", dst);
        } else {
            const char *dst = alloc_reg(b);
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,1", dst));
            x = val_rvalue(".boolean", dst);
        }
    } else if (kind == RXC_TK_ID) {
        if (strcmp(cur_tok(b, 0), "(") == 0 &&
            b->u->tokens[b->pos].first == b->u->tokens[at].last) {
            x = emit_invoke(b, op, "", val_invalid(), 0, 1);
        } else {
            x = lookup_var(b, op);
            if (!x.valid) {
                int lit = rxc_unit_shared_constant(b->u, op);
                if (lit > 0) return eval_shared_const(b, (size_t)lit, 0);
                if (b->assign_lhs && strcmp(op, b->assign_lhs) == 0) {
                    size_t lhstok = b->assign_lhs_tok ? b->assign_lhs_tok : at;
                    maybe_warn_disjoint_boot(b, op, lhstok);
                    x = add_local_var_ex(b, op, ".string", NULL, lhstok, 0);
                    emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,\"\"", x.reg));
                } else if (strcmp(cur_tok(b, 0), "[") == 0 ||
                           (cur_tok(b, 0)[0] == '.' && b->pos < b->stop &&
                            b->u->tokens[b->pos].first == b->u->tokens[at].last)) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "NAME: unknown variable %s", op), at);
                    return val_invalid();
                } else {
                    const char *dst = alloc_reg(b);
                    if (rxc_map_get(&b->taken_map, op) == 0) {
                        maybe_warn_disjoint_boot(b, op, at);
                    }
                    mark_taken_var(b, op, at);
                    emit_inst(b, "load",
                              rxc_arena_printf(&b->u->arena, "%s,%s",
                                               dst, rxc_quote_arena(&b->u->arena, b->u->tokens[at].raw)));
                    return val_rvalue(".string", dst);
                }
            }
        }
    } else {
        body_fail(b, rxc_arena_printf(&b->u->arena, "SYNTAX: expected expression, found %s", op), at);
        return val_invalid();
    }

    if (b->u->error || !x.valid) return val_invalid();
    return eval_postfix(b, x);
}

static int starts_value(const RxcBody *b, const char *op) {
    RxcTokKind k;
    size_t olen = strlen(op);
    if (olen > 2u && op[0] == '<' && op[olen - 1u] == '>') return 1;
    if (op[0] == '\0' || strcmp(op, "then") == 0 || strcmp(op, "else") == 0 ||
        strcmp(op, "to") == 0 || strcmp(op, "by") == 0 || strcmp(op, "for") == 0 ||
        strcmp(op, "while") == 0 || strcmp(op, "until") == 0 ||
        (b->in_do_header && strcmp(op, "label") == 0) ||
        (b->in_address && (strcmp(op, "output") == 0 || strcmp(op, "error") == 0 ||
                           strcmp(op, "input") == 0 || strcmp(op, "expose") == 0 ||
                           strcmp(op, "sandbox") == 0)) ||
        strcmp(op, "end") == 0 || strcmp(op, "otherwise") == 0 || strcmp(op, "when") == 0) {
        return 0;
    }
    k = cur_kind(b, 0);
    return k == RXC_TK_NUMBER || k == RXC_TK_STRING || k == RXC_TK_ID ||
           k == RXC_TK_TYPE || k == RXC_TK_PRESENCE || strcmp(op, "(") == 0;
}

/* Short-circuit logical '&' / '|' with a dedicated private result register
 * (never aliasing exposed call arguments or call results: CC-AC-02). */
static RxcVal eval_logical(RxcBody *b, const char *op, int rank, RxcVal lhs) {
    RxcVal lb = convert_val(b, lhs, ".boolean", 0);
    const char *res_reg;
    int join_lbl;
    RxcVal rb;
    if (b->u->error || !lb.valid) return val_invalid();

    res_reg = alloc_reg(b);
    join_lbl = alloc_lbl(b);
    emit_inst(b, "icopy", rxc_arena_printf(&b->u->arena, "%s,%s", res_reg, lb.reg));
    if (strcmp(op, "&") == 0) {
        emit_inst(b, "brf", rxc_arena_printf(&b->u->arena, "lbl%d,%s", join_lbl, res_reg));
    } else {
        emit_inst(b, "brt", rxc_arena_printf(&b->u->arena, "lbl%d,%s", join_lbl, res_reg));
    }
    rb = convert_val(b, eval_expr(b, rank + 1, ".boolean"), ".boolean", 0);
    if (b->u->error || !rb.valid) return val_invalid();
    emit_inst(b, "icopy", rxc_arena_printf(&b->u->arena, "%s,%s", res_reg, rb.reg));
    emit_mark(b, join_lbl);
    return val_rvalue(".boolean", res_reg);
}

static RxcVal eval_expr(RxcBody *b, int min_prec, const char *wanted) {
    RxcVal a;
    if (b->depth >= 512u) {
        body_fail(b, "LL_RESOURCE_LIMIT: Level B expression nesting", 0);
        return val_invalid();
    }
    b->depth++;
    a = eval_primary(b, wanted);
    while (!b->u->error && a.valid && b->pos < b->stop) {
        const char *op = cur_tok(b, 0);
        int rank = op_priority(op);
        int implicit_concat = 0;

        if (rank == 0) {
            if (!starts_value(b, op)) break;
            rank = 4;
            implicit_concat = 1;
            op = (b->u->tokens[b->pos].first > b->u->tokens[b->pos - 1u].last) ? " " : "||";
        }
        if (rank < min_prec) break;
        if (!implicit_concat) b->pos++;

        if (strcmp(op, "as") == 0 || strcmp(op, "is") == 0) {
            const char *t = cur_tok(b, 0);
            if (t[0] != '.') {
                body_fail(b, "TYPE: expected dotted type", 0);
                break;
            }
            b->pos++;
            if (take_tok(b, "[")) {
                take_tok(b, "*");
                if (!expect_tok(b, "]")) break;
                t = rxc_arena_printf(&b->u->arena, "%s[]", t);
            }
            t = rxc_unit_actualtype(b->u, t, "");
            if (strcmp(t, ".void") == 0 || !rxc_unit_known_type(b->u, t)) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: invalid type %s", t), b->pos - 1u);
                break;
            }
            if (strncmp(a.type, "reference ", 10u) == 0) {
                body_fail(b, "TYPE: references cannot be cast or tested", b->pos - 1u);
                break;
            }
            if (strcmp(op, "as") == 0) {
                a = convert_val(b, a, t, 1);
            } else {
                const char *dst = alloc_reg(b);
                emit_inst(b, "istype",
                          rxc_arena_printf(&b->u->arena, "%s,%s,%s",
                                           dst, place_or_val_operand(b, a),
                                           rxc_quote_arena(&b->u->arena, rxc_unit_classid(b->u, t))));
                a = val_rvalue(".boolean", dst);
            }
            continue;
        }

        a = read_value(b, a);
        if (strcmp(op, "&") == 0 || strcmp(op, "|") == 0) {
            a = eval_logical(b, op, rank, a);
            continue;
        }
        {
            int next_prec = (strcmp(op, "**") == 0 && !b->u->numeric_classic) ? rank : (rank + 1);
            RxcVal rhs = eval_expr(b, next_prec, a.type);
            if (b->u->error || !rhs.valid) break;
            a = emit_combine(b, op, a, read_value(b, rhs));
        }
    }
    b->depth--;
    return a;
}

static OperandType classify_asm_operand(const char *term) {
    unsigned char c;
    size_t len;
    if (!term || !*term) return OP_NONE;
    c = (unsigned char)term[0];
    len = strlen(term);
    if ((c == 'r' || c == 'a' || c == 'g') && len > 1u && rxc_is_digit((unsigned char)term[1])) {
        size_t i;
        int all_dig = 1;
        for (i = 1u; i < len; i++) if (!rxc_is_digit((unsigned char)term[i])) { all_dig = 0; break; }
        if (all_dig) return OP_REG;
    }
    if (strncmp(term, "0x", 2u) == 0 || strncmp(term, "0X", 2u) == 0 ||
        strncmp(term, "llbbin", 6u) == 0) {
        return OP_BINARY;
    }
    if (c == '"') return OP_STRING;
    if (c == '\'') return OP_CHAR;
    if (len > 2u && term[len - 2u] == '(' && term[len - 1u] == ')') return OP_FUNC;
    if (len > 1u && (term[len - 1u] == 'd' || term[len - 1u] == 'D') &&
        (rxc_is_digit(c) || c == '-' || c == '+' || c == '.')) {
        return OP_DECIMAL;
    }
    if (rxc_is_digit(c) || ((c == '-' || c == '+') && len > 1u && rxc_is_digit((unsigned char)term[1])) ||
        (c == '.' && len > 1u && rxc_is_digit((unsigned char)term[1]))) {
        if (strchr(term, '.') != NULL || strchr(term, 'e') != NULL || strchr(term, 'E') != NULL) {
            return OP_FLOAT;
        }
        return OP_INT;
    }
    return OP_ID;
}

static void emit_assembly_one(RxcBody *b) {
    size_t at = b->pos;
    const char *mnem = cur_tok(b, 0);
    OperandType op_types[32];
    size_t nop = 0;
    RxcBuf ops_buf;

    b->pos++;
    if (mnem[0] == '\0' || strcmp(mnem, "swap") == 0 || strcmp(mnem, "settp") == 0) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "ASSEMBLER: unknown or retired mnemonic %s", mnem), at);
        return;
    }

    rxc_buf_init(&ops_buf);
    while (!at_boundary(b) && !b->u->error) {
        const char *op = cur_tok(b, 0);
        RxcTokKind kind = cur_kind(b, 0);
        const char *part = "";
        OperandType otype = OP_NONE;

        if (nop >= 32u) {
            rxc_buf_free(&ops_buf);
            body_fail(b, "ASSEMBLER: too many operands", at);
            return;
        }

        if (kind == RXC_TK_STRING) {
            const char *raw = b->u->tokens[b->pos].raw;
            b->pos++;
            lower_string_lit(b, raw, ".string", 0, &part);
            if (b->u->error) {
                rxc_buf_free(&ops_buf);
                return;
            }
            otype = OP_STRING;
        } else if (kind == RXC_TK_NUMBER) {
            part = op;
            otype = classify_asm_operand(part);
            b->pos++;
        } else if (strcmp(op, "-") == 0 && cur_kind(b, 1) == RXC_TK_NUMBER) {
            part = rxc_arena_printf(&b->u->arena, "-%s", cur_tok(b, 1));
            otype = classify_asm_operand(part);
            b->pos += 2u;
        } else if (kind == RXC_TK_ID) {
            int nc_id = rxc_map_get(&b->named_const, op);
            int shared_lit = rxc_unit_shared_constant(b->u, op);
            b->pos++;

            if (strcmp(cur_tok(b, 0), "(") == 0 && strcmp(cur_tok(b, 1), ")") == 0) {
                size_t pid = resolve_proc_at(b, op, "", b->pos - 1u);
                b->pos += 2u;
                if (b->u->error) { rxc_buf_free(&ops_buf); return; }
                if (pid == 0) {
                    rxc_buf_free(&ops_buf);
                    body_fail(b, rxc_arena_printf(&b->u->arena, "ASSEMBLER: unknown procedure %s", op), b->pos - 3u);
                    return;
                }
                part = rxc_arena_printf(&b->u->arena, "%s()", b->u->procs[pid].symbol);
                otype = OP_FUNC;
            } else if (nc_id > 0 && (size_t)nc_id <= b->nconst_vals) {
                part = b->const_vals[nc_id];
                otype = classify_asm_operand(part);
            } else if (shared_lit > 0 && b->u->tokens[shared_lit].kind == RXC_TK_NUMBER &&
                       (size_t)shared_lit + 1u == b->u->tokens[shared_lit].end_clause) {
                part = b->u->tokens[shared_lit].text;
                otype = classify_asm_operand(part);
            } else if (shared_lit > 0) {
                int cok = 0;
                int64_t cval = eval_int_const(b, (size_t)shared_lit, b->u->tokens[shared_lit].end_clause, &cok, 0);
                if (cok) {
                    part = format_i64_arena(&b->u->arena, cval);
                    otype = classify_asm_operand(part);
                } else {
                    (void)eval_shared_const(b, (size_t)shared_lit, 1);
                    if (rxc_map_get(b->bin_const_names,
                                    rxc_arena_printf(&b->u->arena, "%d", shared_lit)) == 0) {
                        rxc_buf_free(&ops_buf);
                        body_fail(b, "ASSEMBLER: expected a binary or integer constant", b->pos - 1u);
                        return;
                    }
                    part = rxc_arena_printf(&b->u->arena, "llbbin%d", shared_lit);
                    otype = OP_BINARY;
                }
            } else {
                RxcVal x = lookup_var(b, op);
                if (!x.valid) {
                    rxc_buf_free(&ops_buf);
                    body_fail(b, rxc_arena_printf(&b->u->arena, "ASSEMBLER: unknown variable %s", op), b->pos - 1u);
                    return;
                }
                if (strcmp(cur_tok(b, 0), "[") == 0 || cur_tok(b, 0)[0] == '.') {
                    x = eval_postfix(b, x);
                }
                if (b->u->error) { rxc_buf_free(&ops_buf); return; }
                part = place_or_val_operand(b, x);
                otype = OP_REG;
            }
        } else {
            rxc_buf_free(&ops_buf);
            body_fail(b, "ASSEMBLER: invalid operand", 0);
            return;
        }

        if (nop > 0) rxc_buf_append_ch(&ops_buf, ',');
        rxc_buf_append_str(&ops_buf, part);
        op_types[nop++] = otype;

        if (!take_tok(b, ",")) break;
        if (at_boundary(b)) {
            rxc_buf_free(&ops_buf);
            body_fail(b, "ASSEMBLER: missing operand", 0);
            return;
        }
    }

    if (!rxc_find_opcode(mnem, op_types, nop)) {
        rxc_buf_free(&ops_buf);
        body_fail(b, rxc_arena_printf(&b->u->arena, "ASSEMBLER: invalid instruction or operand types for %s", mnem), at);
        return;
    }

    emit_inst(b, mnem, ops_buf.data ? ops_buf.data : "");
    rxc_buf_free(&ops_buf);
}

static void emit_assembly(RxcBody *b) {
    if (take_tok(b, "do")) {
        skip_seps(b);
        while (!b->u->error && b->pos < b->stop && !take_tok(b, "end")) {
            size_t before = b->nborrows;
            emit_assembly_one(b);
            if (!b->u->error && b->live) retire_borrows(b, before);
            skip_seps(b);
        }
        return;
    }
    emit_assembly_one(b);
}

static int parse_array_bound(RxcBody *b, long long *out_val) {
    long long sign = 1;
    const char *digits;
    size_t i, dlen;
    long long v = 0;
    if (take_tok(b, "-")) sign = -1;
    digits = cur_tok(b, 0);
    dlen = strlen(digits);
    if (dlen == 0 || dlen > 18u) {
        return body_fail(b, "TYPE: expected integral array bound", 0);
    }
    for (i = 0; i < dlen; i++) {
        if (!rxc_is_digit((unsigned char)digits[i])) {
            return body_fail(b, "TYPE: expected integral array bound", 0);
        }
        v = v * 10 + (digits[i] - '0');
    }
    b->pos++;
    *out_val = sign * v;
    return 1;
}

static int explicit_type_rhs_boot(const RxcBody *b) {
    if (b->pos >= b->stop) return 0;
    if (cur_kind(b, 0) == RXC_TK_TYPE) {
        const char *t1 = cur_tok(b, 1);
        if (strcmp(t1, "[") == 0 || strcmp(t1, ";") == 0 || t1[0] == '\0' || strcmp(t1, "else") == 0) {
            return 1;
        }
        if (strcmp(t1, "(") == 0) {
            const char *lt = rxc_unit_actualtype(b->u, cur_tok(b, 0), "");
            if (is_simple_type(lt) || strcmp(lt, ".object") == 0) {
                size_t closep = b->u->tokens[b->pos + 1u].paired;
                if (closep > b->pos + 1u && closep < b->stop) {
                    const char *tafter = (closep + 1u < b->stop) ? b->u->tokens[closep + 1u].text : "";
                    if (strcmp(tafter, ";") == 0 || tafter[0] == '\0' || strcmp(tafter, "else") == 0) {
                        return 1;
                    }
                }
            }
        }
    }
    if (strcmp(cur_tok(b, 0), "reference") == 0 && cur_tok(b, 1)[0] == '.') {
        const char *t2 = cur_tok(b, 2);
        if (strcmp(t2, "[") == 0 || strcmp(t2, ";") == 0 || t2[0] == '\0' || strcmp(t2, "else") == 0) {
            return 1;
        }
    }
    return 0;
}

static void emit_assignment(RxcBody *b, const char *name, int is_const_def) {
    RxcUnit *u = b->u;
    size_t at = b->pos;
    RxcVal dest;
    int shared_lit;
    int is_simple_lhs;
    int is_explicit = 0;
    int is_shadow = 0;
    const char *want = "";

    b->pos++;
    dest = lookup_var(b, name);
    shared_lit = rxc_unit_shared_constant(u, name);
    if (shared_lit > 0) {
        if (!is_const_def || (size_t)shared_lit != at + 2u) {
            body_fail(b, rxc_arena_printf(&u->arena, "TYPE: cannot assign to constant %s", name), at);
            return;
        }
        (void)eval_shared_const(b, (size_t)shared_lit, 1);
        b->pos = u->tokens[shared_lit].end_clause;
        return;
    }
    if (rxc_map_get(&b->named_const, name) != 0) {
        body_fail(b, rxc_arena_printf(&u->arena, "TYPE: cannot assign to constant %s", name), at);
        return;
    }
    is_simple_lhs = (strcmp(cur_tok(b, 0), "=") == 0 && !is_const_def);

    if (strcmp(cur_tok(b, 0), "=") != 0) {
        if (!dest.valid && rxc_map_get(&b->taken_map, name) != 0) {
            body_fail(b, rxc_arena_printf(&u->arena, "TYPE: cannot assign to taken constant %s", name), at);
            return;
        }
        if (!dest.valid && !is_const_def) {
            size_t sub_pos = b->pos;
            size_t eq_pos = 0;
            if (strcmp(cur_tok(b, 0), "[") == 0) {
                size_t close_pos = u->tokens[b->pos].paired;
                if (close_pos > b->pos && close_pos + 1u < b->stop &&
                    strcmp(u->tokens[close_pos + 1u].text, "=") == 0) {
                    eq_pos = close_pos + 1u;
                }
            } else if (cur_tok(b, 0)[0] == '.' &&
                       u->tokens[b->pos].first == u->tokens[at].last &&
                       strcmp(cur_tok(b, 1), "=") == 0 &&
                       strcmp(cur_tok(b, 0) + 1u, "0") != 0) {
                eq_pos = b->pos + 1u;
            }
            if (eq_pos > 0) {
                b->pos = eq_pos + 1u;
                if (strcmp(cur_tok(b, 0), "dereference") != 0 &&
                    !(cur_kind(b, 0) == RXC_TK_TYPE && strcmp(cur_tok(b, 1), "[") == 0)) {
                    RxcVal v = eval_expr(b, 1, "");
                    size_t end_pos, vtlen;
                    if (u->error || !v.valid) return;
                    if (strcmp(v.type, ".void") == 0) {
                        body_fail(b, "TYPE: void value in assignment", at);
                        return;
                    }
                    vtlen = strlen(v.type);
                    if ((vtlen >= 2u && strcmp(v.type + vtlen - 2u, "[]") == 0) ||
                        strncmp(v.type, "reference ", 10u) == 0) {
                        body_fail(b, rxc_arena_printf(&u->arena, "TYPE: invalid implicit array element type %s", v.type), at);
                        return;
                    }
                    end_pos = b->pos;
                    maybe_warn_disjoint_boot(b, name, at);
                    dest = add_local_var_ex(b, name, rxc_arena_printf(&u->arena, "%s[]", v.type), NULL, at, 0);
                    emit_inst(b, "null", dest.reg);
                    b->pos = sub_pos;
                    dest = eval_postfix(b, dest);
                    if (u->error) return;
                    if (!dest.is_place) {
                        body_fail(b, "OUT_OF_RANGE: array cardinality is read-only", at);
                        return;
                    }
                    b->pos = end_pos;
                    assign_place(b, dest, v);
                    return;
                }
                b->pos = sub_pos;
            }
        }
        if (!dest.valid) {
            body_fail(b, rxc_arena_printf(&u->arena, "NAME: unknown variable %s", name), at);
            return;
        }
        dest = eval_postfix(b, dest);
        if (u->error) return;
        if (!dest.is_place) {
            body_fail(b, "OUT_OF_RANGE: array cardinality is read-only", at);
            return;
        }
    }

    if (!expect_tok(b, "=")) return;
    if (is_simple_lhs && explicit_type_rhs_boot(b)) {
        is_explicit = 1;
        if (b->active_scope > 1) {
            if (!dest.valid) {
                is_shadow = 1;
            } else if (dest.place_id <= 0 || b->locals[dest.place_id].scope_id != b->active_scope) {
                dest = val_invalid();
                is_shadow = 1;
            }
        }
    }
    if (!is_explicit && !dest.valid && rxc_map_get(&b->taken_map, name) != 0) {
        body_fail(b, rxc_arena_printf(&u->arena, "TYPE: cannot assign to taken constant %s", name), at);
        return;
    }
    if (dest.valid && dest.is_place) want = dest.type;

    if (take_tok(b, "dereference")) {
        RxcVal ref;
        if (rxc_unit_global_id(u, b->proc_id, name) >= 0 ||
            rxc_map_get(&b->formal_ord, name) > 0) {
            body_fail(b, "TYPE: dereference requires a plain local", at);
            return;
        }
        if (dest.valid && dest.reg[0] == '\0') {
            body_fail(b, "TYPE: invalid dereference destination", at);
            return;
        }
        ref = eval_expr(b, 1, "");
        if (u->error || !ref.valid) return;
        if (strncmp(ref.type, "reference ", 10u) != 0) {
            body_fail(b, "TYPE: dereference requires a reference", at);
            return;
        }
        if (!dest.valid) {
            maybe_warn_disjoint_boot(b, name, at);
            dest = add_local_var_ex(b, name, ref.type + 10u, NULL, at, 0);
        }
        if (strcmp(dest.type, ref.type + 10u) != 0) {
            body_fail(b, "TYPE: invalid dereference type", at);
            return;
        }
        emit_inst(b, "reflink", rxc_arena_printf(&u->arena, "%s,%s", dest.reg, place_or_val_operand(b, ref)));
        if (b->nderefs < 518u) b->derefs[b->nderefs++] = dest.reg;
        if (b->nall_derefs < 2046u) b->all_derefs[b->nall_derefs++] = dest.reg;
        return;
    }

    if (b->pos < b->stop && cur_kind(b, 0) == RXC_TK_TYPE && strcmp(cur_tok(b, 1), "[") == 0) {
        const char *arr_t = rxc_arena_printf(&u->arena, "%s[]", rxc_unit_actualtype(u, cur_tok(b, 0), ""));
        long long low = 1, high = 0;
        b->pos += 2u;
        if (!rxc_unit_known_type(u, arr_t)) {
            body_fail(b, rxc_arena_printf(&u->arena, "TYPE: unknown array type %s", arr_t), at);
            return;
        }
        if (strcmp(cur_tok(b, 0), "]") != 0 && !take_tok(b, "*")) {
            long long n = 0;
            if (!parse_array_bound(b, &n)) return;
            if (take_tok(b, "to")) {
                low = n;
                if (!take_tok(b, "*")) {
                    long long ub = 0;
                    if (!parse_array_bound(b, &ub)) return;
                    high = ub - low + 1;
                    if (high < 1) {
                        body_fail(b, "TYPE: invalid array bounds", 0);
                        return;
                    }
                }
            } else {
                if (n < 1) {
                    body_fail(b, "TYPE: expected a positive array extent", at);
                    return;
                }
                high = n;
            }
        }
        if (take_tok(b, ",")) {
            body_fail(b, "PROFILE: multi-dimensional arrays are outside Level B", at);
            return;
        }
        if (!expect_tok(b, "]")) return;
        if (!dest.valid) {
            dest = add_local_var_ex(b, name, arr_t, NULL, at, is_shadow);
            emit_inst(b, "null", dest.reg);
        }
        if (strcmp(arr_t, dest.type) != 0) {
            body_fail(b, "TYPE: incompatible array declaration", at);
            return;
        }
        if (dest.place_id > 0) {
            b->locals[dest.place_id].origin = low;
            b->locals[dest.place_id].upper = high;
        }
        if (high > 0) {
            emit_inst(b, "minattrs", rxc_arena_printf(&u->arena, "%s,%lld", place_or_val_operand(b, dest), high));
        }
        return;
    }

    if (is_const_def) {
        size_t cend;
        int cok = 0;
        int64_t cval;
        if (dest.valid) {
            body_fail(b, rxc_arena_printf(&u->arena, "NAME: duplicate constant %s", name), at);
            return;
        }
        cend = u->tokens[b->pos].end_clause;
        if (b->stop < cend) cend = b->stop;
        cval = eval_int_const(b, b->pos, cend, &cok, 0);
        if (cok) {
            const char *cstr = format_i64_arena(&u->arena, cval);
            RxcVal cv;
            record_named_const_val(b, name, cstr);
            b->pos = cend;
            cv = eval_number_lit(b, cstr, ".int");
            if (u->error || !cv.valid) return;
            dest = add_local_var_ex(b, name, ".int", NULL, at, 0);
            assign_place(b, dest, cv);
            return;
        }
        if (cur_kind(b, 0) == RXC_TK_NUMBER && strcmp(cur_tok(b, 1), ";") == 0) {
            record_named_const_val(b, name, cur_tok(b, 0));
        } else {
            record_named_const_val(b, name, NULL);
        }
    }

    if (is_explicit && b->pos < b->stop && cur_kind(b, 0) == RXC_TK_TYPE && strcmp(cur_tok(b, 1), "(") == 0) {
        const char *t = rxc_unit_actualtype(u, cur_tok(b, 0), "");
        if (!dest.valid) {
            dest = add_local_var_ex(b, name, t, NULL, at, is_shadow);
            assign_place(b, dest, emit_initial_value(b, t));
        } else if (dest.type[0] == '\0') {
            rxc_unit_register_global(u, name, t, "", "");
            dest.type = t;
        }
        b->pos += 2u;
        if (!take_tok(b, ")")) {
            RxcVal v = eval_expr(b, 1, t);
            if (u->error || !v.valid) return;
            if (take_tok(b, ",")) {
                body_fail(b, "SYNTAX: unexpected argument in typed initializer", b->pos - 1u);
                return;
            }
            if (!expect_tok(b, ")")) return;
            v = convert_val(b, v, t, 1);
            if (u->error || !v.valid) return;
            assign_place(b, dest, v);
        }
        return;
    }

    {
        const char *prev_lhs = b->assign_lhs;
        size_t prev_lhs_tok = b->assign_lhs_tok;
        RxcVal v;
        if (is_simple_lhs && !dest.valid && !is_explicit) {
            b->assign_lhs = name;
            b->assign_lhs_tok = at;
        }
        v = eval_expr(b, 1, want);
        b->assign_lhs = prev_lhs;
        b->assign_lhs_tok = prev_lhs_tok;
        if (u->error || !v.valid) return;
        if (strcmp(v.type, ".void") == 0) {
            body_fail(b, "TYPE: void value in assignment", at);
            return;
        }
        if (!dest.valid && !is_explicit) dest = lookup_var(b, name);
        if (!dest.valid) {
            if (!is_explicit && !is_const_def) maybe_warn_disjoint_boot(b, name, at);
            dest = add_local_var_ex(b, name, v.type, NULL, at, is_shadow);
        } else if (dest.type[0] == '\0') {
            rxc_unit_register_global(u, name, v.type, "", "");
            dest.type = v.type;
        }
        assign_place(b, dest, v);
    }
}

static void emit_if(RxcBody *b) {
    RxcVal test = convert_val(b, eval_expr(b, 1, ".boolean"), ".boolean", 0);
    int no_lbl, done_lbl, emit_join;

    skip_seps(b);
    if (!expect_tok(b, "then")) return;
    skip_seps(b);
    if (b->u->error) return;

    no_lbl = alloc_lbl(b);
    done_lbl = alloc_lbl(b);
    emit_inst(b, "brf", rxc_arena_printf(&b->u->arena, "lbl%d,%s", no_lbl, test.reg));
    emit_statement(b);
    skip_seps(b);
    if (b->u->error) return;

    emit_join = b->live;
    if (emit_join) emit_jump(b, done_lbl);
    emit_mark(b, no_lbl);
    if (take_tok(b, "else")) {
        skip_seps(b);
        emit_statement(b);
    }
    if (b->u->error) return;
    if (emit_join) {
        if (b->live) emit_jump(b, done_lbl);
        emit_mark(b, done_lbl);
    }
}

static void emit_select(RxcBody *b) {
    int has_target = 0;
    RxcVal target = val_invalid();
    int done_lbl = alloc_lbl(b);
    int found = 0;

    if (!at_boundary(b)) {
        if (cur_kind(b, 0) == RXC_TK_ID && strcmp(cur_tok(b, 0), "case") == 0) {
            const char *nxt = cur_tok(b, 1);
            if (nxt[0] != '\0' && strcmp(nxt, ";") != 0 && strcmp(nxt, "else") != 0 &&
                !lookup_var(b, "case").valid &&
                rxc_map_get(&b->named_const, "case") == 0 &&
                rxc_unit_shared_constant(b->u, "case") == 0 &&
                strcmp(nxt, "[") != 0 &&
                !(strcmp(nxt, "(") == 0 && b->pos + 1u < b->stop &&
                  b->u->tokens[b->pos + 1u].first == b->u->tokens[b->pos].last) &&
                !(nxt[0] == '.' && b->pos + 1u < b->stop &&
                  b->u->tokens[b->pos + 1u].first == b->u->tokens[b->pos].last)) {
                body_fail(b, "SYNTAX: cREXX uses SELECT expr (without CASE)", b->pos);
                return;
            }
        }
        target = read_value(b, eval_expr(b, 1, ""));
        has_target = 1;
    }
    skip_seps(b);
    while (take_tok(b, "when") && !b->u->error) {
        int yes_lbl = alloc_lbl(b);
        int no_lbl = alloc_lbl(b);
        RxcVal test = val_invalid();
        found = 1;
        for (;;) {
            test = read_value(b, eval_expr(b, 1, ""));
            if (has_target) test = emit_comparison(b, "=", target, test);
            test = convert_val(b, test, ".boolean", 0);
            if (b->u->error) return;
            if (!take_tok(b, ",")) break;
            emit_inst(b, "brt", rxc_arena_printf(&b->u->arena, "lbl%d,%s", yes_lbl, test.reg));
        }
        skip_seps(b);
        if (!expect_tok(b, "then")) return;
        skip_seps(b);
        emit_inst(b, "brf", rxc_arena_printf(&b->u->arena, "lbl%d,%s", no_lbl, test.reg));
        emit_mark(b, yes_lbl);
        emit_statement(b);
        skip_seps(b);
        if (b->live) emit_jump(b, done_lbl);
        emit_mark(b, no_lbl);
    }
    if (!found) {
        body_fail(b, "SELECT: expected WHEN", 0);
        return;
    }
    if (take_tok(b, "otherwise")) {
        emit_statements(b);
    }
    if (!expect_tok(b, "end")) return;
    if (b->live) emit_jump(b, done_lbl);
    emit_mark(b, done_lbl);
}

/* Mandatory CC-AC-02: Both LEAVE and ITERATE unwind active dereference links
 * AND active DO ... ON SIGNAL handlers (sigpop) down to the target loop frame! */
static void emit_transfer(RxcBody *b, const char *cmd) {
    if (strcmp(cmd, "leave") == 0 && take_tok(b, "with")) {
        RxcVal val;
        RxcYieldFrame *yf;
        if (b->nyields == 0) {
            body_fail(b, "LEAVE WITH outside a DO expression", 0);
            return;
        }
        val = read_value(b, eval_expr(b, 1, ""));
        if (b->u->error || !val.valid) return;
        yf = &b->yields[b->nyields];
        if (yf->slot_reg[0] == '\0') {
            yf->slot_reg = alloc_reg(b);
            yf->slot_type = val.type;
        }
        val = convert_val(b, val, yf->slot_type, 0);
        if (b->u->error) return;
        emit_inst(b, transport_op(yf->slot_type),
                  rxc_arena_printf(&b->u->arena, "%s,%s", yf->slot_reg, val.reg));
        emit_cleanup(b, yf->deref_depth, yf->sig_depth);
        expire_scopes_until(b, yf->parent_scope);
        emit_jump(b, yf->merge_lbl);
        return;
    }

    {
        const char *lname = "";
        size_t name_tok = b->pos;
        size_t n = b->nloops;
        if (!at_boundary(b)) {
            lname = cur_tok(b, 0);
            b->pos++;
        }
        if (lname[0] != '\0') {
            int matched_label = 0;
            while (n > 0) {
                if (b->loops[n].label_name[0] != '\0' &&
                    strcmp(b->loops[n].label_name, lname) == 0) {
                    matched_label = 1;
                    break;
                }
                if (b->loops[n].control_name[0] != '\0' &&
                    strcmp(b->loops[n].control_name, lname) == 0) {
                    break;
                }
                n--;
            }
            if (n < 1u) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "LOOP: #INVALID_CONTROL_VARIABLE: no matching loop for %s %s", cmd, lname), name_tok);
                return;
            }
            if (!b->loops[n].is_repetitive && strcmp(cmd, "iterate") == 0) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "LOOP: cannot ITERATE non-repetitive DO block %s", lname), name_tok);
                return;
            }
            if (!matched_label) {
                RxcVal curp = lookup_var(b, lname);
                if (!curp.valid || !curp.is_place ||
                    strcmp(curp.reg, b->loops[n].control_reg) != 0 ||
                    strcmp(curp.base, b->loops[n].control_base) != 0) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "LOOP: #INVALID_CONTROL_VARIABLE: invalid control variable %s", lname), name_tok);
                    return;
                }
            }
        } else {
            while (n > 0 && !b->loops[n].is_repetitive) n--;
        }
        if (n < 1u) {
            body_fail(b, rxc_arena_printf(&b->u->arena, "LOOP: no matching loop for %s %s", cmd, lname), name_tok);
            return;
        }
        emit_cleanup(b, b->loops[n].deref_depth, b->loops[n].sig_depth);
        expire_scopes_until(b, b->loops[n].loop_scope);
        emit_jump(b, strcmp(cmd, "leave") == 0 ? b->loops[n].after_lbl : b->loops[n].repeat_lbl);
    }
}

static void index_handlers(RxcBody *b) {
    size_t n = b->u->ntokens;
    size_t stack[520];
    size_t depth = 0;
    size_t i;

    b->h_head = (size_t *)calloc(n + 2u, sizeof(size_t));
    b->h_next = (size_t *)calloc(n + 2u, sizeof(size_t));
    b->h_last = (size_t *)calloc(n + 2u, sizeof(size_t));
    b->h_lbl = (int *)calloc(n + 2u, sizeof(int));
    b->h_var_reg = (const char **)calloc(n + 2u, sizeof(const char *));
    if (!b->h_head || !b->h_next || !b->h_last || !b->h_lbl || !b->h_var_reg) {
        RX_PANIC_OOM("index_handlers", n + 2u, "handlers");
    }

    for (i = b->pos; i < b->stop; i++) {
        const char *op = b->u->tokens[i].text;
        if (strcmp(op, "do") == 0 || strcmp(op, "loop") == 0 || strcmp(op, "select") == 0) {
            if (depth + 1u < 518u) stack[++depth] = i;
        } else if (strcmp(op, "end") == 0 && depth > 0) {
            depth--;
        } else if (strcmp(op, "on") == 0 && depth > 0 &&
                   i + 1u < b->stop && strcmp(b->u->tokens[i + 1u].text, "signal") == 0) {
            size_t entry = stack[depth];
            if (b->h_last[entry] == 0) b->h_head[entry] = i;
            else b->h_next[b->h_last[entry]] = i;
            b->h_last[entry] = i;
        }
    }
}

static const char *norm_signal_name(RxcArena *a, const char *s) {
    size_t i, n = strlen(s);
    char *up = (char *)rxc_arena_alloc(a, n + 1u);
    for (i = 0; i < n; i++) up[i] = (char)rxc_ascii_upper((unsigned char)s[i]);
    up[n] = '\0';
    if (strcmp(up, "SYNTAX") == 0) return "ERROR";
    return up;
}

static void save_handler(RxcBody *b, size_t arm_tok, const char *sig_name) {
    int code = rxc_signal_code(sig_name);
    if (code == 0) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "SIGNAL: #UNKNOWN_SIGNAL_NAME: unknown signal %s", sig_name), arm_tok);
        return;
    }
    if (code == 1 || code == 31) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "SIGNAL: #SIGNAL_CANNOT_BE_MASKED: signal %s cannot be masked", sig_name), arm_tok);
        return;
    }
    if (b->nsignals >= 2046u) {
        body_fail(b, "LIMIT: too many active signal handlers", arm_tok);
        return;
    }
    b->sig_masks[b->nsignals] = sig_name;
    b->sig_arms[b->nsignals] = arm_tok;
    b->nsignals++;
    emit_inst(b, "sigpush", rxc_quote_arena(&b->u->arena, sig_name));
}

static void emit_do_group(RxcBody *b, size_t start_tok, const char *label_name) {
    size_t saved_sigs = b->nsignals;
    size_t base_derefs = b->nderefs;
    size_t all_start = b->nall_derefs;
    size_t arm = b->h_head[start_tok];
    int done_lbl = (arm > 0 || label_name[0] != '\0') ? alloc_lbl(b) : 0;
    size_t k, active_sigs;
    size_t lp = 0;

    while (arm > 0 && !b->u->error) {
        size_t stop_arm = b->u->tokens[arm].end_clause;
        size_t first = arm + 2u;
        const char *vreg = "";
        b->h_lbl[arm] = alloc_lbl(b);
        if (stop_arm >= first + 2u && strcmp(b->u->tokens[stop_arm - 2u].text, "as") == 0) {
            if (b->u->tokens[stop_arm - 1u].kind != RXC_TK_ID) {
                body_fail(b, "SIGNAL: expected variable name after AS", stop_arm - 2u);
                return;
            }
            vreg = alloc_reg(b);
            stop_arm -= 2u;
        } else if (stop_arm > first && strcmp(b->u->tokens[stop_arm - 1u].text, "as") == 0) {
            body_fail(b, "SIGNAL: missing variable name after AS", stop_arm - 1u);
            return;
        }
        b->h_var_reg[arm] = vreg;
        if (first == stop_arm) {
            int code;
            for (code = 2; code <= 30; code++) {
                save_handler(b, arm, rxc_signal_name(code));
            }
        } else {
            for (k = first; k < stop_arm; k++) {
                if (strcmp(b->u->tokens[k].text, ",") != 0) {
                    save_handler(b, arm, norm_signal_name(&b->u->arena, b->u->tokens[k].text));
                }
            }
        }
        arm = b->h_next[arm];
    }
    if (b->u->error) return;

    /* Install handlers in reverse order so earlier named arms outrank later fallback arms */
    for (k = b->nsignals; k > saved_sigs; k--) {
        size_t idx = k - 1u;
        size_t a = b->sig_arms[idx];
        const char *vreg = b->h_var_reg[a];
        const char *qsig = rxc_quote_arena(&b->u->arena, b->sig_masks[idx]);
        if (vreg && vreg[0]) {
            emit_inst(b, "sigcatch", rxc_arena_printf(&b->u->arena, "lbl%d,%s,%s", b->h_lbl[a], vreg, qsig));
        } else {
            emit_inst(b, "sigbr", rxc_arena_printf(&b->u->arena, "lbl%d,%s", b->h_lbl[a], qsig));
        }
    }

    enter_scope(b);
    {
        int body_scope = b->active_scope;
        size_t body_derefs, all_end;
        if (label_name[0] != '\0') {
            if (b->nloops + 1u >= 255u) {
                body_fail(b, "LIMIT: loop nesting exceeded", 0);
                return;
            }
            lp = ++b->nloops;
            b->loops[lp].label_name = label_name;
            b->loops[lp].control_name = "";
            b->loops[lp].control_reg = "";
            b->loops[lp].control_base = "";
            b->loops[lp].is_repetitive = 0;
            b->loops[lp].loop_scope = b->scope_parent[body_scope];
            b->loops[lp].repeat_lbl = 0;
            b->loops[lp].after_lbl = done_lbl;
            b->loops[lp].deref_depth = base_derefs;
            b->loops[lp].sig_depth = saved_sigs;
        }
        emit_statements(b);
        if (lp > 0) b->nloops--;
        if (b->u->error) return;
        body_derefs = b->nderefs;
        all_end = b->nall_derefs;
        if (b->live) {
            emit_cleanup(b, base_derefs, saved_sigs);
            expire_scope(b, body_scope);
            if (done_lbl > 0) emit_jump(b, done_lbl);
        }

        active_sigs = b->nsignals;
        b->nsignals = saved_sigs;
        arm = b->h_head[start_tok];
        while (arm > 0 && !b->u->error) {
            size_t end_arm = b->u->tokens[arm].end_clause;
            size_t m, j;
            if (b->pos != arm) {
                body_fail(b, "SIGNAL: malformed handler", 0);
                return;
            }
            emit_mark(b, b->h_lbl[arm]);
            b->nderefs = body_derefs;
            b->nsignals = active_sigs;
            emit_cleanup(b, body_derefs, saved_sigs);
            b->nsignals = saved_sigs;
            for (m = all_end; m > all_start; m--) {
                const char *cand = b->all_derefs[m - 1u];
                int keep = 0;
                for (j = base_derefs; j < body_derefs; j++) {
                    if (strcmp(b->derefs[j], cand) == 0) { keep = 1; break; }
                }
                for (j = m; j < all_end && !keep; j++) {
                    if (strcmp(b->all_derefs[j], cand) == 0) { keep = 1; break; }
                }
                if (!keep) emit_inst(b, "unlink", cand);
            }
            enter_scope(b);
            if (b->h_var_reg[arm][0] != '\0') {
                const char *vname = b->u->tokens[end_arm - 1u].text;
                RxcVal lv = add_local_var(b, vname, ".signal", NULL);
                emit_inst(b, "copy", rxc_arena_printf(&b->u->arena, "%s,%s", lv.reg, b->h_var_reg[arm]));
            }
            b->pos = end_arm;
            emit_statements(b);
            if (b->live) {
                emit_cleanup(b, base_derefs, saved_sigs);
                expire_scope(b, b->active_scope);
                expire_scope(b, body_scope);
                emit_jump(b, done_lbl);
            }
            exit_scope(b);
            arm = b->h_next[arm];
        }
        b->nderefs = base_derefs;
        exit_scope(b);
    }

    if (!expect_tok(b, "end")) return;
    if (!at_boundary(b)) {
        if (label_name[0] != '\0' && cur_kind(b, 0) == RXC_TK_ID &&
            strcmp(cur_tok(b, 0), label_name) == 0) {
            b->pos++;
        } else {
            body_fail(b, rxc_arena_printf(&b->u->arena, "DO: END %s does not match DO block", cur_tok(b, 0)), b->pos);
            return;
        }
    }
    if (done_lbl > 0) emit_mark(b, done_lbl);
}

static int is_do_header_delim_boot(const char *tk) {
    return tk[0] == '\0' || strcmp(tk, ";") == 0 || strcmp(tk, "else") == 0 ||
           strcmp(tk, "to") == 0 || strcmp(tk, "by") == 0 || strcmp(tk, "for") == 0 ||
           strcmp(tk, "while") == 0 || strcmp(tk, "until") == 0 || strcmp(tk, "label") == 0;
}

static int do_explicit_type_init_boot(const RxcBody *b) {
    size_t closep;
    const char *tafter;
    if (b->pos >= b->stop) return 0;
    if (cur_kind(b, 0) != RXC_TK_TYPE || strcmp(cur_tok(b, 1), "(") != 0) return 0;
    closep = b->u->tokens[b->pos + 1u].paired;
    if (closep <= b->pos + 1u || closep >= b->stop) return 0;
    tafter = (closep + 1u < b->stop) ? b->u->tokens[closep + 1u].text : "";
    return is_do_header_delim_boot(tafter);
}

static int is_fund_loop_type_boot(const char *t) {
    return strcmp(t, ".int") == 0 || strcmp(t, ".string") == 0 ||
           strcmp(t, ".float") == 0 || strcmp(t, ".boolean") == 0 ||
           strcmp(t, ".decimal") == 0;
}

static const char *loop_arith_type_boot(const RxcBody *b, const char *t) {
    if (strcmp(t, ".decimal") == 0) return ".decimal";
    if (strcmp(t, ".float") == 0) return ".float";
    if (strcmp(t, ".string") == 0) return b->u->floats_decimal ? ".decimal" : ".float";
    return ".int";
}

static int take_do_label_clause(RxcBody *b, const char **out_label) {
    if (strcmp(cur_tok(b, 0), "label") != 0) return 0;
    if ((*out_label)[0] != '\0') {
        body_fail(b, "DO: duplicate LABEL", b->pos);
        return 1;
    }
    b->pos++;
    if (at_boundary(b) || cur_kind(b, 0) != RXC_TK_ID) {
        body_fail(b, "DO: expected identifier after LABEL", b->pos);
        return 1;
    }
    *out_label = cur_tok(b, 0);
    b->pos++;
    return 1;
}

static void emit_repetition(RxcBody *b, size_t start_tok, const char *cmd) {
    const char *label_name = "";
    const char *ctrl_name = "";
    const char *arith_t = ".int";
    RxcVal control = val_invalid();
    RxcVal bound = val_invalid();
    RxcVal step = val_invalid();
    const char *for_rem_reg = "";
    int has_control = 0, has_bound = 0, has_step = 0, has_for = 0;
    int first_lbl, body_lbl, adv_lbl, done_lbl;
    size_t until_pos = 0, until_end = 0;
    size_t lp;

    if (take_tok(b, "parallel")) {
        body_fail(b, "PROFILE: DO PARALLEL is outside Level B", start_tok);
        return;
    }
    if (strcmp(cur_tok(b, 0), "label") == 0 && strcmp(cur_tok(b, 1), "=") != 0) {
        take_do_label_clause(b, &label_name);
        if (b->u->error) return;
    }
    if (at_boundary(b) && strcmp(cmd, "do") == 0) {
        emit_do_group(b, start_tok, label_name);
        return;
    }

    enter_scope(b);
    b->in_do_header = 1;

    if (strcmp(cur_tok(b, 1), "=") == 0) {
        size_t ctrl_tok = b->pos;
        ctrl_name = cur_tok(b, 0);
        b->pos += 2u;
        has_control = 1;
        if (do_explicit_type_init_boot(b)) {
            size_t type_tok = b->pos;
            const char *ltype = rxc_unit_actualtype(b->u, cur_tok(b, 0), "");
            if (!is_fund_loop_type_boot(ltype)) {
                b->in_do_header = 0;
                body_fail(b, "TYPE: #LOOP_CLASSES_NOT_SUPPORTED: Loop classes are not supported here", type_tok);
                return;
            }
            control = add_local_var_ex(b, ctrl_name, ltype, NULL, ctrl_tok, 1);
            arith_t = loop_arith_type_boot(b, ltype);
            assign_place(b, control, emit_initial_value(b, ltype));
            b->pos += 2u;
            if (!take_tok(b, ")")) {
                b->in_do_header = 0;
                {
                    RxcVal initv = eval_expr(b, 1, ltype);
                    if (b->u->error || !initv.valid) return;
                    if (take_tok(b, ",")) {
                        body_fail(b, "SYNTAX: unexpected argument in loop initializer", b->pos - 1u);
                        return;
                    }
                    if (!expect_tok(b, ")")) return;
                    initv = convert_val(b, initv, ltype, 1);
                    if (b->u->error || !initv.valid) return;
                    assign_place(b, control, initv);
                }
                b->in_do_header = 1;
            }
        } else {
            const char *want_ctrl = "";
            RxcVal initv;
            control = lookup_var(b, ctrl_name);
            if (!control.valid && rxc_map_get(&b->taken_map, ctrl_name) != 0) {
                b->in_do_header = 0;
                body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: cannot assign to taken constant %s", ctrl_name), ctrl_tok);
                return;
            }
            if (control.valid && control.is_place) want_ctrl = control.type;
            initv = eval_expr(b, 1, want_ctrl);
            if (b->u->error || !initv.valid) { b->in_do_header = 0; return; }
            if (!control.valid) {
                const char *lvt = loop_arith_type_boot(b, initv.type);
                maybe_warn_disjoint_boot(b, ctrl_name, ctrl_tok);
                control = add_local_var_ex(b, ctrl_name, lvt, NULL, ctrl_tok, 0);
            } else if (control.type[0] == '\0') {
                const char *lvt = loop_arith_type_boot(b, initv.type);
                rxc_unit_register_global(b->u, ctrl_name, lvt, "", "");
                control.type = lvt;
            }
            arith_t = loop_arith_type_boot(b, control.type);
            assign_place(b, control, initv);
        }
        while (!b->u->error) {
            if (!has_bound && take_tok(b, "to")) {
                bound = convert_val(b, eval_expr(b, 1, arith_t), arith_t, 0);
                has_bound = 1;
            } else if (!has_step && take_tok(b, "by")) {
                step = convert_val(b, eval_expr(b, 1, arith_t), arith_t, 0);
                has_step = 1;
            } else if (!has_for && take_tok(b, "for")) {
                RxcVal fc = convert_val(b, eval_expr(b, 1, ".int"), ".int", 0);
                for_rem_reg = alloc_reg(b);
                if (!b->u->error) {
                    emit_inst(b, "icopy", rxc_arena_printf(&b->u->arena, "%s,%s", for_rem_reg, fc.reg));
                }
                has_for = 1;
            } else if (take_do_label_clause(b, &label_name)) {
                /* label handled */
            } else {
                break;
            }
        }
    } else if (take_tok(b, "for")) {
        RxcVal fc = convert_val(b, eval_expr(b, 1, ".int"), ".int", 0);
        for_rem_reg = alloc_reg(b);
        if (!b->u->error) {
            emit_inst(b, "icopy", rxc_arena_printf(&b->u->arena, "%s,%s", for_rem_reg, fc.reg));
        }
        has_for = 1;
    } else if (!at_boundary(b) &&
               strcmp(cur_tok(b, 0), "while") != 0 &&
               strcmp(cur_tok(b, 0), "until") != 0 &&
               strcmp(cur_tok(b, 0), "forever") != 0) {
        bound = convert_val(b, eval_expr(b, 1, ".int"), ".int", 0);
        has_bound = 1;
        control = val_reg_place(".int", alloc_reg(b), 0);
        has_control = 1;
        if (!b->u->error) {
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,1", control.reg));
        }
    } else {
        take_tok(b, "forever");
    }

    if (!b->u->error) take_do_label_clause(b, &label_name);
    if (b->u->error) { b->in_do_header = 0; return; }

    first_lbl = alloc_lbl(b);
    body_lbl = alloc_lbl(b);
    adv_lbl = alloc_lbl(b);
    done_lbl = alloc_lbl(b);

    emit_mark(b, first_lbl);

    if (has_for) {
        const char *fcond = alloc_reg(b);
        emit_inst(b, "igt", rxc_arena_printf(&b->u->arena, "%s,%s,0", fcond, for_rem_reg));
        emit_inst(b, "brf", rxc_arena_printf(&b->u->arena, "lbl%d,%s", done_lbl, fcond));
    }

    if (has_bound) {
        char ap = arith_t[1];
        RxcVal cur = (strcmp(control.type, ".boolean") == 0)
            ? read_value(b, control)
            : convert_val(b, read_value(b, control), arith_t, 0);
        const char *treg = alloc_reg(b);
        if (has_step) {
            int neg_lbl = alloc_lbl(b);
            int chk_done = alloc_lbl(b);
            const char *sneg = alloc_reg(b);
            if (ap == 'i') {
                emit_inst(b, "ilt", rxc_arena_printf(&b->u->arena, "%s,%s,0", sneg, step.reg));
            } else {
                const char *zreg = alloc_reg(b);
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", zreg, ap == 'd' ? "0.0d" : "0.0"));
                emit_inst(b, rxc_arena_printf(&b->u->arena, "%clt", ap),
                          rxc_arena_printf(&b->u->arena, "%s,%s,%s", sneg, step.reg, zreg));
            }
            emit_inst(b, "brt", rxc_arena_printf(&b->u->arena, "lbl%d,%s", neg_lbl, sneg));
            emit_inst(b, rxc_arena_printf(&b->u->arena, "%clte", ap),
                      rxc_arena_printf(&b->u->arena, "%s,%s,%s", treg, cur.reg, bound.reg));
            emit_jump(b, chk_done);
            emit_mark(b, neg_lbl);
            emit_inst(b, rxc_arena_printf(&b->u->arena, "%cgte", ap),
                      rxc_arena_printf(&b->u->arena, "%s,%s,%s", treg, cur.reg, bound.reg));
            emit_mark(b, chk_done);
        } else {
            emit_inst(b, rxc_arena_printf(&b->u->arena, "%clte", ap),
                      rxc_arena_printf(&b->u->arena, "%s,%s,%s", treg, cur.reg, bound.reg));
        }
        emit_inst(b, "brf", rxc_arena_printf(&b->u->arena, "lbl%d,%s", done_lbl, treg));
    }

    if (take_tok(b, "while")) {
        RxcVal wcond = convert_val(b, eval_expr(b, 1, ".boolean"), ".boolean", 0);
        if (b->u->error) { b->in_do_header = 0; return; }
        emit_inst(b, "brf", rxc_arena_printf(&b->u->arena, "lbl%d,%s", done_lbl, wcond.reg));
    } else if (take_tok(b, "until")) {
        size_t scan = b->pos;
        size_t cend = (b->pos < b->stop) ? b->u->tokens[b->pos].end_clause : b->stop;
        int depth = 0;
        if (b->stop < cend) cend = b->stop;
        while (scan < cend) {
            const char *st = b->u->tokens[scan].text;
            if (strcmp(st, "(") == 0 || strcmp(st, "[") == 0) depth++;
            else if ((strcmp(st, ")") == 0 || strcmp(st, "]") == 0) && depth > 0) depth--;
            else if (depth == 0 && (strcmp(st, ";") == 0 || strcmp(st, "else") == 0 || strcmp(st, "label") == 0)) {
                break;
            }
            scan++;
        }
        if (scan == b->pos) {
            b->in_do_header = 0;
            body_fail(b, "SYNTAX: expression expected", b->pos);
            return;
        }
        until_pos = b->pos;
        until_end = scan;
        b->pos = scan;
    }

    if (!b->u->error) take_do_label_clause(b, &label_name);
    b->in_do_header = 0;
    if (b->u->error) return;

    if (!at_boundary(b)) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "DO: unexpected loop option %s", cur_tok(b, 0)), 0);
        return;
    }

    if (b->nloops + 1u >= 255u) {
        body_fail(b, "LIMIT: loop nesting exceeded", 0);
        return;
    }
    lp = ++b->nloops;
    b->loops[lp].label_name = label_name;
    b->loops[lp].control_name = ctrl_name;
    b->loops[lp].control_reg = (has_control && control.is_place) ? control.reg : "";
    b->loops[lp].control_base = (has_control && control.is_place) ? control.base : "";
    b->loops[lp].is_repetitive = 1;
    b->loops[lp].loop_scope = b->active_scope;
    b->loops[lp].repeat_lbl = adv_lbl;
    b->loops[lp].after_lbl = done_lbl;
    b->loops[lp].deref_depth = b->nderefs;
    b->loops[lp].sig_depth = b->nsignals;

    emit_mark(b, body_lbl);
    emit_statements(b);
    if (!expect_tok(b, "end")) return;
    if (!at_boundary(b)) {
        const char *ename = cur_tok(b, 0);
        if (cur_kind(b, 0) == RXC_TK_ID &&
            ((label_name[0] != '\0' && strcmp(ename, label_name) == 0) ||
             (ctrl_name[0] != '\0' && strcmp(ename, ctrl_name) == 0))) {
            b->pos++;
        } else {
            body_fail(b, rxc_arena_printf(&b->u->arena, "DO: END %s does not match loop", ename), b->pos);
            return;
        }
    }
    if (b->live) {
        emit_cleanup(b, b->loops[lp].deref_depth, b->nsignals);
        emit_jump(b, adv_lbl);
    }
    b->nderefs = b->loops[lp].deref_depth;
    b->nloops--;

    emit_mark(b, adv_lbl);
    if (until_pos > 0) {
        RxcVal ucond = convert_val(b, eval_span_expr(b, until_pos, until_end, ".boolean"), ".boolean", 0);
        if (b->u->error || !ucond.valid) return;
        emit_inst(b, "brt", rxc_arena_printf(&b->u->arena, "lbl%d,%s", done_lbl, ucond.reg));
    }
    if (has_for) {
        emit_inst(b, "isub", rxc_arena_printf(&b->u->arena, "%s,%s,1", for_rem_reg, for_rem_reg));
    }
    if (has_control) {
        char ap = arith_t[1];
        if (ap == 'i') {
            RxcVal cur = read_value(b, control);
            const char *nxt = alloc_reg(b);
            const char *stept = (strcmp(control.type, ".boolean") == 0) ? ".boolean" : ".int";
            if (has_step) {
                emit_inst(b, "iadd", rxc_arena_printf(&b->u->arena, "%s,%s,%s", nxt, cur.reg, step.reg));
            } else {
                emit_inst(b, "iadd", rxc_arena_printf(&b->u->arena, "%s,%s,1", nxt, cur.reg));
            }
            assign_place(b, control, val_rvalue(stept, nxt));
        } else {
            RxcVal cur = convert_val(b, read_value(b, control), arith_t, 0);
            const char *nxt = alloc_reg(b);
            const char *step_reg = step.reg;
            if (!has_step) {
                step_reg = alloc_reg(b);
                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%s", step_reg, ap == 'd' ? "1.0d" : "1.0"));
            }
            emit_inst(b, rxc_arena_printf(&b->u->arena, "%cadd", ap),
                      rxc_arena_printf(&b->u->arena, "%s,%s,%s", nxt, cur.reg, step_reg));
            assign_place(b, control, val_rvalue(arith_t, nxt));
        }
    }
    emit_jump(b, first_lbl);
    emit_mark(b, done_lbl);
    expire_scope(b, b->active_scope);
    exit_scope(b);
}

static const char *sigtrap_thunk_name(RxcArena *a, const char *sym) {
    size_t len = strlen(sym), i;
    char *out = (char *)rxc_arena_alloc(a, len + 12u);
    memcpy(out, "__rxsignal_", 11u);
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)sym[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') {
            out[11u + i] = (char)c;
        } else {
            out[11u + i] = '_';
        }
    }
    out[11u + len] = '\0';
    return out;
}

static void emit_signal_stmt(RxcBody *b) {
    if (take_tok(b, "on")) {
        size_t first = b->pos;
        size_t last, htok, pid, j;
        const RxcProc *hpr;
        const char *arg_t, *res_t, *thunk;
        int emitted = 0;
        while (!at_boundary(b) && strcmp(cur_tok(b, 0), "call") != 0) b->pos++;
        last = b->pos;
        if (!expect_tok(b, "call")) return;
        htok = b->pos;
        pid = resolve_proc_at(b, cur_tok(b, 0), "", htok);
        b->pos++;
        if (b->u->error) return;
        if (pid == 0) {
            body_fail(b, rxc_arena_printf(&b->u->arena,
                          "SIGNAL: #SIGNAL_HANDLER_NOT_FOUND: unknown signal handler %s",
                          b->u->tokens[htok].raw), htok);
            return;
        }
        hpr = &b->u->procs[pid];
        arg_t = (hpr->argc == 1u)
            ? rxc_unit_actualtype(b->u, b->u->params[hpr->param_base + 1u].type, "")
            : "";
        res_t = rxc_unit_actualtype(b->u, hpr->result, "");
        if (hpr->role != RXC_ROLE_PROC || hpr->is_vararg || hpr->argc != 1u ||
            b->u->params[hpr->param_base + 1u].is_exposed ||
            (strcmp(arg_t, ".rxfnsb..signal") != 0 && strcmp(arg_t, ".signal") != 0) ||
            (strcmp(res_t, ".rxfnsb..signalaction") != 0 && strcmp(res_t, ".signalaction") != 0)) {
            body_fail(b, rxc_arena_printf(&b->u->arena,
                          "SIGNAL: #SIGNAL_HANDLER_BAD_SIGNATURE: bad signal handler signature %s",
                          b->u->tokens[htok].raw), htok);
            return;
        }
        thunk = sigtrap_thunk_name(&b->u->arena, hpr->symbol);
        if (b->sigtrap_procs && rxc_map_get(b->sigtrap_procs, hpr->symbol) == 0) {
            rxc_map_put(b->sigtrap_procs, hpr->symbol, (int)pid);
        }
        for (j = first; j < last; j++) {
            if (strcmp(b->u->tokens[j].text, ",") != 0) {
                const char *sn = norm_signal_name(&b->u->arena, b->u->tokens[j].text);
                int sc = rxc_signal_code(sn);
                if (sc == 0) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "SIGNAL: #UNKNOWN_SIGNAL_NAME: unknown signal %s", sn), j);
                    return;
                }
                if (sc == 1 || sc == 31) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "SIGNAL: #SIGNAL_CANNOT_BE_MASKED: signal %s cannot be masked", sn), j);
                    return;
                }
                emit_inst(b, "sigtrap",
                          rxc_arena_printf(&b->u->arena, "%s(),%s",
                                           thunk,
                                           rxc_quote_arena(&b->u->arena, sn)));
                emitted++;
            }
        }
        if (emitted == 0) body_fail(b, "SIGNAL: expected signal name", first);
        return;
    }

    if (take_tok(b, "off")) {
        do {
            size_t stok = b->pos;
            const char *sn = norm_signal_name(&b->u->arena, cur_tok(b, 0));
            int sc = rxc_signal_code(sn);
            if (sc == 0) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "SIGNAL: #UNKNOWN_SIGNAL_NAME: unknown signal %s", sn), stok);
                return;
            }
            if (sc == 1 || sc == 31) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "SIGNAL: #SIGNAL_CANNOT_BE_MASKED: signal %s cannot be masked", sn), stok);
                return;
            }
            b->pos++;
            emit_inst(b, rxc_signal_off_op(sn), rxc_quote_arena(&b->u->arena, sn));
        } while (take_tok(b, ","));
        return;
    }

    if ((strcmp(cur_tok(b, 0), ".signal") == 0 || strcmp(cur_tok(b, 0), ".rxfnsb..signal") == 0) &&
        strcmp(cur_tok(b, 1), "(") == 0 && cur_kind(b, 2) == RXC_TK_STRING &&
        (strcmp(cur_tok(b, 3), ")") == 0 || strcmp(cur_tok(b, 3), ",") == 0)) {
        const char *raw_lit = b->u->tokens[b->pos + 2u].raw;
        size_t slen = strlen(raw_lit);
        char quote = raw_lit[0];
        char sfx = (char)rxc_ascii_lower((unsigned char)raw_lit[slen - 1u]);
        if (sfx == quote && slen >= 2u) {
            RxcBuf unesc;
            size_t i;
            const char *trimmed, *sn;
            int sc;
            rxc_buf_init(&unesc);
            for (i = 1u; i + 1u < slen; i++) {
                if (raw_lit[i] == quote && i + 2u < slen && raw_lit[i + 1u] == quote) {
                    rxc_buf_append_ch(&unesc, quote);
                    i++;
                } else {
                    rxc_buf_append_ch(&unesc, raw_lit[i]);
                }
            }
            trimmed = unesc.data ? unesc.data : "";
            while (*trimmed == ' ' || *trimmed == '\t') trimmed++;
            {
                size_t tlen = strlen(trimmed);
                char *clean;
                while (tlen > 0 && (trimmed[tlen - 1u] == ' ' || trimmed[tlen - 1u] == '\t')) tlen--;
                clean = rxc_arena_strndup(&b->u->arena, trimmed, tlen);
                sn = norm_signal_name(&b->u->arena, clean);
            }
            rxc_buf_free(&unesc);
            sc = rxc_signal_code(sn);
            if (sc == 0) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "SIGNAL: #UNKNOWN_SIGNAL_NAME: unknown signal %s", sn), b->pos + 2u);
                return;
            }
            if (sc == 31) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "SIGNAL: #SIGNAL_CANNOT_BE_RAISED: signal %s cannot be raised", sn), b->pos + 2u);
                return;
            }
            b->pos += 3u;
            if (take_tok(b, ",")) {
                RxcVal msg = convert_val(b, eval_expr(b, 1, ".string"), ".string", 0);
                if (b->u->error || !msg.valid) return;
                if (!expect_tok(b, ")")) return;
                emit_inst(b, "signal",
                          rxc_arena_printf(&b->u->arena, "%s,%s",
                                           rxc_quote_arena(&b->u->arena, sn), msg.reg));
            } else {
                if (!expect_tok(b, ")")) return;
                emit_inst(b, "signal", rxc_quote_arena(&b->u->arena, sn));
            }
            return;
        }
    }

    {
        const char *sn = norm_signal_name(&b->u->arena, cur_tok(b, 0));
        int sc = 0;
        if (cur_kind(b, 0) == RXC_TK_ID &&
            !(strcmp(cur_tok(b, 1), "(") == 0 && b->pos + 1u < b->stop &&
              b->u->tokens[b->pos + 1u].first == b->u->tokens[b->pos].last) &&
            strcmp(cur_tok(b, 1), "[") != 0 &&
            !(cur_tok(b, 1)[0] == '.' && b->pos + 1u < b->stop &&
              b->u->tokens[b->pos + 1u].first == b->u->tokens[b->pos].last)) {
            sc = rxc_signal_code(sn);
        }
        if (sc == 0) {
            /* Object signal dispatch: call obj.name(), remap SYNTAX -> ERROR, preserve payload() + message() */
            RxcVal obj = read_value(b, eval_expr(b, 1, ""));
            const char *obj_slot, *mreg, *code_reg, *cmp_reg, *pl_mreg, *pl_reg, *msg_mreg, *msg_reg, *carry_reg, *lnk_reg;
            int wbase, not_syn_lbl;
            if (b->u->error || !obj.valid) return;
            obj_slot = alloc_reg(b);
            emit_inst(b, transport_op(obj.type), rxc_arena_printf(&b->u->arena, "%s,%s", obj_slot, obj.reg));
            mreg = alloc_reg(b);
            emit_inst(b, "resolvemethod",
                      rxc_arena_printf(&b->u->arena, "%s,%s,\"rxsig1|name|.string|\"", mreg, obj_slot));
            wbase = b->next_reg;
            b->next_reg += 2;
            code_reg = alloc_reg(b);
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "r%d,1", wbase));
            emit_inst(b, "link", rxc_arena_printf(&b->u->arena, "r%d,%s", wbase + 1, obj_slot));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,256", wbase + 1));
            emit_inst(b, "dcall", rxc_arena_printf(&b->u->arena, "%s,%s,r%d", code_reg, mreg, wbase));
            emit_inst(b, "unlink", rxc_arena_printf(&b->u->arena, "r%d", wbase + 1));

            cmp_reg = alloc_reg(b);
            not_syn_lbl = alloc_lbl(b);
            emit_inst(b, "seq", rxc_arena_printf(&b->u->arena, "%s,%s,\"SYNTAX\"", cmp_reg, code_reg));
            emit_inst(b, "brf", rxc_arena_printf(&b->u->arena, "lbl%d,%s", not_syn_lbl, cmp_reg));
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,\"ERROR\"", code_reg));
            emit_mark(b, not_syn_lbl);

            pl_mreg = alloc_reg(b);
            emit_inst(b, "resolvemethod",
                      rxc_arena_printf(&b->u->arena, "%s,%s,\"rxsig1|payload|.object|\"", pl_mreg, obj_slot));
            pl_reg = alloc_reg(b);
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "r%d,1", wbase));
            emit_inst(b, "link", rxc_arena_printf(&b->u->arena, "r%d,%s", wbase + 1, obj_slot));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,256", wbase + 1));
            emit_inst(b, "dcall", rxc_arena_printf(&b->u->arena, "%s,%s,r%d", pl_reg, pl_mreg, wbase));
            emit_inst(b, "unlink", rxc_arena_printf(&b->u->arena, "r%d", wbase + 1));

            msg_mreg = alloc_reg(b);
            emit_inst(b, "resolvemethod",
                      rxc_arena_printf(&b->u->arena, "%s,%s,\"rxsig1|message|.string|\"", msg_mreg, obj_slot));
            msg_reg = alloc_reg(b);
            emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "r%d,1", wbase));
            emit_inst(b, "link", rxc_arena_printf(&b->u->arena, "r%d,%s", wbase + 1, obj_slot));
            emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "r%d,256", wbase + 1));
            emit_inst(b, "dcall", rxc_arena_printf(&b->u->arena, "%s,%s,r%d", msg_reg, msg_mreg, wbase));
            emit_inst(b, "unlink", rxc_arena_printf(&b->u->arena, "r%d", wbase + 1));
            carry_reg = alloc_reg(b);
            lnk_reg = alloc_reg(b);
            emit_inst(b, "setattrs", rxc_arena_printf(&b->u->arena, "%s,3", carry_reg));
            emit_inst(b, "attrseti", rxc_arena_printf(&b->u->arena, "%s,1,5933584781373192993", carry_reg));
            emit_inst(b, "attrsets", rxc_arena_printf(&b->u->arena, "%s,2,%s", carry_reg, msg_reg));
            emit_inst(b, "attrlink", rxc_arena_printf(&b->u->arena, "%s,%s,3", lnk_reg, carry_reg));
            emit_inst(b, "copy", rxc_arena_printf(&b->u->arena, "%s,%s", lnk_reg, pl_reg));
            emit_inst(b, "unlink", lnk_reg);
            emit_inst(b, "signal", rxc_arena_printf(&b->u->arena, "%s,%s", code_reg, carry_reg));
            return;
        }
        if (sc == 31) {
            body_fail(b, rxc_arena_printf(&b->u->arena, "SIGNAL: #SIGNAL_CANNOT_BE_RAISED: signal %s cannot be raised", sn), b->pos);
            return;
        }
        b->pos++;
        if (at_boundary(b)) {
            emit_inst(b, "signal", rxc_quote_arena(&b->u->arena, sn));
        } else {
            RxcVal msg = read_value(b, eval_expr(b, 1, ""));
            if (!b->u->error && msg.valid) {
                emit_inst(b, "signal",
                          rxc_arena_printf(&b->u->arena, "%s,%s",
                                           rxc_quote_arena(&b->u->arena, sn), msg.reg));
            }
        }
    }
}

static RxcVal emit_addr_redirect(RxcBody *b, const char *helper_suffix, RxcVal arg_val, int has_arg) {
    size_t pid = rxc_unit_resolve(b->u, rxc_arena_printf(&b->u->arena, "_rxsysb.._%s", helper_suffix), "");
    const char *ret_reg;
    if (pid == 0) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "ADDRESS: missing runtime adapter %s", helper_suffix), 0);
        return val_invalid();
    }
    ret_reg = alloc_reg(b);
    if (has_arg) {
        const char *vtmp = alloc_reg(b);
        emit_inst(b, transport_op(arg_val.type), rxc_arena_printf(&b->u->arena, "%s,%s", vtmp, arg_val.reg));
        emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,768", vtmp));
        emit_inst(b, "call1", rxc_arena_printf(&b->u->arena, "%s,%s(),%s", ret_reg, b->u->procs[pid].symbol, vtmp));
    } else {
        emit_inst(b, "call", rxc_arena_printf(&b->u->arena, "%s,%s()", ret_reg, b->u->procs[pid].symbol));
    }
    return val_rvalue(b->u->procs[pid].result, ret_reg);
}

static RxcVal emit_fixed_runtime_call(RxcBody *b, size_t pid,
                                      const char *const *regs,
                                      const char *const *types,
                                      const int *is_expose,
                                      size_t nargs) {
    const char *ret_reg = alloc_reg(b);
    size_t i;
    if (nargs == 0) {
        emit_inst(b, "call", rxc_arena_printf(&b->u->arena, "%s,%s()", ret_reg, b->u->procs[pid].symbol));
    } else if (nargs <= 4u) {
        RxcBuf cargs;
        rxc_buf_init(&cargs);
        rxc_buf_printf(&cargs, "%s,%s()", ret_reg, b->u->procs[pid].symbol);
        for (i = 0; i < nargs; i++) {
            const char *r = regs[i];
            if (is_expose[i]) {
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,256", r));
            } else {
                const char *vtmp = alloc_reg(b);
                emit_inst(b, transport_op(types[i]), rxc_arena_printf(&b->u->arena, "%s,%s", vtmp, r));
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,768", vtmp));
                r = vtmp;
            }
            rxc_buf_printf(&cargs, ",%s", r);
        }
        emit_inst(b, rxc_arena_printf(&b->u->arena, "call%u", (unsigned)nargs), cargs.data);
        rxc_buf_free(&cargs);
    } else {
        int wbase = b->next_reg;
        b->next_reg += (int)(nargs + 1u);
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "r%d,%u", wbase, (unsigned)nargs));
        for (i = 0; i < nargs; i++) {
            const char *cell = rxc_arena_printf(&b->u->arena, "r%d", wbase + (int)i + 1);
            if (is_expose[i]) {
                emit_inst(b, "link", rxc_arena_printf(&b->u->arena, "%s,%s", cell, regs[i]));
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,256", cell));
            } else {
                emit_inst(b, transport_op(types[i]), rxc_arena_printf(&b->u->arena, "%s,%s", cell, regs[i]));
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,768", cell));
            }
        }
        emit_inst(b, "call", rxc_arena_printf(&b->u->arena, "%s,%s(),r%d", ret_reg, b->u->procs[pid].symbol, wbase));
        for (i = 0; i < nargs; i++) {
            if (is_expose[i]) {
                emit_inst(b, "unlink", rxc_arena_printf(&b->u->arena, "r%d", wbase + (int)i + 1));
            }
        }
    }
    return val_rvalue(b->u->procs[pid].result, ret_reg);
}

static void emit_address_stmt(RxcBody *b, int implicit) {
    typedef struct AddrAnchor {
        const char *name;
        RxcVal place;
        int is_stem;
    } AddrAnchor;

    const char *arg_regs[256];
    int arg_expose[256];
    const char *arg_types[256];
    AddrAnchor anchors[120];
    size_t nanchors = 0;
    int has_stem_anchor = 0;
    int has_expose_clause = 0;
    int has_sandbox_clause = 0;
    const char *sandbox_slot = NULL;
    const char *cmd_literal = "";
    size_t cmd_tok_start = 0, cmd_tok_end = 0, cmd_tok_i;
    size_t i;
    const char *ret_reg;
    RxcVal rc_var;

    memset((void *)arg_regs, 0, sizeof(arg_regs));
    memset(arg_expose, 0, sizeof(arg_expose));
    memset((void *)arg_types, 0, sizeof(arg_types));

    if (at_boundary(b)) {
        body_fail(b, "ADDRESS: requires an environment or command", 0);
        return;
    }

    if (!implicit && strcmp(cur_tok(b, 0), "value") == 0) {
        size_t p_set;
        RxcVal env_val, rc_v;
        const char *sr[1], *st[1] = { ".string" };
        int se[1] = { 0 };
        b->pos++;
        if (at_boundary(b)) {
            body_fail(b, "ADDRESS: ADDRESS VALUE requires an expression", 0);
            return;
        }
        if ((strcmp(cur_tok(b, 0), "addressenv") == 0 || strcmp(cur_tok(b, 0), "rxfnsb..addressenv") == 0) &&
            strcmp(cur_tok(b, 1), "(") == 0 && strcmp(cur_tok(b, 2), ")") == 0 &&
            strcmp(cur_tok(b, 3), ".environment_name") == 0 &&
            strcmp(cur_tok(b, 4), "(") == 0 && strcmp(cur_tok(b, 5), ")") == 0) {
            const char *t6 = cur_tok(b, 6);
            if (t6[0] == '\0' || strcmp(t6, ";") == 0 || strcmp(t6, "else") == 0) {
                b->pos += 6u;
                return;
            }
        }
        env_val = convert_val(b, eval_expr(b, 1, ".string"), ".string", 0);
        if (b->u->error) return;
        if (!at_boundary(b)) {
            body_fail(b, "ADDRESS: unexpected token after ADDRESS VALUE expression", 0);
            return;
        }
        p_set = rxc_unit_resolve(b->u, "_rxsysb.._set_address_environment", "");
        if (p_set == 0u) {
            body_fail(b, "ADDRESS: missing _set_address_environment runtime procedure", 0);
            return;
        }
        sr[0] = env_val.reg;
        rc_v = emit_fixed_runtime_call(b, p_set, sr, st, se, 1u);
        rc_var = lookup_var(b, "rc");
        if (!rc_var.valid) rc_var = add_local_var(b, "rc", ".int", NULL);
        assign_place(b, rc_var, rc_v);
        return;
    }

    if (!implicit && cur_kind(b, 0) == RXC_TK_ID) {
        const char *t0 = cur_tok(b, 0);
        if (strcmp(t0, "sandbox") == 0) {
            const char *t1 = cur_tok(b, 1);
            if (t1[0] != '\0' && strcmp(t1, ";") != 0 && strcmp(t1, "else") != 0) {
                body_fail(b, "ADDRESS: #ADDRESS SANDBOX must be attached to a command", 0);
                return;
            }
        }
        if (strcmp(t0, "input") == 0 || strcmp(t0, "output") == 0 ||
            strcmp(t0, "error") == 0 || strcmp(t0, "expose") == 0) {
            const char *t1 = cur_tok(b, 1);
            if (t1[0] != '\0' && strcmp(t1, ";") != 0 && strcmp(t1, "else") != 0) {
                body_fail(b, "ADDRESS: requires a command expression", 0);
                return;
            }
        }
        {
            const char *raw_env = b->u->tokens[b->pos].raw ? b->u->tokens[b->pos].raw : t0;
            RxcVal env = eval_string_lit(b, rxc_arena_printf(&b->u->arena, "'%s'", raw_env), ".string", 0);
            arg_regs[1] = env.reg;
            arg_types[1] = ".string";
            b->pos++;
            if (at_boundary(b)) {
                size_t p_set = rxc_unit_resolve(b->u, "_rxsysb.._set_address_environment", "");
                const char *sr[1], *st[1] = { ".string" };
                int se[1] = { 0 };
                RxcVal rc_v;
                if (p_set == 0u) {
                    body_fail(b, "ADDRESS: missing _set_address_environment runtime procedure", 0);
                    return;
                }
                sr[0] = env.reg;
                rc_v = emit_fixed_runtime_call(b, p_set, sr, st, se, 1u);
                rc_var = lookup_var(b, "rc");
                if (!rc_var.valid) rc_var = add_local_var(b, "rc", ".int", NULL);
                assign_place(b, rc_var, rc_v);
                return;
            }
            if (strcmp(cur_tok(b, 0), "sandbox") == 0) {
                const char *t2 = cur_tok(b, 2);
                if (t2[0] == '\0' || strcmp(t2, ";") == 0 || strcmp(t2, "else") == 0) {
                    body_fail(b, "ADDRESS: #ADDRESS SANDBOX must be attached to a command", 0);
                    return;
                }
            }
            if ((strcmp(cur_tok(b, 0), "input") == 0 || strcmp(cur_tok(b, 0), "output") == 0 ||
                 strcmp(cur_tok(b, 0), "error") == 0 || strcmp(cur_tok(b, 0), "expose") == 0)) {
                const char *t2 = cur_tok(b, 2);
                if (t2[0] == '\0' || strcmp(t2, ";") == 0 || strcmp(t2, "else") == 0) {
                    body_fail(b, "ADDRESS: requires a command expression", 0);
                    return;
                }
            }
        }
    } else {
        RxcVal env = eval_string_lit(b, "''", ".string", 0);
        arg_regs[1] = env.reg;
        arg_types[1] = ".string";
    }

    {
        RxcVal cmd;
        int prev_addr = b->in_address;
        cmd_tok_start = b->pos;
        b->in_address = 1;
        cmd = convert_val(b, eval_expr(b, 1, ".string"), ".string", 0);
        b->in_address = prev_addr;
        cmd_tok_end = b->pos;
        if (b->u->error) return;
        arg_regs[2] = cmd.reg;
    }
    arg_types[2] = ".string";

    while (!at_boundary(b) && !b->u->error) {
        size_t slot_idx;
        const char *vname, *kind;
        RxcVal xv, redir;
        if (take_tok(b, "expose")) {
            if (has_expose_clause) {
                body_fail(b, "ADDRESS: duplicate EXPOSE", 0);
                return;
            }
            has_expose_clause = 1;
            if (at_boundary(b) || strcmp(cur_tok(b, 0), "input") == 0 || strcmp(cur_tok(b, 0), "output") == 0 ||
                strcmp(cur_tok(b, 0), "error") == 0 || strcmp(cur_tok(b, 0), "expose") == 0 ||
                strcmp(cur_tok(b, 0), "sandbox") == 0) {
                body_fail(b, "ADDRESS: EXPOSE clause requires an operand", 0);
                return;
            }
            while (!at_boundary(b) && !b->u->error) {
                const char *ct = cur_tok(b, 0);
                char *ename;
                const char *eraw;
                int is_arr = 0;
                RxcVal ex;
                size_t dup;
                int seen_dup = 0;
                if (strcmp(ct, "input") == 0 || strcmp(ct, "output") == 0 || strcmp(ct, "error") == 0 ||
                    strcmp(ct, "expose") == 0 || strcmp(ct, "sandbox") == 0) {
                    break;
                }
                if (take_tok(b, ",")) continue;
                if (cur_kind(b, 0) != RXC_TK_ID) {
                    body_fail(b, "ADDRESS: EXPOSE only accepts variable names", 0);
                    return;
                }
                eraw = b->u->tokens[b->pos].raw ? b->u->tokens[b->pos].raw : ct;
                ename = rxc_arena_strdup(&b->u->arena, ct);
                b->pos++;
                if (strlen(eraw) > 1u && eraw[strlen(eraw) - 1u] == '.') {
                    ename[strlen(ename) - 1u] = '\0';
                    is_arr = 1;
                } else if (strcmp(cur_tok(b, 0), "[") == 0 && strcmp(cur_tok(b, 1), "]") == 0) {
                    b->pos += 2u;
                    is_arr = 1;
                } else if (strcmp(cur_tok(b, 0), ".") == 0) {
                    b->pos += 1u;
                    is_arr = 1;
                }
                ex = lookup_var(b, ename);
                if (!ex.valid) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "ADDRESS: unknown EXPOSE variable %s", ename), 0);
                    return;
                }
                if (strcmp(ex.type, ".string[]") == 0) is_arr = 1;
                else if (is_arr) {
                    body_fail(b, "ADDRESS: EXPOSE array bindings must be .string[]", 0);
                    return;
                } else if (strcmp(ex.type, ".string") != 0) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "ADDRESS: expected string binding for %s", ename), 0);
                    return;
                }
                for (dup = 0; dup < nanchors; dup++) {
                    if (anchors[dup].is_stem == is_arr && strcmp(anchors[dup].name, ename) == 0) {
                        seen_dup = 1;
                        break;
                    }
                }
                if (!seen_dup && nanchors < 118u) {
                    if (is_arr) has_stem_anchor = 1;
                    anchors[nanchors].name = ename;
                    anchors[nanchors].place = ex;
                    anchors[nanchors].is_stem = is_arr;
                    nanchors++;
                }
            }
            continue;
        }
        if (take_tok(b, "sandbox")) {
            const char *nt1;
            if (has_sandbox_clause) {
                body_fail(b, "ADDRESS: duplicate SANDBOX", 0);
                return;
            }
            has_sandbox_clause = 1;
            if (at_boundary(b) || strcmp(cur_tok(b, 0), "input") == 0 || strcmp(cur_tok(b, 0), "output") == 0 ||
                strcmp(cur_tok(b, 0), "error") == 0 || strcmp(cur_tok(b, 0), "expose") == 0 ||
                strcmp(cur_tok(b, 0), "sandbox") == 0) {
                body_fail(b, "ADDRESS: SANDBOX clause requires an operand", 0);
                return;
            }
            nt1 = cur_tok(b, 1);
            if (cur_kind(b, 0) == RXC_TK_ID &&
                (nt1[0] == '\0' || strcmp(nt1, ";") == 0 || strcmp(nt1, "else") == 0 ||
                 strcmp(nt1, "input") == 0 || strcmp(nt1, "output") == 0 || strcmp(nt1, "error") == 0 ||
                 strcmp(nt1, "expose") == 0 || strcmp(nt1, "sandbox") == 0)) {
                RxcVal sx = lookup_var(b, cur_tok(b, 0));
                if (!sx.valid) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "NAME: unknown variable %s", cur_tok(b, 0)), 0);
                    return;
                }
                b->pos++;
                if (strcmp(sx.type, "._rxsysb..addresssandbox") != 0 &&
                    !rxc_unit_implements(b->u, sx.type, "._rxsysb..addresssandbox")) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: cannot convert %s to ._rxsysb..addresssandbox", sx.type), 0);
                    return;
                }
                sandbox_slot = address_slot(b, sx);
            } else {
                int prev_addr = b->in_address;
                RxcVal sv;
                const char *stmp;
                b->in_address = 1;
                sv = convert_val(b, eval_expr(b, 1, "._rxsysb..addresssandbox"), "._rxsysb..addresssandbox", 0);
                b->in_address = prev_addr;
                if (b->u->error) return;
                stmp = alloc_reg(b);
                emit_inst(b, "copy", rxc_arena_printf(&b->u->arena, "%s,%s", stmp, sv.reg));
                sandbox_slot = stmp;
            }
            continue;
        }
        if (take_tok(b, "input")) slot_idx = 3u;
        else if (take_tok(b, "output")) slot_idx = 4u;
        else if (take_tok(b, "error")) slot_idx = 5u;
        else { body_fail(b, "ADDRESS: expected redirection", 0); return; }

        if (arg_regs[slot_idx] != NULL) {
            body_fail(b, "ADDRESS: duplicate redirection", 0);
            return;
        }
        vname = cur_tok(b, 0);
        xv = lookup_var(b, vname);
        if (!xv.valid) {
            body_fail(b, rxc_arena_printf(&b->u->arena, "ADDRESS: unknown redirection %s", vname), 0);
            return;
        }
        b->pos++;
        if (strcmp(xv.type, ".string") == 0) kind = "string";
        else if (strcmp(xv.type, ".string[]") == 0) kind = "array";
        else { body_fail(b, "ADDRESS: redirection requires string or string array", 0); return; }

        if (slot_idx == 3u) {
            redir = emit_addr_redirect(b, rxc_arena_printf(&b->u->arena, "%s2redir", kind),
                                       read_value(b, xv), 1);
        } else {
            const char *ref_reg = alloc_reg(b);
            emit_inst(b, "refmake", rxc_arena_printf(&b->u->arena, "%s,%s", ref_reg, place_or_val_operand(b, xv)));
            redir = emit_addr_redirect(b, rxc_arena_printf(&b->u->arena, "redir2%s", kind),
                                       val_rvalue(rxc_arena_printf(&b->u->arena, "reference %s", xv.type), ref_reg), 1);
        }
        if (b->u->error) return;
        arg_regs[slot_idx] = redir.reg;
        arg_types[slot_idx] = redir.type;
    }

    for (i = 3u; i <= 5u; i++) {
        if (arg_regs[i] == NULL) {
            RxcVal nr = emit_addr_redirect(b, "noredir", val_invalid(), 0);
            if (b->u->error) return;
            arg_regs[i] = nr.reg;
            arg_types[i] = nr.type;
        }
    }

    /* Auto-expose :name, :name[], :name., ${name}, and ${name[]} anchors from literal command strings */
    (void)cmd_literal;
    for (cmd_tok_i = cmd_tok_start; cmd_tok_i < cmd_tok_end; cmd_tok_i++) {
        size_t clen, ci = 0;
        if (b->u->tokens[cmd_tok_i].kind != RXC_TK_STRING || !b->u->tokens[cmd_tok_i].raw) continue;
        cmd_literal = b->u->tokens[cmd_tok_i].raw;
        clen = strlen(cmd_literal);
        while (ci + 1u < clen) {
            int braced = (cmd_literal[ci] == '$' && cmd_literal[ci + 1u] == '{');
            int is_stem = 0;
            size_t first, end_name;
            if (braced) {
                ci += 2u;
            } else if (cmd_literal[ci] == ':') {
                if (ci > 0 && cmd_literal[ci - 1u] == ':') { ci++; continue; }
                if (ci + 1u < clen && cmd_literal[ci + 1u] == ':') { ci += 2u; continue; }
                ci += 1u;
            } else {
                ci++;
                continue;
            }
            first = ci;
            if (ci >= clen || !((cmd_literal[ci] >= 'a' && cmd_literal[ci] <= 'z') ||
                                (cmd_literal[ci] >= 'A' && cmd_literal[ci] <= 'Z') ||
                                cmd_literal[ci] == '_')) {
                continue;
            }
            while (ci < clen && (rxc_is_digit((unsigned char)cmd_literal[ci]) ||
                                 (cmd_literal[ci] >= 'a' && cmd_literal[ci] <= 'z') ||
                                 (cmd_literal[ci] >= 'A' && cmd_literal[ci] <= 'Z') ||
                                 cmd_literal[ci] == '_')) {
                ci++;
            }
            end_name = ci;
            if (ci + 1u < clen && cmd_literal[ci] == '[' && cmd_literal[ci + 1u] == ']') {
                is_stem = 1;
                ci += 2u;
            } else if (ci < clen && cmd_literal[ci] == '.' &&
                       (braced ? (ci + 1u < clen && cmd_literal[ci + 1u] == '}')
                               : (ci + 1u >= clen || cmd_literal[ci + 1u] == ' ' ||
                                  cmd_literal[ci + 1u] == '\'' || cmd_literal[ci + 1u] == '"'))) {
                is_stem = 1;
                ci += 1u;
            }
            if (braced) {
                if (ci >= clen || cmd_literal[ci] != '}') continue;
                ci++;
            }
            {
                char *aname = rxc_arena_lower_strndup(&b->u->arena, cmd_literal + first, end_name - first);
                RxcVal av = lookup_var(b, aname);
                if (av.valid && nanchors < 118u) {
                    size_t dup;
                    int seen_dup = 0;
                    for (dup = 0; dup < nanchors; dup++) {
                        if (anchors[dup].is_stem == is_stem && strcmp(anchors[dup].name, aname) == 0) {
                            seen_dup = 1;
                            break;
                        }
                    }
                    if (!seen_dup) {
                        if (is_stem) {
                            if (strcmp(av.type, ".string[]") != 0) {
                                body_fail(b, rxc_arena_printf(&b->u->arena,
                                          "ADDRESS: expected string[] binding for %s", aname), 0);
                                return;
                            }
                            has_stem_anchor = 1;
                        } else if (strcmp(av.type, ".string") != 0) {
                            body_fail(b, rxc_arena_printf(&b->u->arena,
                                      "ADDRESS: expected string binding for %s", aname), 0);
                            return;
                        }
                        anchors[nanchors].name = aname;
                        anchors[nanchors].place = av;
                        anchors[nanchors].is_stem = is_stem;
                        nanchors++;
                    }
                }
            }
        }
    }
    if (b->u->error) return;

    if (!has_stem_anchor) {
        size_t pid = rxc_unit_resolve(b->u, has_sandbox_clause ? "_rxsysb.._address_with_sandbox" : "_rxsysb.._address", "");
        size_t nargs = 5u;
        int wbase;
        if (pid == 0) {
            body_fail(b, "ADDRESS: missing runtime procedure", 0);
            return;
        }
        if (has_sandbox_clause) {
            nargs++;
            arg_regs[nargs] = sandbox_slot;
            arg_expose[nargs] = 1;
            arg_types[nargs] = "._rxsysb..addresssandbox";
        }
        for (i = 0; i < nanchors; i++) {
            RxcVal nl = eval_string_lit(b, rxc_arena_printf(&b->u->arena, "'%s'", anchors[i].name), ".string", 0);
            nargs++;
            arg_regs[nargs] = nl.reg;
            arg_expose[nargs] = 0;
            arg_types[nargs] = ".string";
            nargs++;
            arg_regs[nargs] = address_slot(b, anchors[i].place);
            arg_expose[nargs] = 1;
            arg_types[nargs] = ".string";
        }
        wbase = b->next_reg;
        b->next_reg += (int)(nargs + 1u);
        ret_reg = alloc_reg(b);
        emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "r%d,%u", wbase, (unsigned)nargs));
        for (i = 1u; i <= nargs; i++) {
            const char *cell = rxc_arena_printf(&b->u->arena, "r%d", wbase + (int)i);
            if (arg_expose[i]) {
                emit_inst(b, "link", rxc_arena_printf(&b->u->arena, "%s,%s", cell, arg_regs[i]));
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,256", cell));
            } else {
                emit_inst(b, transport_op(arg_types[i]), rxc_arena_printf(&b->u->arena, "%s,%s", cell, arg_regs[i]));
                emit_inst(b, "setflags", rxc_arena_printf(&b->u->arena, "%s,768", cell));
            }
        }
        emit_inst(b, "call", rxc_arena_printf(&b->u->arena, "%s,%s(),r%d", ret_reg, b->u->procs[pid].symbol, wbase));
        for (i = 1u; i <= nargs; i++) {
            if (arg_expose[i]) {
                emit_inst(b, "unlink", rxc_arena_printf(&b->u->arena, "r%d", wbase + (int)i));
            }
        }
    } else {
        /* Request-plan path supporting .string[] (:name[] / ${name[]}) bindings */
        size_t p_new_req = rxc_unit_resolve(b->u, "_rxsysb.._address_new_request", "");
        size_t p_stem_new = rxc_unit_resolve(b->u, "*", "._rxsysb..standardaddressstem");
        size_t p_stem_set = rxc_unit_resolve(b->u, "set", "._rxsysb..standardaddressstem");
        size_t p_bind_new = rxc_unit_resolve(b->u, "*", "._rxsysb..addressbinding");
        size_t p_set_sref = rxc_unit_resolve(b->u, "set_stem_ref", "._rxsysb..addressbinding");
        size_t p_add_plan = rxc_unit_resolve(b->u, "add_binding_plan", "._rxsysb..addressrequest");
        size_t p_dispatch = rxc_unit_resolve(b->u, "_rxsysb.._address_dispatch_request", "");
        size_t p_apply_var = rxc_unit_resolve(b->u, "_rxsysb.._address_apply_response_var", "");
        size_t p_apply_stem = rxc_unit_resolve(b->u, "_rxsysb.._address_apply_response_request_stem", "");
        size_t p_get_sval = rxc_unit_resolve(b->u, "get_binding_stem_value", "._rxsysb..addressrequest");
        size_t p_get_rc = rxc_unit_resolve(b->u, "get_rc", "._rxsysb..addressresponse");
        size_t p_link_sbx = has_sandbox_clause ? rxc_unit_resolve(b->u, "_rxsysb.._address_link_request_sandbox", "") : 0u;
        size_t p_apply_sbx = has_sandbox_clause ? rxc_unit_resolve(b->u, "_rxsysb.._address_apply_response_sandbox", "") : 0u;
        RxcVal req_v, resp_v, rc_v, empty_s, zero_s;
        const char *req_slot, *resp_slot;
        const char *c_regs[6], *c_types[6];
        int c_exp[6] = { 0, 0, 0, 0, 0, 0 };

        if (!p_new_req || !p_stem_new || !p_stem_set || !p_bind_new || !p_set_sref ||
            !p_add_plan || !p_dispatch || !p_apply_var || !p_apply_stem || !p_get_sval || !p_get_rc ||
            (has_sandbox_clause && (!p_link_sbx || !p_apply_sbx))) {
            body_fail(b, "ADDRESS: missing _rxsysb stem runtime procedures", 0);
            return;
        }
        for (i = 0; i < 5u; i++) {
            c_regs[i] = arg_regs[i + 1u];
            c_types[i] = arg_types[i + 1u];
        }
        req_v = emit_fixed_runtime_call(b, p_new_req, c_regs, c_types, c_exp, 5u);
        req_slot = alloc_reg(b);
        emit_inst(b, "copy", rxc_arena_printf(&b->u->arena, "%s,%s", req_slot, req_v.reg));
        if (has_sandbox_clause) {
            const char *lr[2] = { req_slot, sandbox_slot };
            const char *lt[2] = { "._rxsysb..addressrequest", "._rxsysb..addresssandbox" };
            int le[2] = { 1, 1 };
            (void)emit_fixed_runtime_call(b, p_link_sbx, lr, lt, le, 2u);
        }
        empty_s = eval_string_lit(b, "''", ".string", 0);
        zero_s = eval_string_lit(b, "'0'", ".string", 0);

        for (i = 0; i < nanchors; i++) {
            RxcVal nlit = eval_string_lit(b, rxc_arena_printf(&b->u->arena, "'%s'", anchors[i].name), ".string", 0);
            RxcVal bind_v;
            const char *bind_slot = alloc_reg(b);
            if (!anchors[i].is_stem) {
                RxcVal klit = eval_string_lit(b, "'var'", ".string", 0);
                RxcVal cur_val = read_value(b, anchors[i].place);
                const char *br[5], *bt[5] = { ".string", ".string", ".string", ".string", ".string" };
                int be[5] = { 0, 0, 0, 0, 0 };
                br[0] = klit.reg; br[1] = nlit.reg; br[2] = nlit.reg; br[3] = cur_val.reg; br[4] = empty_s.reg;
                bind_v = emit_fixed_runtime_call(b, p_bind_new, br, bt, be, 5u);
                emit_inst(b, "copy", rxc_arena_printf(&b->u->arena, "%s,%s", bind_slot, bind_v.reg));
            } else {
                RxcVal klit = eval_string_lit(b, "'stem'", ".string", 0);
                RxcVal stem_v = emit_fixed_runtime_call(b, p_stem_new, NULL, NULL, NULL, 0u);
                const char *stem_slot = alloc_reg(b);
                const char *arr_slot = address_slot(b, anchors[i].place);
                const char *cnt_reg = alloc_reg(b);
                const char *cnt_str = alloc_reg(b);
                const char *idx_reg = alloc_reg(b);
                const char *cond_reg = alloc_reg(b);
                int top_lbl = alloc_lbl(b), end_lbl = alloc_lbl(b);
                const char *sr[3], *st[3] = { "._rxsysb..standardaddressstem", ".string", ".string" };
                int se[3] = { 1, 0, 0 };
                const char *br[5], *bt[5] = { ".string", ".string", ".string", ".string", ".string" };
                int be[5] = { 0, 0, 0, 0, 0 };
                const char * stem_ref = alloc_reg(b);
                const char *rr[2], *rt[2] = { "._rxsysb..addressbinding", "reference ._rxsysb..addressstem" };
                int re[2] = { 1, 0 };

                emit_inst(b, "copy", rxc_arena_printf(&b->u->arena, "%s,%s", stem_slot, stem_v.reg));
                emit_inst(b, "getattrs", rxc_arena_printf(&b->u->arena, "%s,%s", cnt_reg, arr_slot));
                emit_inst(b, "itos", rxc_arena_printf(&b->u->arena, "%s,%s", cnt_str, cnt_reg));
                sr[0] = stem_slot; sr[1] = zero_s.reg; sr[2] = cnt_str;
                (void)emit_fixed_runtime_call(b, p_stem_set, sr, st, se, 3u);

                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,1", idx_reg));
                emit_mark(b, top_lbl);
                emit_inst(b, "ilte", rxc_arena_printf(&b->u->arena, "%s,%s,%s", cond_reg, idx_reg, cnt_reg));
                emit_inst(b, "brf", rxc_arena_printf(&b->u->arena, "lbl%d,%s", end_lbl, cond_reg));
                {
                    const char *kstr = alloc_reg(b);
                    const char *elink = alloc_reg(b);
                    const char *eval = alloc_reg(b);
                    emit_inst(b, "itos", rxc_arena_printf(&b->u->arena, "%s,%s", kstr, idx_reg));
                    emit_inst(b, "attrlink", rxc_arena_printf(&b->u->arena, "%s,%s,%s", elink, arr_slot, idx_reg));
                    emit_inst(b, "scopy", rxc_arena_printf(&b->u->arena, "%s,%s", eval, elink));
                    emit_inst(b, "unlink", elink);
                    sr[0] = stem_slot; sr[1] = kstr; sr[2] = eval;
                    (void)emit_fixed_runtime_call(b, p_stem_set, sr, st, se, 3u);
                }
                emit_inst(b, "iadd", rxc_arena_printf(&b->u->arena, "%s,%s,1", idx_reg, idx_reg));
                emit_jump(b, top_lbl);
                emit_mark(b, end_lbl);

                br[0] = klit.reg; br[1] = nlit.reg; br[2] = nlit.reg; br[3] = empty_s.reg; br[4] = empty_s.reg;
                bind_v = emit_fixed_runtime_call(b, p_bind_new, br, bt, be, 5u);
                emit_inst(b, "copy", rxc_arena_printf(&b->u->arena, "%s,%s", bind_slot, bind_v.reg));
                emit_inst(b, "refmake", rxc_arena_printf(&b->u->arena, "%s,%s", stem_ref, stem_slot));
                rr[0] = bind_slot; rr[1] = stem_ref;
                (void)emit_fixed_runtime_call(b, p_set_sref, rr, rt, re, 2u);
            }
            {
                const char *pr[2] = { req_slot, bind_slot };
                const char *pt[2] = { "._rxsysb..addressrequest", "._rxsysb..addressbinding" };
                int pe[2] = { 1, 0 };
                (void)emit_fixed_runtime_call(b, p_add_plan, pr, pt, pe, 2u);
            }
        }

        {
            const char *dr[1] = { req_slot };
            const char *dt[1] = { "._rxsysb..addressrequest" };
            int de[1] = { 0 };
            resp_v = emit_fixed_runtime_call(b, p_dispatch, dr, dt, de, 1u);
            resp_slot = alloc_reg(b);
            emit_inst(b, "copy", rxc_arena_printf(&b->u->arena, "%s,%s", resp_slot, resp_v.reg));
            if (has_sandbox_clause) {
                const char *sr[2] = { resp_slot, sandbox_slot };
                const char *st[2] = { "._rxsysb..addressresponse", "._rxsysb..addresssandbox" };
                int se[2] = { 0, 1 };
                (void)emit_fixed_runtime_call(b, p_apply_sbx, sr, st, se, 2u);
            }
        }

        for (i = 0; i < nanchors; i++) {
            RxcVal nlit = eval_string_lit(b, rxc_arena_printf(&b->u->arena, "'%s'", anchors[i].name), ".string", 0);
            if (!anchors[i].is_stem) {
                const char *vr[3] = { resp_slot, nlit.reg, address_slot(b, anchors[i].place) };
                const char *vt[3] = { "._rxsysb..addressresponse", ".string", ".string" };
                int ve[3] = { 0, 0, 1 };
                (void)emit_fixed_runtime_call(b, p_apply_var, vr, vt, ve, 3u);
            } else {
                const char *bidx_reg = alloc_reg(b);
                const char *ar[4], *at[4] = { "._rxsysb..addressresponse", "._rxsysb..addressrequest", ".int", ".string" };
                int ae[4] = { 0, 0, 0, 0 };
                const char *gr[3], *gt[3] = { "._rxsysb..addressrequest", ".int", ".string" };
                int ge[3] = { 1, 0, 0 };
                RxcVal cstr_v;
                const char *ncnt_reg = alloc_reg(b);
                const char *arr_slot = address_slot(b, anchors[i].place);
                const char *idx_reg = alloc_reg(b);
                const char *cond_reg = alloc_reg(b);
                int top_lbl = alloc_lbl(b), end_lbl = alloc_lbl(b);

                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,%u", bidx_reg, (unsigned)(i + 1u)));
                ar[0] = resp_slot; ar[1] = req_slot; ar[2] = bidx_reg; ar[3] = nlit.reg;
                (void)emit_fixed_runtime_call(b, p_apply_stem, ar, at, ae, 4u);

                gr[0] = req_slot; gr[1] = bidx_reg; gr[2] = zero_s.reg;
                cstr_v = emit_fixed_runtime_call(b, p_get_sval, gr, gt, ge, 3u);
                emit_inst(b, "stoi", rxc_arena_printf(&b->u->arena, "%s,%s", ncnt_reg, cstr_v.reg));
                emit_inst(b, "setattrs", rxc_arena_printf(&b->u->arena, "%s,%s", arr_slot, ncnt_reg));

                emit_inst(b, "load", rxc_arena_printf(&b->u->arena, "%s,1", idx_reg));
                emit_mark(b, top_lbl);
                emit_inst(b, "ilte", rxc_arena_printf(&b->u->arena, "%s,%s,%s", cond_reg, idx_reg, ncnt_reg));
                emit_inst(b, "brf", rxc_arena_printf(&b->u->arena, "lbl%d,%s", end_lbl, cond_reg));
                {
                    const char *kstr = alloc_reg(b);
                    const char *elink = alloc_reg(b);
                    RxcVal sval;
                    emit_inst(b, "itos", rxc_arena_printf(&b->u->arena, "%s,%s", kstr, idx_reg));
                    gr[0] = req_slot; gr[1] = bidx_reg; gr[2] = kstr;
                    sval = emit_fixed_runtime_call(b, p_get_sval, gr, gt, ge, 3u);
                    emit_inst(b, "attrlink", rxc_arena_printf(&b->u->arena, "%s,%s,%s", elink, arr_slot, idx_reg));
                    emit_inst(b, "scopy", rxc_arena_printf(&b->u->arena, "%s,%s", elink, sval.reg));
                    emit_inst(b, "unlink", elink);
                }
                emit_inst(b, "iadd", rxc_arena_printf(&b->u->arena, "%s,%s,1", idx_reg, idx_reg));
                emit_jump(b, top_lbl);
                emit_mark(b, end_lbl);
            }
        }

        {
            const char *rcr[1] = { resp_slot };
            const char *rct[1] = { "._rxsysb..addressresponse" };
            int rce[1] = { 1 };
            rc_v = emit_fixed_runtime_call(b, p_get_rc, rcr, rct, rce, 1u);
            ret_reg = rc_v.reg;
        }
    }

    rc_var = lookup_var(b, "rc");
    if (!rc_var.valid) rc_var = add_local_var(b, "rc", ".int", NULL);
    assign_place(b, rc_var, val_rvalue(".int", ret_reg));
}

static void parse_leading_numeric(RxcBody *b) {
    int seen[6] = { 0, 0, 0, 0, 0, 0 };
    size_t first_pos = b->pos;

    b->num_setting[1] = 18;
    b->num_setting[2] = 0;
    b->num_setting[3] = 1;
    b->num_setting[4] = 1;
    b->num_setting[5] = b->u->numeric_classic ? 2 : 1;

    while (take_tok(b, "numeric")) {
        while (!at_boundary(b)) {
            const char *name = cur_tok(b, 0);
            const char *item;
            int slot = 0;
            long long val = 0;
            if (strcmp(name, "digits") == 0) slot = 1;
            else if (strcmp(name, "fuzz") == 0) slot = 2;
            else if (strcmp(name, "form") == 0) slot = 3;
            else if (strcmp(name, "case") == 0) slot = 4;
            else if (strcmp(name, "standard") == 0) slot = 5;
            else { body_fail(b, rxc_arena_printf(&b->u->arena, "NUMERIC: unknown setting %s", name), 0); return; }

            if (seen[slot]) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "NUMERIC: duplicate setting %s", name), 0);
                return;
            }
            seen[slot] = 1;
            b->pos++;
            item = cur_tok(b, 0);
            if (strcmp(item, "inherited") == 0) {
                val = -1;
            } else if (slot <= 2) {
                size_t k, ilen = strlen(item);
                if (ilen == 0 || ilen > 18u) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "NUMERIC: expected whole number for %s", name), 0);
                    return;
                }
                for (k = 0; k < ilen; k++) {
                    if (!rxc_is_digit((unsigned char)item[k])) {
                        body_fail(b, rxc_arena_printf(&b->u->arena, "NUMERIC: expected whole number for %s", name), 0);
                        return;
                    }
                    val = val * 10 + (item[k] - '0');
                }
                if (slot == 1 && val == 0) {
                    body_fail(b, "NUMERIC: DIGITS must be positive", 0);
                    return;
                }
            } else if (slot == 3 && strcmp(item, "scientific") == 0) val = 1;
            else if (slot == 3 && strcmp(item, "engineering") == 0) val = 2;
            else if (slot == 4 && strcmp(item, "lower") == 0) val = 1;
            else if (slot == 4 && strcmp(item, "upper") == 0) val = 2;
            else if (slot == 5 && strcmp(item, "common") == 0) val = 1;
            else if (slot == 5 && strcmp(item, "classic") == 0) val = 2;
            else {
                body_fail(b, rxc_arena_printf(&b->u->arena, "NUMERIC: invalid value for %s", name), 0);
                return;
            }
            b->num_setting[slot] = val;
            b->pos++;
        }
        skip_seps(b);
    }

    if (b->num_setting[1] > 0 && b->num_setting[2] >= b->num_setting[1]) {
        body_fail(b, "NUMERIC: FUZZ must be smaller than DIGITS", first_pos);
    }
}

static void emit_mid_numeric(RxcBody *b, size_t at) {
    if (at_boundary(b)) {
        body_fail(b, "NUMERIC: missing setting", at);
        return;
    }
    while (!at_boundary(b) && !b->u->error) {
        const char *name = cur_tok(b, 0);
        const char *item;
        long long val = 0;
        b->pos++;
        item = cur_tok(b, 0);
        if (strcmp(item, "inherited") == 0) {
            body_fail(b, "NUMERIC: inherited is only valid in leading procedure declarations", at);
            return;
        }
        if (strcmp(name, "digits") == 0 || strcmp(name, "fuzz") == 0) {
            size_t k, ilen = strlen(item);
            if (ilen == 0 || ilen > 18u) {
                body_fail(b, rxc_arena_printf(&b->u->arena, "NUMERIC: expected whole number for %s", name), at);
                return;
            }
            for (k = 0; k < ilen; k++) {
                if (!rxc_is_digit((unsigned char)item[k])) {
                    body_fail(b, rxc_arena_printf(&b->u->arena, "NUMERIC: expected whole number for %s", name), at);
                    return;
                }
                val = val * 10 + (item[k] - '0');
            }
            if (strcmp(name, "digits") == 0 && val <= 0) {
                body_fail(b, "NUMERIC: DIGITS must be positive", at);
                return;
            }
            emit_inst(b, strcmp(name, "digits") == 0 ? "setnumdgts" : "setnumfuz",
                      rxc_arena_printf(&b->u->arena, "%lld", val));
            b->pos++;
        } else if (strcmp(name, "form") == 0) {
            if (strcmp(item, "scientific") == 0) val = 1;
            else if (strcmp(item, "engineering") == 0) val = 2;
            else { body_fail(b, "NUMERIC: invalid value for form", at); return; }
            emit_inst(b, "setnumfrm", rxc_arena_printf(&b->u->arena, "%lld", val));
            b->pos++;
        } else if (strcmp(name, "case") == 0) {
            if (strcmp(item, "lower") == 0) val = 1;
            else if (strcmp(item, "upper") == 0) val = 2;
            else { body_fail(b, "NUMERIC: invalid value for case", at); return; }
            emit_inst(b, "setnumcas", rxc_arena_printf(&b->u->arena, "%lld", val));
            b->pos++;
        } else if (strcmp(name, "standard") == 0) {
            if (strcmp(item, "common") == 0) val = 1;
            else if (strcmp(item, "classic") == 0) val = 2;
            else { body_fail(b, "NUMERIC: invalid value for standard", at); return; }
            emit_inst(b, "setnumstd", rxc_arena_printf(&b->u->arena, "%lld", val));
            b->pos++;
        } else {
            body_fail(b, rxc_arena_printf(&b->u->arena, "NUMERIC: unknown setting %s", name), at);
            return;
        }
    }
}

static void emit_clear_stmt(RxcBody *b, size_t stmt_tok) {
    size_t ttok;
    const char *tname;
    RxcVal dest;
    size_t tlen, before;
    const char *arr_reg;

    if (at_boundary(b) || cur_kind(b, 0) != RXC_TK_ID) {
        body_fail(b, "SYNTAX: expected array variable name", stmt_tok);
        return;
    }
    ttok = b->pos;
    tname = cur_tok(b, 0);
    b->pos++;

    if (rxc_unit_shared_constant(b->u, tname) > 0 || rxc_map_get(&b->named_const, tname) != 0) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: cannot clear constant %s", tname), ttok);
        return;
    }
    dest = lookup_var(b, tname);
    if (!dest.valid) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: #UNKNOWN_TYPE: unknown variable %s", tname), stmt_tok);
        return;
    }

    before = b->nborrows;
    while (!b->u->error && b->pos < b->stop && cur_tok(b, 0)[0] == '.' &&
           b->u->tokens[b->pos].first == b->u->tokens[b->pos - 1u].last) {
        size_t dtlen = strlen(dest.type);
        const RxcAttr *attr = NULL;
        if (dtlen < 2u || strcmp(dest.type + dtlen - 2u, "[]") != 0) {
            if (cur_kind(b, 0) == RXC_TK_TYPE && cur_tok(b, 0)[1] != '\0') {
                attr = rxc_unit_find_attr(b->u, dest.type, cur_tok(b, 0) + 1u);
            }
        }
        if (!attr) {
            retire_borrows(b, before);
            body_fail(b, "TYPE: #INVALID_LHS_ARRAY: subscripted target not permitted in array mutation", b->pos);
            return;
        }
        {
            const char *obj_reg = place_or_val_operand(b, dest);
            const char *kstr = (attr->slot > 0)
                ? rxc_arena_printf(&b->u->arena, "%d", attr->slot)
                : "";
            if (b->u->error) return;
            dest = val_indirect_place(attr->type, obj_reg, kstr,
                                      attr->view_kind != RXC_VIEW_NONE ? attr : NULL);
            b->pos++;
        }
    }
    if (strcmp(cur_tok(b, 0), "[") == 0) {
        retire_borrows(b, before);
        body_fail(b, "TYPE: #INVALID_LHS_ARRAY: subscripted target not permitted in array mutation", b->pos);
        return;
    }
    if (!at_boundary(b)) {
        retire_borrows(b, before);
        body_fail(b, rxc_arena_printf(&b->u->arena, "SYNTAX: unexpected token %s", cur_tok(b, 0)), b->pos);
        return;
    }
    if (!dest.is_place || dest.is_prop || dest.type[0] == '\0' || strcmp(dest.type, ".unknown") == 0) {
        retire_borrows(b, before);
        body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: #NOT_AN_ARRAY: %s is not an array", tname), ttok);
        return;
    }
    tlen = strlen(dest.type);
    if (tlen <= 2u || strcmp(dest.type + tlen - 2u, "[]") != 0) {
        retire_borrows(b, before);
        body_fail(b, rxc_arena_printf(&b->u->arena, "TYPE: #NOT_AN_ARRAY: %s is not an array", tname), ttok);
        return;
    }
    if ((tlen > 4u && strcmp(dest.type + tlen - 4u, "[][]") == 0) ||
        (dest.place_id > 0 && (b->locals[dest.place_id].origin != 1 || b->locals[dest.place_id].upper != 0))) {
        retire_borrows(b, before);
        body_fail(b, "TYPE: #ARRAY_DIMS_MISMATCH: mutating array statement requires a 1-based dynamic 1-D array", stmt_tok);
        return;
    }

    arr_reg = place_or_val_operand(b, dest);
    if (!b->u->error) {
        emit_inst(b, "setattrs", rxc_arena_printf(&b->u->arena, "%s,0", arr_reg));
    }
    retire_borrows(b, before);
}

typedef struct RxcParseItem {
    int kind;
    int is_drop;
    int64_t numval;
    const unsigned char *lit_bytes;
    size_t lit_blen;
    size_t lit_clen;
} RxcParseItem;

typedef struct RxcParseTarget {
    size_t first_tok;
    size_t last_tok;
    const char *simple_name;
} RxcParseTarget;

static int parse_plan_nonneg_i64(const char *text, int64_t *out_val) {
    size_t len, i, dlen;
    const char *digits;
    uint64_t acc = 0;
    *out_val = 0;
    if (!text || !*text) return 0;
    len = strlen(text);
    for (i = 0; i < len; i++) {
        if (!rxc_is_digit((unsigned char)text[i])) return 0;
    }
    digits = text;
    while (*digits == '0' && digits[1] != '\0') digits++;
    dlen = strlen(digits);
    if (dlen > 19u || (dlen == 19u && strcmp(digits, "9223372036854775807") > 0)) return 0;
    for (i = 0; i < dlen; i++) {
        acc = acc * 10ULL + (uint64_t)(digits[i] - '0');
    }
    *out_val = (int64_t)acc;
    return 1;
}

static int decode_parse_delimiter(RxcBody *b, size_t tok_idx, const char *spelling,
                                  const unsigned char **out_bytes, size_t *out_blen, size_t *out_clen) {
    size_t slen = strlen(spelling);
    char quote = spelling[0];
    char sfx = (char)rxc_ascii_lower((unsigned char)spelling[slen - 1u]);
    size_t body_end = (sfx != quote) ? (slen - 1u) : slen;
    RxcBuf unesc;
    size_t i, clen = 0;
    unsigned char *copy;

    rxc_buf_init(&unesc);
    for (i = 1u; i + 1u < body_end; i++) {
        if (spelling[i] == quote && i + 2u < body_end && spelling[i + 1u] == quote) {
            rxc_buf_append_ch(&unesc, quote);
            i++;
        } else {
            rxc_buf_append_ch(&unesc, spelling[i]);
        }
    }

    if (sfx == 'x' || sfx == 'b') {
        RxcBuf compact, decoded;
        rxc_buf_init(&compact);
        for (i = 0; i < unesc.len; i++) {
            char c = unesc.data[i];
            if (c != ' ' && c != '\t') rxc_buf_append_ch(&compact, c);
        }
        rxc_buf_init(&decoded);
        if (sfx == 'b') {
            if ((compact.len % 8u) != 0) {
                rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&decoded);
                return body_fail(b, "PARSE: #INVALID_ARGUMENTS: invalid binary string delimiter", tok_idx);
            }
            for (i = 0; i < compact.len; i += 8u) {
                unsigned val = 0, k;
                for (k = 0; k < 8u; k++) {
                    char bit = compact.data[i + k];
                    if (bit != '0' && bit != '1') {
                        rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&decoded);
                        return body_fail(b, "PARSE: #INVALID_ARGUMENTS: invalid binary string delimiter", tok_idx);
                    }
                    val = (val << 1) | (unsigned)(bit - '0');
                }
                rxc_buf_append_ch(&decoded, (char)val);
            }
        } else {
            if ((compact.len % 2u) != 0) {
                rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&decoded);
                return body_fail(b, "PARSE: #INVALID_ARGUMENTS: invalid hexadecimal string delimiter", tok_idx);
            }
            for (i = 0; i < compact.len; i += 2u) {
                int hi = hex_val((unsigned char)compact.data[i]);
                int lo = hex_val((unsigned char)compact.data[i + 1u]);
                if (hi < 0 || lo < 0) {
                    rxc_buf_free(&unesc); rxc_buf_free(&compact); rxc_buf_free(&decoded);
                    return body_fail(b, "PARSE: #INVALID_ARGUMENTS: invalid hexadecimal string delimiter", tok_idx);
                }
                rxc_buf_append_ch(&decoded, (char)((hi << 4) | lo));
            }
        }
        rxc_buf_free(&compact);
        rxc_buf_free(&unesc);
        unesc = decoded;
        if (!rxc_utf8_valid((const unsigned char *)(unesc.data ? unesc.data : ""), unesc.len, NULL)) {
            rxc_buf_free(&unesc);
            return body_fail(b, "PARSE: #INVALID_ARGUMENTS: invalid UTF-8 string delimiter", tok_idx);
        }
    }

    copy = (unsigned char *)rxc_arena_alloc(&b->u->arena, unesc.len + 1u);
    if (unesc.len > 0) memcpy(copy, unesc.data, unesc.len);
    copy[unesc.len] = '\0';
    for (i = 0; i < unesc.len; i++) {
        if ((copy[i] & 0xC0u) != 0x80u) clen++;
    }
    *out_bytes = copy;
    *out_blen = unesc.len;
    *out_clen = clen;
    rxc_buf_free(&unesc);
    return 1;
}

static void buf_append_u16_le(RxcBuf *b, uint16_t v) {
    unsigned char raw[2];
    raw[0] = (unsigned char)(v & 0xFFu);
    raw[1] = (unsigned char)((v >> 8) & 0xFFu);
    rxc_buf_append_mem(b, raw, 2u);
}

static void buf_append_u32_le(RxcBuf *b, uint32_t v) {
    unsigned char raw[4];
    raw[0] = (unsigned char)(v & 0xFFu);
    raw[1] = (unsigned char)((v >> 8) & 0xFFu);
    raw[2] = (unsigned char)((v >> 16) & 0xFFu);
    raw[3] = (unsigned char)((v >> 24) & 0xFFu);
    rxc_buf_append_mem(b, raw, 4u);
}

static void buf_append_i64_le(RxcBuf *b, int64_t v) {
    uint64_t u = (uint64_t)v;
    unsigned char raw[8];
    size_t i;
    for (i = 0; i < 8u; i++) {
        raw[i] = (unsigned char)((u >> (i * 8u)) & 0xFFu);
    }
    rxc_buf_append_mem(b, raw, 8u);
}

static void add_parse_item(RxcParseItem **items, size_t *nitems, size_t *cap,
                           int kind, int is_drop, int64_t numval,
                           const unsigned char *lbytes, size_t lblen, size_t lclen) {
    size_t idx;
    if (*nitems + 2u > *cap) {
        size_t ncap = *cap ? (*cap * 2u) : 32u;
        RxcParseItem *ni = (RxcParseItem *)realloc(*items, ncap * sizeof(RxcParseItem));
        if (!ni) RX_PANIC_OOM("add_parse_item", ncap, "parse items");
        *items = ni;
        *cap = ncap;
    }
    idx = ++(*nitems);
    (*items)[idx].kind = kind;
    (*items)[idx].is_drop = is_drop;
    (*items)[idx].numval = numval;
    (*items)[idx].lit_bytes = lbytes;
    (*items)[idx].lit_blen = lblen;
    (*items)[idx].lit_clen = lclen;
}

static void add_parse_target(RxcParseTarget **targets, size_t *ntargets, size_t *cap,
                             size_t ftok, size_t ltok, const char *sname) {
    size_t idx;
    if (*ntargets + 2u > *cap) {
        size_t ncap = *cap ? (*cap * 2u) : 16u;
        RxcParseTarget *nt = (RxcParseTarget *)realloc(*targets, ncap * sizeof(RxcParseTarget));
        if (!nt) RX_PANIC_OOM("add_parse_target", ncap, "parse targets");
        *targets = nt;
        *cap = ncap;
    }
    idx = ++(*ntargets);
    (*targets)[idx].first_tok = ftok;
    (*targets)[idx].last_tok = ltok;
    (*targets)[idx].simple_name = sname;
}

static void emit_parse_stmt(RxcBody *b, size_t at) {
    RxcUnit *u = b->u;
    size_t cl_end = u->tokens[at].end_clause;
    size_t tend, ix, tpl_ix = 0, i;
    int depth = 0, case_mode = 0, src_kind = 0, prevkind = 0;
    const char *rSrc = "";
    const char *rVec;
    RxcParseItem *items = NULL;
    size_t nitems = 0, cap_items = 0;
    RxcParseTarget *targets = NULL;
    size_t ntargets = 0, cap_targets = 0;
    RxcBuf plan, qplan;

    if (b->stop < cl_end) cl_end = b->stop;
    tend = at + 1u;
    while (tend < cl_end) {
        const char *tt = u->tokens[tend].text;
        if (strcmp(tt, "(") == 0 || strcmp(tt, "[") == 0) depth++;
        else if ((strcmp(tt, ")") == 0 || strcmp(tt, "]") == 0) && depth > 0) depth--;
        else if (depth == 0 && (strcmp(tt, ";") == 0 || strcmp(tt, "else") == 0)) break;
        tend++;
    }
    b->pos = tend;

    ix = at + 1u;
    if (ix >= tend) {
        body_fail(b, "PARSE: #MISSING_ARGUMENTS: PARSE requires arguments", at);
        return;
    }

    while (ix < tend && u->tokens[ix].kind == RXC_TK_ID) {
        const char *kw = u->tokens[ix].text;
        if (strcmp(kw, "upper") == 0 || strcmp(kw, "lower") == 0) {
            if (case_mode != 0) {
                body_fail(b, "PARSE: duplicate case modifier", ix);
                return;
            }
            case_mode = (strcmp(kw, "upper") == 0) ? 1 : 2;
            ix++;
            continue;
        }
        if (strcmp(kw, "arg") == 0 || strcmp(kw, "pull") == 0 ||
            strcmp(kw, "source") == 0 || strcmp(kw, "version") == 0 ||
            strcmp(kw, "linein") == 0 || strcmp(kw, "numeric") == 0 ||
            strcmp(kw, "external") == 0 || strcmp(kw, "caseless") == 0 ||
            strcmp(kw, "trim") == 0 || strcmp(kw, "into") == 0 ||
            strcmp(kw, "log") == 0 || strcmp(kw, "trace") == 0) {
            body_fail(b, rxc_arena_printf(&u->arena, "PROFILE: PARSE %s is outside Level B", kw), ix);
            return;
        }
        if (strcmp(kw, "var") == 0) { src_kind = 1; ix++; break; }
        if (strcmp(kw, "value") == 0) { src_kind = 2; ix++; break; }
        break;
    }

    if (src_kind == 0) {
        if (ix >= tend) {
            body_fail(b, "PARSE: #MISSING_ARGUMENTS: PARSE requires VAR or VALUE", at);
        } else {
            body_fail(b, "PROFILE: shorthand PARSE without VAR or VALUE is outside Level B", ix);
        }
        return;
    }

    if (src_kind == 1) {
        const char *sym_name;
        size_t sym_tok = ix;
        RxcVal sv, cv;
        if (ix >= tend || u->tokens[ix].kind != RXC_TK_ID) {
            body_fail(b, "PARSE: #INVALID_ARGUMENTS: PARSE VAR requires a variable name", ix < tend ? ix : at);
            return;
        }
        sym_name = u->tokens[ix].text;
        tpl_ix = ix + 1u;
        if (tpl_ix < tend && (strcmp(u->tokens[tpl_ix].text, "[") == 0 ||
            (u->tokens[tpl_ix].text[0] == '.' && strcmp(u->tokens[tpl_ix].text, ".") != 0 &&
             u->tokens[tpl_ix].first == u->tokens[ix].last) ||
            (strcmp(u->tokens[tpl_ix].text, "(") == 0 && u->tokens[tpl_ix].first == u->tokens[ix].last))) {
            body_fail(b, "PARSE: #INVALID_ARGUMENTS: PARSE VAR requires a plain symbol; use PARSE VALUE ... WITH", tpl_ix);
            return;
        }
        sv = lookup_var(b, sym_name);
        if (!sv.valid) {
            int slit = rxc_unit_shared_constant(u, sym_name);
            if (slit > 0) {
                sv = eval_shared_const(b, (size_t)slit, 0);
            } else {
                body_fail(b, rxc_arena_printf(&u->arena, "NAME: unknown variable %s", sym_name), sym_tok);
                return;
            }
        }
        if (u->error || !sv.valid) return;
        if (strcmp(sv.type, ".binary") == 0) {
            body_fail(b, "TYPE: cannot implicitly convert .binary in PARSE VAR", sym_tok);
            return;
        }
        cv = convert_val(b, sv, ".string", 0);
        if (u->error || !cv.valid) return;
        /* Always snapshot into a dedicated fresh register so self-aliasing templates remain safe */
        {
            const char *snap = alloc_reg(b);
            emit_inst(b, "scopy", rxc_arena_printf(&u->arena, "%s,%s", snap, cv.reg));
            rSrc = snap;
        }
    } else {
        size_t with_ix = 0, k;
        RxcVal ev, cv;
        depth = 0;
        for (k = ix; k < tend; k++) {
            const char *tt = u->tokens[k].text;
            if (strcmp(tt, "(") == 0 || strcmp(tt, "[") == 0) depth++;
            else if ((strcmp(tt, ")") == 0 || strcmp(tt, "]") == 0) && depth > 0) depth--;
            else if (depth == 0 && u->tokens[k].kind == RXC_TK_ID && strcmp(tt, "with") == 0) {
                with_ix = k;
                break;
            }
        }
        if (with_ix == 0) {
            body_fail(b, "PARSE: #MISSING_ARGUMENTS: PARSE VALUE requires WITH", at);
            return;
        }
        if (with_ix == ix) {
            body_fail(b, "PARSE: #MISSING_ARGUMENTS: PARSE requires a source expression before WITH", with_ix);
            return;
        }
        tpl_ix = with_ix + 1u;
        ev = eval_span_expr(b, ix, with_ix, ".string");
        if (u->error || !ev.valid) return;
        if (strcmp(ev.type, ".binary") == 0) {
            body_fail(b, "TYPE: cannot implicitly convert .binary in PARSE VALUE", ix);
            return;
        }
        cv = convert_val(b, ev, ".string", 0);
        if (u->error || !cv.valid) return;
        {
            const char *snap = alloc_reg(b);
            emit_inst(b, "scopy", rxc_arena_printf(&u->arena, "%s,%s", snap, cv.reg));
            rSrc = snap;
        }
    }

    if (tpl_ix < tend && u->tokens[tend - 1u].kind == RXC_TK_ID &&
        strcmp(u->tokens[tend - 1u].text, "trim") == 0) {
        body_fail(b, "PROFILE: PARSE TRIM is outside Level B", tend - 1u);
        return;
    }
    if (tpl_ix + 1u < tend && u->tokens[tend - 1u].kind == RXC_TK_ID &&
        u->tokens[tend - 2u].kind == RXC_TK_ID &&
        strcmp(u->tokens[tend - 2u].text, "into") == 0) {
        body_fail(b, "PROFILE: PARSE INTO is outside Level B", tend - 2u);
        return;
    }
    if (tpl_ix >= tend) {
        body_fail(b, "PARSE: #MISSING_ARGUMENTS: PARSE requires template arguments", at);
        return;
    }

    if (case_mode == 1) {
        emit_inst(b, "strupper", rxc_arena_printf(&u->arena, "%s,%s", rSrc, rSrc));
    } else if (case_mode == 2) {
        emit_inst(b, "strlower", rxc_arena_printf(&u->arena, "%s,%s", rSrc, rSrc));
    }

    i = tpl_ix;
    while (i < tend) {
        RxcTokKind tk = u->tokens[i].kind;
        const char *tt = u->tokens[i].text;
        int64_t numval = 0;

        if (strcmp(tt, "(") == 0) {
            body_fail(b, "PROFILE: dynamic PARSE template pattern is outside Level B", i);
            goto cleanup;
        }
        if (tk == RXC_TK_NUMBER) {
            if (!parse_plan_nonneg_i64(tt, &numval)) {
                body_fail(b, rxc_arena_printf(&u->arena, "PARSE: #INVALID_ARGUMENTS: invalid numeric column position %s", u->tokens[i].raw), i);
                goto cleanup;
            }
            add_parse_item(&items, &nitems, &cap_items, 3, 0, numval, NULL, 0, 0);
            prevkind = 3;
            i++;
            continue;
        }
        if (strcmp(tt, "+") == 0 || strcmp(tt, "-") == 0 || strcmp(tt, "=") == 0) {
            int movkind = (tt[0] == '=') ? 3 : (tt[0] == '+') ? 4 : 5;
            if (i + 1u >= tend) {
                body_fail(b, rxc_arena_printf(&u->arena, "PARSE: #INVALID_ARGUMENTS: missing operand after %s in PARSE template", tt), i);
                goto cleanup;
            }
            if (strcmp(u->tokens[i + 1u].text, "(") == 0) {
                body_fail(b, "PROFILE: dynamic PARSE template position is outside Level B", i);
                goto cleanup;
            }
            if (u->tokens[i + 1u].kind == RXC_TK_NUMBER) {
                if (!parse_plan_nonneg_i64(u->tokens[i + 1u].text, &numval)) {
                    body_fail(b, rxc_arena_printf(&u->arena, "PARSE: #INVALID_ARGUMENTS: invalid numeric movement %s", u->tokens[i + 1u].raw), i + 1u);
                    goto cleanup;
                }
                add_parse_item(&items, &nitems, &cap_items, movkind, 0, numval, NULL, 0, 0);
                prevkind = movkind;
                i += 2u;
                continue;
            }
            body_fail(b, rxc_arena_printf(&u->arena, "PARSE: #INVALID_ARGUMENTS: invalid operator usage in PARSE template: %s", tt), i);
            goto cleanup;
        }
        if (tk == RXC_TK_STRING) {
            const unsigned char *lbytes = NULL;
            size_t lblen = 0, lclen = 0;
            if (!decode_parse_delimiter(b, i, u->tokens[i].raw, &lbytes, &lblen, &lclen)) {
                goto cleanup;
            }
            add_parse_item(&items, &nitems, &cap_items, 2, 0, 0, lbytes, lblen, lclen);
            prevkind = 2;
            i++;
            continue;
        }
        if (tk == RXC_TK_ID) {
            size_t tstart = i, tend_tok = i, ntok = i + 1u;
            const char *tname = tt;
            while (ntok < tend) {
                const char *nt = u->tokens[ntok].text;
                if (strcmp(nt, "[") == 0 && u->tokens[ntok].paired > ntok && u->tokens[ntok].paired < tend) {
                    tend_tok = u->tokens[ntok].paired;
                    tname = "";
                    ntok = tend_tok + 1u;
                } else if (nt[0] == '.' && strcmp(nt, ".") != 0 &&
                           u->tokens[ntok].first == u->tokens[ntok - 1u].last) {
                    tend_tok = ntok;
                    tname = "";
                    ntok++;
                } else {
                    break;
                }
            }
            if (nitems == 0) {
                add_parse_item(&items, &nitems, &cap_items, 3, 0, 1, NULL, 0, 0);
                prevkind = 3;
            } else if (prevkind == 1) {
                add_parse_item(&items, &nitems, &cap_items, 6, 0, 0, NULL, 0, 0);
                prevkind = 6;
            }
            add_parse_item(&items, &nitems, &cap_items, 1, 0, 0, NULL, 0, 0);
            add_parse_target(&targets, &ntargets, &cap_targets, tstart, tend_tok, tname);
            prevkind = 1;
            i = tend_tok + 1u;
            continue;
        }
        if (strcmp(tt, ".") == 0) {
            if (nitems == 0) {
                add_parse_item(&items, &nitems, &cap_items, 3, 0, 1, NULL, 0, 0);
                prevkind = 3;
            } else if (prevkind == 1) {
                add_parse_item(&items, &nitems, &cap_items, 6, 0, 0, NULL, 0, 0);
                prevkind = 6;
            }
            add_parse_item(&items, &nitems, &cap_items, 1, 1, 0, NULL, 0, 0);
            prevkind = 1;
            i++;
            continue;
        }
        body_fail(b, rxc_arena_printf(&u->arena, "PARSE: #INVALID_ARGUMENTS: unsupported token in PARSE template: %s", u->tokens[i].raw), i);
        goto cleanup;
    }

    if (nitems < 1u || nitems > 65535u || ntargets > 65535u) {
        body_fail(b, "PARSE: #INVALID_ARGUMENTS: PARSE template item count out of range", at);
        goto cleanup;
    }

    /* Assemble 0x5001 little-endian binary descriptor (v1 static PARSEPLAN) */
    rxc_buf_init(&plan);
    rxc_buf_append_ch(&plan, (char)0x50);
    rxc_buf_append_ch(&plan, (char)0x01);
    buf_append_u16_le(&plan, 8u);
    buf_append_u16_le(&plan, (uint16_t)nitems);
    buf_append_u16_le(&plan, (uint16_t)ntargets);

    for (i = 1u; i <= nitems; i++) {
        int ikind = items[i].kind;
        if (ikind == 1) {
            rxc_buf_append_ch(&plan, (char)1);
            rxc_buf_append_ch(&plan, (char)(items[i].is_drop ? 0 : 1));
        } else if (ikind == 2) {
            rxc_buf_append_ch(&plan, (char)2);
            rxc_buf_append_ch(&plan, (char)0);
            buf_append_u32_le(&plan, (uint32_t)items[i].lit_blen);
            buf_append_u32_le(&plan, (uint32_t)items[i].lit_clen);
            if (items[i].lit_blen > 0) {
                rxc_buf_append_mem(&plan, items[i].lit_bytes, items[i].lit_blen);
            }
        } else if (ikind == 3 || ikind == 4 || ikind == 5) {
            unsigned char flags = 0;
            if (ikind == 3 && i >= 3u && i < nitems &&
                items[i - 2u].kind == 3 && items[i - 1u].kind == 2 &&
                items[i + 1u].kind == 1 && items[i - 2u].numval == items[i].numval) {
                flags = 1u;
            }
            rxc_buf_append_ch(&plan, (char)ikind);
            rxc_buf_append_ch(&plan, (char)flags);
            buf_append_i64_le(&plan, items[i].numval);
        } else {
            rxc_buf_append_ch(&plan, (char)6);
            rxc_buf_append_ch(&plan, (char)0);
        }
    }

    rVec = alloc_reg(b);
    emit_inst(b, "null", rVec);
    rxc_buf_init(&qplan);
    rxc_append_rxas_quoted(&qplan, (const unsigned char *)plan.data, plan.len);
    emit_inst(b, "parseplan", rxc_arena_printf(&u->arena, "%s,%s,%s", rVec, rSrc, qplan.data));
    rxc_buf_free(&qplan);
    rxc_buf_free(&plan);

    for (i = 1u; i <= ntargets && !u->error; i++) {
        const char *rSlice = alloc_reg(b);
        size_t tf = targets[i].first_tok;
        size_t tl = targets[i].last_tok;
        const char *tname = targets[i].simple_name;
        emit_inst(b, "attrgets", rxc_arena_printf(&u->arena, "%s,%u,%s", rSlice, (unsigned)i, rVec));
        if (tf == tl && tname[0] != '\0') {
            RxcVal dest;
            if (rxc_unit_shared_constant(u, tname) > 0 || rxc_map_get(&b->named_const, tname) != 0) {
                body_fail(b, rxc_arena_printf(&u->arena, "TYPE: cannot assign to constant %s", tname), tf);
                goto cleanup;
            }
            dest = lookup_var(b, tname);
            if (!dest.valid) {
                if (rxc_map_get(&b->taken_map, tname) != 0) {
                    body_fail(b, rxc_arena_printf(&u->arena, "TYPE: cannot assign to taken constant %s", tname), tf);
                    goto cleanup;
                }
                maybe_warn_disjoint_boot(b, tname, tf);
                dest = add_local_var_ex(b, tname, ".string", NULL, tf, 0);
            } else if (dest.type[0] == '\0') {
                rxc_unit_register_global(u, tname, ".string", "", "");
                dest.type = ".string";
            }
            if (strcmp(dest.type, ".binary") == 0) {
                body_fail(b, rxc_arena_printf(&u->arena, "TYPE: cannot convert .string to %s in PARSE", dest.type), tf);
                goto cleanup;
            }
            assign_place(b, dest, val_rvalue(".string", rSlice));
        } else {
            size_t saved_pos = b->pos, saved_stop = b->stop;
            int saved_do = b->in_do_header;
            RxcVal dest;
            b->pos = tf;
            b->stop = tl + 1u;
            b->in_do_header = 0;
            dest = lookup_var(b, u->tokens[tf].text);
            if (!dest.valid) {
                b->pos = saved_pos; b->stop = saved_stop; b->in_do_header = saved_do;
                body_fail(b, rxc_arena_printf(&u->arena, "NAME: unknown variable %s", u->tokens[tf].text), tf);
                goto cleanup;
            }
            b->pos++;
            while (!u->error && b->pos < b->stop && dest.valid) {
                if (cur_tok(b, 0)[0] == '.' &&
                    u->tokens[b->pos].first == u->tokens[b->pos - 1u].last &&
                    cur_kind(b, 0) == RXC_TK_TYPE && cur_tok(b, 0)[1] != '\0') {
                    size_t dtlen = strlen(dest.type);
                    if (dtlen < 2u || strcmp(dest.type + dtlen - 2u, "[]") != 0) {
                        const RxcAttr *attr = rxc_unit_find_attr(u, dest.type, cur_tok(b, 0) + 1u);
                        if (attr) {
                            const char *obj_reg = place_or_val_operand(b, dest);
                            const char *kstr = (attr->slot > 0)
                                ? rxc_arena_printf(&u->arena, "%d", attr->slot)
                                : "";
                            dest = val_indirect_place(attr->type, obj_reg, kstr,
                                                      attr->view_kind != RXC_VIEW_NONE ? attr : NULL);
                            b->pos++;
                            continue;
                        }
                    }
                }
                {
                    size_t before_pf = b->pos;
                    dest = eval_postfix(b, dest);
                    if (b->pos == before_pf) break;
                }
            }
            b->in_do_header = saved_do;
            if (!u->error && (b->pos != tl + 1u || !dest.valid || !dest.is_place)) {
                b->pos = saved_pos; b->stop = saved_stop;
                body_fail(b, "PARSE: #INVALID_ARGUMENTS: invalid PARSE target", tf);
                goto cleanup;
            }
            b->pos = saved_pos;
            b->stop = saved_stop;
            if (u->error) goto cleanup;
            if (strcmp(dest.type, ".binary") == 0) {
                body_fail(b, rxc_arena_printf(&u->arena, "TYPE: cannot convert .string to %s in PARSE", dest.type), tf);
                goto cleanup;
            }
            assign_place(b, dest, val_rvalue(".string", rSlice));
        }
    }

cleanup:
    b->pos = tend;
    free(items);
    free(targets);
}

static void emit_return_stmt(RxcBody *b) {
    RxcVal v = val_void();
    if (b->role == RXC_ROLE_FACTORY) {
        if (at_boundary(b)) {
            v = read_value(b, b->receiver);
        } else {
            v = convert_val(b, eval_expr(b, 1, b->result_type), b->result_type, 0);
        }
    } else if (strcmp(b->result_type, ".void") == 0) {
        if (!at_boundary(b)) {
            body_fail(b, "RETURN: void routine cannot return a value", 0);
            return;
        }
    } else if (at_boundary(b)) {
        if (b->proc_id == b->u->script_proc) {
            v = eval_number_lit(b, "0", ".int");
        } else {
            body_fail(b, rxc_arena_printf(&b->u->arena, "RETURN: value required for %s", b->result_type), 0);
            return;
        }
    } else {
        v = convert_val(b, eval_expr(b, 1, b->result_type), b->result_type, 0);
    }
    if (b->u->error) return;
    retire_borrows(b, 0);
    emit_cleanup(b, 0, 0);
    expire_scopes_until(b, 1);
    if (strcmp(b->result_type, ".void") == 0 && b->role != RXC_ROLE_FACTORY) {
        emit_inst(b, "ret", "");
    } else {
        emit_inst(b, "ret", v.reg);
    }
    b->live = 0;
}

static void emit_command_call(RxcBody *b, const char *name) {
    if (name[0] == '.' && strstr(name + 1, "..") != NULL &&
        !rxc_unit_known_type(b->u, rxc_unit_actualtype(b->u, name, "")) &&
        rxc_unit_lookup_proc(b->u, name + 1, "") != 0) {
        name = name + 1;
    }
    if (strcmp(cur_tok(b, 0), "(") == 0) {
        size_t closep = b->u->tokens[b->pos].paired;
        int has_post = (closep > b->pos && closep + 1u < b->stop &&
                        (strcmp(b->u->tokens[closep + 1u].text, "[") == 0 ||
                         (b->u->tokens[closep + 1u].text[0] == '.' &&
                          b->u->tokens[closep + 1u].first == b->u->tokens[closep].last)));
        RxcVal x = emit_invoke_ex(b, name, "", val_invalid(), 0, 1, !has_post);
        if (!b->u->error && x.valid && strcmp(x.type, ".void") != 0 && has_post) {
            (void)eval_postfix(b, x);
        }
        return;
    }
    if (strcmp(cur_tok(b, 0), "[") == 0 || cur_tok(b, 0)[0] == '.') {
        RxcVal x = lookup_var(b, name);
        const char *mname;
        if (!x.valid) {
            body_fail(b, rxc_arena_printf(&b->u->arena, "CALL: unknown receiver %s", name), 0);
            return;
        }
        while (strcmp(cur_tok(b, 0), "[") == 0) {
            RxcVal idx;
            b->pos++;
            idx = eval_expr(b, 1, ".int");
            if (!expect_tok(b, "]")) return;
            x = eval_indexed(b, x, idx, 0);
        }
        if (cur_tok(b, 0)[0] != '.') {
            body_fail(b, "CALL: missing method", 0);
            return;
        }
        mname = cur_tok(b, 0) + 1;
        b->pos++;
        x = emit_invoke_ex(b, mname, x.type, x, 1, strcmp(cur_tok(b, 0), "(") == 0, 0);
        if (!b->u->error && x.valid && strcmp(x.type, ".void") != 0) {
            (void)eval_postfix(b, x);
        }
        return;
    }
    (void)emit_invoke_ex(b, name, "", val_invalid(), 0, 0, 1);
}

static void emit_statement(RxcBody *b) {
    size_t at = b->pos;
    const char *op;
    size_t borrowed = b->nborrows;

    if (b->depth >= 512u) {
        body_fail(b, "LL_RESOURCE_LIMIT: Level B statement nesting", 0);
        return;
    }
    if (b->pos >= b->stop) {
        body_fail(b, "SYNTAX: expected statement", 0);
        return;
    }
    b->depth++;
    op = cur_tok(b, 0);
    if (!b->live) emit_mark(b, alloc_lbl(b));
    emit_anchor(b, at);
    b->pos++;

    if (b->u->tokens[at].kind == RXC_TK_ID && strcmp(cur_tok(b, 0), "=") == 0) {
        b->pos = at;
        emit_assignment(b, op, 0);
    } else if (strcmp(op, "return") == 0) {
        emit_return_stmt(b);
    } else if (strcmp(op, "nop") == 0) {
        /* no-op */
    } else if (strcmp(op, "say") == 0) {
        RxcVal v = at_boundary(b)
            ? eval_string_lit(b, "''", ".string", 0)
            : convert_val(b, eval_expr(b, 1, ".string"), ".string", 0);
        if (!b->u->error && v.valid) emit_inst(b, "say", v.reg);
    } else if (strcmp(op, "call") == 0) {
        const char *cname = cur_tok(b, 0);
        b->pos++;
        emit_command_call(b, cname);
    } else if (strcmp(op, "assembler") == 0) {
        emit_assembly(b);
    } else if (strcmp(op, "numeric") == 0) {
        emit_mid_numeric(b, at);
    } else if (strcmp(op, "parse") == 0) {
        emit_parse_stmt(b, at);
    } else if (strcmp(op, "clear") == 0) {
        emit_clear_stmt(b, at);
    } else if (strcmp(op, "signal") == 0) {
        emit_signal_stmt(b);
    } else if (strcmp(op, "address") == 0) {
        emit_address_stmt(b, 0);
    } else if (strcmp(op, "if") == 0) {
        emit_if(b);
    } else if (strcmp(op, "select") == 0) {
        emit_select(b);
    } else if (strcmp(op, "do") == 0 || strcmp(op, "loop") == 0) {
        emit_repetition(b, at, op);
    } else if (strcmp(op, "leave") == 0 || strcmp(op, "iterate") == 0) {
        emit_transfer(b, op);
    } else if (strcmp(op, "arg") == 0 && strcmp(cur_tok(b, 0), "[") == 0) {
        RxcVal dest = eval_variadic_arg(b, 1);
        if (!dest.valid || !dest.is_place) {
            body_fail(b, "ARG: expected a writable variadic position", at);
        } else if (expect_tok(b, "=")) {
            assign_place(b, dest, eval_expr(b, 1, dest.type));
        }
    } else if (strcmp(op, "arg") == 0) {
        b->pos = b->u->tokens[at].end_clause;
    } else if (strcmp(op, "constant") == 0) {
        const char *cname = cur_tok(b, 0);
        if (cur_kind(b, 0) != RXC_TK_ID) {
            body_fail(b, "SYNTAX: expected constant name", 0);
        } else {
            emit_assignment(b, cname, 1);
        }
    } else if (strcmp(op, "exit") == 0) {
        if (at_boundary(b)) {
            emit_inst(b, "exit", "");
        } else {
            RxcVal v = convert_val(b, eval_expr(b, 1, ".int"), ".int", 0);
            if (!b->u->error && v.valid) emit_inst(b, "exit", v.reg);
        }
    } else if (strncmp(op, "<at..", 5u) == 0 || strncmp(op, "<packed..", 9u) == 0) {
        (void)eval_binary_access(b, op, 1);
    } else if (b->u->tokens[at].kind == RXC_TK_ID &&
               (strcmp(cur_tok(b, 0), "[") == 0 ||
                (cur_tok(b, 0)[0] == '.' && b->pos < b->stop &&
                 b->u->tokens[b->pos].first == b->u->tokens[at].last))) {
        size_t i = b->pos;
        while (i < b->stop) {
            if (strcmp(b->u->tokens[i].text, "[") == 0 && b->u->tokens[i].paired > i) {
                i = b->u->tokens[i].paired + 1u;
            } else if (b->u->tokens[i].text[0] == '.' &&
                       b->u->tokens[i].first == b->u->tokens[i - 1u].last) {
                i++;
            } else {
                break;
            }
        }
        if (i < b->stop && strcmp(b->u->tokens[i].text, "=") == 0) {
            b->pos = at;
            emit_assignment(b, op, 0);
        } else if (b->u->tokens[i - 1u].text[0] == '.' &&
                   b->u->tokens[i - 1u].kind == RXC_TK_TYPE &&
                   (i >= b->stop || strcmp(b->u->tokens[i].text, "(") == 0 ||
                    strcmp(b->u->tokens[i].text, ";") == 0 ||
                    strcmp(b->u->tokens[i].text, "else") == 0)) {
            emit_command_call(b, op);
        } else {
            b->pos = at;
            emit_address_stmt(b, 1);
        }
    } else if (b->u->tokens[at].kind == RXC_TK_ID && strcmp(cur_tok(b, 0), "(") == 0) {
        emit_command_call(b, op);
    } else if (b->u->tokens[at].kind == RXC_TK_TYPE && strcmp(cur_tok(b, 0), "(") == 0 &&
               op[0] == '.' && strstr(op + 1, "..") != NULL &&
               !rxc_unit_known_type(b->u, rxc_unit_actualtype(b->u, op, "")) &&
               rxc_unit_lookup_proc(b->u, op + 1, "") != 0) {
        emit_command_call(b, op + 1);
    } else if (strcmp(op, "append") == 0 || strcmp(op, "insert") == 0 ||
               strcmp(op, "remove") == 0 || strcmp(op, "task") == 0 ||
               strcmp(op, "interpret") == 0 || strcmp(op, "pull") == 0 || strcmp(op, "push") == 0 ||
               strcmp(op, "queue") == 0 || strcmp(op, "drop") == 0 || strcmp(op, "trace") == 0 ||
               strcmp(op, "procedure") == 0 || strcmp(op, "exitcompiler") == 0) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "PROFILE: %s is outside Level B", op), at);
    } else if (strcmp(op, "when") == 0 || strcmp(op, "otherwise") == 0 || strcmp(op, "else") == 0 ||
               strcmp(op, "then") == 0 || strcmp(op, "end") == 0 || strcmp(op, "on") == 0) {
        body_fail(b, rxc_arena_printf(&b->u->arena, "SYNTAX: unsupported Level B statement %s", op), at);
    } else if (b->u->tokens[at].kind == RXC_TK_STRING || b->u->tokens[at].kind == RXC_TK_NUMBER ||
               strcmp(op, "(") == 0 ||
               (b->u->tokens[at].kind == RXC_TK_ID && lookup_var(b, op).valid)) {
        b->pos = at;
        emit_address_stmt(b, 1);
    } else {
        body_fail(b, rxc_arena_printf(&b->u->arena, "SYNTAX: unsupported Level B statement %s", op), at);
    }

    if (!b->u->error && b->live) retire_borrows(b, borrowed);
    b->depth--;
}

static void emit_statements(RxcBody *b) {
    skip_seps(b);
    while (b->pos < b->stop && !b->u->error) {
        const char *op = cur_tok(b, 0);
        size_t start;
        if (strcmp(op, "end") == 0 || strcmp(op, "when") == 0 ||
            strcmp(op, "otherwise") == 0 || strcmp(op, "on") == 0 ||
            strcmp(op, "else") == 0) {
            break;
        }
        start = b->pos;
        emit_statement(b);
        if (b->u->error) return;
        if (b->pos <= start) {
            body_fail(b, "SYNTAX: expected complete statement", 0);
            return;
        }
        if (!at_boundary(b) && strcmp(op, "if") != 0) {
            body_fail(b, rxc_arena_printf(&b->u->arena, "SYNTAX: unexpected token %s", cur_tok(b, 0)), 0);
            return;
        }
        skip_seps(b);
    }
}

static void emit_numeric_prologue(RxcBody *b, RxcBuf *out) {
    /* NUMSCI and NUMENG require at least five digits. */
    if (b->num_setting[1] >= 5 && b->num_setting[2] >= 0 &&
        b->num_setting[3] > 0 && b->num_setting[4] > 0 && b->num_setting[5] > 0) {
        const char *op = (b->num_setting[3] == 2) ? "numeng" : "numsci";
        rxc_buf_printf(out, "   %s %lld,%lld,%lld\n",
                       op, b->num_setting[1], b->num_setting[4], b->num_setting[5]);
        if (b->num_setting[2] > 0) {
            rxc_buf_printf(out, "   setnumfuz %lld\n", b->num_setting[2]);
        }
        return;
    }
    if (b->num_setting[2] == 0) rxc_buf_append_str(out, "   setnumfuz 0\n");
    if (b->num_setting[1] > 0) rxc_buf_printf(out, "   setnumdgts %lld\n", b->num_setting[1]);
    if (b->num_setting[2] > 0) rxc_buf_printf(out, "   setnumfuz %lld\n", b->num_setting[2]);
    if (b->num_setting[3] > 0) rxc_buf_printf(out, "   setnumfrm %lld\n", b->num_setting[3]);
    if (b->num_setting[4] > 0) rxc_buf_printf(out, "   setnumcas %lld\n", b->num_setting[4]);
    if (b->num_setting[5] > 0) rxc_buf_printf(out, "   setnumstd %lld\n", b->num_setting[5]);
}

static void emit_one_procedure(RxcUnit *u, size_t fn, int *next_lbl_ptr, RxcMap *bin_const_names, RxcMap *sigtrap_procs, RxcBuf *all_procs) {
    RxcBody b;
    const RxcProc *pr = &u->procs[fn];
    size_t shift = 0, i;
    int locals_count;

    memset(&b, 0, sizeof(b));
    b.u = u;
    b.proc_id = fn;
    b.role = pr->role;
    b.owner = pr->owner;
    b.result_type = pr->result;
    b.pos = pr->body_tok;
    b.stop = pr->stop_tok;
    b.next_lbl_ptr = next_lbl_ptr;
    b.live = 1;
    b.bin_const_names = bin_const_names;
    b.sigtrap_procs = sigtrap_procs;
    rxc_map_init(&b.local_map, &u->arena);
    rxc_map_init(&b.taken_map, &u->arena);
    rxc_map_init(&b.closed_map, &u->arena);
    rxc_map_init(&b.formal_ord, &u->arena);
    rxc_map_init(&b.formal_pres, &u->arena);
    rxc_map_init(&b.named_const, &u->arena);
    rxc_buf_init(&b.code);

    enter_scope(&b);
    index_handlers(&b);

    if (b.pos < b.stop && b.pos <= u->ntokens) emit_anchor(&b, b.pos);
    parse_leading_numeric(&b);
    if (u->error) goto done;

    emit_raw_line(&b, "");
    rxc_buf_clear(&b.code);
    b.last_anchor_tok = 0;
    if (b.pos < b.stop && b.pos <= u->ntokens) emit_anchor(&b, b.pos);

    if (b.role == RXC_ROLE_METHOD) {
        shift = 1u;
        b.receiver = add_local_var(&b, "$self", b.owner, "a1");
        b.has_receiver = 1;
        emit_inst(&b, "checkinit", "a1");
    } else if (b.role == RXC_ROLE_FACTORY) {
        int max_attrs = rxc_unit_max_attrs(u, b.owner);
        b.receiver = add_local_var(&b, "$self", b.owner, NULL);
        b.has_receiver = 1;
        emit_inst(&b, "null", b.receiver.reg);
        if (max_attrs > 0) {
            emit_inst(&b, "setattrs", rxc_arena_printf(&u->arena, "%s,%d", b.receiver.reg, max_attrs));
        }
        emit_inst(&b, "objtype",
                  rxc_arena_printf(&u->arena, "%s,%s",
                                   b.receiver.reg,
                                   rxc_quote_arena(&u->arena, rxc_unit_classid(u, b.owner))));
    }

    /* Bind formal parameters a(i + shift) */
    for (i = 1u; i <= pr->argc; i++) {
        const RxcParam *fp = &u->params[pr->param_base + i];
        size_t ord = i + shift;
        const char *areg = rxc_arena_printf(&u->arena, "a%u", (unsigned)ord);
        rxc_map_put(&b.formal_ord, fp->name, (int)ord);

        if (fp->is_optional) {
            /* Pre-capture presence bit at entry before any exposed/local overwrite */
            int preg_num = b.next_reg++;
            const char *preg = rxc_arena_printf(&u->arena, "r%d", preg_num);
            if (fp->is_exposed) {
                emit_inst(&b, "getflags", rxc_arena_printf(&u->arena, "%s,%s,512", preg, areg));
                emit_inst(&b, "ieq", rxc_arena_printf(&u->arena, "%s,%s,0", preg, preg));
            } else {
                emit_inst(&b, "getflags", rxc_arena_printf(&u->arena, "%s,%s,256", preg, areg));
                emit_inst(&b, "ine", rxc_arena_printf(&u->arena, "%s,%s,0", preg, preg));
            }
            rxc_map_put(&b.formal_pres, rxc_arena_printf(&u->arena, "%u", (unsigned)ord), preg_num + 1);
        }

        if (fp->is_exposed) {
            (void)add_local_var(&b, fp->name, fp->type, areg);
        } else {
            RxcVal lv = add_local_var(&b, fp->name, fp->type, NULL);
            if (fp->is_optional) {
                int pres_lbl = alloc_lbl(&b);
                int done_lbl = alloc_lbl(&b);
                emit_inst(&b, "brflags", rxc_arena_printf(&u->arena, "lbl%d,%s,256", pres_lbl, areg));
                if (fp->def_start > 0) {
                    size_t saved_pos = b.pos;
                    size_t saved_stop = b.stop;
                    RxcVal dv;
                    b.pos = fp->def_start;
                    b.stop = fp->def_end;
                    dv = eval_expr(&b, 1, fp->type);
                    if (u->error) goto done;
                    if (b.pos != fp->def_end) {
                        body_fail(&b, "ARG: invalid default", fp->def_start);
                        goto done;
                    }
                    b.pos = saved_pos;
                    b.stop = saved_stop;
                    assign_place(&b, lv, dv);
                    if (u->error) goto done;
                } else {
                    RxcVal iv = emit_initial_value(&b, fp->type);
                    assign_place(&b, lv, iv);
                }
                emit_jump(&b, done_lbl);
                emit_mark(&b, pres_lbl);
                emit_inst(&b, transport_op(fp->type), rxc_arena_printf(&u->arena, "%s,%s", lv.reg, areg));
                emit_mark(&b, done_lbl);
            } else {
                emit_inst(&b, transport_op(fp->type), rxc_arena_printf(&u->arena, "%s,%s", lv.reg, areg));
            }
        }
    }

    emit_statements(&b);
    if (u->error) goto done;
    if (b.pos < b.stop) {
        body_fail(&b, rxc_arena_printf(&u->arena, "SYNTAX: unexpected %s", cur_tok(&b, 0)), 0);
        goto done;
    }

    if (b.live) {
        emit_cleanup(&b, 0, 0);
        if (b.role == RXC_ROLE_FACTORY) {
            emit_inst(&b, "ret", b.receiver.reg);
        } else if (strcmp(b.result_type, ".void") == 0) {
            emit_inst(&b, "ret", "");
        } else {
            RxcVal iv = emit_initial_value(&b, b.result_type);
            if (u->error) goto done;
            emit_inst(&b, "ret", iv.reg);
        }
        b.live = 0;
    }

    /* Emit completed procedure header + metadata + prologue + instructions */
    locals_count = (b.next_reg > 0) ? b.next_reg : 1;
    if (pr->exported && pr->exported[0] != '\0') {
        rxc_buf_printf(all_procs, "%s() .locals=%d .expose=%s\n",
                       pr->symbol, locals_count, pr->exported);
    } else {
        rxc_buf_printf(all_procs, "%s() .locals=%d\n", pr->symbol, locals_count);
    }
    rxc_buf_printf(all_procs, "   .meta %s=\"b\" %s %s() %s\n",
                   rxc_quote_arena(&u->arena, pr->identity),
                   rxc_quote_arena(&u->arena, pr->wire_result),
                   pr->symbol,
                   rxc_quote_arena(&u->arena, pr->wire_args));
    if (pr->role == RXC_ROLE_INIT) {
        rxc_buf_printf(all_procs, "   .meta %s=\".initializer\" %s %s() %s\n",
                       rxc_quote_arena(&u->arena, pr->identity),
                       rxc_quote_arena(&u->arena, pr->wire_result),
                       pr->symbol,
                       rxc_quote_arena(&u->arena, pr->wire_args));
    }
    if (fn == 1u && u->reg_meta_buf.len > 0) {
        rxc_buf_append_mem(all_procs, u->reg_meta_buf.data, u->reg_meta_buf.len);
        rxc_buf_append_ch(all_procs, '\n');
    }
    emit_numeric_prologue(&b, all_procs);
    if (b.code.len > 0) {
        rxc_buf_append_mem(all_procs, b.code.data, b.code.len);
    }

done:
    free((void *)b.const_vals);
    free(b.locals);
    free(b.h_head);
    free(b.h_next);
    free(b.h_last);
    free(b.h_lbl);
    free((void *)b.h_var_reg);
    rxc_buf_free(&b.code);
    rxc_map_free(&b.local_map);
    rxc_map_free(&b.taken_map);
    rxc_map_free(&b.closed_map);
    rxc_map_free(&b.formal_ord);
    rxc_map_free(&b.formal_pres);
    rxc_map_free(&b.named_const);
}

int rxc_boot_emit_bodies(RxcUnit *u) {
    RxcMap bin_const_names;
    RxcMap sigtrap_procs;
    RxcBuf all_procs;
    int next_lbl = 0;
    size_t fn, i;

    rxc_map_init(&bin_const_names, &u->arena);
    rxc_map_init(&sigtrap_procs, &u->arena);
    rxc_buf_init(&all_procs);

    for (fn = 1u; fn <= u->nbodies && !u->error; fn++) {
        emit_one_procedure(u, fn, &next_lbl, &bin_const_names, &sigtrap_procs, &all_procs);
    }

    if (!u->error && sigtrap_procs.count > 0) {
        const char *mod = (u->module && u->module[0]) ? u->module : "program";
        for (i = 1u; i <= sigtrap_procs.count; i++) {
            const char *sym = sigtrap_procs.keys[i];
            const char *thunk = sigtrap_thunk_name(&u->arena, sym);
            const char *id = rxc_arena_printf(&u->arena, "%s.%s", mod, thunk);
            int flbl = ++next_lbl;
            rxc_buf_printf(&all_procs,
                "%s() .locals=8\n"
                "   .meta %s=\"b\" \".string\" %s() \"raw=.object\"\n"
                "   null r0\n"
                "   setattrs r0,5\n"
                "   objtype r0,\"rxfnsb.runtime_signal\"\n"
                "   load r2,1\n"
                "   attrseti r0,1,r2\n"
                "   attrlink r1,r0,5\n"
                "   copy r1,a1\n"
                "   unlink r1\n"
                "   copy r3,r0\n"
                "   setflags r3,256\n"
                "   call1 r4,%s(),r3\n"
                "   isinit r7,r4\n"
                "   brf lbl%d,r7\n"
                "   resolvemethod r5,r4,\"rxsig1|kind|.string|\"\n"
                "   load r2,1\n"
                "   link r3,r4\n"
                "   setflags r3,256\n"
                "   dcall r6,r5,r2\n"
                "   unlink r3\n"
                "   load r7,\"skip\"\n"
                "   seq r7,r6,r7\n"
                "   brf lbl%d,r7\n"
                "   load r7,\"__rxsignal_skip\"\n"
                "   ret r7\n"
                "lbl%d:\n"
                "   load r7,\"__rxsignal_fail\"\n"
                "   ret r7\n",
                thunk,
                rxc_quote_arena(&u->arena, id), thunk,
                sym,
                flbl, flbl, flbl);
        }
    }

    if (!u->error) {
        rxc_buf_printf(&u->out_buf, ".globals=%u\n", (unsigned)u->nglobals);
        if (u->meta_buf.len > 0) {
            rxc_buf_append_mem(&u->out_buf, u->meta_buf.data, u->meta_buf.len);
        }
        if (all_procs.len > 0) {
            rxc_buf_append_mem(&u->out_buf, all_procs.data, all_procs.len);
        }
    }

    rxc_buf_free(&all_procs);
    rxc_map_free(&sigtrap_procs);
    rxc_map_free(&bin_const_names);
    return u->error == NULL;
}
