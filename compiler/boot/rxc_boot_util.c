/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 */

#include "rxc_boot.h"
#include "rxvmentry.h"
#include "opdata.c"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* --- Bump Arena --- */

void rxc_arena_init(RxcArena *a) {
    a->head = NULL;
}

void rxc_arena_free(RxcArena *a) {
    RxcArenaChunk *c = a->head;
    while (c) {
        RxcArenaChunk *next = c->next;
        free(c);
        c = next;
    }
    a->head = NULL;
}

void *rxc_arena_alloc(RxcArena *a, size_t size) {
    size_t aligned = (size + 7u) & ~(size_t)7u;
    if (aligned == 0) aligned = 8u;
    if (!a->head || a->head->cap - a->head->used < aligned) {
        size_t chunk_cap = 65536u;
        RxcArenaChunk *chunk;
        if (aligned > chunk_cap) chunk_cap = aligned;
        chunk = (RxcArenaChunk *)malloc(offsetof(RxcArenaChunk, data) + chunk_cap);
        if (!chunk) RX_PANIC_OOM("rxc_arena_alloc", chunk_cap, "rxc-boot arena");
        chunk->next = a->head;
        chunk->used = 0;
        chunk->cap = chunk_cap;
        a->head = chunk;
    }
    {
        void *ptr = a->head->data + a->head->used;
        a->head->used += aligned;
        return ptr;
    }
}

char *rxc_arena_strndup(RxcArena *a, const char *s, size_t n) {
    char *out = (char *)rxc_arena_alloc(a, n + 1u);
    if (n > 0) memcpy(out, s, n);
    out[n] = '\0';
    return out;
}

char *rxc_arena_strdup(RxcArena *a, const char *s) {
    return rxc_arena_strndup(a, s ? s : "", s ? strlen(s) : 0u);
}

char *rxc_arena_lower_strndup(RxcArena *a, const char *s, size_t n) {
    char *out = (char *)rxc_arena_alloc(a, n + 1u);
    size_t i;
    for (i = 0; i < n; i++) {
        out[i] = (char)rxc_ascii_lower((unsigned char)s[i]);
    }
    out[n] = '\0';
    return out;
}

char *rxc_arena_printf(RxcArena *a, const char *fmt, ...) {
    va_list ap, ap2;
    int needed;
    char *out;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    needed = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (needed < 0) {
        va_end(ap2);
        return rxc_arena_strdup(a, "");
    }
    out = (char *)rxc_arena_alloc(a, (size_t)needed + 1u);
    vsnprintf(out, (size_t)needed + 1u, fmt, ap2);
    va_end(ap2);
    return out;
}

/* --- Dynamic Buffer --- */

