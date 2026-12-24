/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 */

#include "rxc_boot.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int rxc_is_regular_file(const char *path) {
    struct stat st;
    if (!path || !*path) return 0;
    if (stat(path, &st) != 0) return 0;
#ifdef S_ISREG
    return S_ISREG(st.st_mode) ? 1 : 0;
#else
    return (st.st_mode & S_IFMT) == S_IFREG ? 1 : 0;
#endif
}

static int rxc_same_file_basename(const char *path_a, const char *path_b) {
    const char *ba = filename(path_a ? path_a : "");
    const char *bb = filename(path_b ? path_b : "");
    return rxc_stricmp(ba, bb) == 0;
}

void rxc_imports_init(RxcImportTable *imp, RxcArena *arena,
                      const char *primary_file, const char *primary_dir,
                      const char *source_roots, int import_rxas) {
    memset(imp, 0, sizeof(*imp));
    imp->arena = arena;
    rxc_map_init(&imp->index, arena);
    imp->primary_file = primary_file ? primary_file : "";
    imp->primary_dir = primary_dir ? primary_dir : "";
    imp->source_roots = source_roots ? source_roots : "";
    imp->import_rxas = import_rxas;
}

void rxc_imports_free(RxcImportTable *imp) {
    free(imp->wanted_ns);
    free(imp->rows);
    rxc_map_free(&imp->index);
    memset(imp, 0, sizeof(*imp));
}

void rxc_imports_want(RxcImportTable *imp, const char *ns) {
    char *low = rxc_arena_lower_strndup(imp->arena, ns, strlen(ns));
    char *key = rxc_arena_printf(imp->arena, "want:%s", low);
    if (rxc_map_get(&imp->index, key) == 0) {
        if (imp->nwanted + 2u > imp->cap_wanted) {
            size_t ncap = imp->cap_wanted ? imp->cap_wanted * 2u : 16u;
            const char **narr = (const char **)realloc(imp->wanted_ns, ncap * sizeof(const char *));
            if (!narr) RX_PANIC_OOM("rxc_imports_want", ncap, "wanted_ns");
            imp->wanted_ns = narr;
            imp->cap_wanted = ncap;
        }
        imp->nwanted++;
        imp->wanted_ns[imp->nwanted] = low;
        rxc_map_put(&imp->index, key, (int)imp->nwanted);
        imp->pending++;
    }
}

int rxc_imports_found(const RxcImportTable *imp, const char *ns) {
    char key[256];
    size_t i, n = strlen(ns);
    if (n + 7u >= sizeof(key)) return 0;
    memcpy(key, "found:", 6u);
    for (i = 0; i < n; i++) key[6u + i] = (char)rxc_ascii_lower((unsigned char)ns[i]);
    key[6u + n] = '\0';
    return rxc_map_get(&imp->index, key) > 0;
}

static void mark_ns_found(RxcImportTable *imp, const char *low_ns) {
    char *key = rxc_arena_printf(imp->arena, "found:%s", low_ns);
    if (rxc_map_get(&imp->index, key) == 0) {
        rxc_map_put(&imp->index, key, 1);
        if (imp->pending > 0) imp->pending--;
    }
}

static void add_import_row(RxcImportTable *imp, int kind, const char *ns,
                           const char *name, const char *second,
                           const char *third, const char *fourth,
                           const char *fifth, int slot) {
    if ((kind == 7 || kind == 8) && name && name[0]) {
        char *low_n = rxc_arena_lower_strndup(imp->arena, name, strlen(name));
        char *skey = rxc_arena_printf(imp->arena, "seen_callable:%d:%s", kind, low_n);
        if (rxc_map_get(&imp->index, skey) > 0) return;
        rxc_map_put(&imp->index, skey, 1);
    }
    if (imp->nrows + 2u > imp->cap_rows) {
        size_t ncap = imp->cap_rows ? imp->cap_rows * 2u : 128u;
        RxcImportRow *nrows = (RxcImportRow *)realloc(imp->rows, ncap * sizeof(RxcImportRow));
        if (!nrows) RX_PANIC_OOM("add_import_row", ncap, "import rows");
        imp->rows = nrows;
        imp->cap_rows = ncap;
    }
    imp->nrows++;
    imp->rows[imp->nrows].kind = kind;
    imp->rows[imp->nrows].ns = rxc_arena_strdup(imp->arena, ns ? ns : "");
    imp->rows[imp->nrows].name = rxc_arena_strdup(imp->arena, name ? name : "");
    imp->rows[imp->nrows].second = rxc_arena_strdup(imp->arena, second ? second : "");
    imp->rows[imp->nrows].third = rxc_arena_strdup(imp->arena, third ? third : "");
    imp->rows[imp->nrows].fourth = rxc_arena_strdup(imp->arena, fourth ? fourth : "");
    imp->rows[imp->nrows].fifth = rxc_arena_strdup(imp->arena, fifth ? fifth : "");
    imp->rows[imp->nrows].slot = slot;
}

