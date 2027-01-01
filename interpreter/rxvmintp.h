/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#ifndef CREXX_RXVMINTP_H
#define CREXX_RXVMINTP_H

#include "rxas.h"
#include "rxbin.h"
#include "rxvmcaps.h"
#include "rxpa.h"
#include "rxpacompat.h"
#include "rxvalue.h"
#include "rxvmmemory.h"
#include "rxvmworker.h"
#include "rxvmprogram.h"
#include "rxvmplugin/rxvmplugin_framework.h"
#include "rxsignal.h"
#include "rxsignature.h"
#include "rxvminstrument.h"
#include "rxvminvoke.h"
#include <assert.h>
#include <signal.h>
#ifndef CREXX_VM_SINGLE_THREADED
#include <stdatomic.h>
#endif
#include <stdint.h>
#include <stdio.h>

typedef enum { RXVM_MOD_LOADED, RXVM_MOD_LINKED, RXVM_MOD_THREADED } rxvm_mod_state;
typedef enum {
    RXVM_INIT_UNINITIALIZED,
    RXVM_INIT_INITIALIZING,
    RXVM_INIT_READY,
    RXVM_INIT_FAILED
} rxvm_initializer_state;

typedef struct module module;

typedef struct proc_runtime {
    proc_constant *definition;
    int locals;
    uint32_t native_capabilities; /* Uses the 64-bit pointer-alignment slot. */
    bin_space *binarySpace;
    stack_frame **frame_free_list;
    stack_frame *frame_free_list_head;
    size_t start;
    size_t end; /* Exclusive strict-next-start bound; zero for native/unresolved. */
    char *name;
#ifdef CREXX_VM_PROFILING
    size_t profile_id;
#endif
    /* Load-selected call policy; ordinary native calls do not test flags. */
    rxvm_native_invoker native_invoker;
} proc_runtime;

static inline int rxvm_owned_local_count(const proc_runtime *procedure) {
    return procedure ? procedure->locals : 0;
}

typedef struct rxvm_graph_provider_binding {
    const char *class_name;
    proc_runtime *factory_target;
    proc_runtime *match_target;
    uint32_t requires_match;
} rxvm_graph_provider_binding;

typedef struct rxvm_graph_factory_binding {
    const rxvm_graph_provider_binding *providers;
    const char *interface_name;
    const char *member_name;
    size_t provider_count;
    proc_runtime *direct_target;
} rxvm_graph_factory_binding;

typedef struct rxvm_graph_binding {
    const RxGraph *graph;
    proc_runtime **callable_targets;
    size_t callable_count;
    rxvm_graph_factory_binding *factory_bindings;
    size_t factory_count;
    rxvm_graph_provider_binding *provider_bindings;
    size_t provider_count;
    /* Lazily computed by the owning executor worker on its first sealed-task
     * miss. The graph is immutable for the lifetime of this binding. */
    unsigned char task_graph_digest[32];
    unsigned char task_graph_digest_valid;
    unsigned char callable_targets_pinned;
} rxvm_graph_binding;

#define RXVM_METHOD_CACHE_WAYS 2u

typedef struct rxvm_dynamic_site_cache {
    uint64_t generation;
    union {
        struct {
            const RxGraphTypeRef *types[RXVM_METHOD_CACHE_WAYS];
            proc_runtime *targets[RXVM_METHOD_CACHE_WAYS];
            uint32_t next_way;
        } method;
        struct {
            const rxvm_graph_factory_binding *binding;
            proc_runtime *target;
            uint32_t state;
        } factory;
    } value;
} rxvm_dynamic_site_cache;

enum rxvm_factory_cache_state {
    RXVM_FACTORY_CACHE_UNKNOWN = 0,
    RXVM_FACTORY_CACHE_DIRECT = 1,
    RXVM_FACTORY_CACHE_GENERAL = 2
};

typedef struct proc_runtime_lookup_entry {
    size_t offset;
    proc_runtime *runtime;
} proc_runtime_lookup_entry;

/* Module Structure */
struct module {
    rxvm_memory_worker *memory_worker; /* Owning heap; immutable after load. */
    bin_space segment;         /* Binary and Constant Pool */
    char *name;                /* Module Name */
    char *description;         /* Module Description */
    unsigned char native;      /* Native Module */
    value **globals;           /* Globals registers array */
    int proc_head;             /* Offset to the head of the procs in the constant pool */
    int expose_head;           /* Offset to the head of the exposed procs in the constant pool */
    int meta_head;             /* Offset to the head of the meta data in the constant pool */
    char *globals_dont_free;   /* Indicates linked global value that should not be freed */
    size_t module_number;      /* Module Index - 1 base */
    size_t unresolved_symbols; /* Number of symbols not yet resolved by linking */
    size_t duplicated_symbols; /* Number of duplicated symbols ignored in module */
    module_file *file;         /* File section the module was loaded from */
    rxvm_mod_state state;      /* Module lifecycle state */
    rxvm_initializer_state initializer_state; /* Mutable-overlay initialization state. */
    proc_runtime *procedures;  /* Runtime procedure state */
    size_t procedure_count;    /* Number of runtime procedures */
    proc_runtime_lookup_entry *proc_runtime_lookup; /* Sorted constant pool offsets -> runtime procedures */
    size_t proc_runtime_lookup_size;
    proc_runtime_lookup_entry *proc_offset_hash; /* Open-addressed O(1) constant pool offset -> runtime procedure */
    size_t proc_offset_hash_mask;
    bin_code *execution_image; /* Owned process-local operand/dispatch image; canonical segment.binary stays immutable */
    rxvm_graph_binding *graph_binding; /* Shared process-local callable bindings for file->semantic_graph */
    uint32_t *dynamic_site_cache_slots; /* Instruction-word index -> cache slot, or UINT32_MAX */
    rxvm_dynamic_site_cache *dynamic_site_caches;
    size_t dynamic_site_cache_count;
    struct rxvm_meta_index *metadata_index; /* Optional canonical address -> first row. */
    unsigned char metadata_index_ready;
    unsigned char dynamic_site_caches_ready;
};

RX_INLINE proc_runtime *rxvm_bound_graph_callable(
        const rxvm_graph_binding *binding,
        RxCallableId callable) {
    if (!binding || callable >= binding->callable_count ||
        !binding->callable_targets) return 0;
    return binding->callable_targets[callable];
}

RX_INLINE const rxvm_graph_factory_binding *rxvm_bound_graph_factory(
        const rxvm_graph_binding *binding,
        RxFactoryId factory) {
    if (!binding || factory >= binding->factory_count ||
        !binding->factory_bindings) return 0;
    return &binding->factory_bindings[factory];
}

