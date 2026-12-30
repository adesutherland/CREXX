/* Closed-world native snapshot pools. RXBIN 008 has already materialized
 * the host records. Only the snapshot owns the rewritten cells and records;
 * AOT literal pointers still borrow the decoded modules until emission. */
#include <assert.h>

#define SNAP_KIND(type) (UINT32_C(1) << (type))
#define SNAP_STRING SNAP_KIND(STRING_CONST)
#define SNAP_BINARY SNAP_KIND(BINARY_CONST)
#define SNAP_PROC SNAP_KIND(PROC_CONST)
#define SNAP_EXPOSE (SNAP_KIND(EXPOSE_PROC_CONST) | SNAP_KIND(EXPOSE_REG_CONST))
#define SNAP_VALUE (SNAP_STRING | SNAP_BINARY | SNAP_KIND(FLOAT_CONST) | SNAP_KIND(DECIMAL_CONST))

typedef struct {
    size_t offset;
    uint32_t kinds;
    int optional;
} snap_pool_field;

typedef struct {
    size_t min_size;
    snap_pool_field fields[5];
} snap_pool_layout;

/* Enumerate only pool references. Addresses, register indices, task kinds,
 * trace IDs and bound graph IDs occupy separate namespaces. */
#define SNAP_FIELD(type, field, kinds) {offsetof(type, field), kinds, 0}
#define SNAP_TEXT(type, field) SNAP_FIELD(type, field, SNAP_STRING)
#define SNAP_OPTIONAL_TEXT(type, field) {offsetof(type, field), SNAP_STRING, 1}
static const snap_pool_layout snap_pool_layouts[] = {
    [STRING_CONST] = { .min_size = offsetof(string_constant, string) + 1u },
    [BINARY_CONST] = { .min_size = offsetof(string_constant, string) + 1u },
    [DECIMAL_CONST] = { .min_size = offsetof(string_constant, string) + 1u },
    [FLOAT_CONST] = { .min_size = sizeof(float_constant) },
    [PROC_CONST] = { .min_size = offsetof(proc_constant, name) + 1u },
    [EXPOSE_REG_CONST] = { .min_size = offsetof(expose_reg_constant, index) + 1u },
    [EXPOSE_PROC_CONST] = { .min_size = offsetof(expose_proc_constant, index) + 1u },
    [META_FUNC] = {sizeof(meta_func_constant), {
        SNAP_TEXT(meta_func_constant, symbol), SNAP_TEXT(meta_func_constant, option),
        SNAP_TEXT(meta_func_constant, type), SNAP_FIELD(meta_func_constant, func, SNAP_PROC),
        SNAP_TEXT(meta_func_constant, args)}},
    [META_REG] = {sizeof(meta_reg_constant), {
        SNAP_TEXT(meta_reg_constant, symbol), SNAP_TEXT(meta_reg_constant, option),
        SNAP_TEXT(meta_reg_constant, type)}},
    [META_CONST] = {sizeof(meta_const_constant), {
        SNAP_TEXT(meta_const_constant, symbol), SNAP_TEXT(meta_const_constant, option),
        SNAP_TEXT(meta_const_constant, type), SNAP_FIELD(meta_const_constant, constant, SNAP_VALUE)}},
    [META_CLEAR] = {sizeof(meta_clear_constant), {SNAP_TEXT(meta_clear_constant, symbol)}},
    [META_CLASS] = {sizeof(meta_class_constant), {
        SNAP_TEXT(meta_class_constant, symbol), SNAP_TEXT(meta_class_constant, option),
        SNAP_TEXT(meta_class_constant, type)}},
    [META_ATTR] = {sizeof(meta_attr_constant), {
        SNAP_TEXT(meta_attr_constant, symbol), SNAP_TEXT(meta_attr_constant, option),
        SNAP_TEXT(meta_attr_constant, type)}},
    [META_INTERFACE] = {sizeof(meta_interface_constant), {
        SNAP_TEXT(meta_interface_constant, symbol), SNAP_TEXT(meta_interface_constant, option),
        SNAP_TEXT(meta_interface_constant, type)}},
    [META_IMPLEMENTS] = {sizeof(meta_implements_constant), {
        SNAP_TEXT(meta_implements_constant, symbol), SNAP_TEXT(meta_implements_constant, interface_symbol)}},
    [META_MEMBER] = {sizeof(meta_member_constant), {
        SNAP_TEXT(meta_member_constant, owner), SNAP_TEXT(meta_member_constant, kind),
        SNAP_TEXT(meta_member_constant, member), SNAP_TEXT(meta_member_constant, type),
        SNAP_TEXT(meta_member_constant, args)}},
    [META_INLINE] = {sizeof(meta_inline_constant), {
        SNAP_TEXT(meta_inline_constant, symbol), SNAP_FIELD(meta_inline_constant, payload, SNAP_STRING | SNAP_BINARY)}},
    [META_SOURCE_STEP] = {sizeof(meta_source_step_constant), {
        SNAP_TEXT(meta_source_step_constant, file), SNAP_TEXT(meta_source_step_constant, source_line)}},
    [META_TRACE_EVENT] = {sizeof(meta_trace_event_constant), {
        SNAP_OPTIONAL_TEXT(meta_trace_event_constant, symbol), SNAP_OPTIONAL_TEXT(meta_trace_event_constant, resolved_name)}},
    [META_TASK_TARGET] = {sizeof(meta_task_target_constant), {
        SNAP_TEXT(meta_task_target_constant, symbol), SNAP_FIELD(meta_task_target_constant, binding, SNAP_BINARY)}},
    [META_PROVIDER] = {sizeof(meta_provider_constant), {
        SNAP_TEXT(meta_provider_constant, symbol), SNAP_TEXT(meta_provider_constant, provider)}},
    [META_INITIALIZER] = {sizeof(meta_initializer_constant), {
        SNAP_TEXT(meta_initializer_constant, symbol), SNAP_FIELD(meta_initializer_constant, function, SNAP_PROC)}},
    [META_AUTOLOAD] = {sizeof(meta_autoload_constant), {
        SNAP_TEXT(meta_autoload_constant, symbol), SNAP_TEXT(meta_autoload_constant, artifact)}},
    [META_EXTENDS] = {sizeof(meta_extends_constant), {
        SNAP_TEXT(meta_extends_constant, symbol), SNAP_TEXT(meta_extends_constant, parent_symbol)}},
};
#undef SNAP_TEXT
#undef SNAP_OPTIONAL_TEXT
#undef SNAP_FIELD

