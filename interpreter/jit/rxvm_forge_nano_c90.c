/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Nano-Forge Portable ISO C90 Code Emitter (NFG-AC-03):
 *   rxforge --runtime=rxnano --target=c90
 *
 * Lowers rxvm_auto_proc_desc[] SSA/CFG IR directly into strict ISO C90
 * (-std=c90 -pedantic -Wall -Wextra clean) over 16 B (ILP32) / 24 B (LP64)
 * nano_value and zero-.bss rxnano_forge_rt, requiring ZERO LLVM dependency.
 */

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rxvm_forge_nano_c90.h"
#include "../rxsignal.h"
#include "../../binutils/include/rxdefs.h"

typedef struct c90_lit_entry {
    unsigned char *bytes;
    uint32_t       len;
    uint32_t       id;
} c90_lit_entry;

typedef struct c90_lit_pool {
    c90_lit_entry *items;
    uint32_t       count;
    uint32_t       cap;
} c90_lit_pool;

static uint32_t c90_intern_lit(c90_lit_pool *pool, const void *data, uint32_t len) {
    uint32_t i;
    const unsigned char *b = (const unsigned char *)(data ? data : "");
    for (i = 0u; i < pool->count; i++) {
        if (pool->items[i].len == len &&
            (len == 0u || memcmp(pool->items[i].bytes, b, len) == 0)) {
            return pool->items[i].id;
        }
    }
    if (pool->count == pool->cap) {
        uint32_t ncap = pool->cap ? pool->cap * 2u : 64u;
        c90_lit_entry *ni = (c90_lit_entry *)realloc(pool->items, (size_t)ncap * sizeof(*ni));
        if (!ni) return 0u;
        pool->items = ni;
        pool->cap = ncap;
    }
    {
        unsigned char *copy = (unsigned char *)malloc((size_t)len + 1u);
        uint32_t id = pool->count;
        if (!copy) return 0u;
        if (len) memcpy(copy, b, len);
        copy[len] = 0u;
        pool->items[id].bytes = copy;
        pool->items[id].len   = len;
        pool->items[id].id    = id;
        pool->count++;
        return id;
    }
}

static void c90_free_lits(c90_lit_pool *pool) {
    uint32_t i;
    for (i = 0u; i < pool->count; i++) {
        free(pool->items[i].bytes);
    }
    free(pool->items);
    memset(pool, 0, sizeof(*pool));
}

static void emit_i64_const(FILE *fp, int64_t v) {
    if (v == INT64_MIN) {
        fputs("RXNF_I64_MIN", fp);
    } else if (v < 0) {
        uint64_t mag = UINT64_C(0) - (uint64_t)v;
        fprintf(fp, "(-RXNF_I64_C(%" PRIu64 "))", mag);
    } else {
        fprintf(fp, "RXNF_I64_C(%" PRId64 ")", v);
    }
}

static void emit_f64_const_bits(FILE *fp, int64_t raw_bits) {
    uint64_t u = (uint64_t)raw_bits;
    fprintf(fp, "rxnf_bits_f64(RXNF_U64_C(0x%016" PRIx64 "))", u);
}

static void emit_byte_array_decl(FILE *fp, const char *pfx, uint32_t id,
                                 const unsigned char *bytes, uint32_t len) {
    uint32_t i;
    fprintf(fp, "static const unsigned char %s_L%u[%uu] = {",
            pfx, (unsigned)id, (unsigned)(len + 1u));
    for (i = 0u; i < len; i++) {
        if ((i & 15u) == 0u) fputs("\n    ", fp);
        fprintf(fp, "0x%02xu, ", (unsigned)bytes[i]);
    }
    if ((len & 15u) == 0u) fputs("\n    ", fp);
    fputs("0x00u\n};\n", fp);
}

static int desc_is_used(const rxvm_auto_proc_desc *d, uint32_t r) {
    return r < d->nominal_slots && d->reg_flags &&
           (d->reg_flags[r] & RXVM_AUTO_REG_USED) != 0u;
}

static int desc_is_unboxed(const rxvm_auto_proc_desc *d, uint32_t r) {
    return r < d->nominal_slots && d->reg_flags &&
           (d->reg_flags[r] & RXVM_AUTO_REG_UNBOXED) != 0u;
}

static int desc_is_unboxed_f64(const rxvm_auto_proc_desc *d, uint32_t r) {
    return r < d->nominal_slots && d->reg_flags &&
           (d->reg_flags[r] & RXVM_AUTO_REG_UNBOXED_F64) != 0u;
}

static int desc_is_any_unboxed(const rxvm_auto_proc_desc *d, uint32_t r) {
    return desc_is_unboxed(d, r) || desc_is_unboxed_f64(d, r);
}

static int desc_is_const_ptr(const rxvm_auto_proc_desc *d, uint32_t r) {
    return r < d->nominal_slots && d->reg_flags &&
           (d->reg_flags[r] & RXVM_AUTO_REG_CONST_PTR) != 0u &&
           d->fixed_slot_ptrs && d->fixed_slot_ptrs[r] != NULL;
}

static const char *cmp_c_op(uint8_t subop) {
    switch ((rxvm_auto_cmp)subop) {
        case AUTO_CMP_EQ: return "==";
        case AUTO_CMP_NE: return "!=";
        case AUTO_CMP_LT: return "<";
        case AUTO_CMP_LE: return "<=";
        case AUTO_CMP_GT: return ">";
        case AUTO_CMP_GE: return ">=";
        default:          return "==";
    }
}

static int guard_sig_for_inst(const rxvm_auto_inst *ins) {
    switch ((rxvm_auto_op)ins->op) {
        case AUTO_OP_ALU_RRR:
        case AUTO_OP_ALU_RRI:
        case AUTO_OP_ALU_RIR:
            if (ins->subop == AUTO_ALU_ADD || ins->subop == AUTO_ALU_SUB ||
                ins->subop == AUTO_ALU_MUL)
                return RXSIGNAL_OVERFLOW_UNDERFLOW;
            if (ins->subop == AUTO_ALU_DIV || ins->subop == AUTO_ALU_MOD)
                return RXSIGNAL_DIVISION_BY_ZERO;
            if (ins->subop == AUTO_ALU_SHL || ins->subop == AUTO_ALU_SHR ||
                ins->subop == AUTO_ALU_USHR || ins->subop == AUTO_ALU_SEXT)
                return RXSIGNAL_OUT_OF_RANGE;
            return RXSIGNAL_FAILURE;
        case AUTO_OP_BCTP:
        case AUTO_OP_BCF:
        case AUTO_OP_INC_IMM:
            return RXSIGNAL_OVERFLOW_UNDERFLOW;
        case AUTO_OP_ICHKRNG:
        case AUTO_OP_MINLINKATTR1:
        case AUTO_OP_MINLINKATTR1_IMM:
        case AUTO_OP_MINATTRS:
        case AUTO_OP_SETATTRS:
        case AUTO_OP_LINKATTR1:
        case AUTO_OP_ISETATTR1:
        case AUTO_OP_IGETATTR1:
        case AUTO_OP_IGETUNLINK:
        case AUTO_OP_ISETUNLINK:
        case AUTO_OP_ISETUNLINK2:
        case AUTO_OP_ILOADSETUNLINK2:
        case AUTO_OP_FGETATTR1:
        case AUTO_OP_FSETATTR1:
        case AUTO_OP_BGET:
        case AUTO_OP_BGET_CONST:
        case AUTO_OP_BSET:
        case AUTO_OP_BGETF:
        case AUTO_OP_BGETF_CONST:
        case AUTO_OP_BSETF:
        case AUTO_OP_PGETI:
        case AUTO_OP_PSETI:
        case AUTO_OP_PGETF:
        case AUTO_OP_PSETF:
            return RXSIGNAL_OUT_OF_RANGE;
        case AUTO_OP_ASSERT_INIT:
            return RXSIGNAL_OBJECT_NOT_INITIALIZED;
        case AUTO_OP_LINKREF:
            return RXSIGNAL_REFERENCE_INVALID;
        case AUTO_OP_FTOI:
            return RXSIGNAL_CONVERSION_ERROR;
        default:
            return 0;
    }
}

static void emit_slot_ptr_expr(FILE *fp, const rxvm_auto_proc_desc *d, uint32_t r) {
    if (desc_is_const_ptr(d, r)) {
        fprintf(fp, "fslots[%uu]", (unsigned)r);
    } else if (r < d->nominal_slots) {
        fprintf(fp, "p_slots[%uu]", (unsigned)r);
    } else {
        fputs("((rxnf_value *)0)", fp);
    }
}

static void emit_read_int(FILE *fp, const rxvm_auto_proc_desc *d, uint32_t r) {
    if (desc_is_unboxed(d, r)) {
        fprintf(fp, "u_%u", (unsigned)r);
    } else {
        fputs("rxnf_get_i(", fp);
        emit_slot_ptr_expr(fp, d, r);
        fputc(')', fp);
    }
}

static void emit_read_float(FILE *fp, const rxvm_auto_proc_desc *d, uint32_t r) {
    if (desc_is_unboxed_f64(d, r)) {
        fprintf(fp, "uf_%u", (unsigned)r);
    } else {
        fputs("rxnf_get_f(", fp);
        emit_slot_ptr_expr(fp, d, r);
        fputc(')', fp);
    }
}

static void emit_write_int(FILE *fp, const rxvm_auto_proc_desc *d, uint32_t r,
                           const char *val_expr, int is_whole) {
    if (desc_is_unboxed(d, r)) {
        fprintf(fp, "    u_%u = (%s);\n", (unsigned)r, val_expr);
    } else {
        fputs("    rxnf_set_i(rt, ", fp);
        emit_slot_ptr_expr(fp, d, r);
        fprintf(fp, ", (%s), %d);\n", val_expr, is_whole ? 1 : 0);
    }
}

static void emit_write_float(FILE *fp, const rxvm_auto_proc_desc *d, uint32_t r,
                             const char *val_expr, int is_whole) {
    if (desc_is_unboxed_f64(d, r)) {
        fprintf(fp, "    uf_%u = (%s);\n", (unsigned)r, val_expr);
    } else {
        fputs("    rxnf_set_f(rt, ", fp);
        emit_slot_ptr_expr(fp, d, r);
        fprintf(fp, ", (%s), %d);\n", val_expr, is_whole ? 1 : 0);
    }
}

static void emit_reset_slot_ptr(FILE *fp, const rxvm_auto_proc_desc *d,
                                uint32_t r, uint32_t max_formal) {
    if (r >= d->nominal_slots || desc_is_any_unboxed(d, r) || desc_is_const_ptr(d, r))
        return;
    if (r < d->owned_locals) {
        if (d->needs_warm_frame) {
            fprintf(fp, "    p_slots[%uu] = wf->baselocals[%uu];\n", (unsigned)r, (unsigned)r);
        } else {
            fprintf(fp, "    p_slots[%uu] = (rxnf_value *)0;\n", (unsigned)r);
        }
    } else if (d->fixed_slot_ptrs && d->fixed_slot_ptrs[r]) {
        fprintf(fp, "    p_slots[%uu] = fslots[%uu];\n", (unsigned)r, (unsigned)r);
    } else if (r == d->arg_reg - 1u && d->needs_warm_frame) {
        fprintf(fp, "    p_slots[%uu] = wf->baselocals[%uu];\n", (unsigned)r, (unsigned)r);
    } else if (r >= d->arg_reg && (r - d->arg_reg) < max_formal) {
        uint32_t k = r - d->arg_reg;
        fprintf(fp, "    p_slots[%uu] = ((rxn_u64)%uu < argc && in_args[%uu]) ? in_args[%uu] : rt->omitted_arg;\n",
                (unsigned)r, (unsigned)k, (unsigned)k, (unsigned)k);
    } else {
        fprintf(fp, "    p_slots[%uu] = (rxnf_value *)0;\n", (unsigned)r);
    }
}

static void emit_guard_fail(FILE *fp, uint32_t pc, int sig, int *io_used_deopt) {
    *io_used_deopt = 1;
    fprintf(fp, "{ deopt_pc = %uu; deopt_sig = %d; goto L_deopt_leaf; }",
            (unsigned)pc, sig);
}

static void emit_leave_frame_inline(FILE *fp, const rxvm_auto_proc_desc *d) {
    if (d->needs_warm_frame) {
        fprintf(fp,
                "    if (wf) {\n"
                "        rt->proc_depth[%uu] = wf_depth;\n"
                "        if (wf->ref_flags) rxnano_forge_cb_release_warm_frame_slow(rt, wf);\n"
                "    }\n",
                (unsigned)d->proc_id);
    }
    fputs("    if (did_inc_cd) rt->call_depth--;\n", fp);
}

static void emit_jump_to(FILE *fp, uint32_t cur_i, uint32_t tgt_i, uint32_t tgt_pc,
                         int *io_used_deopt) {
    if (tgt_i <= cur_i) {
        *io_used_deopt = 1;
        fprintf(fp,
                "    if (rt->attn_pending && rxnano_forge_cb_poll(rt, proc_id_c, %uu) != 0) "
                "{ deopt_pc = %uu; deopt_sig = 0; goto L_deopt_leaf; }\n",
                (unsigned)tgt_pc, (unsigned)tgt_pc);
    }
    fprintf(fp, "    goto L_%u;\n", (unsigned)tgt_i);
}

