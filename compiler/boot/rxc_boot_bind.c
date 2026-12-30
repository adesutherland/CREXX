/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 */

#include "rxc_boot.h"
#include <stdlib.h>
#include <string.h>

static const char *tok_text(const RxcUnit *u, size_t idx) {
    if (idx < 1u || idx > u->ntokens) return "";
    return u->tokens[idx].text;
}

static RxcTokKind tok_kind(const RxcUnit *u, size_t idx) {
    if (idx < 1u || idx > u->ntokens) return RXC_TK_NONE;
    return u->tokens[idx].kind;
}

static int wiretype_valid(const char *t_in) {
    const char *t = t_in;
    size_t len;
    if (!t || !*t) return 0;
    if (strncmp(t, "reference ", 10u) == 0) {
        t += 10u;
        while (*t == ' ') t++;
    }
    len = strlen(t);
    if (len >= 2u && strcmp(t + len - 2u, "[]") == 0) {
        len -= 2u;
    } else if (len >= 3u && strcmp(t + len - 3u, "[*]") == 0) {
        len -= 3u;
    }
    while (len > 0 && t[len - 1u] == ' ') len--;
    if (len == 5u && strncmp(t, ".void", 5u) == 0) return 0;
    if (len <= 1u || t[0] != '.') return 0;
    t++;
    len--;
    if (t[0] == '.' || t[len - 1u] == '.') return 0;
    /* Must be valid segments separated by ".." only (no single '.' or '...') */
    {
        size_t i = 0;
        while (i < len) {
            if (!rxc_is_id_start((unsigned char)t[i])) return 0;
            i++;
            while (i < len && rxc_is_id_cont((unsigned char)t[i])) i++;
            if (i == len) break;
            if (i + 2u <= len && t[i] == '.' && t[i + 1u] == '.') {
                i += 2u;
                if (i >= len || t[i] == '.') return 0;
            } else {
                return 0;
            }
        }
    }
    return 1;
}

const char *rxc_unit_actualtype(RxcUnit *u, const char *name_in, const char *provider) {
    char *low;
    const char *p;
    const char *prefix = "";
    const char *suffix = "";
    const char *br;
    char *base;
    int id = 0;

    if (!name_in || !*name_in) return "";
    low = rxc_arena_lower_strndup(&u->arena, name_in, strlen(name_in));
    p = low;
    while (*p == ' ') p++;
    if (strncmp(p, "reference ", 10u) == 0) {
        prefix = "reference ";
        p += 10u;
        while (*p == ' ') p++;
    }
    br = strchr(p, '[');
    if (br) {
        size_t blen = (size_t)(br - p);
        while (blen > 0 && p[blen - 1u] == ' ') blen--;
        base = rxc_arena_strndup(&u->arena, p, blen);
        suffix = "[]";
    } else {
        size_t blen = strlen(p);
        while (blen > 0 && p[blen - 1u] == ' ') blen--;
        base = rxc_arena_strndup(&u->arena, p, blen);
    }

    if (!provider || provider[0] == '\0') {
        if (u->float_mode == 1 && strcmp(base, ".float") == 0) {
            base = ".decimal";
        } else if (u->float_mode == 2 && strcmp(base, ".decimal") == 0) {
            base = ".float";
        }
    }

    if (provider && provider[0] != '\0' && base[0] == '.' && strstr(base, "..") == NULL) {
        id = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "type:.%s.%s", provider, base));
    }
    if (id == 0) {
        id = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "type:%s", base));
    }
    if (id > 0) {
        base = (char *)u->classes[id].owner;
    }
    return rxc_arena_printf(&u->arena, "%s%s%s", prefix, base, suffix);
}

const char *rxc_unit_classid(RxcUnit *u, const char *name) {
    const char *act = rxc_unit_actualtype(u, name, "");
    const char *t = (act[0] == '.') ? act + 1 : act;
    const char *dd = strstr(t, "..");
    if (!dd) {
        return rxc_arena_printf(&u->arena, "%s.%s", u->module, t);
    }
    /* Replace ".." with "." */
    {
        RxcBuf b;
        const char *cur = t;
        char *res;
        rxc_buf_init(&b);
        while (*cur) {
            if (cur[0] == '.' && cur[1] == '.') {
                rxc_buf_append_ch(&b, '.');
                cur += 2;
            } else {
                rxc_buf_append_ch(&b, *cur++);
            }
        }
        res = rxc_arena_strndup(&u->arena, b.data ? b.data : "", b.len);
        rxc_buf_free(&b);
        return res;
    }
}

const char *rxc_unit_classref(RxcUnit *u, const char *identity) {
    const char *dot = strchr(identity, '.');
    char *ns;
    const char *short_name;
    if (!dot) return rxc_arena_printf(&u->arena, ".%s", identity);
    ns = rxc_arena_lower_strndup(&u->arena, identity, (size_t)(dot - identity));
    short_name = dot + 1;
    if (strcmp(ns, u->module) == 0 && u->ns[0] == '\0') {
        return rxc_arena_printf(&u->arena, ".%s", short_name);
    }
    return rxc_arena_printf(&u->arena, ".%s..%s", ns, short_name);
}

const char *rxc_unit_wiretype_of(RxcUnit *u, const char *t_in) {
    const char *t = t_in;
    const char *prefix = "";
    const char *suffix = "";
    size_t len;
    char *base;
    if (strncmp(t, "reference ", 10u) == 0) {
        prefix = "reference ";
        t += 10u;
    }
    len = strlen(t);
    if (len >= 2u && strcmp(t + len - 2u, "[]") == 0) {
        suffix = "[*]";
        len -= 2u;
    } else if (len >= 3u && strcmp(t + len - 3u, "[*]") == 0) {
        suffix = "[*]";
        len -= 3u;
    }
    base = rxc_arena_strndup(&u->arena, t, len);
    if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "type:%s", base)) > 0) {
        const char *cid = rxc_unit_classid(u, base);
        const char *dot = strchr(cid, '.');
        if (dot) {
            char *ns = rxc_arena_strndup(&u->arena, cid, (size_t)(dot - cid));
            base = rxc_arena_printf(&u->arena, ".%s..%s", ns, dot + 1);
        }
    }
    return rxc_arena_printf(&u->arena, "%s%s%s", prefix, base, suffix);
}

int rxc_unit_known_type(RxcUnit *u, const char *name_in) {
    const char *t = name_in;
    const char *br;
    char *base;
    if (!t || !*t) return 0;
    if (strncmp(t, "reference ", 10u) == 0) {
        t += 10u;
        if (strcmp(t, ".void") == 0 || strncmp(t, "reference ", 10u) == 0) return 0;
    }
    if (strncmp(t, ".void[", 6u) == 0) return 0;
    br = strchr(t, '[');
    base = br ? rxc_arena_strndup(&u->arena, t, (size_t)(br - t)) : (char *)t;
    if (strcmp(base, ".int") == 0 || strcmp(base, ".string") == 0 ||
        strcmp(base, ".float") == 0 || strcmp(base, ".decimal") == 0 ||
        strcmp(base, ".binary") == 0 || strcmp(base, ".boolean") == 0 ||
        strcmp(base, ".object") == 0 || strcmp(base, ".void") == 0 ||
        strcmp(base, ".signal") == 0 || strcmp(base, ".runtime_signal") == 0) {
        return 1;
    }
    if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "type:%s", base)) > 0) {
        return 1;
    }
    if (u->header_only && wiretype_valid(base)) {
        return 1;
    }
    return 0;
}

int rxc_unit_is_iface(RxcUnit *u, const char *name) {
    int id;
    if (!name || !*name) return 0;
    id = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "type:%s", name));
    if (id <= 0) {
        const char *act = rxc_unit_actualtype(u, name, "");
        id = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "type:%s", act));
    }
    return (id > 0) ? u->classes[id].is_iface : 0;
}

int rxc_unit_implements(RxcUnit *u, const char *owner, const char *contract) {
    const char *ao = rxc_unit_actualtype(u, owner, "");
    const char *ac = rxc_unit_actualtype(u, contract, "");
    return rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "impl:%s:%s", ao, ac)) > 0;
}

int rxc_unit_max_attrs(RxcUnit *u, const char *owner) {
    const char *ao = rxc_unit_actualtype(u, owner, "");
    int id = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "type:%s", ao));
    return (id > 0) ? u->classes[id].max_slot : 0;
}

const RxcAttr *rxc_unit_find_attr(RxcUnit *u, const char *owner, const char *name) {
    const char *ao = rxc_unit_actualtype(u, owner, "");
    int key = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "a:%s:%s", ao, name));
    return (key > 0) ? &u->attrs[key] : NULL;
}

int rxc_unit_global_id(RxcUnit *u, size_t proc_id, const char *name) {
    int id = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "g:%s", name));
    if (id <= 0) return -1;
    if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "public:%s", name)) > 0 ||
        rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "visible:%u:%s", (unsigned)proc_id, name)) > 0) {
        return id - 1;
    }
    return -1;
}

const char *rxc_unit_global_type(RxcUnit *u, size_t proc_id, const char *name) {
    int gid = rxc_unit_global_id(u, proc_id, name);
    if (gid < 0) return "";
    return u->globals[gid + 1].type;
}