RX_INLINE rxvm_dynamic_site_cache *rxvm_dynamic_cache_for_site(
        module *mod,
        size_t instruction_index) {
    uint32_t slot;

    if (!mod || instruction_index >= mod->segment.inst_size ||
        !mod->dynamic_site_cache_slots) return 0;
    slot = mod->dynamic_site_cache_slots[instruction_index];
    if (slot == UINT32_MAX || slot >= mod->dynamic_site_cache_count) return 0;
    return &mod->dynamic_site_caches[slot];
}

RX_INLINE proc_runtime *rxvm_get_module_runtime_procedure(module *mod, size_t proc_offset) {
    size_t left;
    size_t right;

    if (!mod || proc_offset >= mod->segment.const_size) return 0;

    if (mod->proc_offset_hash) {
        size_t mask = mod->proc_offset_hash_mask;
        size_t slot = ((proc_offset >> 3u) * (size_t)0x9e3779b1u) & mask;
        for (;;) {
            size_t entry_off = mod->proc_offset_hash[slot].offset;
            if (entry_off == proc_offset) return mod->proc_offset_hash[slot].runtime;
            if (entry_off == SIZE_MAX) return 0;
            slot = (slot + 1u) & mask;
        }
    }

    if (!mod->proc_runtime_lookup) return 0;

    left = 0;
    right = mod->proc_runtime_lookup_size;
    while (left < right) {
        size_t mid = left + ((right - left) >> 1);
        size_t offset = mod->proc_runtime_lookup[mid].offset;
        if (offset == proc_offset) return mod->proc_runtime_lookup[mid].runtime;
        if (offset < proc_offset) left = mid + 1;
        else right = mid;
    }

    return 0;
}

/* Interrupt Response Codes */
typedef enum interrupt_response {
    RXSIGNAL_RESPONSE_IGNORE = 0,   /* Ignore the interrupt */
    RXSIGNAL_RESPONSE_BRANCH,       /* Branch to an address in a stack frame - the stack is unwound to the frame */
    RXSIGNAL_RESPONSE_BRANCH_VALUE, /* Branch to an address and bind a .signal object in the handler frame */
    RXSIGNAL_RESPONSE_CALL,         /* Call a function - will return to the current instruction */
    RXSIGNAL_RESPONSE_CALL_BRANCH,  /* Call a function - will return to the BRANCH address (the stack is unwound to the frame) */
    RXSIGNAL_RESPONSE_CALL_ACTION,  /* Call a function and interpret its returned signal action */
    RXSIGNAL_RESPONSE_HALT,         /* Unmasked Interrupt, halt the interpreter with an error message and return interrupt code */
    RXSIGNAL_RESPONSE_SILENT_HALT   /* Halt the interpreter without any message - return 0 */
} interrupt_response;

/* Interrupt Table Entry */
typedef struct interrupt_entry {
    interrupt_response response;    /* Response to the interrupt */
    proc_runtime *function;         /* Address of the function to call */
    size_t jump;                    /* Address to jump to */
    stack_frame *frame;             /* Frame that owns branch/jump handlers */
    size_t value_register;          /* Destination register for branch handlers with a signal object */
    struct interrupt_saved_entry *stack_marker; /* Saved-handler stack at branch scope entry */
} interrupt_entry;

typedef struct interrupt_saved_entry {
    unsigned char signal;
    interrupt_entry entry;
    struct interrupt_saved_entry *next;
} interrupt_saved_entry;

typedef struct rxvm_interface_factory_entry {
    char *interface_name;
    size_t interface_name_length;
    char *factory_name;
    size_t factory_name_length;
    char *descriptor;
    size_t descriptor_length;
    rx_callable_signature signature;
    char *class_name;
    size_t class_name_length;
    proc_runtime *match_proc;
    proc_runtime *factory_proc;
} rxvm_interface_factory_entry;

typedef struct rxvm_interface_method_entry {
    char *class_name;
    size_t class_name_length;
    char *descriptor;
    size_t descriptor_length;
    proc_runtime *method_proc;
} rxvm_interface_method_entry;

struct stack_frame {
    rxvm_invocation *invocation; /* Owned checked-call pin, never caller storage. */
    stack_frame *prev_free;
    stack_frame *parent;
    proc_runtime *procedure;
    bin_code *return_pc;
    size_t signal_parent_address; /* Actual suspended PC for a real signal handler; SIZE_MAX otherwise. */
    value *return_reg;
    size_t number_locals;
    size_t nominal_number_locals;
    size_t number_args;
    unsigned char reference_lifetime_flags; /* Reference retirement and ancestor marks for this activation. */
    unsigned char is_interrupt;  /* Set to the interrupt number that the frame is handling (or zero) */
    unsigned char is_interrupt_action; /* Set when an interrupt handler return value is action-aware */
    unsigned char reaper_grace_seen; /* Persistent grace/roster flags in baseline padding */
    uint32_t caller_arg_base; /* First caller call-window argument, or UINT32_MAX */
    interrupt_entry *interrupt_table; /* Inherited table; private after first frame-local mutation */
    unsigned char interrupt_table_owned; /* This frame owns and must release interrupt_table */
    char decimal_loaded_here;
    unsigned char decimal_is_builtin_mc; /* 1 iff decimal is built-in primary mc_decimal */
    interrupt_saved_entry *interrupt_stack; /* Block-scoped saved interrupt handlers */
    numeric_context num_context; /* Numeric context for the procedure */
    struct decplugin *decimal;
    struct uniplugin *unicode;
    char unicode_loaded_here;
    value **baselocals; /* Initial / base / fixed local pointers */
    value **locals;     /* Locals pointer mapping (after links) */
};

#if UINTPTR_MAX == UINT64_MAX
typedef char rxvm_stack_frame_must_remain_176_bytes[
        sizeof(stack_frame) == 176u ? 1 : -1];
#endif

#ifdef NDEBUG  // RELEASE
    #define DEBUG(...) (void)0
#else          // DEBUG
    #define DEBUG(...) if (context->debug_mode) fprintf(stderr, __VA_ARGS__)
#endif

#define RXERROR(...)   { fprintf(stderr, __VA_ARGS__); goto SIGNAL; }
#define MAP_ADDR(instr, op1, op2, op3, target, msg)             \
                instruction = src_inst(instr, op1,op2,op3);     \
                address_map[instruction->opcode] = target;

#define VM_CANONICAL_INDEX(pointer_) ((size_t)((pointer_) - current_execution_base))
#define VM_CANONICAL_POINTER(index_) (current_canonical_base + (size_t)(index_))
#define VM_EXECUTION_POINTER(index_) (current_execution_base + (size_t)(index_))

#ifdef CREXX_VM_COMPACT
#define VM_MODULE_EXECUTION_BASE(module_) ((module_)->segment.binary)
#else
#define VM_MODULE_EXECUTION_BASE(module_) ((module_)->execution_image)
#endif

