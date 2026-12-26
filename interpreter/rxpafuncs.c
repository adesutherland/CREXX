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

//
// RXPA (CREXX Plugin Architecture) support functions
//
#include <stdlib.h>
#include <string.h>
#if defined(__APPLE__) && !defined(CREXX_VM_SINGLE_THREADED)
#include <pthread.h>
#elif defined(__linux__) && !defined(CREXX_VM_SINGLE_THREADED)
#include <unistd.h>
#include <sys/syscall.h>
#endif

#include "crexxpa.h"
#include "rxpacompat.h"
#include "rxvmintp.h"
#include "rxvmvars.h"

/* Transient memory pool for RXPA Copy-Out */
typedef struct rxpa_pool_node {
    void* ptr;
    struct rxpa_pool_node* next;
} rxpa_pool_node;

#if defined(CREXX_VM_SINGLE_THREADED)
#define RXPA_THREAD_LOCAL
#elif defined(_MSC_VER)
#define RXPA_THREAD_LOCAL __declspec(thread)
#else
#define RXPA_THREAD_LOCAL __thread
#endif

/* Context-free test shims locate the current call's stack-owned pool slot. */
static RXPA_THREAD_LOCAL rxpa_pool_node **rxpa_compat_pool_slot;

static rxpa_pool_node **rxpa_current_pool_slot(void) {
    rxvm_context *context = rxvm_active_context_current();
    if (context) return (rxpa_pool_node **)&context->active.rxpa_pool_head;
    return rxpa_compat_pool_slot;
}

typedef struct rxpa_value_visit_set {
    value** items;
    size_t count;
    size_t capacity;
} rxpa_value_visit_set;

typedef enum rxpa_utf8_validation_result {
    RXPA_UTF8_OK = 0,
    RXPA_UTF8_INVALID = 1,
    RXPA_UTF8_NO_MEMORY = 2
} rxpa_utf8_validation_result;

static int rxpa_utf8_checks_disabled(void) {
    const char* env = getenv("CREXX_RXPA_DISABLE_UTF8_CHECKS");
    if (!env || !*env) return 0;
    if (strcmp(env, "0") == 0 ||
        strcmp(env, "false") == 0 ||
        strcmp(env, "FALSE") == 0 ||
        strcmp(env, "off") == 0 ||
        strcmp(env, "OFF") == 0 ||
        strcmp(env, "no") == 0 ||
        strcmp(env, "NO") == 0) {
        return 0;
    }
    return 1;
}

static int rxpa_visit_value(rxpa_value_visit_set* visited, value* v) {
    value** items;
    size_t i;
    size_t new_capacity;

    if (!visited || !v) return 0;
    for (i = 0; i < visited->count; i++) {
        if (visited->items[i] == v) return 0;
    }

    if (visited->count == visited->capacity) {
        new_capacity = visited->capacity ? visited->capacity * 2 : 16;
        items = (value**)rxvm_memory_resize_bytes(
            rxvm_memory_current_worker(),
            visited->items,
            visited->count * sizeof(value*),
            new_capacity * sizeof(value*));
        if (!items) return -1;
        visited->items = items;
        visited->capacity = new_capacity;
    }

    visited->items[visited->count++] = v;
    return 1;
}

static rxpa_utf8_validation_result rxpa_validate_value_tree(
    value* v,
    rxpa_value_visit_set* visited) {

    int visit_rc;
    size_t i;

    if (!v) return RXPA_UTF8_OK;

    visit_rc = rxpa_visit_value(visited, v);
    if (visit_rc < 0) return RXPA_UTF8_NO_MEMORY;
    if (visit_rc == 0) return RXPA_UTF8_OK;

#ifndef NUTF8
    {
        size_t chars = 0;
        /* Native code may have written the payload directly without passing
         * through an RXVM string setter.  Validate the bytes, but never retain
         * a non-ASCII certificate supplied before that opaque mutation. */
        clear_string_normalization_certificates(v);
        if (validate_utf8_bytes(v->string_value, v->string_length, &chars) != 0) {
            return RXPA_UTF8_INVALID;
        }
        rxvm_value_set_string_chars_known(v, chars);
        string_cache_reset(v);
        /* This is validation, not a value write. The general string-writer
         * helpers also clear object initialization state; leave that state
         * (and any other unrelated VM flags) untouched at this boundary. */
        v->status.all_type_flags |= RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID;
        if (chars == v->string_length)
            mark_string_normalization_certificates(v, RXFLAG_LANG_NORMAL_FORM_MASK);
    }
#endif

    for (i = 0; i < v->num_attributes; i++) {
        rxpa_utf8_validation_result rc;
        rc = rxpa_validate_value_tree(v->attributes ? v->attributes[i] : NULL, visited);
        if (rc != RXPA_UTF8_OK) return rc;
    }

    return RXPA_UTF8_OK;
}

