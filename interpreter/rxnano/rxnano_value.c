/*
 * cREXX License (MIT)
 *
 * Compact 16-byte (ILP32) / 24-byte (LP64) single-domain union nano_value
 * implementation, pointer-stable chunked object attributes, Two-Tier Aliasing
 * reference lifetimes, stateless UTF-8, and native stems.
 */

#include "rxnano_internal.h"

void nano_val_init(nano_value *v) {
    memset(v, 0, sizeof(*v));
}

static int nano_bytes_are_ascii(const char *s, size_t len) {
    size_t i;
    for (i = 0u; i < len; i++) {
        if ((unsigned char)s[i] >= 0x80u) return 0;
    }
    return 1;
}

static void nano_free_bin(rxnano_vm *vm, nano_bin *b) {
    if (!b) return;
    if (b->ops && b->ops->finalize) {
        nano_rxpa_payload_finalize(vm, b->ops, b);
    }
    nano_free(vm, b);
}

static void nano_free_obj_now(rxnano_vm *vm, nano_obj *o) {
    uint32_t i;
    uint16_t c, nchunks;
    if (!o) return;
    nchunks = NANO_OBJ_NUM_CHUNKS(o);
    for (i = 0u; i < o->max_attrs; i++) {
        nano_value *slot = o->attrs[i];
        if (slot) {
            if (slot->status & NANO_PRIV_HAS_REF) {
                nano_ref_expire_storage(vm, slot);
            }
            nano_val_clear(vm, slot);
        }
    }
    for (c = 0u; c < nchunks; c++) {
        nano_free(vm, o->chunks[c]);
    }
    if (o->attrs != o->inline_ptrs) {
        nano_free(vm, o->attrs);
    }
    nano_free(vm, o);
}

void nano_drain_quarantined_objs(rxnano_vm *vm) {
    nano_obj *o;
    if (!vm) return;
    while ((o = vm->quarantined_objs) != NULL) {
        vm->quarantined_objs = (nano_obj *)(uintptr_t)o->custom_type;
        o->custom_type = NULL;
        nano_free_obj_now(vm, o);
    }
}

static void nano_free_obj(rxnano_vm *vm, nano_obj *o, int allow_quarantine) {
    if (!o) return;
    if (allow_quarantine && vm && vm->exec_depth > 0u &&
        (o->num_chunks & NANO_OBJ_FLAG_HAS_ATTRLINK) != 0u) {
        uint32_t i;
        for (i = 0u; i < o->max_attrs; i++) {
            nano_value *slot = o->attrs[i];
            if (slot && (slot->status & NANO_PRIV_HAS_REF)) {
                nano_ref_expire_storage(vm, slot);
                slot->status &= ~NANO_PRIV_HAS_REF;
            }
        }
        o->custom_type = (const char *)(uintptr_t)vm->quarantined_objs;
        vm->quarantined_objs = o;
        return;
    }
    nano_free_obj_now(vm, o);
}

static void nano_ref_release(rxnano_vm *vm, nano_ref_cell *ref) {
    if (!ref) return;
    if (ref->refcount > 1u) {
        ref->refcount--;
        return;
    }
    /* Remove from vm->active_refs if still linked */
    {
        nano_ref_cell **pp = &vm->active_refs;
        while (*pp) {
            if (*pp == ref) {
                *pp = ref->next_active;
                break;
            }
            pp = &(*pp)->next_active;
        }
    }
    nano_free(vm, ref);
}

static void nano_free_stem(rxnano_vm *vm, nano_stem *st) {
    uint32_t i;
    if (!st) return;
    nano_val_clear(vm, &st->def_val);
    for (i = 0u; i < st->count; i++) {
        if (st->entries[i].key) nano_free(vm, st->entries[i].key);
        nano_val_clear(vm, &st->entries[i].val);
    }
    if (st->entries) nano_free(vm, st->entries);
    nano_free(vm, st);
}

/* Release any heap payload owned by v while preserving NANO_PRIV_HAS_REF bit
 * (which belongs to the storage slot itself rather than its current value!). */
static void nano_val_reset_whole_ex(rxnano_vm *vm, nano_value *v, int allow_quarantine) {
    uint32_t keep_ref = v->status & NANO_PRIV_HAS_REF;
    switch (v->kind) {
        case NANO_KIND_STR:       nano_free(vm, v->u.str); break;
        case NANO_KIND_BIN:       nano_free_bin(vm, v->u.bin); break;
        case NANO_KIND_OBJ:       nano_free_obj(vm, v->u.obj, allow_quarantine); break;
        case NANO_KIND_DEC_HEAP:  nano_free(vm, v->u.dec); break;
        case NANO_KIND_REF:       nano_ref_release(vm, v->u.ref); break;
        case NANO_KIND_STEM:      nano_free_stem(vm, v->u.stem); break;
        default: break;
    }
    memset(v, 0, sizeof(*v));
    v->status = keep_ref;
}

void nano_val_reset_whole(rxnano_vm *vm, nano_value *v) {
    nano_val_reset_whole_ex(vm, v, 1);
}

/* Full destruction of storage slot (expires any REFMAKE targeting this slot). */
void nano_val_clear(rxnano_vm *vm, nano_value *v) {
    if (!v) return;
    if (v->status & NANO_PRIV_HAS_REF) {
        nano_ref_expire_storage(vm, v);
        v->status &= ~NANO_PRIV_HAS_REF;
    }
    nano_val_reset_whole_ex(vm, v, 0);
    v->status = 0u;
}

/* --- Integer Accessors --- */
void nano_set_int(rxnano_vm *vm, nano_value *v, int64_t val) {
    uint32_t keep_flags = v->status & (NANO_PRIV_HAS_REF | NANO_PRIV_TYPED | RXFLAG_PUBLIC_WRITABLE_MASK);
    int16_t keep_tag = (v->status & NANO_PRIV_TYPED) ? v->meta_i16 : 0;
    if (v->kind > NANO_KIND_CSTR) nano_val_reset_whole(vm, v);
    v->status = keep_flags;
    v->kind = NANO_KIND_INT64;
    v->dec_meta = 0u;
    v->meta_i16 = keep_tag;
    v->u.i64 = val;
}

void nano_set_int_or_bin_cursor(rxnano_vm *vm, nano_value *v, int64_t val) {
    if (v->kind == NANO_KIND_BIN && v->u.bin && !v->u.bin->ops &&
        val >= 0 && (uint64_t)val <= UINT32_MAX) {
        v->u.bin->cursor = (uint32_t)val;
        v->u.bin->payload_flags |= NANO_BIN_FLAG_CURSOR;
        return;
    }
    nano_set_int(vm, v, val);
}

int64_t nano_get_int(const nano_value *v) {
    if (!v) return 0;
    if (v->kind == NANO_KIND_INT64) return v->u.i64;
    if (v->kind == NANO_KIND_BIN && v->u.bin &&
        (v->u.bin->payload_flags & NANO_BIN_FLAG_CURSOR) != 0u) {
        return (int64_t)v->u.bin->cursor;
    }
    return 0;
}

/* --- Float Accessors --- */
void nano_set_float(rxnano_vm *vm, nano_value *v, double val) {
    uint32_t keep_flags = v->status & (NANO_PRIV_HAS_REF | NANO_PRIV_TYPED | RXFLAG_PUBLIC_WRITABLE_MASK);
    int16_t keep_tag = (v->status & NANO_PRIV_TYPED) ? v->meta_i16 : 0;
    if (v->kind > NANO_KIND_CSTR) nano_val_reset_whole(vm, v);
    v->status = keep_flags;
    v->kind = NANO_KIND_FLOAT64;
    v->dec_meta = 0u;
    v->meta_i16 = keep_tag;
    v->u.f64 = val;
}

double nano_get_float(const nano_value *v) {
    if (!v) return 0.0;
    return (v->kind == NANO_KIND_FLOAT64) ? v->u.f64 : 0.0;
}

/* --- String Accessors (Zero-Copy CSTR + Heap nano_str) --- */
void nano_set_cstr(rxnano_vm *vm, nano_value *v, const char *ptr, uint32_t len, int is_ascii) {
    uint32_t keep_flags = v->status & (NANO_PRIV_HAS_REF | NANO_PRIV_TYPED | RXFLAG_PUBLIC_WRITABLE_MASK);
    int16_t keep_tag = (v->status & NANO_PRIV_TYPED) ? v->meta_i16 : 0;
    if (v->kind > NANO_KIND_CSTR) nano_val_reset_whole(vm, v);
    v->kind = NANO_KIND_CSTR;
    v->dec_meta = 0u;
    v->meta_i16 = keep_tag;
    v->u.cstr.ptr = ptr ? ptr : "";
    v->u.cstr.len = len;
    v->status = keep_flags | RXFLAG_VM_UTF8_VALID |
                (is_ascii ? (NANO_PRIV_ASCII | RXFLAG_VM_UTF8_COUNT_VALID | RXFLAG_LANG_NORMAL_FORM_MASK) : 0u);
}

