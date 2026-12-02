#include "decimal_kernel.h"

#include "llvm/ExecutionEngine/Orc/ExecutionUtils.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/IR/Verifier.h"
#include "llvm/IRReader/IRReader.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Target/TargetMachine.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>

using Clock = std::chrono::steady_clock;

static int64_t elapsed_ns(Clock::time_point start, Clock::time_point end)
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
}

static bool read_input(std::string_view text, size_t max_length, uint64_t max_value,
                       uint64_t &result)
{
    if (text.empty() || text.size() > max_length) {
        return false;
    }
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, result);
    return parsed.ec == std::errc{} && parsed.ptr == end && result <= max_value;
}

static uint64_t expected_checksum(uint64_t seed, uint64_t count)
{
    // Every output has one digit, plus one more per crossed power of ten.
    const uint64_t last = seed + count;
    uint64_t checksum = count;
    for (uint64_t power = 10; power <= last; power *= 10) {
        checksum += last - std::max(seed, power - 1);
    }
    return checksum;
}

static void optimize(llvm::Module &module, llvm::TargetMachine *target)
{
    llvm::LoopAnalysisManager loops;
    llvm::FunctionAnalysisManager functions;
    llvm::CGSCCAnalysisManager call_graph;
    llvm::ModuleAnalysisManager modules;
    llvm::PassBuilder passes(target);
    passes.registerModuleAnalyses(modules);
    passes.registerCGSCCAnalyses(call_graph);
    passes.registerFunctionAnalyses(functions);
    passes.registerLoopAnalyses(loops);
    passes.crossRegisterProxies(loops, functions, call_graph, modules);
    passes.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O3).run(module, modules);
}