static void rxpa_set_signal(value* signal, rxsignal code, const char* message) {
    if (!signal) return;
    if (signal->num_attributes) set_num_attributes(signal, 0);
    set_int(signal, (rxinteger)code);
    set_null_string(signal, message ? message : "");
}

static void rxpa_validate_native_outputs(
    int args,
    value** argv,
    value* ret,
    value* signal) {

    rxpa_value_visit_set visited;
    rxpa_utf8_validation_result rc;
    int i;

    if (rxpa_utf8_checks_disabled()) return;

    visited.items = NULL;
    visited.count = 0;
    visited.capacity = 0;

    rc = rxpa_validate_value_tree(ret, &visited);
    if (rc == RXPA_UTF8_OK && args > 0 && argv) {
        for (i = 0; i < args; i++) {
            rc = rxpa_validate_value_tree(argv[i], &visited);
            if (rc != RXPA_UTF8_OK) break;
        }
    }
    if (rc == RXPA_UTF8_OK) {
        rc = rxpa_validate_value_tree(signal, &visited);
    }

    (void)rxvm_memory_release(visited.items);

    if (rc == RXPA_UTF8_INVALID) {
        rxpa_set_signal(signal, SIGNAL_UNICODE_ERROR, "Invalid UTF-8 returned by native RXPA function");
    } else if (rc == RXPA_UTF8_NO_MEMORY) {
        rxpa_set_signal(signal, SIGNAL_FAILURE, "Unable to validate native RXPA UTF-8 output");
    }
}

void rxvm_callfunc_direct(void* function, int args, value** argv,
                          value* ret, value* signal) {
    rxpa_libfunc native_function = (rxpa_libfunc)function;
    rxpa_attribute_value* arg_values = (rxpa_attribute_value*)argv;
    rxpa_attribute_value return_value = (rxpa_attribute_value)ret;
    rxpa_attribute_value signal_value = (rxpa_attribute_value)signal;

    rxpa_pool_node **pool_slot = rxpa_current_pool_slot();
    rxpa_pool_node **saved_compat_slot = rxpa_compat_pool_slot;
    rxpa_pool_node *local_head = NULL;
    rxpa_pool_node *saved_head = pool_slot ? *pool_slot : NULL;

    if (!pool_slot) {
        pool_slot = &local_head;
        rxpa_compat_pool_slot = pool_slot;
    }
    *pool_slot = NULL;

    /* Call */
    native_function(args, arg_values, return_value, signal_value);

    rxpa_validate_native_outputs(args, argv, ret, signal);

    /* Cleanup */
    while (*pool_slot) {
        rxpa_pool_node* next = (*pool_slot)->next;
        (void)rxvm_memory_release((*pool_slot)->ptr);
        (void)rxvm_memory_release(*pool_slot);
        *pool_slot = next;
    }

    *pool_slot = saved_head;
    rxpa_compat_pool_slot = saved_compat_slot;
}

static int rxpa_context_is_off_main_thread(const rxvm_context *context) {
    if (context && context->is_worker_context != 0u) return 1;
#if defined(__APPLE__) && !defined(CREXX_VM_SINGLE_THREADED)
    if (pthread_main_np() == 0) return 1;
#elif defined(__linux__) && !defined(CREXX_VM_SINGLE_THREADED) && defined(SYS_gettid)
    if ((pid_t)syscall(SYS_gettid) != getpid()) return 1;
#endif
    return 0;
}

typedef struct rxpa_main_thread_call_task {
    rxvm_context *context;
    rxvm_native_invoker inner_invoker;
    void *target;
    int args;
    value **argv;
    value *ret;
    value *signal;
} rxpa_main_thread_call_task;