static int emit_c90_procedure(FILE *fp, const rxnano_forge_unit *unit,
                              const rxvm_auto_proc_desc *d, c90_lit_pool *lits,
                              const char *pfx) {
    const uint32_t n_slots = d->nominal_slots;
    const uint32_t n_insts = d->inst_count;
    const uint32_t max_formal = d->min_args < RXNF_MAX_ARGS ? d->min_args : RXNF_MAX_ARGS;
    const uint32_t req_args = d->min_written_args < max_formal ? d->min_written_args : max_formal;
    uint8_t *label_used = (uint8_t *)calloc((size_t)n_insts + 2u, 1u);
    int need_fslots = 0, need_pslots = 0, used_deopt = 0, used_caller_deopt = 0;
    uint32_t r, i;

    if (!label_used) return 0;

    for (r = 0u; r < n_slots; r++) {
        if (d->fixed_slot_ptrs && d->fixed_slot_ptrs[r] != NULL) need_fslots = 1;
        if (!desc_is_any_unboxed(d, r) && !desc_is_const_ptr(d, r)) {
            if (desc_is_used(d, r) || (r >= d->arg_reg && (r - d->arg_reg) < max_formal))
                need_pslots = 1;
        }
    }
    for (i = 0u; i < n_insts; i++) {
        const rxvm_auto_inst *ins = &d->insts[i];
        rxvm_auto_op op = (rxvm_auto_op)ins->op;
        if (op == AUTO_OP_CALL_NATIVE && ins->subop != AUTO_CALL_FIXED) need_pslots = 1;
        if (op == AUTO_OP_JUMP || op == AUTO_OP_BCTP || op == AUTO_OP_BCF ||
            op == AUTO_OP_UNLINKBR || op == AUTO_OP_BRF || op == AUTO_OP_BRT ||
            op == AUTO_OP_BR_CMP_RR || op == AUTO_OP_BR_CMP_RI ||
            op == AUTO_OP_BR_FCMP_RR || op == AUTO_OP_BR_DEC_RR ||
            op == AUTO_OP_BRTPANDT || op == AUTO_OP_BRTPT) {
            if (ins->target0 <= n_insts) label_used[ins->target0] = 1u;
        } else if (op == AUTO_OP_BRTF) {
            if (ins->target0 <= n_insts) label_used[ins->target0] = 1u;
            if (ins->target1 <= n_insts) label_used[ins->target1] = 1u;
        } else if (op == AUTO_OP_JUMP_TABLE && ins->aux < d->jump_table_count) {
            const rxvm_auto_jump_table *jt = &d->jump_tables[ins->aux];
            uint32_t k;
            if (jt->is_int_switch) {
                if (jt->default_inst <= n_insts) label_used[jt->default_inst] = 1u;
                for (k = 0u; k < jt->case_count; k++) {
                    if (jt->case_target_insts[k] <= n_insts)
                        label_used[jt->case_target_insts[k]] = 1u;
                }
            } else {
                for (k = 0u; k < jt->count; k++) {
                    if (jt->target_insts[k] <= n_insts)
                        label_used[jt->target_insts[k]] = 1u;
                }
            }
        }
    }

    fprintf(fp,
            "static rxn_u64 %s_p_%u(void *raw_rt, void *raw_ret, rxn_u64 argc,\n"
            "                       void *raw_a0, void *raw_a1, void *raw_a2, void *raw_a3) {\n"
            "    rxnano_forge_rt *rt = (rxnano_forge_rt *)raw_rt;\n"
            "    rxnf_value *ret_cell = (rxnf_value *)raw_ret;\n"
            "    const rxn_u32 proc_id_c = %uu;\n"
            "    rxn_u64 num_lo;\n"
            "    rxn_u32 num_hi;\n"
            "    int did_inc_cd = 0;\n"
            "    rxn_u32 deopt_pc = %uu;\n"
            "    int deopt_sig = 0;\n"
            "    rxn_u32 deopt_rpc = 0u;\n"
            "    rxn_u32 deopt_abase = 0xFFFFFFFFu;\n"
            "    rxn_u32 deopt_rreg = 0xFFFFFFFFu;\n"
            "    rxnf_value *elided_ref = (rxnf_value *)0;\n"
            "    rxnf_value *fargv[4];\n"
            "    rxnf_value *cargs[%uu];\n"
            "    rxnf_value *in_args[%uu];\n"
            "    rxn_i64 t_i0 = 0, t_i1 = 0, t_i2 = 0;\n"
            "    double t_f0 = 0.0, t_f1 = 0.0, t_f2 = 0.0;\n"
            "    rxnf_value *t_p0 = (rxnf_value *)0, *t_p1 = (rxnf_value *)0;\n"
            "    rxn_i32 t_rc = 0;\n"
            "    rxn_u64 t_st = 0u;\n",
            pfx, (unsigned)d->proc_id, (unsigned)d->proc_id, (unsigned)d->start_pc,
            (unsigned)RXNF_MAX_ARGS, (unsigned)(max_formal ? max_formal : 1u));

    if (d->needs_warm_frame) {
        fputs("    rxnano_forge_wf *wf = (rxnano_forge_wf *)0;\n"
              "    rxn_u32 wf_depth = 0u;\n", fp);
    }
    if (need_fslots) {
        fputs("    rxnf_value **fslots = (rxnf_value **)0;\n", fp);
    }
    if (need_pslots || n_slots > 0u) {
        fprintf(fp, "    rxnf_value *p_slots[%uu];\n", (unsigned)(n_slots ? n_slots : 1u));
    }
    for (r = 0u; r < n_slots; r++) {
        if (desc_is_used(d, r) && desc_is_unboxed(d, r)) {
            fprintf(fp, "    rxn_i64 u_%u = 0;\n", (unsigned)r);
        } else if (desc_is_used(d, r) && desc_is_unboxed_f64(d, r)) {
            fprintf(fp, "    double uf_%u = 0.0;\n", (unsigned)r);
        }
    }

    fputs("    (void)ret_cell; (void)proc_id_c; (void)deopt_rpc; (void)deopt_abase;\n"
          "    (void)deopt_rreg; (void)elided_ref; (void)fargv; (void)cargs;\n"
          "    (void)in_args; (void)t_i0; (void)t_i1; (void)t_i2;\n"
          "    (void)t_f0; (void)t_f1; (void)t_f2; (void)t_p0; (void)t_p1;\n"
          "    (void)t_rc; (void)t_st; (void)raw_a0; (void)raw_a1; (void)raw_a2; (void)raw_a3;\n",
          fp);
    if (need_pslots || n_slots > 0u) fputs("    (void)p_slots;\n", fp);
    for (r = 0u; r < n_slots; r++) {
        if (desc_is_used(d, r) && desc_is_unboxed(d, r)) {
            fprintf(fp, "    (void)u_%u;\n", (unsigned)r);
        } else if (desc_is_used(d, r) && desc_is_unboxed_f64(d, r)) {
            fprintf(fp, "    (void)uf_%u;\n", (unsigned)r);
        }
    }

    if (d->overrides_num_ctx) {
        fprintf(fp, "    num_lo = RXNF_U64_C(%" PRIu64 ");\n    num_hi = %uu;\n",
                d->init_num_lo, (unsigned)d->init_num_hi);
    } else {
        fputs("    num_lo = rt->num_lo;\n    num_hi = rt->num_hi;\n", fp);
    }
    fputs("    (void)num_lo; (void)num_hi; (void)deopt_pc; (void)deopt_sig;\n", fp);
    if (need_fslots) {
        fprintf(fp, "    fslots = rt->fixed_slots[%uu];\n"
                    "    (void)fslots;\n", (unsigned)d->proc_id);
    }

    if (max_formal > 0u) fputs("    in_args[0] = (rxnf_value *)raw_a0;\n", fp);
    if (max_formal > 1u) fputs("    in_args[1] = (rxnf_value *)raw_a1;\n", fp);
    if (max_formal > 2u) fputs("    in_args[2] = (rxnf_value *)raw_a2;\n", fp);
    if (max_formal > 3u) fputs("    in_args[3] = (rxnf_value *)raw_a3;\n", fp);
    for (r = 4u; r < max_formal; r++) {
        fprintf(fp, "    in_args[%uu] = rt->extra_args[%uu];\n", (unsigned)r, (unsigned)r);
    }

    for (r = 0u; r < n_slots; r++) {
        if (desc_is_any_unboxed(d, r)) {
            if (need_pslots) fprintf(fp, "    p_slots[%uu] = (rxnf_value *)0;\n", (unsigned)r);
            continue;
        }
        if (desc_is_const_ptr(d, r)) {
            if (need_pslots) fprintf(fp, "    p_slots[%uu] = fslots[%uu];\n", (unsigned)r, (unsigned)r);
            continue;
        }
        if (!desc_is_used(d, r)) {
            if (need_pslots) fprintf(fp, "    p_slots[%uu] = (rxnf_value *)0;\n", (unsigned)r);
            continue;
        }
        if (r >= d->arg_reg && (r - d->arg_reg) < max_formal) {
            uint32_t k = r - d->arg_reg;
            if (k < req_args) {
                fprintf(fp, "    p_slots[%uu] = in_args[%uu];\n", (unsigned)r, (unsigned)k);
            } else {
                fprintf(fp,
                        "    p_slots[%uu] = ((rxn_u64)%uu < argc && in_args[%uu]) ? in_args[%uu] : rt->omitted_arg;\n",
                        (unsigned)r, (unsigned)k, (unsigned)k, (unsigned)k);
            }
        } else if (d->fixed_slot_ptrs && d->fixed_slot_ptrs[r]) {
            fprintf(fp, "    p_slots[%uu] = fslots[%uu];\n", (unsigned)r, (unsigned)r);
        } else {
            fprintf(fp, "    p_slots[%uu] = (rxnf_value *)0;\n", (unsigned)r);
        }
    }

    /* Entry depth, argc & required-arg guards */
    fputs("    (void)rxnf_helper_refs;\n", fp);
    fprintf(fp, "    if (rt->call_depth >= 384u || argc < (rxn_u64)%uu || argc > (rxn_u64)%uu",
            (unsigned)req_args, (unsigned)RXNF_MAX_ARGS);
    for (r = 0u; r < req_args; r++) {
        fprintf(fp, " || !in_args[%uu]", (unsigned)r);
    }
    fputs(") ", fp);
    emit_guard_fail(fp, d->start_pc, 0, &used_deopt);
    fputc('\n', fp);

    used_deopt = 1;
    fprintf(fp,
            "    if (rt->attn_pending && rxnano_forge_cb_poll(rt, proc_id_c, %uu) != 0) "
            "{ deopt_pc = %uu; deopt_sig = 0; goto L_deopt_leaf; }\n",
            (unsigned)d->start_pc, (unsigned)d->start_pc);

    if (d->needs_warm_frame) {
        fprintf(fp,
                "    wf_depth = rt->proc_depth[%uu];\n"
                "    if (wf_depth >= %uu) { deopt_pc = %uu; deopt_sig = %d; goto L_deopt_leaf; }\n"
                "    if (rt->warm_frames[%uu] && rt->warm_frames[%uu][wf_depth])\n"
                "        wf = rt->warm_frames[%uu][wf_depth];\n"
                "    else\n"
                "        wf = (rxnano_forge_wf *)rxnano_forge_cb_acquire_warm_frame(rt, %uu, wf_depth);\n"
                "    if (!wf) { deopt_pc = %uu; deopt_sig = %d; goto L_deopt_leaf; }\n"
                "    rt->proc_depth[%uu] = wf_depth + 1u;\n",
                (unsigned)d->proc_id, (unsigned)RXNF_MAX_DEPTH, (unsigned)d->start_pc, RXSIGNAL_FAILURE,
                (unsigned)d->proc_id, (unsigned)d->proc_id, (unsigned)d->proc_id,
                (unsigned)d->proc_id, (unsigned)d->start_pc, RXSIGNAL_FAILURE,
                (unsigned)d->proc_id);
        for (r = 0u; r < d->owned_locals; r++) {
            if (desc_is_used(d, r) && !desc_is_any_unboxed(d, r)) {
                fprintf(fp, "    p_slots[%uu] = wf->baselocals[%uu];\n", (unsigned)r, (unsigned)r);
            }
        }
        if (d->arg_reg >= 1u && desc_is_used(d, d->arg_reg - 1u)) {
            uint32_t a0 = d->arg_reg - 1u;
            fprintf(fp,
                    "    p_slots[%uu] = wf->baselocals[%uu];\n"
                    "    rxnf_set_i(rt, p_slots[%uu], (rxn_i64)argc, 1);\n",
                    (unsigned)a0, (unsigned)a0, (unsigned)a0);
        }
    }

    fputs("    rt->call_depth++;\n    did_inc_cd = 1;\n", fp);

    for (i = 0u; i < n_insts; i++) {
        const rxvm_auto_inst *ins = &d->insts[i];
        const rxvm_auto_op op = (rxvm_auto_op)ins->op;
        const int gsig = guard_sig_for_inst(ins);

        if (label_used[i]) {
            fprintf(fp, "L_%u:\n", (unsigned)i);
            fputs("    elided_ref = (rxnf_value *)0;\n", fp);
        }

        switch (op) {
            case AUTO_OP_NOP:
                break;

            case AUTO_OP_DEOPT:
            case AUTO_OP_CALL_DYNAMIC:
                fputs("    ", fp);
                emit_guard_fail(fp, ins->pc, 0, &used_deopt);
                fputc('\n', fp);
                break;

            case AUTO_OP_NUMSCI:
            case AUTO_OP_NUMENG: {
                uint64_t lo = (uint64_t)ins->r0;
                uint32_t form = (op == AUTO_OP_NUMENG) ? 2u : 1u;
                uint32_t hi = (form & 0xffu) | ((ins->r1 & 0xffu) << 8u) | ((ins->r2 & 0xffu) << 16u);
                fprintf(fp, "    num_lo = RXNF_U64_C(%" PRIu64 "); num_hi = %uu;\n",
                        lo, (unsigned)hi);
                break;
            }

            case AUTO_OP_SETNUM: {
                fputs("    t_i0 = ", fp);
                if (ins->flags & 1u) emit_i64_const(fp, ins->imm);
                else emit_read_int(fp, d, ins->r0);
                fputs(";\n", fp);
                if (ins->subop == 0u) {
                    fputs("    if (t_i0 < 1 || t_i0 > RXNF_I64_C(2147483647)) ", fp);
                    emit_guard_fail(fp, ins->pc, RXSIGNAL_OUT_OF_RANGE, &used_deopt);
                    fputs("\n    num_lo = (num_lo & RXNF_U64_C(0xffffffff00000000)) | ((rxn_u64)t_i0 & RXNF_U64_C(0xffffffff));\n", fp);
                } else if (ins->subop == 1u) {
                    fputs("    if (t_i0 < 0 || t_i0 > RXNF_I64_C(2147483647)) ", fp);
                    emit_guard_fail(fp, ins->pc, RXSIGNAL_OUT_OF_RANGE, &used_deopt);
                    fputs("\n    num_lo = (num_lo & RXNF_U64_C(0xffffffff)) | (((rxn_u64)t_i0) << 32u);\n", fp);
                } else {
                    uint32_t sh = (ins->subop == 2u) ? 0u : (ins->subop == 3u) ? 8u : 16u;
                    uint32_t mask = ~(0xffu << sh);
                    fputs("    if (t_i0 != 1 && t_i0 != 2) ", fp);
                    emit_guard_fail(fp, ins->pc, RXSIGNAL_OUT_OF_RANGE, &used_deopt);
                    fprintf(fp, "\n    num_hi = (num_hi & 0x%08xu) | (((rxn_u32)t_i0) << %uu);\n",
                            (unsigned)mask, (unsigned)sh);
                }
                break;
            }

            case AUTO_OP_GETNUM: {
                if (ins->subop == 0u) {
                    emit_write_int(fp, d, ins->r0, "(rxn_i64)(rxn_i32)(rxn_u32)(num_lo & RXNF_U64_C(0xffffffff))", 0);
                } else if (ins->subop == 1u) {
                    emit_write_int(fp, d, ins->r0, "(rxn_i64)(rxn_i32)(rxn_u32)(num_lo >> 32u)", 0);
                } else {
                    uint32_t sh = (ins->subop == 2u) ? 0u : (ins->subop == 3u) ? 8u : 16u;
                    char expr[64];
                    snprintf(expr, sizeof(expr), "(rxn_i64)((num_hi >> %uu) & 0xffu)", (unsigned)sh);
                    emit_write_int(fp, d, ins->r0, expr, 0);
                }
                break;
            }

            case AUTO_OP_JUMP:
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                break;

            case AUTO_OP_UNLINKBR:
                emit_reset_slot_ptr(fp, d, ins->r0, max_formal);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                break;

            case AUTO_OP_BCTP:
                fputs("    if (!rxnano_forge_iadd_chk(", fp);
                emit_read_int(fp, d, ins->r0);
                fputs(", RXNF_I64_C(1), &t_i0)) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 0);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                break;

            case AUTO_OP_BCF:
                fputs("    t_i0 = ", fp);
                emit_read_int(fp, d, ins->r0);
                fputs(";\n    if (t_i0 == 0) {\n    ", fp);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    }\n    if (!rxnano_forge_isub_chk(t_i0, RXNF_I64_C(1), &t_i1)) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                if (ins->r1 != UINT32_MAX) {
                    fputs("    if (!rxnano_forge_iadd_chk(", fp);
                    emit_read_int(fp, d, ins->r1);
                    fputs(", RXNF_I64_C(1), &t_i2)) ", fp);
                    emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                    fputc('\n', fp);
                }
                emit_write_int(fp, d, ins->r0, "t_i1", 0);
                if (ins->r1 != UINT32_MAX) emit_write_int(fp, d, ins->r1, "t_i2", 0);
                break;

            case AUTO_OP_BRF:
                fputs("    if (", fp);
                emit_read_int(fp, d, ins->r0);
                fputs(" == 0) {\n    ", fp);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    }\n", fp);
                break;

            case AUTO_OP_BRT:
                fputs("    if (", fp);
                emit_read_int(fp, d, ins->r0);
                fputs(" != 0) {\n    ", fp);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    }\n", fp);
                break;

            case AUTO_OP_BRTF:
                fputs("    if (", fp);
                emit_read_int(fp, d, ins->r0);
                fputs(" != 0) {\n    ", fp);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    } else {\n    ", fp);
                emit_jump_to(fp, i, ins->target1, d->insts[ins->target1].pc, &used_deopt);
                fputs("    }\n", fp);
                break;

            case AUTO_OP_BR_CMP_RR:
                fputs("    if ((", fp);
                emit_read_int(fp, d, ins->r0);
                fprintf(fp, ") %s (", cmp_c_op(ins->subop));
                emit_read_int(fp, d, ins->r1);
                fputs(")) {\n    ", fp);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    }\n", fp);
                break;

            case AUTO_OP_BR_CMP_RI:
                fputs("    if ((", fp);
                emit_read_int(fp, d, ins->r0);
                fprintf(fp, ") %s (", cmp_c_op(ins->subop));
                emit_i64_const(fp, ins->imm);
                fputs(")) {\n    ", fp);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    }\n", fp);
                break;

            case AUTO_OP_BR_FCMP_RR:
                fputs("    if ((", fp);
                emit_read_float(fp, d, ins->r0);
                fprintf(fp, ") %s (", cmp_c_op(ins->subop));
                emit_read_float(fp, d, ins->r1);
                fputs(")) {\n    ", fp);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    }\n", fp);
                break;

            case AUTO_OP_BR_DEC_RR:
                fputs("    rt->num_lo = num_lo; rt->num_hi = num_hi;\n", fp);
                fprintf(fp, "    t_rc = rxnano_forge_cb_dec_rrr(rt, %uu, %uu, %uu, (void *)0, ",
                        (unsigned)d->proc_id, (unsigned)ins->pc, (unsigned)(ins->aux | (4u << 24u)));
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(");\n    if (t_rc < 0) ", fp);
                emit_guard_fail(fp, ins->pc, 0, &used_deopt);
                fputs("\n    if (t_rc != 0) {\n    ", fp);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    }\n", fp);
                break;

            case AUTO_OP_BRTPANDT:
                fputs("    t_p0 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fprintf(fp, ";\n    if ((t_p0->status & 0x%08xu) != 0u) {\n    ",
                        (unsigned)((uint32_t)ins->imm & RXNF_READABLE_MASK));
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    }\n", fp);
                break;

            case AUTO_OP_BRTPT:
                fputs("    t_p0 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(";\n    if ((t_p0->status & RXNF_PUBLIC_MASK) != 0u) {\n    ", fp);
                emit_jump_to(fp, i, ins->target0, d->insts[ins->target0].pc, &used_deopt);
                fputs("    }\n", fp);
                break;

            case AUTO_OP_JUMP_TABLE: {
                const rxvm_auto_jump_table *jt = &d->jump_tables[ins->aux];
                uint32_t k;
                if (jt->is_int_switch) {
                    fputs("    t_i0 = ", fp);
                    emit_read_int(fp, d, ins->r0);
                    fputs(";\n    switch (t_i0) {\n", fp);
                    for (k = 0u; k < jt->case_count; k++) {
                        fputs("        case ", fp);
                        emit_i64_const(fp, jt->case_keys[k]);
                        fputs(": {\n        ", fp);
                        emit_jump_to(fp, i, jt->case_target_insts[k], jt->case_target_pcs[k], &used_deopt);
                        fputs("        }\n", fp);
                    }
                    fputs("        default: {\n        ", fp);
                    emit_jump_to(fp, i, jt->default_inst, jt->default_pc, &used_deopt);
                    fputs("        }\n    }\n", fp);
                } else {
                    fputs("    t_i0 = ", fp);
                    if (desc_is_unboxed(d, ins->r0)) emit_read_int(fp, d, ins->r0);
                    else fputs("0", fp);
                    fprintf(fp, ";\n    t_rc = rxnano_forge_cb_exec_helper(rt, %uu, %uu, %uu, ",
                            (unsigned)d->proc_id, (unsigned)ins->pc, (unsigned)ins->r1);
                    if (desc_is_unboxed(d, ins->r0)) fputs("(void *)0", fp);
                    else emit_slot_ptr_expr(fp, d, ins->r0);
                    fputs(", (void *)0, (void *)0, (void *)0, t_i0);\n"
                          "    switch (t_rc) {\n", fp);
                    for (k = 0u; k < jt->count; k++) {
                        fprintf(fp, "        case %d: {\n        ", (int)jt->target_pcs[k]);
                        emit_jump_to(fp, i, jt->target_insts[k], jt->target_pcs[k], &used_deopt);
                        fputs("        }\n", fp);
                    }
                    fputs("        default: ", fp);
                    emit_guard_fail(fp, ins->pc, 0, &used_deopt);
                    fputs("\n    }\n", fp);
                }
                break;
            }

            case AUTO_OP_RET_VOID:
                emit_leave_frame_inline(fp, d);
                fputs("    rt->ret_int_out = 0;\n    return RXNF_OK;\n", fp);
                break;

            case AUTO_OP_RET_INT:
                fputs("    t_i0 = ", fp);
                emit_i64_const(fp, ins->imm);
                fputs(";\n    if (ret_cell) rxnano_forge_cb_store_scalar_return(rt, ret_cell, t_i0);\n", fp);
                emit_leave_frame_inline(fp, d);
                fputs("    rt->ret_int_out = t_i0;\n    return RXNF_OK;\n", fp);
                break;

            case AUTO_OP_RET_FLOAT:
                fputs("    t_f0 = ", fp);
                emit_f64_const_bits(fp, ins->imm);
                fputs(";\n    rt->ret_float_out = t_f0;\n"
                      "    if (ret_cell) rxnano_forge_cb_store_float_return(rt, ret_cell, t_f0);\n", fp);
                emit_leave_frame_inline(fp, d);
                fputs("    rt->ret_int_out = 0;\n    return RXNF_OK;\n", fp);
                break;

            case AUTO_OP_RET_REG:
                if (desc_is_unboxed(d, ins->r0)) {
                    fprintf(fp,
                            "    t_i0 = u_%u;\n"
                            "    if (ret_cell) rxnano_forge_cb_store_scalar_return(rt, ret_cell, t_i0);\n",
                            (unsigned)ins->r0);
                    emit_leave_frame_inline(fp, d);
                    fputs("    rt->ret_int_out = t_i0;\n    return RXNF_OK;\n", fp);
                } else if (desc_is_unboxed_f64(d, ins->r0)) {
                    fprintf(fp,
                            "    t_f0 = uf_%u;\n"
                            "    rt->ret_float_out = t_f0;\n"
                            "    if (ret_cell) rxnano_forge_cb_store_float_return(rt, ret_cell, t_f0);\n",
                            (unsigned)ins->r0);
                    emit_leave_frame_inline(fp, d);
                    fputs("    rt->ret_int_out = 0;\n    return RXNF_OK;\n", fp);
                } else {
                    fputs("    t_p0 = ", fp);
                    emit_slot_ptr_expr(fp, d, ins->r0);
                    fputs(";\n    t_i0 = rxnf_get_i(t_p0);\n"
                          "    rt->ret_float_out = rxnf_get_f(t_p0);\n"
                          "    if (ret_cell) rxnano_forge_cb_store_boxed_return(rt, ret_cell, t_p0, ",
                          fp);
                    fputs(d->needs_warm_frame ? "(void *)wf" : "(void *)0", fp);
                    fputs(");\n", fp);
                    emit_leave_frame_inline(fp, d);
                    fputs("    rt->ret_int_out = t_i0;\n    return RXNF_OK;\n", fp);
                }
                break;

            case AUTO_OP_RET_STR: {
                uint32_t lid = c90_intern_lit(lits, ins->str_ptr, ins->str_len);
                fprintf(fp,
                        "    if (ret_cell) rxnano_forge_cb_load_rodata_str(rt, ret_cell, (const char *)%s_L%u, %uu, %uu);\n",
                        pfx, (unsigned)lid, (unsigned)ins->str_len, (unsigned)ins->aux);
                emit_leave_frame_inline(fp, d);
                fputs("    rt->ret_int_out = 0;\n    return RXNF_OK;\n", fp);
                break;
            }

            case AUTO_OP_LOAD_INT:
                fputs("    t_i0 = ", fp);
                emit_i64_const(fp, ins->imm);
                fputs(";\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_LOAD_FLOAT:
                fputs("    t_f0 = ", fp);
                emit_f64_const_bits(fp, ins->imm);
                fputs(";\n", fp);
                emit_write_float(fp, d, ins->r0, "t_f0", 1);
                break;

            case AUTO_OP_NULL_INT:
                if (desc_is_unboxed(d, ins->r0))
                    fprintf(fp, "    u_%u = 0;\n", (unsigned)ins->r0);
                break;

            case AUTO_OP_NULL_FLOAT:
                if (desc_is_unboxed_f64(d, ins->r0))
                    fprintf(fp, "    uf_%u = 0.0;\n", (unsigned)ins->r0);
                break;

            case AUTO_OP_NULL_BOXED:
                fputs("    rxnano_forge_cb_null_reg(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(");\n", fp);
                break;

            case AUTO_OP_LOAD_STR: {
                uint32_t lid = c90_intern_lit(lits, ins->str_ptr, ins->str_len);
                fputs("    rxnano_forge_cb_load_rodata_str(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fprintf(fp, ", (const char *)%s_L%u, %uu, %uu);\n",
                        pfx, (unsigned)lid, (unsigned)ins->str_len, (unsigned)ins->aux);
                break;
            }

            case AUTO_OP_SCOPY:
                fputs("    rxnano_forge_cb_scopy_reg(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(");\n", fp);
                break;

            case AUTO_OP_COPY:
                fprintf(fp, "    rxnano_forge_cb_copy_reg(rt, %uu, ", (unsigned)d->proc_id);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(");\n", fp);
                break;

            case AUTO_OP_ICOPY:
                fputs("    t_i0 = ", fp);
                emit_read_int(fp, d, ins->r1);
                fputs(";\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 0);
                break;

            case AUTO_OP_FCOPY:
                fputs("    t_f0 = ", fp);
                emit_read_float(fp, d, ins->r1);
                fputs(";\n", fp);
                emit_write_float(fp, d, ins->r0, "t_f0", 0);
                break;

            case AUTO_OP_ITOF:
                fputs("    t_i0 = ", fp);
                emit_read_int(fp, d, ins->r1);
                fputs(";\n", fp);
                if (ins->flags & 2u) {
                    emit_write_float(fp, d, ins->r0, "(t_i0 != 0) ? 1.0 : 0.0",
                                     (ins->flags & 1u) ? 1 : 0);
                } else {
                    emit_write_float(fp, d, ins->r0, "(double)t_i0",
                                     (ins->flags & 1u) ? 1 : 0);
                }
                break;

            case AUTO_OP_FTOI:
                fputs("    t_f0 = ", fp);
                emit_read_float(fp, d, (ins->flags & 2u) ? ins->r1 : ins->r0);
                fputs(";\n", fp);
                if (ins->flags & 1u) {
                    emit_write_int(fp, d, ins->r0,
                                   "(t_f0 != 0.0) ? RXNF_I64_C(1) : RXNF_I64_C(0)",
                                   (ins->flags & 2u) ? 1 : 0);
                } else {
                    fputs("    if (!(t_f0 >= -9223372036854775808.0 && t_f0 < 9223372036854775808.0)) ", fp);
                    emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                    fputs("\n    t_i0 = (rxn_i64)t_f0;\n    if ((double)t_i0 != t_f0) ", fp);
                    emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                    fputc('\n', fp);
                    emit_write_int(fp, d, ins->r0, "t_i0", (ins->flags & 2u) ? 1 : 0);
                }
                break;

            case AUTO_OP_FALU_RRR:
            case AUTO_OP_FALU_RRF:
            case AUTO_OP_FALU_FRR: {
                fputs("    t_f0 = ", fp);
                if (op == AUTO_OP_FALU_FRR) emit_f64_const_bits(fp, ins->imm);
                else emit_read_float(fp, d, ins->r1);
                fputs(";\n    t_f1 = ", fp);
                if (op == AUTO_OP_FALU_RRF) emit_f64_const_bits(fp, ins->imm);
                else emit_read_float(fp, d, ins->r2);
                fputs(";\n", fp);
                switch ((rxvm_auto_falu)ins->subop) {
                    case AUTO_FALU_ADD:  fputs("    t_f2 = t_f0 + t_f1;\n", fp); break;
                    case AUTO_FALU_SUB:  fputs("    t_f2 = t_f0 - t_f1;\n", fp); break;
                    case AUTO_FALU_MUL:  fputs("    t_f2 = t_f0 * t_f1;\n", fp); break;
                    case AUTO_FALU_DIV:  fputs("    t_f2 = t_f0 / t_f1;\n", fp); break;
                    case AUTO_FALU_IDIV: fputs("    t_f2 = rxnano_forge_cb_fmath(37u, t_f0, t_f1);\n", fp); break;
                    case AUTO_FALU_MOD:  fputs("    t_f2 = fmod(t_f0, t_f1);\n", fp); break;
                    case AUTO_FALU_POW:  fputs("    t_f2 = pow(t_f0, t_f1);\n", fp); break;
                    default:             fputs("    t_f2 = 0.0;\n", fp); break;
                }
                emit_write_float(fp, d, ins->r0, "t_f2", 1);
                break;
            }

            case AUTO_OP_FCMP_RRR:
            case AUTO_OP_FCMP_RRF:
            case AUTO_OP_FCMP_FRR:
                fputs("    t_f0 = ", fp);
                if (op == AUTO_OP_FCMP_FRR) emit_f64_const_bits(fp, ins->imm);
                else emit_read_float(fp, d, ins->r1);
                fputs(";\n    t_f1 = ", fp);
                if (op == AUTO_OP_FCMP_RRF) emit_f64_const_bits(fp, ins->imm);
                else emit_read_float(fp, d, ins->r2);
                fprintf(fp, ";\n    t_i0 = (t_f0 %s t_f1) ? RXNF_I64_C(1) : RXNF_I64_C(0);\n",
                        cmp_c_op(ins->subop));
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_FMATH: {
                uint32_t ar = ins->flags & 0x7fu;
                if (ins->flags & 0x80u) {
                    fputs("    if (", fp);
                    emit_read_int(fp, d, ins->r3);
                    fprintf(fp, " != RXNF_I64_C(%u)) ", (unsigned)ar);
                    emit_guard_fail(fp, ins->pc, 0, &used_deopt);
                    fputc('\n', fp);
                }
                fputs("    t_f0 = ", fp);
                if (ar >= 1u) emit_read_float(fp, d, ins->r1);
                else fputs("0.0", fp);
                fputs(";\n    t_f1 = ", fp);
                if (ar >= 2u) emit_read_float(fp, d, ins->r2);
                else fputs("0.0", fp);
                fprintf(fp, ";\n    t_f2 = rxnano_forge_cb_fmath(%uu, t_f0, t_f1);\n",
                        (unsigned)ins->subop);
                if (ins->r0 != UINT32_MAX) emit_write_float(fp, d, ins->r0, "t_f2", 1);
                break;
            }

            case AUTO_OP_BTOI:
                fputs("    t_i0 = (", fp);
                emit_read_int(fp, d, (ins->flags & 1u) ? ins->r1 : ins->r0);
                fputs(" != 0) ? RXNF_I64_C(1) : RXNF_I64_C(0);\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", (ins->flags & 1u) ? 1 : 0);
                break;

            case AUTO_OP_NOT:
                fputs("    t_i0 = (", fp);
                emit_read_int(fp, d, ins->r1);
                fputs(" == 0) ? RXNF_I64_C(1) : RXNF_I64_C(0);\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_INC_IMM:
                fputs("    if (!rxnano_forge_iadd_chk(", fp);
                emit_read_int(fp, d, ins->r0);
                fputs(", ", fp);
                emit_i64_const(fp, ins->imm);
                fputs(", &t_i0)) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 0);
                break;

            case AUTO_OP_ALU_RRR:
            case AUTO_OP_ALU_RRI:
            case AUTO_OP_ALU_RIR: {
                fputs("    t_i0 = ", fp);
                if (op == AUTO_OP_ALU_RIR) emit_i64_const(fp, ins->imm);
                else emit_read_int(fp, d, ins->r1);
                fputs(";\n    t_i1 = ", fp);
                if (op == AUTO_OP_ALU_RRI) emit_i64_const(fp, ins->imm);
                else emit_read_int(fp, d, ins->r2);
                fputs(";\n", fp);

                switch ((rxvm_auto_alu)ins->subop) {
                    case AUTO_ALU_ADD:
                        fputs("    if (!rxnano_forge_iadd_chk(t_i0, t_i1, &t_i2)) ", fp);
                        emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                        fputc('\n', fp);
                        break;
                    case AUTO_ALU_SUB:
                        fputs("    if (!rxnano_forge_isub_chk(t_i0, t_i1, &t_i2)) ", fp);
                        emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                        fputc('\n', fp);
                        break;
                    case AUTO_ALU_MUL:
                        fputs("    if (!rxnano_forge_imul_chk(t_i0, t_i1, &t_i2)) ", fp);
                        emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                        fputc('\n', fp);
                        break;
                    case AUTO_ALU_DIV:
                        fputs("    if (t_i1 == 0) ", fp);
                        emit_guard_fail(fp, ins->pc, RXSIGNAL_DIVISION_BY_ZERO, &used_deopt);
                        fputs("\n    if (t_i0 == RXNF_I64_MIN && t_i1 == -1) ", fp);
                        emit_guard_fail(fp, ins->pc, RXSIGNAL_OVERFLOW_UNDERFLOW, &used_deopt);
                        fputs("\n    t_i2 = t_i0 / t_i1;\n", fp);
                        break;
                    case AUTO_ALU_MOD:
                        fputs("    if (t_i1 == 0) ", fp);
                        emit_guard_fail(fp, ins->pc, RXSIGNAL_DIVISION_BY_ZERO, &used_deopt);
                        fputs("\n    t_i2 = (t_i0 == RXNF_I64_MIN && t_i1 == -1) ? 0 : (t_i0 % t_i1);\n", fp);
                        break;
                    case AUTO_ALU_AND:
                        fputs("    t_i2 = (rxn_i64)((rxn_u64)t_i0 & (rxn_u64)t_i1);\n", fp);
                        break;
                    case AUTO_ALU_OR:
                        fputs("    t_i2 = (rxn_i64)((rxn_u64)t_i0 | (rxn_u64)t_i1);\n", fp);
                        break;
                    case AUTO_ALU_XOR:
                        fputs("    t_i2 = (rxn_i64)((rxn_u64)t_i0 ^ (rxn_u64)t_i1);\n", fp);
                        break;
                    case AUTO_ALU_SHL:
                        fputs("    if (t_i1 < 0 || t_i1 > 63) ", fp);
                        emit_guard_fail(fp, ins->pc, RXSIGNAL_OUT_OF_RANGE, &used_deopt);
                        fputs("\n    t_i2 = (rxn_i64)(((rxn_u64)t_i0) << (unsigned)t_i1);\n", fp);
                        break;
                    case AUTO_ALU_SHR:
                        fputs("    if (t_i1 < 0 || t_i1 > 63) ", fp);
                        emit_guard_fail(fp, ins->pc, RXSIGNAL_OUT_OF_RANGE, &used_deopt);
                        fputs("\n    t_i2 = (t_i0 >= 0) ? (rxn_i64)(((rxn_u64)t_i0) >> (unsigned)t_i1)"
                              " : (rxn_i64)(~((~(rxn_u64)t_i0) >> (unsigned)t_i1));\n", fp);
                        break;
                    case AUTO_ALU_USHR:
                        fputs("    if (t_i1 < 0 || t_i1 > 63) ", fp);
                        emit_guard_fail(fp, ins->pc, RXSIGNAL_OUT_OF_RANGE, &used_deopt);
                        fputs("\n    t_i2 = (rxn_i64)(((rxn_u64)t_i0) >> (unsigned)t_i1);\n", fp);
                        break;
                    case AUTO_ALU_SEXT:
                        fputs("    if (t_i1 < 1 || t_i1 > 64) ", fp);
                        emit_guard_fail(fp, ins->pc, RXSIGNAL_OUT_OF_RANGE, &used_deopt);
                        fputs("\n    t_i2 = (t_i1 == 64) ? t_i0 : rxnf_sext64(t_i0, (unsigned)t_i1);\n", fp);
                        break;
                    case AUTO_ALU_ADDW:
                        fputs("    t_i2 = (rxn_i64)((rxn_u64)t_i0 + (rxn_u64)t_i1);\n", fp);
                        break;
                    case AUTO_ALU_SUBW:
                        fputs("    t_i2 = (rxn_i64)((rxn_u64)t_i0 - (rxn_u64)t_i1);\n", fp);
                        break;
                    case AUTO_ALU_MULW:
                        fputs("    t_i2 = (rxn_i64)((rxn_u64)t_i0 * (rxn_u64)t_i1);\n", fp);
                        break;
                    case AUTO_ALU_LAND:
                        fputs("    t_i2 = (t_i0 != 0 && t_i1 != 0) ? RXNF_I64_C(1) : RXNF_I64_C(0);\n", fp);
                        break;
                    case AUTO_ALU_LOR:
                        fputs("    t_i2 = (t_i0 != 0 || t_i1 != 0) ? RXNF_I64_C(1) : RXNF_I64_C(0);\n", fp);
                        break;
                    default:
                        fputs("    t_i2 = 0;\n", fp);
                        break;
                }
                emit_write_int(fp, d, ins->r0, "t_i2", 1);
                break;
            }

            case AUTO_OP_CMP_RRR:
            case AUTO_OP_CMP_RRI:
            case AUTO_OP_CMP_RIR:
                fputs("    t_i0 = ", fp);
                if (op == AUTO_OP_CMP_RIR) emit_i64_const(fp, ins->imm);
                else emit_read_int(fp, d, ins->r1);
                fputs(";\n    t_i1 = ", fp);
                if (op == AUTO_OP_CMP_RRI) emit_i64_const(fp, ins->imm);
                else emit_read_int(fp, d, ins->r2);
                fprintf(fp, ";\n    t_i2 = (t_i0 %s t_i1) ? RXNF_I64_C(1) : RXNF_I64_C(0);\n",
                        cmp_c_op(ins->subop));
                emit_write_int(fp, d, ins->r0, "t_i2", 1);
                break;

            case AUTO_OP_ICHKRNG:
                fputs("    t_i0 = ", fp);
                emit_read_int(fp, d, ins->r0);
                fputs(";\n    t_i1 = ", fp);
                if (ins->flags == 1u) emit_i64_const(fp, (int64_t)(int32_t)ins->r1);
                else if (ins->flags == 2u) emit_read_int(fp, d, ins->r1);
                else emit_i64_const(fp, ins->imm);
                fputs(";\n    t_i2 = ", fp);
                if (ins->flags == 1u) emit_i64_const(fp, ins->imm);
                else emit_read_int(fp, d, ins->r2);
                fputs(";\n    if (t_i0 < t_i1 || t_i0 > t_i2) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                break;

            case AUTO_OP_ASSERT_INIT:
                fputs("    t_p0 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(";\n    if ((t_p0->status & RXNF_OBJ_UNINIT) != 0u) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                break;

            case AUTO_OP_IS_INIT:
                fputs("    t_p0 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(";\n    t_i0 = ((t_p0->status & RXNF_OBJ_UNINIT) == 0u) ? RXNF_I64_C(1) : RXNF_I64_C(0);\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_LINKATTR1:
                if (ins->flags & 2u) {
                    fputs("    if (!rxnano_forge_iadd_chk(", fp);
                    emit_read_int(fp, d, ins->r2);
                    fputs(", ", fp);
                    emit_i64_const(fp, ins->imm);
                    fputs(", &t_i0)) ", fp);
                    emit_guard_fail(fp, ins->pc, RXSIGNAL_OVERFLOW_UNDERFLOW, &used_deopt);
                    fputc('\n', fp);
                } else {
                    fputs("    t_i0 = ", fp);
                    emit_i64_const(fp, ins->imm);
                    fputs(";\n", fp);
                }
                fputs("    t_p0 = rxnf_sel_attr(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(", t_i0);\n    if (!t_p0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fprintf(fp, "\n    p_slots[%uu] = t_p0;\n", (unsigned)ins->r0);
                if (ins->flags & 1u) fputs("    elided_ref = t_p0;\n", fp);
                break;

            case AUTO_OP_MINLINKATTR1:
            case AUTO_OP_MINLINKATTR1_IMM:
                if (op == AUTO_OP_MINLINKATTR1_IMM) {
                    fputs("    t_i0 = ", fp);
                    emit_i64_const(fp, ins->imm);
                    fputs(";\n", fp);
                } else {
                    fputs("    if (!rxnano_forge_iadd_chk(", fp);
                    emit_read_int(fp, d, ins->r2);
                    fputs(", ", fp);
                    emit_i64_const(fp, ins->imm);
                    fputs(", &t_i0)) ", fp);
                    emit_guard_fail(fp, ins->pc, RXSIGNAL_OVERFLOW_UNDERFLOW, &used_deopt);
                    fputc('\n', fp);
                }
                fputs("    t_p1 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(";\n    t_p0 = rxnf_sel_attr(t_p1, t_i0);\n"
                      "    if (!t_p0) t_p0 = (rxnf_value *)rxnano_forge_cb_minlink_grow(rt, t_p1, t_i0);\n"
                      "    if (!t_p0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fprintf(fp, "\n    p_slots[%uu] = t_p0;\n", (unsigned)ins->r0);
                if (ins->flags & 1u) fputs("    elided_ref = t_p0;\n", fp);
                break;

            case AUTO_OP_ELIDED_LINKREF:
                fputs("    if (!elided_ref) ", fp);
                emit_guard_fail(fp, ins->pc, RXSIGNAL_REFERENCE_INVALID, &used_deopt);
                fprintf(fp, "\n    p_slots[%uu] = elided_ref;\n    elided_ref = (rxnf_value *)0;\n",
                        (unsigned)ins->r0);
                break;

            case AUTO_OP_LINK:
                fprintf(fp, "    p_slots[%uu] = ", (unsigned)ins->r0);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(";\n", fp);
                break;

            case AUTO_OP_LINKREF:
                fputs("    t_p0 = (rxnf_value *)rxnano_forge_cb_linkref_check(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(");\n    if (!t_p0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fprintf(fp, "\n    p_slots[%uu] = t_p0;\n", (unsigned)ins->r0);
                break;

            case AUTO_OP_REFVALID:
                fputs("    t_i0 = rxnano_forge_cb_refvalid(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(");\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_REFSAME:
                fputs("    t_i0 = rxnano_forge_cb_refsame(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(", ", fp);
                emit_slot_ptr_expr(fp, d, ins->r2);
                fputs(");\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_UNLINK:
                emit_reset_slot_ptr(fp, d, ins->r0, max_formal);
                break;

            case AUTO_OP_UNLINK2:
                emit_reset_slot_ptr(fp, d, ins->r0, max_formal);
                emit_reset_slot_ptr(fp, d, ins->r1, max_formal);
                break;

            case AUTO_OP_ISETATTR1:
                fputs("    t_i0 = ", fp);
                if (ins->flags == 1u || ins->flags == 3u) emit_read_int(fp, d, ins->r1);
                else if (ins->flags == 2u) emit_i64_const(fp, (int64_t)ins->r1);
                else emit_i64_const(fp, ins->imm);
                fputs(";\n    t_i1 = ", fp);
                if (ins->flags == 2u || ins->flags == 3u) emit_i64_const(fp, ins->imm);
                else emit_read_int(fp, d, ins->r2);
                fputs(";\n    t_p0 = rxnf_sel_attr(", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", t_i0);\n    if (!t_p0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputs("\n    rxnf_set_i(rt, t_p0, t_i1, 0);\n", fp);
                break;

            case AUTO_OP_IGETATTR1:
                fputs("    t_i0 = ", fp);
                if (ins->flags == 1u) emit_read_int(fp, d, ins->r1);
                else emit_i64_const(fp, ins->imm);
                fputs(";\n    t_p0 = rxnf_sel_attr(", fp);
                emit_slot_ptr_expr(fp, d, ins->r2);
                fputs(", t_i0);\n    if (!t_p0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputs("\n    t_i1 = rxnf_get_i(t_p0);\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i1", 0);
                break;

            case AUTO_OP_FSETATTR1:
                fputs("    t_i0 = ", fp);
                if (ins->flags == 1u || ins->flags == 3u) emit_read_int(fp, d, ins->r1);
                else if (ins->flags == 2u) emit_i64_const(fp, (int64_t)ins->r1);
                else emit_i64_const(fp, ins->imm);
                fputs(";\n    t_f0 = ", fp);
                if (ins->flags == 2u || ins->flags == 3u) emit_f64_const_bits(fp, ins->imm);
                else emit_read_float(fp, d, ins->r2);
                fputs(";\n    t_p0 = rxnf_sel_attr(", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", t_i0);\n    if (!t_p0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputs("\n    rxnf_set_f(rt, t_p0, t_f0, 0);\n", fp);
                break;

            case AUTO_OP_FGETATTR1:
                fputs("    t_i0 = ", fp);
                if (ins->flags == 1u) emit_read_int(fp, d, ins->r1);
                else emit_i64_const(fp, ins->imm);
                fputs(";\n    t_p0 = rxnf_sel_attr(", fp);
                emit_slot_ptr_expr(fp, d, ins->r2);
                fputs(", t_i0);\n    if (!t_p0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputs("\n    t_f0 = rxnf_get_f(t_p0);\n", fp);
                emit_write_float(fp, d, ins->r0, "t_f0", 0);
                break;

            case AUTO_OP_IGETUNLINK:
                fputs("    t_i0 = rxnf_get_i(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(");\n", fp);
                emit_reset_slot_ptr(fp, d, ins->r1, max_formal);
                emit_write_int(fp, d, ins->r0, "t_i0", 0);
                break;

            case AUTO_OP_ISETUNLINK:
                fputs("    t_i0 = ", fp);
                emit_read_int(fp, d, ins->r1);
                fputs(";\n    rxnf_set_i(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", t_i0, 0);\n", fp);
                emit_reset_slot_ptr(fp, d, ins->r0, max_formal);
                break;

            case AUTO_OP_ISETUNLINK2:
                fputs("    t_i0 = ", fp);
                emit_read_int(fp, d, ins->r1);
                fputs(";\n    rxnf_set_i(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", t_i0, 0);\n", fp);
                emit_reset_slot_ptr(fp, d, ins->r0, max_formal);
                emit_reset_slot_ptr(fp, d, ins->r2, max_formal);
                break;

            case AUTO_OP_ILOADSETUNLINK2:
                fputs("    t_i0 = ", fp);
                emit_i64_const(fp, ins->imm);
                fputs(";\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                fputs("    rxnf_set_i(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(", t_i0, 0);\n", fp);
                emit_reset_slot_ptr(fp, d, ins->r1, max_formal);
                emit_reset_slot_ptr(fp, d, ins->r3, max_formal);
                break;

            case AUTO_OP_GETATTRS:
                fputs("    t_i0 = rxnf_get_nattrs(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(") + ", fp);
                emit_i64_const(fp, ins->imm);
                fputs(";\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_MINATTRS:
                if (ins->flags == 0u) {
                    fputs("    t_i0 = ", fp);
                    emit_i64_const(fp, ins->imm);
                    fputs(";\n", fp);
                } else {
                    fputs("    if (!rxnano_forge_iadd_chk(", fp);
                    emit_read_int(fp, d, ins->r1);
                    fputs(", ", fp);
                    emit_i64_const(fp, ins->imm);
                    fputs(", &t_i0)) ", fp);
                    emit_guard_fail(fp, ins->pc, RXSIGNAL_OVERFLOW_UNDERFLOW, &used_deopt);
                    fputc('\n', fp);
                }
                fputs("    t_p0 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(";\n    if (t_i0 < 0 || (t_i0 > rxnf_get_nattrs(t_p0) && !rxnano_forge_cb_minlink_grow(rt, t_p0, t_i0))) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                break;

            case AUTO_OP_SETATTRS:
                if (ins->flags == 0u) {
                    fputs("    t_i0 = ", fp);
                    emit_i64_const(fp, ins->imm);
                    fputs(";\n", fp);
                } else {
                    fputs("    if (!rxnano_forge_iadd_chk(", fp);
                    emit_read_int(fp, d, ins->r1);
                    fputs(", ", fp);
                    emit_i64_const(fp, ins->imm);
                    fputs(", &t_i0)) ", fp);
                    emit_guard_fail(fp, ins->pc, RXSIGNAL_OVERFLOW_UNDERFLOW, &used_deopt);
                    fputc('\n', fp);
                }
                fputs("    t_p0 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fprintf(fp,
                        ";\n    if (t_i0 < 0 || (t_i0 != rxnf_get_nattrs(t_p0) && "
                        "rxnano_forge_cb_exec_helper(rt, %uu, %uu, %uu, t_p0, (void *)0, (void *)0, (void *)0, t_i0) != 0)) ",
                        (unsigned)d->proc_id, (unsigned)ins->pc, (unsigned)(ins->aux | (16u << 24u)));
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                break;

            case AUTO_OP_SETTP:
                fprintf(fp, "    rxnano_forge_cb_settp(rt, %uu, ", (unsigned)d->proc_id);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fprintf(fp, ", 0x%08xu);\n", (unsigned)(uint32_t)ins->imm);
                break;

            case AUTO_OP_GETANDTP:
                fputs("    t_p0 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fprintf(fp, ";\n    t_i0 = (rxn_i64)(t_p0->status & 0x%08xu);\n",
                        (unsigned)((uint32_t)ins->imm & RXNF_READABLE_MASK));
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_SEQ_CONST: {
                uint32_t lid = c90_intern_lit(lits, ins->str_ptr, ins->str_len);
                fputs("    t_rc = rxnano_forge_cb_seq_const_slow(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fprintf(fp, ", (const char *)%s_L%u, %uu);\n",
                        pfx, (unsigned)lid, (unsigned)ins->str_len);
                emit_write_int(fp, d, ins->r0,
                               ins->subop ? "(t_rc == 0 ? RXNF_I64_C(1) : RXNF_I64_C(0))"
                                          : "(t_rc != 0 ? RXNF_I64_C(1) : RXNF_I64_C(0))", 1);
                break;
            }

            case AUTO_OP_REQ_FAST_CONST: {
                uint32_t lid = c90_intern_lit(lits, ins->str_ptr, ins->str_len);
                fputs("    rt->num_lo = num_lo; rt->num_hi = num_hi;\n"
                      "    t_rc = rxnano_forge_cb_req_const_slow(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fprintf(fp, ", (const char *)%s_L%u, %uu, %d);\n",
                        pfx, (unsigned)lid, (unsigned)ins->str_len,
                        (ins->flags & 1u) ? 1 : 0);
                emit_write_int(fp, d, ins->r0,
                               ins->subop ? "(t_rc == 0 ? RXNF_I64_C(1) : RXNF_I64_C(0))"
                                          : "(t_rc != 0 ? RXNF_I64_C(1) : RXNF_I64_C(0))", 1);
                break;
            }

            case AUTO_OP_STRLEN:
                fputs("    t_p0 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(";\n    if (t_p0->kind == RXNF_KIND_CSTR && (t_p0->status & RXNF_PRIV_ASCII)) {\n"
                      "        t_i0 = (rxn_i64)t_p0->u.cstr.len;\n"
                      "    } else if (t_p0->kind == RXNF_KIND_STR && (t_p0->status & RXNF_PRIV_ASCII)) {\n"
                      "        t_i0 = (rxn_i64)t_p0->u.str->byte_len;\n"
                      "    } else if (rxnano_forge_cb_strlen(rt, t_p0, &t_i0) < 0) ", fp);
                emit_guard_fail(fp, ins->pc, RXSIGNAL_UNICODE_ERROR, &used_deopt);
                fputc('\n', fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 0);
                break;

            case AUTO_OP_BLEN_REG:
                fputs("    t_i0 = rxnano_forge_cb_blen(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(");\n", fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_BGET:
                fputs("    if (rxnano_forge_cb_bget(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(", ", fp);
                emit_read_int(fp, d, ins->r2);
                fprintf(fp, ", %uu, %uu, &t_i0) < 0) ",
                        (unsigned)ins->subop, (unsigned)(ins->flags & 1u));
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_BGET_CONST: {
                uint32_t lid = c90_intern_lit(lits, ins->str_ptr, ins->str_len);
                fprintf(fp, "    if (rxnano_forge_cb_bget_const((const char *)%s_L%u, %uu, ",
                        pfx, (unsigned)lid, (unsigned)ins->str_len);
                emit_read_int(fp, d, ins->r1);
                fprintf(fp, ", %uu, %uu, &t_i0) < 0) ",
                        (unsigned)ins->subop, (unsigned)(ins->flags & 1u));
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;
            }

            case AUTO_OP_BSET:
                fputs("    if (rxnano_forge_cb_bset(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", ", fp);
                emit_read_int(fp, d, ins->r1);
                fputs(", ", fp);
                emit_read_int(fp, d, ins->r2);
                fprintf(fp, ", %uu, %uu) < 0) ",
                        (unsigned)ins->subop, (unsigned)(ins->flags & 1u));
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                break;

            case AUTO_OP_PGETI:
                fputs("    t_i1 = ", fp);
                emit_read_int(fp, d, ins->r2);
                fputs(";\n    if (t_i1 < 0 || rxnano_forge_cb_bget(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(", (rxn_i64)((rxn_u64)t_i1 << 3u), 8u, 1u, &t_i0) < 0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                emit_write_int(fp, d, ins->r0, "t_i0", 1);
                break;

            case AUTO_OP_PSETI:
                fputs("    t_i1 = ", fp);
                emit_read_int(fp, d, ins->r1);
                fputs(";\n    if (t_i1 < 0 || rxnano_forge_cb_bset(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", (rxn_i64)((rxn_u64)t_i1 << 3u), ", fp);
                emit_read_int(fp, d, ins->r2);
                fputs(", 8u, 1u) < 0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                break;

            case AUTO_OP_PGETF:
                fputs("    t_i1 = ", fp);
                emit_read_int(fp, d, ins->r2);
                fputs(";\n    if (t_i1 < 0 || rxnano_forge_cb_bgetf(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(", (rxn_i64)((rxn_u64)t_i1 << 3u), 8u, &t_f0) < 0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                emit_write_float(fp, d, ins->r0, "t_f0", 1);
                break;

            case AUTO_OP_PSETF:
                fputs("    t_i1 = ", fp);
                emit_read_int(fp, d, ins->r1);
                fputs(";\n    if (t_i1 < 0 || rxnano_forge_cb_bsetf(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", (rxn_i64)((rxn_u64)t_i1 << 3u), ", fp);
                emit_read_float(fp, d, ins->r2);
                fputs(", 8u) < 0) ", fp);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                break;

            case AUTO_OP_BGETF:
                fputs("    if (rxnano_forge_cb_bgetf(", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(", ", fp);
                emit_read_int(fp, d, ins->r2);
                fprintf(fp, ", %uu, &t_f0) < 0) ", (unsigned)ins->subop);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                emit_write_float(fp, d, ins->r0, "t_f0", 1);
                break;

            case AUTO_OP_BGETF_CONST: {
                uint32_t lid = c90_intern_lit(lits, ins->str_ptr, ins->str_len);
                fprintf(fp, "    if (rxnano_forge_cb_bgetf_const((const char *)%s_L%u, %uu, ",
                        pfx, (unsigned)lid, (unsigned)ins->str_len);
                emit_read_int(fp, d, ins->r1);
                fprintf(fp, ", %uu, &t_f0) < 0) ", (unsigned)ins->subop);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                emit_write_float(fp, d, ins->r0, "t_f0", 1);
                break;
            }

            case AUTO_OP_BSETF:
                fputs("    if (rxnano_forge_cb_bsetf(rt, ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", ", fp);
                emit_read_int(fp, d, ins->r1);
                fputs(", ", fp);
                emit_read_float(fp, d, ins->r2);
                fprintf(fp, ", %uu) < 0) ", (unsigned)ins->subop);
                emit_guard_fail(fp, ins->pc, gsig, &used_deopt);
                fputc('\n', fp);
                break;

            case AUTO_OP_DCOPY:
                fputs("    t_p0 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(";\n    t_p1 = ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(";\n    if (t_p0 != t_p1) {\n"
                      "        if (t_p1->kind == RXNF_KIND_DEC_INLINE && t_p0->kind <= RXNF_KIND_DEC_INLINE && !(t_p0->status & RXNF_PRIV_HAS_REF)) {\n"
                      "            t_p0->status = 0u; t_p0->kind = RXNF_KIND_DEC_INLINE;\n"
                      "            t_p0->dec_meta = t_p1->dec_meta; t_p0->meta_i16 = t_p1->meta_i16;\n"
                      "            t_p0->u.dec_u64 = t_p1->u.dec_u64;\n"
                      "        } else {\n"
                      "            rxnano_forge_cb_dcopy_reg(rt, t_p0, t_p1);\n"
                      "        }\n    }\n", fp);
                break;

            case AUTO_OP_DEC_UNARY: {
                const char *lit_expr = "(const char *)0";
                char lit_buf[128];
                if (ins->flags & 1u) {
                    uint32_t lid = c90_intern_lit(lits, ins->str_ptr, ins->str_len);
                    snprintf(lit_buf, sizeof(lit_buf), "(const char *)%s_L%u", pfx, (unsigned)lid);
                    lit_expr = lit_buf;
                }
                fputs("    rt->num_lo = num_lo; rt->num_hi = num_hi;\n", fp);
                fprintf(fp, "    if (rxnano_forge_cb_dec_unary(rt, %uu, ", (unsigned)ins->aux);
                emit_slot_ptr_expr(fp, d, ins->r0);
                fprintf(fp, ", %s) < 0) ", lit_expr);
                emit_guard_fail(fp, ins->pc, 0, &used_deopt);
                fputc('\n', fp);
                break;
            }

            case AUTO_OP_DEC_RRR: {
                int out_unb = ((ins->flags & 4u) != 0u) && desc_is_unboxed(d, ins->r0);
                uint32_t packed = ins->aux | ((uint32_t)(out_unb ? 4u : 0u) << 24u);
                fputs("    rt->num_lo = num_lo; rt->num_hi = num_hi;\n", fp);
                fprintf(fp, "    t_rc = rxnano_forge_cb_dec_rrr(rt, %uu, %uu, %uu, ",
                        (unsigned)d->proc_id, (unsigned)ins->pc, (unsigned)packed);
                if (out_unb) fputs("(void *)0", fp);
                else emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(", ", fp);
                emit_slot_ptr_expr(fp, d, ins->r2);
                fputs(");\n    if (t_rc < 0) ", fp);
                emit_guard_fail(fp, ins->pc, 0, &used_deopt);
                fputc('\n', fp);
                if (out_unb) fprintf(fp, "    u_%u = (rxn_i64)t_rc;\n", (unsigned)ins->r0);
                break;
            }

            case AUTO_OP_DEC_LIT: {
                int out_unb = ((ins->flags & 4u) != 0u) && desc_is_unboxed(d, ins->r0);
                uint32_t packed = ins->aux | ((uint32_t)(out_unb ? 4u : 0u) << 24u);
                uint32_t lid = c90_intern_lit(lits, ins->str_ptr, ins->str_len);
                fputs("    rt->num_lo = num_lo; rt->num_hi = num_hi;\n", fp);
                fprintf(fp, "    t_rc = rxnano_forge_cb_dec_lit(rt, %uu, %uu, %uu, ",
                        (unsigned)d->proc_id, (unsigned)ins->pc, (unsigned)packed);
                if (out_unb) fputs("(void *)0", fp);
                else emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", ", fp);
                emit_slot_ptr_expr(fp, d, ins->r1);
                fprintf(fp, ", (const char *)%s_L%u);\n    if (t_rc < 0) ",
                        pfx, (unsigned)lid);
                emit_guard_fail(fp, ins->pc, 0, &used_deopt);
                fputc('\n', fp);
                if (out_unb) fprintf(fp, "    u_%u = (rxn_i64)t_rc;\n", (unsigned)ins->r0);
                break;
            }

            case AUTO_OP_CALL_NATIVE: {
                int fixed = (ins->subop == AUTO_CALL_FIXED);
                if (fixed) {
                    uint32_t regs[4], k;
                    regs[0] = ins->r1; regs[1] = ins->r2; regs[2] = ins->r3; regs[3] = ins->target0;
                    for (k = 0u; k < ins->flags && k < 4u; k++) {
                        fprintf(fp, "    fargv[%uu] = ", (unsigned)k);
                        emit_slot_ptr_expr(fp, d, regs[k]);
                        fputs(";\n", fp);
                    }
                    fprintf(fp, "    t_i0 = %uu;\n", (unsigned)ins->flags);
                } else {
                    uint32_t base = ins->r1 + 1u;
                    uint32_t rem = n_slots > base ? (n_slots - base) : 0u;
                    fputs("    t_i0 = ", fp);
                    emit_read_int(fp, d, ins->r1);
                    fprintf(fp, ";\n    if (t_i0 < 0 || (rxn_u64)t_i0 > (rxn_u64)%uu) ",
                            (unsigned)rem);
                    emit_guard_fail(fp, ins->pc, RXSIGNAL_OUT_OF_RANGE, &used_deopt);
                    fputc('\n', fp);
                }
                fputs("    rt->num_lo = num_lo; rt->num_hi = num_hi;\n", fp);
                fprintf(fp, "    t_rc = rxnano_forge_cb_call_native(rt, %uu, %uu, %uu, %uu, ",
                        (unsigned)d->proc_id, (unsigned)ins->pc, (unsigned)ins->target1,
                        (unsigned)ins->aux);
                if (ins->r0 == UINT32_MAX) fputs("(void *)0", fp);
                else emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", (rxn_u32)t_i0, ", fp);
                if (fixed) {
                    fputs(ins->flags ? "(void *)fargv" : "(void *)0", fp);
                } else {
                    uint32_t base = ins->r1 + 1u;
                    if (base < n_slots) fprintf(fp, "(void *)&p_slots[%uu]", (unsigned)base);
                    else fputs("(void *)0", fp);
                }
                fprintf(fp, ", %uu);\n    if (t_rc != 0) ",
                        (unsigned)(fixed && !ins->flags && ins->r0 != UINT32_MAX ? 1u : 0u));
                emit_guard_fail(fp, ins->pc, 0, &used_deopt);
                fprintf(fp,
                        "\n    if (rt->attn_pending && rxnano_forge_cb_poll(rt, proc_id_c, %uu) != 0) "
                        "{ deopt_pc = %uu; deopt_sig = 0; goto L_deopt_leaf; }\n",
                        (unsigned)ins->target1, (unsigned)ins->target1);
                used_deopt = 1;
                break;
            }

            case AUTO_OP_CALL_DIRECT: {
                const uint32_t callee_id = ins->aux;
                const uint32_t return_pc = ins->target1;
                const rxvm_auto_call_kind kind = (rxvm_auto_call_kind)ins->subop;
                uint32_t caller_arg_base = UINT32_MAX;
                int direct_static_ok = 0;
                int res_unb = (ins->r0 == UINT32_MAX) || desc_is_any_unboxed(d, ins->r0);
                uint32_t k;

                if (callee_id < unit->total_proc_count &&
                    unit->compiled_desc_idx && unit->compiled_desc_idx[callee_id] >= 0) {
                    const rxvm_auto_proc_desc *cd =
                        &unit->batch->procs[unit->compiled_desc_idx[callee_id]];
                    if (!cd->has_explicit_deopt) direct_static_ok = 1;
                }

                for (k = 0u; k < 4u; k++) {
                    fprintf(fp, "    cargs[%uu] = (rxnf_value *)0;\n", (unsigned)k);
                }

                if (kind == AUTO_CALL_FIXED) {
                    uint32_t ar = ins->flags;
                    fprintf(fp, "    t_i0 = %uu;\n", (unsigned)ar);
                    if (ar > 0u) { fputs("    cargs[0] = ", fp); emit_slot_ptr_expr(fp, d, ins->r1); fputs(";\n", fp); }
                    if (ar > 1u) { fputs("    cargs[1] = ", fp); emit_slot_ptr_expr(fp, d, ins->r2); fputs(";\n", fp); }
                    if (ar > 2u) { fputs("    cargs[2] = ", fp); emit_slot_ptr_expr(fp, d, ins->r3); fputs(";\n", fp); }
                    if (ar > 3u) { fputs("    cargs[3] = ", fp); emit_slot_ptr_expr(fp, d, ins->target0); fputs(";\n", fp); }
                    if (ar == 0u && ins->r0 != UINT32_MAX) {
                        if (desc_is_unboxed(d, ins->r0))
                            fprintf(fp, "    u_%u = 0;\n", (unsigned)ins->r0);
                        else if (desc_is_unboxed_f64(d, ins->r0))
                            fprintf(fp, "    uf_%u = 0.0;\n", (unsigned)ins->r0);
                        else {
                            fputs("    rxnano_forge_cb_null_reg(rt, ", fp);
                            emit_slot_ptr_expr(fp, d, ins->r0);
                            fputs(");\n", fp);
                        }
                    }
                } else {
                    uint32_t cnt_r = ins->r1;
                    uint32_t win_base = cnt_r + 1u;
                    uint32_t max_win = n_slots > win_base ? (n_slots - win_base) : 0u;
                    uint32_t load_win;
                    if (max_win > RXNF_MAX_ARGS) max_win = RXNF_MAX_ARGS;
                    load_win = max_win < ins->flags ? max_win : ins->flags;
                    caller_arg_base = win_base;

                    fputs("    t_i0 = ", fp);
                    emit_read_int(fp, d, cnt_r);
                    fprintf(fp, ";\n    if (t_i0 < 0 || (rxn_u64)t_i0 > (rxn_u64)%uu) ",
                            (unsigned)max_win);
                    emit_guard_fail(fp, ins->pc, RXSIGNAL_OUT_OF_RANGE, &used_deopt);
                    fputc('\n', fp);
                    if (kind == AUTO_CALL_TYPED_COUNTED) {
                        fprintf(fp, "    rxnano_forge_cb_settp(rt, %uu, ", (unsigned)d->proc_id);
                        emit_slot_ptr_expr(fp, d, ins->r2);
                        fprintf(fp, ", 0x%08xu);\n", (unsigned)(uint32_t)ins->imm);
                    }
                    for (k = 0u; k < load_win; k++) {
                        if (desc_is_used(d, win_base + k) && !desc_is_any_unboxed(d, win_base + k)) {
                            fprintf(fp, "    cargs[%uu] = ", (unsigned)k);
                            emit_slot_ptr_expr(fp, d, win_base + k);
                            fputs(";\n", fp);
                        } else if (k >= 4u) {
                            fprintf(fp, "    cargs[%uu] = (rxnf_value *)0;\n", (unsigned)k);
                        }
                        if (k >= 4u) {
                            fprintf(fp, "    rt->extra_args[%uu] = cargs[%uu];\n",
                                    (unsigned)k, (unsigned)k);
                        }
                    }
                }

                fputs("    rt->num_lo = num_lo; rt->num_hi = num_hi;\n", fp);
                if (direct_static_ok) {
                    fprintf(fp, "    t_st = %s_p_%u(rt, ", pfx, (unsigned)callee_id);
                    if (res_unb) fputs("(void *)0", fp);
                    else emit_slot_ptr_expr(fp, d, ins->r0);
                    fputs(", (rxn_u64)t_i0, cargs[0], cargs[1], cargs[2], cargs[3]);\n", fp);
                } else {
                    fprintf(fp,
                            "    t_st = rxnano_forge_cb_call_cold(rt, %uu, %uu, %uu, ",
                            (unsigned)d->proc_id, (unsigned)return_pc, (unsigned)callee_id);
                    if (res_unb) fputs("(void *)0", fp);
                    else emit_slot_ptr_expr(fp, d, ins->r0);
                    fputs(", (rxn_u64)t_i0, cargs[0], cargs[1], cargs[2], cargs[3]);\n", fp);
                }
                used_caller_deopt = 1;
                fprintf(fp,
                        "    if (t_st != RXNF_OK) { deopt_rpc = %uu; deopt_abase = %uu; deopt_rreg = %uu; goto L_deopt_caller; }\n",
                        (unsigned)return_pc, (unsigned)caller_arg_base, (unsigned)ins->r0);
                if (ins->r0 != UINT32_MAX && desc_is_unboxed(d, ins->r0)) {
                    fprintf(fp, "    u_%u = rt->ret_int_out;\n", (unsigned)ins->r0);
                } else if (ins->r0 != UINT32_MAX && desc_is_unboxed_f64(d, ins->r0)) {
                    fprintf(fp, "    uf_%u = rt->ret_float_out;\n", (unsigned)ins->r0);
                }
                break;
            }

            case AUTO_OP_VM_HELPER: {
                int out_unb_i = (ins->r0 != UINT32_MAX && (ins->flags & 4u) && desc_is_unboxed(d, ins->r0));
                int out_unb_f = (ins->r0 != UINT32_MAX && (ins->flags & 4u) && desc_is_unboxed_f64(d, ins->r0));
                uint32_t packed = ins->aux | ((uint32_t)ins->flags << 24u);
                if (ins->flags & 8u) {
                    fputs("    rt->num_lo = num_lo; rt->num_hi = num_hi;\n", fp);
                }
                if (out_unb_i) {
                    fprintf(fp, "    rt->helper_int_out = u_%u;\n", (unsigned)ins->r0);
                } else if (out_unb_f) {
                    fprintf(fp, "    memcpy(&rt->helper_int_out, &uf_%u, sizeof(double));\n", (unsigned)ins->r0);
                }
                if ((ins->flags & 1u) && desc_is_unboxed_f64(d, ins->r1)) {
                    fprintf(fp, "    memcpy(&t_i0, &uf_%u, sizeof(double));\n", (unsigned)ins->r1);
                } else {
                    fputs("    t_i0 = ", fp);
                    if (ins->flags & 1u) {
                        emit_read_int(fp, d, ins->r1);
                    } else if (ins->flags & 2u) {
                        emit_read_int(fp, d, ins->r2);
                    } else if (ins->flags & 32u) {
                        fputc('(', fp);
                        emit_read_int(fp, d, ins->r3);
                        fputs(" + ", fp);
                        emit_i64_const(fp, ins->imm);
                        fputc(')', fp);
                    } else {
                        emit_i64_const(fp, ins->imm);
                    }
                    fputs(";\n", fp);
                }
                fprintf(fp, "    t_rc = rxnano_forge_cb_exec_helper(rt, %uu, %uu, %uu, ",
                        (unsigned)d->proc_id, (unsigned)ins->pc, (unsigned)packed);
                if (ins->r0 == UINT32_MAX || desc_is_any_unboxed(d, ins->r0)) fputs("(void *)0", fp);
                else emit_slot_ptr_expr(fp, d, ins->r0);
                fputs(", ", fp);
                if (ins->r1 == UINT32_MAX || desc_is_any_unboxed(d, ins->r1)) fputs("(void *)0", fp);
                else emit_slot_ptr_expr(fp, d, ins->r1);
                fputs(", ", fp);
                if (ins->r2 == UINT32_MAX || desc_is_any_unboxed(d, ins->r2)) fputs("(void *)0", fp);
                else emit_slot_ptr_expr(fp, d, ins->r2);
                fputs(", ", fp);
                if ((ins->flags & 32u) || ins->r3 == UINT32_MAX || desc_is_any_unboxed(d, ins->r3))
                    fputs("(void *)0", fp);
                else emit_slot_ptr_expr(fp, d, ins->r3);
                fputs(", t_i0);\n    if (t_rc < 0) ", fp);
                emit_guard_fail(fp, ins->pc, 0, &used_deopt);
                fputc('\n', fp);
                if (out_unb_i) {
                    fprintf(fp, "    u_%u = rt->helper_int_out;\n", (unsigned)ins->r0);
                } else if (out_unb_f) {
                    fprintf(fp, "    memcpy(&uf_%u, &rt->helper_int_out, sizeof(double));\n", (unsigned)ins->r0);
                }
                break;
            }
        }
    }

    if (label_used[n_insts]) {
        fprintf(fp, "L_%u:\n", (unsigned)n_insts);
    }
    emit_leave_frame_inline(fp, d);
    fputs("    rt->ret_int_out = 0;\n    return RXNF_OK;\n", fp);

    if (used_deopt || used_caller_deopt) {
        if (unit->deopt_free) {
            if (used_deopt) {
                fputs("L_deopt_leaf:\n", fp);
                emit_leave_frame_inline(fp, d);
                fputs("    return rxnano_forge_cb_panic_signal(rt, proc_id_c, deopt_pc, deopt_sig);\n", fp);
            }
            if (used_caller_deopt) {
                fputs("L_deopt_caller:\n", fp);
                emit_leave_frame_inline(fp, d);
                fputs("    return RXNF_DEOPT;\n", fp);
            }
        } else {
            fputs("    {\n        void *mat_f = (void *)0;\n        int is_cal = 0;\n", fp);
            if (used_deopt) {
                fputs("L_deopt_leaf:\n"
                      "        if (deopt_sig > 0) rt->unhandled_sig = deopt_sig;\n"
                      "        mat_f = rxnano_forge_cb_deopt_leaf(rt, proc_id_c, deopt_pc, (rxn_u32)argc, ",
                      fp);
                fputs(d->needs_warm_frame ? "(void *)wf" : "(void *)0", fp);
                fputs(", num_lo, num_hi);\n        is_cal = 0;\n        goto L_deopt_mat;\n", fp);
            }
            if (used_caller_deopt) {
                fputs("L_deopt_caller:\n"
                      "        mat_f = rxnano_forge_cb_deopt_caller(rt, proc_id_c, deopt_rpc, deopt_abase, (rxn_u32)argc, ",
                      fp);
                fputs(d->needs_warm_frame ? "(void *)wf" : "(void *)0", fp);
                fputs(", num_lo, num_hi);\n        is_cal = 1;\n        goto L_deopt_mat;\n", fp);
            }
            fputs("L_deopt_mat:\n"
                  "        if (mat_f) {\n", fp);
            for (r = 0u; r < n_slots; r++) {
                int is_arg = (r >= d->arg_reg && (r - d->arg_reg) < max_formal);
                if (!desc_is_used(d, r) || desc_is_const_ptr(d, r)) {
                    if (is_arg) {
                        uint32_t k = r - d->arg_reg;
                        fprintf(fp,
                                "            if ((rxn_u64)%uu < argc && in_args[%uu]) "
                                "rxnano_forge_cb_mat_store_slot(rt, mat_f, %uu, in_args[%uu], 0, 0.0, 3u);\n",
                                (unsigned)k, (unsigned)k, (unsigned)r, (unsigned)k);
                    }
                    continue;
                }
                if (desc_is_unboxed(d, r)) {
                    fprintf(fp, "            rxnano_forge_cb_mat_store_slot(rt, mat_f, %uu, (void *)0, u_%u, 0.0, 0u);\n",
                            (unsigned)r, (unsigned)r);
                } else if (desc_is_unboxed_f64(d, r)) {
                    fprintf(fp, "            rxnano_forge_cb_mat_store_slot(rt, mat_f, %uu, (void *)0, 0, uf_%u, 1u);\n",
                            (unsigned)r, (unsigned)r);
                } else {
                    fprintf(fp, "            rxnano_forge_cb_mat_store_slot(rt, mat_f, %uu, p_slots[%uu], 0, 0.0, %uu);\n",
                            (unsigned)r, (unsigned)r, is_arg ? 3u : 2u);
                }
            }
            fputs("            if (is_cal) rxnano_forge_cb_deopt_bind_return(rt, mat_f, deopt_rreg);\n"
                  "        }\n", fp);
            emit_leave_frame_inline(fp, d);
            fputs("        return RXNF_DEOPT;\n    }\n", fp);
        }
    }

    fputs("}\n\n", fp);
    free(label_used);
    return 1;
}

int rxnano_forge_emit_c90(const rxnano_forge_unit *unit) {
    FILE *fp;
    c90_lit_pool lits;
    const char *pfx;
    uint32_t i;
    uint32_t *mod_name_lits = NULL;
    uint32_t *exp_sym_lits  = NULL;
    uint32_t *proc_name_lits = NULL;
    uint32_t *proc_exp_lits  = NULL;
    uint32_t *nat_sym_lits   = NULL;
    uint32_t *hs_s1_lits     = NULL;

    if (!unit || !unit->batch || !unit->output_path || !*unit->output_path) return 0;
    pfx = (unit->sym_prefix && *unit->sym_prefix) ? unit->sym_prefix : "rxnf_app";
    memset(&lits, 0, sizeof(lits));

    /* Pre-intern all metadata & helper-site literals so all byte arrays emit at top of TU */
    if (unit->module_count > 0u) {
        mod_name_lits = (uint32_t *)calloc(unit->module_count, sizeof(uint32_t));
        if (!mod_name_lits) return 0;
        for (i = 0u; i < unit->module_count; i++) {
            const char *nm = unit->modules[i].name ? unit->modules[i].name : "";
            mod_name_lits[i] = c90_intern_lit(&lits, nm, (uint32_t)strlen(nm));
        }
    }
    if (unit->exp_global_count > 0u) {
        exp_sym_lits = (uint32_t *)calloc(unit->exp_global_count, sizeof(uint32_t));
        if (!exp_sym_lits) goto fail_oom;
        for (i = 0u; i < unit->exp_global_count; i++) {
            const char *s = unit->exp_globals[i].sym ? unit->exp_globals[i].sym : "";
            exp_sym_lits[i] = c90_intern_lit(&lits, s, (uint32_t)strlen(s));
        }
    }
    if (unit->total_proc_count > 0u) {
        proc_name_lits = (uint32_t *)calloc(unit->total_proc_count, sizeof(uint32_t));
        proc_exp_lits  = (uint32_t *)calloc(unit->total_proc_count, sizeof(uint32_t));
        if (!proc_name_lits || !proc_exp_lits) goto fail_oom;
        for (i = 0u; i < unit->total_proc_count; i++) {
            const char *nm = unit->all_procs[i].name ? unit->all_procs[i].name : "";
            proc_name_lits[i] = c90_intern_lit(&lits, nm, (uint32_t)strlen(nm));
            if (unit->all_procs[i].expose_sym) {
                const char *es = unit->all_procs[i].expose_sym;
                proc_exp_lits[i] = c90_intern_lit(&lits, es, (uint32_t)strlen(es));
            }
        }
    }
    if (unit->native_import_count > 0u) {
        nat_sym_lits = (uint32_t *)calloc(unit->native_import_count, sizeof(uint32_t));
        if (!nat_sym_lits) goto fail_oom;
        for (i = 0u; i < unit->native_import_count; i++) {
            const char *s = unit->native_imports[i].sym ? unit->native_imports[i].sym : "";
            nat_sym_lits[i] = c90_intern_lit(&lits, s, (uint32_t)strlen(s));
        }
    }
    if (unit->helper_site_count > 0u) {
        hs_s1_lits = (uint32_t *)calloc(unit->helper_site_count, sizeof(uint32_t));
        if (!hs_s1_lits) goto fail_oom;
        for (i = 0u; i < unit->helper_site_count; i++) {
            const rxnano_forge_helper_site *hs = &unit->helper_sites[i];
            if (hs->s1) {
                uint32_t sl = (hs->opcode == OP_ATTRSETS_REG_INT_STRING ||
                               hs->opcode == OP_ATTRSETS_REG_REG_STRING)
                              ? (uint32_t)hs->c2 : (uint32_t)hs->c1;
                hs_s1_lits[i] = c90_intern_lit(&lits, hs->s1, sl);
            }
        }
    }
    for (i = 0u; i < unit->batch->proc_count; i++) {
        const rxvm_auto_proc_desc *d = &unit->batch->procs[i];
        uint32_t k;
        for (k = 0u; k < d->inst_count; k++) {
            const rxvm_auto_inst *ins = &d->insts[k];
            rxvm_auto_op op = (rxvm_auto_op)ins->op;
            if (op == AUTO_OP_RET_STR || op == AUTO_OP_LOAD_STR ||
                op == AUTO_OP_SEQ_CONST || op == AUTO_OP_REQ_FAST_CONST ||
                op == AUTO_OP_BGET_CONST || op == AUTO_OP_BGETF_CONST ||
                op == AUTO_OP_DEC_LIT ||
                (op == AUTO_OP_DEC_UNARY && (ins->flags & 1u))) {
                (void)c90_intern_lit(&lits, ins->str_ptr, ins->str_len);
            }
        }
    }

    fp = fopen(unit->output_path, "wb");
    if (!fp) goto fail_oom;

    fputs("/*\n"
          " * Generated by cREXX rxforge (--runtime=rxnano --target=c90).\n"
          " * Strict ISO C90 (-std=c90 -pedantic clean), zero mutable globals (.bss = 0 B).\n"
          " */\n"
          "#define RXNANO_FORGE_C90_CODEGEN 1\n"
          "#include <string.h>\n"
          "#include \"rxnano_forge_rt.h\"\n\n"
          "static double rxnf_bits_f64(rxn_u64 bits) {\n"
          "    double d;\n"
          "    memcpy(&d, &bits, sizeof(d));\n"
          "    return d;\n"
          "}\n\n"
          "static rxn_i64 rxnf_sext64(rxn_i64 v, unsigned w) {\n"
          "    unsigned sh = 64u - w;\n"
          "    rxn_u64 u = ((rxn_u64)v) << sh;\n"
          "    if ((u >> 63u) != 0u) return (rxn_i64)(~((~u) >> sh));\n"
          "    return (rxn_i64)(u >> sh);\n"
          "}\n\n"
          "static rxn_i64 rxnf_get_i(const rxnf_value *v) {\n"
          "    if (v && v->kind == RXNF_KIND_INT64) return v->u.i64;\n"
          "    return rxnano_forge_cb_get_int_slow(v);\n"
          "}\n\n"
          "static void rxnf_set_i(rxnano_forge_rt *rt, rxnf_value *v, rxn_i64 val, int whole) {\n"
          "    if (v && !(v->status & (RXNF_PRIV_HAS_REF | RXNF_PRIV_TYPED | RXNF_PUBLIC_MASK))) {\n"
          "        if (whole && v->kind <= RXNF_KIND_DEC_INLINE) {\n"
          "            v->status = 0u; v->kind = RXNF_KIND_INT64; v->u.i64 = val; return;\n"
          "        }\n"
          "        if (!whole && v->kind <= RXNF_KIND_INT64) {\n"
          "            v->kind = RXNF_KIND_INT64; v->u.i64 = val; return;\n"
          "        }\n"
          "    }\n"
          "    rxnano_forge_cb_set_int_slow(rt, v, val, whole);\n"
          "}\n\n"
          "static double rxnf_get_f(const rxnf_value *v) {\n"
          "    if (v && v->kind == RXNF_KIND_FLOAT64) return v->u.f64;\n"
          "    return rxnano_forge_cb_get_float_slow(v);\n"
          "}\n\n"
          "static void rxnf_set_f(rxnano_forge_rt *rt, rxnf_value *v, double val, int whole) {\n"
          "    if (v && !(v->status & (RXNF_PRIV_HAS_REF | RXNF_PRIV_TYPED | RXNF_PUBLIC_MASK))) {\n"
          "        if (whole && v->kind <= RXNF_KIND_DEC_INLINE) {\n"
          "            v->status = 0u; v->kind = RXNF_KIND_FLOAT64; v->u.f64 = val; return;\n"
          "        }\n"
          "        if (!whole && (v->kind == RXNF_KIND_NONE || v->kind == RXNF_KIND_FLOAT64)) {\n"
          "            v->kind = RXNF_KIND_FLOAT64; v->u.f64 = val; return;\n"
          "        }\n"
          "    }\n"
          "    rxnano_forge_cb_set_float_slow(rt, v, val, whole);\n"
          "}\n\n"
          "static rxnf_value *rxnf_sel_attr(rxnf_value *root, rxn_i64 idx1) {\n"
          "    if (root && root->kind == RXNF_KIND_OBJ && root->u.obj) {\n"
          "        if (idx1 >= 1 && (rxn_u64)idx1 <= (rxn_u64)root->u.obj->num_attrs && root->u.obj->attrs) {\n"
          "            root->u.obj->num_chunks = (rxn_u16)(root->u.obj->num_chunks | 0x8000u);\n"
          "            return root->u.obj->attrs[(size_t)idx1 - 1u];\n"
          "        }\n"
          "        return (rxnf_value *)0;\n"
          "    }\n"
          "    return (rxnf_value *)rxnano_forge_cb_select_attr_slow(root, idx1);\n"
          "}\n\n"
          "static rxn_i64 rxnf_get_nattrs(const rxnf_value *v) {\n"
          "    if (v && v->kind == RXNF_KIND_OBJ && v->u.obj) return (rxn_i64)v->u.obj->num_attrs;\n"
          "    if (v && v->kind <= RXNF_KIND_BIN) return 0;\n"
          "    return rxnano_forge_cb_get_attrs_slow(v);\n"
          "}\n\n"
          "typedef void (*rxnf_unused_fn_t)(void);\n"
          "static const rxnf_unused_fn_t rxnf_helper_refs[8] = {\n"
          "    (rxnf_unused_fn_t)rxnf_bits_f64,\n"
          "    (rxnf_unused_fn_t)rxnf_sext64,\n"
          "    (rxnf_unused_fn_t)rxnf_get_i,\n"
          "    (rxnf_unused_fn_t)rxnf_set_i,\n"
          "    (rxnf_unused_fn_t)rxnf_get_f,\n"
          "    (rxnf_unused_fn_t)rxnf_set_f,\n"
          "    (rxnf_unused_fn_t)rxnf_sel_attr,\n"
          "    (rxnf_unused_fn_t)rxnf_get_nattrs\n"
          "};\n\n",
          fp);

    /* Emit .rodata byte literals */
    for (i = 0u; i < lits.count; i++) {
        emit_byte_array_decl(fp, pfx, lits.items[i].id, lits.items[i].bytes, lits.items[i].len);
    }
    if (lits.count > 0u) fputc('\n', fp);

    /* Forward declarations for all compiled procedures */
    for (i = 0u; i < unit->batch->proc_count; i++) {
        fprintf(fp,
                "static rxn_u64 %s_p_%u(void *raw_rt, void *raw_ret, rxn_u64 argc,\n"
                "                       void *raw_a0, void *raw_a1, void *raw_a2, void *raw_a3);\n",
                pfx, (unsigned)unit->batch->procs[i].proc_id);
    }
    fputc('\n', fp);

    /* Procedure definitions */
    for (i = 0u; i < unit->batch->proc_count; i++) {
        if (!emit_c90_procedure(fp, unit, &unit->batch->procs[i], &lits, pfx)) {
            fclose(fp);
            goto fail_oom;
        }
    }

    /* .rodata Package Descriptor Tables (0 B mutable globals) */
    fprintf(fp, "static const rxnano_forge_mod_meta %s_mods[%uu] = {\n",
            pfx, (unsigned)(unit->module_count ? unit->module_count : 1u));
    if (unit->module_count == 0u) {
        fputs("    { \"\", 0u, 0xFFFFu, 0u, 0u }\n};\n\n", fp);
    } else {
        for (i = 0u; i < unit->module_count; i++) {
            const rxnano_forge_mod_meta *mm = &unit->modules[i];
            fprintf(fp, "    { (const char *)%s_L%u, %uu, %uu, %uu, %uu }%s\n",
                    pfx, (unsigned)mod_name_lits[i],
                    (unsigned)mm->num_globals, (unsigned)mm->init_proc_id,
                    (unsigned)mm->exp_global_begin, (unsigned)mm->exp_global_count,
                    (i + 1u < unit->module_count) ? "," : "");
        }
        fputs("};\n\n", fp);
    }

    if (unit->exp_global_count > 0u) {
        fprintf(fp, "static const rxnano_forge_exp_global %s_exp_globs[%uu] = {\n",
                pfx, (unsigned)unit->exp_global_count);
        for (i = 0u; i < unit->exp_global_count; i++) {
            fprintf(fp, "    { (const char *)%s_L%u, %uu, %uu }%s\n",
                    pfx, (unsigned)exp_sym_lits[i],
                    (unsigned)unit->exp_globals[i].mod_idx,
                    (unsigned)unit->exp_globals[i].global_idx,
                    (i + 1u < unit->exp_global_count) ? "," : "");
        }
        fputs("};\n\n", fp);
    }

    fprintf(fp, "static const rxnano_forge_proc_meta %s_procs[%uu] = {\n",
            pfx, (unsigned)(unit->total_proc_count ? unit->total_proc_count : 1u));
    if (unit->total_proc_count == 0u) {
        fputs("    { \"\", (const char *)0, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u }\n};\n\n", fp);
    } else {
        for (i = 0u; i < unit->total_proc_count; i++) {
            const rxnano_forge_proc_meta *pm = &unit->all_procs[i];
            fprintf(fp, "    { (const char *)%s_L%u, ", pfx, (unsigned)proc_name_lits[i]);
            if (pm->expose_sym) fprintf(fp, "(const char *)%s_L%u, ", pfx, (unsigned)proc_exp_lits[i]);
            else                fputs("(const char *)0, ", fp);
            fprintf(fp, "%uu, %uu, %uu, %uu, %uu, %uu, %uu, %uu, %uu, %uu, 0u }%s\n",
                    (unsigned)pm->mod_idx, (unsigned)pm->mod_proc_idx,
                    (unsigned)pm->owned_locals, (unsigned)pm->globals_count,
                    (unsigned)pm->arg_reg, (unsigned)pm->nominal_slots,
                    (unsigned)pm->start_word_pc,
                    (unsigned)pm->needs_warm_frame, (unsigned)pm->has_explicit_deopt,
                    (unsigned)pm->is_compiled,
                    (i + 1u < unit->total_proc_count) ? "," : "");
        }
        fputs("};\n\n", fp);
    }

    fprintf(fp, "static const rxnano_forge_fn %s_fns[%uu] = {\n",
            pfx, (unsigned)(unit->total_proc_count ? unit->total_proc_count : 1u));
    if (unit->total_proc_count == 0u) {
        fputs("    (rxnano_forge_fn)0\n};\n\n", fp);
    } else {
        for (i = 0u; i < unit->total_proc_count; i++) {
            if (unit->compiled_desc_idx && unit->compiled_desc_idx[i] >= 0) {
                fprintf(fp, "    %s_p_%u%s\n", pfx, (unsigned)i,
                        (i + 1u < unit->total_proc_count) ? "," : "");
            } else {
                fprintf(fp, "    (rxnano_forge_fn)0%s\n",
                        (i + 1u < unit->total_proc_count) ? "," : "");
            }
        }
        fputs("};\n\n", fp);
    }

    if (unit->native_import_count > 0u) {
        fprintf(fp, "static const rxnano_forge_native_import %s_natives[%uu] = {\n",
                pfx, (unsigned)unit->native_import_count);
        for (i = 0u; i < unit->native_import_count; i++) {
            fprintf(fp, "    { %uu, 0u, %uu, (const char *)%s_L%u }%s\n",
                    (unsigned)unit->native_imports[i].mod_idx,
                    (unsigned)unit->native_imports[i].local_proc,
                    pfx, (unsigned)nat_sym_lits[i],
                    (i + 1u < unit->native_import_count) ? "," : "");
        }
        fputs("};\n\n", fp);
    }

    if (unit->helper_site_count > 0u) {
        fprintf(fp, "static const rxnano_forge_helper_site %s_hsites[%uu] = {\n",
                pfx, (unsigned)unit->helper_site_count);
        for (i = 0u; i < unit->helper_site_count; i++) {
            const rxnano_forge_helper_site *hs = &unit->helper_sites[i];
            fprintf(fp, "    { %uu, %uu, %uu, ",
                    (unsigned)hs->mod_idx, (unsigned)hs->opcode, (unsigned)hs->pc);
            emit_i64_const(fp, hs->c1);
            fputs(", ", fp);
            emit_i64_const(fp, hs->c2);
            fputs(", ", fp);
            if (hs->s1) fprintf(fp, "(const char *)%s_L%u", pfx, (unsigned)hs_s1_lits[i]);
            else        fputs("(const char *)0", fp);
            fprintf(fp, ", (const char *)0 }%s\n",
                    (i + 1u < unit->helper_site_count) ? "," : "");
        }
        fputs("};\n\n", fp);
    }

    if (!unit->deopt_free && unit->pc_map_count > 0u) {
        fprintf(fp, "static const rxnano_forge_pc_map %s_pcmaps[%uu] = {\n",
                pfx, (unsigned)unit->pc_map_count);
        for (i = 0u; i < unit->pc_map_count; i++) {
            fprintf(fp, "    { %uu, 0u, %uu, %uu }%s\n",
                    (unsigned)unit->pc_maps[i].mod_idx,
                    (unsigned)unit->pc_maps[i].word_pc,
                    (unsigned)unit->pc_maps[i].hw_pc,
                    (i + 1u < unit->pc_map_count) ? "," : "");
        }
        fputs("};\n\n", fp);
    }

    if (unit->rxg8_data && unit->rxg8_size > 0u) {
        fprintf(fp, "static const unsigned char %s_rxg8[%luu] = {",
                pfx, (unsigned long)unit->rxg8_size);
        for (i = 0u; i < (uint32_t)unit->rxg8_size; i++) {
            if ((i & 15u) == 0u) fputs("\n    ", fp);
            fprintf(fp, "0x%02xu%s", (unsigned)unit->rxg8_data[i],
                    (i + 1u < (uint32_t)unit->rxg8_size) ? ", " : "");
        }
        fputs("\n};\n\n", fp);
    }

    if (!unit->deopt_free && unit->rxnbin_data && unit->rxnbin_size > 0u) {
        /* Portable ISO C90 8-byte alignment wrapper so rxnano_mount_xip mounts
         * the .rxnbin image directly in .rodata (is_xip = 1, 0 B RAM copy!). */
        fprintf(fp,
                "typedef union %s_xip_align_u {\n"
                "    unsigned char bytes[%luu];\n"
                "    double align_f64;\n"
                "    rxn_u64 align_u64;\n"
                "} %s_xip_align_t;\n"
                "static const %s_xip_align_t %s_rxnbin = {{\n",
                pfx, (unsigned long)unit->rxnbin_size, pfx, pfx, pfx);
        for (i = 0u; i < (uint32_t)unit->rxnbin_size; i++) {
            if ((i & 15u) == 0u) fputs("    ", fp);
            fprintf(fp, "0x%02xu%s", (unsigned)unit->rxnbin_data[i],
                    (i + 1u < (uint32_t)unit->rxnbin_size) ? (((i & 15u) == 15u) ? ",\n" : ", ") : "\n");
        }
        fputs("}};\n\n", fp);
    }

    fprintf(fp, "const rxnano_forge_pkg %s = {\n",
            (unit->package_symbol && *unit->package_symbol) ? unit->package_symbol : "rxforge_pkg_app");
    fprintf(fp, "    %uu,\n",
            (unsigned)((unit->strip_mode ? RXNANO_FORGE_PKG_STRIPPED : 0u) |
                       (unit->deopt_free ? RXNANO_FORGE_PKG_DEOPT_FREE : 0u)));
    fprintf(fp, "    %uu, %uu, %uu, %uu, %uu, %uu, %uu,\n",
            (unsigned)unit->module_count,
            (unsigned)unit->exp_global_count,
            (unsigned)unit->total_proc_count,
            (unsigned)unit->main_proc_id,
            (unsigned)unit->native_import_count,
            (unsigned)unit->helper_site_count,
            (unsigned)(unit->deopt_free ? 0u : unit->pc_map_count));
    fprintf(fp, "    %s_mods,\n", pfx);
    if (unit->exp_global_count > 0u) fprintf(fp, "    %s_exp_globs,\n", pfx);
    else                             fputs("    (const rxnano_forge_exp_global *)0,\n", fp);
    fprintf(fp, "    %s_procs,\n    %s_fns,\n", pfx, pfx);
    if (unit->native_import_count > 0u) fprintf(fp, "    %s_natives,\n", pfx);
    else                                fputs("    (const rxnano_forge_native_import *)0,\n", fp);
    if (unit->helper_site_count > 0u) fprintf(fp, "    %s_hsites,\n", pfx);
    else                              fputs("    (const rxnano_forge_helper_site *)0,\n", fp);
    if (!unit->deopt_free && unit->pc_map_count > 0u) fprintf(fp, "    %s_pcmaps,\n", pfx);
    else                                              fputs("    (const rxnano_forge_pc_map *)0,\n", fp);
    if (unit->rxg8_data && unit->rxg8_size > 0u)
        fprintf(fp, "    %s_rxg8, %luu,\n", pfx, (unsigned long)unit->rxg8_size);
    else
        fputs("    (const unsigned char *)0, 0u,\n", fp);
    if (!unit->deopt_free && unit->rxnbin_data && unit->rxnbin_size > 0u)
        fprintf(fp, "    %s_rxnbin.bytes, %luu,\n", pfx, (unsigned long)unit->rxnbin_size);
    else
        fputs("    (const unsigned char *)0, 0u,\n", fp);
    if (unit->deopt_free) fputs("    (const rxnano_forge_interp_vtable *)0,\n", fp);
    else                  fputs("    &rxnano_forge_interp_ops,\n", fp);
    if (unit->has_static_rxpa) fputs("    rxnano_rxpa_replay_static\n", fp);
    else                       fputs("    (int (*)(struct rxnano_vm *))0\n", fp);
    fputs("};\n\n", fp);

    if (unit->emit_main_entry) {
        fprintf(fp,
                "int main(int argc, char **argv) {\n"
                "    return rxnano_forge_entry_main(argc, argv, &%s);\n"
                "}\n",
                (unit->package_symbol && *unit->package_symbol) ? unit->package_symbol : "rxforge_pkg_app");
    }

    fclose(fp);
    free(mod_name_lits);
    free(exp_sym_lits);
    free(proc_name_lits);
    free(proc_exp_lits);
    free(nat_sym_lits);
    free(hs_s1_lits);
    c90_free_lits(&lits);
    return 1;

fail_oom:
    free(mod_name_lits);
    free(exp_sym_lits);
    free(proc_name_lits);
    free(proc_exp_lits);
    free(nat_sym_lits);
    free(hs_s1_lits);
    c90_free_lits(&lits);
    return 0;
}
