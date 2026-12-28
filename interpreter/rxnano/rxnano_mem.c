/*
 * cREXX License (MIT)
 *
 * Dual-ended fixed-buffer memory arena & LIFO call-frame stack for rxnano.
 *   - Low end (stack_base .. stack_sp): contiguous LIFO call-frame & register
 *     stack with O(1) push/pop and zero per-call heap allocations.
 *   - High end (heap_frontier .. arena_usable): 8-byte-aligned segregated
 *     small-block freelists (6 hot classes) + boundary-tag coalescing list,
 *     with optional host_ops.ext_alloc overflow slabs when permitted.
 */

#include "rxnano_internal.h"

#define NANO_BLK_ALLOC_BIT UINT32_C(0x00000001)
#define NANO_BLK_EXT_DIRECT UINT32_C(0x00000002)
#define NANO_BLK_SIZE_MASK (~UINT32_C(0x00000007))
#define NANO_BLK_MAGIC     UINT32_C(0x52584E41) /* "RXNA" */

typedef struct nano_blk_hdr {
    uint32_t size_flags;
    uint32_t magic;
} nano_blk_hdr;

/* 6 segregated small-block total sizes (8-byte hdr + 16/24/32/48/64/96 B payload) */
static const uint16_t nano_small_totals[NANO_HEAP_CLASSES] = {
    24u, 32u, 40u, 56u, 72u, 104u
};

static size_t nano_align8(size_t n) {
    return (n + 7u) & ~(size_t)7u;
}

static int nano_size_class(size_t total_bytes) {
    int i;
    for (i = 0; i < (int)NANO_HEAP_CLASSES; i++) {
        if (total_bytes <= (size_t)nano_small_totals[i]) return i;
    }
    return -1;
}

size_t rxnano_vm_struct_size(void) {
    return sizeof(rxnano_vm);
}

void nano_set_error(rxnano_vm *vm, const char *msg) {
    size_t n;
    if (!vm) return;
    if (!msg) {
        vm->last_error[0] = '\0';
        return;
    }
    n = strlen(msg);
    if (n >= sizeof(vm->last_error)) n = sizeof(vm->last_error) - 1u;
    memcpy(vm->last_error, msg, n);
    vm->last_error[n] = '\0';
}

static void *nano_carve_ext_slab(rxnano_vm *vm, size_t total_bytes) {
    nano_ext_slab *s;
    size_t slab_data_bytes;
    size_t hdr_size = nano_align8(sizeof(nano_ext_slab));
    unsigned char *raw;

    if (!vm->host.ext_alloc) return NULL;

    /* Try existing overflow slabs first */
    for (s = vm->ext_slabs; s != NULL; s = s->next) {
        if (s->frontier >= total_bytes) {
            s->frontier -= total_bytes;
            return s->base + s->frontier;
        }
    }

    /* Direct external block for large requests (>= 8 KiB) */
    if (total_bytes >= 8192u) {
        nano_blk_hdr *bh = (nano_blk_hdr *)vm->host.ext_alloc(vm->host.user_data, total_bytes);
        if (!bh) return NULL;
        bh->size_flags = (uint32_t)total_bytes | NANO_BLK_ALLOC_BIT | NANO_BLK_EXT_DIRECT;
        bh->magic = NANO_BLK_MAGIC;
        vm->heap_live_bytes += total_bytes;
        if (vm->heap_live_bytes > vm->heap_peak_bytes) vm->heap_peak_bytes = vm->heap_live_bytes;
        return (void *)((unsigned char *)bh + sizeof(nano_blk_hdr));
    }

    slab_data_bytes = 16384u;
    if (slab_data_bytes < total_bytes * 2u) slab_data_bytes = nano_align8(total_bytes * 2u);
    raw = (unsigned char *)vm->host.ext_alloc(vm->host.user_data, hdr_size + slab_data_bytes);
    if (!raw) return NULL;
    s = (nano_ext_slab *)raw;
    s->next = vm->ext_slabs;
    s->alloc_bytes = hdr_size + slab_data_bytes;
    s->base = raw + hdr_size;
    s->frontier = slab_data_bytes - total_bytes;
    vm->ext_slabs = s;
    return s->base + s->frontier;
}