static const char *pool_str(const module_file *m, size_t off) {
    const chameleon_constant *cc;
    const string_constant *sc;
    if (!m || !m->constant || off >= m->header.constant_size) return NULL;
    cc = (const chameleon_constant *)(m->constant + off);
    if (cc->type != STRING_CONST) return NULL;
    sc = (const string_constant *)cc;
    return sc->string;
}

/* Inspect one decoded RXBIN 008 module_file (matching llbsymbols..member) */
static void inspect_rxbin_module(RxcImportTable *imp, const module_file *m) {
    RxcMap exports;
    int empty = (m->header.instruction_size == 0);
    const char *mod_name = m->name ? m->name : "";
    int id;
    size_t visits = 0;

    typedef struct FuncDecl {
        const meta_func_constant *mf;
        const char *ns;
        const char *sym;
    } FuncDecl;
    FuncDecl *decls = NULL;
    size_t ndecls = 0, cap_decls = 0;
    size_t i;

    rxc_map_init(&exports, imp->arena);

    /* Walk EXPOSE chain */
    id = m->header.expose_head;
    while (id >= 0 && (size_t)id < m->header.constant_size) {
        const chameleon_constant *cc = (const chameleon_constant *)(m->constant + (size_t)id);
        visits++;
        if (visits > m->header.constant_size) {
            imp->error = rxc_arena_strdup(imp->arena, "IMPORT: cyclic exposure chain");
            rxc_map_free(&exports);
            return;
        }
        if (cc->type == EXPOSE_REG_CONST) {
            const expose_reg_constant *er = (const expose_reg_constant *)cc;
            rxc_map_put(&exports, rxc_arena_printf(imp->arena, "g:%s", er->index), 1);
            id = er->next;
        } else if (cc->type == EXPOSE_PROC_CONST) {
            const expose_proc_constant *ep = (const expose_proc_constant *)cc;
            int proc_val = 1 + (int)ep->procedure;
            if (!ep->imported) {
                rxc_map_put(&exports, rxc_arena_printf(imp->arena, "p:%s", ep->index), proc_val);
            } else if (empty) {
                rxc_map_put(&exports, rxc_arena_printf(imp->arena, "stub:%s", ep->index), proc_val);
            }
            id = ep->next;
        } else {
            imp->error = rxc_arena_strdup(imp->arena, "IMPORT: invalid exposure record");
            rxc_map_free(&exports);
            return;
        }
    }

    /* Walk META chain */
    id = m->header.meta_head;
    visits = 0;
    while (id >= 0 && (size_t)id < m->header.constant_size) {
        const meta_entry *me = (const meta_entry *)(m->constant + (size_t)id);
        int tag = (int)me->base.type;
        int record_off = id;
        const char *name = NULL;
        const char *dot;
        char *ns;

        visits++;
        if (visits > m->header.constant_size) {
            imp->error = rxc_arena_strdup(imp->arena, "IMPORT: cyclic metadata chain");
            free(decls);
            rxc_map_free(&exports);
            return;
        }
        id = me->next;
        if (tag != META_FUNC && tag != META_REG &&
            (tag < META_CLASS || tag > META_MEMBER) &&
            tag != META_TASK_TARGET && tag != META_PROVIDER) {
            continue;
        }

        switch (tag) {
            case META_FUNC:        name = pool_str(m, ((const meta_func_constant *)me)->symbol); break;
            case META_REG:         name = pool_str(m, ((const meta_reg_constant *)me)->symbol); break;
            case META_CLASS:       name = pool_str(m, ((const meta_class_constant *)me)->symbol); break;
            case META_ATTR:        name = pool_str(m, ((const meta_attr_constant *)me)->symbol); break;
            case META_INTERFACE:   name = pool_str(m, ((const meta_interface_constant *)me)->symbol); break;
            case META_IMPLEMENTS:  name = pool_str(m, ((const meta_implements_constant *)me)->symbol); break;
            case META_MEMBER:      name = pool_str(m, ((const meta_member_constant *)me)->owner); break;
            case META_TASK_TARGET: name = pool_str(m, ((const meta_task_target_constant *)me)->symbol); break;
            case META_PROVIDER:    name = pool_str(m, ((const meta_provider_constant *)me)->symbol); break;
            default: break;
        }
        if (!name) continue;
        dot = strchr(name, '.');
        if (!dot || dot == name) continue;
        ns = rxc_arena_lower_strndup(imp->arena, name, (size_t)(dot - name));
        if (rxc_map_get(&imp->index, rxc_arena_printf(imp->arena, "want:%s", ns)) == 0) continue;
        if (rxc_imports_found(imp, ns) &&
            rxc_map_get(&imp->index, rxc_arena_printf(imp->arena, "scan:%s", ns)) == 0) {
            continue;
        }

        if (tag == META_PROVIDER) {
            const meta_provider_constant *mp = (const meta_provider_constant *)me;
            const char *prov = pool_str(m, mp->provider);
            char *pkey;
            int claim;
            if (!prov) continue;
            if (rxc_map_get(&exports, rxc_arena_printf(imp->arena, "p:%s", name)) == 0 &&
                rxc_map_get(&exports, rxc_arena_printf(imp->arena, "stub:%s", name)) == 0) {
                continue;
            }
            pkey = rxc_arena_printf(imp->arena, "provider:%s", name);
            claim = rxc_map_get(&exports, pkey);
            if (claim > 0) {
                const meta_provider_constant *old_mp =
                    (const meta_provider_constant *)(m->constant + (size_t)(claim - 1));
                const char *old_prov = pool_str(m, old_mp->provider);
                if (old_prov && strcmp(old_prov, prov) != 0) {
                    imp->error = rxc_arena_printf(imp->arena, "IMPORT: conflicting providers for %s", name);
                    free(decls);
                    rxc_map_free(&exports);
                    return;
                }
                if ((old_mp->flags & RXBIN_PROVIDER_REQUIRED) != 0) continue;
            }
            rxc_map_put(&exports, pkey, record_off + 1);
            continue;
        }

        if (tag == META_FUNC) {
            const meta_func_constant *mf = (const meta_func_constant *)me;
            int proc_val = 1 + (int)mf->func;
            if (rxc_map_get(&exports, rxc_arena_printf(imp->arena, "p:%s", name)) != proc_val &&
                rxc_map_get(&exports, rxc_arena_printf(imp->arena, "stub:%s", name)) != proc_val) {
                continue;
            }
            if (ndecls + 1u > cap_decls) {
                size_t ncap = cap_decls ? cap_decls * 2u : 32u;
                FuncDecl *nd = (FuncDecl *)realloc(decls, ncap * sizeof(FuncDecl));
                if (!nd) RX_PANIC_OOM("inspect_rxbin_module", ncap, "decls");
                decls = nd;
                cap_decls = ncap;
            }
            decls[ndecls].mf = mf;
            decls[ndecls].ns = ns;
            decls[ndecls].sym = name;
            ndecls++;
            continue;
        }

        if (tag == META_REG) {
            const meta_reg_constant *mr = (const meta_reg_constant *)me;
            if (rxc_map_get(&exports, rxc_arena_printf(imp->arena, "g:%s", name)) == 0) continue;
            add_import_row(imp, 8, ns, name,
                           pool_str(m, mr->option), pool_str(m, mr->type), "", "", 0);
        } else if (tag == META_CLASS || tag == META_INTERFACE) {
            const meta_class_constant *mc = (const meta_class_constant *)me;
            add_import_row(imp, tag == META_CLASS ? 11 : 13, ns, name,
                           pool_str(m, mc->option), pool_str(m, mc->type), "", "", 0);
        } else if (tag == META_ATTR) {
            const meta_attr_constant *ma = (const meta_attr_constant *)me;
            add_import_row(imp, 12, ns, name,
                           pool_str(m, ma->option), pool_str(m, ma->type), "", "", (int)ma->reg);
        } else if (tag == META_IMPLEMENTS) {
            const meta_implements_constant *mi = (const meta_implements_constant *)me;
            add_import_row(imp, 14, ns, name,
                           pool_str(m, mi->interface_symbol), "", "", "", 0);
        } else if (tag == META_MEMBER) {
            const meta_member_constant *mm = (const meta_member_constant *)me;
            add_import_row(imp, 15, ns, name,
                           pool_str(m, mm->kind), pool_str(m, mm->member),
                           pool_str(m, mm->type), pool_str(m, mm->args), 0);
        } else if (tag == META_TASK_TARGET) {
            add_import_row(imp, 19, ns, name, "", "", "", "", 0);
        }
    }

    for (i = 0; i < ndecls; i++) {
        const meta_func_constant *mf = decls[i].mf;
        const char *name = decls[i].sym;
        int proc_val = 1 + (int)mf->func;
        int claim = rxc_map_get(&exports, rxc_arena_printf(imp->arena, "provider:%s", name));
        const char *prov = "";
        int flags = 0;
        if (claim > 0) {
            const meta_provider_constant *mp =
                (const meta_provider_constant *)(m->constant + (size_t)(claim - 1));
            prov = pool_str(m, mp->provider);
            if (!prov) prov = "";
            flags = (int)(mp->flags & RXBIN_PROVIDER_REQUIRED);
        }
        if (rxc_map_get(&exports, rxc_arena_printf(imp->arena, "p:%s", name)) != proc_val) {
            if (claim == 0 || strcmp(prov, mod_name) != 0) continue;
        }
        add_import_row(imp, 7, decls[i].ns, name,
                       pool_str(m, mf->option), pool_str(m, mf->type),
                       prov, pool_str(m, mf->args), flags);
    }

    free(decls);
    rxc_map_free(&exports);
}

