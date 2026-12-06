#include "rxvm_jit_backend.h"
#include "rxvm_jit_auto.h"
#include "../../../binutils/include/rxflags.h"
#include "../../../interpreter/rxvalue.h"
#include "rxvm_jit_owner_inline.h"

#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/IR/CFG.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/IR/MDBuilder.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Transforms/IPO/AlwaysInliner.h"
#include "llvm/Transforms/Scalar/EarlyCSE.h"
#include "llvm/Transforms/Scalar/SimplifyCFG.h"
#include "llvm/Transforms/Utils/Mem2Reg.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#ifdef CREXX_RXVM_JIT_ADJACENT_BACKEND
#include "llvm/ExecutionEngine/Orc/ObjectLinkingLayer.h"
#include "llvm/ExecutionEngine/Orc/ObjectTransformLayer.h"
#include "llvm/Object/SymbolSize.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/raw_ostream.h"
#include <system_error>
#endif

namespace {

constexpr char entry_symbol[] = RXVM_JIT_ENTRY_SYMBOL;

struct RegionIR {
    llvm::IRBuilder<> ir;
    llvm::IntegerType *const word;
    llvm::PointerType *const pointer;
    llvm::FunctionType *const poll_type;
    llvm::Function *const entry;
    llvm::Value *const state;
    llvm::Value *const poll;
    llvm::Value *const opaque;

    explicit RegionIR(llvm::Function &function)
        : ir(function.getContext()), word(ir.getIntNTy(sizeof(size_t) * CHAR_BIT)),
          pointer(llvm::PointerType::getUnqual(function.getContext())),
          poll_type(llvm::FunctionType::get(ir.getInt32Ty(), {pointer, word}, false)),
          entry(&function),
          state(entry->getArg(0)), poll(entry->getArg(1)), opaque(entry->getArg(2)) {}

    static llvm::FunctionType *entry_type(llvm::LLVMContext &context, bool recursive = false) {
        auto *pointer = llvm::PointerType::getUnqual(context);
        auto *result = llvm::Type::getInt32Ty(context);
        if (recursive) return llvm::FunctionType::get(result, {pointer, pointer, pointer, result}, false);
        return llvm::FunctionType::get(result, {pointer, pointer, pointer}, false);
    }

    explicit RegionIR(llvm::Module &module, const char *name = entry_symbol,
                      llvm::GlobalValue::LinkageTypes linkage = llvm::Function::ExternalLinkage)
        : RegionIR(*llvm::Function::Create(entry_type(module.getContext()),
                                          linkage, name, module)) {}

    llvm::BasicBlock *add_block(const char *name) {
        return llvm::BasicBlock::Create(entry->getContext(), name, entry);
    }

    llvm::Value *state_field(size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), state, offset);
    }

    // A pending result stops before the corresponding original opcode.
    // The callback does not execute bytecode or modify the shadow state.
    void poll_before(size_t pc, llvm::BasicBlock *interrupted, llvm::MDNode *weights = nullptr) {
        auto *waiting = ir.CreateCall(
            poll_type, poll, {opaque, llvm::ConstantInt::get(word, pc)});
        auto *execute = add_block("execute");
        ir.CreateCondBr(ir.CreateICmpNE(waiting, ir.getInt32(0)), interrupted, execute, weights);
        ir.SetInsertPoint(execute);
    }
};

void lower_signal_loop(llvm::Module &module, const rxvm_jit_region &region) {
    RegionIR code(module);
    auto &ir = code.ir;
    auto *integer = ir.getInt64Ty();

    auto *start = code.add_block("entry");
    auto *header = code.add_block("iadd");
    auto *signal = code.add_block("signal");
    auto *latch = code.add_block("blt");

    ir.SetInsertPoint(start);
    llvm::Value *iv_slot = code.state_field(offsetof(rxvm_jit_state, iv));
    llvm::Value *iterations_slot = code.state_field(offsetof(rxvm_jit_state, iterations));
    llvm::Value *exit_pc_slot = code.state_field(offsetof(rxvm_jit_state, exit_pc));
    llvm::Value *initial_iv = ir.CreateLoad(integer, iv_slot, "initial.iv");

    auto exit_block = [&](const char *name, rxvm_jit_exit reason, size_t pc,
                          llvm::Value *iv, llvm::Value *iterations) {
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *block = code.add_block(name);
        ir.SetInsertPoint(block);
        ir.CreateStore(iv, iv_slot);
        ir.CreateStore(iterations, iterations_slot);
        ir.CreateStore(llvm::ConstantInt::get(code.word, pc), exit_pc_slot);
        ir.CreateRet(ir.getInt32(reason));
        return block;
    };

    auto poll_before = [&](size_t pc, llvm::Value *iv, llvm::Value *iterations) {
        code.poll_before(pc, exit_block(
            "interrupt", RXVM_JIT_EXIT_INTERRUPT, pc, iv, iterations));
    };

    auto *no_poll = exit_block(
        "missing.poll", RXVM_JIT_EXIT_GUARD, region.header_pc, initial_iv, ir.getInt64(0));
    ir.CreateCondBr(ir.CreateIsNotNull(code.poll), header, no_poll);

    ir.SetInsertPoint(header);
    auto *iv = ir.CreatePHI(integer, 2, "iv");
    auto *iterations = ir.CreatePHI(integer, 2, "iterations");
    iv->addIncoming(initial_iv, start);
    iterations->addIncoming(ir.getInt64(0), start);
    poll_before(region.header_pc, iv, iterations);

    // IADD owns overflow signal semantics. A failing increment performs no
    // write, so return to the unexecuted IADD with all earlier effects.
    auto *sum = ir.CreateBinaryIntrinsic(
        llvm::Intrinsic::sadd_with_overflow, iv, ir.getInt64(region.step));
    auto *next_iv = ir.CreateExtractValue(sum, 0, "incremented.iv");
    auto *overflow = ir.CreateExtractValue(sum, 1, "overflow");
    auto *guard = exit_block(
        "overflow.guard", RXVM_JIT_EXIT_GUARD, region.header_pc, iv, iterations);
    auto *branch = code.add_block("bne");
    ir.CreateCondBr(overflow, guard, branch);

    ir.SetInsertPoint(branch);
    auto *next_iterations = ir.CreateAdd(iterations, ir.getInt64(1), "committed.increments");
    poll_before(region.branch_pc, next_iv, next_iterations);
    auto *skip_signal = ir.CreateICmpNE(next_iv, ir.getInt64(region.signal_at));
    ir.CreateCondBr(skip_signal, latch, signal);

    ir.SetInsertPoint(signal);
    poll_before(region.signal_pc, next_iv, next_iterations);
    // The native SIGNAL exits once, with the source PC and its live payload
    // register. Only the VM owns value identity and signal delivery.
    ir.CreateBr(exit_block(
        "raise", RXVM_JIT_EXIT_SIGNAL, region.signal_pc, next_iv, next_iterations));

    ir.SetInsertPoint(latch);
    poll_before(region.latch_pc, next_iv, next_iterations);
    auto *repeat = ir.CreateICmpSLT(next_iv, ir.getInt64(region.limit));
    auto *resume = exit_block(
        "resume", RXVM_JIT_EXIT_RESUME, region.exit_pc, next_iv, next_iterations);
    ir.CreateCondBr(repeat, header, resume);
    iv->addIncoming(next_iv, ir.GetInsertBlock());
    iterations->addIncoming(next_iterations, ir.GetInsertBlock());
}

