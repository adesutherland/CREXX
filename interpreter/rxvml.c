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

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rxvml.h"
#include "rxvml_inline_private.h"
#include "rxvmintp.h"
#include "rxvm.h"
#include "rxvmvars.h"
#include "rxastree.h"
#include "rxvmplugin.h"
#include "rxsignature.h"
#include "platform.h"

#define RXVML_SECTION_MARK "\xc2\xa7"

typedef struct rxvml_registry_entry {
    value* obj;
    char class_name[256];
} rxvml_registry_entry;

typedef struct rxvml_address_callback_entry {
    char env_name[256];
    char instance_id[256];
    rxvml_address_callback callback;
    rxvml_address_function_callback function_callback;
    rxvml_address_callback_spans callback_spans;
    rxvml_address_function_callback_spans function_callback_spans;
    void* userdata;
} rxvml_address_callback_entry;

typedef struct rxvml_external_call_state {
    proc_runtime* ext_proc;
    int ext_argc;
    value** ext_args;
    value* ext_ret;
    value* ext_borrowed_receiver;
} rxvml_external_call_state;

struct rxvml_inline_procedure {
    rxvml_context *owner;
    struct rxvml_inline_procedure *previous, *next;
    module *module;
    module_file *file;
    proc_runtime *procedure;
    size_t module_number, constant, start, arguments;
    char *name;
    int method;
};

enum {
    RXVML_ADDRESS_BINDING_EXTERNAL_ALIAS = 0,
    RXVML_ADDRESS_BINDING_FLAGS = 1,
    RXVML_ADDRESS_BINDING_INTERNAL_NAME = 2,
    RXVML_ADDRESS_BINDING_KIND = 3,
    RXVML_ADDRESS_BINDING_VALUE = 4,
    RXVML_ADDRESS_BINDING_VALUE_OBJECT = 5,
    RXVML_ADDRESS_BINDING_ATTR_COUNT = 6
};

#include "rxaddress_layout.h"

enum {
    RXVML_ADDRESS_FUNCTION_REQUEST_ARGUMENTS = 0,
    RXVML_ADDRESS_FUNCTION_REQUEST_ENVIRONMENT_NAME = 1,
    RXVML_ADDRESS_FUNCTION_REQUEST_FLAGS = 2,
    RXVML_ADDRESS_FUNCTION_REQUEST_FUNCTION_NAME = 3,
    RXVML_ADDRESS_FUNCTION_REQUEST_SANDBOX = 4,
    RXVML_ADDRESS_FUNCTION_REQUEST_ATTR_COUNT = 5
};

enum {
    RXVML_ADDRESS_FUNCTION_RESPONSE_CONDITION_NAME = 0,
    RXVML_ADDRESS_FUNCTION_RESPONSE_DIAGNOSTIC_COUNT = 1,
    RXVML_ADDRESS_FUNCTION_RESPONSE_DIAGNOSTICS = 2,
    RXVML_ADDRESS_FUNCTION_RESPONSE_RC = 3,
    RXVML_ADDRESS_FUNCTION_RESPONSE_RESULT = 4,
    RXVML_ADDRESS_FUNCTION_RESPONSE_LEGACY_ATTR_COUNT = 5,
    RXVML_ADDRESS_FUNCTION_RESPONSE_HAS_RESULT = 5,
    RXVML_ADDRESS_FUNCTION_RESPONSE_ATTR_COUNT = 6
};

enum {
    RXVML_STANDARD_ADDRESS_SANDBOX_KEY_COUNT = 0,
    RXVML_STANDARD_ADDRESS_SANDBOX_KEYS = 1,
    RXVML_STANDARD_ADDRESS_SANDBOX_PRESENT = 2,
    RXVML_STANDARD_ADDRESS_SANDBOX_VALUES = 3,
    RXVML_STANDARD_ADDRESS_SANDBOX_ATTR_COUNT = 4
};

static const char RXVML_ADDRESS_BINDING_TYPE_NAME[] = "_rxsysb.addressbinding";
static const char RXVML_STANDARD_ADDRESS_SANDBOX_TYPE_NAME[] = "_rxsysb.standardaddresssandbox";
static const char RXVML_STANDARD_ADDRESS_STEM_TYPE_NAME[] = "_rxsysb.standardaddressstem";
static const RxGraphTypeRef RXVML_ADDRESS_BINDING_TYPE = {
    .name = RXVML_ADDRESS_BINDING_TYPE_NAME,
    .name_length = sizeof(RXVML_ADDRESS_BINDING_TYPE_NAME) - 1u,
    .id = RX_GRAPH_NONE
};

struct rxvml_context {
    rxvm_context vm;
    const char* last_error;
    rxvml_registry_entry* registry;
    size_t registry_size;
    rxvml_address_callback_entry* address_callbacks;
    size_t address_callback_size;
    rxvml_inline_callback inline_callback;
    void *inline_userdata;
    int inline_callback_active;
    rxvml_inline_procedure *inline_procedures;
    size_t inline_module_count;
    uint64_t inline_generation;
    int inline_sealed;
    char last_error_text[512];
};

/* This is a context-owned summary of the code captured by this exact call.
 * Do not consult a prior signal payload or retain a live procedure pointer. */
static void rxvml_set_captured_signal_error(rxvml_context* ctx,
                                            int signal_code,
                                            const proc_runtime* proc,
                                            const char* diagnostic_name,
                                            const rxvm_captured_signal* capture) {
    const char* signal_name = NULL;
    const char* procedure = diagnostic_name && diagnostic_name[0]
            ? diagnostic_name : proc && proc->name ? proc->name : "<unknown>";
    size_t length = 0u;
    size_t limit = capture && capture->code == signal_code ? 128u : 320u;
    int truncated;

    if (signal_code > RXSIGNAL_NONE && signal_code < RXSIGNAL_MAX) {
        signal_name = interrupt_to_string((unsigned char)signal_code);
    }
    while (length < limit && procedure[length]) ++length;
    truncated = procedure[length] != '\0';
    if (truncated) {
        /* Loaded names are UTF-8. Do not end the bounded prefix inside a scalar. */
        while (length > 0u &&
               ((unsigned char)procedure[length] & 0xc0u) == 0x80u) --length;
    }
    if (capture && capture->code == signal_code && capture->has_location) {
        (void)snprintf(ctx->last_error_text, sizeof(ctx->last_error_text),
                "VM procedure raised an unhandled signal: code=%d name=%s procedure=%.*s%s message=%s%s module=%lld pc=%lld",
                signal_code, signal_name ? signal_name : "UNKNOWN",
                (int)length, procedure, truncated ? "..." : "",
                capture->message_length ? capture->message : "<empty>",
                capture->message_truncated ? "..." : "",
                (long long)capture->module_number, (long long)capture->address);
    } else if (capture && capture->code == signal_code) {
        (void)snprintf(ctx->last_error_text, sizeof(ctx->last_error_text),
                "VM procedure raised an unhandled signal: code=%d name=%s procedure=%.*s%s message=%s%s location=unknown",
                signal_code, signal_name ? signal_name : "UNKNOWN",
                (int)length, procedure, truncated ? "..." : "",
                capture->message_length ? capture->message : "<empty>",
                capture->message_truncated ? "..." : "");
    } else {
        (void)snprintf(ctx->last_error_text, sizeof(ctx->last_error_text),
                "VM procedure raised an unhandled signal: code=%d name=%s procedure=%.*s%s location=unknown",
                signal_code, signal_name ? signal_name : "UNKNOWN",
                (int)length, procedure, truncated ? "..." : "");
    }
    ctx->last_error = ctx->last_error_text;
}

static rxvml_context* rxvml_current_context(void) {
    rxvm_context* vm = rxvm_active_context_current();
    return vm ? (rxvml_context*)vm->active.rxvml_context : NULL;
}

static int rxvml_inline_context_matches(rxvml_context *ctx) {
    return ctx && ctx->inline_sealed &&
            ctx->vm.num_modules == ctx->inline_module_count &&
            ctx->vm.semantic_generation == ctx->inline_generation &&
            !ctx->vm.link_dirty && !ctx->vm.interface_method_registry_dirty &&
            !ctx->vm.interface_factory_registry_dirty;
}

int rxvml_inline_set_callback(rxvml_context *ctx,
        rxvml_inline_callback callback, void *userdata) {
    if (!ctx || !rxvm_worker_is_current_thread_owner(&ctx->vm.worker) ||
        ctx->inline_callback_active ||
        (callback && !rxvml_inline_context_matches(ctx)) ||
        (callback && ctx->inline_callback)) return -1;
    ctx->inline_callback = callback;
    ctx->inline_userdata = callback ? userdata : NULL;
    return 0;
}

/* rxvml_value is defined as an alias to value in the public header */

static void* rxvml_memory_alloc(rxvml_context* ctx, size_t size) {
    return rxvm_memory_alloc_bytes(
            ctx ? ctx->vm.worker.memory_worker : NULL, size);
}

static void* rxvml_memory_calloc(rxvml_context* ctx,
                                 size_t count,
                                 size_t size) {
    return rxvm_memory_calloc_bytes(ctx ? ctx->vm.worker.memory_worker : NULL,
                                    count, size);
}

static void* rxvml_memory_resize(rxvml_context* ctx,
                                 void* pointer,
                                 size_t copy_size,
                                 size_t new_size) {
    rxvm_memory_worker* worker =
            ctx ? ctx->vm.worker.memory_worker : NULL;
    rxvm_memory_worker* previous = rxvm_memory_enter(worker);
    void* resized = rxvm_memory_resize_bytes(worker, pointer,
                                             copy_size, new_size);
    rxvm_memory_leave(previous);
    return resized;
}

static void rxvml_memory_free(rxvml_context* ctx, void* pointer) {
    rxvm_memory_worker* previous;
    if (!pointer) return;
    previous = rxvm_memory_enter(
            ctx ? ctx->vm.worker.memory_worker : NULL);
    (void)rxvm_memory_release(pointer);
    rxvm_memory_leave(previous);
}

static string_constant* rxvml_get_string_constant(module* mod, size_t offset) {
    string_constant* value;

    if (!mod || offset >= mod->segment.const_size) return NULL;
    value = (string_constant*)(mod->segment.const_pool + offset);
    if (value->base.type != STRING_CONST) return NULL;
    return value;
}

static char* rxvml_ascii_lower_copy(rxvml_context* ctx, const char* value) {
    char* copy;
    size_t i;

    if (!value) return NULL;
    copy = rxvml_memory_alloc(ctx, strlen(value) + 1u);
    if (!copy) return NULL;
    memcpy(copy, value, strlen(value) + 1u);
    for (i = 0; copy[i]; i++) {
        copy[i] = (char)tolower((unsigned char)copy[i]);
    }
    return copy;
}

static int rxvml_ascii_case_equal(const char* left, const char* right) {
    size_t i;

    if (!left || !right) return 0;
    for (i = 0; left[i] && right[i]; i++) {
        if (tolower((unsigned char)left[i]) != tolower((unsigned char)right[i])) return 0;
    }
    return left[i] == right[i];
}

/* Internal helper to find a procedure by name */
static proc_runtime* find_procedure(rxvm_context* ctx, const char* name) {
    proc_runtime* p = NULL;
    if (src_node(ctx->exposed_proc_tree, (char*)name, (size_t*)&p)) {
        return p;
    }
    {
        rxvml_context* library_context = (rxvml_context*)ctx;
        char* lowered = rxvml_ascii_lower_copy(library_context, name);
        if (lowered) {
            if (src_node(ctx->exposed_proc_tree, lowered, (size_t*)&p)) {
                rxvml_memory_free(library_context, lowered);
                return p;
            }
            rxvml_memory_free(library_context, lowered);
        }
    }
    return NULL;
}

static int rxvml_member_name_has_section_prefix(const char* member_name) {
    return member_name &&
           (unsigned char)member_name[0] == 0xc2 &&
           (unsigned char)member_name[1] == 0xa7;
}

static int rxvml_proc_matches_signature(rxvml_context* ctx,
                                        proc_runtime* proc,
                                        const rx_callable_signature* expected);

static int rxvml_member_candidate_matches(const char* symbol_name,
                                          const char* format,
                                          const char* class_name,
                                          const char* member_name) {
    char candidate[1024];
    int written;

    if (!symbol_name || !format || !class_name || !member_name) return 0;
    written = snprintf(candidate, sizeof(candidate), format, class_name, member_name);
    if (written < 0 || (size_t)written >= sizeof(candidate)) return 0;
    return strcmp(symbol_name, candidate) == 0 || rxvml_ascii_case_equal(symbol_name, candidate);
}

static int rxvml_member_symbol_matches(const char* symbol_name,
                                       const char* class_name,
                                       const char* member_name) {
    if (rxvml_member_candidate_matches(symbol_name, "%s.%s", class_name, member_name)) return 1;
    if (rxvml_member_candidate_matches(symbol_name, RXVML_SECTION_MARK "%s.%s", class_name, member_name)) return 1;

    if (!rxvml_member_name_has_section_prefix(member_name)) {
        if (rxvml_member_candidate_matches(symbol_name, "%s." RXVML_SECTION_MARK "%s", class_name, member_name)) return 1;
        if (rxvml_member_candidate_matches(symbol_name, RXVML_SECTION_MARK "%s." RXVML_SECTION_MARK "%s", class_name, member_name)) return 1;
    }

    return 0;
}

static proc_runtime* rxvml_find_member_procedure_by_metadata(rxvml_context* ctx,
                                                            const char* class_name,
                                                            const char* member_name) {
    size_t mod_index;

    if (!ctx || !class_name || !member_name) return NULL;

    for (mod_index = 0; mod_index < ctx->vm.num_modules; mod_index++) {
        module* mod = ctx->vm.modules[mod_index];
        int meta_ix = mod ? mod->meta_head : -1;

        while (meta_ix != -1) {
            meta_entry* meta = (meta_entry*)(mod->segment.const_pool + meta_ix);

            if (meta->base.type == META_FUNC) {
                meta_func_constant* func_meta = (meta_func_constant*)meta;
                string_constant* symbol_name = rxvml_get_string_constant(mod, func_meta->symbol);

                if (symbol_name &&
                    rxvml_member_symbol_matches(symbol_name->string, class_name, member_name)) {
                    return rxvm_get_module_runtime_procedure(mod, func_meta->func);
                }
            }

            meta_ix = meta->next;
        }
    }

    return NULL;
}

static proc_runtime* rxvml_find_procedure_by_metadata(rxvml_context* ctx,
                                                      const rx_callable_signature* expected,
                                                      int* saw_name) {
    size_t mod_index;

    if (saw_name) *saw_name = 0;
    if (!ctx || !expected || !expected->name) return NULL;

    for (mod_index = 0; mod_index < ctx->vm.num_modules; mod_index++) {
        module* mod = ctx->vm.modules[mod_index];
        int meta_ix = mod ? mod->meta_head : -1;

        while (meta_ix != -1) {
            meta_entry* meta = (meta_entry*)(mod->segment.const_pool + meta_ix);

            if (meta->base.type == META_FUNC) {
                meta_func_constant* func_meta = (meta_func_constant*)meta;
                string_constant* symbol_name = rxvml_get_string_constant(mod, func_meta->symbol);

                if (symbol_name &&
                    rxvml_ascii_case_equal(symbol_name->string, expected->name)) {
                    proc_runtime* p = rxvm_get_module_runtime_procedure(mod, func_meta->func);
                    if (saw_name) *saw_name = 1;
                    if (rxvml_proc_matches_signature(ctx, p, expected)) return p;
                }
            }

            meta_ix = meta->next;
        }
    }

    return NULL;
}

static char* rxvml_metadata_type_to_contract_name(rxvml_context* ctx,
                                                  const char* type_name) {
    size_t in_index;
    size_t out_index;
    size_t length;
    char* normalized;

    if (!type_name || !*type_name || type_name[0] != '.') return NULL;

    length = strlen(type_name);
    normalized = rxvml_memory_alloc(ctx, length + 1u);
    if (!normalized) return NULL;

    out_index = 0;
    for (in_index = 1; in_index < length; in_index++) {
        if (type_name[in_index] == '.' &&
            in_index + 1 < length &&
            type_name[in_index + 1] == '.') {
            normalized[out_index++] = '.';
            in_index++;
        } else {
            normalized[out_index++] = type_name[in_index];
        }
    }
    normalized[out_index] = '\0';

    return normalized;
}

