/* LLVM lowering of the private, canonical general-region graph. */
bool valid_general_node(const rxvm_jit_general &general, const rxvm_jit_general_node &node,
                        const rxvm_jit_recursive *recursive = nullptr) {
    if (node.operand_count > sizeof(node.operands) / sizeof(node.operands[0]) ||
        node.edge_count > 2 ||
        node.frame >= (general.frames ? general.frame_count : 1) ||
        static_cast<unsigned>(node.predicate) > RXVM_JIT_G_GE)
        return false;
    const size_t locals_count = general.frames
        ? general.frames[node.frame].locals_count : general.locals_count;
    for (size_t i = 0; i < node.operand_count; ++i) {
        const auto &operand = node.operands[i];
        if (operand.kind == 'R') {
            if (operand.value.reg >= locals_count) return false;
        } else if (operand.kind != 'I' && (operand.kind != 'S' || !node.helper)) {
            return false;
        }
    }
    for (size_t i = 0; i < node.edge_count; ++i) {
        const auto &edge = node.edges[i];
        if (edge.node == SIZE_MAX) {
            if (edge.reason != RXVM_JIT_G_EDGE && edge.reason != RXVM_JIT_G_UNSUPPORTED)
                return false;
        } else {
            if (edge.node >= general.count || general.nodes[edge.node].pc != edge.pc) return false;
            const auto &target = general.nodes[edge.node];
            if (!recursive && (node.op == RXVM_JIT_G_CALL || node.op == RXVM_JIT_G_RETURN)) {
                if (!general.frames || target.frame >= general.frame_count) return false;
                if (node.op == RXVM_JIT_G_CALL) {
                    const auto &child = general.frames[target.frame];
                    if (!target.frame || child.parent != node.frame || child.entry_pc != target.pc ||
                        child.call_node != static_cast<size_t>(&node - general.nodes))
                        return false;
                    if (child.argument_count > 4) return false;
                    switch (child.call_form) {
                        case RXVM_JIT_FIXED_CALL:
                            if (!child.argument_count || node.operand_count != child.argument_count + 1)
                                return false;
                            break;
                        case RXVM_JIT_COUNTED_CALL:
                            if (node.operand_count != 2) return false;
                            break;
                        case RXVM_JIT_SWAPPED_CALL:
                            if (node.operand_count != 4 || child.argument_count != 1) return false;
                            break;
                        default:
                            return false;
                    }
                    if (child.warm_call1_pc &&
                        (!general.warm_call1 || child.call_form != RXVM_JIT_FIXED_CALL ||
                         node.operand_count != 2 || child.reset.full ||
                         child.reset.rebound_count || child.reset.permuted_count ||
                         child.warm_result != node.operands[0].value.reg ||
                         child.warm_argument != node.operands[1].value.reg))
                        return false;
                } else {
                    const auto &frame = general.frames[node.frame];
                    if (!node.frame || frame.parent != target.frame ||
                        frame.continuation_node != edge.node)
                        return false;
                }
            } else if (target.frame != node.frame) {
                return false;
            }
        }
    }

    if (node.op == RXVM_JIT_G_JUMPR)
        return recursive && !recursive->stack_mode && node.helper && node.edge_count == 1 &&
               node.edges[0].node != SIZE_MAX && node.operand_count == 1 && node.operands[0].kind == 'R';
    if (node.op == RXVM_JIT_G_HELPER) return node.helper && node.edge_count == 1;
    if (node.op == RXVM_JIT_G_STRLEN)
        return node.helper && node.edge_count == 1 && node.operand_count == 2 &&
               node.operands[0].kind == 'R' && node.operands[1].kind == 'R';
    if (node.helper) {
        if (!recursive) return false;
        if (node.op != RXVM_JIT_G_MINLINKATTR &&
            (node.op != RXVM_JIT_G_COMPARE || node.predicate != RXVM_JIT_G_EQ ||
             node.operand_count != 3 || node.operands[1].kind != 'R' ||
             node.operands[2].kind != 'I')) return false;
    }
    const size_t count = node.operand_count;
    const bool first_reg = count && node.operands[0].kind == 'R';
    const bool second_reg = count > 1 && node.operands[1].kind == 'R';
    const bool third_reg = count > 2 && node.operands[2].kind == 'R';
    if (node.op >= RXVM_JIT_G_CALL && !recursive && (!general.frames || node.edge_count != 1))
        return false;
    if (node.op >= RXVM_JIT_G_MKREF && node.edge_count != 1)
        return false;
    switch (node.op) {
        case RXVM_JIT_G_JUMP: return node.edge_count == 1 && count == 0;
        case RXVM_JIT_G_BRANCH: return node.edge_count == 2 && first_reg && count <= 2;
        case RXVM_JIT_G_TYPE_BRANCH:
            return node.edge_count == 2 && count == 2 && first_reg && !second_reg;
        case RXVM_JIT_G_COPY: return node.edge_count == 1 && count == 2 && first_reg && second_reg;
        case RXVM_JIT_G_LOAD: return node.edge_count == 1 && count == 2 && first_reg &&
                                    node.operands[1].kind == 'I';
        case RXVM_JIT_G_ADD:
        case RXVM_JIT_G_SUB:
        case RXVM_JIT_G_MUL:
        case RXVM_JIT_G_COMPARE: return node.edge_count == 1 && count == 3 && first_reg;
        case RXVM_JIT_G_DIV_LITERAL:
            return node.edge_count == 1 && count == 3 && first_reg && second_reg &&
                   !third_reg && node.operands[2].value.literal &&
                   node.operands[2].value.literal != -1;
        case RXVM_JIT_G_BIT_AND:
        case RXVM_JIT_G_BIT_XOR:
            return node.edge_count == 1 && count == 3 && first_reg && second_reg;
        case RXVM_JIT_G_BOOL_INT:
        case RXVM_JIT_G_INC:
        case RXVM_JIT_G_DEC:
        case RXVM_JIT_G_COUNT_UP: return node.edge_count == 1 && count == 1 && first_reg;
        case RXVM_JIT_G_COUNT_POSITIVE:
        case RXVM_JIT_G_COUNT_NONNEGATIVE:
        case RXVM_JIT_G_COUNT_ZERO:
            return node.edge_count == 2 && first_reg && (count == 1 || (count == 2 && second_reg));
        case RXVM_JIT_G_CALL:
            for (size_t i = 0; i < count; ++i) {
                const char kind = recursive &&
                    (node.recursive_call_form == RXVM_JIT_TYPED_SWAPPED_CALL ||
                     node.recursive_call_form == RXVM_JIT_TYPED_COUNTED_CALL)
                    && i == 3 ? 'I' : 'R';
                if (node.operands[i].kind != kind) return false;
            }
            if (recursive) {
                const bool dynamic_arity = node.recursive_arity == SIZE_MAX;
                const size_t arity = dynamic_arity ? RXVM_JIT_RECURSIVE_MAX_ARGS :
                                                   node.recursive_arity;
                if (node.edge_count != 1 || node.recursive_callee >= recursive->count ||
                    arity > RXVM_JIT_RECURSIVE_MAX_ARGS || node.edges[0].node == SIZE_MAX)
                    return false;
                const auto &callee = recursive->procedures[node.recursive_callee].frame;
                if (callee.argument_reg > callee.locals_count ||
                    callee.locals_count - callee.argument_reg > arity)
                    return false;
                switch (node.recursive_call_form) {
                    case RXVM_JIT_FIXED_CALL:
                        return !dynamic_arity && count == arity + 1;
                    case RXVM_JIT_COUNTED_CALL: return count == 2;
                    case RXVM_JIT_SWAPPED_CALL: return count == 4 && (dynamic_arity || arity == 1);
                    case RXVM_JIT_TYPED_SWAPPED_CALL: return count == 5 && dynamic_arity;
                    case RXVM_JIT_TYPED_COUNTED_CALL: return count == 4 && dynamic_arity;
                    default: return false;
                }
            }
            return node.edges[0].node != SIZE_MAX;
        case RXVM_JIT_G_RETURN:
            if (recursive) return node.edge_count == 0 && count <= 1;
            return node.frame && count <= 1 &&
                   general.frames[node.frame].parent < general.frame_count &&
                   general.frames[node.frame].continuation_node == node.edges[0].node;
        case RXVM_JIT_G_MKREF:
        case RXVM_JIT_G_LINKREF:
        case RXVM_JIT_G_UNLINK2:
        case RXVM_JIT_G_IGETUNLINK:
            return count == 2 && first_reg && second_reg;
        case RXVM_JIT_G_LINKATTR:
            return count == 3 && first_reg && second_reg && !third_reg;
        case RXVM_JIT_G_MINLINKATTR:
            return count == 4 && first_reg && second_reg && third_reg &&
                   node.operands[3].kind == 'I';
        case RXVM_JIT_G_ISETATTR:
        case RXVM_JIT_G_IGETATTR:
            return count == 3 && first_reg && !second_reg && third_reg;
        case RXVM_JIT_G_GETATTRS:
            return count == 3 && first_reg && second_reg && !third_reg;
        case RXVM_JIT_G_ISETUNLINK2:
            return count == 3 && first_reg && second_reg && third_reg;
        case RXVM_JIT_G_ILOADSETUNLINK2:
            return count == 4 && first_reg && second_reg && !third_reg &&
                   node.operands[3].kind == 'R';
        case RXVM_JIT_G_UNLINK:
        case RXVM_JIT_G_UNLINKBR:
        case RXVM_JIT_G_ASSERT_INITIALIZED:
            return count == 1 && first_reg;
        case RXVM_JIT_G_SETTYPE:
            return count == 2 && first_reg && !second_reg;
        case RXVM_JIT_G_NUMSCI:
            return count == 3 && !first_reg && !second_reg && !third_reg &&
                   node.operands[0].value.literal >= 5 &&
                   node.operands[1].value.literal >= 1 && node.operands[1].value.literal <= 2 &&
                   node.operands[2].value.literal >= 1 && node.operands[2].value.literal <= 2;
        case RXVM_JIT_G_UNSUPPORTED_OP: return recursive && node.edge_count == 0 && !count;
        case RXVM_JIT_G_STRLEN:
        case RXVM_JIT_G_JUMPR:
        case RXVM_JIT_G_HELPER: return false;
    }
    return false;
}