void lower_attribute_prefix(llvm::Module &module, const rxvm_jit_region &region) {
    RegionIR code(module);
    auto &ir = code.ir;
    auto *integer = ir.getInt64Ty();
    auto *empty = llvm::ConstantPointerNull::get(code.pointer);

    auto *start = code.add_block("entry");
    auto *header = code.add_block("igt");
    auto *attribute = code.add_block("minlinkattr1");

    ir.SetInsertPoint(start);
    auto *iterations_slot = code.state_field(offsetof(rxvm_jit_state, iterations));
    auto *exit_pc_slot = code.state_field(offsetof(rxvm_jit_state, exit_pc));
    auto *selected_slot = code.state_field(offsetof(rxvm_jit_state, selected));
    auto *completed_slot = code.state_field(offsetof(rxvm_jit_state, completed));
    auto *condition_slot = code.state_field(offsetof(rxvm_jit_state, condition));

    auto exit_block = [&](const char *name, rxvm_jit_exit reason, size_t pc,
                          uint32_t completed, llvm::Value *condition,
                          llvm::Value *selected = nullptr) {
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *block = code.add_block(name);
        ir.SetInsertPoint(block);
        ir.CreateStore(ir.getInt64(0), iterations_slot);
        ir.CreateStore(llvm::ConstantInt::get(code.word, pc), exit_pc_slot);
        ir.CreateStore(selected ? selected : empty, selected_slot);
        ir.CreateStore(ir.getInt32(completed), completed_slot);
        ir.CreateStore(condition, condition_slot);
        ir.CreateRet(ir.getInt32(reason));
        return block;
    };

    auto *zero = ir.getInt64(0);
    auto *no_poll = exit_block("missing.poll", RXVM_JIT_EXIT_GUARD, region.header_pc, 0, zero);
    ir.CreateCondBr(ir.CreateIsNotNull(code.poll), header, no_poll);

    ir.SetInsertPoint(header);
    code.poll_before(region.header_pc, exit_block(
        "interrupt", RXVM_JIT_EXIT_INTERRUPT, region.header_pc, 0, zero));
    auto *iv = ir.CreateLoad(integer, code.state_field(offsetof(rxvm_jit_state, iv)), "iv");
    auto *bound = ir.CreateLoad(integer, code.state_field(offsetof(rxvm_jit_state, bound)), "bound");
    auto *greater = ir.CreateICmpSGT(iv, bound);
    auto *condition = ir.CreateZExt(greater, integer, "condition");

    code.poll_before(region.branch_pc, exit_block(
        "interrupt", RXVM_JIT_EXIT_INTERRUPT, region.branch_pc, 1, condition));
    auto *taken = exit_block("brt.taken", RXVM_JIT_EXIT_RESUME, region.taken_pc, 2, condition);
    ir.CreateCondBr(greater, taken, attribute);

    ir.SetInsertPoint(attribute);
    code.poll_before(region.attribute_pc, exit_block(
        "interrupt", RXVM_JIT_EXIT_INTERRUPT, region.attribute_pc, 2, condition));

    auto *sum = ir.CreateBinaryIntrinsic(
        llvm::Intrinsic::sadd_with_overflow, iv, ir.getInt64(region.offset));
    auto *index = ir.CreateExtractValue(sum, 0, "attribute.index");
    auto *overflow = ir.CreateExtractValue(sum, 1, "overflow");
    auto *count = ir.CreateLoad(
        integer, code.state_field(offsetof(rxvm_jit_state, attribute_count)), "attribute.count");
    auto *table = ir.CreateLoad(
        code.pointer, code.state_field(offsetof(rxvm_jit_state, attributes)), "attribute.table");
    auto *in_range = ir.CreateAnd(ir.CreateICmpSGT(index, zero), ir.CreateICmpSLE(index, count));
    auto *can_select = ir.CreateAnd(
        ir.CreateNot(overflow), ir.CreateAnd(in_range, ir.CreateIsNotNull(table)));
    auto *guard = exit_block(
        "minlinkattr1.guard", RXVM_JIT_EXIT_GUARD, region.attribute_pc, 2, condition);
    auto *select_attribute = code.add_block("attribute.select");
    ir.CreateCondBr(can_select, select_attribute, guard);

    ir.SetInsertPoint(select_attribute);
    // The successful path only selects the original, live attribute pointer.
    // Growth, allocation and publishing the register alias belong to the VM.
    auto *slot = ir.CreateGEP(code.pointer, table, ir.CreateSub(index, ir.getInt64(1)));
    auto *selected = ir.CreateLoad(code.pointer, slot, "attribute.value");
    auto *resume = exit_block(
        "resume", RXVM_JIT_EXIT_RESUME, region.exit_pc, 3, condition, selected);
    ir.CreateCondBr(ir.CreateIsNotNull(selected), resume, guard);
}

llvm::Function *lower_method_trace(llvm::Module &module, const rxvm_jit_region &region,
                                   bool emit_polls = true, bool fused = false) {
    const auto &method = *region.method;
    RegionIR code(module, fused ? "rxvm.fused.method" : entry_symbol,
                  fused ? llvm::Function::InternalLinkage : llvm::Function::ExternalLinkage);
    auto &ir = code.ir;
    auto *integer = ir.getInt64Ty();
    auto *pending_type = ir.getIntNTy(sizeof(sig_atomic_t) * CHAR_BIT);
    const char *cold_interrupts = std::getenv("CREXX_RXVM_JIT_COLD_INTERRUPTS");
    auto *interrupt_weights = cold_interrupts && std::strcmp(cold_interrupts, "1") == 0
        ? llvm::MDBuilder(module.getContext()).createBranchWeights(1, 2000) : nullptr;
    const char *private_temp = std::getenv("CREXX_RXVM_JIT_PRIVATE_TEMP");
    const bool defer_bindings = private_temp && std::strcmp(private_temp, "1") == 0;

    struct LocalBinding {
        size_t index;
        llvm::Value *slot;
        llvm::Value *value;
    };
    llvm::SmallVector<LocalBinding, 8> deferred;

    ir.SetInsertPoint(code.add_block("entry"));
    auto load_state_pointer = [&](size_t offset, const char *name) {
        return ir.CreateLoad(code.pointer, code.state_field(offset), name);
    };
    auto *locals = load_state_pointer(offsetof(rxvm_jit_state, locals), "locals");
    auto *base = load_state_pointer(offsetof(rxvm_jit_state, base_locals), "base.locals");
    auto *attributes = load_state_pointer(offsetof(rxvm_jit_state, attributes), "attributes");
    auto *pending = method.test_poll
        ? code.poll : load_state_pointer(offsetof(rxvm_jit_state, pending), "pending");
    auto *exit_pc_slot = code.state_field(offsetof(rxvm_jit_state, exit_pc));
    auto *completed_slot = code.state_field(offsetof(rxvm_jit_state, completed));
    auto *iterations_slot = code.state_field(offsetof(rxvm_jit_state, iterations));

    auto materialize_bindings = [&]() {
        for (const auto &binding : deferred) {
            ir.CreateStore(binding.value, binding.slot);
        }
    };
    auto exit_block = [&](const char *name, rxvm_jit_exit reason, size_t pc, uint32_t completed) {
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *block = code.add_block(name);
        ir.SetInsertPoint(block);
        materialize_bindings();
        ir.CreateStore(llvm::ConstantInt::get(code.word, pc), exit_pc_slot);
        ir.CreateStore(ir.getInt32(completed), completed_slot);
        ir.CreateStore(ir.getInt64(0), iterations_slot);
        ir.CreateRet(ir.getInt32(reason));
        return block;
    };

    // All table extents are proved in the VM before entering this method.
    auto *tables = ir.CreateAnd(ir.CreateIsNotNull(locals), ir.CreateIsNotNull(base));
    auto *ready = ir.CreateAnd(
        tables, ir.CreateAnd(ir.CreateIsNotNull(attributes), ir.CreateIsNotNull(pending)));
    auto *start = code.add_block("trace");
    ir.CreateCondBr(
        ready, start, exit_block("entry.guard", RXVM_JIT_EXIT_GUARD, region.header_pc, 0));
    ir.SetInsertPoint(start);

    auto value_field = [&](llvm::Value *value, size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), value, offset);
    };
    auto pointer_slot = [&](llvm::Value *table, size_t index) {
        return ir.CreateGEP(code.pointer, table, llvm::ConstantInt::get(code.word, index));
    };
    // Only the current frame's pointer slots are private. Their pointees
    // can alias object fields or other registers and still receive writes
    // immediately. A poll cannot inspect the frame until native code exits.
    auto find_binding = [&](size_t index) -> LocalBinding * {
        for (auto &binding : deferred) {
            if (binding.index == index) return &binding;
        }
        return nullptr;
    };
    auto local = [&](size_t index) -> llvm::Value * {
        if (auto *binding = find_binding(index)) return binding->value;
        return ir.CreateLoad(code.pointer, pointer_slot(locals, index));
    };
    auto bind_local = [&](size_t index, llvm::Value *value, bool keep_private) {
        if (!keep_private) {
            ir.CreateStore(value, pointer_slot(locals, index));
        } else if (auto *binding = find_binding(index)) {
            binding->value = value;
        } else {
            deferred.push_back({index, pointer_slot(locals, index), value});
        }
    };
    auto local_int = [&](size_t index) {
        return ir.CreateLoad(integer, value_field(local(index), method.int_offset));
    };

    auto lower_op = [&](const rxvm_jit_method_op &op, uint32_t i, bool keep_private,
                        llvm::BasicBlock *side) {
        if (emit_polls) {
            auto *interrupted = exit_block("interrupt", RXVM_JIT_EXIT_INTERRUPT, op.pc, i);
            if (method.test_poll) {
                code.poll_before(op.pc, interrupted, interrupt_weights);
            } else {
                // This is the real VM pending word. Its asynchronous writer only
                // publishes a bit; the ordinary dispatcher owns delivery.
                auto *waiting = ir.CreateLoad(pending_type, pending, "waiting");
                waiting->setAlignment(llvm::Align(alignof(sig_atomic_t)));
                waiting->setAtomic(llvm::AtomicOrdering::Monotonic);
                waiting->setVolatile(true);
                auto *execute = code.add_block("execute");
                ir.CreateCondBr(ir.CreateIsNotNull(waiting), interrupted, execute, interrupt_weights);
                ir.SetInsertPoint(execute);
            }
        }

        llvm::BasicBlock *guard = nullptr;
        auto require = [&](llvm::Value *test) {
            if (!guard) guard = exit_block("opcode.guard", RXVM_JIT_EXIT_GUARD, op.pc, i);
            auto *success = code.add_block("guard.passed");
            ir.CreateCondBr(test, success, guard);
            ir.SetInsertPoint(success);
        };
        auto attribute = [&]() {
            auto *slot = pointer_slot(attributes, static_cast<size_t>(op.literal - 1));
            auto *value = ir.CreateLoad(code.pointer, slot, "attribute");
            require(ir.CreateIsNotNull(value));
            return value;
        };
        auto set_local_int = [&](llvm::Value *new_value) {
            auto *dest = local(op.a);
            // set_int only changes int_value when these owning fields are
            // absent. Otherwise the interpreter performs their cleanup.
            auto *reference = ir.CreateLoad(
                code.pointer, value_field(dest, method.reference_payload_offset));
            auto *native = ir.CreateLoad(code.pointer, value_field(dest, method.native_ops_offset));
            require(ir.CreateAnd(ir.CreateIsNull(reference), ir.CreateIsNull(native)));
            ir.CreateStore(new_value, value_field(dest, method.int_offset));
        };
        auto unlink = [&](size_t index) {
            auto *original = ir.CreateLoad(code.pointer, pointer_slot(base, index));
            bind_local(index, original, keep_private);
        };

        switch (op.opcode) {
            case RXVM_JIT_M_LOAD:
                set_local_int(ir.getInt64(op.literal));
                break;
            case RXVM_JIT_M_LINKATTR: {
                auto *value = attribute();
                bind_local(op.a, value, keep_private);
                break;
            }
            case RXVM_JIT_M_ADD: {
                auto *left = local_int(op.b);
                auto *right = local_int(op.c);
                auto *sum = ir.CreateBinaryIntrinsic(llvm::Intrinsic::sadd_with_overflow, left, right);
                auto *overflow = ir.CreateExtractValue(sum, 1);
                require(ir.CreateNot(overflow));
                set_local_int(ir.CreateExtractValue(sum, 0));
                break;
            }
            case RXVM_JIT_M_UNLINK2:
                unlink(op.a);
                unlink(op.b);
                break;
            case RXVM_JIT_M_SETATTR: {
                auto *value = attribute();
                auto *source = local_int(op.b);
                // ISETATTR1 writes the live child's integer without changing
                // its other payloads or its binding in the attribute table.
                ir.CreateStore(source, value_field(value, method.int_offset));
                break;
            }
            case RXVM_JIT_M_GT:
            case RXVM_JIT_M_LT: {
                auto *input = local_int(op.b);
                auto *limit = ir.getInt64(op.literal);
                auto *test = op.opcode == RXVM_JIT_M_GT
                    ? ir.CreateICmpSGT(input, limit) : ir.CreateICmpSLT(input, limit);
                set_local_int(ir.CreateZExt(test, integer));
                break;
            }
            case RXVM_JIT_M_UNLINK:
                unlink(op.a);
                break;
            case RXVM_JIT_M_BRFALSE: {
                auto *next = code.add_block("branch.hot");
                auto *fallthrough = side ? side : exit_block(
                    "branch.cold", RXVM_JIT_EXIT_RESUME, op.c, i + 1);
                ir.CreateCondBr(ir.CreateIsNull(local_int(op.a)), next, fallthrough);
                ir.SetInsertPoint(next);
                break;
            }
        }
    };

    llvm::BasicBlock *side_entry = nullptr;
    llvm::SmallVector<LocalBinding, 8> side_bindings;
    for (uint32_t i = 0; i < method.count; ++i) {
        llvm::BasicBlock *fallthrough = nullptr;
        if (method.side_count && i == method.side_branch) {
            side_entry = fallthrough = code.add_block("branch.side");
            side_bindings = deferred;
        }
        lower_op(method.ops[i], i, defer_bindings, fallthrough);
    }
    const auto main_count = static_cast<uint32_t>(method.count);
    ir.CreateBr(exit_block("return", RXVM_JIT_EXIT_RESUME, region.exit_pc, main_count));

    if (side_entry) {
        ir.SetInsertPoint(side_entry);
        // Only the bindings live at the selected BRF reach this path. The
        // side operations start with the actual frame materialized.
        deferred = std::move(side_bindings);
        materialize_bindings();
        deferred.clear();
        for (uint32_t i = 0; i < method.side_count; ++i) {
            lower_op(method.side_ops[i], main_count + i, false, nullptr);
        }
        ir.CreateBr(exit_block("side.resume", RXVM_JIT_EXIT_RESUME, method.side_resume_pc,
                               main_count + static_cast<uint32_t>(method.side_count)));
    }
    return code.entry;
}