static void inspect_rxbin_file(RxcImportTable *imp, const char *path, int required) {
    char *seen_key = rxc_arena_printf(imp->arena, "seen:%s", path);
    FILE *fp;
    rxbin_reader reader;
    module_file *mod = NULL;
    int rc;
    size_t first_row = imp->nrows + 1u;
    size_t i;

    if (rxc_map_get(&imp->index, seen_key) > 0) return;
    rxc_map_put(&imp->index, seen_key, 1);

    if (!rxc_is_regular_file(path)) {
        if (required) {
            imp->error = rxc_arena_printf(imp->arena, "IMPORT: expected a regular file %s", path);
        }
        return;
    }

    fp = platform_fopen(path, "rb");
    if (!fp) {
        imp->error = rxc_arena_printf(imp->arena, "IMPORT: cannot open %s", path);
        return;
    }

    rxbin_reader_init_file(&reader, fp);
    while ((rc = rxbin_reader_next_module(&reader, &mod)) == 0) {
        inspect_rxbin_module(imp, mod);
        free_module(mod);
        mod = NULL;
        if (imp->error) break;
    }
    if (!imp->error && rc < 0 && required) {
        const char *err = rxbin_last_error();
        imp->error = rxc_arena_printf(imp->arena, "IMPORT: %s in %s",
                                      err ? err : "invalid RXBIN 008 image", path);
    }
    rxbin_reader_close(&reader);
    fclose(fp);
    if (imp->error) return;

    for (i = first_row; i <= imp->nrows; i++) {
        mark_ns_found(imp, imp->rows[i].ns);
    }
}

