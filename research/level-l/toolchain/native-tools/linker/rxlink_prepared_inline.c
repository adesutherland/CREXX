/* cREXX License (MIT). See the repository licence.
 *
 * LP1 is a trusted compiler normal form, not a proof payload. Its a1..aN
 * slots are stable borrowed inputs, used only for by-value/presence ingress
 * into fresh owned locals. They are never written/rebound or captured as
 * escaping identities. a0 is solely the final COPY result receiver, after
 * ingress. The producer owns semantic equivalence, numeric/lifetime/signal
 * duties and early-return normalization. This adapter owns only exact
 * binding, mechanical relocation and a bounded original-site generation.
 */
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rxlink_prepared_inline.h"
#include "rxinline_recipe.h"
#include "rxsignature.h"
#include "rxjtable.h"
#include "../../../../../binutils/rxbin_inline_private.h"
#ifndef NUTF8
#include "../../../../../third_party/utf8/utf.h"
#endif

#define PI_WORK_LIMIT ((size_t)1000000)
#define PI_BYTE_LIMIT ((size_t)67108864)
#define PI_SITE_LIMIT 32u
#define PI_BODY_LIMIT 4096u
#define PI_GROWTH_LIMIT 32768u
#define PI_NONE SIZE_MAX

typedef struct pi_meta { size_t offset; meta_entry *record; } pi_meta;
typedef struct pi_proc {
    size_t module, offset, ordinal, start, end, locals, owned, new_owned, new_locals;
    size_t group;
    int alias_layout, cold_regions;
    const char *name;
} pi_proc;
typedef struct pi_form {
    size_t module, normal, prepared, arity;
    int result;
} pi_form;
typedef struct pi_borrow { size_t provider, global; } pi_borrow;
typedef struct pi_site {
    size_t caller, at, width, ordinal, form, result, count;
    size_t *actuals, *map;
    unsigned char *fixed;
    size_t local_base, new_start, new_end;
    pi_borrow *borrows;
    size_t borrow_count, borrow_capacity, borrow_base;
    int opcode, selected;
    const char *reason;
} pi_site;
typedef struct pi_image {
    module_file *module;
    const module_file *source;
    pi_meta *metadata;
    size_t metadata_count;
    size_t *map;
    unsigned char *entries;
    unsigned char *fixed;
    bin_code *new_code;
    size_t new_size;
    size_t *added;
    size_t added_count, added_capacity;
    unsigned char *dropped;
    uint32_t next_step, next_frame, next_region;
    int initializer;
} pi_image;
typedef struct pi_hot { char *name; size_t ordinal, caller; int found; } pi_hot;
struct rxlink_prepared_report {
    char **lines;
    size_t count, capacity, selected, retained, work, bytes;
};
typedef struct pi_context {
    pi_image *images;
    size_t image_count;
    pi_proc *procedures;
    size_t procedure_count, procedure_capacity;
    pi_form *forms;
    size_t form_count, form_capacity;
    pi_site *sites;
    size_t site_count, site_capacity;
    pi_hot hot[PI_SITE_LIMIT];
    size_t hot_count, work, bytes, growth, validation_bytes;
    size_t unselected;
    int mark_targets;
    rxbin_byte_buffer *pool;
    rxlink_prepared_report *report;
    const char *error;
} pi_context;

static const pi_proc *pi_meta_owner(pi_context *, size_t, const meta_entry *);
static int pi_global(pi_context *, const pi_proc *, size_t, pi_borrow *);

static int pi_fail(pi_context *c, const char *reason) {
    if (!c->error) c->error = reason;
    return 0;
}
static int pi_charge(pi_context *c, size_t work, size_t bytes) {
    if (work > PI_WORK_LIMIT - c->work || bytes > PI_BYTE_LIMIT - c->bytes)
        return pi_fail(c,"resource-limit");
    c->work += work; c->bytes += bytes; return 1;
}
/* Pay a complete bounded scan before entering it. Early matches may use less
 * work; the reservation still belongs to this one request, never a new cap. */
static int pi_scan(pi_context *c, size_t rows) {
    return pi_charge(c,rows,0);
}
static int pi_sort_charge(pi_context *c, size_t rows) {
    size_t levels = 0, n = rows;
    while (n > 1u) { n = n / 2u + n % 2u; ++levels; }
    if (levels && rows > (PI_WORK_LIMIT - c->work) / levels)
        return pi_fail(c,"resource-limit");
    return pi_charge(c,rows * levels,0);
}
static int pi_scaled_charge(pi_context *c, size_t rows, size_t scale) {
    if (scale && rows > (PI_WORK_LIMIT - c->work) / scale)
        return pi_fail(c,"resource-limit");
    return pi_charge(c,rows * scale,0);
}
static void *pi_alloc(pi_context *c, size_t count, size_t size) {
    void *p;
    if (size && count > SIZE_MAX / size) { pi_fail(c,"size-overflow"); return NULL; }
    if (!pi_charge(c,1,count * size)) return NULL;
    p = calloc(count ? count : 1u,size ? size : 1u);
    if (!p) pi_fail(c,"out-of-memory");
    return p;
}
static int pi_grow(pi_context *c, void **p, size_t *capacity,
                   size_t need, size_t size) {
    size_t n = *capacity ? *capacity : 8u;
    void *q;
    if (need <= *capacity) return 1;
    while (n < need) {
        if (!pi_charge(c,1,0)) return 0;
        if (n > SIZE_MAX / 2u) return pi_fail(c,"size-overflow");
        n *= 2u;
    }
    if (n > SIZE_MAX / size || !pi_charge(c,1,(n - *capacity) * size)) return 0;
    q = realloc(*p,n * size);
    if (!q) return pi_fail(c,"out-of-memory");
    *p = q; *capacity = n; return 1;
}
static int pi_equal(pi_context *c, const char *a, const char *b) {
    while (*a && *b) {
        if (!pi_charge(c,1,0)) return 0;
        unsigned char x = (unsigned char)*a++, y = (unsigned char)*b++;
        if (x >= 'A' && x <= 'Z') x += 'a' - 'A';
        if (y >= 'A' && y <= 'Z') y += 'a' - 'A';
        if (x != y) return 0;
    }
    return *a == *b;
}
static const chameleon_constant *pi_constant_at(const unsigned char *pool,
        size_t size, size_t offset, size_t minimum) {
    const chameleon_constant *v;
    if (offset > size || size - offset < sizeof(*v)) return NULL;
    v = (const chameleon_constant *)(pool + offset);
    if (v->size_in_pool < minimum || v->size_in_pool > size - offset) return NULL;
    return v;
}
static const chameleon_constant *pi_constant(pi_context *c, size_t offset, size_t minimum) {
    return pi_constant_at(c->pool->data,c->pool->size,offset,minimum);
}
static const string_constant *pi_string_at(const unsigned char *pool,
        size_t size, size_t offset, enum const_pool_type type) {
    const chameleon_constant *v = pi_constant_at(pool,size,offset,offsetof(string_constant,string));
    const string_constant *s = (const string_constant *)v;
    if (!v || v->type != type || s->string_len > v->size_in_pool - offsetof(string_constant,string)) return NULL;
    if (type == STRING_CONST && (s->string_len == v->size_in_pool - offsetof(string_constant,string) || s->string[s->string_len])) return NULL;
    return s;
}
static const char *pi_text(pi_context *c, size_t offset) {
    const string_constant *s = pi_string_at(c->pool->data,c->pool->size,offset,STRING_CONST);
    return s && pi_scan(c,s->string_len) && !memchr(s->string,0,s->string_len) ? s->string : NULL;
}
static size_t pi_append(pi_context *c, const void *bytes, size_t size) {
    size_t offset = c->pool->size, i;
    if (size > INT_MAX || offset > (size_t)INT_MAX - size || !pi_charge(c,1,size) || !pi_scan(c,c->image_count) ||
        !rxbin_byte_buffer_append_bytes(c->pool,(const unsigned char *)bytes,size)) { pi_fail(c,"pool-allocation"); return PI_NONE; }
    for (i = 0; i < c->image_count; ++i) {
        c->images[i].module->constant = c->pool->data;
        c->images[i].module->header.constant_size = c->pool->size;
        c->images[i].module->header.constant_stored_size = c->pool->size;
    }
    return offset;
}
static size_t pi_leaf(pi_context *c, enum const_pool_type type,
                       const void *bytes, size_t length) {
    string_constant *s;
    size_t size, offset;
    if (length > SIZE_MAX - sizeof(*s) - 7u) { pi_fail(c,"size-overflow"); return PI_NONE; }
    if (!pi_scan(c,length)) return PI_NONE;
    size = (sizeof(*s) + length + 7u) & ~(size_t)7u;
    s = pi_alloc(c,1,size); if (!s) return PI_NONE;
    s->base.type = type; s->base.size_in_pool = size;
    s->string_len = length; memcpy(s->string,bytes,length);
#ifndef NUTF8
    if (type == STRING_CONST && utf8nvalid_count(s->string,length,&s->string_chars)) {
        free(s); pi_fail(c,"invalid-diagnostic-UTF8"); return PI_NONE;
    }
#endif
    offset = pi_append(c,s,size); free(s); return offset;
}
static size_t pi_proc_offset(pi_context *c, size_t module, size_t offset) {
    size_t i;
    for (i = 0; i < c->procedure_count; ++i) {
        if (!pi_charge(c,1,0)) return PI_NONE;
        if (c->procedures[i].module == module && c->procedures[i].offset == offset) return i;
    }
    return PI_NONE;
}
static size_t pi_proc_name(pi_context *c, size_t module, const char *name) {
    size_t i, found = PI_NONE;
    for (i = 0; i < c->procedure_count; ++i) {
        if (!pi_charge(c,1,0)) return PI_NONE;
        if (c->procedures[i].module == module && pi_equal(c,c->procedures[i].name,name)) {
            if (found != PI_NONE) { pi_fail(c,"ambiguous-local-procedure"); return PI_NONE; }
            found = i;
        }
    }
    return found;
}
static int pi_proc_compare(const void *left, const void *right) {
    const pi_proc *a = left, *b = right;
    if (a->module != b->module) return a->module < b->module ? -1 : 1;
    if (a->start != b->start) return a->start < b->start ? -1 : 1;
    return a->ordinal < b->ordinal ? -1 : a->ordinal > b->ordinal;
}
static int pi_inventory(pi_context *c) {
    size_t m, i, j;
    if (!pi_scan(c,c->image_count)) return 0;
    for (m = 0; m < c->image_count; ++m) {
        pi_image *image = &c->images[m];
        int at = image->module->header.proc_head;
        size_t ordinal = 0, visits = 0, meta_count = 0;
        while (at >= 0) {
            const proc_constant *p = (const proc_constant *)pi_constant(c,(size_t)at,sizeof(*p));
            pi_proc *row;
            if (!pi_charge(c,1,0) || ++visits > c->pool->size / sizeof(chameleon_constant) ||
                !p || p->base.type != PROC_CONST || p->locals < 0)
                return pi_fail(c,"invalid-local-procedure");
            if (!pi_scan(c,p->base.size_in_pool - offsetof(proc_constant,name))) return 0;
            if (!memchr(p->name,0,p->base.size_in_pool - offsetof(proc_constant,name))) return pi_fail(c,"invalid-local-procedure");
            if (!pi_grow(c,(void **)&c->procedures,&c->procedure_capacity,c->procedure_count + 1u,sizeof(*row))) return 0;
            row = &c->procedures[c->procedure_count++]; memset(row,0,sizeof(*row));
            row->module = m; row->offset = (size_t)at; row->ordinal = ordinal++;
            row->start = p->start; row->end = image->module->header.instruction_size;
            row->locals = row->owned = row->new_owned = row->new_locals = (size_t)p->locals;
            /* Names are immutable leaves in the original selected pool. Copy
             * only this inline PROC string because appending can move it. */
            row->name = pi_alloc(c,strlen(p->name) + 1u,1);
            if (!row->name) return 0;
            memcpy((char *)row->name,p->name,strlen(p->name) + 1u);
            at = p->next;
        }
        at = image->module->header.meta_head; visits = 0;
        while (at >= 0) {
            const meta_entry *p = (const meta_entry *)pi_constant(c,(size_t)at,sizeof(*p));
            if (!pi_charge(c,1,0) || ++visits > c->pool->size / sizeof(chameleon_constant) || !p)
                return pi_fail(c,"invalid-metadata-chain");
            ++meta_count; at = p->next;
        }
        image->metadata = pi_alloc(c,meta_count,sizeof(*image->metadata));
        if (!image->metadata) return 0;
        if (!pi_scan(c,meta_count)) return 0;
        at = image->module->header.meta_head;
        while (at >= 0) {
            const meta_entry *p = (const meta_entry *)pi_constant(c,(size_t)at,sizeof(*p));
            pi_meta *row = &image->metadata[image->metadata_count++];
            row->offset = (size_t)at; row->record = pi_alloc(c,1,p->base.size_in_pool);
            if (!row->record) return 0;
            memcpy(row->record,p,p->base.size_in_pool);
            if (p->base.type == META_INITIALIZER) image->initializer = 1;
            if (p->base.type == META_SOURCE_STEP) {
                uint32_t id = ((const meta_source_step_constant *)p)->step_id;
                if (id > image->next_step) image->next_step = id;
            }
            if (p->base.type == META_INLINE_FRAME) {
                uint32_t id = ((const meta_inline_frame_constant *)p)->frame_id;
                if (id > image->next_frame) image->next_frame = id;
            }
            if (p->base.type == META_INLINE_REGION) {
                uint32_t id = ((const meta_inline_region_constant *)p)->region_id;
                if (id > image->next_region) image->next_region = id;
            }
            at = p->next;
        }
    }
    if (!pi_sort_charge(c,c->procedure_count)) return 0;
    qsort(c->procedures,c->procedure_count,sizeof(*c->procedures),pi_proc_compare);
    for (i = 0; i < c->procedure_count; i = j) {
        size_t end, k;
        j = i + 1u;
        while (j < c->procedure_count && c->procedures[j].module == c->procedures[i].module &&
               c->procedures[j].start == c->procedures[i].start) {
            if (!pi_charge(c,1,0)) return 0;
            ++j;
        }
        end = j < c->procedure_count && c->procedures[j].module == c->procedures[i].module ?
            c->procedures[j].start : c->images[c->procedures[i].module].module->header.instruction_size;
        if (!pi_scan(c,j - i)) return 0;
        for (k = i; k < j; ++k) {
            pi_proc *p = &c->procedures[k];
            p->end = end; p->group = i;
            if (p->start >= p->end) return pi_fail(c,"invalid-procedure-extent");
        }
    }
    for (m = 0; m < c->image_count; ++m) {
        pi_image *image = &c->images[m];
        if (!pi_scan(c,image->metadata_count)) return 0;
        for (j = 0; j < image->metadata_count; ++j) {
            const meta_entry *meta = image->metadata[j].record;
            if (meta->base.type == META_INLINED_PRIVATE) {
                const meta_inlined_private_constant *b = (const meta_inlined_private_constant *)meta;
                size_t owner = pi_proc_offset(c,m,b->procedure);
                if (owner == PI_NONE) return pi_fail(c,"private-binding-owner");
                if (b->owned_locals < c->procedures[owner].owned) c->procedures[owner].owned = b->owned_locals;
            }
        }
    }
    if (!pi_scan(c,c->procedure_count)) return 0;
    for (i = 0; i < c->procedure_count; ++i) c->procedures[i].new_owned = c->procedures[i].owned;
    return 1;
}