#ifndef NDEBUG
#define VM_ASSERT_ACTIVE_FRAME()                                                \
    do {                                                                        \
        assert(current_frame);                                                  \
        assert(current_frame->procedure);                                       \
        assert(current_frame->procedure->binarySpace == current_binary_space);  \
        assert(current_binary_space->module == current_module);                 \
        assert(current_binary_space->binary == current_canonical_base);         \
        assert(current_execution_base == VM_MODULE_EXECUTION_BASE(current_module)); \
        assert(current_binary_space->const_pool == current_const_pool);         \
        assert(current_frame->locals == current_locals);                        \
    } while (0)
#else
#define VM_ASSERT_ACTIVE_FRAME() ((void)0)
#endif

#define VM_ACTIVATE_FRAME(frame_, reason_)                                      \
    do {                                                                        \
        stack_frame *vm_frame__ = (frame_);                                     \
        current_frame = vm_frame__;                                             \
        current_binary_space = vm_frame__->procedure->binarySpace;              \
        current_module = current_binary_space->module;                          \
        if (__builtin_expect(current_module->state < RXVM_MOD_THREADED, 0)) {   \
            if (!VM_PREPARE_EXECUTION_IMAGE(current_module)) {                  \
                fprintf(stderr, "Invalid or unsealed qualified procedure operand in RXBIN image\n"); \
                rc = RXSIGNAL_RXBIN_CORRUPTION;                                 \
                RXVM_HANDLER_FINISH();                                          \
            }                                                                   \
        }                                                                       \
        current_execution_base = VM_MODULE_EXECUTION_BASE(current_module);      \
        current_canonical_base = current_binary_space->binary;                  \
        current_const_pool = current_binary_space->const_pool;                  \
        current_locals = vm_frame__->locals;                                    \
        VM_ASSERT_ACTIVE_FRAME();                                               \
        RXVM_INSTRUMENTATION_FRAME_ACTIVATE(                                    \
                vm_frame__,                                                     \
                current_module->module_number,                                  \
                vm_frame__->procedure->start,                                   \
                (reason_));                                                     \
    } while (0)

#define VM_DEACTIVATE_FRAME()                                                   \
    do {                                                                        \
        RXVM_INSTRUMENTATION_INSTRUCTION_TERMINAL(                              \
                current_module ? current_module->module_number : 0,             \
                (current_execution_base && pc)                                  \
                    ? VM_CANONICAL_INDEX(pc) : 0,                               \
                RXVM_TRANSITION_TERMINAL);                                      \
        current_frame = 0;                                                      \
        current_binary_space = 0;                                               \
        current_module = 0;                                                     \
        current_execution_base = 0;                                             \
        current_canonical_base = 0;                                             \
        current_const_pool = 0;                                                 \
        current_locals = 0;                                                     \
    } while (0)

#define VM_ACTIVATE_FRAME_OR_NULL(frame_, reason_)                              \
    do {                                                                        \
        stack_frame *vm_frame_or_null__ = (frame_);                             \
        if (vm_frame_or_null__) VM_ACTIVATE_FRAME(vm_frame_or_null__, reason_); \
        else VM_DEACTIVATE_FRAME();                                             \
    } while (0)

#ifdef NTHREADED

#define START_OF_INSTRUCTIONS CASE_START:; switch ((instructions)(pc->instruction.opcode)) {
#define END_OF_INSTRUCTIONS default: SET_SIGNAL(RXSIGNAL_UNKNOWN_INSTRUCTION); DISPATCH; }
#define START_INSTRUCTION(inst) case OP_ ## inst: RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(current_module->module_number, VM_CANONICAL_INDEX(pc), OP_ ## inst, RXVM_HANDLER_IS_INLINE(inst));
#define START_INTERRUPT INTERRUPT: RXVM_INSTRUMENTATION_INTERRUPT_SCAN_BEGIN(current_module->module_number, VM_CANONICAL_INDEX(pc));
#define END_INTERRUPT do { goto CASE_START; } while (0);
#define VM_RESOLVE_SELECTED() do { } while (0)
#define VM_DISPATCH_TARGET() goto CASE_START

#else

#define START_OF_INSTRUCTIONS
#define END_OF_INSTRUCTIONS
#define START_INSTRUCTION(inst) inst: RXVM_INSTRUMENTATION_INSTRUCTION_BEGIN(current_module->module_number, VM_CANONICAL_INDEX(pc), OP_ ## inst, RXVM_HANDLER_IS_INLINE(inst));
#define START_INTERRUPT INTERRUPT: RXVM_INSTRUMENTATION_INTERRUPT_SCAN_BEGIN(current_module->module_number, VM_CANONICAL_INDEX(pc));
#define END_INTERRUPT do { goto *next_inst; } while (0);
#define VM_RESOLVE_SELECTED()                                                   \
    do {                                                                        \
        next_inst = next_pc->handler;                                           \
    } while (0)
#define VM_DISPATCH_TARGET() goto *next_inst

#endif

#define VM_ADVANCE(operand_count_)                                              \
    do {                                                                        \
        size_t vm_operand_count__ = (size_t)(operand_count_);                   \
        next_pc = pc + vm_operand_count__ + 1;                                  \
        VM_RESOLVE_SELECTED();                                                  \
        RXVM_INSTRUMENTATION_TRANSITION(RXVM_TRANSITION_SEQUENTIAL);            \
    } while (0)

/* Owner-specific semantic progress hook. The accepted E4 owner and the
 * ordinary outlined-handler facade leave it empty. A separately emitted
 * targetable compatibility owner redefines it while expanding its handlers. */
#ifndef RXVM_CONTROL_FLOW_SAFEPOINT
#define RXVM_CONTROL_FLOW_SAFEPOINT(target_, reason_)                           \
    do {                                                                        \
        (void)(target_);                                                        \
        (void)(reason_);                                                        \
    } while (0)
#endif

#ifndef RXVM_EXTERNAL_SAFEPOINT
#define RXVM_EXTERNAL_SAFEPOINT() RXVM_REAPER_SAFEPOINT()
#endif

/* Expanded only at completed return/unwind/native boundaries, never dispatch. */
#define RXVM_REAPER_SAFEPOINT()                                                \
    do {                                                                      \
        if (context->reaper.pending &&                                        \
                context->worker.execution_depth == 1u)                        \
            rxvm_reaper_safe_point(context);                                  \
    } while (0)

/* Generic RETURN is used only by cold signal paths; ordinary RET uses the
 * dedicated VM_SELECT_RETURN countdown continuation below. */
#define RXVM_REAPER_TRANSITION(reason_)                                       \
    do {                                                                      \
        if ((reason_) == RXVM_TRANSITION_RETURN ||                             \
                (reason_) == RXVM_TRANSITION_INTERRUPT_ENTRY)                  \
            RXVM_REAPER_SAFEPOINT();                                          \
    } while (0)