bool general_vm_step(rxvm_jit_general_op op) {
    return op == RXVM_JIT_G_CALL || op == RXVM_JIT_G_RETURN || op == RXVM_JIT_G_MKREF;
}

bool valid_reference_source(const rxvm_jit_general &general, size_t index) {
    const auto &node = general.nodes[index];
    if (node.op != RXVM_JIT_G_MKREF || node.reference_source == SIZE_MAX) return true;
    if (node.reference_source >= index) return false;
    const auto &source = general.nodes[node.reference_source];
    if (source.op != RXVM_JIT_G_MINLINKATTR || source.frame != node.frame ||
        source.pc >= node.pc || node.pc - source.pc != 5 || source.edges[0].node != index)
        return false;
    const size_t selected = source.operands[0].value.reg;
    if (selected != node.operands[1].value.reg ||
        selected == source.operands[1].value.reg || selected == source.operands[2].value.reg)
        return false;
    for (size_t i = 0; i < general.count; ++i) {
        if (i == node.reference_source) continue;
        const auto &candidate = general.nodes[i];
        for (size_t e = 0; e < candidate.edge_count; ++e)
            if (candidate.edges[e].node == index) return false;
    }
    return true;
}

bool valid_general(const rxvm_jit_region &region) {
    const auto *general = region.general;
    if (!general || !general->nodes || !general->count ||
        general->count > RXVM_JIT_GENERAL_MAX_NODES ||
        general->nodes[0].pc != region.header_pc || general->nodes[0].frame ||
        general->frame_count > RXVM_JIT_GENERAL_MAX_FRAMES ||
        (general->frames != nullptr) != (general->frame_count != 0))
        return false;

    bool latch_found = region.latch_pc == SIZE_MAX;
    size_t helpers = 0, strlen_nodes = 0, vm_steps = 0;
    for (size_t i = 0; i < general->count; ++i) {
        const auto &node = general->nodes[i];
        if (!valid_general_node(*general, node)) return false;
        if (node.helper) ++helpers;
        if (node.op == RXVM_JIT_G_STRLEN) ++strlen_nodes;
        if (general_vm_step(node.op)) ++vm_steps;
        if (!node.frame && node.pc == region.latch_pc) {
            for (size_t e = 0; e < node.edge_count; ++e)
                if (node.edges[e].node == 0) latch_found = true;
        }
    }
    for (size_t i = 0; i < general->count; ++i)
        if (!valid_reference_source(*general, i)) return false;
    return latch_found && helpers == general->helper_nodes && strlen_nodes == general->strlen_nodes &&
           vm_steps == general->vm_step_nodes;
}

bool valid_recursive(const rxvm_jit_region &region) {
    const auto &recursive = *region.recursive;
    if (!recursive.procedures || !recursive.count ||
        recursive.count > RXVM_JIT_RECURSIVE_MAX_PROCEDURES ||
        region.general != &recursive.procedures[0].general)
        return false;
    for (size_t p = 0; p < recursive.count; ++p) {
        const auto &procedure = recursive.procedures[p];
        const auto &general = procedure.general;
        const auto &frame = procedure.frame;
        if (!general.nodes || !general.count || general.count > RXVM_JIT_RECURSIVE_MAX_NODES ||
            general.frames || general.frame_counts || general.frame_count || general.warm_call1 ||
            !frame.procedure || !frame.canonical || !frame.execution ||
            !frame.argument_reg || frame.locals_count != general.locals_count ||
            procedure.entry_node >= general.count || !general.nodes[procedure.entry_node].recursive_entry ||
            general.nodes[procedure.entry_node].pc != frame.entry_pc)
            return false;
        if (p == 0 && (recursive.root_node >= general.count ||
                      !general.nodes[recursive.root_node].recursive_entry ||
                      general.nodes[recursive.root_node].pc != region.header_pc))
            return false;
        size_t helpers = 0, strlen_nodes = 0, vm_steps = 0;
        for (size_t i = 0; i < general.count; ++i) {
            const auto &node = general.nodes[i];
            if (!valid_general_node(general, node, &recursive)) return false;
            if (node.helper) ++helpers;
            if (node.op == RXVM_JIT_G_STRLEN) ++strlen_nodes;
            if (general_vm_step(node.op)) ++vm_steps;
        }
        if (helpers != general.helper_nodes || strlen_nodes != general.strlen_nodes ||
            vm_steps != general.vm_step_nodes)
            return false;
    }
    return true;
}

#include "rxvm_jit_native_stack_plan.inc"

struct OwnerInlineIR {
    llvm::BasicBlock *entry[RXVM_JIT_OWNER_EDGES], *resume[RXVM_JIT_OWNER_EDGES];
};

struct GeneralIR : RegionIR {
    OwnerInlineIR *owner = nullptr;
    size_t owner_depth = 0;
    llvm::Value *owner_data = nullptr, *owner_slots = nullptr;
    void enter_inline();
    void emit_owner_call(const rxvm_jit_general_node &);
    void emit_owner_return(const rxvm_jit_general_node &);
    void owner_count(size_t edge, size_t offset);
    llvm::Value *owner_slot(size_t edge);