void rxc_buf_init(RxcBuf *b) {
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

void rxc_buf_free(RxcBuf *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

void rxc_buf_clear(RxcBuf *b) {
    b->len = 0;
    if (b->data) b->data[0] = '\0';
}

static void rxc_buf_reserve(RxcBuf *b, size_t extra) {
    size_t need = b->len + extra + 1u;
    if (need <= b->cap) return;
    {
        size_t ncap = b->cap ? b->cap * 2u : 256u;
        char *ndata;
        while (ncap < need) ncap *= 2u;
        ndata = (char *)realloc(b->data, ncap);
        if (!ndata) RX_PANIC_OOM("rxc_buf_reserve", ncap, "rxc-boot buffer");
        b->data = ndata;
        b->cap = ncap;
    }
}

void rxc_buf_append_mem(RxcBuf *b, const void *src, size_t n) {
    if (n == 0) return;
    rxc_buf_reserve(b, n);
    memcpy(b->data + b->len, src, n);
    b->len += n;
    b->data[b->len] = '\0';
}

void rxc_buf_append_str(RxcBuf *b, const char *s) {
    if (!s || !*s) return;
    rxc_buf_append_mem(b, s, strlen(s));
}

void rxc_buf_append_ch(RxcBuf *b, char c) {
    rxc_buf_reserve(b, 1u);
    b->data[b->len++] = c;
    b->data[b->len] = '\0';
}

void rxc_buf_printf(RxcBuf *b, const char *fmt, ...) {
    va_list ap, ap2;
    int needed;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    needed = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (needed <= 0) {
        va_end(ap2);
        return;
    }
    rxc_buf_reserve(b, (size_t)needed);
    vsnprintf(b->data + b->len, (size_t)needed + 1u, fmt, ap2);
    va_end(ap2);
    b->len += (size_t)needed;
}

/* --- FNV-1a Open-Addressed Map --- */

static uint32_t rxc_fnv1a(const char *s) {
    uint32_t h = 2166136261u;
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        h ^= (uint32_t)(*p++);
        h *= 16777619u;
    }
    return h;
}

void rxc_map_init(RxcMap *m, RxcArena *arena) {
    m->cap = 64u;
    m->count = 0;
    m->slots = (size_t *)calloc(m->cap, sizeof(size_t));
    m->keys = (const char **)calloc(m->cap, sizeof(const char *));
    m->hashes = (uint32_t *)calloc(m->cap, sizeof(uint32_t));
    m->values = (int *)calloc(m->cap, sizeof(int));
    m->arena = arena;
    if (!m->slots || !m->keys || !m->hashes || !m->values) {
        RX_PANIC_OOM("rxc_map_init", m->cap, "rxc-boot map");
    }
}

void rxc_map_free(RxcMap *m) {
    if (!m->arena && m->keys) {
        size_t i;
        for (i = 1; i <= m->count; i++) {
            free((void *)m->keys[i]);
        }
    }
    free(m->slots);
    free(m->keys);
    free(m->hashes);
    free(m->values);
    memset(m, 0, sizeof(*m));
}

void rxc_map_reset(RxcMap *m) {
    if (!m->arena && m->keys) {
        size_t i;
        for (i = 1; i <= m->count; i++) {
            free((void *)m->keys[i]);
        }
    }
    if (m->slots) memset(m->slots, 0, m->cap * sizeof(size_t));
    m->count = 0;
}

static size_t rxc_map_pos(const RxcMap *m, const char *key, uint32_t h) {
    size_t mask = m->cap - 1u;
    size_t at = (size_t)h & mask;
    for (;;) {
        size_t id = m->slots[at];
        if (id == 0) return at;
        if (m->hashes[id] == h && strcmp(m->keys[id], key) == 0) return at;
        at = (at + 1u) & mask;
    }
}

int rxc_map_get(const RxcMap *m, const char *key) {
    uint32_t h;
    size_t at, id;
    if (!m || !m->slots || !key) return 0;
    h = rxc_fnv1a(key);
    at = rxc_map_pos(m, key, h);
    id = m->slots[at];
    return id ? m->values[id] : 0;
}

void rxc_map_put(RxcMap *m, const char *key, int value) {
    uint32_t h = rxc_fnv1a(key);
    size_t at = rxc_map_pos(m, key, h);
    size_t id = m->slots[at];
    if (id != 0) {
        m->values[id] = value;
        return;
    }
    if ((m->count + 1u) * 2u >= m->cap) {
        size_t ncap = m->cap * 2u;
        size_t *nslots = (size_t *)calloc(ncap, sizeof(size_t));
        const char **nkeys = (const char **)realloc(m->keys, ncap * sizeof(const char *));
        uint32_t *nhashes = (uint32_t *)realloc(m->hashes, ncap * sizeof(uint32_t));
        int *nvalues = (int *)realloc(m->values, ncap * sizeof(int));
        size_t i;
        if (!nslots || !nkeys || !nhashes || !nvalues) {
            RX_PANIC_OOM("rxc_map_put", ncap, "rxc-boot map grow");
        }
        free(m->slots);
        m->slots = nslots;
        m->keys = nkeys;
        m->hashes = nhashes;
        m->values = nvalues;
        m->cap = ncap;
        for (i = 1; i <= m->count; i++) {
            size_t slot = rxc_map_pos(m, m->keys[i], m->hashes[i]);
            m->slots[slot] = i;
        }
        at = rxc_map_pos(m, key, h);
    }
    id = ++m->count;
    if (m->arena) {
        m->keys[id] = rxc_arena_strdup(m->arena, key);
    } else {
        size_t klen = strlen(key);
        char *copy = (char *)malloc(klen + 1u);
        if (!copy) RX_PANIC_OOM("rxc_map_put", klen + 1u, "map key");
        memcpy(copy, key, klen + 1u);
        m->keys[id] = copy;
    }
    m->hashes[id] = h;
    m->values[id] = value;
    m->slots[at] = id;
}

/* --- String, UTF-8, Quoting & Opcode Catalogue Helpers --- */

int rxc_stricmp(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char ca = rxc_ascii_lower((unsigned char)*a++);
        unsigned char cb = rxc_ascii_lower((unsigned char)*b++);
        if (ca != cb) return (int)ca - (int)cb;
    }
    return (int)rxc_ascii_lower((unsigned char)*a) -
           (int)rxc_ascii_lower((unsigned char)*b);
}