#if UINTPTR_MAX == UINT64_MAX
#define RXVM_REAPER_COUNTDOWN(context_) ((context_)->worker.reaper_countdown)
#else
#define RXVM_REAPER_COUNTDOWN(context_) ((context_)->reaper.countdown)
#endif

/* Ordinary continuing return: one canonical decrement and its zero edge. */
#define RXVM_REAPER_CONTINUING_RETURN()                                        \
    do {                                                                      \
        if (--RXVM_REAPER_COUNTDOWN(context) == 0u)                             \
            rxvm_reaper_retirement_due(context);                              \
    } while (0)

#define VM_SELECT_INDEX(index_, reason_)                                        \
    do {                                                                        \
        size_t vm_index__ = (size_t)(index_);                                   \
        next_pc = VM_EXECUTION_POINTER(vm_index__);                             \
        VM_RESOLVE_SELECTED();                                                  \
        RXVM_INSTRUMENTATION_TRANSITION(reason_);                               \
        RXVM_REAPER_TRANSITION(reason_);                                       \
        RXVM_CONTROL_FLOW_SAFEPOINT(next_pc, (reason_));                        \
    } while (0)

#define VM_SELECT_POINTER(pointer_, reason_)                                    \
    do {                                                                        \
        bin_code *vm_pointer__ = (pointer_);                                    \
        next_pc = vm_pointer__;                                                 \
        VM_RESOLVE_SELECTED();                                                  \
        RXVM_INSTRUMENTATION_TRANSITION(reason_);                               \
        RXVM_REAPER_TRANSITION(reason_);                                       \
        RXVM_CONTROL_FLOW_SAFEPOINT(next_pc, (reason_));                        \
    } while (0)

/* A continuing RET counts before sparse observation can dispatch an interrupt.
 * Unlike cold signal/unwind completion, this has no ordinary pending test. */
#define VM_SELECT_RETURN(pointer_)                                            \
    do {                                                                      \
        bin_code *vm_return_pointer__ = (pointer_);                            \
        next_pc = vm_return_pointer__;                                        \
        VM_RESOLVE_SELECTED();                                                \
        RXVM_INSTRUMENTATION_TRANSITION(RXVM_TRANSITION_RETURN);                \
        RXVM_REAPER_CONTINUING_RETURN();                                       \
        RXVM_CONTROL_FLOW_SAFEPOINT(next_pc, RXVM_TRANSITION_RETURN);           \
    } while (0)

#define RXVM_DISPATCH_PREPARE()                                                 \
    do {                                                                        \
        RXVM_INSTRUMENTATION_INSTRUCTION_RETIRE(                                \
                current_module->module_number, VM_CANONICAL_INDEX(next_pc),     \
                RXVM_INSTRUMENTATION_CURRENT_TRANSITION());                     \
        pc = next_pc;                                                           \
        RXVM_INSTRUMENTATION_INTERRUPT_POLL();                                  \
    } while (0)

#define RXVM_OWNER_DISPATCH()                                                   \
    do {                                                                        \
        RXVM_DISPATCH_PREPARE();                                                \
        if (pending_interrupts && !current_frame->is_interrupt)                 \
            goto INTERRUPT;                                                     \
        VM_DISPATCH_TARGET();                                                   \
    } while (0)

#define DISPATCH RXVM_OWNER_DISPATCH()

#define RXVM_RESUME_INTERRUPTED_PREPARE(signal_)                                \
    do {                                                                        \
        unsigned char vm_signal__ = (unsigned char)(signal_);                   \
        RXVM_INSTRUMENTATION_INSTRUCTION_RETIRE(                                \
                current_module->module_number, VM_CANONICAL_INDEX(next_pc),     \
                RXVM_TRANSITION_INTERRUPT_RESUME);                              \
        pc = next_pc;                                                           \
        RXVM_INSTRUMENTATION_INTERRUPT_RESUME(                                  \
                vm_signal__, current_module->module_number,                     \
                VM_CANONICAL_INDEX(pc));                                        \
    } while (0)

#define RXVM_OWNER_RESUME_INTERRUPTED(signal_)                                  \
    do {                                                                        \
        RXVM_RESUME_INTERRUPTED_PREPARE(signal_);                               \
        VM_DISPATCH_TARGET();                                                   \
    } while (0)

#define VM_RESUME_INTERRUPTED(signal_) RXVM_OWNER_RESUME_INTERRUPTED(signal_)

/* Handler functions override these owner continuations with explicit result
 * codes. Keeping the names in shared helper macros lets the same instruction
 * text compile inline in run() or behind a normal call boundary. */
#define RXVM_HANDLER_FINISH() goto interprt_finished
#define RXVM_HANDLER_INTERRUPT_TABLE_OOM() goto interrupt_table_oom

#define REG_OP(n)                    current_locals[(pc+(n))->index]
#define REG_VAL(n)                   current_locals[n]
#define REG_IDX(n)                   (pc+(n))->index
#define INT_OP(n)                    (pc+(n))->iconst
#define FLOAT_OP(n)                  FLOAT_CONST_VALUE(current_const_pool, (pc+(n))->index)

#define CONSTSTRING_OP(n)            ((string_constant *)(current_const_pool + (pc+(n))->index))
#ifdef CREXX_VM_COMPACT
#define PROC_OP(n)                   (rxvm_get_module_runtime_procedure(current_module, (pc+(n))->index))
#else
#define PROC_OP(n)                   ((proc_runtime *)((pc+(n))->handler))
#endif
#define INT_VAL(vx)                  (rxvm_get_int((vx)))
#define FLOAT_VAL(vx)                (__builtin_expect((vx)->kind == RXVM_VAL_FLOAT64, 1) ? (vx)->u.float_value : 0.0)

//
// PEJ Macros   April 2021

#define REG_RETURN_INT(val)        { set_int(REG_OP(1),val);}
#define REG_RETURN_FLOAT(val)      { set_float(REG_OP(1),val);  }
#define REG_RETURN_STRING(val)     { set_const_string(REG_OP(1), val);}

#define REG_RET_CHAR(val)          { v1=REG_OP(1); if (v1) set_char(v1,val);                               \
                                    else REG_OP(1) = value_char_f(current_frame,val); }
// TODO: String to integer just for real integers, or stop converting at "."
// maximum size of rxinteger is 20 digits plus sign
// maximum size of double is about 16 decimal digits plus sign

#define S2INT(t,s)                 { if (rxvm_str_len(s)>20)  goto convlength;                         \
                                    null_terminate_string_buffer((s));                                  \
                                    (t) = strtol(rxvm_str_ptr(s), &converr, 0);                         \
                                    if (converr[0] != '\0' && converr[0]!='.') goto converror; }

#define S2FLOAT(t,s)              { if (rxvm_str_len(s)>16)  goto convlength;                          \
                                    null_terminate_string_buffer((s));                                  \
                                    (t) = strtod(rxvm_str_ptr(s), &converr);                            \
                                    if (converr[0] != '\0') goto converror; }