void rxc_unit_register_global(RxcUnit *u, const char *name, const char *type,
                              const char *external_fqn, const char *declared_wire) {
    char *key = rxc_arena_printf(&u->arena, "g:%s", name);
    int id = rxc_map_get(&u->index, key);
    if (id == 0) {
        if (u->nglobals + 2u > u->cap_globals) {
            size_t ncap = u->cap_globals ? u->cap_globals * 2u : 16u;
            RxcGlobal *ng = (RxcGlobal *)realloc(u->globals, ncap * sizeof(RxcGlobal));
            if (!ng) RX_PANIC_OOM("register_global", ncap, "globals");
            u->globals = ng;
            u->cap_globals = ncap;
        }
        u->nglobals++;
        id = (int)u->nglobals;
        u->globals[id].fq_name = (external_fqn && external_fqn[0])
            ? rxc_arena_strdup(&u->arena, external_fqn)
            : rxc_arena_printf(&u->arena, "%s.%s", u->module, name);
        u->globals[id].type = "";
        u->globals[id].wire_type = rxc_arena_strdup(&u->arena, declared_wire ? declared_wire : "");
        rxc_map_put(&u->index, key, id);
    }
    if (u->globals[id].type[0] == '\0' && type && type[0] != '\0') {
        u->globals[id].type = rxc_arena_strdup(&u->arena, type);
    }
}

int rxc_unit_shared_constant(RxcUnit *u, const char *name) {
    if (u->shared_constants == 0) return 0;
    return rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "literal:%s", name));
}

static void register_class(RxcUnit *u, const char *owner, int is_iface, size_t at_tok) {
    char *key = rxc_arena_printf(&u->arena, "type:%s", owner);
    int id = rxc_map_get(&u->index, key);
    const char *sep;
    if (id > 0) {
        if (at_tok > 0) {
            rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena, "BIND: duplicate type %s", owner));
        }
        return;
    }
    if (u->nclasses + 2u > u->cap_classes) {
        size_t ncap = u->cap_classes ? u->cap_classes * 2u : 32u;
        RxcClass *nc = (RxcClass *)realloc(u->classes, ncap * sizeof(RxcClass));
        if (!nc) RX_PANIC_OOM("register_class", ncap, "classes");
        u->classes = nc;
        u->cap_classes = ncap;
    }
    u->nclasses++;
    id = (int)u->nclasses;
    u->classes[id].owner = rxc_arena_strdup(&u->arena, owner);
    u->classes[id].is_iface = is_iface;
    u->classes[id].is_local = (at_tok > 0);
    u->classes[id].max_slot = 0;
    rxc_map_put(&u->index, key, id);

    /* Find rightmost ".." for short-name alias */
    sep = NULL;
    {
        const char *p = owner;
        while ((p = strstr(p, "..")) != NULL) {
            sep = p;
            p += 2;
        }
    }
    if (sep) {
        char *skey = rxc_arena_printf(&u->arena, "type:.%s", sep + 2);
        int prior = rxc_map_get(&u->index, skey);
        if (prior == 0 || at_tok > 0) {
            rxc_map_put(&u->index, skey, id);
        } else if (prior > 0 && !u->classes[prior].is_local) {
            rxc_map_put(&u->index, skey, -1);
        }
    }
    if (at_tok > 0) {
        rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "local:%s", owner), (int)at_tok);
    }
}

static void register_field(RxcUnit *u, const char *owner, const char *name,
                           const char *type, int slot, RxcAttrView view_kind,
                           const char *view_transport, uint32_t flag_mask,
                           int flag_writable, size_t at_tok) {
    int cid = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "type:%s", owner));
    char *akey;
    int j;
    if (cid <= 0) {
        rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena, "BIND: missing attribute owner %s", owner));
        return;
    }
    if ((slot <= 0 && view_kind == RXC_VIEW_NONE) || slot < 0) {
        rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena, "TYPE: invalid stored slot %s", name));
        return;
    }
    akey = rxc_arena_printf(&u->arena, "a:%s:%s", owner, name);
    if (rxc_map_get(&u->index, akey) != 0) {
        if (at_tok > 0) {
            rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena, "BIND: duplicate attribute %s", name));
        }
        return;
    }
    if (slot == 0 && view_kind == RXC_VIEW_VALUE) {
        char *r0key = rxc_arena_printf(&u->arena, "reg0val:%s", owner);
        if (rxc_map_get(&u->index, r0key) != 0) {
            rxc_unit_fail(u, at_tok, "TYPE: multiple register.0 value-domain views are retired; use single-domain attributes");
            return;
        }
        rxc_map_put(&u->index, r0key, 1);
    }
    if (u->nattrs + 2u > u->cap_attrs) {
        size_t ncap = u->cap_attrs ? u->cap_attrs * 2u : 64u;
        RxcAttr *na = (RxcAttr *)realloc(u->attrs, ncap * sizeof(RxcAttr));
        if (!na) RX_PANIC_OOM("register_field", ncap, "attrs");
        u->attrs = na;
        u->cap_attrs = ncap;
    }
    u->nattrs++;
    j = (int)u->nattrs;
    u->attrs[j].owner = rxc_arena_strdup(&u->arena, owner);
    u->attrs[j].name = rxc_arena_strdup(&u->arena, name);
    u->attrs[j].type = rxc_arena_strdup(&u->arena, type);
    u->attrs[j].slot = slot;
    u->attrs[j].view_kind = view_kind;
    u->attrs[j].view_transport = view_transport ? view_transport : "";
    u->attrs[j].flag_mask = flag_mask;
    u->attrs[j].flag_writable = flag_writable;
    rxc_map_put(&u->index, akey, j);
    if (slot > 0) {
        rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "slot:%s:%d", owner, slot), j);
        if (u->classes[cid].max_slot < slot) u->classes[cid].max_slot = slot;
    }
}

static void register_impl(RxcUnit *u, const char *owner, const char *contract, size_t at_tok) {
    char *ikey = rxc_arena_printf(&u->arena, "impl:%s:%s", owner, contract);
    if (rxc_map_get(&u->index, ikey) > 0) return;
    rxc_map_put(&u->index, ikey, 1);
    if (at_tok > 0) {
        if (u->nimpls + 2u > u->cap_impls) {
            size_t ncap = u->cap_impls ? u->cap_impls * 2u : 16u;
            RxcImpl *ni = (RxcImpl *)realloc(u->impls, ncap * sizeof(RxcImpl));
            if (!ni) RX_PANIC_OOM("register_impl", ncap, "impls");
            u->impls = ni;
            u->cap_impls = ncap;
        }
        u->nimpls++;
        u->impls[u->nimpls].owner = rxc_arena_strdup(&u->arena, owner);
        u->impls[u->nimpls].contract = rxc_arena_strdup(&u->arena, contract);
        u->impls[u->nimpls].decl_tok = at_tok;
    } else {
        char *ckey = rxc_arena_printf(&u->arena, "candidates:%s", contract);
        int edge;
        if (u->ncands + 2u > u->cap_cands) {
            size_t ncap = u->cap_cands ? u->cap_cands * 2u : 16u;
            RxcCand *nc = (RxcCand *)realloc(u->cands, ncap * sizeof(RxcCand));
            if (!nc) RX_PANIC_OOM("register_impl", ncap, "cands");
            u->cands = nc;
            u->cap_cands = ncap;
        }
        u->ncands++;
        edge = (int)u->ncands;
        u->cands[edge].candidate_class = rxc_arena_strdup(&u->arena, owner);
        u->cands[edge].next_edge = rxc_map_get(&u->index, ckey);
        rxc_map_put(&u->index, ckey, edge);
    }
}

static const char *read_type_span(RxcUnit *u, size_t first, size_t last) {
    const char *ref = "";
    const char *t;
    if (first >= last) return "";
    if (strcmp(tok_text(u, first), "reference") == 0) {
        ref = "reference ";
        first++;
    }
    if (first >= last || tok_kind(u, first) != RXC_TK_TYPE) return "";
    t = rxc_unit_actualtype(u, tok_text(u, first), "");
    first++;
    if (first + 2u == last && strcmp(tok_text(u, first), "[") == 0 &&
        strcmp(tok_text(u, first + 1u), "]") == 0) {
        return rxc_arena_printf(&u->arena, "%s%s[]", ref, t);
    }
    if (first + 3u == last && strcmp(tok_text(u, first), "[") == 0 &&
        strcmp(tok_text(u, first + 1u), "*") == 0 &&
        strcmp(tok_text(u, first + 2u), "]") == 0) {
        return rxc_arena_printf(&u->arena, "%s%s[]", ref, t);
    }
    if (first != last) return "";
    return rxc_arena_printf(&u->arena, "%s%s", ref, t);
}

static const char *infer_span(RxcUnit *u, size_t first, size_t last) {
    if (first >= last) return ".string";
    if (first + 1u < last && strcmp(tok_text(u, last - 2u), "as") == 0) {
        const char *cast_t = read_type_span(u, last - 1u, last);
        if (cast_t[0] != '\0') return cast_t;
        return rxc_unit_actualtype(u, tok_text(u, last - 1u), "");
    }
    if (strcmp(tok_text(u, first), "-") == 0 || strcmp(tok_text(u, first), "+") == 0) {
        first++;
    }
    if (tok_kind(u, first) == RXC_TK_TYPE) {
        const char *decl = read_type_span(u, first, last);
        if (decl[0] != '\0') return decl;
        return rxc_unit_actualtype(u, tok_text(u, first), "");
    }
    if (tok_kind(u, first) == RXC_TK_NUMBER) {
        const char *val = tok_text(u, first);
        size_t vlen = strlen(val);
        if (strncmp(val, "0x", 2u) == 0) return ".int";
        if (vlen > 0 && val[vlen - 1u] == 'd') return (u->float_mode == 2) ? ".float" : ".decimal";
        if (strchr(val, '.') != NULL || strchr(val, 'e') != NULL) {
            return (u->float_mode == 1) ? ".decimal" : ".float";
        }
        return ".int";
    }
    if (tok_kind(u, first) == RXC_TK_ID) {
        const char *idname = tok_text(u, first);
        if (first + 2u == last && strcmp(tok_text(u, first + 1u), ".0") == 0 &&
            u->tokens[first + 1u].first == u->tokens[first].last) {
            return ".int";
        }
        if (first + 1u < last && strcmp(tok_text(u, first + 1u), "(") == 0 &&
            u->tokens[first + 1u].paired == last - 1u) {
            int callee = rxc_unit_lookup_proc(u, idname, "");
            if (callee > 0 && u->procs[callee].result[0] != '\0' &&
                strcmp(u->procs[callee].result, ".void") != 0) {
                return u->procs[callee].result;
            }
            if (strcmp(idname, "length") == 0 || strcmp(idname, "pos") == 0 ||
                strcmp(idname, "lastpos") == 0 || strcmp(idname, "words") == 0 ||
                strcmp(idname, "wordindex") == 0 || strcmp(idname, "wordlength") == 0 ||
                strcmp(idname, "datatype") == 0 || strcmp(idname, "intmin") == 0 ||
                strcmp(idname, "intmax") == 0 || strcmp(idname, "intabs") == 0 ||
                strcmp(idname, "intsign") == 0 || strcmp(idname, "c2d") == 0 ||
                strcmp(idname, "binclear") == 0 || strcmp(idname, "binappend") == 0 ||
                strcmp(idname, "arraydrop") == 0 || strcmp(idname, "objectarraydrop") == 0 ||
                strcmp(idname, "arrayhi") == 0) {
                return ".int";
            }
        }
    }
    return ".string";
}