static void rxpa_main_thread_call_work(void *opaque) {
    rxpa_main_thread_call_task *task = (rxpa_main_thread_call_task *)opaque;
    rxvm_memory_worker *prev_mem = NULL;
    rxvm_context *prev_ctx = NULL;
    if (!task || !task->inner_invoker) return;
    if (task->context) {
        prev_mem = rxvm_memory_enter(task->context->worker.memory_worker);
        prev_ctx = rxvm_active_context_enter(task->context);
    }
    task->inner_invoker(task->target, task->args, task->argv, task->ret, task->signal);
    if (task->context) {
        rxvm_active_context_leave(prev_ctx);
        rxvm_memory_leave(prev_mem);
    }
}

static void rxpa_invoke_on_main_thread(rxvm_native_invoker inner_invoker,
                                       void *target, int args, value **argv,
                                       value *ret, value *signal) {
    rxvm_context *context = rxvm_active_context_current();
    if (!rxpa_context_is_off_main_thread(context)) {
        inner_invoker(target, args, argv, ret, signal);
        return;
    }
    if (!context || !context->main_thread_executor) {
        rxpa_set_signal(signal, SIGNAL_FAILURE,
                        "RXPA procedure requires the main thread");
        return;
    }
    {
        rxpa_main_thread_call_task task;
        task.context = context;
        task.inner_invoker = inner_invoker;
        task.target = target;
        task.args = args;
        task.argv = argv;
        task.ret = ret;
        task.signal = signal;
        if (context->main_thread_executor(rxpa_main_thread_call_work,
                                          &task,
                                          context->main_thread_userdata) != 0) {
            rxpa_set_signal(signal, SIGNAL_FAILURE,
                            "RXPA main-thread dispatch rejected");
        }
    }
}

void rxvm_callfunc_direct_main_thread(void* function, int args, value** argv,
                                      value* ret, value* signal) {
    rxpa_invoke_on_main_thread(rxvm_callfunc_direct, function,
                               args, argv, ret, signal);
}

void rxvm_callfunc_legacy_direct(void* function, int args, value** argv,
                                 value* ret, value* signal) {
    rxpa_compatibility_callback_enter();
    rxvm_callfunc_direct(function, args, argv, ret, signal);
    rxpa_compatibility_callback_leave();
}

void rxvm_callfunc_legacy_direct_main_thread(void* function, int args, value** argv,
                                             value* ret, value* signal) {
    rxpa_invoke_on_main_thread(rxvm_callfunc_legacy_direct, function,
                               args, argv, ret, signal);
}

void rxvm_callfunc(void* function, int args, value** argv, value* ret,
                   value* signal) {
    rxpa_compatibility_enter();
    rxvm_callfunc_direct(function, args, argv, ret, signal);
    rxpa_compatibility_leave();
}

void rxvm_callfunc_main_thread(void* function, int args, value** argv,
                               value* ret, value* signal) {
    rxpa_invoke_on_main_thread(rxvm_callfunc, function,
                               args, argv, ret, signal);
}

static void rxvm_callfunc_session_body(void* opaque_binding, int args, value** argv,
                                       value* ret, value* signal) {
    rxpa_session_call_binding *binding =
            (rxpa_session_call_binding *)opaque_binding;
    void *previous = NULL;
    int enter_rc;

    enter_rc = binding->instance->enter(
            binding->instance->session,
            binding->procedure_capabilities, &previous);
    if (enter_rc != 0) {
        rxpa_set_signal(signal, SIGNAL_FAILURE,
                        "RXPA plugin session entry failed");
        return;
    }
    rxvm_callfunc_direct(binding->function,
                         args, argv, ret, signal);
    binding->instance->leave(previous);
}

void rxvm_callfunc_session(void* opaque_binding, int args, value** argv,
                           value* ret, value* signal) {
    rxpa_session_call_binding *binding =
            (rxpa_session_call_binding *)opaque_binding;

    if (!binding || !binding->function || !binding->instance ||
        !binding->instance->enter || !binding->instance->leave) {
        rxpa_set_signal(signal, SIGNAL_FAILURE,
                        "Invalid RXPA session call binding");
        return;
    }
    if ((binding->procedure_capabilities &
         RXPA_PROCEDURE_CAP_MAIN_THREAD) != 0u) {
        rxpa_invoke_on_main_thread(rxvm_callfunc_session_body,
                                   opaque_binding, args, argv, ret, signal);
        return;
    }
    rxvm_callfunc_session_body(opaque_binding, args, argv, ret, signal);
}