int main(int argc, char **argv)
{
    uint64_t count = 0;
    uint64_t seed = 0;
    if (argc != 4 || (std::string_view(argv[1]) != "aot" && std::string_view(argv[1]) != "jit") ||
        !read_input(argv[2], 8, 20000000, count) || !read_input(argv[3], 9, 900000000, seed)) {
        llvm::errs() << "usage: ./decimal_jit {aot|jit} COUNT SEED\n"
                     << "COUNT 0..20000000, SEED 0..900000000, digits only\n";
        return 2;
    }

    const bool use_jit = std::string_view(argv[1]) == "jit";
    DecimalKernel kernel = decimal_kernel;
    std::unique_ptr<llvm::orc::LLJIT> jit;
    int64_t cold_setup_ns = 0;
    int64_t orc_init_ns = 0;
    int64_t read_parse_verify_ns = 0;
    int64_t optimize_ns = 0;
    int64_t materialize_ns = 0;
    if (use_jit) {
        llvm::ExitOnError must("LLVM ORC: ");
        constexpr char kernel_path[] = "decimal_kernel.bc";
        constexpr char kernel_name[] = "decimal_kernel";
        const auto setup_start = Clock::now();
        if (llvm::InitializeNativeTarget() || llvm::InitializeNativeTargetAsmPrinter()) {
            llvm::errs() << "LLVM ORC: native target unavailable\n";
            return 1;
        }
        auto builder = must(llvm::orc::JITTargetMachineBuilder::detectHost());
        builder.setCodeGenOptLevel(llvm::CodeGenOptLevel::Aggressive);
        auto target = must(builder.createTargetMachine());
        jit = must(llvm::orc::LLJITBuilder().setJITTargetMachineBuilder(std::move(builder))
                       .create());
        auto &jit_dylib = jit->getMainJITDylib();
        // Resolve compiler-emitted libc references such as strlen.
        jit_dylib.addGenerator(must(llvm::orc::DynamicLibrarySearchGenerator::GetForCurrentProcess(
            jit->getDataLayout().getGlobalPrefix())));
        const auto init_finish = Clock::now();

        auto buffer = llvm::MemoryBuffer::getFile(kernel_path);
        if (!buffer) {
            llvm::errs() << kernel_path << ": " << buffer.getError().message() << '\n';
            return 1;
        }
        auto context = std::make_unique<llvm::LLVMContext>();
        llvm::SMDiagnostic diagnostic;
        auto module = llvm::parseIR((*buffer)->getMemBufferRef(), diagnostic, *context);
        if (!module) {
            diagnostic.print(argv[0], llvm::errs());
            return 1;
        }
        module->setDataLayout(jit->getDataLayout());
        if (llvm::verifyModule(*module, &llvm::errs())) {
            return 1;
        }
        const auto *definition = module->getFunction(kernel_name);
        if (!definition || definition->isDeclaration()) {
            llvm::errs() << kernel_path << " lacks a definition of " << kernel_name << '\n';
            return 1;
        }
        const auto verify_finish = Clock::now();
        optimize(*module, target.get());
        const auto optimize_finish = Clock::now();
        must(jit->addIRModule(llvm::orc::ThreadSafeModule(std::move(module), std::move(context))));
        const auto address = must(jit->lookup(kernel_name));
        if (!address) {
            llvm::errs() << "LLVM ORC: kernel address is null\n";
            return 1;
        }
        kernel = address.toPtr<DecimalKernel>();
        if (kernel == decimal_kernel) {
            llvm::errs() << "LLVM ORC: resolved the AOT kernel address\n";
            return 1;
        }
        const auto setup_finish = Clock::now();

        orc_init_ns = elapsed_ns(setup_start, init_finish);
        read_parse_verify_ns = elapsed_ns(init_finish, verify_finish);
        optimize_ns = elapsed_ns(verify_finish, optimize_finish);
        materialize_ns = elapsed_ns(optimize_finish, setup_finish);
        cold_setup_ns = elapsed_ns(setup_start, setup_finish);
    }

    const DecimalServices services{decNumberFromString, decNumberAdd, decNumberToString};
    decContext context;
    decContextDefault(&context, DEC_INIT_BASE);
    context.digits = 9;
    context.round = DEC_ROUND_HALF_UP;
    context.clamp = 0;
    context.traps = 0;
    decNumber one;
    decNumberFromInt32(&one, 1);
    DecimalState initial{};
    std::strcpy(initial.text, std::to_string(seed).c_str());

    DecimalState first = initial;
    const auto first_start = Clock::now();
    const int first_status = kernel(count, &first, &context, &one, &services);
    const auto first_finish = Clock::now();

    context.status = 0;
    DecimalState warm = initial;
    const auto warm_start = Clock::now();
    const int warm_status = kernel(count, &warm, &context, &one, &services);
    const auto warm_finish = Clock::now();

    int64_t teardown_ns = 0;
    if (jit) {
        const auto teardown_start = Clock::now();
        jit.reset();
        teardown_ns = elapsed_ns(teardown_start, Clock::now());
    }

    const auto expected = std::to_string(seed + count);
    const auto checksum = expected_checksum(seed, count);
    if (first_status || warm_status || first.text != expected || warm.text != expected ||
        first.checksum != checksum || warm.checksum != checksum) {
        llvm::errs() << "FAIL: decimal status, value, or checksum differs from reference\n";
        return 1;
    }

    llvm::outs() << "result kernel=decimal count=" << count << " value=" << warm.text
                 << " checksum=" << warm.checksum << '\n';
    llvm::outs() << "timing mode=" << argv[1] << " first_ns=" << elapsed_ns(first_start, first_finish)
                 << " warm_ns=" << elapsed_ns(warm_start, warm_finish);
    if (use_jit) {
        llvm::outs() << " cold_setup_ns=" << cold_setup_ns << " orc_init_ns=" << orc_init_ns
                     << " ir_read_parse_verify_ns=" << read_parse_verify_ns
                     << " ir_optimize_ns=" << optimize_ns << " orc_materialize_ns=" << materialize_ns
                     << " orc_teardown_ns=" << teardown_ns;
    }
    llvm::outs() << '\n';
    return 0;
}