static int parse_whole_nonneg(const char *s, int *out_val) {
    long long v = 0;
    if (!s || !*s) return 0;
    while (*s) {
        if (!rxc_is_digit((unsigned char)*s)) return 0;
        v = v * 10 + (*s - '0');
        if (v > 2147483647LL) return 0;
        s++;
    }
    *out_val = (int)v;
    return 1;
}

static void bind_class_header(RxcUnit *u, size_t c) {
    const char *owner = u->clauses[c].scope_owner;
    size_t first = u->clauses[c].first_tok;
    size_t last = u->tokens[first].end_clause;
    const char *cid = rxc_unit_classid(u, owner);
    const char *qlhs = rxc_quote_arena(&u->arena, cid);
    const char *ckind = (u->clauses[c].kind == RXC_CL_INTERFACE) ? "interface" : "class";
    size_t i, k;

    rxc_unit_meta_line(u, rxc_arena_printf(&u->arena, ".meta %s=\"b\" \".unknown\" .%s", qlhs, ckind));
    for (i = first + 4u; i < last; i++) {
        const char *contract = rxc_unit_actualtype(u, tok_text(u, i), "");
        if (!rxc_unit_is_iface(u, contract) && !(u->header_only && wiretype_valid(contract))) {
            rxc_unit_fail(u, i, rxc_arena_printf(&u->arena, "TYPE: expected an interface %s", contract));
            return;
        }
        register_impl(u, owner, contract, i);
        rxc_unit_meta_line(u, rxc_arena_printf(&u->arena, ".meta %s=%s .implements",
                                               qlhs, rxc_quote_arena(&u->arena, rxc_unit_classid(u, contract))));
    }

    for (k = c + 1u; k < u->clauses[c].next_hdr; k++) {
        size_t f = u->clauses[k].first_tok;
        size_t l = u->tokens[f].end_clause;
        const char *aname = tok_text(u, f);
        size_t j = f + 2u;
        const char *atype;
        int slot;
        RxcAttrView vkind = RXC_VIEW_NONE;
        const char *vtrans = "";
        uint32_t fmask = 0;
        int fwritable = 0;

        if (tok_kind(u, f) != RXC_TK_ID || strcmp(tok_text(u, f + 1u), "=") != 0 ||
            rxc_unit_is_iface(u, owner)) {
            rxc_unit_fail(u, f, "TYPE: expected explicitly typed stored Level B attribute");
            return;
        }
        while (j < l && strcmp(tok_text(u, j), "with") != 0) j++;
        atype = read_type_span(u, f + 2u, j);
        if (atype[0] == '\0' || strcmp(atype, ".void") == 0 || !rxc_unit_known_type(u, atype)) {
            rxc_unit_fail(u, f, rxc_arena_printf(&u->arena,
                          "TYPE: stored Level B attribute requires an explicit type for %s", aname));
            return;
        }
        slot = rxc_unit_max_attrs(u, owner) + 1;
        if (j < l) {
            const char *num_tok;
            if ((j + 3u != l && j + 4u != l && j + 5u != l) ||
                strcmp(tok_text(u, j + 1u), "register") != 0 ||
                tok_kind(u, j + 2u) != RXC_TK_NUMBER ||
                tok_text(u, j + 2u)[0] != '.') {
                rxc_unit_fail(u, j, "TYPE: invalid register attribute mapping");
                return;
            }
            num_tok = tok_text(u, j + 2u) + 1;
            if (!parse_whole_nonneg(num_tok, &slot)) {
                rxc_unit_fail(u, j, "TYPE: invalid register index");
                return;
            }
            if (j + 4u == l) {
                const char *vt = tok_text(u, j + 3u);
                if (tok_kind(u, j + 3u) != RXC_TK_TYPE) {
                    rxc_unit_fail(u, j + 3u, "TYPE: invalid register view");
                    return;
                }
                vkind = RXC_VIEW_VALUE;
                if (strcmp(vt, ".int") == 0 || strcmp(vt, ".boolean") == 0) vtrans = "icopy";
                else if (strcmp(vt, ".float") == 0) vtrans = "fcopy";
                else if (strcmp(vt, ".string") == 0) vtrans = "scopy";
                else if (strcmp(vt, ".decimal") == 0) vtrans = "dcopy";
                else if (strcmp(vt, ".binary") == 0) vtrans = "bcopy";
                else if (strcmp(vt, ".object") == 0) vtrans = "copy";
                else {
                    rxc_unit_fail(u, j + 3u, "TYPE: invalid register view");
                    return;
                }
            } else if (j + 5u == l) {
                const char *ft = tok_text(u, j + 3u);
                const char *pt = tok_text(u, j + 4u);
                if (tok_kind(u, j + 3u) != RXC_TK_TYPE || strcmp(ft, ".flags") != 0 ||
                    tok_kind(u, j + 4u) != RXC_TK_TYPE || strcmp(atype, ".int") != 0) {
                    rxc_unit_fail(u, j + 3u, "TYPE: invalid register flag view");
                    return;
                }
                vkind = RXC_VIEW_FLAGS;
                if (strcmp(pt, ".vm") == 0) { fmask = 255u; fwritable = 0; }
                else if (strcmp(pt, ".compiler") == 0) { fmask = 768u; fwritable = 0; }
                else if (strcmp(pt, ".language") == 0) { fmask = 64512u; fwritable = 0; }
                else if (strcmp(pt, ".library") == 0) { fmask = 16711680u; fwritable = 1; }
                else if (strcmp(pt, ".user") == 0) { fmask = 2130706432u; fwritable = 1; }
                else if (strcmp(pt, ".public") == 0) { fmask = 2147418112u; fwritable = 1; }
                else if (strcmp(pt, ".readable") == 0) { fmask = 2147483647u; fwritable = 0; }
                else {
                    rxc_unit_fail(u, j + 4u, "TYPE: unknown register flag partition");
                    return;
                }
            }
        }
        register_field(u, owner, aname, atype, slot, vkind, vtrans, fmask, fwritable, f);
        if (u->error) return;
        if (slot > 0) {
            rxc_unit_meta_line(u, rxc_arena_printf(&u->arena, ".meta %s=\"b\" %s .attr %d",
                               rxc_quote_arena(&u->arena, rxc_arena_printf(&u->arena, "%s.%s", cid, aname)),
                               rxc_quote_arena(&u->arena, rxc_unit_wiretype_of(u, atype)),
                               slot));
        }
    }
}

static size_t new_proc(RxcUnit *u, const char *name, RxcRole role, const char *owner,
                       const char *ret_type, int is_abstract, size_t at_tok,
                       const char *wire, const char *declared_wire_ret) {
    const char *role_prefix = (role == RXC_ROLE_MATCH) ? "match" : "p";
    char *key = rxc_arena_printf(&u->arena, "%s:%s:%s", role_prefix, owner, name);
    int prior = rxc_map_get(&u->index, key);
    int is_ext = (wire && wire[0] != '\0');
    size_t p;
    RxcProc *pr;
    const char *pub_name;

    if (prior != 0 && !is_ext) {
        rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena, "BIND: duplicate routine %s", name));
        return 0;
    }
    if (u->nprocs + 2u > u->cap_procs) {
        size_t ncap = u->cap_procs ? u->cap_procs * 2u : 64u;
        RxcProc *np = (RxcProc *)realloc(u->procs, ncap * sizeof(RxcProc));
        if (!np) RX_PANIC_OOM("new_proc", ncap, "procs");
        u->procs = np;
        u->cap_procs = ncap;
    }
    u->nprocs++;
    p = u->nprocs;
    pr = &u->procs[p];
    memset(pr, 0, sizeof(*pr));
    pr->name = rxc_arena_strdup(&u->arena, name);
    pr->role = role;
    pr->owner = rxc_arena_strdup(&u->arena, owner);
    pr->result = rxc_arena_strdup(&u->arena, ret_type);
    pr->wire_result = is_ext
        ? rxc_arena_strdup(&u->arena, declared_wire_ret)
        : rxc_unit_wiretype_of(u, ret_type);
    pr->is_abstract = is_abstract;
    pr->is_external = is_ext;
    pr->param_base = u->nparams;
    pr->wire_args = "";
    pr->exported = "";
    pr->native_prov = "";

    if (owner[0] == '\0') {
        pub_name = name;
        pr->symbol = rxc_arena_strdup(&u->arena, name);
        pr->identity = rxc_arena_printf(&u->arena, "%s.%s", u->module, name);
    } else {
        const char *cid = rxc_unit_classid(u, owner);
        const char *last_dot = strrchr(owner, '.');
        const char *member = name;
        pub_name = last_dot ? last_dot + 1 : owner;
        if (role == RXC_ROLE_FACTORY || role == RXC_ROLE_MATCH) {
            const char *rstr = rxc_role_name(role);
            if (strcmp(name, "*") == 0) {
                member = rxc_arena_printf(&u->arena, RXC_SEC "%s", rstr);
            } else {
                member = rxc_arena_printf(&u->arena, RXC_SEC "%s.%s", rstr, name);
            }
        }
        pr->identity = rxc_arena_printf(&u->arena, "%s.%s", cid, member);
        pr->symbol = rxc_arena_printf(&u->arena, RXC_SEC "%s", pr->identity);
    }

    if (is_ext) {
        pr->identity = rxc_arena_strdup(&u->arena, wire);
        pr->symbol = rxc_arena_printf(&u->arena, RXC_SEC "%s", wire);
    } else if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "public:%s", pub_name)) > 0 &&
               role != RXC_ROLE_INIT) {
        pr->exported = pr->identity;
    }

    if (prior == 0) {
        rxc_map_put(&u->index, key, (int)p);
    } else if (prior > 0 && u->procs[prior].is_external) {
        rxc_map_put(&u->index, key, -1);
    }

    if (owner[0] == '\0') {
        /* Register qualified lookup p::<ns>..<name> */
        RxcBuf qb;
        const char *cur = pr->identity;
        rxc_buf_init(&qb);
        rxc_buf_append_str(&qb, "p::");
        while (*cur) {
            if (*cur == '.') rxc_buf_append_str(&qb, "..");
            else rxc_buf_append_ch(&qb, (char)rxc_ascii_lower((unsigned char)*cur));
            cur++;
        }
        rxc_map_put(&u->index, qb.data, (int)p);
        rxc_buf_free(&qb);
    }

    if (rxc_unit_is_iface(u, owner)) {
        char *mkey = rxc_arena_printf(&u->arena, "members:%s", owner);
        pr->next_iface_member = rxc_map_get(&u->index, mkey);
        rxc_map_put(&u->index, mkey, (int)p);
    }
    return p;
}