/* Direct capability entry retained for focused policy tests. Ordinary VM
 * handlers use the invoker selected when the native procedure is loaded. */
void rxvm_callfunc_capabilities(void* function, uint32_t capabilities,
                                int args, value** argv, value* ret,
                                value* signal) {
    if ((capabilities & RXPA_PROCEDURE_CAP_MAIN_THREAD) != 0u) {
        rxpa_invoke_on_main_thread(
                (capabilities & RXPA_PLUGIN_CAP_PROCESS_REENTRANT) != 0u
                        ? rxvm_callfunc_direct : rxvm_callfunc,
                function, args, argv, ret, signal);
    } else if ((capabilities & RXPA_PLUGIN_CAP_PROCESS_REENTRANT) != 0u) {
        rxvm_callfunc_direct(function, args, argv, ret, signal);
    } else {
        rxvm_callfunc(function, args, argv, ret, signal);
    }
}


/* Function to get signal text from a signal code  */
char* rxvm_getsignaltext(rxsignal signal) {
     switch (signal) {
         case SIGNAL_NONE:
             return "OK";
         case SIGNAL_ERROR:
             return "ERROR";
         case SIGNAL_OVERFLOW_UNDERFLOW:
             return "OVERFLOW_UNDERFLOW";
         case SIGNAL_CONVERSION_ERROR:
             return "CONVERSION_ERROR";
         case SIGNAL_UNKNOWN_INSTRUCTION:
             return "UNKNOWN_INSTRUCTION";
         case SIGNAL_FUNCTION_NOT_FOUND:
             return "FUNCTION_NOT_FOUND";
         case SIGNAL_OUT_OF_RANGE:
             return "OUT_OF_RANGE";
         case SIGNAL_REFERENCE_INVALID:
             return "REFERENCE_INVALID";
         case SIGNAL_OBJECT_NOT_INITIALIZED:
             return "OBJECT_NOT_INITIALIZED";
         case SIGNAL_RXBIN_CORRUPTION:
             return "RXBIN_CORRUPTION";
         case SIGNAL_FAILURE:
             return "FAILURE";
         case SIGNAL_HALT:
             return "HALT";
         case SIGNAL_NOTREADY:
             return "NOTREADY";
         case SIGNAL_INVALID_ARGUMENTS:
             return "INVALID_ARGUMENTS";
         case SIGNAL_CLASSIC_SYNTAX:
             return "CLASSIC_SYNTAX";
         case SIGNAL_CLASSIC_CONDITION:
             return "CLASSIC_CONDITION";
         case SIGNAL_OTHER:
             return "OTHER";
         default:;
     }
     return "UNKNOWN";
 }

 /* Function to get a signal code from a signal text */
 rxsignal rxvm_getsignalcode(char* signalText) {
        if (strcmp(signalText, "OK") == 0) {
            return SIGNAL_NONE;
        } else if (strcmp(signalText, "ERROR") == 0) {
            return SIGNAL_ERROR;
        } else if (strcmp(signalText, "OVERFLOW_UNDERFLOW") == 0) {
            return SIGNAL_OVERFLOW_UNDERFLOW;
        } else if (strcmp(signalText, "CONVERSION_ERROR") == 0) {
            return SIGNAL_CONVERSION_ERROR;
        } else if (strcmp(signalText, "UNKNOWN_INSTRUCTION") == 0) {
            return SIGNAL_UNKNOWN_INSTRUCTION;
        } else if (strcmp(signalText, "FUNCTION_NOT_FOUND") == 0) {
            return SIGNAL_FUNCTION_NOT_FOUND;
        } else if (strcmp(signalText, "OUT_OF_RANGE") == 0) {
            return SIGNAL_OUT_OF_RANGE;
        } else if (strcmp(signalText, "REFERENCE_INVALID") == 0) {
            return SIGNAL_REFERENCE_INVALID;
        } else if (strcmp(signalText, "RXBIN_CORRUPTION") == 0) {
            return SIGNAL_RXBIN_CORRUPTION;
        } else if (strcmp(signalText, "FAILURE") == 0) {
            return SIGNAL_FAILURE;
        } else if (strcmp(signalText, "HALT") == 0) {
            return SIGNAL_HALT;
        } else if (strcmp(signalText, "NOTREADY") == 0) {
            return SIGNAL_NOTREADY;
        } else if (strcmp(signalText, "INVALID_ARGUMENTS") == 0) {
            return SIGNAL_INVALID_ARGUMENTS;
        } else if (strcmp(signalText, "CLASSIC_SYNTAX") == 0) {
            return SIGNAL_CLASSIC_SYNTAX;
        } else if (strcmp(signalText, "CLASSIC_CONDITION") == 0) {
            return SIGNAL_CLASSIC_CONDITION;
        } else if (strcmp(signalText, "OTHER") == 0) {
            return SIGNAL_OTHER;
        }
        return SIGNAL_OTHER;
 }