static nano_utf8_cursor *nano_str_utf8_tail(nano_str *s) {
    size_t cap_bytes, off;
    if (!s || !(s->cap & NANO_STR_HAS_UTF8_TAIL)) return NULL;
    cap_bytes = (size_t)(s->cap & NANO_STR_CAP_MASK);
    off = (offsetof(nano_str, data) + cap_bytes + 4u) & ~(size_t)3u;
    return (nano_utf8_cursor *)((unsigned char *)s + off);
}

static const nano_utf8_cursor *nano_str_utf8_tail_const(const nano_str *s) {
    size_t cap_bytes, off;
    if (!s || !(s->cap & NANO_STR_HAS_UTF8_TAIL)) return NULL;
    cap_bytes = (size_t)(s->cap & NANO_STR_CAP_MASK);
    off = (offsetof(nano_str, data) + cap_bytes + 4u) & ~(size_t)3u;
    return (const nano_utf8_cursor *)((const unsigned char *)s + off);
}

static nano_str *nano_alloc_str_cap(rxnano_vm *vm, size_t cap, size_t len,
                                    const char *ptr, int is_ascii) {
    nano_str *s;
    size_t alloc_bytes;
    if (cap < len || cap > UINT32_C(0x7FFFFFF0)) return NULL;
    if (is_ascii) {
        alloc_bytes = offsetof(nano_str, data) + cap + 1u;
    } else {
        size_t tail_off = (offsetof(nano_str, data) + cap + 4u) & ~(size_t)3u;
        alloc_bytes = tail_off + sizeof(nano_utf8_cursor);
    }
    s = (nano_str *)nano_alloc(vm, alloc_bytes);
    if (!s) return NULL;
    s->byte_len = (uint32_t)len;
    s->cap = (uint32_t)cap | (is_ascii ? 0u : NANO_STR_HAS_UTF8_TAIL);
    if (len && ptr) memcpy(s->data, ptr, len);
    s->data[len] = '\0';
    if (!is_ascii) {
        nano_utf8_cursor *cur = nano_str_utf8_tail(s);
        cur->char_len = NANO_UTF8_UNCACHED;
        cur->cur_char = 0u;
        cur->cur_byte = 0u;
    }
    return s;
}

static nano_str *nano_alloc_str_ex(rxnano_vm *vm, const char *ptr, size_t len, int is_ascii) {
    return nano_alloc_str_cap(vm, len, len, ptr, is_ascii);
}

static nano_str *nano_alloc_str(rxnano_vm *vm, const char *ptr, size_t len) {
    int is_ascii = nano_bytes_are_ascii(ptr ? ptr : "", len);
    return nano_alloc_str_ex(vm, ptr, len, is_ascii);
}

int nano_set_str(rxnano_vm *vm, nano_value *v, const char *ptr, size_t len) {
    int is_ascii = nano_bytes_are_ascii(ptr ? ptr : "", len);
    uint32_t keep_flags = v->status & (NANO_PRIV_HAS_REF | NANO_PRIV_TYPED | RXFLAG_PUBLIC_WRITABLE_MASK);
    int16_t keep_tag = (v->status & NANO_PRIV_TYPED) ? v->meta_i16 : 0;
    (void)nano_alloc_str;
    /* In-place reuse when v already owns a uniquely-sized nano_str (with UTF-8 tail if !is_ascii)
     * and ptr does not alias it. */
    if (v->kind == NANO_KIND_STR && v->u.str) {
        nano_str *cur_s = v->u.str;
        uint32_t cap_bytes = cur_s->cap & NANO_STR_CAP_MASK;
        int has_tail = (cur_s->cap & NANO_STR_HAS_UTF8_TAIL) != 0u;
        if (len <= (size_t)cap_bytes && (is_ascii || has_tail) &&
            (!ptr || ptr < cur_s->data || ptr >= cur_s->data + cap_bytes + 1u)) {
            if (len && ptr) memcpy(cur_s->data, ptr, len);
            cur_s->data[len] = '\0';
            cur_s->byte_len = (uint32_t)len;
            if (has_tail) {
                nano_utf8_cursor *tc = nano_str_utf8_tail(cur_s);
                tc->char_len = NANO_UTF8_UNCACHED;
                tc->cur_char = 0u;
                tc->cur_byte = 0u;
            }
            v->meta_i16 = keep_tag;
            v->status = keep_flags | RXFLAG_VM_UTF8_VALID |
                        (is_ascii ? (NANO_PRIV_ASCII | RXFLAG_VM_UTF8_COUNT_VALID) : 0u);
            return RXNANO_OK;
        }
    }
    {
        nano_str *ns = nano_alloc_str_ex(vm, ptr, len, is_ascii);
        if (!ns) return RXNANO_ERR_NOMEM;
        nano_val_reset_whole(vm, v);
        v->kind = NANO_KIND_STR;
        v->meta_i16 = keep_tag;
        v->u.str = ns;
        v->status = keep_flags | RXFLAG_VM_UTF8_VALID |
                    (is_ascii ? (NANO_PRIV_ASCII | RXFLAG_VM_UTF8_COUNT_VALID) : 0u);
        return RXNANO_OK;
    }
}

int nano_append_str_bytes(rxnano_vm *vm, nano_value *v, int add_space,
                          const char *rhs_ptr, size_t rhs_len) {
    const char *sa;
    size_t la;
    int lhs_ascii = 1;
    int rhs_ascii = nano_bytes_are_ascii(rhs_ptr ? rhs_ptr : "", rhs_len);
    int res_ascii;
    size_t sp = add_space ? 1u : 0u;
    size_t tot;
    uint32_t keep_flags = v->status & (NANO_PRIV_HAS_REF | NANO_PRIV_TYPED | RXFLAG_PUBLIC_WRITABLE_MASK);
    int16_t keep_tag = (v->status & NANO_PRIV_TYPED) ? v->meta_i16 : 0;

    nano_get_str_view(v, &sa, &la, &lhs_ascii);
    res_ascii = lhs_ascii && rhs_ascii;
    if (rhs_len > UINT32_C(0x7FFFFFF0) || la > UINT32_C(0x7FFFFFF0) - sp - rhs_len) {
        return RXNANO_ERR_NOMEM;
    }
    tot = la + sp + rhs_len;

    if (v->kind == NANO_KIND_STR && v->u.str) {
        nano_str *cur_s = v->u.str;
        uint32_t cap_bytes = cur_s->cap & NANO_STR_CAP_MASK;
        int has_tail = (cur_s->cap & NANO_STR_HAS_UTF8_TAIL) != 0u;
        if (tot <= (size_t)cap_bytes && (res_ascii || has_tail)) {
            if (rhs_len && rhs_ptr) memmove(cur_s->data + la + sp, rhs_ptr, rhs_len);
            if (sp) cur_s->data[la] = ' ';
            cur_s->data[tot] = '\0';
            cur_s->byte_len = (uint32_t)tot;
            if (has_tail) {
                nano_utf8_cursor *tc = nano_str_utf8_tail(cur_s);
                tc->char_len = NANO_UTF8_UNCACHED;
                tc->cur_char = 0u;
                tc->cur_byte = 0u;
            }
            v->meta_i16 = keep_tag;
            v->status = keep_flags | RXFLAG_VM_UTF8_VALID |
                        (res_ascii ? (NANO_PRIV_ASCII | RXFLAG_VM_UTF8_COUNT_VALID) : 0u);
            return RXNANO_OK;
        }
    }

    {
        size_t old_cap = (v->kind == NANO_KIND_STR && v->u.str)
                       ? (size_t)(v->u.str->cap & NANO_STR_CAP_MASK) : la;
        size_t new_cap = (old_cap >= 16u)
                       ? (old_cap <= UINT32_C(0x3FFFFFF8) ? old_cap * 2u : UINT32_C(0x7FFFFFF0))
                       : 32u;
        nano_str *ns;
        if (new_cap < tot) new_cap = tot;
        ns = nano_alloc_str_cap(vm, new_cap, 0u, NULL, res_ascii);
        if (!ns) return RXNANO_ERR_NOMEM;
        if (la) memcpy(ns->data, sa, la);
        if (sp) ns->data[la] = ' ';
        if (rhs_len && rhs_ptr) memcpy(ns->data + la + sp, rhs_ptr, rhs_len);
        ns->data[tot] = '\0';
        ns->byte_len = (uint32_t)tot;
        nano_val_reset_whole(vm, v);
        v->kind = NANO_KIND_STR;
        v->meta_i16 = keep_tag;
        v->u.str = ns;
        v->status = keep_flags | RXFLAG_VM_UTF8_VALID |
                    (res_ascii ? (NANO_PRIV_ASCII | RXFLAG_VM_UTF8_COUNT_VALID) : 0u);
        return RXNANO_OK;
    }
}