/* Equal-start PROC names share one physical interval. A single relocation is
 * valid only when their frame and borrowed suffix have the same meaning. */
static int pi_alias_layouts(pi_context *c) {
    size_t i, j, reg;
    if (!pi_scan(c,c->procedure_count)) return 0;
    for (i = 0; i < c->procedure_count; ++i) {
        pi_proc *p = &c->procedures[i], *group = &c->procedures[p->group];
        if (i == p->group) continue;
        if (p->locals != group->locals || p->owned != group->owned) group->alias_layout = 1;
        else {
            if (!pi_scan(c,p->locals - p->owned)) return 0;
            for (reg = p->owned; reg < p->locals; ++reg) {
                pi_borrow a, b;
                if (!pi_global(c,p,reg,&a) || !pi_global(c,group,reg,&b)) return 0;
                if (a.provider != b.provider || a.global != b.global) group->alias_layout = 1;
            }
        }
    }
    if (!pi_scan(c,c->procedure_count)) return 0;
    for (j = 0; j < c->procedure_count; ++j)
        c->procedures[j].alias_layout = c->procedures[c->procedures[j].group].alias_layout;
    return 1;
}

static int pi_decimal(const char **text, size_t *value) {
    const char *p = *text; size_t n = 0;
    if (!isdigit((unsigned char)*p)) return 0;
    do {
        unsigned d = (unsigned)(*p++ - '0');
        if (n > (SIZE_MAX - d) / 10u) return 0;
        n = n * 10u + d;
    } while (isdigit((unsigned char)*p));
    *text = p; *value = n; return 1;
}
static int pi_form_payload(pi_context *c, const char *payload,
                           char **name, size_t *arity, int *result) {
    const char *p = payload + 13, *end;
    size_t n, flag;
    if (strncmp(payload,"LP1;prepared=",13)) return pi_fail(c,"malformed-LP1");
    end = strchr(p,';');
    if (!end || end == p || (n = (size_t)(end - p)) > 1024u) return pi_fail(c,"malformed-LP1-prepared");
    for (n = 0; p + n < end; ++n) {
        unsigned char ch = (unsigned char)p[n];
        if (ch < 128u && !(isalnum(ch) || strchr("_!?$@#.",ch))) return pi_fail(c,"malformed-LP1-prepared");
    }
    if (isdigit((unsigned char)*p)) return pi_fail(c,"malformed-LP1-prepared");
    *name = pi_alloc(c,n + 1u,1); if (!*name) return 0;
    memcpy(*name,p,n); p = end;
    if (strncmp(p,";arity=",7)) return pi_fail(c,"malformed-LP1-arity");
    p += 7;
    if (!pi_decimal(&p,arity) || *arity > 65535u || strncmp(p,";result=",8)) return pi_fail(c,"malformed-LP1-arity");
    p += 8;
    if (!pi_decimal(&p,&flag) || flag > 1u || *p) return pi_fail(c,"malformed-LP1-result");
    *result = (int)flag; return 1;
}
static int pi_forms(pi_context *c) {
    size_t m, i, j;
    if (!pi_scan(c,c->image_count)) return 0;
    for (m = 0; m < c->image_count; ++m) {
        const module_file *source = c->images[m].source;
        int at = source->header.meta_head;
        size_t visits = 0;
        while (at >= 0) {
            const meta_entry *entry = (const meta_entry *)pi_constant_at(source->constant,source->header.constant_size,(size_t)at,sizeof(*entry));
            if (!pi_charge(c,1,0) || !entry || ++visits > source->header.constant_size / sizeof(chameleon_constant))
                return pi_fail(c,"invalid-source-metadata");
            if (entry->base.type == META_INLINE) {
                const meta_inline_constant *meta = (const meta_inline_constant *)entry;
                const string_constant *payload = pi_string_at(source->constant,source->header.constant_size,meta->payload,STRING_CONST);
                const string_constant *symbol = pi_string_at(source->constant,source->header.constant_size,meta->symbol,STRING_CONST);
                if (!payload || !symbol) return pi_fail(c,"invalid-inline-envelope");
                if (payload->string_len >= 3u && !memcmp(payload->string,"LP1",3u) &&
                    (payload->string_len == 3u || payload->string[3] == ';')) {
                    pi_form form; char *name = NULL; size_t normal = PI_NONE, prepared;
                    if (!pi_scan(c,payload->string_len) || !pi_scan(c,symbol->string_len)) return 0;
                    if (memchr(payload->string,0,payload->string_len) || memchr(symbol->string,0,symbol->string_len) ||
                        !pi_form_payload(c,payload->string,&name,&form.arity,&form.result)) { free(name); return 0; }
                    prepared = pi_proc_name(c,m,name); free(name);
                    if (!pi_scan(c,c->images[m].metadata_count)) return 0;
                    for (i = 0; i < c->images[m].metadata_count; ++i) {
                        const meta_entry *r = c->images[m].metadata[i].record;
                        if (r->base.type == META_FUNC) {
                            const meta_func_constant *f = (const meta_func_constant *)r;
                            const char *text = pi_text(c,f->symbol);
                            if (text && pi_equal(c,text,symbol->string)) {
                                const char *type = pi_text(c,f->type), *args = pi_text(c,f->args);
                                rx_callable_signature signature; size_t k;
                                if (normal != PI_NONE) return pi_fail(c,"duplicate-LP1-normal-contract");
                                normal = pi_proc_offset(c,m,f->func);
                                rx_sig_init_empty(&signature);
                                if (!type || !args || !pi_charge(c,strlen(args) + 1u,strlen(args) * 3u + form.arity * sizeof(rx_callable_arg)) ||
                                    !rx_sig_init_from_parts(&signature,text,type,args)) return pi_fail(c,"invalid-LP1-signature");
                                if (signature.arg_count != form.arity || form.result != !pi_equal(c,type,".void")) {
                                    rx_sig_free(&signature); return pi_fail(c,"LP1-signature-mismatch");
                                }
                                if (!pi_scan(c,signature.arg_count)) { rx_sig_free(&signature); return 0; }
                                for (k = 0; k < signature.arg_count; ++k) {
                                    if (signature.args[k].is_ref || signature.args[k].is_vararg) {
                                        rx_sig_free(&signature); return pi_fail(c,"LP1-unsupported-formal-contract");
                                    }
                                }
                                rx_sig_free(&signature);
                            }
                        }
                    }
                    if (prepared == PI_NONE || normal == PI_NONE ||
                        c->procedures[prepared].group == c->procedures[normal].group) return pi_fail(c,"LP1-body-binding-mismatch");
                    if (!pi_scan(c,c->images[m].metadata_count)) return 0;
                    for (i = 0; i < c->images[m].metadata_count; ++i) {
                        const meta_entry *r = c->images[m].metadata[i].record;
                        if (r->base.type == META_ENTRY_STATE &&
                            (((const meta_entry_state_constant *)r)->procedure == c->procedures[normal].offset ||
                             ((const meta_entry_state_constant *)r)->procedure == c->procedures[prepared].offset))
                            return pi_fail(c,"LP1-program-entry-only");
                    }
                    form.module = m; form.prepared = c->procedures[prepared].alias_layout ? prepared : c->procedures[prepared].group;
                    form.normal = normal;
                    if (!pi_scan(c,c->form_count)) return 0;
                    for (j = 0; j < c->form_count; ++j)
                        if (c->forms[j].normal == normal || c->forms[j].prepared == prepared) return pi_fail(c,"duplicate-LP1-binding");
                    if (!pi_grow(c,(void **)&c->forms,&c->form_capacity,c->form_count + 1u,sizeof(form))) return 0;
                    c->forms[c->form_count++] = form;
                }
            }
            at = entry->next;
        }
    }
    return 1;
}

static int pi_hot_sites(pi_context *c) {
    const char *p = getenv("CREXX_L_INLINER_HOT");
    size_t length, i;
    if (!p || !*p) return 1;
    length = strlen(p);
    if (length > 2048u || !pi_charge(c,length,0)) return pi_fail(c,"hot-list-too-long");
    while (*p) {
        const char *name, *slash; size_t n, ordinal;
        pi_hot *h;
        if (c->hot_count == PI_SITE_LIMIT || strncmp(p,"0/",2)) return pi_fail(c,"invalid-hot-selector");
        name = p + 2; slash = strchr(name,'/');
        if (!slash || slash == name) return pi_fail(c,"invalid-hot-selector");
        n = (size_t)(slash - name); p = slash + 1;
        if (!pi_decimal(&p,&ordinal) || !ordinal || ordinal > PI_WORK_LIMIT || (*p && *p != ';'))
            return pi_fail(c,"invalid-hot-ordinal");
        h = &c->hot[c->hot_count++]; h->name = pi_alloc(c,n + 1u,1);
        if (!h->name) return 0;
        memcpy(h->name,name,n); h->ordinal = ordinal;
        if (!pi_scan(c,c->hot_count - 1u)) return 0;
        for (i = 0; i + 1u < c->hot_count; ++i)
            if (pi_equal(c,c->hot[i].name,h->name) && c->hot[i].ordinal == ordinal) return pi_fail(c,"duplicate-hot-selector");
        if (*p == ';' && !*++p) return pi_fail(c,"empty-hot-selector");
    }
    return 1;
}
static int pi_selected(pi_context *c, const pi_proc *p, size_t ordinal,
                        const char *policy) {
    size_t i; int selected = !strcmp(policy,"all-legal");
    if (!pi_scan(c,c->hot_count)) return 0;
    for (i = 0; i < c->hot_count; ++i) {
        if (c->hot[i].ordinal == ordinal && c->hot[i].caller == p->group) {
            c->hot[i].found = 1; selected = 1;
        }
    }
    return selected;
}
static int pi_bind_hot(pi_context *c) {
    size_t i;
    if (!pi_scan(c,c->hot_count)) return 0;
    for (i = 0; i < c->hot_count; ++i) {
        size_t caller = pi_proc_name(c,0,c->hot[i].name);
        if (caller == PI_NONE) return pi_fail(c,"hot-original-site-not-found");
        c->hot[i].caller = c->procedures[caller].group;
    }
    return 1;
}
static size_t pi_target(pi_context *c, size_t module, size_t offset) {
    const chameleon_constant *entry = pi_constant(c,offset,sizeof(*entry));
    size_t i, found = PI_NONE;
    if (!entry) { pi_fail(c,"invalid-procedure-operand"); return PI_NONE; }
    if (entry->type == BINARY_CONST) {
        const string_constant *s = pi_string_at(c->pool->data,c->pool->size,offset,BINARY_CONST);
        rxinl_qualified_proc_view q;
        if (!s || !rxinl_qualified_proc_decode(s->string,s->string_len,&q) || !q.sealed || q.image_module >= c->image_count) {
            pi_fail(c,"invalid-qualified-procedure"); return PI_NONE;
        }
        if (!pi_scan(c,c->procedure_count)) return PI_NONE;
        for (i = 0; i < c->procedure_count; ++i)
            if (c->procedures[i].module == q.image_module && c->procedures[i].ordinal == q.provider_procedure) return i;
        pi_fail(c,"missing-qualified-procedure"); return PI_NONE;
    }
    if (entry->type != PROC_CONST || entry->size_in_pool < sizeof(proc_constant)) {
        pi_fail(c,"invalid-procedure-operand"); return PI_NONE;
    }
    found = pi_proc_offset(c,module,offset);
    if (found != PI_NONE) return found;
    {
        const proc_constant *p = (const proc_constant *)entry;
        const expose_proc_constant *imported = (const expose_proc_constant *)pi_constant(c,p->exposed,sizeof(*imported));
        const char *name;
        if (!imported || imported->base.type != EXPOSE_PROC_CONST || !imported->imported || imported->procedure != offset ||
            !memchr(imported->index,0,imported->base.size_in_pool - offsetof(expose_proc_constant,index))) return PI_NONE;
        name = imported->index;
        for (i = 0; i < c->procedure_count; ++i) {
            const proc_constant *candidate = (const proc_constant *)pi_constant(c,c->procedures[i].offset,sizeof(*candidate));
            const expose_proc_constant *exposure = (const expose_proc_constant *)pi_constant(c,candidate->exposed,sizeof(*exposure));
            if (!pi_charge(c,1,0)) return PI_NONE;
            if (exposure && exposure->base.type == EXPOSE_PROC_CONST && !exposure->imported &&
                exposure->procedure == c->procedures[i].offset &&
                memchr(exposure->index,0,exposure->base.size_in_pool - offsetof(expose_proc_constant,index)) && pi_equal(c,name,exposure->index)) {
                if (found != PI_NONE) { pi_fail(c,"ambiguous-selected-provider"); return PI_NONE; }
                found = i;
            }
        }
    }
    return found;
}
static int pi_body_check(pi_context *c, const pi_form *form) {
    const pi_proc *p = &c->procedures[form->prepared];
    const module_file *module = c->images[p->module].module;
    const bin_code *code = (const bin_code *)module->instructions;
    size_t at = p->start, width, j;
    while (at < p->end) {
        int opcode = code[at].instruction.opcode;
        OpFormat format = rxbin_opcode_format(opcode);
        RxOpEffects effects = rxop_effects(opcode);
        if (!format || rxop_clone_category(opcode) == RXOP_CLONE_MISSING || !pi_charge(c,1,0)) return pi_fail(c,"LP1-invalid-instruction");
        width = rxop_format_operand_count(format);
        if (width >= p->end - at || code[at].instruction.no_ops != (int)width) return pi_fail(c,"LP1-invalid-body-boundary");
        if (rxop_return_kind(opcode)) {
            if (opcode != OP_RET || at + 1u != p->end) return pi_fail(c,"LP1-nonnormalized-return");
        } else if (at + width + 1u == p->end) return pi_fail(c,"LP1-missing-return-seam");
        for (j = 0; j < width; ++j) {
            size_t reg = code[at + j + 1u].index;
            if (!pi_charge(c,1,0)) return 0;
            if (rxop_format_operand_type(format,j) == OP_REG && reg >= p->locals + (size_t)module->header.globals) {
                size_t arg = reg - p->locals - (size_t)module->header.globals;
                if (arg > form->arity) return pi_fail(c,"LP1-argument-out-of-bounds");
                if (!arg) {
                    if (!form->result || opcode != OP_COPY_REG_REG || j != 0u) return pi_fail(c,"LP1-result-receiver-contract");
                } else if (rxop_effect_writes_operand(&effects,j) || rxop_binding_action(opcode) != RXOP_BINDING_NONE)
                    return pi_fail(c,"LP1-stable-input-contract");
            }
            if (rxop_format_operand_type(format,j) == OP_ID && (reg < p->start || reg >= p->end))
                return pi_fail(c,"LP1-foreign-control-target");
        }
        at += width + 1u;
    }
    return at == p->end;
}