static int rxvml_class_implements_interface(rxvm_context* vm,
                                            const char* class_name,
                                            const char* interface_name) {
    size_t mod_index;

    if (!vm || !class_name || !interface_name) return 0;

    for (mod_index = 0; mod_index < vm->num_modules; mod_index++) {
        module* mod = vm->modules[mod_index];
        int meta_ix = mod ? mod->meta_head : -1;

        while (meta_ix != -1) {
            meta_entry* meta = (meta_entry*)(mod->segment.const_pool + meta_ix);

            if (meta->base.type == META_IMPLEMENTS) {
                meta_implements_constant* impl_meta = (meta_implements_constant*)meta;
                string_constant* class_symbol = rxvml_get_string_constant(mod, impl_meta->symbol);
                string_constant* interface_symbol = rxvml_get_string_constant(mod, impl_meta->interface_symbol);

                if (class_symbol && interface_symbol &&
                    strcmp(class_symbol->string, class_name) == 0 &&
                    strcmp(interface_symbol->string, interface_name) == 0) {
                    return 1;
                }
            }

            meta_ix = meta->next;
        }
    }

    return 0;
}

static int rxvml_signature_type_assignable(void* userdata,
                                           const char* actual_type,
                                           const char* expected_type) {
    rxvml_context* ctx = (rxvml_context*)userdata;
    char* actual_contract;
    char* expected_contract;
    int result;

    if (!ctx) return 0;
    actual_contract = rxvml_metadata_type_to_contract_name(ctx, actual_type);
    expected_contract = rxvml_metadata_type_to_contract_name(ctx, expected_type);
    if (!actual_contract || !expected_contract) {
        rxvml_memory_free(ctx, actual_contract);
        rxvml_memory_free(ctx, expected_contract);
        return 0;
    }

    if (strcmp(actual_contract, expected_contract) == 0) {
        result = 1;
    } else {
        result = rxvml_class_implements_interface(&ctx->vm, actual_contract, expected_contract);
    }
    rxvml_memory_free(ctx, actual_contract);
    rxvml_memory_free(ctx, expected_contract);
    return result;
}

static int rxvml_proc_matches_signature(rxvml_context* ctx,
                                        proc_runtime* proc,
                                        const rx_callable_signature* expected) {
    size_t mod_index;
    rx_callable_compare_options options;

    if (!ctx || !proc || !expected) return 0;

    memset(&options, 0, sizeof(options));
    options.allow_return_covariance = 1;
    options.type_assignable = rxvml_signature_type_assignable;
    options.userdata = ctx;

    for (mod_index = 0; mod_index < ctx->vm.num_modules; mod_index++) {
        module* mod = ctx->vm.modules[mod_index];
        int meta_ix = mod ? mod->meta_head : -1;

        while (meta_ix != -1) {
            meta_entry* meta = (meta_entry*)(mod->segment.const_pool + meta_ix);
            if (meta->base.type == META_FUNC) {
                meta_func_constant* func_meta = (meta_func_constant*)meta;
                proc_runtime* meta_proc = rxvm_get_module_runtime_procedure(mod, func_meta->func);

                if (meta_proc == proc) {
                    string_constant* type_symbol = rxvml_get_string_constant(mod, func_meta->type);
                    string_constant* args_symbol = rxvml_get_string_constant(mod, func_meta->args);
                    rx_callable_signature actual;
                    int matches;

                    if (!type_symbol || !args_symbol) return 0;
                    if (!rx_sig_init_from_parts(&actual,
                                                expected->name ? expected->name : "",
                                                type_symbol->string,
                                                args_symbol->string)) {
                        return 0;
                    }

                    matches = rx_sig_matches_contract(expected, &actual, &options);
                    rx_sig_free(&actual);
                    return matches;
                }
            }
            meta_ix = meta->next;
        }
    }

    return 0;
}

static proc_runtime* rxvml_find_member_procedure(rxvml_context* ctx,
                                                 const char* class_name,
                                                 const char* member_name) {
    char full_method_name[1024];
    proc_runtime* p;

    if (!ctx || !class_name || !member_name) return NULL;

    snprintf(full_method_name, sizeof(full_method_name), RXVML_SECTION_MARK "%s.%s", class_name, member_name);
    p = find_procedure(&ctx->vm, full_method_name);
    if (p) return p;

    snprintf(full_method_name, sizeof(full_method_name), "%s.%s", class_name, member_name);
    p = find_procedure(&ctx->vm, full_method_name);
    if (p) return p;

    snprintf(full_method_name, sizeof(full_method_name), "%s." RXVML_SECTION_MARK "%s", class_name, member_name);
    p = find_procedure(&ctx->vm, full_method_name);
    if (p) return p;

    snprintf(full_method_name, sizeof(full_method_name), RXVML_SECTION_MARK "%s." RXVML_SECTION_MARK "%s", class_name, member_name);
    p = find_procedure(&ctx->vm, full_method_name);
    if (p) return p;

    return rxvml_find_member_procedure_by_metadata(ctx, class_name, member_name);
}

static proc_runtime* rxvml_resolve_descriptor_proc(rxvml_context* ctx,
                                                   const char* descriptor,
                                                   rx_callable_signature* expected_out) {
    proc_runtime* p;
    int saw_name;

    rx_sig_init_empty(expected_out);
    if (!ctx || !descriptor || !expected_out) return NULL;

    if (!rx_sig_parse_descriptor(descriptor, expected_out)) {
        ctx->last_error = "Invalid procedure descriptor";
        return NULL;
    }

    p = find_procedure(&ctx->vm, expected_out->name);
    if (p && rxvml_proc_matches_signature(ctx, p, expected_out)) {
        return p;
    }

    saw_name = p != NULL;
    p = rxvml_find_procedure_by_metadata(ctx, expected_out, &saw_name);
    if (p) return p;

    if (saw_name) {
        ctx->last_error = "Procedure signature mismatch";
    } else {
        ctx->last_error = "Procedure not found";
    }
    return NULL;
}

static void rxvml_save_external_call_state(
    rxvm_context* vm,
    rxvml_external_call_state* state) {

    state->ext_proc = vm->ext_proc;
    state->ext_argc = vm->ext_argc;
    state->ext_args = vm->ext_args;
    state->ext_ret = vm->ext_ret;
    state->ext_borrowed_receiver = vm->ext_borrowed_receiver;
}

static void rxvml_restore_external_call_state(
    rxvm_context* vm,
    const rxvml_external_call_state* state) {

    vm->ext_proc = state->ext_proc;
    vm->ext_argc = state->ext_argc;
    vm->ext_args = state->ext_args;
    vm->ext_ret = state->ext_ret;
    vm->ext_borrowed_receiver = state->ext_borrowed_receiver;
}

/* A descriptor caller keeps diagnostic_name alive until this returns. Only the
 * synchronous failure formatter copies it; the context retains no name pointer. */
static int rxvml_invoke_external_proc_with_receiver(
    rxvml_context* ctx,
    proc_runtime* proc,
    const char* diagnostic_name,
    size_t argc,
    rxvml_value** args,
    const char* dummy_argv0,
    rxvml_value** response_out,
    int* run_status_out,
    rxvml_value* borrowed_receiver) {

    rxvml_external_call_state saved_state;
    void* previous_active_context;
    value** call_args = NULL;
    value* call_ret;
    char* dummy_argv[1];
    int run_status;
    int caught_signal = SIGNAL_NONE;
    rxvm_captured_signal captured = {0};

    if (run_status_out) *run_status_out = 0;
    if (!ctx || !proc) return -1;
    if (proc->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT &&
        (!ctx->vm.program_entry_pending ||
         ctx->vm.program_entry_depth != ctx->vm.worker.execution_depth + 1u)) {
        ctx->last_error = "Marked main requires checked program entry";
        if (response_out) *response_out = NULL;
        return -1;
    }
    /* External entry creates a bytecode frame. Native provider members have
     * no bytecode space; ordinary VM CALL dispatch owns their invocation. */
    if (!proc->binarySpace || !proc->binarySpace->module) {
        ctx->last_error = "External descriptor entry requires a bytecode procedure";
        if (response_out) *response_out = NULL;
        return -1;
    }
    if (argc > (size_t)INT_MAX) {
        ctx->last_error = "Too many rxvml call arguments";
        return -1;
    }
    if (argc > 0 && !args) {
        ctx->last_error = "Missing rxvml call argument vector";
        return -1;
    }

    if (argc > 0) {
        size_t i;
        call_args = rxvml_memory_alloc(ctx, sizeof(value*) * argc);
        if (!call_args) {
            ctx->last_error = "Failed to allocate rxvml call arguments";
            return -1;
        }
        for (i = 0; i < argc; i++) {
            if (!args[i]) {
                rxvml_memory_free(ctx, call_args);
                ctx->last_error = "Null rxvml call argument";
                return -1;
            }
            call_args[i] = (value*)args[i];
        }
    }

    call_ret = value_f_in(ctx->vm.worker.memory_worker);
    if (!call_ret) {
        rxvml_memory_free(ctx, call_args);
        ctx->last_error = "Failed to allocate rxvml return value";
        return -1;
    }

    /*
     * rxvml entry points may be called from a native callback while run() is
     * already active. Preserve the outer call trampoline so nested method calls
     * do not corrupt the callback's return path.
     */
    rxvml_save_external_call_state(&ctx->vm, &saved_state);
    ctx->vm.ext_proc = proc;
    ctx->vm.ext_argc = (int)argc;
    ctx->vm.ext_args = call_args;
    ctx->vm.ext_ret = call_ret;
    ctx->vm.ext_borrowed_receiver = (value *)borrowed_receiver;

    previous_active_context = ctx->vm.active.rxvml_context;
    ctx->vm.active.rxvml_context = ctx;
    {
        int initialization_rc = ctx->vm.initializer_depth != 0u
                ? 0 : rxvm_initialize(&ctx->vm);
        if ((ctx->vm.initializer_depth != 0u || initialization_rc != 0) &&
            rxvm_ensure_callee_initialized(&ctx->vm, 0, proc) != 0) {
            ctx->vm.active.rxvml_context = previous_active_context;
            rxvml_value_free((rxvml_value*)call_ret);
            rxvml_memory_free(ctx, call_args);
            rxvml_restore_external_call_state(&ctx->vm, &saved_state);
            ctx->last_error = "Module initialization failed";
            return -1;
        }
    }
    dummy_argv[0] = (char*)(dummy_argv0 ? dummy_argv0 : "rxvml_call");
    run_status = rxvm_run_capturing_signal(&ctx->vm, 0, dummy_argv,
                                           &caught_signal, &captured);
    ctx->vm.active.rxvml_context = previous_active_context;
    if (run_status_out) *run_status_out = run_status;

    if (caught_signal != SIGNAL_NONE) {
        rxvml_set_captured_signal_error(ctx, caught_signal, proc, diagnostic_name, &captured);
        if (response_out) *response_out = NULL;
        rxvml_value_free((rxvml_value*)call_ret);
    } else if (response_out) {
        *response_out = (rxvml_value*)call_ret;
    } else {
        rxvml_value_free((rxvml_value*)call_ret);
    }

    rxvml_memory_free(ctx, call_args);
    rxvml_restore_external_call_state(&ctx->vm, &saved_state);
    return caught_signal == SIGNAL_NONE ? 0 : -1;
}

/* Public external entries retain copied arguments and receiver copyback.
 * Only an exact owned-method pin opts into the private borrowed receiver. */
static int rxvml_invoke_external_proc(rxvml_context* ctx, proc_runtime* proc,
        const char* diagnostic_name, size_t argc, rxvml_value** args,
        const char* dummy_argv0, rxvml_value** response_out, int* run_status_out) {
    return rxvml_invoke_external_proc_with_receiver(ctx, proc, diagnostic_name,
            argc, args, dummy_argv0, response_out, run_status_out, NULL);
}

int rxvm_link(rxvm_context* ctx);
void rxvm_addfunc_for_plugin(const char *plugin_id, rxpa_libfunc func,
                             char *name, char *option, char *type, char *args);
void rxvm_register_static_plugin_capability(const char *plugin_id,
                                            uint32_t capabilities);

#define RXVML_INLINE_RESOLVE_WORK 1000000u
#define RXVML_INLINE_TEXT_LIMIT 65536u

static int rxvml_inline_text_length(const char *text, size_t *length) {
    size_t n;
    if (!text) return 0;
    for (n = 0u; n < RXVML_INLINE_TEXT_LIMIT; ++n) {
        if (!text[n]) { *length = n; return 1; }
    }
    return 0;
}

static const chameleon_constant *rxvml_inline_constant(module *mod,
        size_t offset, size_t minimum) {
    const chameleon_constant *entry;
    if (offset > mod->segment.const_size ||
        minimum > mod->segment.const_size - offset) return NULL;
    entry = (const chameleon_constant *)(mod->segment.const_pool + offset);
    if (entry->size_in_pool < minimum ||
        entry->size_in_pool > mod->segment.const_size - offset) return NULL;
    return entry;
}

static const char *rxvml_inline_string(module *mod, size_t offset,
        size_t *work) {
    const string_constant *text = (const string_constant *)
            rxvml_inline_constant(mod, offset, offsetof(string_constant, string) + 1u);
    size_t capacity;
    if (!text || text->base.type != STRING_CONST) return NULL;
    capacity = text->base.size_in_pool - offsetof(string_constant, string);
    if (text->string_len >= capacity || text->string_len >= *work ||
        text->string[text->string_len] != 0 ||
        memchr(text->string, 0, text->string_len) != NULL) return NULL;
    *work -= text->string_len + 1u;
    return text->string;
}

static int rxvml_inline_member_matches(const char *name, const char *member,
        size_t *work) {
    const char *base = name, *at;
    size_t length, wanted;
    if (!rxvml_inline_text_length(name, &length) ||
        !rxvml_inline_text_length(member, &wanted) || length >= *work ||
        wanted >= *work - length) return -1;
    *work -= length + wanted + 1u;
    for (at = name; *at; ++at) if (*at == '/' || *at == '\\') base = at + 1;
    length -= (size_t)(base - name);
    if (length > 5u && strcmp(base + length - 5u, ".rxas") == 0) length -= 5u;
    if (wanted > 5u && strcmp(member + wanted - 5u, ".rxas") == 0) wanted -= 5u;
    return length == wanted && !memcmp(base, member, length);
}

static int rxvml_inline_symbol_matches(const char *symbol, const char *name) {
    if (symbol[0] && (unsigned char)symbol[0] == 0xc2 && symbol[1] &&
        (unsigned char)symbol[1] == 0xa7) symbol += 2;
    return rxvml_ascii_case_equal(symbol, name);
}

size_t rxvml_inline_module_count(rxvml_context *ctx) {
    if (!ctx || !rxvm_worker_is_current_thread_owner(&ctx->vm.worker)) return 0u;
    return ctx->vm.num_modules;
}

static int rxvml_inline_same_target(const proc_runtime *left,
        const proc_runtime *right) {
    if (!left || !right || left->start == SIZE_MAX || right->start == SIZE_MAX)
        return 0;
    return left->start == right->start && left->binarySpace == right->binarySpace &&
            left->native_invoker == right->native_invoker &&
            left->native_capabilities == right->native_capabilities;
}

int rxvml_inline_seal_context(rxvml_context *ctx) {
    size_t m, work = RXVML_INLINE_RESOLVE_WORK;
    if (!ctx || !rxvm_worker_is_current_thread_owner(&ctx->vm.worker)) return -1;
    if (ctx->inline_sealed) return rxvml_inline_context_matches(ctx) ? 0 : -1;
    if (rxvm_link(&ctx->vm) != 0) return -1;
    for (m = 0u; m < ctx->vm.num_modules; ++m) {
        module *mod = ctx->vm.modules[m];
        int offset;
        if (!mod || !work--) goto invalid;
        offset = mod->expose_head;
        while (offset >= 0) {
            const chameleon_constant *entry;
            if (!work--) goto invalid;
            entry = rxvml_inline_constant(mod, (size_t)offset, sizeof(*entry));
            if (!entry) goto invalid;
            if (entry->type == EXPOSE_PROC_CONST) {
                const expose_proc_constant *exposure =
                        (const expose_proc_constant *)rxvml_inline_constant(mod,
                        (size_t)offset, offsetof(expose_proc_constant, index) + 1u);
                size_t capacity, length;
                proc_runtime *actual, *winner = NULL;
                if (!exposure) goto invalid;
                capacity = exposure->base.size_in_pool - offsetof(expose_proc_constant, index);
                if (!memchr(exposure->index, 0, capacity)) goto invalid;
                length = strlen(exposure->index);
                if (length >= work || work - length <= 32u) goto invalid;
                work -= length + 32u;
                if (!exposure->imported) {
                    const proc_constant *definition = (const proc_constant *)
                            rxvml_inline_constant(mod, exposure->procedure,
                            offsetof(proc_constant, name) + 1u);
                    if (!definition || definition->base.type != PROC_CONST) goto invalid;
                    actual = rxvm_get_module_runtime_procedure(mod, exposure->procedure);
                    if (!src_node(ctx->vm.exposed_proc_tree, (char *)exposure->index,
                            (size_t *)&winner) || !rxvml_inline_same_target(actual, winner))
                        goto invalid;
                }
                offset = exposure->next;
            } else if (entry->type == EXPOSE_REG_CONST) {
                const expose_reg_constant *exposure =
                        (const expose_reg_constant *)rxvml_inline_constant(mod,
                        (size_t)offset, sizeof(expose_reg_constant));
                if (!exposure) goto invalid;
                offset = exposure->next;
            } else goto invalid;
        }
        if (offset != -1) goto invalid;
    }
    ctx->inline_module_count = ctx->vm.num_modules;
    ctx->inline_generation = ctx->vm.semantic_generation;
    ctx->inline_sealed = 1;
    return 0;
invalid:
    ctx->last_error = "Ambiguous or unbounded private inline helper closure";
    return -1;
}