void nano_get_str_view(const nano_value *v, const char **out_ptr, size_t *out_len, int *out_ascii) {
    if (!v) {
        *out_ptr = "";
        *out_len = 0u;
        if (out_ascii) *out_ascii = 1;
        return;
    }
    if (v->kind == NANO_KIND_CSTR) {
        *out_ptr = v->u.cstr.ptr ? v->u.cstr.ptr : "";
        *out_len = (size_t)v->u.cstr.len;
        if (out_ascii) *out_ascii = (v->status & NANO_PRIV_ASCII) != 0u;
        return;
    }
    if (v->kind == NANO_KIND_STR && v->u.str) {
        *out_ptr = v->u.str->data;
        *out_len = (size_t)v->u.str->byte_len;
        if (out_ascii) *out_ascii = (v->status & NANO_PRIV_ASCII) != 0u;
        return;
    }
    *out_ptr = "";
    *out_len = 0u;
    if (out_ascii) *out_ascii = 1;
}

/* --- Binary Accessors --- */
static nano_bin *nano_alloc_bin(rxnano_vm *vm, const void *ptr, size_t len, size_t cap) {
    nano_bin *b;
    if (cap < len) cap = len;
    if (cap > UINT32_C(0x7FFFFFF0)) return NULL;
    b = (nano_bin *)nano_alloc(vm, offsetof(nano_bin, data) + (cap ? cap : 1u));
    if (!b) return NULL;
    b->byte_len = (uint32_t)len;
    b->cap = (uint32_t)cap;
    b->ops = NULL;
    b->payload_flags = 0u;
    b->cursor = 0u;
    if (len && ptr) memcpy(b->data, ptr, len);
    else if (cap) memset(b->data, 0, cap);
    return b;
}

int nano_set_bin(rxnano_vm *vm, nano_value *v, const void *ptr, size_t len) {
    nano_bin *nb = nano_alloc_bin(vm, ptr, len, len);
    uint32_t keep_flags;
    int16_t keep_tag;
    if (!nb) return RXNANO_ERR_NOMEM;
    keep_flags = v->status & (NANO_PRIV_HAS_REF | NANO_PRIV_TYPED | RXFLAG_PUBLIC_WRITABLE_MASK);
    keep_tag = (v->status & NANO_PRIV_TYPED) ? v->meta_i16 : 0;
    nano_val_reset_whole(vm, v);
    v->status = keep_flags;
    v->kind = NANO_KIND_BIN;
    v->meta_i16 = keep_tag;
    v->u.bin = nb;
    return RXNANO_OK;
}

nano_bin *nano_ensure_writable_bin(rxnano_vm *vm, nano_value *v, size_t min_cap) {
    nano_bin *cur = (v->kind == NANO_KIND_BIN) ? v->u.bin : NULL;
    nano_bin *nb;
    uint32_t keep_flags;
    int16_t keep_tag;

    if (cur && !cur->ops && cur->cap >= min_cap) return cur;
    {
        size_t old_len = cur ? (size_t)cur->byte_len : 0u;
        size_t new_cap = min_cap > old_len ? min_cap : old_len;
        uint32_t keep_pflags = cur ? (cur->payload_flags & NANO_BIN_FLAG_CURSOR) : 0u;
        uint32_t keep_cur = cur ? cur->cursor : 0u;
        nb = nano_alloc_bin(vm, cur ? cur->data : NULL, old_len, new_cap);
        if (!nb) return NULL;
        nb->payload_flags = keep_pflags;
        nb->cursor = keep_cur;
        if (new_cap > old_len) memset(nb->data + old_len, 0, new_cap - old_len);
    }
    keep_flags = v->status & (NANO_PRIV_HAS_REF | NANO_PRIV_TYPED | RXFLAG_PUBLIC_WRITABLE_MASK);
    keep_tag = (v->status & NANO_PRIV_TYPED) ? v->meta_i16 : 0;
    nano_val_reset_whole(vm, v);
    v->status = keep_flags;
    v->kind = NANO_KIND_BIN;
    v->meta_i16 = keep_tag;
    v->u.bin = nb;
    return nb;
}

void nano_get_bin_view(const nano_value *v, const unsigned char **out_ptr, size_t *out_len) {
    static const unsigned char empty_b[1] = {0};
    if (v && v->kind == NANO_KIND_BIN && v->u.bin) {
        *out_ptr = v->u.bin->data;
        *out_len = (size_t)v->u.bin->byte_len;
        return;
    }
    *out_ptr = empty_b;
    *out_len = 0u;
}

/* --- Interned Type Tags & Object / Array Chunked Attribute Storage --- */
uint16_t nano_intern_type_tag(rxnano_vm *vm, uint16_t mod_idx,
                              uint32_t type_id, const char *custom_type) {
    uint16_t i;
    if (!vm) return 0u;
    for (i = 0u; i < vm->num_type_tags; i++) {
        const nano_type_tag *t = &vm->type_tags[i];
        if (t->graph_mod_idx == mod_idx && t->type_id == type_id) {
            if (t->custom_type == custom_type) return (uint16_t)(i + 1u);
            if (t->custom_type && custom_type && strcmp(t->custom_type, custom_type) == 0)
                return (uint16_t)(i + 1u);
        }
    }
    if (vm->num_type_tags >= UINT16_C(0xFFFE)) return 0u;
    if (vm->num_type_tags == vm->cap_type_tags) {
        uint16_t ncap = (uint16_t)(vm->cap_type_tags ? vm->cap_type_tags * 2u : 8u);
        nano_type_tag *nt = (nano_type_tag *)nano_realloc(
            vm, vm->type_tags,
            (size_t)vm->cap_type_tags * sizeof(nano_type_tag),
            (size_t)ncap * sizeof(nano_type_tag));
        if (!nt) return 0u;
        vm->type_tags = nt;
        vm->cap_type_tags = ncap;
    }
    vm->type_tags[vm->num_type_tags].graph_mod_idx = mod_idx;
    vm->type_tags[vm->num_type_tags].pad = 0u;
    vm->type_tags[vm->num_type_tags].type_id = type_id;
    vm->type_tags[vm->num_type_tags].custom_type = custom_type;
    vm->num_type_tags++;
    return vm->num_type_tags;
}

int nano_apply_type_tag(rxnano_vm *vm, nano_value *v, uint16_t tag_id) {
    if (!vm || !v || tag_id == 0u || tag_id > vm->num_type_tags) return RXNANO_ERR_ARGS;
    if (v->kind == NANO_KIND_DEC_INLINE) {
        if (nano_dec_spill_inline_to_heap(vm, v) != RXNANO_OK) return RXNANO_ERR_NOMEM;
    }
    if (v->kind == NANO_KIND_OBJ && v->u.obj) {
        const nano_type_tag *t = &vm->type_tags[tag_id - 1u];
        v->u.obj->graph_mod_idx = t->graph_mod_idx;
        v->u.obj->type_id = t->type_id;
        v->u.obj->custom_type = t->custom_type;
    }
    v->status |= NANO_PRIV_TYPED;
    v->meta_i16 = (int16_t)tag_id;
    return RXNANO_OK;
}

int nano_get_val_type(const rxnano_vm *vm, const nano_value *v,
                      uint16_t *out_mod_idx, uint32_t *out_type_id,
                      const char **out_custom_type) {
    if (out_mod_idx) *out_mod_idx = UINT16_MAX;
    if (out_type_id) *out_type_id = UINT32_MAX;
    if (out_custom_type) *out_custom_type = NULL;
    if (!v) return 0;
    if (v->kind == NANO_KIND_OBJ && v->u.obj &&
        (v->u.obj->type_id != UINT32_MAX || v->u.obj->custom_type != NULL)) {
        if (out_mod_idx) *out_mod_idx = v->u.obj->graph_mod_idx;
        if (out_type_id) *out_type_id = v->u.obj->type_id;
        if (out_custom_type) *out_custom_type = v->u.obj->custom_type;
        return 1;
    }
    if (vm && (v->status & NANO_PRIV_TYPED)) {
        uint16_t tid = (uint16_t)v->meta_i16;
        if (tid > 0u && tid <= vm->num_type_tags) {
            const nano_type_tag *t = &vm->type_tags[tid - 1u];
            if (out_mod_idx) *out_mod_idx = t->graph_mod_idx;
            if (out_type_id) *out_type_id = t->type_id;
            if (out_custom_type) *out_custom_type = t->custom_type;
            return 1;
        }
    }
    return 0;
}