/* Count-final compiler normal form, not an alias or point-flow solver. The
 * literal must follow every possible integer writer/callback/control entry;
 * unrelated flag writes can follow it. Never infer root isolation from an R
 * spelling. The original counted call remains when this fact is unavailable. */
static int pi_known_count(pi_context *c, const pi_proc *p, size_t site,
                           size_t reg, size_t *count) {
    const bin_code *code = c->images[p->module].module->instructions;
    size_t at = p->start; int known = 0; rxinteger value = 0;
    if (c->images[p->module].entries[site]) return 0;
    while (at < site) {
        int opcode = code[at].instruction.opcode;
        OpFormat format = rxbin_opcode_format(opcode);
        size_t width = rxop_format_operand_count(format), j;
        RxOpEffects effects = rxop_effects(opcode);
        if (!pi_charge(c,1 + width,0)) return 0;
        if (c->images[p->module].entries[at]) known = 0;
        if (width >= site - at && at + width + 1u != site) return 0;
        if (effects.flow != FLOW_NEXT || rxop_call_invokes(opcode) || rxop_binding_action(opcode) != RXOP_BINDING_NONE || effects.implicit != RXOP_IMPLICIT_NONE)
            known = 0;
        if (effects.state != RXOP_EFFECT_CLASSIFIED || rxop_callback_obligations(opcode) ||
            (effects.semantics & (RXOP_SEM_ALIAS_CREATE | RXOP_SEM_REFERENCE_CREATE |
                                 RXOP_SEM_REFERENCE_WRITE | RXOP_SEM_INDIRECT_WRITE))) known = 0;
        for (j = 0; j < width; ++j) {
            if (rxop_format_operand_type(format,j) == OP_REG &&
                rxop_component_may_writes(opcode,j) & RXOP_COMPONENT_INTEGER) known = 0;
        }
        if ((opcode == OP_LOAD_REG_INT || opcode == OP_LOADSETTP_REG_INT_INT || opcode == OP_LOADSETTP2_REG_INT_REG_INT) &&
            code[at + 1u].index == reg) { known = 1; value = code[at + 2u].iconst; }
        at += width + 1u;
    }
    if (known && value >= 0 && (uint64_t)value <= SIZE_MAX) { *count = (size_t)value; return 1; }
    return 0;
}

static size_t pi_jump_table(pi_context *, const pi_proc *, const pi_site *, size_t);

static int pi_control_entries(pi_context *c, size_t m) {
    {
        pi_image *image = &c->images[m]; const bin_code *code = image->module->instructions;
        size_t size = image->module->header.instruction_size, at = 0;
        if (image->entries) return 1;
        image->entries = pi_alloc(c,size + 1u,1); if (!image->entries) return 0;
        while (at < size) {
            int opcode = code[at].instruction.opcode;
            OpFormat format = rxbin_opcode_format(opcode); size_t width = rxop_format_operand_count(format), j;
            if (!format || width >= size - at || !pi_charge(c,1 + width,0)) return pi_fail(c,"invalid-control-inventory");
            for (j = 0; j < width; ++j)
                if (rxop_format_operand_type(format,j) == OP_ID) {
                    size_t target = code[at + j + 1u].index;
                    if (target >= size) return pi_fail(c,"invalid-control-target");
                    image->entries[target] = 1;
                }
            /* Table destinations are structural entries, not unknown flow
             * that poisons unrelated count producers throughout a frame. */
            if (rxop_effects(opcode).semantics & RXOP_SEM_INDIRECT_BRANCH) {
                size_t i, operand;
                if (!pi_scan(c,c->procedure_count)) return 0;
                for (i = 0; i < c->procedure_count; ++i) if (c->procedures[i].module == m &&
                    at >= c->procedures[i].start && at < c->procedures[i].end) {
                    if (!pi_scan(c,width)) return 0;
                    for (operand = 0; operand < width; ++operand) if (rxop_operand_relocation(opcode,operand) == RXOP_RELOC_JUMP_TABLE) {
                        size_t table;
                        c->mark_targets = 1;
                        table = pi_jump_table(c,&c->procedures[i],NULL,code[at + operand + 1u].index);
                        c->mark_targets = 0;
                        if (table == PI_NONE) return 0;
                    }
                    break;
                }
            }
            at += width + 1u;
        }
    }
    return 1;
}
static int pi_prefix_count_register(const char *prefix, const bin_code *row,
                                    size_t *reg) {
    /* The canonical call prefixes contain at most one final SWAP. Walk that
     * binding permutation backwards before asking for the incoming count. */
    const char *p = strstr(prefix,"swap:");
    size_t a, b;
    if (!p) return 1;
    p += 5;
    if (!pi_decimal(&p,&a) || *p++ != ':' || !pi_decimal(&p,&b) || *p || !a || !b) return 0;
    if (*reg == row[a].index) *reg = row[b].index;
    else if (*reg == row[b].index) *reg = row[a].index;
    return 1;
}
static int pi_prepared_regions(pi_context *c, size_t procedure) {
    pi_proc *p = &c->procedures[procedure];
    const pi_image *image = &c->images[p->module];
    size_t i;
    if (p->cold_regions) return p->cold_regions == 2;
    if (!pi_scan(c,image->metadata_count)) return 0;
    p->cold_regions = 1;
    for (i = 0; i < image->metadata_count; ++i) {
        const meta_entry *entry = image->metadata[i].record;
        if (entry->base.type == META_INLINE_REGION && pi_meta_owner(c,p->module,entry) == p) {
            p->cold_regions = 2; return 1;
        }
    }
    return 0;
}
static int pi_sites(pi_context *c, const char *policy) {
    size_t i, j, selected = 0;
    if (!pi_scan(c,c->form_count) || !pi_scan(c,c->procedure_count)) return 0;
    for (i = 0; i < c->form_count; ++i) if (!pi_body_check(c,&c->forms[i])) return 0;
    for (i = 0; i < c->procedure_count; ++i) {
        pi_proc *p = &c->procedures[i];
        const bin_code *code = c->images[p->module].module->instructions;
        size_t at = p->start, ordinal = 0; int carrier = 0;
        if (p->group != i) continue;
        if (!pi_scan(c,c->form_count)) return 0;
        for (j = 0; j < c->form_count; ++j)
            if (c->procedures[c->forms[j].prepared].group == i) carrier = 1;
        if (carrier) continue;
        while (at < p->end) {
            int opcode = code[at].instruction.opcode;
            OpFormat format = rxbin_opcode_format(opcode);
            size_t width = rxop_format_operand_count(format);
            RxOpCallContract call = rxop_call_contract(opcode);
            if (!format || width >= p->end - at || !pi_charge(c,1 + width,0)) return pi_fail(c,"invalid-call-inventory");
            if (rxop_call_invokes(opcode)) {
                pi_site *s; size_t target = PI_NONE;
                ++ordinal;
                if (!pi_selected(c,p,ordinal,policy)) { ++c->unselected; goto next_instruction; }
                /* Reserve the retained site's mandatory teardown visit now;
                 * failure cleanup cannot itself stop at a resource limit. */
                if (!pi_charge(c,1,0)) return 0;
                if (!pi_grow(c,(void **)&c->sites,&c->site_capacity,c->site_count + 1u,sizeof(*s))) return 0;
                s = &c->sites[c->site_count++]; memset(s,0,sizeof(*s));
                s->caller = i; s->at = at; s->width = width + 1u; s->ordinal = ordinal;
                s->form = PI_NONE; s->result = PI_NONE; s->opcode = opcode;
                s->selected = pi_selected(c,p,ordinal,policy);
                s->reason = s->selected ? "no-prepared-form" : "not-selected";
                if (call.kind == RXOP_CALL_DIRECT) target = pi_target(c,p->module,code[at + call.target_operand].index);
                else if (s->selected) s->reason = "dynamic-target";
                if (c->error) return 0;
                if (!pi_scan(c,c->form_count)) return 0;
                for (j = 0; j < c->form_count; ++j) if (c->forms[j].normal == target) { s->form = j; break; }
                if (s->selected && s->form != PI_NONE) {
                    const pi_form *form = &c->forms[s->form];
                    const pi_proc *body = &c->procedures[form->prepared];
                    size_t count = 0, k;
                    const char *actual = call.actual_operands;
                    s->reason = NULL;
                    if (p->alias_layout) s->reason = "caller-alias-layout";
                    else if (body->alias_layout) s->reason = "prepared-alias-layout";
                    /* Executable cold regions have an exact runtime PROC
                     * owner. Equal frame layouts do not merge local aliases'
                     * owners, and sibling overlapping range copies are not a
                     * codec representation. Scalar aliases remain eligible. */
                    else if (i + 1u < c->procedure_count && c->procedures[i + 1u].group == i &&
                             pi_prepared_regions(c,form->prepared)) s->reason = "caller-alias-cold-owner";
                    else if (c->images[form->module].initializer && form->module != p->module) s->reason = "provider-initializer";
                    else if (c->procedures[target].group == i) s->reason = "recursive-site";
                    else if (body->end - body->start > PI_BODY_LIMIT) s->reason = "body-bound";
                    else if (selected >= PI_SITE_LIMIT || body->end - body->start > PI_GROWTH_LIMIT - c->growth) s->reason = "growth-bound";
                    if (c->error) return 0;
                    if (call.result_operand) s->result = code[at + call.result_operand].index;
                    if (call.count_operand) {
                        size_t reg = code[at + call.count_operand].index;
                        if (!s->reason && !pi_control_entries(c,p->module)) return 0;
                        if (!s->reason && (!pi_prefix_count_register(call.prefix,code + at,&reg) || !pi_known_count(c,p,at,reg,&count))) s->reason = "dynamic-count";
                    } else if (actual && *actual) {
                        const char *a = actual;
                        do { size_t operand; if (!pi_decimal(&a,&operand)) return pi_fail(c,"invalid-call-actual-recipe"); ++count; } while (*a++ == ',');
                    }
                    if (!s->reason && count != form->arity) return pi_fail(c,"LP1-call-arity-mismatch");
                    s->count = count;
                    if (!s->reason) {
                        if (!pi_scan(c,count)) return 0;
                        s->actuals = pi_alloc(c,count,sizeof(*s->actuals));
                        s->map = pi_alloc(c,body->end - body->start + 1u,sizeof(*s->map));
                        if (!s->actuals || !s->map) return 0;
                        if (call.window_operand) {
                            size_t base = code[at + call.window_operand].index;
                            if (base >= p->locals || count >= p->locals - base) { s->reason = "call-window-bounds"; }
                            else for (k = 0; k < count; ++k) s->actuals[k] = base + k + 1u;
                        } else {
                            const char *a = actual;
                            for (k = 0; k < count; ++k) {
                                size_t operand; if (!pi_decimal(&a,&operand)) return pi_fail(c,"invalid-call-actual-recipe");
                                s->actuals[k] = code[at + operand].index; if (*a == ',') ++a;
                            }
                        }
                        if (!s->reason) {
                            s->local_base = p->new_owned;
                            if (body->owned > (size_t)INT_MAX - p->new_owned) return pi_fail(c,"local-index-overflow");
                            p->new_owned += body->owned;
                            ++selected; c->growth += body->end - body->start;
                        }
                    }
                }
            }
next_instruction:
            at += width + 1u;
        }
    }
    if (!pi_scan(c,c->hot_count)) return 0;
    for (i = 0; i < c->hot_count; ++i) if (!c->hot[i].found) return pi_fail(c,"hot-original-site-not-found");
    return !c->error;
}

