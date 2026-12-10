/* Production LLVM ORC JIT and rxforge native/wasm32 AOT backend plugin for RXVM. */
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
#include "llvm/Object/ArchiveWriter.h"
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
#include "llvm/Transforms/Instrumentation/AddressSanitizer.h"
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

#ifdef CREXX_LLVM_HAS_WASM32
extern "C" void LLVMInitializeWebAssemblyTargetInfo(void);
extern "C" void LLVMInitializeWebAssemblyTarget(void);
extern "C" void LLVMInitializeWebAssemblyTargetMC(void);
extern "C" void LLVMInitializeWebAssemblyAsmPrinter(void);
#endif

#ifndef RXVM_JIT_HOST_ASAN
#if defined(__SANITIZE_ADDRESS__)
#define RXVM_JIT_HOST_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define RXVM_JIT_HOST_ASAN 1
#endif
#endif
#ifndef RXVM_JIT_HOST_ASAN
#define RXVM_JIT_HOST_ASAN 0
#endif
#endif

namespace {

bool native_target_ready() {
    static const bool ready = !llvm::InitializeNativeTarget() &&
                              !llvm::InitializeNativeTargetAsmPrinter();
    return ready;
}

bool wasm32_target_ready() {
#ifdef CREXX_LLVM_HAS_WASM32
    static const bool ready = []() {
        LLVMInitializeWebAssemblyTargetInfo();
        LLVMInitializeWebAssemblyTarget();
        LLVMInitializeWebAssemblyTargetMC();
        LLVMInitializeWebAssemblyAsmPrinter();
        return true;
    }();
    return ready;
#else
    return false;
#endif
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
const rxvm_auto_backend_v3 *rxvm_jit_get_auto_backend_v3(void) {
    static const rxvm_auto_backend_v3 auto_api = {
        sizeof(rxvm_auto_layout),
        sizeof(rxvm_auto_batch),
        sizeof(rxvm_auto_proc_desc),
        sizeof(rxvm_auto_inst),
        sizeof(rxvm_auto_runtime_abi),
        sizeof(rxvm_forge_object_request),
#ifdef CREXX_LLVM_HAS_WASM32
        1u,
#else
        0u,
#endif
        create_auto_session_impl,
        destroy_auto_session_impl,
        compile_auto_batch_impl,
        emit_forge_object_impl,
        write_static_archive_impl
    };
    return &auto_api;
}
#else
extern "C" int rxvm_jit_auto_backend_available(void) {
    return 1;
}

extern "C" int rxvm_jit_auto_wasm32_available(void) {
#ifdef CREXX_LLVM_HAS_WASM32
    return 1;
#else
    return 0;
#endif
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

extern "C" int rxvm_jit_auto_emit_forge_object(void *session,
                                               const rxvm_forge_object_request *request) {
    return emit_forge_object_impl(session, request);
}

extern "C" int rxvm_jit_auto_write_static_archive(const char *archive_path,
                                                  uint32_t member_count,
                                                  const char *const *object_paths,
                                                  uint32_t target_kind) {
    return write_static_archive_impl(archive_path, member_count, object_paths, target_kind);
}
#endif
