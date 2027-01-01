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

    /* Direct external block for large requests (>= 8 KiB) must precede slab
     * carving because nano_alloc expects total >= 8192u to return payload
     * directly with NANO_BLK_EXT_DIRECT header already initialized. */
    if (total_bytes >= 8192u) {
        nano_blk_hdr *bh = (nano_blk_hdr *)vm->host.ext_alloc(vm->host.user_data, total_bytes);
        if (!bh) return NULL;
        bh->size_flags = (uint32_t)total_bytes | NANO_BLK_ALLOC_BIT | NANO_BLK_EXT_DIRECT;
        bh->magic = NANO_BLK_MAGIC;
        vm->heap_live_bytes += total_bytes;
        if (vm->heap_live_bytes > vm->heap_peak_bytes) vm->heap_peak_bytes = vm->heap_live_bytes;
        return (void *)((unsigned char *)bh + sizeof(nano_blk_hdr));
    }

    /* Try existing overflow slabs for sub-8 KiB requests */
    for (s = vm->ext_slabs; s != NULL; s = s->next) {
        if (s->frontier >= total_bytes) {
            s->frontier -= total_bytes;
            return s->base + s->frontier;
        }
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

const char *rxnano_active_caps(const rxnano_vm *vm) {
    int has_fs = (vm && vm->host.vfs_open != NULL);
    int has_clk = (vm && vm->host.clock_us != NULL);
    if (has_fs && has_clk) return "CORE DECIMAL FS_IO CLOCK";
    if (has_fs)            return "CORE DECIMAL FS_IO";
    if (has_clk)           return "CORE DECIMAL CLOCK";
    return "CORE DECIMAL";
}

const char *rxnano_excluded_caps(const rxnano_vm *vm) {
    int has_fs = (vm && vm->host.vfs_open != NULL);
    int has_clk = (vm && vm->host.clock_us != NULL);
    if (has_fs && has_clk) return "NET_TLS CONCURRENCY REFLECTION";
    if (has_fs)            return "NET_TLS CONCURRENCY REFLECTION CLOCK";
    if (has_clk)           return "FS_IO NET_TLS CONCURRENCY REFLECTION";
    return "FS_IO NET_TLS CONCURRENCY REFLECTION CLOCK";
}

void rxnano_set_keep_lines(rxnano_vm *vm, int keep_lines) {
    if (vm) vm->keep_lines = keep_lines ? 1u : 0u;
}

const char *rxnano_last_error(const rxnano_vm *vm) {
    return (vm && vm->last_error[0]) ? vm->last_error : "";
}

void rxnano_destroy(rxnano_vm *vm) {
    uint16_t m;
    uint32_t n;
    nano_fiber *fib;

    if (!vm) return;
    if (vm->has_sig_payload) {
        nano_val_clear(vm, &vm->pending_sig_payload);
        vm->has_sig_payload = 0u;
    }

    if (vm->open_files && vm->host.vfs_close) {
        uint16_t f;
        for (f = 0u; f < vm->cap_files; f++) {
            if (vm->open_files[f]) {
                (void)vm->host.vfs_close(vm->host.user_data, vm->open_files[f]);
                vm->open_files[f] = NULL;
            }
        }
    }

    while (vm->current_frame) {
        nano_frame *pf = vm->current_frame->parent;
        nano_frame_pop(vm, vm->current_frame);
        vm->current_frame = pf;
    }
    for (fib = vm->all_fibers; fib != NULL; fib = fib->next_all) {
        vm->active_fiber = fib;
        while (fib->top_frame) {
            nano_frame *pf = fib->top_frame->parent;
            nano_frame_pop(vm, fib->top_frame);
            fib->top_frame = pf;
        }
    }

    for (m = 0u; m < vm->num_modules; m++) {
        rxnano_module *mod = vm->modules[m];
        uint16_t g;
        if (mod && mod->globals) {
            for (g = 0u; g < mod->num_globals; g++) {
                nano_val_clear(vm, &mod->globals[g]);
            }
        }
    }
    vm->exec_depth = 0u;
    if (vm->quarantined_objs) {
        nano_drain_quarantined_objs(vm);
    }

    nano_rxpa_destroy_sessions(vm);
    for (n = 0u; n < vm->num_natives; n++) {
        if (vm->natives[n].name) nano_free(vm, vm->natives[n].name);
    }

    if (vm->host.ext_free) {
        nano_ext_slab *s = vm->ext_slabs;
        while (s) {
            nano_ext_slab *nxt = s->next;
            vm->host.ext_free(vm->host.user_data, s, s->alloc_bytes);
            s = nxt;
        }
    }
    memset(vm, 0, sizeof(*vm));
}

/* Direct Zero-Allocation RXG9 Queries (works straight from XIP Flash or .rodata in LE or BE!) */
typedef struct nano_rxg8_layout {
    const char          *strings;
    uint32_t             str_sz;
    const unsigned char *types;
    uint32_t             type_cnt;
    const unsigned char *members;
    uint32_t             mem_cnt;
    const unsigned char *edges;
    uint32_t             edge_cnt;
    const unsigned char *callables;
    uint32_t             call_cnt;
    const unsigned char *dispatches;
    uint32_t             disp_cnt;
    const unsigned char *factories;
    uint32_t             fact_cnt;
    const unsigned char *providers;
    uint32_t             prov_cnt;
    int                  is_be;
} nano_rxg8_layout;

NANO_INLINE uint32_t nano_rxg_rd32(const nano_rxg8_layout *L, const unsigned char *p) {
    return L->is_be ? nano_read_be32(p) : nano_read_le32(p);
}

static int nano_rxg8_parse_hdr(const unsigned char *g, uint32_t glen, nano_rxg8_layout *L) {
    uint32_t param_cnt, decl_cnt;
    size_t off;
    if (!g || glen < 48u || memcmp(g, "RXG9", 4u) != 0) return 0;
    if (nano_read_le32(g + 4u) == 1u) L->is_be = 0;
    else if (nano_read_be32(g + 4u) == 1u) L->is_be = 1;
    else return 0;

    L->str_sz   = nano_rxg_rd32(L, g + 8u);
    L->type_cnt = nano_rxg_rd32(L, g + 12u);
    L->mem_cnt  = nano_rxg_rd32(L, g + 16u);
    param_cnt   = nano_rxg_rd32(L, g + 20u);
    L->edge_cnt = nano_rxg_rd32(L, g + 24u);
    decl_cnt    = nano_rxg_rd32(L, g + 28u);
    L->call_cnt = nano_rxg_rd32(L, g + 32u);
    L->disp_cnt = nano_rxg_rd32(L, g + 36u);
    L->fact_cnt = nano_rxg_rd32(L, g + 40u);
    L->prov_cnt = nano_rxg_rd32(L, g + 44u);

    if (L->str_sz > glen - 48u) return 0;
    L->strings = (const char *)(g + 48u);
    off = (48u + (size_t)L->str_sz + 7u) & ~(size_t)7u;
    if (off > glen) return 0;
    L->types = g + off; off += (size_t)L->type_cnt * 24u;
    if (off > glen) return 0;
    L->members = g + off; off += (size_t)L->mem_cnt * 32u;
    if (off > glen) return 0;
    off += (size_t)param_cnt * 8u;
    if (off > glen) return 0;
    L->edges = g + off; off += (size_t)L->edge_cnt * 20u;
    if (off > glen) return 0;
    off += (size_t)decl_cnt * 20u;
    if (off > glen) return 0;
    L->callables = g + off; off += (size_t)L->call_cnt * 40u;
    if (off > glen) return 0;
    L->dispatches = g + off; off += (size_t)L->disp_cnt * 12u;
    if (off > glen) return 0;
    L->factories = g + off; off += (size_t)L->fact_cnt * 16u;
    if (off > glen) return 0;
    L->providers = g + off; off += (size_t)L->prov_cnt * 28u;
    return off <= glen;
}

const char *nano_rxg8_type_name(const unsigned char *rxg8, uint32_t rxg8_len,
                                uint32_t type_id, uint32_t *out_len) {
    nano_rxg8_layout L;
    uint32_t noff, nlen;
    if (!nano_rxg8_parse_hdr(rxg8, rxg8_len, &L) || type_id >= L.type_cnt) return NULL;
    noff = nano_rxg_rd32(&L, L.types + (size_t)type_id * 24u);
    nlen = nano_rxg_rd32(&L, L.types + (size_t)type_id * 24u + 4u);
    if (noff >= L.str_sz) return NULL;
    if (out_len) *out_len = nlen;
    return L.strings + noff;
}

int nano_rxg8_find_type_by_name(const unsigned char *rxg8, uint32_t rxg8_len,
                                const char *canon_name, size_t name_len, uint32_t *out_id) {
    nano_rxg8_layout L;
    uint32_t i;
    if (!nano_rxg8_parse_hdr(rxg8, rxg8_len, &L)) return 0;
    for (i = 0u; i < L.type_cnt; i++) {
        uint32_t noff = nano_rxg_rd32(&L, L.types + (size_t)i * 24u);
        uint32_t nlen = nano_rxg_rd32(&L, L.types + (size_t)i * 24u + 4u);
        if (nlen == name_len && noff + nlen < L.str_sz &&
            memcmp(L.strings + noff, canon_name, name_len) == 0) {
            *out_id = i;
            return 1;
        }
    }
    return 0;
}

int nano_rxg8_type_is_a(const unsigned char *rxg8, uint32_t rxg8_len,
                        uint32_t sub_type_id, uint32_t target_type_id) {
    nano_rxg8_layout L;
    uint32_t queue[32];
    uint32_t qh = 0u, qt = 0u;
    if (sub_type_id == target_type_id) return 1;
    if (!nano_rxg8_parse_hdr(rxg8, rxg8_len, &L)) return 0;
    if (sub_type_id >= L.type_cnt || target_type_id >= L.type_cnt) return 0;
    queue[qt++] = sub_type_id;
    while (qh < qt) {
        uint32_t cur = queue[qh++];
        uint32_t e;
        for (e = 0u; e < L.edge_cnt; e++) {
            const unsigned char *ep = L.edges + (size_t)e * 20u;
            uint32_t from = nano_rxg_rd32(&L, ep);
            uint32_t to   = nano_rxg_rd32(&L, ep + 4u);
            uint32_t rel  = nano_rxg_rd32(&L, ep + 8u);
            if (from == cur && (rel >= 1u && rel <= 3u)) {
                if (to == target_type_id) return 1;
                if (qt < 32u) {
                    uint32_t k, seen = 0u;
                    for (k = 0u; k < qt; k++) if (queue[k] == to) { seen = 1u; break; }
                    if (!seen) queue[qt++] = to;
                }
            }
        }
    }
    return 0;
}

int nano_rxg8_resolve_method(const unsigned char *rxg8, uint32_t rxg8_len,
                             uint32_t class_type_id, uint32_t member_id,
                             const char **out_callable_sym, const char **out_member_desc) {
    nano_rxg8_layout L;
    uint32_t cur = class_type_id;
    uint32_t depth;
    if (!nano_rxg8_parse_hdr(rxg8, rxg8_len, &L) || member_id >= L.mem_cnt) return 0;
    {
        uint32_t doff = nano_rxg_rd32(&L, L.members + (size_t)member_id * 32u + 4u);
        if (out_member_desc) *out_member_desc = (doff < L.str_sz) ? (L.strings + doff) : "?";
    }
    if (cur >= L.type_cnt) return 0;
    for (depth = 0u; depth < 32u; depth++) {
        uint32_t d, e, next_base = UINT32_MAX;
        for (d = 0u; d < L.disp_cnt; d++) {
            const unsigned char *dp = L.dispatches + (size_t)d * 12u;
            if (nano_rxg_rd32(&L, dp) == cur && nano_rxg_rd32(&L, dp + 4u) == member_id) {
                uint32_t cid = nano_rxg_rd32(&L, dp + 8u);
                if (cid < L.call_cnt) {
                    uint32_t soff = nano_rxg_rd32(&L, L.callables + (size_t)cid * 40u);
                    if (soff < L.str_sz) {
                        *out_callable_sym = L.strings + soff;
                        return 1;
                    }
                }
            }
        }
        for (e = 0u; e < L.edge_cnt; e++) {
            const unsigned char *ep = L.edges + (size_t)e * 20u;
            if (nano_rxg_rd32(&L, ep) == cur && nano_rxg_rd32(&L, ep + 8u) == 2u) {
                next_base = nano_rxg_rd32(&L, ep + 4u);
                break;
            }
        }
        if (next_base == UINT32_MAX) break;
        cur = next_base;
    }
    return 0;
}

uint32_t nano_rxg8_factory_provider_count(const unsigned char *rxg8, uint32_t rxg8_len,
                                          uint32_t factory_id, const char **out_fact_desc) {
    nano_rxg8_layout L;
    uint32_t iface_id, mem_id, p, count = 0u;
    if (!nano_rxg8_parse_hdr(rxg8, rxg8_len, &L) || factory_id >= L.fact_cnt) return 0u;
    iface_id = nano_rxg_rd32(&L, L.factories + (size_t)factory_id * 16u);
    mem_id   = nano_rxg_rd32(&L, L.factories + (size_t)factory_id * 16u + 4u);
    if (out_fact_desc) {
        if (mem_id < L.mem_cnt) {
            uint32_t doff = nano_rxg_rd32(&L, L.members + (size_t)mem_id * 32u + 4u);
            *out_fact_desc = (doff < L.str_sz) ? (L.strings + doff) : "?";
        } else {
            *out_fact_desc = "?";
        }
    }
    for (p = 0u; p < L.prov_cnt; p++) {
        const unsigned char *pp = L.providers + (size_t)p * 28u;
        if (nano_rxg_rd32(&L, pp) == iface_id && nano_rxg_rd32(&L, pp + 4u) == mem_id) count++;
    }
    return count;
}

int nano_rxg8_factory_get_provider(const unsigned char *rxg8, uint32_t rxg8_len,
                                   uint32_t factory_id, uint32_t match_ordinal,
                                   const char **out_factory_sym, const char **out_match_sym) {
    nano_rxg8_layout L;
    uint32_t iface_id, mem_id, p, seen = 0u;
    if (!nano_rxg8_parse_hdr(rxg8, rxg8_len, &L) || factory_id >= L.fact_cnt) return 0;
    iface_id = nano_rxg_rd32(&L, L.factories + (size_t)factory_id * 16u);
    mem_id   = nano_rxg_rd32(&L, L.factories + (size_t)factory_id * 16u + 4u);
    for (p = 0u; p < L.prov_cnt; p++) {
        const unsigned char *pp = L.providers + (size_t)p * 28u;
        if (nano_rxg_rd32(&L, pp) == iface_id && nano_rxg_rd32(&L, pp + 4u) == mem_id) {
            if (seen == match_ordinal) {
                uint32_t fc = nano_rxg_rd32(&L, pp + 12u);
                uint32_t mc = nano_rxg_rd32(&L, pp + 16u);
                if (fc >= L.call_cnt) return 0;
                *out_factory_sym = L.strings + nano_rxg_rd32(&L, L.callables + (size_t)fc * 40u);
                if (mc != UINT32_MAX && mc < L.call_cnt) {
                    *out_match_sym = L.strings + nano_rxg_rd32(&L, L.callables + (size_t)mc * 40u);
                } else {
                    *out_match_sym = NULL;
                }
                return 1;
            }
            seen++;
        }
    }
    return 0;
}