static void add_formal(RxcUnit *u, size_t p, const char *name, const char *type,
                       int is_ref, int is_opt, size_t dstart, size_t dend) {
    RxcParam *prm;
    if (u->nparams + 2u > u->cap_params) {
        size_t ncap = u->cap_params ? u->cap_params * 2u : 128u;
        RxcParam *np = (RxcParam *)realloc(u->params, ncap * sizeof(RxcParam));
        if (!np) RX_PANIC_OOM("add_formal", ncap, "params");
        u->params = np;
        u->cap_params = ncap;
    }
    u->nparams++;
    prm = &u->params[u->nparams];
    prm->name = rxc_arena_strdup(&u->arena, name);
    prm->type = rxc_arena_strdup(&u->arena, type);
    prm->is_optional = is_opt;
    prm->is_exposed = is_ref;
    prm->is_vararg = (strcmp(name, "...") == 0);
    prm->def_start = dstart;
    prm->def_end = dend;
    if (prm->is_vararg) u->procs[p].is_vararg = 1;
    else u->procs[p].argc++;
}

static void bind_formals(RxcUnit *u, size_t p, size_t at_tok) {
    size_t end_at = u->tokens[at_tok].end_clause;
    size_t i = at_tok + 1u;
    RxcBuf wire;
    rxc_buf_init(&wire);

    while (i < end_at) {
        size_t start = i;
        int is_ref = (strcmp(tok_text(u, i), "expose") == 0);
        int is_opt;
        const char *name;
        const char *type = ".string";
        size_t dstart = 0, dend = 0;
        char *akey;

        if (is_ref) i++;
        is_opt = (tok_kind(u, i) == RXC_TK_PRESENCE);
        name = tok_text(u, i);
        if (is_opt) {
            name = name + 1;
        } else if (tok_kind(u, i) != RXC_TK_ID && strcmp(name, "...") != 0) {
            rxc_buf_free(&wire);
            rxc_unit_fail(u, i, "ARG: expected a formal name");
            return;
        }

        akey = rxc_arena_printf(&u->arena, "arg:%u:%s", (unsigned)p, name);
        if (rxc_map_get(&u->index, akey) > 0) {
            rxc_buf_free(&wire);
            rxc_unit_fail(u, i, rxc_arena_printf(&u->arena, "ARG: duplicate formal %s", name));
            return;
        }
        rxc_map_put(&u->index, akey, (int)i);
        i++;

        if (i < end_at && strcmp(tok_text(u, i), "=") == 0) {
            size_t j;
            i++;
            j = i;
            while (j < end_at) {
                if (strcmp(tok_text(u, j), ",") == 0) break;
                if (u->tokens[j].paired > j) j = u->tokens[j].paired;
                j++;
            }
            if (i == j) {
                rxc_buf_free(&wire);
                rxc_unit_fail(u, i, "ARG: missing argument type or default");
                return;
            }
            type = read_type_span(u, i, j);
            if (type[0] == '\0') {
                dstart = i;
                dend = j;
                is_opt = 1;
                type = infer_span(u, i, j);
            }
            if (!rxc_unit_known_type(u, type) || strcmp(type, ".void") == 0) {
                rxc_buf_free(&wire);
                rxc_unit_fail(u, i, rxc_arena_printf(&u->arena, "TYPE: invalid formal type %s", type));
                return;
            }
            i = j;
        }

        if (strcmp(name, "...") == 0 && (i < end_at || is_opt)) {
            rxc_buf_free(&wire);
            rxc_unit_fail(u, start, "ARG: variadic tail must be last and cannot be optional");
            return;
        }

        add_formal(u, p, name, type, is_ref, is_opt, dstart, dend);
        if (wire.len > 0) rxc_buf_append_ch(&wire, ',');
        if (is_ref) rxc_buf_append_str(&wire, "expose ");
        if (is_opt) rxc_buf_append_ch(&wire, '?');
        rxc_buf_append_str(&wire, name);
        rxc_buf_append_ch(&wire, '=');
        rxc_buf_append_str(&wire, rxc_unit_wiretype_of(u, type));

        if (i < end_at) {
            if (strcmp(tok_text(u, i), ",") != 0 || i + 1u == end_at) {
                rxc_buf_free(&wire);
                rxc_unit_fail(u, i, "ARG: expected comma and formal");
                return;
            }
            i++;
        }
    }

    u->procs[p].wire_args = rxc_arena_strndup(&u->arena, wire.data ? wire.data : "", wire.len);
    rxc_buf_free(&wire);
}

static RxcRole parse_role(const char *s) {
    if (strcmp(s, "method") == 0) return RXC_ROLE_METHOD;
    if (strcmp(s, "factory") == 0) return RXC_ROLE_FACTORY;
    if (strcmp(s, "match") == 0) return RXC_ROLE_MATCH;
    if (strcmp(s, "initialiser") == 0) return RXC_ROLE_INIT;
    return RXC_ROLE_PROC;
}

static void collect_shared_constants(RxcUnit *u) {
    size_t i, j, k, m;
    for (i = 1u; i <= u->nheaders; i++) {
        size_t c = u->headers[i];
        size_t at, last, limit_c, split;
        if (u->clauses[c].kind != RXC_CL_ROUTINE || c == u->script_clause) continue;
        at = u->clauses[c].first_tok;
        last = u->tokens[at].end_clause;
        limit_c = u->clauses[c].next_hdr;
        for (split = at + 3u; split < last; split++) {
            if (strcmp(tok_text(u, split), "expose") == 0) break;
        }
        if (split >= last) continue;
        k = c + 1u;
        while (k < limit_c &&
               strcmp(tok_text(u, u->clauses[k].first_tok), "numeric") == 0 &&
               strcmp(tok_text(u, u->clauses[k].first_tok + 1u), "=") != 0) {
            k++;
        }
        if (k < limit_c && u->clauses[k].kind == RXC_CL_ARGUMENTS) k++;
        for (j = k; j < limit_c; j++) {
            size_t item = u->clauses[j].first_tok;
            if (strcmp(tok_text(u, item), "constant") == 0 &&
                strcmp(tok_text(u, item + 2u), "=") == 0) {
                const char *cname = tok_text(u, item + 1u);
                for (m = split + 1u; m < last; m++) {
                    if (strcmp(tok_text(u, m), cname) == 0) {
                        if (rxc_unit_shared_constant(u, cname) > 0) {
                            rxc_unit_fail(u, m, rxc_arena_printf(&u->arena, "BIND: duplicate constant %s", cname));
                            return;
                        }
                        rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "literal:%s", cname), (int)(item + 3u));
                        u->shared_constants++;
                        break;
                    }
                }
            }
        }
    }
}

