/* Production LLVM ORC JIT and .rxnative AOT backend plugin for RXVM. */
#include "rxvm_jit_auto.h"
#include "../../binutils/include/rxflags.h"

#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/ExecutionEngine/Orc/CompileUtils.h"
#include "llvm/IR/CFG.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/IR/MDBuilder.h"
#include "llvm/IR/Verifier.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Transforms/IPO/AlwaysInliner.h"
#include "llvm/Transforms/Scalar/EarlyCSE.h"
#include "llvm/Transforms/Scalar/SimplifyCFG.h"
#include "llvm/Transforms/Utils/Mem2Reg.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>
#include <sys/stat.h>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {

bool native_target_ready() {
    static const bool ready = !llvm::InitializeNativeTarget() &&
                              !llvm::InitializeNativeTargetAsmPrinter();
    return ready;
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
    if (error && error != std::errc::file_exists) {
        llvm::errs() << "RXVM JIT object " << path << ": " << error.message() << '\n';
    }
}

#include "rxvm_jit_auto_orc.inc"

} // namespace

#ifdef CREXX_RXVM_JIT_ADJACENT_BACKEND
#if defined(_WIN32)
#define RXVM_JIT_EXPORT __declspec(dllexport)
#else
#define RXVM_JIT_EXPORT __attribute__((visibility("default")))
#endif

extern "C" RXVM_JIT_EXPORT
const rxvm_auto_backend_v2 *rxvm_jit_get_auto_backend_v2(void) {
    static const rxvm_auto_backend_v2 auto_api = {
        sizeof(rxvm_auto_layout),
        sizeof(rxvm_auto_batch),
        sizeof(rxvm_auto_proc_desc),
        sizeof(rxvm_auto_inst),
        sizeof(rxvm_auto_runtime_abi),
        sizeof(rxvm_auto_aot_request),
        create_auto_session_impl,
        destroy_auto_session_impl,
        compile_auto_batch_impl,
        emit_aot_bundle_impl
    };
    return &auto_api;
}
#else
extern "C" int rxvm_jit_auto_backend_available(void) {
    return 1;
}

extern "C" void *rxvm_jit_auto_session_create(const rxvm_auto_callbacks *callbacks) {
    return create_auto_session_impl(callbacks);
}

extern "C" void rxvm_jit_auto_session_destroy(void *session) {
    destroy_auto_session_impl(session);
}

extern "C" int rxvm_jit_auto_compile_batch(void *session, const rxvm_auto_batch *batch,
                                           rxvm_auto_fn *out_entries) {
    return compile_auto_batch_impl(session, batch, out_entries);
}

extern "C" int rxvm_jit_auto_emit_aot_bundle(void *session, const rxvm_auto_aot_request *request) {
    return emit_aot_bundle_impl(session, request);
}
#endif
