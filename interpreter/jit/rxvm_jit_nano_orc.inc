/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Nano-Forge Direct LLVM Object Backend (NFG-AC-04):
 *   rxforge --runtime=rxnano [--target=native|wasm32|wasi]
 *
 * Lowers rxvm_auto_proc_desc[] directly to native / wasm32 LLVM IR over
 * 16 B (ILP32 / wasm32) / 24 B (LP64) nano_value and zero-.bss rxnano_forge_rt
 * (RXNANO_FORGE_RT_PTR_BASE == 56), sharing 100% of librxnano.a's runtime ABI
 * with the ISO C90 Nano-Forge backend.
 */

struct NanoLlvmProcLower {
    llvm::Module &mod;
    llvm::LLVMContext &ctx;
    llvm::IRBuilder<> ir;
    llvm::MDBuilder md;
    const rxnano_forge_unit &unit;
    const rxvm_auto_batch &batch;
    const rxvm_auto_layout &lay;
    const rxvm_auto_proc_desc &desc;
    llvm::Function *fn;
    llvm::Function *const *local_fns;
    llvm::StringMap<llvm::GlobalVariable *> *rodata_map;

    llvm::IntegerType *i8;
    llvm::IntegerType *i16;
    llvm::IntegerType *i32;
    llvm::IntegerType *i64;
    llvm::IntegerType *word;
    llvm::Type *f64;
    llvm::PointerType *ptr;
    llvm::MDNode *hot_branch;

    llvm::Value *rt_arg;
    llvm::Value *ret_cell_arg;
    llvm::Value *argc_arg;

    llvm::Value *fslots_base_val = nullptr;
    llvm::Value *wf_var = nullptr;
    llvm::Value *wf_depth_var = nullptr;
    llvm::Value *inc_cd_var = nullptr;
    llvm::Value *cur_num_lo = nullptr;
    llvm::Value *cur_num_hi = nullptr;
    llvm::Value *elided_ref_var = nullptr;

    std::vector<llvm::Value *> unboxed_vars{};
    std::vector<llvm::Value *> unboxed_f64_vars{};
    std::vector<llvm::Value *> slot_ptrs{};
    std::vector<llvm::Value *> in_args_vals{};
    llvm::Value *omitted_ptr_val = nullptr;
    uint32_t max_formal_val = 0u;
    std::vector<llvm::BasicBlock *> inst_blocks{};

    struct LeafDeoptEdge {
        llvm::BasicBlock *from;
        uint32_t pc;
        int32_t sig;
    };
    struct CallerDeoptEdge {
        llvm::BasicBlock *from;
        uint32_t return_pc;
        uint32_t caller_arg_base;
        uint32_t ret_reg;
    };
    std::vector<LeafDeoptEdge> leaf_deopts{};
    std::vector<CallerDeoptEdge> caller_deopts{};
    bool open = false;

    NanoLlvmProcLower(llvm::Module &m,
                      const rxnano_forge_unit &u,
                      const rxvm_auto_proc_desc &d,
                      llvm::Function *f,
                      llvm::Function *const *fns,
                      llvm::StringMap<llvm::GlobalVariable *> *rmap)
        : mod(m), ctx(m.getContext()), ir(ctx), md(ctx),
          unit(u), batch(*u.batch), lay(*u.batch->layout), desc(d),
          fn(f), local_fns(fns), rodata_map(rmap),
          i8(ir.getInt8Ty()), i16(ir.getInt16Ty()), i32(ir.getInt32Ty()), i64(ir.getInt64Ty()),
          word(ir.getIntNTy(static_cast<unsigned>((u.batch->layout->ptr_size ? u.batch->layout->ptr_size : 8u) * 8u))),
          f64(ir.getDoubleTy()),
          ptr(llvm::PointerType::getUnqual(ctx)),
          hot_branch(md.createBranchWeights(100000, 1)),
          rt_arg(fn->getArg(0)), ret_cell_arg(fn->getArg(1)), argc_arg(fn->getArg(2)) {}

    size_t psize() const {
        return lay.ptr_size ? static_cast<size_t>(lay.ptr_size) : sizeof(void *);
    }
    size_t rt_ptr_off(size_t slot) const {
        return static_cast<size_t>(RXNANO_FORGE_RT_PTR_BASE) + slot * psize();
    }
    /* rxnano_forge_rt scalar offsets (invariant across ILP32 & LP64):
     *   +0 call_depth (u32), +4 proc_count (u32), +8 helper_int_out (i64),
     *   +16 ret_int_out (i64), +24 ret_float_out (f64), +32 num_lo (u64),
     *   +40 num_hi (u32), +44 attn_pending (u32), +48 global_epoch (u64)
     * Pointer block starting at +56:
     *   0: vm, 1: omitted_arg, 2: proc_entries, 3: proc_depth,
     *   4: warm_frames, 5: fixed_slots, 6..37: extra_args[0..31] */
    static constexpr size_t RT_CALL_DEPTH     = 0u;
    static constexpr size_t RT_HELPER_INT_OUT = 8u;
    static constexpr size_t RT_RET_INT_OUT    = 16u;
    static constexpr size_t RT_RET_FLOAT_OUT  = 24u;
    static constexpr size_t RT_NUM_LO         = 32u;
    static constexpr size_t RT_NUM_HI         = 40u;
    static constexpr size_t RT_ATTN_PENDING   = 44u;
    static constexpr size_t RT_GLOBAL_EPOCH   = 48u;

    llvm::BasicBlock *add_bb(const char *name) {
        return llvm::BasicBlock::Create(ctx, name, fn);
    }

    llvm::Value *byte_gep(llvm::Value *base, size_t offset) {
        return ir.CreateInBoundsGEP(i8, base, llvm::ConstantInt::get(word, offset));
    }

    llvm::FunctionCallee ext_cb(const char *sym, llvm::FunctionType *fty) {
        return mod.getOrInsertFunction(sym, fty);
    }

    bool is_used(uint32_t r) const {
        return r < desc.nominal_slots && desc.reg_flags &&
               (desc.reg_flags[r] & RXVM_AUTO_REG_USED) != 0u;
    }
    bool is_unboxed(uint32_t r) const {
        return r < desc.owned_locals && desc.reg_flags &&
               (desc.reg_flags[r] & RXVM_AUTO_REG_UNBOXED) != 0u;
    }
    bool is_unboxed_f64(uint32_t r) const {
        return r < desc.owned_locals && desc.reg_flags &&
               (desc.reg_flags[r] & RXVM_AUTO_REG_UNBOXED_F64) != 0u;
    }
    bool is_any_unboxed(uint32_t r) const {
        return is_unboxed(r) || is_unboxed_f64(r);
    }
    bool is_const_ptr(uint32_t r) const {
        return r < desc.nominal_slots && desc.reg_flags &&
               (desc.reg_flags[r] & RXVM_AUTO_REG_CONST_PTR) != 0u &&
               desc.fixed_slot_ptrs && desc.fixed_slot_ptrs[r] != nullptr;
    }

    llvm::Value *rodata_lit_ptr(const char *bytes, uint32_t len) {
        llvm::StringRef key(bytes ? bytes : "", len);
        if (rodata_map) {
            auto it = rodata_map->find(key);
            if (it != rodata_map->end()) return it->second;
        }
        std::vector<uint8_t> raw(static_cast<size_t>(len) + 1u, 0u);
        if (bytes && len > 0u) std::memcpy(raw.data(), bytes, len);
        auto *arr = llvm::ConstantDataArray::get(ctx, raw);
        auto *gv = new llvm::GlobalVariable(
            mod, arr->getType(), true, llvm::GlobalValue::PrivateLinkage, arr, ".rxnf_lit");
        gv->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
        gv->setAlignment(llvm::Align(1));
        if (rodata_map) (*rodata_map)[key] = gv;
        return gv;
    }

    void flush_num_ctx() {
        if (cur_num_lo && cur_num_hi) {
            ir.CreateStore(ir.CreateLoad(i64, cur_num_lo), byte_gep(rt_arg, RT_NUM_LO));
            ir.CreateStore(ir.CreateLoad(i32, cur_num_hi), byte_gep(rt_arg, RT_NUM_HI));
        }
    }

    void bump_epoch() {
        auto *ep = byte_gep(rt_arg, RT_GLOBAL_EPOCH);
        ir.CreateStore(ir.CreateAdd(ir.CreateLoad(i64, ep), ir.getInt64(1)), ep);
    }

    void branch_deopt(uint32_t pc, int32_t sig) {
        auto *bb = add_bb("deopt.leaf");
        ir.CreateBr(bb);
        leaf_deopts.push_back({bb, pc, sig});
        ir.ClearInsertionPoint();
        open = false;
    }

    void guard_true(llvm::Value *cond, uint32_t pc, int32_t sig) {
        auto *ok_bb = add_bb("guard.ok");
        auto *fail_bb = add_bb("deopt.guard");
        ir.CreateCondBr(cond, ok_bb, fail_bb, hot_branch);
        leaf_deopts.push_back({fail_bb, pc, sig});
        ir.SetInsertPoint(ok_bb);
        open = true;
    }

    void emit_poll(uint32_t pc) {
        auto *attn = ir.CreateLoad(i32, byte_gep(rt_arg, RT_ATTN_PENDING));
        attn->setAlignment(llvm::Align(4));
        auto *clear = ir.CreateICmpEQ(attn, ir.getInt32(0));
        auto *cont_bb = add_bb("poll.ok");
        auto *slow_bb = add_bb("poll.slow");
        ir.CreateCondBr(clear, cont_bb, slow_bb, hot_branch);
        ir.SetInsertPoint(slow_bb);
        auto *pty = llvm::FunctionType::get(i32, {ptr, i32, i32}, false);
        auto *rc = ir.CreateCall(ext_cb("rxnano_forge_cb_poll", pty),
                                 {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(pc)});
        auto *deopt_bb = add_bb("poll.deopt");
        ir.CreateCondBr(ir.CreateICmpEQ(rc, ir.getInt32(0)), cont_bb, deopt_bb, hot_branch);
        leaf_deopts.push_back({deopt_bb, pc, 0});
        ir.SetInsertPoint(cont_bb);
        open = true;
    }