/* Header-only scan of a sibling .crexx / .rexx source file (used in Stage-0 lib/rxfnsb) */
static void inspect_source_file(RxcImportTable *imp, const char *path) {
    char *seen_key = rxc_arena_printf(imp->arena, "seen_src:%s", path);
    FILE *fp;
    size_t bytes = 0;
    char *buf;
    RxcUnit sub;
    size_t c, i;
    const char *file_ns = NULL;
    size_t first_row = imp->nrows + 1u;

    if (rxc_same_file_basename(path, imp->primary_file)) return;
    if (rxc_map_get(&imp->index, seen_key) > 0) return;
    rxc_map_put(&imp->index, seen_key, 1);

    if (!rxc_is_regular_file(path)) return;
    fp = platform_fopen(path, "rb");
    if (!fp) return;
    buf = file2buf(fp, &bytes);
    fclose(fp);
    if (!buf) return;

    rxc_unit_init(&sub, (const unsigned char *)buf, bytes, filename(path), path, "");
    sub.header_only = 1;
    if (!rxc_boot_scan(&sub)) {
        rxc_unit_free(&sub);
        free(buf);
        return;
    }

    /* Check if this sibling file declares a wanted namespace */
    for (c = 1; c <= sub.nclauses; c++) {
        if (sub.clauses[c].kind == RXC_CL_OPTIONS) continue;
        if (sub.clauses[c].kind == RXC_CL_NAMESPACE) {
            size_t ft = sub.clauses[c].first_tok;
            file_ns = sub.tokens[ft + 1u].text;
        }
        break;
    }
    if (!file_ns || rxc_map_get(&imp->index, rxc_arena_printf(imp->arena, "want:%s", file_ns)) == 0) {
        rxc_unit_free(&sub);
        free(buf);
        return;
    }
    if (rxc_imports_found(imp, file_ns) &&
        rxc_map_get(&imp->index, rxc_arena_printf(imp->arena, "scan:%s", file_ns)) == 0) {
        rxc_unit_free(&sub);
        free(buf);
        return;
    }

    /* Record module stem as handled by source so --import-rxas ignores superseded stem.rxas */
    {
        const char *bn = filename(path);
        const char *dot = strrchr(bn, '.');
        size_t slen = dot ? (size_t)(dot - bn) : strlen(bn);
        char *stem = rxc_arena_lower_strndup(imp->arena, bn, slen);
        rxc_map_put(&imp->index, rxc_arena_printf(imp->arena, "src_stem:%s", stem), 1);
    }

    if (!rxc_boot_bind(&sub)) {
        imp->error = rxc_arena_printf(imp->arena, "IMPORT: %s in %s",
                                      sub.error ? sub.error : "bind failed", path);
        rxc_unit_free(&sub);
        free(buf);
        return;
    }

    /* Export public classes, interfaces, attributes, implements, members, procedures, globals */
    for (i = 1; i <= sub.nclasses; i++) {
        const char *owner = sub.classes[i].owner; /* .ns..cls */
        const char *cid = rxc_unit_classid(&sub, owner); /* ns.cls */
        const char *short_name = strrchr(cid, '.');
        short_name = short_name ? short_name + 1 : cid;
        if (!sub.classes[i].is_local) continue;
        if (rxc_map_get(&sub.index, rxc_arena_printf(&sub.arena, "public:%s", short_name)) == 0) continue;
        add_import_row(imp, sub.classes[i].is_iface ? 13 : 11, file_ns, cid, "b", ".unknown", "", "", 0);
    }
    for (i = 1; i <= sub.nimpls; i++) {
        const char *ocid = rxc_unit_classid(&sub, sub.impls[i].owner);
        const char *ccid = rxc_unit_classid(&sub, sub.impls[i].contract);
        const char *short_name = strrchr(ocid, '.');
        short_name = short_name ? short_name + 1 : ocid;
        if (rxc_map_get(&sub.index, rxc_arena_printf(&sub.arena, "public:%s", short_name)) == 0) continue;
        add_import_row(imp, 14, file_ns, ocid, ccid, "", "", "", 0);
    }
    for (i = 1; i <= sub.nattrs; i++) {
        const char *ocid = rxc_unit_classid(&sub, sub.attrs[i].owner);
        const char *short_name = strrchr(ocid, '.');
        short_name = short_name ? short_name + 1 : ocid;
        if (rxc_map_get(&sub.index, rxc_arena_printf(&sub.arena, "public:%s", short_name)) == 0) continue;
        add_import_row(imp, 12, file_ns,
                       rxc_arena_printf(imp->arena, "%s.%s", ocid, sub.attrs[i].name),
                       "b", rxc_unit_wiretype_of(&sub, sub.attrs[i].type), "", "",
                       sub.attrs[i].slot);
    }
    for (i = 1; i <= sub.nprocs; i++) {
        const RxcProc *pr = &sub.procs[i];
        if (pr->is_external) continue;
        if (pr->is_abstract && rxc_unit_is_iface(&sub, pr->owner)) {
            const char *ocid = rxc_unit_classid(&sub, pr->owner);
            const char *short_name = strrchr(ocid, '.');
            short_name = short_name ? short_name + 1 : ocid;
            if (rxc_map_get(&sub.index, rxc_arena_printf(&sub.arena, "public:%s", short_name)) > 0) {
                add_import_row(imp, 15, file_ns, ocid, rxc_role_name(pr->role),
                               pr->name, pr->wire_result, pr->wire_args, 0);
            }
            continue;
        }
        if (pr->exported && pr->exported[0] != '\0') {
            add_import_row(imp, 7, file_ns, pr->identity, "b",
                           pr->wire_result, "", pr->wire_args, 0);
            if (rxc_unit_is_iface(&sub, pr->owner)) {
                const char *ocid = rxc_unit_classid(&sub, pr->owner);
                add_import_row(imp, 15, file_ns, ocid, "method final",
                               pr->name, pr->wire_result, pr->wire_args, 0);
            }
        }
    }
    for (i = 1; i <= sub.nglobals; i++) {
        const char *fqn = sub.globals[i].fq_name;
        const char *dot = strchr(fqn, '.');
        const char *short_name = dot ? dot + 1 : fqn;
        if (rxc_map_get(&sub.index, rxc_arena_printf(&sub.arena, "public:%s", short_name)) == 0) continue;
        add_import_row(imp, 8, file_ns, fqn, "b",
                       sub.globals[i].wire_type[0] ? sub.globals[i].wire_type : ".string",
                       "", "", 0);
    }

    for (i = first_row; i <= imp->nrows; i++) {
        mark_ns_found(imp, imp->rows[i].ns);
    }

    rxc_unit_free(&sub);
    free(buf);
}

