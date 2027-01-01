/*
 * cREXX License (MIT)
 *
 * rxnano table-pre-decoded execution engine (RXNANO-AC-03 / RXNANO-AC-04 / UOR-AC-03):
 *   - Pre-decodes 16-bit width-flagged RXAS 1.0 instructions via rxnano_op_table[544]
 *     with zero heap allocation for immediate/literal operands.
 *   - Dispatches all 544 RXAS 1.0 opcodes across parameterized semantic cases:
 *     100% CAP_CORE (0..444, including ISA-1.0-STEP07 terminal safety panics vs
 *     wrapped-write trappable signals, direct RXG8 .extends OOP dispatch, .jtable
 *     LINEAR/OPENHASH/ACPH, _rxparse, _rxroots, _rxcheckpoint, and cooperative
 *     rxfiber), 100% CAP_DECIMAL (445..493), optional VFS CAP_FS_IO (494..504) &
 *     CLOCK, and graceful RXSIGNAL_NOT_IMPLEMENTED (12) degradation.
 */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "rxnano_internal.h"
#include "rxnano_ops_private.h"

/* Fiber status codes matching rxvmfiber.h */
enum {
    NANO_FIBER_OK               = 0,
    NANO_FIBER_TIMEOUT          = 1,
    NANO_FIBER_ERR_C_PINNED     = -1,
    NANO_FIBER_ERR_INVALID_MODE = -2,
    NANO_FIBER_ERR_NO_CALLER    = -3,
    NANO_FIBER_ERR_NO_MEMORY    = -4
};

static const char * const NANO_SIG_NAMES[RXSIGNAL_MAX] = {
    "NONE",
    "KILL",
    "FAILURE",
    "ERROR",
    "OVERFLOW_UNDERFLOW",
    "DIVISION_BY_ZERO",
    "CONVERSION_ERROR",
    "INVALID_ARGUMENTS",
    "OUT_OF_RANGE",
    "UNICODE_ERROR",
    "UNKNOWN_INSTRUCTION",
    "FUNCTION_NOT_FOUND",
    "NOT_IMPLEMENTED",
    "INVALID_SIGNAL_CODE",
    "REFERENCE_INVALID",
    "NOTREADY",
    "OBJECT_NOT_INITIALIZED",
    "RXBIN_CORRUPTION",
    "CANCEL",
    "QUIT",
    "TERM",
    "POSIX_INT",
    "POSIX_HUP",
    "POSIX_USR1",
    "POSIX_USR2",
    "POSIX_CHLD",
    "CHANNEL_ERROR",
    "TASK_FAILURE",
    "CLASSIC_SYNTAX",
    "CLASSIC_CONDITION",
    "OTHER",
    "BREAKPOINT"
};

/* rxnano_active_caps / rxnano_excluded_caps live in rxnano_mem.c */

static const char *nano_sig_to_str(int sig) {
    if (sig <= 0 || sig >= RXSIGNAL_MAX) return "UNKNOWN";
    return NANO_SIG_NAMES[sig];
}

static int nano_str_to_sig(const char *name, size_t len) {
    int s;
    if (!name || len == 0u) return RXSIGNAL_MAX;
    for (s = 1; s < RXSIGNAL_MAX; s++) {
        const char *k = NANO_SIG_NAMES[s];
        if (strlen(k) == len && memcmp(k, name, len) == 0) return s;
    }
    return RXSIGNAL_MAX;
}

static void nano_write_host(rxnano_vm *vm, const char *s, size_t len, int is_err) {
    if (!is_err && vm->say_exit) {
        vm->say_exit(s, len);
        return;
    }
    if (vm->host.write_out) {
        (void)vm->host.write_out(vm->host.user_data, s, len, is_err);
    }
}

static uint16_t nano_find_line(const rxnano_module *mod, uint32_t hw_pc) {
    uint16_t best = 0u, i;
    if (!mod || !mod->lines) return 0u;
    for (i = 0u; i < mod->num_lines; i++) {
        if (mod->lines[i].hw_pc <= hw_pc) best = mod->lines[i].line;
    }
    return best;
}

static void nano_format_panic_stderr(rxnano_vm *vm, int sig, const char *msg,
                                     uint32_t mod_idx, uint32_t hw_pc) {
    char buf[256];
    const rxnano_module *m = (mod_idx < vm->num_modules) ? vm->modules[mod_idx] : NULL;
    uint16_t ln = nano_find_line(m, hw_pc);
    if (msg && msg[0]) {
        snprintf(buf, sizeof(buf), "PANIC: %s (SIGNAL %s)\n", msg, nano_sig_to_str(sig));
    } else {
        snprintf(buf, sizeof(buf), "PANIC: (SIGNAL %s)\n", nano_sig_to_str(sig));
    }
    nano_set_error(vm, buf);
    nano_write_host(vm, buf, strlen(buf), 1);
    if (m && ln > 0u) {
        snprintf(buf, sizeof(buf), "  at module %s line %u (pc=%u)\n",
                 m->name ? m->name : "?", (unsigned)ln, (unsigned)hw_pc);
        nano_write_host(vm, buf, strlen(buf), 1);
    }
}

/* =========================================================================
 * Checked 64-Bit Integer Arithmetic (ISA-1.0-STEP07 Wrapped-Result Contract)
 * ========================================================================= */
static int nano_iadd_chk(int64_t a, int64_t b, int64_t *out) {
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    uint64_t ur = ua + ub;
    *out = (int64_t)ur;
    return (((ua ^ ur) & (ub ^ ur)) >> 63u) == 0u;
}

static int nano_isub_chk(int64_t a, int64_t b, int64_t *out) {
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    uint64_t ur = ua - ub;
    *out = (int64_t)ur;
    return (((ua ^ ub) & (ua ^ ur)) >> 63u) == 0u;
}

static int nano_imul_chk(int64_t a, int64_t b, int64_t *out) {
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    uint64_t ma, mb, lim;
    *out = (int64_t)(ua * ub);
    if (a == 0 || b == 0) return 1;
    ma = (a < 0) ? (UINT64_C(0) - ua) : ua;
    mb = (b < 0) ? (UINT64_C(0) - ub) : ub;
    if (((ma | mb) >> 31u) == 0u) return 1;
    lim = ((a < 0) ^ (b < 0)) ? (UINT64_C(1) << 63u) : ((UINT64_C(1) << 63u) - 1u);
    return ma <= (lim / mb);
}

static int nano_ipow_chk(int64_t base, int64_t exp, int64_t *out) {
    int64_t acc = 1, cur = base;
    uint64_t e;
    if (exp < 0) {
        if (base == 0) return -1; /* div by zero */
        if (base == 1) { *out = 1; return 1; }
        if (base == -1) { *out = (exp & 1) ? -1 : 1; return 1; }
        *out = 0;
        return 1;
    }
    e = (uint64_t)exp;
    while (e > 0u) {
        if (e & 1u) {
            if (!nano_imul_chk(acc, cur, &acc)) { *out = acc; return 0; }
        }
        e >>= 1u;
        if (e > 0u) {
            if (!nano_imul_chk(cur, cur, &cur)) { *out = acc; return 0; }
        }
    }
    *out = acc;
    return 1;
}

static int nano_eval_rel(int cmp, uint8_t subop) {
    switch (subop) {
        case SUB_CMP_EQ:
        case SUB_CMP_RSEQ: return cmp == 0;
        case SUB_CMP_NE:   return cmp != 0;
        case SUB_CMP_GT:   return cmp > 0;
        case SUB_CMP_GTE:  return cmp >= 0;
        case SUB_CMP_LT:   return cmp < 0;
        case SUB_CMP_LTE:  return cmp <= 0;
        default:           return 0;
    }
}

/* =========================================================================
 * .jtable Lookup (LINEAR, OPENHASH, ACPH — halfword-backpatched targets)
 * ========================================================================= */
static int nano_jtable_lookup(const unsigned char *blob, size_t blob_len,
                              const unsigned char *key, size_t key_len,
                              uint32_t *out_target) {
    unsigned char alg;
    uint16_t hdr_sz;
    uint32_t fixed_klen, case_cnt;
    if (!blob || blob_len < RX_JTABLE_HEADER_SIZE) return -1;
    alg        = blob[0];
    hdr_sz     = nano_read_le16(blob + 2u);
    fixed_klen = nano_read_le32(blob + 4u);
    case_cnt   = nano_read_le32(blob + 8u);
    if (fixed_klen != 0u && key_len != (size_t)fixed_klen) return 0;

    if (alg == RX_JTABLE_ALG_LINEAR) {
        uint32_t i;
        if (hdr_sz != RX_JTABLE_HEADER_SIZE ||
            (size_t)hdr_sz + (size_t)case_cnt * RX_JTABLE_LINEAR_ENTRY_SIZE > blob_len)
            return -1;
        for (i = 0u; i < case_cnt; i++) {
            size_t eo = (size_t)hdr_sz + (size_t)i * RX_JTABLE_LINEAR_ENTRY_SIZE;
            uint32_t koff = nano_read_le32(blob + eo);
            uint32_t klen = nano_read_le32(blob + eo + 4u);
            if ((uint64_t)koff + klen > blob_len) return -1;
            if ((size_t)klen == key_len && (klen == 0u || memcmp(blob + koff, key, key_len) == 0)) {
                *out_target = nano_read_le32(blob + eo + 8u);
                return 1;
            }
        }
        return 0;
    }
    if (alg == RX_JTABLE_ALG_OPENHASH) {
        uint32_t slot_cnt, hash, idx, step;
        if (hdr_sz != RX_JTABLE_OPEN_HEADER_SIZE || blob_len < 16u) return -1;
        slot_cnt = nano_read_le32(blob + 12u);
        if (slot_cnt == 0u || (slot_cnt & (slot_cnt - 1u)) != 0u ||
            (size_t)hdr_sz + (size_t)slot_cnt * RX_JTABLE_OPEN_SLOT_SIZE > blob_len)
            return -1;
        hash = rx_jtable_hash_bytes(key, key_len);
        idx = hash & (slot_cnt - 1u);
        for (step = 0u; step < slot_cnt; step++) {
            size_t so = (size_t)hdr_sz + (size_t)idx * RX_JTABLE_OPEN_SLOT_SIZE;
            uint32_t koff = nano_read_le32(blob + so + 4u);
            if (koff == RX_JTABLE_OPEN_EMPTY) return 0;
            if (nano_read_le32(blob + so) == hash) {
                uint32_t klen = nano_read_le32(blob + so + 8u);
                if ((uint64_t)koff + klen > blob_len) return -1;
                if ((size_t)klen == key_len && (klen == 0u || memcmp(blob + koff, key, key_len) == 0)) {
                    *out_target = nano_read_le32(blob + so + 12u);
                    return 1;
                }
            }
            idx = (idx + 1u) & (slot_cnt - 1u);
        }
        return 0;
    }
    if (alg == RX_JTABLE_ALG_ACPH) {
        uint32_t noff;
        uint32_t depth = 0u;
        if (hdr_sz != RX_JTABLE_ACPH_HEADER_SIZE || blob_len < 16u) return -1;
        noff = nano_read_le32(blob + 12u);
        while (depth <= blob_len) {
            uint32_t pos;
            uint8_t prime;
            uint16_t scnt, sym, sidx, stored_sym;
            unsigned char skind;
            uint32_t voff;
            if ((uint64_t)noff + RX_JTABLE_ACPH_NODE_SIZE > blob_len) return -1;
            pos   = nano_read_le32(blob + noff);
            scnt  = nano_read_le16(blob + noff + 4u);
            prime = blob[noff + 6u];
            if (scnt == 0u || scnt > RX_JTABLE_ACPH_SYMBOL_COUNT ||
                (scnt != RX_JTABLE_ACPH_SYMBOL_COUNT && prime == 0u) ||
                (uint64_t)noff + RX_JTABLE_ACPH_NODE_SIZE +
                (uint64_t)scnt * RX_JTABLE_ACPH_SLOT_SIZE > blob_len) return -1;
            sym = ((size_t)pos < key_len) ? (uint16_t)key[pos]
                                          : (uint16_t)RX_JTABLE_ACPH_END_SYMBOL;
            sidx = (uint16_t)rx_jtable_acph_hash(sym, prime, scnt);
            {
                size_t so = (size_t)noff + RX_JTABLE_ACPH_NODE_SIZE + (size_t)sidx * RX_JTABLE_ACPH_SLOT_SIZE;
                stored_sym = nano_read_le16(blob + so);
                skind = blob[so + 2u];
                voff = nano_read_le32(blob + so + 4u);
            }
            if (skind == RX_JTABLE_ACPH_SLOT_EMPTY) return 0;
            if (stored_sym > RX_JTABLE_ACPH_END_SYMBOL) return -1;
            if (stored_sym != sym) return 0;
            if (skind == RX_JTABLE_ACPH_SLOT_LEAF) {
                uint32_t koff, klen;
                if ((uint64_t)voff + RX_JTABLE_ACPH_LEAF_SIZE > blob_len) return -1;
                koff = nano_read_le32(blob + voff);
                klen = nano_read_le32(blob + voff + 4u);
                if ((uint64_t)koff + klen > blob_len) return -1;
                if ((size_t)klen == key_len && (klen == 0u || memcmp(blob + koff, key, key_len) == 0)) {
                    *out_target = nano_read_le32(blob + voff + 8u);
                    return 1;
                }
                return 0;
            }
            if (skind != RX_JTABLE_ACPH_SLOT_CHILD) return -1;
            noff = voff;
            depth++;
        }
        return -1;
    }
    return -1;
}

/* =========================================================================
 * Sparse Per-Frame Signal Overrides, Stack Save/Pop, & Signal Objects
 * ========================================================================= */
static void nano_default_sig_entry(int sig, nano_sig_entry *out) {
    memset(out, 0, sizeof(*out));
    out->sig_code = (uint8_t)sig;
    if (sig == RXSIGNAL_POSIX_CHLD || sig == RXSIGNAL_POSIX_HUP ||
        sig == RXSIGNAL_POSIX_USR1 || sig == RXSIGNAL_POSIX_USR2 ||
        sig == RXSIGNAL_OVERFLOW_UNDERFLOW) {
        /* Wait: what is the default RXVM policy for OVERFLOW_UNDERFLOW?
         * Under ISA-1.0-STEP07, OVERFLOW_UNDERFLOW defaults to HALT! */
    }
    if (sig == RXSIGNAL_POSIX_CHLD) out->policy = NANO_SIG_POL_IGNORE;
    else out->policy = NANO_SIG_POL_HALT;
}

static int nano_frame_find_local_sig(const nano_frame *f, int sig, nano_sig_entry *out) {
    const nano_sig_node *n;
    for (n = f->sig_overrides; n; n = n->next) {
        if (n->entry.sig_code == (uint8_t)sig) {
            *out = n->entry;
            return 1;
        }
    }
    return 0;
}

static void nano_resolve_sig_handler(const nano_frame *top, int sig,
                                     nano_sig_entry *out_entry,
                                     nano_frame **out_owner_frame) {
    const nano_frame *f = top;
    while (f) {
        if (nano_frame_find_local_sig(f, sig, out_entry)) {
            *out_owner_frame = (nano_frame *)f;
            return;
        }
        f = f->parent;
    }
    nano_default_sig_entry(sig, out_entry);
    *out_owner_frame = (nano_frame *)top;
}

static int nano_frame_set_sig(rxnano_vm *vm, nano_frame *f, const nano_sig_entry *e) {
    nano_sig_node *n;
    for (n = f->sig_overrides; n; n = n->next) {
        if (n->entry.sig_code == e->sig_code) {
            n->entry = *e;
            return 1;
        }
    }
    n = (nano_sig_node *)nano_alloc(vm, sizeof(nano_sig_node));
    if (!n) return 0;
    n->entry = *e;
    n->next = f->sig_overrides;
    f->sig_overrides = n;
    return 1;
}

static int nano_frame_push_sig(rxnano_vm *vm, nano_frame *f, int sig) {
    nano_sig_push_node *pn = (nano_sig_push_node *)nano_zalloc(vm, sizeof(nano_sig_push_node));
    if (!pn) return 0;
    pn->sig_code = (uint8_t)sig;
    pn->had_override = (uint8_t)nano_frame_find_local_sig(f, sig, &pn->saved);
    pn->next = f->sig_pushes;
    f->sig_pushes = pn;
    return 1;
}

static int nano_frame_pop_sig(rxnano_vm *vm, nano_frame *f, int sig) {
    nano_sig_push_node **pp = &f->sig_pushes;
    while (*pp) {
        nano_sig_push_node *pn = *pp;
        if (pn->sig_code == (uint8_t)sig) {
            *pp = pn->next;
            if (pn->had_override) {
                (void)nano_frame_set_sig(vm, f, &pn->saved);
            } else {
                nano_sig_node **np = &f->sig_overrides;
                while (*np) {
                    if ((*np)->entry.sig_code == (uint8_t)sig) {
                        nano_sig_node * victim = *np;
                        *np = victim->next;
                        nano_free(vm, victim);
                        break;
                    }
                    np = &(*np)->next;
                }
            }
            nano_free(vm, pn);
            return 1;
        }
        pp = &pn->next;
    }
    return 0; /* Not found -> terminal INVALID_SIGNAL_CODE panic */
}

#define RXNANO_SIGNAL_CARRIER_MAGIC INT64_C(5933584781373192993)

static int nano_is_signal_carrier(const nano_value *v) {
    const nano_obj *po = v ? nano_get_obj(v) : NULL;
    return po != NULL && po->custom_type == NULL &&
           po->num_attrs == 3u &&
           po->attrs[0] != NULL && po->attrs[0]->kind == NANO_KIND_INT64 &&
           po->attrs[0]->u.i64 == RXNANO_SIGNAL_CARRIER_MAGIC;
}

static int nano_build_raw_interrupt(rxnano_vm *vm, nano_value *raw_out,
                                    int sig, uint32_t mod_idx, uint32_t pc_hw,
                                    const char *msg, const nano_value *payload) {
    nano_obj *o;
    nano_val_reset_whole(vm, raw_out);
    if (nano_obj_set_num_attrs(vm, raw_out, 6u) != RXNANO_OK) return RXNANO_ERR_NOMEM;
    o = nano_get_obj(raw_out);
    nano_set_int(vm, o->attrs[0], sig);
    nano_set_int(vm, o->attrs[1], (int64_t)mod_idx);
    nano_set_int(vm, o->attrs[2], (int64_t)pc_hw);
    (void)nano_set_str(vm, o->attrs[3], nano_sig_to_str(sig), strlen(nano_sig_to_str(sig)));
    if (nano_is_signal_carrier(payload)) {
        const nano_obj *po = nano_get_obj(payload);
        (void)nano_val_copy(vm, o->attrs[4], po->attrs[1]);
        (void)nano_val_copy(vm, o->attrs[5], po->attrs[2]);
    } else if (payload && payload->kind != NANO_KIND_NONE) {
        if (payload->kind == NANO_KIND_CSTR || payload->kind == NANO_KIND_STR) {
            (void)nano_val_copy(vm, o->attrs[4], payload);
        } else {
            const char *m = (msg && msg[0]) ? msg : "";
            (void)nano_set_str(vm, o->attrs[4], m, strlen(m));
            (void)nano_val_copy(vm, o->attrs[5], payload);
        }
    } else {
        const char *m = (msg && msg[0]) ? msg : "";
        (void)nano_set_str(vm, o->attrs[4], m, strlen(m));
    }
    return RXNANO_OK;
}

static int nano_build_runtime_signal(rxnano_vm *vm, nano_value *dest, const nano_value *raw) {
    nano_value staged;
    nano_obj *o;
    nano_val_init(&staged);
    if (nano_val_copy(vm, &staged, raw) != RXNANO_OK) return RXNANO_ERR_NOMEM;
    nano_val_reset_whole(vm, dest);
    if (nano_obj_set_num_attrs(vm, dest, RXVM_RUNTIME_SIGNAL_ATTRIBUTE_COUNT) != RXNANO_OK) {
        nano_val_clear(vm, &staged);
        return RXNANO_ERR_NOMEM;
    }
    o = nano_get_obj(dest);
    o->graph_mod_idx = UINT16_MAX;
    o->type_id = UINT32_MAX;
    o->custom_type = RXVM_RUNTIME_SIGNAL_TYPE_NAME;
    nano_set_int(vm, o->attrs[RXVM_RUNTIME_SIGNAL_VALID_ATTRIBUTE], 1);
    nano_val_move(vm, o->attrs[RXVM_RUNTIME_SIGNAL_RAW_ATTRIBUTE], &staged);
    return RXNANO_OK;
}

static void nano_raise_sig_msg(rxnano_vm *vm, int sig, const char *msg,
                               uint32_t mod_idx, uint32_t pc_hw) {
    if (sig <= 0 || sig >= RXSIGNAL_MAX) return;
    vm->pending_sig = sig;
    if (vm->has_sig_payload) {
        nano_val_clear(vm, &vm->pending_sig_payload);
        vm->has_sig_payload = 0u;
    }
    if (msg) {
        size_t n = strlen(msg);
        if (n >= sizeof(vm->pending_sig_msg)) n = sizeof(vm->pending_sig_msg) - 1u;
        memcpy(vm->pending_sig_msg, msg, n);
        vm->pending_sig_msg[n] = '\0';
    } else {
        vm->pending_sig_msg[0] = '\0';
    }
    vm->pending_sig_mod = mod_idx;
    vm->pending_sig_pc = pc_hw;
    vm->has_sig_origin = 1;
}

static void nano_raise_sig_payload(rxnano_vm *vm, int sig, const nano_value *payload,
                                   uint32_t mod_idx, uint32_t pc_hw) {
    nano_raise_sig_msg(vm, sig, NULL, mod_idx, pc_hw);
    if (payload) {
        const char *sp;
        size_t sl;
        nano_val_init(&vm->pending_sig_payload);
        if (nano_val_copy(vm, &vm->pending_sig_payload, payload) == RXNANO_OK) {
            vm->has_sig_payload = 1u;
        }
        const nano_value *msg_src = nano_is_signal_carrier(payload)
                                    ? nano_get_obj(payload)->attrs[1] : payload;
        nano_get_str_view(msg_src, &sp, &sl, NULL);
        if (sl > 0u) {
            size_t n = sl < sizeof(vm->pending_sig_msg) - 1u ? sl : sizeof(vm->pending_sig_msg) - 1u;
            memcpy(vm->pending_sig_msg, sp, n);
            vm->pending_sig_msg[n] = '\0';
        }
    }
}

/* =========================================================================
 * Cooperative rxfiber Scheduler Helpers (CAP_CORE 443..446)
 * ========================================================================= */
static void nano_fiber_ensure_init(rxnano_vm *vm, nano_frame *root_frame) {
    if (vm->active_fiber) return;
    memset(&vm->main_fiber, 0, sizeof(vm->main_fiber));
    vm->main_fiber.fiber_id = 1u;
    vm->main_fiber.state = NANO_FIBER_RUNNING;
    vm->main_fiber.is_main = 1u;
    vm->main_fiber.top_frame = root_frame;
    vm->active_fiber = &vm->main_fiber;
    vm->all_fibers = &vm->main_fiber;
    vm->next_fiber_id = 2u;
}

static void nano_fiber_enqueue_run(rxnano_vm *vm, nano_fiber *fib) {
    fib->state = NANO_FIBER_RUNNABLE;
    fib->next_queue = NULL;
    if (!vm->run_tail) {
        vm->run_head = vm->run_tail = fib;
    } else {
        vm->run_tail->next_queue = fib;
        vm->run_tail = fib;
    }
}

static nano_fiber *nano_fiber_dequeue_run(rxnano_vm *vm) {
    nano_fiber *f = vm->run_head;
    if (!f) return NULL;
    vm->run_head = f->next_queue;
    if (!vm->run_head) vm->run_tail = NULL;
    f->next_queue = NULL;
    return f;
}

static void nano_fiber_wake_tag(rxnano_vm *vm, int64_t tag) {
    nano_fiber **pp = &vm->park_head;
    if (tag == 0) return;
    while (*pp) {
        nano_fiber *f = *pp;
        if (f->wake_tag == tag) {
            *pp = f->next_queue;
            f->timed_out = 0u;
            f->has_deadline = 0u;
            if (f->status_reg) nano_set_int(vm, f->status_reg, NANO_FIBER_OK);
            nano_fiber_enqueue_run(vm, f);
        } else {
            pp = &f->next_queue;
        }
    }
}