    const rxvm_jit_general &general;
    const bool reusable;
    llvm::Function *const *const recursive_functions = nullptr;
    llvm::Function *const *const stack_functions = nullptr;
    const NativeStackPlan *const native_stack = nullptr;
    llvm::Value *stack_i64[RXVM_JIT_NATIVE_STACK_LOCALS] = {};
    llvm::Value *stack_status[RXVM_JIT_NATIVE_STACK_LOCALS] = {};
    llvm::Value *stack_borrow[RXVM_JIT_NATIVE_STACK_LOCALS] = {};
    llvm::Value *stack_spill = nullptr, *stack_control = nullptr, *empty_status = nullptr;
    llvm::BasicBlock *stack_exit = nullptr;
    llvm::Value *stack_outcome = nullptr;
    const rxvm_jit_recursive *const recursive = nullptr;
    const size_t procedure_index = 0;
    llvm::IntegerType *const integer = ir.getInt64Ty();
    llvm::BasicBlock *blocks[RXVM_JIT_RECURSIVE_MAX_NODES] = {};
    struct FrameSlots {
        llvm::Value *locals;
        llvm::Value *base;
    };
    struct AttributeSelection {
        llvm::Value *root;
        llvm::Value *index;
        llvm::Value *target;
    };
    FrameSlots frames[RXVM_JIT_GENERAL_MAX_FRAMES] = {};
    AttributeSelection min_links[RXVM_JIT_RECURSIVE_MAX_NODES] = {};
    llvm::Value *root_locals = nullptr;
    llvm::Value *root_base = nullptr;
    llvm::Value *root_numeric = nullptr;
    llvm::Value *recursive_counts = nullptr;
    llvm::Value *recursive_body_counts = nullptr;
    llvm::Value *stretch_descriptor = nullptr;
    llvm::Value *stretch_visit = nullptr;
    llvm::Value *stretch_cursor = nullptr;
    llvm::Value *frame_table = nullptr;
    llvm::Value *pending = nullptr;
    llvm::Value *helper_context = nullptr;
    llvm::Value *node_table = nullptr;
    llvm::Value *descriptor_table = nullptr;
    llvm::Value *frame_counts = nullptr;
    llvm::Value *step = nullptr;
    llvm::Value *warm_call1 = nullptr;
    llvm::Value *direct = nullptr;
    llvm::Value *helpers = nullptr;
    llvm::Value *iterations = nullptr;
    llvm::Value *strlen_direct = nullptr;
    llvm::Value *strlen_fallback = nullptr;
    llvm::Value *calls = nullptr;
    llvm::Value *returns = nullptr;
    llvm::Value *nested_calls = nullptr;
    llvm::Value *nested_returns = nullptr;
    llvm::Value *warm_calls = nullptr;
    uint32_t node_index = 0;

    GeneralIR(llvm::Module &module, const rxvm_jit_general &general, bool reusable)
        : RegionIR(module), general(general), reusable(reusable) {}

    GeneralIR(llvm::Function &function, const rxvm_jit_recursive &group,
              const size_t procedure, llvm::Function *const *functions,
              llvm::Function *const *stacks = nullptr, const NativeStackPlan *plan = nullptr)
        : RegionIR(function), general(group.procedures[procedure].general), reusable(true),
          recursive_functions(functions), stack_functions(stacks), native_stack(plan),
          recursive(&group), procedure_index(procedure) {}

    llvm::ConstantInt *index(size_t value) { return llvm::ConstantInt::get(word, value); }