/* Native head links are signed ints. This leaves the upper uint32_t values
 * for classification, and lets every aligned old offset index the map in O(1). */
#define SNAP_NONENTRY UINT32_MAX
#define SNAP_DEAD (UINT32_MAX - 1u)
#define SNAP_LIVE (UINT32_MAX - 2u)

typedef struct {
    const unsigned char *source;
    size_t size;
    uint32_t *map;
    unsigned char *output;
    uint32_t *pending;
    size_t pending_count, record_count;
} snap_pool;

typedef struct {
    int debug, inline_payload, contracts, callables;
} snap_pool_needs;

static int snap_keep_meta(enum const_pool_type type, const snap_pool_needs *needs) {
    switch (type) {
        case META_REG: case META_CONST: case META_CLEAR:
        case META_SOURCE_STEP: case META_TRACE_EVENT:
            return needs->debug;
        case META_INLINE: return needs->inline_payload;
        case META_FUNC: return needs->callables || needs->contracts;
        case META_CLASS: case META_INTERFACE: case META_IMPLEMENTS: case META_EXTENDS:
        case META_MEMBER: case META_ATTR:
            return needs->contracts;
        default: return 1; /* initializer, autoload, task and provider records */
    }
}

static int snap_index_pool(snap_pool *p) {
    memset(p->map, 0xff, p->size / 8u * sizeof(*p->map));
    for (size_t off = 0; off < p->size; ) {
        if (p->size - off < sizeof(chameleon_constant)) return 0;
        const chameleon_constant *e = (const chameleon_constant *)(p->source + off);
        size_t n = e->size_in_pool;
        if ((unsigned)e->type >= sizeof(snap_pool_layouts) / sizeof(snap_pool_layouts[0]) ||
            n == 0 || (n & 7u) || n > p->size - off) return 0;
        size_t min = snap_pool_layouts[e->type].min_size;
        if (!min || n < min) return 0;
        if (e->type == STRING_CONST || e->type == BINARY_CONST || e->type == DECIMAL_CONST) {
            const string_constant *s = (const string_constant *)e;
            if (s->string_len > n - min || s->string[s->string_len] != '\0') return 0;
        } else if (e->type == PROC_CONST || e->type == EXPOSE_PROC_CONST || e->type == EXPOSE_REG_CONST) {
            if (!memchr(p->source + off + min - 1u, 0, n - min + 1u)) return 0;
        }
        p->map[off / 8u] = SNAP_DEAD;
        if (e->type >= PROC_CONST) ++p->record_count;
        off += n;
    }
    return 1;
}