int rxvml_inline_resolve_owned(rxvml_context *ctx,
        size_t first_module, size_t last_module, const char *member_name,
        const char *descriptor, int method, rxvml_inline_procedure **out) {
    rx_callable_signature expected, actual;
    rx_callable_compare_options options;
    module *selected = NULL;
    proc_runtime *procedure = NULL;
    size_t m, work = RXVML_INLINE_RESOLVE_WORK, descriptor_length, member_length;
    size_t selected_number = 0u, constant = 0u, matches = 0u;
    int meta_offset, rc = -1;
    rxvml_inline_procedure *pin = NULL;
    rx_sig_init_empty(&expected); rx_sig_init_empty(&actual);
    if (out) *out = NULL;
    if (!ctx || !out || !rxvm_worker_is_current_thread_owner(&ctx->vm.worker) ||
        !rxvml_inline_context_matches(ctx) ||
        first_module < 1u || last_module < first_module ||
        last_module > ctx->vm.num_modules || (method != 0 && method != 1) ||
        !rxvml_inline_text_length(member_name, &member_length) || !member_length ||
        !rxvml_inline_text_length(descriptor, &descriptor_length) ||
        !rx_sig_parse_descriptor(descriptor, &expected)) goto done;
    if (rxvm_link(&ctx->vm) != 0) goto done;
    for (m = first_module; m <= last_module; ++m) {
        module *candidate = ctx->vm.modules[m - 1u];
        int matching;
        if (!work--) goto done;
        if (!candidate || !candidate->file || candidate->native) continue;
        matching = rxvml_inline_member_matches(candidate->name, member_name, &work);
        if (matching < 0) goto done;
        if (!matching) continue;
        if (selected) goto done;
        selected = candidate; selected_number = m;
    }
    if (!selected) { rc = 1; goto done; }
    meta_offset = selected->meta_head;
    while (meta_offset >= 0) {
        const meta_entry *meta;
        if (!work--) goto done;
        meta = (const meta_entry *)rxvml_inline_constant(selected,
                (size_t)meta_offset, sizeof(meta_entry));
        if (!meta) goto done;
        if (meta->base.type == META_FUNC) {
            const meta_func_constant *function;
            const proc_constant *definition;
            const char *symbol, *type, *arguments;
            size_t name_capacity;
            function = (const meta_func_constant *)rxvml_inline_constant(selected,
                    (size_t)meta_offset, sizeof(meta_func_constant));
            if (!function) goto done;
            symbol = rxvml_inline_string(selected, function->symbol, &work);
            if (!symbol) goto done;
            if (rxvml_inline_symbol_matches(symbol, expected.name)) {
                if (++matches != 1u) goto done;
                type = rxvml_inline_string(selected, function->type, &work);
                arguments = rxvml_inline_string(selected, function->args, &work);
                definition = (const proc_constant *)rxvml_inline_constant(selected,
                        function->func, offsetof(proc_constant, name) + 1u);
                if (!type || !arguments || !definition ||
                    definition->base.type != PROC_CONST || definition->start == SIZE_MAX) goto done;
                name_capacity = definition->base.size_in_pool - offsetof(proc_constant, name);
                if (name_capacity > work || !memchr(definition->name, 0, name_capacity)) goto done;
                work -= name_capacity;
                if (!rxvml_inline_symbol_matches(definition->name, expected.name)) {
                    const expose_proc_constant *exposure;
                    size_t exposure_capacity;
                    /* Ordinary namespaced B procedures retain a local PROC
                     * name (prepare) and explicitly expose the META_FUNC key
                     * (llinliner2.prepare). Only that exact owned declaration
                     * can bridge the names; no namespace/suffix lookup does. */
                    if (!definition->exposed) goto done;
                    exposure = (const expose_proc_constant *)rxvml_inline_constant(selected,
                            definition->exposed, offsetof(expose_proc_constant, index) + 1u);
                    if (!exposure || exposure->base.type != EXPOSE_PROC_CONST ||
                        exposure->imported || exposure->procedure != function->func) goto done;
                    exposure_capacity = exposure->base.size_in_pool - offsetof(expose_proc_constant, index);
                    if (exposure_capacity > work || !memchr(exposure->index, 0, exposure_capacity) ||
                        !rxvml_inline_symbol_matches(exposure->index, expected.name)) goto done;
                    work -= exposure_capacity;
                }
                if (!rx_sig_init_from_parts(&actual, expected.name, type, arguments)) goto done;
                memset(&options, 0, sizeof(options));
                if (!rx_sig_matches_contract(&expected, &actual, &options)) goto done;
                procedure = rxvm_get_module_runtime_procedure(selected, function->func);
                if (!procedure || procedure->definition != definition ||
                    !procedure->binarySpace || procedure->binarySpace->module != selected ||
                    procedure->start != definition->start) goto done;
                constant = function->func;
            }
        }
        meta_offset = meta->next;
    }
    if (meta_offset != -1) goto done;
    if (!matches) { rc = 1; goto done; }
    pin = calloc(1u, sizeof(*pin));
    if (!pin) goto done;
    pin->name = malloc(strlen(expected.name) + 1u);
    if (!pin->name) { free(pin); pin = NULL; goto done; }
    strcpy(pin->name, expected.name);
    pin->owner = ctx; pin->module = selected; pin->file = selected->file;
    pin->procedure = procedure; pin->module_number = selected_number;
    pin->constant = constant; pin->start = procedure->start;
    pin->arguments = expected.arg_count; pin->method = method;
    pin->next = ctx->inline_procedures;
    if (pin->next) pin->next->previous = pin;
    ctx->inline_procedures = pin;
    *out = pin; rc = 0;
done:
    rx_sig_free(&actual); rx_sig_free(&expected);
    if (rc < 0 && ctx) ctx->last_error = "Invalid or ambiguous private inline procedure owner";
    return rc;
}

int rxvml_inline_call_owned(rxvml_context *ctx,
        const rxvml_inline_procedure *pin, rxvml_value *receiver,
        size_t argc, rxvml_value **arguments, rxvml_value **result) {
    rxvml_value **actuals = NULL;
    size_t i, total;
    int rc = -1;
    /* A dead pin has owner=NULL. Test that before touching a potentially dead
     * context pointer supplied by an old caller. */
    if (!pin || !ctx || pin->owner != ctx) goto done;
    if (!rxvm_worker_is_current_thread_owner(&ctx->vm.worker) ||
        !rxvml_inline_context_matches(ctx) ||
        pin->module_number < 1u || pin->module_number > ctx->vm.num_modules ||
        ctx->vm.modules[pin->module_number - 1u] != pin->module ||
        pin->module->file != pin->file ||
        !pin->procedure->binarySpace || pin->procedure->binarySpace->module != pin->module ||
        pin->procedure->start != pin->start ||
        pin->procedure->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT ||
        pin->procedure != rxvm_get_module_runtime_procedure(pin->module, pin->constant) ||
        argc != pin->arguments || (pin->method ? !receiver : receiver != NULL) ||
        argc > (size_t)INT_MAX - (size_t)pin->method || (argc && !arguments)) goto done;
    total = argc + (size_t)pin->method;
    if (total > SIZE_MAX / sizeof(*actuals)) goto done;
    if (total) {
        actuals = malloc(total * sizeof(*actuals));
        if (!actuals) goto done;
        if (pin->method) actuals[0] = receiver;
        for (i = 0u; i < argc; ++i) {
            if (!arguments[i]) goto done;
            actuals[i + (size_t)pin->method] = arguments[i];
        }
    }
    if (result) *result = NULL;
    rc = rxvml_invoke_external_proc_with_receiver(ctx, pin->procedure, pin->name,
            total, actuals, "rxlink_inline_owned", result, NULL,
            pin->method ? receiver : NULL);
done:
    free(actuals);
    if (rc && result) *result = NULL;
    return rc;
}

void rxvml_inline_procedure_free(rxvml_inline_procedure *pin) {
    if (!pin) return;
    if (pin->owner) {
        if (!rxvm_worker_is_current_thread_owner(&pin->owner->vm.worker)) return;
        if (pin->previous) pin->previous->next = pin->next;
        else pin->owner->inline_procedures = pin->next;
        if (pin->next) pin->next->previous = pin->previous;
    }
    free(pin->name); free(pin);
}

static const char* rxvml_value_cstr(value* v) {
    if (!v) return "";
    null_terminate_string_buffer(v);
    return v->string_value ? v->string_value : "";
}

static int rxvml_set_value_cstr(value* v, const char* s) {
    return set_null_string_validated(v, s ? s : "");
}

static const char* rxvml_object_type_name(const value* v, size_t* length) {
    if (length) *length = 0u;
    if (!v || !v->object_type) return NULL;
    if (length) *length = v->object_type->name_length;
    return v->object_type->name;
}

static int rxvml_populate_address_binding_value(value* binding_value, const rxvml_address_binding* binding) {
    clear_value(binding_value);
    value_init(binding_value);
    binding_value->object_type = &RXVML_ADDRESS_BINDING_TYPE;
    set_num_attributes(binding_value, RXVML_ADDRESS_BINDING_ATTR_COUNT);

    if (rxvml_set_value_cstr(binding_value->attributes[RXVML_ADDRESS_BINDING_EXTERNAL_ALIAS], binding ? binding->external_alias : "") != 0) return -1;
    if (rxvml_set_value_cstr(binding_value->attributes[RXVML_ADDRESS_BINDING_FLAGS], binding ? binding->flags : "") != 0) return -1;
    if (rxvml_set_value_cstr(binding_value->attributes[RXVML_ADDRESS_BINDING_INTERNAL_NAME], binding ? binding->internal_name : "") != 0) return -1;
    if (rxvml_set_value_cstr(binding_value->attributes[RXVML_ADDRESS_BINDING_KIND], binding ? binding->kind : "var") != 0) return -1;
    if (rxvml_set_value_cstr(binding_value->attributes[RXVML_ADDRESS_BINDING_VALUE], binding ? binding->value : "") != 0) return -1;
    return 0;
}

static int rxvml_copy_address_response(value* response_value, const rxvml_address_response* response) {
    value* diagnostics;
    value* updated_bindings;
    size_t i;

    if (!response_value || !response) return -1;
    if (response_value->num_attributes <= RXVML_ADDRESS_RESPONSE_UPDATED_BINDINGS) return -1;

    if (rxvml_set_value_cstr(
            response_value->attributes[RXVML_ADDRESS_RESPONSE_CONDITION_NAME],
            response->condition_name ? response->condition_name : "") != 0) return -1;
    diagnostics = response_value->attributes[RXVML_ADDRESS_RESPONSE_DIAGNOSTICS];
    if (response->diagnostic && diagnostics) {
        set_int(response_value->attributes[RXVML_ADDRESS_RESPONSE_DIAGNOSTIC_COUNT], 1);
        set_num_attributes(diagnostics, 1);
        if (rxvml_set_value_cstr(diagnostics->attributes[0], response->diagnostic) != 0) return -1;
    } else {
        set_int(response_value->attributes[RXVML_ADDRESS_RESPONSE_DIAGNOSTIC_COUNT], 0);
        if (diagnostics) set_num_attributes(diagnostics, 0);
    }

    updated_bindings = response_value->attributes[RXVML_ADDRESS_RESPONSE_UPDATED_BINDINGS];
    if (!updated_bindings) return -1;

    if (response->updated_binding_count > 0 && !response->updated_bindings) return -1;

    set_int(response_value->attributes[RXVML_ADDRESS_RESPONSE_UPDATED_BINDING_COUNT],
            (rxinteger)response->updated_binding_count);
    set_num_attributes(updated_bindings, response->updated_binding_count);

    for (i = 0; i < response->updated_binding_count; i++) {
        if (rxvml_populate_address_binding_value(updated_bindings->attributes[i], &response->updated_bindings[i]) != 0) return -1;
    }

    return 0;
}

static void rxvml_normalize_address_name(const char* env_name, char* out, size_t out_size) {
    const unsigned char* start;
    const unsigned char* end;
    size_t i = 0;

    if (!out || out_size == 0) return;
    out[0] = 0;
    if (!env_name) return;

    start = (const unsigned char*)env_name;
    while (*start && isspace(*start)) start++;

    end = start + strlen((const char*)start);
    while (end > start && isspace(*(end - 1))) end--;

    while (start < end && i + 1 < out_size) {
        out[i++] = (char)toupper(*start++);
    }
    out[i] = 0;
}

static int rxvml_address_name_equals(const char* left, const char* right) {
    char left_name[256];
    char right_name[256];

    rxvml_normalize_address_name(left, left_name, sizeof(left_name));
    rxvml_normalize_address_name(right, right_name, sizeof(right_name));
    if (left_name[0] == 0 || right_name[0] == 0) return 0;
    return strcmp(left_name, right_name) == 0;
}

static int rxvml_is_standard_address_sandbox(value* sandbox) {
    const char *type_name;
    size_t type_name_length;

    type_name = rxvml_object_type_name(sandbox, &type_name_length);
    if (!type_name) return 0;
    return type_name_length == sizeof(RXVML_STANDARD_ADDRESS_SANDBOX_TYPE_NAME) - 1 &&
           memcmp(type_name,
                  RXVML_STANDARD_ADDRESS_SANDBOX_TYPE_NAME,
                  type_name_length) == 0;
}

static int rxvml_is_standard_address_stem(value* stem) {
    const char *type_name;
    size_t type_name_length;

    type_name = rxvml_object_type_name(stem, &type_name_length);
    if (!type_name) return 0;
    return type_name_length == sizeof(RXVML_STANDARD_ADDRESS_STEM_TYPE_NAME) - 1 &&
           memcmp(type_name,
                  RXVML_STANDARD_ADDRESS_STEM_TYPE_NAME,
                  type_name_length) == 0;
}

static void rxvml_normalize_sandbox_key(const char* name, char* out, size_t out_size) {
    rxvml_normalize_address_name(name, out, out_size);
}

static int rxvml_standard_string_map_find(value* sandbox, const char* name) {
    char key[256];
    value* key_count_value;
    value* keys;
    value* present;
    rxinteger key_count;
    rxinteger i;

    if (!rxvml_is_standard_address_sandbox(sandbox) && !rxvml_is_standard_address_stem(sandbox)) return 0;
    if (sandbox->num_attributes < RXVML_STANDARD_ADDRESS_SANDBOX_ATTR_COUNT) return 0;

    key_count_value = sandbox->attributes[RXVML_STANDARD_ADDRESS_SANDBOX_KEY_COUNT];
    keys = sandbox->attributes[RXVML_STANDARD_ADDRESS_SANDBOX_KEYS];
    present = sandbox->attributes[RXVML_STANDARD_ADDRESS_SANDBOX_PRESENT];
    if (!key_count_value || !keys || !present) return 0;

    rxvml_normalize_sandbox_key(name, key, sizeof(key));
    if (key[0] == 0) return 0;

    key_count = key_count_value->int_value;
    if (key_count < 0) return 0;
    if ((size_t)key_count > keys->num_attributes) key_count = (rxinteger)keys->num_attributes;
    if ((size_t)key_count > present->num_attributes) key_count = (rxinteger)present->num_attributes;

    for (i = 1; i <= key_count; i++) {
        value* present_value = present->attributes[i - 1];
        value* key_value = keys->attributes[i - 1];
        if (!present_value || present_value->int_value != 1 || !key_value) continue;
        if (strcmp(rxvml_value_cstr(key_value), key) == 0) return (int)i;
    }

    return 0;
}

