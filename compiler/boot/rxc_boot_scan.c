/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 */

#include "rxc_boot.h"
#include <stdlib.h>
#include <string.h>

typedef struct RxcRawTok {
    int sym;        /* 1=id, 2=num, 3=str, 4=sep, 5=type, 6=pres, 7=op, 8='(', 9=')', 10='[', 11=']' */
    size_t first;
    size_t last;
} RxcRawTok;

typedef struct RxcRawVec {
    RxcRawTok *items;
    size_t len;
    size_t cap;
} RxcRawVec;

static void raw_push(RxcRawVec *v, int sym, size_t first, size_t last) {
    if (v->len + 1u > v->cap) {
        size_t ncap = v->cap ? v->cap * 2u : 256u;
        RxcRawTok *nitems = (RxcRawTok *)realloc(v->items, ncap * sizeof(RxcRawTok));
        if (!nitems) RX_PANIC_OOM("raw_push", ncap, "rxc-boot raw tokens");
        v->items = nitems;
        v->cap = ncap;
    }
    v->items[v->len].sym = sym;
    v->items[v->len].first = first;
    v->items[v->len].last = last;
    v->len++;
}

static inline int rxc_is_ascii_id_start(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           c == '_' || c == '!' || c == '#' || c == '$' || c == '@';
}

static inline int rxc_is_ascii_id_cont(unsigned char c) {
    return rxc_is_ascii_id_start(c) || rxc_is_digit(c) || c == '?';
}

static size_t match_name(const unsigned char *s, size_t len, size_t at) {
    size_t p = at;
    if (p >= len || !rxc_is_ascii_id_start(s[p])) return 0;
    p++;
    while (p < len && rxc_is_ascii_id_cont(s[p])) p++;
    return p - at;
}

static size_t match_qualified(const unsigned char *s, size_t len, size_t at) {
    size_t n = match_name(s, len, at);
    size_t p;
    if (n == 0) return 0;
    p = at + n;
    while (p + 2u < len &&
           ((s[p] == '.' && s[p + 1u] == '.') || (s[p] == ':' && s[p + 1u] == ':'))) {
        size_t seg = match_name(s, len, p + 2u);
        if (seg == 0) break;
        p += 2u + seg;
    }
    return p - at;
}

static size_t match_number(const unsigned char *s, size_t len, size_t at) {
    size_t p = at;
    /* Hex literal: 0[xX][0-9a-fA-F]+ */
    if (p + 2u < len && s[p] == '0' && (s[p + 1u] == 'x' || s[p + 1u] == 'X') &&
        rxc_is_hex(s[p + 2u])) {
        p += 3u;
        while (p < len && rxc_is_hex(s[p])) p++;
        return p - at;
    }
    /* Decimal / float: (digit+ ('.' digit*)? | '.' digit+) ([eE][+-]?digit+)? [dD]? */
    if (p < len && rxc_is_digit(s[p])) {
        while (p < len && rxc_is_digit(s[p])) p++;
        if (p < len && s[p] == '.') {
            /* Check if '..' qualified separator? Numbers cannot have '..', wait: '1..2' isn't valid Rexx,
             * in levelb.rxl digit+ ("." digit*)? greedily consumes a single '.' followed by digits */
            p++;
            while (p < len && rxc_is_digit(s[p])) p++;
        }
    } else if (p + 1u < len && s[p] == '.' && rxc_is_digit(s[p + 1u])) {
        p += 2u;
        while (p < len && rxc_is_digit(s[p])) p++;
    } else {
        return 0;
    }
    if (p < len && (s[p] == 'e' || s[p] == 'E')) {
        size_t e = p + 1u;
        if (e < len && (s[e] == '+' || s[e] == '-')) e++;
        if (e < len && rxc_is_digit(s[e])) {
            e++;
            while (e < len && rxc_is_digit(s[e])) e++;
            p = e;
        }
    }
    if (p < len && (s[p] == 'd' || s[p] == 'D')) {
        p++;
    }
    return p - at;
}