static const chameleon_constant *snap_entry_at(const snap_pool *p, size_t off) {
    if (off >= p->size || (off & 7u) || p->map[off / 8u] == SNAP_NONENTRY) return NULL;
    return (const chameleon_constant *)(p->source + off);
}

/* An identical walk first validates and marks each reference, then relocates
 * it. No external field is touched before every module sharing the pool passes. */
static int snap_reference(snap_pool *p, size_t off, uint32_t kinds, size_t *relocated) {
    const chameleon_constant *e = snap_entry_at(p, off);
    if (!e || !(kinds & SNAP_KIND(e->type))) return 0;
    if (p->output) {
        *relocated = p->map[off / 8u];
    } else if (p->map[off / 8u] == SNAP_DEAD) {
        p->map[off / 8u] = SNAP_LIVE;
        if (e->type >= PROC_CONST) p->pending[p->pending_count++] = (uint32_t)off;
    }
    return 1;
}

static int snap_chain_link(snap_pool *p, int old, uint32_t kinds, int *field) {
    if (old == -1) return 1; /* the destination is a copy */
    size_t dest = 0;
    if (!snap_reference(p, (size_t)old, kinds, &dest)) return 0;
    if (p->output) *field = (int)dest;
    return 1;
}

static int snap_size_field(snap_pool *p, const void *record, void *dest, snap_pool_field f) {
    size_t off, relocated = 0;
    memcpy(&off, (const char *)record + f.offset, sizeof(off));
    if (f.optional && off == SIZE_MAX) return 1;
    if (!snap_reference(p, off, f.kinds, &relocated)) return 0;
    if (p->output) memcpy((char *)dest + f.offset, &relocated, sizeof(relocated));
    return 1;
}

static int snap_record_refs(snap_pool *p, const chameleon_constant *src, void *dest) {
    switch (src->type) {
        case PROC_CONST: {
            const proc_constant *proc = (const proc_constant *)src;
            proc_constant *out = dest;
            size_t exposed = SIZE_MAX;
            if (proc->exposed < p->size &&
                !snap_reference(p, proc->exposed, SNAP_EXPOSE, &exposed)) return 0;
            if (out) out->exposed = exposed;
            return snap_chain_link(p, proc->next, SNAP_PROC, out ? &out->next : NULL);
        }
        case EXPOSE_PROC_CONST: {
            const expose_proc_constant *ex = (const expose_proc_constant *)src;
            expose_proc_constant *out = dest;
            size_t target = 0;
            if (!snap_reference(p, ex->procedure, SNAP_PROC, &target)) return 0;
            if (out) out->procedure = target;
            return snap_chain_link(p, ex->next, SNAP_EXPOSE, out ? &out->next : NULL);
        }
        case EXPOSE_REG_CONST: {
            const expose_reg_constant *ex = (const expose_reg_constant *)src;
            expose_reg_constant *out = dest;
            return snap_chain_link(p, ex->next, SNAP_EXPOSE, out ? &out->next : NULL);
        }
        case META_TRACE_EVENT: {
            const meta_trace_event_constant *ev = (const meta_trace_event_constant *)src;
            const snap_pool_field value = {offsetof(meta_trace_event_constant, value_ref), SNAP_VALUE, 1};
            if (ev->value_source == RXBIN_TRACE_VALUE_CONSTANT && !snap_size_field(p, src, dest, value))
                return 0;
            break;
        }
        default: break;
    }
    const snap_pool_field *fields = snap_pool_layouts[src->type].fields;
    for (unsigned i = 0; i < 5u && fields[i].kinds; ++i) {
        if (!snap_size_field(p, src, dest, fields[i])) return 0;
    }
    return 1;
}

static int snap_meta_chain(snap_pool *p, int32_t *head, const snap_pool_needs *needs) {
    int old = *head, prev = -1, new_head = -1, new_prev = -1;
    size_t visited = 0;
    while (old != -1) {
        const chameleon_constant *e = snap_entry_at(p, (size_t)old);
        if (!e || e->type < META_FUNC || ++visited > p->size / sizeof(meta_entry)) return 0;
        const meta_entry *m = (const meta_entry *)e;
        if (m->prev != prev) return 0;
        if (snap_keep_meta(e->type, needs)) {
            if (!p->output) {
                snap_reference(p, (size_t)old, SNAP_KIND(e->type), NULL);
            } else {
                int new_pos = (int)p->map[(unsigned)old / 8u];
                meta_entry *out = (meta_entry *)(p->output + new_pos);
                out->prev = new_prev;
                out->next = -1;
                if (new_prev != -1) ((meta_entry *)(p->output + new_prev))->next = new_pos;
                else new_head = new_pos;
                new_prev = new_pos;
            }
        }
        prev = old;
        old = m->next;
    }
    if (p->output) *head = new_head;
    return 1;
}