/* Lightweight .rxas contract scanner for --import-rxas (lib/rxfnsb/rxas/) */
static const char *parse_rxas_quoted(RxcArena *a, const char **cursor) {
    const char *p = *cursor;
    RxcBuf b;
    char *res;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') return NULL;
    p++;
    rxc_buf_init(&b);
    while (*p && *p != '"' && *p != '\n' && *p != '\r') {
        if (*p == '\\' && p[1]) {
            p++;
            switch (*p) {
                case 'n': rxc_buf_append_ch(&b, '\n'); break;
                case 'r': rxc_buf_append_ch(&b, '\r'); break;
                case 't': rxc_buf_append_ch(&b, '\t'); break;
                case '"': rxc_buf_append_ch(&b, '"'); break;
                case '\\': rxc_buf_append_ch(&b, '\\'); break;
                default: rxc_buf_append_ch(&b, *p); break;
            }
            p++;
        } else {
            rxc_buf_append_ch(&b, *p++);
        }
    }
    if (*p != '"') {
        rxc_buf_free(&b);
        return NULL;
    }
    *cursor = p + 1;
    res = rxc_arena_strndup(a, b.data ? b.data : "", b.len);
    rxc_buf_free(&b);
    return res;
}

static void inspect_rxas_file(RxcImportTable *imp, const char *path) {
    const char *bn = filename(path);
    const char *ext = strrchr(bn, '.');
    size_t slen = ext ? (size_t)(ext - bn) : strlen(bn);
    char *stem = rxc_arena_lower_strndup(imp->arena, bn, slen);
    char *seen_key = rxc_arena_printf(imp->arena, "seen_rxas:%s", path);
    FILE *fp;
    size_t bytes = 0;
    char *buf;
    RxcMap exposed;
    size_t i = 0;
    size_t first_row = imp->nrows + 1u;

    /* Sibling .crexx definitions take precedence over legacy .rxas files of the same stem */
    if (rxc_map_get(&imp->index, rxc_arena_printf(imp->arena, "src_stem:%s", stem)) > 0) return;
    if (rxc_map_get(&imp->index, seen_key) > 0) return;
    rxc_map_put(&imp->index, seen_key, 1);

    fp = platform_fopen(path, "rb");
    if (!fp) return;
    buf = file2buf(fp, &bytes);
    fclose(fp);
    if (!buf) return;

    /* Strip block comments in-place preserving newlines */
    while (i < bytes) {
        if (buf[i] == '"' || buf[i] == '\'') {
            char q = buf[i++];
            while (i < bytes && buf[i] != q && buf[i] != '\n') {
                if (buf[i] == '\\' && i + 1u < bytes) i += 2u;
                else i++;
            }
            if (i < bytes && buf[i] == q) i++;
        } else if (i + 1u < bytes && buf[i] == '/' && buf[i + 1u] == '*') {
            buf[i] = ' '; buf[i + 1u] = ' '; i += 2u;
            while (i + 1u < bytes && !(buf[i] == '*' && buf[i + 1u] == '/')) {
                if (buf[i] != '\n' && buf[i] != '\r') buf[i] = ' ';
                i++;
            }
            if (i + 1u < bytes) { buf[i] = ' '; buf[i + 1u] = ' '; i += 2u; }
        } else {
            i++;
        }
    }

    rxc_map_init(&exposed, imp->arena);
    {
        char *line = buf;
        while (*line) {
            char *eol = line;
            const char *p;
            while (*eol && *eol != '\n' && *eol != '\r') eol++;
            if (*eol) {
                char ch = *eol;
                *eol = '\0';
                eol++;
                if (ch == '\r' && *eol == '\n') eol++;
            }
            p = line;
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '\0' || *p == '*') {
                line = eol;
                continue;
            }
            /* Check for .expose=<fqn> */
            {
                const char *exp = strstr(p, ".expose=");
                if (!exp) exp = strstr(p, ".EXPOSE=");
                if (exp) {
                    const char *fs = exp + 8;
                    const char *fe = fs;
                    while (*fe && *fe != ' ' && *fe != '\t') fe++;
                    if (fe > fs) {
                        char *fqn = rxc_arena_strndup(imp->arena, fs, (size_t)(fe - fs));
                        rxc_map_put(&exposed, fqn, 1);
                    }
                }
            }
            /* Check for .meta "<fqn>"="b" "<ret>" <sym>[()] ["<args>"] */
            if (rxc_strnicmp(p, ".meta", 5u) == 0 && (p[5] == ' ' || p[5] == '\t')) {
                const char *cur = p + 5;
                const char *fqn = parse_rxas_quoted(imp->arena, &cur);
                if (fqn && rxc_map_get(&exposed, fqn) > 0) {
                    const char *dot = strchr(fqn, '.');
                    if (dot && dot > fqn) {
                        char *ns = rxc_arena_lower_strndup(imp->arena, fqn, (size_t)(dot - fqn));
                        if (rxc_map_get(&imp->index, rxc_arena_printf(imp->arena, "want:%s", ns)) > 0) {
                            while (*cur == ' ' || *cur == '\t') cur++;
                            if (*cur == '=') {
                                const char *opt;
                                const char *ret_t;
                                cur++;
                                opt = parse_rxas_quoted(imp->arena, &cur);
                                ret_t = opt ? parse_rxas_quoted(imp->arena, &cur) : NULL;
                                if (opt && strcmp(opt, "b") == 0 && ret_t) {
                                    const char *sym_s;
                                    const char *sym_e;
                                    while (*cur == ' ' || *cur == '\t') cur++;
                                    sym_s = cur;
                                    while (*cur && *cur != ' ' && *cur != '\t') cur++;
                                    sym_e = cur;
                                    if (sym_e >= sym_s + 2 && sym_e[-2] == '(' && sym_e[-1] == ')') {
                                        const char *args = parse_rxas_quoted(imp->arena, &cur);
                                        add_import_row(imp, 7, ns, fqn, "b", ret_t, "", args ? args : "", 0);
                                    } else if (sym_e > sym_s && (sym_s[0] == 'g' || sym_s[0] == 'G')) {
                                        add_import_row(imp, 8, ns, fqn, "b", ret_t, "", "", 0);
                                    }
                                }
                            }
                        }
                    }
                }
            }
            line = eol;
        }
    }

    for (i = first_row; i <= imp->nrows; i++) {
        mark_ns_found(imp, imp->rows[i].ns);
    }

    rxc_map_free(&exposed);
    free(buf);
}