static int rxvml_standard_string_map_set(value* map, const char* name, const char* value_text) {
    char key[256];
    const char *safe_value_text;
    value* key_count_value;
    value* keys;
    value* present;
    value* values;
    rxinteger key_count;
    int index;

    if (!rxvml_is_standard_address_sandbox(map) && !rxvml_is_standard_address_stem(map)) return -2;
    if (map->num_attributes < RXVML_STANDARD_ADDRESS_SANDBOX_ATTR_COUNT) return -2;

    safe_value_text = value_text ? value_text : "";
#ifndef NUTF8
    if (validate_utf8_bytes(name ? name : "", strlen(name ? name : ""), NULL) != 0) return -1;
    if (validate_utf8_bytes(safe_value_text, strlen(safe_value_text), NULL) != 0) return -1;
#endif

    key_count_value = map->attributes[RXVML_STANDARD_ADDRESS_SANDBOX_KEY_COUNT];
    keys = map->attributes[RXVML_STANDARD_ADDRESS_SANDBOX_KEYS];
    present = map->attributes[RXVML_STANDARD_ADDRESS_SANDBOX_PRESENT];
    values = map->attributes[RXVML_STANDARD_ADDRESS_SANDBOX_VALUES];
    if (!key_count_value || !keys || !present || !values) return -2;

    rxvml_normalize_sandbox_key(name, key, sizeof(key));
    if (key[0] == 0) return 0;

    index = rxvml_standard_string_map_find(map, key);
    if (index <= 0) {
        key_count = key_count_value->int_value;
        if (key_count < 0) key_count = 0;
        key_count++;
        index = (int)key_count;
        set_int(key_count_value, key_count);
        set_num_attributes(keys, key_count);
        set_num_attributes(present, key_count);
        set_num_attributes(values, key_count);
        rxvml_set_value_cstr(keys->attributes[index - 1], key);
    } else {
        if ((size_t)index > keys->num_attributes) set_num_attributes(keys, (size_t)index);
        if ((size_t)index > present->num_attributes) set_num_attributes(present, (size_t)index);
        if ((size_t)index > values->num_attributes) set_num_attributes(values, (size_t)index);
    }

    set_int(present->attributes[index - 1], 1);
    if (rxvml_set_value_cstr(values->attributes[index - 1], safe_value_text) != 0) return -1;
    return 0;
}

int rxvml_address_sandbox_get(
    const rxvml_address_request* request,
    const char* name,
    char* out_value,
    size_t out_value_len) {

    value* sandbox;
    value* values;
    int index;
    const char* text;

    if (out_value && out_value_len > 0) out_value[0] = 0;
    if (!request || !request->sandbox || !out_value || out_value_len == 0) return -1;

    sandbox = (value*)request->sandbox;
    if (!rxvml_is_standard_address_sandbox(sandbox)) return -2;
    if (sandbox->num_attributes < RXVML_STANDARD_ADDRESS_SANDBOX_ATTR_COUNT) return -2;

    values = sandbox->attributes[RXVML_STANDARD_ADDRESS_SANDBOX_VALUES];
    if (!values) return -2;

    index = rxvml_standard_string_map_find(sandbox, name);
    if (index <= 0 || (size_t)index > values->num_attributes) return 1;

    text = rxvml_value_cstr(values->attributes[index - 1]);
    if (!text) text = "";
    strncpy(out_value, text, out_value_len - 1);
    out_value[out_value_len - 1] = 0;
    return 0;
}

int rxvml_address_sandbox_set(
    rxvml_context* ctx,
    const rxvml_address_request* request,
    const char* name,
    const char* value_text) {

    value* sandbox;
    char class_name[512];
    const char* object_type_name;
    size_t object_type_name_length;
    rxvml_value* name_arg;
    rxvml_value* value_arg;
    rxvml_value* args[2];
    rxvml_value* method_result = NULL;
    int rc;

    if (!ctx || !request || !request->sandbox || !name) {
        if (ctx) ctx->last_error = "Invalid ADDRESS sandbox set arguments";
        return -1;
    }

    sandbox = (value*)request->sandbox;
    if (rxvml_is_standard_address_sandbox(sandbox)) {
        rc = rxvml_standard_string_map_set(sandbox, name, value_text);
        if (rc != 0) ctx->last_error = "Invalid UTF-8 in ADDRESS sandbox text";
        return rc;
    }

    object_type_name = rxvml_object_type_name(sandbox,
                                              &object_type_name_length);
    if (!object_type_name || object_type_name_length == 0 ||
        object_type_name_length >= sizeof(class_name)) {
        ctx->last_error = "ADDRESS sandbox object has no callable class name";
        return -2;
    }

    memcpy(class_name, object_type_name, object_type_name_length);
    class_name[object_type_name_length] = 0;

    name_arg = rxvml_value_new(ctx);
    value_arg = rxvml_value_new(ctx);
    if (!name_arg || !value_arg) {
        if (name_arg) rxvml_value_free(name_arg);
        if (value_arg) rxvml_value_free(value_arg);
        ctx->last_error = "Failed to allocate ADDRESS sandbox set arguments";
        return -3;
    }

    if (rxvml_set_str(name_arg, name, strlen(name)) != 0 ||
        rxvml_set_str(value_arg, value_text ? value_text : "", strlen(value_text ? value_text : "")) != 0) {
        rxvml_value_free(name_arg);
        rxvml_value_free(value_arg);
        ctx->last_error = "Invalid UTF-8 in ADDRESS sandbox set arguments";
        return -3;
    }

    args[0] = name_arg;
    args[1] = value_arg;
    rc = rxvml_call_method_descriptor(ctx,
                                      (rxvml_value*)sandbox,
                                      class_name,
                                      "rxsig1|set|.void|name=.string,value=.string",
                                      2,
                                      args,
                                      &method_result);

    if (method_result) rxvml_value_free(method_result);
    rxvml_value_free(name_arg);
    rxvml_value_free(value_arg);
    return rc;
}

static int rxvml_address_emit_to_endpoint(
    rxvml_context* ctx,
    rxvml_value* endpoint,
    const char* text,
    int is_error) {

    value* endpoint_value = (value*)endpoint;
    const char* object_type_name;
    size_t object_type_name_length;
    char class_name[512];
    rxvml_value* text_arg = NULL;
    rxvml_value* method_result = NULL;
    rxvml_value* args[1];
    int64_t handled = 0;
    int call_rc;
#ifndef CREXX_VM_SINGLE_THREADED
    int write_rc;
#endif

    if (!text) text = "";

#ifndef NUTF8
    if (validate_utf8_bytes(text, strlen(text), NULL) != 0) {
        if (ctx) ctx->last_error = is_error
            ? "Invalid UTF-8 in native ADDRESS error text"
            : "Invalid UTF-8 in native ADDRESS output text";
        return -1;
    }
#endif

    if (endpoint_value && endpoint_value->binary_value &&
        endpoint_value->binary_length != 0) {
        /* Transitional compatibility for an already-running host whose
         * request was created before the Level B adapter migration. */
#ifdef CREXX_VM_SINGLE_THREADED
        if (ctx) ctx->last_error =
            "Legacy native ADDRESS redirects are not supported in this build";
        return -1;
#else
        write_rc = redrwriteclose(endpoint_value, text, strlen(text));
        if (write_rc == 0) return 0;
        if (write_rc != 1) {
            if (ctx) ctx->last_error = is_error
                ? "Failed to emit native ADDRESS error text"
                : "Failed to emit native ADDRESS output text";
            return -1;
        }
#endif
    } else if (endpoint_value && ctx) {
        object_type_name = rxvml_object_type_name(
            endpoint_value, &object_type_name_length);
        if (object_type_name && object_type_name_length > 0 &&
            object_type_name_length < sizeof(class_name)) {
            memcpy(class_name, object_type_name, object_type_name_length);
            class_name[object_type_name_length] = 0;
            text_arg = rxvml_value_new(ctx);
            if (!text_arg ||
                rxvml_set_str(text_arg, text, strlen(text)) != 0) {
                if (text_arg) rxvml_value_free(text_arg);
                ctx->last_error = "Failed to allocate ADDRESS redirect text";
                return -1;
            }
            args[0] = text_arg;
            call_rc = rxvml_call_method_descriptor(
                ctx, endpoint, class_name,
                "rxsig1|native_emit|.int|text=.string",
                1, args, &method_result);
            rxvml_value_free(text_arg);
            if (call_rc != 0 || !method_result ||
                rxvml_to_int(ctx, method_result, &handled) != 0) {
                if (method_result) rxvml_value_free(method_result);
                ctx->last_error = is_error
                    ? "Failed to invoke ADDRESS error adapter"
                    : "Failed to invoke ADDRESS output adapter";
                return -1;
            }
            rxvml_value_free(method_result);
            if (handled) return 0;
        }
    }

    {
        if (!is_error) {
            if (rxvm_say_write_checked(ctx ? &ctx->vm : rxvm_active_context_current(),
                                       text, strlen(text), 0)) {
                if (ctx) ctx->last_error = "Failed to emit native ADDRESS output text";
                return -1;
            }
        } else if (rxvm_console_text_write(ctx ? &ctx->vm : NULL, stderr,
                                            text, strlen(text)) ||
                   rxvm_console_flush(ctx ? &ctx->vm : NULL, stderr)) {
            if (ctx) ctx->last_error = "Failed to emit native ADDRESS error text";
            return -1;
        }
        return 0;
    }
}

int rxvml_address_emit_output(
    rxvml_context* ctx,
    const rxvml_address_request* request,
    const char* text) {

    if (!request) {
        if (ctx) ctx->last_error = "Invalid ADDRESS output emit request";
        return -1;
    }
    return rxvml_address_emit_to_endpoint(ctx, request->stdout_endpoint, text, 0);
}

int rxvml_address_emit_error(
    rxvml_context* ctx,
    const rxvml_address_request* request,
    const char* text) {

    if (!request) {
        if (ctx) ctx->last_error = "Invalid ADDRESS error emit request";
        return -1;
    }
    return rxvml_address_emit_to_endpoint(ctx, request->stderr_endpoint, text, 1);
}

int rxvml_address_binding_get(
    const rxvml_address_request* request,
    const char* name,
    char* out_value,
    size_t out_value_len) {

    size_t i;

    if (out_value && out_value_len > 0) out_value[0] = 0;
    if (!request || !name || !out_value || out_value_len == 0) return -1;
    if (request->binding_count > 0 && !request->bindings) return -1;

    for (i = 0; i < request->binding_count; i++) {
        const rxvml_address_binding* binding = &request->bindings[i];
        const char* kind = binding->kind ? binding->kind : "var";
        if (!rxvml_address_name_equals(kind, "var")) continue;
        if (!rxvml_address_name_equals(binding->internal_name, name) &&
            !rxvml_address_name_equals(binding->external_alias, name)) {
            continue;
        }

        strncpy(out_value, binding->value ? binding->value : "", out_value_len - 1);
        out_value[out_value_len - 1] = 0;
        return 0;
    }

    return 1;
}

int rxvml_address_stem_get(
    const rxvml_value* stem_value,
    const char* name,
    char* out_value,
    size_t out_value_len) {

    value* stem = (value*)stem_value;
    value* values;
    int index;
    const char* text;

    if (out_value && out_value_len > 0) out_value[0] = 0;
    if (!stem || !out_value || out_value_len == 0) return -1;

    if (!rxvml_is_standard_address_stem(stem)) return -2;
    if (stem->num_attributes < RXVML_STANDARD_ADDRESS_SANDBOX_ATTR_COUNT) return -2;

    values = stem->attributes[RXVML_STANDARD_ADDRESS_SANDBOX_VALUES];
    if (!values) return -2;

    index = rxvml_standard_string_map_find(stem, name);
    if (index <= 0 || (size_t)index > values->num_attributes) return 1;

    text = rxvml_value_cstr(values->attributes[index - 1]);
    if (!text) text = "";
    strncpy(out_value, text, out_value_len - 1);
    out_value[out_value_len - 1] = 0;
    return 0;
}

int rxvml_address_stem_set(
    rxvml_context* ctx,
    rxvml_value* stem_value,
    const char* name,
    const char* value_text) {

    value* stem = (value*)stem_value;
    char class_name[512];
    const char* object_type_name;
    size_t object_type_name_length;
    rxvml_value* name_arg;
    rxvml_value* value_arg;
    rxvml_value* args[2];
    rxvml_value* method_result = NULL;
    int rc;

    if (!ctx || !stem || !name) {
        if (ctx) ctx->last_error = "Invalid ADDRESS stem set arguments";
        return -1;
    }

    if (rxvml_is_standard_address_stem(stem)) {
        rc = rxvml_standard_string_map_set(stem, name, value_text);
        if (rc != 0) ctx->last_error = "Invalid UTF-8 in ADDRESS stem text";
        return rc;
    }

    object_type_name = rxvml_object_type_name(stem,
                                              &object_type_name_length);
    if (!object_type_name || object_type_name_length == 0 ||
        object_type_name_length >= sizeof(class_name)) {
        ctx->last_error = "ADDRESS stem object has no callable class name";
        return -2;
    }

    memcpy(class_name, object_type_name, object_type_name_length);
    class_name[object_type_name_length] = 0;

    name_arg = rxvml_value_new(ctx);
    value_arg = rxvml_value_new(ctx);
    if (!name_arg || !value_arg) {
        if (name_arg) rxvml_value_free(name_arg);
        if (value_arg) rxvml_value_free(value_arg);
        ctx->last_error = "Failed to allocate ADDRESS stem set arguments";
        return -3;
    }

    if (rxvml_set_str(name_arg, name, strlen(name)) != 0 ||
        rxvml_set_str(value_arg, value_text ? value_text : "", strlen(value_text ? value_text : "")) != 0) {
        rxvml_value_free(name_arg);
        rxvml_value_free(value_arg);
        ctx->last_error = "Invalid UTF-8 in ADDRESS stem set arguments";
        return -3;
    }

    args[0] = name_arg;
    args[1] = value_arg;
    rc = rxvml_call_method_descriptor(ctx,
                                      (rxvml_value*)stem,
                                      class_name,
                                      "rxsig1|set|.void|name=.string,value=.string",
                                      2,
                                      args,
                                      &method_result);

    if (method_result) rxvml_value_free(method_result);
    rxvml_value_free(name_arg);
    rxvml_value_free(value_arg);

    return rc;
}

int rxvml_address_binding_stem_get(
    const rxvml_address_binding* binding,
    const char* name,
    char* out_value,
    size_t out_value_len) {

    if (!binding || !binding->value_object) {
        if (out_value && out_value_len > 0) out_value[0] = 0;
        return -1;
    }
    return rxvml_address_stem_get(binding->value_object, name, out_value, out_value_len);
}

int rxvml_address_binding_stem_set(
    rxvml_context* ctx,
    const rxvml_address_binding* binding,
    const char* name,
    const char* value_text) {

    if (!binding || !binding->value_object) {
        if (ctx) ctx->last_error = "ADDRESS binding has no stem object";
        return -1;
    }
    return rxvml_address_stem_set(ctx, binding->value_object, name, value_text);
}

static void rxvml_reset_native_signal(rxpa_attribute_value signal) {
    value* signal_value = (value*)signal;
    if (!signal_value) return;
    set_int(signal_value, SIGNAL_NONE);
    set_null_string(signal_value, "");
}

static void rxvml_set_native_failure(rxpa_attribute_value signal, int code, const char* message) {
    value* signal_value = (value*)signal;
    if (!signal_value) return;
    set_int(signal_value, code);
    set_null_string(signal_value, message ? message : "");
}

static rxvml_address_callback_entry* rxvml_get_address_callback(
    rxvml_context* ctx,
    int handle) {

    if (!ctx || handle <= 0 || handle > (int)ctx->address_callback_size) return NULL;
    if (!ctx->address_callbacks[handle - 1].callback &&
        !ctx->address_callbacks[handle - 1].function_callback &&
        !ctx->address_callbacks[handle - 1].callback_spans &&
        !ctx->address_callbacks[handle - 1].function_callback_spans) return NULL;
    return &ctx->address_callbacks[handle - 1];
}