/* Scan the final code stream, including the IUNKNOWN anchor and the complete
 * helper instructions retained inside shortened procedures. Reflection and
 * breakpoint handlers may inspect other modules in the same image. */
static int snap_visit_code(forge_snapshot_builder *b, const rxvm_forge_snap_module *sm,
                           snap_pool *p, snap_pool_needs *observations) {
    if (!sm->inst_size) return 1;
    bin_code *code = (bin_code *)(b->code_blob + sm->code_byte_off);
    for (size_t pc = 0; pc < sm->inst_size; ) {
        unsigned op = (unsigned)code[pc].instruction.opcode;
        if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) return 0;
        const char *fmt = g_op_info[op].fmt;
        size_t argc = strlen(fmt);
        if (argc != (size_t)code[pc].instruction.no_ops || argc >= sm->inst_size - pc) return 0;
        if (observations) {
            if (op >= RXOP_CAP_REFLECTION_FIRST && op <= RXOP_CAP_REFLECTION_LAST) {
                observations->debug = observations->contracts = 1;
            }
            /* A module loaded at runtime can execute METALOADDATA against
             * existing modules, even from its once-only initializer. */
            if (op == OP_METALOADDATA_REG_REG_REG || op == OP_METALOADMODULE_REG_REG)
                observations->inline_payload = 1;
            if (op == OP_BPON || op == OP_BPON_FUNC)
                observations->debug = 1;
        }
        for (size_t i = 0; p && i < argc; ++i) {
            uint32_t kinds;
            switch (fmt[i]) {
                case 'P': kinds = SNAP_PROC; break;
                case 'B': kinds = SNAP_BINARY; break;
                case 'D': kinds = SNAP_KIND(DECIMAL_CONST); break;
                case 'F': kinds = SNAP_KIND(FLOAT_CONST); break;
                case 'S':
                    if (sm->graph_operands && rx_graph_operand_kind(op, (unsigned)i) != RX_GRAPH_OPERAND_NONE)
                        continue;
                    kinds = SNAP_STRING;
                    break;
                case 'C': case 'I': case 'L': case 'R': continue;
                default: return 0;
            }
            size_t dest = 0;
            bin_code *cell = &code[pc + 1u + i];
            if (!snap_reference(p, cell->index, kinds, &dest)) return 0;
            if (p->output) cell->index = dest;
        }
        pc += argc + 1u;
    }
    return 1;
}

static int snap_public_chain(snap_pool *p, int32_t *head, uint32_t kinds) {
    if (p->output) return snap_chain_link(p, *head, kinds, head);
    size_t visited = 0;
    for (int off = *head; off != -1; ) {
        const chameleon_constant *e = snap_entry_at(p, (size_t)off);
        if (!e || !(kinds & SNAP_KIND(e->type)) || ++visited > p->record_count) return 0;
        if (e->type == PROC_CONST) off = ((const proc_constant *)e)->next;
        else if (e->type == EXPOSE_PROC_CONST) off = ((const expose_proc_constant *)e)->next;
        else off = ((const expose_reg_constant *)e)->next;
    }
    return snap_chain_link(p, *head, kinds, head);
}

static int snap_module_refs(forge_snapshot_builder *b, uint32_t pool_idx, snap_pool *p,
                            const snap_pool_needs *needs) {
    for (uint32_t mi = 0; mi < b->module_count; ++mi) {
        rxvm_forge_snap_module *sm = &b->modules[mi];
        if (sm->pool_idx != pool_idx) continue;
        if (!snap_public_chain(p, &sm->proc_head, SNAP_PROC) ||
            !snap_public_chain(p, &sm->expose_head, SNAP_EXPOSE) ||
            !snap_meta_chain(p, &sm->meta_head, needs) ||
            !snap_visit_code(b, sm, p, NULL)) return 0;
        for (uint32_t pi = 0; pi < sm->proc_count; ++pi) {
            rxvm_forge_snap_proc *sp = &b->procs[sm->proc_begin + pi];
            size_t dest = 0;
            if (sp->cpool_offset >= p->size ||
                !snap_reference(p, (size_t)sp->cpool_offset, SNAP_PROC, &dest)) return 0;
            if (p->output) sp->cpool_offset = dest;
        }
    }
    return 1;
}

/* Both assemblers emit forward ACPH nodes, followed by leaves in physical
 * node/slot order and a separate key blob. Check that partition before
 * changing any target word. The lookup contract accepts other layouts. */