void *nano_alloc(rxnano_vm *vm, size_t size) {
    size_t payload_aligned;
    size_t total;
    int cls;
    nano_blk_hdr *hdr = NULL;

    if (!vm) return NULL;
    if (size == 0u) size = 1u;
    if (size > UINT32_C(0x3FFFFFF0)) return NULL;

    payload_aligned = nano_align8(size);
    total = sizeof(nano_blk_hdr) + payload_aligned;
    cls = nano_size_class(total);

    if (cls >= 0) {
        total = (size_t)nano_small_totals[cls];
        if (vm->small_free[cls]) {
            nano_free_blk *fb = vm->small_free[cls];
            vm->small_free[cls] = fb->next;
            hdr = (nano_blk_hdr *)fb;
        }
    } else {
        /* First-fit search with optional split in large_free list (sorted by address) */
        nano_free_blk **prev_ref = &vm->large_free;
        nano_free_blk *cur = vm->large_free;
        while (cur) {
            size_t bsz = (size_t)(cur->total_bytes & NANO_BLK_SIZE_MASK);
            if (bsz >= total) {
                if (bsz - total >= 32u) {
                    /* Split trailing portion */
                    nano_free_blk *rem = (nano_free_blk *)((unsigned char *)cur + total);
                    rem->total_bytes = (uint32_t)(bsz - total);
                    rem->magic = NANO_BLK_MAGIC;
                    rem->next = cur->next;
                    *prev_ref = rem;
                } else {
                    total = bsz;
                    *prev_ref = cur->next;
                }
                hdr = (nano_blk_hdr *)cur;
                break;
            }
            prev_ref = &cur->next;
            cur = cur->next;
        }
    }

    if (!hdr) {
        if (vm->heap_frontier >= vm->stack_sp &&
            (vm->heap_frontier - vm->stack_sp) >= total) {
            vm->heap_frontier -= total;
            hdr = (nano_blk_hdr *)(vm->stack_base + vm->heap_frontier);
        } else {
            void *ext_mem = nano_carve_ext_slab(vm, total);
            if (!ext_mem) return NULL;
            /* Direct large ext_alloc returns payload directly */
            if (total >= 8192u) return ext_mem;
            hdr = (nano_blk_hdr *)ext_mem;
        }
    }

    hdr->size_flags = (uint32_t)total | NANO_BLK_ALLOC_BIT;
    hdr->magic = NANO_BLK_MAGIC;
    vm->heap_live_bytes += total;
    if (vm->heap_live_bytes > vm->heap_peak_bytes) vm->heap_peak_bytes = vm->heap_live_bytes;
    return (void *)((unsigned char *)hdr + sizeof(nano_blk_hdr));
}

void *nano_zalloc(rxnano_vm *vm, size_t size) {
    void *p = nano_alloc(vm, size);
    if (p) memset(p, 0, size);
    return p;
}