static rxvml_address_callback_entry* rxvml_get_address_callback_by_name(
    rxvml_context* ctx,
    const char* env_name,
    int* out_handle) {

    char normalized[256];
    size_t i;

    if (out_handle) *out_handle = 0;
    if (!ctx || !env_name) return NULL;

    rxvml_normalize_address_name(env_name, normalized, sizeof(normalized));
    if (normalized[0] == 0) return NULL;

    for (i = 0; i < ctx->address_callback_size; i++) {
        if ((ctx->address_callbacks[i].callback ||
             ctx->address_callbacks[i].function_callback ||
             ctx->address_callbacks[i].callback_spans ||
             ctx->address_callbacks[i].function_callback_spans) &&
            strcmp(ctx->address_callbacks[i].env_name, normalized) == 0) {
            if (out_handle) *out_handle = (int)i + 1;
            return &ctx->address_callbacks[i];
        }
    }

    return NULL;
}

static void rxvml_free_address_callback_handle(rxvml_context* ctx, int handle) {
    rxvml_address_callback_entry* entry = rxvml_get_address_callback(ctx, handle);
    if (!entry) return;
    entry->env_name[0] = 0;
    entry->instance_id[0] = 0;
    entry->callback = NULL;
    entry->function_callback = NULL;
    entry->callback_spans = NULL;
    entry->function_callback_spans = NULL;
    entry->userdata = NULL;
}

static int rxvml_alloc_address_callback_handle(
    rxvml_context* ctx,
    const char* env_name,
    const char* instance_id,
    rxvml_address_callback callback,
    rxvml_address_function_callback function_callback,
    rxvml_address_callback_spans callback_spans,
    rxvml_address_function_callback_spans function_callback_spans,
    void* userdata) {

    char normalized[256];
    int existing_handle = 0;
    size_t i;

    if (!ctx || !env_name || (!callback && !function_callback && !callback_spans && !function_callback_spans)) return 0;

    rxvml_normalize_address_name(env_name, normalized, sizeof(normalized));
    if (normalized[0] == 0) return 0;

    if (rxvml_get_address_callback_by_name(ctx, normalized, &existing_handle)) {
        if (instance_id) {
            strncpy(ctx->address_callbacks[existing_handle - 1].instance_id, instance_id,
                    sizeof(ctx->address_callbacks[existing_handle - 1].instance_id) - 1);
            ctx->address_callbacks[existing_handle - 1].instance_id[sizeof(ctx->address_callbacks[existing_handle - 1].instance_id) - 1] = 0;
        } else {
            ctx->address_callbacks[existing_handle - 1].instance_id[0] = 0;
        }
        ctx->address_callbacks[existing_handle - 1].callback = callback;
        ctx->address_callbacks[existing_handle - 1].function_callback = function_callback;
        ctx->address_callbacks[existing_handle - 1].callback_spans = callback_spans;
        ctx->address_callbacks[existing_handle - 1].function_callback_spans = function_callback_spans;
        ctx->address_callbacks[existing_handle - 1].userdata = userdata;
        return existing_handle;
    }

    for (i = 0; i < ctx->address_callback_size; i++) {
        if (!ctx->address_callbacks[i].callback && !ctx->address_callbacks[i].function_callback &&
            !ctx->address_callbacks[i].callback_spans && !ctx->address_callbacks[i].function_callback_spans) {
            strncpy(ctx->address_callbacks[i].env_name, normalized, sizeof(ctx->address_callbacks[i].env_name) - 1);
            ctx->address_callbacks[i].env_name[sizeof(ctx->address_callbacks[i].env_name) - 1] = 0;
            if (instance_id) {
                strncpy(ctx->address_callbacks[i].instance_id, instance_id, sizeof(ctx->address_callbacks[i].instance_id) - 1);
                ctx->address_callbacks[i].instance_id[sizeof(ctx->address_callbacks[i].instance_id) - 1] = 0;
            } else {
                ctx->address_callbacks[i].instance_id[0] = 0;
            }
            ctx->address_callbacks[i].callback = callback;
            ctx->address_callbacks[i].function_callback = function_callback;
            ctx->address_callbacks[i].callback_spans = callback_spans;
            ctx->address_callbacks[i].function_callback_spans = function_callback_spans;
            ctx->address_callbacks[i].userdata = userdata;
            return (int)i + 1;
        }
    }

    {
        size_t old_size = ctx->address_callback_size;
        size_t new_size = old_size == 0 ? 8 : old_size * 2;
        rxvml_address_callback_entry* new_callbacks = rxvml_memory_resize(
            ctx,
            ctx->address_callbacks,
            sizeof(rxvml_address_callback_entry) * old_size,
            sizeof(rxvml_address_callback_entry) * new_size);
        if (!new_callbacks) return 0;

        ctx->address_callbacks = new_callbacks;
        for (i = old_size; i < new_size; i++) {
            ctx->address_callbacks[i].env_name[0] = 0;
            ctx->address_callbacks[i].instance_id[0] = 0;
            ctx->address_callbacks[i].callback = NULL;
            ctx->address_callbacks[i].function_callback = NULL;
            ctx->address_callbacks[i].callback_spans = NULL;
            ctx->address_callbacks[i].function_callback_spans = NULL;
            ctx->address_callbacks[i].userdata = NULL;
        }

        strncpy(ctx->address_callbacks[old_size].env_name, normalized, sizeof(ctx->address_callbacks[old_size].env_name) - 1);
        ctx->address_callbacks[old_size].env_name[sizeof(ctx->address_callbacks[old_size].env_name) - 1] = 0;
        if (instance_id) {
            strncpy(ctx->address_callbacks[old_size].instance_id, instance_id, sizeof(ctx->address_callbacks[old_size].instance_id) - 1);
            ctx->address_callbacks[old_size].instance_id[sizeof(ctx->address_callbacks[old_size].instance_id) - 1] = 0;
        }
        ctx->address_callbacks[old_size].callback = callback;
        ctx->address_callbacks[old_size].function_callback = function_callback;
        ctx->address_callbacks[old_size].callback_spans = callback_spans;
        ctx->address_callbacks[old_size].function_callback_spans = function_callback_spans;
        ctx->address_callbacks[old_size].userdata = userdata;
        ctx->address_callback_size = new_size;
        return (int)old_size + 1;
    }
}

static int rxvml_copy_address_function_response(value *, const rxvml_address_function_response *);
/* Existing counted RXPA value view includes the valid empty/NULL buffer. */
int rxvm_string_view(rxpa_attribute_value, const char **, size_t *);

static int rxvml_span_charge(size_t amount, size_t *used) {
    if (amount > RXVML_ADDRESS_SPAN_MAX_BYTES - *used) return -1;
    *used += amount; return 0;
}
static int rxvml_span_valid(rxvml_text_span span, size_t *used) {
    if ((!span.data && span.length) || rxvml_span_charge(span.length, used)) return -1;
#ifndef NUTF8
    if (span.length && validate_utf8_bytes(span.data, span.length, NULL)) return -1;
#endif
    return 0;
}
static int rxvml_span_label(const char *text, size_t *used) {
    size_t length = 0u;
    if (!text) return 0;
    while (length <= RXVML_ADDRESS_SPAN_MAX_BYTES - *used && text[length]) ++length;
    if (rxvml_span_charge(length, used)) return -1;
#ifndef NUTF8
    if (length && validate_utf8_bytes(text, length, NULL)) return -1;
#endif
    return 0;
}
static int rxvml_span_snapshot(rxvml_context *ctx, value *source,
        rxvml_text_span *span, size_t *used, int label) {
    const char *data;
    size_t length;
    char *copy;
    (void)ctx;
    if (rxvm_string_view((rxpa_attribute_value)source, &data, &length) ||
        length >= RXVML_ADDRESS_SPAN_MAX_BYTES ||
        (label && length && memchr(data, 0, length)) ||
        rxvml_span_charge(length + 1u, used)) return -1;
    copy = malloc(length + 1u);
    if (!copy) return -1;
    if (length) memcpy(copy, data, length);
    copy[length] = 0; span->data = copy; span->length = length;
    return 0;
}
static void rxvml_span_binding_free(rxvml_address_binding_spans *binding) {
    free((void *)binding->kind); free((void *)binding->internal_name);
    free((void *)binding->external_alias); free((void *)binding->flags);
    free((void *)binding->value.data);
}
static int rxvml_span_binding_snapshot(rxvml_context *ctx, value *source,
        rxvml_address_binding_spans *binding, size_t *used) {
    rxvml_text_span text = {0};
    if (!source || source->num_attributes < RXVML_ADDRESS_BINDING_ATTR_COUNT) return -1;
#define RXVML_SNAPSHOT_LABEL(member, ordinal) \
    if (rxvml_span_snapshot(ctx, source->attributes[(ordinal)], &text, used, 1)) return -1; \
    binding->member = text.data
    RXVML_SNAPSHOT_LABEL(kind, RXVML_ADDRESS_BINDING_KIND);
    RXVML_SNAPSHOT_LABEL(internal_name, RXVML_ADDRESS_BINDING_INTERNAL_NAME);
    RXVML_SNAPSHOT_LABEL(external_alias, RXVML_ADDRESS_BINDING_EXTERNAL_ALIAS);
    RXVML_SNAPSHOT_LABEL(flags, RXVML_ADDRESS_BINDING_FLAGS);
#undef RXVML_SNAPSHOT_LABEL
    if (rxvml_span_snapshot(ctx, source->attributes[RXVML_ADDRESS_BINDING_VALUE], &binding->value, used, 0)) return -1;
    binding->value_object = (rxvml_value *)source->attributes[RXVML_ADDRESS_BINDING_VALUE_OBJECT];
    return 0;
}
static int rxvml_copy_address_response_spans(value *destination,
        const rxvml_address_response_spans *response) {
    rxvml_address_response legacy;
    rxvml_address_binding *bindings = NULL;
    size_t index, used = 0u;
    int result = -1;
    if (response->struct_size < sizeof(*response) ||
        rxvml_span_label(response->condition_name, &used) ||
        rxvml_span_valid(response->diagnostic, &used) ||
        response->updated_binding_count > RXVML_ADDRESS_SPAN_MAX_BYTES / sizeof(*bindings) ||
        (response->updated_binding_count && !response->updated_bindings)) return -1;
    if (rxvml_span_charge(response->updated_binding_count * sizeof(*bindings), &used)) return -1;
    if (response->updated_binding_count) {
        bindings = calloc(response->updated_binding_count, sizeof(*bindings));
        if (!bindings) return -1;
    }
    for (index = 0u; index < response->updated_binding_count; ++index) {
        const rxvml_address_binding_spans *source = &response->updated_bindings[index];
        if (rxvml_span_label(source->kind, &used) || rxvml_span_label(source->internal_name, &used) ||
            rxvml_span_label(source->external_alias, &used) || rxvml_span_label(source->flags, &used) ||
            rxvml_span_valid(source->value, &used)) goto done;
        bindings[index].kind = source->kind; bindings[index].internal_name = source->internal_name;
        bindings[index].external_alias = source->external_alias; bindings[index].flags = source->flags;
        bindings[index].value = ""; bindings[index].value_object = source->value_object;
    }
    /* Existing response construction remains the sole physical protocol owner.
     * Exact spans replace placeholders before any Rexx observation can occur. */
    memset(&legacy, 0, sizeof(legacy)); legacy.rc = response->rc;
    legacy.condition_name = response->condition_name;
    legacy.diagnostic = response->diagnostic.data ? "" : NULL;
    legacy.updated_binding_count = response->updated_binding_count; legacy.updated_bindings = bindings;
    if (rxvml_copy_address_response(destination, &legacy)) goto done;
    if (response->diagnostic.data && rxvml_set_str((rxvml_value *)
            destination->attributes[RXVML_ADDRESS_RESPONSE_DIAGNOSTICS]->attributes[0],
            response->diagnostic.data, response->diagnostic.length)) goto done;
    for (index = 0u; index < response->updated_binding_count; ++index) {
        value *binding = destination->attributes[RXVML_ADDRESS_RESPONSE_UPDATED_BINDINGS]->attributes[index];
        const rxvml_text_span text = response->updated_bindings[index].value;
        if (rxvml_set_str((rxvml_value *)binding->attributes[RXVML_ADDRESS_BINDING_VALUE], text.data, text.length)) goto done;
    }
    result = 0;
done:
    free(bindings); return result;
}
static int rxvml_copy_address_function_response_spans(value *destination,
        const rxvml_address_function_response_spans *response) {
    rxvml_address_function_response legacy;
    size_t used = 0u;
    if (!destination || destination->num_attributes < RXVML_ADDRESS_FUNCTION_RESPONSE_ATTR_COUNT ||
        response->struct_size < sizeof(*response) ||
        (response->has_result != 0 && response->has_result != 1) ||
        rxvml_span_label(response->condition_name, &used) ||
        rxvml_span_valid(response->diagnostic, &used) ||
        rxvml_span_valid(response->result, &used)) return -1;
    memset(&legacy, 0, sizeof(legacy)); legacy.rc = response->rc;
    legacy.condition_name = response->condition_name; legacy.result = "";
    legacy.diagnostic = response->diagnostic.data ? "" : NULL;
    if (rxvml_copy_address_function_response(destination, &legacy)) return -1;
    if (response->has_result && rxvml_set_str((rxvml_value *)destination->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_RESULT],
            response->result.data, response->result.length)) return -1;
    set_int(destination->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_HAS_RESULT], response->has_result);
    if (response->diagnostic.data && rxvml_set_str((rxvml_value *)
            destination->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_DIAGNOSTICS]->attributes[0],
            response->diagnostic.data, response->diagnostic.length)) return -1;
    return 0;
}
static void rxvml_native_address_execute_spans(rxvml_context *ctx,
        const rxvml_address_callback_entry *entry, value *source, value *destination,
        rxpa_attribute_value ret, rxpa_attribute_value signal) {
    rxvml_address_request_spans request;
    rxvml_address_response_spans response;
    rxvml_address_binding_spans *bindings = NULL;
    rxvml_text_span environment = {0};
    value *array;
    size_t index, used = 0u, count = 0u;
    int callback_result, result = -1;
    memset(&request, 0, sizeof(request)); memset(&response, 0, sizeof(response));
    request.struct_size = sizeof(request); response.struct_size = sizeof(response);
    if (!source || source->num_attributes < RXVML_ADDRESS_REQUEST_ATTR_COUNT ||
        source->attributes[RXVML_ADDRESS_REQUEST_BINDING_COUNT]->int_value < 0) goto done;
    count = (size_t)source->attributes[RXVML_ADDRESS_REQUEST_BINDING_COUNT]->int_value;
    array = source->attributes[RXVML_ADDRESS_REQUEST_BINDINGS];
    if ((!array && count) || (array && count > array->num_attributes) ||
        count > RXVML_ADDRESS_SPAN_MAX_BYTES / sizeof(*bindings) ||
        rxvml_span_charge(count * sizeof(*bindings), &used)) goto done;
    if (count) { bindings = calloc(count, sizeof(*bindings)); if (!bindings) goto done; }
    for (index = 0u; index < count; ++index)
        if (rxvml_span_binding_snapshot(ctx, array->attributes[index], &bindings[index], &used)) goto done;
    if (rxvml_span_snapshot(ctx, source->attributes[RXVML_ADDRESS_REQUEST_COMMAND], &request.command, &used, 0) ||
        rxvml_span_snapshot(ctx, source->attributes[RXVML_ADDRESS_REQUEST_ENVIRONMENT_NAME], &environment, &used, 1)) goto done;
    request.environment_name = environment.data; request.binding_count = count; request.bindings = bindings;
    request.stdin_endpoint = (rxvml_value *)source->attributes[RXVML_ADDRESS_REQUEST_STDIN_ENDPOINT];
    request.stdout_endpoint = (rxvml_value *)source->attributes[RXVML_ADDRESS_REQUEST_STDOUT_ENDPOINT];
    request.stderr_endpoint = (rxvml_value *)source->attributes[RXVML_ADDRESS_REQUEST_STDERR_ENDPOINT];
    request.sandbox = (rxvml_value *)source->attributes[RXVML_ADDRESS_REQUEST_SANDBOX];
    callback_result = entry->callback_spans(ctx, &request, &response, entry->userdata);
    if (callback_result && !response.rc) response.rc = callback_result;
    result = rxvml_copy_address_response_spans(destination, &response);
    if (!result && ret) set_int((value *)ret, response.rc);
    if (response.release) response.release(response.release_userdata);
done:
    if (bindings) for (index = 0u; index < count; ++index) rxvml_span_binding_free(&bindings[index]);
    free(bindings); free((void *)request.command.data); free((void *)environment.data);
    if (result) rxvml_set_native_failure(signal, SIGNAL_FAILURE, "Invalid or unavailable native ADDRESS span response");
}
static void rxvml_native_address_invoke_spans(rxvml_context *ctx,
        const rxvml_address_callback_entry *entry, value *source, value *destination,
        rxpa_attribute_value ret, rxpa_attribute_value signal) {
    rxvml_address_function_request_spans request;
    rxvml_address_function_response_spans response;
    rxvml_text_span environment = {0}, function = {0}, flags = {0}, *arguments = NULL;
    value *array;
    size_t index, count = 0u, used = 0u;
    int callback_result, result = -1;
    memset(&request, 0, sizeof(request)); memset(&response, 0, sizeof(response));
    request.struct_size = sizeof(request); response.struct_size = sizeof(response);
    if (!source || source->num_attributes < RXVML_ADDRESS_FUNCTION_REQUEST_ATTR_COUNT) goto done;
    array = source->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_ARGUMENTS];
    if (array) count = array->num_attributes;
    if (count > RXVML_ADDRESS_SPAN_MAX_BYTES / sizeof(*arguments) ||
        rxvml_span_charge(count * sizeof(*arguments), &used)) goto done;
    if (count) { arguments = calloc(count, sizeof(*arguments)); if (!arguments) goto done; }
    for (index = 0u; index < count; ++index)
        if (rxvml_span_snapshot(ctx, array->attributes[index], &arguments[index], &used, 0)) goto done;
    if (rxvml_span_snapshot(ctx, source->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_ENVIRONMENT_NAME], &environment, &used, 1) ||
        rxvml_span_snapshot(ctx, source->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_FUNCTION_NAME], &function, &used, 1) ||
        rxvml_span_snapshot(ctx, source->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_FLAGS], &flags, &used, 1)) goto done;
    request.environment_name = environment.data; request.function_name = function.data;
    request.flags = flags.data; request.argc = count; request.args = arguments;
    request.sandbox = (rxvml_value *)source->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_SANDBOX];
    callback_result = entry->function_callback_spans(ctx, &request, &response, entry->userdata);
    if (callback_result && !response.rc) response.rc = callback_result;
    result = rxvml_copy_address_function_response_spans(destination, &response);
    if (!result && ret) set_int((value *)ret, response.rc);
    if (response.release) response.release(response.release_userdata);