int rxc_strnicmp(const char *a, const char *b, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) {
        unsigned char ca = rxc_ascii_lower((unsigned char)a[i]);
        unsigned char cb = rxc_ascii_lower((unsigned char)b[i]);
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == 0) return 0;
    }
    return 0;
}

int rxc_utf8_valid(const unsigned char *buf, size_t len, size_t *bad_offset) {
    size_t at = 0;
    while (at < len) {
        unsigned char c = buf[at];
        size_t start = at;
        size_t count = 0;
        uint32_t scalar = c;
        uint32_t minimum = 0;
        size_t i;
        if (c < 0x80u) {
            at++;
            continue;
        }
        if (c >= 194u && c <= 223u) {
            count = 1; scalar = (uint32_t)(c - 192u); minimum = 128u;
        } else if (c >= 224u && c <= 239u) {
            count = 2; scalar = (uint32_t)(c - 224u); minimum = 2048u;
        } else if (c >= 240u && c <= 244u) {
            count = 3; scalar = (uint32_t)(c - 240u); minimum = 65536u;
        } else {
            if (bad_offset) *bad_offset = start;
            return 0;
        }
        at++;
        for (i = 0; i < count; i++) {
            unsigned char cont;
            if (at >= len) {
                if (bad_offset) *bad_offset = start;
                return 0;
            }
            cont = buf[at];
            if (cont < 128u || cont > 191u) {
                if (bad_offset) *bad_offset = at;
                return 0;
            }
            scalar = (scalar << 6) + (uint32_t)(cont - 128u);
            at++;
        }
        if (scalar < minimum || scalar > 0x10FFFFu ||
            (scalar >= 0xD800u && scalar <= 0xDFFFu)) {
            if (bad_offset) *bad_offset = start;
            return 0;
        }
    }
    return 1;
}

void rxc_append_rxas_quoted(RxcBuf *out, const unsigned char *bytes, size_t len) {
    static const char hex[] = "0123456789abcdef";
    size_t i;
    rxc_buf_append_ch(out, '"');
    for (i = 0; i < len; i++) {
        unsigned char b = bytes[i];
        switch (b) {
            case '"':  rxc_buf_append_str(out, "\\\""); break;
            case '\\': rxc_buf_append_str(out, "\\\\"); break;
            case '\n': rxc_buf_append_str(out, "\\n"); break;
            case '\r': rxc_buf_append_str(out, "\\r"); break;
            case '\t': rxc_buf_append_str(out, "\\t"); break;
            default:
                if (b < 32u || b == 127u) {
                    char esc[5];
                    esc[0] = '\\';
                    esc[1] = 'x';
                    esc[2] = hex[(b >> 4) & 0xFu];
                    esc[3] = hex[b & 0xFu];
                    esc[4] = '\0';
                    rxc_buf_append_mem(out, esc, 4u);
                } else {
                    rxc_buf_append_ch(out, (char)b);
                }
                break;
        }
    }
    rxc_buf_append_ch(out, '"');
}

char *rxc_quote_arena(RxcArena *a, const char *text) {
    RxcBuf tmp;
    char *res;
    rxc_buf_init(&tmp);
    rxc_append_rxas_quoted(&tmp, (const unsigned char *)(text ? text : ""),
                           text ? strlen(text) : 0u);
    res = rxc_arena_strndup(a, tmp.data ? tmp.data : "\"\"", tmp.len);
    rxc_buf_free(&tmp);
    return res;
}