static int pi_live_site(const pi_site *s) { return s->selected && !s->reason; }
static pi_site *pi_site_at(pi_context *c, size_t caller, size_t at) {
    size_t lo = 0, hi = c->site_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2u; const pi_site *s = &c->sites[mid];
        if (!pi_charge(c,1,0)) return NULL;
        if (s->caller < caller || (s->caller == caller && s->at < at)) lo = mid + 1u;
        else hi = mid;
    }
    if (lo < c->site_count && c->sites[lo].caller == caller && c->sites[lo].at == at && pi_live_site(&c->sites[lo])) return &c->sites[lo];
    return NULL;
}
static int pi_global(pi_context *c, const pi_proc *p, size_t reg,
                      pi_borrow *binding) {
    const module_file *module = c->images[p->module].module;
    size_t i;
    if (reg >= p->locals && reg - p->locals < (size_t)module->header.globals) {
        binding->provider = p->module; binding->global = reg - p->locals; return 1;
    }
    if (reg < p->owned || reg >= p->locals) return pi_fail(c,"invalid-borrowed-register");
    for (i = 0; i < c->images[p->module].metadata_count; ++i) {
        const meta_entry *r = c->images[p->module].metadata[i].record;
        if (!pi_charge(c,1,0)) return 0;
        if (r->base.type == META_INLINED_PRIVATE) {
            const meta_inlined_private_constant *b = (const meta_inlined_private_constant *)r;
            if (b->procedure == p->offset && b->local_index == reg) {
                const string_constant *s = pi_string_at(c->pool->data,c->pool->size,b->provider,BINARY_CONST);
                rxinl_module_ref_view q;
                if (!s || !rxinl_module_ref_decode(s->string,s->string_len,&q) || !q.sealed || q.image_module >= c->image_count ||
                    b->global_index >= (uint32_t)c->images[q.image_module].module->header.globals) return pi_fail(c,"invalid-private-provider");
                binding->provider = q.image_module; binding->global = b->global_index; return 1;
            }
        }
    }
    return pi_fail(c,"missing-private-binding");
}
static size_t pi_borrow_slot(pi_context *c, pi_site *site,
                             const pi_proc *p, size_t reg, int create) {
    pi_borrow binding; size_t i;
    if (!pi_global(c,p,reg,&binding)) return PI_NONE;
    if (!pi_scan(c,site->borrow_count)) return PI_NONE;
    for (i = 0; i < site->borrow_count; ++i)
        if (site->borrows[i].provider == binding.provider && site->borrows[i].global == binding.global) return i;
    if (!create) { pi_fail(c,"unprepared-global-map"); return PI_NONE; }
    if (!pi_grow(c,(void **)&site->borrows,&site->borrow_capacity,site->borrow_count + 1u,sizeof(binding))) return PI_NONE;
    site->borrows[site->borrow_count] = binding;
    return site->borrow_count++;
}
/* Both native META_REG and R-source TRACE records hold packed physical
 * register coordinates. TRACE's register_type is a presentation hint, not a
 * bank selector (rxasmete / tracecontroller.capture_result_target). */
static int pi_metadata_register(const meta_entry *entry, size_t *reg) {
    if (entry->base.type == META_REG) {
        *reg = ((const meta_reg_constant *)entry)->reg; return 1;
    }
    if (entry->base.type == META_TRACE_EVENT) {
        const meta_trace_event_constant *trace = (const meta_trace_event_constant *)entry;
        if (trace->value_source == RXBIN_TRACE_VALUE_REGISTER && trace->value_ref != RXBIN_TRACE_REF_NONE) {
            *reg = trace->value_ref; return 1;
        }
    }
    return 0;
}
static int pi_discover_borrows(pi_context *c) {
    size_t i, j;
    if (!pi_scan(c,c->site_count)) return 0;
    for (i = 0; i < c->site_count; ++i) {
        pi_site *s = &c->sites[i];
        const pi_proc *p;
        const module_file *module;
        const bin_code *code;
        size_t at;
        if (!pi_live_site(s)) continue;
        p = &c->procedures[c->forms[s->form].prepared]; module = c->images[p->module].module; code = module->instructions;
        if (!pi_scan(c,p->locals - p->owned)) return 0;
        for (j = p->owned; j < p->locals; ++j) if (pi_borrow_slot(c,s,p,j,1) == PI_NONE) return 0;
        at = p->start;
        while (at < p->end) {
            int opcode = code[at].instruction.opcode;
            OpFormat format = rxbin_opcode_format(opcode); size_t width = rxop_format_operand_count(format);
            if (!pi_charge(c,1,0)) return 0;
            for (j = 0; j < width; ++j) {
                size_t reg = code[at + j + 1u].index;
                if (!pi_charge(c,1,0)) return 0;
                if (rxop_format_operand_type(format,j) == OP_REG && reg >= p->owned &&
                    reg < p->locals + (size_t)module->header.globals && pi_borrow_slot(c,s,p,reg,1) == PI_NONE) return 0;
            }
            at += width + 1u;
        }
        if (!pi_scan(c,c->images[p->module].metadata_count)) return 0;
        for (j = 0; j < c->images[p->module].metadata_count; ++j) {
            const meta_entry *entry = c->images[p->module].metadata[j].record;
            size_t reg;
            if (entry->base.type != META_REG && entry->base.type != META_TRACE_EVENT && entry->base.type != META_INLINE_EXIT) continue;
            if (pi_meta_owner(c,p->module,entry) != p) continue;
            if (pi_metadata_register(entry,&reg) && reg >= p->owned && reg < p->locals + (size_t)module->header.globals &&
                pi_borrow_slot(c,s,p,reg,1) == PI_NONE) return 0;
            if (entry->base.type == META_INLINE_EXIT) {
                const meta_inline_exit_constant *a = (const meta_inline_exit_constant *)entry;
                if (a->bank1 == RXBIN_INLINE_BANK_G && pi_borrow_slot(c,s,p,p->locals + a->index1,1) == PI_NONE) return 0;
                if ((a->kind == RXBIN_INLINE_ACTION_LINK || a->kind == RXBIN_INLINE_ACTION_SWAP) &&
                    a->bank2 == RXBIN_INLINE_BANK_G && pi_borrow_slot(c,s,p,p->locals + a->index2,1) == PI_NONE) return 0;
            }
        }
        if (!pi_scan(c,s->borrow_count)) return 0;
        for (j = 0; j < s->borrow_count; ++j)
            if (c->images[s->borrows[j].provider].initializer && s->borrows[j].provider != c->procedures[s->caller].module) {
                /* A borrowed suffix is linked at caller frame entry. It may
                 * not advance a provider's reached initializer ingress. */
                s->reason = "borrowed-provider-initializer"; break;
            }
    }
    return 1;
}
/* Clone-owned cells precede every original R cell. Thus all original packed
 * coordinates shift by C unless a new borrowed suffix adds K at the R/G seam. */
static int pi_assign_locals(pi_context *c) {
    size_t i;
    if (!pi_scan(c,c->procedure_count) || !pi_scan(c,c->site_count)) return 0;
    for (i = 0; i < c->procedure_count; ++i) c->procedures[i].new_owned = c->procedures[i].owned;
    for (i = 0; i < c->site_count; ++i) if (pi_live_site(&c->sites[i])) {
        pi_site *s = &c->sites[i]; pi_proc *caller = &c->procedures[s->caller];
        const pi_proc *body = &c->procedures[c->forms[s->form].prepared];
        s->local_base = caller->new_owned - caller->owned;
        if (body->owned > (size_t)INT_MAX - caller->new_owned) return pi_fail(c,"local-index-overflow");
        caller->new_owned += body->owned;
    }
    if (!pi_scan(c,c->procedure_count) || !pi_scan(c,c->site_count)) return 0;
    for (i = 0; i < c->procedure_count; ++i)
        c->procedures[i].new_locals = c->procedures[i].new_owned + c->procedures[i].locals - c->procedures[i].owned;
    for (i = 0; i < c->site_count; ++i) if (pi_live_site(&c->sites[i])) {
        pi_site *s = &c->sites[i]; pi_proc *caller = &c->procedures[s->caller];
        s->borrow_base = caller->new_locals;
        if (s->borrow_count > (size_t)INT_MAX - caller->new_locals) return pi_fail(c,"local-index-overflow");
        caller->new_locals += s->borrow_count;
    }
    if (!pi_scan(c,c->procedure_count)) return 0;
    for (i = 0; i < c->procedure_count; ++i) {
        pi_proc *p = &c->procedures[i];
        if (!p->alias_layout) {
            p->new_owned = c->procedures[p->group].new_owned;
            p->new_locals = c->procedures[p->group].new_locals;
        }
    }
    return 1;
}
static size_t pi_caller_register(pi_context *c, const pi_proc *p, size_t reg) {
    size_t delta = reg < p->locals ? p->new_owned - p->owned : p->new_locals - p->locals;
    size_t result;
    if (reg > SIZE_MAX - delta) { pi_fail(c,"register-index-overflow"); return PI_NONE; }
    result = reg + delta;
    if (result > INT_MAX) { pi_fail(c,"register-index-overflow"); return PI_NONE; }
    return result;
}
static size_t pi_register(pi_context *c, const pi_proc *p, pi_site *s, size_t reg) {
    const pi_proc *caller;
    size_t globals = (size_t)c->images[p->module].module->header.globals, slot;
    if (!s) return pi_caller_register(c,p,reg);
    caller = &c->procedures[s->caller];
    if (reg < p->owned) return s->local_base + reg;
    if (reg < p->locals + globals) {
        slot = pi_borrow_slot(c,s,p,reg,0);
        return slot == PI_NONE ? PI_NONE : s->borrow_base + slot;
    }
    reg -= p->locals + globals;
    if (!reg) {
        if (s->result == PI_NONE) { pi_fail(c,"uncaptured-prepared-result"); return PI_NONE; }
        return pi_caller_register(c,caller,s->result);
    }
    if (reg > s->count) { pi_fail(c,"prepared-argument-out-of-bounds"); return PI_NONE; }
    return pi_caller_register(c,caller,s->actuals[reg - 1u]);
}

/* An implicit window must remain one contiguous sequence, including its
 * count anchor. Prefix growth alone is affine for the entire old frame. A
 * newly borrowed suffix, or a prepared actual map, can break that relation. */
static int pi_window_affine(pi_context *c, const pi_proc *p, pi_site *site,
                             size_t at, const bin_code *row, size_t *known) {
    RxOpCallContract call = rxop_call_contract(row->instruction.opcode);
    size_t base, reg, count, mapped, j;
    *known = PI_NONE;
    if (!call.window_operand) return 1;
    base = row[call.window_operand].index;
    if (!site && (p->new_locals - p->locals == p->new_owned - p->owned || base >= p->locals)) return 1;
    if (!pi_control_entries(c,p->module)) return 0;
    reg = row[call.count_operand].index;
    if (!pi_prefix_count_register(call.prefix,row,&reg) || !pi_known_count(c,p,at,reg,&count)) return 0;
    if (count > PI_WORK_LIMIT || base > SIZE_MAX - count) return 0;
    if (site) {
        size_t globals = (size_t)c->images[p->module].module->header.globals;
        if (base + count > p->locals + globals + c->forms[site->form].arity) return 0;
        /* a0 is an output-only receiver, not a window count/input cell. */
        if (base <= p->locals + globals && base + count >= p->locals + globals) return 0;
    }
    *known = count;
    mapped = pi_register(c,p,site,base);
    if (mapped == PI_NONE || !pi_scan(c,count)) return 0;
    for (j = 1u; j <= count; ++j) {
        size_t next = pi_register(c,p,site,base + j);
        if (next == PI_NONE || mapped > SIZE_MAX - j || next != mapped + j) return 0;
    }
    return !c->error;
}
/* The existing plain fixed-argument ABI has no split prefix checkpoint and
 * is available only for bytecode targets, never an unresolved/native call. */