done:
    if (arguments) for (index = 0u; index < count; ++index) free((void *)arguments[index].data);
    free(arguments); free((void *)environment.data); free((void *)function.data); free((void *)flags.data);
    if (result) rxvml_set_native_failure(signal, SIGNAL_FAILURE, "Invalid or unavailable native ADDRESS function span response");
}

static void rxvml_native_address_execute(
    rxinteger argc,
    rxpa_attribute_value* args,
    rxpa_attribute_value ret,
    rxpa_attribute_value signal) {

    rxvml_context* ctx = rxvml_current_context();
    rxvml_address_callback_entry* entry;
    rxvml_address_request request;
    rxvml_address_response response;
    rxvml_address_binding* bindings = NULL;
    value* request_value;
    value* response_value;
    value* binding_array;
    int handle;
    int callback_rc;
    size_t binding_count;
    size_t i;

    rxvml_reset_native_signal(signal);
    if (ret) set_int((value*)ret, -1);

    if (argc != 3 || !args) {
        rxvml_set_native_failure(signal, SIGNAL_INVALID_ARGUMENTS, "native ADDRESS bridge expected handle, request, and response");
        return;
    }

    if (!ctx) {
        rxvml_set_native_failure(signal, SIGNAL_FAILURE, "native ADDRESS bridge has no active rxvml context");
        return;
    }

    handle = (int)((value*)args[0])->int_value;
    entry = rxvml_get_address_callback(ctx, handle);
    if (!entry) {
        rxvml_set_native_failure(signal, SIGNAL_FAILURE, "native ADDRESS callback handle is not registered");
        return;
    }
    if (entry->callback_spans) {
        rxvml_address_callback_entry selected = *entry;
        rxvml_native_address_execute_spans(ctx, &selected, (value *)args[1], (value *)args[2], ret, signal);
        return;
    }
    if (!entry->callback) {
        rxvml_set_native_failure(signal, SIGNAL_FAILURE, "native ADDRESS command callback is not registered");
        return;
    }

    request_value = (value*)args[1];
    response_value = (value*)args[2];
    if (!request_value || request_value->num_attributes < RXVML_ADDRESS_REQUEST_ATTR_COUNT) {
        rxvml_set_native_failure(signal, SIGNAL_INVALID_ARGUMENTS, "native ADDRESS request object is malformed");
        return;
    }

    if (request_value->attributes[RXVML_ADDRESS_REQUEST_BINDING_COUNT]->int_value < 0) {
        rxvml_set_native_failure(signal, SIGNAL_INVALID_ARGUMENTS, "native ADDRESS request binding count is negative");
        return;
    }

    /*
     * Level B object attributes are emitted in metadata order, not source
     * declaration order. These indexes match _rxsysb.addressrequest and
     * _rxsysb.addressbinding metadata from lib/rxfnsb/rexx/_address.rexx.
     */
    binding_count = (size_t)request_value->attributes[RXVML_ADDRESS_REQUEST_BINDING_COUNT]->int_value;
    binding_array = request_value->attributes[RXVML_ADDRESS_REQUEST_BINDINGS];
    if (!binding_array && binding_count > 0) {
        rxvml_set_native_failure(signal, SIGNAL_INVALID_ARGUMENTS, "native ADDRESS request bindings are malformed");
        return;
    }
    if (binding_array && binding_count > binding_array->num_attributes) {
        binding_count = binding_array->num_attributes;
    }

    if (binding_count > 0) {
        bindings = rxvml_memory_calloc(ctx, binding_count,
                                      sizeof(rxvml_address_binding));
        if (!bindings) {
            rxvml_set_native_failure(signal, SIGNAL_FAILURE, "failed to allocate native ADDRESS binding view");
            return;
        }

        for (i = 0; i < binding_count; i++) {
            value* binding = binding_array->attributes[i];
            if (binding && binding->num_attributes >= 5) {
                bindings[i].external_alias = rxvml_value_cstr(binding->attributes[RXVML_ADDRESS_BINDING_EXTERNAL_ALIAS]);
                bindings[i].flags = rxvml_value_cstr(binding->attributes[RXVML_ADDRESS_BINDING_FLAGS]);
                bindings[i].internal_name = rxvml_value_cstr(binding->attributes[RXVML_ADDRESS_BINDING_INTERNAL_NAME]);
                bindings[i].kind = rxvml_value_cstr(binding->attributes[RXVML_ADDRESS_BINDING_KIND]);
                bindings[i].value = rxvml_value_cstr(binding->attributes[RXVML_ADDRESS_BINDING_VALUE]);
                if (binding->num_attributes > RXVML_ADDRESS_BINDING_VALUE_OBJECT) {
                    bindings[i].value_object = (rxvml_value*)binding->attributes[RXVML_ADDRESS_BINDING_VALUE_OBJECT];
                }
            }
        }
    }

    request.command = rxvml_value_cstr(request_value->attributes[RXVML_ADDRESS_REQUEST_COMMAND]);
    request.environment_name = rxvml_value_cstr(request_value->attributes[RXVML_ADDRESS_REQUEST_ENVIRONMENT_NAME]);
    request.stdin_endpoint = (rxvml_value*)request_value->attributes[RXVML_ADDRESS_REQUEST_STDIN_ENDPOINT];
    request.stdout_endpoint = (rxvml_value*)request_value->attributes[RXVML_ADDRESS_REQUEST_STDOUT_ENDPOINT];
    request.stderr_endpoint = (rxvml_value*)request_value->attributes[RXVML_ADDRESS_REQUEST_STDERR_ENDPOINT];
    request.binding_count = binding_count;
    request.bindings = bindings;
    request.sandbox = (rxvml_value*)request_value->attributes[RXVML_ADDRESS_REQUEST_SANDBOX];

    response.rc = 0;
    response.condition_name = NULL;
    response.diagnostic = NULL;
    response.updated_binding_count = 0;
    response.updated_bindings = NULL;

    callback_rc = entry->callback(ctx, &request, &response, entry->userdata);
    if (callback_rc != 0 && response.rc == 0) response.rc = callback_rc;

    if (rxvml_copy_address_response(response_value, &response) != 0) {
        rxvml_set_native_failure(signal, SIGNAL_FAILURE, "failed to copy native ADDRESS response");
        rxvml_memory_free(ctx, bindings);
        return;
    }

    if (ret) set_int((value*)ret, (rxinteger)response.rc);
    rxvml_memory_free(ctx, bindings);
}

static int rxvml_copy_address_function_response(
    value* response_value,
    const rxvml_address_function_response* response) {

    value* diagnostics;

    if (!response_value || !response ||
        response_value->num_attributes < RXVML_ADDRESS_FUNCTION_RESPONSE_LEGACY_ATTR_COUNT) return -1;

    if (rxvml_set_value_cstr(
            response_value->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_CONDITION_NAME],
            response->condition_name ? response->condition_name : "") != 0) return -1;
    set_int(response_value->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_RC],
            (rxinteger)response->rc);
    if (rxvml_set_value_cstr(
            response_value->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_RESULT],
            response->result ? response->result : "") != 0) return -1;
    if (response_value->num_attributes > RXVML_ADDRESS_FUNCTION_RESPONSE_HAS_RESULT)
        set_int(response_value->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_HAS_RESULT], 1);

    diagnostics = response_value->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_DIAGNOSTICS];
    if (response->diagnostic && diagnostics) {
        set_int(response_value->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_DIAGNOSTIC_COUNT], 1);
        set_num_attributes(diagnostics, 1);
        if (rxvml_set_value_cstr(diagnostics->attributes[0], response->diagnostic) != 0) return -1;
    } else {
        set_int(response_value->attributes[RXVML_ADDRESS_FUNCTION_RESPONSE_DIAGNOSTIC_COUNT], 0);
        if (diagnostics) set_num_attributes(diagnostics, 0);
    }

    return 0;
}

static void rxvml_native_address_invoke(
    rxinteger argc,
    rxpa_attribute_value* args,
    rxpa_attribute_value ret,
    rxpa_attribute_value signal) {

    rxvml_context* ctx = rxvml_current_context();
    rxvml_address_callback_entry* entry;
    rxvml_address_function_request request;
    rxvml_address_function_response response;
    value* request_value;
    value* response_value;
    value* arguments_value;
    const char** argument_texts = NULL;
    int handle;
    int callback_rc;
    size_t argument_count = 0;
    size_t i;

    rxvml_reset_native_signal(signal);
    if (ret) set_int((value*)ret, -1);

    if (argc != 3 || !args) {
        rxvml_set_native_failure(signal, SIGNAL_INVALID_ARGUMENTS, "native ADDRESS function bridge expected handle, request, and response");
        return;
    }

    if (!ctx) {
        rxvml_set_native_failure(signal, SIGNAL_FAILURE, "native ADDRESS function bridge has no active rxvml context");
        return;
    }

    handle = (int)((value*)args[0])->int_value;
    entry = rxvml_get_address_callback(ctx, handle);
    if (!entry) {
        rxvml_set_native_failure(signal, SIGNAL_FAILURE, "native ADDRESS callback handle is not registered");
        return;
    }
    if (entry->function_callback_spans) {
        rxvml_address_callback_entry selected = *entry;
        rxvml_native_address_invoke_spans(ctx, &selected, (value *)args[1], (value *)args[2], ret, signal);
        return;
    }
    if (!entry->function_callback) {
        rxvml_set_native_failure(signal, SIGNAL_FAILURE, "native ADDRESS function callback is not registered");
        return;
    }

    request_value = (value*)args[1];
    response_value = (value*)args[2];
    if (!request_value || request_value->num_attributes < RXVML_ADDRESS_FUNCTION_REQUEST_ATTR_COUNT) {
        rxvml_set_native_failure(signal, SIGNAL_INVALID_ARGUMENTS, "native ADDRESS function request object is malformed");
        return;
    }

    arguments_value = request_value->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_ARGUMENTS];
    if (arguments_value) argument_count = arguments_value->num_attributes;
    if (argument_count > 0) {
        argument_texts = rxvml_memory_calloc(ctx, argument_count,
                                            sizeof(char*));
        if (!argument_texts) {
            rxvml_set_native_failure(signal, SIGNAL_FAILURE, "failed to allocate native ADDRESS function argument view");
            return;
        }
        for (i = 0; i < argument_count; i++) {
            argument_texts[i] = rxvml_value_cstr(arguments_value->attributes[i]);
        }
    }

    request.environment_name = rxvml_value_cstr(request_value->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_ENVIRONMENT_NAME]);
    request.function_name = rxvml_value_cstr(request_value->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_FUNCTION_NAME]);
    request.argc = argument_count;
    request.args = argument_texts;
    request.sandbox = (rxvml_value*)request_value->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_SANDBOX];
    request.flags = rxvml_value_cstr(request_value->attributes[RXVML_ADDRESS_FUNCTION_REQUEST_FLAGS]);

    response.rc = 0;
    response.result = NULL;
    response.condition_name = NULL;
    response.diagnostic = NULL;

    callback_rc = entry->function_callback(ctx, &request, &response, entry->userdata);
    if (callback_rc != 0 && response.rc == 0) response.rc = callback_rc;

    if (rxvml_copy_address_function_response(response_value, &response) != 0) {
        rxvml_set_native_failure(signal, SIGNAL_FAILURE, "failed to copy native ADDRESS function response");
        rxvml_memory_free(ctx, argument_texts);
        return;
    }

    if (ret) set_int((value*)ret, (rxinteger)response.rc);
    rxvml_memory_free(ctx, argument_texts);
}

static void rxvml_native_address_match(
    rxinteger argc,
    rxpa_attribute_value* args,
    rxpa_attribute_value ret,
    rxpa_attribute_value signal) {

    rxvml_context* ctx = rxvml_current_context();
    const char* env_name;

    rxvml_reset_native_signal(signal);
    if (ret) set_int((value*)ret, 0);

    if (argc != 1 || !args) return;
    if (!ctx) return;

    env_name = rxvml_value_cstr((value*)args[0]);
    if (rxvml_get_address_callback_by_name(ctx, env_name, NULL)) {
        if (ret) set_int((value*)ret, 1000);
    }
}

static void rxvml_native_address_id(
    rxinteger argc,
    rxpa_attribute_value* args,
    rxpa_attribute_value ret,
    rxpa_attribute_value signal) {

    rxvml_context* ctx = rxvml_current_context();
    rxvml_address_callback_entry* entry;
    const char* env_name;

    rxvml_reset_native_signal(signal);
    if (ret) rxvml_set_value_cstr((value*)ret, "");

    if (argc != 1 || !args) return;
    if (!ctx) return;

    env_name = rxvml_value_cstr((value*)args[0]);
    entry = rxvml_get_address_callback_by_name(ctx, env_name, NULL);
    if (entry && ret) rxvml_set_value_cstr((value*)ret, entry->instance_id);
}

static void rxvml_native_address_handle(
    rxinteger argc,
    rxpa_attribute_value* args,
    rxpa_attribute_value ret,
    rxpa_attribute_value signal) {

    rxvml_context* ctx = rxvml_current_context();
    const char* env_name;
    int handle = 0;

    rxvml_reset_native_signal(signal);
    if (ret) set_int((value*)ret, 0);

    if (argc != 1 || !args) return;
    if (!ctx) return;

    env_name = rxvml_value_cstr((value*)args[0]);
    rxvml_get_address_callback_by_name(ctx, env_name, &handle);
    if (ret) set_int((value*)ret, handle);
}

/* A process registration is only a route to the active context. It grants no
 * authority: the owning linker request supplies the private live callback.
 * Recursion cannot cause an accessor or forged object to enroll another owner. */
