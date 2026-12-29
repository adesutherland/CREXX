/* cREXX License (MIT). Build-only RXBIN projection for compiler -i roots. */
#include "rxbin.h"
#include "platform.h"
#include <stddef.h>

typedef struct {
    const char *name;
    int slot;
    int register_metadata, constant_metadata;
} symbol;

typedef struct {
    symbol *items;
    size_t count, capacity;
} symbols;

static int add_symbol(symbols *list, const char *name, int slot) {
    if (list->count == list->capacity) {
        size_t capacity = list->capacity ? list->capacity * 2 : 16;
        symbol *items;
        if (capacity < list->capacity || capacity > SIZE_MAX / sizeof(*items)) return 0;
        items = realloc(list->items, capacity * sizeof(*items));
        if (!items) return 0;
        list->items = items;
        list->capacity = capacity;
    }
    list->items[list->count++] = (symbol){name, slot, -1, -1};
    return 1;
}

static int compare_symbols(const void *left, const void *right) {
    return strcmp(((const symbol *)left)->name, ((const symbol *)right)->name);
}

static symbol *find_symbol(const symbols *list, const char *name) {
    symbol key = {name, 0, -1, -1};
    return list->count ? bsearch(&key, list->items, list->count,
                                 sizeof(key), compare_symbols) : NULL;
}

typedef struct {
    const module_file *input;
    module_file *output;
    rxbin_byte_buffer pool;
    rxbin_byte_buffer code;
    /* The reader validates each typed reference and aligns native records to
     * eight bytes. Zero denotes unseen; stored offsets are biased by one. */
    int *offsets;
    int proc_tail, expose_tail, meta_tail;
    symbols globals, required;
} projection;

static const char *string_at(const module_file *module, size_t offset) {
    return ((const string_constant *)(module->constant + offset))->string;
}

static int copy_record(projection *p, size_t old) {
    const chameleon_constant *entry = (const chameleon_constant *)(p->input->constant + old);
    int *mapping = &p->offsets[old / 8];
    int offset;
    if (*mapping) return *mapping - 1;
    if (entry->size_in_pool > INT_MAX - p->pool.size) return -1;
    offset = (int)p->pool.size;
    if (!rxbin_byte_buffer_append_bytes(&p->pool, (const unsigned char *)entry,
                                        entry->size_in_pool)) return -1;
    *mapping = offset + 1;
    return offset;
}

/* Procedures/exposures own mutually referring records. Link each once at its
 * first retained declaration. A local declaration has one canonical RET cell
 * so that distinct procedure starts remain valid after removing all bodies. */
static int copy_procedure(projection *p, size_t old, const char *name) {
    const proc_constant *source = (const proc_constant *)(p->input->constant + old);
    proc_constant *proc;
    int offset, exposure = -1;
    if (p->offsets[old / 8]) return p->offsets[old / 8] - 1;
    if (source->exposed != SIZE_MAX) {
        const expose_proc_constant *entry = (const expose_proc_constant *)(p->input->constant + source->exposed);
        if (entry->base.type != EXPOSE_PROC_CONST || entry->procedure != old) return -1;
        name = entry->index;
    }
    /* The assembly label and frame size are private even on an exposed
     * procedure. Name the stub after the contract used to reach it. */
    size_t length = strlen(name);
    if (length > INT_MAX - sizeof(*proc) - 8u) return -1;
    size_t bytes = (offsetof(proc_constant, name) + length + 1u + 7u) & ~(size_t)7u;
    if (bytes > INT_MAX - p->pool.size || !rxbin_byte_buffer_reserve(&p->pool, bytes)) return -1;
    offset = (int)p->pool.size;
    p->pool.size += bytes;
    p->offsets[old / 8] = offset + 1;
    proc = (proc_constant *)(p->pool.data + offset);
    memset(proc, 0, bytes);
    proc->base.type = PROC_CONST;
    proc->base.size_in_pool = bytes;
    proc->start = SIZE_MAX;
    proc->locals = -1;
    memcpy(proc->name, name, length + 1);
    if (source->exposed != SIZE_MAX) {
        expose_proc_constant *entry;
        exposure = copy_record(p, source->exposed);
        if (exposure < 0) return -1;
        entry = (expose_proc_constant *)(p->pool.data + exposure);
        entry->next = -1;
        entry->procedure = (size_t)offset;
        if (p->expose_tail < 0) p->output->header.expose_head = exposure;
        else ((expose_reg_constant *)(p->pool.data + p->expose_tail))->next = exposure;
        p->expose_tail = exposure;
    }
    proc = (proc_constant *)(p->pool.data + offset);
    proc->next = -1;
    proc->exposed = exposure < 0 ? SIZE_MAX : (size_t)exposure;
    if (source->start != SIZE_MAX) {
        bin_code ret = {0};
        ret.instruction.opcode = OP_RET;
        proc->start = p->code.size / sizeof(ret);
        proc->locals = 0;
        if (!rxbin_byte_buffer_append_bytes(&p->code, (unsigned char *)&ret, sizeof(ret))) return -1;
        if (p->proc_tail < 0) p->output->header.proc_head = offset;
        else ((proc_constant *)(p->pool.data + p->proc_tail))->next = offset;
        p->proc_tail = offset;
    }
    return offset;
}