nano_obj *nano_get_obj(const nano_value *v) {
    if (!v) return NULL;
    return (v->kind == NANO_KIND_OBJ) ? v->u.obj : NULL;
}

nano_obj *nano_ensure_obj(rxnano_vm *vm, nano_value *v) {
    nano_obj *o = nano_get_obj(v);
    uint32_t keep_flags;
    int16_t keep_tag;
    uint32_t i;
    if (o) return o;

    o = (nano_obj *)nano_zalloc(vm, sizeof(nano_obj));
    if (!o) return NULL;
    o->graph_mod_idx = UINT16_MAX;
    o->type_id = UINT32_MAX;
    if (vm && (v->status & NANO_PRIV_TYPED)) {
        uint16_t tid = (uint16_t)v->meta_i16;
        if (tid > 0u && tid <= vm->num_type_tags) {
            o->graph_mod_idx = vm->type_tags[tid - 1u].graph_mod_idx;
            o->type_id = vm->type_tags[tid - 1u].type_id;
            o->custom_type = vm->type_tags[tid - 1u].custom_type;
        }
    }
    o->max_attrs = NANO_OBJ_INLINE_ATTRS;
    o->attrs = o->inline_ptrs;
    for (i = 0u; i < NANO_OBJ_INLINE_ATTRS; i++) {
        o->inline_ptrs[i] = &o->inline_vals[i];
    }

    keep_flags = v->status & (NANO_PRIV_HAS_REF | NANO_PRIV_TYPED |
                              RXFLAG_VM_OBJECT_UNINITIALIZED | RXFLAG_PUBLIC_WRITABLE_MASK);
    keep_tag = (v->status & NANO_PRIV_TYPED) ? v->meta_i16 : 0;
    nano_val_reset_whole(vm, v);
    v->status = keep_flags;
    v->kind = NANO_KIND_OBJ;
    v->meta_i16 = keep_tag;
    v->u.obj = o;
    return o;
}

static int nano_obj_reserve_attrs(rxnano_vm *vm, nano_obj *o, size_t needed) {
    nano_value **new_dir;
    if (needed <= (size_t)o->max_attrs) return RXNANO_OK;
    if (needed > UINT32_C(0x00FFFFFF)) return RXNANO_ERR_NOMEM;

    while ((size_t)o->max_attrs < needed) {
        uint32_t chunk_len;
        nano_value *chunk;
        uint32_t old_max = o->max_attrs;
        uint32_t new_max;
        uint32_t k;

        uint16_t nc = NANO_OBJ_NUM_CHUNKS(o);
        uint16_t fl = (uint16_t)(o->num_chunks & NANO_OBJ_FLAG_HAS_ATTRLINK);
        if (nc >= NANO_OBJ_MAX_CHUNKS) return RXNANO_ERR_NOMEM;
        chunk_len = old_max < 8u ? 8u : old_max;
        if ((size_t)old_max + chunk_len < needed) {
            chunk_len = (uint32_t)(needed - old_max);
        }
        chunk = (nano_value *)nano_zalloc(vm, (size_t)chunk_len * sizeof(nano_value));
        if (!chunk) return RXNANO_ERR_NOMEM;

        new_max = old_max + chunk_len;
        new_dir = (nano_value **)nano_alloc(vm, (size_t)new_max * sizeof(nano_value *));
        if (!new_dir) {
            nano_free(vm, chunk);
            return RXNANO_ERR_NOMEM;
        }
        memcpy(new_dir, o->attrs, (size_t)old_max * sizeof(nano_value *));
        for (k = 0u; k < chunk_len; k++) {
            new_dir[old_max + k] = &chunk[k];
        }
        if (o->attrs != o->inline_ptrs) nano_free(vm, o->attrs);
        o->attrs = new_dir;
        o->chunks[nc] = chunk;
        o->chunk_caps[nc] = chunk_len;
        o->num_chunks = (uint16_t)((nc + 1u) | fl);
        o->max_attrs = new_max;
    }
    return RXNANO_OK;
}

int nano_obj_set_num_attrs(rxnano_vm *vm, nano_value *v, size_t count) {
    nano_obj *o;
    size_t i;
    if (count == 0u && !nano_get_obj(v)) return RXNANO_OK;
    o = nano_ensure_obj(vm, v);
    if (!o) return RXNANO_ERR_NOMEM;
    if (count < (size_t)o->num_attrs) {
        for (i = count; i < (size_t)o->num_attrs; i++) {
            nano_val_clear(vm, o->attrs[i]);
        }
        o->num_attrs = (uint32_t)count;
        return RXNANO_OK;
    }
    if (nano_obj_reserve_attrs(vm, o, count) != RXNANO_OK) return RXNANO_ERR_NOMEM;
    o->num_attrs = (uint32_t)count;
    return RXNANO_OK;
}

int nano_obj_min_attrs(rxnano_vm *vm, nano_value *v, size_t min_count) {
    nano_obj *o = nano_get_obj(v);
    if (o && (size_t)o->num_attrs >= min_count) return RXNANO_OK;
    return nano_obj_set_num_attrs(vm, v, min_count);
}

int nano_obj_ins_attrs(rxnano_vm *vm, nano_value *v, size_t one_based_idx, size_t count) {
    nano_obj *o;
    size_t old_num;
    size_t pos;
    size_t i;
    if (count == 0u) return RXNANO_OK;
    o = nano_ensure_obj(vm, v);
    if (!o) return RXNANO_ERR_NOMEM;
    old_num = (size_t)o->num_attrs;
    if (one_based_idx < 1u || one_based_idx > old_num + 1u) return RXNANO_ERR_ARGS;
    if (nano_obj_reserve_attrs(vm, o, old_num + count) != RXNANO_OK) return RXNANO_ERR_NOMEM;

    pos = one_based_idx - 1u;
    /* Rotate spare pointers from [old_num .. old_num+count) into [pos .. pos+count) */
    for (i = 0u; i < count; i++) {
        nano_value *spare = o->attrs[old_num + i];
        size_t j;
        nano_val_clear(vm, spare);
        for (j = old_num + i; j > pos + i; j--) {
            o->attrs[j] = o->attrs[j - 1u];
        }
        o->attrs[pos + i] = spare;
    }
    o->num_attrs = (uint32_t)(old_num + count);
    return RXNANO_OK;
}

int nano_obj_del_attrs(rxnano_vm *vm, nano_value *v, size_t one_based_idx, size_t count) {
    nano_obj *o = nano_get_obj(v);
    size_t old_num = o ? (size_t)o->num_attrs : 0u;
    size_t pos;
    size_t i;
    if (count == 0u) {
        if (one_based_idx < 1u || one_based_idx > old_num + 1u) return RXNANO_ERR_ARGS;
        return RXNANO_OK;
    }
    if (!o || one_based_idx < 1u || one_based_idx > old_num ||
        count > old_num - (one_based_idx - 1u)) {
        return RXNANO_ERR_ARGS;
    }
    pos = one_based_idx - 1u;
    for (i = 0u; i < count; i++) {
        nano_value *dead = o->attrs[pos];
        size_t j;
        nano_val_clear(vm, dead);
        for (j = pos; j + 1u < old_num; j++) {
            o->attrs[j] = o->attrs[j + 1u];
        }
        o->attrs[old_num - 1u] = dead;
    }
    o->num_attrs = (uint32_t)(old_num - count);
    return RXNANO_OK;
}

/* --- Deep Value Copy & Move --- */
static int nano_container_owns_src(const nano_value *dst, const nano_value *src) {
    uint32_t i;
    if (!dst || !src || dst == src) return 0;
    if (dst->kind == NANO_KIND_OBJ && dst->u.obj) {
        const nano_obj *o = dst->u.obj;
        if (o->num_attrs == 0u || !o->attrs) return 0;
        for (i = 0u; i < o->num_attrs; i++) {
            if (o->attrs[i] == src) return 1;
            if (o->attrs[i] &&
                (o->attrs[i]->kind == NANO_KIND_OBJ || o->attrs[i]->kind == NANO_KIND_STEM) &&
                nano_container_owns_src(o->attrs[i], src)) {
                return 1;
            }
        }
        return 0;
    }
    if (dst->kind == NANO_KIND_STEM && dst->u.stem) {
        const nano_stem *s = dst->u.stem;
        if (src == &s->def_val || nano_container_owns_src(&s->def_val, src)) return 1;
        for (i = 0u; i < s->count; i++) {
            if (src == &s->entries[i].val || nano_container_owns_src(&s->entries[i].val, src))
                return 1;
        }
    }
    return 0;
}