static size_t snap_acph_rows(const unsigned char *v, size_t len, size_t cases) {
    if (auto_jt_u32(v + 12) != RX_JTABLE_ACPH_HEADER_SIZE) return 0;
    uint8_t *incoming = calloc(len / 8u + 1u, 1u);
    if (!incoming) return 0;
    size_t node = RX_JTABLE_ACPH_HEADER_SIZE, leaves = len;
    size_t found = 0, children = 0, nodes = 0, result = 0;
    incoming[node / 8u] = 1;
    while (node < leaves) {
        if (!incoming[node / 8u] || leaves - node < RX_JTABLE_ACPH_NODE_SIZE) goto done;
        uint16_t count = auto_jt_u16(v + node + 4u);
        uint8_t prime = v[node + 6u];
        if (!count || count > RX_JTABLE_ACPH_SYMBOL_COUNT ||
            (!prime && count != RX_JTABLE_ACPH_SYMBOL_COUNT) ||
            count > (leaves - node - RX_JTABLE_ACPH_NODE_SIZE) / RX_JTABLE_ACPH_SLOT_SIZE) goto done;
        size_t end = node + RX_JTABLE_ACPH_NODE_SIZE + count * RX_JTABLE_ACPH_SLOT_SIZE;
        for (size_t i = 0; i < count; ++i) {
            const unsigned char *slot = v + node + RX_JTABLE_ACPH_NODE_SIZE + i * RX_JTABLE_ACPH_SLOT_SIZE;
            unsigned kind = slot[2];
            if (kind == RX_JTABLE_ACPH_SLOT_EMPTY) continue;
            uint16_t symbol = auto_jt_u16(slot);
            size_t off = auto_jt_u32(slot + 4u);
            if (symbol > RX_JTABLE_ACPH_END_SYMBOL || rx_jtable_acph_hash(symbol, prime, count) != i) goto done;
            if (kind == RX_JTABLE_ACPH_SLOT_CHILD) {
                if (off < end || off >= leaves || (off & 7u) || incoming[off / 8u]) goto done;
                incoming[off / 8u] = 1;
                ++children;
            } else if (kind == RX_JTABLE_ACPH_SLOT_LEAF) {
                if (!found) {
                    if (off < end || off > len || cases > (len - off) / RX_JTABLE_ACPH_LEAF_SIZE) goto done;
                    leaves = off;
                }
                if (found >= cases || off != leaves + found * RX_JTABLE_ACPH_LEAF_SIZE) goto done;
                ++found;
            } else goto done;
        }
        node = end;
        ++nodes;
    }
    if (node == leaves && found == cases && children + 1u == nodes) result = leaves;
done:
    free(incoming);
    return result;
}

static const string_constant *snap_binary_record(const unsigned char *pool, size_t size, size_t off) {
    size_t min = offsetof(string_constant, string) + 1u;
    if (!pool || (off & 7u) || off > size || size - off < min) return NULL;
    const string_constant *s = (const string_constant *)(pool + off);
    size_t n = s->base.size_in_pool;
    if (s->base.type != BINARY_CONST || (n & 7u) || n < min || n > size - off ||
        s->string_len > n - min || s->string[s->string_len]) return NULL;
    return s;
}

/* The target offsets are absolute VM words; key, node and slot offsets are
 * payload-relative bytes. Validate local instruction starts before packing.
 * A later pass writes only the target fields into a private record. */