static void bind_routine_header(RxcUnit *u, size_t c, int phase) {
    const char *owner = u->clauses[c].scope_owner;
    size_t at = u->clauses[c].first_tok;
    size_t last = u->tokens[at].end_clause;
    size_t first_c = c + 1u;
    size_t limit_c = u->clauses[c].next_hdr;
    const char *name = tok_text(u, at);
    RxcRole role = parse_role(tok_text(u, at + 2u));
    const char *type = ".void";
    size_t k, j, args_tok = 0, split = last, p;
    int is_abstract;

    if (c == u->script_clause) {
        first_c = c;
        name = "main";
        role = RXC_ROLE_PROC;
        type = ".int";
    }

    k = first_c;
    while (k < limit_c && strcmp(tok_text(u, u->clauses[k].first_tok), "numeric") == 0) {
        k++;
    }
    if (k < limit_c && u->clauses[k].kind == RXC_CL_ARGUMENTS) {
        args_tok = u->clauses[k].first_tok;
        k++;
    }
    is_abstract = (rxc_unit_is_iface(u, owner) && k == limit_c) ? 1 : 0;
    if (phase != is_abstract) return;

    for (j = k; j < limit_c; j++) {
        if (u->clauses[j].kind == RXC_CL_ARGUMENTS) {
            rxc_unit_fail(u, u->clauses[j].first_tok, "ARG: misplaced or duplicate declaration");
            return;
        }
    }

    if (role == RXC_ROLE_FACTORY) {
        if (rxc_unit_is_iface(u, owner) && !is_abstract) {
            rxc_unit_fail(u, at, "TYPE: interface factory cannot have a body");
            return;
        }
        type = owner;
    } else if (role == RXC_ROLE_MATCH) {
        type = ".int";
    }

    if (c != u->script_clause) {
        for (split = at + 3u; split < last; split++) {
            if (strcmp(tok_text(u, split), "expose") == 0) break;
        }
        if (split > at + 3u) {
            type = read_type_span(u, at + 4u, split);
            if (!rxc_unit_known_type(u, type) || role == RXC_ROLE_FACTORY || role == RXC_ROLE_MATCH) {
                rxc_unit_fail(u, at + 4u, rxc_arena_printf(&u->arena, "TYPE: invalid result declaration for %s", name));
                return;
            }
        }
    }

    if (role == RXC_ROLE_INIT) {
        if (strcmp(type, ".void") != 0 || args_tok > 0 ||
            rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "public:%s", name)) > 0) {
            rxc_unit_fail(u, at, "TYPE: initialiser must be private and take no arguments");
            return;
        }
    }

    p = new_proc(u, name, role, owner, type, is_abstract, at, "", "");
    if (p == 0) return;
    if (c == u->script_clause) u->script_proc = p;

    for (j = split + 1u; j < last; j++) {
        const char *var = tok_text(u, j);
        char *vkey = rxc_arena_printf(&u->arena, "seen_exp:%u:%s", (unsigned)p, var);
        if (rxc_map_get(&u->index, vkey) > 0) {
            rxc_unit_fail(u, j, rxc_arena_printf(&u->arena, "BIND: duplicate expose %s", var));
            return;
        }
        rxc_map_put(&u->index, vkey, 1);
        if (rxc_unit_shared_constant(u, var) > 0) continue;
        rxc_unit_register_global(u, var, "", "", "");
        rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "visible:%u:%s", (unsigned)p, var), 1);
    }

    if (args_tok > 0) {
        bind_formals(u, p, args_tok);
        if (u->error) return;
        if (args_tok == u->clauses[first_c].first_tok) first_c++;
    }

    u->procs[p].body_tok = (first_c <= u->nclauses) ? u->clauses[first_c].first_tok : (u->ntokens + 1u);
    u->procs[p].stop_tok = (limit_c <= u->nclauses) ? u->clauses[limit_c].first_tok : (u->ntokens + 1u);

    if (rxc_unit_is_iface(u, owner)) {
        const char *mkind = is_abstract ? rxc_role_name(role) : "method final";
        rxc_unit_meta_line(u, rxc_arena_printf(&u->arena,
                           ".meta %s=%s %s %s %s .member",
                           rxc_quote_arena(&u->arena, rxc_unit_classid(u, owner)),
                           rxc_quote_arena(&u->arena, mkind),
                           rxc_quote_arena(&u->arena, name),
                           rxc_quote_arena(&u->arena, u->procs[p].wire_result),
                           rxc_quote_arena(&u->arena, u->procs[p].wire_args)));
    }
}

static const char *contract_type_to_str(RxcUnit *u, const rx_contract_type *ct, const char *ns) {
    const char *base_str;
    if (ct->referent) {
        const char *inner = contract_type_to_str(u, ct->referent, ns);
        base_str = rxc_arena_printf(&u->arena, "reference %s", inner);
    } else {
        base_str = ct->name ? ct->name : "";
    }
    if (ct->dimensions > 0) {
        base_str = rxc_arena_printf(&u->arena, "%s[]", base_str);
    }
    return rxc_unit_actualtype(u, base_str, ns);
}

static char *clean_sig_args(RxcArena *a, const char *raw) {
    size_t n = raw ? strlen(raw) : 0u;
    char *out = (char *)rxc_arena_alloc(a, n + 1u);
    size_t i, w = 0u;
    char quote = '\0';
    int space_pending = 0;

    for (i = 0u; i < n; i++) {
        char ch = raw[i];
        if (quote != '\0') {
            out[w++] = ch;
            if (ch == quote) quote = '\0';
            continue;
        }
        if (ch == ' ' || ch == '\t') {
            if (w > 0u) space_pending = 1;
            continue;
        }
        if (ch == '=' || ch == ',') {
            space_pending = 0;
            out[w++] = ch;
            continue;
        }
        if (space_pending) {
            if (w > 0u && out[w - 1u] != '=' && out[w - 1u] != ',') {
                out[w++] = ' ';
            }
            space_pending = 0;
        }
        if (ch == '"' || ch == '\'') quote = ch;
        out[w++] = ch;
    }
    out[w] = '\0';
    return out;
}

static void bind_imported_signature(RxcUnit *u, size_t p, const char *args_str, size_t at_tok) {
    rx_contract_callable parsed;
    rx_contract_error err;
    rx_contract_callable_kind ckind = RX_CONTRACT_PROCEDURE;
    const char *dot = strchr(u->procs[p].identity, '.');
    char *ns = dot
        ? rxc_arena_lower_strndup(&u->arena, u->procs[p].identity, (size_t)(dot - u->procs[p].identity))
        : rxc_arena_strdup(&u->arena, "");
    size_t i;

    if (strcmp(u->procs[p].result, ".void") != 0 && !wiretype_valid(u->procs[p].result)) {
        rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena,
                      "IMPORT: invalid result type for %s", u->procs[p].identity));
        return;
    }

    if (u->procs[p].role == RXC_ROLE_METHOD) ckind = RX_CONTRACT_METHOD;
    else if (u->procs[p].role == RXC_ROLE_FACTORY) ckind = RX_CONTRACT_FACTORY;

    memset(&parsed, 0, sizeof(parsed));
    memset(&err, 0, sizeof(err));
    {
        const char *cname = (ckind == RX_CONTRACT_FACTORY && strcmp(u->procs[p].name, "*") == 0)
            ? "*"
            : u->procs[p].identity;
        if (!rx_contract_parse_callable(ckind, cname,
                                        u->procs[p].wire_result,
                                        args_str ? args_str : "", 0,
                                        &parsed, &err)) {
            rx_contract_callable_free(&parsed);
            rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena,
                          "IMPORT: invalid callable contract %s", u->procs[p].identity));
            return;
        }
    }

    if (u->procs[p].native_prov && u->procs[p].native_prov[0] != '\0') {
        u->procs[p].wire_args = clean_sig_args(&u->arena, args_str);
    } else {
        u->procs[p].wire_args = rxc_arena_strdup(&u->arena, args_str ? args_str : "");
    }
    for (i = 0; i < parsed.arg_count; i++) {
        const rx_contract_arg *ca = &parsed.args[i];
        char *fname = rxc_arena_lower_strndup(&u->arena, ca->name, strlen(ca->name));
        const char *ftype = contract_type_to_str(u, &ca->type, ns);
        if (ca->vararg) {
            if (i + 1u < parsed.arg_count || ca->optional) {
                rx_contract_callable_free(&parsed);
                rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena,
                              "IMPORT: invalid variadic contract %s", u->procs[p].identity));
                return;
            }
            fname = "...";
        } else {
            char *akey = rxc_arena_printf(&u->arena, "arg:%u:%s", (unsigned)p, fname);
            if (!rxc_valid_wire_name(fname) || strchr(fname, '.') != NULL ||
                rxc_map_get(&u->index, akey) > 0) {
                rx_contract_callable_free(&parsed);
                rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena,
                              "IMPORT: invalid or duplicate argument name for %s", u->procs[p].identity));
                return;
            }
            rxc_map_put(&u->index, akey, (int)(i + 1u));
        }
        if (!wiretype_valid(ftype)) {
            rx_contract_callable_free(&parsed);
            rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena,
                          "IMPORT: invalid argument type for %s", u->procs[p].identity));
            return;
        }
        add_formal(u, p, fname, ftype, ca->by_reference ? 1 : 0, ca->optional ? 1 : 0, 0, 0);
    }
    rx_contract_callable_free(&parsed);
}

static int same_formals(const RxcUnit *u, size_t p, size_t q) {
    size_t total, j;
    if (u->procs[p].argc != u->procs[q].argc ||
        u->procs[p].is_vararg != u->procs[q].is_vararg) {
        return 0;
    }
    total = u->procs[p].argc + (size_t)(u->procs[p].is_vararg ? 1 : 0);
    for (j = 1; j <= total; j++) {
        const RxcParam *pa = &u->params[u->procs[p].param_base + j];
        const RxcParam *qa = &u->params[u->procs[q].param_base + j];
        if (strcmp(pa->type, qa->type) != 0 ||
            pa->is_optional != qa->is_optional ||
            pa->is_exposed != qa->is_exposed) {
            return 0;
        }
    }
    return 1;
}