/* All references of a retained metadata record are required pool offsets.
 * Scalar fields (including attribute slots and provider flags) survive the
 * record copy. Tags with no import contract have no row. */
#define FIELD(record, member) offsetof(meta_##record##_constant, member)
static const struct {
    unsigned count;
    size_t fields[5];
} references[] = {
    [META_FUNC] = {5, {FIELD(func,symbol), FIELD(func,option), FIELD(func,type), FIELD(func,func), FIELD(func,args)}},
    [META_REG] = {3, {FIELD(reg,symbol), FIELD(reg,option), FIELD(reg,type)}},
    [META_CONST] = {4, {FIELD(const,symbol), FIELD(const,option), FIELD(const,type), FIELD(const,constant)}},
    [META_CLASS] = {3, {FIELD(class,symbol), FIELD(class,option), FIELD(class,type)}},
    [META_ATTR] = {3, {FIELD(attr,symbol), FIELD(attr,option), FIELD(attr,type)}},
    [META_INTERFACE] = {3, {FIELD(interface,symbol), FIELD(interface,option), FIELD(interface,type)}},
    [META_IMPLEMENTS] = {2, {FIELD(implements,symbol), FIELD(implements,interface_symbol)}},
    [META_MEMBER] = {5, {FIELD(member,owner), FIELD(member,kind), FIELD(member,member), FIELD(member,type), FIELD(member,args)}},
    [META_INLINE] = {2, {FIELD(inline,symbol), FIELD(inline,payload)}},
    [META_TASK_TARGET] = {2, {FIELD(task_target,symbol), FIELD(task_target,binding)}},
    [META_PROVIDER] = {2, {FIELD(provider,symbol), FIELD(provider,provider)}},
    [META_INITIALIZER] = {2, {FIELD(initializer,symbol), FIELD(initializer,function)}},
    [META_AUTOLOAD] = {2, {FIELD(autoload,symbol), FIELD(autoload,artifact)}},
    [META_EXTENDS] = {2, {FIELD(extends,symbol), FIELD(extends,parent_symbol)}}
};
#undef FIELD

static int collect_exports(projection *p) {
    const module_file *m = p->input;
    size_t steps = 0;
    for (int i = m->header.expose_head; i >= 0;) {
        const expose_reg_constant *entry = (const expose_reg_constant *)(m->constant + i);
        if (++steps > m->header.constant_size / sizeof(chameleon_constant)) return 0;
        if (entry->base.type == EXPOSE_REG_CONST) {
            int offset = copy_record(p, (size_t)i);
            int slot = p->output->header.globals++;
            if (offset < 0 || !add_symbol(&p->globals, entry->index, slot)) return 0;
            ((expose_reg_constant *)(p->pool.data + offset))->global_reg = slot;
            ((expose_reg_constant *)(p->pool.data + offset))->next = -1;
            if (p->expose_tail < 0) p->output->header.expose_head = offset;
            else ((expose_reg_constant *)(p->pool.data + p->expose_tail))->next = offset;
            p->expose_tail = offset;
        } else {
            const expose_proc_constant *exposure = (const expose_proc_constant *)entry;
            if (!exposure->imported && copy_procedure(p, exposure->procedure, exposure->index) < 0) return 0;
        }
        i = entry->next;
    }
    if (p->globals.count)
        qsort(p->globals.items, p->globals.count, sizeof(symbol), compare_symbols);
    return 1;
}

/* The linker uses module#procedure seals in complete images. These names
 * cannot be imported by a source compiler. Keep every other inline contract,
 * including opaque legacy payloads, even when the symbol contains a '#'. */
static int private_seal(const projection *p, const meta_inline_constant *entry) {
    const module_file *m = p->input;
    const char *module = p->output->name;
    const string_constant *payload = (const string_constant *)(m->constant + entry->payload);
    const char *symbol = string_at(m, entry->symbol);
    size_t length = strlen(module);
    return payload->base.type == BINARY_CONST && payload->string_len >= 4 &&
           !memcmp(payload->string, "RXI1", 4) &&
           !strncmp(symbol, module, length) && symbol[length] == '#';
}