static int cmp_cstr_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static char **list_sorted_dir(RxcArena *a, const char *dir,
                              const char *const *exts, size_t nexts,
                              size_t *out_count) {
    char **list = NULL;
    size_t n = 0, cap = 0, e;

    *out_count = 0;
    if (!dir || !*dir) return NULL;
    for (e = 0; e < nexts; e++) {
        void *dptr = NULL;
        char *entry;
        errno = 0;
        entry = dirfstfl(dir, NULL, (char *)exts[e], &dptr);
        while (entry) {
            if (strcmp(entry, ".") != 0 && strcmp(entry, "..") != 0) {
                if (n + 1u > cap) {
                    size_t ncap = cap ? cap * 2u : 32u;
                    char **nlist = (char **)realloc(list, ncap * sizeof(char *));
                    if (!nlist) RX_PANIC_OOM("list_sorted_dir", ncap, "dir list");
                    list = nlist;
                    cap = ncap;
                }
                list[n++] = rxc_arena_strdup(a, entry);
            }
            entry = dirnxtfl(&dptr);
        }
        dirclose(&dptr);
    }
    if (n > 1u) qsort(list, n, sizeof(char *), cmp_cstr_ptr);
    *out_count = n;
    return list;
}

static void scan_source_directory(RxcImportTable *imp, const char *dir) {
    static const char *const src_exts[2] = { "crexx", "rexx" };
    size_t count = 0, i;
    char **entries;
    if (!dir || !*dir || imp->pending == 0) return;
    entries = list_sorted_dir(imp->arena, dir, src_exts, 2u, &count);
    if (count == 0) {
        free(entries);
        return;
    }
    for (i = 1; i <= imp->nwanted; i++) {
        const char *ns = imp->wanted_ns[i];
        rxc_map_put(&imp->index, rxc_arena_printf(imp->arena, "scan:%s", ns),
                    rxc_imports_found(imp, ns) ? 0 : 1);
    }
    for (i = 0; i < count && !imp->error; i++) {
        const char *e = entries[i];
        size_t elen = strlen(e);
        if ((elen > 6u && rxc_stricmp(e + elen - 6u, ".crexx") == 0) ||
            (elen > 5u && rxc_stricmp(e + elen - 5u, ".rexx") == 0)) {
            char *full = rxc_arena_printf(imp->arena, "%s/%s", dir, e);
            inspect_source_file(imp, full);
        }
    }
    for (i = 1; i <= imp->nwanted; i++) {
        rxc_map_put(&imp->index, rxc_arena_printf(imp->arena, "scan:%s", imp->wanted_ns[i]), 0);
    }
    free(entries);
}

