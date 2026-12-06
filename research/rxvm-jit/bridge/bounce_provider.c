#include "crexxpa.h"
#include "bounce_kernel.h"

#include <llvm-c/BitReader.h>
#include <llvm-c/Core.h>
#include <llvm-c/Error.h>
#include <llvm-c/LLJIT.h>
#include <llvm-c/Target.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* This experiment uses one VM process. RXPA's legacy plugin policy serializes
   entry if a process loads this provider in multiple VM contexts. */
static LLVMOrcLLJITRef jit;
static bounce_kernel_fn jit_kernel;

static uint32_t legacy_capabilities(const char *procedure)
{
    (void)procedure;
    return 0;
}

RXPA_PLUGIN_PROCEDURE_CAPABILITIES(legacy_capabilities)

static int64_t monotonic_ns(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return -1;
    }
    return (int64_t)now.tv_sec * INT64_C(1000000000) + now.tv_nsec;
}

static void consume_llvm_error(LLVMErrorRef error)
{
    if (error) {
        char *message = LLVMGetErrorMessage(error);
        fprintf(stderr, "Bounce ORC: %s\n", message);
        LLVMDisposeErrorMessage(message);
    }
}

__attribute__((destructor))
static void release_jit(void)
{
    if (jit) {
        consume_llvm_error(LLVMOrcDisposeLLJIT(jit));
        jit = NULL;
        jit_kernel = NULL;
    }
}

static const char *compile_kernel(const char *bitcode_path)
{
    if (!bitcode_path || !*bitcode_path) {
        return "set CREXX_BOUNCE_BITCODE to the matching Bounce kernel bitcode";
    }
    if (LLVMInitializeNativeTarget() || LLVMInitializeNativeAsmPrinter()) {
        return "could not initialize the LLVM native backend";
    }

    LLVMMemoryBufferRef bitcode = NULL;
    char *read_error = NULL;
    if (LLVMCreateMemoryBufferWithContentsOfFile(bitcode_path, &bitcode, &read_error)) {
        fprintf(stderr, "Bounce ORC: %s\n", read_error);
        LLVMDisposeMessage(read_error);
        return "could not read Bounce kernel bitcode";
    }

    LLVMContextRef llvm_context = LLVMContextCreate();
    LLVMOrcThreadSafeContextRef context =
        LLVMOrcCreateNewThreadSafeContextFromLLVMContext(llvm_context);
    LLVMModuleRef module = NULL;
    LLVMBool parse_error = LLVMParseBitcodeInContext2(llvm_context, bitcode, &module);
    LLVMDisposeMemoryBuffer(bitcode);
    if (parse_error) {
        LLVMOrcDisposeThreadSafeContext(context);
        return "could not parse Bounce kernel bitcode";
    }

    LLVMErrorRef error = LLVMOrcCreateLLJIT(&jit, NULL);
    if (error) {
        consume_llvm_error(error);
        LLVMDisposeModule(module);
        LLVMOrcDisposeThreadSafeContext(context);
        return "could not create ORC LLJIT";
    }

    LLVMOrcThreadSafeModuleRef input = LLVMOrcCreateNewThreadSafeModule(module, context);
    LLVMOrcDisposeThreadSafeContext(context);
    error = LLVMOrcLLJITAddLLVMIRModule(jit, LLVMOrcLLJITGetMainJITDylib(jit), input);
    if (error) {
        consume_llvm_error(error);
        release_jit();
        return "could not add the Bounce kernel to ORC";
    }

    LLVMOrcExecutorAddress address = 0;
    error = LLVMOrcLLJITLookup(jit, &address, "bounce_kernel");
    if (error || !address || address == (uintptr_t)bounce_kernel) {
        consume_llvm_error(error);
        release_jit();
        return "could not materialize a distinct ORC Bounce kernel";
    }
    jit_kernel = (bounce_kernel_fn)(uintptr_t)address;
    return NULL;
}

static int valid_state(const int64_t *state)
{
    for (int i = 0; i < BOUNCE_STATE_FIELDS; i += BOUNCE_FIELDS) {
        if (state[i] < 0 || state[i] > 500 ||
            state[i + 1] < 0 || state[i + 1] > 500 ||
            state[i + 2] < -150 || state[i + 2] > 150 ||
            state[i + 3] < -150 || state[i + 3] > 150) {
            return 0;
        }
    }
    return 1;
}

PROCEDURE(run_batch)
{
    if (NUM_ARGS != 2) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "Bounce expects a packed batch and a backend")
    }

    rxinteger backend = GETINT(ARG1);
    if (backend != 0 && backend != 1) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "Bounce backend must be 0 (AOT) or 1 (ORC)")
    }

    size_t length = 0;
    const void *input = GETNATIVEPAYLOAD(ARG0, &length, NULL, NULL);
    int64_t result[BOUNCE_RESULT_FIELDS];
    int64_t *state = result + BOUNCE_HEADER_FIELDS;
    int64_t *step_counts = state + BOUNCE_STATE_FIELDS;
    size_t state_bytes = BOUNCE_STATE_FIELDS * sizeof(*state);
    if (!input || length != state_bytes) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "Bounce requires exactly 400 packed integer fields")
    }
    memcpy(state, input, state_bytes);
    if (!valid_state(state)) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "Bounce position or velocity is outside the supported range")
    }

    bounce_kernel_fn kernel = bounce_kernel;
    result[1] = 0;
    if (backend == 1) {
        if (!jit_kernel) {
            int64_t started = monotonic_ns();
            if (started < 0) {
                RETURNSIGNAL(SIGNAL_FAILURE, "Could not read the monotonic clock")
            }
            const char *error = compile_kernel(getenv("CREXX_BOUNCE_BITCODE"));
            if (error) {
                RETURNSIGNAL(SIGNAL_FAILURE, error)
            }
            int64_t ended = monotonic_ns();
            if (ended < started) {
                RETURNSIGNAL(SIGNAL_FAILURE, "Could not read the monotonic clock")
            }
            result[1] = ended - started;
        }
        kernel = jit_kernel;
    }

    result[0] = kernel(state, step_counts);
    if (SETNATIVEPAYLOAD(RETURN, result, sizeof(result), NULL, 0) != 0) {
        RETURNSIGNAL(SIGNAL_FAILURE, "Could not copy the packed Bounce result to RXVM")
    }
    RESETSIGNAL
}

PROCEDURE(read_clock)
{
    (void)_arg;
    if (NUM_ARGS != 0) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "The Bounce clock takes no arguments")
    }
    int64_t now = monotonic_ns();
    if (now < 0) {
        RETURNSIGNAL(SIGNAL_FAILURE, "Could not read the monotonic clock")
    }
    SETINT(RETURN, now);
    RESETSIGNAL
}

LOADFUNCS
ADDPROC(run_batch, "bounce_experiment.run_batch", "b", ".binary", "state = .binary, backend = .int");
ADDPROC(read_clock, "bounce_experiment.read_clock", "b", ".int", "");
ENDLOADFUNCS