static int pi_fixed_window(pi_context *c, const pi_proc *p, pi_site *site,
                            size_t at, const bin_code *row, size_t count) {
    unsigned char **fixed = site ? &site->fixed : &c->images[p->module].fixed;
    size_t target;
    if (row->instruction.opcode != OP_CALL_REG_FUNC_REG || !count || count > 4u) return 0;
    target = pi_target(c,p->module,row[2].index);
    if (target == PI_NONE) return 0;
    if (c->images[c->procedures[target].module].initializer &&
        c->procedures[target].module != c->procedures[site ? site->caller : p->group].module) return 0;
    if (!*fixed) {
        size_t size = site ? p->end - p->start : c->images[p->module].module->header.instruction_size;
        *fixed = pi_alloc(c,size,1);
        if (!*fixed) return 0;
    }
    (*fixed)[site ? at - p->start : at] = (unsigned char)count;
    return 1;
}
static unsigned pi_fixed_count(const pi_context *c, const pi_proc *p,
                                const pi_site *site, const bin_code *row) {
    const unsigned char *fixed = site ? site->fixed : c->images[p->module].fixed;
    const bin_code *code = c->images[p->module].module->instructions;
    return fixed ? fixed[(size_t)(row - code) - (site ? p->start : 0u)] : 0u;
}
static int pi_windows(pi_context *c) {
    size_t i, j;
    if (!pi_scan(c,c->site_count)) return 0;
    for (i = 0; i < c->site_count; ++i) {
        pi_site *site = &c->sites[i];
        const pi_proc *p;
        const bin_code *code;
        size_t at;
        if (!pi_live_site(site)) continue;
        p = &c->procedures[c->forms[site->form].prepared];
        code = c->images[p->module].module->instructions;
        for (at = p->start; at < p->end;) {
            size_t width = rxop_format_operand_count(rxbin_opcode_format(code[at].instruction.opcode)) + 1u;
            size_t known;
            if (!pi_charge(c,1,0)) return 0;
            if (!pi_window_affine(c,p,site,at,code + at,&known) &&
                !pi_fixed_window(c,p,site,at,code + at,known)) { site->reason = "prepared-window-layout"; break; }
            at += width;
        }
        if (c->error) return 0;
    }
    if (!pi_assign_locals(c) || !pi_scan(c,c->procedure_count)) return 0;
    for (i = 0; i < c->procedure_count; ++i) {
        const pi_proc *p = &c->procedures[i];
        const bin_code *code;
        size_t at;
        int affine = 1;
        if (p->group != i || p->new_locals - p->locals == p->new_owned - p->owned) continue;
        code = c->images[p->module].module->instructions;
        for (at = p->start; at < p->end;) {
            size_t width = rxop_format_operand_count(rxbin_opcode_format(code[at].instruction.opcode)) + 1u;
            size_t known;
            if (!pi_charge(c,1,0)) return 0;
            if (!pi_site_at(c,i,at) && !pi_window_affine(c,p,NULL,at,code + at,&known) &&
                !pi_fixed_window(c,p,NULL,at,code + at,known)) { affine = 0; break; }
            at += width;
        }
        if (c->error) return 0;
        if (!affine) {
            if (c->images[p->module].fixed) {
                if (!pi_scan(c,p->end - p->start)) return 0;
                memset(c->images[p->module].fixed + p->start,0,p->end - p->start);
            }
            if (!pi_scan(c,c->site_count)) return 0;
            for (j = 0; j < c->site_count; ++j)
                if (c->sites[j].caller == i && pi_live_site(&c->sites[j]) && c->sites[j].borrow_count)
                    c->sites[j].reason = "caller-borrow-window-layout";
        }
    }
    return pi_assign_locals(c);
}
static size_t pi_label(pi_context *c, const pi_proc *p, const pi_site *s, size_t target) {
    size_t value;
    if (s) {
        if (target < p->start || target > p->end) { pi_fail(c,"foreign-prepared-label"); return PI_NONE; }
        value = s->map[target - p->start];
    } else {
        if (target > c->images[p->module].module->header.instruction_size) { pi_fail(c,"invalid-caller-label"); return PI_NONE; }
        value = c->images[p->module].map[target];
    }
    if (value == PI_NONE) pi_fail(c,"label-not-instruction-boundary");
    return value;
}
static size_t pi_normal_width(pi_context *c, const pi_proc *p, pi_site *s,
                               const bin_code *row, int *opcode) {
    RxOpEffects effects;
    unsigned fixed = pi_fixed_count(c,p,s,row);
    *opcode = row->instruction.opcode; effects = rxop_effects(*opcode);
    if (fixed) {
        static const int variants[] = { 0, OP_CALL1_REG_FUNC_REG, OP_CALL2_REG_FUNC_REG_REG,
            OP_CALL3_REG_FUNC_REG_REG_REG, OP_CALL4_REG_FUNC_REG_REG_REG_REG };
        *opcode = variants[fixed]; return fixed + 3u;
    }
    if (s && *opcode == OP_RET) return 0;
    /* CALL without a result receiver ignores RET's value. Its prepared COPY
     * is optional only in this exact receiver-less ABI case; evaluate the
     * result-producing body and preserve all other cleanup. */
    if (s && s->result == PI_NONE && *opcode == OP_COPY_REG_REG &&
        row[1].index == p->locals + (size_t)c->images[p->module].module->header.globals) return 0;
    if (effects.implicit == RXOP_IMPLICIT_LOCAL_R0_READ_WRITE ||
        effects.implicit == RXOP_IMPLICIT_LOCAL_R1_READ_WRITE ||
        effects.implicit == RXOP_IMPLICIT_LOCAL_R2_READ_WRITE) {
        size_t reg = effects.implicit == RXOP_IMPLICIT_LOCAL_R0_READ_WRITE ? 0u : effects.implicit == RXOP_IMPLICIT_LOCAL_R1_READ_WRITE ? 1u : 2u;
        size_t mapped = pi_register(c,p,s,reg);
        if (mapped != reg) { *opcode = rxop_explicit_variant(*opcode); return 2u; }
    }
    if (s && effects.implicit == RXOP_IMPLICIT_ARGUMENT_INDEX) {
        *opcode = OP_LINK_REG_REG; return 3u;
    }
    if (s && effects.implicit == RXOP_IMPLICIT_CAPTURED_ARGUMENT_INDEX) {
        pi_fail(c,"LP1-dynamic-argument-selector"); return 0;
    }
    return rxop_format_operand_count(rxbin_opcode_format(*opcode)) + 1u;
}
static size_t pi_prefix_width(pi_context *c, int opcode) {
    RxOpCallContract call = rxop_call_contract(opcode);
    if (!*call.prefix) return 0;
    if (!strncmp(call.prefix,"clear:",6)) return 2u;
    if (!strncmp(call.prefix,"swap:",5) || !strncmp(call.prefix,"flags:",6))
        return strchr(call.prefix,';') ? 4u : 3u;
    pi_fail(c,"unknown-call-prefix-recipe"); return 0;
}
static int pi_layout(pi_context *c) {
    size_t m, owner_index = 0, at, out, j, growth = 0;
    if (!pi_scan(c,c->image_count) || !pi_scan(c,c->procedure_count)) return 0;
    for (m = 0; m < c->image_count; ++m) {
        pi_image *image = &c->images[m];
        size_t size = image->module->header.instruction_size;
        image->map = pi_alloc(c,size + 1u,sizeof(*image->map));
        if (!image->map) return 0;
        if (!pi_scan(c,size + 1u)) return 0;
        for (j = 0; j <= size; ++j) image->map[j] = PI_NONE;
        at = out = 0;
        while (at < size) {
            const bin_code *row = (const bin_code *)image->module->instructions + at;
            size_t width = rxop_format_operand_count(rxbin_opcode_format(row->instruction.opcode)) + 1u;
            size_t owner; pi_site *site;
            while (owner_index < c->procedure_count && (c->procedures[owner_index].module < m ||
                (c->procedures[owner_index].module == m && c->procedures[owner_index].end <= at))) ++owner_index;
            owner = owner_index < c->procedure_count && c->procedures[owner_index].module == m && at >= c->procedures[owner_index].start ? owner_index : PI_NONE;
            if (owner == PI_NONE || width > size - at || !pi_charge(c,1,0)) return pi_fail(c,"invalid-module-layout");
            image->map[at] = out; site = pi_site_at(c,owner,at);
            if (site) {
                const pi_proc *body = &c->procedures[c->forms[site->form].prepared];
                const bin_code *source = c->images[body->module].module->instructions;
                size_t source_at = body->start;
                site->new_start = out;
                out += pi_prefix_width(c,site->opcode);
                if (!pi_scan(c,body->end - body->start + 1u)) return 0;
                for (j = 0; j <= body->end - body->start; ++j) site->map[j] = PI_NONE;
                while (source_at < body->end) {
                    int normalized;
                    size_t old_width = rxop_format_operand_count(rxbin_opcode_format(source[source_at].instruction.opcode)) + 1u;
                    if (!pi_charge(c,1,0)) return 0;
                    site->map[source_at - body->start] = out;
                    out += pi_normal_width(c,body,site,source + source_at,&normalized);
                    source_at += old_width;
                }
                site->map[body->end - body->start] = out; site->new_end = out;
            } else {
                int normalized;
                out += pi_normal_width(c,&c->procedures[owner],NULL,row,&normalized);
            }
            if (c->error || out > SIZE_MAX / sizeof(bin_code)) return 0;
            at += width;
        }
        image->map[size] = out; image->new_size = out;
        if (out > size) {
            if (out - size > PI_GROWTH_LIMIT - growth) return pi_fail(c,"growth-bound");
            growth += out - size;
        }
        image->new_code = pi_alloc(c,out,sizeof(bin_code));
        if (!image->new_code) return 0;
    }
    return !c->error;
}

static uint32_t pi_u32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8u | (uint32_t)p[2] << 16u | (uint32_t)p[3] << 24u;
}
static void pi_put32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8u);
    p[2] = (unsigned char)(v >> 16u); p[3] = (unsigned char)(v >> 24u);
}
static int pi_range(size_t size, size_t at, size_t length) { return at <= size && length <= size - at; }
static int pi_table_target(pi_context *c, const pi_proc *p, const pi_site *s,
                            unsigned char *bytes, size_t size, size_t offset) {
    size_t target;
    if (!pi_range(size,offset,4u)) return pi_fail(c,"invalid-jump-table");
    if (c->mark_targets) {
        target = pi_u32(bytes + offset);
        if (target >= c->images[p->module].module->header.instruction_size) return pi_fail(c,"invalid-jump-target");
        c->images[p->module].entries[target] = 1; return pi_charge(c,1,0);
    }
    target = pi_label(c,p,s,pi_u32(bytes + offset));
    if (target == PI_NONE || target > UINT32_MAX) return pi_fail(c,"jump-target-overflow");
    pi_put32(bytes + offset,(uint32_t)target); return pi_charge(c,1,0);
}
static size_t pi_jump_table(pi_context *c, const pi_proc *p, const pi_site *s, size_t offset) {
    const string_constant *constant = pi_string_at(c->pool->data,c->pool->size,offset,BINARY_CONST);
    unsigned char *bytes, *seen = NULL;
    size_t size, count, i, result = PI_NONE;
    if (!constant || constant->string_len < RX_JTABLE_HEADER_SIZE) { pi_fail(c,"invalid-jump-table"); return PI_NONE; }
    size = constant->string_len;
    if (!pi_scan(c,size)) return PI_NONE;
    bytes = pi_alloc(c,size,1); if (!bytes) return PI_NONE;
    memcpy(bytes,constant->string,size); count = pi_u32(bytes + 8u);
    if (bytes[0] == RX_JTABLE_ALG_LINEAR) {
        if (count > (size - RX_JTABLE_HEADER_SIZE) / RX_JTABLE_LINEAR_ENTRY_SIZE) goto invalid;
        for (i = 0; i < count; ++i)
            if (!pi_table_target(c,p,s,bytes,size,RX_JTABLE_HEADER_SIZE + i * RX_JTABLE_LINEAR_ENTRY_SIZE + 8u)) goto done;
    } else if (bytes[0] == RX_JTABLE_ALG_OPENHASH) {
        size_t slots;
        if (size < RX_JTABLE_OPEN_HEADER_SIZE) goto invalid;
        slots = pi_u32(bytes + 12u);
        if (!slots || slots > (size - RX_JTABLE_OPEN_HEADER_SIZE) / RX_JTABLE_OPEN_SLOT_SIZE) goto invalid;
        if (!pi_scan(c,slots)) goto done;
        for (i = 0; i < slots; ++i) {
            size_t at = RX_JTABLE_OPEN_HEADER_SIZE + i * RX_JTABLE_OPEN_SLOT_SIZE;
            if (pi_u32(bytes + at + 4u) != RX_JTABLE_OPEN_EMPTY && !pi_table_target(c,p,s,bytes,size,at + 12u)) goto done;
        }
    } else if (bytes[0] == RX_JTABLE_ALG_ACPH) {
        size_t *pending, used = 0, capacity = 0;
        if (size < RX_JTABLE_ACPH_HEADER_SIZE) goto invalid;
        seen = pi_alloc(c,size,1); pending = NULL;
        if (!seen || !pi_grow(c,(void **)&pending,&capacity,1u,sizeof(*pending))) { free(pending); goto done; }
        pending[used++] = pi_u32(bytes + 12u);
        while (used) {
            size_t node = pending[--used], slots, j;
            if (!pi_charge(c,1,0)) { free(pending); goto done; }
            if (!pi_range(size,node,RX_JTABLE_ACPH_NODE_SIZE)) { free(pending); goto invalid; }
            if (seen[node]) { free(pending); goto invalid; }
            seen[node] = 1; slots = (size_t)bytes[node + 4u] | (size_t)bytes[node + 5u] << 8u;
            if (slots > (size - node - RX_JTABLE_ACPH_NODE_SIZE) / RX_JTABLE_ACPH_SLOT_SIZE) { free(pending); goto invalid; }
            for (j = 0; j < slots; ++j) {
                size_t at = node + RX_JTABLE_ACPH_NODE_SIZE + j * RX_JTABLE_ACPH_SLOT_SIZE;
                size_t value = pi_u32(bytes + at + 4u);
                if (!pi_charge(c,1,0)) { free(pending); goto done; }
                if (bytes[at + 2u] == RX_JTABLE_ACPH_SLOT_LEAF) {
                    if (!pi_range(size,value,RX_JTABLE_ACPH_LEAF_SIZE) || seen[value] ||
                        !pi_table_target(c,p,s,bytes,size,value + 8u)) { free(pending); goto invalid; }
                    seen[value] = 1;
                } else if (bytes[at + 2u] == RX_JTABLE_ACPH_SLOT_CHILD) {
                    if (!pi_grow(c,(void **)&pending,&capacity,used + 1u,sizeof(*pending))) { free(pending); goto done; }
                    pending[used++] = value;
                } else if (bytes[at + 2u] != RX_JTABLE_ACPH_SLOT_EMPTY) { free(pending); goto invalid; }
            }
        }
        free(pending);
    } else goto invalid;
    result = c->mark_targets ? offset : pi_leaf(c,BINARY_CONST,bytes,size); goto done;
invalid:
    pi_fail(c,"invalid-jump-table");
done:
    free(seen); free(bytes); return result;
}
static size_t pi_add_metadata(pi_context *c, size_t module, const meta_entry *entry) {
    pi_image *image = &c->images[module]; size_t offset;
    if (!pi_grow(c,(void **)&image->added,&image->added_capacity,image->added_count + 1u,sizeof(*image->added))) return PI_NONE;
    offset = pi_append(c,entry,entry->base.size_in_pool);
    if (offset != PI_NONE) image->added[image->added_count++] = offset;
    return offset;
}
static size_t pi_import(pi_context *c, size_t module, size_t provider, size_t offset) {
    const proc_constant *proc = (const proc_constant *)pi_constant(c,offset,sizeof(*proc));
    const expose_proc_constant *exposure;
    char *name; size_t size, i, new_offset; int at, last = -1;
    if (!proc || proc->base.type != PROC_CONST) { pi_fail(c,"invalid-import-procedure"); return PI_NONE; }
    exposure = (const expose_proc_constant *)pi_constant(c,proc->exposed,sizeof(*exposure));
    if (!exposure || exposure->base.type != EXPOSE_PROC_CONST || !exposure->imported || exposure->procedure != offset ||
        !memchr(exposure->index,0,exposure->base.size_in_pool - offsetof(expose_proc_constant,index))) {
        pi_fail(c,"invalid-import-exposure"); return PI_NONE;
    }
    size = exposure->base.size_in_pool;
    name = pi_alloc(c,strlen(exposure->index) + 1u,1); if (!name) return PI_NONE;
    memcpy(name,exposure->index,strlen(exposure->index) + 1u);
    at = c->images[module].module->header.expose_head;
    while (at >= 0) {
        const chameleon_constant *entry = pi_constant(c,(size_t)at,sizeof(*entry));
        if (!pi_charge(c,1,0) || !entry) { free(name); return PI_NONE; }
        last = at;
        if (entry->type == EXPOSE_PROC_CONST) {
            const expose_proc_constant *p = (const expose_proc_constant *)entry;
            if (pi_equal(c,p->index,name)) { size_t existing = p->procedure; free(name); return existing; }
            at = p->next;
        } else if (entry->type == EXPOSE_REG_CONST) at = ((const expose_reg_constant *)entry)->next;
        else { free(name); pi_fail(c,"invalid-exposure-chain"); return PI_NONE; }
    }
    {
        expose_proc_constant *copy = pi_alloc(c,1,size);
        proc = (const proc_constant *)pi_constant(c,offset,sizeof(*proc));
        exposure = (const expose_proc_constant *)pi_constant(c,proc->exposed,sizeof(*exposure));
        if (!copy) { free(name); return PI_NONE; }
        memcpy(copy,exposure,size); copy->next = -1;
        new_offset = pi_append(c,copy,size); free(copy);
    }
    if (new_offset == PI_NONE) { free(name); return PI_NONE; }
    if (last < 0) c->images[module].module->header.expose_head = (int)new_offset;
    else {
        chameleon_constant *entry = (chameleon_constant *)(c->pool->data + (size_t)last);
        if (entry->type == EXPOSE_PROC_CONST) ((expose_proc_constant *)entry)->next = (int)new_offset;
        else ((expose_reg_constant *)entry)->next = (int)new_offset;
    }
    if (!pi_scan(c,c->images[provider].metadata_count)) { free(name); return PI_NONE; }
    for (i = 0; i < c->images[provider].metadata_count; ++i) {
        const meta_entry *entry = c->images[provider].metadata[i].record;
        size_t symbol = PI_NONE;
        if (entry->base.type == META_FUNC && ((const meta_func_constant *)entry)->func == offset)
            symbol = ((const meta_func_constant *)entry)->symbol;
        if (entry->base.type == META_PROVIDER) symbol = ((const meta_provider_constant *)entry)->symbol;
        if (entry->base.type == META_AUTOLOAD) symbol = ((const meta_autoload_constant *)entry)->symbol;
        if (symbol != PI_NONE) {
            const char *text = pi_text(c,symbol);
            if (text && pi_equal(c,text,name)) {
                meta_entry *copy = pi_alloc(c,1,entry->base.size_in_pool);
                if (!copy) { free(name); return PI_NONE; }
                memcpy(copy,entry,entry->base.size_in_pool); copy->address = 0; copy->prev = copy->next = -1;
                if (pi_add_metadata(c,module,copy) == PI_NONE) { free(copy); free(name); return PI_NONE; }
                free(copy);
            }
        }
    }
    free(name); return offset;
}
static size_t pi_procedure_operand(pi_context *c, const pi_proc *p,
                                    const pi_site *s, size_t offset) {
    size_t target;
    const pi_proc *caller = s ? &c->procedures[s->caller] : p;
    if (!s || p->module == caller->module) return offset;
    target = pi_target(c,p->module,offset);
    if (c->error) return PI_NONE;
    if (target == PI_NONE) return pi_import(c,caller->module,p->module,offset);
    {
        const pi_proc *q = &c->procedures[target];
        char text[80]; unsigned char *bytes = NULL; size_t length = 0, result;
        snprintf(text,sizeof(text),"@%lu::%lu",(unsigned long)q->module,(unsigned long)q->ordinal);
        if (!rxinl_qualified_proc_from_text(text,&bytes,&length) || !rxinl_qualified_proc_seal(bytes,length)) {
            free(bytes); pi_fail(c,"qualified-procedure-construction"); return PI_NONE;
        }
        result = pi_leaf(c,BINARY_CONST,bytes,length); free(bytes); return result;
    }
}