bool valid_method_op(const rxvm_jit_method &method, const rxvm_jit_method_op &op, size_t next) {
    if (op.pc >= next || op.a > method.max_reg) return false;
    auto valid_attribute = [&]() {
        return op.literal > 0 && static_cast<uint64_t>(op.literal) <= method.max_attr;
    };
    switch (op.opcode) {
        case RXVM_JIT_M_LOAD:
            break;
        case RXVM_JIT_M_LINKATTR:
            if (op.a == method.receiver_reg || op.b != method.receiver_reg ||
                !valid_attribute() || op.literal > INT_MAX) return false;
            break;
        case RXVM_JIT_M_ADD:
            if (op.b > method.max_reg || op.c > method.max_reg) return false;
            break;
        case RXVM_JIT_M_UNLINK2:
            if (op.b > method.max_reg || op.b == method.receiver_reg) return false;
            [[fallthrough]];
        case RXVM_JIT_M_UNLINK:
            if (op.a == method.receiver_reg) return false;
            break;
        case RXVM_JIT_M_SETATTR:
            if (op.a != method.receiver_reg || op.b > method.max_reg ||
                !valid_attribute()) return false;
            break;
        case RXVM_JIT_M_GT:
        case RXVM_JIT_M_LT:
            if (op.b > method.max_reg) return false;
            break;
        case RXVM_JIT_M_BRFALSE:
            // BRF uses an opcode word and two operand words. Its hot
            // target must skip the original forward fallthrough.
            if (op.b != next || next - op.pc <= 3 || op.c != op.pc + 3) return false;
            break;
        default:
            return false;
    }
    return true;
}

bool valid_method(const rxvm_jit_region &region) {
    if (!region.method) return false;
    const auto &method = *region.method;
    if (!method.count || method.count > sizeof(method.ops) / sizeof(method.ops[0]) ||
        method.receiver_reg > method.max_reg || method.ops[0].pc != region.header_pc) {
        return false;
    }

    for (size_t i = 0; i < method.count; ++i) {
        const size_t next = i + 1 < method.count ? method.ops[i + 1].pc : region.exit_pc;
        if (!valid_method_op(method, method.ops[i], next)) return false;
    }
    if (!method.side_count) return true;
    constexpr rxvm_jit_method_opcode side_shape[] = {
        RXVM_JIT_M_LOAD, RXVM_JIT_M_SETATTR, RXVM_JIT_M_LINKATTR, RXVM_JIT_M_LOAD
    };
    constexpr size_t widths[] = {3, 4, 4, 3};
    if (method.side_branch >= method.count ||
        method.side_count != sizeof(side_shape) / sizeof(side_shape[0]) ||
        method.side_count > sizeof(method.side_ops) / sizeof(method.side_ops[0])) {
        return false;
    }

    const auto &branch = method.ops[method.side_branch];
    if (branch.opcode != RXVM_JIT_M_BRFALSE || method.side_ops[0].pc != branch.c ||
        method.side_resume_pc >= branch.b) {
        return false;
    }
    for (size_t i = 0; i < method.side_count; ++i) {
        const auto &op = method.side_ops[i];
        const size_t next = i + 1 < method.side_count ? method.side_ops[i + 1].pc : method.side_resume_pc;
        if (op.opcode != side_shape[i] || !valid_method_op(method, op, next) ||
            next - op.pc != widths[i]) {
            return false;
        }
    }
    return true;
}