static int nano_val_copy_into_clean(rxnano_vm *vm, nano_value *dst, const nano_value *src,
                                    uint32_t dst_ref_flag);

int nano_val_copy(rxnano_vm *vm, nano_value *dst, const nano_value *src) {
    uint32_t dst_ref_flag;
    nano_value retired;
    int had_retired = 0;
    int rc;
    if (dst == src) return RXNANO_OK;
    dst_ref_flag = dst->status & NANO_PRIV_HAS_REF;
    if ((dst->kind == NANO_KIND_OBJ || dst->kind == NANO_KIND_STEM) &&
        nano_container_owns_src(dst, src)) {
        retired = *dst;
        retired.status &= ~NANO_PRIV_HAS_REF;
        memset(dst, 0, sizeof(*dst));
        dst->status = dst_ref_flag;
        had_retired = 1;
    } else if (!src || dst->kind != NANO_KIND_OBJ || src->kind != NANO_KIND_OBJ) {
        nano_val_reset_whole(vm, dst);
    }
    rc = nano_val_copy_into_clean(vm, dst, src, dst_ref_flag);
    if (had_retired) {
        nano_val_reset_whole(vm, &retired);
    }
    return rc;
}

static int nano_val_copy_into_clean(rxnano_vm *vm, nano_value *dst, const nano_value *src,
                                    uint32_t dst_ref_flag) {

    if (!src || src->kind == NANO_KIND_NONE) {
        dst->status = dst_ref_flag | (src ? (src->status & ~NANO_PRIV_HAS_REF) : 0u);
        dst->meta_i16 = src ? src->meta_i16 : 0;
        if (dst->status & RXFLAG_HEAP_HANDLE) vm->heap_handles_used = 1u;
        return RXNANO_OK;
    }

    switch (src->kind) {
        case NANO_KIND_INT64:
        case NANO_KIND_FLOAT64:
        case NANO_KIND_DEC_INLINE:
        case NANO_KIND_CSTR:
            *dst = *src;
            dst->status = (src->status & ~NANO_PRIV_HAS_REF) | dst_ref_flag;
            if (dst->status & RXFLAG_HEAP_HANDLE) vm->heap_handles_used = 1u;
            return RXNANO_OK;

        case NANO_KIND_STR:
            if (nano_set_str(vm, dst, src->u.str->data, src->u.str->byte_len) != RXNANO_OK)
                return RXNANO_ERR_NOMEM;
            {
                const nano_utf8_cursor *scur = nano_str_utf8_tail_const(src->u.str);
                nano_utf8_cursor *dcur = nano_str_utf8_tail(dst->u.str);
                if (scur && dcur) *dcur = *scur;
            }
            dst->meta_i16 = src->meta_i16;
            dst->status = (src->status & ~NANO_PRIV_HAS_REF) | dst_ref_flag;
            if (dst->status & RXFLAG_HEAP_HANDLE) vm->heap_handles_used = 1u;
            return RXNANO_OK;

        case NANO_KIND_BIN: {
            const nano_bin *sb = src->u.bin;
            if (sb->ops && sb->ops->copy) {
                nano_val_reset_whole(vm, dst);
                nano_rxpa_payload_copy(vm, sb->ops, dst, src);
                if (dst->kind != NANO_KIND_BIN)
                    return RXNANO_ERR_NOMEM;
            } else {
                if (nano_set_bin(vm, dst, sb->data, sb->byte_len) != RXNANO_OK)
                    return RXNANO_ERR_NOMEM;
                dst->u.bin->ops = sb->ops;
                dst->u.bin->payload_flags = sb->payload_flags;
                dst->u.bin->cursor = sb->cursor;
            }
            dst->meta_i16 = src->meta_i16;
            dst->status = (src->status & ~NANO_PRIV_HAS_REF) | dst_ref_flag;
            if (dst->status & RXFLAG_HEAP_HANDLE) vm->heap_handles_used = 1u;
            return RXNANO_OK;
        }

        case NANO_KIND_DEC_HEAP: {
            const nano_dec *sd = src->u.dec;
            size_t dbytes = offsetof(nano_dec, limbs) + (size_t)sd->num_limbs * sizeof(uint16_t);
            nano_dec *nd = (nano_dec *)nano_alloc(vm, dbytes);
            if (!nd) return RXNANO_ERR_NOMEM;
            memcpy(nd, sd, dbytes);
            dst->kind = NANO_KIND_DEC_HEAP;
            dst->meta_i16 = src->meta_i16;
            dst->u.dec = nd;
            dst->status = (src->status & ~NANO_PRIV_HAS_REF) | dst_ref_flag;
            if (dst->status & RXFLAG_HEAP_HANDLE) vm->heap_handles_used = 1u;
            return RXNANO_OK;
        }

        case NANO_KIND_REF:
            dst->kind = NANO_KIND_REF;
            dst->meta_i16 = src->meta_i16;
            dst->u.ref = src->u.ref;
            if (dst->u.ref) dst->u.ref->refcount++;
            dst->status = (src->status & ~NANO_PRIV_HAS_REF) | dst_ref_flag;
            return RXNANO_OK;

        case NANO_KIND_OBJ: {
            const nano_obj *so = src->u.obj;
            nano_obj *no = nano_ensure_obj(vm, dst);
            uint32_t child_handle = 0u;
            uint32_t i;
            if (!no) return RXNANO_ERR_NOMEM;
            no->graph_mod_idx = so->graph_mod_idx;
            no->type_id = so->type_id;
            no->custom_type = so->custom_type;
            if (nano_obj_set_num_attrs(vm, dst, so->num_attrs) != RXNANO_OK)
                return RXNANO_ERR_NOMEM;
            for (i = 0u; i < so->num_attrs; i++) {
                if (nano_val_copy(vm, no->attrs[i], so->attrs[i]) != RXNANO_OK)
                    return RXNANO_ERR_NOMEM;
                child_handle |= (no->attrs[i]->status & RXFLAG_HEAP_HANDLE);
            }
            dst->meta_i16 = src->meta_i16;
            dst->status = (src->status & ~NANO_PRIV_HAS_REF) | dst_ref_flag | child_handle;
            if (dst->status & RXFLAG_HEAP_HANDLE) vm->heap_handles_used = 1u;
            return RXNANO_OK;
        }

        case NANO_KIND_STEM: {
            const nano_stem *ss = src->u.stem;
            uint32_t child_handle = 0u;
            uint32_t i;
            if (nano_stem_init(vm, dst) != RXNANO_OK) return RXNANO_ERR_NOMEM;
            dst->u.stem->gen = ss->gen;
            if (nano_val_copy(vm, &dst->u.stem->def_val, &ss->def_val) != RXNANO_OK)
                return RXNANO_ERR_NOMEM;
            child_handle |= (dst->u.stem->def_val.status & RXFLAG_HEAP_HANDLE);
            for (i = 0u; i < ss->count; i++) {
                if (ss->entries[i].gen == ss->gen && ss->entries[i].key) {
                    if (nano_stem_set(vm, dst,
                                      ss->entries[i].key->data,
                                      ss->entries[i].key->byte_len,
                                      NULL, 0u, 0, &ss->entries[i].val) != RXNANO_OK)
                        return RXNANO_ERR_NOMEM;
                    child_handle |= (ss->entries[i].val.status & RXFLAG_HEAP_HANDLE);
                }
            }
            dst->meta_i16 = src->meta_i16;
            dst->status = (src->status & ~NANO_PRIV_HAS_REF) | dst_ref_flag | child_handle;
            if (dst->status & RXFLAG_HEAP_HANDLE) vm->heap_handles_used = 1u;
            return RXNANO_OK;
        }
    }
    return RXNANO_OK;
}

void nano_val_move(rxnano_vm *vm, nano_value *dst, nano_value *src) {
    uint32_t dst_ref;
    uint32_t src_ref;
    if (dst == src) return;
    dst_ref = dst->status & NANO_PRIV_HAS_REF;
    src_ref = src->status & NANO_PRIV_HAS_REF;
    nano_val_reset_whole(vm, dst);
    *dst = *src;
    dst->status = (src->status & ~NANO_PRIV_HAS_REF) | dst_ref;
    memset(src, 0, sizeof(*src));
    src->status = src_ref;
}

/* --- Two-Tier Aliasing: First-Class Escaping Reference Cells --- */
nano_ref_cell *nano_get_ref(const nano_value *v) {
    if (!v) return NULL;
    return (v->kind == NANO_KIND_REF) ? v->u.ref : NULL;
}