static int pi_emit_prefix(pi_context *c, const pi_proc *p, const pi_site *s, bin_code *out) {
    const bin_code *row = (const bin_code *)c->images[p->module].module->instructions + s->at;
    const char *recipe = rxop_call_contract(s->opcode).prefix, *q = recipe;
    size_t a, b, d, width = pi_prefix_width(c,s->opcode);
    if (!width) return !c->error;
    if (!strncmp(q,"clear:",6)) {
        q += 6; if (!pi_decimal(&q,&a) || *q) return pi_fail(c,"invalid-call-clear-recipe");
        out[0].instruction.opcode = OP_NULL_REG; out[0].instruction.no_ops = 1;
        out[1].index = pi_caller_register(c,p,row[a].index);
    } else if (!strncmp(q,"swap:",5)) {
        q += 5; if (!pi_decimal(&q,&a) || *q++ != ':' || !pi_decimal(&q,&b) || *q) return pi_fail(c,"invalid-call-swap-recipe");
        out[0].instruction.opcode = OP_SWAP_REG_REG; out[0].instruction.no_ops = 2;
        out[1].index = pi_caller_register(c,p,row[a].index); out[2].index = pi_caller_register(c,p,row[b].index);
    } else if (!strncmp(q,"flags:",6)) {
        q += 6; if (!pi_decimal(&q,&a) || *q++ != ':' || !pi_decimal(&q,&b)) return pi_fail(c,"invalid-call-flags-recipe");
        out[1].index = pi_caller_register(c,p,row[a].index); out[2] = row[b];
        if (*q) {
            size_t first;
            if (strncmp(q,";swap:",6)) return pi_fail(c,"invalid-call-prefix-recipe");
            q += 6;
            if (!pi_decimal(&q,&first) || first != a || *q++ != ':' || !pi_decimal(&q,&d) || *q) return pi_fail(c,"invalid-call-prefix-recipe");
            out[0].instruction.opcode = OP_SETTPSWAP_REG_INT_REG; out[0].instruction.no_ops = 3;
            out[3].index = pi_caller_register(c,p,row[d].index);
        } else { out[0].instruction.opcode = OP_SETTP_REG_INT; out[0].instruction.no_ops = 2; }
    } else return pi_fail(c,"unknown-call-prefix-recipe");
    return !c->error;
}
static int pi_emit_row(pi_context *c, const pi_proc *p, pi_site *s,
                        const bin_code *row, bin_code *out) {
    int opcode, original = row->instruction.opcode;
    RxOpEffects effects = rxop_effects(original);
    size_t width = pi_normal_width(c,p,s,row,&opcode), j;
    OpFormat format = rxbin_opcode_format(original);
    if (!width) return !c->error;
    out[0].instruction.opcode = opcode; out[0].instruction.no_ops = (int)width - 1;
    if (opcode != original) {
        unsigned fixed = pi_fixed_count(c,p,s,row);
        if (fixed) {
            out[1].index = pi_register(c,p,s,row[1].index);
            out[2].index = pi_procedure_operand(c,p,s,row[2].index);
            if (!pi_scan(c,fixed)) return 0;
            for (j = 0; j < fixed; ++j) out[j + 3u].index = pi_register(c,p,s,row[3].index + j + 1u);
            return !c->error;
        }
        if (effects.implicit == RXOP_IMPLICIT_LOCAL_R0_READ_WRITE || effects.implicit == RXOP_IMPLICIT_LOCAL_R1_READ_WRITE || effects.implicit == RXOP_IMPLICIT_LOCAL_R2_READ_WRITE) {
            size_t reg = effects.implicit == RXOP_IMPLICIT_LOCAL_R0_READ_WRITE ? 0u : effects.implicit == RXOP_IMPLICIT_LOCAL_R1_READ_WRITE ? 1u : 2u;
            out[1].index = pi_register(c,p,s,reg); return !c->error;
        }
        if (effects.implicit == RXOP_IMPLICIT_ARGUMENT_INDEX) {
            rxinteger arg = row[2].iconst;
            if (arg <= 0 || (uint64_t)arg > c->forms[s->form].arity) return pi_fail(c,"LP1-private-count-or-invalid-argument-selector");
            out[1].index = pi_register(c,p,s,row[1].index);
            out[2].index = pi_register(c,p,s,p->locals + (size_t)c->images[p->module].module->header.globals + (size_t)arg);
            return !c->error;
        }
    }
    for (j = 0; j + 1u < width; ++j) {
        RxOpRelocationKind kind = rxop_operand_relocation(original,j);
        out[j + 1u] = row[j + 1u];
        if (!pi_charge(c,1,0)) return 0;
        if (rx_graph_operand_kind(original,(unsigned)j) != RX_GRAPH_OPERAND_NONE) continue;
        switch (kind) {
            case RXOP_RELOC_REGISTER:
                out[j + 1u].index = pi_register(c,p,s,row[j + 1u].index); break;
            case RXOP_RELOC_LOCAL_INDEX:
                /* Incompatible alias layouts stay byte-for-byte in their
                 * original register coordinate system; no one alias's local
                 * extent can validate the other entry's retained operands. */
                if (!s && p->alias_layout) break;
                if (row[j + 1u].iconst < 0 || (uint64_t)row[j + 1u].iconst >= p->locals) return pi_fail(c,"invalid-implicit-local-index");
                out[j + 1u].iconst = (rxinteger)pi_register(c,p,s,(size_t)row[j + 1u].iconst); break;
            case RXOP_RELOC_LABEL:
                out[j + 1u].index = pi_label(c,p,s,row[j + 1u].index); break;
            case RXOP_RELOC_PROCEDURE:
                out[j + 1u].index = pi_procedure_operand(c,p,s,row[j + 1u].index); break;
            case RXOP_RELOC_JUMP_TABLE:
                out[j + 1u].index = pi_jump_table(c,p,s,row[j + 1u].index); break;
            case RXOP_RELOC_UNKNOWN: return pi_fail(c,"unknown-operand-relocation");
            default: break;
        }
    }
    (void)format;
    return !c->error;
}
static int pi_emit_code(pi_context *c) {
    size_t i;
    if (!pi_scan(c,c->procedure_count)) return 0;
    for (i = 0; i < c->procedure_count; ++i) {
        const pi_proc *p = &c->procedures[i]; pi_image *image = &c->images[p->module];
        const bin_code *code = image->module->instructions; size_t at = p->start;
        if (p->group != i) continue;
        while (at < p->end) {
            pi_site *s = pi_site_at(c,i,at);
            size_t width = rxop_format_operand_count(rxbin_opcode_format(code[at].instruction.opcode)) + 1u;
            if (!pi_charge(c,1,0)) return 0;
            if (s) {
                const pi_proc *body = &c->procedures[c->forms[s->form].prepared];
                const bin_code *source = c->images[body->module].module->instructions;
                size_t source_at = body->start;
                if (!pi_emit_prefix(c,p,s,image->new_code + s->new_start)) return 0;
                while (source_at < body->end) {
                    size_t source_width = rxop_format_operand_count(rxbin_opcode_format(source[source_at].instruction.opcode)) + 1u;
                    if (!pi_charge(c,1,0)) return 0;
                    if (!pi_emit_row(c,body,s,source + source_at,image->new_code + s->map[source_at - body->start])) return 0;
                    source_at += source_width;
                }
            } else if (!pi_emit_row(c,p,NULL,code + at,image->new_code + image->map[at])) return 0;
            at += width;
        }
    }
    return 1;
}
static const pi_proc *pi_address_owner(pi_context *c, size_t module, size_t address) {
    size_t lo = 0, hi = c->procedure_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2u; const pi_proc *p = &c->procedures[mid];
        if (!pi_charge(c,1,0)) return NULL;
        if (p->module < module || (p->module == module && p->end <= address)) lo = mid + 1u;
        else hi = mid;
    }
    if (lo < c->procedure_count && c->procedures[lo].module == module && address >= c->procedures[lo].start) return &c->procedures[lo];
    return NULL;
}
static const pi_proc *pi_meta_owner(pi_context *c, size_t module, const meta_entry *entry) {
    size_t procedure = PI_NONE, i;
    uint32_t region = 0;
    if (entry->base.type == META_INLINE_REGION) procedure = ((const meta_inline_region_constant *)entry)->procedure;
    if (entry->base.type == META_INLINED_PRIVATE) procedure = ((const meta_inlined_private_constant *)entry)->procedure;
    if (entry->base.type == META_ENTRY_STATE) procedure = ((const meta_entry_state_constant *)entry)->procedure;
    if (entry->base.type == META_INLINE_RANGE) region = ((const meta_inline_range_constant *)entry)->region_id;
    if (entry->base.type == META_INLINE_EXIT) region = ((const meta_inline_exit_constant *)entry)->region_id;
    if (region) for (i = 0; i < c->images[module].metadata_count; ++i) {
        const meta_entry *r = c->images[module].metadata[i].record;
        if (!pi_charge(c,1,0)) return NULL;
        if (r->base.type == META_INLINE_REGION && ((const meta_inline_region_constant *)r)->region_id == region) {
            procedure = ((const meta_inline_region_constant *)r)->procedure; break;
        }
    }
    if (procedure != PI_NONE) {
        size_t owner = pi_proc_offset(c,module,procedure);
        if (owner != PI_NONE && !c->procedures[owner].alias_layout) owner = c->procedures[owner].group;
        return owner == PI_NONE ? NULL : &c->procedures[owner];
    }
    if (entry->base.type == META_INLINE_MAP) return pi_address_owner(c,module,((const meta_inline_map_constant *)entry)->start);
    return pi_address_owner(c,module,entry->address);
}
static int pi_bank(pi_context *c, const pi_proc *p, pi_site *site,
                     uint32_t *bank, uint32_t *index) {
    const pi_proc *caller = site ? &c->procedures[site->caller] : p;
    size_t globals = (size_t)c->images[p->module].module->header.globals;
    size_t caller_globals = (size_t)c->images[caller->module].module->header.globals;
    size_t reg = *index, mapped;
    if (*bank == RXBIN_INLINE_BANK_G) reg += p->locals;
    else if (*bank == RXBIN_INLINE_BANK_A) reg += p->locals + globals;
    else if (*bank != RXBIN_INLINE_BANK_R) return pi_fail(c,"invalid-inline-action-bank");
    mapped = pi_register(c,p,site,reg); if (mapped == PI_NONE) return 0;
    if (mapped < caller->new_locals) { *bank = RXBIN_INLINE_BANK_R; *index = (uint32_t)mapped; }
    else if (mapped - caller->new_locals < caller_globals) { *bank = RXBIN_INLINE_BANK_G; *index = (uint32_t)(mapped - caller->new_locals); }
    else { *bank = RXBIN_INLINE_BANK_A; *index = (uint32_t)(mapped - caller->new_locals - caller_globals); }
    return 1;
}
static int pi_relocate_meta(pi_context *c, const pi_proc *p, pi_site *s, meta_entry *entry) {
    size_t original = entry->address;
    if (s && (original < p->start || original >= p->end)) {
        if (entry->base.type == META_INLINE_MAP) original = ((const meta_inline_map_constant *)entry)->start;
        else if (entry->base.type == META_INLINE_RANGE) original = ((const meta_inline_range_constant *)entry)->start;
        else if (entry->base.type == META_INLINE_EXIT) original = ((const meta_inline_exit_constant *)entry)->start;
    }
    if (p) entry->address = pi_label(c,p,s,original);
    else {
        if (original > c->images[s ? c->procedures[s->caller].module : 0].module->header.instruction_size) return pi_fail(c,"metadata-address-out-of-bounds");
    }
    switch (entry->base.type) {
        case META_REG: {
            meta_reg_constant *r = (meta_reg_constant *)entry;
            /* Header register metadata is rejected by rxasgrmr.y; option
             * text never changes this procedure-local packed coordinate. */
            if (p) r->reg = pi_register(c,p,s,r->reg);
            break;
        }
        case META_TRACE_EVENT: {
            meta_trace_event_constant *t = (meta_trace_event_constant *)entry;
            if (p && t->value_source == RXBIN_TRACE_VALUE_REGISTER && t->value_ref != RXBIN_TRACE_REF_NONE) {
                t->value_ref = pi_register(c,p,s,t->value_ref);
            }
            break;
        }
        case META_INLINE_MAP: {
            meta_inline_map_constant *map = (meta_inline_map_constant *)entry;
            map->start = pi_label(c,p,s,map->start); map->end = pi_label(c,p,s,map->end); break;
        }
        case META_INLINE_RANGE: {
            meta_inline_range_constant *range = (meta_inline_range_constant *)entry;
            range->start = pi_label(c,p,s,range->start); range->end = pi_label(c,p,s,range->end); break;
        }
        case META_INLINE_EXIT: {
            meta_inline_exit_constant *a = (meta_inline_exit_constant *)entry;
            a->start = pi_label(c,p,s,a->start); a->end = pi_label(c,p,s,a->end);
            if (a->kind != RXBIN_INLINE_ACTION_NUMERIC || a->source == RXBIN_INLINE_SOURCE_OWNED_BASE)
                if (!pi_bank(c,p,s,&a->bank1,&a->index1)) return 0;
            if (a->kind == RXBIN_INLINE_ACTION_LINK || a->kind == RXBIN_INLINE_ACTION_SWAP)
                if (!pi_bank(c,p,s,&a->bank2,&a->index2)) return 0;
            break;
        }
        case META_INLINED_PRIVATE: {
            meta_inlined_private_constant *b = (meta_inlined_private_constant *)entry;
            if (s) return pi_fail(c,"unexpected-cloned-private-record");
            b->local_index = (uint32_t)pi_register(c,p,NULL,b->local_index); b->owned_locals = (uint32_t)p->new_owned; break;
        }
        default: break;
    }
    return !c->error;
}