void nano_free(rxnano_vm *vm, void *ptr) {
    nano_blk_hdr *hdr;
    size_t total;
    int cls;

    if (!vm || !ptr) return;
    hdr = (nano_blk_hdr *)((unsigned char *)ptr - sizeof(nano_blk_hdr));
    if (hdr->magic != NANO_BLK_MAGIC || !(hdr->size_flags & NANO_BLK_ALLOC_BIT)) {
        return;
    }
    total = (size_t)(hdr->size_flags & NANO_BLK_SIZE_MASK);
    if (vm->heap_live_bytes >= total) vm->heap_live_bytes -= total;
    else vm->heap_live_bytes = 0u;

    if (hdr->size_flags & NANO_BLK_EXT_DIRECT) {
        hdr->size_flags = 0u;
        if (vm->host.ext_free) {
            vm->host.ext_free(vm->host.user_data, hdr, total);
        }
        return;
    }

    /* Reclaim straight back to heap_frontier if right at the frontier edge */
    if ((unsigned char *)hdr == (vm->stack_base + vm->heap_frontier)) {
        hdr->size_flags = 0u;
        vm->heap_frontier += total;
        return;
    }

    cls = nano_size_class(total);
    if (cls >= 0) {
        nano_free_blk *fb = (nano_free_blk *)hdr;
        fb->total_bytes = (uint32_t)total;
        fb->magic = NANO_BLK_MAGIC;
        fb->next = vm->small_free[cls];
        vm->small_free[cls] = fb;
    } else {
        /* Insert sorted by address and coalesce with adjacent free neighbors */
        nano_free_blk *blk = (nano_free_blk *)hdr;
        nano_free_blk **prev_ref = &vm->large_free;
        nano_free_blk *cur = vm->large_free;
        nano_free_blk *prev = NULL;

        blk->total_bytes = (uint32_t)total;
        blk->magic = NANO_BLK_MAGIC;

        while (cur && (unsigned char *)cur < (unsigned char *)blk) {
            prev = cur;
            prev_ref = &cur->next;
            cur = cur->next;
        }
        blk->next = cur;
        *prev_ref = blk;

        /* Coalesce with next */
        if (cur && ((unsigned char *)blk + blk->total_bytes) == (unsigned char *)cur) {
            blk->total_bytes += cur->total_bytes;
            blk->next = cur->next;
        }
        /* Coalesce with prev */
        if (prev && ((unsigned char *)prev + prev->total_bytes) == (unsigned char *)blk) {
            prev->total_bytes += blk->total_bytes;
            prev->next = blk->next;
        }
    }
}

void *nano_realloc(rxnano_vm *vm, void *ptr, size_t old_size, size_t new_size) {
    void *np;
    size_t copy_n;
    if (!ptr) return nano_alloc(vm, new_size);
    if (new_size == 0u) {
        nano_free(vm, ptr);
        return NULL;
    }
    {
        nano_blk_hdr *hdr = (nano_blk_hdr *)((unsigned char *)ptr - sizeof(nano_blk_hdr));
        size_t cur_cap = (size_t)(hdr->size_flags & NANO_BLK_SIZE_MASK) - sizeof(nano_blk_hdr);
        if (new_size <= cur_cap) return ptr;
    }
    np = nano_alloc(vm, new_size);
    if (!np) return NULL;
    copy_n = old_size < new_size ? old_size : new_size;
    if (copy_n) memcpy(np, ptr, copy_n);
    nano_free(vm, ptr);
    return np;
}

char *nano_strdup_len(rxnano_vm *vm, const char *s, size_t len) {
    char *out = (char *)nano_alloc(vm, len + 1u);
    if (!out) return NULL;
    if (len && s) memcpy(out, s, len);
    out[len] = '\0';
    return out;
}

nano_value *nano_frame_base_slot(nano_frame *frame, uint16_t reg_idx) {
    uint16_t L = frame->num_locals;
    uint16_t G = frame->num_globals;
    if (reg_idx < L) {
        return &frame->owned[reg_idx];
    }
    if (reg_idx < (uint16_t)(L + G)) {
        uint16_t g = (uint16_t)(reg_idx - L);
        if (frame->mod->global_ptrs && frame->mod->global_ptrs[g]) {
            return frame->mod->global_ptrs[g];
        }
        return &frame->mod->globals[g];
    }
    if (reg_idx == (uint16_t)(L + G)) {
        return &frame->owned[L]; /* a0 = argc */
    }
    {
        uint16_t arg_i = (uint16_t)(reg_idx - (L + G + 1u));
        if (arg_i < frame->argc && frame->caller_args) {
            return frame->caller_args[arg_i];
        }
        /* Unsupplied optional argument slot owned by callee */
        return &frame->owned[(uint16_t)(L + 1u + (arg_i - (arg_i < frame->argc ? 0u : frame->argc)))];
    }
}

/* Compute exact register & owned-value counts for a bytecode call frame.
 * Unsupplied optional arguments (when bytecode accesses a1..aK beyond argc)
 * get 8 spare owned slots by default so procedure prologues reading omitted
 * a1..a8 never go out of bounds even without a max-arg metadata field. */
#define NANO_SPARE_ARG_SLOTS 8u