static size_t match_intrinsic(const unsigned char *s, size_t len, size_t at) {
    size_t p, seg;
    if (at >= len || s[at] != '<') return 0;
    seg = match_name(s, len, at + 1u);
    if (seg == 0) return 0;
    p = at + 1u + seg;
    if (p + 2u < len && s[p] == '.' && s[p + 1u] == '.') {
        size_t seg2 = match_name(s, len, p + 2u);
        if (seg2 == 0) return 0;
        p += 2u + seg2;
    }
    if (p < len && s[p] == '>') return (p + 1u) - at;
    return 0;
}

/* Pre-scan first non-comment clause to determine active line-comment styles,
 * matching llbfront.crexx comments() quote-shielded pre-scan. */
static int detect_comment_modes(RxcUnit *u, int *out_hash, int *out_dash, int *out_slash) {
    const unsigned char *s = u->source;
    size_t len = u->length;
    unsigned char *masked;
    size_t at = 0;
    size_t first, last;

    *out_hash = 1;
    *out_dash = 0;
    *out_slash = 0;
    if (len == 0) return 1;

    masked = (unsigned char *)malloc(len + 1u);
    if (!masked) RX_PANIC_OOM("detect_comment_modes", len + 1u, "comment mask");
    memcpy(masked, s, len);
    masked[len] = '\0';

    while (at < len) {
        unsigned char c = s[at];
        if (c == '\'' || c == '"') {
            unsigned char q = c;
            at++;
            while (at < len) {
                if (s[at] == q) {
                    if (at + 1u < len && s[at + 1u] == q) {
                        at += 2u;
                        continue;
                    }
                    at++;
                    break;
                }
                at++;
            }
            continue;
        }
        if (c == '/' && at + 1u < len && s[at + 1u] == '*') {
            size_t origin = at;
            int depth = 1;
            masked[at] = ' ';
            masked[at + 1u] = ' ';
            at += 2u;
            while (at < len && depth > 0) {
                if (at + 1u < len && s[at] == '*' && s[at + 1u] == '/') {
                    masked[at] = ' ';
                    masked[at + 1u] = ' ';
                    at += 2u;
                    depth--;
                } else if (at + 1u < len && s[at] == '/' && s[at + 1u] == '*') {
                    masked[at] = ' ';
                    masked[at + 1u] = ' ';
                    at += 2u;
                    depth++;
                } else {
                    masked[at] = ' ';
                    at++;
                }
            }
            if (depth > 0) {
                free(masked);
                rxc_unit_fail_offset(u, origin, "LL_COMMENT: unclosed nested comment");
                return 0;
            }
            continue;
        }
        if (c == '#') {
            while (at < len && s[at] != '\n' && s[at] != '\r') {
                masked[at] = ' ';
                at++;
            }
            continue;
        }
        at++;
    }

    first = 0;
    while (first < len && (masked[first] <= 32u || masked[first] == ';')) first++;
    last = first;
    while (last < len && masked[last] != '\n' && masked[last] != '\r' && masked[last] != ';') last++;

    if (last > first) {
        size_t p = first;
        size_t wstart, wlen;
        while (p < last && masked[p] <= 32u) p++;
        wstart = p;
        while (p < last && masked[p] > 32u) p++;
        wlen = p - wstart;
        if (wlen == 7u && rxc_strnicmp((const char *)(masked + wstart), "options", 7u) == 0) {
            int hash = 1, dash = 0, slash = 0;
            while (p < last) {
                while (p < last && masked[p] <= 32u) p++;
                if (p >= last) break;
                wstart = p;
                while (p < last && masked[p] > 32u) p++;
                wlen = p - wstart;
                if (masked[wstart] == '#' ||
                    (wlen >= 2u && masked[wstart] == '-' && masked[wstart + 1u] == '-') ||
                    (wlen >= 2u && masked[wstart] == '/' && masked[wstart + 1u] == '/')) {
                    break;
                }
                if (wlen == 13u && rxc_strnicmp((const char *)(masked + wstart), "comments_dash", 13u) == 0) dash = 1;
                else if (wlen == 15u && rxc_strnicmp((const char *)(masked + wstart), "comments_nodash", 15u) == 0) dash = 0;
                else if (wlen == 14u && rxc_strnicmp((const char *)(masked + wstart), "comments_slash", 14u) == 0) slash = 1;
                else if (wlen == 16u && rxc_strnicmp((const char *)(masked + wstart), "comments_noslash", 16u) == 0) slash = 0;
                else if (wlen == 13u && rxc_strnicmp((const char *)(masked + wstart), "comments_hash", 13u) == 0) hash = 1;
                else if (wlen == 15u && rxc_strnicmp((const char *)(masked + wstart), "comments_nohash", 15u) == 0) hash = 0;
            }
            *out_hash = hash;
            *out_dash = dash;
            *out_slash = slash;
        }
    }
    free(masked);
    return 1;
}

