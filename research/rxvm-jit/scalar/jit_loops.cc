#include "kernels.h"

#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/IR/Verifier.h"
#include "llvm/IRReader/IRReader.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Target/TargetMachine.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <string_view>

using Clock = std::chrono::steady_clock;
using State = std::array<int64_t, 5>;

static int64_t duration_ns(Clock::time_point started, Clock::time_point ended) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(ended - started).count();
}

static bool read_integer(std::string_view text, int64_t low, int64_t high,
                         int64_t &result) {
    // Every fixture accepts the same bounded decimal CLI syntax.
    if (text.empty() || text.size() > 8) {
        return false;
    }
    auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() &&
           low <= result && result <= high;
}

static int usage() {
    llvm::errs() << "usage: ./jit_loops {aot|jit} random COUNT SEED\n"
                 << "       ./jit_loops {aot|jit} bounce COUNT X Y VX VY\n"
                 << "COUNT 0..20000000, SEED 0..1000000, X/Y 0..500, VX/VY -150..149\n";
    return 2;
}

static State reference(bool random, int64_t count, State state) {
    if (random) {
        // Compute the low 16 bits using exact division and subtraction.
        for (int64_t i = 0; i < count; ++i) {
            const int64_t next = state[0] * 1309 + 13849;
            state[0] = next - 65536 * (next / 65536);
            state[1] += state[0];
        }
        return state;
    }
    for (int64_t i = 0; i < count; ++i) {
        bool bounced = false;
        for (int axis = 0; axis < 2; ++axis) {
            const int64_t next = state[axis] + state[axis + 2];
            state[axis] = std::clamp(next, int64_t{0}, int64_t{500});
            if (state[axis] != next) {
                state[axis + 2] *= -1;
                bounced = true;
            }
        }
        state[4] += bounced;
    }
    return state;
}