    llvm::Value *field(llvm::Value *value, size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), value, offset);
    }

    llvm::Value *load_state_pointer(size_t offset) {
        return ir.CreateLoad(pointer, state_field(offset));
    }

    llvm::Value *live_frame_pointer(size_t frame, size_t offset) {
        return ir.CreateLoad(pointer, field(frame_table,
                frame * sizeof(rxvm_jit_general_live_frame) + offset));
    }

    void enter_frame(size_t frame) {
        ir.CreateStore(live_frame_pointer(frame, offsetof(rxvm_jit_general_live_frame, locals)),
                       frames[frame].locals);
        ir.CreateStore(live_frame_pointer(frame, offsetof(rxvm_jit_general_live_frame, base_locals)),
                       frames[frame].base);
    }

    size_t active_frame() const { return general.nodes[node_index].frame; }

    llvm::Value *locals_table(size_t frame) {
        return frame ? ir.CreateLoad(pointer, frames[frame].locals) : root_locals;
    }

    size_t owned_stack_count() const {
        return native_stack ? recursive->procedures[procedure_index].frame.owned_locals : 0;
    }

    size_t stack_slot(llvm::Value *cell) const {
        for (size_t i = 0; i < owned_stack_count(); ++i)
            if (cell == stack_i64[i]) return i;
        return SIZE_MAX;
    }

    llvm::Value *register_slot(size_t reg) {
        if (reg < owned_stack_count()) return stack_borrow[reg];
        return ir.CreateGEP(pointer, locals_table(active_frame()), index(reg));
    }

    llvm::Value *register_cell(size_t reg) {
        if (reg < owned_stack_count() && !(native_stack->borrowed[node_index] & (UINT64_C(1) << reg)))
            return stack_i64[reg];
        return ir.CreateLoad(pointer, register_slot(reg));
    }

    llvm::Value *base_cell(size_t reg) {
        auto *base = recursive ? root_base : ir.CreateLoad(pointer, frames[active_frame()].base);
        return ir.CreateLoad(pointer, ir.CreateGEP(pointer, base, index(reg)));
    }

    void enter_native_stack();
    llvm::BasicBlock *native_stack_stop(const char *, size_t, rxvm_jit_exit,
            rxvm_jit_general_exit_reason, uint32_t leaf = UINT32_MAX, uint32_t progress = 0);
    llvm::Value *stack_action(rxvm_jit_stack_action, llvm::Value *first,
            llvm::Value *second = nullptr, llvm::Value *data = nullptr);
    void stack_leaf_call(const rxvm_jit_general_node &);
    void stack_ret(const rxvm_jit_general_node &);
    void emit_direct_pair(const rxvm_jit_general_node &, const rxvm_jit_direct_pair &, size_t);

    void profile_recursive_body(llvm::Value *procedure) {
        recursive_body_counts = field(procedure, offsetof(rxvm_jit_recursive_procedure, body_counts));
        increment_body(offsetof(rxvm_jit_recursive_body_counts, entries));
        if (recursive->procedures[procedure_index].node_counts)
            recursive_counts = ir.CreateLoad(pointer,
                field(procedure, offsetof(rxvm_jit_recursive_procedure, node_counts)));
        if (recursive->procedures[procedure_index].stretch) {
            stretch_descriptor = ir.CreateLoad(pointer,
                field(procedure, offsetof(rxvm_jit_recursive_procedure, stretch)));
            stretch_visit = ir.CreateLoad(pointer,
                field(stretch_descriptor, offsetof(rxvm_jit_recursive_stretch, visit)));
            stretch_cursor = ir.CreateAlloca(integer, ir.getInt32(2), "stretch.cursor");
            static_assert(sizeof(rxvm_jit_stretch_cursor) == 2 * sizeof(uint64_t) &&
                          offsetof(rxvm_jit_stretch_cursor, next) == 0);
            ir.CreateStore(ir.getInt64(0), stretch_cursor);
        }
    }

    void visit_stretch_point(size_t pc) {
        if (!stretch_cursor) return;
        const auto &stretch = *recursive->procedures[procedure_index].stretch;
        for (size_t i = 0; i < stretch.count; ++i) {
            if (stretch.pcs[i] != pc) continue;
            auto *type = llvm::FunctionType::get(ir.getVoidTy(), {pointer, pointer, pointer, word}, false);
            ir.CreateCall(type, stretch_visit, {stretch_descriptor, stretch_cursor, state, index(i)});
            return;
        }
    }

    void increment_body(size_t offset) {
        if (recursive_body_counts) increment(field(recursive_body_counts, offset));
    }

    void record_direct() {
        increment(direct);
        increment_body(offsetof(rxvm_jit_recursive_body_counts, direct));
    }

    void record_helper() {
        increment(helpers);
        increment_body(offsetof(rxvm_jit_recursive_body_counts, helpers));
    }

    void record_return() {
        increment(returns);
        increment_body(offsetof(rxvm_jit_recursive_body_counts, returns));
    }

    void enter_recursive() {
        ir.SetInsertPoint(add_block("entry"));
        root_locals = load_state_pointer(offsetof(rxvm_jit_state, locals));
        root_base = load_state_pointer(offsetof(rxvm_jit_state, recursive_base));
        root_numeric = load_state_pointer(offsetof(rxvm_jit_state, recursive_numeric));
        pending = load_state_pointer(offsetof(rxvm_jit_state, pending));
        helper_context = load_state_pointer(offsetof(rxvm_jit_state, general_opaque));
        step = load_state_pointer(offsetof(rxvm_jit_state, general_step));
        if (owner || stack_functions || (recursive->direct_pair && recursive->direct_pair->caller == procedure_index))
            stack_control = load_state_pointer(offsetof(rxvm_jit_state, stack_control));
        if (owner) {
            owner_data = ir.CreateIntToPtr(index(reinterpret_cast<uintptr_t>(recursive->owner_inline)), pointer);
        }
        auto *procedures = load_state_pointer(offsetof(rxvm_jit_state, recursive_procedures));
        auto *procedure = field(procedures, procedure_index * sizeof(rxvm_jit_recursive_procedure));
        if (general.helper_nodes)
            node_table = ir.CreateLoad(pointer, field(procedure,
                offsetof(rxvm_jit_recursive_procedure, general) + offsetof(rxvm_jit_general, nodes)));
        if (general.profile) {
            direct = state_field(offsetof(rxvm_jit_state, general_direct));
            helpers = state_field(offsetof(rxvm_jit_state, general_helpers));
            calls = state_field(offsetof(rxvm_jit_state, general_calls));
            returns = state_field(offsetof(rxvm_jit_state, general_returns));
            if (general.strlen_nodes) {
                strlen_direct = state_field(offsetof(rxvm_jit_state, general_strlen_direct));
                strlen_fallback = state_field(offsetof(rxvm_jit_state, general_strlen_fallback));
            }
            profile_recursive_body(procedure);
        }
        auto *invalid = add_block("invalid.entry");
        auto *dispatch = ir.CreateSwitch(entry->getArg(3), invalid);
        for (size_t i = 0; i < general.count; ++i) {
            blocks[i] = add_block("canonical.op");
            if (general.nodes[i].recursive_entry)
                dispatch->addCase(ir.getInt32(i), blocks[i]);
        }
        ir.SetInsertPoint(invalid);
        ir.CreateRet(ir.getInt32(UINT32_MAX));
    }

    void enter(const rxvm_jit_region &region) {
        ir.SetInsertPoint(add_block("entry"));
        root_locals = load_state_pointer(offsetof(rxvm_jit_state, locals));
        pending = load_state_pointer(offsetof(rxvm_jit_state, pending));
        if (general.helper_nodes || general.vm_step_nodes)
            helper_context = load_state_pointer(offsetof(rxvm_jit_state, general_opaque));
        if (reusable && general.helper_nodes)
            node_table = load_state_pointer(offsetof(rxvm_jit_state, general_nodes));
        if (reusable && general.warm_call1)
            descriptor_table = load_state_pointer(offsetof(rxvm_jit_state, general_descriptors));
        if (general.frame_counts)
            frame_counts = load_state_pointer(offsetof(rxvm_jit_state, general_frame_counts));
        if (general.vm_step_nodes)
            step = load_state_pointer(offsetof(rxvm_jit_state, general_step));
        if (general.warm_call1)
            warm_call1 = load_state_pointer(offsetof(rxvm_jit_state, general_warm_call1));
        if (general.frames) {
            frame_table = load_state_pointer(offsetof(rxvm_jit_state, general_frames));
            for (size_t frame = 0; frame < general.frame_count; ++frame) {
                frames[frame].locals = ir.CreateAlloca(pointer, nullptr, "frame.locals");
                frames[frame].base = ir.CreateAlloca(pointer, nullptr, "frame.base");
            }
        }
        if (general.profile) {
            direct = counter("direct");
            helpers = counter("helpers");
            iterations = counter("iterations");
            if (general.strlen_nodes) {
                strlen_direct = counter("strlen.direct");
                strlen_fallback = counter("strlen.fallback");
            }
            if (general.frame_count > 1) {
                calls = counter("calls");
                returns = counter("returns");
            }
            if (general.frame_count > 2) {
                nested_calls = counter("nested.calls");
                nested_returns = counter("nested.returns");
            }
            if (warm_call1) warm_calls = counter("calls.warm");
        }
        for (size_t i = 0; i < general.count; ++i)
            blocks[i] = add_block("canonical.op");

        llvm::Value *ready = ir.CreateIsNotNull(general.test_poll ? poll : pending);
        if (general.locals_count)
            ready = ir.CreateAnd(ready, ir.CreateIsNotNull(root_locals));
        if (helper_context)
            ready = ir.CreateAnd(ready, ir.CreateIsNotNull(helper_context));
        if (node_table) ready = ir.CreateAnd(ready, ir.CreateIsNotNull(node_table));
        if (descriptor_table)
            ready = ir.CreateAnd(ready, ir.CreateIsNotNull(descriptor_table));
        if (step) ready = ir.CreateAnd(ready, ir.CreateIsNotNull(step));
        if (warm_call1) ready = ir.CreateAnd(ready, ir.CreateIsNotNull(warm_call1));
        if (frame_table) ready = ir.CreateAnd(ready, ir.CreateIsNotNull(frame_table));
        if (frame_counts) ready = ir.CreateAnd(ready, ir.CreateIsNotNull(frame_counts));
        auto *start = frame_table ? add_block("caller.frame") : blocks[0];
        ir.CreateCondBr(ready, start, stop("entry.guard", region.header_pc,
                                         RXVM_JIT_EXIT_GUARD, RXVM_JIT_G_LAYOUT));
        if (frame_table) {
            ir.SetInsertPoint(start);
            enter_frame(0);
            ir.CreateBr(blocks[0]);
        }
    }

    llvm::Value *counter(const char *name) {
        auto *slot = ir.CreateAlloca(integer, nullptr, name);
        ir.CreateStore(ir.getInt64(0), slot);
        return slot;
    }

    void increment(llvm::Value *slot) {
        if (slot) ir.CreateStore(ir.CreateAdd(ir.CreateLoad(integer, slot), ir.getInt64(1)), slot);
    }

    void increment_frame(size_t frame, size_t field_offset) {
        if (frame_counts) increment(field(frame_counts,
                frame * sizeof(rxvm_jit_general_frame_counts) + field_offset));
    }

    void store_counter(llvm::Value *slot, size_t offset) {
        if (slot) ir.CreateStore(ir.CreateLoad(integer, slot), state_field(offset));
    }

    llvm::BasicBlock *stop(const char *label, size_t pc, rxvm_jit_exit outcome,
                           rxvm_jit_general_exit_reason reason) {
        if (native_stack) return native_stack_stop(label, pc, outcome, reason);
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *block = add_block(label);
        ir.SetInsertPoint(block);
        if (owner_depth)
            ir.CreateStore(ir.getInt32(procedure_index), state_field(offsetof(rxvm_jit_state, recursive_procedure)));
        ir.CreateStore(index(pc), state_field(offsetof(rxvm_jit_state, exit_pc)));
        ir.CreateStore(ir.getInt32(reason), state_field(offsetof(rxvm_jit_state, general_exit_reason)));
        ir.CreateStore(ir.getInt32(node_index), state_field(offsetof(rxvm_jit_state, general_exit_node)));
        if (!recursive) {
            store_counter(direct, offsetof(rxvm_jit_state, general_direct));
            store_counter(helpers, offsetof(rxvm_jit_state, general_helpers));
            store_counter(iterations, offsetof(rxvm_jit_state, iterations));
            store_counter(strlen_direct, offsetof(rxvm_jit_state, general_strlen_direct));
            store_counter(strlen_fallback, offsetof(rxvm_jit_state, general_strlen_fallback));
            store_counter(calls, offsetof(rxvm_jit_state, general_calls));
            store_counter(returns, offsetof(rxvm_jit_state, general_returns));
            store_counter(nested_calls, offsetof(rxvm_jit_state, general_nested_calls));
            store_counter(nested_returns, offsetof(rxvm_jit_state, general_nested_returns));
            store_counter(warm_calls, offsetof(rxvm_jit_state, general_warm_calls));
        }
        ir.CreateRet(ir.getInt32(outcome));
        return block;
    }

    void poll_to(size_t pc, llvm::BasicBlock *interrupted) {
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

    void poll_at(size_t pc) {
        poll_to(pc, stop("interrupt", pc, RXVM_JIT_EXIT_INTERRUPT, RXVM_JIT_G_POLL));
    }

    void guard(llvm::Value *ok, size_t pc, rxvm_jit_general_exit_reason reason,
               llvm::BasicBlock *fallback = nullptr) {
        auto *ready = add_block("guard.ok");
        auto *failed = fallback ? fallback : stop("guard", pc, RXVM_JIT_EXIT_GUARD, reason);
        ir.CreateCondBr(ok, ready, failed);
        ir.SetInsertPoint(ready);
    }

    llvm::Value *call_node_helper(const rxvm_jit_general_node &node) {
        if (owner_depth)
            return ir.CreateTrunc(stack_action(RXVM_JIT_INLINE_OPCODE, index(owner_depth - 1),
                                               ir.getInt64(node_index)), ir.getInt32Ty());
        auto *type = llvm::FunctionType::get(ir.getInt32Ty(), {pointer, word}, false);
        llvm::Value *target;
        if (reusable) {
            const size_t offset = node_index * sizeof(rxvm_jit_general_node) +
                                  offsetof(rxvm_jit_general_node, helper);
            target = ir.CreateLoad(pointer, field(node_table, offset));
        } else {
            target = ir.CreateIntToPtr(index(reinterpret_cast<uintptr_t>(node.helper)), pointer);
        }
        return ir.CreateCall(type, target, {helper_context, index(node.pc)});
    }

    void emit_jumpr(const rxvm_jit_general_node &node) {
        auto *pc = call_node_helper(node);
        auto *retry = stop("jumpr.guard", node.pc, RXVM_JIT_EXIT_GUARD, RXVM_JIT_G_HELPER_GUARD);
        auto *targets = ir.CreateSwitch(pc, retry);
        for (size_t n = 0; n < general.count; ++n) {
            if (!general.nodes[n].recursive_table_target && n != node.edges[0].node) continue;
            rxvm_jit_general_edge edge{general.nodes[n].pc, n, RXVM_JIT_G_EDGE};
            auto *dest = edge_target(edge);
            if (general.profile) {
                auto *retired = add_block("jumpr.retired");
                ir.SetInsertPoint(retired);
                record_helper();
                ir.CreateBr(dest);
                dest = retired;
            }
            targets->addCase(ir.getInt32(edge.pc), dest);
        }
    }

    void emit_helper(const rxvm_jit_general_node &node) {
        if (native_stack) {
            auto *destination = require_cell(register_cell(node.operands[0].value.reg), node.pc);
            if (node.stack_helper == RXVM_JIT_STACK_HELPER_NULL) {
                store_integer(destination, ir.getInt64(0));
                ir.CreateStore(empty_status, status_field(destination));
            } else {
                auto *source = require_cell(register_cell(node.operands[1].value.reg), node.pc);
                guard_set_int(destination, node.pc);
                auto *equal = stack_action(RXVM_JIT_STACK_STRING_EQUAL, index(node.pc), nullptr, source);
                store_integer(destination, ir.CreateZExtOrTrunc(equal, integer));
            }
            retire_branch(node, nullptr);
            return;
        }
        auto *result = call_node_helper(node);
        auto *retired = add_block("helper.retired");
        auto *declined = stop("helper.guard", node.pc, RXVM_JIT_EXIT_GUARD, RXVM_JIT_G_HELPER_GUARD);
        auto *signalled = stop("helper.signal", node.pc, RXVM_JIT_EXIT_SIGNAL, RXVM_JIT_G_HELPER_SIGNAL);
        auto *outcome = ir.CreateSwitch(result, declined, 2);
        outcome->addCase(ir.getInt32(RXVM_JIT_GENERAL_HELPER_RETIRED), retired);
        outcome->addCase(ir.getInt32(RXVM_JIT_GENERAL_HELPER_SIGNAL), signalled);
        ir.SetInsertPoint(retired);
        record_helper();
        ir.CreateBr(edge_target(node.edges[0]));
    }

    void step_at(const rxvm_jit_general_node &node, rxvm_jit_general_exit_reason reason,
                 size_t child = 0) {
        const bool warm = child && general.frames[child].warm_call1_pc;
        llvm::Value *result;
        auto *integer32 = ir.getInt32Ty();
        if (warm) {
            auto *descriptor = reusable ?
                field(descriptor_table, child * sizeof(rxvm_jit_general_frame)) :
                ir.CreateIntToPtr(index(reinterpret_cast<uintptr_t>(&general.frames[child])), pointer);
            auto *type = llvm::FunctionType::get(integer32, {pointer, pointer, pointer, integer32}, false);
            result = ir.CreateCall(type, warm_call1, {helper_context, state, descriptor, ir.getInt32(child)});
        } else {
            auto *type = llvm::FunctionType::get(integer32, {pointer, pointer, integer32}, false);
            result = ir.CreateCall(type, step, {helper_context, state, ir.getInt32(node_index)});
        }
        auto *retired = add_block("step.retired");
        auto *declined = stop("step.guard", node.pc, RXVM_JIT_EXIT_GUARD, reason);
        if (node.op == RXVM_JIT_G_MKREF) {
            auto *signalled = stop("step.signal", node.pc, RXVM_JIT_EXIT_SIGNAL,
                                   RXVM_JIT_G_HELPER_SIGNAL);
            auto *outcome = ir.CreateSwitch(result, declined, 2);
            outcome->addCase(ir.getInt32(RXVM_JIT_GENERAL_HELPER_RETIRED), retired);
            outcome->addCase(ir.getInt32(RXVM_JIT_GENERAL_HELPER_SIGNAL), signalled);
        } else {
            auto *success = warm ? ir.CreateIsNotNull(result) :
                ir.CreateICmpEQ(result, ir.getInt32(RXVM_JIT_GENERAL_HELPER_RETIRED));
            ir.CreateCondBr(success, retired, declined);
        }
        ir.SetInsertPoint(retired);
        record_helper();
        if (warm && warm_calls) {
            auto *hit = ir.CreateICmpEQ(result, ir.getInt32(RXVM_JIT_GENERAL_WARM_CALL1_RETIRED));
            ir.CreateStore(ir.CreateAdd(ir.CreateLoad(integer, warm_calls), ir.CreateZExt(hit, integer)),
                           warm_calls);
        }
    }

    void emit_call(const rxvm_jit_general_node &node) {
        const size_t frame = general.nodes[node.edges[0].node].frame;
        step_at(node, RXVM_JIT_G_CALL_GUARD, frame);
        enter_frame(frame);
        increment(calls);
        increment_frame(frame, offsetof(rxvm_jit_general_frame_counts, calls));
        if (node.frame) increment(nested_calls);
        ir.CreateBr(edge_target(node.edges[0]));
    }

    void increment_recursive_node(size_t offset) {
        if (recursive_counts)
            increment(field(recursive_counts, node_index * sizeof(rxvm_jit_recursive_node_counts) +
                          offset));
    }

    void emit_recursive_call(const rxvm_jit_general_node &node) {
        if (owner && owner_depth < RXVM_JIT_OWNER_EDGES &&
            recursive->owner_inline->calls[owner_depth] == node_index) {
            emit_owner_call(node);
            return;
        }
        if (native_stack) {
            stack_leaf_call(node);
            return;
        }
        if (const auto *pair = recursive->direct_pair; pair && pair->caller == procedure_index) {
            for (size_t i = 0; i < RXVM_JIT_DIRECT_PAIR_SITES; ++i)
                if (pair->calls[i] == node_index) emit_direct_pair(node, *pair, i);
        }
        const auto callee = node.recursive_callee;
        const auto child_entry = recursive->procedures[callee].entry_node;
        auto enter_boxed = [&]() {
            if (owner_depth) {
                auto *accepted = stack_action(RXVM_JIT_INLINE_OPCODE, index(owner_depth - 1),
                                              ir.getInt64(node_index));
                guard(ir.CreateIsNotNull(accepted), node.pc, RXVM_JIT_G_CALL_GUARD);
            } else step_at(node, RXVM_JIT_G_CALL_GUARD);
            increment(calls);
            increment_recursive_node(offsetof(rxvm_jit_recursive_node_counts, calls));
            return ir.CreateCall(recursive_functions[callee],
                                 {state, poll, opaque, ir.getInt32(child_entry)});
        };
        llvm::Value *outcome;
        if (stack_functions && stack_functions[callee]) {
            auto *prepare = add_block("stack.prepare.call");
            auto *machine_stack = add_block("stack.call");
            auto *boxed = add_block("stack.boxed.fallback");
            auto *complete = add_block("stack.call.complete");
            ir.CreateCondBr(ir.CreateIsNotNull(stack_control), prepare, boxed);
            ir.SetInsertPoint(prepare);
            auto *eligible = stack_action(RXVM_JIT_STACK_ENTER, index(node_index));
            ir.CreateCondBr(ir.CreateIsNotNull(eligible), machine_stack, boxed);

            ir.SetInsertPoint(machine_stack);
            increment(calls);
            increment_recursive_node(offsetof(rxvm_jit_recursive_node_counts, calls));
            auto *stack_result = ir.CreateCall(stack_functions[callee],
                {state, poll, opaque, ir.getInt32(child_entry)});
            ir.CreateBr(complete);

            ir.SetInsertPoint(boxed);
            auto *boxed_result = enter_boxed();
            auto *boxed_completion = ir.GetInsertBlock();
            ir.CreateBr(complete);
            ir.SetInsertPoint(complete);
            auto *combined = ir.CreatePHI(ir.getInt32Ty(), 2);
            combined->addIncoming(stack_result, machine_stack);
            combined->addIncoming(boxed_result, boxed_completion);
            outcome = combined;
        } else {
            outcome = enter_boxed();
        }
        auto *returned = add_block("child.returned");
        auto *exited = add_block("child.exited");
        ir.CreateCondBr(ir.CreateICmpEQ(outcome, ir.getInt32(RXVM_JIT_RECURSIVE_RETURNED)),
                        returned, exited);
        ir.SetInsertPoint(exited);
        ir.CreateRet(outcome);
        ir.SetInsertPoint(returned);
        ir.CreateStore(ir.getInt32(procedure_index),
                       state_field(offsetof(rxvm_jit_state, recursive_procedure)));
        increment_recursive_node(offsetof(rxvm_jit_recursive_node_counts, returns));
        ir.CreateBr(edge_target(node.edges[0]));
    }

    void emit_recursive_return(const rxvm_jit_general_node &node) {
        if (owner_depth) {
            emit_owner_return(node);
            return;
        }
        if (native_stack) {
            stack_ret(node);
            return;
        }
        step_at(node, RXVM_JIT_G_RETURN_GUARD);
        record_return();
        ir.CreateRet(ir.getInt32(RXVM_JIT_RECURSIVE_RETURNED));
    }

    void emit_return(const rxvm_jit_general_node &node) {
        const auto &frame = general.frames[node.frame];
        const bool immediate = node.operand_count && node.operands[0].kind == 'I';
        if (immediate || !node.operand_count || node.operands[0].value.reg < frame.owned_locals) {
            auto *slow = add_block("return.helper");
            DirectValueIR value(*this, slow);
            auto *lifetimes = live_frame_pointer(node.frame,
                offsetof(rxvm_jit_general_live_frame, reference_lifetimes));
            value.require(ir.CreateIsNull(ir.CreateLoad(ir.getInt8Ty(), lifetimes)));
            if (node.operand_count) {
                auto *destination = live_frame_pointer(node.frame,
                    offsetof(rxvm_jit_general_live_frame, return_reg));
                if (immediate) {
                    value.require(ir.CreateIsNotNull(destination));
                    store_integer(destination, ir.getInt64(node.operands[0].value.literal));
                } else {
                    const size_t reg = node.operands[0].value.reg;
                    value.copy_scalar_return(register_cell(reg), base_cell(reg), destination);
                }
            }
            ir.CreateStore(ir.getInt32(frame.parent), state_field(offsetof(rxvm_jit_state, general_frame)));
            ir.CreateStore(locals_table(frame.parent), state_field(offsetof(rxvm_jit_state, locals)));
            increment(returns);
            increment_frame(node.frame, offsetof(rxvm_jit_general_frame_counts, returns));
            if (frame.parent) increment(nested_returns);
            retire_branch(node, nullptr);
            ir.SetInsertPoint(slow);
        }
        step_at(node, RXVM_JIT_G_RETURN_GUARD);
        increment(returns);
        increment_frame(node.frame, offsetof(rxvm_jit_general_frame_counts, returns));
        if (frame.parent) increment(nested_returns);
        ir.CreateBr(edge_target(node.edges[0]));
    }

    void emit_mkref(const rxvm_jit_general_node &node) {
        if (owner_depth) {
            emit_helper(node);
            return;
        }
        if (!recursive && node.reference_source != SIZE_MAX) {
            const auto &source = general.nodes[node.reference_source];
            const size_t root = source.operands[1].value.reg;
            if (root < general.frames[node.frame].owned_locals) {
                auto *slow = add_block("mkref.helper");
                DirectValueIR value(*this, slow);
                const auto &selection = min_links[node.reference_source];
                const size_t destination = node.operands[0].value.reg;
                auto *lifetimes = live_frame_pointer(node.frame,
                    offsetof(rxvm_jit_general_live_frame, reference_lifetimes));
                value.bind_reference(selection.root, base_cell(root), selection.index,
                    selection.target, register_cell(destination), base_cell(destination),
                    node.operands[1].value.reg, lifetimes);
                retire_branch(node, nullptr);
                ir.SetInsertPoint(slow);
            }
        }
        step_at(node, RXVM_JIT_G_HELPER_GUARD);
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
        record_direct();
        auto *taken = edge_target(node.edges[0]);
        if (!condition) {
            ir.CreateBr(taken);
        } else {
            auto *fallthrough = edge_target(node.edges[1]);
            ir.CreateCondBr(condition, taken, fallthrough);
        }
    }

    llvm::Value *can_store_integer(llvm::Value *cell) {
        // set_int writes the same scalar without changing the status flags,
        // except when it has to release a reference or native payload.
        auto *reference = ir.CreateLoad(pointer, field(cell, general.reference_payload_offset));
        auto *native_ops = ir.CreateLoad(pointer, field(cell, general.native_ops_offset));
        return ir.CreateAnd(ir.CreateIsNull(reference), ir.CreateIsNull(native_ops));
    }

    void guard_set_int(llvm::Value *cell, size_t pc) {
        if (stack_slot(cell) == SIZE_MAX) guard(can_store_integer(cell), pc, RXVM_JIT_G_LAYOUT);
    }

    void guard_compare_destination(const rxvm_jit_general_node &node, llvm::Value *cell) {
        if (!node.helper || native_stack) {
            guard_set_int(cell, node.pc);
            return;
        }
        auto *scalar = add_block("compare.scalar");
        auto *clear_reference = add_block("compare.release.reference");
        ir.CreateCondBr(can_store_integer(cell), scalar, clear_reference);
        ir.SetInsertPoint(clear_reference);
        emit_helper(node);
        ir.SetInsertPoint(scalar);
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
                         size_t pc, llvm::BasicBlock *fallback = nullptr) {
        auto *result = ir.CreateBinaryIntrinsic(operation, lhs, rhs);
        guard(ir.CreateNot(ir.CreateExtractValue(result, 1)), pc, RXVM_JIT_G_OVERFLOW, fallback);
        return ir.CreateExtractValue(result, 0);
    }

    llvm::Value *load_integer(llvm::Value *cell) {
        auto *address = stack_slot(cell) == SIZE_MAX ? field(cell, general.int_offset) : cell;
        return ir.CreateLoad(integer, address);
    }

    void store_integer(llvm::Value *cell, llvm::Value *value) {
        auto *address = stack_slot(cell) == SIZE_MAX ? field(cell, general.int_offset) : cell;
        ir.CreateStore(value, address);
    }

    llvm::Value *status_field(llvm::Value *cell) {
        const size_t slot = stack_slot(cell);
        return slot == SIZE_MAX ? field(cell, offsetof(value, status)) : stack_status[slot];
    }

    llvm::Value *require_cell(llvm::Value *cell, size_t pc) {
        guard(ir.CreateIsNotNull(cell), pc, RXVM_JIT_G_LAYOUT);
        return cell;
    }

    AttributeSelection select_attribute(llvm::Value *root, llvm::Value *one_based, size_t pc,
                                        llvm::BasicBlock *fallback = nullptr) {
        auto *count = ir.CreateLoad(word, field(root, offsetof(value, num_attributes)));
        auto *array = ir.CreateLoad(pointer, field(root, offsetof(value, attributes)));
        auto *in_range = ir.CreateAnd(ir.CreateICmpSGT(one_based, ir.getInt64(0)),
            ir.CreateICmpULE(one_based, ir.CreateZExtOrTrunc(count, integer)));
        guard(ir.CreateAnd(in_range, ir.CreateIsNotNull(array)), pc, RXVM_JIT_G_LAYOUT, fallback);
        auto *index = ir.CreateSub(one_based, ir.getInt64(1));
        auto *target = ir.CreateLoad(pointer, ir.CreateGEP(pointer, array, index));
        return {root, index, require_cell(target, pc)};
    }

    void emit_storage(const rxvm_jit_general_node &node) {
        const size_t first = node.operands[0].value.reg;
        auto cell = [&](size_t operand) {
            return require_cell(register_cell(node.operands[operand].value.reg), node.pc);
        };
        auto unload = [&](size_t reg) {
            if (reg >= owned_stack_count()) ir.CreateStore(base_cell(reg), register_slot(reg));
        };
        switch (node.op) {
            case RXVM_JIT_G_MINLINKATTR: {
                auto *fallback = node.helper && !native_stack ? add_block("minlink.helper") : nullptr;
                auto *one_based = checked(llvm::Intrinsic::sadd_with_overflow,
                    load_integer(cell(2)), ir.getInt64(node.operands[3].value.literal), node.pc,
                    fallback);
                auto selection = select_attribute(cell(1), one_based, node.pc, fallback);
                ir.CreateStore(selection.target, register_slot(first));
                min_links[node_index] = selection;
                if (fallback) {
                    retire_branch(node, nullptr);
                    ir.SetInsertPoint(fallback);
                    emit_helper(node);
                    return;
                }
                break;
            }
            case RXVM_JIT_G_LINKATTR: {
                // LINKATTR1's literal field index is an int in the canonical handler.
                auto *one_based = ir.getInt64(static_cast<int>(node.operands[2].value.literal));
                auto selection = select_attribute(cell(1), one_based, node.pc);
                ir.CreateStore(selection.target, register_slot(first));
                break;
            }
            case RXVM_JIT_G_ISETATTR: {
                auto *one_based = ir.getInt64(node.operands[1].value.literal);
                auto selection = select_attribute(cell(0), one_based, node.pc);
                store_integer(selection.target, load_integer(cell(2)));
                break;
            }
            case RXVM_JIT_G_IGETATTR: {
                auto *one_based = ir.getInt64(node.operands[1].value.literal);
                auto selection = select_attribute(cell(2), one_based, node.pc);
                store_integer(cell(0), load_integer(selection.target));
                break;
            }
            case RXVM_JIT_G_GETATTRS: {
                auto *destination = cell(0);
                auto *count = ir.CreateLoad(word, field(cell(1), offsetof(value, num_attributes)));
                auto *offset = ir.getInt64(node.operands[2].value.literal);
                guard_set_int(destination, node.pc);
                auto *size = ir.CreateZExtOrTrunc(count, integer);
                auto *result = word == integer ? ir.CreateAdd(size, offset) :
                    checked(llvm::Intrinsic::sadd_with_overflow, size, offset, node.pc);
                store_integer(destination, result);
                break;
            }
            case RXVM_JIT_G_UNLINK2:
                unload(first);
                unload(node.operands[1].value.reg);
                break;
            case RXVM_JIT_G_UNLINK:
            case RXVM_JIT_G_UNLINKBR:
                unload(first);
                break;
            case RXVM_JIT_G_ISETUNLINK2:
                store_integer(cell(0), load_integer(cell(1)));
                unload(first);
                unload(node.operands[2].value.reg);
                break;
            case RXVM_JIT_G_ILOADSETUNLINK2: {
                auto *temporary = cell(0);
                auto *destination = cell(1);
                auto *literal = ir.getInt64(node.operands[2].value.literal);
                guard_set_int(temporary, node.pc);
                store_integer(temporary, literal);
                store_integer(destination, literal);
                unload(node.operands[1].value.reg);
                unload(node.operands[3].value.reg);
                break;
            }
            case RXVM_JIT_G_IGETUNLINK: {
                const size_t source = node.operands[1].value.reg;
                auto *prior = load_integer(cell(1));
                auto *base = base_cell(source);
                // When both operands name one register, the destination is
                // its newly restored base binding.
                auto *destination = first == source ? require_cell(base, node.pc) : cell(0);
                ir.CreateStore(base, register_slot(source));
                store_integer(destination, prior);
                break;
            }
            case RXVM_JIT_G_SETTYPE: {
                auto *flags = status_field(cell(0));
                auto *old = ir.CreateLoad(ir.getInt32Ty(), flags);
                auto *updated = ir.CreateOr(ir.CreateAnd(old, ir.getInt32(node.type_preserve)),
                                            ir.getInt32(node.type_flags));
                ir.CreateStore(updated, flags);
                break;
            }
            case RXVM_JIT_G_LINKREF: {
                auto *reference = ir.CreateLoad(pointer,
                    field(cell(1), general.reference_payload_offset));
                require_cell(reference, node.pc);
                auto *state = ir.CreateLoad(ir.getInt32Ty(),
                    field(reference, offsetof(rxvm_reference_cell, state)));
                auto *target = ir.CreateLoad(pointer,
                    field(reference, offsetof(rxvm_reference_cell, target)));
                guard(ir.CreateAnd(ir.CreateICmpEQ(state, ir.getInt32(RXVM_REF_VALID)),
                                   ir.CreateIsNotNull(target)), node.pc, RXVM_JIT_G_LAYOUT);
                ir.CreateStore(target, register_slot(first));
                break;
            }
            case RXVM_JIT_G_ASSERT_INITIALIZED: {
                auto *status = ir.CreateLoad(ir.getInt32Ty(), status_field(cell(0)));
                guard(ir.CreateIsNull(ir.CreateAnd(status, ir.getInt32(RXFLAG_VM_OBJECT_UNINITIALIZED))),
                      node.pc, RXVM_JIT_G_LAYOUT);
                break;
            }
            default:
                llvm_unreachable("validated general storage operation");
        }
        retire_branch(node, nullptr);
    }

    void emit_numsci(const rxvm_jit_general_node &node) {
        static_assert(sizeof(numeric_context::digits) == sizeof(uint32_t) &&
                      sizeof(numeric_context::fuzz) == sizeof(uint32_t) &&
                      sizeof(numeric_context::form) == sizeof(uint32_t) &&
                      sizeof(numeric_context::casetype) == sizeof(uint32_t) &&
                      sizeof(numeric_context::standard) == sizeof(uint32_t));
        auto *numeric = recursive ? root_numeric :
            live_frame_pointer(node.frame, offsetof(rxvm_jit_general_live_frame, numeric));
        auto store = [&](size_t offset, uint32_t value) {
            ir.CreateStore(ir.getInt32(value), field(numeric, offset));
        };
        store(offsetof(numeric_context, digits), node.operands[0].value.literal);
        store(offsetof(numeric_context, fuzz), 0);
        store(offsetof(numeric_context, form), NUMERIC_FORM_SCIENTIFIC);
        store(offsetof(numeric_context, casetype), node.operands[1].value.literal);
        store(offsetof(numeric_context, standard), node.operands[2].value.literal);
        retire_branch(node, nullptr);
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
            record_direct();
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
            record_direct();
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
            case RXVM_JIT_G_TYPE_BRANCH: {
                const uint32_t mask = static_cast<uint32_t>(node.operands[1].value.literal) &
                                      RXFLAG_READABLE_MASK;
                auto *flags = ir.CreateLoad(ir.getInt32Ty(), status_field(cells[0]));
                retire_branch(node, ir.CreateIsNotNull(ir.CreateAnd(flags, ir.getInt32(mask))));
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
            case RXVM_JIT_G_DIV_LITERAL:
                guard_set_int(cells[0], node.pc);
                result = ir.CreateSDiv(arg(1), arg(2));
                break;
            case RXVM_JIT_G_BIT_AND:
                guard_set_int(cells[0], node.pc);
                result = ir.CreateAnd(arg(1), arg(2));
                break;
            case RXVM_JIT_G_BIT_XOR:
                guard_set_int(cells[0], node.pc);
                result = ir.CreateXor(arg(1), arg(2));
                break;
            case RXVM_JIT_G_BOOL_INT:
                result = ir.CreateZExt(ir.CreateIsNotNull(arg(0)), integer);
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
                guard_compare_destination(node, cells[0]);
                result = ir.CreateZExt(compare(node.predicate, arg(1), arg(2)), integer);
                break;
            case RXVM_JIT_G_INC:
            case RXVM_JIT_G_DEC: {
                auto operation = node.op == RXVM_JIT_G_INC ? llvm::Intrinsic::sadd_with_overflow
                                                          : llvm::Intrinsic::ssub_with_overflow;
                result = checked(operation, arg(0), ir.getInt64(1), node.pc);
                break;
            }
            default:
                llvm_unreachable("validated general direct operation");
        }
        store_integer(cells[0], result);
        retire_branch(node, nullptr);
    }
};