static void nano_classify_ref_target(rxnano_vm *vm, nano_frame *frame,
                                     nano_value *target, uint16_t reg_idx,
                                     uint8_t *out_kind, void **out_owner) {
    nano_frame *f;
    uint16_t m;

    /* Check if target is one of any live frame's owned slots */
    for (f = frame; f != NULL; f = f->parent) {
        if (target >= f->owned && target < f->owned + f->owned_count) {
            size_t slot = (size_t)(target - f->owned);
            *out_owner = (void *)f;
            *out_kind = (slot < (size_t)f->num_locals) ? NANO_REF_LOCAL : NANO_REF_ARG;
            return;
        }
    }
    /* Check module globals */
    for (m = 0u; m < vm->num_modules; m++) {
        rxnano_module *mod = vm->modules[m];
        if (mod->globals && target >= mod->globals &&
            target < mod->globals + mod->num_globals) {
            *out_owner = (void *)mod;
            *out_kind = NANO_REF_GLOBAL;
            return;
        }
    }
    (void)reg_idx;
    *out_owner = NULL;
    *out_kind = NANO_REF_ATTR;
}

int nano_ref_make(rxnano_vm *vm, nano_frame *frame, nano_value *dst,
                  nano_value *target_storage, uint16_t reg_idx) {
    nano_ref_cell *rc = NULL;
    uint32_t keep_ref;

    /* Reuse existing identity cell if one is already active for target_storage */
    if (target_storage->status & NANO_PRIV_HAS_REF) {
        nano_ref_cell *it;
        for (it = vm->active_refs; it != NULL; it = it->next_active) {
            if (it->valid && it->target == target_storage) {
                rc = it;
                rc->refcount++;
                break;
            }
        }
    }

    if (!rc) {
        rc = (nano_ref_cell *)nano_zalloc(vm, sizeof(nano_ref_cell));
        if (!rc) return RXNANO_ERR_NOMEM;
        rc->target = target_storage;
        rc->refcount = 1u;
        rc->valid = 1u;
        nano_classify_ref_target(vm, frame, target_storage, reg_idx,
                                 &rc->owner_kind, &rc->owner);
        rc->next_active = vm->active_refs;
        vm->active_refs = rc;
        target_storage->status |= NANO_PRIV_HAS_REF;
    }

    keep_ref = dst->status & NANO_PRIV_HAS_REF;
    nano_val_reset_whole(vm, dst);
    dst->status = keep_ref;
    dst->kind = NANO_KIND_REF;
    dst->u.ref = rc;
    return RXNANO_OK;
}

void nano_ref_expire_storage(rxnano_vm *vm, nano_value *storage) {
    nano_ref_cell *it;
    if (!vm || !storage) return;
    for (it = vm->active_refs; it != NULL; it = it->next_active) {
        if (it->target == storage) {
            it->valid = 0u;
            it->target = NULL;
        }
    }
    storage->status &= ~NANO_PRIV_HAS_REF;
}

void nano_ref_expire_owner(rxnano_vm *vm, void *owner, uint8_t owner_kind) {
    nano_ref_cell *it;
    if (!vm || !owner) return;
    for (it = vm->active_refs; it != NULL; it = it->next_active) {
        if (it->valid && it->owner == owner && it->owner_kind == owner_kind) {
            if (it->target) it->target->status &= ~NANO_PRIV_HAS_REF;
            it->valid = 0u;
            it->target = NULL;
        }
    }
}

/* --- Stateless UTF-8 Helpers (returns 1 if valid UTF-8, 0 if invalid) --- */
int nano_utf8_validate(const char *s, size_t byte_len, size_t *out_chars) {
    size_t i = 0u;
    size_t chars = 0u;
    const unsigned char *u = (const unsigned char *)s;

    while (i < byte_len) {
        unsigned char c = u[i];
        if (c < 0x80u) {
            i++;
        } else if ((c & 0xE0u) == 0xC0u) {
            uint32_t cp;
            if (i + 1u >= byte_len || (u[i + 1u] & 0xC0u) != 0x80u) return 0;
            cp = (((uint32_t)(c & 0x1Fu)) << 6u) | (uint32_t)(u[i + 1u] & 0x3Fu);
            if (cp < 0x80u) return 0;
            i += 2u;
        } else if ((c & 0xF0u) == 0xE0u) {
            uint32_t cp;
            if (i + 2u >= byte_len ||
                (u[i + 1u] & 0xC0u) != 0x80u ||
                (u[i + 2u] & 0xC0u) != 0x80u) return 0;
            cp = (((uint32_t)(c & 0x0Fu)) << 12u) |
                 (((uint32_t)(u[i + 1u] & 0x3Fu)) << 6u) |
                 (uint32_t)(u[i + 2u] & 0x3Fu);
            if (cp < 0x800u || (cp >= 0xD800u && cp <= 0xDFFFu)) return 0;
            i += 3u;
        } else if ((c & 0xF8u) == 0xF0u) {
            uint32_t cp;
            if (i + 3u >= byte_len ||
                (u[i + 1u] & 0xC0u) != 0x80u ||
                (u[i + 2u] & 0xC0u) != 0x80u ||
                (u[i + 3u] & 0xC0u) != 0x80u) return 0;
            cp = (((uint32_t)(c & 0x07u)) << 18u) |
                 (((uint32_t)(u[i + 1u] & 0x3Fu)) << 12u) |
                 (((uint32_t)(u[i + 2u] & 0x3Fu)) << 6u) |
                 (uint32_t)(u[i + 3u] & 0x3Fu);
            if (cp < 0x10000u || cp > 0x10FFFFu) return 0;
            i += 4u;
        } else {
            return 0;
        }
        chars++;
    }
    if (out_chars) *out_chars = chars;
    return 1;
}

size_t nano_utf8_char_count(const nano_value *v) {
    const char *p;
    size_t len;
    int is_ascii;
    size_t chars = 0u;
    nano_get_str_view(v, &p, &len, &is_ascii);
    if (is_ascii) return len;
    if (v && v->kind == NANO_KIND_STR && v->u.str) {
        const nano_utf8_cursor *tc = nano_str_utf8_tail_const(v->u.str);
        if (tc && tc->char_len != NANO_UTF8_UNCACHED) return (size_t)tc->char_len;
    }
    if (nano_utf8_validate(p, len, &chars)) return chars;
    return len;
}

size_t nano_utf8_char_to_byte(const char *s, size_t byte_len, int is_ascii, size_t char_idx) {
    size_t b = 0u;
    size_t c = 0u;
    const unsigned char *u = (const unsigned char *)s;
    if (is_ascii) return char_idx < byte_len ? char_idx : byte_len;
    while (b < byte_len && c < char_idx) {
        unsigned char ch = u[b];
        if (ch < 0x80u) b += 1u;
        else if ((ch & 0xE0u) == 0xC0u) b += 2u;
        else if ((ch & 0xF0u) == 0xE0u) b += 3u;
        else b += 4u;
        if (b > byte_len) b = byte_len;
        c++;
    }
    return b;
}

/* Locate or populate a cursor slot for non-ASCII v:
 *   - Heap NANO_KIND_STR: uses its own aligned tail cursor.
 *   - Read-only XIP / PROT_READ NANO_KIND_CSTR: uses vm->utf8_mru[4] ring. */
static nano_utf8_cursor *nano_utf8_get_cursor(rxnano_vm *vm, const nano_value *v,
                                              const char *s, size_t byte_len,
                                              nano_utf8_cursor *mru_proxy,
                                              nano_utf8_mru_slot **out_mru_slot) {
    uint32_t i;
    *out_mru_slot = NULL;
    if (!v) return NULL;
    if (v->kind == NANO_KIND_STR && v->u.str) {
        return nano_str_utf8_tail(v->u.str);
    }
    if (!vm || byte_len > UINT32_C(0x7FFFFFF0)) return NULL;
    for (i = 0u; i < NANO_UTF8_MRU_SLOTS; i++) {
        nano_utf8_mru_slot *ms = &vm->utf8_mru[i];
        if (ms->ptr == s && ms->byte_len == (uint32_t)byte_len) {
            mru_proxy->char_len = ms->char_len;
            mru_proxy->cur_char = ms->cur_char;
            mru_proxy->cur_byte = ms->cur_byte;
            *out_mru_slot = ms;
            return mru_proxy;
        }
    }
    {
        uint8_t slot = (uint8_t)(vm->utf8_mru_hand & (NANO_UTF8_MRU_SLOTS - 1u));
        nano_utf8_mru_slot *ms = &vm->utf8_mru[slot];
        vm->utf8_mru_hand = (uint8_t)((slot + 1u) & (NANO_UTF8_MRU_SLOTS - 1u));
        ms->ptr = s;
        ms->byte_len = (uint32_t)byte_len;
        ms->char_len = NANO_UTF8_UNCACHED;
        ms->cur_char = 0u;
        ms->cur_byte = 0u;
        mru_proxy->char_len = NANO_UTF8_UNCACHED;
        mru_proxy->cur_char = 0u;
        mru_proxy->cur_byte = 0u;
        *out_mru_slot = ms;
        return mru_proxy;
    }
}