typedef struct pi_id { uint32_t old, new_id; } pi_id;
static uint32_t pi_id_get(pi_context *c, pi_id *ids, size_t *count,
                           uint32_t old, uint32_t *next) {
    size_t i;
    if (!old) return 0;
    if (!pi_scan(c,*count)) return 0;
    for (i = 0; i < *count; ++i) if (ids[i].old == old) return ids[i].new_id;
    if (*next == UINT32_MAX) { pi_fail(c,"inline-identity-overflow"); return 0; }
    ids[*count].old = old; ids[*count].new_id = ++*next;
    return ids[(*count)++].new_id;
}
static uint32_t pi_diagnostic_parent(pi_context *c, const pi_proc *p, size_t at) {
    size_t i;
    if (!pi_scan(c,c->images[p->module].metadata_count)) return 0;
    for (i = 0; i < c->images[p->module].metadata_count; ++i) {
        const meta_entry *entry = c->images[p->module].metadata[i].record;
        if (entry->base.type == META_INLINE_MAP) {
            const meta_inline_map_constant *map = (const meta_inline_map_constant *)entry;
            if (map->start <= at && at < map->end) return map->frame_id;
        }
    }
    return 0;
}
static uint32_t pi_region_parent(pi_context *c, const pi_proc *p, size_t at) {
    size_t i, extent = PI_NONE; uint32_t parent = 0;
    if (!pi_scan(c,c->images[p->module].metadata_count)) return 0;
    for (i = 0; i < c->images[p->module].metadata_count; ++i) {
        const meta_entry *entry = c->images[p->module].metadata[i].record;
        if (entry->base.type == META_INLINE_RANGE) {
            const meta_inline_range_constant *range = (const meta_inline_range_constant *)entry;
            if (range->start <= at && at < range->end && range->end - range->start < extent) {
                parent = range->region_id; extent = range->end - range->start;
            }
        }
    }
    return parent;
}
static uint32_t pi_callsite_step(pi_context *c, const pi_proc *p, size_t at) {
    size_t i, address = p->start; uint32_t id = 0;
    if (!pi_scan(c,c->images[p->module].metadata_count)) return 0;
    for (i = 0; i < c->images[p->module].metadata_count; ++i) {
        const meta_entry *entry = c->images[p->module].metadata[i].record;
        if (entry->base.type == META_SOURCE_STEP && entry->address >= address && entry->address <= at) {
            address = entry->address; id = ((const meta_source_step_constant *)entry)->step_id;
        }
    }
    return id;
}
static int pi_map_record(pi_context *c, size_t module, size_t start, size_t end, uint32_t frame) {
    meta_inline_map_constant map;
    if (start == end) return 1;
    if (start > end) return pi_fail(c,"invalid-diagnostic-range");
    memset(&map,0,sizeof(map)); map.base.base.type = META_INLINE_MAP; map.base.base.size_in_pool = sizeof(map);
    map.base.prev = map.base.next = -1; map.base.address = start;
    map.start = start; map.end = end; map.frame_id = frame;
    return pi_add_metadata(c,module,&map.base) != PI_NONE;
}
static int pi_clone_metadata(pi_context *c, pi_site *s) {
    const pi_form *form = &c->forms[s->form];
    const pi_proc *p = &c->procedures[form->prepared], *caller = &c->procedures[s->caller];
    pi_image *source = &c->images[p->module], *destination = &c->images[caller->module];
    pi_id *steps = NULL, *frames = NULL, *regions = NULL;
    size_t step_count = 0, frame_count = 0, region_count = 0, i, cursor;
    uint32_t root_frame, region_parent = pi_region_parent(c,caller,s->at);
    int ok = 0;
    meta_inline_frame_constant root;
    if (s->new_start == s->new_end) return 1;
    steps = pi_alloc(c,source->metadata_count + 1u,sizeof(*steps));
    frames = pi_alloc(c,source->metadata_count + 1u,sizeof(*frames));
    regions = pi_alloc(c,source->metadata_count + 1u,sizeof(*regions));
    if (!steps || !frames || !regions) goto done;
    if (destination->next_frame == UINT32_MAX) { pi_fail(c,"inline-identity-overflow"); goto done; }
    root_frame = ++destination->next_frame;
    memset(&root,0,sizeof(root)); root.base.base.type = META_INLINE_FRAME; root.base.base.size_in_pool = sizeof(root);
    root.base.prev = root.base.next = -1; root.base.address = s->new_start;
    root.frame_id = root_frame; root.parent_id = pi_diagnostic_parent(c,caller,s->at);
    root.callsite_step_id = pi_callsite_step(c,caller,s->at);
    root.module_name = pi_leaf(c,STRING_CONST,source->module->name,strlen(source->module->name));
    root.procedure_name = pi_leaf(c,STRING_CONST,c->procedures[form->normal].name,strlen(c->procedures[form->normal].name));
    if (root.module_name == PI_NONE || root.procedure_name == PI_NONE || pi_add_metadata(c,caller->module,&root.base) == PI_NONE) goto done;
    if (!pi_scan(c,source->metadata_count)) goto done;
    for (i = 0; i < source->metadata_count; ++i) {
        const meta_entry *entry = source->metadata[i].record;
        if (pi_meta_owner(c,p->module,entry) != p) continue;
        if (entry->base.type == META_SOURCE_STEP)
            (void)pi_id_get(c,steps,&step_count,((const meta_source_step_constant *)entry)->step_id,&destination->next_step);
        if (entry->base.type == META_INLINE_FRAME)
            (void)pi_id_get(c,frames,&frame_count,((const meta_inline_frame_constant *)entry)->frame_id,&destination->next_frame);
        if (entry->base.type == META_INLINE_REGION)
            (void)pi_id_get(c,regions,&region_count,((const meta_inline_region_constant *)entry)->region_id,&destination->next_region);
    }
    if (c->error) goto done;
    if (!pi_scan(c,source->metadata_count)) goto done;
    for (i = 0; i < source->metadata_count; ++i) {
        const meta_entry *entry = source->metadata[i].record;
        meta_entry *copy;
        if (pi_meta_owner(c,p->module,entry) != p) continue;
        switch (entry->base.type) {
            case META_REG: case META_CLEAR: case META_CONST:
            case META_SOURCE_STEP: case META_TRACE_EVENT:
            case META_INLINE_FRAME: case META_INLINE_MAP:
            case META_INLINE_REGION: case META_INLINE_RANGE: case META_INLINE_EXIT: break;
            default: continue;
        }
        copy = pi_alloc(c,1,entry->base.size_in_pool); if (!copy) goto done;
        memcpy(copy,entry,entry->base.size_in_pool); copy->prev = copy->next = -1;
        if (!pi_relocate_meta(c,p,s,copy)) { free(copy); goto done; }
        if ((copy->base.type == META_INLINE_MAP && ((meta_inline_map_constant *)copy)->start == ((meta_inline_map_constant *)copy)->end) ||
            (copy->base.type == META_INLINE_RANGE && ((meta_inline_range_constant *)copy)->start == ((meta_inline_range_constant *)copy)->end) ||
            (copy->base.type == META_INLINE_EXIT && ((meta_inline_exit_constant *)copy)->start == ((meta_inline_exit_constant *)copy)->end)) {
            free(copy); continue;
        }
        switch (copy->base.type) {
            case META_SOURCE_STEP: {
                meta_source_step_constant *r = (meta_source_step_constant *)copy;
                r->step_id = pi_id_get(c,steps,&step_count,r->step_id,&destination->next_step);
                r->flags |= RXBIN_SOURCE_INLINED; break;
            }
            case META_TRACE_EVENT: {
                meta_trace_event_constant *r = (meta_trace_event_constant *)copy;
                r->source_step_id = pi_id_get(c,steps,&step_count,r->source_step_id,&destination->next_step); break;
            }
            case META_INLINE_FRAME: {
                meta_inline_frame_constant *r = (meta_inline_frame_constant *)copy;
                r->frame_id = pi_id_get(c,frames,&frame_count,r->frame_id,&destination->next_frame);
                r->parent_id = r->parent_id ? pi_id_get(c,frames,&frame_count,r->parent_id,&destination->next_frame) : root_frame;
                r->callsite_step_id = pi_id_get(c,steps,&step_count,r->callsite_step_id,&destination->next_step); break;
            }
            case META_INLINE_MAP: {
                meta_inline_map_constant *r = (meta_inline_map_constant *)copy;
                r->frame_id = pi_id_get(c,frames,&frame_count,r->frame_id,&destination->next_frame); break;
            }
            case META_INLINE_REGION: {
                meta_inline_region_constant *r = (meta_inline_region_constant *)copy;
                r->procedure = caller->offset;
                r->region_id = pi_id_get(c,regions,&region_count,r->region_id,&destination->next_region);
                r->parent_id = r->parent_id ? pi_id_get(c,regions,&region_count,r->parent_id,&destination->next_region) : region_parent; break;
            }
            case META_INLINE_RANGE: {
                meta_inline_range_constant *r = (meta_inline_range_constant *)copy;
                r->region_id = pi_id_get(c,regions,&region_count,r->region_id,&destination->next_region); break;
            }
            case META_INLINE_EXIT: {
                meta_inline_exit_constant *r = (meta_inline_exit_constant *)copy;
                r->region_id = pi_id_get(c,regions,&region_count,r->region_id,&destination->next_region); break;
            }
            default: break;
        }
        if (c->error || pi_add_metadata(c,caller->module,copy) == PI_NONE) { free(copy); goto done; }
        free(copy);
    }
    /* Existing deepest maps are disjoint. Fill their gaps with the new logical
     * call frame, rather than overlapping a parent map with child maps. */
    cursor = s->new_start;
    while (cursor < s->new_end) {
        size_t next_start = s->new_end, next_end = s->new_end;
        if (!pi_charge(c,1,0) || !pi_scan(c,source->metadata_count)) goto done;
        for (i = 0; i < source->metadata_count; ++i) {
            const meta_entry *entry = source->metadata[i].record;
            if (entry->base.type == META_INLINE_MAP && pi_meta_owner(c,p->module,entry) == p) {
                const meta_inline_map_constant *r = (const meta_inline_map_constant *)entry;
                size_t start = pi_label(c,p,s,r->start), end = pi_label(c,p,s,r->end);
                if (start == end) continue;
                if (end <= cursor) continue;
                if (start < cursor) { pi_fail(c,"overlapping-prepared-diagnostic-map"); goto done; }
                if (start < next_start) { next_start = start; next_end = end; }
            }
        }
        if (!pi_map_record(c,caller->module,cursor,next_start,root_frame)) goto done;
        if (next_start == s->new_end) break;
        cursor = next_end;
    }
    ok = !c->error;
done:
    free(steps); free(frames); free(regions); return ok;
}

