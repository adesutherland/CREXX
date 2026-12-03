/* LLVM lowering of the private, canonical general-region graph. */
bool valid_general_node(const rxvm_jit_general &general, const rxvm_jit_general_node &node) {
    if (node.operand_count > 3 || node.edge_count > 2 ||
        static_cast<unsigned>(node.predicate) > RXVM_JIT_G_GE)
        return false;
    for (size_t i = 0; i < node.operand_count; ++i) {
        const auto &operand = node.operands[i];
        if (operand.kind == 'R') {
            if (operand.value.reg >= general.locals_count) return false;
        } else if (operand.kind != 'I' && (operand.kind != 'S' || !node.helper)) {
            return false;
        }
    }
    for (size_t i = 0; i < node.edge_count; ++i) {
        const auto &edge = node.edges[i];
        if (edge.node == SIZE_MAX) {
            if (edge.reason != RXVM_JIT_G_EDGE && edge.reason != RXVM_JIT_G_UNSUPPORTED)
                return false;
        } else if (edge.node >= general.count || general.nodes[edge.node].pc != edge.pc) {
            return false;
        }
    }

    if (node.op == RXVM_JIT_G_HELPER) return node.helper && node.edge_count == 1;
    if (node.op == RXVM_JIT_G_STRLEN)
        return node.helper && node.edge_count == 1 && node.operand_count == 2 &&
               node.operands[0].kind == 'R' && node.operands[1].kind == 'R';
    if (node.helper) return false;
    const size_t count = node.operand_count;
    const bool first_reg = count && node.operands[0].kind == 'R';
    const bool second_reg = count > 1 && node.operands[1].kind == 'R';
    switch (node.op) {
        case RXVM_JIT_G_JUMP: return node.edge_count == 1 && count == 0;
        case RXVM_JIT_G_BRANCH: return node.edge_count == 2 && first_reg && count <= 2;
        case RXVM_JIT_G_COPY: return node.edge_count == 1 && count == 2 && first_reg && second_reg;
        case RXVM_JIT_G_LOAD: return node.edge_count == 1 && count == 2 && first_reg &&
                                    node.operands[1].kind == 'I';
        case RXVM_JIT_G_ADD:
        case RXVM_JIT_G_SUB:
        case RXVM_JIT_G_MUL:
        case RXVM_JIT_G_COMPARE: return node.edge_count == 1 && count == 3 && first_reg;
        case RXVM_JIT_G_INC:
        case RXVM_JIT_G_DEC:
        case RXVM_JIT_G_COUNT_UP: return node.edge_count == 1 && count == 1 && first_reg;
        case RXVM_JIT_G_COUNT_POSITIVE:
        case RXVM_JIT_G_COUNT_NONNEGATIVE:
        case RXVM_JIT_G_COUNT_ZERO:
            return node.edge_count == 2 && first_reg && (count == 1 || (count == 2 && second_reg));
        case RXVM_JIT_G_UNSUPPORTED_OP:
        case RXVM_JIT_G_STRLEN:
        case RXVM_JIT_G_HELPER: return false;
    }
    return false;
}

bool valid_general(const rxvm_jit_region &region) {
    const auto *general = region.general;
    if (!general || !general->nodes || !general->count ||
        general->count > RXVM_JIT_GENERAL_MAX_NODES ||
        general->nodes[0].pc != region.header_pc)
        return false;

    bool latch_found = false;
    size_t helpers = 0, strlen_nodes = 0;
    for (size_t i = 0; i < general->count; ++i) {
        const auto &node = general->nodes[i];
        if (!valid_general_node(*general, node)) return false;
        if (node.helper) ++helpers;
        if (node.op == RXVM_JIT_G_STRLEN) ++strlen_nodes;
        if (node.pc == region.latch_pc) {
            for (size_t e = 0; e < node.edge_count; ++e)
                if (node.edges[e].node == 0) latch_found = true;
        }
    }
    return latch_found && helpers == general->helper_nodes && strlen_nodes == general->strlen_nodes;
}