static void nano_utf8_commit_mru(const nano_utf8_cursor *proxy, nano_utf8_mru_slot *ms) {
    if (ms && proxy) {
        ms->char_len = proxy->char_len;
        ms->cur_char = proxy->cur_char;
        ms->cur_byte = proxy->cur_byte;
    }
}

int nano_utf8_val_chars(rxnano_vm *vm, const nano_value *v, size_t *out_chars) {
    const char *s;
    size_t byte_len;
    int is_ascii;
    nano_utf8_cursor proxy;
    nano_utf8_mru_slot *ms = NULL;
    nano_utf8_cursor *cur;
    size_t chars = 0u;

    nano_get_str_view(v, &s, &byte_len, &is_ascii);
    if (is_ascii) {
        if (out_chars) *out_chars = byte_len;
        return 1;
    }
    cur = nano_utf8_get_cursor(vm, v, s, byte_len, &proxy, &ms);
    if (cur && cur->char_len != NANO_UTF8_UNCACHED) {
        if (out_chars) *out_chars = (size_t)cur->char_len;
        return 1;
    }
    if (!nano_utf8_validate(s, byte_len, &chars)) {
        if (ms) { ms->ptr = NULL; ms->byte_len = 0u; }
        return 0;
    }
    if (cur) {
        cur->char_len = (uint32_t)chars;
        cur->cur_char = 0u;
        cur->cur_byte = 0u;
        nano_utf8_commit_mru(cur, ms);
    }
    if (out_chars) *out_chars = chars;
    return 1;
}

size_t nano_utf8_val_char_to_byte(rxnano_vm *vm, const nano_value *v, size_t char_idx) {
    const char *s;
    size_t byte_len, char_len, c, b, dist_start, dist_cur, dist_end;
    int is_ascii;
    nano_utf8_cursor proxy;
    nano_utf8_mru_slot *ms = NULL;
    nano_utf8_cursor *cur;
    const unsigned char *u;

    nano_get_str_view(v, &s, &byte_len, &is_ascii);
    if (is_ascii) return char_idx < byte_len ? char_idx : byte_len;
    if (char_idx == 0u || byte_len == 0u) return 0u;

    cur = nano_utf8_get_cursor(vm, v, s, byte_len, &proxy, &ms);
    if (!cur) return nano_utf8_char_to_byte(s, byte_len, 0, char_idx);

    if (cur->char_len == NANO_UTF8_UNCACHED) {
        size_t cnt = 0u;
        if (!nano_utf8_validate(s, byte_len, &cnt)) {
            if (ms) { ms->ptr = NULL; ms->byte_len = 0u; }
            return nano_utf8_char_to_byte(s, byte_len, 0, char_idx);
        }
        cur->char_len = (uint32_t)cnt;
        cur->cur_char = 0u;
        cur->cur_byte = 0u;
    }
    char_len = (size_t)cur->char_len;
    if (char_idx >= char_len) return byte_len;
    if (char_idx == (size_t)cur->cur_char) return (size_t)cur->cur_byte;

    /* Pick nearest of 3 known anchors: (0, 0), (cur_char, cur_byte), (char_len, byte_len) */
    dist_start = char_idx;
    dist_end   = char_len - char_idx;
    dist_cur   = (char_idx > (size_t)cur->cur_char)
                 ? (char_idx - (size_t)cur->cur_char)
                 : ((size_t)cur->cur_char - char_idx);

    u = (const unsigned char *)s;
    if (dist_cur <= dist_start && dist_cur <= dist_end) {
        c = (size_t)cur->cur_char;
        b = (size_t)cur->cur_byte;
    } else if (dist_start <= dist_end) {
        c = 0u;
        b = 0u;
    } else {
        c = char_len;
        b = byte_len;
    }

    if (c < char_idx) {
        while (c < char_idx && b < byte_len) {
            unsigned char ch = u[b];
            if (ch < 0x80u) b += 1u;
            else if ((ch & 0xE0u) == 0xC0u) b += 2u;
            else if ((ch & 0xF0u) == 0xE0u) b += 3u;
            else b += 4u;
            if (b > byte_len) b = byte_len;
            c++;
        }
    } else {
        while (c > char_idx && b > 0u) {
            do { b--; } while (b > 0u && (u[b] & 0xC0u) == 0x80u);
            c--;
        }
    }

    cur->cur_char = (uint32_t)c;
    cur->cur_byte = (uint32_t)b;
    nano_utf8_commit_mru(cur, ms);
    return b;
}

size_t nano_utf8_val_byte_to_char(rxnano_vm *vm, const nano_value *v, size_t byte_off) {
    const char *s;
    size_t byte_len, char_len, c, b, dist_start, dist_cur, dist_end;
    int is_ascii;
    nano_utf8_cursor proxy;
    nano_utf8_mru_slot *ms = NULL;
    nano_utf8_cursor *cur;
    const unsigned char *u;

    nano_get_str_view(v, &s, &byte_len, &is_ascii);
    if (is_ascii) return byte_off < byte_len ? byte_off : byte_len;
    if (byte_off == 0u || byte_len == 0u) return 0u;
    if (byte_off >= byte_len) {
        size_t cnt = 0u;
        (void)nano_utf8_val_chars(vm, v, &cnt);
        return cnt;
    }

    cur = nano_utf8_get_cursor(vm, v, s, byte_len, &proxy, &ms);
    if (!cur) {
        size_t cnt = 0u;
        (void)nano_utf8_validate(s, byte_off, &cnt);
        return cnt;
    }
    if (cur->char_len == NANO_UTF8_UNCACHED) {
        size_t cnt = 0u;
        if (!nano_utf8_validate(s, byte_len, &cnt)) {
            if (ms) { ms->ptr = NULL; ms->byte_len = 0u; }
            return byte_off;
        }
        cur->char_len = (uint32_t)cnt;
        cur->cur_char = 0u;
        cur->cur_byte = 0u;
    }
    if (byte_off == (size_t)cur->cur_byte) return (size_t)cur->cur_char;

    char_len   = (size_t)cur->char_len;
    dist_start = byte_off;
    dist_end   = byte_len - byte_off;
    dist_cur   = (byte_off > (size_t)cur->cur_byte)
                 ? (byte_off - (size_t)cur->cur_byte)
                 : ((size_t)cur->cur_byte - byte_off);

    u = (const unsigned char *)s;
    if (dist_cur <= dist_start && dist_cur <= dist_end) {
        c = (size_t)cur->cur_char;
        b = (size_t)cur->cur_byte;
    } else if (dist_start <= dist_end) {
        c = 0u;
        b = 0u;
    } else {
        c = char_len;
        b = byte_len;
    }

    if (b < byte_off) {
        while (b < byte_off && b < byte_len) {
            unsigned char ch = u[b];
            if (ch < 0x80u) b += 1u;
            else if ((ch & 0xE0u) == 0xC0u) b += 2u;
            else if ((ch & 0xF0u) == 0xE0u) b += 3u;
            else b += 4u;
            c++;
        }
    } else {
        while (b > byte_off && b > 0u) {
            do { b--; } while (b > 0u && (u[b] & 0xC0u) == 0x80u);
            c--;
        }
    }

    cur->cur_char = (uint32_t)c;
    cur->cur_byte = (uint32_t)b;
    nano_utf8_commit_mru(cur, ms);
    return c;
}

uint32_t nano_utf8_decode_at(const char *s, size_t byte_len, size_t *io_byte_pos) {
    size_t i = *io_byte_pos;
    const unsigned char *u = (const unsigned char *)s;
    unsigned char c;
    if (i >= byte_len) return 0u;
    c = u[i];
    if (c < 0x80u) {
        *io_byte_pos = i + 1u;
        return (uint32_t)c;
    }
    if ((c & 0xE0u) == 0xC0u && i + 1u < byte_len) {
        *io_byte_pos = i + 2u;
        return (((uint32_t)(c & 0x1Fu)) << 6u) | (uint32_t)(u[i + 1u] & 0x3Fu);
    }
    if ((c & 0xF0u) == 0xE0u && i + 2u < byte_len) {
        *io_byte_pos = i + 3u;
        return (((uint32_t)(c & 0x0Fu)) << 12u) |
               (((uint32_t)(u[i + 1u] & 0x3Fu)) << 6u) |
               (uint32_t)(u[i + 2u] & 0x3Fu);
    }
    if ((c & 0xF8u) == 0xF0u && i + 3u < byte_len) {
        *io_byte_pos = i + 4u;
        return (((uint32_t)(c & 0x07u)) << 18u) |
               (((uint32_t)(u[i + 1u] & 0x3Fu)) << 12u) |
               (((uint32_t)(u[i + 2u] & 0x3Fu)) << 6u) |
               (uint32_t)(u[i + 3u] & 0x3Fu);
    }
    *io_byte_pos = i + 1u;
    return (uint32_t)c;
}

