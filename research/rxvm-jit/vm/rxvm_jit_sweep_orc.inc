/* Lower the full Bounce method and inline its proven intabs bytecode graph
 * into each native call path. The VM owns frame transitions and swaps. */
bool valid_sweep_graph(const rxvm_jit_sweep_node *nodes, size_t count, size_t max_reg,
                       size_t max_attr, bool nested) {
    for (size_t i = 0; i < count; ++i) {
        const auto &node = nodes[i];
        if (i && node.pc <= nodes[i - 1].pc) return false;
        if (node.arm != SIZE_MAX && (node.arm >= RXVM_JIT_SWEEP_ARMS ||
                                     node.op != RXVM_JIT_SWEEP_LOAD || nested))
            return false;

        size_t operands = 0;
        size_t edges = 1;
        switch (node.op) {
            case RXVM_JIT_SWEEP_BRF:
            case RXVM_JIT_SWEEP_BGE:
            case RXVM_JIT_SWEEP_BNE:
                operands = 1;
                edges = 2;
                break;
            case RXVM_JIT_SWEEP_BNE_REG:
                operands = 2;
                edges = 2;
                break;
            case RXVM_JIT_SWEEP_LOAD:
            case RXVM_JIT_SWEEP_UNLINK:
                operands = 1;
                break;
            case RXVM_JIT_SWEEP_RET:
                operands = 1;
                edges = 0;
                break;
            case RXVM_JIT_SWEEP_LINKATTR:
            case RXVM_JIT_SWEEP_ISETATTR:
                if (nested || node.literal <= 0 ||
                    static_cast<uint64_t>(node.literal) > max_attr)
                    return false;
                operands = 2;
                break;
            case RXVM_JIT_SWEEP_UNLINK2:
            case RXVM_JIT_SWEEP_IGT:
            case RXVM_JIT_SWEEP_ILT:
            case RXVM_JIT_SWEEP_IEQ:
            case RXVM_JIT_SWEEP_ISUB:
            case RXVM_JIT_SWEEP_ICOPY:
            case RXVM_JIT_SWEEP_IGETUNLINK:
                operands = 2;
                break;
            case RXVM_JIT_SWEEP_SWAP:
                if (nested) return false;
                operands = 2;
                break;
            case RXVM_JIT_SWEEP_IADD:
            case RXVM_JIT_SWEEP_ISUB_REG:
                operands = 3;
                break;
            case RXVM_JIT_SWEEP_SWAPCALL:
                if (nested) return false;
                operands = 4;
                break;
            case RXVM_JIT_SWEEP_NUMSCI:
                if (!nested || i != 0) return false;
                break;
            case RXVM_JIT_SWEEP_SIGNAL:
                if (!nested) return false;
                break;
            case RXVM_JIT_SWEEP_BR:
                break;
            default:
                return false;
        }
        for (size_t e = 0; e < edges; ++e)
            if (node.edges[e] <= i || node.edges[e] >= count) return false;
        for (size_t e = edges; e < 2; ++e)
            if (node.edges[e] != SIZE_MAX) return false;
        for (size_t r = 0; r < operands; ++r)
            if (node.operands[r] > max_reg) return false;
    }
    return true;
}

bool valid_sweep(const rxvm_jit_region &region) {
    const auto &fused = *region.fused;
    const auto &sweep = *fused.sweep;
    if (fused.header_poll || fused.max_unpolled != 1 || !sweep.abs_procedure ||
        !sweep.method_count || sweep.method_count > RXVM_JIT_SWEEP_MAX_METHOD ||
        !sweep.abs_count || sweep.abs_count > RXVM_JIT_SWEEP_MAX_ABS ||
        sweep.method[0].pc != fused.callee_body_pc ||
        sweep.method[sweep.method_count - 1].pc != fused.callee_ret_pc ||
        sweep.method[sweep.method_count - 1].op != RXVM_JIT_SWEEP_RET ||
        sweep.abs[0].pc != sweep.abs_entry_pc || sweep.abs[0].op != RXVM_JIT_SWEEP_NUMSCI)
        return false;
    return valid_sweep_graph(sweep.method, sweep.method_count, region.method->max_reg,
                             region.method->max_attr, false) &&
           valid_sweep_graph(sweep.abs, sweep.abs_count, sweep.abs_argument_reg, 0, true);
}