void lower_caller_loop(llvm::Module &module, const rxvm_jit_region &region) {
    const auto &caller = *region.caller;
    RegionIR code(module);
    auto &ir = code.ir;
    auto *integer = ir.getInt64Ty();
    auto *pending_type = ir.getIntNTy(sizeof(sig_atomic_t) * CHAR_BIT);

    ir.SetInsertPoint(code.add_block("entry"));
    auto *locals = ir.CreateLoad(
        code.pointer, code.state_field(offsetof(rxvm_jit_state, locals)), "locals");
    auto *pending = caller.test_poll ? code.poll : ir.CreateLoad(
        code.pointer, code.state_field(offsetof(rxvm_jit_state, pending)), "pending");
    auto *exit_pc_slot = code.state_field(offsetof(rxvm_jit_state, exit_pc));
    auto *completed_slot = code.state_field(offsetof(rxvm_jit_state, completed));
    auto *iterations_slot = code.state_field(offsetof(rxvm_jit_state, iterations));

    auto exit_block = [&](const char *name, rxvm_jit_exit reason, size_t pc, llvm::Value *completed) {
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *block = code.add_block(name);
        ir.SetInsertPoint(block);
        ir.CreateStore(llvm::ConstantInt::get(code.word, pc), exit_pc_slot);
        ir.CreateStore(completed, completed_slot);
        ir.CreateStore(ir.getInt64(0), iterations_slot);
        ir.CreateRet(ir.getInt32(reason));
        return block;
    };
    auto guard = [&](size_t pc, llvm::Value *completed, llvm::Value *condition) {
        auto *failure = exit_block("opcode.guard", RXVM_JIT_EXIT_GUARD, pc, completed);
        auto *success = code.add_block("guard.passed");
        ir.CreateCondBr(condition, success, failure);
        ir.SetInsertPoint(success);
    };
    auto poll = [&](size_t pc, llvm::Value *completed) {
        auto *interrupted = exit_block("interrupt", RXVM_JIT_EXIT_INTERRUPT, pc, completed);
        if (caller.test_poll) {
            code.poll_before(pc, interrupted);
            return;
        }
        auto *waiting = ir.CreateLoad(pending_type, pending, "waiting");
        waiting->setAlignment(llvm::Align(alignof(sig_atomic_t)));
        waiting->setAtomic(llvm::AtomicOrdering::Monotonic);
        waiting->setVolatile(true);
        auto *execute = code.add_block("execute");
        ir.CreateCondBr(ir.CreateIsNotNull(waiting), interrupted, execute);
        ir.SetInsertPoint(execute);
    };
    auto local_slot = [&](size_t index) {
        return ir.CreateGEP(code.pointer, locals, llvm::ConstantInt::get(code.word, index));
    };
    auto local = [&](size_t index) {
        return ir.CreateLoad(code.pointer, local_slot(index));
    };
    auto field = [&](llvm::Value *value, size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), value, offset);
    };
    auto int_field = [&](llvm::Value *value) {
        return field(value, caller.int_offset);
    };
    auto read_int = [&](size_t index) {
        return ir.CreateLoad(integer, int_field(local(index)));
    };
    auto writable_int = [&](llvm::Value *cell) {
        auto *reference = ir.CreateLoad(code.pointer, field(cell, caller.reference_payload_offset));
        auto *native = ir.CreateLoad(code.pointer, field(cell, caller.native_ops_offset));
        return ir.CreateAnd(ir.CreateIsNull(reference), ir.CreateIsNull(native));
    };
    auto checked_add = [&](llvm::Value *base, int64_t step) {
        return ir.CreateBinaryIntrinsic(llvm::Intrinsic::sadd_with_overflow, base, ir.getInt64(step));
    };
    auto advance = [&](llvm::Value *completed) {
        return ir.CreateAdd(completed, ir.getInt32(1));
    };

    auto *ready = ir.CreateAnd(ir.CreateIsNotNull(locals), ir.CreateIsNotNull(pending));
    guard(region.header_pc, ir.getInt32(0), ready);

    // Original BRF on the real callee's returned integer. A false result
    // skips the IADD, including its dispatch-boundary poll.
    poll(region.header_pc, ir.getInt32(0));
    auto *result = read_int(caller.result_reg);
    auto *count = code.add_block("count.iadd");
    auto *latch = code.add_block("index.bctp");
    auto *skip_count = ir.GetInsertBlock();
    ir.CreateCondBr(ir.CreateIsNotNull(result), count, latch);

    ir.SetInsertPoint(count);
    poll(caller.count_pc, ir.getInt32(1));
    auto *counter = local(caller.count_reg);
    auto *sum = checked_add(ir.CreateLoad(integer, int_field(counter)), caller.count_step);
    auto *count_fits = ir.CreateNot(ir.CreateExtractValue(sum, 1));
    guard(caller.count_pc, ir.getInt32(1), ir.CreateAnd(count_fits, writable_int(counter)));
    ir.CreateStore(ir.CreateExtractValue(sum, 0), int_field(counter));
    auto *counted = ir.GetInsertBlock();
    ir.CreateBr(latch);

    ir.SetInsertPoint(latch);
    auto *completed = ir.CreatePHI(ir.getInt32Ty(), 2, "after.result.branch");
    completed->addIncoming(ir.getInt32(1), skip_count);
    completed->addIncoming(ir.getInt32(2), counted);
    poll(region.latch_pc, completed);
    auto *index = local(region.iv_reg);
    auto *next_index = checked_add(ir.CreateLoad(integer, int_field(index)), 1);
    guard(region.latch_pc, completed, ir.CreateNot(ir.CreateExtractValue(next_index, 1)));
    // BCTP performs a checked raw integer write and selects the loop head.
    ir.CreateStore(ir.CreateExtractValue(next_index, 0), int_field(index));
    llvm::Value *retired = advance(completed);

    poll(caller.loop_head_pc, retired);
    auto *iv = read_int(region.iv_reg);
    auto *bound = read_int(region.bound_reg);
    auto *beyond = ir.CreateICmpSGT(iv, bound);
    auto *test = local(region.condition_reg);
    guard(caller.loop_head_pc, retired, writable_int(test));
    ir.CreateStore(ir.CreateZExt(beyond, integer), int_field(test));
    retired = advance(retired);

    poll(region.branch_pc, retired);
    auto *exit_taken = ir.CreateIsNotNull(read_int(region.condition_reg));
    retired = advance(retired);
    auto *done = exit_block("loop.complete", RXVM_JIT_EXIT_RESUME, region.taken_pc, retired);
    auto *attribute = code.add_block("minlinkattr1");
    ir.CreateCondBr(exit_taken, done, attribute);

    ir.SetInsertPoint(attribute);
    poll(region.attribute_pc, retired);
    // Fetch the current owner and index after earlier writes. Registers can
    // be bound to the same value, so an entry-time snapshot would be stale.
    auto *offset_index = checked_add(read_int(region.iv_reg), region.offset);
    auto *one_based = ir.CreateExtractValue(offset_index, 0);
    auto *object = local(region.object_reg);
    auto *count_word = ir.CreateLoad(code.word, field(object, caller.attribute_count_offset));
    auto *attribute_count = ir.CreateZExtOrTrunc(count_word, integer);
    auto *attribute_table = ir.CreateLoad(code.pointer, field(object, caller.attributes_offset));
    auto *range = ir.CreateAnd(ir.CreateICmpSGT(one_based, ir.getInt64(0)),
                               ir.CreateICmpULE(one_based, attribute_count));
    auto *fits = ir.CreateAnd(ir.CreateNot(ir.CreateExtractValue(offset_index, 1)), range);
    guard(region.attribute_pc, retired, ir.CreateAnd(fits, ir.CreateIsNotNull(attribute_table)));
    auto *slot = ir.CreateGEP(code.pointer, attribute_table, ir.CreateSub(one_based, ir.getInt64(1)));
    auto *selected = ir.CreateLoad(code.pointer, slot, "live.attribute");
    guard(region.attribute_pc, retired, ir.CreateIsNotNull(selected));
    ir.CreateStore(selected, local_slot(region.destination_reg));
    ir.CreateBr(exit_block("resume.mkref", RXVM_JIT_EXIT_RESUME, region.exit_pc, advance(retired)));
}

bool valid_caller(const rxvm_jit_region &region) {
    if (!region.caller) return false;
    const auto &caller = *region.caller;
    if (caller.count_step <= 0 ||
        !(caller.loop_head_pc < region.branch_pc && region.branch_pc < region.attribute_pc &&
          region.attribute_pc < region.exit_pc && region.exit_pc <= caller.call_pc &&
          caller.call_pc < region.header_pc && region.header_pc < caller.count_pc &&
          caller.count_pc < region.latch_pc && region.latch_pc < region.taken_pc))
        return false;
    if (region.branch_pc - caller.loop_head_pc != 4 ||
        region.attribute_pc - region.branch_pc != 3 || region.exit_pc - region.attribute_pc != 5 ||
        region.header_pc - caller.call_pc != 4 || caller.count_pc - region.header_pc != 3 ||
        region.latch_pc - caller.count_pc != 4 || region.taken_pc - region.latch_pc != 3)
        return false;
    const size_t registers[] = {
        caller.result_reg, caller.count_reg, region.iv_reg, region.condition_reg,
        region.bound_reg, region.object_reg, region.destination_reg
    };
    for (size_t index : registers)
        if (index > caller.max_reg) return false;
    return true;
}

bool graph_acyclic_between_polls(const llvm::Function &function,
                                const llvm::BasicBlock *poll) {
    llvm::SmallPtrSet<const llvm::BasicBlock *, 32> active, checked;
    auto visit = [&](auto &&self, const llvm::BasicBlock *block) -> bool {
        if (block == poll || checked.contains(block)) return true;
        if (!active.insert(block).second) return false;
        for (auto *next : llvm::successors(block))
            if (!self(self, next)) return false;
        active.erase(block);
        checked.insert(block);
        return true;
    };
    if (!visit(visit, &function.getEntryBlock())) return false;
    if (poll)
        for (auto *next : llvm::successors(poll))
            if (!visit(visit, next)) return false;
    return true;
}

#include "rxvm_jit_sweep_orc.inc"
#include "rxvm_jit_sweep_direct_orc.inc"

rxvm_jit_region fused_method_region(const rxvm_jit_region &region) {
    rxvm_jit_region method{};
    method.kind = RXVM_JIT_METHOD_TRACE;
    method.header_pc = region.fused->callee_body_pc;
    method.exit_pc = region.fused->callee_ret_pc;
    method.method = region.method;
    return method;
}