static void rxvml_native_inline_dispatch(enum rxvml_inline_operation operation,
        rxinteger argc, rxpa_attribute_value *args, rxpa_attribute_value ret,
        rxpa_attribute_value signal) {
    rxvml_context *ctx = rxvml_current_context();
    size_t expected = operation == RXVML_INLINE_TOKEN ? 5u : 6u;
    rxvml_value *staged;
    int entered = 0;
    rxvml_reset_native_signal(signal);
    if (!ret) return;
    staged = rxvml_value_new(ctx);
    if (!staged) {
        rxvml_set_native_failure(signal, SIGNAL_FAILURE,
                "inline authority result allocation failed");
        return;
    }
    if (operation != RXVML_INLINE_TOKEN) rxvml_set_int(staged, 0);
    /* Selected inliner2 requests additionally pin the provider's lazy profile.
     * Retain the original arity for independent authority-hook consumers. The
     * installed owner decides which complete tuples it is willing to prove. */
    if (rxvml_inline_context_matches(ctx) && args && argc >= 0 &&
        ((size_t)argc == expected || (size_t)argc == expected + 1u) &&
        ctx->inline_callback && !ctx->inline_callback_active) {
        ctx->inline_callback_active = 1;
        entered = 1;
        if (ctx->inline_callback(ctx, ctx->inline_userdata, operation, (size_t)argc,
                    (rxvml_value *const *)args, staged) != 1) {
            value_zero((value *)staged);
            if (operation != RXVML_INLINE_TOKEN) rxvml_set_int(staged, 0);
        }
    }
    /* Native result and argument pointers may alias. Publish only after every
     * borrowed input has been inspected; payload copies own their references. */
    copy_value((value *)ret, (value *)staged);
    rxvml_value_free(staged);
    if (entered) ctx->inline_callback_active = 0;
}

static void rxvml_native_inline_token(rxinteger argc,
        rxpa_attribute_value *args, rxpa_attribute_value ret,
        rxpa_attribute_value signal) {
    rxvml_native_inline_dispatch(RXVML_INLINE_TOKEN, argc, args, ret, signal);
}

static void rxvml_native_inline_check(rxinteger argc,
        rxpa_attribute_value *args, rxpa_attribute_value ret,
        rxpa_attribute_value signal) {
    rxvml_native_inline_dispatch(RXVML_INLINE_CHECK, argc, args, ret, signal);
}

static void rxvml_native_inline_startup_check(rxinteger argc,
        rxpa_attribute_value *args, rxpa_attribute_value ret,
        rxpa_attribute_value signal) {
    rxvml_native_inline_dispatch(RXVML_INLINE_STARTUP_CHECK, argc, args, ret, signal);
}

rxvml_context* rxvml_create(const char* location, unsigned flags) {
    rxvml_context* ctx;
    static const char rxvml_address_plugin_id[] = "rxvml-address-bridge";

    /* Initialize mandatory plugins */
    CALL_PLUGIN_INITIALIZER(decnumber);

    ctx = malloc(sizeof(rxvml_context));
    if (!ctx) return NULL;
    rxinimod(&ctx->vm);
    if (location) {
        ctx->vm.location = strdup(location);
        if (!ctx->vm.location || rxvm_set_provider_path(&ctx->vm, location)) {
            rxfremod(&ctx->vm);
            free(ctx);
            return NULL;
        }
    }
    ctx->vm.debug_mode = flags;
    ctx->last_error = NULL;
    ctx->last_error_text[0] = '\0';
    ctx->registry = NULL;
    ctx->registry_size = 0;
    ctx->address_callbacks = NULL;
    ctx->address_callback_size = 0;
    ctx->inline_callback = NULL;
    ctx->inline_userdata = NULL;
    ctx->inline_callback_active = 0;
    ctx->inline_procedures = NULL;
    ctx->inline_module_count = 0u;
    ctx->inline_generation = 0u;
    ctx->inline_sealed = 0;

    /* These bridges resolve all mutable state through the active RXVML
     * context. Distinct context-owner threads may therefore enter them at the
     * same time, including user callbacks that intentionally synchronize. */
    rxvm_register_static_plugin_capability(
            rxvml_address_plugin_id,
            RXPA_PLUGIN_CAP_PROCESS_REENTRANT);
    rxvm_addfunc_for_plugin(rxvml_address_plugin_id,
                            rxvml_native_address_execute,
                            "_rxsysb._native_address_execute", 0, 0, 0);
    rxvm_addfunc_for_plugin(rxvml_address_plugin_id,
                            rxvml_native_address_invoke,
                            "_rxsysb._native_address_invoke", 0, 0, 0);
    rxvm_addfunc_for_plugin(rxvml_address_plugin_id,
                            rxvml_native_address_match,
                            "_rxsysb._native_address_match", 0, 0, 0);
    rxvm_addfunc_for_plugin(rxvml_address_plugin_id,
                            rxvml_native_address_handle,
                            "_rxsysb._native_address_handle", 0, 0, 0);
    rxvm_addfunc_for_plugin(rxvml_address_plugin_id,
                            rxvml_native_address_id,
                            "_rxsysb._native_address_id", 0, 0, 0);
    rxvm_addfunc_for_plugin(rxvml_address_plugin_id,
                            rxvml_native_inline_token,
                            "_rxlinkinline.selectiontoken", 0, 0, 0);
    rxvm_addfunc_for_plugin(rxvml_address_plugin_id,
                            rxvml_native_inline_check,
                            "_rxlinkinline.selectioncheck", 0, 0, 0);
    rxvm_addfunc_for_plugin(rxvml_address_plugin_id,
                            rxvml_native_inline_startup_check,
                            "_rxlinkinline.startupcheck", 0, 0, 0);
    if (rxldmodp(&ctx->vm) == -1) {
        rxfremod(&ctx->vm);
        free(ctx);
        return NULL;
    }

    return ctx;
}

void rxvml_destroy(rxvml_context* ctx) {
    size_t i;
    if (!ctx) return;
    ctx->inline_callback = NULL; ctx->inline_userdata = NULL;
    ctx->inline_sealed = 0;
    /* Pins can outlive their context, but never its native module pointers. */
    while (ctx->inline_procedures) {
        rxvml_inline_procedure *pin = ctx->inline_procedures;
        ctx->inline_procedures = pin->next;
        pin->owner = NULL; pin->module = NULL; pin->file = NULL;
        pin->procedure = NULL; pin->previous = NULL; pin->next = NULL;
    }
    if (ctx->registry) {
        for (i = 0; i < ctx->registry_size; i++) {
            if (ctx->registry[i].obj) {
                rxvml_value_free((rxvml_value *)ctx->registry[i].obj);
            }
        }
        rxvml_memory_free(ctx, ctx->registry);
    }
    rxvml_memory_free(ctx, ctx->address_callbacks);
    rxfremod(&ctx->vm);
    free(ctx);
}

int rxvml_load_module_file(rxvml_context* ctx, const char* rxbin_path) {
    return rxldmod(&ctx->vm, (char*)rxbin_path);
}

int rxvml_load_module_buffer(rxvml_context* ctx, const void* buf, size_t len) {
    return rxldmodm(&ctx->vm, (char*)buf, len);
}

rxvml_value* rxvml_value_new(rxvml_context* ctx) {
    value *result = value_f_in(ctx ? ctx->vm.worker.memory_worker : 0);
#ifdef CREXX_VM_PROFILING
    rxvm_profile_mark_value_origin(
            result, RXVM_PROFILE_VALUE_ORIGIN_API_NATIVE);
#endif
    return (rxvml_value*)result;
}

void rxvml_set_int(rxvml_value* v, rxinteger i) {
    set_int((value*)v, i);
}

int rxvml_set_str(rxvml_value* v, const char* s, size_t len) {
    rxvm_memory_worker *previous;
    int result;
    if (!v) return -1;
    previous = rxvm_memory_enter(rxvm_memory_owner(v));
    result = set_string_validated((value*)v, s ? s : "", s ? len : 0);
    rxvm_memory_leave(previous);
    return result;
}

int rxvml_set_native_payload(rxvml_value* v, const void* payload, size_t len,
                             const rxvm_native_payload_ops* ops, unsigned int flags) {
    rxvm_memory_worker *previous;
    int result;
    if (!v) return -1;
    previous = rxvm_memory_enter(rxvm_memory_owner(v));
    result = set_native_payload((value*)v, payload, len, ops, flags);
    rxvm_memory_leave(previous);
    return result;
}

void* rxvml_get_native_payload(rxvml_value* v, size_t* out_len,
                               const rxvm_native_payload_ops** out_ops,
                               unsigned int* out_flags) {
    return get_native_payload((value*)v, out_len, out_ops, out_flags);
}

rxvml_value* rxvml_object_new(rxvml_context* ctx, size_t num_attrs) {
    rxvm_memory_worker *previous =
            rxvm_memory_enter(ctx ? ctx->vm.worker.memory_worker : 0);
    value* v = value_f();
    set_num_attributes(v, num_attrs);
    rxvm_memory_leave(previous);
    return (rxvml_value*)v;
}

int rxvml_set_attribute(rxvml_context* ctx, rxvml_value* obj, size_t index1, rxvml_value* val) {
    value* v_obj = (value*)obj;
    value* v_val = (value*)val;
    rxvm_memory_worker *previous;
    if (index1 == 0 || index1 > v_obj->num_attributes) return -1;
    previous = rxvm_memory_enter(ctx ? ctx->vm.worker.memory_worker :
                                 rxvm_memory_owner(obj));
    copy_value(v_obj->attributes[index1 - 1], v_val);
    rxvm_memory_leave(previous);
    return 0;
}

rxvml_value* rxvml_get_attribute(rxvml_context* ctx, rxvml_value* obj, size_t index1) {
    value* v_obj = (value*)obj;
    rxvm_memory_worker *previous;
    value* v_ret;
    if (index1 == 0 || index1 > v_obj->num_attributes) return NULL;
    previous = rxvm_memory_enter(ctx ? ctx->vm.worker.memory_worker :
                                 rxvm_memory_owner(obj));
    v_ret = value_f();
    copy_value(v_ret, v_obj->attributes[index1 - 1]);
    rxvm_memory_leave(previous);
    return (rxvml_value*)v_ret;
}

rxvml_value* rxvml_array_new(rxvml_context* ctx, size_t length) {
    return rxvml_object_new(ctx, length);
}

int rxvml_array_set(rxvml_context* ctx, rxvml_value* arr, size_t index1, rxvml_value* elem) {
    value* v_arr = (value*)arr;
    value* v_elem = (value*)elem;
    rxvm_memory_worker *previous;
    if (index1 == 0 || index1 > v_arr->num_attributes) return -1;
    /* In cREXX, attributes are 0-indexed in C, 1-indexed in Rexx */
    /* link_attribute might be better, but for now we just copy the value pointer or copy the value */
    /* Actually, attributes[i] is a pointer to a value */
    /* Copy into the pre-allocated attribute slot to avoid pointer aliasing */
    previous = rxvm_memory_enter(ctx ? ctx->vm.worker.memory_worker :
                                 rxvm_memory_owner(arr));
    copy_value(v_arr->attributes[index1 - 1], v_elem);
    rxvm_memory_leave(previous);
    return 0;
}

void rxvml_value_free(rxvml_value* v) {
    if (v) {
        rxvm_memory_worker *previous =
                rxvm_memory_enter(rxvm_memory_owner(v));
        value_free((value*)v);
        rxvm_memory_leave(previous);
    }
}


int rxvml_reg_alloc(rxvml_context* ctx, rxvml_value* v, const char* class_name) {
    size_t i;
    if (!v) return -1;
    for (i = 0; i < ctx->registry_size; i++) {
        if (ctx->registry[i].obj == NULL) {
            ctx->registry[i].obj = (value*)v;
            if (class_name) strncpy(ctx->registry[i].class_name, class_name, 255);
            else ctx->registry[i].class_name[0] = 0;
            ctx->registry[i].class_name[255] = 0;
            return (int)i;
        }
    }
    {
        size_t new_size = ctx->registry_size == 0 ? 8 : ctx->registry_size * 2;
        int idx;
        rxvml_registry_entry* new_registry = rxvml_memory_resize(
            ctx,
            ctx->registry,
            sizeof(rxvml_registry_entry) * ctx->registry_size,
            sizeof(rxvml_registry_entry) * new_size);
        if (!new_registry) return -1;
        ctx->registry = new_registry;
        for (i = ctx->registry_size; i < new_size; i++) {
            ctx->registry[i].obj = NULL;
            ctx->registry[i].class_name[0] = 0;
        }
        idx = (int)ctx->registry_size;
        ctx->registry[idx].obj = (value*)v;
        if (class_name) strncpy(ctx->registry[idx].class_name, class_name, 255);
        else ctx->registry[idx].class_name[0] = 0;
        ctx->registry[idx].class_name[255] = 0;
        ctx->registry_size = new_size;
        return idx;
    }
}

void rxvml_reg_free(rxvml_context* ctx, int reg_idx) {
    if (reg_idx >= 0 && reg_idx < (int)ctx->registry_size) {
        if (ctx->registry[reg_idx].obj) {
            rxvml_value_free((rxvml_value *)ctx->registry[reg_idx].obj);
            ctx->registry[reg_idx].obj = NULL;
            ctx->registry[reg_idx].class_name[0] = 0;
        }
    }
}

rxvml_value* rxvml_reg_get(rxvml_context* ctx, int reg_idx, char* out_class_name) {
    if (reg_idx >= 0 && reg_idx < (int)ctx->registry_size) {
        if (out_class_name) strcpy(out_class_name, ctx->registry[reg_idx].class_name);
        return (rxvml_value*)ctx->registry[reg_idx].obj;
    }
    return NULL;
}

int rxvml_discover_classes(rxvml_context* ctx, const char* ns, rxvml_class_info** out_classes, size_t* out_count) {
    size_t count = 0;
    size_t capacity = 8;
    rxvml_class_info* classes = malloc(sizeof(rxvml_class_info) * capacity);
    size_t ns_len = strlen(ns);
    size_t m;

    for (m = 0; m < ctx->vm.num_modules; m++) {
        module* mod = ctx->vm.modules[m];
        if (mod->meta_head == -1) continue;

        {
            int meta_off = mod->meta_head;
            while (meta_off != -1) {
                chameleon_constant* c = (chameleon_constant*)(mod->segment.const_pool + meta_off);
                if (c->type == META_CLASS) {
                    meta_class_constant* mc = (meta_class_constant*)c;
                    string_constant* sc = (string_constant*)(mod->segment.const_pool + mc->symbol);
                    
                    if (strncmp(sc->string, ns, ns_len) == 0 && sc->string[ns_len] == '.') {
                        if (count >= capacity) {
                            capacity *= 2;
                            classes = realloc(classes, sizeof(rxvml_class_info) * capacity);
                        }
                        strncpy(classes[count].class_name, sc->string, 255);
                        classes[count].class_name[255] = 0;
                        
                        /* Factory name pattern: namespace.classname.§factory */
                        snprintf(classes[count].factory_proc, 511, "%s." RXVML_SECTION_MARK "factory", sc->string);
                        classes[count].factory_proc[511] = 0;
                        
                        count++;
                    }
                }
                meta_off = ((meta_entry*)c)->next;
            }
        }
    }

    *out_classes = classes;
    *out_count = count;
    return 0;
}

int rxvml_call_procedure_descriptor(
    rxvml_context* ctx,
    const char* proc_descriptor,
    size_t argc,
    rxvml_value** args,
    rxvml_value** response_out) {
    rx_callable_signature expected;
    proc_runtime* p;
    int rc;

    if (!ctx || !proc_descriptor) {
        if (ctx) ctx->last_error = "Invalid rxvml procedure call arguments";
        return -1;
    }

    if (ctx->vm.num_modules > 0) {
        rxvm_link(&ctx->vm);
    }

    p = rxvml_resolve_descriptor_proc(ctx, proc_descriptor, &expected);
    if (!p) {
        rx_sig_free(&expected);
        return -1;
    }

    /* expected owns its external name until after the synchronous invocation. */
    rc = rxvml_invoke_external_proc(ctx, p, expected.name, argc, args, "rxc_bridge_proc", response_out, NULL);
    rx_sig_free(&expected);
    return rc;
}

static proc_runtime* rxvml_find_last_module_procedure(rxvm_context* vm, const char* name) {
    size_t mod_index;
    proc_runtime *fallback = NULL;

    if (!vm || !name) return NULL;
    for (mod_index = vm->num_modules; mod_index > 0; mod_index--) {
        module* mod = vm->modules[mod_index - 1];
        int i = mod ? mod->proc_head : -1;
        while (i != -1) {
            proc_constant* definition = (proc_constant*)(mod->segment.const_pool + i);
            if (definition->base.type == PROC_CONST && strcmp(definition->name, name) == 0) {
                proc_runtime *candidate = rxvm_get_module_runtime_procedure(
                        mod, (size_t)i);
                if (candidate && candidate->entry_state_kind ==
                                 RXBIN_ENTRY_PROGRAM_DEFAULT) return candidate;
                if (!fallback) fallback = candidate;
                break;
            }
            i = definition->next;
        }
    }
    return fallback;
}