char *rxc_replace_colons(RxcArena *a, const char *lower_text) {
    size_t n = strlen(lower_text);
    char *out = (char *)rxc_arena_alloc(a, n + 1u);
    size_t i;
    memcpy(out, lower_text, n + 1u);
    for (i = 0; i + 1u < n; i++) {
        if (out[i] == ':' && out[i + 1u] == ':') {
            out[i] = '.';
            out[i + 1u] = '.';
            i++;
        }
    }
    return out;
}

int rxc_valid_wire_name(const char *name) {
    const unsigned char *p = (const unsigned char *)name;
    if (!p || !*p) return 0;
    if (*p == '.' || rxc_is_digit(*p)) return 0;
    while (*p) {
        unsigned char c = *p;
        if (c == '.') {
            if (p[1] == '\0') return 0;
            if (rxc_is_digit(p[1])) return 0;
        } else if (!rxc_is_id_cont(c)) {
            return 0;
        }
        p++;
    }
    return 1;
}

static int rxc_mnemonic_matches(const char *mnemonic, const char *table_name) {
    size_t i = 0;
    while (mnemonic[i]) {
        if (rxc_ascii_upper((unsigned char)mnemonic[i]) != (unsigned char)table_name[i]) {
            return 0;
        }
        i++;
    }
    return table_name[i] == '\0' || table_name[i] == '_';
}

const OpInfo *rxc_find_opcode(const char *mnemonic, const OperandType *ops, size_t nops) {
    size_t i;
    if (!mnemonic || !*mnemonic) return NULL;
    for (i = 0; op_table[i].mnemonic != NULL; i++) {
        if (!rxop_is_source_mnemonic(op_table[i].mnemonic)) continue;
        if (rxop_format_matches(op_table[i].format, ops, nops) &&
            rxc_mnemonic_matches(mnemonic, op_table[i].mnemonic)) {
            return &op_table[i];
        }
    }
    return NULL;
}

typedef struct {
    int code;
    const char *name;
    const char *response;
} RxcEntrySignalRow;

#define RXC_BOOT_ENTRY_SIGNAL(name_, response_) { RXSIGNAL_##name_, #name_, #response_ },
static const RxcEntrySignalRow rxc_entry_signals[] = {
    RXVM_PROGRAM_DEFAULT_SIGNALS(RXC_BOOT_ENTRY_SIGNAL)
};
#undef RXC_BOOT_ENTRY_SIGNAL

int rxc_signal_code(const char *upper_name) {
    size_t i;
    if (!upper_name) return 0;
    if (strcmp(upper_name, "SYNTAX") == 0) return RXSIGNAL_ERROR;
    for (i = 0u; i < sizeof(rxc_entry_signals) / sizeof(rxc_entry_signals[0]); i++) {
        if (strcmp(upper_name, rxc_entry_signals[i].name) == 0) return rxc_entry_signals[i].code;
    }
    return 0;
}

const char *rxc_signal_name(int code) {
    if (code < 1 || code > (int)(sizeof(rxc_entry_signals) / sizeof(rxc_entry_signals[0]))) return "";
    return rxc_entry_signals[code - 1].name;
}

const char *rxc_signal_off_op(const char *upper_name) {
    int code = rxc_signal_code(upper_name);
    const char *resp;
    if (code < 1 || code > (int)(sizeof(rxc_entry_signals) / sizeof(rxc_entry_signals[0]))) return "sighalt";
    resp = rxc_entry_signals[code - 1].response;
    if (strcmp(resp, "SILENT_HALT") == 0) return "sigshalt";
    if (strcmp(resp, "IGNORE") == 0) return "sigignore";
    return "sighalt";
}

const char *rxc_role_name(RxcRole r) {
    switch (r) {
        case RXC_ROLE_PROC:    return "procedure";
        case RXC_ROLE_METHOD:  return "method";
        case RXC_ROLE_FACTORY: return "factory";
        case RXC_ROLE_MATCH:   return "match";
        case RXC_ROLE_INIT:    return "initialiser";
        default:               return "procedure";
    }
}

/* --- Unit Lifecycle & Diagnostics --- */

