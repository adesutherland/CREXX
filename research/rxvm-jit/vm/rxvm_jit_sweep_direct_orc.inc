/* Generated common cases for bytecode reference binding and scalar return. The VM
 * helpers handle allocation, final releases, and other value shapes. */
struct DirectValueIR {
    RegionIR &code;
    llvm::IRBuilder<> &ir;
    llvm::PointerType *const pointer;
    llvm::BasicBlock *const fallback;

    DirectValueIR(RegionIR &code, llvm::BasicBlock *fallback)
        : code(code), ir(code.ir), pointer(code.pointer), fallback(fallback) {}

    llvm::Value *field(llvm::Value *owner, size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), owner, offset);
    }

    llvm::Value *load(llvm::Type *type, llvm::Value *owner, size_t offset) {
        return ir.CreateLoad(type, field(owner, offset));
    }

    void store(llvm::Value *data, llvm::Value *owner, size_t offset) {
        ir.CreateStore(data, field(owner, offset));
    }

    void require(llvm::Value *condition) {
        auto *checked = code.add_block("direct.checked");
        ir.CreateCondBr(condition, checked, fallback);
        ir.SetInsertPoint(checked);
    }

    void require_bufferless(llvm::Value *cell) {
        llvm::Value *condition = ir.getTrue();
        for (size_t offset : {offsetof(value, decimal_value), offsetof(value, string_value),
                              offsetof(value, binary_value), offsetof(value, native_payload_ops),
                              offsetof(value, attributes), offsetof(value, unlinked_attributes),
                              offsetof(value, attribute_buffers)}) {
            condition = ir.CreateAnd(condition, ir.CreateIsNull(load(pointer, cell, offset)));
        }
        require(condition);
    }

    void clear_buffer_metadata(llvm::Value *cell) {
        auto *zero_size = llvm::ConstantInt::get(code.word, 0);
        for (size_t offset : {offsetof(value, string_buffer_length), offsetof(value, binary_length),
                              offsetof(value, binary_buffer_length), offsetof(value, max_num_attributes),
                              offsetof(value, num_attributes), offsetof(value, num_attribute_buffers)})
            store(zero_size, cell, offset);
        store(ir.getInt32(0), cell, offsetof(value, string_length));
#ifndef NUTF8
        store(ir.getInt32(0), cell, offsetof(value, string_cache_byte_pos));
        store(ir.getInt32(0), cell, offsetof(value, string_cache_char_pos));
#endif
    }

    void clear_scalar(llvm::Value *cell) {
        clear_buffer_metadata(cell);
        uint32_t empty_flags = 0;
#ifndef NUTF8
        empty_flags = RXFLAG_LANG_NORMAL_FORM_MASK;
        store(ir.getInt32(0), cell, offsetof(value, string_chars));
#endif
        store(ir.getInt32(empty_flags), cell, offsetof(value, status));
        store(ir.getInt64(0), cell, offsetof(value, int_value));
        store(llvm::ConstantFP::get(ir.getDoubleTy(), 0.0), cell, offsetof(value, float_value));
        store(llvm::ConstantPointerNull::get(pointer), cell, offsetof(value, object_type));
        store(ir.getInt32(0), cell, offsetof(value, native_payload_flags));
    }

    void bind_reference(llvm::Value *root, llvm::Value *root_base, llvm::Value *index,
                        llvm::Value *target, llvm::Value *destination,
                        llvm::Value *destination_base, size_t source_reg,
                        llvm::Value *lifetimes) {
        // MINLINKATTR1 just proved the index and current selection. Check the
        // physical slot and caller ownership before using the attribute path.
        require(ir.CreateICmpEQ(root, root_base));
        auto *physical = load(pointer, root, offsetof(value, unlinked_attributes));
        require(ir.CreateIsNotNull(physical));
        auto *owned = ir.CreateLoad(pointer, ir.CreateGEP(pointer, physical, index));
        require(ir.CreateICmpEQ(owned, target));
        require(ir.CreateAnd(ir.CreateIsNotNull(destination),
                ir.CreateAnd(ir.CreateICmpEQ(destination, destination_base),
                             ir.CreateICmpNE(destination, target))));
        require_bufferless(destination);

        auto *cell = load(pointer, target, offsetof(value, reference_identity));
        require(ir.CreateIsNotNull(cell));
        auto *state = load(ir.getInt32Ty(), cell, offsetof(rxvm_reference_cell, state));
        auto *cell_target = load(pointer, cell, offsetof(rxvm_reference_cell, target));
        require(ir.CreateAnd(ir.CreateICmpEQ(state, ir.getInt32(RXVM_REF_VALID)),
                             ir.CreateICmpEQ(cell_target, target)));

        auto *previous = load(pointer, destination, offsetof(value, reference_payload));
        auto *replace = code.add_block("mkref.replace.payload");
        auto *release = code.add_block("mkref.release.payload");
        auto *retain = code.add_block("mkref.retain.payload");
        auto *bind = code.add_block("mkref.bind");
        ir.CreateCondBr(ir.CreateICmpEQ(previous, cell), bind, replace);
        ir.SetInsertPoint(replace);
        const size_t retain_offset = offsetof(rxvm_reference_cell, retain_count);
        auto *next_count = load(ir.getInt32Ty(), cell, retain_offset);
        require(ir.CreateICmpNE(next_count, ir.getInt32(UINT_MAX)));
        ir.CreateCondBr(ir.CreateIsNull(previous), retain, release);
        ir.SetInsertPoint(release);
        auto *previous_count = load(ir.getInt32Ty(), previous, retain_offset);
        // The final release must update the owning reference context.
        require(ir.CreateICmpUGT(previous_count, ir.getInt32(1)));
        store(ir.CreateSub(previous_count, ir.getInt32(1)), previous, retain_offset);
        ir.CreateBr(retain);
        ir.SetInsertPoint(retain);
        store(ir.CreateAdd(next_count, ir.getInt32(1)), cell, retain_offset);
        ir.CreateBr(bind);
        ir.SetInsertPoint(bind);

        // Match rxvm_reference_cell_retarget for a frame-owned attribute. Its
        // target and validity already match. The destination keeps its own
        // storage identity, including any live references to that storage.
        auto *null = llvm::ConstantPointerNull::get(pointer);
        store(ir.getInt32(RXVM_REF_ATTRIBUTE), cell, offsetof(rxvm_reference_cell, owner_kind));
        store(null, cell, offsetof(rxvm_reference_cell, owner));
        store(ir.getInt64(source_reg), cell, offsetof(rxvm_reference_cell, owner_generation));
        store(null, cell, offsetof(rxvm_reference_cell, debug_name));
        clear_scalar(destination);
        store(cell, destination, offsetof(value, reference_payload));
        auto *flags = ir.CreateLoad(ir.getInt8Ty(), lifetimes);
        ir.CreateStore(ir.CreateOr(flags, ir.getInt8(RXVM_JIT_REFERENCE_DIRTY)), lifetimes);
    }

    void require_scalar_return(llvm::Value *source, llvm::Value *source_base,
                               llvm::Value *destination) {
        require(ir.CreateAnd(ir.CreateIsNotNull(source), ir.CreateIsNotNull(destination)));
        require(ir.CreateAnd(ir.CreateICmpEQ(source, source_base),
                             ir.CreateICmpNE(source, destination)));
        require_bufferless(source);
        require_bufferless(destination);
        for (auto *cell : {source, destination}) {
            auto *identity = load(pointer, cell, offsetof(value, reference_identity));
            auto *payload = load(pointer, cell, offsetof(value, reference_payload));
            require(ir.CreateAnd(ir.CreateIsNull(identity), ir.CreateIsNull(payload)));
        }
        require(ir.CreateIsNull(load(ir.getInt32Ty(), source, offsetof(value, string_length))));
        require(ir.CreateIsNull(load(code.word, source, offsetof(value, binary_length))));
        for (size_t offset : {offsetof(value, num_attributes), offsetof(value, max_num_attributes),
                              offsetof(value, num_attribute_buffers)})
            require(ir.CreateIsNull(load(code.word, source, offset)));
    }

    void assign_scalar_return(llvm::Value *source, llvm::Value *destination, llvm::Value *result) {
        // COPY leaves the source and the destination's owned capacity intact.
        store(result, destination, offsetof(value, int_value));
        store(load(ir.getInt32Ty(), source, offsetof(value, status)), destination,
              offsetof(value, status));
        store(load(ir.getDoubleTy(), source, offsetof(value, float_value)), destination,
              offsetof(value, float_value));
        store(load(pointer, source, offsetof(value, object_type)), destination,
              offsetof(value, object_type));
        store(ir.getInt32(0), destination, offsetof(value, native_payload_flags));
        store(ir.getInt32(0), destination, offsetof(value, string_length));
        store(llvm::ConstantInt::get(code.word, 0), destination, offsetof(value, binary_length));
        store(llvm::ConstantInt::get(code.word, 0), destination, offsetof(value, num_attributes));
#ifndef NUTF8
        store(ir.getInt32(0), destination, offsetof(value, string_chars));
        store(ir.getInt32(0), destination, offsetof(value, string_cache_byte_pos));
        store(ir.getInt32(0), destination, offsetof(value, string_cache_char_pos));
#endif
    }

    llvm::Value *copy_scalar_return(llvm::Value *source, llvm::Value *source_base,
                                   llvm::Value *destination) {
        require_scalar_return(source, source_base, destination);
        auto *result = load(ir.getInt64Ty(), source, offsetof(value, int_value));
        assign_scalar_return(source, destination, result);
        return result;
    }
};