    llvm::Value *fixed_slot_of(uint32_t r) {
        if (!fslots_base_val) return llvm::ConstantPointerNull::get(ptr);
        return ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, fslots_base_val, r));
    }

    llvm::Value *base_cell_of(uint32_t r) {
        if (r < desc.owned_locals) {
            if (desc.needs_warm_frame && wf_var) {
                auto *wf = ir.CreateLoad(ptr, wf_var);
                auto *bl = ir.CreateLoad(ptr, wf); /* wf->baselocals at +0 */
                return ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, bl, r));
            }
            return llvm::ConstantPointerNull::get(ptr);
        }
        if (desc.fixed_slot_ptrs && r < desc.nominal_slots && desc.fixed_slot_ptrs[r]) {
            return fixed_slot_of(r);
        }
        if (desc.arg_reg >= 1u && r == desc.arg_reg - 1u && desc.needs_warm_frame && wf_var) {
            auto *wf = ir.CreateLoad(ptr, wf_var);
            auto *bl = ir.CreateLoad(ptr, wf);
            return ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, bl, r));
        }
        if (r >= desc.arg_reg && (r - desc.arg_reg) < max_formal_val &&
            (r - desc.arg_reg) < in_args_vals.size() && omitted_ptr_val) {
            uint32_t k = r - desc.arg_reg;
            auto *ok_k = ir.CreateAnd(ir.CreateICmpULT(ir.getInt64(k), argc_arg),
                                      ir.CreateIsNotNull(in_args_vals[k]));
            return ir.CreateSelect(ok_k, in_args_vals[k], omitted_ptr_val);
        }
        return llvm::ConstantPointerNull::get(ptr);
    }

    void reset_slot_ptr(uint32_t r) {
        if (r < desc.nominal_slots && !is_any_unboxed(r) && !is_const_ptr(r) &&
            r < slot_ptrs.size() && slot_ptrs[r]) {
            ir.CreateStore(base_cell_of(r), slot_ptrs[r]);
        }
    }

    llvm::Value *slot_ptr_of(uint32_t r) {
        if (r == UINT32_MAX || r >= desc.nominal_slots || is_any_unboxed(r))
            return llvm::ConstantPointerNull::get(ptr);
        if (is_const_ptr(r)) return fixed_slot_of(r);
        if (r < slot_ptrs.size() && slot_ptrs[r]) return ir.CreateLoad(ptr, slot_ptrs[r]);
        return llvm::ConstantPointerNull::get(ptr);
    }

    /* Fast inline nano_value (status@0, kind@4, u.i64/f64/obj@8) readers & writers */
    llvm::Value *read_cell_int(llvm::Value *cell) {
        auto *kind = ir.CreateLoad(i8, byte_gep(cell, 4u));
        auto *is_i = ir.CreateICmpEQ(kind, ir.getInt8(RXNF_KIND_INT64));
        auto *fast_bb = add_bb("geti.fast");
        auto *slow_bb = add_bb("geti.slow");
        auto *done_bb = add_bb("geti.done");
        ir.CreateCondBr(is_i, fast_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(fast_bb);
        auto *fv = ir.CreateLoad(i64, byte_gep(cell, 8u));
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(slow_bb);
        auto *fty = llvm::FunctionType::get(i64, {ptr}, false);
        auto *sv = ir.CreateCall(ext_cb("rxnano_forge_cb_get_int_slow", fty), {cell});
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(done_bb);
        auto *phi = ir.CreatePHI(i64, 2);
        phi->addIncoming(fv, fast_bb);
        phi->addIncoming(sv, slow_bb);
        open = true;
        return phi;
    }

    llvm::Value *read_int(uint32_t r) {
        if (is_unboxed(r)) {
            if (r < unboxed_vars.size() && unboxed_vars[r])
                return ir.CreateLoad(i64, unboxed_vars[r]);
            return ir.getInt64(0);
        }
        return read_cell_int(slot_ptr_of(r));
    }

    void write_cell_int(llvm::Value *cell, llvm::Value *val, bool whole) {
        auto *st = ir.CreateLoad(i32, cell);
        auto *no_ref = ir.CreateICmpEQ(
            ir.CreateAnd(st, ir.getInt32(RXNF_PRIV_HAS_REF | RXNF_PRIV_TYPED | RXNF_PUBLIC_MASK)),
            ir.getInt32(0));
        auto *kind = ir.CreateLoad(i8, byte_gep(cell, 4u));
        uint8_t max_k = whole ? RXNF_KIND_DEC_INLINE : RXNF_KIND_INT64;
        auto *k_ok = ir.CreateICmpULE(kind, ir.getInt8(max_k));
        auto *fast_ok = ir.CreateAnd(no_ref, k_ok);

        auto *fast_bb = add_bb("seti.fast");
        auto *slow_bb = add_bb("seti.slow");
        auto *done_bb = add_bb("seti.done");
        ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(fast_bb);
        if (whole) ir.CreateStore(ir.getInt32(0), cell);
        ir.CreateStore(ir.getInt8(RXNF_KIND_INT64), byte_gep(cell, 4u));
        ir.CreateStore(val, byte_gep(cell, 8u));
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(slow_bb);
        auto *fty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, i64, i32}, false);
        ir.CreateCall(ext_cb("rxnano_forge_cb_set_int_slow", fty),
                      {rt_arg, cell, val, ir.getInt32(whole ? 1 : 0)});
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(done_bb);
        open = true;
    }

    void write_int(uint32_t r, llvm::Value *val, bool whole) {
        if (is_unboxed(r)) {
            if (r < unboxed_vars.size() && unboxed_vars[r]) ir.CreateStore(val, unboxed_vars[r]);
            return;
        }
        write_cell_int(slot_ptr_of(r), val, whole);
    }

    llvm::Value *read_cell_float(llvm::Value *cell) {
        auto *kind = ir.CreateLoad(i8, byte_gep(cell, 4u));
        auto *is_f = ir.CreateICmpEQ(kind, ir.getInt8(RXNF_KIND_FLOAT64));
        auto *fast_bb = add_bb("getf.fast");
        auto *slow_bb = add_bb("getf.slow");
        auto *done_bb = add_bb("getf.done");
        ir.CreateCondBr(is_f, fast_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(fast_bb);
        auto *fv = ir.CreateLoad(f64, byte_gep(cell, 8u));
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(slow_bb);
        auto *fty = llvm::FunctionType::get(f64, {ptr}, false);
        auto *sv = ir.CreateCall(ext_cb("rxnano_forge_cb_get_float_slow", fty), {cell});
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(done_bb);
        auto *phi = ir.CreatePHI(f64, 2);
        phi->addIncoming(fv, fast_bb);
        phi->addIncoming(sv, slow_bb);
        open = true;
        return phi;
    }

    llvm::Value *read_float(uint32_t r) {
        if (is_unboxed_f64(r)) {
            if (r < unboxed_f64_vars.size() && unboxed_f64_vars[r])
                return ir.CreateLoad(f64, unboxed_f64_vars[r]);
            return llvm::ConstantFP::get(f64, 0.0);
        }
        return read_cell_float(slot_ptr_of(r));
    }

    void write_cell_float(llvm::Value *cell, llvm::Value *val, bool whole) {
        auto *st = ir.CreateLoad(i32, cell);
        auto *no_ref = ir.CreateICmpEQ(
            ir.CreateAnd(st, ir.getInt32(RXNF_PRIV_HAS_REF | RXNF_PRIV_TYPED | RXNF_PUBLIC_MASK)),
            ir.getInt32(0));
        auto *kind = ir.CreateLoad(i8, byte_gep(cell, 4u));
        llvm::Value *k_ok = whole
            ? ir.CreateICmpULE(kind, ir.getInt8(RXNF_KIND_DEC_INLINE))
            : ir.CreateOr(ir.CreateICmpEQ(kind, ir.getInt8(RXNF_KIND_NONE)),
                          ir.CreateICmpEQ(kind, ir.getInt8(RXNF_KIND_FLOAT64)));
        auto *fast_ok = ir.CreateAnd(no_ref, k_ok);

        auto *fast_bb = add_bb("setf.fast");
        auto *slow_bb = add_bb("setf.slow");
        auto *done_bb = add_bb("setf.done");
        ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(fast_bb);
        if (whole) ir.CreateStore(ir.getInt32(0), cell);
        ir.CreateStore(ir.getInt8(RXNF_KIND_FLOAT64), byte_gep(cell, 4u));
        ir.CreateStore(val, byte_gep(cell, 8u));
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(slow_bb);
        auto *fty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, f64, i32}, false);
        ir.CreateCall(ext_cb("rxnano_forge_cb_set_float_slow", fty),
                      {rt_arg, cell, val, ir.getInt32(whole ? 1 : 0)});
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(done_bb);
        open = true;
    }

    void write_float(uint32_t r, llvm::Value *val, bool whole) {
        if (is_unboxed_f64(r)) {
            if (r < unboxed_f64_vars.size() && unboxed_f64_vars[r])
                ir.CreateStore(val, unboxed_f64_vars[r]);
            return;
        }
        write_cell_float(slot_ptr_of(r), val, whole);
    }

    /* Inline 1-based attribute selection over nano_obj (num_attrs@lay.num_attributes_offset,
     * attrs@lay.native_ops_offset), returning NULL on out-of-range */
    llvm::Value *select_attr_cell(llvm::Value *root, llvm::Value *idx1) {
        auto *kind = ir.CreateLoad(i8, byte_gep(root, 4u));
        auto *is_obj = ir.CreateICmpEQ(kind, ir.getInt8(RXNF_KIND_OBJ));
        auto *obj_bb = add_bb("attr.obj");
        auto *slow_bb = add_bb("attr.slow");
        auto *in_bb = add_bb("attr.in");
        auto *done_bb = add_bb("attr.done");
        ir.CreateCondBr(is_obj, obj_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(obj_bb);
        auto *optr = ir.CreateLoad(ptr, byte_gep(root, 8u));
        auto *onull = ir.CreateIsNull(optr);
        auto *chk_bb = add_bb("attr.chk");
        auto *oor_bb = add_bb("attr.oor");
        ir.CreateCondBr(onull, oor_bb, chk_bb, hot_branch);

        ir.SetInsertPoint(chk_bb);
        auto *nattrs32 = ir.CreateLoad(i32, byte_gep(optr, lay.num_attributes_offset));
        auto *nattrs64 = ir.CreateZExt(nattrs32, i64);
        auto *idx0 = ir.CreateSub(idx1, ir.getInt64(1));
        auto *ok = ir.CreateICmpULT(idx0, nattrs64);
        ir.CreateCondBr(ok, in_bb, oor_bb, hot_branch);

        ir.SetInsertPoint(in_bb);
        auto *arr = ir.CreateLoad(ptr, byte_gep(optr, lay.native_ops_offset));
        auto *idx_w = (word == i64) ? idx0 : ir.CreateTrunc(idx0, word);
        auto *elem = ir.CreateLoad(ptr, ir.CreateInBoundsGEP(ptr, arr, idx_w));
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(oor_bb);
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(slow_bb);
        auto *fty = llvm::FunctionType::get(ptr, {ptr, i64}, false);
        auto *sres = ir.CreateCall(ext_cb("rxnano_forge_cb_select_attr_slow", fty), {root, idx1});
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(done_bb);
        auto *phi = ir.CreatePHI(ptr, 3);
        phi->addIncoming(elem, in_bb);
        phi->addIncoming(llvm::ConstantPointerNull::get(ptr), oor_bb);
        phi->addIncoming(sres, slow_bb);
        open = true;
        return phi;
    }

    void emit_leave_frame() {
        if (desc.needs_warm_frame && wf_var && wf_depth_var) {
            auto *wf = ir.CreateLoad(ptr, wf_var);
            auto *has_wf = ir.CreateIsNotNull(wf);
            auto *wf_bb = add_bb("leave.wf");
            auto *after_wf = add_bb("leave.after_wf");
            ir.CreateCondBr(has_wf, wf_bb, after_wf, hot_branch);

            ir.SetInsertPoint(wf_bb);
            auto *pd_base = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_ptr_off(3u)));
            auto *pd_slot = ir.CreateConstInBoundsGEP1_64(i32, pd_base, desc.proc_id);
            ir.CreateStore(ir.CreateLoad(i32, wf_depth_var), pd_slot);
            auto *rfl = ir.CreateLoad(i8, byte_gep(wf, lay.frame_ref_flags_offset));
            auto *dirty = ir.CreateICmpNE(rfl, ir.getInt8(0));
            auto *rel_bb = add_bb("leave.rel_slow");
            ir.CreateCondBr(dirty, rel_bb, after_wf);

            ir.SetInsertPoint(rel_bb);
            auto *rty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr}, false);
            ir.CreateCall(ext_cb("rxnano_forge_cb_release_warm_frame_slow", rty), {rt_arg, wf});
            ir.CreateBr(after_wf);

            ir.SetInsertPoint(after_wf);
        }
        if (inc_cd_var) {
            auto *did = ir.CreateICmpNE(ir.CreateLoad(i8, inc_cd_var), ir.getInt8(0));
            auto *dec_bb = add_bb("leave.cd");
            auto *done_bb = add_bb("leave.done");
            ir.CreateCondBr(did, dec_bb, done_bb, hot_branch);

            ir.SetInsertPoint(dec_bb);
            auto *cdp = byte_gep(rt_arg, RT_CALL_DEPTH);
            ir.CreateStore(ir.CreateSub(ir.CreateLoad(i32, cdp), ir.getInt32(1)), cdp);
            ir.CreateBr(done_bb);

            ir.SetInsertPoint(done_bb);
        }
    }

    llvm::CmpInst::Predicate icmp_pred(uint8_t subop) const {
        switch (static_cast<rxvm_auto_cmp>(subop)) {
            case AUTO_CMP_EQ: return llvm::CmpInst::ICMP_EQ;
            case AUTO_CMP_NE: return llvm::CmpInst::ICMP_NE;
            case AUTO_CMP_LT: return llvm::CmpInst::ICMP_SLT;
            case AUTO_CMP_LE: return llvm::CmpInst::ICMP_SLE;
            case AUTO_CMP_GT: return llvm::CmpInst::ICMP_SGT;
            case AUTO_CMP_GE: return llvm::CmpInst::ICMP_SGE;
        }
        return llvm::CmpInst::ICMP_EQ;
    }

    llvm::CmpInst::Predicate fcmp_pred(uint8_t subop) const {
        switch (static_cast<rxvm_auto_cmp>(subop)) {
            case AUTO_CMP_EQ: return llvm::CmpInst::FCMP_OEQ;
            case AUTO_CMP_NE: return llvm::CmpInst::FCMP_UNE;
            case AUTO_CMP_LT: return llvm::CmpInst::FCMP_OLT;
            case AUTO_CMP_LE: return llvm::CmpInst::FCMP_OLE;
            case AUTO_CMP_GT: return llvm::CmpInst::FCMP_OGT;
            case AUTO_CMP_GE: return llvm::CmpInst::FCMP_OGE;
        }
        return llvm::CmpInst::FCMP_OEQ;
    }

    llvm::Value *eval_int_alu(uint8_t subop, llvm::Value *lhs, llvm::Value *rhs, uint32_t pc) {
        switch (static_cast<rxvm_auto_alu>(subop)) {
            case AUTO_ALU_ADD:
            case AUTO_ALU_SUB:
            case AUTO_ALU_MUL: {
                llvm::Intrinsic::ID iid =
                    (subop == AUTO_ALU_ADD) ? llvm::Intrinsic::sadd_with_overflow
                  : (subop == AUTO_ALU_SUB) ? llvm::Intrinsic::ssub_with_overflow
                                            : llvm::Intrinsic::smul_with_overflow;
                auto *pair = ir.CreateBinaryIntrinsic(iid, lhs, rhs);
                auto *res = ir.CreateExtractValue(pair, 0);
                auto *ovf = ir.CreateExtractValue(pair, 1);
                guard_true(ir.CreateNot(ovf), pc, RXSIGNAL_OVERFLOW_UNDERFLOW);
                return res;
            }
            case AUTO_ALU_ADDW: return ir.CreateAdd(lhs, rhs);
            case AUTO_ALU_SUBW: return ir.CreateSub(lhs, rhs);
            case AUTO_ALU_MULW: return ir.CreateMul(lhs, rhs);
            case AUTO_ALU_DIV: {
                auto *nz = ir.CreateICmpNE(rhs, ir.getInt64(0));
                guard_true(nz, pc, RXSIGNAL_DIVISION_BY_ZERO);
                auto *not_min_m1 = ir.CreateNot(
                    ir.CreateAnd(ir.CreateICmpEQ(lhs, ir.getInt64(INT64_MIN)),
                                 ir.CreateICmpEQ(rhs, ir.getInt64(-1))));
                guard_true(not_min_m1, pc, RXSIGNAL_OVERFLOW_UNDERFLOW);
                return ir.CreateSDiv(lhs, rhs);
            }
            case AUTO_ALU_MOD: {
                auto *nz = ir.CreateICmpNE(rhs, ir.getInt64(0));
                guard_true(nz, pc, RXSIGNAL_DIVISION_BY_ZERO);
                auto *is_min_m1 = ir.CreateAnd(ir.CreateICmpEQ(lhs, ir.getInt64(INT64_MIN)),
                                               ir.CreateICmpEQ(rhs, ir.getInt64(-1)));
                auto *safe_rhs = ir.CreateSelect(is_min_m1, ir.getInt64(1), rhs);
                return ir.CreateSelect(is_min_m1, ir.getInt64(0), ir.CreateSRem(lhs, safe_rhs));
            }
            case AUTO_ALU_AND: return ir.CreateAnd(lhs, rhs);
            case AUTO_ALU_OR:  return ir.CreateOr(lhs, rhs);
            case AUTO_ALU_XOR: return ir.CreateXor(lhs, rhs);
            case AUTO_ALU_LAND:
                return ir.CreateZExt(ir.CreateAnd(ir.CreateICmpNE(lhs, ir.getInt64(0)),
                                                  ir.CreateICmpNE(rhs, ir.getInt64(0))), i64);
            case AUTO_ALU_LOR:
                return ir.CreateZExt(ir.CreateOr(ir.CreateICmpNE(lhs, ir.getInt64(0)),
                                                 ir.CreateICmpNE(rhs, ir.getInt64(0))), i64);
            case AUTO_ALU_SHL:
            case AUTO_ALU_SHR:
            case AUTO_ALU_USHR: {
                guard_true(ir.CreateICmpULT(rhs, ir.getInt64(64)), pc, RXSIGNAL_OUT_OF_RANGE);
                return (subop == AUTO_ALU_SHL) ? ir.CreateShl(lhs, rhs)
                     : (subop == AUTO_ALU_SHR) ? ir.CreateAShr(lhs, rhs)
                                               : ir.CreateLShr(lhs, rhs);
            }
            case AUTO_ALU_SEXT: {
                auto *ge1 = ir.CreateICmpSGE(rhs, ir.getInt64(1));
                auto *le64 = ir.CreateICmpSLE(rhs, ir.getInt64(64));
                guard_true(ir.CreateAnd(ge1, le64), pc, RXSIGNAL_OUT_OF_RANGE);
                auto *sh = ir.CreateSub(ir.getInt64(64), rhs);
                return ir.CreateAShr(ir.CreateShl(lhs, sh), sh);
            }
        }
        return ir.getInt64(0);
    }

    llvm::Value *eval_float_alu(uint8_t subop, llvm::Value *lhs, llvm::Value *rhs) {
        switch (static_cast<rxvm_auto_falu>(subop)) {
            case AUTO_FALU_ADD: return ir.CreateFAdd(lhs, rhs);
            case AUTO_FALU_SUB: return ir.CreateFSub(lhs, rhs);
            case AUTO_FALU_MUL: return ir.CreateFMul(lhs, rhs);
            case AUTO_FALU_DIV: return ir.CreateFDiv(lhs, rhs);
            case AUTO_FALU_IDIV:
            case AUTO_FALU_MOD:
            case AUTO_FALU_POW: {
                uint32_t mop = (subop == AUTO_FALU_IDIV) ? AUTO_FMATH_FIDIV
                             : (subop == AUTO_FALU_MOD)  ? AUTO_FMATH_FMOD : AUTO_FMATH_POW;
                auto *mty = llvm::FunctionType::get(f64, {i32, f64, f64}, false);
                return ir.CreateCall(ext_cb("rxnano_forge_cb_fmath", mty),
                                     {ir.getInt32(mop), lhs, rhs});
            }
        }
        return llvm::ConstantFP::get(f64, 0.0);
    }

    void lower() {
        auto *entry_bb = add_bb("entry");
        ir.SetInsertPoint(entry_bb);
        open = true;

        const uint32_t n_slots = desc.nominal_slots;
        const uint32_t n_insts = desc.inst_count;
        const uint32_t req_args = desc.min_written_args;
        uint32_t max_formal = desc.min_args > req_args ? desc.min_args : req_args;
        if (max_formal > RXNF_MAX_ARGS) max_formal = RXNF_MAX_ARGS;

        unboxed_vars.assign(desc.owned_locals, nullptr);
        unboxed_f64_vars.assign(desc.owned_locals, nullptr);
        slot_ptrs.assign(n_slots, nullptr);

        for (uint32_t r = 0; r < desc.owned_locals; ++r) {
            if (!is_used(r)) continue;
            if (is_unboxed(r)) {
                unboxed_vars[r] = ir.CreateAlloca(i64, nullptr, "u_" + std::to_string(r));
                ir.CreateStore(ir.getInt64(0), unboxed_vars[r]);
            } else if (is_unboxed_f64(r)) {
                unboxed_f64_vars[r] = ir.CreateAlloca(f64, nullptr, "uf_" + std::to_string(r));
                ir.CreateStore(llvm::ConstantFP::get(f64, 0.0), unboxed_f64_vars[r]);
            }
        }
        for (uint32_t r = 0; r < n_slots; ++r) {
            if (!is_any_unboxed(r) && !is_const_ptr(r)) {
                slot_ptrs[r] = ir.CreateAlloca(ptr, nullptr, "p_" + std::to_string(r));
                ir.CreateStore(llvm::ConstantPointerNull::get(ptr), slot_ptrs[r]);
            }
        }

        cur_num_lo = ir.CreateAlloca(i64, nullptr, "num_lo");
        cur_num_hi = ir.CreateAlloca(i32, nullptr, "num_hi");
        inc_cd_var = ir.CreateAlloca(i8, nullptr, "did_inc_cd");
        elided_ref_var = ir.CreateAlloca(ptr, nullptr, "elided_ref");
        ir.CreateStore(ir.getInt8(0), inc_cd_var);
        ir.CreateStore(llvm::ConstantPointerNull::get(ptr), elided_ref_var);

        if (desc.overrides_num_ctx) {
            ir.CreateStore(ir.getInt64(desc.init_num_lo), cur_num_lo);
            ir.CreateStore(ir.getInt32(desc.init_num_hi), cur_num_hi);
        } else {
            ir.CreateStore(ir.CreateLoad(i64, byte_gep(rt_arg, RT_NUM_LO)), cur_num_lo);
            ir.CreateStore(ir.CreateLoad(i32, byte_gep(rt_arg, RT_NUM_HI)), cur_num_hi);
        }

        if (desc.needs_warm_frame) {
            wf_var = ir.CreateAlloca(ptr, nullptr, "wf");
            wf_depth_var = ir.CreateAlloca(i32, nullptr, "wf_depth");
            ir.CreateStore(llvm::ConstantPointerNull::get(ptr), wf_var);
            ir.CreateStore(ir.getInt32(0), wf_depth_var);
        }

        bool has_fixed = false;
        if (desc.fixed_slot_ptrs) {
            for (uint32_t r = 0; r < n_slots; ++r) {
                if (desc.fixed_slot_ptrs[r] != nullptr) { has_fixed = true; break; }
            }
        }
        if (has_fixed) {
            auto *fs_tbl = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_ptr_off(5u)));
            fslots_base_val = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, fs_tbl, desc.proc_id));
        }

        /* Bind incoming formal argument pointers (a0..a3 + rt->extra_args[4..]) */
        std::vector<llvm::Value *> in_args(max_formal, nullptr);
        for (uint32_t k = 0; k < max_formal; ++k) {
            if (k < 4u) {
                in_args[k] = fn->getArg(3u + k);
            } else {
                auto *has_k = ir.CreateICmpUGT(argc_arg, ir.getInt64(k));
                auto *ld_bb = add_bb("arg.extra");
                auto *mg_bb = add_bb("arg.merge");
                auto *cur_b = ir.GetInsertBlock();
                ir.CreateCondBr(has_k, ld_bb, mg_bb);
                ir.SetInsertPoint(ld_bb);
                auto *ev = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_ptr_off(6u + k)));
                ir.CreateBr(mg_bb);
                ir.SetInsertPoint(mg_bb);
                auto *phi = ir.CreatePHI(ptr, 2);
                phi->addIncoming(llvm::ConstantPointerNull::get(ptr), cur_b);
                phi->addIncoming(ev, ld_bb);
                in_args[k] = phi;
            }
        }

        auto *omitted_ptr = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_ptr_off(1u)));
        in_args_vals = in_args;
        omitted_ptr_val = omitted_ptr;
        max_formal_val = max_formal;
        for (uint32_t r = 0; r < n_slots; ++r) {
            if (is_any_unboxed(r) || is_const_ptr(r) || !slot_ptrs[r]) continue;
            if (!is_used(r)) continue;
            if (r >= desc.arg_reg && (r - desc.arg_reg) < max_formal) {
                uint32_t k = r - desc.arg_reg;
                if (k < req_args) {
                    ir.CreateStore(in_args[k], slot_ptrs[r]);
                } else {
                    auto *ok_k = ir.CreateAnd(ir.CreateICmpULT(ir.getInt64(k), argc_arg),
                                              ir.CreateIsNotNull(in_args[k]));
                    ir.CreateStore(ir.CreateSelect(ok_k, in_args[k], omitted_ptr), slot_ptrs[r]);
                }
            } else if (desc.fixed_slot_ptrs && desc.fixed_slot_ptrs[r]) {
                ir.CreateStore(fixed_slot_of(r), slot_ptrs[r]);
            }
        }

        /* Entry call-depth, argc & non-null required-argument guards */
        auto *cd_cur = ir.CreateLoad(i32, byte_gep(rt_arg, RT_CALL_DEPTH));
        llvm::Value *entry_ok = ir.CreateAnd(
            ir.CreateICmpULT(cd_cur, ir.getInt32(384u)),
            ir.CreateAnd(ir.CreateICmpUGE(argc_arg, ir.getInt64(req_args)),
                         ir.CreateICmpULE(argc_arg, ir.getInt64(RXNF_MAX_ARGS))));
        for (uint32_t k = 0; k < req_args; ++k) {
            entry_ok = ir.CreateAnd(entry_ok, ir.CreateIsNotNull(in_args[k]));
        }
        guard_true(entry_ok, desc.start_pc, 0);
        emit_poll(desc.start_pc);

        if (desc.needs_warm_frame) {
            auto *pd_tbl = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_ptr_off(3u)));
            auto *pd_slot = ir.CreateConstInBoundsGEP1_64(i32, pd_tbl, desc.proc_id);
            auto *depth = ir.CreateLoad(i32, pd_slot);
            ir.CreateStore(depth, wf_depth_var);
            guard_true(ir.CreateICmpULT(depth, ir.getInt32(RXNF_MAX_DEPTH)), desc.start_pc, RXSIGNAL_FAILURE);

            auto *wf_tbl = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_ptr_off(4u)));
            auto *wf_row = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, wf_tbl, desc.proc_id));
            auto *has_row = ir.CreateIsNotNull(wf_row);
            auto *row_bb = add_bb("wf.row");
            auto *acq_bb = add_bb("wf.acq");
            auto *got_bb = add_bb("wf.got");
            ir.CreateCondBr(has_row, row_bb, acq_bb, hot_branch);

            ir.SetInsertPoint(row_bb);
            auto *dw = (word == i32) ? depth : ir.CreateZExt(depth, word);
            auto *cached = ir.CreateLoad(ptr, ir.CreateInBoundsGEP(ptr, wf_row, dw));
            ir.CreateCondBr(ir.CreateIsNotNull(cached), got_bb, acq_bb, hot_branch);

            ir.SetInsertPoint(acq_bb);
            auto *aty = llvm::FunctionType::get(ptr, {ptr, i32, i32}, false);
            auto *fresh = ir.CreateCall(ext_cb("rxnano_forge_cb_acquire_warm_frame", aty),
                                        {rt_arg, ir.getInt32(desc.proc_id), depth});
            ir.CreateBr(got_bb);

            ir.SetInsertPoint(got_bb);
            auto *wf_phi = ir.CreatePHI(ptr, 2);
            wf_phi->addIncoming(cached, row_bb);
            wf_phi->addIncoming(fresh, acq_bb);
            guard_true(ir.CreateIsNotNull(wf_phi), desc.start_pc, RXSIGNAL_FAILURE);
            ir.CreateStore(wf_phi, wf_var);
            ir.CreateStore(ir.CreateAdd(depth, ir.getInt32(1)), pd_slot);

            auto *bl = ir.CreateLoad(ptr, wf_phi);
            for (uint32_t r = 0; r < desc.owned_locals; ++r) {
                if (is_used(r) && !is_any_unboxed(r) && slot_ptrs[r]) {
                    ir.CreateStore(ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, bl, r)),
                                   slot_ptrs[r]);
                }
            }
            if (desc.arg_reg >= 1u && is_used(desc.arg_reg - 1u) && slot_ptrs[desc.arg_reg - 1u]) {
                auto *a0_cell = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, bl, desc.arg_reg - 1u));
                ir.CreateStore(a0_cell, slot_ptrs[desc.arg_reg - 1u]);
                write_cell_int(a0_cell, argc_arg, true);
            }
        }

        {
            auto *cdp = byte_gep(rt_arg, RT_CALL_DEPTH);
            ir.CreateStore(ir.CreateAdd(ir.CreateLoad(i32, cdp), ir.getInt32(1)), cdp);
            ir.CreateStore(ir.getInt8(1), inc_cd_var);
        }

        /* Precompute branch targets so elided_ref clears on control-flow joins */
        std::vector<uint8_t> label_used(n_insts + 1u, 0u);
        for (uint32_t i = 0; i < n_insts; ++i) {
            const auto &ins = desc.insts[i];
            const auto op = static_cast<rxvm_auto_op>(ins.op);
            if (op == AUTO_OP_JUMP || op == AUTO_OP_BCTP || op == AUTO_OP_BCF ||
                op == AUTO_OP_UNLINKBR || op == AUTO_OP_BRF || op == AUTO_OP_BRT ||
                op == AUTO_OP_BR_CMP_RR || op == AUTO_OP_BR_CMP_RI ||
                op == AUTO_OP_BR_FCMP_RR || op == AUTO_OP_BR_DEC_RR ||
                op == AUTO_OP_BRTPANDT || op == AUTO_OP_BRTPT) {
                if (ins.target0 <= n_insts) label_used[ins.target0] = 1u;
            } else if (op == AUTO_OP_BRTF) {
                if (ins.target0 <= n_insts) label_used[ins.target0] = 1u;
                if (ins.target1 <= n_insts) label_used[ins.target1] = 1u;
            } else if (op == AUTO_OP_JUMP_TABLE && ins.aux < desc.jump_table_count) {
                const auto &jt = desc.jump_tables[ins.aux];
                if (jt.is_int_switch) {
                    if (jt.default_inst <= n_insts) label_used[jt.default_inst] = 1u;
                    for (uint32_t k = 0; k < jt.case_count; ++k) {
                        if (jt.case_target_insts[k] <= n_insts) label_used[jt.case_target_insts[k]] = 1u;
                    }
                } else {
                    for (uint32_t k = 0; k < jt.count; ++k) {
                        if (jt.target_insts[k] <= n_insts) label_used[jt.target_insts[k]] = 1u;
                    }
                }
            }
        }

        /* Create basic blocks for every instruction + fallthrough exit */
        inst_blocks.resize(n_insts + 1u);
        for (uint32_t i = 0; i <= n_insts; ++i) {
            inst_blocks[i] = add_bb("L");
        }
        ir.CreateBr(inst_blocks[0]);

        auto jump_to = [&](uint32_t cur_i, uint32_t tgt_i, uint32_t pc) {
            if (tgt_i <= cur_i) emit_poll(pc);
            ir.CreateBr(inst_blocks[tgt_i <= n_insts ? tgt_i : n_insts]);
            ir.ClearInsertionPoint();
            open = false;
        };

        for (uint32_t i = 0; i < n_insts; ++i) {
            const auto &ins = desc.insts[i];
            ir.SetInsertPoint(inst_blocks[i]);
            open = true;
            if (label_used[i]) {
                ir.CreateStore(llvm::ConstantPointerNull::get(ptr), elided_ref_var);
            }

            switch (static_cast<rxvm_auto_op>(ins.op)) {
                case AUTO_OP_NOP:
                    break;
                case AUTO_OP_DEOPT:
                case AUTO_OP_CALL_DYNAMIC:
                    branch_deopt(ins.pc, 0);
                    break;
                case AUTO_OP_JUMP:
                    jump_to(i, ins.target0, ins.pc);
                    break;
                case AUTO_OP_BRF:
                case AUTO_OP_BRT: {
                    auto *v = read_int(ins.r0);
                    auto *c = (ins.op == AUTO_OP_BRT)
                        ? ir.CreateICmpNE(v, ir.getInt64(0))
                        : ir.CreateICmpEQ(v, ir.getInt64(0));
                    auto *t_bb = (ins.target0 <= i) ? add_bb("br.back") : inst_blocks[ins.target0];
                    ir.CreateCondBr(c, t_bb, inst_blocks[i + 1u]);
                    if (ins.target0 <= i) {
                        ir.SetInsertPoint(t_bb);
                        emit_poll(ins.pc);
                        ir.CreateBr(inst_blocks[ins.target0]);
                    }
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_BRTF: {
                    auto *c = ir.CreateICmpNE(read_int(ins.r0), ir.getInt64(0));
                    auto *tb = (ins.target0 <= i) ? add_bb("brt.back") : inst_blocks[ins.target0];
                    auto *fb = (ins.target1 <= i) ? add_bb("brf.back") : inst_blocks[ins.target1];
                    ir.CreateCondBr(c, tb, fb);
                    if (ins.target0 <= i) {
                        ir.SetInsertPoint(tb);
                        emit_poll(ins.pc);
                        ir.CreateBr(inst_blocks[ins.target0]);
                    }
                    if (ins.target1 <= i) {
                        ir.SetInsertPoint(fb);
                        emit_poll(ins.pc);
                        ir.CreateBr(inst_blocks[ins.target1]);
                    }
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_BR_CMP_RR:
                case AUTO_OP_BR_CMP_RI: {
                    auto *lhs = read_int(ins.r0);
                    auto *rhs = (ins.op == AUTO_OP_BR_CMP_RI) ? ir.getInt64(ins.imm) : read_int(ins.r1);
                    auto *c = ir.CreateICmp(icmp_pred(ins.subop), lhs, rhs);
                    auto *tb = (ins.target0 <= i) ? add_bb("brc.back") : inst_blocks[ins.target0];
                    ir.CreateCondBr(c, tb, inst_blocks[i + 1u]);
                    if (ins.target0 <= i) {
                        ir.SetInsertPoint(tb);
                        emit_poll(ins.pc);
                        ir.CreateBr(inst_blocks[ins.target0]);
                    }
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_BR_FCMP_RR: {
                    auto *c = ir.CreateFCmp(fcmp_pred(ins.subop), read_float(ins.r0), read_float(ins.r1));
                    auto *tb = (ins.target0 <= i) ? add_bb("brfc.back") : inst_blocks[ins.target0];
                    ir.CreateCondBr(c, tb, inst_blocks[i + 1u]);
                    if (ins.target0 <= i) {
                        ir.SetInsertPoint(tb);
                        emit_poll(ins.pc);
                        ir.CreateBr(inst_blocks[ins.target0]);
                    }
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_BCTP: {
                    auto *nv = eval_int_alu(AUTO_ALU_ADD, read_int(ins.r0), ir.getInt64(1), ins.pc);
                    write_int(ins.r0, nv, false);
                    jump_to(i, ins.target0, ins.pc);
                    break;
                }
                case AUTO_OP_BCF: {
                    auto *v = read_int(ins.r0);
                    auto *at_end = ir.CreateICmpEQ(v, ir.getInt64(0));
                    auto *end_bb = add_bb("bcf.end");
                    auto *step_bb = add_bb("bcf.step");
                    ir.CreateCondBr(at_end, end_bb, step_bb);

                    ir.SetInsertPoint(end_bb);
                    jump_to(i, ins.target0, ins.pc);

                    ir.SetInsertPoint(step_bb);
                    open = true;
                    auto *nv0 = eval_int_alu(AUTO_ALU_SUB, v, ir.getInt64(1), ins.pc);
                    llvm::Value *nv1 = nullptr;
                    if (ins.r1 != UINT32_MAX) {
                        nv1 = eval_int_alu(AUTO_ALU_ADD, read_int(ins.r1), ir.getInt64(1), ins.pc);
                    }
                    write_int(ins.r0, nv0, false);
                    if (ins.r1 != UINT32_MAX) {
                        write_int(ins.r1, nv1, false);
                    }
                    break;
                }
                case AUTO_OP_UNLINKBR:
                    reset_slot_ptr(ins.r0);
                    jump_to(i, ins.target0, ins.pc);
                    break;
                case AUTO_OP_BRTPANDT: {
                    llvm::Value *st = is_any_unboxed(ins.r0)
                        ? static_cast<llvm::Value *>(ir.getInt32(0))
                        : static_cast<llvm::Value *>(ir.CreateLoad(i32, slot_ptr_of(ins.r0)));
                    auto *c = ir.CreateICmpNE(
                        ir.CreateAnd(st, ir.getInt32(static_cast<uint32_t>(ins.imm) & RXNF_READABLE_MASK)),
                        ir.getInt32(0));
                    auto *tb = (ins.target0 <= i) ? add_bb("brtp.back") : inst_blocks[ins.target0];
                    ir.CreateCondBr(c, tb, inst_blocks[i + 1u]);
                    if (ins.target0 <= i) {
                        ir.SetInsertPoint(tb);
                        emit_poll(ins.pc);
                        ir.CreateBr(inst_blocks[ins.target0]);
                    }
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_BRTPT: {
                    llvm::Value *st = is_any_unboxed(ins.r0)
                        ? static_cast<llvm::Value *>(ir.getInt32(0))
                        : static_cast<llvm::Value *>(ir.CreateLoad(i32, slot_ptr_of(ins.r0)));
                    auto *c = ir.CreateICmpNE(ir.CreateAnd(st, ir.getInt32(RXNF_PUBLIC_MASK)), ir.getInt32(0));
                    auto *tb = (ins.target0 <= i) ? add_bb("brtpt.back") : inst_blocks[ins.target0];
                    ir.CreateCondBr(c, tb, inst_blocks[i + 1u]);
                    if (ins.target0 <= i) {
                        ir.SetInsertPoint(tb);
                        emit_poll(ins.pc);
                        ir.CreateBr(inst_blocks[ins.target0]);
                    }
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_JUMP_TABLE: {
                    const auto &jt = desc.jump_tables[ins.aux];
                    if (jt.is_int_switch) {
                        auto *def_bb = (jt.default_inst <= i) ? add_bb("sw.def_back") : inst_blocks[jt.default_inst];
                        auto *sw = ir.CreateSwitch(read_int(ins.r0), def_bb, jt.case_count);
                        if (jt.default_inst <= i) {
                            ir.SetInsertPoint(def_bb);
                            emit_poll(ins.pc);
                            ir.CreateBr(inst_blocks[jt.default_inst]);
                        }
                        for (uint32_t k = 0; k < jt.case_count; ++k) {
                            uint32_t ti = jt.case_target_insts[k];
                            auto *cbb = (ti <= i) ? add_bb("sw.back") : inst_blocks[ti];
                            sw->addCase(ir.getInt64(jt.case_keys[k]), cbb);
                            if (ti <= i) {
                                ir.SetInsertPoint(cbb);
                                emit_poll(ins.pc);
                                ir.CreateBr(inst_blocks[ti]);
                            }
                        }
                    } else {
                        llvm::Value *imm_v = is_unboxed(ins.r0) ? read_int(ins.r0) : ir.getInt64(0);
                        llvm::Value *v0_p = is_unboxed(ins.r0) ? llvm::ConstantPointerNull::get(ptr) : slot_ptr_of(ins.r0);
                        auto *nil = llvm::ConstantPointerNull::get(ptr);
                        auto *hty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxnano_forge_cb_exec_helper", hty),
                                                 {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc),
                                                  ir.getInt32(ins.r1), v0_p, nil, nil, nil, imm_v});
                        auto *fail_bb = add_bb("jt.deopt");
                        leaf_deopts.push_back({fail_bb, ins.pc, 0});
                        auto *sw = ir.CreateSwitch(rc, fail_bb, jt.count);
                        for (uint32_t k = 0; k < jt.count; ++k) {
                            uint32_t ti = jt.target_insts[k];
                            auto *cbb = (ti <= i) ? add_bb("jt.back") : inst_blocks[ti];
                            sw->addCase(ir.getInt32(jt.target_pcs[k]), cbb);
                            if (ti <= i) {
                                ir.SetInsertPoint(cbb);
                                emit_poll(ins.pc);
                                ir.CreateBr(inst_blocks[ti]);
                            }
                        }
                    }
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_RET_VOID:
                    emit_leave_frame();
                    ir.CreateStore(ir.getInt64(0), byte_gep(rt_arg, RT_RET_INT_OUT));
                    ir.CreateRet(ir.getInt64(RXNF_OK));
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                case AUTO_OP_RET_INT: {
                    llvm::Value *rv = ir.getInt64(ins.imm);
                    auto *has_ret = ir.CreateIsNotNull(ret_cell_arg);
                    auto *st_bb = add_bb("ret.i.store");
                    auto *af_bb = add_bb("ret.i.after");
                    ir.CreateCondBr(has_ret, st_bb, af_bb);
                    ir.SetInsertPoint(st_bb);
                    auto *sty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, i64}, false);
                    ir.CreateCall(ext_cb("rxnano_forge_cb_store_scalar_return", sty), {rt_arg, ret_cell_arg, rv});
                    ir.CreateBr(af_bb);
                    ir.SetInsertPoint(af_bb);
                    emit_leave_frame();
                    ir.CreateStore(rv, byte_gep(rt_arg, RT_RET_INT_OUT));
                    ir.CreateRet(ir.getInt64(RXNF_OK));
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_RET_FLOAT: {
                    double d = 0.0;
                    std::memcpy(&d, &ins.imm, sizeof(double));
                    llvm::Value *fv = llvm::ConstantFP::get(f64, d);
                    auto *has_ret = ir.CreateIsNotNull(ret_cell_arg);
                    auto *st_bb = add_bb("ret.f.store");
                    auto *af_bb = add_bb("ret.f.after");
                    ir.CreateCondBr(has_ret, st_bb, af_bb);
                    ir.SetInsertPoint(st_bb);
                    auto *sty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, f64}, false);
                    ir.CreateCall(ext_cb("rxnano_forge_cb_store_float_return", sty), {rt_arg, ret_cell_arg, fv});
                    ir.CreateBr(af_bb);
                    ir.SetInsertPoint(af_bb);
                    emit_leave_frame();
                    ir.CreateStore(fv, byte_gep(rt_arg, RT_RET_FLOAT_OUT));
                    ir.CreateStore(ir.getInt64(0), byte_gep(rt_arg, RT_RET_INT_OUT));
                    ir.CreateRet(ir.getInt64(RXNF_OK));
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_RET_STR: {
                    auto *has_ret = ir.CreateIsNotNull(ret_cell_arg);
                    auto *st_bb = add_bb("ret.s.store");
                    auto *af_bb = add_bb("ret.s.after");
                    ir.CreateCondBr(has_ret, st_bb, af_bb);
                    ir.SetInsertPoint(st_bb);
                    auto *sty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr, i32, i32}, false);
                    ir.CreateCall(ext_cb("rxnano_forge_cb_load_rodata_str", sty),
                                  {rt_arg, ret_cell_arg, rodata_lit_ptr(ins.str_ptr, ins.str_len),
                                   ir.getInt32(ins.str_len), ir.getInt32(ins.aux)});
                    ir.CreateBr(af_bb);
                    ir.SetInsertPoint(af_bb);
                    emit_leave_frame();
                    ir.CreateStore(ir.getInt64(0), byte_gep(rt_arg, RT_RET_INT_OUT));
                    ir.CreateRet(ir.getInt64(RXNF_OK));
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_RET_REG: {
                    if (is_unboxed(ins.r0)) {
                        auto *rv = read_int(ins.r0);
                        auto *has_ret = ir.CreateIsNotNull(ret_cell_arg);
                        auto *st_bb = add_bb("ret.ru.store");
                        auto *af_bb = add_bb("ret.ru.after");
                        ir.CreateCondBr(has_ret, st_bb, af_bb);
                        ir.SetInsertPoint(st_bb);
                        auto *sty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, i64}, false);
                        ir.CreateCall(ext_cb("rxnano_forge_cb_store_scalar_return", sty), {rt_arg, ret_cell_arg, rv});
                        ir.CreateBr(af_bb);
                        ir.SetInsertPoint(af_bb);
                        emit_leave_frame();
                        ir.CreateStore(rv, byte_gep(rt_arg, RT_RET_INT_OUT));
                    } else if (is_unboxed_f64(ins.r0)) {
                        auto *fv = read_float(ins.r0);
                        auto *has_ret = ir.CreateIsNotNull(ret_cell_arg);
                        auto *st_bb = add_bb("ret.rf.store");
                        auto *af_bb = add_bb("ret.rf.after");
                        ir.CreateCondBr(has_ret, st_bb, af_bb);
                        ir.SetInsertPoint(st_bb);
                        auto *sty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, f64}, false);
                        ir.CreateCall(ext_cb("rxnano_forge_cb_store_float_return", sty), {rt_arg, ret_cell_arg, fv});
                        ir.CreateBr(af_bb);
                        ir.SetInsertPoint(af_bb);
                        emit_leave_frame();
                        ir.CreateStore(fv, byte_gep(rt_arg, RT_RET_FLOAT_OUT));
                        ir.CreateStore(ir.getInt64(0), byte_gep(rt_arg, RT_RET_INT_OUT));
                    } else {
                        auto *src = slot_ptr_of(ins.r0);
                        auto *ri = read_cell_int(src);
                        auto *rf = read_cell_float(src);
                        ir.CreateStore(rf, byte_gep(rt_arg, RT_RET_FLOAT_OUT));
                        auto *has_ret = ir.CreateIsNotNull(ret_cell_arg);
                        auto *st_bb = add_bb("ret.rb.store");
                        auto *af_bb = add_bb("ret.rb.after");
                        ir.CreateCondBr(has_ret, st_bb, af_bb);
                        ir.SetInsertPoint(st_bb);
                        llvm::Value *wfp = wf_var
                            ? static_cast<llvm::Value *>(ir.CreateLoad(ptr, wf_var))
                            : static_cast<llvm::Value *>(llvm::ConstantPointerNull::get(ptr));
                        auto *sty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr, ptr}, false);
                        ir.CreateCall(ext_cb("rxnano_forge_cb_store_boxed_return", sty),
                                      {rt_arg, ret_cell_arg, src, wfp});
                        ir.CreateBr(af_bb);
                        ir.SetInsertPoint(af_bb);
                        emit_leave_frame();
                        ir.CreateStore(ri, byte_gep(rt_arg, RT_RET_INT_OUT));
                    }
                    ir.CreateRet(ir.getInt64(RXNF_OK));
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_LOAD_INT:
                    write_int(ins.r0, ir.getInt64(ins.imm), true);
                    break;
                case AUTO_OP_ICOPY:
                    write_int(ins.r0, read_int(ins.r1), false);
                    break;
                case AUTO_OP_BTOI: {
                    uint32_t src_r = (ins.flags & 1u) ? ins.r1 : ins.r0;
                    write_int(ins.r0,
                              ir.CreateZExt(ir.CreateICmpNE(read_int(src_r), ir.getInt64(0)), i64),
                              (ins.flags & 1u) != 0u);
                    break;
                }
                case AUTO_OP_NOT: {
                    auto *v = read_int(ins.r1);
                    write_int(ins.r0, ir.CreateZExt(ir.CreateICmpEQ(v, ir.getInt64(0)), i64), true);
                    break;
                }
                case AUTO_OP_INC_IMM:
                    write_int(ins.r0, eval_int_alu(AUTO_ALU_ADD, read_int(ins.r0), ir.getInt64(ins.imm), ins.pc), false);
                    break;
                case AUTO_OP_ALU_RRR:
                case AUTO_OP_ALU_RRI:
                case AUTO_OP_ALU_RIR: {
                    auto *lhs = (ins.op == AUTO_OP_ALU_RIR) ? ir.getInt64(ins.imm) : read_int(ins.r1);
                    auto *rhs = (ins.op == AUTO_OP_ALU_RRI) ? ir.getInt64(ins.imm) : read_int(ins.r2);
                    write_int(ins.r0, eval_int_alu(ins.subop, lhs, rhs, ins.pc), true);
                    break;
                }
                case AUTO_OP_CMP_RRR:
                case AUTO_OP_CMP_RRI:
                case AUTO_OP_CMP_RIR: {
                    auto *lhs = (ins.op == AUTO_OP_CMP_RIR) ? ir.getInt64(ins.imm) : read_int(ins.r1);
                    auto *rhs = (ins.op == AUTO_OP_CMP_RRI) ? ir.getInt64(ins.imm) : read_int(ins.r2);
                    write_int(ins.r0, ir.CreateZExt(ir.CreateICmp(icmp_pred(ins.subop), lhs, rhs), i64), true);
                    break;
                }
                case AUTO_OP_ICHKRNG: {
                    auto *v = read_int(ins.r0);
                    llvm::Value *lo = (ins.flags == 1u)
                        ? ir.getInt64(static_cast<int64_t>(static_cast<int32_t>(ins.r1)))
                        : (ins.flags == 2u) ? read_int(ins.r1) : ir.getInt64(ins.imm);
                    llvm::Value *hi = (ins.flags == 1u) ? ir.getInt64(ins.imm) : read_int(ins.r2);
                    guard_true(ir.CreateAnd(ir.CreateICmpSGE(v, lo), ir.CreateICmpSLE(v, hi)),
                               ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    break;
                }
                case AUTO_OP_ASSERT_INIT: {
                    if (!is_any_unboxed(ins.r0)) {
                        auto *st = ir.CreateLoad(i32, slot_ptr_of(ins.r0));
                        guard_true(ir.CreateICmpEQ(ir.CreateAnd(st, ir.getInt32(RXNF_OBJ_UNINIT)), ir.getInt32(0)),
                                   ins.pc, RXSIGNAL_OBJECT_NOT_INITIALIZED);
                    }
                    break;
                }
                case AUTO_OP_IS_INIT: {
                    llvm::Value *res = ir.getInt64(1);
                    if (!is_any_unboxed(ins.r1)) {
                        auto *st = ir.CreateLoad(i32, slot_ptr_of(ins.r1));
                        res = ir.CreateZExt(
                            ir.CreateICmpEQ(ir.CreateAnd(st, ir.getInt32(RXNF_OBJ_UNINIT)), ir.getInt32(0)), i64);
                    }
                    write_int(ins.r0, res, true);
                    break;
                }
                case AUTO_OP_LINK:
                    if (ins.r0 < slot_ptrs.size() && slot_ptrs[ins.r0])
                        ir.CreateStore(slot_ptr_of(ins.r1), slot_ptrs[ins.r0]);
                    break;
                case AUTO_OP_ELIDED_LINKREF: {
                    auto *er = ir.CreateLoad(ptr, elided_ref_var);
                    guard_true(ir.CreateIsNotNull(er), ins.pc, RXSIGNAL_REFERENCE_INVALID);
                    if (ins.r0 < slot_ptrs.size() && slot_ptrs[ins.r0])
                        ir.CreateStore(er, slot_ptrs[ins.r0]);
                    ir.CreateStore(llvm::ConstantPointerNull::get(ptr), elided_ref_var);
                    break;
                }
                case AUTO_OP_LINKREF: {
                    auto *fty = llvm::FunctionType::get(ptr, {ptr}, false);
                    auto *tp = ir.CreateCall(ext_cb("rxnano_forge_cb_linkref_check", fty), {slot_ptr_of(ins.r1)});
                    guard_true(ir.CreateIsNotNull(tp), ins.pc, RXSIGNAL_REFERENCE_INVALID);
                    if (ins.r0 < slot_ptrs.size() && slot_ptrs[ins.r0])
                        ir.CreateStore(tp, slot_ptrs[ins.r0]);
                    break;
                }
                case AUTO_OP_REFVALID: {
                    auto *fty = llvm::FunctionType::get(i64, {ptr}, false);
                    auto *res = ir.CreateCall(ext_cb("rxnano_forge_cb_refvalid", fty), {slot_ptr_of(ins.r1)});
                    write_int(ins.r0, res, true);
                    break;
                }
                case AUTO_OP_REFSAME: {
                    auto *fty = llvm::FunctionType::get(i64, {ptr, ptr}, false);
                    auto *res = ir.CreateCall(ext_cb("rxnano_forge_cb_refsame", fty),
                                              {slot_ptr_of(ins.r1), slot_ptr_of(ins.r2)});
                    write_int(ins.r0, res, true);
                    break;
                }
                case AUTO_OP_UNLINK:
                    reset_slot_ptr(ins.r0);
                    break;
                case AUTO_OP_UNLINK2:
                    reset_slot_ptr(ins.r0);
                    reset_slot_ptr(ins.r1);
                    break;
                case AUTO_OP_LINKATTR1:
                case AUTO_OP_MINLINKATTR1:
                case AUTO_OP_MINLINKATTR1_IMM: {
                    auto *root = slot_ptr_of(ins.r1);
                    llvm::Value *idx = nullptr;
                    if (ins.op == AUTO_OP_LINKATTR1) {
                        idx = (ins.flags & 2u)
                            ? eval_int_alu(AUTO_ALU_ADD, read_int(ins.r2), ir.getInt64(ins.imm), ins.pc)
                            : ir.getInt64(ins.imm);
                    } else if (ins.op == AUTO_OP_MINLINKATTR1_IMM) {
                        idx = ir.getInt64(ins.imm);
                    } else {
                        idx = eval_int_alu(AUTO_ALU_ADD, read_int(ins.r2), ir.getInt64(ins.imm), ins.pc);
                    }
                    auto *fast_c = select_attr_cell(root, idx);
                    llvm::Value *final_c = fast_c;
                    if (ins.op != AUTO_OP_LINKATTR1) {
                        auto *ok_f = ir.CreateIsNotNull(fast_c);
                        auto *gr_bb = add_bb("minl.grow");
                        auto *dn_bb = add_bb("minl.done");
                        auto *cur_b = ir.GetInsertBlock();
                        ir.CreateCondBr(ok_f, dn_bb, gr_bb, hot_branch);
                        ir.SetInsertPoint(gr_bb);
                        auto *gty = llvm::FunctionType::get(ptr, {ptr, ptr, i64}, false);
                        auto *gc = ir.CreateCall(ext_cb("rxnano_forge_cb_minlink_grow", gty), {rt_arg, root, idx});
                        ir.CreateBr(dn_bb);
                        ir.SetInsertPoint(dn_bb);
                        auto *phi = ir.CreatePHI(ptr, 2);
                        phi->addIncoming(fast_c, cur_b);
                        phi->addIncoming(gc, gr_bb);
                        final_c = phi;
                    }
                    guard_true(ir.CreateIsNotNull(final_c), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    {
                        auto *optr_m = ir.CreateLoad(ptr, byte_gep(root, 8u));
                        auto *ncp = byte_gep(optr_m, 2u);
                        ir.CreateStore(ir.CreateOr(ir.CreateLoad(i16, ncp), ir.getInt16(0x8000)), ncp);
                    }
                    if (ins.r0 < slot_ptrs.size() && slot_ptrs[ins.r0])
                        ir.CreateStore(final_c, slot_ptrs[ins.r0]);
                    if (ins.flags & 1u) {
                        ir.CreateStore(final_c, elided_ref_var);
                    }
                    break;
                }
                case AUTO_OP_IGETATTR1: {
                    auto *idx = (ins.flags == 1u) ? read_int(ins.r1) : ir.getInt64(ins.imm);
                    auto *cell = select_attr_cell(slot_ptr_of(ins.r2), idx);
                    guard_true(ir.CreateIsNotNull(cell), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    write_int(ins.r0, read_cell_int(cell), false);
                    break;
                }
                case AUTO_OP_ISETATTR1: {
                    llvm::Value *idx = (ins.flags == 1u || ins.flags == 3u)
                        ? read_int(ins.r1)
                        : (ins.flags == 2u) ? ir.getInt64(static_cast<int64_t>(ins.r1))
                                             : ir.getInt64(ins.imm);
                    llvm::Value *val = (ins.flags == 2u || ins.flags == 3u)
                        ? ir.getInt64(ins.imm)
                        : read_int(ins.r2);
                    auto *cell = select_attr_cell(slot_ptr_of(ins.r0), idx);
                    guard_true(ir.CreateIsNotNull(cell), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    bump_epoch();
                    write_cell_int(cell, val, false);
                    break;
                }
                case AUTO_OP_IGETUNLINK: {
                    auto *val = read_cell_int(slot_ptr_of(ins.r1));
                    reset_slot_ptr(ins.r1);
                    write_int(ins.r0, val, false);
                    break;
                }
                case AUTO_OP_ISETUNLINK:
                case AUTO_OP_ISETUNLINK2: {
                    auto *val = read_int(ins.r1);
                    auto *cell = slot_ptr_of(ins.r0);
                    bump_epoch();
                    write_cell_int(cell, val, false);
                    reset_slot_ptr(ins.r0);
                    if (ins.op == AUTO_OP_ISETUNLINK2) {
                        reset_slot_ptr(ins.r2);
                    }
                    break;
                }
                case AUTO_OP_ILOADSETUNLINK2: {
                    auto *val = ir.getInt64(ins.imm);
                    write_int(ins.r0, val, true);
                    auto *cell = slot_ptr_of(ins.r1);
                    bump_epoch();
                    write_cell_int(cell, val, false);
                    reset_slot_ptr(ins.r1);
                    reset_slot_ptr(ins.r3);
                    break;
                }
                case AUTO_OP_FGETATTR1: {
                    auto *idx = (ins.flags == 1u) ? read_int(ins.r1) : ir.getInt64(ins.imm);
                    auto *cell = select_attr_cell(slot_ptr_of(ins.r2), idx);
                    guard_true(ir.CreateIsNotNull(cell), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    write_float(ins.r0, read_cell_float(cell), false);
                    break;
                }
                case AUTO_OP_FSETATTR1: {
                    llvm::Value *idx = (ins.flags == 1u || ins.flags == 3u)
                        ? read_int(ins.r1)
                        : (ins.flags == 2u) ? ir.getInt64(static_cast<int64_t>(ins.r1))
                                             : ir.getInt64(ins.imm);
                    llvm::Value *fv = nullptr;
                    if (ins.flags == 2u || ins.flags == 3u) {
                        double d = 0.0;
                        std::memcpy(&d, &ins.imm, sizeof(double));
                        fv = llvm::ConstantFP::get(f64, d);
                    } else {
                        fv = read_float(ins.r2);
                    }
                    auto *cell = select_attr_cell(slot_ptr_of(ins.r0), idx);
                    guard_true(ir.CreateIsNotNull(cell), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    bump_epoch();
                    write_cell_float(cell, fv, false);
                    break;
                }
                case AUTO_OP_GETATTRS: {
                    auto *root = slot_ptr_of(ins.r1);
                    auto *kind = ir.CreateLoad(i8, byte_gep(root, 4u));
                    auto *is_obj = ir.CreateICmpEQ(kind, ir.getInt8(RXNF_KIND_OBJ));
                    auto *obj_bb = add_bb("gattrs.obj");
                    auto *slow_bb = add_bb("gattrs.slow");
                    auto *done_bb = add_bb("gattrs.done");
                    ir.CreateCondBr(is_obj, obj_bb, slow_bb, hot_branch);

                    ir.SetInsertPoint(obj_bb);
                    auto *optr = ir.CreateLoad(ptr, byte_gep(root, 8u));
                    auto *nz = ir.CreateIsNotNull(optr);
                    auto *nz_bb = add_bb("gattrs.nz");
                    ir.CreateCondBr(nz, nz_bb, done_bb, hot_branch);
                    ir.SetInsertPoint(nz_bb);
                    auto *na = ir.CreateZExt(ir.CreateLoad(i32, byte_gep(optr, lay.num_attributes_offset)), i64);
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(slow_bb);
                    auto *fty = llvm::FunctionType::get(i64, {ptr}, false);
                    auto *sa = ir.CreateCall(ext_cb("rxnano_forge_cb_get_attrs_slow", fty), {root});
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(done_bb);
                    auto *phi = ir.CreatePHI(i64, 3);
                    phi->addIncoming(ir.getInt64(0), obj_bb);
                    phi->addIncoming(na, nz_bb);
                    phi->addIncoming(sa, slow_bb);
                    open = true;
                    write_int(ins.r0, ir.CreateAdd(phi, ir.getInt64(ins.imm)), true);
                    break;
                }
                case AUTO_OP_MINATTRS:
                case AUTO_OP_SETATTRS: {
                    llvm::Value *cnt = (ins.flags == 0u)
                        ? ir.getInt64(ins.imm)
                        : eval_int_alu(AUTO_ALU_ADD, read_int(ins.r1), ir.getInt64(ins.imm), ins.pc);
                    guard_true(ir.CreateICmpSGE(cnt, ir.getInt64(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    if (ins.op == AUTO_OP_MINATTRS) {
                        auto *gt = ir.CreateICmpSGT(cnt, ir.getInt64(0));
                        auto *gr_bb = add_bb("minattrs.grow");
                        auto *dn_bb = add_bb("minattrs.done");
                        ir.CreateCondBr(gt, gr_bb, dn_bb);
                        ir.SetInsertPoint(gr_bb);
                        auto *gty = llvm::FunctionType::get(ptr, {ptr, ptr, i64}, false);
                        auto *gc = ir.CreateCall(ext_cb("rxnano_forge_cb_minlink_grow", gty),
                                                 {rt_arg, slot_ptr_of(ins.r0), cnt});
                        guard_true(ir.CreateIsNotNull(gc), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                        ir.CreateBr(dn_bb);
                        ir.SetInsertPoint(dn_bb);
                        open = true;
                    } else {
                        auto *nil = llvm::ConstantPointerNull::get(ptr);
                        auto *hty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
                        uint32_t packed = ins.aux | (16u << 24u);
                        auto *rc = ir.CreateCall(ext_cb("rxnano_forge_cb_exec_helper", hty),
                                                 {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc),
                                                  ir.getInt32(packed), slot_ptr_of(ins.r0), nil, nil, nil, cnt});
                        guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, 0);
                    }
                    break;
                }
                case AUTO_OP_SETTP: {
                    if (!is_any_unboxed(ins.r0)) {
                        auto *fty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, i32, ptr, i32}, false);
                        ir.CreateCall(ext_cb("rxnano_forge_cb_settp", fty),
                                      {rt_arg, ir.getInt32(desc.proc_id), slot_ptr_of(ins.r0),
                                       ir.getInt32(static_cast<uint32_t>(ins.imm))});
                    }
                    break;
                }
                case AUTO_OP_GETANDTP: {
                    llvm::Value *res = ir.getInt64(0);
                    if (!is_any_unboxed(ins.r1)) {
                        auto *st = ir.CreateLoad(i32, slot_ptr_of(ins.r1));
                        res = ir.CreateZExt(
                            ir.CreateAnd(st, ir.getInt32(static_cast<uint32_t>(ins.imm) & RXNF_READABLE_MASK)), i64);
                    }
                    write_int(ins.r0, res, true);
                    break;
                }
                case AUTO_OP_NULL_INT:
                    write_int(ins.r0, ir.getInt64(0), false);
                    break;
                case AUTO_OP_NULL_FLOAT:
                    write_float(ins.r0, llvm::ConstantFP::get(f64, 0.0), false);
                    break;
                case AUTO_OP_NULL_BOXED:
                    if (is_unboxed(ins.r0)) write_int(ins.r0, ir.getInt64(0), false);
                    else if (is_unboxed_f64(ins.r0)) write_float(ins.r0, llvm::ConstantFP::get(f64, 0.0), false);
                    else {
                        auto *fty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr}, false);
                        ir.CreateCall(ext_cb("rxnano_forge_cb_null_reg", fty), {rt_arg, slot_ptr_of(ins.r0)});
                    }
                    break;
                case AUTO_OP_LOAD_STR: {
                    auto *fty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr, i32, i32}, false);
                    ir.CreateCall(ext_cb("rxnano_forge_cb_load_rodata_str", fty),
                                  {rt_arg, slot_ptr_of(ins.r0), rodata_lit_ptr(ins.str_ptr, ins.str_len),
                                   ir.getInt32(ins.str_len), ir.getInt32(ins.aux)});
                    break;
                }
                case AUTO_OP_SCOPY: {
                    auto *fty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr}, false);
                    ir.CreateCall(ext_cb("rxnano_forge_cb_scopy_reg", fty),
                                  {rt_arg, slot_ptr_of(ins.r0), slot_ptr_of(ins.r1)});
                    break;
                }
                case AUTO_OP_COPY: {
                    auto *fty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, i32, ptr, ptr}, false);
                    ir.CreateCall(ext_cb("rxnano_forge_cb_copy_reg", fty),
                                  {rt_arg, ir.getInt32(desc.proc_id), slot_ptr_of(ins.r0), slot_ptr_of(ins.r1)});
                    break;
                }
                case AUTO_OP_NUMSCI:
                case AUTO_OP_NUMENG: {
                    uint64_t lo = static_cast<uint64_t>(ins.r0);
                    uint32_t form = (ins.op == AUTO_OP_NUMENG) ? 2u : 1u;
                    uint32_t hi = (form & 0xffu) | ((ins.r1 & 0xffu) << 8u) | ((ins.r2 & 0xffu) << 16u);
                    ir.CreateStore(ir.getInt64(lo), cur_num_lo);
                    ir.CreateStore(ir.getInt32(hi), cur_num_hi);
                    break;
                }
                case AUTO_OP_SETNUM: {
                    auto *v = (ins.flags & 1u) ? ir.getInt64(ins.imm) : read_int(ins.r0);
                    if (ins.subop == 0u) {
                        guard_true(ir.CreateAnd(ir.CreateICmpSGE(v, ir.getInt64(1)),
                                                ir.CreateICmpSLE(v, ir.getInt64(2147483647))),
                                   ins.pc, RXSIGNAL_OUT_OF_RANGE);
                        auto *cur = ir.CreateLoad(i64, cur_num_lo);
                        ir.CreateStore(ir.CreateOr(ir.CreateAnd(cur, ir.getInt64(UINT64_C(0xffffffff00000000))),
                                                   ir.CreateAnd(v, ir.getInt64(UINT64_C(0xffffffff)))), cur_num_lo);
                    } else if (ins.subop == 1u) {
                        guard_true(ir.CreateAnd(ir.CreateICmpSGE(v, ir.getInt64(0)),
                                                ir.CreateICmpSLE(v, ir.getInt64(2147483647))),
                                   ins.pc, RXSIGNAL_OUT_OF_RANGE);
                        auto *cur = ir.CreateLoad(i64, cur_num_lo);
                        ir.CreateStore(ir.CreateOr(ir.CreateAnd(cur, ir.getInt64(UINT64_C(0xffffffff))),
                                                   ir.CreateShl(v, ir.getInt64(32))), cur_num_lo);
                    } else {
                        guard_true(ir.CreateOr(ir.CreateICmpEQ(v, ir.getInt64(1)),
                                               ir.CreateICmpEQ(v, ir.getInt64(2))),
                                   ins.pc, RXSIGNAL_OUT_OF_RANGE);
                        uint32_t sh = (ins.subop == 2u) ? 0u : (ins.subop == 3u) ? 8u : 16u;
                        uint32_t mask = ~(0xffu << sh);
                        auto *cur = ir.CreateLoad(i32, cur_num_hi);
                        auto *v32 = ir.CreateTrunc(v, i32);
                        ir.CreateStore(ir.CreateOr(ir.CreateAnd(cur, ir.getInt32(mask)),
                                                   ir.CreateShl(v32, ir.getInt32(sh))), cur_num_hi);
                    }
                    break;
                }
                case AUTO_OP_GETNUM: {
                    if (ins.subop == 0u) {
                        auto *v = ir.CreateSExt(ir.CreateTrunc(ir.CreateLoad(i64, cur_num_lo), i32), i64);
                        write_int(ins.r0, v, false);
                    } else if (ins.subop == 1u) {
                        auto *v = ir.CreateSExt(ir.CreateTrunc(ir.CreateLShr(ir.CreateLoad(i64, cur_num_lo), ir.getInt64(32)), i32), i64);
                        write_int(ins.r0, v, false);
                    } else {
                        uint32_t sh = (ins.subop == 2u) ? 0u : (ins.subop == 3u) ? 8u : 16u;
                        auto *v = ir.CreateZExt(ir.CreateAnd(ir.CreateLShr(ir.CreateLoad(i32, cur_num_hi), ir.getInt32(sh)), ir.getInt32(0xffu)), i64);
                        write_int(ins.r0, v, false);
                    }
                    break;
                }
                case AUTO_OP_LOAD_FLOAT: {
                    double d = 0.0;
                    std::memcpy(&d, &ins.imm, sizeof(double));
                    write_float(ins.r0, llvm::ConstantFP::get(f64, d), true);
                    break;
                }
                case AUTO_OP_FCOPY:
                    write_float(ins.r0, read_float(ins.r1), false);
                    break;
                case AUTO_OP_ITOF: {
                    auto *iv = read_int(ins.r1);
                    llvm::Value *fv = (ins.flags & 2u)
                        ? ir.CreateSelect(ir.CreateICmpNE(iv, ir.getInt64(0)),
                                          llvm::ConstantFP::get(f64, 1.0),
                                          llvm::ConstantFP::get(f64, 0.0))
                        : ir.CreateSIToFP(iv, f64);
                    write_float(ins.r0, fv, (ins.flags & 1u) != 0u);
                    break;
                }
                case AUTO_OP_FTOI: {
                    uint32_t src_r = (ins.flags & 2u) ? ins.r1 : ins.r0;
                    bool is_2op = (ins.flags & 2u) != 0u;
                    auto *fv = read_float(src_r);
                    if (ins.flags & 1u) {
                        write_int(ins.r0,
                                  ir.CreateZExt(ir.CreateFCmpUNE(fv, llvm::ConstantFP::get(f64, 0.0)), i64),
                                  is_2op);
                    } else {
                        auto *lo = llvm::ConstantFP::get(f64, -9223372036854775808.0);
                        auto *hi = llvm::ConstantFP::get(f64, 9223372036854775808.0);
                        guard_true(ir.CreateAnd(ir.CreateFCmpOGE(fv, lo), ir.CreateFCmpOLT(fv, hi)),
                                   ins.pc, RXSIGNAL_CONVERSION_ERROR);
                        llvm::Value *iv = ir.CreateFPToSI(fv, i64);
                        guard_true(ir.CreateFCmpOEQ(ir.CreateSIToFP(iv, f64), fv),
                                   ins.pc, RXSIGNAL_CONVERSION_ERROR);
                        write_int(ins.r0, iv, is_2op);
                    }
                    break;
                }
                case AUTO_OP_FALU_RRR:
                case AUTO_OP_FALU_RRF:
                case AUTO_OP_FALU_FRR: {
                    double imm_d = 0.0;
                    std::memcpy(&imm_d, &ins.imm, sizeof(double));
                    auto *lhs = (ins.op == AUTO_OP_FALU_FRR) ? llvm::ConstantFP::get(f64, imm_d) : read_float(ins.r1);
                    auto *rhs = (ins.op == AUTO_OP_FALU_RRF) ? llvm::ConstantFP::get(f64, imm_d) : read_float(ins.r2);
                    write_float(ins.r0, eval_float_alu(ins.subop, lhs, rhs), true);
                    break;
                }
                case AUTO_OP_FCMP_RRR:
                case AUTO_OP_FCMP_RRF:
                case AUTO_OP_FCMP_FRR: {
                    double imm_d = 0.0;
                    std::memcpy(&imm_d, &ins.imm, sizeof(double));
                    auto *lhs = (ins.op == AUTO_OP_FCMP_FRR) ? llvm::ConstantFP::get(f64, imm_d) : read_float(ins.r1);
                    auto *rhs = (ins.op == AUTO_OP_FCMP_RRF) ? llvm::ConstantFP::get(f64, imm_d) : read_float(ins.r2);
                    write_int(ins.r0, ir.CreateZExt(ir.CreateFCmp(fcmp_pred(ins.subop), lhs, rhs), i64), true);
                    break;
                }
                case AUTO_OP_FMATH: {
                    uint32_t ar = ins.flags & 0x7fu;
                    if (ins.flags & 0x80u) {
                        guard_true(ir.CreateICmpEQ(read_int(ins.r3), ir.getInt64(ar)), ins.pc, 0);
                    }
                    llvm::Value *x = (ar >= 1u) ? read_float(ins.r1) : llvm::ConstantFP::get(f64, 0.0);
                    llvm::Value *y = (ar >= 2u) ? read_float(ins.r2) : llvm::ConstantFP::get(f64, 0.0);
                    llvm::Value *res = nullptr;
                    if (ins.subop == AUTO_FMATH_FABS) {
                        res = ir.CreateUnaryIntrinsic(llvm::Intrinsic::fabs, x);
                    } else {
                        auto *mty = llvm::FunctionType::get(f64, {i32, f64, f64}, false);
                        res = ir.CreateCall(ext_cb("rxnano_forge_cb_fmath", mty),
                                            {ir.getInt32(ins.subop), x, y});
                    }
                    if (ins.r0 != UINT32_MAX) {
                        write_float(ins.r0, res, true);
                    }
                    break;
                }
                case AUTO_OP_DCOPY: {
                    auto *fty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr}, false);
                    ir.CreateCall(ext_cb("rxnano_forge_cb_dcopy_reg", fty),
                                  {rt_arg, slot_ptr_of(ins.r0), slot_ptr_of(ins.r1)});
                    break;
                }
                case AUTO_OP_DEC_UNARY: {
                    flush_num_ctx();
                    llvm::Value *lit = (ins.flags & 1u)
                        ? rodata_lit_ptr(ins.str_ptr, ins.str_len)
                        : llvm::ConstantPointerNull::get(ptr);
                    auto *fty = llvm::FunctionType::get(i32, {ptr, i32, ptr, ptr}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxnano_forge_cb_dec_unary", fty),
                                             {rt_arg, ir.getInt32(ins.aux), slot_ptr_of(ins.r0), lit});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc, 0);
                    break;
                }
                case AUTO_OP_DEC_RRR: {
                    flush_num_ctx();
                    bool out_unb = ((ins.flags & 4u) != 0u) && is_unboxed(ins.r0);
                    uint32_t packed = ins.aux | (static_cast<uint32_t>(out_unb ? 4u : 0u) << 24u);
                    auto *fty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_dec_rrr", fty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                         out_unb ? llvm::ConstantPointerNull::get(ptr) : slot_ptr_of(ins.r0),
                         slot_ptr_of(ins.r1), slot_ptr_of(ins.r2)});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc, 0);
                    if (out_unb) write_int(ins.r0, ir.CreateSExt(rc, i64), false);
                    break;
                }
                case AUTO_OP_DEC_LIT: {
                    flush_num_ctx();
                    bool out_unb = ((ins.flags & 4u) != 0u) && is_unboxed(ins.r0);
                    uint32_t packed = ins.aux | (static_cast<uint32_t>(out_unb ? 4u : 0u) << 24u);
                    auto *fty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_dec_lit", fty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                         out_unb ? llvm::ConstantPointerNull::get(ptr) : slot_ptr_of(ins.r0),
                         slot_ptr_of(ins.r1), rodata_lit_ptr(ins.str_ptr, ins.str_len)});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc, 0);
                    if (out_unb) write_int(ins.r0, ir.CreateSExt(rc, i64), false);
                    break;
                }
                case AUTO_OP_BR_DEC_RR: {
                    flush_num_ctx();
                    uint32_t packed = ins.aux | (4u << 24u);
                    auto *fty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_dec_rrr", fty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                         llvm::ConstantPointerNull::get(ptr), slot_ptr_of(ins.r0), slot_ptr_of(ins.r1)});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc, 0);
                    auto *taken = ir.CreateICmpNE(rc, ir.getInt32(0));
                    auto *tb = (ins.target0 <= i) ? add_bb("brd.back") : inst_blocks[ins.target0];
                    ir.CreateCondBr(taken, tb, inst_blocks[i + 1u]);
                    if (ins.target0 <= i) {
                        ir.SetInsertPoint(tb);
                        emit_poll(ins.pc);
                        ir.CreateBr(inst_blocks[ins.target0]);
                    }
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_SEQ_CONST: {
                    auto *fty = llvm::FunctionType::get(i32, {ptr, ptr, i32}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxnano_forge_cb_seq_const_slow", fty),
                                             {slot_ptr_of(ins.r1), rodata_lit_ptr(ins.str_ptr, ins.str_len),
                                              ir.getInt32(ins.str_len)});
                    auto *res = ir.CreateZExt(
                        (ins.subop == 0u) ? ir.CreateICmpNE(rc, ir.getInt32(0)) : ir.CreateICmpEQ(rc, ir.getInt32(0)),
                        i64);
                    write_int(ins.r0, res, true);
                    break;
                }
                case AUTO_OP_REQ_FAST_CONST: {
                    flush_num_ctx();
                    auto *fty = llvm::FunctionType::get(i32, {ptr, ptr, ptr, i32, i32}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_req_const_slow", fty),
                        {rt_arg, slot_ptr_of(ins.r1), rodata_lit_ptr(ins.str_ptr, ins.str_len),
                         ir.getInt32(ins.str_len), ir.getInt32((ins.flags & 1u) ? 1 : 0)});
                    auto *res = ir.CreateZExt(
                        (ins.subop == 0u) ? ir.CreateICmpNE(rc, ir.getInt32(0)) : ir.CreateICmpEQ(rc, ir.getInt32(0)),
                        i64);
                    write_int(ins.r0, res, true);
                    break;
                }
                case AUTO_OP_STRLEN: {
                    auto *cell = slot_ptr_of(ins.r1);
                    auto *st = ir.CreateLoad(i32, cell);
                    auto *is_asc = ir.CreateICmpNE(ir.CreateAnd(st, ir.getInt32(RXNF_PRIV_ASCII)), ir.getInt32(0));
                    auto *kind = ir.CreateLoad(i8, byte_gep(cell, 4u));
                    auto *is_cstr = ir.CreateAnd(is_asc, ir.CreateICmpEQ(kind, ir.getInt8(RXNF_KIND_CSTR)));
                    auto *cstr_bb = add_bb("slen.cstr");
                    auto *chk_s_bb = add_bb("slen.chks");
                    auto *str_bb = add_bb("slen.str");
                    auto *slow_bb = add_bb("slen.slow");
                    auto *done_bb = add_bb("slen.done");
                    ir.CreateCondBr(is_cstr, cstr_bb, chk_s_bb, hot_branch);

                    ir.SetInsertPoint(cstr_bb);
                    auto *clen = ir.CreateZExt(ir.CreateLoad(i32, byte_gep(cell, lay.string_length_offset)), i64);
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(chk_s_bb);
                    auto *is_str = ir.CreateAnd(is_asc, ir.CreateICmpEQ(kind, ir.getInt8(RXNF_KIND_STR)));
                    ir.CreateCondBr(is_str, str_bb, slow_bb, hot_branch);

                    ir.SetInsertPoint(str_bb);
                    auto *sptr = ir.CreateLoad(ptr, byte_gep(cell, 8u));
                    auto *slen = ir.CreateZExt(ir.CreateLoad(i32, sptr), i64);
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(slow_bb);
                    auto *out_tmp = ir.CreateAlloca(i64);
                    auto *fty = llvm::FunctionType::get(i32, {ptr, ptr, ptr}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxnano_forge_cb_strlen", fty), {rt_arg, cell, out_tmp});
                    auto *ok_bb = add_bb("slen.ok");
                    auto *err_bb = add_bb("slen.err");
                    ir.CreateCondBr(ir.CreateICmpSGE(rc, ir.getInt32(0)), ok_bb, err_bb, hot_branch);
                    leaf_deopts.push_back({err_bb, ins.pc, RXSIGNAL_UNICODE_ERROR});
                    ir.SetInsertPoint(ok_bb);
                    auto *ulen = ir.CreateLoad(i64, out_tmp);
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(done_bb);
                    auto *phi = ir.CreatePHI(i64, 3);
                    phi->addIncoming(clen, cstr_bb);
                    phi->addIncoming(slen, str_bb);
                    phi->addIncoming(ulen, ok_bb);
                    open = true;
                    write_int(ins.r0, phi, false);
                    break;
                }
                case AUTO_OP_BLEN_REG: {
                    auto *fty = llvm::FunctionType::get(i64, {ptr}, false);
                    write_int(ins.r0, ir.CreateCall(ext_cb("rxnano_forge_cb_blen", fty), {slot_ptr_of(ins.r1)}), true);
                    break;
                }
                case AUTO_OP_BGET:
                case AUTO_OP_BGET_CONST: {
                    auto *out_tmp = ir.CreateAlloca(i64);
                    llvm::Value *rc = nullptr;
                    if (ins.op == AUTO_OP_BGET) {
                        auto *fty = llvm::FunctionType::get(i32, {ptr, i64, i32, i32, ptr}, false);
                        rc = ir.CreateCall(ext_cb("rxnano_forge_cb_bget", fty),
                                           {slot_ptr_of(ins.r1), read_int(ins.r2), ir.getInt32(ins.subop),
                                            ir.getInt32((ins.flags & 1u) ? 1 : 0), out_tmp});
                    } else {
                        auto *fty = llvm::FunctionType::get(i32, {ptr, i32, i64, i32, i32, ptr}, false);
                        rc = ir.CreateCall(ext_cb("rxnano_forge_cb_bget_const", fty),
                                           {rodata_lit_ptr(ins.str_ptr, ins.str_len), ir.getInt32(ins.str_len),
                                            read_int(ins.r1), ir.getInt32(ins.subop),
                                            ir.getInt32((ins.flags & 1u) ? 1 : 0), out_tmp});
                    }
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    write_int(ins.r0, ir.CreateLoad(i64, out_tmp), true);
                    break;
                }
                case AUTO_OP_BSET: {
                    auto *fty = llvm::FunctionType::get(i32, {ptr, ptr, i64, i64, i32, i32}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxnano_forge_cb_bset", fty),
                                             {rt_arg, slot_ptr_of(ins.r0), read_int(ins.r1), read_int(ins.r2),
                                              ir.getInt32(ins.subop), ir.getInt32((ins.flags & 1u) ? 1 : 0)});
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    break;
                }
                case AUTO_OP_BGETF:
                case AUTO_OP_BGETF_CONST: {
                    auto *out_tmp = ir.CreateAlloca(f64);
                    llvm::Value *rc = nullptr;
                    if (ins.op == AUTO_OP_BGETF) {
                        auto *fty = llvm::FunctionType::get(i32, {ptr, i64, i32, ptr}, false);
                        rc = ir.CreateCall(ext_cb("rxnano_forge_cb_bgetf", fty),
                                           {slot_ptr_of(ins.r1), read_int(ins.r2), ir.getInt32(ins.subop), out_tmp});
                    } else {
                        auto *fty = llvm::FunctionType::get(i32, {ptr, i32, i64, i32, ptr}, false);
                        rc = ir.CreateCall(ext_cb("rxnano_forge_cb_bgetf_const", fty),
                                           {rodata_lit_ptr(ins.str_ptr, ins.str_len), ir.getInt32(ins.str_len),
                                            read_int(ins.r1), ir.getInt32(ins.subop), out_tmp});
                    }
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    write_float(ins.r0, ir.CreateLoad(f64, out_tmp), true);
                    break;
                }
                case AUTO_OP_BSETF: {
                    auto *fty = llvm::FunctionType::get(i32, {ptr, ptr, i64, f64, i32}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxnano_forge_cb_bsetf", fty),
                                             {rt_arg, slot_ptr_of(ins.r0), read_int(ins.r1), read_float(ins.r2),
                                              ir.getInt32(ins.subop)});
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    break;
                }
                case AUTO_OP_PGETI: {
                    auto *idx = read_int(ins.r2);
                    guard_true(ir.CreateICmpSGE(idx, ir.getInt64(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    auto *out_tmp = ir.CreateAlloca(i64);
                    auto *fty = llvm::FunctionType::get(i32, {ptr, i64, i32, i32, ptr}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_bget", fty),
                        {slot_ptr_of(ins.r1), ir.CreateShl(idx, ir.getInt64(3)),
                         ir.getInt32(8), ir.getInt32(1), out_tmp});
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    write_int(ins.r0, ir.CreateLoad(i64, out_tmp), true);
                    break;
                }
                case AUTO_OP_PSETI: {
                    auto *idx = read_int(ins.r1);
                    guard_true(ir.CreateICmpSGE(idx, ir.getInt64(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    auto *fty = llvm::FunctionType::get(i32, {ptr, ptr, i64, i64, i32, i32}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_bset", fty),
                        {rt_arg, slot_ptr_of(ins.r0), ir.CreateShl(idx, ir.getInt64(3)),
                         read_int(ins.r2), ir.getInt32(8), ir.getInt32(1)});
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    break;
                }
                case AUTO_OP_PGETF: {
                    auto *idx = read_int(ins.r2);
                    guard_true(ir.CreateICmpSGE(idx, ir.getInt64(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    auto *out_tmp = ir.CreateAlloca(f64);
                    auto *fty = llvm::FunctionType::get(i32, {ptr, i64, i32, ptr}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_bgetf", fty),
                        {slot_ptr_of(ins.r1), ir.CreateShl(idx, ir.getInt64(3)),
                         ir.getInt32(8), out_tmp});
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    write_float(ins.r0, ir.CreateLoad(f64, out_tmp), true);
                    break;
                }
                case AUTO_OP_PSETF: {
                    auto *idx = read_int(ins.r1);
                    guard_true(ir.CreateICmpSGE(idx, ir.getInt64(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    auto *fty = llvm::FunctionType::get(i32, {ptr, ptr, i64, f64, i32}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_bsetf", fty),
                        {rt_arg, slot_ptr_of(ins.r0), ir.CreateShl(idx, ir.getInt64(3)),
                         read_float(ins.r2), ir.getInt32(8)});
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                    break;
                }
                case AUTO_OP_CALL_NATIVE: {
                    bool fixed = (ins.subop == AUTO_CALL_FIXED);
                    llvm::Value *argc_v = nullptr;
                    llvm::Value *argv_p = llvm::ConstantPointerNull::get(ptr);
                    if (fixed) {
                        argc_v = ir.getInt32(ins.flags);
                        if (ins.flags > 0u) {
                            auto *fargv = ir.CreateAlloca(llvm::ArrayType::get(ptr, 4u));
                            uint32_t regs[4] = {ins.r1, ins.r2, ins.r3, ins.target0};
                            for (uint32_t k = 0; k < ins.flags && k < 4u; ++k) {
                                ir.CreateStore(slot_ptr_of(regs[k]),
                                               ir.CreateConstInBoundsGEP2_32(llvm::ArrayType::get(ptr, 4u), fargv, 0u, k));
                            }
                            argv_p = fargv;
                        }
                    } else {
                        uint32_t base = ins.r1 + 1u;
                        uint32_t rem = n_slots > base ? (n_slots - base) : 0u;
                        auto *cnt = read_int(ins.r1);
                        guard_true(ir.CreateICmpULE(cnt, ir.getInt64(rem)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                        argc_v = ir.CreateTrunc(cnt, i32);
                        if (rem > 0u) {
                            auto *warr = ir.CreateAlloca(llvm::ArrayType::get(ptr, rem));
                            for (uint32_t k = 0; k < rem; ++k) {
                                ir.CreateStore(slot_ptr_of(base + k),
                                               ir.CreateConstInBoundsGEP2_32(llvm::ArrayType::get(ptr, rem), warr, 0u, k));
                            }
                            argv_p = warr;
                        }
                    }
                    flush_num_ctx();
                    auto *fty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, i32, ptr, i32, ptr, i32}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_call_native", fty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(ins.target1),
                         ir.getInt32(ins.aux),
                         (ins.r0 == UINT32_MAX) ? llvm::ConstantPointerNull::get(ptr) : slot_ptr_of(ins.r0),
                         argc_v, argv_p,
                         ir.getInt32((fixed && ins.flags == 0u && ins.r0 != UINT32_MAX) ? 1u : 0u)});
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc, 0);
                    emit_poll(ins.target1);
                    break;
                }
                case AUTO_OP_CALL_DIRECT: {
                    const uint32_t callee_id = ins.aux;
                    const uint32_t return_pc = ins.target1;
                    const auto kind = static_cast<rxvm_auto_call_kind>(ins.subop);
                    uint32_t caller_arg_base = UINT32_MAX;
                    bool direct_ok = (callee_id < unit.total_proc_count &&
                                      unit.compiled_desc_idx && unit.compiled_desc_idx[callee_id] >= 0 &&
                                      local_fns[callee_id] != nullptr &&
                                      !batch.procs[unit.compiled_desc_idx[callee_id]].has_explicit_deopt);
                    bool res_unb = (ins.r0 == UINT32_MAX) || is_any_unboxed(ins.r0);
                    llvm::Value *cargs[4] = {
                        llvm::ConstantPointerNull::get(ptr),
                        llvm::ConstantPointerNull::get(ptr),
                        llvm::ConstantPointerNull::get(ptr),
                        llvm::ConstantPointerNull::get(ptr)
                    };
                    llvm::Value *call_argc = nullptr;

                    if (kind == AUTO_CALL_FIXED) {
                        uint32_t ar = ins.flags;
                        call_argc = ir.getInt64(ar);
                        if (ar > 0u) cargs[0] = slot_ptr_of(ins.r1);
                        if (ar > 1u) cargs[1] = slot_ptr_of(ins.r2);
                        if (ar > 2u) cargs[2] = slot_ptr_of(ins.r3);
                        if (ar > 3u) cargs[3] = slot_ptr_of(ins.target0);
                        if (ar == 0u && ins.r0 != UINT32_MAX) {
                            if (is_unboxed(ins.r0)) write_int(ins.r0, ir.getInt64(0), false);
                            else if (is_unboxed_f64(ins.r0)) write_float(ins.r0, llvm::ConstantFP::get(f64, 0.0), false);
                            else {
                                auto *nty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr}, false);
                                ir.CreateCall(ext_cb("rxnano_forge_cb_null_reg", nty), {rt_arg, slot_ptr_of(ins.r0)});
                            }
                        }
                    } else {
                        uint32_t cnt_r = ins.r1;
                        uint32_t win_base = cnt_r + 1u;
                        uint32_t max_win = n_slots > win_base ? (n_slots - win_base) : 0u;
                        if (max_win > RXNF_MAX_ARGS) max_win = RXNF_MAX_ARGS;
                        uint32_t load_win = max_win < ins.flags ? max_win : ins.flags;
                        caller_arg_base = win_base;
                        call_argc = read_int(cnt_r);
                        guard_true(ir.CreateICmpULE(call_argc, ir.getInt64(max_win)), ins.pc, RXSIGNAL_OUT_OF_RANGE);
                        if (kind == AUTO_CALL_TYPED_COUNTED) {
                            auto *sty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, i32, ptr, i32}, false);
                            ir.CreateCall(ext_cb("rxnano_forge_cb_settp", sty),
                                          {rt_arg, ir.getInt32(desc.proc_id), slot_ptr_of(ins.r2),
                                           ir.getInt32(static_cast<uint32_t>(ins.imm))});
                        }
                        for (uint32_t k = 0; k < load_win; ++k) {
                            llvm::Value *ap = (is_used(win_base + k) && !is_any_unboxed(win_base + k))
                                ? slot_ptr_of(win_base + k)
                                : llvm::ConstantPointerNull::get(ptr);
                            if (k < 4u) cargs[k] = ap;
                            else ir.CreateStore(ap, byte_gep(rt_arg, rt_ptr_off(6u + k)));
                        }
                    }

                    flush_num_ctx();
                    llvm::Value *ret_arg = res_unb ? llvm::ConstantPointerNull::get(ptr) : slot_ptr_of(ins.r0);
                    llvm::Value *st = nullptr;
                    if (direct_ok) {
                        st = ir.CreateCall(local_fns[callee_id],
                                           {rt_arg, ret_arg, call_argc, cargs[0], cargs[1], cargs[2], cargs[3]});
                    } else {
                        auto *cty = llvm::FunctionType::get(i64, {ptr, i32, i32, i32, ptr, i64, ptr, ptr, ptr, ptr}, false);
                        st = ir.CreateCall(ext_cb("rxnano_forge_cb_call_cold", cty),
                                           {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(return_pc),
                                            ir.getInt32(callee_id), ret_arg, call_argc,
                                            cargs[0], cargs[1], cargs[2], cargs[3]});
                    }
                    auto *ok_bb = add_bb("call.ok");
                    auto *cd_bb = add_bb("deopt.caller");
                    ir.CreateCondBr(ir.CreateICmpEQ(st, ir.getInt64(RXNF_OK)), ok_bb, cd_bb, hot_branch);
                    caller_deopts.push_back({cd_bb, return_pc, caller_arg_base, ins.r0});
                    ir.SetInsertPoint(ok_bb);
                    open = true;
                    if (ins.r0 != UINT32_MAX && is_unboxed(ins.r0)) {
                        write_int(ins.r0, ir.CreateLoad(i64, byte_gep(rt_arg, RT_RET_INT_OUT)), false);
                    } else if (ins.r0 != UINT32_MAX && is_unboxed_f64(ins.r0)) {
                        write_float(ins.r0, ir.CreateLoad(f64, byte_gep(rt_arg, RT_RET_FLOAT_OUT)), false);
                    }
                    break;
                }
                case AUTO_OP_VM_HELPER: {
                    bool out_unb_i = (ins.r0 != UINT32_MAX && (ins.flags & 4u) && is_unboxed(ins.r0));
                    bool out_unb_f = (ins.r0 != UINT32_MAX && (ins.flags & 4u) && is_unboxed_f64(ins.r0));
                    uint32_t packed = ins.aux | (static_cast<uint32_t>(ins.flags) << 24u);
                    if (ins.flags & 8u) flush_num_ctx();
                    if (out_unb_i) {
                        ir.CreateStore(read_int(ins.r0), byte_gep(rt_arg, RT_HELPER_INT_OUT));
                    } else if (out_unb_f) {
                        ir.CreateStore(ir.CreateBitCast(read_float(ins.r0), i64),
                                       byte_gep(rt_arg, RT_HELPER_INT_OUT));
                    }
                    llvm::Value *imm_v = (ins.flags & 1u)
                                         ? (is_unboxed_f64(ins.r1)
                                                ? ir.CreateBitCast(read_float(ins.r1), i64)
                                                : read_int(ins.r1))
                                       : (ins.flags & 2u) ? read_int(ins.r2)
                                       : (ins.flags & 32u) ? ir.CreateAdd(read_int(ins.r3), ir.getInt64(ins.imm))
                                                           : ir.getInt64(ins.imm);
                    auto *hty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_exec_helper", hty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                         slot_ptr_of(ins.r0), slot_ptr_of(ins.r1), slot_ptr_of(ins.r2),
                         (ins.flags & 32u) ? llvm::ConstantPointerNull::get(ptr) : slot_ptr_of(ins.r3),
                         imm_v});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc, 0);
                    if (out_unb_i) {
                        write_int(ins.r0, ir.CreateLoad(i64, byte_gep(rt_arg, RT_HELPER_INT_OUT)), false);
                    } else if (out_unb_f) {
                        write_float(ins.r0,
                                    ir.CreateBitCast(ir.CreateLoad(i64, byte_gep(rt_arg, RT_HELPER_INT_OUT)), f64),
                                    false);
                    }
                    break;
                }
            }

            if (open) {
                ir.CreateBr(inst_blocks[i + 1u]);
                ir.ClearInsertionPoint();
                open = false;
            }
        }

        /* Fallthrough exit block */
        ir.SetInsertPoint(inst_blocks[n_insts]);
        emit_leave_frame();
        ir.CreateStore(ir.getInt64(0), byte_gep(rt_arg, RT_RET_INT_OUT));
        ir.CreateRet(ir.getInt64(RXNF_OK));
        ir.ClearInsertionPoint();

        /* Cold deopt & panic unwind blocks */
        if (!leaf_deopts.empty() || !caller_deopts.empty()) {
            if (unit.deopt_free) {
                if (!leaf_deopts.empty()) {
                    auto *p_bb = add_bb("panic.leaf");
                    ir.SetInsertPoint(p_bb);
                    auto *pc_phi = ir.CreatePHI(i32, static_cast<unsigned>(leaf_deopts.size()));
                    auto *sg_phi = ir.CreatePHI(i32, static_cast<unsigned>(leaf_deopts.size()));
                    for (auto &e : leaf_deopts) {
                        llvm::IRBuilder<> bir(e.from);
                        bir.CreateBr(p_bb);
                        pc_phi->addIncoming(ir.getInt32(e.pc), e.from);
                        sg_phi->addIncoming(ir.getInt32(e.sig), e.from);
                    }
                    emit_leave_frame();
                    auto *pty = llvm::FunctionType::get(i64, {ptr, i32, i32, i32}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxnano_forge_cb_panic_signal", pty),
                                             {rt_arg, ir.getInt32(desc.proc_id), pc_phi, sg_phi});
                    ir.CreateRet(rc);
                }
                if (!caller_deopts.empty()) {
                    auto *c_bb = add_bb("panic.caller");
                    for (auto &e : caller_deopts) {
                        llvm::IRBuilder<> bir(e.from);
                        bir.CreateBr(c_bb);
                    }
                    ir.SetInsertPoint(c_bb);
                    emit_leave_frame();
                    ir.CreateRet(ir.getInt64(RXNF_DEOPT));
                }
            } else {
                auto *mat_bb = add_bb("deopt.mat");
                llvm::BasicBlock *leaf_hub = nullptr;
                llvm::BasicBlock *call_hub = nullptr;
                llvm::Value *leaf_f = nullptr;
                llvm::Value *call_f = nullptr;
                llvm::Value *call_rreg = nullptr;

                if (!leaf_deopts.empty()) {
                    leaf_hub = add_bb("deopt.leaf_hub");
                    ir.SetInsertPoint(leaf_hub);
                    auto *pc_phi = ir.CreatePHI(i32, static_cast<unsigned>(leaf_deopts.size()));
                    for (auto &e : leaf_deopts) {
                        llvm::IRBuilder<> bir(e.from);
                        bir.CreateBr(leaf_hub);
                        uint32_t packed_pc = (e.sig > 0)
                            ? ((static_cast<uint32_t>(e.sig) << 27u) | (e.pc & 0x07ffffffu))
                            : e.pc;
                        pc_phi->addIncoming(ir.getInt32(packed_pc), e.from);
                    }
                    llvm::Value *wfp = wf_var
                        ? static_cast<llvm::Value *>(ir.CreateLoad(ptr, wf_var))
                        : static_cast<llvm::Value *>(llvm::ConstantPointerNull::get(ptr));
                    auto *lty = llvm::FunctionType::get(ptr, {ptr, i32, i32, i32, ptr, i64, i32}, false);
                    leaf_f = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_deopt_leaf", lty),
                        {rt_arg, ir.getInt32(desc.proc_id), pc_phi, ir.CreateTrunc(argc_arg, i32),
                         wfp, ir.CreateLoad(i64, cur_num_lo), ir.CreateLoad(i32, cur_num_hi)});
                    ir.CreateBr(mat_bb);
                }
                if (!caller_deopts.empty()) {
                    call_hub = add_bb("deopt.call_hub");
                    ir.SetInsertPoint(call_hub);
                    auto *rpc_phi = ir.CreatePHI(i32, static_cast<unsigned>(caller_deopts.size()));
                    auto *ab_phi  = ir.CreatePHI(i32, static_cast<unsigned>(caller_deopts.size()));
                    auto *rr_phi  = ir.CreatePHI(i32, static_cast<unsigned>(caller_deopts.size()));
                    for (auto &e : caller_deopts) {
                        llvm::IRBuilder<> bir(e.from);
                        bir.CreateBr(call_hub);
                        rpc_phi->addIncoming(ir.getInt32(e.return_pc), e.from);
                        ab_phi->addIncoming(ir.getInt32(e.caller_arg_base), e.from);
                        rr_phi->addIncoming(ir.getInt32(e.ret_reg), e.from);
                    }
                    call_rreg = rr_phi;
                    llvm::Value *wfp = wf_var
                        ? static_cast<llvm::Value *>(ir.CreateLoad(ptr, wf_var))
                        : static_cast<llvm::Value *>(llvm::ConstantPointerNull::get(ptr));
                    auto *cty = llvm::FunctionType::get(ptr, {ptr, i32, i32, i32, i32, ptr, i64, i32}, false);
                    call_f = ir.CreateCall(
                        ext_cb("rxnano_forge_cb_deopt_caller", cty),
                        {rt_arg, ir.getInt32(desc.proc_id), rpc_phi, ab_phi,
                         ir.CreateTrunc(argc_arg, i32), wfp,
                         ir.CreateLoad(i64, cur_num_lo), ir.CreateLoad(i32, cur_num_hi)});
                    ir.CreateBr(mat_bb);
                }

                ir.SetInsertPoint(mat_bb);
                unsigned n_inc = (leaf_hub ? 1u : 0u) + (call_hub ? 1u : 0u);
                auto *mf_phi = ir.CreatePHI(ptr, n_inc);
                auto *ic_phi = ir.CreatePHI(ir.getInt1Ty(), n_inc);
                auto *rr_m   = ir.CreatePHI(i32, n_inc);
                if (leaf_hub) {
                    mf_phi->addIncoming(leaf_f, leaf_hub);
                    ic_phi->addIncoming(ir.getFalse(), leaf_hub);
                    rr_m->addIncoming(ir.getInt32(UINT32_MAX), leaf_hub);
                }
                if (call_hub) {
                    mf_phi->addIncoming(call_f, call_hub);
                    ic_phi->addIncoming(ir.getTrue(), call_hub);
                    rr_m->addIncoming(call_rreg, call_hub);
                }

                auto *do_mat = add_bb("deopt.store");
                auto *fin_mat = add_bb("deopt.fin");
                ir.CreateCondBr(ir.CreateIsNotNull(mf_phi), do_mat, fin_mat, hot_branch);

                ir.SetInsertPoint(do_mat);
                auto *mty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, i32, ptr, i64, f64, i32}, false);
                auto mat_cb = ext_cb("rxnano_forge_cb_mat_store_slot", mty);
                auto *nil = llvm::ConstantPointerNull::get(ptr);
                auto *z_f = llvm::ConstantFP::get(f64, 0.0);

                for (uint32_t r = 0; r < n_slots; ++r) {
                    bool is_arg = (r >= desc.arg_reg && (r - desc.arg_reg) < max_formal);
                    if (!is_used(r) || is_const_ptr(r)) {
                        if (is_arg) {
                            uint32_t k = r - desc.arg_reg;
                            auto *ak_ok = ir.CreateAnd(ir.CreateICmpULT(ir.getInt64(k), argc_arg),
                                                       ir.CreateIsNotNull(in_args[k]));
                            auto *ab = add_bb("mat.arg");
                            auto *an = add_bb("mat.next");
                            ir.CreateCondBr(ak_ok, ab, an);
                            ir.SetInsertPoint(ab);
                            ir.CreateCall(mat_cb, {rt_arg, mf_phi, ir.getInt32(r), in_args[k], ir.getInt64(0), z_f, ir.getInt32(3u)});
                            ir.CreateBr(an);
                            ir.SetInsertPoint(an);
                        }
                        continue;
                    }
                    if (is_unboxed(r)) {
                        ir.CreateCall(mat_cb, {rt_arg, mf_phi, ir.getInt32(r), nil, read_int(r), z_f, ir.getInt32(0u)});
                    } else if (is_unboxed_f64(r)) {
                        ir.CreateCall(mat_cb, {rt_arg, mf_phi, ir.getInt32(r), nil, ir.getInt64(0), read_float(r), ir.getInt32(1u)});
                    } else {
                        ir.CreateCall(mat_cb, {rt_arg, mf_phi, ir.getInt32(r), slot_ptr_of(r), ir.getInt64(0), z_f, ir.getInt32(is_arg ? 3u : 2u)});
                    }
                }

                auto *bind_bb = add_bb("mat.bind");
                ir.CreateCondBr(ic_phi, bind_bb, fin_mat);
                ir.SetInsertPoint(bind_bb);
                auto *bty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, i32}, false);
                ir.CreateCall(ext_cb("rxnano_forge_cb_deopt_bind_return", bty), {rt_arg, mf_phi, rr_m});
                ir.CreateBr(fin_mat);

                ir.SetInsertPoint(fin_mat);
                emit_leave_frame();
                ir.CreateRet(ir.getInt64(RXNF_DEOPT));
            }
        }
    }
};

