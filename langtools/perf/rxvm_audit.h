/* Lightweight O(1) VM CPU-sampling, exact census, and algorithmic-redundancy
 * backend for Level L and RXVM performance diagnosis. */
#ifndef CREXX_LANGTOOLS_RXVM_AUDIT_H
#define CREXX_LANGTOOLS_RXVM_AUDIT_H

#include <stddef.h>
#include <stdint.h>
#include <signal.h>

#if !defined(__GNUC__) && !defined(__clang__)
#ifndef __builtin_expect
#define __builtin_expect(expr_, val_) (expr_)
#endif
#endif

struct rxvm_context;
struct proc_runtime;
struct stack_frame;
struct module;
struct value;

typedef struct rxvm_audit_hot_state {
    int enabled;
    int census;
    uint16_t last_opcode;
    size_t begin_module;
    size_t begin_index;
    rxvm_transition_reason transition;
} rxvm_audit_hot_state;

extern rxvm_audit_hot_state rxvm_audit_hot;
extern volatile sig_atomic_t rxvm_audit_prof_ticks;

void rxvm_audit_vm_begin(struct rxvm_context *ctx);
void rxvm_audit_vm_end(struct rxvm_context *ctx, int result);
void rxvm_audit_modules_changed(struct rxvm_context *ctx);
void rxvm_audit_on_tick(const struct stack_frame *frame, const struct module *mod,
                        const void *pc, int opcode);
void rxvm_audit_on_frame_activate(struct stack_frame *frame, size_t mod_num,
                                  size_t index, rxvm_transition_reason reason);
void rxvm_audit_on_inst_begin(struct stack_frame *frame, const struct module *mod,
                              size_t index, int opcode, struct value *const *locals);
void rxvm_audit_on_backedge(struct stack_frame *frame, size_t mod_num,
                            size_t from_pc, size_t to_pc);
void rxvm_audit_on_native_begin(const struct proc_runtime *proc);
void rxvm_audit_on_native_end(const struct stack_frame *frame);

#define RXVM_INSTRUMENTATION_STATE() ((void)0)

#define RXVM_INSTRUMENTATION_VM_BEGIN(context_) rxvm_audit_vm_begin((context_))
#define RXVM_INSTRUMENTATION_VM_END(context_, result_) rxvm_audit_vm_end((context_), (result_))
#define RXVM_INSTRUMENTATION_MODULES_CHANGED(context_) rxvm_audit_modules_changed((context_))

#define RXVM_INSTRUMENTATION_TRANSITION(reason_) \
    do { \
        if (__builtin_expect(rxvm_audit_hot.census, 0)) \
            rxvm_audit_hot.transition = (reason_); \
    } while (0)
#define RXVM_INSTRUMENTATION_CURRENT_TRANSITION() rxvm_audit_hot.transition

#define RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(module_, index_, opcode_, handler_inline_) \
    do { \
        (void)(handler_inline_); \
        rxvm_audit_hot.last_opcode = (uint16_t)(opcode_); \
        if (__builtin_expect(rxvm_audit_hot.census, 0)) { \
            rxvm_audit_hot.begin_module = (size_t)(module_); \
            rxvm_audit_hot.begin_index = (size_t)(index_); \
            rxvm_audit_hot.transition = RXVM_TRANSITION_SEQUENTIAL; \
            rxvm_audit_on_inst_begin(current_frame, current_module, \
                                     (size_t)(index_), (int)(opcode_), current_locals); \
        } \
    } while (0)

#define RXVM_INSTRUMENTATION_INSTRUCTION_RETIRE(target_module_, target_index_, reason_) \
    do { \
        if (__builtin_expect(rxvm_audit_hot.census, 0) && \
            (reason_) == RXVM_TRANSITION_BRANCH && \
            (size_t)(target_module_) == rxvm_audit_hot.begin_module && \
            (size_t)(target_index_) <= rxvm_audit_hot.begin_index) { \
            rxvm_audit_on_backedge(current_frame, (size_t)(target_module_), \
                                   rxvm_audit_hot.begin_index, (size_t)(target_index_)); \
        } \
    } while (0)

#define RXVM_INSTRUMENTATION_INSTRUCTION_TERMINAL(module_, index_, reason_) \
    do { (void)(module_); (void)(index_); (void)(reason_); } while (0)

#define RXVM_INSTRUMENTATION_FRAME_ACTIVATE(frame_, module_, index_, reason_) \
    do { \
        if (__builtin_expect(rxvm_audit_hot.census, 0)) { \
            rxvm_audit_on_frame_activate((frame_), (size_t)(module_), \
                                         (size_t)(index_), (reason_)); \
        } \
    } while (0)

#define RXVM_INSTRUMENTATION_NATIVE_BEGIN(procedure_) \
    do { \
        if (__builtin_expect(rxvm_audit_hot.enabled, 0)) \
            rxvm_audit_on_native_begin((procedure_)); \
    } while (0)

#define RXVM_INSTRUMENTATION_NATIVE_END() \
    do { \
        if (__builtin_expect(rxvm_audit_hot.enabled, 0)) \
            rxvm_audit_on_native_end(current_frame); \
    } while (0)

#define RXVM_INSTRUMENTATION_INTERRUPT_POLL() \
    do { \
        if (__builtin_expect(rxvm_audit_prof_ticks != 0, 0)) { \
            rxvm_audit_on_tick(current_frame, current_module, pc, \
                               (int)rxvm_audit_hot.last_opcode); \
        } \
    } while (0)

#define RXVM_INSTRUMENTATION_INTERRUPT_SCAN_BEGIN(module_, index_) ((void)0)
#define RXVM_INSTRUMENTATION_INTERRUPT_SELECT(signal_, module_, index_) ((void)0)
#define RXVM_INSTRUMENTATION_INTERRUPT_ENTRY(signal_, module_, index_) ((void)0)
#define RXVM_INSTRUMENTATION_INTERRUPT_RESUME(signal_, module_, index_) ((void)0)
#define RXVM_INSTRUMENTATION_INTERRUPT_TERMINAL(signal_, module_, index_) ((void)0)
#define RXVM_INSTRUMENTATION_CALL(path_, procedure_, arity_, disposition_, outcome_, caller_, module_, index_, argument_base_, has_window_) ((void)0)
#define RXVM_INSTRUMENTATION_RETURN(placement_) ((void)0)
#define RXVM_INSTRUMENTATION_DYNAMIC(kind_, outcome_) ((void)0)
#define RXVM_INSTRUMENTATION_SWAP(frame_, register_1_, register_2_) ((void)0)
#define RXVM_INSTRUMENTATION_SIGNAL_UNWIND(frames_, windows_, slots_, failed_) ((void)0)
#define RXVM_INSTRUMENTATION_SIGNAL_NATIVE_RESTORE(observed_, slots_, failed_) ((void)0)
#define RXVM_INSTRUMENTATION_VALUE(kind_, bytes_) ((void)0)
#define RXVM_INSTRUMENTATION_VALUE_TYPED(kind_, value_type_, bytes_) ((void)0)

#endif