void rxc_unit_init(RxcUnit *u, const unsigned char *source, size_t length,
                   const char *filename, const char *source_path,
                   const char *source_dir) {
    memset(u, 0, sizeof(*u));
    rxc_arena_init(&u->arena);
    rxc_map_init(&u->index, &u->arena);
    rxc_buf_init(&u->meta_buf);
    rxc_buf_init(&u->reg_meta_buf);
    rxc_buf_init(&u->out_buf);
    rxc_buf_init(&u->warn_buf);
    u->source = source;
    u->length = length;
    u->filename = rxc_arena_strdup(&u->arena, filename ? filename : "<source>");
    u->source_path = rxc_arena_strdup(&u->arena, source_path ? source_path : "");
    u->source_dir = rxc_arena_strdup(&u->arena, source_dir ? source_dir : "");
    u->ns = "";
    /* Derive default module stem from filename */
    {
        const char *base = u->filename;
        const char *p;
        const char *dot = NULL;
        char *mod;
        size_t len;
        for (p = base; *p; p++) {
            if (*p == '/' || *p == '\\') base = p + 1;
        }
        for (p = base; *p; p++) {
            if (*p == '.') dot = p;
        }
        len = (dot && dot > base) ? (size_t)(dot - base) : strlen(base);
        mod = rxc_arena_lower_strndup(&u->arena, base, len);
        if (!rxc_valid_wire_name(mod) || strchr(mod, '.') != NULL) {
            mod = rxc_arena_strdup(&u->arena, "program");
        }
        u->module = mod;
    }
}

void rxc_unit_free(RxcUnit *u) {
    free(u->tokens);
    free(u->clauses);
    free(u->headers);
    free(u->publics);
    free(u->classes);
    free(u->attrs);
    free(u->impls);
    free(u->cands);
    free(u->procs);
    free(u->params);
    free(u->globals);
    rxc_buf_free(&u->meta_buf);
    rxc_buf_free(&u->reg_meta_buf);
    rxc_buf_free(&u->out_buf);
    rxc_buf_free(&u->warn_buf);
    rxc_map_free(&u->index);
    rxc_arena_free(&u->arena);
    memset(u, 0, sizeof(*u));
}

void rxc_unit_fail_offset(RxcUnit *u, size_t byte_offset, const char *code_and_msg) {
    if (u->error) return;
    if (byte_offset > u->length) byte_offset = u->length;
    u->error_offset = byte_offset;
    if (strncmp(code_and_msg, "LL_", 3) == 0) {
        u->error = rxc_arena_strdup(&u->arena, code_and_msg);
    } else {
        u->error = rxc_arena_printf(&u->arena, "LL_COMPILER_%s", code_and_msg);
    }
}

void rxc_unit_fail(RxcUnit *u, size_t tok_idx, const char *detail) {
    size_t off = 0;
    if (tok_idx >= 1 && tok_idx <= u->ntokens) {
        off = u->tokens[tok_idx].first;
    } else if (tok_idx > u->ntokens) {
        off = u->length;
    }
    rxc_unit_fail_offset(u, off, detail);
}

static void rxc_offset_to_line_col(const RxcUnit *u, size_t off, size_t *out_line, size_t *out_col) {
    size_t line = 1;
    size_t line_start = 0;
    size_t col = 1;
    size_t i;
    if (off > u->length) off = u->length;
    for (i = 0; i < off; i++) {
        unsigned char c = u->source[i];
        if (c == '\r') {
            if (i + 1u < u->length && u->source[i + 1u] == '\n') {
                if (i + 1u == off) {
                    line++;
                    line_start = off;
                    break;
                }
                i++;
            }
            line++;
            line_start = i + 1u;
        } else if (c == '\n') {
            line++;
            line_start = i + 1u;
        }
    }
    for (i = line_start; i < off; i++) {
        unsigned char c = u->source[i];
        if (c < 0x80u || c >= 0xC0u) col++;
    }
    *out_line = line;
    *out_col = col;
}