static const char *preferred_package_for_ns(const char *ns) {
    if (strcmp(ns, "rxfnsb") == 0 || strcmp(ns, "_rxsysb") == 0) return "library";
    if (strcmp(ns, "llrxasassemble") == 0 || strcmp(ns, "llrxasinput") == 0 ||
        strcmp(ns, "llrxasrecords") == 0 || strcmp(ns, "llrxasprojection") == 0 ||
        strcmp(ns, "llrxasgrammar") == 0) return "rxfnsl-rxas-assemble";
    if (strncmp(ns, "llrx", 4u) == 0) return "rxfnsl-rxas";
    if (strcmp(ns, "llirgraph") == 0 || strcmp(ns, "llireffects") == 0 ||
        strcmp(ns, "llirinline") == 0) return "rxfnsl-analysis";
    if (strncmp(ns, "ll", 2u) == 0) return "rxfnsl";
    return ns;
}

static void scan_binary_directory(RxcImportTable *imp, const char *dir) {
    static const char *const bin_exts[3] = { "rxbin", "rxplugin", "rxas" };
    size_t count = 0, i;
    char **entries;
    if (!dir || !*dir || (imp->pending == 0 && !imp->import_rxas)) return;
    entries = list_sorted_dir(imp->arena, dir, bin_exts, imp->import_rxas ? 3u : 2u, &count);
    if (count == 0) {
        free(entries);
        return;
    }

    for (i = 0; i < count; i++) {
        char *low_e = rxc_arena_lower_strndup(imp->arena, entries[i], strlen(entries[i]));
        rxc_map_put(&imp->index, rxc_arena_printf(imp->arena, "path:%s/%s", dir, low_e), (int)(i + 1u));
    }

    /* 1. Fast preferred package lookup per wanted namespace */
    for (i = 1; i <= imp->nwanted && !imp->error; i++) {
        const char *ns = imp->wanted_ns[i];
        const char *pref = preferred_package_for_ns(ns);
        int choice;
        if (rxc_imports_found(imp, ns)) continue;
        for (choice = 1; choice <= 2; choice++) {
            const char *cand = (choice == 1) ? ns : pref;
            int at = rxc_map_get(&imp->index,
                                 rxc_arena_printf(imp->arena, "path:%s/%s.rxbin", dir, cand));
            if (at > 0) {
                inspect_rxbin_file(imp, rxc_arena_printf(imp->arena, "%s/%s", dir, entries[at - 1]), 1);
                if (imp->error) { free(entries); return; }
                if (rxc_imports_found(imp, ns)) break;
            }
        }
    }

    if (imp->pending == 0 && !imp->import_rxas) {
        free(entries);
        return;
    }

    /* 2. Full directory scan for multi-module / renamed RXBIN packages (and .rxas if --import-rxas) */
    for (i = 1; i <= imp->nwanted; i++) {
        const char *ns = imp->wanted_ns[i];
        rxc_map_put(&imp->index, rxc_arena_printf(imp->arena, "scan:%s", ns),
                    rxc_imports_found(imp, ns) ? 0 : 1);
    }

    for (i = 0; i < count && !imp->error; i++) {
        const char *e = entries[i];
        size_t elen = strlen(e);
        if (elen > 6u && rxc_stricmp(e + elen - 6u, ".rxbin") == 0) {
            inspect_rxbin_file(imp, rxc_arena_printf(imp->arena, "%s/%s", dir, e), 0);
        } else if (elen > 9u && rxc_stricmp(e + elen - 9u, ".rxplugin") == 0) {
            /* If an import root staged <name>.rxplugin (e.g. Stage-1 langtools staging bin/rxfs.rxplugin),
             * resolve its pure RXBIN 008 declaration contract from contracts/<name>.rxbin! */
            char *stem = rxc_arena_strndup(imp->arena, e, elen - 9u);
            char *c1 = rxc_arena_printf(imp->arena, "%s/contracts/%s.rxbin", dir, stem);
            if (rxc_is_regular_file(c1)) {
                inspect_rxbin_file(imp, c1, 0);
            } else {
                /* Also check build-root bin/contracts/<stem>.rxbin when staged into a subdir */
                const char *p = dir;
                const char *found_bin = NULL;
                while ((p = strstr(p, "/stage0/")) != NULL) { found_bin = p; p += 8; }
                if (!found_bin) {
                    p = dir;
                    while ((p = strstr(p, "/langtools/")) != NULL) { found_bin = p; p += 11; }
                }
                if (!found_bin) {
                    p = dir;
                    while ((p = strstr(p, "/research/")) != NULL) { found_bin = p; p += 10; }
                }
                if (found_bin) {
                    char *broot = rxc_arena_strndup(imp->arena, dir, (size_t)(found_bin - dir));
                    char *c2 = rxc_arena_printf(imp->arena, "%s/bin/contracts/%s.rxbin", broot, stem);
                    if (rxc_is_regular_file(c2)) inspect_rxbin_file(imp, c2, 0);
                }
            }
        } else if (imp->import_rxas && elen > 5u && rxc_stricmp(e + elen - 5u, ".rxas") == 0) {
            inspect_rxas_file(imp, rxc_arena_printf(imp->arena, "%s/%s", dir, e));
        }
    }

    for (i = 1; i <= imp->nwanted; i++) {
        rxc_map_put(&imp->index, rxc_arena_printf(imp->arena, "scan:%s", imp->wanted_ns[i]), 0);
    }

    free(entries);
}