size_t nano_utf8_encode_cp(uint32_t cp, char out[4]) {
    if (cp < 0x80u) {
        out[0] = (char)cp;
        return 1u;
    }
    if (cp < 0x800u) {
        out[0] = (char)(0xC0u | (cp >> 6u));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2u;
    }
    if (cp < 0x10000u) {
        out[0] = (char)(0xE0u | (cp >> 12u));
        out[1] = (char)(0x80u | ((cp >> 6u) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3u;
    }
    out[0] = (char)(0xF0u | (cp >> 18u));
    out[1] = (char)(0x80u | ((cp >> 12u) & 0x3Fu));
    out[2] = (char)(0x80u | ((cp >> 6u) & 0x3Fu));
    out[3] = (char)(0x80u | (cp & 0x3Fu));
    return 4u;
}

/* --- Native Stem Implementation (STEMINIT..STEMVALUEAT) --- */
static uint32_t nano_stem_hash(const char *k1, size_t l1, const char *k2, size_t l2, int seg) {
    uint32_t h = UINT32_C(2166136261);
    size_t i;
    for (i = 0u; i < l1; i++) { h ^= (unsigned char)k1[i]; h *= UINT32_C(16777619); }
    if (seg) {
        h ^= (unsigned char)'.'; h *= UINT32_C(16777619);
        for (i = 0u; i < l2; i++) { h ^= (unsigned char)k2[i]; h *= UINT32_C(16777619); }
    }
    return h;
}

static int nano_stem_key_eq(const nano_str *ks, const char *k1, size_t l1,
                            const char *k2, size_t l2, int seg) {
    size_t tot = l1 + (seg ? (1u + l2) : 0u);
    if (!ks || (size_t)ks->byte_len != tot) return 0;
    if (l1 && memcmp(ks->data, k1, l1) != 0) return 0;
    if (!seg) return 1;
    if (ks->data[l1] != '.') return 0;
    return !l2 || memcmp(ks->data + l1 + 1u, k2, l2) == 0;
}

int nano_stem_init(rxnano_vm *vm, nano_value *v) {
    nano_stem *st;
    uint32_t keep_ref = v->status & NANO_PRIV_HAS_REF;
    if (v->kind == NANO_KIND_STEM && v->u.stem) {
        nano_free_stem(vm, v->u.stem);
        v->kind = NANO_KIND_NONE;
    } else {
        nano_val_reset_whole(vm, v);
    }
    st = (nano_stem *)nano_zalloc(vm, sizeof(nano_stem));
    if (!st) return RXNANO_ERR_NOMEM;
    st->gen = 1u;
    v->status = keep_ref;
    v->kind = NANO_KIND_STEM;
    v->u.stem = st;
    return RXNANO_OK;
}

int nano_stem_reset(rxnano_vm *vm, nano_value *stem_v, const nano_value *def_v) {
    if (stem_v->kind != NANO_KIND_STEM || !stem_v->u.stem) {
        if (nano_stem_init(vm, stem_v) != RXNANO_OK) return RXNANO_ERR_NOMEM;
    }
    stem_v->u.stem->gen++;
    return nano_val_copy(vm, &stem_v->u.stem->def_val, def_v);
}

int nano_stem_get(rxnano_vm *vm, nano_value *dst, const nano_value *stem_v,
                  const char *k1, size_t l1, const char *k2, size_t l2, int seg) {
    const nano_stem *st;
    uint32_t h, idx;
    if (!stem_v || stem_v->kind != NANO_KIND_STEM || !stem_v->u.stem) {
        nano_val_reset_whole(vm, dst);
        return RXNANO_OK;
    }
    st = stem_v->u.stem;
    h = nano_stem_hash(k1, l1, k2, l2, seg);
    idx = st->buckets[h & (NANO_STEM_BUCKETS - 1u)];
    while (idx != 0u) {
        const nano_stem_entry *e = &st->entries[idx - 1u];
        if (e->hash == h && nano_stem_key_eq(e->key, k1, l1, k2, l2, seg)) {
            if (e->gen == st->gen) return nano_val_copy(vm, dst, &e->val);
            break;
        }
        idx = e->next;
    }
    return nano_val_copy(vm, dst, &st->def_val);
}

int nano_stem_set(rxnano_vm *vm, nano_value *stem_v,
                  const char *k1, size_t l1, const char *k2, size_t l2, int seg,
                  const nano_value *src) {
    nano_stem *st;
    uint32_t h, b, idx;
    size_t tot;
    nano_str *ks;

    if (stem_v->kind != NANO_KIND_STEM || !stem_v->u.stem) {
        if (nano_stem_init(vm, stem_v) != RXNANO_OK) return RXNANO_ERR_NOMEM;
    }
    st = stem_v->u.stem;
    h = nano_stem_hash(k1, l1, k2, l2, seg);
    b = h & (NANO_STEM_BUCKETS - 1u);
    idx = st->buckets[b];
    while (idx != 0u) {
        nano_stem_entry *e = &st->entries[idx - 1u];
        if (e->hash == h && nano_stem_key_eq(e->key, k1, l1, k2, l2, seg)) {
            e->gen = st->gen;
            return nano_val_copy(vm, &e->val, src);
        }
        idx = e->next;
    }

    if (st->count == st->cap) {
        uint32_t ncap = st->cap ? st->cap * 2u : 8u;
        nano_stem_entry *ne = (nano_stem_entry *)nano_realloc(
            vm, st->entries,
            (size_t)st->cap * sizeof(nano_stem_entry),
            (size_t)ncap * sizeof(nano_stem_entry));
        if (!ne) return RXNANO_ERR_NOMEM;
        memset(ne + st->cap, 0, (size_t)(ncap - st->cap) * sizeof(nano_stem_entry));
        st->entries = ne;
        st->cap = ncap;
    }
    tot = l1 + (seg ? (1u + l2) : 0u);
    ks = (nano_str *)nano_alloc(vm, offsetof(nano_str, data) + tot + 1u);
    if (!ks) return RXNANO_ERR_NOMEM;
    ks->byte_len = (uint32_t)tot;
    ks->cap = (uint32_t)tot;
    if (l1) memcpy(ks->data, k1, l1);
    if (seg) {
        ks->data[l1] = '.';
        if (l2) memcpy(ks->data + l1 + 1u, k2, l2);
    }
    ks->data[tot] = '\0';

    idx = st->count + 1u;
    st->entries[st->count].hash = h;
    st->entries[st->count].next = st->buckets[b];
    st->entries[st->count].gen = st->gen;
    st->entries[st->count].key = ks;
    nano_val_init(&st->entries[st->count].val);
    if (nano_val_copy(vm, &st->entries[st->count].val, src) != RXNANO_OK) {
        nano_free(vm, ks);
        return RXNANO_ERR_NOMEM;
    }
    st->buckets[b] = idx;
    st->count++;
    return RXNANO_OK;
}

int64_t nano_stem_size(const nano_value *stem_v) {
    if (!stem_v || stem_v->kind != NANO_KIND_STEM || !stem_v->u.stem) return 0;
    return (int64_t)stem_v->u.stem->count;
}

int nano_stem_key_at(rxnano_vm *vm, nano_value *dst, const nano_value *stem_v, int64_t idx1) {
    const nano_stem *st;
    if (!stem_v || stem_v->kind != NANO_KIND_STEM || !stem_v->u.stem) return RXNANO_ERR_ARGS;
    st = stem_v->u.stem;
    if (idx1 < 1 || (uint64_t)idx1 > (uint64_t)st->count) return RXNANO_ERR_ARGS;
    return nano_set_str(vm, dst,
                        st->entries[idx1 - 1].key->data,
                        st->entries[idx1 - 1].key->byte_len);
}

int nano_stem_val_at(rxnano_vm *vm, nano_value *dst, const nano_value *stem_v, int64_t idx1) {
    const nano_stem *st;
    const nano_stem_entry *e;
    if (!stem_v || stem_v->kind != NANO_KIND_STEM || !stem_v->u.stem) return RXNANO_ERR_ARGS;
    st = stem_v->u.stem;
    if (idx1 < 1 || (uint64_t)idx1 > (uint64_t)st->count) return RXNANO_ERR_ARGS;
    e = &st->entries[idx1 - 1];
    if (e->gen == st->gen) return nano_val_copy(vm, dst, &e->val);
    return nano_val_copy(vm, dst, &st->def_val);
}