static void push_token(RxcUnit *u, RxcTokKind kind, size_t first, size_t last,
                       const char *raw, const char *text) {
    if (u->ntokens + 2u > u->cap_tokens) {
        size_t ncap = u->cap_tokens ? u->cap_tokens * 2u : 256u;
        RxcToken *ntoks = (RxcToken *)realloc(u->tokens, ncap * sizeof(RxcToken));
        if (!ntoks) RX_PANIC_OOM("push_token", ncap, "rxc-boot tokens");
        u->tokens = ntoks;
        u->cap_tokens = ncap;
    }
    u->ntokens++;
    u->tokens[u->ntokens].kind = kind;
    u->tokens[u->ntokens].first = first;
    u->tokens[u->ntokens].last = last;
    u->tokens[u->ntokens].paired = 0;
    u->tokens[u->ntokens].end_clause = 0;
    u->tokens[u->ntokens].raw = raw;
    u->tokens[u->ntokens].text = text;
}

static void push_clause(RxcUnit *u, size_t first_tok) {
    if (u->nclauses + 3u > u->cap_clauses) {
        size_t ncap = u->cap_clauses ? u->cap_clauses * 2u : 128u;
        RxcClause *ncls = (RxcClause *)realloc(u->clauses, ncap * sizeof(RxcClause));
        if (!ncls) RX_PANIC_OOM("push_clause", ncap, "rxc-boot clauses");
        u->clauses = ncls;
        u->cap_clauses = ncap;
    }
    u->nclauses++;
    u->clauses[u->nclauses].kind = RXC_CL_STATEMENT;
    u->clauses[u->nclauses].first_tok = first_tok;
    u->clauses[u->nclauses].next_hdr = 0;
    u->clauses[u->nclauses].scope_owner = "";
}

static int validate_atom_range(RxcUnit *u, size_t first, size_t last) {
    size_t i;
    if (first >= last) return 0;
    for (i = first; i < last; i++) {
        const char *val = u->tokens[i].text;
        if (strcmp(val, "(") == 0 || strcmp(val, "[") == 0) {
            size_t close = u->tokens[i].paired;
            if (close <= i || close >= last) {
                rxc_unit_fail(u, i, "SYNTAX: malformed parenthesised or bracketed clause");
                return 0;
            }
            i = close;
        } else if (strcmp(val, ")") == 0 || strcmp(val, "]") == 0) {
            rxc_unit_fail(u, i, "SYNTAX: unmatched closing delimiter");
            return 0;
        }
    }
    return 1;
}

