/* cREXX License (MIT). Construct native-model records for the binutils writer.
 * Pool offsets survive growth; pointers into the pool do not. */
#include "contract.h"
#include "rxbin.h"
#include <stddef.h>

typedef struct {
    module_file module;
    rxbin_byte_buffer pool;
    int meta_tail;
    int expose_tail;
} contract_module;

static int reserve_record(contract_module *m, enum const_pool_type kind, size_t bytes) {
    size_t size, offset = m->pool.size;
    chameleon_constant *record;
    if (bytes > INT_MAX - 7) return -1;
    size = (bytes + 7u) & ~(size_t)7u;
    if (offset > INT_MAX - size || !rxbin_byte_buffer_reserve(&m->pool, size)) return -1;
    record = (chameleon_constant *)(m->pool.data + offset);
    memset(record, 0, size);
    record->size_in_pool = size;
    record->type = kind;
    m->pool.size += size;
    return (int)offset;
}

/* A suffix is used only for qualified attribute names. */
static int add_string(contract_module *m, const char *s, const char *suffix) {
    size_t n = strlen(s), extra = suffix ? strlen(suffix) + 1u : 0u;
    int offset;
    string_constant *record;
    if (n > INT_MAX || extra > INT_MAX || n + extra > INT_MAX - sizeof(*record)) return -1;
    offset = reserve_record(m, STRING_CONST, sizeof(*record) + n + extra);
    if (offset < 0) return -1;
    record = (string_constant *)(m->pool.data + offset);
    memcpy(record->string, s, n + 1);
    if (suffix) {
        record->string[n] = '.';
        memcpy(record->string + n + 1, suffix, extra);
    }
    record->string_len = n + extra;
#ifndef NUTF8
    for (size_t i = 0; i < record->string_len; ++i)
        if (((unsigned char)record->string[i] & 0xc0) != 0x80) ++record->string_chars;
#endif
    return offset;
}

static void *metadata(contract_module *m, enum const_pool_type kind, size_t bytes) {
    int offset = reserve_record(m, kind, bytes);
    meta_entry *record;
    if (offset < 0) return NULL;
    record = (meta_entry *)(m->pool.data + offset);
    record->prev = m->meta_tail;
    record->next = -1;
    if (m->meta_tail < 0) m->module.header.meta_head = offset;
    else ((meta_entry *)(m->pool.data + m->meta_tail))->next = offset;
    m->meta_tail = offset;
    return record;
}

static int add_proc(contract_module *m, const declaration *d, int name, int option,
                    int type, int provider) {
    size_t length = strlen(d->name);
    int args = add_string(m, d->args, NULL);
    int procedure = reserve_record(m, PROC_CONST, sizeof(proc_constant) + length);
    int exposure = reserve_record(m, EXPOSE_PROC_CONST, sizeof(expose_proc_constant) + length);
    proc_constant *p;
    expose_proc_constant *e;
    meta_func_constant *f;
    meta_provider_constant *requirement;
    if (args < 0 || procedure < 0 || exposure < 0) return 0;
    p = (proc_constant *)(m->pool.data + procedure);
    p->next = -1;
    p->locals = 0;
    p->start = SIZE_MAX;
    p->exposed = exposure;
    memcpy(p->name, d->name, length + 1);
    e = (expose_proc_constant *)(m->pool.data + exposure);
    e->next = -1;
    e->procedure = procedure;
    e->imported = 1;
    memcpy(e->index, d->name, length + 1);
    if (m->expose_tail < 0) m->module.header.expose_head = exposure;
    else ((expose_proc_constant *)(m->pool.data + m->expose_tail))->next = exposure;
    m->expose_tail = exposure;
    f = metadata(m, META_FUNC, sizeof(*f));
    if (!f) return 0;
    f->symbol = name; f->option = option; f->type = type; f->func = procedure; f->args = args;
    requirement = metadata(m, META_PROVIDER, sizeof(*requirement));
    if (!requirement) return 0;
    requirement->symbol = name;
    requirement->provider = provider;
    requirement->flags = RXBIN_PROVIDER_REQUIRED;
    return 1;
}

static int add_declaration(contract_module *m, const declaration *d, int provider) {
    int name = add_string(m, d->name, d->kind == DECL_ATTRIBUTE ? d->member : NULL);
    int option, type;
    if (name < 0) return 0;
    if (d->kind == DECL_IMPLEMENTS) {
        int interface_name = add_string(m, d->member, NULL);
        meta_implements_constant *r = metadata(m, META_IMPLEMENTS, sizeof(*r));
        if (interface_name < 0 || !r) return 0;
        r->symbol = name; r->interface_symbol = interface_name;
        return 1;
    }
    option = add_string(m, d->option, NULL);
    type = add_string(m, d->type, NULL);
    if (option < 0 || type < 0) return 0;
    switch (d->kind) {
        case DECL_PROC: return add_proc(m, d, name, option, type, provider);
        case DECL_CLASS: {
            meta_class_constant *r = metadata(m, META_CLASS, sizeof(*r));
            if (!r) return 0;
            r->symbol = name; r->option = option; r->type = type;
            break;
        }
        case DECL_INTERFACE: {
            meta_interface_constant *r = metadata(m, META_INTERFACE, sizeof(*r));
            if (!r) return 0;
            r->symbol = name; r->option = option; r->type = type;
            break;
        }
        case DECL_ATTRIBUTE: {
            meta_attr_constant *r = metadata(m, META_ATTR, sizeof(*r));
            if (!r) return 0;
            r->symbol = name; r->option = option; r->type = type; r->reg = d->slot;
            break;
        }
        case DECL_MEMBER: {
            int member = add_string(m, d->member, NULL);
            int args = add_string(m, d->args, NULL);
            meta_member_constant *r = metadata(m, META_MEMBER, sizeof(*r));
            if (member < 0 || args < 0 || !r) return 0;
            r->owner = name; r->kind = option; r->member = member; r->type = type; r->args = args;
            break;
        }
        case DECL_IMPLEMENTS: break;
    }
    return 1;
}

int rxpa_contract_write_rxbin(FILE *out, const char *provider) {
    contract_module m = {0};
    const declaration *d;
    int ok, id;
    init_module(&m.module);
    m.module.name = (char *)provider;
    m.module.description = (char *)provider;
    m.module.header.name_size = m.module.header.description_size = strlen(provider) + 1;
    /* Imported procedures occur only in the exposure chain. The procedure
     * chain enumerates executable local procedure definitions. */
    m.module.header.proc_head = m.module.header.meta_head = m.module.header.expose_head = -1;
    m.meta_tail = m.expose_tail = -1;
    id = add_string(&m, provider, NULL);
    ok = id >= 0;
    for (d = rxpa_contract_declarations(); ok && d; d = d->next)
        if (d->kind != DECL_PROC) ok = add_declaration(&m, d, id);
    for (d = rxpa_contract_declarations(); ok && d; d = d->next)
        if (d->kind == DECL_PROC) ok = add_declaration(&m, d, id);
    if (ok) {
        m.module.constant = m.pool.data;
        m.module.header.constant_size = m.pool.size;
        ok = write_module(&m.module, out) == 0;
        if (!ok) fprintf(stderr, "rxpa-contract: %s\n", rxbin_last_error());
    } else fputs("rxpa-contract: contract pool allocation or size limit\n", stderr);
    rxbin_byte_buffer_free(&m.pool);
    return ok;
}