#define CONV2INT(i,v)             { S2INT(i,v); }

#define CONV2FLOAT(i,v)           { S2FLOAT(i,v); }                                               \
                                                                                                      \
// Get Character
#ifndef NUTF8
  #define GETSTRCHAR(c,v,p) {(c) = string_get_codepoint_at((v),(size_t)(p));}
#else
  #define GETSTRCHAR(c,v,p) {c=rxvm_str_ptr(v)[(p)]; }
#endif

#ifndef NUTF8
  #define GETSTRLEN(i,v)   { i = (rxinteger) rxvm_str_chars(v); }
#else
  #define GETSTRLEN(i,v)   { i = (rxinteger) rxvm_str_len(v); }
#endif

#define PUTSTRLEN(v,i)      { string_set_ascii_length((v), (size_t)(i)); }



// TODO PEJ what kind of checks must be performed in runtime/debug mode
#define REG_TEST(v)            { if (!(v)) goto notreg; }
#define op1R                     (REG_OP(1))
#define op2R                     (REG_OP(2))
#define op3R                     (REG_OP(3))
#define op4R                     (REG_OP(4))
#define op1I                     (INT_OP(1))
#define op2I                     (INT_OP(2))
#define op3I                     (INT_OP(3))
#define op1F                     (FLOAT_OP(1))
#define op2F                     (FLOAT_OP(2))
#define op3F                     (FLOAT_OP(3))
#define op1S                     (CONSTSTRING_OP(1))
#define op2S                     (CONSTSTRING_OP(2))
#define op3S                     (CONSTSTRING_OP(3))
#define op1RI                    (INT_VAL(op1R))
#define op2RI                    (INT_VAL(op2R))
#define op3RI                    (INT_VAL(op3R))
#define op4RI                    (INT_VAL(op4R))
#define op2RF                    (FLOAT_VAL(op2R))
#define op3RF                    (FLOAT_VAL(op3R))
#define REG_OP_TEST(v,n)        { (v) = REG_OP(n);}
//#define REG_OP_TEST_INT(v,n)   { (v) = REG_OP(n); REG_TEST(v);                                      \
//                                 if ((v)->status.type_int==0)  goto notint; }
//#define REG_OP_TEST_FLOAT(v,n)  { (v) = REG_OP(n); REG_TEST(v);                                      \
//                                   if ((v)->status.type_float==0)  goto notfloat; }
#define REG_OP_TEST_INT(v,n)    { (v) = REG_OP(n);}
#define REG_OP_TEST_FLOAT(v,n)  { (v) = REG_OP(n);}

/*
 * Mutable state reached by native callbacks while this VM owns the current
 * thread.  The TLS locator in rxvmactive.c contains no VM state: it only
 * identifies this context after the worker-affinity check has succeeded.
 */
typedef struct rxvm_diagnostic_callout_scope {
    struct rxvm_diagnostic_callout_scope *previous;
    struct rxvm_context *context;
    stack_frame *frame;
    rxinteger module_number, address;
    unsigned char has_callsite;
} rxvm_diagnostic_callout_scope;

enum { RXVM_CAPTURE_MESSAGE_BYTES = 128 };

/* Private synchronous output: owned bytes and canonical coordinates only. */
typedef struct rxvm_captured_signal {
    int code;
    rxinteger module_number, address;
    size_t message_length;
    unsigned char has_location, message_truncated;
    char message[RXVM_CAPTURE_MESSAGE_BYTES + 1];
} rxvm_captured_signal;

typedef struct rxvm_active_state {
    void *rxvml_context;
    void *rxpa_context;
    void *rxpa_pool_head;
    void *crexx_command_state;
    say_exit_bytes_func say_exit_bytes;
    volatile sig_atomic_t *pending_interrupts;
    /* Immutable, worker-owned compatibility carrier selected before prepare.
     * NULL keeps the accepted ordinary/native owner; non-NULL selects the
     * private sparse compatibility owner for this context. */
    volatile sig_atomic_t *compatibility_interrupts;
    /* Private E5 mailbox bridge. The native handler/APC writes only the
     * execution-local wake bit; the cold route and sparse owner claim the
     * correlated worker mailbox through this worker-owned callback. */
    void *external_mailbox_owner;
    sig_atomic_t (*external_mailbox_claim)(void *owner);
    /* Optional synchronous callback outcome, scoped by run_with_signal(). */
    int *callback_signal;
    rxvm_captured_signal *callback_capture;
    rxvm_invocation_boundary *invocation_boundary; /* Stack-scoped native entry. */
    value *invocation_fault_sink; /* Scoped checked-entry initializer failure. */
    proc_runtime *invocation_fault_entry; /* Exact initializer run owner. */
    value *callback_diagnostic; /* This synchronous callback's private owner. */
    rxvm_diagnostic_callout_scope *diagnostic_callout;
    /* Host-owned leaf callback; see rxvml_set_context_output_writer(). */
    int (*output_writer)(int stream, const char *bytes, size_t length,
                         void *userdata);
    void *output_userdata;
} rxvm_active_state;