bool valid_fused(const rxvm_jit_region &region) {
    if (!region.fused || !region.method || !region.caller) return false;
    const auto &fused = *region.fused;
    const auto &caller = *region.caller;
    rxvm_jit_region tail = region;
    tail.header_pc = fused.return_pc;
    if (region.header_pc != caller.loop_head_pc || !valid_caller(tail) ||
        caller.call_pc - region.exit_pc != 13 ||
        fused.unlink_selected_pc != region.exit_pc + 3 ||
        fused.unlink_argument_pc != fused.unlink_selected_pc + 2 ||
        fused.linkref_pc != fused.unlink_argument_pc + 2 ||
        fused.settype_pc != fused.linkref_pc + 3 ||
        fused.callee_numeric_pc <= fused.callee_entry_pc ||
        fused.callee_numeric_pc - fused.callee_entry_pc != 2 ||
        fused.callee_body_pc <= fused.callee_numeric_pc ||
        fused.callee_body_pc - fused.callee_numeric_pc != 4 ||
        fused.mkref_reg > caller.max_reg || fused.argument_reg > caller.max_reg ||
        fused.callee_return_reg >= fused.callee_locals ||
        fused.test_poll != region.method->test_poll ||
        !fused.max_unpolled || region.method->side_count)
        return false;
    if (fused.sweep_direct && (!fused.sweep || fused.direct_value_size != sizeof(value)))
        return false;
    return valid_method(fused_method_region(region)) && (!fused.sweep || valid_sweep(region));
}

bool lower_fused_loop(llvm::Module &module, const rxvm_jit_region &region) {
    const auto &fused = *region.fused;
    const auto &caller = *region.caller;
    auto *body = fused.sweep ? SweepIR(module, region).lower()
        : lower_method_trace(module, fused_method_region(region), !fused.header_poll, true);
    body->addFnAttr(llvm::Attribute::AlwaysInline);

    RegionIR code(module);
    auto &ir = code.ir;
    auto *integer = ir.getInt64Ty();
    auto *pending_type = ir.getIntNTy(sizeof(sig_atomic_t) * CHAR_BIT);
    auto word = [&](size_t n) { return llvm::ConstantInt::get(code.word, n); };
    auto load_pointer = [&](size_t offset) {
        return ir.CreateLoad(code.pointer, code.state_field(offset));
    };
    auto field = [&](llvm::Value *value, size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), value, offset);
    };
    auto slot = [&](llvm::Value *table, size_t index) {
        return ir.CreateGEP(code.pointer, table, word(index));
    };

    ir.SetInsertPoint(code.add_block("entry"));
    llvm::Value *child = code.state;
    if (!fused.sweep) {
        auto *storage = ir.CreateAlloca(ir.getInt8Ty(), word(sizeof(rxvm_jit_state)), "method.state");
        storage->setAlignment(llvm::Align(alignof(rxvm_jit_state)));
        child = storage;
    }
    auto *locals = load_pointer(offsetof(rxvm_jit_state, locals));
    auto *base = load_pointer(offsetof(rxvm_jit_state, base_locals));
    auto *pending = load_pointer(offsetof(rxvm_jit_state, pending));
    auto *step = load_pointer(offsetof(rxvm_jit_state, fused_step));
    auto *opaque = load_pointer(offsetof(rxvm_jit_state, fused_opaque));
    auto *step_type = llvm::FunctionType::get(ir.getInt32Ty(),
        {code.pointer, code.pointer, ir.getInt32Ty(), code.word}, false);
    auto *first = ir.GetInsertBlock();
    auto *header = code.add_block("ball.header");

    llvm::Value *retired = ir.getInt64(0);
    llvm::Value *trips = ir.getInt64(0);
    auto exit_block = [&](const char *name, llvm::Value *reason, llvm::Value *pc, llvm::Value *depth,
                          llvm::Value *total) {
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *block = code.add_block(name);
        ir.SetInsertPoint(block);
        ir.CreateStore(pc, code.state_field(offsetof(rxvm_jit_state, exit_pc)));
        ir.CreateStore(trips, code.state_field(offsetof(rxvm_jit_state, iterations)));
        ir.CreateStore(total, code.state_field(offsetof(rxvm_jit_state, fused_retired)));
        ir.CreateStore(depth, code.state_field(offsetof(rxvm_jit_state, fused_in_callee)));
        ir.CreateRet(reason);
        return block;
    };
    auto stop = [&](const char *name, rxvm_jit_exit reason, size_t pc, bool in_callee) {
        return exit_block(name, ir.getInt32(reason), word(pc), ir.getInt32(in_callee), retired);
    };
    auto *ready = ir.CreateAnd(ir.CreateAnd(ir.CreateIsNotNull(locals), ir.CreateIsNotNull(base)),
        ir.CreateAnd(ir.CreateIsNotNull(fused.test_poll ? code.poll : pending),
                     ir.CreateIsNotNull(step)));
    ir.CreateCondBr(ready, header, stop("entry.guard", RXVM_JIT_EXIT_GUARD, region.header_pc, false));
    ir.SetInsertPoint(header);
    auto *raw_retired = ir.CreatePHI(integer, 2, "retired");
    raw_retired->addIncoming(retired, first);
    retired = raw_retired;
    auto *raw_trips = ir.CreatePHI(integer, 2, "trips");
    raw_trips->addIncoming(trips, first);
    trips = raw_trips;

    auto poll = [&](size_t pc, bool in_callee) {
        if (fused.header_poll && pc != region.header_pc) {
            // Only the async test can rendezvous just after the checked poll.
            // Deliberately ignore the pending result at that boundary.
            if (fused.test_poll && pc == region.branch_pc && !in_callee)
                ir.CreateCall(code.poll_type, code.poll, {code.opaque, word(pc)});
            return;
        }
        auto *interrupted = stop("interrupt", RXVM_JIT_EXIT_INTERRUPT, pc, in_callee);
        if (fused.test_poll) {
            code.poll_before(pc, interrupted);
        } else {
            auto *waiting = ir.CreateLoad(pending_type, pending, "waiting");
            waiting->setAlignment(llvm::Align(alignof(sig_atomic_t)));
            waiting->setAtomic(fused.sweep ? llvm::AtomicOrdering::Acquire
                                          : llvm::AtomicOrdering::Monotonic);
            waiting->setVolatile(true);
            auto *execute = code.add_block("execute");
            ir.CreateCondBr(ir.CreateIsNotNull(waiting), interrupted, execute);
            ir.SetInsertPoint(execute);
        }
    };
    auto guard = [&](llvm::Value *ok, size_t pc, bool in_callee = false) {
        auto *success = code.add_block("guard.passed");
        ir.CreateCondBr(ok, success, stop("opcode.guard", RXVM_JIT_EXIT_GUARD, pc, in_callee));
        ir.SetInsertPoint(success);
    };
    auto retire = [&]() { retired = ir.CreateAdd(retired, ir.getInt64(1)); };
    auto step_after_poll = [&](rxvm_jit_fused_step op, size_t pc, bool in_callee) {
        auto *done = ir.CreateCall(step_type, step, {opaque, code.state, ir.getInt32(op), word(pc)});
        guard(ir.CreateIsNotNull(done), pc, in_callee);
    };
    auto helper = [&](rxvm_jit_fused_step op, size_t pc, bool in_callee) {
        poll(pc, in_callee);
        step_after_poll(op, pc, in_callee);
        retire();
    };
    auto direct_or_helper = [&](rxvm_jit_fused_step op, size_t pc, bool in_callee,
                                size_t hits, size_t misses, auto emit_direct) {
        poll(pc, in_callee);
        auto *fallback = code.add_block("direct.fallback");
        auto *completed = code.add_block("direct.completed");
        SweepDirectIR direct(code, fused.profile_fast_paths != 0, fallback);
        emit_direct(direct);
        direct.count(hits);
        ir.CreateBr(completed);
        ir.SetInsertPoint(fallback);
        direct.count(misses);
        step_after_poll(op, pc, in_callee);
        ir.CreateBr(completed);
        ir.SetInsertPoint(completed);
        retire();
    };
    auto local = [&](size_t index) { return ir.CreateLoad(code.pointer, slot(locals, index)); };
    auto int_field = [&](llvm::Value *cell) { return field(cell, caller.int_offset); };
    auto read_int = [&](size_t index) { return ir.CreateLoad(integer, int_field(local(index))); };
    auto writable_int = [&](llvm::Value *cell) {
        auto *reference = ir.CreateLoad(code.pointer, field(cell, caller.reference_payload_offset));
        auto *native = ir.CreateLoad(code.pointer, field(cell, caller.native_ops_offset));
        return ir.CreateAnd(ir.CreateIsNull(reference), ir.CreateIsNull(native));
    };
    auto checked_add = [&](llvm::Value *left, int64_t right) {
        return ir.CreateBinaryIntrinsic(llvm::Intrinsic::sadd_with_overflow, left, ir.getInt64(right));
    };
    auto unlink = [&](size_t pc, size_t index) {
        poll(pc, false);
        auto *value = ir.CreateLoad(code.pointer, slot(base, index));
        ir.CreateStore(value, slot(locals, index));
        retire();
    };

    poll(region.header_pc, false);
    auto *beyond = ir.CreateICmpSGT(read_int(region.iv_reg), read_int(region.bound_reg));
    auto *condition = local(region.condition_reg);
    guard(writable_int(condition), region.header_pc);
    ir.CreateStore(ir.CreateZExt(beyond, integer), int_field(condition));
    retire();

    poll(region.branch_pc, false);
    auto *leave = ir.CreateIsNotNull(read_int(region.condition_reg));
    retire();
    auto *attribute = code.add_block("minlinkattr1");
    ir.CreateCondBr(leave, stop("loop.complete", RXVM_JIT_EXIT_RESUME, region.taken_pc, false),
                    attribute);
    ir.SetInsertPoint(attribute);
    poll(region.attribute_pc, false);
    auto *offset = checked_add(read_int(region.iv_reg), region.offset);
    auto *one_based = ir.CreateExtractValue(offset, 0);
    auto *object = local(region.object_reg);
    auto *count = ir.CreateLoad(code.word, field(object, caller.attribute_count_offset));
    auto *array = ir.CreateLoad(code.pointer, field(object, caller.attributes_offset));
    auto *range = ir.CreateAnd(ir.CreateICmpSGT(one_based, ir.getInt64(0)),
        ir.CreateICmpULE(one_based, ir.CreateZExtOrTrunc(count, integer)));
    auto *fits = ir.CreateAnd(ir.CreateNot(ir.CreateExtractValue(offset, 1)), range);
    guard(ir.CreateAnd(fits, ir.CreateIsNotNull(array)), region.attribute_pc);
    auto *index = ir.CreateSub(one_based, ir.getInt64(1));
    auto *selected = ir.CreateLoad(code.pointer, ir.CreateGEP(code.pointer, array, index));
    guard(ir.CreateIsNotNull(selected), region.attribute_pc);
    ir.CreateStore(selected, slot(locals, region.destination_reg));
    retire();

    if (fused.sweep_direct & RXVM_JIT_SWEEP_DIRECT_MKREF) {
        direct_or_helper(RXVM_JIT_FUSED_MKREF, region.exit_pc, false,
                offsetof(rxvm_jit_state, fused_direct_mkref),
                offsetof(rxvm_jit_state, fused_direct_mkref_fallback), [&](SweepDirectIR &direct) {
            auto *object_base = ir.CreateLoad(code.pointer, slot(base, region.object_reg));
            auto *destination_base = ir.CreateLoad(code.pointer, slot(base, fused.mkref_reg));
            auto *lifetimes = load_pointer(
                offsetof(rxvm_jit_state, fused_caller_reference_lifetimes));
            direct.bind_reference(object, object_base, index, selected, local(fused.mkref_reg),
                                  destination_base, region.destination_reg, lifetimes);
        });
    } else {
        helper(RXVM_JIT_FUSED_MKREF, region.exit_pc, false);
    }
    unlink(fused.unlink_selected_pc, region.destination_reg);
    unlink(fused.unlink_argument_pc, fused.argument_reg);
    helper(RXVM_JIT_FUSED_LINKREF, fused.linkref_pc, false);
    poll(fused.settype_pc, false);
    auto *status = field(local(fused.argument_reg), fused.status_offset);
    auto *flags = ir.CreateLoad(ir.getInt32Ty(), status);
    ir.CreateStore(ir.CreateOr(ir.CreateAnd(flags, ir.getInt32(fused.type_preserve)),
                               ir.getInt32(fused.type_flags)), status);
    retire();

    helper(RXVM_JIT_FUSED_CALL, caller.call_pc, false);
    helper(RXVM_JIT_FUSED_ASSERT, fused.callee_entry_pc, true);
    helper(RXVM_JIT_FUSED_NUMSCI, fused.callee_numeric_pc, true);
    auto child_field = [&](size_t offset) { return field(child, offset); };
    if (!fused.sweep) {
        ir.CreateStore(load_pointer(offsetof(rxvm_jit_state, fused_locals)),
                       child_field(offsetof(rxvm_jit_state, locals)));
        ir.CreateStore(load_pointer(offsetof(rxvm_jit_state, fused_base_locals)),
                       child_field(offsetof(rxvm_jit_state, base_locals)));
        ir.CreateStore(load_pointer(offsetof(rxvm_jit_state, fused_attributes)),
                       child_field(offsetof(rxvm_jit_state, attributes)));
        ir.CreateStore(pending, child_field(offsetof(rxvm_jit_state, pending)));
    }
    auto *outcome = ir.CreateCall(body, {child, code.poll, code.opaque});
    auto *pc = ir.CreateLoad(code.word, child_field(offsetof(rxvm_jit_state, exit_pc)));
    auto *completed = ir.CreateLoad(ir.getInt32Ty(), child_field(offsetof(rxvm_jit_state, completed)));
    auto *body_retired = ir.CreateAdd(retired, ir.CreateZExt(completed, integer));
    auto *returned = ir.CreateAnd(ir.CreateICmpEQ(pc, word(fused.callee_ret_pc)),
                                  ir.CreateICmpEQ(outcome, ir.getInt32(RXVM_JIT_EXIT_RESUME)));
    auto *ret = code.add_block("callee.ret");
    llvm::Value *depth = ir.getInt32(1);
    if (fused.sweep)
        depth = ir.CreateLoad(ir.getInt32Ty(), child_field(offsetof(rxvm_jit_state, fused_in_callee)));
    ir.CreateCondBr(returned, ret, exit_block("callee.exit", outcome, pc, depth, body_retired));
    ir.SetInsertPoint(ret);
    retired = fused.sweep ? body_retired : ir.CreateAdd(retired, ir.getInt64(region.method->count));
    if (fused.sweep_direct & RXVM_JIT_SWEEP_DIRECT_RET) {
        direct_or_helper(RXVM_JIT_FUSED_RET, fused.callee_ret_pc, true,
                offsetof(rxvm_jit_state, fused_direct_ret),
                offsetof(rxvm_jit_state, fused_direct_ret_fallback), [&](SweepDirectIR &direct) {
            auto *callee_locals = load_pointer(offsetof(rxvm_jit_state, fused_locals));
            auto *callee_base = load_pointer(offsetof(rxvm_jit_state, fused_base_locals));
            auto *source = ir.CreateLoad(code.pointer, slot(callee_locals, fused.callee_return_reg));
            auto *source_base = ir.CreateLoad(code.pointer, slot(callee_base, fused.callee_return_reg));
            // CALL captured this result binding. The callee can write its
            // value through an alias, but it cannot rebind the caller slot.
            auto *result = direct.copy_scalar_return(source, source_base, local(caller.result_reg));
            direct.record_ball(result);
            auto *depth = load_pointer(offsetof(rxvm_jit_state, fused_active_depth));
            ir.CreateStore(ir.getInt32(0), depth);
        });
    } else {
        helper(RXVM_JIT_FUSED_RET, fused.callee_ret_pc, true);
    }
    trips = ir.CreateAdd(trips, ir.getInt64(1));

    poll(fused.return_pc, false);
    auto *has_result = ir.CreateIsNotNull(read_int(caller.result_reg));
    retire();
    auto *skip_count_pc = ir.GetInsertBlock();
    auto *skip_count_retired = retired;
    auto *increment = code.add_block("count.iadd");
    auto *latch = code.add_block("loop.latch");
    ir.CreateCondBr(has_result, increment, latch);
    ir.SetInsertPoint(increment);
    poll(caller.count_pc, false);
    auto *counter = local(caller.count_reg);
    auto *sum = checked_add(ir.CreateLoad(integer, int_field(counter)), caller.count_step);
    guard(ir.CreateAnd(ir.CreateNot(ir.CreateExtractValue(sum, 1)), writable_int(counter)),
          caller.count_pc);
    ir.CreateStore(ir.CreateExtractValue(sum, 0), int_field(counter));
    retire();
    auto *counted = ir.GetInsertBlock();
    ir.CreateBr(latch);
    ir.SetInsertPoint(latch);
    auto *merged_retired = ir.CreatePHI(integer, 2, "after.result.branch");
    merged_retired->addIncoming(skip_count_retired, skip_count_pc);
    merged_retired->addIncoming(retired, counted);
    retired = merged_retired;

    poll(region.latch_pc, false);
    auto *iv = local(region.iv_reg);
    auto *next = checked_add(ir.CreateLoad(integer, int_field(iv)), 1);
    guard(ir.CreateNot(ir.CreateExtractValue(next, 1)), region.latch_pc);
    ir.CreateStore(ir.CreateExtractValue(next, 0), int_field(iv));
    retire();
    raw_retired->addIncoming(retired, ir.GetInsertBlock());
    raw_trips->addIncoming(trips, ir.GetInsertBlock());
    ir.CreateBr(header);
    return graph_acyclic_between_polls(*body, nullptr) &&
           graph_acyclic_between_polls(*code.entry, header);
}