struct GeneralIR : RegionIR {
    const rxvm_jit_general &general;
    llvm::IntegerType *const integer = ir.getInt64Ty();
    llvm::BasicBlock *blocks[RXVM_JIT_GENERAL_MAX_NODES] = {};
    llvm::Value *locals = nullptr;
    llvm::Value *pending = nullptr;
    llvm::Value *helper_context = nullptr;
    llvm::Value *direct = nullptr;
    llvm::Value *helpers = nullptr;
    llvm::Value *iterations = nullptr;
    llvm::Value *strlen_direct = nullptr;
    llvm::Value *strlen_fallback = nullptr;
    uint32_t node_index = 0;

    GeneralIR(llvm::Module &module, const rxvm_jit_general &general)
        : RegionIR(module), general(general) {}

    llvm::ConstantInt *index(size_t value) { return llvm::ConstantInt::get(word, value); }

    llvm::Value *field(llvm::Value *value, size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), value, offset);
    }

    llvm::Value *load_state_pointer(size_t offset) {
        return ir.CreateLoad(pointer, state_field(offset));
    }

    llvm::Value *register_cell(size_t reg) {
        return ir.CreateLoad(pointer, ir.CreateGEP(pointer, locals, index(reg)));
    }

    void enter(const rxvm_jit_region &region) {
        ir.SetInsertPoint(add_block("entry"));
        locals = load_state_pointer(offsetof(rxvm_jit_state, locals));
        pending = load_state_pointer(offsetof(rxvm_jit_state, pending));
        if (general.helper_nodes)
            helper_context = load_state_pointer(offsetof(rxvm_jit_state, general_opaque));
        if (general.profile) {
            direct = counter("direct");
            helpers = counter("helpers");
            iterations = counter("iterations");
            if (general.strlen_nodes) {
                strlen_direct = counter("strlen.direct");
                strlen_fallback = counter("strlen.fallback");
            }
        }
        for (size_t i = 0; i < general.count; ++i)
            blocks[i] = add_block("canonical.op");

        llvm::Value *ready = ir.CreateIsNotNull(general.test_poll ? poll : pending);
        if (general.locals_count)
            ready = ir.CreateAnd(ready, ir.CreateIsNotNull(locals));
        if (helper_context)
            ready = ir.CreateAnd(ready, ir.CreateIsNotNull(helper_context));
        ir.CreateCondBr(ready, blocks[0], stop("entry.guard", region.header_pc,
                                              RXVM_JIT_EXIT_GUARD, RXVM_JIT_G_LAYOUT));
    }

    llvm::Value *counter(const char *name) {
        auto *slot = ir.CreateAlloca(integer, nullptr, name);
        ir.CreateStore(ir.getInt64(0), slot);
        return slot;
    }

    void increment(llvm::Value *slot) {
        if (slot) ir.CreateStore(ir.CreateAdd(ir.CreateLoad(integer, slot), ir.getInt64(1)), slot);
    }

    void store_counter(llvm::Value *slot, size_t offset) {
        if (slot) ir.CreateStore(ir.CreateLoad(integer, slot), state_field(offset));
    }

    llvm::BasicBlock *stop(const char *label, size_t pc, rxvm_jit_exit outcome,
                           rxvm_jit_general_exit_reason reason) {
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *block = add_block(label);
        ir.SetInsertPoint(block);
        ir.CreateStore(index(pc), state_field(offsetof(rxvm_jit_state, exit_pc)));
        ir.CreateStore(ir.getInt32(reason), state_field(offsetof(rxvm_jit_state, general_exit_reason)));
        ir.CreateStore(ir.getInt32(node_index), state_field(offsetof(rxvm_jit_state, general_exit_node)));
        store_counter(direct, offsetof(rxvm_jit_state, general_direct));
        store_counter(helpers, offsetof(rxvm_jit_state, general_helpers));
        store_counter(iterations, offsetof(rxvm_jit_state, iterations));
        store_counter(strlen_direct, offsetof(rxvm_jit_state, general_strlen_direct));
        store_counter(strlen_fallback, offsetof(rxvm_jit_state, general_strlen_fallback));
        ir.CreateRet(ir.getInt32(outcome));
        return block;
    }

    void poll_at(size_t pc) {
        auto *interrupted = stop("interrupt", pc, RXVM_JIT_EXIT_INTERRUPT, RXVM_JIT_G_POLL);
        if (general.test_poll) {
            poll_before(pc, interrupted);
            return;
        }
        auto *type = ir.getIntNTy(sizeof(sig_atomic_t) * CHAR_BIT);
        auto *waiting = ir.CreateLoad(type, pending, "pending.event");
        waiting->setAlignment(llvm::Align(alignof(sig_atomic_t)));
        waiting->setAtomic(llvm::AtomicOrdering::Acquire);
        waiting->setVolatile(true);
        auto *execute = add_block("execute");
        ir.CreateCondBr(ir.CreateICmpNE(waiting, llvm::ConstantInt::get(type, 0)),
                        interrupted, execute);
        ir.SetInsertPoint(execute);
    }

    void guard(llvm::Value *ok, size_t pc, rxvm_jit_general_exit_reason reason) {
        auto *ready = add_block("guard.ok");
        ir.CreateCondBr(ok, ready, stop("guard", pc, RXVM_JIT_EXIT_GUARD, reason));
        ir.SetInsertPoint(ready);
    }

    void emit_helper(const rxvm_jit_general_node &node) {
        auto *type = llvm::FunctionType::get(ir.getInt32Ty(), {pointer, word}, false);
        auto *target = ir.CreateIntToPtr(index(reinterpret_cast<uintptr_t>(node.helper)), pointer);
        auto *result = ir.CreateCall(type, target, {helper_context, index(node.pc)});
        auto *retired = add_block("helper.retired");
        auto *declined = stop("helper.guard", node.pc, RXVM_JIT_EXIT_GUARD, RXVM_JIT_G_HELPER_GUARD);
        auto *signalled = stop("helper.signal", node.pc, RXVM_JIT_EXIT_SIGNAL, RXVM_JIT_G_HELPER_SIGNAL);
        auto *outcome = ir.CreateSwitch(result, declined, 2);
        outcome->addCase(ir.getInt32(RXVM_JIT_GENERAL_HELPER_RETIRED), retired);
        outcome->addCase(ir.getInt32(RXVM_JIT_GENERAL_HELPER_SIGNAL), signalled);
        ir.SetInsertPoint(retired);
        increment(helpers);
        ir.CreateBr(edge_target(node.edges[0]));
    }

    llvm::BasicBlock *edge_target(const rxvm_jit_general_edge &edge) {
        if (edge.node == SIZE_MAX)
            return stop("outgoing.edge", edge.pc, RXVM_JIT_EXIT_RESUME, edge.reason);
        if (edge.node != 0 || !iterations) return blocks[edge.node];

        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *backedge = add_block("retired.backedge");
        ir.SetInsertPoint(backedge);
        increment(iterations);
        ir.CreateBr(blocks[0]);
        return backedge;
    }

    void retire_branch(const rxvm_jit_general_node &node, llvm::Value *condition) {
        increment(direct);
        auto *taken = edge_target(node.edges[0]);
        if (!condition) {
            ir.CreateBr(taken);
        } else {
            auto *fallthrough = edge_target(node.edges[1]);
            ir.CreateCondBr(condition, taken, fallthrough);
        }
    }

    void guard_set_int(llvm::Value *cell, size_t pc) {
        // set_int writes the same scalar without changing the status flags,
        // except when it has to release a reference or native payload.
        auto *reference = ir.CreateLoad(pointer, field(cell, general.reference_payload_offset));
        auto *native_ops = ir.CreateLoad(pointer, field(cell, general.native_ops_offset));
        guard(ir.CreateAnd(ir.CreateIsNull(reference), ir.CreateIsNull(native_ops)),
              pc, RXVM_JIT_G_LAYOUT);
    }

    llvm::Value *compare(rxvm_jit_general_predicate predicate, llvm::Value *lhs, llvm::Value *rhs) {
        switch (predicate) {
            case RXVM_JIT_G_EQ: return ir.CreateICmpEQ(lhs, rhs);
            case RXVM_JIT_G_NE: return ir.CreateICmpNE(lhs, rhs);
            case RXVM_JIT_G_LT: return ir.CreateICmpSLT(lhs, rhs);
            case RXVM_JIT_G_LE: return ir.CreateICmpSLE(lhs, rhs);
            case RXVM_JIT_G_GT: return ir.CreateICmpSGT(lhs, rhs);
            case RXVM_JIT_G_GE: return ir.CreateICmpSGE(lhs, rhs);
        }
        llvm_unreachable("validated general branch predicate");
    }

    llvm::Value *checked(llvm::Intrinsic::ID operation, llvm::Value *lhs, llvm::Value *rhs,
                         size_t pc) {
        auto *result = ir.CreateBinaryIntrinsic(operation, lhs, rhs);
        guard(ir.CreateNot(ir.CreateExtractValue(result, 1)), pc, RXVM_JIT_G_OVERFLOW);
        return ir.CreateExtractValue(result, 0);
    }

    llvm::Value *load_integer(llvm::Value *cell) {
        return ir.CreateLoad(integer, field(cell, general.int_offset));
    }

    void store_integer(llvm::Value *cell, llvm::Value *value) {
        ir.CreateStore(value, field(cell, general.int_offset));
    }

    void emit_strlen(const rxvm_jit_general_node &node) {
        auto *destination = register_cell(node.operands[0].value.reg);
        auto *source = register_cell(node.operands[1].value.reg);
        auto *available = add_block("strlen.registers");
        auto *slow = add_block("strlen.helper");
        ir.CreateCondBr(ir.CreateAnd(ir.CreateIsNotNull(destination), ir.CreateIsNotNull(source)),
                        available, slow);
        ir.SetInsertPoint(available);
        auto *bytes = ir.CreateLoad(ir.getInt32Ty(), field(source, general.string_length_offset));
        llvm::Value *count = bytes;
        if (general.utf8_valid_count_mask) {
            // Match has_utf8_valid_count_or_empty before touching the destination.
            // A cold or invalid cache needs the helper's flag refresh and signal.
            auto *flags = ir.CreateLoad(ir.getInt32Ty(), field(source, general.status_offset));
            auto *mask = ir.getInt32(general.utf8_valid_count_mask);
            auto *valid = ir.CreateICmpEQ(ir.CreateAnd(flags, mask), mask);
            auto *empty = ir.CreateICmpEQ(bytes, ir.getInt32(0));
            auto *cached = add_block("strlen.cached");
            ir.CreateCondBr(ir.CreateOr(empty, valid), cached, slow);
            ir.SetInsertPoint(cached);
            count = ir.CreateLoad(ir.getInt32Ty(), field(source, general.string_chars_offset));
        }
        store_integer(destination, ir.CreateZExt(count, integer));
        increment(strlen_direct);
        retire_branch(node, nullptr);

        ir.SetInsertPoint(slow);
        increment(strlen_fallback);
        emit_helper(node);
    }

    void emit_count(const rxvm_jit_general_node &node, llvm::Value *counter_cell,
                    llvm::Value *index_cell) {
        auto *prior = load_integer(counter_cell);
        if (node.op == RXVM_JIT_G_COUNT_ZERO) {
            auto *zero = add_block("counter.zero");
            auto *decrement = add_block("counter.nonzero");
            ir.CreateCondBr(ir.CreateICmpEQ(prior, ir.getInt64(0)), zero, decrement);
            ir.SetInsertPoint(zero);
            increment(direct);
            ir.CreateBr(edge_target(node.edges[0]));
            ir.SetInsertPoint(decrement);
        }

        auto operation = node.op == RXVM_JIT_G_COUNT_UP ? llvm::Intrinsic::sadd_with_overflow
                                                        : llvm::Intrinsic::ssub_with_overflow;
        auto *new_counter = checked(operation, prior, ir.getInt64(1), node.pc);
        llvm::Value *new_index = nullptr;
        if (index_cell) {
            // Both reads and overflow checks precede either store, even
            // when the bytecode's two register bindings alias each other.
            new_index = checked(llvm::Intrinsic::sadd_with_overflow, load_integer(index_cell),
                                ir.getInt64(1), node.pc);
        }
        store_integer(counter_cell, new_counter);
        if (index_cell) store_integer(index_cell, new_index);

        llvm::Value *condition = nullptr;
        if (node.op == RXVM_JIT_G_COUNT_POSITIVE)
            condition = ir.CreateICmpSGT(new_counter, ir.getInt64(0));
        else if (node.op == RXVM_JIT_G_COUNT_NONNEGATIVE)
            condition = ir.CreateICmpSGE(new_counter, ir.getInt64(0));
        if (node.op == RXVM_JIT_G_COUNT_ZERO) {
            increment(direct);
            ir.CreateBr(edge_target(node.edges[1]));
        } else {
            retire_branch(node, condition);
        }
    }

    void emit_direct(const rxvm_jit_general_node &node) {
        llvm::Value *cells[3] = {};
        llvm::Value *nonnull = nullptr;
        for (size_t i = 0; i < node.operand_count; ++i) {
            if (node.operands[i].kind != 'R') continue;
            cells[i] = register_cell(node.operands[i].value.reg);
            auto *valid = ir.CreateIsNotNull(cells[i]);
            nonnull = nonnull ? ir.CreateAnd(nonnull, valid) : valid;
        }
        if (nonnull) guard(nonnull, node.pc, RXVM_JIT_G_LAYOUT);
        auto arg = [&](size_t i) -> llvm::Value * {
            return cells[i] ? load_integer(cells[i])
                            : ir.getInt64(node.operands[i].value.literal);
        };

        llvm::Value *result = nullptr;
        switch (node.op) {
            case RXVM_JIT_G_JUMP:
                retire_branch(node, nullptr);
                return;
            case RXVM_JIT_G_BRANCH: {
                auto *rhs = node.operand_count == 2 ? arg(1) : ir.getInt64(0);
                retire_branch(node, compare(node.predicate, arg(0), rhs));
                return;
            }
            case RXVM_JIT_G_COUNT_UP:
            case RXVM_JIT_G_COUNT_POSITIVE:
            case RXVM_JIT_G_COUNT_NONNEGATIVE:
            case RXVM_JIT_G_COUNT_ZERO:
                emit_count(node, cells[0], cells[1]);
                return;
            case RXVM_JIT_G_LOAD:
                guard_set_int(cells[0], node.pc);
                result = arg(1);
                break;
            case RXVM_JIT_G_COPY:
                result = arg(1);
                break;
            case RXVM_JIT_G_ADD:
            case RXVM_JIT_G_SUB:
            case RXVM_JIT_G_MUL: {
                guard_set_int(cells[0], node.pc);
                auto operation = node.op == RXVM_JIT_G_ADD ? llvm::Intrinsic::sadd_with_overflow :
                                 node.op == RXVM_JIT_G_SUB ? llvm::Intrinsic::ssub_with_overflow :
                                                            llvm::Intrinsic::smul_with_overflow;
                result = checked(operation, arg(1), arg(2), node.pc);
                break;
            }
            case RXVM_JIT_G_COMPARE:
                guard_set_int(cells[0], node.pc);
                result = ir.CreateZExt(compare(node.predicate, arg(1), arg(2)), integer);
                break;
            case RXVM_JIT_G_INC:
            case RXVM_JIT_G_DEC: {
                auto operation = node.op == RXVM_JIT_G_INC ? llvm::Intrinsic::sadd_with_overflow
                                                          : llvm::Intrinsic::ssub_with_overflow;
                result = checked(operation, arg(0), ir.getInt64(1), node.pc);
                break;
            }
            case RXVM_JIT_G_UNSUPPORTED_OP:
            case RXVM_JIT_G_STRLEN:
            case RXVM_JIT_G_HELPER:
                llvm_unreachable("validated general direct operation");
        }
        store_integer(cells[0], result);
        retire_branch(node, nullptr);
    }
};

void lower_general(llvm::Module &module, const rxvm_jit_region &region) {
    GeneralIR code(module, *region.general);
    code.enter(region);
    for (size_t i = 0; i < code.general.count; ++i) {
        const auto &node = code.general.nodes[i];
        code.node_index = static_cast<uint32_t>(i);
        code.ir.SetInsertPoint(code.blocks[i]);
        code.poll_at(node.pc);
        if (node.op == RXVM_JIT_G_STRLEN) code.emit_strlen(node);
        else if (node.helper) code.emit_helper(node);
        else code.emit_direct(node);
    }
}