static void nano_fiber_drain_deadlines(rxnano_vm *vm, int allow_wait) {
    nano_fiber **pp;
    int64_t now_us;
    if (!vm->park_head || !vm->host.clock_us) return;
    now_us = vm->host.clock_us(vm->host.user_data, 0);
    if (allow_wait && !vm->run_head) {
        /* Find earliest deadline among parked fibers */
        nano_fiber *earliest = NULL, *cur;
        for (cur = vm->park_head; cur; cur = cur->next_queue) {
            if (cur->has_deadline && (!earliest || cur->deadline_us < earliest->deadline_us))
                earliest = cur;
        }
        if (earliest) {
            while (now_us < earliest->deadline_us) {
                now_us = vm->host.clock_us(vm->host.user_data, 0);
            }
        }
    }
    pp = &vm->park_head;
    while (*pp) {
        nano_fiber *f = *pp;
        if (f->has_deadline && now_us >= f->deadline_us) {
            *pp = f->next_queue;
            f->timed_out = 1u;
            f->has_deadline = 0u;
            if (f->status_reg) nano_set_int(vm, f->status_reg, NANO_FIBER_TIMEOUT);
            nano_fiber_enqueue_run(vm, f);
        } else {
            pp = &f->next_queue;
        }
    }
}

static int nano_frame_is_c_pinned(const nano_frame *f) {
    while (f) {
        if (f->c_pin_root) return 1;
        f = f->parent;
    }
    return 0;
}

/* =========================================================================
 * UTF-8 Simple Case-Folding & Binary View Helpers
 * ========================================================================= */
static uint32_t nano_cp_tolower(uint32_t cp) {
    if (cp >= 'A' && cp <= 'Z') return cp + 32u;
    if (cp >= 0x00C0u && cp <= 0x00DEu && cp != 0x00D7u) return cp + 32u;
    if (cp >= 0x0100u && cp <= 0x0136u && (cp & 1u) == 0u) return cp + 1u;
    if (cp >= 0x0139u && cp <= 0x0147u && (cp & 1u) == 1u) return cp + 1u;
    if (cp >= 0x014Au && cp <= 0x0176u && (cp & 1u) == 0u) return cp + 1u;
    if (cp == 0x0178u) return 0x00FFu;
    if (cp >= 0x0179u && cp <= 0x017Du && (cp & 1u) == 1u) return cp + 1u;
    if (cp >= 0x0391u && cp <= 0x03A9u && cp != 0x03A2u) return cp + 32u;
    if (cp == 0x0401u) return 0x0451u;
    if (cp >= 0x0410u && cp <= 0x042Fu) return cp + 32u;
    return cp;
}

static uint32_t nano_cp_toupper(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') return cp - 32u;
    if (cp >= 0x00E0u && cp <= 0x00FEu && cp != 0x00F7u) return cp - 32u;
    if (cp >= 0x0101u && cp <= 0x0137u && (cp & 1u) == 1u) return cp - 1u;
    if (cp >= 0x013Au && cp <= 0x0148u && (cp & 1u) == 0u) return cp - 1u;
    if (cp >= 0x014Bu && cp <= 0x0177u && (cp & 1u) == 1u) return cp - 1u;
    if (cp == 0x00FFu) return 0x0178u;
    if (cp >= 0x017Au && cp <= 0x017Eu && (cp & 1u) == 0u) return cp - 1u;
    if (cp >= 0x03B1u && cp <= 0x03C9u) return cp - 32u;
    if (cp == 0x0451u) return 0x0401u;
    if (cp >= 0x0430u && cp <= 0x044Fu) return cp - 32u;
    return cp;
}

static int nano_is_unicode_blank(uint32_t cp) {
    return cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' ||
           cp == '\v' || cp == '\f' || cp == 0x00A0u || cp == 0x1680u ||
           (cp >= 0x2000u && cp <= 0x200Au) || cp == 0x2028u ||
           cp == 0x2029u || cp == 0x202Fu || cp == 0x205Fu || cp == 0x3000u;
}

static void nano_op_bin_view(const rxnano_module *mod, uint8_t okind,
                             const nano_value *rv, uint32_t raw_u,
                             const unsigned char **out_ptr, size_t *out_len) {
    if (okind == OPK_B) {
        if (!nano_rxc9_get_bin(mod, raw_u, out_ptr, out_len)) {
            *out_ptr = (const unsigned char *)"";
            *out_len = 0u;
        }
        return;
    }
    nano_get_bin_view(rv, out_ptr, out_len);
}

/* OOP object type matching over RXG8 .extends & .implements */
static int nano_value_matches_type(rxnano_vm *vm, const nano_value *val,
                                   const rxnano_module *target_mod, uint32_t target_type_id) {
    uint16_t o_mod = UINT16_MAX;
    uint32_t o_tid = UINT32_MAX;
    const char *o_custom = NULL;
    uint32_t target_name_len = 0u;
    const char *target_name;
    uint32_t sub_id_in_target;

    if (!val || (val->status & RXFLAG_VM_OBJECT_UNINITIALIZED) != 0u) return 0;
    if (!nano_get_val_type(vm, val, &o_mod, &o_tid, &o_custom)) return 0;
    if (o_mod == target_mod->mod_index && o_tid != UINT32_MAX) {
        return nano_rxg8_type_is_a(target_mod->rxg8, target_mod->rxg8_len,
                                   o_tid, target_type_id);
    }
    /* Cross-container or custom RXPA SETOBJECTTYPE name lookup */
    target_name = nano_rxg8_type_name(target_mod->rxg8, target_mod->rxg8_len,
                                      target_type_id, &target_name_len);
    if (!target_name) return 0;
    if (o_custom) {
        if (!nano_rxg8_find_type_by_name(target_mod->rxg8, target_mod->rxg8_len,
                                         o_custom, strlen(o_custom),
                                         &sub_id_in_target)) {
            return strlen(o_custom) == target_name_len &&
                   memcmp(o_custom, target_name, target_name_len) == 0;
        }
        return nano_rxg8_type_is_a(target_mod->rxg8, target_mod->rxg8_len,
                                   sub_id_in_target, target_type_id);
    }
    if (o_mod < vm->num_modules && o_tid != UINT32_MAX) {
        const rxnano_module *om = vm->modules[o_mod];
        uint32_t olen = 0u;
        const char *oname = nano_rxg8_type_name(om->rxg8, om->rxg8_len, o_tid, &olen);
        if (!oname) return 0;
        if (!nano_rxg8_find_type_by_name(target_mod->rxg8, target_mod->rxg8_len,
                                         oname, olen, &sub_id_in_target)) {
            return olen == target_name_len && memcmp(oname, target_name, target_name_len) == 0;
        }
        return nano_rxg8_type_is_a(target_mod->rxg8, target_mod->rxg8_len,
                                   sub_id_in_target, target_type_id);
    }
    return 0;
}

static uint32_t nano_find_callable_handle(const rxnano_vm *vm, const char *sym) {
    uint32_t i, m, p;
    for (i = 0u; i < vm->num_exp_procs; i++) {
        if (strcmp(vm->exp_procs[i].sym, sym) == 0) return vm->exp_procs[i].proc_handle;
    }
    for (i = 0u; i < vm->num_natives; i++) {
        if (strcmp(vm->natives[i].name, sym) == 0) return NANO_PROC_NATIVE_BIT | i;
    }
    for (m = 0u; m < vm->num_modules; m++) {
        const rxnano_module *mod = vm->modules[m];
        for (p = 0u; p < mod->num_procs; p++) {
            const rxnano_proc_desc *pd = &mod->procs[p];
            if (!(pd->flags & NANO_PROC_FLG_IMPORTED)) {
                const char *pn = pd->name;
                if (strcmp(pn, sym) == 0 ||
                    ((unsigned char)pn[0] == 0xC2u && (unsigned char)pn[1] == 0xA7u &&
                     strcmp(pn + 2, sym) == 0)) {
                    return NANO_MAKE_BC_HANDLE(m, p);
                }
            }
        }
    }
    return 0u;
}

/* Lazy module initializer execution */
int nano_ensure_module_initialized(rxnano_vm *vm, rxnano_module *mod) {
    if (!mod || mod->initialized || mod->initializing) return RXNANO_OK;
    if (mod->init_proc_idx == UINT16_MAX) {
        mod->initialized = 1u;
        return RXNANO_OK;
    }
    mod->initializing = 1u;
    if (mod->init_proc_idx == 0xFFFEu) {
        uint16_t k;
        for (k = 0u; k < mod->num_extra_inits; k++) {
            uint32_t h = NANO_MAKE_BC_HANDLE(mod->mod_index, mod->extra_init_procs[k]);
            int rc = nano_exec_call_sync(vm, h, 0, NULL, NULL, 1);
            if (rc != RXNANO_OK) { mod->initializing = 0u; return rc; }
        }
    } else {
        uint32_t h = NANO_MAKE_BC_HANDLE(mod->mod_index, mod->init_proc_idx);
        int rc = nano_exec_call_sync(vm, h, 0, NULL, NULL, 1);
        if (rc != RXNANO_OK) { mod->initializing = 0u; return rc; }
    }
    mod->initializing = 0u;
    mod->initialized = 1u;
    return RXNANO_OK;
}

/* Run _rxcheckpoint callback at safe clause/back-edge/call-entry poll */
static int nano_poll_checkpoint(rxnano_vm *vm) {
    uint32_t h;
    if (!vm->checkpoint_armed || vm->checkpoint_running) return RXNANO_OK;
    vm->checkpoint_armed = 0u;
    h = vm->checkpoint_proc_handle;
    if (h == 0u && vm->checkpoint_symbol) {
        h = nano_find_callable_handle(vm, vm->checkpoint_symbol);
        vm->checkpoint_proc_handle = h;
    }
    if (h == 0u) return RXNANO_OK;
    vm->checkpoint_running = 1u;
    (void)nano_exec_call_sync(vm, h, 0, NULL, NULL, 1);
    vm->checkpoint_running = 0u;
    return RXNANO_OK;
}

/* VFS open-file descriptor table helpers (1=stdin, 2=stdout, 3=stderr, >=4=VFS handles) */
#define NANO_FD_STDIN  1
#define NANO_FD_STDOUT 2
#define NANO_FD_STDERR 3

static int64_t nano_vfs_alloc_fd(rxnano_vm *vm, void *fh) {
    uint16_t i;
    if (!fh) return 0;
    for (i = 0u; i < vm->cap_files; i++) {
        if (!vm->open_files[i]) {
            vm->open_files[i] = fh;
            return (int64_t)i + 4;
        }
    }
    {
        uint16_t ncap = (uint16_t)(vm->cap_files ? vm->cap_files * 2u : 8u);
        void **nf = (void **)nano_realloc(vm, vm->open_files,
                                          (size_t)vm->cap_files * sizeof(void *),
                                          (size_t)ncap * sizeof(void *));
        if (!nf) return 0;
        memset(nf + vm->cap_files, 0, (size_t)(ncap - vm->cap_files) * sizeof(void *));
        vm->open_files = nf;
        i = vm->cap_files;
        vm->cap_files = ncap;
        vm->open_files[i] = fh;
        return (int64_t)i + 4;
    }
}

static void *nano_vfs_lookup_fd(const rxnano_vm *vm, int64_t fd) {
    if (fd < 4 || (uint64_t)(fd - 4) >= (uint64_t)vm->cap_files) return NULL;
    return vm->open_files[fd - 4];
}

static nano_frame *nano_unwind_to(rxnano_vm *vm, nano_frame *f, const nano_frame *stop) {
    while (f && f != stop) {
        nano_frame *p = f->parent;
        nano_frame_pop(vm, f);
        f = p;
    }
    return f;
}

/* =========================================================================
 * Core Bytecode Dispatch Loop
 * ========================================================================= */
#if defined(__GNUC__) || defined(__clang__)
#define RXNANO_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define RXNANO_NOINLINE __declspec(noinline)
#else
#define RXNANO_NOINLINE
#endif

static RXNANO_NOINLINE int nano_read_line_fd(rxnano_vm *vm, int64_t fd, int is_console,
                                             nano_value *dst, int *out_sig, const char **out_msg) {
    char *lbuf;
    size_t olen = 0u, chars = 0u;
    int rc;
    *out_sig = RXSIGNAL_NONE;
    *out_msg = NULL;
    if (fd == NANO_FD_STDIN) {
        if (!vm->host.read_line) {
            *out_sig = is_console ? RXSIGNAL_NOT_IMPLEMENTED : RXSIGNAL_NOTREADY;
            *out_msg = is_console ? "Console input not available" : "Stdin read error";
            return RXNANO_OK;
        }
        lbuf = (char *)nano_alloc(vm, 1024u);
        if (!lbuf) return RXNANO_ERR_NOMEM;
        if (vm->host.read_line(vm->host.user_data, lbuf, 1024u, &olen) < 0) {
            nano_free(vm, lbuf);
            *out_sig = RXSIGNAL_NOTREADY;
            *out_msg = "Console input error";
            return RXNANO_OK;
        }
    } else {
        void *fh = nano_vfs_lookup_fd(vm, fd);
        long got;
        if (!fh || !vm->host.vfs_read) {
            *out_sig = RXSIGNAL_FAILURE;
            *out_msg = "File not open";
            return RXNANO_OK;
        }
        lbuf = (char *)nano_alloc(vm, 1024u);
        if (!lbuf) return RXNANO_ERR_NOMEM;
        got = vm->host.vfs_read(vm->host.user_data, fh, lbuf, 1024u, 1);
        olen = (got > 0) ? (size_t)got : 0u;
    }
    if (!nano_utf8_validate(lbuf, olen, &chars)) {
        nano_free(vm, lbuf);
        *out_sig = RXSIGNAL_UNICODE_ERROR;
        *out_msg = "Invalid UTF-8 on input";
        return RXNANO_OK;
    }
    rc = nano_set_str(vm, dst, lbuf, olen);
    nano_free(vm, lbuf);
    return rc;
}

#if defined(RXNANO_XIP_ONLY) || defined(RXNANO_COMPACT_DIAG)
static RXNANO_NOINLINE int nano_panic_xip(rxnano_vm *vm, int sc, int *out_rc) {
    const nano_frame *f = vm->current_frame;
    nano_format_panic_stderr(vm, sc, NULL, f->mod->mod_index, f->current_pc);
    *out_rc = sc;
    return RXNANO_ERR_UNHANDLED;
}
static RXNANO_NOINLINE void nano_sig_xip(rxnano_vm *vm, int sc) {
    const nano_frame *f = vm->current_frame;
    nano_raise_sig_msg(vm, sc, NULL, f->mod->mod_index, f->current_pc);
}
static RXNANO_NOINLINE void nano_oom_xip(rxnano_vm *vm) {
    nano_sig_xip(vm, RXSIGNAL_FAILURE);
}
#define NANO_PANIC(sig_code_, msg_) return nano_panic_xip(vm, (sig_code_), out_exit_rc)
#define NANO_SIGNAL(sig_code_, msg_) do { nano_sig_xip(vm, (sig_code_)); goto check_signals; } while (0)
#define NANO_OOM() do { nano_oom_xip(vm); goto check_signals; } while (0)
#else
static RXNANO_NOINLINE int nano_panic_here(rxnano_vm *vm, int sc, const char *msg, int *out_rc) {
    const nano_frame *f = vm->current_frame;
    nano_format_panic_stderr(vm, sc, msg, f->mod->mod_index, f->current_pc);
    *out_rc = sc;
    return RXNANO_ERR_UNHANDLED;
}
static RXNANO_NOINLINE void nano_sig_here(rxnano_vm *vm, int sc, const char *msg) {
    const nano_frame *f = vm->current_frame;
    nano_raise_sig_msg(vm, sc, msg, f->mod->mod_index, f->current_pc);
}
static RXNANO_NOINLINE void nano_oom_here(rxnano_vm *vm) {
    nano_sig_here(vm, RXSIGNAL_FAILURE, "Out of arena memory");
}
#define NANO_PANIC(sig_code_, msg_) return nano_panic_here(vm, (sig_code_), (msg_), out_exit_rc)
#define NANO_SIGNAL(sig_code_, msg_) do { nano_sig_here(vm, (sig_code_), (msg_)); goto check_signals; } while (0)
#define NANO_OOM() do { nano_oom_here(vm); goto check_signals; } while (0)
#endif