#include "rxvm_jit_general_orc.inc"

void optimize_module(llvm::Module &module, llvm::TargetMachine *target) {
    llvm::LoopAnalysisManager loops;
    llvm::FunctionAnalysisManager functions;
    llvm::CGSCCAnalysisManager sccs;
    llvm::ModuleAnalysisManager modules;
    llvm::PassBuilder passes(target);
    passes.registerModuleAnalyses(modules);
    passes.registerCGSCCAnalyses(sccs);
    passes.registerFunctionAnalyses(functions);
    passes.registerLoopAnalyses(loops);
    passes.crossRegisterProxies(loops, functions, sccs, modules);
    auto pipeline = passes.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O2);
    pipeline.run(module, modules);
}

bool native_target_ready() {
    static const bool ready = !llvm::InitializeNativeTarget() &&
                              !llvm::InitializeNativeTargetAsmPrinter();
    return ready;
}

bool valid_region(const rxvm_jit_region &region) {
    switch (region.kind) {
        case RXVM_JIT_SIGNAL_LOOP:
            return region.step > 0 && region.header_pc < region.branch_pc &&
                   region.branch_pc < region.signal_pc && region.signal_pc < region.latch_pc &&
                   region.latch_pc < region.exit_pc;
        case RXVM_JIT_ATTRIBUTE_PREFIX:
            return region.header_pc < region.branch_pc && region.branch_pc < region.attribute_pc &&
                   region.attribute_pc < region.exit_pc && region.exit_pc < region.latch_pc &&
                   region.latch_pc < region.taken_pc;
        case RXVM_JIT_METHOD_TRACE:
            return valid_method(region);
        case RXVM_JIT_CALLER_LOOP:
            return valid_caller(region);
        case RXVM_JIT_FUSED_LOOP:
            return valid_fused(region);
        case RXVM_JIT_GENERAL_LOOP:
            return region.recursive ? valid_recursive(region) : valid_general(region);
    }
    return false;
}