void rxc_unit_warn_disjoint(RxcUnit *u, size_t use_tok, size_t prior_tok) {
    size_t wline = 1, wcol = 1, pline = 1, pcol = 1;
    if (!u || use_tok < 1u || use_tok > u->ntokens || prior_tok < 1u || prior_tok > u->ntokens) return;
    rxc_offset_to_line_col(u, u->tokens[use_tok].first, &wline, &wcol);
    rxc_offset_to_line_col(u, u->tokens[prior_tok].first, &pline, &pcol);
    u->nwarnings++;
    rxc_buf_printf(&u->warn_buf,
                   "Warning in %s @ %u:%u - #NOT_IN_SAME_SCOPE: Implicit use creates a separate binding; the earlier same-named binding is at line %u, column %u. Declare this binding explicitly if intentional., \"%s\"\n",
                   u->filename,
                   (unsigned)wline, (unsigned)wcol,
                   (unsigned)pline, (unsigned)pcol,
                   u->tokens[use_tok].raw);
}

void rxc_unit_meta_line(RxcUnit *u, const char *line) {
    rxc_buf_append_str(&u->meta_buf, line);
    rxc_buf_append_ch(&u->meta_buf, '\n');
}

char *rxc_unit_format_diagnostic(RxcUnit *u) {
    size_t off = u->error_offset;
    size_t line = 1;
    size_t line_start = 0;
    size_t col = 1;
    size_t i;
    const char *err = u->error ? u->error : "LL_COMPILER_ERROR: compilation failed";
    const char *colon = strchr(err, ':');
    const char *code;
    const char *msg;

    if (off > u->length) off = u->length;
    for (i = 0; i < off; i++) {
        unsigned char c = u->source[i];
        if (c == '\r') {
            if (i + 1u < u->length && u->source[i + 1u] == '\n') {
                if (i + 1u == off) {
                    line++;
                    line_start = off;
                    break;
                }
                i++;
            }
            line++;
            line_start = i + 1u;
        } else if (c == '\n') {
            line++;
            line_start = i + 1u;
        }
    }
    for (i = line_start; i < off; i++) {
        unsigned char c = u->source[i];
        if (c < 0x80u || c >= 0xC0u) col++;
    }
    if (colon && colon > err) {
        code = rxc_arena_strndup(&u->arena, err, (size_t)(colon - err));
        msg = colon + 1;
        while (*msg == ' ') msg++;
    } else {
        code = "LL_B";
        msg = err;
    }
    return rxc_arena_printf(&u->arena,
                            "%s: %s at line %u, column %u (byte %u): %s",
                            u->filename, code,
                            (unsigned)line, (unsigned)col, (unsigned)off, msg);
}