static void bind_import_rows(RxcUnit *u, const RxcImportTable *imp) {
    int global_tokens_indexed = 0;
    size_t i;

    for (i = 1; i <= imp->nrows; i++) {
        const RxcImportRow *row = &imp->rows[i];
        int tag = row->kind;
        const char *wire = row->name;
        char *low_name = rxc_arena_lower_strndup(&u->arena, wire, strlen(wire));
        const char *dot = strchr(low_name, '.');
        char *ns;
        size_t at_tok;

        if (!dot) continue;
        ns = rxc_arena_strndup(&u->arena, low_name, (size_t)(dot - low_name));
        at_tok = (size_t)rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "import:%s", ns));
        if (!rxc_valid_wire_name(wire)) {
            rxc_unit_fail(u, at_tok, "IMPORT: invalid metadata identity");
            return;
        }

        /* Never overwrite local declarations when recompiling same-namespace members */
        if (strcmp(ns, u->ns) == 0) {
            const char *leaf = dot + 1;
            const char *ldot = strchr(leaf, '.');
            char *short_leaf = ldot
                ? rxc_arena_strndup(&u->arena, leaf, (size_t)(ldot - leaf))
                : (char *)leaf;
            const char *cref = rxc_unit_classref(u, rxc_arena_printf(&u->arena, "%s.%s", ns, short_leaf));
            int loc_proc;
            if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "local:%s", cref)) > 0) continue;
            loc_proc = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "p::%s..%s", ns, short_leaf));
            if (loc_proc > 0 && !u->procs[loc_proc].is_external) continue;
            if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "g:%s", short_leaf)) > 0) continue;
        }

        if (tag == 7) {
            const char *owner = "";
            RxcRole role = RXC_ROLE_PROC;
            const char *sub = dot + 1;
            const char *sub_dot = strchr(sub, '.');
            const char *mname = sub;
            size_t p;

            if (strcmp(row->second, "b") != 0) continue;
            if (sub_dot) {
                char *cls_short = rxc_arena_strndup(&u->arena, sub, (size_t)(sub_dot - sub));
                owner = rxc_unit_classref(u, rxc_arena_printf(&u->arena, "%s.%s", ns, cls_short));
                mname = sub_dot + 1;
                role = RXC_ROLE_METHOD;
                if (strcmp(mname, RXC_SEC "factory") == 0) {
                    role = RXC_ROLE_FACTORY;
                    mname = "*";
                } else if (strncmp(mname, RXC_SEC "factory.", strlen(RXC_SEC "factory.")) == 0) {
                    role = RXC_ROLE_FACTORY;
                    mname = mname + strlen(RXC_SEC "factory.");
                } else if (strcmp(mname, RXC_SEC "match") == 0) {
                    role = RXC_ROLE_MATCH;
                    mname = "*";
                } else if (strncmp(mname, RXC_SEC "match.", strlen(RXC_SEC "match.")) == 0) {
                    role = RXC_ROLE_MATCH;
                    mname = mname + strlen(RXC_SEC "match.");
                }
            }
            if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "wire:%s", wire)) > 0) continue;
            rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "wire:%s", wire), 1);

            p = new_proc(u, mname, role, owner,
                         rxc_unit_actualtype(u, row->third, ns), 0, 0, wire, row->third);
            u->procs[p].native_prov = rxc_arena_strdup(&u->arena, row->fourth);
            u->procs[p].prov_required = row->slot;
            bind_imported_signature(u, p, row->fifth, at_tok);
        } else if (tag == 8) {
            const char *gshort = dot + 1;
            char *qname;
            int gid;
            if (!global_tokens_indexed) {
                size_t t;
                for (t = 1; t <= u->ntokens; t++) {
                    if (u->tokens[t].kind == RXC_TK_ID) {
                        rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "token:%s", u->tokens[t].text), 1);
                    }
                }
                global_tokens_indexed = 1;
            }
            qname = rxc_arena_printf(&u->arena, "%s..%s", ns, gshort);
            if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "token:%s", gshort)) == 0 &&
                rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "token:%s", qname)) == 0) {
                continue;
            }
            rxc_unit_register_global(u, qname, rxc_unit_actualtype(u, row->third, ns), wire, row->third);
            gid = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "g:%s", qname));
            rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "public:%s", qname), 1);
            if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "g:%s", gshort)) == 0) {
                rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "g:%s", gshort), gid);
                rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "public:%s", gshort), 1);
            }
        } else if (tag == 12) {
            const char *last_d = strrchr(low_name, '.');
            if (last_d && last_d > low_name) {
                char *cls_id = rxc_arena_strndup(&u->arena, low_name, (size_t)(last_d - low_name));
                const char *owner = rxc_unit_classref(u, cls_id);
                if (rxc_unit_known_type(u, owner) && row->slot > 0) {
                    register_field(u, owner, last_d + 1, rxc_unit_actualtype(u, row->third, ns),
                                   row->slot, RXC_VIEW_NONE, "", 0, 0, 0);
                }
            }
        } else if (tag == 14) {
            char *link = rxc_arena_lower_strndup(&u->arena, row->second, strlen(row->second));
            const char *ldot = strchr(link, '.');
            if (!ldot || ldot == link || !rxc_valid_wire_name(link)) {
                rxc_unit_fail(u, at_tok, rxc_arena_printf(&u->arena,
                              "IMPORT: invalid interface identity for %s", wire));
                return;
            }
            register_impl(u, rxc_unit_classref(u, low_name), rxc_unit_classref(u, link), 0);
        } else if (tag == 19) {
            rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "task:%s", wire), (int)(at_tok ? at_tok : 1u));
        }

        if (u->error) return;
    }

    /* Second pass: abstract interface member signatures (tag 15) */
    for (i = 1; i <= imp->nrows; i++) {
        const RxcImportRow *row = &imp->rows[i];
        char *low_owner;
        const char *owner;
        char *mname;
        RxcRole role;
        const char *wire;
        size_t p, at_tok;
        if (row->kind != 15) continue;
        low_owner = rxc_arena_lower_strndup(&u->arena, row->name, strlen(row->name));
        owner = rxc_unit_classref(u, low_owner);
        if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "local:%s", owner)) > 0) continue;
        mname = rxc_arena_lower_strndup(&u->arena, row->third, strlen(row->third));
        if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "p:%s:%s", owner, mname)) > 0) continue;
        if (strcmp(row->second, "method") == 0) role = RXC_ROLE_METHOD;
        else if (strcmp(row->second, "factory") == 0) role = RXC_ROLE_FACTORY;
        else continue;
        wire = rxc_arena_printf(&u->arena, "%s.%s", row->name, mname);
        at_tok = (size_t)rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "import:%s", row->ns));
        p = new_proc(u, mname, role, owner, rxc_unit_actualtype(u, row->fourth, row->ns),
                     1, 0, wire, row->fourth);
        bind_imported_signature(u, p, row->fifth, at_tok);
        if (u->error) return;
    }
}

static void check_interfaces(RxcUnit *u) {
    size_t i;
    for (i = 1; i <= u->nimpls; i++) {
        const char *owner = u->impls[i].owner;
        const char *contract = u->impls[i].contract;
        size_t at = u->impls[i].decl_tok;
        int p = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "members:%s", contract));
        while (p > 0) {
            const RxcProc *mp = &u->procs[p];
            char *key = rxc_arena_printf(&u->arena, "p:%s:%s", owner, mp->name);
            int q = rxc_map_get(&u->index, key);
            if (!mp->is_abstract) {
                if (q > 0) {
                    rxc_unit_fail(u, at, rxc_arena_printf(&u->arena,
                                  "TYPE: cannot override final method %s", mp->name));
                    return;
                }
                rxc_map_put(&u->index, key, p);
            } else {
                int bad;
                if (q <= 0) {
                    rxc_unit_fail(u, at, rxc_arena_printf(&u->arena,
                                  "TYPE: missing implementation %s", mp->name));
                    return;
                }
                bad = (mp->role != u->procs[q].role) || !same_formals(u, (size_t)p, (size_t)q);
                if (mp->role != RXC_ROLE_FACTORY && strcmp(mp->result, u->procs[q].result) != 0) {
                    if (!rxc_unit_implements(u, u->procs[q].result, mp->result)) bad = 1;
                }
                if (bad) {
                    rxc_unit_fail(u, at, rxc_arena_printf(&u->arena,
                                  "TYPE: incompatible implementation %s", mp->name));
                    return;
                }
            }
            p = mp->next_iface_member;
        }
    }
}

static void bind_globals(RxcUnit *u) {
    size_t i, p;
    int phase;
    for (i = 1; i <= u->npublics; i++) {
        const char *name = u->publics[i];
        if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "p::%s", name)) > 0 ||
            rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "p:%s:%s", "", name)) > 0 ||
            rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "type:.%s", name)) > 0 ||
            rxc_unit_shared_constant(u, name) > 0) {
            continue;
        }
        rxc_unit_register_global(u, name, "", "", "");
    }
    if (u->nglobals == 0) return;

    /* Type initializers before other procedures regardless of lexical order */
    for (phase = 1; phase <= 2; phase++) {
        for (p = 1; p <= u->nbodies; p++) {
            int is_init = (u->procs[p].role == RXC_ROLE_INIT);
            size_t t;
            if (is_init != (phase == 1)) continue;
            t = u->procs[p].body_tok;
            while (t < u->procs[p].stop_tok) {
                const char *vname = tok_text(u, t);
                size_t end_t = u->tokens[t].end_clause;
                if (strcmp(tok_text(u, t + 1u), "=") == 0) {
                    int gid = rxc_unit_global_id(u, p, vname);
                    if (gid >= 0 && u->globals[gid + 1].type[0] == '\0') {
                        const char *val_t = infer_span(u, t + 2u, end_t);
                        if (tok_kind(u, t + 2u) == RXC_TK_ID && strcmp(tok_text(u, t + 3u), "[") == 0) {
                            const char *arr_t = rxc_unit_global_type(u, p, tok_text(u, t + 2u));
                            size_t alen = strlen(arr_t);
                            if (alen > 2u && strcmp(arr_t + alen - 2u, "[]") == 0) {
                                val_t = rxc_arena_strndup(&u->arena, arr_t, alen - 2u);
                            }
                        }
                        u->globals[gid + 1].type = rxc_arena_strdup(&u->arena, val_t);
                    }
                }
                t = end_t + 1u;
            }
        }
    }

    for (i = 1; i <= u->nglobals; i++) {
        const char *fqn = u->globals[i].fq_name;
        const char *dot = strchr(fqn, '.');
        const char *short_n = dot ? dot + 1 : fqn;
        char *self_fqn = rxc_arena_printf(&u->arena, "%s.%s", u->module, short_n);
        if (u->globals[i].type[0] == '\0') u->globals[i].type = ".string";
        if (rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "public:%s", short_n)) > 0 ||
            strcmp(fqn, self_fqn) != 0) {
            rxc_unit_meta_line(u, rxc_arena_printf(&u->arena, "g%u .expose=%s",
                                                   (unsigned)(i - 1u), fqn));
        }
        if (u->globals[i].wire_type[0] == '\0') {
            u->globals[i].wire_type = rxc_unit_wiretype_of(u, u->globals[i].type);
        }
        if (i > 1u) rxc_buf_append_ch(&u->reg_meta_buf, '\n');
        rxc_buf_printf(&u->reg_meta_buf, "   .meta %s=\"b\" %s g%u",
                       rxc_quote_arena(&u->arena, fqn),
                       rxc_quote_arena(&u->arena, u->globals[i].wire_type),
                       (unsigned)(i - 1u));
    }
}