static int classify_and_validate_clauses(RxcUnit *u) {
    size_t c;
    for (c = 1; c <= u->nclauses; c++) {
        size_t first = u->clauses[c].first_tok;
        size_t last = u->tokens[first].end_clause; /* trailing ';' token */
        const char *head = u->tokens[first].text;
        const char *second = (first + 1u <= last) ? u->tokens[first + 1u].text : "";
        int is_label = (first + 1u < last && strcmp(second, ":") == 0 &&
                        (u->tokens[first].kind == RXC_TK_ID || strcmp(head, "*") == 0));

        if (is_label) {
            const char *role;
            if (first + 2u >= last) {
                rxc_unit_fail(u, first, "SYNTAX: incomplete labelled declaration");
                return 0;
            }
            role = u->tokens[first + 2u].text;
            if (strcmp(role, "class") == 0) {
                size_t i = first + 3u;
                u->clauses[c].kind = RXC_CL_CLASS;
                if (i < last) {
                    if (strcmp(u->tokens[i].text, "implements") != 0 || i + 1u >= last) {
                        rxc_unit_fail(u, i, "SYNTAX: expected IMPLEMENTS .type...");
                        return 0;
                    }
                    for (i = first + 4u; i < last; i++) {
                        if (u->tokens[i].kind != RXC_TK_TYPE) {
                            rxc_unit_fail(u, i, "SYNTAX: expected interface type name");
                            return 0;
                        }
                    }
                }
            } else if (strcmp(role, "interface") == 0) {
                u->clauses[c].kind = RXC_CL_INTERFACE;
                if (first + 3u != last) {
                    rxc_unit_fail(u, first + 3u, "SYNTAX: unexpected token after INTERFACE");
                    return 0;
                }
            } else if (strcmp(role, "procedure") == 0 ||
                       strcmp(role, "method") == 0 ||
                       strcmp(role, "factory") == 0 ||
                       strcmp(role, "match") == 0 ||
                       strcmp(role, "initialiser") == 0 ||
                       strcmp(role, "initializer") == 0) {
                size_t pos = first + 3u;
                size_t exp_pos = last;
                size_t i;
                if (strcmp(role, "initializer") == 0) {
                    u->tokens[first + 2u].text = "initialiser";
                }
                u->clauses[c].kind = RXC_CL_ROUTINE;
                for (i = pos; i < last; i++) {
                    if (strcmp(u->tokens[i].text, "expose") == 0) {
                        exp_pos = i;
                        break;
                    }
                }
                if (pos < exp_pos) {
                    if (strcmp(u->tokens[pos].text, "=") != 0 || pos + 1u >= exp_pos) {
                        rxc_unit_fail(u, pos, "SYNTAX: expected '= .type' or EXPOSE in routine header");
                        return 0;
                    }
                    if (!validate_atom_range(u, pos + 1u, exp_pos)) return 0;
                }
                if (exp_pos < last) {
                    if (exp_pos + 1u >= last) {
                        rxc_unit_fail(u, exp_pos, "SYNTAX: expected identifier after EXPOSE");
                        return 0;
                    }
                    for (i = exp_pos + 1u; i < last; i++) {
                        if (u->tokens[i].kind != RXC_TK_ID) {
                            rxc_unit_fail(u, i, "SYNTAX: expected exposed variable identifier");
                            return 0;
                        }
                    }
                }
            } else {
                rxc_unit_fail(u, first + 2u,
                              rxc_arena_printf(&u->arena, "PROFILE: unsupported Level B declaration %s", role));
                return 0;
            }
        } else if (strcmp(head, "options") == 0 && strcmp(second, "=") != 0) {
            size_t i;
            u->clauses[c].kind = RXC_CL_OPTIONS;
            if (first + 1u >= last) {
                rxc_unit_fail(u, first, "SYNTAX: expected option name after OPTIONS");
                return 0;
            }
            for (i = first + 1u; i < last; i++) {
                if (u->tokens[i].kind != RXC_TK_ID) {
                    rxc_unit_fail(u, i, "SYNTAX: expected identifier in OPTIONS");
                    return 0;
                }
            }
        } else if (strcmp(head, "namespace") == 0 && strcmp(second, "=") != 0) {
            size_t i;
            u->clauses[c].kind = RXC_CL_NAMESPACE;
            if (first + 1u >= last || u->tokens[first + 1u].kind != RXC_TK_ID) {
                rxc_unit_fail(u, first, "SYNTAX: expected namespace identifier");
                return 0;
            }
            if (first + 2u < last) {
                if (strcmp(u->tokens[first + 2u].text, "expose") != 0 || first + 3u >= last) {
                    rxc_unit_fail(u, first + 2u, "SYNTAX: expected EXPOSE list in NAMESPACE");
                    return 0;
                }
                for (i = first + 3u; i < last; i++) {
                    if (u->tokens[i].kind != RXC_TK_ID) {
                        rxc_unit_fail(u, i, "SYNTAX: expected exposed symbol name");
                        return 0;
                    }
                }
            }
        } else if (strcmp(head, "import") == 0 && strcmp(second, "=") != 0) {
            u->clauses[c].kind = RXC_CL_IMPORT;
            if (first + 2u != last || u->tokens[first + 1u].kind != RXC_TK_ID) {
                rxc_unit_fail(u, first, "SYNTAX: expected single namespace identifier after IMPORT");
                return 0;
            }
        } else if (strcmp(head, "arg") == 0 && strcmp(second, "=") != 0 && strcmp(second, "[") != 0) {
            u->clauses[c].kind = RXC_CL_ARGUMENTS;
            if (first + 1u < last && !validate_atom_range(u, first + 1u, last)) return 0;
        } else {
            u->clauses[c].kind = RXC_CL_STATEMENT;
            /* Reject non-first-position ':', 'optionsword', etc. only when invalid atom;
             * levelb.rxl executable: atom+ separator allows any balanced atom+. */
            if (!validate_atom_range(u, first, last)) return 0;
        }
    }
    return 1;
}