static int snap_table_targets(const string_constant *s, const uint8_t *heads,
                              size_t start, size_t end, int64_t delta, unsigned char *out) {
    if (!s || s->string_len < RX_JTABLE_HEADER_SIZE) return 0;
    const unsigned char *v = (const unsigned char *)s->string;
    size_t len = s->string_len, header = auto_jt_u16(v + 2u), cases = auto_jt_u32(v + 8u);
    size_t first = header, rows = cases, stride = RX_JTABLE_LINEAR_ENTRY_SIZE;
    if (v[1] || !cases || header > len) return 0;
    if (v[0] == RX_JTABLE_ALG_LINEAR) {
        if (header != RX_JTABLE_HEADER_SIZE) return 0;
    } else if (v[0] == RX_JTABLE_ALG_OPENHASH) {
        if (header != RX_JTABLE_OPEN_HEADER_SIZE) return 0;
        rows = auto_jt_u32(v + 12u);
        stride = RX_JTABLE_OPEN_SLOT_SIZE;
        if (rows < 2u || (rows & (rows - 1u)) || cases > rows / 2u) return 0;
    } else if (v[0] == RX_JTABLE_ALG_ACPH) {
        if (header != RX_JTABLE_ACPH_HEADER_SIZE) return 0;
        first = snap_acph_rows(v, len, cases);
        if (!first) return 0;
        stride = RX_JTABLE_ACPH_LEAF_SIZE;
    } else return 0;
    if (rows > (len - first) / stride) return 0;
    size_t keys = first + rows * stride, key_bytes = 0, found = 0;
    size_t fixed = auto_jt_u32(v + 4u);
    for (size_t i = 0; i < rows; ++i) {
        size_t target_at = first + (i + 1u) * stride - 4u;
        size_t key = auto_jt_u32(v + target_at - 8u);
        if (v[0] == RX_JTABLE_ALG_OPENHASH && key == RX_JTABLE_OPEN_EMPTY) continue;
        size_t length = auto_jt_u32(v + target_at - 4u);
        uint32_t target = auto_jt_u32(v + target_at);
        if (key < keys || key > len || length > len - key || length > len - keys - key_bytes ||
            (fixed && fixed != length) || target < start || target >= end ||
            (heads && !heads[target - start])) return 0;
        key_bytes += length;
        if (v[0] == RX_JTABLE_ALG_OPENHASH &&
            auto_jt_u32(v + target_at - 12u) != rx_jtable_hash_bytes(v + key, length)) return 0;
        if (out) {
            int64_t moved = (int64_t)target + delta;
            if (moved < 0 || moved > UINT32_MAX) return 0;
            for (unsigned j = 0; j < 4u; ++j) out[target_at + j] = (uint8_t)((uint32_t)moved >> (8u * j));
        }
        ++found;
    }
    return found == cases;
}

static int snap_offset_cmp(const void *a, const void *b) {
    size_t x = *(const size_t *)a, y = *(const size_t *)b;
    return (x > y) - (x < y);
}

static int snap_tables_local(const module *m, const proc_runtime *pe) {
    if (pe->end <= pe->start || pe->end > m->segment.inst_size || pe->end > UINT32_MAX) return 0;
    const bin_code *code = m->segment.binary;
    size_t span = pe->end - pe->start, count = 0;
    uint8_t *heads = calloc(span, 1u);
    size_t *offsets = NULL;
    int ok = 0;
    if (!heads || span > SIZE_MAX / sizeof(*offsets)) goto done;
    offsets = malloc(span * sizeof(*offsets));
    if (!offsets) goto done;
    for (size_t pc = pe->start; pc < pe->end; ) {
        unsigned op = code[pc].instruction.opcode;
        if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) goto done;
        size_t w = fmt_word_width(g_op_info[op].fmt);
        if (!w || w > pe->end - pc || w - 1u != (size_t)code[pc].instruction.no_ops) goto done;
        heads[pc - pe->start] = 1;
        size_t table = auto_jtable_operand(op);
        if (table) offsets[count++] = code[pc + table].index;
        pc += w;
    }
    qsort(offsets, count, sizeof(*offsets), snap_offset_cmp);
    for (size_t j = 0; j < count; ++j) {
        if (j && offsets[j] == offsets[j - 1u]) continue;
        const string_constant *s = snap_binary_record(m->segment.const_pool, m->segment.const_size, offsets[j]);
        if (!snap_table_targets(s, heads, pe->start, pe->end, 0, NULL)) goto done;
    }
    ok = count != 0;
done:
    free(offsets);
    free(heads);
    return ok;
}

typedef struct {
    size_t record;
    int64_t delta;
    bin_code *operand;
} snap_table_site;

static int snap_table_site_cmp(const void *a, const void *b) {
    const snap_table_site *x = a, *y = b;
    if (x->record != y->record) return x->record > y->record ? 1 : -1;
    return (x->delta > y->delta) - (x->delta < y->delta);
}

/* Pool IDs may be shared across modules. As in the linker, give each moved
 * dispatch its own version of the binary constant, keyed by record and PC
 * translation. Ordinary byte operands and metadata still name the original.
 * The ordinary pool pass then removes versions with no remaining users. */