struct SweepDirectIR : DirectValueIR {
    const bool profile;

    SweepDirectIR(RegionIR &code, bool profile, llvm::BasicBlock *fallback)
        : DirectValueIR(code, fallback), profile(profile) {}

    void count(size_t offset) {
        if (profile) add_to_counter(offset, ir.getInt64(1));
    }

    void add_to_counter(size_t offset, llvm::Value *count) {
        auto *previous = load(ir.getInt64Ty(), code.state, offset);
        store(ir.CreateAdd(previous, count), code.state, offset);
    }

    void record_ball(llvm::Value *result) {
        if (!profile) return;
        llvm::Value *arms = ir.getInt64(0);
        for (size_t arm = 0; arm < RXVM_JIT_SWEEP_ARMS; ++arm) {
            const size_t offset = offsetof(rxvm_jit_state, fused_sweep_collisions) +
                                  arm * sizeof(uint64_t);
            arms = ir.CreateAdd(arms, load(ir.getInt64Ty(), code.state, offset));
        }
        const size_t finished_offset = offsetof(rxvm_jit_state, fused_sweep_finished_collision_arms);
        auto *finished = load(ir.getInt64Ty(), code.state, finished_offset);
        auto *corner = ir.CreateICmpUGT(ir.CreateSub(arms, finished), ir.getInt64(1));
        add_to_counter(offsetof(rxvm_jit_state, fused_sweep_collided_balls),
                       ir.CreateZExt(ir.CreateIsNotNull(result), ir.getInt64Ty()));
        add_to_counter(offsetof(rxvm_jit_state, fused_sweep_corner_balls),
                       ir.CreateZExt(corner, ir.getInt64Ty()));
        store(arms, code.state, finished_offset);
    }
};