/* Runtime context */
typedef struct rxvm_context {
    rxvm_worker worker;
    unsigned char owns_runtime;
    rxvm_program_generation *program_generation;
    char *location;
    /* Trusted, semicolon-separated RXPA provider-manifest directories. */
    char *provider_location;
    /* Packaged RXBIN dependency hints are followed by default. */
    unsigned char autoload_enabled;
    char **autoloaded_artifacts;
    size_t autoloaded_artifact_count;
    size_t autoloaded_artifact_capacity;
    size_t num_modules;
    size_t module_buffer_size;
    module **modules;
    struct avl_tree_node *exposed_proc_tree;
    struct avl_tree_node *exposed_reg_tree;
    char debug_mode;
    unsigned char command_entry_pending; /* Cleared on entry to the command's main frame. */

    /* Extra fields for direct procedure call */
    proc_runtime *ext_proc;
    int ext_argc;
    value **ext_args;
    value *ext_ret;
    int prepare_only;

    rxvm_interface_factory_entry *interface_factories;
    size_t num_interface_factories;
    size_t interface_factory_capacity;
    rxvm_interface_method_entry *interface_methods;
    size_t num_interface_methods;
    size_t interface_method_capacity;
    rxvm_graph_binding **graph_bindings;
    size_t graph_binding_count;
    size_t graph_binding_capacity;
    uint64_t semantic_generation;
    struct rxvm_socket_registry *socket_registry;
    rxvm_reference_context references;
    char link_dirty;
    char interface_method_registry_dirty;
    char interface_factory_registry_dirty;
    size_t initializer_depth;
    module *current_initializer_module;
    size_t initialized_module_count;
    /* Append worker-owned state so established hot-field offsets stay fixed. */
    rxvm_active_state active;
    rxvmplugin_instance_set plugin_instances;
    struct rxpa_library_reference *rxpa_libraries;
    rxpa_session_instance *rxpa_sessions;
    rxpa_session_call_binding *rxpa_session_bindings;
    rxpa_compatibility_context rxpa_compatibility;
    struct rxvm_channel_context *channel_context;
    /* Exact active initializer run; a context-global module alone cannot
     * authorize calls while that module is INITIALIZING. */
    proc_runtime *initializer_entry_procedure;
    size_t initializer_entry_depth;
    /* Cold collector state never shifts established runtime field offsets. */
    rxvm_reaper_state reaper;
    /* Cold JIT/forge options at context tail preserve hot field offsets. */
    unsigned char jit_mode;      /* 0 = env default, 1 = force off, 2 = force auto */
    unsigned char forge_package_count;
    size_t *autoloaded_mod_begin;
    size_t *autoloaded_mod_end;
    const void *forge_packages[16]; /* registered const rxvm_forge_package_v1 * descriptors */
    size_t forge_package_mod_begin[16]; /* direct loaded module range [begin, end), or 0/0 when external */
    size_t forge_package_mod_end[16];
    proc_runtime *snapshot_main_proc; /* direct main() pointer when loaded from closed-world snapshot */
    /* Cold RFAM-R1 fiber, heap-root & checkpoint state at tail preserves hot offsets. */
    struct rxvm_fiber_table *fibers;
    stack_frame *c_entry_root_frame;
    proc_runtime *checkpoint_proc;
    char *checkpoint_symbol;
    uint64_t checkpoint_generation;
    void *active_jit_state;
    void (*active_jit_scan_frames)(void *jit_state,
                                   void (*visit_frame)(stack_frame *frame, void *userdata),
                                   void *userdata);
    uint32_t auto_subcall_depth;
    unsigned char checkpoint_armed;
    unsigned char checkpoint_active;
    unsigned char heap_handles_ever_used;
    int (*main_thread_executor)(void (*work)(void *), void *work_userdata,
                                void *userdata);
    void *main_thread_userdata;
    unsigned char is_worker_context;
    unsigned char snapshot_exports_unregistered;
#ifdef CREXX_VM_PROFILING
    /* Keep optional build-local fields last so existing field offsets stay stable. */
    char profile_mode;
    const char *profile_output;
    const char *profile_select;
    int profile_panel_error;
    unsigned int sequence_count;
    const char *sequence_output;
#endif
} rxvm_context;

/* Function to get signal text from a signal code  */
char* rxvm_getsignaltext(rxsignal signal);

/* Function to get a signal code from a signal text */
rxsignal rxvm_getsignalcode(char* signalText);

int initialz();
int finalize();
int run(rxvm_context *context, int argc, char *argv[]);
/* CLI/Forge launch errors use status 2. Preserve signed results after entry. */
int rxvm_run_command(rxvm_context *context, int argc, char *argv[]);
int rxvm_register_forge_package(rxvm_context *context, const void *forge_pkg);
int rxvm_register_forge_package_range(rxvm_context *context,
                                      const void *forge_pkg,
                                      size_t mod_begin,
                                      size_t mod_end);
int rxvm_forge_compile_context_unit(rxvm_context *context,
                                    size_t compile_mod_begin,
                                    size_t compile_mod_end,
                                    uint32_t base_proc_id,
                                    int is_library_pkg,
                                    uint32_t target_kind,
                                    const unsigned char *rxbin_data,
                                    size_t rxbin_size,
                                    const char *package_symbol,
                                    const char *sym_prefix,
                                    const char *output_object_path,
                                    int opt_level,
                                    const uint32_t *module_base_overrides,
                                    int emit_main_entry,
                                    uint32_t extra_pkg_count,
                                    const char *const *extra_pkg_symbols,
                                    int strip_mode);
/* Preserve normal program status while reporting an unhandled VM signal
 * separately to an embedding host. */
int rxvm_run_capturing_signal(rxvm_context *context, int argc, char *argv[],
                              int *signal_out, rxvm_captured_signal *capture_out);
/* Existing canonical VM signal names; NULL for an unknown code. */
const char *interrupt_to_string(unsigned char interrupt);
/* Internal typed external-call boundary: zero means successful RETURN;
 * genuine signals/startup/EXIT failures remain distinct from value fields. */
int rxvm_run_external_status(rxvm_context *context, int argc, char *argv[]);

/* Checked thread-local locator for the worker-owned active VM context. */
rxvm_context *rxvm_active_context_current(void);
rxvm_context *rxvm_active_context_enter(rxvm_context *context);
void rxvm_active_context_leave(rxvm_context *previous_context);

/* Initialise modules context */
void rxinimod(rxvm_context *context);
int rxinimod_runtime(rxvm_context *context, rxvm_runtime *runtime);
rxvm_context *rxvm_context_create_in_runtime(rxvm_runtime *runtime);

/* Free Module Context */
void rxfremod(rxvm_context *context);
void completely_free_frame(stack_frame *frame);
/* Private completed-transition service; deterministic controls stay internal. */
void rxvm_reaper_safe_point(rxvm_context *context);
void rxvm_reaper_retirement_due(rxvm_context *context);
/* Private checked conversion used by the cold Windows clock and its fixture. */
int rxvm_reaper_counter_ns(uint64_t ticks, uint64_t frequency, uint64_t *out);

/* Link a loaded module */
void rxvm_link_module(rxvm_context *context, size_t module_number_to_link);
void rxvm_link_register_module(rxvm_context *context, size_t module_number_to_link);
void rxvm_link_resolve_unresolved(rxvm_context *context);
struct rxvm_meta_index *rxvm_ensure_module_meta_index(module *mod);
void rxvm_ensure_module_dynamic_site_caches(module *mod);
int rxvm_load_forge_snapshot(rxvm_context *context, const void *forge_pkg);
void rxvm_register_linked_snapshot_exports(rxvm_context *context);
void rxvm_rebuild_interface_factory_registry(rxvm_context *context);
void rxvm_rebuild_interface_method_registry(rxvm_context *context);
void rxvm_populate_graph_binding_factories(rxvm_context *context, rxvm_graph_binding *binding);
void rxvm_rebuild_graph_bindings(rxvm_context *context);
void rxvm_free_graph_bindings(rxvm_context *context);

/* Loads a new module
 * returns 0  - Error
 *         >0 - Last Module Number loaded (1 based) (more than one might have been loaded ...)  */
int rxldmod(rxvm_context *context, char *new_module_file);

/* Loads one declared provider and verifies its manifest identity before its
 * initializer is allowed to register procedures. */
int rxldmod_provider(rxvm_context *context, char *provider_file,
                     const char *expected_provider_id);