nano_frame *nano_frame_push(rxnano_vm *vm, rxnano_module *mod, uint32_t proc_idx,
                            uint16_t argc, nano_value **caller_args,
                            nano_value *return_reg, uint32_t return_pc) {
    const rxnano_proc_desc *pd = &mod->procs[proc_idx];
    uint16_t L = pd->num_locals > 0 ? (uint16_t)pd->num_locals : 0u;
    uint16_t G = mod->num_globals;
    uint16_t arg_slots = (uint16_t)(argc + NANO_SPARE_ARG_SLOTS);
    uint16_t total_regs = (uint16_t)(L + G + 1u + arg_slots);
    uint16_t owned_count = (uint16_t)(L + 1u + NANO_SPARE_ARG_SLOTS);
    size_t hdr_bytes = nano_align8(sizeof(nano_frame));
    size_t ptrs_bytes = nano_align8((size_t)total_regs * sizeof(nano_value *));
    size_t vals_bytes = nano_align8((size_t)owned_count * sizeof(nano_value));
    size_t frame_bytes = hdr_bytes + ptrs_bytes + vals_bytes;
    unsigned char *mem = NULL;
    nano_fiber_chunk *chunk = NULL;
    size_t mark = 0u;
    nano_frame *f;
    uint16_t i;

    if (vm->active_fiber && !vm->active_fiber->is_main) {
        chunk = vm->active_fiber->top_chunk;
        if (!chunk || (chunk->cap - chunk->used) < frame_bytes) {
            size_t ccap = NANO_FIBER_CHUNK_DEFAULT_BYTES;
            nano_fiber_chunk *nc;
            if (ccap < frame_bytes + 256u) ccap = nano_align8(frame_bytes + 256u);
            nc = (nano_fiber_chunk *)nano_alloc(vm, offsetof(nano_fiber_chunk, data) + ccap);
            if (!nc) return NULL;
            nc->prev = chunk;
            nc->used = 0u;
            nc->cap = ccap;
            vm->active_fiber->top_chunk = nc;
            chunk = nc;
        }
        mark = chunk->used;
        mem = chunk->data + mark;
        chunk->used += frame_bytes;
    } else {
        if (vm->heap_frontier < vm->stack_sp ||
            (vm->heap_frontier - vm->stack_sp) < frame_bytes) {
            /* Main arena full: try spilling frame to an overflow fiber chunk if ext_alloc exists */
            if (!vm->host.ext_alloc) return NULL;
            chunk = (nano_fiber_chunk *)nano_alloc(
                vm, offsetof(nano_fiber_chunk, data) + frame_bytes);
            if (!chunk) return NULL;
            chunk->prev = NULL;
            chunk->used = frame_bytes;
            chunk->cap = frame_bytes;
            mark = 0u;
            mem = chunk->data;
        } else {
            mark = vm->stack_sp;
            mem = vm->stack_base + mark;
            vm->stack_sp += frame_bytes;
            if (vm->stack_sp > vm->stack_peak) vm->stack_peak = vm->stack_sp;
        }
    }

    f = (nano_frame *)mem;
    memset(f, 0, sizeof(*f));
    f->parent = vm->current_frame;
    f->mod = mod;
    f->proc_idx = proc_idx;
    f->return_pc = return_pc;
    f->current_pc = pd->code_hw_off;
    f->return_reg = return_reg;
    f->caller_args = caller_args;
    f->num_locals = L;
    f->num_globals = G;
    f->argc = argc;
    f->total_regs = total_regs;
    f->owned_count = owned_count;
    f->arena_mark = mark;
    f->arena_chunk = chunk;

    if (f->parent) {
        f->num_ctx = f->parent->num_ctx;
        f->is_interrupt = f->parent->is_interrupt;
    } else {
        f->num_ctx.digits = 18;
        f->num_ctx.fuzz = 0;
        f->num_ctx.form = NANO_NUM_FORM_SCI;
        f->num_ctx.casetype = NANO_NUM_CASE_LOWER;
        f->num_ctx.standard = NANO_NUM_STD_COMMON;
    }

    f->locals = (nano_value **)(mem + hdr_bytes);
    f->owned = (nano_value *)(mem + hdr_bytes + ptrs_bytes);
    memset(f->owned, 0, (size_t)owned_count * sizeof(nano_value));

    /* Set a0 = argc */
    f->owned[L].kind = NANO_KIND_INT64;
    f->owned[L].u.i64 = (int64_t)argc;

    for (i = 0u; i < total_regs; i++) {
        f->locals[i] = nano_frame_base_slot(f, i);
    }

    return f;
}