static int pi_original_maps(pi_context *c, size_t module, size_t index) {
    pi_image *image = &c->images[module];
    const meta_inline_map_constant *old = (const meta_inline_map_constant *)image->metadata[index].record;
    size_t cursor = old->start, i;
    int fragmented = 0;
    if (!pi_scan(c,c->site_count)) return 0;
    for (i = 0; i < c->site_count; ++i) {
        const pi_site *s = &c->sites[i];
        if (!pi_live_site(s) || c->procedures[s->caller].module != module || s->at < old->start || s->at >= old->end) continue;
        if (s->at + s->width > old->end) return pi_fail(c,"call-crosses-diagnostic-map");
        if (!pi_map_record(c,module,image->map[cursor],s->new_start,old->frame_id)) return 0;
        cursor = s->at + s->width; fragmented = 1;
    }
    if (!fragmented) return 1;
    if (!pi_map_record(c,module,image->map[cursor],image->map[old->end],old->frame_id)) return 0;
    image->dropped[index] = 1; return 1;
}
static int pi_original_metadata(pi_context *c) {
    size_t m, i;
    if (!pi_scan(c,c->image_count)) return 0;
    for (m = 0; m < c->image_count; ++m) {
        pi_image *image = &c->images[m];
        image->dropped = pi_alloc(c,image->metadata_count,1); if (!image->dropped) return 0;
        if (!pi_scan(c,image->metadata_count)) return 0;
        for (i = 0; i < image->metadata_count; ++i) {
            const meta_entry *old = image->metadata[i].record;
            const pi_proc *p = pi_meta_owner(c,m,old);
            meta_entry *copy;
            if (old->address > image->module->header.instruction_size || image->map[old->address] == PI_NONE)
                return pi_fail(c,"metadata-not-at-instruction-boundary");
            if (old->base.type == META_INLINE_MAP && !pi_original_maps(c,m,i)) return 0;
            if (image->dropped[i]) continue;
            copy = pi_alloc(c,1,old->base.size_in_pool); if (!copy) return 0;
            memcpy(copy,old,old->base.size_in_pool);
            if (p) {
                if (!pi_relocate_meta(c,p,NULL,copy)) { free(copy); return 0; }
            } else copy->address = image->map[old->address];
            memcpy(c->pool->data + image->metadata[i].offset,copy,old->base.size_in_pool); free(copy);
        }
    }
    if (!pi_scan(c,c->procedure_count)) return 0;
    for (i = 0; i < c->procedure_count; ++i) {
        const pi_proc *p = &c->procedures[i];
        proc_constant *proc = (proc_constant *)(c->pool->data + p->offset);
        if (p->new_locals > INT_MAX) return pi_fail(c,"local-index-overflow");
        proc->start = c->images[p->module].map[p->start]; proc->locals = (int)p->new_locals;
    }
    return 1;
}
static int pi_private_metadata(pi_context *c, const pi_site *s) {
    const pi_proc *caller = &c->procedures[s->caller]; size_t i, alias;
    if (!pi_scan(c,s->borrow_count)) return 0;
    for (i = 0; i < s->borrow_count; ++i) {
        const pi_borrow *binding = &s->borrows[i];
        meta_inlined_private_constant record;
        unsigned char *bytes = NULL; size_t length = 0; char text[40];
        memset(&record,0,sizeof(record)); record.base.base.type = META_INLINED_PRIVATE;
        record.base.base.size_in_pool = sizeof(record); record.base.prev = record.base.next = -1;
        record.base.address = c->images[caller->module].map[caller->start]; record.procedure = caller->offset;
        record.local_index = (uint32_t)(s->borrow_base + i); record.global_index = (uint32_t)binding->global;
        record.owned_locals = (uint32_t)caller->new_owned;
        snprintf(text,sizeof(text),"@%lu",(unsigned long)binding->provider);
        if (!rxinl_module_ref_from_text(text,&bytes,&length) || !rxinl_module_ref_seal(bytes,length,(uint32_t)binding->provider)) {
            free(bytes); return pi_fail(c,"private-provider-construction");
        }
        record.provider = pi_leaf(c,BINARY_CONST,bytes,length); free(bytes);
        if (record.provider == PI_NONE) return 0;
        /* Every name of this physical frame needs its own entry binding. */
        for (alias = s->caller; alias < c->procedure_count && c->procedures[alias].group == s->caller; ++alias) {
            if (!pi_charge(c,1,0)) return 0;
            record.procedure = c->procedures[alias].offset;
            if (pi_add_metadata(c,caller->module,&record.base) == PI_NONE) return 0;
        }
    }
    return 1;
}
typedef struct pi_order { size_t offset, address, sequence; } pi_order;
static int pi_order_compare(const void *left, const void *right) {
    const pi_order *a = left, *b = right;
    if (a->address != b->address) return a->address < b->address ? -1 : 1;
    return a->sequence < b->sequence ? -1 : a->sequence > b->sequence;
}
static int pi_metadata_chains(pi_context *c) {
    size_t m;
    if (!pi_scan(c,c->image_count)) return 0;
    for (m = 0; m < c->image_count; ++m) {
        pi_image *image = &c->images[m]; pi_order *order, *added;
        size_t count = 0, i, next = 0;
        order = pi_alloc(c,image->metadata_count + image->added_count,sizeof(*order)); if (!order) return 0;
        added = pi_alloc(c,image->added_count,sizeof(*added)); if (!added) { free(order); return 0; }
        if (!pi_scan(c,image->added_count)) { free(added); free(order); return 0; }
        for (i = 0; i < image->added_count; ++i) {
            const meta_entry *record = (const meta_entry *)(c->pool->data + image->added[i]);
            added[i].offset = image->added[i]; added[i].address = record->address; added[i].sequence = i;
        }
        if (!pi_sort_charge(c,image->added_count) || !pi_scan(c,image->metadata_count) || !pi_scan(c,image->added_count)) { free(added); free(order); return 0; }
        qsort(added,image->added_count,sizeof(*added),pi_order_compare);
        /* Preserve the original chain's declaration/initializer order, even
         * for valid non-monotone authored metadata. Only new records sort. */
        for (i = 0; i < image->metadata_count; ++i) if (!image->dropped[i]) {
            const meta_entry *record = (const meta_entry *)(c->pool->data + image->metadata[i].offset);
            while (next < image->added_count && added[next].address < record->address) order[count++] = added[next++];
            order[count].offset = image->metadata[i].offset; order[count].address = record->address;
            order[count].sequence = count; ++count;
        }
        while (next < image->added_count) order[count++] = added[next++];
        free(added);
        if (!pi_charge(c,count,0)) { free(order); return 0; }
        for (i = 0; i < count; ++i) {
            meta_entry *record = (meta_entry *)(c->pool->data + order[i].offset);
            record->prev = i ? (int)order[i - 1u].offset : -1;
            record->next = i + 1u < count ? (int)order[i + 1u].offset : -1;
        }
        image->module->header.meta_head = count ? (int)order[0].offset : -1;
        free(order);
    }
    return 1;
}
static int pi_report_sites(pi_context *c) {
    size_t i;
    if (!pi_scan(c,c->site_count)) return 0;
    for (i = 0; i < c->site_count; ++i) {
        const pi_site *s = &c->sites[i]; const pi_proc *caller = &c->procedures[s->caller];
        const char *status = pi_live_site(s) ? "selected" : "retained";
        const char *reason = s->reason ? s->reason : "LP1";
        size_t size = strlen(caller->name) + strlen(reason) + 160u; char *line;
        if (!pi_scan(c,size)) return 0;
        if (!pi_grow(c,(void **)&c->report->lines,&c->report->capacity,c->report->count + 1u,sizeof(*c->report->lines))) return 0;
        line = pi_alloc(c,size,1); if (!line) return 0;
        snprintf(line,size,"RXLINK_PREPARED|%s|%lu/%s/%lu|reason=%s",status,
                 (unsigned long)caller->module,caller->name,(unsigned long)s->ordinal,reason);
        c->report->lines[c->report->count++] = line;
        if (pi_live_site(s)) ++c->report->selected; else ++c->report->retained;
    }
    c->report->retained += c->unselected;
    c->report->work = c->work; c->report->bytes = c->bytes; return 1;
}
/* The existing codec remains the sole validator. Reserve its bounded native
 * metadata work once per transformed image before calling it: boundary scans,
 * declaration scans, private/entry owner lookups and sorted-ID/range lookups.
 * This is logical row/sort work and temporary storage, not a CPU/RSS meter. */
static int pi_validation_charge(pi_context *c, size_t module) {
    const pi_image *image = &c->images[module];
    size_t rows = image->metadata_count + image->added_count;
    size_t procedures = 0, entries = 0, i, scratch;
    size_t pool_rows = c->pool->size / sizeof(meta_entry) + 1u;
    if (!pi_scan(c,c->procedure_count) || !pi_scan(c,rows)) return 0;
    for (i = 0; i < c->procedure_count; ++i)
        if (c->procedures[i].module == module) ++procedures;
    for (i = 0; i < image->metadata_count; ++i)
        if (!image->dropped[i] && image->metadata[i].record->base.type == META_ENTRY_STATE) ++entries;
    for (i = 0; i < image->added_count; ++i)
        if (((const meta_entry *)(c->pool->data + image->added[i]))->base.type == META_ENTRY_STATE) ++entries;
    if (!pi_scaled_charge(c,image->new_size + 1u,3u) ||
        !pi_scaled_charge(c,rows,16u) || !pi_scaled_charge(c,procedures,4u) ||
        !pi_scaled_charge(c,rows,procedures) || !pi_scaled_charge(c,entries,rows)) return 0;
    for (i = 0; i < 4u; ++i) if (!pi_sort_charge(c,rows)) return 0;
    for (i = 0; i < 3u; ++i) if (!pi_sort_charge(c,procedures)) return 0;
    /* The codec's procedure/start scratch uses the common pool-chain bound,
     * not just this image's concrete PROC count. Reserve that actual bound.
     * Its four validators and successive images release scratch in sequence,
     * so one high-water reservation shares this same request byte ledger. */
    if (rows > PI_BYTE_LIMIT / 256u || pool_rows > PI_BYTE_LIMIT / 128u ||
        image->new_size >= PI_BYTE_LIMIT / 2u) return pi_fail(c,"resource-limit");
    scratch = rows * 256u + pool_rows * 128u + (image->new_size + 1u) * 2u;
    if (scratch > c->validation_bytes) {
        if (!pi_charge(c,0,scratch - c->validation_bytes)) return 0;
        c->validation_bytes = scratch;
    }
    return 1;
}
static void pi_destroy(pi_context *c) {
    size_t i, j;
    for (i = 0; c->images && i < c->image_count; ++i) {
        pi_image *image = &c->images[i];
        for (j = 0; j < image->metadata_count; ++j) free(image->metadata[j].record);
        free(image->metadata); free(image->map); free(image->entries); free(image->fixed); free(image->new_code); free(image->added); free(image->dropped);
    }
    for (i = 0; i < c->procedure_count; ++i) free((void *)c->procedures[i].name);
    for (i = 0; i < c->site_count; ++i) { free(c->sites[i].actuals); free(c->sites[i].map); free(c->sites[i].fixed); free(c->sites[i].borrows); }
    for (i = 0; i < c->hot_count; ++i) free(c->hot[i].name);
    free(c->images); free(c->procedures); free(c->forms); free(c->sites);
}
void rxlink_prepared_report_emit(const rxlink_prepared_report *report) {
    size_t i;
    if (!report) return;
    for (i = 0; i < report->count; ++i) fprintf(stderr,"%s\n",report->lines[i]);
    fprintf(stderr,"RXLINK_PREPARED|selected=%lu|retained=%lu|work=%lu/%lu|bytes=%lu/%lu\n",
        (unsigned long)report->selected,(unsigned long)report->retained,
        (unsigned long)report->work,(unsigned long)PI_WORK_LIMIT,
        (unsigned long)report->bytes,(unsigned long)PI_BYTE_LIMIT);
}
void rxlink_prepared_report_free(rxlink_prepared_report *report) {
    size_t i;
    if (!report) return;
    for (i = 0; i < report->count; ++i) free(report->lines[i]);
    free(report->lines); free(report);
}
int rxlink_prepared_report_changed(const rxlink_prepared_report *report) {
    return report && report->selected != 0u;
}
int rxlink_prepared_inline(module_file *const *linked,
        const module_file *const *source, size_t count,
        rxbin_byte_buffer *shared_pool, const char *policy,
        rxlink_prepared_report **report) {
    pi_context c; size_t i; int ok = 0, changed = 0;
    if (report) *report = NULL;
    if (!report || !linked || !source || !count || !shared_pool || !policy) return 0;
    memset(&c,0,sizeof(c)); c.pool = shared_pool; c.image_count = count;
    c.report = pi_alloc(&c,1,sizeof(*c.report));
    if (!c.report) goto done;
    if (!strcmp(policy,"never")) { ok = 1; goto publish_report; }
    if (strcmp(policy,"default") && strcmp(policy,"all-legal")) { pi_fail(&c,"invalid-policy"); goto done; }
    if (!pi_hot_sites(&c)) goto done;
    /* No selected root site means no optional body/control/metadata demand.
     * Report counts describe inspected sites, not a hidden whole-image scan. */
    if (!strcmp(policy,"default") && !c.hot_count) { ok = 1; goto publish_report; }
    c.images = pi_alloc(&c,count,sizeof(*c.images));
    if (!c.images || !pi_scaled_charge(&c,count,2u)) goto done;
    for (i = 0; i < count; ++i) { c.images[i].module = linked[i]; c.images[i].source = source[i]; }
    if (!pi_inventory(&c) || !pi_alias_layouts(&c) || !pi_bind_hot(&c) || !pi_forms(&c) || !pi_sites(&c,policy)) goto done;
    if (!pi_scan(&c,c.site_count)) goto done;
    for (i = 0; i < c.site_count; ++i) if (pi_live_site(&c.sites[i])) changed = 1;
    if (changed) {
        if (!pi_discover_borrows(&c) || !pi_assign_locals(&c) || !pi_windows(&c) || !pi_scan(&c,c.site_count)) goto done;
        changed = 0;
        for (i = 0; i < c.site_count; ++i) if (pi_live_site(&c.sites[i])) changed = 1;
    }
    if (changed) {
        if (!pi_layout(&c) || !pi_emit_code(&c)) goto done;
        if (!pi_scan(&c,c.site_count)) goto done;
        for (i = 0; i < c.site_count; ++i) if (pi_live_site(&c.sites[i])) {
            if (!pi_clone_metadata(&c,&c.sites[i]) || !pi_private_metadata(&c,&c.sites[i])) goto done;
        }
        if (!pi_original_metadata(&c) || !pi_metadata_chains(&c)) goto done;
        if (!pi_scan(&c,count)) goto done;
        for (i = 0; i < count; ++i) {
            free(linked[i]->instructions); linked[i]->instructions = c.images[i].new_code; c.images[i].new_code = NULL;
            linked[i]->header.instruction_size = c.images[i].new_size;
            if (!pi_validation_charge(&c,i)) goto done;
            if (!rxbin_inline_validate_metadata(linked[i])) { pi_fail(&c,"relocated-inline-metadata-invalid"); goto done; }
        }
    }
    if (!pi_report_sites(&c)) goto done;
    ok = 1;
publish_report:
    c.report->work = c.work; c.report->bytes = c.bytes;
    *report = c.report; c.report = NULL;
done:
    if (!ok) fprintf(stderr,"RXLINK_PREPARED: %s (work=%lu bytes=%lu)\n",c.error ? c.error : "request-failed",(unsigned long)c.work,(unsigned long)c.bytes);
    rxlink_prepared_report_free(c.report); pi_destroy(&c); return ok;
}