/* Resolves RXBIN META_PROVIDER requirements before ordinary procedure link. */
int rxvm_resolve_provider_dependencies(rxvm_context *context);
/* Loads exact <artifact>.rxbin hints for imports still unresolved after the
 * currently loaded/embedded module set has linked. Returns loads, or -1. */
int rxvm_resolve_autoload_dependencies(rxvm_context *context);

/* Loads a module from a memory buffer
 * returns 0  - Error
 *         >0 - Last Module Number loaded (1 based) (more than one might have been loaded ...)  */
int rxldmodm(rxvm_context *context, char *buffer_start, size_t buffer_length);

/* Loads statically loaded plugins
 * returns -1  - Error
 *         >=0 - Last Module Number loaded (1 based) (more than one, or none, might have been loaded ...)  */
int rxldmodp(rxvm_context *context);

/* Runs pending source-declared initializers. The callee form is used by the
 * interpreter while another initializer is already executing. */
int rxvm_initialize(rxvm_context *context);
int rxvm_ensure_callee_initialized(rxvm_context *context,
                                   module *caller,
                                   proc_runtime *callee);

/* Synchronously invoke a descriptor-selected method on a live runtime object.
 * Returns an RXPA/rxsignal code: SIGNAL_NONE on successful invocation, or a
 * setup, resolution, or unhandled method signal code. The method's own return
 * value is copied to result; ordinary non-zero integer returns are not treated
 * as signals. */
int rxvm_invoke_method_descriptor(rxvm_context *context,
                                  value *receiver,
                                  const char *method_descriptor,
                                  size_t argc,
                                  value **args,
                                  value *result,
                                  value *diagnostic_out);

/* Private signal-container ownership; never copies visible payload fields. */
void rxvm_signal_diagnostic_copy(value *destination, const value *source);
#ifdef CREXX_VM_INSTRUMENTATION_TEST
void rxvm_signal_instruction_test_fail_after(size_t allocations);
void rxvm_signal_instruction_test_reset(void);
void rxvm_signal_instruction_test_observe(
        void (*observer)(const stack_frame *, void *), void *userdata);
void rxvm_signal_diagnostic_test_fail_after(size_t operations);
void rxvm_signal_diagnostic_test_reset(void);
int rxvm_signal_diagnostic_test_state(const value *container);
size_t rxvm_signal_diagnostic_test_count(const value *container);
size_t rxvm_signal_diagnostic_test_live_owners(void);
#endif

/* Function to call a native RXPA (CREXX Plugin Architecture) function */
void rxvm_callfunc_direct(void* function, int args, value** argv,
                          value* ret, value* signal);
void rxvm_callfunc_direct_main_thread(void* function, int args, value** argv,
                                      value* ret, value* signal);
void rxvm_callfunc_legacy_direct(void* function, int args, value** argv,
                                 value* ret, value* signal);
void rxvm_callfunc_legacy_direct_main_thread(void* function, int args, value** argv,
                                             value* ret, value* signal);
void rxvm_callfunc(void* function, int args, value** argv, value* ret, value* signal);
void rxvm_callfunc_main_thread(void* function, int args, value** argv,
                               value* ret, value* signal);
void rxvm_callfunc_session(void* binding, int args, value** argv,
                           value* ret, value* signal);
void rxvm_callfunc_capabilities(void* function, uint32_t capabilities,
                                int args, value** argv, value* ret, value* signal);
RX_INLINE void rxvm_call_native_procedure(proc_runtime *procedure, int args,
                                          value **argv, value *ret,
                                          value *signal) {
    assert(procedure && procedure->native_invoker);
    procedure->native_invoker((void *)procedure->start,
                              args, argv, ret, signal);
}

/* The interpreter owns checked child entry. Generated calls to the submission
 * service must return to it before dispatching the provider. */
int rxvm_native_requires_interpreter(const proc_runtime *procedure);

/* Dispatch one native CALL in its caller's diagnostic and invocation scopes.
 * call_pc is the canonical instruction index in caller's module. A synchronous
 * fault is returned in signal. Only a submitted bytecode child remains owned
 * by the caller on return: enter it with the returned request pin. */
rxvm_invocation *rxvm_scoped_native_call(rxvm_context *context, stack_frame *caller,
                                         size_t call_pc, proc_runtime *procedure,
                                         int argc, value **argv, value *result,
                                         value *signal);

/* Deliver an isolated ignored synchronous RXPA signal in generated code. The
 * call and successor indices name the installed caller image. Returns zero
 * when the interpreter must arbitrate pending signals or deliver the fault. */
int rxvm_consume_ignored_native_signal(void *host_env, const stack_frame *caller,
                                      size_t call_pc, size_t next_pc, value *signal);

/* Private structure for output to string thread */
typedef struct redirect REDIRECT;
struct rxvm_byte_endpoint;

/* Resolve an internal native-payload redirect endpoint value. */
REDIRECT *rxspawn_redirect_from_value(value *redirect_reg);

#ifndef CREXX_VM_SINGLE_THREADED
/* Private reusable child-I/O adapters. Their background owners retain only a
 * C byte endpoint plus copied bytes; they never retain a live Rexx value. */
REDIRECT *rxspawn_redirect_from_byte_endpoint(
        struct rxvm_byte_endpoint *endpoint,
        const atomic_uchar *cancelled);
REDIRECT *rxspawn_redirect_to_byte_endpoint(
        struct rxvm_byte_endpoint *endpoint,
        const atomic_uchar *cancelled);
int rxspawn_redirect_byte_endpoint_destroy(REDIRECT *redirect);
int rxspawn_redirect_write_close(REDIRECT *redirect,
                                 const char *data,
                                 size_t length);

#endif

/* Get Environment Value
 * Sets value (null terminated) (and a handle) from env variable name length name_length (not null terminated)
 * Value can be set to point to a zero length string (if the variable is not set)
 *
 * Returns 1 if value should be free()d, 0 for borrowed/absent values, or
 * -1/errno on a native environment failure.
 */
int getEnvVal(char **value, char *name, size_t name_length);

/*
 * - A pin, pout or perr does not need to be specified ... in this case the std streams are used.
 * - Command contains the commands string to execute
 * - rc will contain the return code from the command
 * - errorText contains a descriptive text of any error in the spawn
 *   (i.e. NOT from the executed child process). This is set if this returns
 *   a non-zero return code.
 *
 * Return codes
 *  0 - SHELLSPAWN_OK         - All OK
 *  4 - SHELLSPAWN_NOFOUND    - The command was not found
 *  5 - SHELLSPAWN_FAILURE    - Spawn failed unexpectedly (see error text for details)
*/
int shellspawn(const char *command,
               REDIRECT* pIn,
               REDIRECT* pOut,
               REDIRECT* pErr,
               value* variables,
               value* crexx_bindings,
               int mode,
               int *rc,
               char **errorText);