#include "rxvm_jit_native_stack_orc.inc"
#include "rxvm_jit_direct_pair_orc.inc"
#include "rxvm_jit_owner_inline_orc.inc"

void lower_general_nodes(GeneralIR &code) {
    for (size_t i = 0; i < code.general.count; ++i) {
        const auto &node = code.general.nodes[i];
        code.node_index = static_cast<uint32_t>(i);
        code.ir.SetInsertPoint(code.blocks[i]);
        if (code.native_stack && !code.native_stack->reachable[i]) {
            code.ir.CreateUnreachable();
            continue;
        }
        code.visit_stretch_point(node.pc);
        code.poll_at(node.pc);
        if (code.native_stack && !code.native_stack->emitted[i]) {
            code.ir.CreateBr(code.stop("stack.unsupported", node.pc, RXVM_JIT_EXIT_RESUME,
                                      RXVM_JIT_G_UNSUPPORTED));
            continue;
        }
        switch (node.op) {
            case RXVM_JIT_G_UNSUPPORTED_OP:
                code.ir.CreateBr(code.stop("unsupported", node.pc, RXVM_JIT_EXIT_RESUME,
                                           RXVM_JIT_G_UNSUPPORTED));
                break;
            case RXVM_JIT_G_JUMPR:
                code.emit_jumpr(node);
                break;
            case RXVM_JIT_G_STRLEN:
                code.emit_strlen(node);
                break;
            case RXVM_JIT_G_HELPER:
                code.emit_helper(node);
                break;
            case RXVM_JIT_G_CALL:
                if (code.recursive) code.emit_recursive_call(node);
                else code.emit_call(node);
                break;
            case RXVM_JIT_G_RETURN:
                if (code.recursive) code.emit_recursive_return(node);
                else code.emit_return(node);
                break;
            case RXVM_JIT_G_MKREF:
                code.emit_mkref(node);
                break;
            case RXVM_JIT_G_NUMSCI:
                code.emit_numsci(node);
                break;
            case RXVM_JIT_G_LINKATTR:
            case RXVM_JIT_G_MINLINKATTR:
            case RXVM_JIT_G_ISETATTR:
            case RXVM_JIT_G_IGETATTR:
            case RXVM_JIT_G_GETATTRS:
            case RXVM_JIT_G_UNLINK:
            case RXVM_JIT_G_UNLINKBR:
            case RXVM_JIT_G_UNLINK2:
            case RXVM_JIT_G_IGETUNLINK:
            case RXVM_JIT_G_ISETUNLINK2:
            case RXVM_JIT_G_ILOADSETUNLINK2:
            case RXVM_JIT_G_SETTYPE:
            case RXVM_JIT_G_LINKREF:
            case RXVM_JIT_G_ASSERT_INITIALIZED:
                code.emit_storage(node);
                break;
            default:
                code.emit_direct(node);
                break;
        }
    }
}