static void scan_semicolon_list(RxcImportTable *imp, const char *roots, int is_source) {
    const char *p = roots ? roots : "";
    while (*p && (imp->pending > 0 || (!is_source && imp->import_rxas)) && !imp->error) {
        const char *semi = strchr(p, ';');
        size_t len = semi ? (size_t)(semi - p) : strlen(p);
        if (len > 0) {
            char *dir = rxc_arena_strndup(imp->arena, p, len);
            if (is_source) {
                scan_source_directory(imp, dir);
            } else {
                scan_binary_directory(imp, dir);
                if (imp->pending > 0 && !imp->error) {
                    /* Also check <dir>/contracts if present */
                    scan_binary_directory(imp, rxc_arena_printf(imp->arena, "%s/contracts", dir));
                }
            }
        }
        if (!semi) break;
        p = semi + 1;
    }
}

void rxc_imports_read(RxcImportTable *imp, const char *roots) {
    /* 1. Explicit -s source roots + primary source directory (Stage-1 priority over --import-rxas) */
    if (imp->source_roots && imp->source_roots[0]) {
        scan_semicolon_list(imp, imp->source_roots, 1);
        if (imp->error || (imp->pending == 0 && !imp->import_rxas)) return;
    }
    if (imp->primary_dir && imp->primary_dir[0]) {
        scan_source_directory(imp, imp->primary_dir);
        if (imp->error || (imp->pending == 0 && !imp->import_rxas)) return;
    }
    /* 2. Explicit -i binary (and --import-rxas) roots */
    scan_semicolon_list(imp, roots, 0);
}