int rxc_boot_scan(RxcUnit *u) {
    const unsigned char *s = u->source;
    size_t len = u->length;
    size_t bad_utf8 = 0;
    int cmt_hash = 1, cmt_dash = 0, cmt_slash = 0;
    RxcRawVec raw = { NULL, 0, 0 };
    size_t at = 0;

    {
        const void *nul = (len > 0) ? memchr(s, 0, len) : NULL;
        if (nul) {
            rxc_unit_fail_offset(u, (size_t)((const unsigned char *)nul - s),
                                 "LL_ENCODING: invalid UTF-8 or NUL byte in source");
            return 0;
        }
    }
    if (!rxc_utf8_valid(s, len, &bad_utf8)) {
        rxc_unit_fail_offset(u, bad_utf8, "LL_ENCODING: invalid UTF-8 or NUL byte in source");
        return 0;
    }
    if (!detect_comment_modes(u, &cmt_hash, &cmt_dash, &cmt_slash)) {
        return 0;
    }

    while (at < len) {
        unsigned char c = s[at];

        /* Horizontal whitespace */
        if (c == ' ' || c == '\t') {
            at++;
            continue;
        }

        /* Nested block comments */
        if (c == '/' && at + 1u < len && s[at + 1u] == '*') {
            size_t origin = at;
            int depth = 1;
            at += 2u;
            while (at < len && depth > 0) {
                if (at + 1u < len && s[at] == '*' && s[at + 1u] == '/') {
                    at += 2u;
                    depth--;
                } else if (at + 1u < len && s[at] == '/' && s[at + 1u] == '*') {
                    at += 2u;
                    depth++;
                } else {
                    at++;
                }
            }
            if (depth > 0) {
                free(raw.items);
                rxc_unit_fail_offset(u, origin, "LL_COMMENT: unclosed nested comment");
                return 0;
            }
            continue;
        }

        /* Active line comments */
        if ((cmt_hash && c == '#') ||
            (cmt_dash && c == '-' && at + 1u < len && s[at + 1u] == '-') ||
            (cmt_slash && c == '/' && at + 1u < len && s[at + 1u] == '/')) {
            while (at < len && s[at] != '\n' && s[at] != '\r') at++;
            continue;
        }

        /* A continuation consumes one physical line end. Keep the original
         * byte span so CRLF does not leave a second separator behind. */
        if (c == '\n' || c == '\r' || c == ';') {
            size_t start = at++;
            if (c == '\r' && at < len && s[at] == '\n') at++;
            raw_push(&raw, 4, start, at);
            continue;
        }

        /* Single / double quoted string literals (+ optional x/X/b/B suffix) */
        if (c == '\'' || c == '"') {
            unsigned char q = c;
            size_t start = at++;
            int closed = 0;
            while (at < len) {
                unsigned char ch = s[at];
                if (ch == '\n' || ch == '\r' || (ch < 0x20u && ch != '\t')) {
                    break;
                }
                if (ch == q) {
                    if (at + 1u < len && s[at + 1u] == q) {
                        at += 2u;
                        continue;
                    }
                    at++;
                    closed = 1;
                    break;
                }
                at++;
            }
            if (!closed) {
                free(raw.items);
                rxc_unit_fail_offset(u, start, "SYNTAX: unterminated string literal");
                return 0;
            }
            if (at < len && (s[at] == 'x' || s[at] == 'X' || s[at] == 'b' || s[at] == 'B') &&
                (at + 1u >= len || (!rxc_is_id_cont(s[at + 1u]) && s[at + 1u] != '.'))) {
                at++;
            }
            raw_push(&raw, 3, start, at);
            continue;
        }

        /* Delimiters */
        if (c == '(') { raw_push(&raw, 8, at, at + 1u); at++; continue; }
        if (c == ')') { raw_push(&raw, 9, at, at + 1u); at++; continue; }
        if (c == '[') { raw_push(&raw, 10, at, at + 1u); at++; continue; }
        if (c == ']') { raw_push(&raw, 11, at, at + 1u); at++; continue; }
        if (c == ':') {
            /* Note: standalone ':' vs '::' outside identifier fails or emits ':' ':' */
            raw_push(&raw, 7, at, at + 1u);
            at++;
            continue;
        }
        if (c == ',') { raw_push(&raw, 7, at, at + 1u); at++; continue; }

        /* Maximal-munch across number, type (.qualified), presence (?name), id, intrinsic, operators */
        {
            size_t best_len = 0;
            int best_sym = 0;
            size_t n;

            n = match_number(s, len, at);
            if (n > best_len) { best_len = n; best_sym = 2; }

            if (c == '.' && at + 1u < len) {
                n = match_qualified(s, len, at + 1u);
                if (n > 0 && 1u + n > best_len) {
                    best_len = 1u + n;
                    best_sym = 5;
                }
            }

            if (c == '?' && at + 1u < len) {
                n = match_name(s, len, at + 1u);
                if (n > 0 && 1u + n > best_len) {
                    best_len = 1u + n;
                    best_sym = 6;
                }
            }

            n = match_qualified(s, len, at);
            if (n > best_len) { best_len = n; best_sym = 1; }

            if (c == '<') {
                n = match_intrinsic(s, len, at);
                if (n > best_len) { best_len = n; best_sym = 7; }
            }

            /* Operators (longest first: 3 chars, 2 chars, 1 char) */
            if (best_len < 3u && at + 3u <= len) {
                if (memcmp(s + at, "...", 3u) == 0 ||
                    memcmp(s + at, "\\==", 3u) == 0 ||
                    memcmp(s + at, "\\<<", 3u) == 0 ||
                    memcmp(s + at, "\\>>", 3u) == 0 ||
                    memcmp(s + at, "<<=", 3u) == 0 ||
                    memcmp(s + at, ">>=", 3u) == 0) {
                    best_len = 3u;
                    best_sym = 7;
                }
            }
            if (best_len < 2u && at + 2u <= len) {
                const char *p2 = (const char *)(s + at);
                if (memcmp(p2, "==", 2u) == 0 || memcmp(p2, "\\=", 2u) == 0 ||
                    memcmp(p2, "<>", 2u) == 0 || memcmp(p2, "><", 2u) == 0 ||
                    memcmp(p2, "<=", 2u) == 0 || memcmp(p2, ">=", 2u) == 0 ||
                    memcmp(p2, "<<", 2u) == 0 || memcmp(p2, ">>", 2u) == 0 ||
                    memcmp(p2, "\\<", 2u) == 0 || memcmp(p2, "\\>", 2u) == 0 ||
                    memcmp(p2, "**", 2u) == 0 || memcmp(p2, "//", 2u) == 0 ||
                    memcmp(p2, "&&", 2u) == 0 || memcmp(p2, "||", 2u) == 0) {
                    best_len = 2u;
                    best_sym = 7;
                }
            }
            if (best_len < 1u) {
                if (c == '+' || c == '-' || c == '*' || c == '/' || c == '%' ||
                    c == '=' || c == '<' || c == '>' || c == '&' || c == '|' ||
                    c == '\\' || c == '.' || c == '?') {
                    best_len = 1u;
                    best_sym = 7;
                }
            }

            if (best_len == 0) {
                free(raw.items);
                rxc_unit_fail_offset(u, at, "SYNTAX: unexpected character");
                return 0;
            }
            raw_push(&raw, best_sym, at, at + best_len);
            at += best_len;
        }
    }

    /* Layout pass (1-for-1 with llbfront.crexx layout()) */
    {
        size_t stack[516];
        size_t depth = 0;
        size_t head = 1u;
        size_t i;

        for (i = 0; i <= raw.len; i++) {
            int id;
            size_t first, last;
            const char *raw_str;
            const char *txt_str;
            RxcTokKind kind;

            if (i == raw.len) {
                id = 4;
                first = len;
                last = len;
                raw_str = "";
            } else {
                id = raw.items[i].sym;
                first = raw.items[i].first;
                last = raw.items[i].last;
                raw_str = rxc_arena_strndup(&u->arena, (const char *)(s + first), last - first);
            }

            if (id == 4) {
                if (u->ntokens < head) continue;
                if (strcmp(raw_str, ";") != 0 && i < raw.len) {
                    /* Trailing comma continues clause */
                    if (strcmp(u->tokens[u->ntokens].text, ",") == 0) {
                        u->ntokens--;
                        continue;
                    }
                    /* Multi-line constant string table continuation */
                    if (strcmp(u->tokens[head].text, "constant") == 0 &&
                        u->tokens[u->ntokens].kind == RXC_TK_STRING &&
                        i + 1u < raw.len && raw.items[i + 1u].sym == 3) {
                        continue;
                    }
                    if (depth > 0) continue;
                }
            }

            if (id == 3) {
                kind = RXC_TK_STRING;
                txt_str = raw_str;
            } else if (id == 4) {
                kind = RXC_TK_SEP;
                txt_str = ";";
            } else {
                char *low = rxc_arena_lower_strndup(&u->arena, raw_str, strlen(raw_str));
                if (id == 1) {
                    kind = RXC_TK_ID;
                    txt_str = rxc_replace_colons(&u->arena, low);
                } else if (id == 2) {
                    kind = RXC_TK_NUMBER;
                    txt_str = low;
                } else if (id == 5) {
                    kind = RXC_TK_TYPE;
                    txt_str = rxc_replace_colons(&u->arena, low);
                } else if (id == 6) {
                    kind = RXC_TK_PRESENCE;
                    txt_str = low;
                } else {
                    kind = RXC_TK_OP;
                    txt_str = low;
                }
            }

            push_token(u, kind, first, last, raw_str, txt_str);

            if (id == 4) {
                size_t j;
                push_clause(u, head);
                for (j = head; j <= u->ntokens; j++) {
                    u->tokens[j].end_clause = u->ntokens;
                }
                head = u->ntokens + 1u;
            } else if (id == 8 || id == 10) {
                depth++;
                if (depth > 512u) {
                    free(raw.items);
                    rxc_unit_fail(u, u->ntokens, "LIMIT: expression nesting exceeded");
                    return 0;
                }
                stack[depth] = u->ntokens;
            } else if (id == 9 || id == 11) {
                size_t open_tok;
                const char *open_txt;
                if (depth == 0) {
                    free(raw.items);
                    rxc_unit_fail(u, u->ntokens,
                                  rxc_arena_printf(&u->arena, "SYNTAX: unmatched %s", raw_str));
                    return 0;
                }
                open_tok = stack[depth--];
                open_txt = u->tokens[open_tok].text;
                if ((id == 9 && strcmp(open_txt, "(") != 0) ||
                    (id == 11 && strcmp(open_txt, "[") != 0)) {
                    free(raw.items);
                    rxc_unit_fail(u, u->ntokens,
                                  rxc_arena_printf(&u->arena, "SYNTAX: mismatched delimiter %s", raw_str));
                    return 0;
                }
                u->tokens[u->ntokens].paired = open_tok;
                u->tokens[open_tok].paired = u->ntokens;
            }
        }

        if (depth > 0) {
            size_t unclosed = stack[depth];
            free(raw.items);
            rxc_unit_fail(u, unclosed, "SYNTAX: unclosed delimiter");
            return 0;
        }
    }

    free(raw.items);

    if (u->ntokens == 0 || u->nclauses == 0) {
        rxc_unit_fail_offset(u, 0, "SYNTAX: empty Level B source");
        return 0;
    }

    return classify_and_validate_clauses(u);
}