static void emit_import_dependency(RxcUnit *u, size_t p) {
    char *ukey = rxc_arena_printf(&u->arena, "used:%u", (unsigned)p);
    int task_at;
    const RxcProc *pr = &u->procs[p];
    if (rxc_map_get(&u->index, ukey) > 0) return;
    task_at = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "task:%s", pr->identity));
    if (task_at > 0) {
        rxc_unit_fail(u, (size_t)task_at, "PROFILE: task target is outside Level B");
        return;
    }
    rxc_map_put(&u->index, ukey, 1);
    rxc_unit_meta_line(u, rxc_arena_printf(&u->arena, "%s() .expose=%s", pr->symbol, pr->identity));
    rxc_unit_meta_line(u, rxc_arena_printf(&u->arena, ".meta %s=\"b\" %s %s() %s",
                       rxc_quote_arena(&u->arena, pr->identity),
                       rxc_quote_arena(&u->arena, pr->wire_result),
                       pr->symbol,
                       rxc_quote_arena(&u->arena, pr->wire_args)));
    if (pr->native_prov && pr->native_prov[0] != '\0') {
        const char *opt = pr->prov_required ? ".provider" : ".provider.optional";
        rxc_unit_meta_line(u, rxc_arena_printf(&u->arena, ".meta %s=%s %s",
                           rxc_quote_arena(&u->arena, pr->identity),
                           rxc_quote_arena(&u->arena, opt),
                           rxc_quote_arena(&u->arena, pr->native_prov)));
    }
}

int rxc_unit_lookup_proc(RxcUnit *u, const char *name, const char *owner) {
    const char *ao = (owner && owner[0]) ? rxc_unit_actualtype(u, owner, "") : "";
    int p = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "p:%s:%s", ao, name));
    if (p == 0 && ao[0] == '\0' && strstr(name, "..") != NULL) {
        p = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "p::%s", name));
    }
    return p;
}

size_t rxc_unit_resolve_arity(RxcUnit *u, const char *name, const char *owner, int call_arity) {
    int p = rxc_unit_lookup_proc(u, name, owner);
    (void)call_arity;
    if (p < 0) {
        rxc_unit_fail(u, 0, rxc_arena_printf(&u->arena, "BIND: ambiguous callable %s", name));
        return 0;
    }
    if (p == 0) return 0;

    if (u->procs[p].is_abstract && u->procs[p].role == RXC_ROLE_FACTORY) {
        char *ukey = rxc_arena_printf(&u->arena, "used:%d", p);
        if (rxc_map_get(&u->index, ukey) == 0) {
            int edge = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "candidates:%s", u->procs[p].owner));
            rxc_map_put(&u->index, ukey, 1);
            while (edge > 0) {
                const char *ccls = u->cands[edge].candidate_class;
                int q = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "p:%s:%s", ccls, name));
                if (q > 0 && u->procs[q].is_external && u->procs[q].role == RXC_ROLE_FACTORY &&
                    u->procs[q].native_prov[0] != '\0') {
                    emit_import_dependency(u, (size_t)q);
                }
                edge = u->cands[edge].next_edge;
            }
        }
    } else if (u->procs[p].is_external && !u->procs[p].is_abstract) {
        emit_import_dependency(u, (size_t)p);
    }

    if (u->error) return 0;
    return (size_t)p;
}

size_t rxc_unit_resolve(RxcUnit *u, const char *name, const char *owner) {
    return rxc_unit_resolve_arity(u, name, owner, -1);
}

static int is_stmt_keyword_boot(const char *w) {
    static const char *const kws[] = {
        "return", "nop", "say", "call", "assembler", "numeric", "parse",
        "append", "insert", "remove", "clear", "signal", "address",
        "if", "then", "else", "select", "when", "otherwise",
        "do", "loop", "end", "on", "leave", "iterate", "arg", "constant",
        "exit", "task", "interpret", "exitcompiler", "procedure",
        "pull", "push", "queue", "drop", "trace"
    };
    size_t i;
    for (i = 0u; i < sizeof(kws) / sizeof(kws[0]); i++) {
        if (strcmp(w, kws[i]) == 0) return 1;
    }
    return 0;
}

