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

void lower_region(llvm::Module &module, const rxvm_jit_region &region) {
    llvm::LLVMContext &context = module.getContext();
    llvm::IRBuilder<> ir(context);
    auto *word = ir.getIntNTy(sizeof(size_t) * CHAR_BIT);
    auto *pointer = llvm::PointerType::getUnqual(context);
    auto *integer = ir.getInt64Ty();
    auto *status = ir.getInt32Ty();
    auto *poll_type = llvm::FunctionType::get(status, {pointer, word}, false);
    auto *entry_type = llvm::FunctionType::get(status, {pointer, pointer, pointer}, false);

    auto *entry = llvm::Function::Create(
        entry_type, llvm::Function::ExternalLinkage, entry_symbol, module);
    llvm::Value *state = entry->getArg(0);
    llvm::Value *poll = entry->getArg(1);
    llvm::Value *opaque = entry->getArg(2);
    auto add_block = [&](const char *name) {
        return llvm::BasicBlock::Create(context, name, entry);
    };

    auto *start = add_block("entry");
    auto *header = add_block("iadd");
    auto *signal = add_block("signal");
    auto *latch = add_block("blt");

    ir.SetInsertPoint(start);
    auto state_field = [&](size_t offset) {
        return ir.CreateConstInBoundsGEP1_64(ir.getInt8Ty(), state, offset);
    };
    llvm::Value *iv_slot = state_field(offsetof(rxvm_jit_state, iv));
    llvm::Value *iterations_slot = state_field(offsetof(rxvm_jit_state, iterations));
    llvm::Value *exit_pc_slot = state_field(offsetof(rxvm_jit_state, exit_pc));
    llvm::Value *initial_iv = ir.CreateLoad(integer, iv_slot, "initial.iv");

    auto exit_block = [&](const char *name, rxvm_jit_exit reason, size_t pc,
                          llvm::Value *iv, llvm::Value *iterations) {
        llvm::IRBuilderBase::InsertPointGuard restore(ir);
        auto *block = add_block(name);
        ir.SetInsertPoint(block);
        ir.CreateStore(iv, iv_slot);
        ir.CreateStore(iterations, iterations_slot);
        ir.CreateStore(llvm::ConstantInt::get(word, pc), exit_pc_slot);
        ir.CreateRet(ir.getInt32(reason));
        return block;
    };

    // The callback observes pending work, without executing bytecode or
    // touching the shadow state. A nonzero result stops before this opcode.
    auto poll_before = [&](size_t pc, llvm::Value *iv, llvm::Value *iterations) {
        auto *waiting = ir.CreateCall(
            poll_type, poll, {opaque, llvm::ConstantInt::get(word, pc)});
        auto *interrupted = exit_block(
            "interrupt", RXVM_JIT_EXIT_INTERRUPT, pc, iv, iterations);
        auto *execute = add_block("execute");
        ir.CreateCondBr(ir.CreateICmpNE(waiting, ir.getInt32(0)), interrupted, execute);
        ir.SetInsertPoint(execute);
    };

    auto *no_poll = exit_block(
        "missing.poll", RXVM_JIT_EXIT_GUARD, region.header_pc, initial_iv, ir.getInt64(0));
    ir.CreateCondBr(ir.CreateIsNotNull(poll), header, no_poll);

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
    auto *branch = add_block("bne");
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
    return region.step > 0 && region.header_pc < region.branch_pc &&
           region.branch_pc < region.signal_pc && region.signal_pc < region.latch_pc &&
           region.latch_pc < region.exit_pc;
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
    lower_region(*module, *region);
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