static int rxvml_run_internal(
    rxvml_context* ctx,
    int argc,
    const char** argv,
    const size_t* argv_lengths,
    int* program_rc) {

    proc_runtime* main_proc;
    rxvml_value* arg_array = NULL;
    rxvml_value* arg_values[1];
    rxvml_value* result = NULL;
    rxinteger int_result = 0;
    int i;
    int rc = -1;
    int run_status = 0;
    unsigned char saved_entry_pending;
    size_t saved_entry_depth;

    if (program_rc) *program_rc = 0;
    if (!ctx || argc < 0) return -1;
    if (argc > 0 && !argv) {
        ctx->last_error = "Missing rxvml run argument vector";
        return -1;
    }
    if (ctx->vm.worker.execution_depth != 0u) {
        ctx->last_error = "Reentrant program entry requires an isolated entry API";
        return -1;
    }
    if (ctx->vm.num_modules > 0 && rxvm_link(&ctx->vm) != 0) {
        ctx->last_error = "Cannot link program entry";
        return -1;
    }
    main_proc = rxvml_find_last_module_procedure(&ctx->vm, "main");
    if (!main_proc) {
        ctx->last_error = "Program main procedure not found";
        return -1;
    }

    arg_array = rxvml_array_new(ctx, (size_t)argc);
    if (!arg_array) {
        ctx->last_error = "Failed to allocate rxvml run argument array";
        goto cleanup;
    }
    for (i = 0; i < argc; i++) {
        const char* arg_data = argv[i];
        size_t arg_length = argv_lengths ? argv_lengths[i] : strlen(arg_data ? arg_data : "");
        rxvml_value* arg_value;
        if (!arg_data && arg_length != 0) {
            ctx->last_error = "Missing rxvml run argument data";
            goto cleanup;
        }
        arg_value = rxvml_value_new(ctx);
        if (!arg_value) {
            ctx->last_error = "Failed to allocate rxvml run argument";
            goto cleanup;
        }
        if (rxvml_set_str(arg_value, arg_data ? arg_data : "", arg_length) != 0) {
            rxvml_value_free(arg_value);
            ctx->last_error = "Invalid UTF-8 in rxvml run argument";
            goto cleanup;
        }
        if (rxvml_array_set(ctx, arg_array, (size_t)i + 1, arg_value) != 0) {
            rxvml_value_free(arg_value);
            ctx->last_error = "Failed to set rxvml run argument";
            goto cleanup;
        }
        rxvml_value_free(arg_value);
    }

    arg_values[0] = arg_array;
    saved_entry_pending = ctx->vm.program_entry_pending;
    saved_entry_depth = ctx->vm.program_entry_depth;
    ctx->vm.program_entry_pending = 1;
    ctx->vm.program_entry_depth = ctx->vm.worker.execution_depth + 1u;
    rc = rxvml_invoke_external_proc(ctx, main_proc, NULL, 1, arg_values,
                                   "rxvml_run", &result, &run_status);
    ctx->vm.program_entry_pending = saved_entry_pending;
    ctx->vm.program_entry_depth = saved_entry_depth;
    if (rc != 0) {
        goto cleanup;
    }

    if (program_rc) {
        if (run_status != 0) {
            *program_rc = run_status;
        } else if (result && rxvml_to_int(ctx, result, &int_result) == 0) {
            *program_rc = (int)int_result;
        }
    }
    rc = 0;

cleanup:
    if (result) rxvml_value_free(result);
    if (arg_array) rxvml_value_free(arg_array);
    return rc;
}

int rxvml_run(
    rxvml_context* ctx,
    int argc,
    const char** argv,
    int* program_rc) {
    return rxvml_run_internal(ctx, argc, argv, NULL, program_rc);
}

int rxvml_run_with_lengths(
    rxvml_context* ctx,
    int argc,
    const char** argv,
    const size_t* argv_lengths,
    int* program_rc) {
    if (argc > 0 && !argv_lengths) {
        if (ctx) ctx->last_error = "Missing rxvml run argument lengths";
        if (program_rc) *program_rc = 0;
        return -1;
    }
    return rxvml_run_internal(ctx, argc, argv, argv_lengths, program_rc);
}

int rxvml_call_method_descriptor(
    rxvml_context* ctx,
    rxvml_value* obj,
    const char* class_name,
    const char* method_descriptor,
    size_t argc,
    rxvml_value** args,
    rxvml_value** response_out) {

    rx_callable_signature expected;
    proc_runtime* p;
    int rc;

    rx_sig_init_empty(&expected);
    if (!ctx || !obj || !class_name || !method_descriptor) {
        if (ctx) ctx->last_error = "Invalid rxvml method call arguments";
        return -1;
    }
    if (ctx->vm.num_modules > 0) {
        rxvm_link(&ctx->vm);
    }
    if (!rx_sig_parse_descriptor(method_descriptor, &expected)) {
        ctx->last_error = "Invalid method descriptor";
        return -1;
    }

    p = rxvml_find_member_procedure(ctx, class_name, expected.name);
    if (!p) {
        ctx->last_error = "Method not found";
        rx_sig_free(&expected);
        return -1;
    }

    if (!rxvml_proc_matches_signature(ctx, p, &expected)) {
        ctx->last_error = "Method signature mismatch";
        rx_sig_free(&expected);
        return -1;
    }
    if (p->entry_state_kind == RXBIN_ENTRY_PROGRAM_DEFAULT) {
        ctx->last_error = "Marked main requires checked program entry";
        rx_sig_free(&expected);
        return -1;
    }

    {
        rxvml_value** method_args = rxvml_memory_alloc(
            ctx, sizeof(rxvml_value*) * (argc + 1u));
        size_t i;

        if (!method_args) {
            ctx->last_error = "Failed to allocate rxvml method arguments";
            rx_sig_free(&expected);
            return -1;
        }

        method_args[0] = obj;
        for (i = 0; i < argc; i++) method_args[i + 1] = args[i];

        rc = rxvml_invoke_external_proc(
            ctx,
            p,
            expected.name,
            argc + 1,
            method_args,
            "rxc_plugin_method",
            response_out,
            NULL);

        rxvml_memory_free(ctx, method_args);
        rx_sig_free(&expected);
        return rc;
    }
}

int rxvml_call_factory_descriptor(
    rxvml_context* ctx,
    const char* class_name,
    const char* factory_descriptor,
    size_t argc,
    rxvml_value** args,
    rxvml_value** response_out) {

    rx_callable_signature expected;
    proc_runtime* p;
    int rc;

    rx_sig_init_empty(&expected);
    if (!ctx || !class_name || !factory_descriptor) {
        if (ctx) ctx->last_error = "Invalid rxvml factory call arguments";
        return -1;
    }
    if (ctx->vm.num_modules > 0) {
        rxvm_link(&ctx->vm);
    }
    if (!rx_sig_parse_descriptor(factory_descriptor, &expected)) {
        ctx->last_error = "Invalid factory descriptor";
        return -1;
    }

    p = rxvml_find_member_procedure(ctx, class_name, expected.name);
    if (!p) {
        ctx->last_error = "Factory not found";
        rx_sig_free(&expected);
        return -1;
    }

    if (!rxvml_proc_matches_signature(ctx, p, &expected)) {
        ctx->last_error = "Factory signature mismatch";
        rx_sig_free(&expected);
        return -1;
    }

    rc = rxvml_invoke_external_proc(ctx, p, expected.name, argc, args, "rxc_bridge_factory", response_out, NULL);
    rx_sig_free(&expected);
    return rc;
}

static int rxvml_call_int_procedure_descriptor(
    rxvml_context* ctx,
    const char* proc_descriptor,
    size_t argc,
    rxvml_value** args,
    int* out_rc) {

    rxvml_value* response = NULL;
    rxinteger rc_value = 0;

    if (!ctx || !proc_descriptor) return -1;

    if (rxvml_call_procedure_descriptor(ctx, proc_descriptor, argc, args, &response) != 0) {
        return -1;
    }

    if (!response) {
        ctx->last_error = "Procedure returned NULL";
        return -1;
    }

    if (rxvml_to_int(ctx, response, &rc_value) != 0) {
        ctx->last_error = "Procedure did not return an integer";
        rxvml_value_free(response);
        return -1;
    }

    if (out_rc) *out_rc = (int)rc_value;
    rxvml_value_free(response);
    return 0;
}

int rxvml_address_register_environment(
    rxvml_context* ctx,
    const char* env_name,
    rxvml_value* env_obj) {

    rxvml_value* name_arg;
    rxvml_value* args[2];
    int rc_value = 0;

    if (!ctx || !env_name || !env_obj) {
        if (ctx) ctx->last_error = "Invalid address registration arguments";
        return -1;
    }

    name_arg = rxvml_value_new(ctx);
    if (!name_arg) {
        ctx->last_error = "Failed to allocate address registration argument";
        return -1;
    }

    if (rxvml_set_str(name_arg, env_name, strlen(env_name)) != 0) {
        rxvml_value_free(name_arg);
        ctx->last_error = "Invalid UTF-8 in address environment name";
        return -1;
    }
    args[0] = name_arg;
    args[1] = env_obj;

    if (rxvml_call_int_procedure_descriptor(
            ctx,
            "rxsig1|_rxsysb._register_address_environment|.int|env_name=.string,env_obj=.addressenvironment",
            2,
            args,
            &rc_value) != 0) {
        rxvml_value_free(name_arg);
        return -1;
    }

    rxvml_value_free(name_arg);
    return rc_value;
}

static int rxvml_address_register_callbacks(
    rxvml_context* ctx,
    const char* env_name,
    const char* instance_id,
    rxvml_address_callback callback,
    rxvml_address_function_callback function_callback,
    rxvml_address_callback_spans callback_spans,
    rxvml_address_function_callback_spans function_callback_spans,
    void* userdata) {

    rxvml_value* env_obj = NULL;
    int handle;
    int enable_rc = 0;
    int register_rc;

    if (!ctx || !env_name || (!callback && !function_callback && !callback_spans && !function_callback_spans)) {
        if (ctx) ctx->last_error = "Invalid native address callback registration arguments";
        return -1;
    }

    handle = rxvml_alloc_address_callback_handle(
        ctx, env_name, instance_id, callback, function_callback,
        callback_spans, function_callback_spans, userdata);
    if (handle == 0) {
        ctx->last_error = "Failed to allocate native address callback handle";
        return -1;
    }

    if (rxvml_call_int_procedure_descriptor(
            ctx,
            "rxsig1|_rxsysb._enable_native_address_environment|.int|",
            0,
            NULL,
            &enable_rc) != 0 ||
        enable_rc != 0) {
        rxvml_free_address_callback_handle(ctx, handle);
        if (!ctx->last_error) ctx->last_error = "Failed to enable native address environment provider";
        return -1;
    }

    if (rxvml_address_create_environment(ctx, env_name, &env_obj) != 0 || !env_obj) {
        rxvml_free_address_callback_handle(ctx, handle);
        if (!ctx->last_error) ctx->last_error = "Failed to materialize native address environment provider";
        return -1;
    }

    register_rc = rxvml_address_register_environment(ctx, env_name, env_obj);
    rxvml_value_free(env_obj);

    if (register_rc != 0) {
        rxvml_free_address_callback_handle(ctx, handle);
    }

    return register_rc;
}

int rxvml_address_register_callback_environment(
    rxvml_context *ctx, const char *env_name, const char *instance_id,
    rxvml_address_callback callback, rxvml_address_function_callback function_callback,
    void *userdata) {
    return rxvml_address_register_callbacks(ctx, env_name, instance_id,
            callback, function_callback, NULL, NULL, userdata);
}

int rxvml_address_register_callback_environment_spans(
    rxvml_context *ctx, const char *env_name, const char *instance_id,
    rxvml_address_callback_spans callback,
    rxvml_address_function_callback_spans function_callback, void *userdata) {
    return rxvml_address_register_callbacks(ctx, env_name, instance_id,
            NULL, NULL, callback, function_callback, userdata);
}

int rxvml_request_interrupt(rxvml_context *ctx) {
    /* The TLS active owner check precedes any context-state dereference. In an
     * owner-thread OS callback the direct pending word is signal-safe storage. */
    if (!ctx || rxvml_current_context() != ctx || !ctx->vm.active.pending_interrupts) return -1;
    rxvm_signal_pending_or(ctx->vm.active.pending_interrupts, rxsignal_mask(RXSIGNAL_POSIX_INT));
    return 0;
}

int rxvml_address_create_environment(
    rxvml_context* ctx,
    const char* env_name,
    rxvml_value** env_obj_out) {

    rxvml_value* name_arg;
    rxvml_value* args[1];

    if (env_obj_out) *env_obj_out = NULL;

    if (!ctx || !env_name || !env_obj_out) {
        if (ctx) ctx->last_error = "Invalid address environment factory arguments";
        return -1;
    }

    name_arg = rxvml_value_new(ctx);
    if (!name_arg) {
        ctx->last_error = "Failed to allocate address environment factory argument";
        return -1;
    }

    if (rxvml_set_str(name_arg, env_name, strlen(env_name)) != 0) {
        rxvml_value_free(name_arg);
        ctx->last_error = "Invalid UTF-8 in address environment name";
        return -1;
    }
    args[0] = name_arg;

    if (rxvml_call_procedure_descriptor(
            ctx,
            "rxsig1|_rxsysb._new_address_environment|._rxsysb..addressenvironment|env_name=.string",
            1,
            args,
            env_obj_out) != 0 || !*env_obj_out) {
        rxvml_value_free(name_arg);
        if (!ctx->last_error) ctx->last_error = "Failed to create address environment via interface factory";
        return -1;
    }

    rxvml_value_free(name_arg);
    return 0;
}

int rxvml_address_set_environment(
    rxvml_context* ctx,
    const char* env_name) {

    rxvml_value* name_arg;
    rxvml_value* args[1];
    int rc_value = 0;

    if (!ctx || !env_name) {
        if (ctx) ctx->last_error = "Invalid address environment name";
        return -1;
    }

    name_arg = rxvml_value_new(ctx);
    if (!name_arg) {
        ctx->last_error = "Failed to allocate address environment argument";
        return -1;
    }

    if (rxvml_set_str(name_arg, env_name, strlen(env_name)) != 0) {
        rxvml_value_free(name_arg);
        ctx->last_error = "Invalid UTF-8 in address environment name";
        return -1;
    }
    args[0] = name_arg;

    if (rxvml_call_int_procedure_descriptor(
            ctx,
            "rxsig1|_rxsysb._set_address_environment|.int|env_name=.string",
            1,
            args,
            &rc_value) != 0) {
        rxvml_value_free(name_arg);
        return -1;
    }

    rxvml_value_free(name_arg);
    return rc_value;
}


int rxvml_to_int(rxvml_context* ctx, const rxvml_value* v, rxinteger* out_v) {
    value* val = (value*)v;
    if (val) {
        if (out_v) *out_v = val->int_value;
        return 0;
    }
    return -1;
}

int rxvml_to_str(rxvml_context* ctx, const rxvml_value* v, const char** out_s, size_t* out_len) {
    value* val = (value*)v;
    if (val && val->string_value) {
        null_terminate_string_buffer(val);
        if (out_s) *out_s = val->string_value;
        if (out_len) *out_len = val->string_length;
        return 0;
    }
    return -1;
}

size_t rxvml_num_attributes(const rxvml_value* v) {
    const value* val = (const value*)v;
    if (!val) return 0;
    return val->num_attributes;
}

int rxvml_last_error(rxvml_context* ctx, const char** out_msg) {
    if (out_msg) *out_msg = ctx->last_error;
    return ctx->last_error ? -1 : 0;
}

unsigned int rxvml_get_debug_mode(rxvml_context* ctx) {
    if (!ctx) return 0;
    return ctx->vm.debug_mode;
}

void rxvml_set_say_exit_bytes(rxvml_say_exit_bytes_func say_exit) {
    rxvm_setsayexit_bytes((say_exit_bytes_func)say_exit);
}

void rxvml_set_context_say_exit_bytes(rxvml_context* ctx,
                                      rxvml_say_exit_bytes_func say_exit) {
    if (ctx) {
        ctx->vm.active.say_exit_bytes = say_exit;
    }
}

int rxvml_set_context_output_writer(rxvml_context* ctx,
                                    rxvml_output_writer writer,
                                    void* userdata) {
    if (!ctx) return -1;
    ctx->vm.active.output_writer = writer;
    ctx->vm.active.output_userdata = writer ? userdata : NULL;
    return 0;
}