static int collect_required(projection *p) {
    const module_file *m = p->input;
    int previous = -1;
    for (int i = m->header.meta_head; i >= 0;) {
        const meta_entry *entry = (const meta_entry *)(m->constant + i);
        size_t name;
        if (entry->prev != previous) return 0;
        switch (entry->base.type) {
            case META_REG:
            case META_CONST: {
                size_t offset = entry->base.type == META_REG
                                ? ((const meta_reg_constant *)entry)->symbol
                                : ((const meta_const_constant *)entry)->symbol;
                symbol *global = find_symbol(&p->globals, string_at(m, offset));
                if (global) {
                    int *first = entry->base.type == META_REG
                                 ? &global->register_metadata : &global->constant_metadata;
                    if (*first < 0) *first = i;
                }
                name = SIZE_MAX;
                break;
            }
            case META_PROVIDER: name = ((const meta_provider_constant *)entry)->symbol; break;
            case META_AUTOLOAD: name = ((const meta_autoload_constant *)entry)->symbol; break;
            case META_TASK_TARGET: name = ((const meta_task_target_constant *)entry)->symbol; break;
            case META_INITIALIZER: name = ((const meta_initializer_constant *)entry)->symbol; break;
            case META_INLINE:
                name = private_seal(p, (const meta_inline_constant *)entry)
                       ? SIZE_MAX : ((const meta_inline_constant *)entry)->symbol;
                break;
            default: name = SIZE_MAX; break;
        }
        if (name != SIZE_MAX && !add_symbol(&p->required, string_at(m, name), 0)) return 0;
        previous = i;
        i = entry->next;
    }
    if (p->required.count)
        qsort(p->required.items, p->required.count, sizeof(symbol), compare_symbols);
    return 1;
}

/* Class and interface callable contracts include unexposed implementations and
 * factory/match adapters. The input graph owns the normalized type identities
 * across all modules in the container, including linked providers. */
static int type_member(const module_file *module, const char *name) {
    for (size_t i = 0; i < rx_graph_type_count(module->semantic_graph); ++i) {
        RxGraphTypeKind kind = rx_graph_type_kind(module->semantic_graph, (RxGraphId)i);
        if (kind == RX_GRAPH_TYPE_CLASS || kind == RX_GRAPH_TYPE_INTERFACE) {
            const char *type = rx_graph_type_name(module->semantic_graph, (RxGraphId)i);
            size_t length = strlen(type);
            if (!strncmp(type, name, length) && name[length] == '.') return 1;
        }
    }
    return 0;
}

static int copy_metadata(projection *p, int old, const symbol *global) {
    const module_file *m = p->input;
    const meta_entry *entry = (const meta_entry *)(m->constant + old);
    enum const_pool_type tag = entry->base.type;
    int offset;
    if (tag >= sizeof(references)/sizeof(references[0])) return 0;
    if (!references[tag].count) return 1;
    if (tag == META_INLINE && private_seal(p, (const meta_inline_constant *)entry)) return 1;
    if (tag == META_FUNC) {
        const meta_func_constant *callable = (const meta_func_constant *)entry;
        const char *name = string_at(m, callable->symbol);
        if (!p->offsets[callable->func / 8] && !find_symbol(&p->required, name) &&
            !type_member(m, name)) return 1;
    } else if (tag == META_REG || tag == META_CONST) {
        /* Global declarations were selected from the module's exposure chain.
         * Other bindings include scope-local variables and folded constants. */
        if (!global) return 1;
    }
    offset = copy_record(p, (size_t)old);
    if (offset < 0) return 0;
    for (unsigned i = 0; i < references[tag].count; ++i) {
        size_t field = references[tag].fields[i];
        size_t source, relocated;
        const chameleon_constant *target;
        int result;
        memcpy(&source, (const unsigned char *)entry + field, sizeof(source));
        target = (const chameleon_constant *)(m->constant + source);
        if (target->type == PROC_CONST) {
            size_t name = tag == META_FUNC ? ((const meta_func_constant *)entry)->symbol
                                           : ((const meta_initializer_constant *)entry)->symbol;
            result = copy_procedure(p, source, string_at(m, name));
        } else result = copy_record(p, source);
        if (result < 0) return 0;
        relocated = (size_t)result;
        memcpy(p->pool.data + offset + field, &relocated, sizeof(relocated));
    }
    meta_entry *copy = (meta_entry *)(p->pool.data + offset);
    copy->address = 0;
    copy->prev = p->meta_tail;
    copy->next = -1;
    if (p->meta_tail < 0) p->output->header.meta_head = offset;
    else ((meta_entry *)(p->pool.data + p->meta_tail))->next = offset;
    p->meta_tail = offset;
    if (tag == META_REG) ((meta_reg_constant *)copy)->reg = (size_t)global->slot;
    return 1;
}