void nano_frame_pop(rxnano_vm *vm, nano_frame *frame) {
    uint16_t i;
    if (!vm || !frame) return;

    /* Expire any escaping REFMAKE descriptors owned by this frame */
    if (vm->active_refs) {
        nano_ref_expire_owner(vm, frame, NANO_REF_LOCAL);
        nano_ref_expire_owner(vm, frame, NANO_REF_ARG);
    }

    /* Release heap payloads owned by frame locals + spare arg slots */
    for (i = 0u; i < frame->owned_count; i++) {
        if (frame->owned[i].kind > NANO_KIND_CSTR ||
            (frame->owned[i].status & NANO_PRIV_HAS_REF)) {
            nano_val_clear(vm, &frame->owned[i]);
        }
    }

    /* Free any sparse signal override / push nodes */
    while (frame->sig_overrides) {
        nano_sig_node *n = frame->sig_overrides->next;
        nano_free(vm, frame->sig_overrides);
        frame->sig_overrides = n;
    }
    while (frame->sig_pushes) {
        nano_sig_push_node *p = frame->sig_pushes->next;
        nano_free(vm, frame->sig_pushes);
        frame->sig_pushes = p;
    }

    if (frame->arena_chunk) {
        nano_fiber_chunk *c = frame->arena_chunk;
        c->used = frame->arena_mark;
        if (c->used == 0u) {
            if (vm->active_fiber && !vm->active_fiber->is_main &&
                vm->active_fiber->top_chunk == c && c->prev != NULL) {
                vm->active_fiber->top_chunk = c->prev;
                nano_free(vm, c);
            } else if (!vm->active_fiber || vm->active_fiber->is_main) {
                nano_free(vm, c);
            }
        }
    } else {
        vm->stack_sp = frame->arena_mark;
    }
}