#ifdef CREXX_RXVM_JIT_ADJACENT_BACKEND
std::string scratch_path(const char *variable) {
    const char *path = std::getenv(variable);
    if (!path || !*path) return {};
    if (*path != '/') {
        llvm::errs() << variable << " requires an absolute scratch path\n";
        return {};
    }
    return path;
}

void dump_object(llvm::StringRef path, llvm::StringRef bytes) {
    std::error_code error;
    llvm::raw_fd_ostream out(path, error, llvm::sys::fs::CD_CreateNew);
    if (!error) {
        out << bytes;
        out.close();
        error = out.error();
        out.clear_error();
    }
    if (error && error != std::errc::file_exists)
        llvm::errs() << "RXVM JIT object " << path << ": " << error.message() << '\n';
}

struct NativeProcedureRange {
    uint64_t start, size;
    std::string name;
};

using NativeProcedureRanges = llvm::SmallVector<NativeProcedureRange,
                                                RXVM_JIT_RECURSIVE_MAX_PROCEDURES>;

struct RecursiveCodeRanges {
    uint64_t wrapper_offset = 0, text_size = 0;
    NativeProcedureRanges object, linked;
};

llvm::StringRef unprefixed_symbol_name(llvm::StringRef name, char prefix) {
    if (prefix && !name.consume_front(llvm::StringRef(&prefix, 1))) return {};
    return name;
}

bool recursive_code_symbol(llvm::StringRef name) {
    return name.starts_with("rxvm_procedure_") || name.starts_with("rxvm_stack_");
}

uint64_t native_symbol_extent(llvm::MemoryBufferRef bytes, llvm::StringRef entry,
                              char prefix, RecursiveCodeRanges *procedures) {
    auto object = llvm::object::ObjectFile::createObjectFile(bytes);
    if (!object) {
        llvm::consumeError(object.takeError());
        return 0;
    }

    const auto symbols = llvm::object::computeSymbolSizes(**object);
    for (const auto &[symbol, size] : symbols) {
        auto name = symbol.getName();
        if (!name) {
            llvm::consumeError(name.takeError());
            continue;
        }
        if (*name != entry) continue;

        auto section = symbol.getSection();
        if (!section) {
            llvm::consumeError(section.takeError());
            return 0;
        }
        if (*section == (*object)->section_end() || !(**section).isText()) return 0;
        auto start = symbol.getAddress();
        if (!start) {
            llvm::consumeError(start.takeError());
            return 0;
        }
        const uint64_t base = (**section).getAddress();
        const uint64_t extent = (**section).getSize();
        if (*start < base || *start - base >= extent || size > extent - (*start - base)) return 0;
        if (procedures && (*object)->isELF()) {
            procedures->wrapper_offset = *start - base;
            procedures->text_size = extent;
            for (const auto &[member, member_size] : symbols) {
                auto member_name = member.getName();
                if (!member_name) {
                    llvm::consumeError(member_name.takeError());
                    continue;
                }
                const auto name = unprefixed_symbol_name(*member_name, prefix);
                if (!recursive_code_symbol(name) || !member_size) continue;
                auto member_section = member.getSection();
                if (!member_section) {
                    llvm::consumeError(member_section.takeError());
                    continue;
                }
                if (*member_section != *section) continue;
                auto member_start = member.getAddress();
                if (!member_start) {
                    llvm::consumeError(member_start.takeError());
                    continue;
                }
                if (*member_start >= base && *member_start - base < extent &&
                        member_size <= extent - (*member_start - base))
                    procedures->object.push_back({*member_start - base, member_size, name.str()});
            }
        }
        return size;
    }
    return 0;
}

void configure_object_capture(llvm::orc::LLJIT &jit, const rxvm_jit_region &region,
                              const std::shared_ptr<uint64_t> &size,
                              const std::shared_ptr<RecursiveCodeRanges> &procedures,
                              const rxvm_jit_object_request *request) {
    std::string dump_path;
    if (region.kind == RXVM_JIT_METHOD_TRACE || region.kind == RXVM_JIT_CALLER_LOOP ||
        region.kind == RXVM_JIT_FUSED_LOOP)
        dump_path = scratch_path("CREXX_RXVM_JIT_METHOD_OBJECT");
    else if (region.kind == RXVM_JIT_GENERAL_LOOP) {
        dump_path = scratch_path("CREXX_RXVM_JIT_GENERAL_OBJECT");
        const auto placeholder = dump_path.find("{pc}");
        if (placeholder != std::string::npos)
            dump_path.replace(placeholder, 4, std::to_string(region.header_pc));
    }
    std::string object_path = request ? request->output : "";
    if (dump_path.empty() && object_path.empty() && !size) return;

    const char prefix = jit.getDataLayout().getGlobalPrefix();
    std::string symbol = prefix ? std::string(1, prefix) + entry_symbol : entry_symbol;
    jit.getObjTransformLayer().setTransform(
        [dump_path = std::move(dump_path), object_path = std::move(object_path),
         symbol = std::move(symbol), size, prefix, procedures]
        (std::unique_ptr<llvm::MemoryBuffer> object)
            -> llvm::Expected<std::unique_ptr<llvm::MemoryBuffer>> {
            if (size) *size = native_symbol_extent(object->getMemBufferRef(), symbol, prefix, procedures.get());
            if (!dump_path.empty()) dump_object(dump_path, object->getBuffer());
            if (!object_path.empty()) {
                auto error = llvm::writeToOutput(object_path, [&](llvm::raw_ostream &out) {
                    out << object->getBuffer();
                    return llvm::Error::success();
                });
                if (error) return std::move(error);
            }
            return object;
        });
}

class RecursiveCodeMap final : public llvm::orc::LinkGraphLinkingLayer::Plugin {
public:
    RecursiveCodeMap(std::shared_ptr<RecursiveCodeRanges> ranges, char prefix)
        : ranges(std::move(ranges)), prefix(prefix) {}

    void modifyPassConfig(llvm::orc::MaterializationResponsibility &, llvm::jitlink::LinkGraph &,
                          llvm::jitlink::PassConfiguration &config) override {
        config.PostFixupPasses.push_back([this](llvm::jitlink::LinkGraph &graph) {
            const llvm::jitlink::Symbol *wrapper = nullptr;
            for (const auto *symbol : graph.defined_symbols()) {
                if (!symbol->hasName() || !symbol->getSize()) continue;
                const auto name = unprefixed_symbol_name(*symbol->getName(), prefix);
                if (name == entry_symbol) wrapper = symbol;
                if (recursive_code_symbol(name))
                    ranges->linked.push_back({symbol->getAddress().getValue(), symbol->getSize(), name.str()});
            }
            // ELF JITLink may keep the exported stack entry while dropping
            // private names. Recover missing names only in the surviving,
            // unchanged wrapper text block.
            if (wrapper && wrapper->getOffset() == ranges->wrapper_offset &&
                    wrapper->getBlock().getSize() == ranges->text_size) {
                const uint64_t base = wrapper->getBlock().getAddress().getValue();
                for (const auto &procedure : ranges->object) {
                    const bool named = std::any_of(ranges->linked.begin(), ranges->linked.end(),
                        [&](const auto &linked) { return linked.name == procedure.name; });
                    if (!named && procedure.start <= UINT64_MAX - base)
                        ranges->linked.push_back({base + procedure.start, procedure.size, procedure.name});
                }
            }
            return llvm::Error::success();
        });
    }

    llvm::Error notifyFailed(llvm::orc::MaterializationResponsibility &) override {
        return llvm::Error::success();
    }

    llvm::Error notifyRemovingResources(llvm::orc::JITDylib &, llvm::orc::ResourceKey) override {
        return llvm::Error::success();
    }

    void notifyTransferringResources(llvm::orc::JITDylib &, llvm::orc::ResourceKey,
                                    llvm::orc::ResourceKey) override {}

private:
    std::shared_ptr<RecursiveCodeRanges> ranges;
    char prefix;
};

std::shared_ptr<RecursiveCodeRanges> capture_recursive_ranges(llvm::orc::LLJIT &jit) {
    auto *layer = llvm::dyn_cast<llvm::orc::ObjectLinkingLayer>(&jit.getObjLinkingLayer());
    if (!layer) return {};
    auto ranges = std::make_shared<RecursiveCodeRanges>();
    layer->addPlugin(std::make_shared<RecursiveCodeMap>(ranges, jit.getDataLayout().getGlobalPrefix()));
    return ranges;
}