static int snap_copy_tables(forge_snapshot_builder *b, uint32_t index, module *const *mods) {
    snap_table_site *sites = NULL;
    size_t count = 0, cap = 0;
    uint8_t *seen = NULL, *copy = NULL;
    int ok = 0;
    for (uint32_t mi = 0; mi < b->module_count; ++mi) {
        const rxvm_forge_snap_module *sm = &b->modules[mi];
        if (sm->pool_idx != index || !sm->inst_size) continue;
        bin_code *code = (bin_code *)(b->code_blob + sm->code_byte_off);
        for (uint32_t pi = 0; pi < sm->proc_count; ++pi) {
            const rxvm_forge_snap_proc *sp = &b->procs[sm->proc_begin + pi];
            const proc_runtime *pe = &mods[mi]->procedures[pi];
            if (sp->kind != RXVM_FORGE_SNAP_PROC_OWNED_BYTECODE || sp->has_guard_tokens ||
                sp->start == pe->start || sp->start >= sp->end) continue;
            if (!seen && !(seen = calloc((size_t)sm->inst_size, 1u))) goto done;
            if (seen[sp->start]) continue;
            seen[sp->start] = 1;
            for (size_t pc = (size_t)sp->start; pc < sp->end; ) {
                unsigned op = code[pc].instruction.opcode;
                if (op >= OP_MAX_INSTRUCTIONS || !g_op_info[op].fmt) goto done;
                size_t width = fmt_word_width(g_op_info[op].fmt);
                if (!width || width > sp->end - pc) goto done;
                size_t table = auto_jtable_operand(op);
                if (table) {
                    if (count == cap) {
                        if (cap > SIZE_MAX / 2u / sizeof(*sites)) goto done;
                        size_t next = cap ? 2u * cap : 16u;
                        snap_table_site *more = realloc(sites, next * sizeof(*sites));
                        if (!more) goto done;
                        sites = more;
                        cap = next;
                    }
                    bin_code *cell = &code[pc + table];
                    sites[count++] = (snap_table_site){cell->index, (int64_t)sp->start - (int64_t)pe->start, cell};
                }
                pc += width;
            }
        }
        free(seen);
        seen = NULL;
    }
    if (count) {
        qsort(sites, count, sizeof(*sites), snap_table_site_cmp);
        size_t size = (size_t)b->pool_sizes[index], total = size;
        const unsigned char *source = b->pool_ptrs[index];
        for (size_t i = 0; i < count; ++i) {
            if (i && !snap_table_site_cmp(&sites[i - 1u], &sites[i])) continue;
            const string_constant *s = snap_binary_record(source, size, sites[i].record);
            if (!s || total > INT_MAX || s->base.size_in_pool > INT_MAX - total) goto done;
            total += s->base.size_in_pool;
        }
        copy = malloc(total);
        if (!copy) goto done;
        memcpy(copy, source, size);
        size_t dest = size;
        for (size_t i = 0; i < count; ) {
            const snap_table_site *site = &sites[i];
            const string_constant *s = (const string_constant *)(source + site->record);
            string_constant *out = (string_constant *)(copy + dest);
            memcpy(out, s, s->base.size_in_pool);
            if (!snap_table_targets(s, NULL, 0u, UINT32_MAX, site->delta, (unsigned char *)out->string)) goto done;
            do {
                sites[i++].operand->index = dest;
            } while (i < count && !snap_table_site_cmp(site, &sites[i]));
            dest += s->base.size_in_pool;
        }
        b->pool_ptrs[index] = b->owned_pools[index] = copy;
        b->pool_sizes[index] = total;
        copy = NULL;
    }
    ok = 1;
done:
    free(seen);
    free(copy);
    free(sites);
    return ok;
}

static void snap_compact_pool(forge_snapshot_builder *b, uint32_t index, const snap_pool_needs *needs) {
    uint64_t bytes = b->pool_sizes[index];
    if (!bytes || bytes > INT_MAX || (bytes & 7u) || !b->pool_ptrs[index] ||
        ((uintptr_t)b->pool_ptrs[index] & 7u)) return;
    snap_pool p = {.source = b->pool_ptrs[index], .size = (size_t)bytes};
    p.map = malloc(p.size / 8u * sizeof(*p.map));
    if (!p.map || !snap_index_pool(&p)) goto done;
    if (p.record_count) {
        p.pending = malloc(p.record_count * sizeof(*p.pending));
        if (!p.pending) goto done;
    }
    if (!snap_module_refs(b, index, &p, needs)) goto done;

    /* Procedures and exposures can point at one another; publish the mark
     * before following a record. Aliases and shared tails are visited once. */
    while (p.pending_count) {
        uint32_t off = p.pending[--p.pending_count];
        const chameleon_constant *e = (const chameleon_constant *)(p.source + off);
        if (!snap_record_refs(&p, e, NULL)) goto done;
    }

    size_t used = 0;
    for (size_t off = 0; off < p.size; ) {
        const chameleon_constant *e = (const chameleon_constant *)(p.source + off);
        if (p.map[off / 8u] == SNAP_LIVE) {
            /* The next live entry starts strictly after this one. */
            assert(used <= off);
            p.map[off / 8u] = (uint32_t)used;
            used += e->size_in_pool;
            assert(used > p.map[off / 8u]);
        }
        off += e->size_in_pool;
    }
    if (used == p.size) goto done;
    /* Preserve a non-null base even for an empty pool. */
    p.output = malloc(used ? used : 1u);
    if (!p.output) goto done;
    for (size_t off = 0; off < p.size; ) {
        const chameleon_constant *e = (const chameleon_constant *)(p.source + off);
        uint32_t dest = p.map[off / 8u];
        if (dest != SNAP_DEAD) {
            memcpy(p.output + dest, e, e->size_in_pool);
            snap_record_refs(&p, e, p.output + dest);
        }
        off += e->size_in_pool;
    }

    /* Both walks above have validated the immutable input. All addresses
     * shrink monotonically, preserving the sorted runtime-procedure lookup. */
    snap_module_refs(b, index, &p, needs);
    free(b->owned_pools[index]);
    b->owned_pools[index] = p.output;
    b->pool_ptrs[index] = p.output;
    b->pool_sizes[index] = used;
done:
    free(p.pending);
    free(p.map);
}