/* Detach the top running frame into a standalone heap fiber chunk for FIBERFORK REPLY */
nano_frame *nano_frame_detach_to_chunk(rxnano_vm *vm, nano_frame *frame,
                                       nano_fiber_chunk **out_chunk) {
    size_t hdr_bytes = nano_align8(sizeof(nano_frame));
    size_t ptrs_bytes = nano_align8((size_t)frame->total_regs * sizeof(nano_value *));
    size_t vals_bytes = nano_align8((size_t)frame->owned_count * sizeof(nano_value));
    size_t frame_bytes = hdr_bytes + ptrs_bytes + vals_bytes;
    size_t chunk_cap = NANO_FIBER_CHUNK_DEFAULT_BYTES;
    nano_fiber_chunk *nc;
    nano_frame *nf;
    unsigned char *old_start = (unsigned char *)frame;
    unsigned char *old_end = old_start + frame_bytes;
    unsigned char *new_start;
    uint16_t i;
    nano_ref_cell *rc;

    if (chunk_cap < frame_bytes + 512u) chunk_cap = nano_align8(frame_bytes + 512u);
    nc = (nano_fiber_chunk *)nano_alloc(vm, offsetof(nano_fiber_chunk, data) + chunk_cap);
    if (!nc) return NULL;
    nc->prev = NULL;
    nc->used = frame_bytes;
    nc->cap = chunk_cap;

    new_start = nc->data;
    memcpy(new_start, old_start, frame_bytes);
    nf = (nano_frame *)new_start;
    nf->parent = NULL;
    nf->return_reg = NULL;
    nf->caller_args = NULL; /* Detached REPLY fiber owns no live caller stack borrow */
    nf->arena_mark = 0u;
    nf->arena_chunk = nc;
    nf->locals = (nano_value **)(new_start + hdr_bytes);
    nf->owned = (nano_value *)(new_start + hdr_bytes + ptrs_bytes);

    /* Relocate any locals[i] pointing into old frame's owned[] array;
     * argument borrows pointing into the resuming parent frame are copied into
     * detached spare owned[] slots (or heap if > NANO_SPARE_ARG_SLOTS). */
    for (i = 0u; i < nf->total_regs; i++) {
        unsigned char *lp = (unsigned char *)frame->locals[i];
        if (lp >= old_start && lp < old_end) {
            nf->locals[i] = (nano_value *)(new_start + (size_t)(lp - old_start));
        } else if (i > (uint16_t)(nf->num_locals + nf->num_globals) &&
                   (uint16_t)(i - (nf->num_locals + nf->num_globals + 1u)) < nf->argc) {
            uint16_t arg_k = (uint16_t)(i - (nf->num_locals + nf->num_globals + 1u));
            nano_value *detached_slot = (arg_k < NANO_SPARE_ARG_SLOTS)
                ? &nf->owned[nf->num_locals + 1u + arg_k]
                : (nano_value *)nano_zalloc(vm, sizeof(nano_value));
            if (detached_slot) {
                (void)nano_val_copy(vm, detached_slot, frame->locals[i]);
                nf->locals[i] = detached_slot;
            }
        }
    }

    /* Relocate any active REFMAKE cells pointing to old owned[] */
    for (rc = vm->active_refs; rc != NULL; rc = rc->next_active) {
        unsigned char *tp = (unsigned char *)rc->target;
        if (rc->owner == (void *)frame) rc->owner = (void *)nf;
        if (tp >= old_start && tp < old_end) {
            rc->target = (nano_value *)(new_start + (size_t)(tp - old_start));
        }
    }

    /* Pop original frame memory off parent's arena WITHOUT clearing moved payloads */
    if (frame->arena_chunk) {
        frame->arena_chunk->used = frame->arena_mark;
    } else {
        vm->stack_sp = frame->arena_mark;
    }

    *out_chunk = nc;
    return nf;
}

int rxnano_init(rxnano_vm *vm, void *arena_buf, size_t arena_bytes,
                const rxnano_host_ops *host) {
    uintptr_t raw_addr;
    uintptr_t aligned_addr;
    size_t lead_pad;
    size_t usable;

    if (!vm || !arena_buf || arena_bytes < 2048u) return RXNANO_ERR_ARGS;
    memset(vm, 0, sizeof(*vm));
    if (host) vm->host = *host;

    raw_addr = (uintptr_t)arena_buf;
    aligned_addr = (raw_addr + 7u) & ~(uintptr_t)7u;
    lead_pad = (size_t)(aligned_addr - raw_addr);
    if (lead_pad >= arena_bytes) return RXNANO_ERR_ARGS;
    usable = (arena_bytes - lead_pad) & ~(size_t)7u;
    if (usable < 1024u) return RXNANO_ERR_ARGS;

    vm->arena_raw = (unsigned char *)arena_buf;
    vm->arena_raw_bytes = arena_bytes;
    vm->stack_base = (unsigned char *)aligned_addr;
    vm->stack_sp = 0u;
    vm->stack_peak = 0u;
    vm->heap_frontier = usable;
    vm->arena_usable = usable;

    vm->main_fiber.fiber_id = 1u;
    vm->main_fiber.state = NANO_FIBER_RUNNING;
    vm->main_fiber.is_main = 1u;
    vm->active_fiber = &vm->main_fiber;
    vm->next_fiber_id = 2u;

    if (nano_rxpa_register_core_bindings(vm) != RXNANO_OK) {
        return RXNANO_ERR_NOMEM;
    }
    return RXNANO_OK;
}

void rxnano_memory_stats(const rxnano_vm *vm, size_t *out_stack_peak,
                         size_t *out_heap_live, size_t *out_arena_capacity) {
    if (!vm) return;
    if (out_stack_peak) *out_stack_peak = vm->stack_peak;
    if (out_heap_live) *out_heap_live = vm->heap_live_bytes;
    if (out_arena_capacity) *out_arena_capacity = vm->arena_usable;
}