#ifndef CREXX_VM_SINGLE_THREADED
int shellspawn_snapshot(const char *command,
                        REDIRECT *pIn,
                        REDIRECT *pOut,
                        REDIRECT *pErr,
                        const char *working_directory,
                        const char *const *environment,
                        int mode,
                        int64_t wait_microseconds,
                        const atomic_uchar *cancelled,
                        atomic_uchar *input_stopped,
                        atomic_uchar *output_stopped,
                        int *termination_reason,
                        int *rc,
                        char **errorText);

int shellspawn_snapshot_bindings(const char *command,
                                 REDIRECT *pIn,
                                 REDIRECT *pOut,
                                 REDIRECT *pErr,
                                 const char *working_directory,
                                 const char *const *environment,
                                 const char *const *crexx_bindings,
                                 size_t crexx_binding_count,
                                 int mode,
                                 int64_t wait_microseconds,
                                 const atomic_uchar *cancelled,
                                 atomic_uchar *input_stopped,
                                 atomic_uchar *output_stopped,
                                 int *termination_reason,
                                 int *rc,
                                 char **errorText);

int shellspawn_argv_snapshot(const char *const *argv,
                             int argc,
                             REDIRECT *pIn,
                             REDIRECT *pOut,
                             REDIRECT *pErr,
                             const char *working_directory,
                             const char *const *environment,
                             int64_t wait_microseconds,
                             const atomic_uchar *cancelled,
                             atomic_uchar *input_stopped,
                             atomic_uchar *output_stopped,
                             int *termination_reason,
                             int *rc,
                             char **errorText);

#endif

// SPAWN Error codes
#define SHELLSPAWN_OK         0
#define SHELLSPAWN_NOFOUND    4
#define SHELLSPAWN_FAILURE    5

// SPAWN execution modes
#define SHELLSPAWN_MODE_PATH              0
#define SHELLSPAWN_MODE_SHELL             1
#define SHELLSPAWN_MODE_CREXX             2
#define SHELLSPAWN_MODE_CONFIGURED_SHELL  3

/* Create a redirect pipe to string */
/* the redirect_reg MUST then be used in shellspawn() to cleanup/free memory */
void redr2str(value* redirect_reg, value* string_reg);

/* Create a redirect pipe to string */
/* the redirect_reg MUST then be used in shellspawn() to cleanup/free memory */
void redr2arr(value* redirect_reg, value* string_reg);

/* Create a redirect pipe from a string */
/* the redirect_reg MUST then be used in shellspawn() to cleanup/free memory */
void str2redr(value* redirect_reg, value* string_reg);

/* Create a redirect pipe from an array */
/* the redirect_reg MUST then be used in shellspawn() to cleanup/free memory */
void arr2redr(value* redirect_reg, value* string_reg);

/* Create a null redirect pipe */
/* In general, he redirect_reg MUST then be used in shellspawn() to cleanup/free memory */
void nullredr(value* redirect_reg);

/* Write to and finalize a redirect endpoint without launching a process. */
int redrwriteclose(value* redirect_reg, const char* data, size_t nBytes);

/* EXIT Function Support */
void rxvm_setsayexit_bytes(say_exit_bytes_func sayExitFunc);
void rxvm_resetsayexit();
void rxvm_say_write(const char *message, size_t length, int newline);
int rxvm_say_write_checked(rxvm_context *context, const char *message,
                           size_t length, int newline);
int rxvm_console_text_write(rxvm_context *context, FILE *stream,
                            const char *bytes, size_t length);
int rxvm_console_flush(rxvm_context *context, FILE *stream);
void rxvm_mprintf(const char* format, ...); /* printf replacement - prints to the say exit function (or stdout) */

/**
 * @brief Enables handling for a specific VM interrupt code.
 * Translates the VM code to an OS signal and registers the master handler.
 * Does nothing if the VM code doesn't map to a catchable OS signal.
 *
 * @param vm_signal The RXSIGNAL_* code to enable.
 * @return 0 on success or if no action is needed, -1 on failure to register handler.
 */
int enable_interrupt(int vm_signal);

/**
 * @brief Sets the specific VM interrupt code to be ignored, meaning the linked OS signal is ignored.
 * Does nothing if the VM code doesn't map to a catchable OS signal.
 *
 * @param vm_signal The RXSIGNAL_* code to ignore.
 * return 0 on success or if no action is needed, -1 on failure to register handler.
 */
int ignore_interrupt(int vm_signal);

/**
 * @brief Restores handling for a specific VM interrupt code.
 * Restores the original signal handler for the corresponding OS signal.
 *
 * @param vm_signal The RXSIGNAL_* code to disable.
 * @return 0 on success or if no action needed, -1 on failure to restore handler.
 */
int restore_interrupt(int vm_signal);

/**
 * @brief Initializes the VM signal handling system.
 * Clears flags, initializes storage, and prepares for enabling interrupts.
 * Should be called once at VM startup.
 * @return 0 on success.
 */
int initialize_vm_signals(void);

/**
 * @brief Cleans up signal handlers, restoring originals for active ones.
 * Intended to be called via atexit or manually before VM shutdown.
 */
void cleanup_vm_signals(void);

/**
 * @brief Sets an interrupt signal.
 * This function is used to set a specific VM interrupt signal.
 * @param signal The signal to set.
 */
void raise_signal(unsigned char signal);

/**
 * @brief Clears an interrupt signal.
 * This function is used to clear a specific VM interrupt signal.
 * @param signal The signal to clear.
 */
void clear_signal(unsigned char signal);

/**
 * Designates the standalone product's main VM as the OS interrupt target.
 * The context must outlive all installed VM OS-signal handlers.
 * @return 0 when bound (including an identical repeat), -1 on conflict.
 */
int rxvm_signal_bind_process_main(rxvm_context *context);

/**
 * Publish/restore the sole execution-local interrupt word for this VM.
 * Nested same-worker execution transfers pending bits between direct slots.
 */
int rxvm_signal_enter_execution(
        rxvm_context *context,
        volatile sig_atomic_t *pending_interrupts,
        volatile sig_atomic_t **previous_pending_interrupts);
int rxvm_signal_leave_execution(
        rxvm_context *context,
        volatile sig_atomic_t *pending_interrupts,
        volatile sig_atomic_t *previous_pending_interrupts);

/* Cold-path pending-word updates that remain atomic against a Windows APC. */
void rxvm_signal_pending_or(
        volatile sig_atomic_t *pending_interrupts,
        sig_atomic_t mask);
void rxvm_signal_pending_and(
        volatile sig_atomic_t *pending_interrupts,
        sig_atomic_t mask);

/** Raise or clear an interrupt on the designated process-main VM. */
void rxvm_signal_raise_process_main(unsigned char signal);
void rxvm_signal_clear_process_main(unsigned char signal);

#endif //CREXX_RXVMINTP_H