/* Keep PROC_CONST.start synchronized with compacted snapshot bytecode offsets
 * so worker contexts materializing overlays from rxvm_program_generation
 * resolve post-strip procedure entry PCs rather than pre-strip offsets. */
static int snap_sync_proc_starts(forge_snapshot_builder *b, uint32_t index) {
    uint64_t bytes = b->pool_sizes[index];
    if (!bytes || !b->pool_ptrs[index]) return 1;
    for (uint32_t mi = 0; mi < b->module_count; ++mi) {
        const rxvm_forge_snap_module *sm = &b->modules[mi];
        if (sm->pool_idx != index) continue;
        for (uint32_t pi = 0; pi < sm->proc_count; ++pi) {
            const rxvm_forge_snap_proc *sp = &b->procs[sm->proc_begin + pi];
            if (sp->kind != RXVM_FORGE_SNAP_PROC_OWNED_BYTECODE) continue;
            if (sp->cpool_offset > bytes ||
                bytes - (size_t)sp->cpool_offset < offsetof(proc_constant, name) + 1u) {
                return 0;
            }
            const proc_constant *src_pc =
                (const proc_constant *)(b->pool_ptrs[index] + (size_t)sp->cpool_offset);
            if (src_pc->base.type != PROC_CONST) return 0;
            if (src_pc->start != (size_t)sp->start) {
                if (!b->owned_pools[index]) {
                    unsigned char *copy = malloc((size_t)bytes);
                    if (!copy) return 0;
                    memcpy(copy, b->pool_ptrs[index], (size_t)bytes);
                    b->owned_pools[index] = copy;
                    b->pool_ptrs[index] = copy;
                }
                proc_constant *dst_pc =
                    (proc_constant *)(b->owned_pools[index] + (size_t)sp->cpool_offset);
                dst_pc->start = (size_t)sp->start;
            }
        }
    }
    return 1;
}

static int snap_compact_pools(forge_snapshot_builder *b, module *const *mods, int needs_contracts,
                              int needs_callables, int report) {
    snap_pool_needs needs = {.contracts = needs_contracts, .callables = needs_callables};
    int compact = 1;
    for (uint32_t mi = 0; mi < b->module_count; ++mi) {
        if (!snap_visit_code(b, &b->modules[mi], NULL, &needs)) compact = 0;
    }
    b->owned_pools = calloc(b->pool_count, sizeof(*b->owned_pools));
    if (b->pool_count && !b->owned_pools) return 0;
    uint64_t before = 0, after = 0;
    for (uint32_t i = 0; i < b->pool_count; ++i) {
        before += b->pool_sizes[i];
        if (!snap_copy_tables(b, i, mods)) return 0;
        if (compact) snap_compact_pool(b, i, &needs);
        if (!snap_sync_proc_starts(b, i)) return 0;
        after += b->pool_sizes[i];
    }
    if (report) fprintf(stderr, "[rxforge-strip] orig_pool=%" PRIu64
                                " B -> compacted_pool=%" PRIu64 " B\n", before, after);
    return 1;
}

#undef SNAP_LIVE
#undef SNAP_DEAD
#undef SNAP_NONENTRY
#undef SNAP_VALUE
#undef SNAP_EXPOSE
#undef SNAP_PROC
#undef SNAP_BINARY
#undef SNAP_STRING
#undef SNAP_KIND