int rxc_boot_bind(RxcUnit *u) {
    RxcImportTable imp;
    size_t *needs = NULL;
    size_t nneeds = 0, cap_needs = 0;
    size_t *matches = NULL;
    size_t nmatches = 0, cap_matches = 0;
    size_t implicit_addr = 0;
    int need_rxfnsb = 0;
    int numeric_mode_seen = 0;
    size_t own_tok = 0;
    size_t previous = 0;
    const char *owner = "";
    size_t c, i;
    int abstract_phase;

    if (u->nclauses == 0 || u->clauses[1].kind != RXC_CL_OPTIONS ||
        strcmp(tok_text(u, 2u), "levelb") != 0) {
        rxc_unit_fail(u, 1u, "PROFILE: expected OPTIONS LEVELB");
        return 0;
    }

    rxc_imports_init(&imp, &u->arena, u->source_path, u->source_dir,
                     u->source_roots, u->import_rxas);

    for (c = 1; c <= u->nclauses; c++) {
        size_t first = u->clauses[c].first_tok;
        size_t last = u->tokens[first].end_clause;
        const char *head = tok_text(u, first);
        RxcClauseKind ck = u->clauses[c].kind;

        if (ck == RXC_CL_OPTIONS) {
            if (c != 1u) {
                rxc_unit_fail(u, first, "PROFILE: OPTIONS must be first");
                goto cleanup;
            }
            for (i = first + 1u; i < last; i++) {
                const char *opt = tok_text(u, i);
                if (strcmp(opt, "levelb") == 0 || strcmp(opt, "srcmap") == 0 ||
                    strcmp(opt, "comments_dash") == 0 || strcmp(opt, "comments_nodash") == 0 ||
                    strcmp(opt, "comments_slash") == 0 || strcmp(opt, "comments_noslash") == 0 ||
                    strcmp(opt, "comments_hash") == 0 || strcmp(opt, "comments_nohash") == 0 ||
                    strcmp(opt, "comments_classic") == 0 ||
                    strcmp(opt, "comments_nested") == 0 || strcmp(opt, "comments_nonested") == 0) {
                    /* ok */
                } else if (strcmp(opt, "floats_binary") == 0) {
                    if (u->float_mode == 1) {
                        rxc_unit_fail(u, i, "PROFILE: conflicting float options");
                        goto cleanup;
                    }
                    u->float_mode = 2;
                    u->floats_decimal = 0;
                } else if (strcmp(opt, "floats_decimal") == 0) {
                    if (u->float_mode == 2) {
                        rxc_unit_fail(u, i, "PROFILE: conflicting float options");
                        goto cleanup;
                    }
                    u->float_mode = 1;
                    u->floats_decimal = 1;
                } else if (strcmp(opt, "numeric_common") == 0) {
                    if (numeric_mode_seen == 2) {
                        rxc_unit_fail(u, i, "PROFILE: conflicting numeric options");
                        goto cleanup;
                    }
                    numeric_mode_seen = 1;
                    u->numeric_classic = 0;
                } else if (strcmp(opt, "numeric_classic") == 0) {
                    if (numeric_mode_seen == 1) {
                        rxc_unit_fail(u, i, "PROFILE: conflicting numeric options");
                        goto cleanup;
                    }
                    numeric_mode_seen = 2;
                    u->numeric_classic = 1;
                } else {
                    rxc_unit_fail(u, i, rxc_arena_printf(&u->arena,
                                  "PROFILE: unsupported Level B option %s", opt));
                    goto cleanup;
                }
            }
            continue;
        }

        if (ck == RXC_CL_NAMESPACE) {
            if (previous > 0 || u->ns[0] != '\0') {
                rxc_unit_fail(u, first, "BIND: misplaced NAMESPACE");
                goto cleanup;
            }
            u->ns = tok_text(u, first + 1u);
            u->module = u->ns;
            if ((u->import_roots && u->import_roots[0]) ||
                (u->source_roots && u->source_roots[0]) ||
                (u->source_dir && u->source_dir[0])) {
                own_tok = first + 1u;
            }
            for (i = first + 3u; i < last; i++) {
                const char *pub = tok_text(u, i);
                rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "public:%s", pub), (int)i);
                if (u->npublics + 2u > u->cap_publics) {
                    size_t ncap = u->cap_publics ? u->cap_publics * 2u : 16u;
                    const char **np = (const char **)realloc(u->publics, ncap * sizeof(const char *));
                    if (!np) RX_PANIC_OOM("rxc_boot_bind", ncap, "publics");
                    u->publics = np;
                    u->cap_publics = ncap;
                }
                u->publics[++u->npublics] = pub;
            }
            continue;
        }

        if (ck == RXC_CL_IMPORT) {
            const char *ins = tok_text(u, first + 1u);
            if (previous > 0) {
                rxc_unit_fail(u, first, "BIND: misplaced IMPORT");
                goto cleanup;
            }
            if (nneeds + 2u > cap_needs) {
                size_t ncap = cap_needs ? cap_needs * 2u : 16u;
                size_t *nn = (size_t *)realloc(needs, ncap * sizeof(size_t));
                if (!nn) RX_PANIC_OOM("rxc_boot_bind", ncap, "needs");
                needs = nn;
                cap_needs = ncap;
            }
            needs[++nneeds] = first + 1u;
            rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "import:%s", ins), (int)(first + 1u));
            rxc_imports_want(&imp, ins);
            continue;
        }

        if (ck == RXC_CL_CLASS || ck == RXC_CL_INTERFACE) {
            owner = rxc_unit_classref(u, rxc_arena_printf(&u->arena, "%s.%s", u->module, head));
            register_class(u, owner, ck == RXC_CL_INTERFACE ? 1 : 0, first);
        } else if (ck == RXC_CL_ROUTINE) {
            const char *rstr = tok_text(u, first + 2u);
            if (strcmp(rstr, "procedure") == 0 || strcmp(rstr, "initialiser") == 0) {
                owner = "";
            } else if (owner[0] == '\0') {
                rxc_unit_fail(u, first, rxc_arena_printf(&u->arena, "BIND: missing class for %s", rstr));
                goto cleanup;
            }
            if (strcmp(rstr, "match") == 0) {
                if (rxc_unit_is_iface(u, owner)) {
                    rxc_unit_fail(u, first, "TYPE: match requires a concrete class");
                    goto cleanup;
                }
                if (nmatches + 2u > cap_matches) {
                    size_t ncap = cap_matches ? cap_matches * 2u : 16u;
                    size_t *nm = (size_t *)realloc(matches, ncap * sizeof(size_t));
                    if (!nm) RX_PANIC_OOM("rxc_boot_bind", ncap, "matches");
                    matches = nm;
                    cap_matches = ncap;
                }
                matches[++nmatches] = c;
            }
            if (strcmp(head, "*") == 0 && strcmp(rstr, "factory") != 0 && strcmp(rstr, "match") != 0) {
                rxc_unit_fail(u, first, "BIND: invalid routine name");
                goto cleanup;
            }
        } else {
            if (strcmp(tok_text(u, first + 1u), "=") != 0) {
                if (strcmp(head, "task") == 0 || strcmp(head, "interpret") == 0 ||
                    strcmp(head, "exitcompiler") == 0) {
                    rxc_unit_fail(u, first, rxc_arena_printf(&u->arena, "PROFILE: %s is outside Level B", head));
                    goto cleanup;
                }
                for (i = first; i < last; i++) {
                    if (u->tokens[i].kind == RXC_TK_ID && strcmp(tok_text(u, i), "signal") == 0) {
                        need_rxfnsb = 1;
                        break;
                    }
                }
            }
            if (implicit_addr == 0) {
                size_t st = first;
                while (st < last) {
                    const char *skw = tok_text(u, st);
                    if (strcmp(skw, "else") == 0 || strcmp(skw, "otherwise") == 0) {
                        st++;
                        continue;
                    }
                    if (strcmp(skw, "if") == 0 || strcmp(skw, "when") == 0) {
                        size_t sth = 0, scur = st + 1u;
                        while (scur < last) {
                            if (strcmp(tok_text(u, scur), "then") == 0) { sth = scur; break; }
                            if (u->tokens[scur].paired > scur) scur = u->tokens[scur].paired;
                            scur++;
                        }
                        if (sth == 0) { st = last; break; }
                        st = sth + 1u;
                        continue;
                    }
                    break;
                }
                if (st < last) {
                    const char *sh = tok_text(u, st);
                    RxcTokKind sk = tok_kind(u, st);
                    int need_addr = 0;
                    if (strcmp(sh, "address") == 0 && strcmp(tok_text(u, st + 1u), "=") != 0) {
                        need_addr = 1;
                    } else if (sk == RXC_TK_STRING || sk == RXC_TK_NUMBER || strcmp(sh, "(") == 0) {
                        need_addr = 1;
                    } else if (sk == RXC_TK_ID && !is_stmt_keyword_boot(sh)) {
                        size_t si = st + 1u;
                        while (si < last) {
                            if (strcmp(tok_text(u, si), "[") == 0 && u->tokens[si].paired > si) {
                                si = u->tokens[si].paired + 1u;
                            } else if (tok_text(u, si)[0] == '.') {
                                si++;
                            } else {
                                break;
                            }
                        }
                        if (strcmp(tok_text(u, si), "=") != 0 &&
                            strcmp(tok_text(u, si), "(") != 0 &&
                            !(si > st + 1u && tok_kind(u, si - 1u) == RXC_TK_TYPE && si == last)) {
                            need_addr = 1;
                        }
                    }
                    if (need_addr) {
                        implicit_addr = st;
                        rxc_map_put(&u->index, "import:_rxsysb", (int)st);
                        rxc_imports_want(&imp, "_rxsysb");
                    }
                }
            }
            if (previous > 0) continue;
            u->script_clause = c;
        }

        if (u->error) goto cleanup;
        if (previous > 0) u->clauses[previous].next_hdr = c;
        previous = c;
        u->clauses[c].scope_owner = owner;
        if (u->nheaders + 2u > u->cap_headers) {
            size_t ncap = u->cap_headers ? u->cap_headers * 2u : 32u;
            size_t *nh = (size_t *)realloc(u->headers, ncap * sizeof(size_t));
            if (!nh) RX_PANIC_OOM("rxc_boot_bind", ncap, "headers");
            u->headers = nh;
            u->cap_headers = ncap;
        }
        u->headers[++u->nheaders] = c;
    }

    if (previous == 0) {
        rxc_unit_fail(u, u->ntokens, "SYNTAX: no Level B declarations or statements");
        goto cleanup;
    }
    u->clauses[previous].next_hdr = u->nclauses + 1u;

    if (!u->header_only) {
        int soft_rxfnsb = 0;
        if (need_rxfnsb && strcmp(u->ns, "rxfnsb") != 0 &&
            u->import_roots && u->import_roots[0] != '\0' &&
            rxc_map_get(&u->index, "import:rxfnsb") == 0) {
            rxc_map_put(&u->index, "import:rxfnsb", 1);
            rxc_imports_want(&imp, "rxfnsb");
            soft_rxfnsb = 1;
        }
        if (own_tok > 0) {
            rxc_map_put(&u->index, rxc_arena_printf(&u->arena, "import:%s", u->ns), (int)own_tok);
            rxc_imports_want(&imp, u->ns);
        }
        if (nneeds > 0 || implicit_addr > 0 || own_tok > 0 || soft_rxfnsb) {
            size_t at = implicit_addr ? implicit_addr : (own_tok ? own_tok : 1u);
            if (nneeds > 0) at = needs[1];
            rxc_imports_read(&imp, u->import_roots ? u->import_roots : "");
            if (imp.error) {
                rxc_unit_fail(u, at, imp.error);
                goto cleanup;
            }
            for (i = 1; i <= nneeds; i++) {
                size_t nt = needs[i];
                if (!rxc_imports_found(&imp, tok_text(u, nt))) {
                    rxc_unit_fail(u, nt, rxc_arena_printf(&u->arena,
                                  "IMPORT: missing namespace %s", tok_text(u, nt)));
                    goto cleanup;
                }
            }
            if (implicit_addr > 0 && !rxc_imports_found(&imp, "_rxsysb")) {
                rxc_unit_fail(u, implicit_addr, "IMPORT: ADDRESS requires _rxsysb");
                goto cleanup;
            }
            for (i = 1; i <= imp.nrows; i++) {
                int tag = imp.rows[i].kind;
                if (tag == 11 || tag == 13) {
                    char *lname = rxc_arena_lower_strndup(&u->arena, imp.rows[i].name,
                                                          strlen(imp.rows[i].name));
                    register_class(u, rxc_unit_classref(u, lname), tag == 13 ? 1 : 0, 0);
                }
            }
        }
    }

    collect_shared_constants(u);
    if (u->error) goto cleanup;

    for (abstract_phase = 0; abstract_phase <= 1; abstract_phase++) {
        for (i = 1; i <= u->nheaders; i++) {
            c = u->headers[i];
            if (u->clauses[c].kind == RXC_CL_CLASS || u->clauses[c].kind == RXC_CL_INTERFACE) {
                if (!abstract_phase) bind_class_header(u, c);
            } else {
                bind_routine_header(u, c, abstract_phase);
            }
            if (u->error) goto cleanup;
        }
        if (!abstract_phase) u->nbodies = u->nprocs;
    }

    for (i = 1; i <= nmatches; i++) {
        size_t mc = matches[i];
        size_t first = u->clauses[mc].first_tok;
        const char *mname = tok_text(u, first);
        const char *sc = u->clauses[mc].scope_owner;
        int mp = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "match:%s:%s", sc, mname));
        int fp = rxc_map_get(&u->index, rxc_arena_printf(&u->arena, "p:%s:%s", sc, mname));
        if (fp <= 0 || u->procs[fp].role != RXC_ROLE_FACTORY) {
            rxc_unit_fail(u, first, rxc_arena_printf(&u->arena,
                          "TYPE: match requires a paired factory %s", mname));
            goto cleanup;
        }
        if (!same_formals(u, (size_t)mp, (size_t)fp)) {
            rxc_unit_fail(u, first, rxc_arena_printf(&u->arena,
                          "TYPE: match arguments differ from paired factory %s", mname));
            goto cleanup;
        }
    }

    if (!u->header_only) {
        bind_import_rows(u, &imp);
        if (u->error) goto cleanup;
        check_interfaces(u);
        if (u->error) goto cleanup;
    }
    bind_globals(u);

cleanup:
    free(needs);
    free(matches);
    rxc_imports_free(&imp);
    return u->error == NULL;
}