int nano_exec_loop(rxnano_vm *vm, nano_frame *stop_below_frame, int *out_exit_rc) {
    nano_frame *frame = vm->current_frame;
    rxnano_module *mod = frame->mod;
    const uint16_t *code = mod->code;
    const uint16_t *pc_ptr = code + frame->current_pc;

    for (;;) {
        uint32_t inst_pc = 0u;
        uint16_t hdr, op;
        const rxnano_op_desc *d;
        unsigned int wcodes[6];
        nano_value imm_val[6];
        nano_value *rv[6];
        uint32_t raw_u[6];
        int64_t  raw_i[6];
        unsigned int k;

        if (vm->pending_sig != RXSIGNAL_NONE) goto check_signals;

        inst_pc = (uint32_t)(pc_ptr - code);
        vm->current_frame = frame;
        frame->current_pc = inst_pc;
        if (inst_pc >= mod->code_hw_len) {
            NANO_PANIC(RXSIGNAL_RXBIN_CORRUPTION, "Program counter out of code bounds");
        }

        hdr = *pc_ptr++;
        op = (uint16_t)(hdr & 0x03FFu);
        if (op >= RXNANO_MAX_OPCODES) {
            NANO_SIGNAL(RXSIGNAL_UNKNOWN_INSTRUCTION, "Unknown opcode");
        }
        d = &rxnano_op_table[op];

        if (((hdr >> 10u) & 3u) == 3u) {
            uint16_t esc;
            if (d->arity < 4u || (hdr >> 12u) != 0u || (uint32_t)(pc_ptr - code) >= mod->code_hw_len) {
                NANO_PANIC(RXSIGNAL_RXBIN_CORRUPTION, "Malformed RXQ9 wide-arity instruction header");
            }
            esc = *pc_ptr++;
            for (k = 0u; k < 6u; k++) wcodes[k] = (esc >> (k * 2u)) & 3u;
        } else {
            if (d->arity > 3u) {
                NANO_PANIC(RXSIGNAL_RXBIN_CORRUPTION, "Missing RXQ9 wide-arity escape halfword");
            }
            wcodes[0] = (hdr >> 10u) & 3u;
            wcodes[1] = (hdr >> 12u) & 3u;
            wcodes[2] = (hdr >> 14u) & 3u;
            wcodes[3] = 0u; wcodes[4] = 0u; wcodes[5] = 0u;
        }

        /* Table-driven zero-allocation operand pre-decode */
        for (k = 0u; k < d->arity; k++) {
            uint8_t okind = rxnano_desc_op_kind(d, k);
            unsigned int wc = wcodes[k];
            uint32_t uval = 0u;
            int64_t sval = 0;

            if (okind == OPK_I) {
                if (wc == 0u)      sval = (int64_t)(int16_t)(*pc_ptr++);
                else if (wc == 1u) sval = (int64_t)nano_fetch_i32(&pc_ptr);
                else               sval = (int64_t)nano_fetch_u64(&pc_ptr);
                raw_i[k] = sval;
                raw_u[k] = (uint32_t)sval;
                nano_val_init(&imm_val[k]);
                imm_val[k].kind = NANO_KIND_INT64;
                imm_val[k].u.i64 = sval;
                rv[k] = &imm_val[k];
            } else {
                if (wc == 0u)      uval = (uint32_t)(*pc_ptr++);
                else if (wc == 1u) uval = (uint32_t)nano_fetch_i32(&pc_ptr);
                else               uval = (uint32_t)nano_fetch_u64(&pc_ptr);
                raw_u[k] = uval;
                raw_i[k] = (int64_t)uval;

                switch (okind) {
                    case OPK_R:
                        if (uval >= frame->total_regs) {
                            NANO_PANIC(RXSIGNAL_RXBIN_CORRUPTION, "Register index out of frame bounds");
                        }
                        rv[k] = frame->locals[uval];
                        break;
                    case OPK_C:
                        nano_val_init(&imm_val[k]);
                        imm_val[k].kind = NANO_KIND_INT64;
                        imm_val[k].u.i64 = (int64_t)(uval & 0xFFu);
                        rv[k] = &imm_val[k];
                        break;
                    case OPK_S:
                    case OPK_D: {
                        const char *sp = NULL;
                        uint32_t sl = 0u;
                        int is_asc = 0;
                        if (!nano_rxc9_get_str(mod, uval, okind == OPK_D, &sp, &sl, &is_asc)) {
                            NANO_PANIC(RXSIGNAL_RXBIN_CORRUPTION, "String pool index out of bounds");
                        }
                        nano_val_init(&imm_val[k]);
                        imm_val[k].kind = NANO_KIND_CSTR;
                        imm_val[k].status = is_asc ? NANO_PRIV_ASCII : 0u;
                        imm_val[k].u.cstr.ptr = sp;
                        imm_val[k].u.cstr.len = sl;
                        rv[k] = &imm_val[k];
                        break;
                    }
                    case OPK_F: {
                        double fv = 0.0;
                        if (!nano_rxc9_get_float(mod, uval, &fv)) {
                            NANO_PANIC(RXSIGNAL_RXBIN_CORRUPTION, "Float pool index out of bounds");
                        }
                        nano_val_init(&imm_val[k]);
                        imm_val[k].kind = NANO_KIND_FLOAT64;
                        imm_val[k].u.f64 = fv;
                        rv[k] = &imm_val[k];
                        break;
                    }
                    default:
                        rv[k] = NULL;
                        break;
                }
            }
        }

        /* Execute parameterized semantic handler */
        switch ((enum rxnano_sem_op)d->sem_op) {
            case SEM_NOP:
                if (d->subop == 2u) {
                    NANO_SIGNAL(RXSIGNAL_UNKNOWN_INSTRUCTION, "Unknown instruction");
                }
                break;

            case SEM_LOAD:
                if (d->subop == 0u) {
                    uint8_t ok1 = rxnano_desc_op_kind(d, 1u);
                    if (ok1 == OPK_I) {
                        nano_set_int_or_bin_cursor(vm, rv[0], rv[1]->u.i64);
                    } else if (ok1 == OPK_C) {
                        nano_set_int(vm, rv[0], rv[1]->u.i64);
                    } else if (ok1 == OPK_F) {
                        nano_set_float(vm, rv[0], rv[1]->u.f64);
                    } else if (ok1 == OPK_S) {
                        nano_set_cstr(vm, rv[0], rv[1]->u.cstr.ptr, rv[1]->u.cstr.len,
                                      (rv[1]->status & NANO_PRIV_ASCII) != 0u);
                    } else {
                        if (nano_val_copy(vm, rv[0], rv[1]) != RXNANO_OK) NANO_OOM();
                    }
                } else if (d->subop == 1u) {
                    /* LOAD_REG_BINARY */
                    const unsigned char *bp;
                    size_t bl;
                    nano_op_bin_view(mod, OPK_B, NULL, raw_u[1], &bp, &bl);
                    if (nano_set_bin(vm, rv[0], bp, bl) != RXNANO_OK) NANO_OOM();
                } else if (d->subop == 2u) {
                    /* MOVE_REG_REG */
                    nano_val_move(vm, rv[0], rv[1]);
                } else {
                    /* LOAD_REG_DECIMAL: round to context precision, whole-register kill */
                    int dsig = 0;
                    const char *sp;
                    size_t sl;
                    nano_get_str_view(rv[1], &sp, &sl, NULL);
                    nano_val_reset_whole(vm, rv[0]);
                    if (nano_dec_from_cstr(vm, rv[0], sp, sl, &frame->num_ctx, 1, &dsig) != RXNANO_OK)
                        NANO_OOM();
                    if (dsig) NANO_SIGNAL(dsig, NULL);
                }
                break;

            case SEM_FACET_COPY:
                if (d->subop == 0u) {
                    nano_set_int_or_bin_cursor(vm, rv[0], nano_get_int(rv[1]));
                } else if (d->subop == 1u) {
                    nano_set_float(vm, rv[0], nano_get_float(rv[1]));
                } else if (d->subop == 2u) {
                    const char *sp; size_t sl; int asc;
                    nano_get_str_view(rv[1], &sp, &sl, &asc);
                    if (rv[1]->kind == NANO_KIND_CSTR) {
                        nano_set_cstr(vm, rv[0], sp, (uint32_t)sl, asc);
                    } else {
                        if (nano_set_str(vm, rv[0], sp, sl) != RXNANO_OK) NANO_OOM();
                    }
                } else if (d->subop == 3u) {
                    if (nano_dec_copy(vm, rv[0], rv[1]) != RXNANO_OK) NANO_OOM();
                } else {
                    const unsigned char *bp; size_t bl;
                    nano_get_bin_view(rv[1], &bp, &bl);
                    if (nano_set_bin(vm, rv[0], bp, bl) != RXNANO_OK) NANO_OOM();
                }
                break;

            case SEM_CLEAR:
                nano_val_clear(vm, rv[0]);
                break;

            case SEM_IALU: {
                int64_t a = nano_get_int(rv[1]);
                int64_t b = nano_get_int(rv[2]);
                int64_t r = 0;
                int ok = 1;
                switch (d->subop) {
                    case SUB_ALU_ADD:
                        ok = nano_iadd_chk(a, b, &r);
                        nano_set_int(vm, rv[0], r);
                        if (!ok) NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                        break;
                    case SUB_ALU_SUB:
                        ok = nano_isub_chk(a, b, &r);
                        nano_set_int(vm, rv[0], r);
                        if (!ok) NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                        break;
                    case SUB_ALU_MUL:
                        ok = nano_imul_chk(a, b, &r);
                        nano_set_int(vm, rv[0], r);
                        if (!ok) NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                        break;
                    case SUB_ALU_DIV:
                        if (b == 0) NANO_SIGNAL(RXSIGNAL_DIVISION_BY_ZERO, NULL);
                        if (a == (-INT64_C(9223372036854775807) - 1) && b == -1) {
                            nano_set_int(vm, rv[0], a);
                            NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                        }
                        nano_set_int(vm, rv[0], a / b);
                        break;
                    case SUB_ALU_MOD:
                        if (b == 0) NANO_SIGNAL(RXSIGNAL_DIVISION_BY_ZERO, NULL);
                        if (a == (-INT64_C(9223372036854775807) - 1) && b == -1)
                            nano_set_int(vm, rv[0], 0);
                        else
                            nano_set_int(vm, rv[0], a % b);
                        break;
                    case SUB_ALU_POW: {
                        int prc = nano_ipow_chk(a, b, &r);
                        if (prc < 0) NANO_SIGNAL(RXSIGNAL_DIVISION_BY_ZERO, NULL);
                        nano_set_int(vm, rv[0], r);
                        if (prc == 0) NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                        break;
                    }
                    default: break;
                }
                break;
            }

            case SEM_IALUW: {
                uint64_t ua = (uint64_t)nano_get_int(rv[1]);
                uint64_t ub = (uint64_t)nano_get_int(rv[2]);
                uint64_t ur = (d->subop == SUB_ALU_ADD) ? (ua + ub)
                            : ((d->subop == SUB_ALU_SUB) ? (ua - ub) : (ua * ub));
                nano_set_int(vm, rv[0], (int64_t)ur);
                break;
            }

            case SEM_IINCDEC: {
                nano_value *t = (d->subop <= 1u) ? rv[0] : frame->locals[(d->subop - 2u) >> 1u];
                int is_dec = (d->subop & 1u) != 0u;
                int64_t cur = nano_get_int(t), res;
                int ok = is_dec ? nano_isub_chk(cur, 1, &res) : nano_iadd_chk(cur, 1, &res);
                nano_set_int(vm, t, res);
                if (!ok) NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                break;
            }

            case SEM_IBIT: {
                int64_t a = nano_get_int(rv[1]);
                if (d->subop == SUB_BIT_NOT) {
                    nano_set_int(vm, rv[0], ~a);
                } else {
                    int64_t b = nano_get_int(rv[2]);
                    switch (d->subop) {
                        case SUB_BIT_AND: nano_set_int(vm, rv[0], a & b); break;
                        case SUB_BIT_OR:  nano_set_int(vm, rv[0], a | b); break;
                        case SUB_BIT_XOR: nano_set_int(vm, rv[0], a ^ b); break;
                        case SUB_BIT_SHL:
                            if (b < 0 || b >= 64) NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Shift count out of range");
                            nano_set_int(vm, rv[0], (int64_t)((uint64_t)a << (unsigned)b));
                            break;
                        case SUB_BIT_SHR:
                            if (b < 0 || b >= 64) NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Shift count out of range");
                            if (a < 0)
                                nano_set_int(vm, rv[0], (int64_t)(~((~(uint64_t)a) >> (unsigned)b)));
                            else
                                nano_set_int(vm, rv[0], (int64_t)((uint64_t)a >> (unsigned)b));
                            break;
                        case SUB_BIT_USHR:
                            if (b < 0 || b >= 64) NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Shift count out of range");
                            nano_set_int(vm, rv[0], (int64_t)((uint64_t)a >> (unsigned)b));
                            break;
                        case SUB_BIT_SEXT:
                            if (b < 1 || b > 64) NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Sign-extension width out of range");
                            if (b == 64) nano_set_int(vm, rv[0], a);
                            else {
                                unsigned int sh = (unsigned int)(64 - b);
                                uint64_t u = ((uint64_t)a) << sh;
                                int64_t sr = ((u & (UINT64_C(1) << 63u)) != 0u)
                                    ? (int64_t)(~((~u) >> sh))
                                    : (int64_t)(u >> sh);
                                nano_set_int(vm, rv[0], sr);
                            }
                            break;
                        default: break;
                    }
                }
                break;
            }

            case SEM_ILOGIC:
                if (d->subop == 0u) nano_set_int(vm, rv[0], (nano_get_int(rv[1]) && nano_get_int(rv[2])) ? 1 : 0);
                else if (d->subop == 1u) nano_set_int(vm, rv[0], (nano_get_int(rv[1]) || nano_get_int(rv[2])) ? 1 : 0);
                else nano_set_int(vm, rv[0], nano_get_int(rv[1]) ? 0 : 1);
                break;

            case SEM_ICMP: {
                int64_t a = nano_get_int(rv[1]), b = nano_get_int(rv[2]);
                int cmp = (a > b) ? 1 : ((a < b) ? -1 : 0);
                nano_set_int(vm, rv[0], nano_eval_rel(cmp, d->subop));
                break;
            }

            case SEM_IBR_CMP: {
                int64_t a = nano_get_int(rv[1]), b = nano_get_int(rv[2]);
                int cmp = (a > b) ? 1 : ((a < b) ? -1 : 0);
                if (nano_eval_rel(cmp, d->subop)) {
                    uint32_t tgt = raw_u[0];
                    pc_ptr = code + tgt;
                    if (tgt <= inst_pc && vm->checkpoint_armed) (void)nano_poll_checkpoint(vm);
                }
                break;
            }

            case SEM_BR: {
                uint32_t tgt = UINT32_MAX;
                if (d->subop == 0u) tgt = raw_u[0];
                else if (d->subop == 1u) { if (nano_get_int(rv[1]) != 0) tgt = raw_u[0]; }
                else if (d->subop == 2u) { if (nano_get_int(rv[1]) == 0) tgt = raw_u[0]; }
                else { tgt = (nano_get_int(rv[2]) != 0) ? raw_u[0] : raw_u[1]; }
                if (tgt != UINT32_MAX) {
                    pc_ptr = code + tgt;
                    if (tgt <= inst_pc && vm->checkpoint_armed) (void)nano_poll_checkpoint(vm);
                }
                break;
            }

            case SEM_BCT: {
                uint32_t tgt = raw_u[0];
                if (d->subop == 4u) {
                    /* BCTP_ID_REG: inc op2 (commit wrapped), select branch, then signal overflow if any */
                    int64_t res;
                    int ok = nano_iadd_chk(nano_get_int(rv[1]), 1, &res);
                    nano_set_int(vm, rv[1], res);
                    pc_ptr = code + tgt;
                    if (tgt <= inst_pc && vm->checkpoint_armed) (void)nano_poll_checkpoint(vm);
                    if (!ok) NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                } else if (d->subop == 5u || d->subop == 6u) {
                    /* BCF_ID_REG[_REG]: if op2 == 0 goto tgt else dec op2 [and inc op3] */
                    int64_t c = nano_get_int(rv[1]);
                    if (c == 0) {
                        pc_ptr = code + tgt;
                        if (tgt <= inst_pc && vm->checkpoint_armed) (void)nano_poll_checkpoint(vm);
                    } else {
                        int64_t c2, i2 = 0;
                        int ok1 = nano_isub_chk(c, 1, &c2), ok2 = 1;
                        nano_set_int(vm, rv[1], c2);
                        if (d->subop == 6u) {
                            ok2 = nano_iadd_chk(nano_get_int(rv[2]), 1, &i2);
                            nano_set_int(vm, rv[2], i2);
                        }
                        if (!ok1 || !ok2) NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                    }
                } else {
                    /* BCT (0,1): dec op2 [, inc op3]; if op2 > 0 goto tgt
                     * BCTNM (2,3): dec op2 [, inc op3]; if op2 >= 0 goto tgt */
                    int64_t c2, i2 = 0;
                    int ok1 = nano_isub_chk(nano_get_int(rv[1]), 1, &c2), ok2 = 1;
                    nano_set_int(vm, rv[1], c2);
                    if (d->subop == 1u || d->subop == 3u) {
                        ok2 = nano_iadd_chk(nano_get_int(rv[2]), 1, &i2);
                        nano_set_int(vm, rv[2], i2);
                    }
                    if (!ok1 || !ok2) NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                    if ((d->subop <= 1u) ? (c2 > 0) : (c2 >= 0)) {
                        pc_ptr = code + tgt;
                        if (tgt <= inst_pc && vm->checkpoint_armed) (void)nano_poll_checkpoint(vm);
                    }
                }
                break;
            }

            case SEM_FALU: {
                double a = nano_get_float(rv[1]), b = nano_get_float(rv[2]), r = 0.0;
                switch (d->subop) {
                    case SUB_ALU_ADD:  r = a + b; break;
                    case SUB_ALU_SUB:  r = a - b; break;
                    case SUB_ALU_MUL:  r = a * b; break;
                    case SUB_ALU_DIV:  r = a / b; break;
                    case SUB_ALU_IDIV: r = trunc(a / b); break;
                    case SUB_ALU_MOD:  r = fmod(a, b); break;
                    case SUB_ALU_POW:  r = pow(a, b); break;
                    default: break;
                }
                nano_set_float(vm, rv[0], r);
                break;
            }

            case SEM_FCMP: {
                double a = nano_get_float(rv[1]), b = nano_get_float(rv[2]);
                int res = 0;
                switch (d->subop) {
                    case SUB_CMP_EQ:  res = (a == b); break;
                    case SUB_CMP_NE:  res = (a != b); break;
                    case SUB_CMP_GT:  res = (a > b);  break;
                    case SUB_CMP_GTE: res = (a >= b); break;
                    case SUB_CMP_LT:  res = (a < b);  break;
                    case SUB_CMP_LTE: res = (a <= b); break;
                    default: break;
                }
                nano_set_int(vm, rv[0], res);
                break;
            }

            case SEM_FBR_CMP: {
                double a = nano_get_float(rv[1]), b = nano_get_float(rv[2]);
                int take = (d->subop == SUB_CMP_GT) ? (a > b) : (a < b);
                if (take) {
                    uint32_t tgt = raw_u[0];
                    pc_ptr = code + tgt;
                    if (tgt <= inst_pc && vm->checkpoint_armed) (void)nano_poll_checkpoint(vm);
                }
                break;
            }

            case SEM_FEXTR: {
                nano_value dv;
                int dsig = 0;
                nano_val_init(&dv);
                if (nano_dec_from_double(vm, &dv, nano_get_float(rv[2]), &frame->num_ctx) != RXNANO_OK)
                    NANO_OOM();
                if (nano_dec_extract(vm, rv[0], rv[1], &dv, &frame->num_ctx, &dsig) != RXNANO_OK) {
                    nano_val_clear(vm, &dv);
                    NANO_OOM();
                }
                nano_val_clear(vm, &dv);
                if (dsig) NANO_SIGNAL(dsig, NULL);
                break;
            }

            case SEM_DALU: {
                int dsig = 0, rc = RXNANO_OK;
                switch (d->subop) {
                    case SUB_ALU_ADD:  rc = nano_dec_add_sub(vm, rv[0], rv[1], rv[2], 0, &frame->num_ctx, &dsig); break;
                    case SUB_ALU_SUB:  rc = nano_dec_add_sub(vm, rv[0], rv[1], rv[2], 1, &frame->num_ctx, &dsig); break;
                    case SUB_ALU_MUL:  rc = nano_dec_mul(vm, rv[0], rv[1], rv[2], &frame->num_ctx, &dsig); break;
                    case SUB_ALU_DIV:  rc = nano_dec_div(vm, rv[0], rv[1], rv[2], 0, &frame->num_ctx, &dsig); break;
                    case SUB_ALU_IDIV: rc = nano_dec_div(vm, rv[0], rv[1], rv[2], 1, &frame->num_ctx, &dsig); break;
                    case SUB_ALU_MOD:  rc = nano_dec_div(vm, rv[0], rv[1], rv[2], 2, &frame->num_ctx, &dsig); break;
                    case SUB_ALU_POW:  rc = nano_dec_pow(vm, rv[0], rv[1], rv[2], &frame->num_ctx, &dsig); break;
                    default: break;
                }
                if (rc != RXNANO_OK) NANO_OOM();
                if (dsig) NANO_SIGNAL(dsig, NULL);
                break;
            }

            case SEM_DCMP: {
                int cmp = 0, dsig = 0, res = 0;
                if (nano_dec_compare(vm, rv[1], rv[2], &frame->num_ctx, &cmp, &dsig) != RXNANO_OK)
                    NANO_OOM();
                if (cmp == -2) res = (d->subop == SUB_CMP_NE) ? 1 : 0;
                else res = nano_eval_rel(cmp, d->subop);
                nano_set_int(vm, rv[0], res);
                if (dsig) NANO_SIGNAL(dsig, NULL);
                break;
            }

            case SEM_DBR_CMP: {
                int cmp = 0, dsig = 0;
                if (nano_dec_compare(vm, rv[1], rv[2], &frame->num_ctx, &cmp, &dsig) != RXNANO_OK)
                    NANO_OOM();
                if (dsig) NANO_SIGNAL(dsig, NULL);
                if (cmp != -2 && nano_eval_rel(cmp, d->subop)) {
                    uint32_t tgt = raw_u[0];
                    pc_ptr = code + tgt;
                    if (tgt <= inst_pc && vm->checkpoint_armed) (void)nano_poll_checkpoint(vm);
                }
                break;
            }

            case SEM_DEXTR: {
                int dsig = 0;
                if (nano_dec_extract(vm, rv[0], rv[1], rv[2], &frame->num_ctx, &dsig) != RXNANO_OK)
                    NANO_OOM();
                if (dsig) NANO_SIGNAL(dsig, NULL);
                break;
            }

            case SEM_CONV_2OP: {
                nano_value *v_dst = rv[0];
                nano_value *v_src = rv[1];
                switch (d->subop) {
                    case CV_BTOI: {
                        int64_t iv = nano_get_int(v_src) ? 1 : 0;
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_int(vm, v_dst, iv);
                        break;
                    }
                    case CV_BTOF: {
                        double fv = nano_get_int(v_src) ? 1.0 : 0.0;
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_float(vm, v_dst, fv);
                        break;
                    }
                    case CV_BTOS: {
                        const char *bs = nano_get_int(v_src) ? "1" : "0";
                        nano_val_reset_whole(vm, v_dst);
                        if (nano_set_str(vm, v_dst, bs, 1u) != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    case CV_BTOD: {
                        int64_t iv = nano_get_int(v_src) ? 1 : 0;
                        nano_val_reset_whole(vm, v_dst);
                        if (nano_dec_from_int64(vm, v_dst, iv, &frame->num_ctx) != RXNANO_OK)
                            NANO_OOM();
                        break;
                    }
                    case CV_ITOS: {
                        char ibuf[32];
                        int64_t iv = nano_get_int(v_src);
                        uint64_t uval = (iv < 0) ? (UINT64_C(0) - (uint64_t)iv) : (uint64_t)iv;
                        int nd = 0;
                        uint64_t t = uval;
                        do { nd++; t /= 10u; } while (t > 0u);
                        if (frame->num_ctx.digits >= 19 || frame->num_ctx.digits >= nd) {
                            int n = snprintf(ibuf, sizeof(ibuf), "%lld", (long long)iv);
                            nano_val_reset_whole(vm, v_dst);
                            if (nano_set_str(vm, v_dst, ibuf, (size_t)n) != RXNANO_OK)
                                NANO_OOM();
                        } else {
                            nano_value dv;
                            char sbuf[64], *hbuf = NULL;
                            size_t slen = 0u;
                            int rc;
                            nano_val_init(&dv);
                            if (nano_dec_from_int64(vm, &dv, iv, &frame->num_ctx) != RXNANO_OK ||
                                nano_dec_to_str(vm, &dv, &frame->num_ctx, sbuf, sizeof(sbuf), &hbuf, &slen) != RXNANO_OK) {
                                nano_val_clear(vm, &dv); NANO_OOM();
                            }
                            nano_val_clear(vm, &dv);
                            nano_val_reset_whole(vm, v_dst);
                            rc = nano_set_str(vm, v_dst, hbuf ? hbuf : sbuf, slen);
                            if (hbuf) nano_free(vm, hbuf);
                            if (rc != RXNANO_OK) NANO_OOM();
                        }
                        break;
                    }
                    case CV_FTOS: {
                        nano_value dv;
                        char sbuf[80], *hbuf = NULL;
                        size_t slen = 0u;
                        double fv = nano_get_float(v_src);
                        int rc;
                        nano_val_init(&dv);
                        if (nano_dec_from_double(vm, &dv, fv, &frame->num_ctx) != RXNANO_OK ||
                            nano_dec_to_str(vm, &dv, &frame->num_ctx, sbuf, sizeof(sbuf), &hbuf, &slen) != RXNANO_OK) {
                            nano_val_clear(vm, &dv); NANO_OOM();
                        }
                        nano_val_clear(vm, &dv);
                        nano_val_reset_whole(vm, v_dst);
                        rc = nano_set_str(vm, v_dst, hbuf ? hbuf : sbuf, slen);
                        if (hbuf) nano_free(vm, hbuf);
                        if (rc != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    case CV_DTOS: {
                        char sbuf[128], *hbuf = NULL;
                        size_t slen = 0u;
                        int rc;
                        if (nano_dec_to_str(vm, v_src, &frame->num_ctx, sbuf, sizeof(sbuf), &hbuf, &slen) != RXNANO_OK)
                            NANO_OOM();
                        nano_val_reset_whole(vm, v_dst);
                        rc = nano_set_str(vm, v_dst, hbuf ? hbuf : sbuf, slen);
                        if (hbuf) nano_free(vm, hbuf);
                        if (rc != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    case CV_ITOF: {
                        double fv = (double)nano_get_int(v_src);
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_float(vm, v_dst, fv);
                        break;
                    }
                    case CV_FTOI: {
                        double fv = nano_get_float(v_src);
                        double fl;
                        int64_t iv;
                        if (isnan(fv) || isinf(fv) || fv < -9223372036854775808.0 || fv >= 9223372036854775808.0) {
                            nano_val_reset_whole(vm, v_dst);
                            nano_set_int(vm, v_dst, 0);
                            NANO_SIGNAL(RXSIGNAL_CONVERSION_ERROR, "Float out of integer range");
                        }
                        fl = floor(fv);
                        iv = (int64_t)fl;
                        if (fv - fl > 0.5) iv++;
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_int(vm, v_dst, iv);
                        if (fv != (double)iv)
                            NANO_SIGNAL(RXSIGNAL_CONVERSION_ERROR, "Float is not an exact integer");
                        break;
                    }
                    case CV_DTOI: {
                        int64_t iv = 0;
                        int dsig = 0;
                        if (nano_dec_to_int64(vm, v_src, &frame->num_ctx, &iv, &dsig) != RXNANO_OK) NANO_OOM();
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_int(vm, v_dst, iv);
                        if (dsig) NANO_SIGNAL(dsig, NULL);
                        break;
                    }
                    case CV_FTOB: {
                        int64_t iv = nano_get_float(v_src) != 0.0 ? 1 : 0;
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_int(vm, v_dst, iv);
                        break;
                    }
                    case CV_DTOB: {
                        nano_value zv;
                        int cmp = 0, dsig = 0;
                        int64_t iv;
                        nano_val_init(&zv);
                        zv.kind = NANO_KIND_DEC_INLINE;
                        zv.dec_meta = 1u;
                        zv.meta_i16 = 0;
                        zv.u.dec_u64 = 0u;
                        if (nano_dec_compare(vm, v_src, &zv, &frame->num_ctx, &cmp, &dsig) != RXNANO_OK) NANO_OOM();
                        iv = cmp != 0 ? 1 : 0;
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_int(vm, v_dst, iv);
                        if (dsig) NANO_SIGNAL(dsig, NULL);
                        break;
                    }
                    case CV_ITOB: {
                        int64_t iv = nano_get_int(v_src) != 0 ? 1 : 0;
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_int(vm, v_dst, iv);
                        break;
                    }
                    case CV_STOB: {
                        const char *sp; size_t sl;
                        int64_t iv;
                        nano_get_str_view(v_src, &sp, &sl, NULL);
                        iv = (sl == 1u && sp[0] == '1') ? 1 : 0;
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_int(vm, v_dst, iv);
                        break;
                    }
                    case CV_STOF: {
                        const char *sp; size_t sl;
                        char lbuf[96], *buf, *endp;
                        const char *trim_p;
                        double fv;
                        int want_inf = 0;
                        nano_get_str_view(v_src, &sp, &sl, NULL);
                        if (sl == 0u) NANO_SIGNAL(RXSIGNAL_CONVERSION_ERROR, "Invalid float string");
                        buf = (sl + 1u <= sizeof(lbuf)) ? lbuf : (char *)nano_alloc(vm, sl + 1u);
                        if (!buf) NANO_OOM();
                        memcpy(buf, sp, sl); buf[sl] = '\0';
                        trim_p = buf;
                        while (*trim_p && nano_is_space((unsigned char)*trim_p)) trim_p++;
                        if (*trim_p == '+' || *trim_p == '-') trim_p++;
                        if ((trim_p[0] == 'i' || trim_p[0] == 'I') &&
                            (trim_p[1] == 'n' || trim_p[1] == 'N') &&
                            (trim_p[2] == 'f' || trim_p[2] == 'F')) want_inf = 1;
                        endp = buf;
                        fv = strtod(buf, &endp);
                        while (*endp && nano_is_space((unsigned char)*endp)) endp++;
                        if (endp == buf || *endp != '\0' || (!want_inf && isinf(fv))) {
                            if (buf != lbuf) nano_free(vm, buf);
                            NANO_SIGNAL(RXSIGNAL_CONVERSION_ERROR, "Invalid float string");
                        }
                        if (buf != lbuf) nano_free(vm, buf);
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_float(vm, v_dst, fv);
                        break;
                    }
                    case CV_STOI: {
                        const char *sp; size_t sl;
                        nano_value dv;
                        int64_t iv = 0;
                        int dsig = 0;
                        nano_get_str_view(v_src, &sp, &sl, NULL);
                        nano_val_init(&dv);
                        if (nano_dec_from_cstr(vm, &dv, sp, sl, &frame->num_ctx, 0, &dsig) != RXNANO_OK)
                            NANO_OOM();
                        if (!dsig && nano_dec_to_int64(vm, &dv, &frame->num_ctx, &iv, &dsig) != RXNANO_OK) {
                            nano_val_clear(vm, &dv); NANO_OOM();
                        }
                        nano_val_clear(vm, &dv);
                        if (dsig) NANO_SIGNAL(RXSIGNAL_CONVERSION_ERROR, "Invalid integer string");
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_int(vm, v_dst, iv);
                        break;
                    }
                    case CV_STOD: {
                        const char *sp; size_t sl;
                        nano_value tmp;
                        int dsig = 0, rc;
                        nano_val_init(&tmp);
                        nano_get_str_view(v_src, &sp, &sl, NULL);
                        rc = nano_dec_from_cstr(vm, &tmp, sp, sl, &frame->num_ctx, 1, &dsig);
                        if (rc != RXNANO_OK) { nano_val_clear(vm, &tmp); NANO_OOM(); }
                        if (tmp.kind != NANO_KIND_NONE) {
                            nano_val_move(vm, v_dst, &tmp);
                        } else {
                            nano_val_clear(vm, &tmp);
                        }
                        if (dsig) NANO_SIGNAL(dsig, NULL);
                        break;
                    }
                    case CV_ITOD: {
                        int64_t iv = nano_get_int(v_src);
                        nano_val_reset_whole(vm, v_dst);
                        if (nano_dec_from_int64(vm, v_dst, iv, &frame->num_ctx) != RXNANO_OK)
                            NANO_OOM();
                        break;
                    }
                    case CV_FTOD: {
                        double fv = nano_get_float(v_src);
                        nano_val_reset_whole(vm, v_dst);
                        if (nano_dec_from_double(vm, v_dst, fv, &frame->num_ctx) != RXNANO_OK)
                            NANO_OOM();
                        break;
                    }
                    case CV_DTOF: {
                        double fv = 0.0;
                        int dsig = 0;
                        if (nano_dec_to_double(vm, v_src, &fv, &dsig) != RXNANO_OK) NANO_OOM();
                        nano_val_reset_whole(vm, v_dst);
                        nano_set_float(vm, v_dst, fv);
                        if (dsig) NANO_SIGNAL(dsig, NULL);
                        break;
                    }
                    case CV_STOBIN: {
                        const char *sp; size_t sl;
                        char *tmp;
                        int rc;
                        nano_get_str_view(v_src, &sp, &sl, NULL);
                        tmp = nano_strdup_len(vm, sp, sl);
                        if (!tmp) NANO_OOM();
                        nano_val_reset_whole(vm, v_dst);
                        rc = nano_set_bin(vm, v_dst, tmp, sl);
                        nano_free(vm, tmp);
                        if (rc != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    case CV_BINTOS: {
                        const unsigned char *bp; size_t bl;
                        size_t chars = 0u;
                        char *tmp;
                        int rc;
                        nano_get_bin_view(v_src, &bp, &bl);
                        if (!nano_utf8_validate((const char *)bp, bl, &chars))
                            NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 in BINTOS");
                        tmp = nano_strdup_len(vm, (const char *)bp, bl);
                        if (!tmp) NANO_OOM();
                        nano_val_reset_whole(vm, v_dst);
                        rc = nano_set_str(vm, v_dst, tmp, bl);
                        nano_free(vm, tmp);
                        if (rc != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    default: break;
                }
                break;
            }

            case SEM_NUMCTX_SET: {
                if (d->subop == 5u || d->subop == 6u) {
                    /* NUMSCI / NUMENG digits=op1, case=op2, std=op3:
                     * Validate all three operands before mutating context. */
                    if (raw_i[0] < 5)
                        NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Digits must be greater than 4");
                    if (raw_i[1] < 1 || raw_i[1] > 2)
                        NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Case must be 1 (lower) or 2 (upper)");
                    if (raw_i[2] < 1 || raw_i[2] > 2)
                        NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Standard must be 1 (common) or 2 (classic)");
                    frame->num_ctx.form = (d->subop == 5u) ? NANO_NUM_FORM_SCI : NANO_NUM_FORM_ENG;
                    frame->num_ctx.digits = (int32_t)raw_i[0];
                    frame->num_ctx.fuzz = 0;
                    frame->num_ctx.casetype = (uint8_t)raw_i[1];
                    frame->num_ctx.standard = (uint8_t)raw_i[2];
                } else {
                    int64_t v = nano_get_int(rv[0]);
                    switch (d->subop) {
                        case 0u:
                            if (v < 1)
                                NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Digits must be greater than 0");
                            frame->num_ctx.digits = (int32_t)v;
                            break;
                        case 1u:
                            if (v < 0)
                                NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Fuzz must be zero or greater");
                            frame->num_ctx.fuzz = (int16_t)v;
                            break;
                        case 2u:
                            if (v != 1 && v != 2) NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, "Invalid NUMERIC FORM");
                            frame->num_ctx.form = (uint8_t)v;
                            break;
                        case 3u:
                            if (v != 1 && v != 2) NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, "Invalid NUMERIC CASE");
                            frame->num_ctx.casetype = (uint8_t)v;
                            break;
                        case 4u:
                            if (v != 1 && v != 2) NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, "Invalid NUMERIC STANDARD");
                            frame->num_ctx.standard = (uint8_t)v;
                            break;
                        default: break;
                    }
                }
                break;
            }

            case SEM_NUMCTX_GET:
                switch (d->subop) {
                    case 0u: nano_set_int(vm, rv[0], frame->num_ctx.digits); break;
                    case 1u: nano_set_int(vm, rv[0], frame->num_ctx.fuzz); break;
                    case 2u: nano_set_int(vm, rv[0], frame->num_ctx.form); break;
                    case 3u: nano_set_int(vm, rv[0], frame->num_ctx.casetype); break;
                    case 4u: nano_set_int(vm, rv[0], frame->num_ctx.standard); break;
                    default: break;
                }
                break;

            case SEM_SCMP: {
                const char *sa, *sb;
                size_t la, lb;
                int cmp;
                nano_get_str_view(rv[1], &sa, &la, NULL);
                nano_get_str_view(rv[2], &sb, &lb, NULL);
                if (d->subop == SUB_CMP_RSEQ) {
                    /* Right-trimmed space-padded equality */
                    while (la > 0u && sa[la - 1u] == ' ') la--;
                    while (lb > 0u && sb[lb - 1u] == ' ') lb--;
                    cmp = (la == lb && (la == 0u || memcmp(sa, sb, la) == 0)) ? 0 : 1;
                } else {
                    size_t m = (la < lb) ? la : lb;
                    int mc = m ? memcmp(sa, sb, m) : 0;
                    if (mc != 0) cmp = (mc > 0) ? 1 : -1;
                    else cmp = (la > lb) ? 1 : ((la < lb) ? -1 : 0);
                }
                nano_set_int(vm, rv[0], nano_eval_rel(cmp, d->subop));
                break;
            }

            case SEM_RCMP: {
                int cmp = 0;
                if (nano_rexx_loose_compare(vm, rv[1], rv[2], &frame->num_ctx, &cmp) != RXNANO_OK)
                    NANO_OOM();
                nano_set_int(vm, rv[0], nano_eval_rel(cmp, d->subop));
                break;
            }

            case SEM_SCONCAT: {
                if (d->subop == 2u || d->subop == 3u) {
                    /* APPEND (2), SAPPEND (3): amortized O(1) geometric growth */
                    const char *sb;
                    size_t lb;
                    nano_get_str_view(rv[1], &sb, &lb, NULL);
                    if (nano_append_str_bytes(vm, rv[0], (d->subop == 3u), sb, lb) != RXNANO_OK)
                        NANO_OOM();
                } else if (d->subop <= 1u) {
                    /* CONCAT (0), SCONCAT (1) */
                    const char *sa, *sb;
                    size_t la, lb, sp = (d->subop & 1u) ? 1u : 0u, tot;
                    char *buf;
                    int s_rc;
                    nano_get_str_view(rv[1], &sa, &la, NULL);
                    nano_get_str_view(rv[2], &sb, &lb, NULL);
                    tot = la + sp + lb;
                    buf = (char *)nano_alloc(vm, tot + 1u);
                    if (!buf) NANO_OOM();
                    if (la) memcpy(buf, sa, la);
                    if (sp) buf[la] = ' ';
                    if (lb) memcpy(buf + la + sp, sb, lb);
                    buf[tot] = '\0';
                    s_rc = nano_set_str(vm, rv[0], buf, tot);
                    nano_free(vm, buf);
                    if (s_rc != RXNANO_OK) NANO_OOM();
                } else if (d->subop == 4u) {
                    /* APPENDCHAR */
                    char cp_buf[4];
                    int64_t cp = nano_get_int(rv[1]);
                    size_t clen = nano_utf8_encode_cp((uint32_t)cp, cp_buf);
                    if (clen == 0u) NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid Unicode scalar");
                    if (nano_append_str_bytes(vm, rv[0], 0, cp_buf, clen) != RXNANO_OK)
                        NANO_OOM();
                } else {
                    /* CONCCHAR r1, r2, r3 (ISA-1.0-STEP07 terminal panic on out-of-range!) */
                    const char *s2;
                    size_t l2, bpos, clen, nchars = 0u;
                    int64_t idx = nano_get_int(rv[2]);
                    uint32_t cp;
                    char cp_buf[4];
                    if (!nano_utf8_val_chars(vm, rv[1], &nchars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    if (idx < 0 || (uint64_t)idx >= (uint64_t)nchars)
                        NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "CONCCHAR character index out of range");
                    nano_get_str_view(rv[1], &s2, &l2, NULL);
                    bpos = nano_utf8_val_char_to_byte(vm, rv[1], (size_t)idx);
                    cp = nano_utf8_decode_at(s2, l2, &bpos);
                    clen = nano_utf8_encode_cp(cp, cp_buf);
                    if (nano_append_str_bytes(vm, rv[0], 0, cp_buf, clen) != RXNANO_OK)
                        NANO_OOM();
                }
                break;
            }

            case SEM_STRIM: {
                const char *s; size_t l; int asc;
                if (d->subop == 5u) {
                    /* SUBSTCUT r1, r2 */
                    int64_t keep = nano_get_int(rv[1]);
                    size_t bcut;
                    char *tmp;
                    nano_get_str_view(rv[0], &s, &l, &asc);
                    bcut = (keep <= 0) ? 0u : nano_utf8_val_char_to_byte(vm, rv[0], (size_t)keep);
                    tmp = nano_strdup_len(vm, s, bcut);
                    if (!tmp) NANO_OOM();
                    if (nano_set_str(vm, rv[0], tmp, bcut) != RXNANO_OK) {
                        nano_free(vm, tmp); NANO_OOM();
                    }
                    nano_free(vm, tmp);
                } else if (d->subop == 4u) {
                    /* TRUNC r1, r2, r3 */
                    int64_t keep = nano_get_int(rv[2]);
                    size_t bcut;
                    char *tmp;
                    nano_get_str_view(rv[1], &s, &l, &asc);
                    bcut = (keep <= 0) ? 0u : nano_utf8_val_char_to_byte(vm, rv[1], (size_t)keep);
                    tmp = nano_strdup_len(vm, s, bcut);
                    if (!tmp) NANO_OOM();
                    if (nano_set_str(vm, rv[0], tmp, bcut) != RXNANO_OK) {
                        nano_free(vm, tmp); NANO_OOM();
                    }
                    nano_free(vm, tmp);
                } else {
                    char tch = ' ';
                    size_t st = 0u, en;
                    char *tmp;
                    nano_get_str_view(rv[1], &s, &l, &asc);
                    en = l;
                    if (d->subop == 2u || d->subop == 3u) {
                        const char *ts; size_t tl;
                        nano_get_str_view(rv[2], &ts, &tl, NULL);
                        if (tl == 0u) {
                            tmp = nano_strdup_len(vm, s, l);
                            if (!tmp) NANO_OOM();
                            if (nano_set_str(vm, rv[0], tmp, l) != RXNANO_OK) { nano_free(vm, tmp); NANO_OOM(); }
                            nano_free(vm, tmp);
                            break;
                        }
                        tch = ts[0];
                    }
                    if (d->subop == 0u || d->subop == 2u) {
                        while (st < en && s[st] == tch) st++;
                    } else {
                        while (en > st && s[en - 1u] == tch) en--;
                    }
                    tmp = nano_strdup_len(vm, s + st, en - st);
                    if (!tmp) NANO_OOM();
                    if (nano_set_str(vm, rv[0], tmp, en - st) != RXNANO_OK) {
                        nano_free(vm, tmp); NANO_OOM();
                    }
                    nano_free(vm, tmp);
                }
                break;
            }

            case SEM_SINFO: {
                if (d->subop == 0u) {
                    /* STRLEN */
                    size_t chars = 0u;
                    if (!nano_utf8_val_chars(vm, rv[1], &chars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    nano_set_int(vm, rv[0], (int64_t)chars);
                } else if (d->subop == 1u) {
                    /* STRCHAR (0-based char index -> catchable OUT_OF_RANGE) */
                    const char *s; size_t l, chars = 0u, bpos;
                    int64_t idx = nano_get_int(rv[2]);
                    if (!nano_utf8_val_chars(vm, rv[1], &chars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    if (idx < 0 || (uint64_t)idx >= (uint64_t)chars)
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                    nano_get_str_view(rv[1], &s, &l, NULL);
                    bpos = nano_utf8_val_char_to_byte(vm, rv[1], (size_t)idx);
                    nano_set_int(vm, rv[0], (int64_t)nano_utf8_decode_at(s, l, &bpos));
                } else if (d->subop == 2u) {
                    /* HEXCHAR (ISA-1.0-STEP07 terminal panic on out-of-range) */
                    static const char HEX[] = "0123456789ABCDEF";
                    const char *s; size_t l, chars = 0u, b0, b1, blen, j;
                    int64_t idx = nano_get_int(rv[2]);
                    char hbuf[16];
                    if (!nano_utf8_val_chars(vm, rv[1], &chars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    if (idx < 0 || (uint64_t)idx >= (uint64_t)chars)
                        NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "HEXCHAR character index out of range");
                    nano_get_str_view(rv[1], &s, &l, NULL);
                    b0 = nano_utf8_val_char_to_byte(vm, rv[1], (size_t)idx);
                    b1 = b0;
                    (void)nano_utf8_decode_at(s, l, &b1);
                    blen = b1 - b0;
                    for (j = 0u; j < blen; j++) {
                        unsigned char c = (unsigned char)s[b0 + j];
                        hbuf[j * 2u]     = HEX[c >> 4u];
                        hbuf[j * 2u + 1u]= HEX[c & 0x0Fu];
                    }
                    if (nano_set_str(vm, rv[0], hbuf, blen * 2u) != RXNANO_OK) NANO_OOM();
                } else if (d->subop == 3u) {
                    /* POSCHAR r1, r2(haystack), r3(codepoint) -> 0-based or -1 */
                    const char *s; size_t l, chars = 0u, bpos = 0u, cidx = 0u;
                    int is_asc = 0;
                    int64_t target_cp = nano_get_int(rv[2]);
                    int64_t found = -1;
                    if (!nano_utf8_val_chars(vm, rv[1], &chars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    nano_get_str_view(rv[1], &s, &l, &is_asc);
                    if (is_asc) {
                        if (target_cp >= 0 && target_cp < 0x80 && l > 0u) {
                            const char *hit = (const char *)memchr(s, (int)target_cp, l);
                            if (hit) found = (int64_t)(size_t)(hit - s);
                        }
                    } else if (target_cp >= 0 && target_cp <= 0x10FFFF) {
                        while (bpos < l) {
                            uint32_t cp = nano_utf8_decode_at(s, l, &bpos);
                            if ((int64_t)cp == target_cp) { found = (int64_t)cidx; break; }
                            cidx++;
                        }
                    }
                    nano_set_int(vm, rv[0], found);
                } else if (d->subop == 4u) {
                    /* STRPOS r1(in: 1-based start, out: 1-based pos or 0), r2(needle), r3(haystack) */
                    const char *sn, *sh; size_t ln, lh, nchars = 0u, hchars = 0u;
                    int64_t start1 = nano_get_int(rv[0]);
                    if (!nano_utf8_val_chars(vm, rv[1], &nchars) ||
                        !nano_utf8_val_chars(vm, rv[2], &hchars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    nano_get_str_view(rv[1], &sn, &ln, NULL);
                    nano_get_str_view(rv[2], &sh, &lh, NULL);
                    if (start1 <= 0 || (uint64_t)(start1 - 1) >= (uint64_t)hchars) {
                        nano_set_int(vm, rv[0], 0);
                    } else {
                        size_t sb = nano_utf8_val_char_to_byte(vm, rv[2], (size_t)(start1 - 1));
                        const char *hit = NULL;
                        if (ln == 0u) hit = sh + sb;
                        else if (ln <= lh - sb) {
                            const char *cur = sh + sb, *last = sh + lh - ln;
                            while (cur <= last) {
                                const char *m = (const char *)memchr(cur, (unsigned char)sn[0], (size_t)(last - cur + 1));
                                if (!m) break;
                                if (memcmp(m, sn, ln) == 0) { hit = m; break; }
                                cur = m + 1;
                            }
                        }
                        if (!hit) nano_set_int(vm, rv[0], 0);
                        else {
                            size_t coff = nano_utf8_val_byte_to_char(vm, rv[2], (size_t)(hit - sh));
                            nano_set_int(vm, rv[0], (int64_t)(coff + 1u));
                        }
                    }
                } else if (d->subop == 5u || d->subop == 6u) {
                    /* FNDBLNK (5) / FNDNBLNK (6): >=0 forward from op3, <0 backward from min(-op3, chars-1) */
                    const char *s; size_t l, chars = 0u, bpos, cidx;
                    int want_blank = (d->subop == 5u);
                    int64_t start0 = nano_get_int(rv[2]), found;
                    if (!nano_utf8_val_chars(vm, rv[1], &chars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    nano_get_str_view(rv[1], &s, &l, NULL);
                    found = (chars == 0u) ? -1 : -(int64_t)chars;
                    if (start0 >= 0) {
                        if ((uint64_t)start0 < (uint64_t)chars) {
                            cidx = (size_t)start0;
                            bpos = nano_utf8_val_char_to_byte(vm, rv[1], cidx);
                            while (bpos < l) {
                                uint32_t cp = nano_utf8_decode_at(s, l, &bpos);
                                if (nano_is_unicode_blank(cp) == want_blank) { found = (int64_t)cidx; break; }
                                cidx++;
                            }
                        }
                    } else {
                        int64_t cur = (start0 == (-INT64_C(9223372036854775807) - 1))
                                      ? (int64_t)chars - 1 : -start0;
                        if (cur >= (int64_t)chars) cur = (int64_t)chars - 1;
                        found = -1;
                        for (; cur >= 0; cur--) {
                            size_t bp = nano_utf8_val_char_to_byte(vm, rv[1], (size_t)cur);
                            uint32_t cp = nano_utf8_decode_at(s, l, &bp);
                            if (nano_is_unicode_blank(cp) == want_blank) { found = cur; break; }
                        }
                    }
                    nano_set_int(vm, rv[0], found);
                } else {
                    /* GETBYTE r1, r2(binary or string), r3(0-based byte offset) */
                    const unsigned char *bp; size_t bl;
                    int64_t idx = nano_get_int(rv[2]);
                    nano_get_bin_view(rv[1], &bp, &bl);
                    if (bl == 0u && (rv[1]->kind == NANO_KIND_CSTR || rv[1]->kind == NANO_KIND_STR)) {
                        const char *sp; nano_get_str_view(rv[1], &sp, &bl, NULL);
                        bp = (const unsigned char *)sp;
                    }
                    if (idx < 0 || (uint64_t)idx >= (uint64_t)bl)
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                    nano_set_int(vm, rv[0], (int64_t)bp[idx]);
                }
                break;
            }

            case SEM_STRANS: {
                if (d->subop == 0u || d->subop == 1u) {
                    /* STRLOWER (0) / STRUPPER (1) */
                    const char *s; size_t l, chars = 0u, bpos = 0u, out_len = 0u;
                    char *out_buf;
                    nano_get_str_view(rv[1], &s, &l, NULL);
                    if (!nano_utf8_validate(s, l, &chars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    out_buf = (char *)nano_alloc(vm, l * 2u + 4u);
                    if (!out_buf) NANO_OOM();
                    while (bpos < l) {
                        uint32_t cp = nano_utf8_decode_at(s, l, &bpos);
                        uint32_t mp = (d->subop == 0u) ? nano_cp_tolower(cp) : nano_cp_toupper(cp);
                        out_len += nano_utf8_encode_cp(mp, out_buf + out_len);
                    }
                    if (nano_set_str(vm, rv[0], out_buf, out_len) != RXNANO_OK) {
                        nano_free(vm, out_buf); NANO_OOM();
                    }
                    nano_free(vm, out_buf);
                } else if (d->subop == 2u) {
                    /* TRANSCHAR r1(io int cp), r2(out table), r3(in table) */
                    const char *s2, *s3; size_t l2, l3, c2 = 0u, c3 = 0u, bp3 = 0u, idx = 0u;
                    int64_t val = nano_get_int(rv[0]);
                    if (!nano_utf8_val_chars(vm, rv[1], &c2) || !nano_utf8_val_chars(vm, rv[2], &c3))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    nano_get_str_view(rv[1], &s2, &l2, NULL);
                    nano_get_str_view(rv[2], &s3, &l3, NULL);
                    while (bp3 < l3) {
                        uint32_t cp = nano_utf8_decode_at(s3, l3, &bp3);
                        if ((int64_t)cp == val) {
                            size_t bp2;
                            if (idx >= c2)
                                NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "TRANSCHAR replacement table shorter than match table");
                            bp2 = nano_utf8_val_char_to_byte(vm, rv[1], idx);
                            val = (int64_t)nano_utf8_decode_at(s2, l2, &bp2);
                            break;
                        }
                        idx++;
                    }
                    nano_set_int(vm, rv[0], val);
                } else if (d->subop == 3u) {
                    /* DROPCHAR r1(append dst), r2(src), r3(drop set) */
                    const char *s1, *s2, *s3; size_t l1, l2, l3, c2 = 0u, c3 = 0u, bp2 = 0u;
                    char *buf; size_t out_len;
                    nano_get_str_view(rv[0], &s1, &l1, NULL);
                    nano_get_str_view(rv[1], &s2, &l2, NULL);
                    nano_get_str_view(rv[2], &s3, &l3, NULL);
                    if (!nano_utf8_validate(s2, l2, &c2) || !nano_utf8_validate(s3, l3, &c3))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                    buf = (char *)nano_alloc(vm, l1 + l2 + 4u);
                    if (!buf) NANO_OOM();
                    if (l1) memcpy(buf, s1, l1);
                    out_len = l1;
                    while (bp2 < l2) {
                        size_t start_b = bp2, bp3 = 0u;
                        uint32_t cp = nano_utf8_decode_at(s2, l2, &bp2);
                        int drop = 0;
                        while (bp3 < l3) {
                            if (nano_utf8_decode_at(s3, l3, &bp3) == cp) { drop = 1; break; }
                        }
                        if (!drop) {
                            memcpy(buf + out_len, s2 + start_b, bp2 - start_b);
                            out_len += (bp2 - start_b);
                        }
                    }
                    if (nano_set_str(vm, rv[0], buf, out_len) != RXNANO_OK) {
                        nano_free(vm, buf); NANO_OOM();
                    }
                    nano_free(vm, buf);
                } else {
                    /* PADSTR r1(append dst), r2(cp int), r3(count) */
                    int64_t cnt = nano_get_int(rv[2]);
                    if (cnt > 0) {
                        char cp_b[4], *buf;
                        size_t clen = nano_utf8_encode_cp((uint32_t)nano_get_int(rv[1]), cp_b);
                        const char *s1; size_t l1, i;
                        if (clen == 0u) NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid Unicode scalar");
                        nano_get_str_view(rv[0], &s1, &l1, NULL);
                        buf = (char *)nano_alloc(vm, l1 + (size_t)cnt * clen + 1u);
                        if (!buf) NANO_OOM();
                        if (l1) memcpy(buf, s1, l1);
                        for (i = 0u; i < (size_t)cnt; i++) memcpy(buf + l1 + i * clen, cp_b, clen);
                        if (nano_set_str(vm, rv[0], buf, l1 + (size_t)cnt * clen) != RXNANO_OK) {
                            nano_free(vm, buf); NANO_OOM();
                        }
                        nano_free(vm, buf);
                    }
                }
                break;
            }

            case SEM_SUBSTRING: {
                const char *s; size_t l, chars = 0u, b0, b1;
                int64_t st = nano_get_int(rv[2]), ln = nano_get_int(rv[3]);
                char *tmp;
                if (!nano_utf8_val_chars(vm, rv[1], &chars))
                    NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                nano_get_str_view(rv[1], &s, &l, NULL);
                if (ln <= 0 || st >= (int64_t)chars) {
                    if (nano_set_str(vm, rv[0], "", 0u) != RXNANO_OK) NANO_OOM();
                } else {
                    size_t c0 = (st < 0) ? 0u : (size_t)st;
                    size_t c1 = c0 + (size_t)ln;
                    if (c1 > chars) c1 = chars;
                    b0 = nano_utf8_val_char_to_byte(vm, rv[1], c0);
                    b1 = nano_utf8_val_char_to_byte(vm, rv[1], c1);
                    tmp = nano_strdup_len(vm, s + b0, b1 - b0);
                    if (!tmp) NANO_OOM();
                    if (nano_set_str(vm, rv[0], tmp, b1 - b0) != RXNANO_OK) {
                        nano_free(vm, tmp); NANO_OOM();
                    }
                    nano_free(vm, tmp);
                }
                break;
            }

            case SEM_BINFO: {
                const unsigned char *ba, *bb; size_t la, lb;
                if (d->subop == 0u) {
                    /* BLEN */
                    nano_op_bin_view(mod, rxnano_desc_op_kind(d, 1u), rv[1], raw_u[1], &ba, &la);
                    nano_set_int(vm, rv[0], (int64_t)la);
                } else if (d->subop == 1u || d->subop == 2u) {
                    /* BINEQ (1) / BINNE (2) */
                    int eq;
                    nano_get_bin_view(rv[1], &ba, &la);
                    nano_op_bin_view(mod, rxnano_desc_op_kind(d, 2u), rv[2], raw_u[2], &bb, &lb);
                    eq = (la == lb && (la == 0u || memcmp(ba, bb, la) == 0));
                    nano_set_int(vm, rv[0], (d->subop == 1u) ? eq : !eq);
                } else {
                    /* BCHECKRANGE rBin, rOff, rLen (catchable OUT_OF_RANGE) */
                    int64_t off = nano_get_int(rv[1]), len = nano_get_int(rv[2]);
                    nano_get_bin_view(rv[0], &ba, &la);
                    if (off < 0 || len < 0 || (uint64_t)off > (uint64_t)la ||
                        (uint64_t)len > (uint64_t)la - (uint64_t)off) {
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                    }
                }
                break;
            }

            case SEM_BMUT: {
                switch (d->subop) {
                    case 0u: { /* BRESIZE r1, r2 */
                        int64_t nsz = nano_get_int(rv[1]);
                        nano_bin *b;
                        if (nsz < 0) NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        b = nano_ensure_writable_bin(vm, rv[0], (size_t)nsz);
                        if (!b) NANO_OOM();
                        if ((uint32_t)nsz > b->byte_len)
                            memset(b->data + b->byte_len, 0, (size_t)((uint32_t)nsz - b->byte_len));
                        b->byte_len = (uint32_t)nsz;
                        break;
                    }
                    case 1u: { /* BCLEAR r1 */
                        nano_bin *b = nano_ensure_writable_bin(vm, rv[0], 0u);
                        if (!b) NANO_OOM();
                        b->byte_len = 0u;
                        break;
                    }
                    case 2u: { /* BFILL r1, r2 (byte) */
                        const unsigned char *bp; size_t bl;
                        int64_t bv = nano_get_int(rv[1]);
                        nano_get_bin_view(rv[0], &bp, &bl);
                        if (bv < 0 || bv > 255) NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "BFILL byte value out of range");
                        if (bl > 0u) {
                            nano_bin *b = nano_ensure_writable_bin(vm, rv[0], bl);
                            if (!b) NANO_OOM();
                            memset(b->data, (int)bv, bl);
                        }
                        break;
                    }
                    case 3u: { /* SETBYTE r1, r2(off), r3(val) */
                        const unsigned char *bp; size_t bl;
                        int64_t off = nano_get_int(rv[1]), bv = nano_get_int(rv[2]);
                        nano_bin *b;
                        nano_get_bin_view(rv[0], &bp, &bl);
                        if (off < 0 || (uint64_t)off >= (uint64_t)bl || bv < 0 || bv > 255)
                            NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        b = nano_ensure_writable_bin(vm, rv[0], bl);
                        if (!b) NANO_OOM();
                        b->data[off] = (unsigned char)bv;
                        break;
                    }
                    case 4u: { /* BCONCAT r1, r2, r3 */
                        const unsigned char *ba, *bb; size_t la, lb;
                        unsigned char *tmp;
                        nano_get_bin_view(rv[1], &ba, &la);
                        nano_get_bin_view(rv[2], &bb, &lb);
                        tmp = (unsigned char *)nano_alloc(vm, la + lb + 1u);
                        if (!tmp) NANO_OOM();
                        if (la) memcpy(tmp, ba, la);
                        if (lb) memcpy(tmp + la, bb, lb);
                        if (nano_set_bin(vm, rv[0], tmp, la + lb) != RXNANO_OK) {
                            nano_free(vm, tmp); NANO_OOM();
                        }
                        nano_free(vm, tmp);
                        break;
                    }
                    case 5u: { /* BAPPEND r1, r2 */
                        const unsigned char *ba, *bb; size_t la, lb;
                        unsigned char *tmp = NULL;
                        nano_bin *b;
                        nano_get_bin_view(rv[0], &ba, &la);
                        nano_get_bin_view(rv[1], &bb, &lb);
                        if (lb == 0u) break;
                        if (rv[0] == rv[1]) {
                            tmp = (unsigned char *)nano_alloc(vm, lb);
                            if (!tmp) NANO_OOM();
                            memcpy(tmp, bb, lb);
                            bb = tmp;
                        }
                        b = nano_ensure_writable_bin(vm, rv[0], la + lb);
                        if (!b) { if (tmp) nano_free(vm, tmp); NANO_OOM(); }
                        memcpy(b->data + la, bb, lb);
                        b->byte_len = (uint32_t)(la + lb);
                        if (tmp) nano_free(vm, tmp);
                        break;
                    }
                    case 6u: { /* BSLICE r1, r2, r3(off), r4(len) */
                        const unsigned char *ba; size_t la;
                        int64_t off = nano_get_int(rv[2]), len = nano_get_int(rv[3]);
                        unsigned char *tmp;
                        nano_get_bin_view(rv[1], &ba, &la);
                        if (off < 0 || len < 0 || (uint64_t)off > (uint64_t)la ||
                            (uint64_t)len > (uint64_t)la - (uint64_t)off)
                            NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        tmp = (unsigned char *)nano_alloc(vm, (size_t)len + 1u);
                        if (!tmp) NANO_OOM();
                        if (len > 0) memcpy(tmp, ba + off, (size_t)len);
                        if (nano_set_bin(vm, rv[0], tmp, (size_t)len) != RXNANO_OK) {
                            nano_free(vm, tmp); NANO_OOM();
                        }
                        nano_free(vm, tmp);
                        break;
                    }
                    case 7u:   /* BUPDATE rDst, rOff, rSrc */
                    case 8u: { /* BCOPY_3: BCOPY rDst_and_Off?, rSrc, rLen -> check RXAS 1.0 BCOPY_REG_REG_REG! */
                        if (d->subop == 7u) {
                            const unsigned char *bd, *bs; size_t ld, ls;
                            int64_t off = nano_get_int(rv[1]);
                            unsigned char *tmp = NULL;
                            nano_bin *b;
                            nano_get_bin_view(rv[0], &bd, &ld);
                            nano_get_bin_view(rv[2], &bs, &ls);
                            if (off < 0 || (uint64_t)off > (uint64_t)ld ||
                                (uint64_t)ls > (uint64_t)ld - (uint64_t)off)
                                NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                            if (ls > 0u) {
                                if (rv[0] == rv[2]) {
                                    tmp = (unsigned char *)nano_alloc(vm, ls);
                                    if (!tmp) NANO_OOM();
                                    memcpy(tmp, bs, ls);
                                    bs = tmp;
                                }
                                b = nano_ensure_writable_bin(vm, rv[0], ld);
                                if (!b) { if (tmp) nano_free(vm, tmp); NANO_OOM(); }
                                memmove(b->data + off, bs, ls);
                                if (tmp) nano_free(vm, tmp);
                            }
                        } else {
                            /* BCOPY rDst(int=dst_off, bin=dst), rSrc(int=src_off, bin=src), rLen */
                            const unsigned char *bd, *bs; size_t ld, ls;
                            int64_t doff = nano_get_int(rv[0]);
                            int64_t soff = (rxnano_desc_op_kind(d, 1u) == OPK_B) ? 0 : nano_get_int(rv[1]);
                            int64_t len  = nano_get_int(rv[2]);
                            unsigned char *tmp = NULL;
                            nano_bin *b;
                            nano_get_bin_view(rv[0], &bd, &ld);
                            nano_op_bin_view(mod, rxnano_desc_op_kind(d, 1u), rv[1], raw_u[1], &bs, &ls);
                            if (doff < 0 || soff < 0 || len < 0 ||
                                (uint64_t)doff > (uint64_t)ld || (uint64_t)len > (uint64_t)ld - (uint64_t)doff ||
                                (uint64_t)soff > (uint64_t)ls || (uint64_t)len > (uint64_t)ls - (uint64_t)soff)
                                NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "BCOPY range out of bounds");
                            if (len > 0) {
                                tmp = (unsigned char *)nano_alloc(vm, (size_t)len);
                                if (!tmp) NANO_OOM();
                                memcpy(tmp, bs + soff, (size_t)len);
                                b = nano_ensure_writable_bin(vm, rv[0], ld);
                                if (!b) { nano_free(vm, tmp); NANO_OOM(); }
                                memcpy(b->data + doff, tmp, (size_t)len);
                                nano_free(vm, tmp);
                            }
                        }
                        break;
                    }
                    case 9u: { /* BMOVE rDstBin(+cursor), rSrcBin(+cursor), rLen */
                        const unsigned char *bd, *bs; size_t ld, ls;
                        int64_t doff, soff, len;
                        nano_bin *b;
                        if (rv[0] == rv[1]) NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, NULL);
                        doff = nano_get_int(rv[0]);
                        soff = nano_get_int(rv[1]);
                        len  = nano_get_int(rv[2]);
                        nano_get_bin_view(rv[0], &bd, &ld);
                        nano_get_bin_view(rv[1], &bs, &ls);
                        if (doff < 0 || soff < 0 || len < 0 ||
                            (uint64_t)doff > (uint64_t)ld || (uint64_t)len > (uint64_t)ld - (uint64_t)doff ||
                            (uint64_t)soff > (uint64_t)ls || (uint64_t)len > (uint64_t)ls - (uint64_t)soff)
                            NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        if (len > 0) {
                            b = nano_ensure_writable_bin(vm, rv[0], ld);
                            if (!b) NANO_OOM();
                            nano_get_bin_view(rv[1], &bs, &ls);
                            memmove(b->data + doff, bs + soff, (size_t)len);
                        }
                        break;
                    }
                    case 10u: { /* BMEMMOVE rBin(+src_cursor), rDstOff, rLen */
                        const unsigned char *bd; size_t ld;
                        int64_t soff = nano_get_int(rv[0]);
                        int64_t doff = nano_get_int(rv[1]);
                        int64_t len  = nano_get_int(rv[2]);
                        nano_bin *b;
                        nano_get_bin_view(rv[0], &bd, &ld);
                        if (doff < 0 || soff < 0 || len < 0 ||
                            (uint64_t)doff > (uint64_t)ld || (uint64_t)len > (uint64_t)ld - (uint64_t)doff ||
                            (uint64_t)soff > (uint64_t)ld || (uint64_t)len > (uint64_t)ld - (uint64_t)soff)
                            NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        if (len > 0) {
                            b = nano_ensure_writable_bin(vm, rv[0], ld);
                            if (!b) NANO_OOM();
                            memmove(b->data + doff, b->data + soff, (size_t)len);
                        }
                        break;
                    }
                    default: break;
                }
                break;
            }

            case SEM_BPEEK: {
                static const uint8_t WIDTHS[9] = { 1, 1, 2, 2, 4, 4, 8, 4, 8 };
                const unsigned char *bp; size_t bl;
                int64_t off = nano_get_int(rv[2]);
                size_t w = WIDTHS[d->subop];
                nano_op_bin_view(mod, rxnano_desc_op_kind(d, 1u), rv[1], raw_u[1], &bp, &bl);
                if (off < 0 || (uint64_t)off > (uint64_t)bl || w > bl - (size_t)off)
                    NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Binary load offset out of bounds");
                bp += (size_t)off;
                switch (d->subop) {
                    case SUB_BMEM_U8:  nano_set_int(vm, rv[0], (int64_t)bp[0]); break;
                    case SUB_BMEM_I8:  nano_set_int(vm, rv[0], (int64_t)(int8_t)bp[0]); break;
                    case SUB_BMEM_U16: nano_set_int(vm, rv[0], (int64_t)nano_read_le16(bp)); break;
                    case SUB_BMEM_I16: nano_set_int(vm, rv[0], (int64_t)(int16_t)nano_read_le16(bp)); break;
                    case SUB_BMEM_U32: nano_set_int(vm, rv[0], (int64_t)nano_read_le32(bp)); break;
                    case SUB_BMEM_I32: nano_set_int(vm, rv[0], (int64_t)(int32_t)nano_read_le32(bp)); break;
                    case SUB_BMEM_I64: nano_set_int(vm, rv[0], (int64_t)nano_read_le64(bp)); break;
                    case SUB_BMEM_F32: {
                        uint32_t u32 = nano_read_le32(bp);
                        float f;
                        memcpy(&f, &u32, 4u);
                        nano_set_float(vm, rv[0], (double)f);
                        break;
                    }
                    case SUB_BMEM_F64: {
                        uint64_t u64 = nano_read_le64(bp);
                        double dv;
                        memcpy(&dv, &u64, 8u);
                        nano_set_float(vm, rv[0], dv);
                        break;
                    }
                    default: break;
                }
                break;
            }

            case SEM_BPOKE: {
                static const uint8_t WIDTHS[9] = { 1, 1, 2, 2, 4, 4, 8, 4, 8 };
                const unsigned char *bp; size_t bl;
                int64_t off = nano_get_int(rv[1]);
                size_t w = WIDTHS[d->subop];
                nano_bin *b;
                nano_get_bin_view(rv[0], &bp, &bl);
                if (off < 0 || (uint64_t)off > (uint64_t)bl || w > bl - (size_t)off)
                    NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Binary store offset out of bounds");
                b = nano_ensure_writable_bin(vm, rv[0], bl);
                if (!b) NANO_OOM();
                switch (d->subop) {
                    case SUB_BMEM_U8:
                    case SUB_BMEM_I8:
                        b->data[off] = (unsigned char)(nano_get_int(rv[2]) & 0xFF);
                        break;
                    case SUB_BMEM_U16:
                    case SUB_BMEM_I16:
                        nano_write_le16(b->data + off, (uint16_t)nano_get_int(rv[2]));
                        break;
                    case SUB_BMEM_U32:
                    case SUB_BMEM_I32:
                        nano_write_le32(b->data + off, (uint32_t)nano_get_int(rv[2]));
                        break;
                    case SUB_BMEM_I64:
                        nano_write_le64(b->data + off, (uint64_t)nano_get_int(rv[2]));
                        break;
                    case SUB_BMEM_F32: {
                        float f = (float)nano_get_float(rv[2]);
                        uint32_t u32;
                        memcpy(&u32, &f, 4u);
                        nano_write_le32(b->data + off, u32);
                        break;
                    }
                    case SUB_BMEM_F64: {
                        double dv = nano_get_float(rv[2]);
                        uint64_t u64;
                        memcpy(&u64, &dv, 8u);
                        nano_write_le64(b->data + off, u64);
                        break;
                    }
                    default: break;
                }
                break;
            }

            case SEM_BPSTR: {
                if (d->subop == 0u) {
                    /* BGETS rDstStr, bSrc, rOff (NUL-terminated UTF-8 field at rOff) */
                    const unsigned char *bp, *nul; size_t bl, flen, chars = 0u;
                    int64_t off = nano_get_int(rv[2]);
                    char *tmp;
                    nano_op_bin_view(mod, rxnano_desc_op_kind(d, 1u), rv[1], raw_u[1], &bp, &bl);
                    if (off < 0 || (uint64_t)off > (uint64_t)bl)
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, "BGETS offset out of range");
                    nul = ((size_t)off < bl)
                        ? (const unsigned char *)memchr(bp + (size_t)off, 0, bl - (size_t)off) : NULL;
                    if (!nul)
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, "BGETS missing NUL terminator");
                    flen = (size_t)(nul - (bp + (size_t)off));
                    if (!nano_utf8_validate((const char *)(bp + (size_t)off), flen, &chars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 in BGETS");
                    tmp = nano_strdup_len(vm, (const char *)(bp + (size_t)off), flen);
                    if (!tmp) NANO_OOM();
                    if (nano_set_str(vm, rv[0], tmp, flen) != RXNANO_OK) {
                        nano_free(vm, tmp); NANO_OOM();
                    }
                    nano_free(vm, tmp);
                } else if (d->subop == 1u) {
                    /* BSETS rDstBin, rOff, sSrc (writes sSrc bytes + trailing NUL) */
                    const unsigned char *bp; size_t bl;
                    const char *sp; size_t sl;
                    int64_t off = nano_get_int(rv[1]);
                    nano_bin *b;
                    nano_get_bin_view(rv[0], &bp, &bl);
                    nano_get_str_view(rv[2], &sp, &sl, NULL);
                    if (off < 0 || (uint64_t)off > (uint64_t)bl ||
                        sl == SIZE_MAX || sl + 1u > bl - (size_t)off)
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, "BSETS range out of bounds");
                    b = nano_ensure_writable_bin(vm, rv[0], bl);
                    if (!b) NANO_OOM();
                    if (sl > 0u) memcpy(b->data + (size_t)off, sp, sl);
                    b->data[(size_t)off + sl] = 0;
                } else if (d->subop == 2u) {
                    /* BCMPB rInOut(in=off, out=cmp), bSource, bNeedle */
                    const unsigned char *ba, *bb; size_t la, lb;
                    int64_t off = nano_get_int(rv[0]);
                    int mc;
                    nano_op_bin_view(mod, rxnano_desc_op_kind(d, 1u), rv[1], raw_u[1], &ba, &la);
                    nano_op_bin_view(mod, rxnano_desc_op_kind(d, 2u), rv[2], raw_u[2], &bb, &lb);
                    if (off < 0 || (uint64_t)off > (uint64_t)la || lb > la - (size_t)off)
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, "BCMPB range out of bounds");
                    mc = (lb == 0u) ? 0 : memcmp(ba + (size_t)off, bb, lb);
                    nano_set_int(vm, rv[0], (mc > 0) ? 1 : ((mc < 0) ? -1 : 0));
                } else {
                    /* BCMPS rInOut(in=off, out=cmp), bSource, sNeedle (NUL-terminated UTF-8 field) */
                    const unsigned char *ba, *nul; size_t la, flen, common, chars = 0u;
                    const char *sb; size_t lb;
                    int64_t off = nano_get_int(rv[0]);
                    int mc, res;
                    nano_op_bin_view(mod, rxnano_desc_op_kind(d, 1u), rv[1], raw_u[1], &ba, &la);
                    nano_get_str_view(rv[2], &sb, &lb, NULL);
                    if (off < 0 || (uint64_t)off > (uint64_t)la)
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, "BCMPS offset out of range");
                    nul = ((size_t)off < la)
                        ? (const unsigned char *)memchr(ba + (size_t)off, 0, la - (size_t)off) : NULL;
                    if (!nul)
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, "BCMPS missing NUL terminator");
                    flen = (size_t)(nul - (ba + (size_t)off));
                    if (!nano_utf8_validate((const char *)(ba + (size_t)off), flen, &chars))
                        NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 in BCMPS");
                    common = (flen < lb) ? flen : lb;
                    mc = (common == 0u) ? 0 : memcmp(ba + (size_t)off, sb, common);
                    res = (mc < 0) ? -1 : ((mc > 0) ? 1 : ((flen < lb) ? -1 : ((flen > lb) ? 1 : 0)));
                    nano_set_int(vm, rv[0], res);
                }
                break;
            }

            case SEM_BPACKED: {
                /* PGETI (0), PSETI (1), PGETF (2), PSETF (3): 8-byte indexed element (idx * 8) */
                const unsigned char *bp; size_t bl;
                if (d->subop == 0u || d->subop == 2u) {
                    int64_t idx = nano_get_int(rv[2]);
                    nano_get_bin_view(rv[1], &bp, &bl);
                    if (idx < 0 || (uint64_t)idx >= (uint64_t)(bl >> 3u))
                        NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Packed binary index out of bounds");
                    if (d->subop == 0u) {
                        nano_set_int(vm, rv[0], (int64_t)nano_read_le64(bp + (size_t)idx * 8u));
                    } else {
                        uint64_t u64 = nano_read_le64(bp + (size_t)idx * 8u);
                        double dv;
                        memcpy(&dv, &u64, 8u);
                        nano_set_float(vm, rv[0], dv);
                    }
                } else {
                    int64_t idx = nano_get_int(rv[1]);
                    nano_bin *b;
                    nano_get_bin_view(rv[0], &bp, &bl);
                    if (idx < 0 || (uint64_t)idx >= (uint64_t)(bl >> 3u))
                        NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Packed binary index out of bounds");
                    b = nano_ensure_writable_bin(vm, rv[0], bl);
                    if (!b) NANO_OOM();
                    if (d->subop == 1u) {
                        nano_write_le64(b->data + (size_t)idx * 8u, (uint64_t)nano_get_int(rv[2]));
                    } else {
                        double dv = nano_get_float(rv[2]);
                        uint64_t u64;
                        memcpy(&u64, &dv, 8u);
                        nano_write_le64(b->data + (size_t)idx * 8u, u64);
                    }
                }
                break;
            }

            case SEM_JTABLE: {
                const unsigned char *jblob, *kptr = NULL;
                size_t jlen, klen = 0u;
                unsigned char key8[8];
                uint32_t target_hw = 0u;
                int found = 0;
                uint32_t bin_op_idx = (d->subop == 2u) ? 2u : 1u;

                nano_op_bin_view(mod, OPK_B, NULL, raw_u[bin_op_idx], &jblob, &jlen);
                if (d->subop == 0u) {
                    const char *sp; nano_get_str_view(rv[0], &sp, &klen, NULL);
                    kptr = (const unsigned char *)sp;
                    found = nano_jtable_lookup(jblob, jlen, kptr, klen, &target_hw);
                } else if (d->subop == 1u) {
                    nano_get_bin_view(rv[0], &kptr, &klen);
                    found = nano_jtable_lookup(jblob, jlen, kptr, klen, &target_hw);
                } else if (d->subop == 2u) {
                    /* JUMPBS rBin, rOff, jtab */
                    const unsigned char *bp; size_t bl;
                    int64_t off = nano_get_int(rv[1]);
                    uint32_t fklen;
                    if (jlen < RX_JTABLE_HEADER_SIZE) NANO_SIGNAL(RXSIGNAL_RXBIN_CORRUPTION, "Malformed jump table");
                    fklen = nano_read_le32(jblob + 4u);
                    nano_get_bin_view(rv[0], &bp, &bl);
                    if (fklen == 0u || off < 0 || (uint64_t)off > (uint64_t)bl || fklen > bl - (size_t)off)
                        NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                    found = nano_jtable_lookup(jblob, jlen, bp + off, fklen, &target_hw);
                } else if (d->subop == 3u) {
                    nano_write_le64(key8, (uint64_t)nano_get_int(rv[0]));
                    found = nano_jtable_lookup(jblob, jlen, key8, 8u, &target_hw);
                } else if (d->subop == 4u) {
                    const char *sp; nano_get_str_view(rv[0], &sp, &klen, NULL);
                    while (klen > 0u && sp[klen - 1u] == ' ') klen--;
                    found = nano_jtable_lookup(jblob, jlen, (const unsigned char *)sp, klen, &target_hw);
                } else {
                    /* JUMPN: 8-byte IEEE-754 double key matching rxnumparse.h */
                    const char *sp; size_t sl;
                    char lbuf[96], *buf, *endp;
                    const char *trim_p;
                    double dv;
                    int want_inf = 0;
                    nano_get_str_view(rv[0], &sp, &sl, NULL);
                    if (sl > 0u) {
                        buf = (sl + 1u <= sizeof(lbuf)) ? lbuf : (char *)nano_alloc(vm, sl + 1u);
                        if (!buf) NANO_OOM();
                        memcpy(buf, sp, sl); buf[sl] = '\0';
                        trim_p = buf;
                        while (*trim_p && nano_is_space((unsigned char)*trim_p)) trim_p++;
                        if (*trim_p == '+' || *trim_p == '-') trim_p++;
                        if ((trim_p[0] == 'i' || trim_p[0] == 'I') &&
                            (trim_p[1] == 'n' || trim_p[1] == 'N') &&
                            (trim_p[2] == 'f' || trim_p[2] == 'F')) want_inf = 1;
                        endp = buf;
                        dv = strtod(buf, &endp);
                        while (*endp && nano_is_space((unsigned char)*endp)) endp++;
                        if (endp != buf && *endp == '\0' && (want_inf || !isinf(dv))) {
                            uint64_t bits;
                            if (isnan(dv)) bits = UINT64_C(0x7ff8000000000000);
                            else { if (dv == 0.0) dv = 0.0; memcpy(&bits, &dv, 8u); }
                            nano_write_le64(key8, bits);
                            found = nano_jtable_lookup(jblob, jlen, key8, 8u, &target_hw);
                        }
                        if (buf != lbuf) nano_free(vm, buf);
                    }
                }
                if (found < 0) NANO_SIGNAL(RXSIGNAL_RXBIN_CORRUPTION, "Malformed jump table");
                if (found > 0) {
                    if (target_hw >= mod->code_hw_len)
                        NANO_SIGNAL(RXSIGNAL_RXBIN_CORRUPTION, "Jump table target out of range");
                    pc_ptr = code + target_hw;
                    if (target_hw <= inst_pc && vm->checkpoint_armed) (void)nano_poll_checkpoint(vm);
                }
                break;
            }

            case SEM_STEM: {
                const char *k1, *k2; size_t l1, l2;
                switch (d->subop) {
                    case 0u: if (nano_stem_init(vm, rv[0]) != RXNANO_OK) NANO_OOM(); break;
                    case 1u:
                        nano_get_str_view(rv[2], &k1, &l1, NULL);
                        if (nano_stem_get(vm, rv[0], rv[1], k1, l1, NULL, 0u, 0) != RXNANO_OK) NANO_OOM();
                        break;
                    case 2u:
                        nano_get_str_view(rv[1], &k1, &l1, NULL);
                        if (nano_stem_set(vm, rv[0], k1, l1, NULL, 0u, 0, rv[2]) != RXNANO_OK) NANO_OOM();
                        break;
                    case 3u:
                        if (nano_stem_reset(vm, rv[0], rv[1]) != RXNANO_OK) NANO_OOM();
                        break;
                    case 4u:
                        nano_get_str_view(rv[2], &k1, &l1, NULL);
                        nano_get_str_view(rv[3], &k2, &l2, NULL);
                        if (nano_stem_get(vm, rv[0], rv[1], k1, l1, k2, l2, 1) != RXNANO_OK) NANO_OOM();
                        break;
                    case 5u:
                        nano_get_str_view(rv[1], &k1, &l1, NULL);
                        nano_get_str_view(rv[2], &k2, &l2, NULL);
                        if (nano_stem_set(vm, rv[0], k1, l1, k2, l2, 1, rv[3]) != RXNANO_OK) NANO_OOM();
                        break;
                    case 6u:
                        nano_set_int(vm, rv[0], nano_stem_size(rv[1]));
                        break;
                    case 7u: {
                        int rc = nano_stem_key_at(vm, rv[0], rv[1], nano_get_int(rv[2]));
                        if (rc == RXNANO_ERR_NOMEM) NANO_OOM();
                        if (rc != RXNANO_OK) NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        break;
                    }
                    case 8u: {
                        int rc = nano_stem_val_at(vm, rv[0], rv[1], nano_get_int(rv[2]));
                        if (rc == RXNANO_ERR_NOMEM) NANO_OOM();
                        if (rc != RXNANO_OK) NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        break;
                    }
                    default: break;
                }
                break;
            }

            case SEM_LINK: {
                uint16_t dst_idx = (uint16_t)raw_u[0];
                if (d->subop == 0u) {
                    /* LINK r1, r2 */
                    frame->locals[dst_idx] = rv[1];
                } else if (d->subop == 1u) {
                    /* UNLINK r1 */
                    frame->locals[dst_idx] = nano_frame_base_slot(frame, dst_idx);
                } else if (d->subop == 2u) {
                    /* ATTRLINK r1, rObj, idx (1-based; terminal panic on out of bounds) */
                    nano_obj *o = nano_get_obj(rv[1]);
                    int64_t idx1 = nano_get_int(rv[2]);
                    if (!o || idx1 < 1 || (uint64_t)idx1 > (uint64_t)o->num_attrs)
                        NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Attribute link index out of range");
                    o->num_chunks |= NANO_OBJ_FLAG_HAS_ATTRLINK;
                    frame->locals[dst_idx] = o->attrs[(size_t)idx1 - 1u];
                } else if (d->subop == 3u || d->subop == 4u) {
                    /* LINKARG */
                    int64_t idx = 0;
                    if (d->subop == 3u) idx = raw_i[1];
                    else {
                        if (!nano_iadd_chk(nano_get_int(rv[1]), raw_i[2], &idx))
                            NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Argument index out of range");
                    }
                    if (idx < 0 || idx > (int64_t)frame->argc)
                        NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Argument index out of range");
                    frame->locals[dst_idx] = frame->locals[frame->num_locals + frame->num_globals + (size_t)idx];
                } else {
                    /* LINKPARENT r1, rParentIdx */
                    int64_t pidx = nano_get_int(rv[1]);
                    if (!frame->parent || pidx < 0 || (uint64_t)pidx >= (uint64_t)frame->parent->total_regs)
                        NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Parent register index out of range");
                    frame->locals[dst_idx] = frame->parent->locals[pidx];
                }
                break;
            }

            case SEM_REF: {
                switch (d->subop) {
                    case 0u: /* REFMAKE r1, r2 */
                        if (nano_ref_make(vm, frame, rv[0], rv[1], (uint16_t)raw_u[1]) != RXNANO_OK)
                            NANO_OOM();
                        break;
                    case 1u: /* REFCOPY r1, r2 */
                        if (nano_val_copy(vm, rv[0], rv[1]) != RXNANO_OK) NANO_OOM();
                        break;
                    case 2u: { /* REFLINK r1, r2 */
                        nano_ref_cell *rc = nano_get_ref(rv[1]);
                        if (!rc || !rc->valid || !rc->target)
                            NANO_SIGNAL(RXSIGNAL_REFERENCE_INVALID, "Expired or uninitialized reference");
                        frame->locals[raw_u[0]] = rc->target;
                        break;
                    }
                    case 3u: { /* REFVALID r1, r2 */
                        nano_ref_cell *rc = nano_get_ref(rv[1]);
                        nano_set_int(vm, rv[0], (rc && rc->valid && rc->target) ? 1 : 0);
                        break;
                    }
                    case 4u: { /* REFSAME r1, r2, r3 */
                        nano_ref_cell *a = nano_get_ref(rv[1]), *b = nano_get_ref(rv[2]);
                        int same = (a && b && a->valid && b->valid && a->target == b->target) ? 1 : 0;
                        nano_set_int(vm, rv[0], same);
                        break;
                    }
                    case 5u: /* REFEXPIRE r1 */
                        nano_ref_expire_storage(vm, rv[0]);
                        break;
                    default: break;
                }
                break;
            }

            case SEM_ATTRS_LEN: {
                nano_obj *o;
                switch (d->subop) {
                    case 0u:
                        o = nano_get_obj(rv[1]);
                        nano_set_int(vm, rv[0], o ? (int64_t)o->num_attrs : 0);
                        break;
                    case 1u: {
                        int64_t base_n = (o = nano_get_obj(rv[1])) ? (int64_t)o->num_attrs : 0;
                        int64_t res;
                        if (!nano_iadd_chk(base_n, raw_i[2], &res))
                            NANO_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW, NULL);
                        nano_set_int(vm, rv[0], res);
                        break;
                    }
                    case 2u:
                    case 3u: {
                        int64_t cnt = nano_get_int(rv[1]);
                        if (d->subop == 3u && !nano_iadd_chk(cnt, raw_i[2], &cnt))
                            NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Attribute count out of range");
                        if (cnt < 0 || cnt > 16777216)
                            NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Attribute count out of range");
                        if (nano_obj_set_num_attrs(vm, rv[0], (size_t)cnt) != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    case 4u:
                    case 5u: {
                        int64_t cnt = nano_get_int(rv[1]);
                        if (d->subop == 5u && !nano_iadd_chk(cnt, raw_i[2], &cnt))
                            NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Attribute count out of range");
                        if (cnt < 0 || cnt > 16777216)
                            NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Attribute count out of range");
                        if (nano_obj_min_attrs(vm, rv[0], (size_t)cnt) != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    case 6u: { /* ATTRINS */
                        int64_t idx1 = nano_get_int(rv[1]), cnt = nano_get_int(rv[2]);
                        int rc;
                        if (idx1 < 1 || cnt < 0) NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        rc = nano_obj_ins_attrs(vm, rv[0], (size_t)idx1, (size_t)cnt);
                        if (rc == RXNANO_ERR_NOMEM) NANO_OOM();
                        if (rc != RXNANO_OK) NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        break;
                    }
                    case 7u: { /* ATTRDEL */
                        int64_t idx1 = nano_get_int(rv[1]), cnt = nano_get_int(rv[2]);
                        int rc;
                        if (idx1 < 1 || cnt < 0) NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        rc = nano_obj_del_attrs(vm, rv[0], (size_t)idx1, (size_t)cnt);
                        if (rc != RXNANO_OK) NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                        break;
                    }
                    default: break;
                }
                break;
            }

            case SEM_ATTR_TYPED_GET: {
                int64_t idx1 = nano_get_int(rv[1]);
                nano_obj *o = nano_get_obj(rv[2]);
                nano_value *sel;
                if (!o || idx1 < 1 || (uint64_t)idx1 > (uint64_t)o->num_attrs)
                    NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Attribute index out of range");
                sel = o->attrs[(size_t)idx1 - 1u];
                if (d->subop == 0u) {
                    nano_set_int(vm, rv[0], nano_get_int(sel));
                } else if (d->subop == 1u) {
                    nano_set_float(vm, rv[0], nano_get_float(sel));
                } else {
                    const char *sp; size_t sl; int asc;
                    nano_get_str_view(sel, &sp, &sl, &asc);
                    if (sel->kind == NANO_KIND_CSTR) {
                        nano_set_cstr(vm, rv[0], sp, (uint32_t)sl, asc);
                    } else {
                        if (nano_set_str(vm, rv[0], sp, sl) != RXNANO_OK) NANO_OOM();
                    }
                }
                break;
            }

            case SEM_ATTR_TYPED_SET: {
                int64_t idx1 = nano_get_int(rv[1]);
                nano_obj *o = nano_get_obj(rv[0]);
                nano_value *sel;
                if (!o || idx1 < 1 || (uint64_t)idx1 > (uint64_t)o->num_attrs)
                    NANO_PANIC(RXSIGNAL_OUT_OF_RANGE, "Attribute index out of range");
                sel = o->attrs[(size_t)idx1 - 1u];
                if (d->subop == 0u) {
                    nano_set_int(vm, sel, nano_get_int(rv[2]));
                } else if (d->subop == 1u) {
                    nano_set_float(vm, sel, nano_get_float(rv[2]));
                } else {
                    const char *sp; size_t sl; int asc;
                    nano_get_str_view(rv[2], &sp, &sl, &asc);
                    if (rv[2]->kind == NANO_KIND_CSTR) {
                        nano_set_cstr(vm, sel, sp, (uint32_t)sl, asc);
                    } else {
                        if (nano_set_str(vm, sel, sp, sl) != RXNANO_OK) NANO_OOM();
                    }
                }
                break;
            }

            case SEM_FLAGS: {
                if (d->subop == 0u) {
                    rv[0]->status = RXFLAGS_PUBLIC_MASKED_REPLACE(
                        rv[0]->status, (uint32_t)nano_get_int(rv[1]), (uint32_t)raw_i[2]);
                    if (rv[0]->status & RXFLAG_HEAP_HANDLE) vm->heap_handles_used = 1u;
                } else if (d->subop == 1u) {
                    rv[0]->status = RXFLAGS_PUBLIC_WRITE(rv[0]->status, (uint32_t)raw_i[1]);
                    if (rv[0]->status & RXFLAG_HEAP_HANDLE) vm->heap_handles_used = 1u;
                } else if (d->subop == 2u) {
                    nano_set_int(vm, rv[0], (int64_t)((rv[1]->status & RXFLAG_READABLE_MASK) & (uint32_t)raw_i[2]));
                } else {
                    if (((rv[1]->status & RXFLAG_READABLE_MASK) & (uint32_t)raw_i[2]) != 0u) {
                        uint32_t tgt = raw_u[0];
                        pc_ptr = code + tgt;
                        if (tgt <= inst_pc && vm->checkpoint_armed) (void)nano_poll_checkpoint(vm);
                    }
                }
                break;
            }

            case SEM_ICHKRNG: {
                int64_t v = nano_get_int(rv[0]), lo = nano_get_int(rv[1]), hi = nano_get_int(rv[2]);
                if (v < lo || v > hi) NANO_SIGNAL(RXSIGNAL_OUT_OF_RANGE, NULL);
                break;
            }

            case SEM_OOP_TYPE: {
                switch (d->subop) {
                    case 0u: { /* OBJTYPE r1, type_id */
                        uint16_t tag_id = nano_intern_type_tag(vm, mod->mod_index, raw_u[1], NULL);
                        if (tag_id == 0u || nano_apply_type_tag(vm, rv[0], tag_id) != RXNANO_OK)
                            NANO_OOM();
                        rv[0]->status &= ~RXFLAG_VM_OBJECT_UNINITIALIZED;
                        break;
                    }
                    case 1u: { /* OBJUNINIT r1, type_id */
                        uint16_t tag_id;
                        nano_val_reset_whole(vm, rv[0]);
                        tag_id = nano_intern_type_tag(vm, mod->mod_index, raw_u[1], NULL);
                        if (tag_id == 0u || nano_apply_type_tag(vm, rv[0], tag_id) != RXNANO_OK)
                            NANO_OOM();
                        rv[0]->status |= RXFLAG_VM_OBJECT_UNINITIALIZED;
                        break;
                    }
                    case 2u: /* CHECKINIT r1 */
                        if ((rv[0]->status & RXFLAG_VM_OBJECT_UNINITIALIZED) != 0u)
                            NANO_SIGNAL(RXSIGNAL_OBJECT_NOT_INITIALIZED, "Object is not initialized");
                        break;
                    case 3u: /* ISINIT r1, r2 */
                        nano_set_int(vm, rv[0], (rv[1]->status & RXFLAG_VM_OBJECT_UNINITIALIZED) ? 0 : 1);
                        break;
                    case 4u: { /* TYPEOF r1, r2 */
                        uint16_t o_mod = UINT16_MAX;
                        uint32_t o_tid = UINT32_MAX;
                        const char *o_custom = NULL;
                        const char *tname = "";
                        uint32_t tlen = 0u;
                        if (!(rv[1]->status & RXFLAG_VM_OBJECT_UNINITIALIZED) &&
                            nano_get_val_type(vm, rv[1], &o_mod, &o_tid, &o_custom)) {
                            if (o_custom) {
                                tname = o_custom;
                                tlen = (uint32_t)strlen(tname);
                            } else if (o_mod < vm->num_modules && o_tid != UINT32_MAX) {
                                const rxnano_module *om = vm->modules[o_mod];
                                const char *gn = nano_rxg8_type_name(om->rxg8, om->rxg8_len, o_tid, &tlen);
                                if (gn) tname = gn;
                            }
                        }
                        if (nano_set_str(vm, rv[0], tname, tlen) != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    case 5u: /* ISTYPE r1, r2, type_id */
                        nano_set_int(vm, rv[0], nano_value_matches_type(vm, rv[1], mod, raw_u[2]));
                        break;
                    case 6u: /* CHECKTYPE r1, type_id */
                        if (!nano_value_matches_type(vm, rv[0], mod, raw_u[1]))
                            NANO_SIGNAL(RXSIGNAL_CONVERSION_ERROR, "Incompatible object type");
                        break;
                    default: break;
                }
                break;
            }

            case SEM_OOP_RESOLVE: {
                if (d->subop == 0u) {
                    /* RESOLVEMETHOD rOut, rObj, member_id */
                    uint16_t o_mod = UINT16_MAX;
                    uint32_t o_tid = UINT32_MAX;
                    const char *o_custom = NULL;
                    const rxnano_module *om;
                    uint32_t class_id = UINT32_MAX, handle = 0u;
                    const char *csym = NULL, *mdesc = NULL;
                    if ((rv[1]->status & RXFLAG_VM_OBJECT_UNINITIALIZED) != 0u)
                        NANO_SIGNAL(RXSIGNAL_OBJECT_NOT_INITIALIZED, "Object is not initialized");
                    if (!nano_get_val_type(vm, rv[1], &o_mod, &o_tid, &o_custom))
                        NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "Receiver has no class type");
                    if (!o_custom && o_mod != UINT16_MAX && o_tid != UINT32_MAX) {
                        uint32_t m_id = (uint32_t)raw_u[2];
                        unsigned int pi;
                        for (pi = 0u; pi < NANO_METHOD_PIC_SLOTS; pi++) {
                            nano_method_pic_slot *pe = &vm->method_pic[pi];
                            if (pe->handle != 0u &&
                                pe->call_mod == mod->mod_index &&
                                pe->obj_mod == o_mod &&
                                pe->obj_tid == o_tid &&
                                pe->member_id == m_id) {
                                handle = pe->handle;
                                if (pi > 0u) {
                                    nano_method_pic_slot hit = *pe;
                                    while (pi > 0u) {
                                        vm->method_pic[pi] = vm->method_pic[pi - 1u];
                                        pi--;
                                    }
                                    vm->method_pic[0] = hit;
                                }
                                break;
                            }
                        }
                        if (handle != 0u) {
                            nano_set_int(vm, rv[0], (int64_t)handle);
                            break;
                        }
                    }
                    if (o_mod == mod->mod_index && o_tid != UINT32_MAX) {
                        om = mod;
                        class_id = o_tid;
                    } else {
                        const char *cname = o_custom;
                        uint32_t clen = cname ? (uint32_t)strlen(cname) : 0u;
                        if (!cname && o_mod < vm->num_modules && o_tid != UINT32_MAX) {
                            const rxnano_module *srcm = vm->modules[o_mod];
                            cname = nano_rxg8_type_name(srcm->rxg8, srcm->rxg8_len, o_tid, &clen);
                        }
                        if (!cname) NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "Unknown receiver class");
                        om = mod;
                        if (!nano_rxg8_find_type_by_name(mod->rxg8, mod->rxg8_len, cname, clen, &class_id))
                            NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "Class not in semantic graph");
                    }
                    if (!nano_rxg8_resolve_method(om->rxg8, om->rxg8_len, class_id, raw_u[2], &csym, &mdesc) || !csym)
                        NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "Method not implemented by receiver class");
                    handle = nano_find_callable_handle(vm, csym);
                    if (handle == 0u) NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "Resolved method callable not linked");
                    if (!o_custom && o_mod != UINT16_MAX && o_tid != UINT32_MAX) {
                        unsigned int pi;
                        for (pi = NANO_METHOD_PIC_SLOTS - 1u; pi > 0u; pi--) {
                            vm->method_pic[pi] = vm->method_pic[pi - 1u];
                        }
                        vm->method_pic[0].call_mod = mod->mod_index;
                        vm->method_pic[0].obj_mod = o_mod;
                        vm->method_pic[0].obj_tid = o_tid;
                        vm->method_pic[0].member_id = (uint32_t)raw_u[2];
                        vm->method_pic[0].handle = handle;
                    }
                    nano_set_int(vm, rv[0], (int64_t)handle);
                } else {
                    /* RESOLVEFACTORY rOut, factory_id, rArgc */
                    const char *fdesc = NULL;
                    uint32_t pcnt = nano_rxg8_factory_provider_count(mod->rxg8, mod->rxg8_len, raw_u[1], &fdesc);
                    uint32_t ord, chosen = 0u;
                    int64_t fargc = nano_get_int(rv[2]);
                    nano_value **fargv = (fargc > 0 && raw_u[2] + (uint64_t)fargc < frame->total_regs)
                                         ? (frame->locals + raw_u[2] + 1u) : NULL;
                    for (ord = 0u; ord < pcnt; ord++) {
                        const char *fsym = NULL, *msym = NULL;
                        if (!nano_rxg8_factory_get_provider(mod->rxg8, mod->rxg8_len, raw_u[1], ord, &fsym, &msym) || !fsym)
                            continue;
                        if (msym && msym[0]) {
                            uint32_t mh = nano_find_callable_handle(vm, msym);
                            nano_value mret;
                            int mrc;
                            if (mh == 0u) continue;
                            nano_val_init(&mret);
                            frame->current_pc = (uint32_t)(pc_ptr - code);
                            mrc = nano_exec_call_sync(vm, mh, (int)fargc, fargv, &mret, 1);
                            vm->current_frame = frame;
                            if (mrc != RXNANO_OK) { nano_val_clear(vm, &mret); goto check_signals; }
                            if (nano_get_int(&mret) != 0) {
                                nano_val_clear(vm, &mret);
                                chosen = nano_find_callable_handle(vm, fsym);
                                break;
                            }
                            nano_val_clear(vm, &mret);
                        } else {
                            chosen = nano_find_callable_handle(vm, fsym);
                            if (chosen != 0u) break;
                        }
                    }
                    if (chosen == 0u) NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "No matching factory provider");
                    nano_set_int(vm, rv[0], (int64_t)chosen);
                }
                break;
            }

            case SEM_CALL_VOID:
            case SEM_CALL_FIXED:
            case SEM_CALL_COUNTED: {
                uint32_t phandle = 0u;
                uint32_t resolved_pidx = UINT32_MAX;
                nano_value *ret_reg = NULL;
                nano_value *fixed_args[4];
                nano_value **call_argv = NULL;
                int call_argc = 0;
                uint32_t ret_pc = (uint32_t)(pc_ptr - code);

                if (d->sem_op == SEM_CALL_VOID) {
                    resolved_pidx = nano_mod_find_proc_idx(mod, raw_u[0]);
                    if (resolved_pidx >= mod->num_procs) NANO_PANIC(RXSIGNAL_RXBIN_CORRUPTION, "Proc index out of bounds");
                    phandle = mod->resolved_procs[resolved_pidx];
                } else if (d->sem_op == SEM_CALL_FIXED) {
                    unsigned int ai;
                    ret_reg = rv[0];
                    resolved_pidx = nano_mod_find_proc_idx(mod, raw_u[1]);
                    if (resolved_pidx >= mod->num_procs) NANO_PANIC(RXSIGNAL_RXBIN_CORRUPTION, "Proc index out of bounds");
                    phandle = mod->resolved_procs[resolved_pidx];
                    call_argc = (int)d->subop;
                    for (ai = 0u; ai < (unsigned int)call_argc; ai++) fixed_args[ai] = rv[2u + ai];
                    call_argv = call_argc ? fixed_args : NULL;
                } else {
                    int64_t ac = nano_get_int(rv[2]);
                    ret_reg = rv[0];
                    if (d->subop == 0u) {
                        resolved_pidx = nano_mod_find_proc_idx(mod, raw_u[1]);
                        if (resolved_pidx >= mod->num_procs) NANO_PANIC(RXSIGNAL_RXBIN_CORRUPTION, "Proc index out of bounds");
                        phandle = mod->resolved_procs[resolved_pidx];
                    } else {
                        int64_t hv = nano_get_int(rv[1]);
                        phandle = (hv > 0) ? (uint32_t)hv : 0u;
                    }
                    if (ac < 0 || raw_u[2] + (uint64_t)ac >= frame->total_regs)
                        NANO_PANIC(RXSIGNAL_INVALID_ARGUMENTS, "Call argument block out of frame bounds");
                    call_argc = (int)ac;
                    call_argv = call_argc ? (frame->locals + raw_u[2] + 1u) : NULL;
                }

                if (ret_reg) nano_val_clear(vm, ret_reg);
                if (phandle == 0u) {
#ifdef RXNANO_XIP_ONLY
                    NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "");
#else
                    const char *fn_nm = "DCALL";
                    if (resolved_pidx < mod->num_procs) {
                        const rxnano_proc_desc *pd = &mod->procs[resolved_pidx];
                        fn_nm = pd->expose_name ? pd->expose_name : pd->name;
                    }
                    NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, fn_nm);
#endif
                }

                if (vm->checkpoint_armed) {
                    frame->current_pc = ret_pc;
                    (void)nano_poll_checkpoint(vm);
                    vm->current_frame = frame;
                }

                if (phandle & NANO_PROC_NATIVE_BIT) {
                    nano_value nret, nsig;
                    int nrc;
                    nano_val_init(&nret);
                    nano_val_init(&nsig);
                    frame->current_pc = ret_pc;
                    nrc = nano_rxpa_invoke(vm, phandle & ~NANO_PROC_NATIVE_BIT,
                                           call_argc, call_argv,
                                           ret_reg ? ret_reg : &nret, &nsig);
                    vm->current_frame = frame;
                    nano_val_clear(vm, &nret);
                    if (nrc != RXNANO_OK) { nano_val_clear(vm, &nsig); NANO_OOM(); }
                    {
                        int sc = nano_rxpa_sig_code(&nsig);
                        if (sc > 0 && sc < RXSIGNAL_MAX) {
                            const char *sm; size_t sl;
                            char sbuf[160];
                            nano_get_str_view(&nsig, &sm, &sl, NULL);
                            if (sl >= sizeof(sbuf)) sl = sizeof(sbuf) - 1u;
                            if (sl) memcpy(sbuf, sm, sl);
                            sbuf[sl] = '\0';
                            nano_val_clear(vm, &nsig);
                            NANO_SIGNAL(sc, sbuf);
                        }
                    }
                    nano_val_clear(vm, &nsig);
                } else {
                    uint32_t tmod_idx = NANO_HANDLE_MOD(phandle);
                    uint32_t tprc_idx = NANO_HANDLE_PROC(phandle);
                    rxnano_module *tmod;
                    nano_frame *callee;
                    if (tmod_idx >= vm->num_modules)
                        NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "Invalid module in proc handle");
                    tmod = vm->modules[tmod_idx];
                    if (tprc_idx >= tmod->num_procs || tmod->procs[tprc_idx].code_hw_off == UINT32_MAX)
                        NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "Imported procedure not bound");
                    if (!tmod->initialized && !tmod->initializing) {
                        int irc;
                        frame->current_pc = ret_pc;
                        irc = nano_ensure_module_initialized(vm, tmod);
                        vm->current_frame = frame;
                        if (irc != RXNANO_OK) goto check_signals;
                    }
                    callee = nano_frame_push(vm, tmod, tprc_idx, (uint16_t)call_argc,
                                             call_argv, ret_reg, ret_pc);
                    if (!callee) NANO_OOM();
                    if (vm->active_fiber) vm->active_fiber->top_frame = callee;
                    frame = callee;
                    vm->current_frame = frame;
                    mod = frame->mod;
                    code = mod->code;
                    pc_ptr = code + frame->current_pc;
                }
                break;
            }

            case SEM_RET: {
                nano_frame *parent = frame->parent;
                int64_t root_rc = 0;
                if (d->subop == 1u) {
                    if (frame->return_reg) {
                        if (nano_val_copy(vm, frame->return_reg, rv[0]) != RXNANO_OK) NANO_OOM();
                    }
                    if (!parent) root_rc = nano_get_int(rv[0]);
                }

                /* Expire any frame-local SIGPUSH / SIGOverrides allocations */
                while (frame->sig_pushes) {
                    nano_sig_push_node *p = frame->sig_pushes;
                    frame->sig_pushes = p->next;
                    nano_free(vm, p);
                }
                while (frame->sig_overrides) {
                    nano_sig_node *n = frame->sig_overrides;
                    frame->sig_overrides = n->next;
                    nano_free(vm, n);
                }

                if (parent == stop_below_frame) {
                    /* If cooperative fibers are active and stop_below_frame == NULL,
                     * schedule remaining fibers before finishing main VM run! */
                    if (!stop_below_frame && vm->active_fiber) {
                        nano_fiber *fin = vm->active_fiber;
                        nano_fiber *next_f;
                        if (fin->is_main) *out_exit_rc = (int)root_rc;
                        nano_frame_pop(vm, frame);
                        fin->top_frame = NULL;
                        fin->state = NANO_FIBER_DONE;
                        nano_fiber_drain_deadlines(vm, 1);
                        next_f = nano_fiber_dequeue_run(vm);
                        if (next_f) {
                            next_f->state = NANO_FIBER_RUNNING;
                            vm->active_fiber = next_f;
                            frame = next_f->top_frame;
                            vm->current_frame = frame;
                            mod = frame->mod;
                            code = mod->code;
                            pc_ptr = code + next_f->resume_pc;
                            break;
                        }
                        if (vm->park_head) {
                            /* Parked fibers remain with zero runnable -> deadlock!
                             * Note: root already popped; return unhandled FAILURE. */
                            nano_set_error(vm, "PANIC: Cooperative fiber deadlock (SIGNAL FAILURE)\n");
                            nano_write_host(vm, vm->last_error, strlen(vm->last_error), 1);
                            *out_exit_rc = RXSIGNAL_FAILURE;
                            return RXNANO_ERR_UNHANDLED;
                        }
                        return RXNANO_OK;
                    }
                    nano_frame_pop(vm, frame);
                    vm->current_frame = stop_below_frame;
                    if (!stop_below_frame) *out_exit_rc = (int)root_rc;
                    return RXNANO_OK;
                }

                /* Check SIGTRAP action string if returning from action-aware trap handler */
                {
                    uint8_t was_intr = frame->is_interrupt;
                    uint32_t resume_pc = frame->return_pc;
                    nano_value *trap_act_reg = frame->return_reg;
                    nano_frame_pop(vm, frame);
                    if (vm->active_fiber) vm->active_fiber->top_frame = parent;
                    frame = parent;
                    vm->current_frame = frame;
                    mod = frame->mod;
                    code = mod->code;
                    pc_ptr = code + resume_pc;
                    if (was_intr && trap_act_reg) {
                        const char *as; size_t al;
                        nano_get_str_view(trap_act_reg, &as, &al, NULL);
                        if (al == 15u && memcmp(as, "__rxsignal_fail", 15u) == 0) {
                            nano_val_clear(vm, trap_act_reg);
                            nano_format_panic_stderr(vm, was_intr, vm->pending_sig_msg,
                                                     vm->pending_sig_mod, vm->pending_sig_pc);
                            *out_exit_rc = (int)was_intr;
                            return RXNANO_ERR_UNHANDLED;
                        }
                        nano_val_clear(vm, trap_act_reg);
                    }
                }
                break;
            }

            case SEM_EXIT: {
                int64_t erc = (d->subop == 1u) ? nano_get_int(rv[0]) : 0;
                (void)nano_unwind_to(vm, frame, stop_below_frame);
                vm->current_frame = stop_below_frame;
                *out_exit_rc = (int)erc;
                return RXNANO_OK;
            }

            case SEM_PARSEPLAN: {
                const char *ps; size_t pl;
                int psig = 0;
                const char *pmsg = NULL;
                int prc;
                nano_get_str_view(rv[2], &ps, &pl, NULL);
                prc = nano_parseplan_exec(vm, rv[0], rv[1], ps, pl, &psig, &pmsg);
                if (prc == RXNANO_ERR_NOMEM) NANO_OOM();
                if (psig) NANO_SIGNAL(psig, pmsg);
                break;
            }

            case SEM_SAY: {
                if (d->subop == 2u) {
                    /* SAY_CHAR */
                    char cb[2];
                    cb[0] = (char)(raw_i[0] & 0xFF);
                    cb[1] = '\n';
                    nano_write_host(vm, cb, 2u, 0);
                } else {
                    uint8_t ok0 = rxnano_desc_op_kind(d, 0u);
                    char ibuf[48];
                    const char *sp = NULL;
                    size_t sl = 0u;
                    if (ok0 == OPK_I) {
                        sl = (size_t)snprintf(ibuf, sizeof(ibuf), "%lld", (long long)raw_i[0]);
                        sp = ibuf;
                    } else if (ok0 == OPK_F) {
                        sl = (size_t)snprintf(ibuf, sizeof(ibuf), "%.15g", rv[0]->u.f64);
                        sp = ibuf;
                    } else {
                        nano_get_str_view(rv[0], &sp, &sl, NULL);
                    }
                    if (sl > 0u) nano_write_host(vm, sp, sl, 0);
                    if (d->subop == 0u) nano_write_host(vm, "\n", 1u, 0);
                }
                break;
            }

            case SEM_READLINE: {
                int rsig = 0;
                const char *rmsg = NULL;
                if (nano_read_line_fd(vm, NANO_FD_STDIN, 1, rv[0], &rsig, &rmsg) != RXNANO_OK)
                    NANO_OOM();
                if (rsig) NANO_SIGNAL(rsig, rmsg);
                break;
            }

            case SEM_SYSINFO: {
                switch (d->subop) {
                    case 0u: { /* TIME */
                        int64_t us;
                        if (!vm->host.clock_us)
                            NANO_SIGNAL(RXSIGNAL_NOT_IMPLEMENTED, "Clock services not supported");
                        us = vm->host.clock_us(vm->host.user_data, 1);
                        nano_set_int(vm, rv[0], us / INT64_C(1000000));
                        break;
                    }
                    case 1u: { /* MTIME */
                        int64_t us, day_us = INT64_C(86400000000);
                        if (!vm->host.clock_us)
                            NANO_SIGNAL(RXSIGNAL_NOT_IMPLEMENTED, "Clock services not supported");
                        us = vm->host.clock_us(vm->host.user_data, 1);
                        us = ((us % day_us) + day_us) % day_us;
                        nano_set_int(vm, rv[0], us);
                        break;
                    }
                    case 2u: { /* XTIME */
                        const char *xs; size_t xl;
                        if (!vm->host.clock_us)
                            NANO_SIGNAL(RXSIGNAL_NOT_IMPLEMENTED, "Clock services not supported");
                        nano_get_str_view(rv[1], &xs, &xl, NULL);
                        if (xl > 0u && xs[0] == 'C') nano_set_int(vm, rv[0], 1000000);
                        else if (xl > 0u && xs[0] == 'T') nano_set_int(vm, rv[0], vm->host.clock_us(vm->host.user_data, 0));
                        else if (xl > 0u && xs[0] == 'Z') nano_set_int(vm, rv[0], 0);
                        else if (xl > 0u && xs[0] == 'N') { if (nano_set_str(vm, rv[0], "UTC;UTC", 7u) != RXNANO_OK) NANO_OOM(); }
                        else {
                            int64_t us = vm->host.clock_us(vm->host.user_data, 1);
                            int64_t day_us = INT64_C(86400000000);
                            nano_set_int(vm, rv[0], ((us % day_us) + day_us) % day_us);
                        }
                        break;
                    }
                    case 3u: { /* RXVERS */
                        char vbuf[96];
                        const char *bits = (sizeof(void *) == 4u) ? "32" : "64";
                        snprintf(vbuf, sizeof(vbuf), "rxnano %s RXBIN009 20261231", bits);
                        if (nano_set_str(vm, rv[0], vbuf, strlen(vbuf)) != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    case 4u: { /* GETENV */
                        const char *ks, *val = NULL; size_t kl;
                        nano_get_str_view(rv[1], &ks, &kl, NULL);
                        if (kl == 18u && memcmp(ks, "__CREXX_VM_PROFILE", 18u) == 0) val = RXNANO_PROFILE_NAME;
                        else if (kl == 15u && memcmp(ks, "__CREXX_VM_CAPS", 15u) == 0) val = rxnano_active_caps(vm);
                        else if (kl == 24u && memcmp(ks, "__CREXX_VM_EXCLUDED_CAPS", 24u) == 0) val = rxnano_excluded_caps(vm);
                        else if (kl == 18u && memcmp(ks, "__CREXX_VM_DECIMAL", 18u) == 0) val = RXNANO_DECIMAL_NAME;
                        else if (vm->host.getenv_str) {
                            char kbuf[128], *kp;
                            kp = (kl + 1u <= sizeof(kbuf)) ? kbuf : nano_strdup_len(vm, ks, kl);
                            if (!kp) NANO_OOM();
                            if (kp == kbuf) { memcpy(kbuf, ks, kl); kbuf[kl] = '\0'; }
                            val = vm->host.getenv_str(vm->host.user_data, kp);
                            if (kp != kbuf) nano_free(vm, kp);
                        }
                        if (!val) val = "";
                        if (nano_set_str(vm, rv[0], val, strlen(val)) != RXNANO_OK) NANO_OOM();
                        break;
                    }
                    case 5u: { /* RXHASH (32-bit FNV-1a clamped to string byte length) */
                        const char *s; size_t l, chars = 0u, n, i;
                        int64_t req = nano_get_int(rv[2]);
                        uint32_t h = UINT32_C(2166136261);
                        nano_get_str_view(rv[1], &s, &l, NULL);
                        if (!nano_utf8_validate(s, l, &chars))
                            NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 string");
                        n = (req <= 0) ? 0u : ((uint64_t)req > (uint64_t)l ? l : (size_t)req);
                        for (i = 0u; i < n; i++) {
                            h ^= (uint8_t)s[i];
                            h *= UINT32_C(16777619);
                        }
                        nano_set_int(vm, rv[0], (int64_t)h);
                        break;
                    }
                    default: break;
                }
                break;
            }

            case SEM_SIGNAL_RAISE: {
                const char *ns; size_t nl;
                int sc;
                nano_get_str_view(rv[0], &ns, &nl, NULL);
                sc = nano_str_to_sig(ns, nl);
                if (sc == RXSIGNAL_MAX)
                    NANO_PANIC(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal name");
                switch (d->subop) {
                    case 0u: /* SIGNAL_S */
                    case 5u: /* SIGNAL_R */
                        nano_raise_sig_msg(vm, sc, NULL, mod->mod_index, inst_pc);
                        goto check_signals;
                    case 1u: /* SIGNALT_SR */
                        if (nano_get_int(rv[1]) != 0) {
                            nano_raise_sig_msg(vm, sc, NULL, mod->mod_index, inst_pc);
                            goto check_signals;
                        }
                        break;
                    case 2u: /* SIGNAL_SS */
                    case 3u: /* SIGNAL_SR */
                    case 6u: /* SIGNAL_RR */
                        nano_raise_sig_payload(vm, sc, rv[1], mod->mod_index, inst_pc);
                        goto check_signals;
                    case 4u: /* SIGNALT_SSR */
                        if (nano_get_int(rv[2]) != 0) {
                            nano_raise_sig_payload(vm, sc, rv[1], mod->mod_index, inst_pc);
                            goto check_signals;
                        }
                        break;
                    case 7u: { /* SIGRAISEAT_STRING_REG_REG */
                        const nano_obj *eo = nano_get_obj(rv[2]);
                        const nano_obj *ro;
                        uint32_t smod, spc;
                        if (!eo || !eo->custom_type ||
                            strcmp(eo->custom_type, RXVM_RUNTIME_SIGNAL_TYPE_NAME) != 0 ||
                            eo->num_attrs < 5u || nano_get_int(eo->attrs[0]) != 1)
                            NANO_PANIC(RXSIGNAL_INVALID_ARGUMENTS, "Invalid SIGRAISEAT event");
                        ro = nano_get_obj(eo->attrs[4]);
                        if (!ro || ro->num_attrs < 3u ||
                            nano_get_int(ro->attrs[1]) < 0 || nano_get_int(ro->attrs[2]) < 0)
                            NANO_PANIC(RXSIGNAL_INVALID_ARGUMENTS, "Invalid SIGRAISEAT event");
                        smod = (uint32_t)nano_get_int(ro->attrs[1]);
                        spc  = (uint32_t)nano_get_int(ro->attrs[2]);
                        nano_raise_sig_payload(vm, sc, rv[1], smod, spc);
                        goto check_signals;
                    }
                    default: break;
                }
                break;
            }

            case SEM_SIG_POLICY: {
                unsigned int sop_idx = (d->subop <= 2u) ? 0u : ((d->subop == 5u || d->subop == 7u) ? 2u : 1u);
                const char *ns; size_t nl;
                int sc;
                nano_sig_entry se;
                nano_get_str_view(rv[sop_idx], &ns, &nl, NULL);
                sc = nano_str_to_sig(ns, nl);
                if (sc == RXSIGNAL_MAX || sc == RXSIGNAL_KILL)
                    NANO_PANIC(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid or unmaskable signal name");
                memset(&se, 0, sizeof(se));
                se.sig_code = (uint8_t)sc;
                switch (d->subop) {
                    case 0u: se.policy = NANO_SIG_POL_IGNORE; break;
                    case 1u: se.policy = NANO_SIG_POL_HALT; break;
                    case 2u: se.policy = NANO_SIG_POL_SHALT; break;
                    case 3u: /* SIGBR */
                        if (raw_u[0] >= mod->code_hw_len)
                            NANO_PANIC(RXSIGNAL_INVALID_ARGUMENTS, "Invalid signal branch target");
                        se.policy = NANO_SIG_POL_BR;
                        se.target_pc = raw_u[0];
                        break;
                    case 4u: /* SIGCALL */
                    case 6u: { /* SIGTRAP */
                        uint32_t pidx = nano_mod_find_proc_idx(mod, raw_u[0]);
                        if (pidx >= mod->num_procs || mod->resolved_procs[pidx] == 0u)
                            NANO_PANIC(RXSIGNAL_INVALID_ARGUMENTS, "Invalid signal handler target");
                        se.policy = (d->subop == 4u) ? NANO_SIG_POL_CALL : NANO_SIG_POL_TRAP;
                        se.proc_handle = mod->resolved_procs[pidx];
                        break;
                    }
                    case 5u: { /* SIGCALLBR */
                        uint32_t pidx = nano_mod_find_proc_idx(mod, raw_u[1]);
                        if (raw_u[0] >= mod->code_hw_len || pidx >= mod->num_procs ||
                            mod->resolved_procs[pidx] == 0u)
                            NANO_PANIC(RXSIGNAL_INVALID_ARGUMENTS, "Invalid signal handler or branch target");
                        se.policy = NANO_SIG_POL_CALLBR;
                        se.target_pc = raw_u[0];
                        se.proc_handle = mod->resolved_procs[pidx];
                        break;
                    }
                    case 7u: /* SIGCATCH */
                        if (raw_u[0] >= mod->code_hw_len || raw_u[1] >= frame->num_locals)
                            NANO_PANIC(RXSIGNAL_INVALID_ARGUMENTS, "Invalid SIGCATCH target or register");
                        se.policy = NANO_SIG_POL_CATCH;
                        se.target_pc = raw_u[0];
                        se.catch_reg = (uint16_t)raw_u[1];
                        break;
                    default: break;
                }
                if (!nano_frame_set_sig(vm, frame, &se)) NANO_OOM();
                break;
            }

            case SEM_SIG_STACK: {
                if (d->subop == 0u || d->subop == 1u) {
                    const char *ns; size_t nl;
                    int sc;
                    nano_get_str_view(rv[0], &ns, &nl, NULL);
                    sc = nano_str_to_sig(ns, nl);
                    if (sc == RXSIGNAL_MAX || sc == RXSIGNAL_KILL)
                        NANO_PANIC(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal name");
                    if (d->subop == 0u) {
                        if (!nano_frame_push_sig(vm, frame, sc)) NANO_OOM();
                    } else {
                        if (!nano_frame_pop_sig(vm, frame, sc))
                            NANO_PANIC(RXSIGNAL_INVALID_SIGNAL_CODE, "Missing saved signal handler for SIGPOP");
                    }
                } else if (d->subop == 2u || d->subop == 3u) {
                    /* SIGPUSHM_INT (2) / SIGPOPM_INT (3) */
                    int64_t raw_m = raw_i[0];
                    uint32_t mask;
                    int sig;
                    if (raw_m <= 0 || ((uint64_t)raw_m & ~UINT64_C(0x7FFFFFFE)) != 0u)
                        NANO_PANIC(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid or untrappable signal bitmask");
                    mask = (uint32_t)raw_m;
                    if (d->subop == 2u) {
                        for (sig = 2; sig < RXSIGNAL_MAX; sig++) {
                            if (mask & (1u << (sig - 1))) {
                                if (!nano_frame_push_sig(vm, frame, sig)) NANO_OOM();
                            }
                        }
                    } else {
                        for (sig = RXSIGNAL_MAX - 1; sig >= 2; sig--) {
                            if (mask & (1u << (sig - 1))) {
                                if (!nano_frame_pop_sig(vm, frame, sig))
                                    NANO_PANIC(RXSIGNAL_INVALID_SIGNAL_CODE, "Missing saved signal handler for SIGPOPM");
                            }
                        }
                    }
                } else {
                    /* SIGCATCHM_ID_REG_INT (4) */
                    int64_t raw_m = raw_i[2];
                    uint32_t mask;
                    int sig;
                    if (raw_m <= 0 || ((uint64_t)raw_m & ~UINT64_C(0x7FFFFFFE)) != 0u)
                        NANO_PANIC(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid or untrappable signal bitmask");
                    if (raw_u[0] >= mod->code_hw_len || raw_u[1] >= frame->num_locals)
                        NANO_PANIC(RXSIGNAL_INVALID_ARGUMENTS, "Invalid SIGCATCHM target or register");
                    mask = (uint32_t)raw_m;
                    for (sig = 2; sig < RXSIGNAL_MAX; sig++) {
                        if (mask & (1u << (sig - 1))) {
                            nano_sig_entry se;
                            memset(&se, 0, sizeof(se));
                            se.policy = NANO_SIG_POL_CATCH;
                            se.sig_code = (uint8_t)sig;
                            se.target_pc = raw_u[0];
                            se.catch_reg = (uint16_t)raw_u[1];
                            if (!nano_frame_set_sig(vm, frame, &se)) NANO_OOM();
                        }
                    }
                }
                break;
            }

            case SEM_BP: {
                if (d->subop == 0u) {
                    uint32_t pidx = nano_mod_find_proc_idx(mod, raw_u[0]);
                    if (pidx < mod->num_procs) vm->bpon_proc_handle = mod->resolved_procs[pidx];
                    vm->bpon_enabled = 1u;
                } else if (d->subop == 1u) {
                    vm->bpon_enabled = 1u;
                } else {
                    vm->bpon_enabled = 0u;
                }
                break;
            }

            case SEM_FIBER: {
                uint32_t next_hw = (uint32_t)(pc_ptr - code);
                /* Reject fiber fork/park/yield across pinned C callback boundaries */
                if (stop_below_frame != NULL || nano_frame_is_c_pinned(frame)) {
                    nano_set_int(vm, rv[0], NANO_FIBER_ERR_C_PINNED);
                    NANO_SIGNAL(RXSIGNAL_FAILURE, "Fiber operation forbidden across C callback boundary");
                }
                if (!vm->active_fiber) {
                    nano_frame *rf = frame;
                    while (rf->parent) rf = rf->parent;
                    nano_fiber_ensure_init(vm, rf);
                }

                if (d->subop == 0u) {
                    /* FIBERFORK_REG_REG_INT_REG: REPLY frame split */
                    int64_t mode = raw_i[2];
                    nano_frame *parent = frame->parent;
                    uint32_t parent_ret_pc = frame->return_pc;
                    nano_fiber *child_fib;
                    nano_fiber_chunk *chunk = NULL;
                    nano_frame *detached;
                    uint32_t cid;

                    if (mode != 0 && mode != 1) {
                        nano_set_int(vm, rv[0], NANO_FIBER_ERR_INVALID_MODE);
                        NANO_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS, "Invalid FIBERFORK REPLY mode");
                    }
                    if (!parent) {
                        nano_set_int(vm, rv[0], NANO_FIBER_ERR_NO_CALLER);
                        NANO_SIGNAL(RXSIGNAL_FAILURE, "FIBERFORK REPLY requires a caller frame");
                    }
                    if (frame->return_reg) {
                        if (nano_val_copy(vm, frame->return_reg, rv[3]) != RXNANO_OK) NANO_OOM();
                    }
                    cid = vm->next_fiber_id++;
                    nano_set_int(vm, rv[0], NANO_FIBER_OK);
                    nano_set_int(vm, rv[1], (int64_t)cid);

                    /* Expire any escaping REFMAKE descriptors to old stack address if needed;
                     * nano_frame_detach_to_chunk relocates active_refs and pops frame bytes! */
                    frame->current_pc = next_hw;
                    detached = nano_frame_detach_to_chunk(vm, frame, &chunk);
                    if (!detached) {
                        nano_set_int(vm, rv[0], NANO_FIBER_ERR_NO_MEMORY);
                        NANO_OOM();
                    }
                    child_fib = (nano_fiber *)nano_zalloc(vm, sizeof(nano_fiber));
                    if (!child_fib) NANO_OOM();
                    child_fib->fiber_id = cid;
                    child_fib->top_frame = detached;
                    child_fib->resume_pc = next_hw;
                    child_fib->top_chunk = chunk;
                    child_fib->next_all = vm->all_fibers;
                    vm->all_fibers = child_fib;

                    /* Parent fiber continues at saved parent_ret_pc */
                    vm->active_fiber->top_frame = parent;
                    vm->active_fiber->resume_pc = parent_ret_pc;

                    if (mode == 1) {
                        /* CHILD_FIRST: queue parent runnable, run detached child immediately */
                        nano_fiber_enqueue_run(vm, vm->active_fiber);
                        child_fib->state = NANO_FIBER_RUNNING;
                        vm->active_fiber = child_fib;
                        frame = detached;
                    } else {
                        /* PARENT_FIRST: queue child runnable, continue parent */
                        nano_fiber_enqueue_run(vm, child_fib);
                        frame = parent;
                    }
                    vm->current_frame = frame;
                    mod = frame->mod;
                    code = mod->code;
                    pc_ptr = code + vm->active_fiber->resume_pc;
                } else if (d->subop == 1u) {
                    /* FIBERFORK_REG_REG_PROC_REG: async procedure spawn */
                    uint32_t pidx = nano_mod_find_proc_idx(mod, raw_u[2]);
                    uint32_t ph = (pidx < mod->num_procs) ? mod->resolved_procs[pidx] : 0u;
                    uint32_t tmod_i, tprc_i, cid;
                    rxnano_module *tmod;
                    nano_fiber_chunk *chunk;
                    nano_fiber *child_fib, *saved_fib;
                    nano_frame *child_root;
                    nano_value *arg_ptr[1];
                    size_t cbytes;

                    if (ph == 0u || (ph & NANO_PROC_NATIVE_BIT) != 0u)
                        NANO_SIGNAL(RXSIGNAL_FUNCTION_NOT_FOUND, "FIBERFORK requires a bytecode procedure");
                    tmod_i = NANO_HANDLE_MOD(ph);
                    tprc_i = NANO_HANDLE_PROC(ph);
                    tmod = vm->modules[tmod_i];

                    cbytes = NANO_FIBER_CHUNK_DEFAULT_BYTES;
                    chunk = (nano_fiber_chunk *)nano_zalloc(vm, offsetof(nano_fiber_chunk, data) + cbytes);
                    child_fib = (nano_fiber *)nano_zalloc(vm, sizeof(nano_fiber));
                    if (!chunk || !child_fib) NANO_OOM();
                    chunk->cap = cbytes;
                    cid = vm->next_fiber_id++;
                    child_fib->fiber_id = cid;
                    child_fib->top_chunk = chunk;
                    child_fib->next_all = vm->all_fibers;
                    vm->all_fibers = child_fib;

                    arg_ptr[0] = rv[3];
                    saved_fib = vm->active_fiber;
                    vm->active_fiber = child_fib;
                    vm->current_frame = NULL;
                    child_root = nano_frame_push(vm, tmod, tprc_i, 1u, arg_ptr, NULL, 0u);
                    vm->current_frame = frame;
                    vm->active_fiber = saved_fib;
                    if (!child_root) NANO_OOM();
                    /* Store detached copy of arg1 in child_root's first spare owned slot! */
                    {
                        uint16_t a1_slot = (uint16_t)(child_root->num_locals + child_root->num_globals + 1u);
                        nano_value *owned_a1 = &child_root->owned[child_root->num_locals + 1u];
                        if (nano_val_copy(vm, owned_a1, rv[3]) != RXNANO_OK) NANO_OOM();
                        child_root->locals[a1_slot] = owned_a1;
                    }
                    child_fib->top_frame = child_root;
                    child_fib->resume_pc = child_root->current_pc;
                    nano_fiber_enqueue_run(vm, child_fib);

                    nano_set_int(vm, rv[0], NANO_FIBER_OK);
                    nano_set_int(vm, rv[1], (int64_t)cid);
                } else if (d->subop == 2u) {
                    /* FIBERPARK_REG_REG_REG: status, wake_tag, timeout_us */
                    int64_t tag = nano_get_int(rv[1]);
                    int64_t tus = nano_get_int(rv[2]);
                    nano_fiber *cur_f = vm->active_fiber;
                    nano_fiber *next_f;

                    if (tus > 0 && !vm->host.clock_us)
                        NANO_SIGNAL(RXSIGNAL_NOT_IMPLEMENTED, "Timed FIBERPARK requires CLOCK service");
                    if (tag == 0 && tus == 0) {
                        /* Zero-timeout poll / yield */
                        nano_set_int(vm, rv[0], NANO_FIBER_TIMEOUT);
                        break;
                    }
                    cur_f->top_frame = frame;
                    cur_f->resume_pc = next_hw;
                    cur_f->status_reg = rv[0];
                    cur_f->wake_tag = tag;
                    cur_f->state = NANO_FIBER_PARKED;
                    if (tus > 0) {
                        cur_f->has_deadline = 1u;
                        cur_f->deadline_us = vm->host.clock_us(vm->host.user_data, 0) + tus;
                    } else {
                        cur_f->has_deadline = 0u;
                    }
                    cur_f->next_queue = vm->park_head;
                    vm->park_head = cur_f;

                    nano_fiber_drain_deadlines(vm, 1);
                    next_f = nano_fiber_dequeue_run(vm);
                    if (!next_f) {
                        /* Deadlock! Remove cur_f from park_head so SIGCATCH on cur_f can trap RXSIGNAL_FAILURE! */
                        nano_fiber **pp = &vm->park_head;
                        while (*pp) {
                            if (*pp == cur_f) { *pp = cur_f->next_queue; break; }
                            pp = &(*pp)->next_queue;
                        }
                        cur_f->state = NANO_FIBER_RUNNING;
                        cur_f->next_queue = NULL;
                        NANO_SIGNAL(RXSIGNAL_FAILURE, "Cooperative fiber deadlock: no runnable or timed fibers");
                    }
                    next_f->state = NANO_FIBER_RUNNING;
                    vm->active_fiber = next_f;
                    frame = next_f->top_frame;
                    vm->current_frame = frame;
                    mod = frame->mod;
                    code = mod->code;
                    pc_ptr = code + next_f->resume_pc;
                } else {
                    /* FIBERYIELD_REG_REG: status, wake_tag */
                    int64_t tag = nano_get_int(rv[1]);
                    nano_fiber *cur_f = vm->active_fiber;
                    nano_fiber *next_f;
                    if (tag != 0) nano_fiber_wake_tag(vm, tag);
                    nano_fiber_drain_deadlines(vm, 0);
                    nano_set_int(vm, rv[0], NANO_FIBER_OK);
                    if (vm->run_head) {
                        cur_f->top_frame = frame;
                        cur_f->resume_pc = next_hw;
                        nano_fiber_enqueue_run(vm, cur_f);
                        next_f = nano_fiber_dequeue_run(vm);
                        next_f->state = NANO_FIBER_RUNNING;
                        vm->active_fiber = next_f;
                        frame = next_f->top_frame;
                        vm->current_frame = frame;
                        mod = frame->mod;
                        code = mod->code;
                        pc_ptr = code + next_f->resume_pc;
                    }
                }
                break;
            }

            case SEM_FS_IO: {
                if (!vm->host.vfs_open) {
                    NANO_SIGNAL(RXSIGNAL_NOT_IMPLEMENTED,
                                "File stream instructions are not supported in this build");
                }
                switch (d->subop) {
                    case 0u: { /* FOPEN rOut, rPath, rMode */
                        const char *ps, *ms; size_t pl, ml;
                        char *pstr, *mstr;
                        nano_get_str_view(rv[1], &ps, &pl, NULL);
                        nano_get_str_view(rv[2], &ms, &ml, NULL);
                        if (pl == 6u && memcmp(ps, "stdout", 6u) == 0) {
                            nano_set_int(vm, rv[0], NANO_FD_STDOUT);
                        } else if (pl == 6u && memcmp(ps, "stderr", 6u) == 0) {
                            nano_set_int(vm, rv[0], NANO_FD_STDERR);
                        } else if (pl == 5u && memcmp(ps, "stdin", 5u) == 0) {
                            nano_set_int(vm, rv[0], NANO_FD_STDIN);
                        } else {
                            void *fh;
                            pstr = nano_strdup_len(vm, ps, pl);
                            mstr = nano_strdup_len(vm, ms, ml);
                            if (!pstr || !mstr) { nano_free(vm, pstr); nano_free(vm, mstr); NANO_OOM(); }
                            fh = vm->host.vfs_open(vm->host.user_data, pstr, mstr);
                            nano_free(vm, pstr); nano_free(vm, mstr);
                            nano_set_int(vm, rv[0], fh ? nano_vfs_alloc_fd(vm, fh) : 0);
                        }
                        break;
                    }
                    case 1u: { /* FCLOSE rRc, rFd */
                        int64_t fd = nano_get_int(rv[1]);
                        void *fh = nano_vfs_lookup_fd(vm, fd);
                        if (fd >= 1 && fd <= 3) nano_set_int(vm, rv[0], 0);
                        else if (!fh) nano_set_int(vm, rv[0], -1);
                        else {
                            int rc = vm->host.vfs_close ? vm->host.vfs_close(vm->host.user_data, fh) : 0;
                            vm->open_files[fd - 4] = NULL;
                            nano_set_int(vm, rv[0], rc);
                        }
                        break;
                    }
                    case 2u: { /* FFLUSH rRc, rFd */
                        int64_t fd = nano_get_int(rv[1]);
                        void *fh = nano_vfs_lookup_fd(vm, fd);
                        int rc = 0;
                        if (fh && vm->host.vfs_ctl)
                            rc = vm->host.vfs_ctl(vm->host.user_data, fh, RXNANO_VFS_FLUSH);
                        nano_set_int(vm, rv[0], rc);
                        break;
                    }
                    case 3u: { /* FREADB rBin, rFd, rBytes */
                        int64_t fd = nano_get_int(rv[1]), req = nano_get_int(rv[2]);
                        void *fh = nano_vfs_lookup_fd(vm, fd);
                        nano_bin *b;
                        long got;
                        if (req < 0 || !fh || !vm->host.vfs_read)
                            NANO_SIGNAL(RXSIGNAL_FAILURE, "Invalid binary read");
                        b = nano_ensure_writable_bin(vm, rv[0], (size_t)req);
                        if (!b) NANO_OOM();
                        got = (req == 0) ? 0 : vm->host.vfs_read(vm->host.user_data, fh, b->data, (size_t)req, 0);
                        if (got < 0) got = 0;
                        b->byte_len = (uint32_t)got;
                        break;
                    }
                    case 4u: { /* FREADLINE rStr, rFd */
                        int rsig = 0;
                        const char *rmsg = NULL;
                        if (nano_read_line_fd(vm, nano_get_int(rv[1]), 0, rv[0], &rsig, &rmsg) != RXNANO_OK)
                            NANO_OOM();
                        if (rsig) NANO_SIGNAL(rsig, rmsg);
                        break;
                    }
                    case 5u: { /* FREADCDPT rStr, rFd (single-domain .string output) */
                        int64_t fd = nano_get_int(rv[1]);
                        void *fh = nano_vfs_lookup_fd(vm, fd);
                        char cbuf[4];
                        long got;
                        size_t need = 1u, chars = 0u;
                        if (!fh || !vm->host.vfs_read) NANO_SIGNAL(RXSIGNAL_FAILURE, "File not open");
                        got = vm->host.vfs_read(vm->host.user_data, fh, cbuf, 1u, 0);
                        if (got <= 0) {
                            if (nano_set_str(vm, rv[0], "", 0u) != RXNANO_OK) NANO_OOM();
                        } else {
                            unsigned char b0 = (unsigned char)cbuf[0];
                            if (b0 >= 240u) need = 4u;
                            else if (b0 >= 224u) need = 3u;
                            else if (b0 >= 128u) need = 2u;
                            if (need > 1u) {
                                got = vm->host.vfs_read(vm->host.user_data, fh, cbuf + 1, need - 1u, 0);
                                if (got != (long)(need - 1u))
                                    NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Truncated UTF-8 codepoint");
                            }
                            if (!nano_utf8_validate(cbuf, need, &chars))
                                NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 codepoint");
                            if (nano_set_str(vm, rv[0], cbuf, need) != RXNANO_OK)
                                NANO_OOM();
                        }
                        break;
                    }
                    case 6u: { /* FWRITE rFd, rStr */
                        int64_t fd = nano_get_int(rv[0]);
                        const char *sp; size_t sl;
                        nano_get_str_view(rv[1], &sp, &sl, NULL);
                        if (fd == NANO_FD_STDOUT || fd == NANO_FD_STDERR) {
                            nano_write_host(vm, sp, sl, fd == NANO_FD_STDERR);
                        } else {
                            void *fh = nano_vfs_lookup_fd(vm, fd);
                            if (fh && vm->host.vfs_write && sl > 0u)
                                (void)vm->host.vfs_write(vm->host.user_data, fh, sp, sl);
                        }
                        break;
                    }
                    case 7u: { /* FWRITEB rFd, rBin */
                        int64_t fd = nano_get_int(rv[0]);
                        const unsigned char *bp; size_t bl;
                        nano_get_bin_view(rv[1], &bp, &bl);
                        if (fd == NANO_FD_STDOUT || fd == NANO_FD_STDERR) {
                            nano_write_host(vm, (const char *)bp, bl, fd == NANO_FD_STDERR);
                        } else {
                            void *fh = nano_vfs_lookup_fd(vm, fd);
                            if (fh && vm->host.vfs_write && bl > 0u)
                                (void)vm->host.vfs_write(vm->host.user_data, fh, bp, bl);
                        }
                        break;
                    }
                    case 8u: { /* FWRITECDPT rFd, rCp */
                        int64_t fd = nano_get_int(rv[0]);
                        char cb[4];
                        size_t clen = nano_utf8_encode_cp((uint32_t)nano_get_int(rv[1]), cb);
                        if (clen == 0u) NANO_SIGNAL(RXSIGNAL_UNICODE_ERROR, "Invalid Unicode scalar");
                        if (fd == NANO_FD_STDOUT || fd == NANO_FD_STDERR) {
                            nano_write_host(vm, cb, clen, fd == NANO_FD_STDERR);
                        } else {
                            void *fh = nano_vfs_lookup_fd(vm, fd);
                            if (fh && vm->host.vfs_write)
                                (void)vm->host.vfs_write(vm->host.user_data, fh, cb, clen);
                        }
                        break;
                    }
                    case 9u:   /* FEOF rOut, rFd */
                    case 10u: { /* FERROR rOut, rFd */
                        int64_t fd = nano_get_int(rv[1]);
                        void *fh = nano_vfs_lookup_fd(vm, fd);
                        int op_ctl = (d->subop == 9u) ? RXNANO_VFS_EOF : RXNANO_VFS_ERROR;
                        int res = (fh && vm->host.vfs_ctl)
                                  ? vm->host.vfs_ctl(vm->host.user_data, fh, op_ctl) : 0;
                        nano_set_int(vm, rv[0], res);
                        break;
                    }
                    default: break;
                }
                break;
            }

            case SEM_UNSUPPORTED_CAP:
                if (d->subop == 1u)
                    NANO_SIGNAL(RXSIGNAL_NOT_IMPLEMENTED, "Network/TLS instructions are not supported in rxnano");
                else if (d->subop == 2u)
                    NANO_SIGNAL(RXSIGNAL_NOT_IMPLEMENTED, "OS-thread channel instructions are not supported in rxnano");
                else
                    NANO_SIGNAL(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in rxnano");
                break;
        }
        continue;

check_signals:
        if (vm->pending_sig != RXSIGNAL_NONE) {
            int sig = vm->pending_sig;
            nano_sig_entry handler;
            nano_frame *owner_frame = NULL;
            uint32_t sig_mod = vm->has_sig_origin ? vm->pending_sig_mod : mod->mod_index;
            uint32_t sig_pc  = vm->has_sig_origin ? vm->pending_sig_pc : (uint32_t)(pc_ptr - code);

            vm->pending_sig = RXSIGNAL_NONE;
            vm->has_sig_origin = 0;

            nano_resolve_sig_handler(frame, sig, &handler, &owner_frame);

            /* Do not unwind past stop_below_frame (synchronous C callback boundary) */
            if (stop_below_frame != NULL) {
                const nano_frame *chk = frame;
                int owner_inside = 0;
                while (chk && chk != stop_below_frame) {
                    if (chk == owner_frame) { owner_inside = 1; break; }
                    chk = chk->parent;
                }
                if (!owner_inside) {
                    /* Re-post signal to outer execution loop and unwind this sync call */
                    vm->pending_sig = sig;
                    vm->pending_sig_mod = sig_mod;
                    vm->pending_sig_pc = sig_pc;
                    vm->has_sig_origin = 1;
                    (void)nano_unwind_to(vm, frame, stop_below_frame);
                    vm->current_frame = stop_below_frame;
                    return RXNANO_ERR_UNHANDLED;
                }
            }

            if (handler.policy == NANO_SIG_POL_IGNORE) {
                if (vm->has_sig_payload) {
                    nano_val_clear(vm, &vm->pending_sig_payload);
                    vm->has_sig_payload = 0u;
                }
                continue;
            }

            if (handler.policy == NANO_SIG_POL_HALT || handler.policy == NANO_SIG_POL_SHALT) {
                if (vm->has_sig_payload) {
                    nano_val_clear(vm, &vm->pending_sig_payload);
                    vm->has_sig_payload = 0u;
                }
                if (handler.policy == NANO_SIG_POL_HALT) {
                    nano_format_panic_stderr(vm, sig, vm->pending_sig_msg, sig_mod, sig_pc);
                    *out_exit_rc = sig;
                    return RXNANO_ERR_UNHANDLED;
                }
                *out_exit_rc = 0;
                return RXNANO_OK;
            }

            /* Unwind frames down to owner_frame for BR / CATCH / CALLBR */
            if (handler.policy == NANO_SIG_POL_BR ||
                handler.policy == NANO_SIG_POL_CATCH ||
                handler.policy == NANO_SIG_POL_CALLBR) {
                frame = nano_unwind_to(vm, frame, owner_frame);
                if (vm->active_fiber) vm->active_fiber->top_frame = frame;
                vm->current_frame = frame;
                mod = frame->mod;
                code = mod->code;
            }

            if (handler.policy == NANO_SIG_POL_BR) {
                if (vm->has_sig_payload) {
                    nano_val_clear(vm, &vm->pending_sig_payload);
                    vm->has_sig_payload = 0u;
                }
                pc_ptr = code + handler.target_pc;
                continue;
            }

            if (handler.policy == NANO_SIG_POL_CATCH) {
                nano_value raw_ev;
                nano_val_init(&raw_ev);
                if (nano_build_raw_interrupt(vm, &raw_ev, sig, sig_mod, sig_pc,
                                             vm->pending_sig_msg,
                                             vm->has_sig_payload ? &vm->pending_sig_payload : NULL) != RXNANO_OK ||
                    nano_build_runtime_signal(vm, frame->locals[handler.catch_reg], &raw_ev) != RXNANO_OK) {
                    nano_val_clear(vm, &raw_ev);
                    nano_format_panic_stderr(vm, RXSIGNAL_FAILURE, "Out of memory delivering signal", sig_mod, sig_pc);
                    *out_exit_rc = RXSIGNAL_FAILURE;
                    return RXNANO_ERR_UNHANDLED;
                }
                nano_val_clear(vm, &raw_ev);
                if (vm->has_sig_payload) {
                    nano_val_clear(vm, &vm->pending_sig_payload);
                    vm->has_sig_payload = 0u;
                }
                pc_ptr = code + handler.target_pc;
                continue;
            }

            /* SIGCALL / SIGCALLBR / SIGTRAP */
            {
                nano_value raw_ev;
                uint32_t ret_hw = (handler.policy == NANO_SIG_POL_CALLBR)
                                  ? handler.target_pc : (uint32_t)(pc_ptr - code);
                uint32_t ph = handler.proc_handle;
                nano_val_init(&raw_ev);
                if (nano_build_raw_interrupt(vm, &raw_ev, sig, sig_mod, sig_pc,
                                             vm->pending_sig_msg,
                                             vm->has_sig_payload ? &vm->pending_sig_payload : NULL) != RXNANO_OK) {
                    nano_val_clear(vm, &raw_ev);
                    *out_exit_rc = RXSIGNAL_FAILURE;
                    return RXNANO_ERR_UNHANDLED;
                }
                if (vm->has_sig_payload) {
                    nano_val_clear(vm, &vm->pending_sig_payload);
                    vm->has_sig_payload = 0u;
                }
                if (ph & NANO_PROC_NATIVE_BIT) {
                    nano_value *argv1[1];
                    nano_value nret, nsig;
                    argv1[0] = &raw_ev;
                    nano_val_init(&nret); nano_val_init(&nsig);
                    (void)nano_rxpa_invoke(vm, ph & ~NANO_PROC_NATIVE_BIT, 1, argv1, &nret, &nsig);
                    nano_val_clear(vm, &nret); nano_val_clear(vm, &nsig);
                    nano_val_clear(vm, &raw_ev);
                    pc_ptr = code + ret_hw;
                } else {
                    rxnano_module *tmod = vm->modules[NANO_HANDLE_MOD(ph)];
                    uint32_t tprc = NANO_HANDLE_PROC(ph);
                    nano_value *argv1[1];
                    nano_value *owned_arg;
                    nano_value *trap_ret = NULL;
                    nano_frame *hframe;
                    owned_arg = (nano_value *)nano_zalloc(vm, sizeof(nano_value));
                    if (!owned_arg) { nano_val_clear(vm, &raw_ev); *out_exit_rc = RXSIGNAL_FAILURE; return RXNANO_ERR_UNHANDLED; }
                    nano_val_move(vm, owned_arg, &raw_ev);
                    argv1[0] = owned_arg;
                    if (handler.policy == NANO_SIG_POL_TRAP) {
                        trap_ret = (nano_value *)nano_zalloc(vm, sizeof(nano_value));
                    }
                    hframe = nano_frame_push(vm, tmod, tprc, 1u, argv1, trap_ret, ret_hw);
                    if (!hframe) { *out_exit_rc = RXSIGNAL_FAILURE; return RXNANO_ERR_UNHANDLED; }
                    hframe->is_interrupt = (handler.policy == NANO_SIG_POL_TRAP) ? (uint8_t)sig : 0u;
                    if (vm->active_fiber) vm->active_fiber->top_frame = hframe;
                    frame = hframe;
                    vm->current_frame = frame;
                    mod = frame->mod;
                    code = mod->code;
                    pc_ptr = code + frame->current_pc;
                }
            }
        }
    }
}

/* Synchronous nested procedure invocation (for initializers, match predicates, _rxcheckpoint) */
int nano_exec_call_sync(rxnano_vm *vm, uint32_t proc_handle, int argc,
                        nano_value **argv, nano_value *ret_val, int pin_c_boundary) {
    nano_frame *saved_frame = vm->current_frame;
    int exit_rc = 0;

    if (proc_handle == 0u) return RXNANO_ERR_LINK;
    if (proc_handle & NANO_PROC_NATIVE_BIT) {
        nano_value nret, nsig;
        int rc;
        nano_val_init(&nret);
        nano_val_init(&nsig);
        rc = nano_rxpa_invoke(vm, proc_handle & ~NANO_PROC_NATIVE_BIT, argc, argv,
                              ret_val ? ret_val : &nret, &nsig);
        nano_val_clear(vm, &nret);
        nano_val_clear(vm, &nsig);
        vm->current_frame = saved_frame;
        return rc;
    }
    {
        uint32_t m_idx = NANO_HANDLE_MOD(proc_handle);
        uint32_t p_idx = NANO_HANDLE_PROC(proc_handle);
        rxnano_module *tmod;
        nano_frame *callee;
        int rc;
        if (m_idx >= vm->num_modules) return RXNANO_ERR_LINK;
        tmod = vm->modules[m_idx];
        if (p_idx >= tmod->num_procs || tmod->procs[p_idx].code_hw_off == UINT32_MAX)
            return RXNANO_ERR_LINK;
        callee = nano_frame_push(vm, tmod, p_idx, (uint16_t)argc, argv, ret_val, 0u);
        if (!callee) return RXNANO_ERR_NOMEM;
        if (pin_c_boundary) callee->c_pin_root = 1u;
        vm->current_frame = callee;
        vm->exec_depth++;
        rc = nano_exec_loop(vm, saved_frame, &exit_rc);
        if (vm->exec_depth > 0u) vm->exec_depth--;
        if (vm->exec_depth == 0u && vm->quarantined_objs) nano_drain_quarantined_objs(vm);
        vm->current_frame = saved_frame;
        return rc;
    }
}

/* Public entry point: run main() of the last loaded module */
int rxnano_run(rxnano_vm *vm, int argc, const char *const *argv, int *exit_rc) {
    rxnano_module *entry_mod = NULL;
    uint32_t main_proc_idx = UINT32_MAX;
    int m_idx;
    nano_value arg_arr_val;
    nano_value *arg_ptrs[1];
    int pass_argc = 0;
    nano_frame *root_frame;
    int rc, local_rc = 0;

    if (exit_rc) *exit_rc = 0;
    if (!vm || vm->num_modules == 0u) {
        nano_set_error(vm, "no modules loaded");
        return RXNANO_ERR_ARGS;
    }
    if (!vm->linked) {
        rc = rxnano_link(vm);
        if (rc != RXNANO_OK) return rc;
    }

    /* Locate main() in the last module defining a non-imported main procedure */
    for (m_idx = (int)vm->num_modules - 1; m_idx >= 0; m_idx--) {
        rxnano_module *m = vm->modules[m_idx];
        uint32_t p;
        for (p = 0u; p < m->num_procs; p++) {
            const rxnano_proc_desc *pd = &m->procs[p];
            const char *pname = pd->name;
            if (pd->code_hw_off != UINT32_MAX && strcmp(pname, "main") == 0) {
                entry_mod = m;
                main_proc_idx = p;
                break;
            }
        }
        if (entry_mod) break;
    }
    if (!entry_mod) {
        nano_set_error(vm, "no main() entry procedure found in loaded modules");
        return RXNANO_ERR_LINK;
    }

    /* Run entry module initializer(s) if present */
    rc = nano_ensure_module_initialized(vm, entry_mod);
    if (rc != RXNANO_OK) {
        if (exit_rc) *exit_rc = RXSIGNAL_FAILURE;
        return rc;
    }

    /* Build Level B .string[] argument vector in arg_arr_val (1-based attributes 1..argc) */
    nano_val_init(&arg_arr_val);
    if (argc > 0 && argv) {
        int i;
        nano_obj *ao;
        if (nano_obj_set_num_attrs(vm, &arg_arr_val, (size_t)argc) != RXNANO_OK)
            return RXNANO_ERR_NOMEM;
        ao = nano_get_obj(&arg_arr_val);
        for (i = 0; i < argc; i++) {
            const char *s = argv[i] ? argv[i] : "";
            if (nano_set_str(vm, ao->attrs[i], s, strlen(s)) != RXNANO_OK) {
                nano_val_clear(vm, &arg_arr_val);
                return RXNANO_ERR_NOMEM;
            }
        }
        arg_ptrs[0] = &arg_arr_val;
        pass_argc = 1;
    }

    root_frame = nano_frame_push(vm, entry_mod, main_proc_idx,
                                 (uint16_t)pass_argc, pass_argc ? arg_ptrs : NULL,
                                 NULL, 0u);
    if (!root_frame) {
        nano_val_clear(vm, &arg_arr_val);
        return RXNANO_ERR_NOMEM;
    }

    vm->current_frame = root_frame;
    vm->main_fiber.top_frame = root_frame;
    vm->main_fiber.state = NANO_FIBER_RUNNING;
    vm->main_fiber.is_main = 1u;
    vm->active_fiber = &vm->main_fiber;
    vm->all_fibers = &vm->main_fiber;
    vm->exec_depth++;
    rc = nano_exec_loop(vm, NULL, &local_rc);
    if (vm->exec_depth > 0u) vm->exec_depth--;

    /* Ensure any leftover frames on unhandled halt are popped cleanly */
    vm->current_frame = nano_unwind_to(vm, vm->current_frame, NULL);
    if (vm->exec_depth == 0u && vm->quarantined_objs) nano_drain_quarantined_objs(vm);

    nano_val_clear(vm, &arg_arr_val);
    if (exit_rc) *exit_rc = local_rc;
    return rc;
}