/* Borrow existing string storage without adding a terminator or a copy-out pool
 * allocation. The native signature/VM boundary owns type and UTF-8 validation. */
int rxvm_string_view(rxpa_attribute_value attribute, const char **data, size_t *length) {
    const value *val = (const value *)attribute;
    if (data) *data = NULL;
    if (length) *length = 0;
    if (!val || !data || !length) return -1;
    *data = val->string_value ? val->string_value : "";
    *length = val->string_length;
    return 0;
}

/* Counted UTF-8 publication. Preserve a borrowed destination view before the
 * existing setter releases/reuses storage. Ordinary external input needs no
 * intermediate copy; validation and codepoint accounting belong to the VM. */
int rxvm_string_set(rxpa_attribute_value destination, const char *data, size_t length) {
    value *val = (value *)destination;
    char *owned = NULL;
    int status;
    if (!val || (!data && length) || !rxvm_value_string_metric_fits(length)) return -1;
    if (length && val->string_value && (uintptr_t)data >= (uintptr_t)val->string_value &&
        (uintptr_t)data - (uintptr_t)val->string_value < RXVM_VALUE_STRING_CAPACITY(val)) {
        size_t offset = (uintptr_t)data - (uintptr_t)val->string_value;
        if (offset > val->string_length || length > val->string_length - offset) return -1;
        owned = rxvm_memory_alloc_bytes(rxvm_memory_current_worker(), length);
        if (!owned) return -1;
        memcpy(owned, data, length);
        data = owned;
    }
    status = set_string_validated(val, data, length);
    if (owned) (void)rxvm_memory_release(owned);
    return status;
}

/* Get a string from an attribute value */
char* rxvm_getstring(rxpa_attribute_value attributeValue) {
    value* val = (value*)attributeValue;
    if (val) {
        char* ret;
        rxpa_pool_node* node;
        null_terminate_string_buffer(val);
#if pluginDEBUG>0
        printf("Argument String '%s'\n",val->string_value);
#endif
        /* Copy-Out */
        ret = rxvm_memory_alloc_bytes(rxvm_memory_current_worker(),
                                      val->string_length + 1u);
        if (ret) {
            memcpy(ret, val->string_value, val->string_length);
            ret[val->string_length] = '\0';
            /* Track in pool */
            node = rxvm_memory_alloc_bytes(rxvm_memory_current_worker(),
                                           sizeof(rxpa_pool_node));
            if (node) {
                rxpa_pool_node **pool_slot = rxpa_current_pool_slot();
                node->ptr = ret;
                node->next = pool_slot ? *pool_slot : NULL;
                if (pool_slot) *pool_slot = node;
                else {
                    (void)rxvm_memory_release(node);
                    (void)rxvm_memory_release(ret);
                    ret = NULL;
                }
            } else {
                (void)rxvm_memory_release(ret);
                ret = NULL;
            }
        }
        return ret;
    }
#if pluginDEBUG>0
    printf("Argument String ''\n");
#endif
    return "";
}

/* Set a string in an attribute value */
void rxvm_setstring(rxpa_attribute_value attributeValue, const char* string){
    value* val = (value*)attributeValue;
    if (val) set_null_string(val, string);
}

/* Set an integer in an attribute value */
void rxvm_setint(rxpa_attribute_value attributeValue, rxinteger int_value) {
    value* val = (value*)attributeValue;
    if (val) set_int(val, int_value);
}

/* Get an integer from an attribute value */
rxinteger rxvm_getint(rxpa_attribute_value attributeValue) {
    value* val = (value*)attributeValue;
#if pluginDEBUG>0
    printf("Argument INT '%d'\n",val->int_value);
#endif
    if (val) return val->int_value;
    else return 0;
}