int rxc_boot_compile_file(const RxcConfig *cfg) {
    FILE *in_fp = NULL;
    char *src_buf = NULL;
    size_t src_len = 0;
    char *resolved_src = NULL;
    char *src_dir = NULL;
    const char *disp_name;
    RxcUnit unit;
    int rc = 0;

    if (!cfg || !cfg->source_path || !cfg->source_path[0]) {
        fprintf(stderr, "ERROR: Missing input source file\n");
        return 2;
    }

    /* Locate input file (trying exact path, .crexx, .rexx, and -l location) */
    in_fp = platform_fopen(cfg->source_path, "rb");
    if (in_fp) {
        size_t n = strlen(cfg->source_path);
        resolved_src = (char *)malloc(n + 1u);
        if (!resolved_src) RX_PANIC_OOM("rxc_boot_compile_file", n + 1u, "src path");
        memcpy(resolved_src, cfg->source_path, n + 1u);
    } else {
        const char *exts[3] = { "", ".crexx", ".rexx" };
        int pass, e;
        for (pass = 0; pass < 2 && !in_fp; pass++) {
            const char *dir_prefix = (pass == 1 && cfg->location && cfg->location[0]) ? cfg->location : NULL;
            for (e = 0; e < 3 && !in_fp; e++) {
                size_t need = (dir_prefix ? strlen(dir_prefix) + 1u : 0u) +
                              strlen(cfg->source_path) + strlen(exts[e]) + 1u;
                char *cand = (char *)malloc(need);
                if (!cand) RX_PANIC_OOM("rxc_boot_compile_file", need, "cand path");
                if (dir_prefix) snprintf(cand, need, "%s/%s%s", dir_prefix, cfg->source_path, exts[e]);
                else snprintf(cand, need, "%s%s", cfg->source_path, exts[e]);
                in_fp = platform_fopen(cand, "rb");
                if (in_fp) resolved_src = cand;
                else free(cand);
            }
        }
    }

    if (!in_fp) {
        printf("LL_B_INPUT: %s: IO_ERROR cannot open source file\n", cfg->source_path);
        return 1;
    }

    src_buf = file2buf(in_fp, &src_len);
    fclose(in_fp);
    if (!src_buf) {
        free(resolved_src);
        printf("LL_B_INPUT: %s: IO_ERROR cannot read source file\n", cfg->source_path);
        return 1;
    }

    src_dir = file_dir(resolved_src);
    disp_name = (cfg->display_name && cfg->display_name[0])
        ? cfg->display_name
        : filename(resolved_src);

    rxc_unit_init(&unit, (const unsigned char *)src_buf, src_len,
                  disp_name, resolved_src, src_dir ? src_dir : "");
    unit.import_roots = cfg->import_roots ? cfg->import_roots : "";
    unit.source_roots = cfg->source_roots ? cfg->source_roots : "";
    unit.import_rxas = cfg->import_rxas;

    if (!rxc_boot_scan(&unit) ||
        !rxc_boot_bind(&unit) ||
        !rxc_boot_emit_bodies(&unit)) {
        char *diag = rxc_unit_format_diagnostic(&unit);
        printf("%s\n", diag);
        rc = 1;
    } else if (!cfg->parse_only) {
        /* Publish complete RXAS output atomically */
        const char *spec = (cfg->output_spec && cfg->output_spec[0]) ? cfg->output_spec : NULL;
        char *default_stem = NULL;
        char *out_stem = NULL;
        platform_output pub;
        FILE *out_fp;

        if (!spec) {
            const char *bn = filename(resolved_src);
            const char *dot = strrchr(bn, '.');
            size_t slen = dot ? (size_t)(dot - bn) : strlen(bn);
            default_stem = (char *)malloc(slen + 1u);
            if (!default_stem) RX_PANIC_OOM("rxc_boot_compile_file", slen + 1u, "stem");
            memcpy(default_stem, bn, slen);
            default_stem[slen] = '\0';
            spec = default_stem;
        }

        {
            size_t slen = strlen(spec);
            if (slen > 5u && rxc_stricmp(spec + slen - 5u, ".rxas") == 0) {
                out_stem = (char *)malloc(slen - 4u);
                if (!out_stem) RX_PANIC_OOM("rxc_boot_compile_file", slen, "out_stem");
                memcpy(out_stem, spec, slen - 5u);
                out_stem[slen - 5u] = '\0';
            } else {
                out_stem = (char *)malloc(slen + 1u);
                if (!out_stem) RX_PANIC_OOM("rxc_boot_compile_file", slen + 1u, "out_stem");
                memcpy(out_stem, spec, slen + 1u);
            }
        }

        memset(&pub, 0, sizeof(pub));
        out_fp = platform_output_open(&pub, out_stem, "rxas",
                                      (cfg->location && cfg->location[0]) ? cfg->location : NULL);
        if (!out_fp) {
            printf("LL_B_OUTPUT: cannot open output %s.rxas\n", out_stem);
            rc = 1;
        } else {
            int write_ok = 1;
            if (unit.out_buf.len > 0 &&
                fwrite(unit.out_buf.data, 1u, unit.out_buf.len, out_fp) != unit.out_buf.len) {
                write_ok = 0;
            }
            if (platform_output_finish(&pub, write_ok) != 0 || !write_ok) {
                printf("LL_B_OUTPUT: failed writing output %s.rxas\n", out_stem);
                rc = 1;
            }
        }

        free(out_stem);
        free(default_stem);
    }

    if (rc == 0 && !unit.error && unit.nwarnings > 0 && unit.warn_buf.data) {
        fprintf(stderr, "%s%u warning(s) in source file\n",
                unit.warn_buf.data, (unsigned)unit.nwarnings);
    }

    rxc_unit_free(&unit);
    free(src_dir);
    free(resolved_src);
    free(src_buf);
    return rc;
}