struct SweepIR : RegionIR {
    const rxvm_jit_fused &fused;
    const rxvm_jit_method &method;
    const rxvm_jit_fused_sweep &sweep;
    llvm::IntegerType *const integer = ir.getInt64Ty();
    llvm::FunctionType *const step_type =
        llvm::FunctionType::get(ir.getInt32Ty(), {pointer, pointer, ir.getInt32Ty(), word}, false);
    llvm::Value *retired = nullptr;
    llvm::Value *pending = nullptr;
    llvm::Value *step = nullptr;
    llvm::Value *context = nullptr;

    struct Frame {
        llvm::Value *locals;
        llvm::Value *base;
        llvm::Value *attributes;
        unsigned depth;
    };

    SweepIR(llvm::Module &module, const rxvm_jit_region &region)
        : RegionIR(module, "rxvm.fused.sweep", llvm::Function::InternalLinkage),
          fused(*region.fused), method(*region.method), sweep(*fused.sweep) {}

    llvm::ConstantInt *index(size_t value) { return llvm::ConstantInt::get(word, value); }

    llvm::Value *field(llvm::Value *value, size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), value, offset);
    }

    llvm::Value *state_pointer(size_t offset) {
        return ir.CreateLoad(pointer, state_field(offset));
    }

    llvm::Value *slot(llvm::Value *table, size_t reg) {
        return ir.CreateGEP(pointer, table, index(reg));
    }

    llvm::Value *local(const Frame &frame, size_t reg) {
        return ir.CreateLoad(pointer, slot(frame.locals, reg));
    }

    llvm::Value *int_field(llvm::Value *cell) { return field(cell, method.int_offset); }

    llvm::Value *read_int(const Frame &frame, size_t reg) {
        return ir.CreateLoad(integer, int_field(local(frame, reg)));
    }

    void retire() {
        ir.CreateStore(ir.CreateAdd(ir.CreateLoad(ir.getInt32Ty(), retired), ir.getInt32(1)),
                       retired);
    }

    llvm::BasicBlock *stop(const char *name, rxvm_jit_exit outcome, size_t pc, unsigned depth) {
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *block = add_block(name);
        ir.SetInsertPoint(block);
        ir.CreateStore(index(pc), state_field(offsetof(rxvm_jit_state, exit_pc)));
        ir.CreateStore(ir.getInt32(depth), state_field(offsetof(rxvm_jit_state, fused_in_callee)));
        ir.CreateStore(ir.CreateLoad(ir.getInt32Ty(), retired),
                       state_field(offsetof(rxvm_jit_state, completed)));
        ir.CreateRet(ir.getInt32(outcome));
        return block;
    }

    void poll_at(size_t pc, unsigned depth) {
        auto *interrupted = stop("interrupt", RXVM_JIT_EXIT_INTERRUPT, pc, depth);
        if (fused.test_poll) {
            poll_before(pc, interrupted);
        } else {
            auto *type = ir.getIntNTy(sizeof(sig_atomic_t) * CHAR_BIT);
            auto *waiting = ir.CreateLoad(type, pending, "pending.event");
            waiting->setAlignment(llvm::Align(alignof(sig_atomic_t)));
            waiting->setAtomic(llvm::AtomicOrdering::Acquire);
            waiting->setVolatile(true);
            auto *execute = add_block("execute");
            ir.CreateCondBr(ir.CreateIsNotNull(waiting), interrupted, execute);
            ir.SetInsertPoint(execute);
        }
    }

    void require(llvm::Value *condition, size_t pc, unsigned depth) {
        auto *execute = add_block("guard.passed");
        auto *guard = stop("opcode.guard", RXVM_JIT_EXIT_GUARD, pc, depth);
        ir.CreateCondBr(condition, execute, guard);
        ir.SetInsertPoint(execute);
    }

    llvm::Value *attribute(const Frame &frame, const rxvm_jit_sweep_node &node) {
        auto *cell = ir.CreateLoad(pointer, slot(frame.attributes, node.literal - 1));
        require(ir.CreateIsNotNull(cell), node.pc, frame.depth);
        return cell;
    }

    void set_int(const Frame &frame, const rxvm_jit_sweep_node &node, llvm::Value *integer_value) {
        auto *destination = local(frame, node.operands[0]);
        auto *reference = ir.CreateLoad(pointer, field(destination, method.reference_payload_offset));
        auto *native = ir.CreateLoad(pointer, field(destination, method.native_ops_offset));
        require(ir.CreateAnd(ir.CreateIsNull(reference), ir.CreateIsNull(native)),
                node.pc, frame.depth);
        ir.CreateStore(integer_value, int_field(destination));
    }

    void unlink(const Frame &frame, size_t reg) {
        auto *base = ir.CreateLoad(pointer, slot(frame.base, reg));
        ir.CreateStore(base, slot(frame.locals, reg));
    }

    void helper(rxvm_jit_fused_step operation, size_t pc, unsigned depth) {
        auto *result = ir.CreateCall(step_type, step, {context, state, ir.getInt32(operation), index(pc)});
        require(ir.CreateIsNotNull(result), pc, depth);
    }

    void emit_abs(llvm::BasicBlock *continuation) {
        Frame frame{state_pointer(offsetof(rxvm_jit_state, fused_abs_locals)),
                    state_pointer(offsetof(rxvm_jit_state, fused_abs_base_locals)),
                    nullptr, 2};
        require(ir.CreateAnd(ir.CreateIsNotNull(frame.locals), ir.CreateIsNotNull(frame.base)),
                sweep.abs_entry_pc, frame.depth);
        llvm::BasicBlock *blocks[RXVM_JIT_SWEEP_MAX_ABS];
        for (size_t i = 0; i < sweep.abs_count; ++i) blocks[i] = add_block("intabs.op");
        ir.CreateBr(blocks[0]);
        for (size_t i = 0; i < sweep.abs_count; ++i) {
            ir.SetInsertPoint(blocks[i]);
            emit_node(frame, sweep.abs[i], blocks, continuation);
        }
    }

    void emit_node(const Frame &frame, const rxvm_jit_sweep_node &node,
                   llvm::BasicBlock *const *blocks, llvm::BasicBlock *continuation) {
        if (node.op == RXVM_JIT_SWEEP_RET && frame.depth == 1) {
            // The enclosing fused loop polls and retires the Bounce RET.
            ir.CreateBr(stop("method.ret", RXVM_JIT_EXIT_RESUME, node.pc, frame.depth));
            return;
        }
        poll_at(node.pc, frame.depth);
        const auto &r = node.operands;
        auto *literal = ir.getInt64(node.literal);
        llvm::Value *condition = nullptr;
        switch (node.op) {
            case RXVM_JIT_SWEEP_LOAD:
                set_int(frame, node, literal);
                if (fused.profile_fast_paths && node.arm != SIZE_MAX) {
                    auto *count = state_field(offsetof(rxvm_jit_state, fused_sweep_collisions) +
                                              node.arm * sizeof(uint64_t));
                    auto *previous = ir.CreateLoad(integer, count);
                    ir.CreateStore(ir.CreateAdd(previous, ir.getInt64(1)), count);
                }
                break;
            case RXVM_JIT_SWEEP_LINKATTR:
                ir.CreateStore(attribute(frame, node), slot(frame.locals, r[0]));
                break;
            case RXVM_JIT_SWEEP_IADD:
            case RXVM_JIT_SWEEP_ISUB_REG:
            case RXVM_JIT_SWEEP_ISUB: {
                const bool add = node.op == RXVM_JIT_SWEEP_IADD;
                const bool literal_left = node.op == RXVM_JIT_SWEEP_ISUB;
                auto *lhs = literal_left ? literal : read_int(frame, r[1]);
                auto *rhs = read_int(frame, literal_left ? r[1] : r[2]);
                auto *result = ir.CreateBinaryIntrinsic(
                    add ? llvm::Intrinsic::sadd_with_overflow : llvm::Intrinsic::ssub_with_overflow,
                    lhs, rhs);
                require(ir.CreateNot(ir.CreateExtractValue(result, 1)), node.pc, frame.depth);
                set_int(frame, node, ir.CreateExtractValue(result, 0));
                break;
            }
            case RXVM_JIT_SWEEP_UNLINK2:
                unlink(frame, r[0]);
                unlink(frame, r[1]);
                break;
            case RXVM_JIT_SWEEP_UNLINK:
                unlink(frame, r[0]);
                break;
            case RXVM_JIT_SWEEP_ISETATTR: {
                auto *dst = attribute(frame, node);
                ir.CreateStore(read_int(frame, r[1]), int_field(dst));
                break;
            }
            case RXVM_JIT_SWEEP_IGT:
            case RXVM_JIT_SWEEP_ILT:
            case RXVM_JIT_SWEEP_IEQ: {
                auto *input = read_int(frame, r[1]);
                const auto predicate = node.op == RXVM_JIT_SWEEP_IGT ? llvm::CmpInst::ICMP_SGT :
                    node.op == RXVM_JIT_SWEEP_ILT ? llvm::CmpInst::ICMP_SLT : llvm::CmpInst::ICMP_EQ;
                set_int(frame, node, ir.CreateZExt(ir.CreateICmp(predicate, input, literal), integer));
                break;
            }
            case RXVM_JIT_SWEEP_BRF:
                condition = ir.CreateIsNull(read_int(frame, r[0]));
                break;
            case RXVM_JIT_SWEEP_BGE:
                condition = ir.CreateICmpSGE(read_int(frame, r[0]), literal);
                break;
            case RXVM_JIT_SWEEP_BNE:
                condition = ir.CreateICmpNE(read_int(frame, r[0]), literal);
                break;
            case RXVM_JIT_SWEEP_BNE_REG:
                condition = ir.CreateICmpNE(read_int(frame, r[0]), read_int(frame, r[1]));
                break;
            case RXVM_JIT_SWEEP_BR:
                break;
            case RXVM_JIT_SWEEP_ICOPY: {
                auto *source = read_int(frame, r[1]);
                ir.CreateStore(source, int_field(local(frame, r[0])));
                break;
            }
            case RXVM_JIT_SWEEP_IGETUNLINK: {
                auto *source = read_int(frame, r[1]);
                unlink(frame, r[1]);
                ir.CreateStore(source, int_field(local(frame, r[0])));
                break;
            }
            case RXVM_JIT_SWEEP_SWAPCALL:
                helper(RXVM_JIT_FUSED_SWEEP_CALL, node.pc, frame.depth);
                retire();
                emit_abs(blocks[node.edges[0]]);
                return;
            case RXVM_JIT_SWEEP_SWAP:
                helper(RXVM_JIT_FUSED_SWEEP_SWAP, node.pc, frame.depth);
                break;
            case RXVM_JIT_SWEEP_NUMSCI:
                helper(RXVM_JIT_FUSED_NUMSCI, node.pc, frame.depth);
                break;
            case RXVM_JIT_SWEEP_SIGNAL:
                // Keep the exact signal name, payload and handler dispatch in RXVM.
                ir.CreateBr(stop("intabs.signal", RXVM_JIT_EXIT_GUARD, node.pc, frame.depth));
                return;
            case RXVM_JIT_SWEEP_RET:
                helper(RXVM_JIT_FUSED_SWEEP_RET, node.pc, frame.depth);
                retire();
                ir.CreateBr(continuation);
                return;
        }
        retire();
        if (condition) ir.CreateCondBr(condition, blocks[node.edges[0]], blocks[node.edges[1]]);
        else ir.CreateBr(blocks[node.edges[0]]);
    }

    llvm::Function *lower() {
        ir.SetInsertPoint(add_block("entry"));
        retired = ir.CreateAlloca(ir.getInt32Ty(), nullptr, "sweep.retired");
        ir.CreateStore(ir.getInt32(0), retired);
        pending = state_pointer(offsetof(rxvm_jit_state, pending));
        step = state_pointer(offsetof(rxvm_jit_state, fused_step));
        context = state_pointer(offsetof(rxvm_jit_state, fused_opaque));

        Frame frame{state_pointer(offsetof(rxvm_jit_state, fused_locals)),
                    state_pointer(offsetof(rxvm_jit_state, fused_base_locals)),
                    state_pointer(offsetof(rxvm_jit_state, fused_attributes)), 1};
        auto *tables = ir.CreateAnd(ir.CreateIsNotNull(frame.locals), ir.CreateIsNotNull(frame.base));
        require(ir.CreateAnd(tables, ir.CreateIsNotNull(frame.attributes)),
                fused.callee_body_pc, frame.depth);
        llvm::BasicBlock *blocks[RXVM_JIT_SWEEP_MAX_METHOD];
        for (size_t i = 0; i < sweep.method_count; ++i) blocks[i] = add_block("bounce.op");
        ir.CreateBr(blocks[0]);
        for (size_t i = 0; i < sweep.method_count; ++i) {
            ir.SetInsertPoint(blocks[i]);
            emit_node(frame, sweep.method[i], blocks, nullptr);
        }
        return entry;
    }
};