/* Set a float in an attribute value */
void rxvm_setfloat(rxpa_attribute_value attributeValue, double double_value) {
    value* val = (value*)attributeValue;
    if (val) set_float(val, double_value);
}

/* Get a float from an attribute value */
double rxvm_getfloat(rxpa_attribute_value attributeValue) {
    value* val = (value*)attributeValue;
#ifdef pluginDEBUG
    printf("Argument FLOAT '%g'\n",val->float_value);
#endif
    if (val) return val->float_value;
    else return 0.0;
}

/* Set a native binary payload in an attribute value */
int rxvm_setnativepayload(rxpa_attribute_value attributeValue,
                          const void *payload,
                          size_t length,
                          const rxpa_native_payload_ops *ops,
                          unsigned int flags) {
    value* val = (value*)attributeValue;
    if (!val) return -1;
    return set_native_payload(val, payload, length, ops, flags);
}

/* Get a native binary payload from an attribute value */
void* rxvm_getnativepayload(rxpa_attribute_value attributeValue,
                            size_t *out_length,
                            const rxpa_native_payload_ops **out_ops,
                            unsigned int *out_flags) {
    return get_native_payload((value*)attributeValue, out_length, out_ops, out_flags);
}

/* Test the language-level typed-object initialization flag without raising. */
int rxvm_isinitialized(rxpa_attribute_value attributeValue) {
    value* val = (value*)attributeValue;
    return val && !value_is_uninitialized_object(val);
}

/* Get the number of child attributes */
rxinteger rxvm_getnumattrs(rxpa_attribute_value attributeValue) {
    value* val = (value*)attributeValue;
#ifdef pluginDEBUG
    printf("Argument NUMATTRS '%d'\n",(int)val->num_attributes);
#endif
    if (val) return (rxinteger)val->num_attributes;
    else return 0;
}

/* Set the number of child attributes */
void rxvm_setnumattrs(rxpa_attribute_value attributeValue, rxinteger numAttrs) {
    value* val = (value*)attributeValue;
#ifdef pluginDEBUG
    printf("Argument SETNUMATTRS '%d'\n",(int)numAttrs);
#endif
    if (val) set_num_attributes(val, numAttrs);
}

/* Get the nth child attribute */
rxpa_attribute_value rxvm_getattr(rxpa_attribute_value attributeValue, rxinteger index) {
    value* val = (value*)attributeValue;
#ifdef pluginDEBUG
    printf("Argument GETATTR '%d'\n",(int)index);
#endif
    if (val && index >= 0 && index < val->num_attributes) {
        return (rxpa_attribute_value)val->attributes[index];
    }
    return NULL;
}

/* Insert a child attribute before the nth position */
rxpa_attribute_value rxvm_insertattr(rxpa_attribute_value attributeValue, rxinteger index) {
    value* val = (value*)attributeValue;
#ifdef pluginDEBUG
    printf("Argument INSERTATTR '%d'\n",(int)index);
#endif
    if (val && index >= 0 && index <= val->num_attributes) {
        insert_attributes(val, (size_t)index, 1);
        return (rxpa_attribute_value)val->attributes[index];
    }
    return NULL;
}

/* Remove the nth child attribute */
void rxvm_removeattr(rxpa_attribute_value attributeValue, rxinteger index) {
    value* val = (value*)attributeValue;
#ifdef pluginDEBUG
    printf("Argument REMOVEATTR '%d'\n",(int)index);
#endif
    if (val && index >= 0 && index < val->num_attributes) {
        delete_attributes(val, (size_t)index, 1);
    }
}

/* Swap the nth child attribute with the mth child attribute */
void rxvm_swapattrs(rxpa_attribute_value attributeValue, rxinteger index1, rxinteger index2) {
    value* val = (value*)attributeValue;
#ifdef pluginDEBUG
    printf("Argument SWAPATTRS '%d' '%d'\n",(int)index1,(int)index2);
#endif
    if (val && index1 >= 0 && index1 < val->num_attributes && index2 >= 0 && index2 < val->num_attributes) {
        value* temp = val->attributes[index1];
        val->attributes[index1] = val->attributes[index2];
        val->attributes[index2] = temp;
    }
}
