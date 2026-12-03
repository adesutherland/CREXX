#include "rxvm_jit_region.h"

#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Target/TargetMachine.h"

#include <climits>
#include <memory>
#include <utility>

namespace {

constexpr char entry_symbol[] = "rxvm_hot_region";

struct RegionIR {
    llvm::IRBuilder<> ir;
    llvm::IntegerType *const word;
    llvm::PointerType *const pointer;
    llvm::FunctionType *const poll_type;
    llvm::Function *const entry;
    llvm::Value *const state;
    llvm::Value *const poll;
    llvm::Value *const opaque;

    explicit RegionIR(llvm::Module &module)
        : ir(module.getContext()), word(ir.getIntNTy(sizeof(size_t) * CHAR_BIT)),
          pointer(llvm::PointerType::getUnqual(module.getContext())),
          poll_type(llvm::FunctionType::get(ir.getInt32Ty(), {pointer, word}, false)),
          entry(llvm::Function::Create(
              llvm::FunctionType::get(ir.getInt32Ty(), {pointer, pointer, pointer}, false),
              llvm::Function::ExternalLinkage, entry_symbol, module)),
          state(entry->getArg(0)), poll(entry->getArg(1)), opaque(entry->getArg(2)) {}

    llvm::BasicBlock *add_block(const char *name) {
        return llvm::BasicBlock::Create(entry->getContext(), name, entry);
    }

    llvm::Value *state_field(size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), state, offset);
    }

    // A pending result stops before the corresponding original opcode.
    // The callback does not execute bytecode or modify the shadow state.
    void poll_before(size_t pc, llvm::BasicBlock *interrupted) {
        auto *waiting = ir.CreateCall(
            poll_type, poll, {opaque, llvm::ConstantInt::get(word, pc)});
        auto *execute = add_block("execute");
        ir.CreateCondBr(ir.CreateICmpNE(waiting, ir.getInt32(0)), interrupted, execute);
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
    }
    return false;
}

} // namespace

extern "C" int rxvm_jit_compile(const rxvm_jit_region *region, rxvm_jit_program *program) {
    if (!region || !program || program->owner || program->entry ||
        !valid_region(*region) || !native_target_ready()) {
        return 0;
    }

    auto builder = llvm::orc::JITTargetMachineBuilder::detectHost();
    if (!builder) {
        llvm::consumeError(builder.takeError());
        return 0;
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

    auto context = std::make_unique<llvm::LLVMContext>();
    auto module = std::make_unique<llvm::Module>("rxvm.hot_region", *context);
    module->setDataLayout((*jit)->getDataLayout());
    module->setTargetTriple((*jit)->getTargetTriple());
    if (region->kind == RXVM_JIT_SIGNAL_LOOP) {
        lower_signal_loop(*module, *region);
    } else {
        lower_attribute_prefix(*module, *region);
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
    program->entry = address->toPtr<rxvm_jit_entry_fn>();
    program->owner = jit->release();
    return 1;
}

extern "C" void rxvm_jit_dispose(rxvm_jit_program *program) {
    if (program) {
        auto *jit = static_cast<llvm::orc::LLJIT *>(program->owner);
        *program = {};
        delete jit;
    }
}