int emit_nano_forge_object_impl(const rxnano_forge_unit *unit) {
    if (!unit || !unit->batch || !unit->batch->layout ||
        !unit->output_path || !*unit->output_path) {
        llvm::errs() << "ERROR: Nano-Forge LLVM invalid object emission request\n";
        return 0;
    }

    const rxvm_auto_batch &batch = *unit->batch;
    bool has_huge_proc = false;
    for (uint32_t i = 0; i < batch.proc_count; ++i) {
        const auto &d = batch.procs[i];
        const uint64_t comp = static_cast<uint64_t>(d.inst_count) *
                              static_cast<uint64_t>(d.owned_locals + 4u);
        if (d.inst_count > 1200u || comp > 180000u) {
            has_huge_proc = true;
            break;
        }
    }
    const AutoCgOptLevel cg_opt = auto_select_cg_opt(
        batch.opt_level <= 0 ? 0 : (has_huge_proc ? 1 : 2));

    std::unique_ptr<llvm::TargetMachine> tm;
    std::string tm_err;
    if (unit->llvm_target_kind == RXVM_FORGE_TARGET_WASM32) {
        tm = create_wasm32_target_machine(cg_opt, &tm_err);
    } else {
        if (!native_target_ready()) {
            llvm::errs() << "ERROR: Nano-Forge LLVM native target initialization failed\n";
            return 0;
        }
        auto host_jtmb = llvm::orc::JITTargetMachineBuilder::detectHost();
        if (!host_jtmb) {
            llvm::errs() << "ERROR: Nano-Forge host target detection failed: "
                         << llvm::toString(host_jtmb.takeError()) << '\n';
            return 0;
        }
        host_jtmb->setRelocationModel(llvm::Reloc::PIC_);
        tm = create_aot_target_machine(*host_jtmb, cg_opt, &tm_err);
    }
    if (!tm) {
        llvm::errs() << "ERROR: Nano-Forge target machine creation failed: " << tm_err << '\n';
        return 0;
    }

    const char *pkg_sym = (unit->package_symbol && *unit->package_symbol)
        ? unit->package_symbol : "rxforge_pkg_app";
    const std::string pfx = (unit->sym_prefix && *unit->sym_prefix)
        ? std::string(unit->sym_prefix) : std::string("rxnf_app");

    auto ctx = std::make_unique<llvm::LLVMContext>();
    auto mod = std::make_unique<llvm::Module>(std::string("rxnano.forge.") + pkg_sym, *ctx);
    const llvm::DataLayout dl = tm->createDataLayout();
    mod->setDataLayout(dl);
    auto_set_module_triple(*mod, tm->getTargetTriple());

    auto *i8  = llvm::Type::getInt8Ty(*ctx);
    auto *i16 = llvm::Type::getInt16Ty(*ctx);
    auto *i32 = llvm::Type::getInt32Ty(*ctx);
    auto *i64 = llvm::Type::getInt64Ty(*ctx);
    auto *ptr = llvm::PointerType::getUnqual(*ctx);
    const unsigned ptr_bits = (batch.layout->ptr_size ? batch.layout->ptr_size : 8u) * 8u;
    auto *word_ty = llvm::IntegerType::get(*ctx, ptr_bits);
    auto *fty = auto_fn_type(*ctx);

    const bool sanitize_address = forge_host_asan_enabled(unit->llvm_target_kind);
    const uint32_t tot_procs = unit->total_proc_count;
    std::vector<llvm::Function *> local_fns(tot_procs ? tot_procs : 1u, nullptr);

    for (uint32_t i = 0; i < batch.proc_count; ++i) {
        const auto &d = batch.procs[i];
        if (d.proc_id >= tot_procs) return 0;
        auto *mfn = llvm::Function::Create(
            fty, llvm::GlobalValue::InternalLinkage,
            pfx + "_p_" + std::to_string(d.proc_id), *mod);
        mfn->addFnAttr(llvm::Attribute::NoUnwind);
        if (batch.opt_level < 3) mfn->addFnAttr(llvm::Attribute::OptimizeForSize);
        if (sanitize_address) mfn->addFnAttr(llvm::Attribute::SanitizeAddress);
        const uint64_t comp = static_cast<uint64_t>(d.inst_count) *
                              static_cast<uint64_t>(d.owned_locals + 4u);
        if (d.inst_count > 1200u || comp > 180000u) {
            mfn->addFnAttr(llvm::Attribute::NoInline);
        } else if (d.small_inlineable && !d.has_explicit_deopt && batch.opt_level >= 1) {
            mfn->addFnAttr(llvm::Attribute::InlineHint);
        }
        local_fns[d.proc_id] = mfn;
    }

    llvm::StringMap<llvm::GlobalVariable *> rodata_map;
    for (uint32_t i = 0; i < batch.proc_count; ++i) {
        const auto &d = batch.procs[i];
        NanoLlvmProcLower lower(*mod, *unit, d, local_fns[d.proc_id], local_fns.data(), &rodata_map);
        lower.lower();
    }

    auto intern_cstr = [&](const char *s, size_t len) -> llvm::Constant * {
        if (!s) return llvm::ConstantPointerNull::get(ptr);
        llvm::StringRef key(s, len);
        auto it = rodata_map.find(key);
        if (it != rodata_map.end()) return it->second;
        std::vector<uint8_t> raw(len + 1u, 0u);
        if (len > 0u) std::memcpy(raw.data(), s, len);
        auto *arr = llvm::ConstantDataArray::get(*ctx, raw);
        auto *gv = new llvm::GlobalVariable(
            *mod, arr->getType(), true, llvm::GlobalValue::PrivateLinkage, arr, ".rxnf_str");
        gv->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
        gv->setAlignment(llvm::Align(1));
        rodata_map[key] = gv;
        return gv;
    };

    /* 1. rxnano_forge_mod_meta[] */
    auto *mod_meta_ty = llvm::StructType::get(*ctx, {ptr, i16, i16, i16, i16});
    std::vector<llvm::Constant *> mod_elems;
    if (unit->module_count == 0u) {
        mod_elems.push_back(llvm::ConstantStruct::get(
            mod_meta_ty, {intern_cstr("", 0u), llvm::ConstantInt::get(i16, 0),
                          llvm::ConstantInt::get(i16, 0xFFFFu), llvm::ConstantInt::get(i16, 0),
                          llvm::ConstantInt::get(i16, 0)}));
    } else {
        for (uint32_t i = 0; i < unit->module_count; ++i) {
            const auto &mm = unit->modules[i];
            const char *nm = mm.name ? mm.name : "";
            mod_elems.push_back(llvm::ConstantStruct::get(
                mod_meta_ty, {intern_cstr(nm, std::strlen(nm)),
                              llvm::ConstantInt::get(i16, mm.num_globals),
                              llvm::ConstantInt::get(i16, mm.init_proc_id),
                              llvm::ConstantInt::get(i16, mm.exp_global_begin),
                              llvm::ConstantInt::get(i16, mm.exp_global_count)}));
        }
    }
    auto *mods_arr_ty = llvm::ArrayType::get(mod_meta_ty, mod_elems.size());
    auto *mods_gv = new llvm::GlobalVariable(
        *mod, mods_arr_ty, true, llvm::GlobalValue::InternalLinkage,
        llvm::ConstantArray::get(mods_arr_ty, mod_elems), pfx + "_mods");
    mods_gv->setAlignment(llvm::Align(8));

    /* 2. rxnano_forge_exp_global[] */
    llvm::Constant *exp_globs_c = llvm::ConstantPointerNull::get(ptr);
    if (unit->exp_global_count > 0u) {
        auto *eg_ty = llvm::StructType::get(*ctx, {ptr, i16, i16});
        std::vector<llvm::Constant *> eg_elems;
        for (uint32_t i = 0; i < unit->exp_global_count; ++i) {
            const char *s = unit->exp_globals[i].sym ? unit->exp_globals[i].sym : "";
            eg_elems.push_back(llvm::ConstantStruct::get(
                eg_ty, {intern_cstr(s, std::strlen(s)),
                        llvm::ConstantInt::get(i16, unit->exp_globals[i].mod_idx),
                        llvm::ConstantInt::get(i16, unit->exp_globals[i].global_idx)}));
        }
        auto *eg_arr_ty = llvm::ArrayType::get(eg_ty, eg_elems.size());
        auto *eg_gv = new llvm::GlobalVariable(
            *mod, eg_arr_ty, true, llvm::GlobalValue::InternalLinkage,
            llvm::ConstantArray::get(eg_arr_ty, eg_elems), pfx + "_exp_globs");
        eg_gv->setAlignment(llvm::Align(8));
        exp_globs_c = eg_gv;
    }

    /* 3. rxnano_forge_proc_meta[] & rxnano_forge_fn[] */
    auto *proc_meta_ty = llvm::StructType::get(
        *ctx, {ptr, ptr, i16, i16, i16, i16, i16, i16, i32, i8, i8, i8, i8});
    std::vector<llvm::Constant *> pm_elems;
    std::vector<llvm::Constant *> fn_elems;
    if (tot_procs == 0u) {
        pm_elems.push_back(llvm::ConstantStruct::get(
            proc_meta_ty, {intern_cstr("", 0u), llvm::ConstantPointerNull::get(ptr),
                           llvm::ConstantInt::get(i16, 0), llvm::ConstantInt::get(i16, 0),
                           llvm::ConstantInt::get(i16, 0), llvm::ConstantInt::get(i16, 0),
                           llvm::ConstantInt::get(i16, 0), llvm::ConstantInt::get(i16, 0),
                           llvm::ConstantInt::get(i32, 0), llvm::ConstantInt::get(i8, 0),
                           llvm::ConstantInt::get(i8, 0), llvm::ConstantInt::get(i8, 0),
                           llvm::ConstantInt::get(i8, 0)}));
        fn_elems.push_back(llvm::ConstantPointerNull::get(ptr));
    } else {
        for (uint32_t i = 0; i < tot_procs; ++i) {
            const auto &pm = unit->all_procs[i];
            const char *nm = pm.name ? pm.name : "";
            llvm::Constant *es = pm.expose_sym
                ? intern_cstr(pm.expose_sym, std::strlen(pm.expose_sym))
                : llvm::ConstantPointerNull::get(ptr);
            pm_elems.push_back(llvm::ConstantStruct::get(
                proc_meta_ty, {intern_cstr(nm, std::strlen(nm)), es,
                               llvm::ConstantInt::get(i16, pm.mod_idx),
                               llvm::ConstantInt::get(i16, pm.mod_proc_idx),
                               llvm::ConstantInt::get(i16, pm.owned_locals),
                               llvm::ConstantInt::get(i16, pm.globals_count),
                               llvm::ConstantInt::get(i16, pm.arg_reg),
                               llvm::ConstantInt::get(i16, pm.nominal_slots),
                               llvm::ConstantInt::get(i32, pm.start_word_pc),
                               llvm::ConstantInt::get(i8, pm.needs_warm_frame),
                               llvm::ConstantInt::get(i8, pm.has_explicit_deopt),
                               llvm::ConstantInt::get(i8, pm.is_compiled),
                               llvm::ConstantInt::get(i8, 0)}));
            fn_elems.push_back(local_fns[i]
                               ? static_cast<llvm::Constant *>(local_fns[i])
                               : llvm::ConstantPointerNull::get(ptr));
        }
    }
    auto *pm_arr_ty = llvm::ArrayType::get(proc_meta_ty, pm_elems.size());
    auto *procs_gv = new llvm::GlobalVariable(
        *mod, pm_arr_ty, true, llvm::GlobalValue::InternalLinkage,
        llvm::ConstantArray::get(pm_arr_ty, pm_elems), pfx + "_procs");
    procs_gv->setAlignment(llvm::Align(8));

    auto *fn_arr_ty = llvm::ArrayType::get(ptr, fn_elems.size());
    auto *fns_gv = new llvm::GlobalVariable(
        *mod, fn_arr_ty, true, llvm::GlobalValue::InternalLinkage,
        llvm::ConstantArray::get(fn_arr_ty, fn_elems), pfx + "_fns");
    fns_gv->setAlignment(llvm::Align(8));

    /* 4. rxnano_forge_native_import[] */
    llvm::Constant *nats_c = llvm::ConstantPointerNull::get(ptr);
    if (unit->native_import_count > 0u) {
        auto *ni_ty = llvm::StructType::get(*ctx, {i16, i16, i32, ptr});
        std::vector<llvm::Constant *> ni_elems;
        for (uint32_t i = 0; i < unit->native_import_count; ++i) {
            const char *s = unit->native_imports[i].sym ? unit->native_imports[i].sym : "";
            ni_elems.push_back(llvm::ConstantStruct::get(
                ni_ty, {llvm::ConstantInt::get(i16, unit->native_imports[i].mod_idx),
                        llvm::ConstantInt::get(i16, 0),
                        llvm::ConstantInt::get(i32, unit->native_imports[i].local_proc),
                        intern_cstr(s, std::strlen(s))}));
        }
        auto *ni_arr_ty = llvm::ArrayType::get(ni_ty, ni_elems.size());
        auto *ni_gv = new llvm::GlobalVariable(
            *mod, ni_arr_ty, true, llvm::GlobalValue::InternalLinkage,
            llvm::ConstantArray::get(ni_arr_ty, ni_elems), pfx + "_natives");
        ni_gv->setAlignment(llvm::Align(8));
        nats_c = ni_gv;
    }

    /* 5. rxnano_forge_helper_site[] */
    llvm::Constant *hs_c = llvm::ConstantPointerNull::get(ptr);
    if (unit->helper_site_count > 0u) {
        auto *hs_ty = llvm::StructType::get(*ctx, {i16, i16, i32, i64, i64, ptr, ptr});
        std::vector<llvm::Constant *> hs_elems;
        for (uint32_t i = 0; i < unit->helper_site_count; ++i) {
            const auto &hs = unit->helper_sites[i];
            llvm::Constant *s1_c = llvm::ConstantPointerNull::get(ptr);
            if (hs.s1) {
                /* OP_ATTRSETS_REG_INT_STRING (429) & OP_ATTRSETS_REG_REG_STRING (430) store len in c2 */
                size_t sl = (hs.opcode == 429u || hs.opcode == 430u)
                    ? static_cast<size_t>(hs.c2) : static_cast<size_t>(hs.c1);
                s1_c = intern_cstr(hs.s1, sl);
            }
            hs_elems.push_back(llvm::ConstantStruct::get(
                hs_ty, {llvm::ConstantInt::get(i16, hs.mod_idx),
                        llvm::ConstantInt::get(i16, hs.opcode),
                        llvm::ConstantInt::get(i32, hs.pc),
                        llvm::ConstantInt::get(i64, static_cast<uint64_t>(hs.c1)),
                        llvm::ConstantInt::get(i64, static_cast<uint64_t>(hs.c2)),
                        s1_c,
                        llvm::ConstantPointerNull::get(ptr)}));
        }
        auto *hs_arr_ty = llvm::ArrayType::get(hs_ty, hs_elems.size());
        auto *hs_gv = new llvm::GlobalVariable(
            *mod, hs_arr_ty, true, llvm::GlobalValue::InternalLinkage,
            llvm::ConstantArray::get(hs_arr_ty, hs_elems), pfx + "_hsites");
        hs_gv->setAlignment(llvm::Align(8));
        hs_c = hs_gv;
    }

    /* 6. rxnano_forge_pc_map[], rxg8_data, and 8-byte-aligned .rxnbin XIP image */
    llvm::Constant *pcmap_c = llvm::ConstantPointerNull::get(ptr);
    uint32_t pcmap_n = (!unit->deopt_free) ? unit->pc_map_count : 0u;
    if (pcmap_n > 0u && unit->pc_maps) {
        auto *pcm_init = llvm::ConstantDataArray::get(
            *ctx, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(unit->pc_maps),
                                          static_cast<size_t>(pcmap_n) * sizeof(rxnano_forge_pc_map)));
        auto *pcm_gv = new llvm::GlobalVariable(
            *mod, pcm_init->getType(), true, llvm::GlobalValue::InternalLinkage,
            pcm_init, pfx + "_pcmaps");
        pcm_gv->setAlignment(llvm::Align(4));
        pcmap_c = pcm_gv;
    }

    llvm::Constant *rxg8_c = llvm::ConstantPointerNull::get(ptr);
    size_t rxg8_sz = 0u;
    if (unit->rxg8_data && unit->rxg8_size > 0u) {
        auto *g_init = llvm::ConstantDataArray::get(
            *ctx, llvm::ArrayRef<uint8_t>(unit->rxg8_data, unit->rxg8_size));
        auto *g_gv = new llvm::GlobalVariable(
            *mod, g_init->getType(), true, llvm::GlobalValue::InternalLinkage,
            g_init, pfx + "_rxg8");
        g_gv->setAlignment(llvm::Align(8));
        rxg8_c = g_gv;
        rxg8_sz = unit->rxg8_size;
    }

    llvm::Constant *rxnbin_c = llvm::ConstantPointerNull::get(ptr);
    size_t rxnbin_sz = 0u;
    if (!unit->deopt_free && unit->rxnbin_data && unit->rxnbin_size > 0u) {
        auto *x_init = llvm::ConstantDataArray::get(
            *ctx, llvm::ArrayRef<uint8_t>(unit->rxnbin_data, unit->rxnbin_size));
        auto *x_gv = new llvm::GlobalVariable(
            *mod, x_init->getType(), true, llvm::GlobalValue::InternalLinkage,
            x_init, pfx + "_rxnbin");
        x_gv->setAlignment(llvm::Align(8));
        rxnbin_c = x_gv;
        rxnbin_sz = unit->rxnbin_size;
    }

    /* 7. Optional interp_ops & replay_static_rxpa symbols (NULL when deopt-free / no static RXPA) */
    llvm::Constant *interp_c = llvm::ConstantPointerNull::get(ptr);
    if (!unit->deopt_free) {
        interp_c = new llvm::GlobalVariable(
            *mod, i8, true, llvm::GlobalValue::ExternalLinkage,
            nullptr, "rxnano_forge_interp_ops");
    }
    llvm::Constant *static_rxpa_c = llvm::ConstantPointerNull::get(ptr);
    if (unit->has_static_rxpa) {
        auto *rfty = llvm::FunctionType::get(i32, {ptr}, false);
        static_rxpa_c = llvm::cast<llvm::Constant>(
            mod->getOrInsertFunction("rxnano_rxpa_replay_static", rfty).getCallee());
    }

    /* 8. Exported const rxnano_forge_pkg descriptor */
    uint32_t pkg_flags = (unit->strip_mode ? RXNANO_FORGE_PKG_STRIPPED : 0u) |
                         (unit->deopt_free ? RXNANO_FORGE_PKG_DEOPT_FREE : 0u);
    auto *pkg_ty = llvm::StructType::get(
        *ctx,
        {i32, i32, i32, i32, i32, i32, i32, i32,
         ptr, ptr, ptr, ptr, ptr, ptr, ptr,
         ptr, word_ty, ptr, word_ty, ptr, ptr});
    if (unit->llvm_target_kind == RXVM_FORGE_TARGET_NATIVE) {
        if (dl.getTypeAllocSize(pkg_ty) != sizeof(rxnano_forge_pkg)) {
            llvm::errs() << "ERROR: Nano-Forge rxnano_forge_pkg ABI size mismatch\n";
            return 0;
        }
    }
    auto *pkg_init = llvm::ConstantStruct::get(
        pkg_ty,
        {llvm::ConstantInt::get(i32, pkg_flags),
         llvm::ConstantInt::get(i32, unit->module_count),
         llvm::ConstantInt::get(i32, unit->exp_global_count),
         llvm::ConstantInt::get(i32, tot_procs),
         llvm::ConstantInt::get(i32, unit->main_proc_id),
         llvm::ConstantInt::get(i32, unit->native_import_count),
         llvm::ConstantInt::get(i32, unit->helper_site_count),
         llvm::ConstantInt::get(i32, pcmap_n),
         mods_gv, exp_globs_c, procs_gv, fns_gv, nats_c, hs_c, pcmap_c,
         rxg8_c, llvm::ConstantInt::get(word_ty, rxg8_sz),
         rxnbin_c, llvm::ConstantInt::get(word_ty, rxnbin_sz),
         interp_c, static_rxpa_c});
    auto *pkg_gv = new llvm::GlobalVariable(
        *mod, pkg_ty, true, llvm::GlobalValue::ExternalLinkage,
        pkg_init, pkg_sym);
    pkg_gv->setVisibility(llvm::GlobalValue::DefaultVisibility);
    pkg_gv->setAlignment(llvm::Align(8));

    if (unit->emit_main_entry) {
        const char *main_sym = (unit->llvm_target_kind == RXVM_FORGE_TARGET_WASM32)
            ? "__main_argc_argv" : "main";
        auto *main_fty = llvm::FunctionType::get(i32, {i32, ptr}, false);
        auto *main_fn = llvm::Function::Create(
            main_fty, llvm::GlobalValue::ExternalLinkage, main_sym, *mod);
        main_fn->setVisibility(llvm::GlobalValue::DefaultVisibility);
        main_fn->addFnAttr(llvm::Attribute::NoUnwind);
        if (batch.opt_level < 3) main_fn->addFnAttr(llvm::Attribute::OptimizeForSize);
        if (sanitize_address) main_fn->addFnAttr(llvm::Attribute::SanitizeAddress);

        auto *entry_fty = llvm::FunctionType::get(i32, {i32, ptr, ptr}, false);
        auto entry_callee = mod->getOrInsertFunction("rxnano_forge_entry_main", entry_fty);

        llvm::IRBuilder<> main_ir(*ctx);
        auto *main_bb = llvm::BasicBlock::Create(*ctx, "entry", main_fn);
        main_ir.SetInsertPoint(main_bb);
        auto *rc_val = main_ir.CreateCall(
            entry_callee, {main_fn->getArg(0), main_fn->getArg(1), pkg_gv});
        main_ir.CreateRet(rc_val);
    }

    if (llvm::verifyModule(*mod, &llvm::errs())) {
        return 0;
    }

    int eff_opt = batch.opt_level;
    if (has_huge_proc && eff_opt > 1) eff_opt = 1;
    if (sanitize_address && std::strlen(RXVM_JIT_HOST_ASAN_IR_CC) > 0) {
        return compile_ir_with_host_asan_cc(*mod, unit->output_path, eff_opt) ? 1 : 0;
    }
    if (!optimize_auto_module(*mod, tm.get(), eff_opt, sanitize_address)) {
        return 0;
    }
    if (sanitize_address && !verify_module_asan_version_guard(*mod)) {
        return 0;
    }

    llvm::orc::SimpleCompiler compiler(*tm);
    std::unique_ptr<llvm::MemoryBuffer> obj_buf =
        unwrap_compiled_obj(compiler(*mod), "ERROR: Nano-Forge LLVM codegen failed: ");
    if (!obj_buf || obj_buf->getBufferSize() == 0) {
        llvm::errs() << "ERROR: Nano-Forge LLVM produced empty object buffer\n";
        return 0;
    }
    std::string write_err;
    if (!write_object_file_atomic(unit->output_path, obj_buf->getBuffer(), &write_err)) {
        llvm::errs() << "ERROR: Nano-Forge failed writing '" << unit->output_path
                     << "': " << write_err << '\n';
        return 0;
    }
    return 1;
}