static void optimize(llvm::Module &module, llvm::TargetMachine *target) {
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
    auto pipeline = passes.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O3);
    pipeline.run(module, modules);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        return usage();
    }

    const std::string_view mode = argv[1];
    const std::string_view name = argv[2];
    const bool random = name == "random";
    if ((mode != "aot" && mode != "jit") || (!random && name != "bounce") ||
        argc != (random ? 5 : 8)) {
        return usage();
    }

    int64_t count = 0;
    State input{};
    if (!read_integer(argv[3], 0, 20000000, count)) {
        return usage();
    }
    if (random) {
        if (!read_integer(argv[4], 0, 1000000, input[0])) {
            return usage();
        }
    } else if (!read_integer(argv[4], 0, 500, input[0]) ||
               !read_integer(argv[5], 0, 500, input[1]) ||
               !read_integer(argv[6], -150, 149, input[2]) ||
               !read_integer(argv[7], -150, 149, input[3])) {
        return usage();
    }

    const LoopKernel aot_kernel = random ? random_kernel : bounce_kernel;
    LoopKernel kernel = aot_kernel;
    std::unique_ptr<llvm::orc::LLJIT> jit;
    int64_t init_ns = 0;
    int64_t ir_read_ns = 0;
    int64_t ir_parse_verify_ns = 0;
    int64_t optimize_ns = 0;
    int64_t ir_add_ns = 0;
    int64_t lookup_materialize_ns = 0;
    if (mode == "jit") {
        llvm::ExitOnError must("LLVM ORC: ");
        const auto init_start = Clock::now();
        if (llvm::InitializeNativeTarget() || llvm::InitializeNativeTargetAsmPrinter() ||
            llvm::InitializeNativeTargetAsmParser()) {
            llvm::errs() << "LLVM ORC: native target unavailable\n";
            return 1;
        }
        auto builder = must(llvm::orc::JITTargetMachineBuilder::detectHost());
        builder.setCodeGenOptLevel(llvm::CodeGenOptLevel::Aggressive);
        auto target = must(builder.createTargetMachine());
        jit = must(llvm::orc::LLJITBuilder().setJITTargetMachineBuilder(std::move(builder))
                       .create());
        const auto init_finish = Clock::now();

        const char *ir_path = random ? "random.ll" : "bounce.ll";
        auto buffer = llvm::MemoryBuffer::getFile(ir_path);
        const auto ir_read_finish = Clock::now();
        if (!buffer) {
            llvm::errs() << ir_path << ": " << buffer.getError().message() << '\n';
            return 1;
        }

        const char *symbol = random ? "random_kernel" : "bounce_kernel";
        auto context = std::make_unique<llvm::LLVMContext>();
        llvm::SMDiagnostic diagnostic;
        auto module = llvm::parseIR((*buffer)->getMemBufferRef(), diagnostic, *context);
        if (!module) {
            diagnostic.print(argv[0], llvm::errs());
            return 1;
        }
        module->setDataLayout(jit->getDataLayout());
        module->setTargetTriple(jit->getTargetTriple());
        if (llvm::verifyModule(*module, &llvm::errs())) {
            return 1;
        }
        const auto *definition = module->getFunction(symbol);
        if (!definition || definition->isDeclaration()) {
            llvm::errs() << ir_path << " lacks a definition of " << symbol << '\n';
            return 1;
        }
        const auto ir_parse_finish = Clock::now();

        optimize(*module, target.get());
        const auto optimize_finish = Clock::now();
        must(jit->addIRModule(llvm::orc::ThreadSafeModule(std::move(module), std::move(context))));
        const auto ir_add_finish = Clock::now();

        auto address = must(jit->lookup(symbol));
        if (!address) {
            llvm::errs() << "LLVM ORC: kernel address is null\n";
            return 1;
        }
        kernel = address.toPtr<LoopKernel>();
        if (kernel == aot_kernel) {
            llvm::errs() << "LLVM ORC: resolved the AOT kernel address\n";
            return 1;
        }
        const auto lookup_finish = Clock::now();

        init_ns = duration_ns(init_start, init_finish);
        ir_read_ns = duration_ns(init_finish, ir_read_finish);
        ir_parse_verify_ns = duration_ns(ir_read_finish, ir_parse_finish);
        optimize_ns = duration_ns(ir_parse_finish, optimize_finish);
        ir_add_ns = duration_ns(optimize_finish, ir_add_finish);
        lookup_materialize_ns = duration_ns(ir_add_finish, lookup_finish);
    }

    State first = input;
    State warm = input;
    const auto first_start = Clock::now();
    kernel(count, first.data());
    const auto first_finish = Clock::now();

    const auto warm_start = Clock::now();
    kernel(count, warm.data());
    const auto warm_finish = Clock::now();

    int64_t teardown_ns = 0;
    if (jit) {
        const auto teardown_start = Clock::now();
        jit.reset();
        teardown_ns = duration_ns(teardown_start, Clock::now());
    }

    const State expected = reference(random, count, input);
    if (first != expected || warm != expected) {
        llvm::errs() << "FAIL: first or warm result differs from reference\n";
        return 1;
    }

    llvm::outs() << "result kernel=" << name << " count=" << count;
    if (random) {
        llvm::outs() << " seed=" << warm[0] << " checksum=" << warm[1] << '\n';
    } else {
        llvm::outs() << " x=" << warm[0] << " y=" << warm[1]
                     << " vx=" << warm[2] << " vy=" << warm[3]
                     << " bounces=" << warm[4] << '\n';
    }
    llvm::outs() << "timing mode=" << mode
                 << " first_ns=" << duration_ns(first_start, first_finish)
                 << " warm_ns=" << duration_ns(warm_start, warm_finish);
    if (mode == "jit") {
        llvm::outs() << " orc_init_ns=" << init_ns << " ir_read_ns=" << ir_read_ns
                     << " ir_parse_verify_ns=" << ir_parse_verify_ns
                     << " ir_optimize_ns=" << optimize_ns << " ir_add_ns=" << ir_add_ns
                     << " lookup_materialize_ns=" << lookup_materialize_ns
                     << " orc_teardown_ns=" << teardown_ns;
    }
    llvm::outs() << '\n';
    return 0;
}