void write_code_map(llvm::StringRef path, const rxvm_jit_region &region, uint64_t start,
                    uint64_t size, llvm::ArrayRef<NativeProcedureRange> procedures) {
    if (!size || size > UINT64_MAX - start) {
        llvm::errs() << "RXVM JIT code map: no code extent at canonical PC "
                     << region.header_pc << '\n';
        return;
    }

    const char *kind = "signal_loop";
    switch (region.kind) {
        case RXVM_JIT_SIGNAL_LOOP: break;
        case RXVM_JIT_ATTRIBUTE_PREFIX: kind = "attribute_prefix"; break;
        case RXVM_JIT_METHOD_TRACE: kind = "method"; break;
        case RXVM_JIT_CALLER_LOOP: kind = "caller"; break;
        case RXVM_JIT_FUSED_LOOP: kind = "fused"; break;
        case RXVM_JIT_GENERAL_LOOP: kind = "general"; break;
    }
    std::error_code error;
    llvm::raw_fd_ostream out(path, error, llvm::sys::fs::OF_Append);
    if (!error) {
        const auto pid = llvm::sys::Process::getProcessId();
        out << llvm::format_hex_no_prefix(start, 1) << ' '
            << llvm::format_hex_no_prefix(size, 1) << " rxvm_" << kind
            << "_pc_" << region.header_pc << "_pid_" << pid << '\n';
        for (const auto &procedure : procedures) {
            if (!procedure.start || procedure.size > UINT64_MAX - procedure.start) continue;
            out << llvm::format_hex_no_prefix(procedure.start, 1) << ' '
                << llvm::format_hex_no_prefix(procedure.size, 1) << ' ' << procedure.name
                << "_group_" << region.header_pc << "_pid_" << pid << '\n';
        }
        out.close();
        error = out.error();
        out.clear_error();
    }
    if (error) llvm::errs() << "RXVM JIT code map " << path << ": " << error.message() << '\n';
}
#endif

int compile_backend(const rxvm_jit_region *region, rxvm_jit_program *program,
                    int reusable, const rxvm_jit_object_request *object) {
    if (!region || !program || program->owner || program->entry ||
        !valid_region(*region) || !native_target_ready()) {
        return 0;
    }
    if ((object && (!reusable || !object->output)) ||
        (reusable && (region->kind != RXVM_JIT_GENERAL_LOOP || region->recursive ||
                      region->latch_pc != SIZE_MAX)))
        return 0;

    auto builder = llvm::orc::JITTargetMachineBuilder::detectHost();
    if (!builder) {
        llvm::consumeError(builder.takeError());
        return 0;
    }
    if (reusable) {
        // The OS loader validates the object format and architecture. The
        // generic CPU keeps emission within that architecture's baseline ISA.
        builder->setCPU("generic").setFeatures("")
            .setRelocationModel(llvm::Reloc::PIC_).setCodeModel(llvm::CodeModel::Small);
    }
    auto target = builder->createTargetMachine();
    if (!target) {
        llvm::consumeError(target.takeError());
        return 0;
    }
    auto jit = llvm::orc::LLJITBuilder()
                   .setJITTargetMachineBuilder(std::move(*builder))
                   .create();
    if (!jit) {
        llvm::consumeError(jit.takeError());
        return 0;
    }
    (*jit)->getExecutionSession().setErrorReporter(
        [](llvm::Error error) { llvm::consumeError(std::move(error)); });
#ifdef CREXX_RXVM_JIT_ADJACENT_BACKEND
    std::string map_path = scratch_path("CREXX_RXVM_JIT_CODE_MAP");
    auto code_size = map_path.empty() ? nullptr : std::make_shared<uint64_t>(0);
    auto procedures = code_size && region->recursive ? capture_recursive_ranges(**jit) : nullptr;
    configure_object_capture(**jit, *region, code_size, procedures, object);
#endif

    auto context = std::make_unique<llvm::LLVMContext>();
    auto module = std::make_unique<llvm::Module>("rxvm.hot_region", *context);
    module->setDataLayout((*jit)->getDataLayout());
    module->setTargetTriple((*jit)->getTargetTriple());
    if (object) {
        const llvm::StringRef bytes(reinterpret_cast<const char *>(&object->identity),
                                    sizeof(object->identity));
        auto *identity = llvm::ConstantDataArray::getString(*context, bytes, false);
        new llvm::GlobalVariable(*module, identity->getType(), true,
            llvm::GlobalValue::ExternalLinkage, identity, RXVM_JIT_OBJECT_IDENTITY_SYMBOL);
    }
    size_t stack_procedure = SIZE_MAX;
    switch (region->kind) {
        case RXVM_JIT_SIGNAL_LOOP:
            lower_signal_loop(*module, *region);
            break;
        case RXVM_JIT_ATTRIBUTE_PREFIX:
            lower_attribute_prefix(*module, *region);
            break;
        case RXVM_JIT_METHOD_TRACE:
            lower_method_trace(*module, *region);
            break;
        case RXVM_JIT_CALLER_LOOP:
            lower_caller_loop(*module, *region);
            break;
        case RXVM_JIT_FUSED_LOOP:
            if (!lower_fused_loop(*module, *region)) return 0;
            break;
        case RXVM_JIT_GENERAL_LOOP:
            if (region->recursive) stack_procedure = lower_recursive(*module, *region->recursive);
            else lower_general(*module, *region, reusable != 0);
            break;
    }
    if (llvm::verifyModule(*module)) {
        return 0;
    }
    optimize_module(*module, target->get());

    if (auto error = (*jit)->addIRModule(
            llvm::orc::ThreadSafeModule(std::move(module), std::move(context)))) {
        llvm::consumeError(std::move(error));
        return 0;
    }
    auto address = (*jit)->lookup(entry_symbol);
    if (!address) {
        llvm::consumeError(address.takeError());
        return 0;
    }
    if (!*address) {
        return 0;
    }
    if (stack_procedure != SIZE_MAX) {
        auto stack = (*jit)->lookup(stack_symbol(region->recursive->procedures[stack_procedure]));
        if (stack && *stack) {
            program->stack_entry = stack->toPtr<rxvm_jit_stack_entry_fn>();
            program->stack_procedure = stack_procedure;
        } else if (!stack) {
            llvm::consumeError(stack.takeError());
        }
    }
    program->entry = address->toPtr<rxvm_jit_entry_fn>();
    program->owner = jit->release();
#ifdef CREXX_RXVM_JIT_ADJACENT_BACKEND
    if (code_size) {
        llvm::ArrayRef<NativeProcedureRange> ranges;
        if (procedures) ranges = procedures->linked;
        write_code_map(map_path, *region, address->getValue(), *code_size, ranges);
    }
#endif
    return 1;
}

void dispose_backend(rxvm_jit_program *program) {
    if (program) {
        auto *jit = static_cast<llvm::orc::LLJIT *>(program->owner);
        *program = {};
        delete jit;
    }
}

#ifndef CREXX_RXVM_JIT_ADJACENT_BACKEND
void dump_object(llvm::StringRef path, llvm::StringRef bytes) {
    std::error_code error;
    llvm::raw_fd_ostream out(path, error, llvm::sys::fs::CD_CreateNew);
    if (!error) {
        out << bytes;
        out.close();
        error = out.error();
        out.clear_error();
    }
    if (error && error != std::errc::file_exists)
        llvm::errs() << "RXVM JIT object " << path << ": " << error.message() << '\n';
}
#endif

#include "../../../interpreter/jit/rxvm_jit_auto_orc.inc"

} // namespace

#ifdef CREXX_RXVM_JIT_ADJACENT_BACKEND
extern "C" __attribute__((visibility("default")))
const rxvm_auto_backend_v2 *rxvm_jit_get_auto_backend_v2() {
    static const rxvm_auto_backend_v2 auto_api = {
        sizeof(rxvm_auto_layout), sizeof(rxvm_auto_batch), sizeof(rxvm_auto_proc_desc),
        sizeof(rxvm_auto_inst), sizeof(rxvm_auto_runtime_abi), sizeof(rxvm_auto_aot_request),
        create_auto_session_impl, destroy_auto_session_impl,
        compile_auto_batch_impl, emit_aot_bundle_impl
    };
    return &auto_api;
}

extern "C" __attribute__((visibility("default")))
const rxvm_jit_backend_v10 *rxvm_jit_get_backend_v10() {
    static const rxvm_jit_backend_v10 api = {
        sizeof(rxvm_jit_region), sizeof(rxvm_jit_method), sizeof(rxvm_jit_state),
        sizeof(rxvm_jit_program), sizeof(rxvm_jit_general_node), sizeof(rxvm_jit_general_frame),
        sizeof(rxvm_jit_recursive), sizeof(rxvm_jit_recursive_procedure),
        sizeof(rxvm_jit_recursive_node_counts),
        compile_backend, dispose_backend
    };
    return &api;
}
#else
extern "C" int rxvm_jit_compile(const rxvm_jit_region *region, rxvm_jit_program *program) {
    return compile_backend(region, program, 0, nullptr);
}

extern "C" int rxvm_jit_compile_reusable(const rxvm_jit_region *region,
        const unsigned char *, rxvm_jit_program *program) {
    return compile_backend(region, program, 1, nullptr);
}

extern "C" int rxvm_jit_prebuilt_requested(void) {
    return 0;
}

extern "C" void rxvm_jit_dispose(rxvm_jit_program *program) {
    dispose_backend(program);
}
#endif