void lower_general(llvm::Module &module, const rxvm_jit_region &region, bool reusable) {
    GeneralIR code(module, *region.general, reusable);
    code.enter(region);
    lower_general_nodes(code);
}

std::string stack_symbol(const rxvm_jit_recursive_procedure &procedure) {
    return "rxvm_stack_" + std::to_string(procedure.frame.entry_pc);
}

size_t lower_recursive(llvm::Module &module, const rxvm_jit_recursive &group) {
    llvm::Function *functions[RXVM_JIT_RECURSIVE_MAX_PROCEDURES] = {};
    llvm::Function *stacks[RXVM_JIT_RECURSIVE_MAX_PROCEDURES] = {};
    NativeStackPlan plan;
    size_t selected = SIZE_MAX;
    auto *type = RegionIR::entry_type(module.getContext(), true);
    bool needed[RXVM_JIT_RECURSIVE_MAX_PROCEDURES] = {};
    if (group.owner_inline) owner_boxed_bodies(group, needed);
    for (size_t p = 0; p < group.count; ++p) {
        if (group.owner_inline && !needed[p]) continue;
        functions[p] = llvm::Function::Create(type, llvm::GlobalValue::InternalLinkage,
            "rxvm_procedure_" + std::to_string(group.procedures[p].frame.entry_pc), module);
        functions[p]->addFnAttr(llvm::Attribute::NoInline);
    }
    if (group.stack_mode && sizeof(void *) == sizeof(int64_t)) {
        for (size_t p = group.cycle_count; p < group.count; ++p) {
            NativeStackPlan candidate;
            if (!plan_native_stack(group, p, candidate)) continue;
            selected = p;
            plan = candidate;
            stacks[p] = llvm::Function::Create(type, llvm::GlobalValue::ExternalLinkage,
                stack_symbol(group.procedures[p]), module);
            stacks[p]->addFnAttr(llvm::Attribute::NoInline);
            break;
        }
    }
    for (size_t p = 0; p < group.count; ++p) {
        if (!functions[p]) continue;
        GeneralIR code(*functions[p], group, p, functions, selected == SIZE_MAX ? nullptr : stacks);
        OwnerInlineIR owner;
        if (group.owner_inline && group.owner_inline->members[0] == p)
            code.owner = &owner;
        code.enter_recursive();
        if (code.owner) {
            for (size_t d = 0; d < RXVM_JIT_OWNER_EDGES; ++d) {
                owner.entry[d] = code.add_block("owner.inline.entry");
                owner.resume[d] = code.add_block("owner.inline.return");
            }
        }
        lower_general_nodes(code);
        if (code.owner) {
            for (size_t d = 0; d < RXVM_JIT_OWNER_EDGES; ++d) {
                GeneralIR child(*functions[p], group, group.owner_inline->members[d + 1], functions);
                child.owner = &owner;
                child.owner_depth = d + 1;
                child.enter_inline();
                lower_general_nodes(child);
            }
        }
    }
    if (selected != SIZE_MAX) {
        GeneralIR code(*stacks[selected], group, selected, functions, nullptr, &plan);
        code.enter_native_stack();
        lower_general_nodes(code);
    }

    RegionIR wrapper(module);
    auto &ir = wrapper.ir;
    ir.SetInsertPoint(wrapper.add_block("entry"));
    auto *procedure = ir.CreateLoad(ir.getInt32Ty(),
        wrapper.state_field(offsetof(rxvm_jit_state, recursive_procedure)));
    auto *node = ir.CreateLoad(ir.getInt32Ty(),
        wrapper.state_field(offsetof(rxvm_jit_state, recursive_node)));
    auto *invalid = wrapper.add_block("invalid.procedure");
    const size_t entries = group.owner_inline ? group.owner_inline->entry_count : group.count;
    auto *dispatch = ir.CreateSwitch(procedure, invalid, entries);
    for (size_t p = 0; p < entries; ++p) {
        auto *enter = wrapper.add_block("procedure");
        dispatch->addCase(ir.getInt32(p), enter);
        ir.SetInsertPoint(enter);
        auto *result = ir.CreateCall(functions[p], {wrapper.state, wrapper.poll, wrapper.opaque, node});
        ir.CreateRet(result);
    }
    ir.SetInsertPoint(invalid);
    ir.CreateRet(ir.getInt32(UINT32_MAX));
    return selected;
}