static module_file *project_module(module_file *input, rxbin_byte_buffer *pool) {
    projection p = {0};
    module_file *output = calloc(1, sizeof(*output));
    int ok;
    if (!output) return NULL;
    init_module(output);
    output->fromfile = 1;
    output->native = input->native;
    output->name = input->name;
    input->name = NULL;
    output->header.proc_head = output->header.meta_head = output->header.expose_head = -1;
    p.pool = *pool;
    p.input = input;
    p.output = output;
    p.meta_tail = p.proc_tail = p.expose_tail = -1;
    p.offsets = calloc(input->header.constant_size / 8 + 1, sizeof(*p.offsets));
    ok = p.offsets && collect_exports(&p) && collect_required(&p);
    /* The importer uses the first declaration for each exposed register. Emit
     * it once, in name order, independent of which private body referenced it. */
    for (size_t i = 0; ok && i < p.globals.count; ++i) {
        symbol *global = &p.globals.items[i];
        if (global->register_metadata >= 0) ok = copy_metadata(&p, global->register_metadata, global);
        if (ok && global->constant_metadata >= 0) ok = copy_metadata(&p, global->constant_metadata, global);
    }
    for (int i = input->header.meta_head; ok && i >= 0;) {
        ok = copy_metadata(&p, i, NULL);
        i = ((const meta_entry *)(input->constant + i))->next;
    }
    *pool = p.pool;
    output->instructions = p.code.data;
    output->header.instruction_size = p.code.size / sizeof(bin_code);
    free(p.offsets);
    free(p.globals.items);
    free(p.required.items);
    if (!ok) { free_module(output); return NULL; }
    return output;
}

static int write_image(module_file **modules, size_t count, rxbin_byte_buffer *pool, FILE *output) {
    for (size_t i = 0; i < count; ++i) {
        modules[i]->constant = pool->data;
        modules[i]->header.constant_size = pool->size;
    }
    int status = write_modules(modules, count, NULL, output);
    for (size_t i = 0; i < count; ++i) modules[i]->constant = NULL;
    return status;
}

static int project_file(FILE *input, FILE *output) {
    rxbin_byte_buffer pool = {0};
    rxbin_reader reader;
    module_file *source;
    module_file **modules = NULL;
    size_t count = 0, capacity = 0;
    int status, ok = 0;
    rxbin_reader_init_file(&reader, input);
    while ((status = rxbin_reader_next_module(&reader, &source)) == 0) {
        /* Linked modules must share one rebuilt graph. Index zero starts a new
         * container when separate images have been concatenated in a library. */
        if (!source->semantic_module_index && count) {
            if (write_image(modules, count, &pool, output)) { free_module(source); goto done; }
            for (size_t i = 0; i < count; ++i) free_module(modules[i]);
            pool.size = 0;
            count = 0;
        }
        if (count == capacity) {
            size_t next = capacity ? capacity * 2 : 8;
            module_file **items = next <= SIZE_MAX / sizeof(*items) && next > capacity
                                ? realloc(modules, next * sizeof(*items)) : NULL;
            if (!items) { free_module(source); goto done; }
            modules = items;
            capacity = next;
        }
        modules[count] = project_module(source, &pool);
        free_module(source);
        if (!modules[count]) goto done;
        ++count;
    }
    ok = status == 1 && !ferror(input) && count && !write_image(modules, count, &pool, output);
done:
    if (!ok) fprintf(stderr, "crexx-import-image: invalid image or projection failure: %s\n",
                     rxbin_last_error() ? rxbin_last_error() : "invalid declaration or allocation failure");
    for (size_t i = 0; i < count; ++i) free_module(modules[i]);
    rxbin_byte_buffer_free(&pool);
    free(modules);
    rxbin_reader_close(&reader);
    return ok;
}

int main(int argc, char **argv) {
    platform_output publication;
    FILE *input, *output;
    int ok;
    if (argc != 3) { fputs("Usage: crexx-import-image INPUT OUTPUT\n", stderr); return 1; }
    input = fopen(argv[1], "rb");
    if (!input) { perror(argv[1]); return 1; }
    output = platform_output_open(&publication, argv[2], "", NULL);
    if (!output) { perror(argv[2]); fclose(input); return 1; }
    ok = project_file(input, output);
    if (fclose(input)) ok = 0;
    if (platform_output_finish(&publication, ok)) { if (ok) perror(argv[2]); return 1; }
    return 0;
}
