/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2026 the cREXX contributors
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

/* System RXAS handler definitions; body text is compiled by RXVM_HANDLER. */
#ifdef CREXX_VM_NO_FS_IO
RXVM_HANDLER(FREADCDPT_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(FWRITE_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(FWRITEB_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(FWRITECDPT_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(FEOF_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(FERROR_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(FREADCDPT_REG_REG, VM_ADVANCE(2);
        DEBUG("TRACE - FREADCDPT R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
        {
            RXVM_UTF8_ONLY(
            int codepoint;
            int first_byte;
            int next_byte;
            int invalid = 0;
            size_t chars = 0;
            string_cache_reset(op1R);
            prep_string_buffer(op1R, 4);

            /* Read the first byte - determines length */
            first_byte = platform_text_getc((FILE *)(uintptr_t)op2R->int_value);
            if (first_byte == EOF) {
                op1R->int_value = -1;
                rxvm_value_set_string_length_known(op1R, 0u);
                op1R->string_chars = 0;
                string_cache_reset(op1R);
                mark_ascii_string_valid_count(op1R);
            } else {
                op1R->string_value[0] = (char)first_byte;

                /* Read the rest of the code point */
                if ((unsigned char)op1R->string_value[0] < 128) {
                    op1R->string_length = 1;
                } else if ((unsigned char)op1R->string_value[0] < 224) {
                    op1R->string_length = 2;
                } else if ((unsigned char)op1R->string_value[0] < 240) {
                    op1R->string_length = 3;
                } else {
                    op1R->string_length = 4;
                }

                if (op1R->string_length > 1) {
                    next_byte = platform_text_getc((FILE *)(uintptr_t)op2R->int_value);
                    if (next_byte == EOF) invalid = 1;
                    else op1R->string_value[1] = (char)next_byte;
                }
                if (op1R->string_length > 2) {
                    next_byte = platform_text_getc((FILE *)(uintptr_t)op2R->int_value);
                    if (next_byte == EOF) invalid = 1;
                    else op1R->string_value[2] = (char)next_byte;
                }
                if (op1R->string_length > 3) {
                    next_byte = platform_text_getc((FILE *)(uintptr_t)op2R->int_value);
                    if (next_byte == EOF) invalid = 1;
                    else op1R->string_value[3] = (char)next_byte;
                }

                if (invalid || validate_utf8_bytes(op1R->string_value, op1R->string_length, &chars) != 0) {
                    SET_SIGNAL_MSG(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 codepoint in text file read");
                } else {
                    utf8codepoint(op1R->string_value, &codepoint);
                    op1R->int_value = codepoint;
                    rxvm_value_set_string_chars_known(op1R, chars);
                    string_cache_reset(op1R);
                    if (chars == op1R->string_length)
                        mark_ascii_string_valid_count(op1R);
                    else mark_utf8_valid_count(op1R);
                }
            }
            )
            RXVM_BYTE_ONLY(
            {
                int byte = fgetc( (FILE*)(uintptr_t)op2R->int_value );
                if (byte == EOF) {
                    op1R->int_value = -1;
                    op1R->string_length = 0;
                } else {
                    prep_string_buffer(op1R, 1);
                    op1R->int_value = (unsigned char)byte;
                    op1R->string_value[0] = op1R->int_value;
                    op1R->string_length = 1;
                }
            }
            string_cache_reset(op1R);
            clear_vm_private_flags(op1R);
            )
        }
        DISPATCH;

    /* fwrite - fwrite to op1 file*(int) from op2(string) */

)

RXVM_HANDLER(FWRITE_REG_REG, VM_ADVANCE(2);
        DEBUG("TRACE - FWRITE R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
        {
            FILE *stream = (FILE*)(uintptr_t)op1R->int_value;
            RXVM_UTF8_ONLY(
            if (stream == stdout || stream == stderr) {
                errno = 0;
                if (rxvm_console_text_write(context, stream, op2R->string_value, op2R->string_length)) {
                    unsigned char output_signal = errno == EILSEQ ? RXSIGNAL_UNICODE_ERROR : RXSIGNAL_NOTREADY;
                    SET_SIGNAL_MSG(output_signal,
                                   "Unable to write console text");
                }
            }
            else
                fwrite(op2R->string_value, op2R->string_length, 1, stream);
            )
            RXVM_BYTE_ONLY(
            if (context->active.output_writer && (stream == stdout || stream == stderr)) {
                if (rxvm_console_text_write(context, stream, op2R->string_value, op2R->string_length))
                    SET_SIGNAL_MSG(RXSIGNAL_NOTREADY, "Unable to write console text");
            } else fwrite(op2R->string_value, op2R->string_length, 1, stream);
            )
        }
        DISPATCH;

    /* fwriteb - fwrite to op1 file*(int) from op2(binary) */

)

RXVM_HANDLER(FWRITEB_REG_REG, VM_ADVANCE(2);
    DEBUG("TRACE - FWRITEB R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
    fwrite(op2R->binary_value, op2R->binary_length, 1, (FILE*)(uintptr_t)op1R->int_value);
    DISPATCH;

    /* fwritebyte - write byte to op1 file*(int) op2 source(int) */

)

RXVM_HANDLER(FWRITECDPT_REG_REG, VM_ADVANCE(2);
        DEBUG("TRACE - FWRITECDPT R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
        {
            char codepoint[4];
            size_t length_of_codepoint;
            RXVM_UTF8_ONLY(
            char* end_of_codepoint;

            end_of_codepoint = utf8catcodepoint(codepoint, op2R->int_value, 4);
            length_of_codepoint = end_of_codepoint - codepoint;
            )
            RXVM_BYTE_ONLY(
            length_of_codepoint = 1;
            codepoint[0] = op2R->int_value;
            )
            {
                FILE *stream = (FILE*)(uintptr_t)op1R->int_value;
                RXVM_UTF8_ONLY(
                if (stream == stdout || stream == stderr) {
                    errno = 0;
                    if (rxvm_console_text_write(context, stream, codepoint, length_of_codepoint)) {
                        unsigned char output_signal = errno == EILSEQ ? RXSIGNAL_UNICODE_ERROR : RXSIGNAL_NOTREADY;
                        SET_SIGNAL_MSG(output_signal,
                                       "Unable to write console codepoint");
                    }
                }
                else
                    fwrite(codepoint, length_of_codepoint, 1, stream);
                )
                RXVM_BYTE_ONLY(
                if (context->active.output_writer && (stream == stdout || stream == stderr)) {
                    if (rxvm_console_text_write(context, stream, codepoint, length_of_codepoint))
                        SET_SIGNAL_MSG(RXSIGNAL_NOTREADY, "Unable to write console codepoint");
                } else fwrite(codepoint, length_of_codepoint, 1, stream);
                )
            }
        }
        DISPATCH;

    /* fclearerr - clearerr op1 file*(int) */

)

RXVM_HANDLER(FEOF_REG_REG, VM_ADVANCE(2);
        DEBUG("TRACE - FEOF R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
        op1R->int_value = feof((FILE*)(uintptr_t)op2R->int_value);
        DISPATCH;

    /* ferror - op1 rc(int) = ferror op2 file*(int) */

)

RXVM_HANDLER(FERROR_REG_REG, VM_ADVANCE(2);
        DEBUG("TRACE - FERROR R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
        op1R->int_value = ferror((FILE*)(uintptr_t)op2R->int_value);
        DISPATCH;

    /* ichkrng - if op1<op2 | op1>op3 signal OUT_OF_RANGE */

)
#endif /* !CREXX_VM_NO_FS_IO */

RXVM_HANDLER(ICHKRNG_REG_INT_INT, VM_ADVANCE(3);
        DEBUG("TRACE - ICHKRNG R%lu,%d,%d\n", REG_IDX(1), (int)op2I, (int)op3I);
        if (op1R->int_value < op2I || op1R->int_value > op3I) SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE)
        DISPATCH;

    /* ichkrng - if op1<op2 | op1>op3 signal OUT_OF_RANGE */

)

RXVM_HANDLER(ICHKRNG_REG_INT_REG, VM_ADVANCE(3);
        DEBUG("TRACE - ICHKRNG R%lu,%d,R%lu\n", REG_IDX(1), (int)op2I, REG_IDX(3));
        if (op1R->int_value < op2I || op1R->int_value > op3R->int_value) SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE)
        DISPATCH;

    /* ichkrng - if op1<op2 | op1>op3 signal OUT_OF_RANGE */

)

RXVM_HANDLER(ICHKRNG_REG_REG_REG, VM_ADVANCE(3);
        DEBUG("TRACE - ICHKRNG R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
        if (op1R->int_value < op2R->int_value || op1R->int_value > op3R->int_value) SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE)
        DISPATCH;

    /* ichkrng - if op1<op2 | op1>op3 signal OUT_OF_RANGE */

)

RXVM_HANDLER(ICHKRNG_INT_INT_REG, VM_ADVANCE(3);
        DEBUG("TRACE - ICHKRNG %d,%d,R%lu\n", (int)op1I, (int)op2I, REG_IDX(3));
        if (op1I < op2I || op1I > op3R->int_value) SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE)
        DISPATCH;

    /* ichkrng - if op1<op2 | op1>op3 signal OUT_OF_RANGE */

)

RXVM_HANDLER(ICHKRNG_INT_REG_REG, VM_ADVANCE(3);
        DEBUG("TRACE - ICHKRNG %d,R%lu,R%lu\n", (int)op1I, REG_IDX(2), REG_IDX(3));
        if (op1I < op2R->int_value || op1I > op3R->int_value) SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE)
        DISPATCH;

    /* getenv - get environment variable, op1=env[op2] */

)

RXVM_HANDLER(GETENV_REG_REG, VM_ADVANCE(2);
        DEBUG("TRACE - GETENV R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
        {
            if (op2R->string_length == 18u &&
                memcmp(op2R->string_value, "__CREXX_VM_DECIMAL", 18u) == 0 &&
                current_frame && current_frame->decimal &&
                !current_frame->decimal_is_builtin_mc &&
                current_frame->decimal->base.name) {
                set_null_string(op1R, current_frame->decimal->base.name);
            } else {
                char *value;
                int should_free = getEnvVal(&value, op2R->string_value, op2R->string_length);
                if (should_free < 0) {
                    SET_SIGNAL_MSG(RXSIGNAL_NOTREADY, "Unable to read environment value");
                    DISPATCH;
                }
                set_null_string(op1R, value);
                if (should_free) free(value);
            }
        }
        DISPATCH;

    /* getenv - get environment variable, op1=env[op2] */

)

RXVM_HANDLER(GETENV_REG_STRING, VM_ADVANCE(2);
        DEBUG("TRACE - GETENV R%lu,\"%.*s\"\n", REG_IDX(1),
              (int)(CONSTSTRING_OP(2))->string_len, (CONSTSTRING_OP(2))->string);
        {
            if ((CONSTSTRING_OP(2))->string_len == 18u &&
                memcmp((CONSTSTRING_OP(2))->string, "__CREXX_VM_DECIMAL", 18u) == 0 &&
                current_frame && current_frame->decimal &&
                !current_frame->decimal_is_builtin_mc &&
                current_frame->decimal->base.name) {
                set_null_string(op1R, current_frame->decimal->base.name);
            } else {
                char *value;
                int should_free = getEnvVal(&value, (CONSTSTRING_OP(2))->string, (CONSTSTRING_OP(2))->string_len);
                if (should_free < 0) {
                    SET_SIGNAL_MSG(RXSIGNAL_NOTREADY, "Unable to read environment value");
                    DISPATCH;
                }
                set_null_string(op1R, value);
                if (should_free) free(value);
            }
        }
        DISPATCH;


    /* ------------------------------------------------------------------------------------
 *  TRIMR_REG_REG_REG  Trim right with char                          pej updated Jan 2026
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(TRIMR_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - TRIMR R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            {
                if (op1R != op2R) set_value_string(op1R, op2R);
                if (op3R->string_length > 0) {
                    char trim_char = op3R->string_value[0];
                    size_t i = op1R->string_length;
                    while (i > 0 && op1R->string_value[i - 1] == trim_char) {
                        i--;
                    }
                    rxvm_value_set_string_length_known(op1R, i);
                }
                null_terminate_string_buffer(op1R);
                finish_string_write(op1R, op1R->string_length);
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  TRIML_REG_REG_REG  Trim left with char                           pej updated Jan 2026
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(TRIML_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - TRIML R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            {
                size_t i = 0;
                if (op1R != op2R) set_value_string(op1R, op2R);
                if (op3R->string_length > 0) {
                    char trim_char = op3R->string_value[0];
                    while (i < op1R->string_length && op1R->string_value[i] == trim_char) i++;
                }

                if (i >= op1R->string_length) {
                    op1R->string_length = 0;
                } else {
                    if (i > 0) {
                        rxvm_string_ensure_writable(op1R);
                    }
                    rxvm_value_set_string_length_known(
                            op1R, op1R->string_length - i);
                    if (i > 0) memmove(op1R->string_value, op1R->string_value + i, op1R->string_length);
                }
                null_terminate_string_buffer(op1R);
                finish_string_write(op1R, op1R->string_length);
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  TRUNC_REG_REG_REG  Truncate string                              pej updated Jan 2026
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(TRUNC_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - TRUNC R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            {
                rxinteger len = op3R->int_value;
                if (op1R != op2R) set_value_string(op1R, op2R);
                if (len < 0) len = 0;
                if (len < op1R->string_length) {
                    rxvm_value_set_string_length_known(
                            op1R, (size_t)len);
                    null_terminate_string_buffer(op1R);
                    finish_string_write(op1R, op1R->string_length);
                }
            }
            DISPATCH;


)

#define RXVM_UNKNOWN_INSTRUCTION_BODY()                                       \
    do {                                                                       \
        SET_SIGNAL(RXSIGNAL_UNKNOWN_INSTRUCTION);                              \
        DISPATCH;                                                              \
    } while (0)

RXVM_HANDLER(IUNKNOWN,
            RXVM_UNKNOWN_INSTRUCTION_BODY();
)

RXVM_HANDLER(INULL,
            RXVM_UNKNOWN_INSTRUCTION_BODY();


)

#undef RXVM_UNKNOWN_INSTRUCTION_BODY

RXVM_HANDLER(EXIT,
            DEBUG("TRACE - EXIT");
            rc = 0;
            RXVM_HANDLER_FINISH();


)

RXVM_HANDLER(EXIT_INT,
            DEBUG("TRACE - EXIT %d\n", (int)op1I);
            rc = op1I;
            RXVM_HANDLER_FINISH();


)

RXVM_HANDLER(EXIT_REG,
            DEBUG("TRACE - EXIT R%lu\n", REG_IDX(1));
            rc = op1RI;
            RXVM_HANDLER_FINISH();


)

RXVM_HANDLER(OBJTYPE_REG_STRING, VM_ADVANCE(2);
            {
                RxGraph *graph = runtime_module_graph(current_module);
                RxGraphId type = (RxGraphId)(pc + 2)->index;
                const RxGraphTypeRef *type_ref = rx_graph_type_ref(graph, type);
                DEBUG("TRACE - SETOBJTYPE R%lu,TYPE#%u(%s)\n",
                      REG_IDX(1), type, type_ref ? type_ref->name : "?");
                op1R->object_type = type_ref;
            }
            clear_value_uninitialized_object(op1R);
            DISPATCH;


)

RXVM_HANDLER(OBJUNINIT_REG_STRING, VM_ADVANCE(2);
            {
                RxGraph *graph = runtime_module_graph(current_module);
                RxGraphId type = (RxGraphId)(pc + 2)->index;
                const RxGraphTypeRef *type_ref = rx_graph_type_ref(graph, type);
                DEBUG("TRACE - SETOBJUNINIT R%lu,TYPE#%u(%s)\n",
                      REG_IDX(1), type, type_ref ? type_ref->name : "?");
                value_zero(op1R);
                op1R->object_type = type_ref;
            }
            mark_value_uninitialized_object(op1R);
            DISPATCH;


)

RXVM_HANDLER(CHECKINIT_REG, VM_ADVANCE(1);
            DEBUG("TRACE - ASSERTINITIALIZED R%lu\n", REG_IDX(1));
            if (value_is_uninitialized_object(op1R)) {
                char *error_message = build_runtime_uninitialized_object_error(op1R);
                if (error_message) {
                    SET_SIGNAL_MSG(RXSIGNAL_OBJECT_NOT_INITIALIZED, error_message);
                    rxvm_internal_free(error_message);
                } else {
                    SET_SIGNAL(RXSIGNAL_OBJECT_NOT_INITIALIZED);
                }
                DISPATCH;
            }
            DISPATCH;


)

RXVM_HANDLER(ISINIT_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - ISINITIALIZED R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
            value_zero(op1R);
            set_int(op1R, value_is_uninitialized_object(op2R) ? 0 : 1);
            DISPATCH;


)

RXVM_HANDLER(RESOLVEMETHOD_REG_REG_STRING, VM_ADVANCE(3);
            {
                proc_runtime *called_function;
                const char *class_name;
                size_t class_name_length;
                RxGraph *graph;
                RxMemberId member;
                char *descriptor;
                rxvm_dynamic_site_cache *site_cache;

                graph = runtime_module_graph(current_module);
                member = (RxMemberId)(pc + 3)->index;
                descriptor = 0;
                site_cache = rxvm_dynamic_cache_for_site(
                    current_module, VM_CANONICAL_INDEX(pc));
                DEBUG("TRACE - SRCMETHODSEL R%lu,R%lu,MEMBER#%u\n",
                      REG_IDX(1), REG_IDX(2), member);
                RXVM_INSTRUMENTATION_DYNAMIC(
                        RXVM_PROFILE_DYNAMIC_METHOD_SELECTION,
                        RXVM_PROFILE_DYNAMIC_ATTEMPT);

                if (value_is_uninitialized_object(op2R)) {
                    char *error_message = build_runtime_uninitialized_object_error(op2R);
                    if (error_message) {
                        SET_SIGNAL_MSG(RXSIGNAL_OBJECT_NOT_INITIALIZED, error_message);
                        rxvm_internal_free(error_message);
                    } else {
                        SET_SIGNAL(RXSIGNAL_OBJECT_NOT_INITIALIZED);
                    }
                    RXVM_INSTRUMENTATION_DYNAMIC(
                            RXVM_PROFILE_DYNAMIC_METHOD_SELECTION,
                            RXVM_PROFILE_DYNAMIC_FAILURE);
                    DISPATCH;
                }

                class_name = runtime_value_type_name(op2R,
                                                     &class_name_length);
                called_function = 0;

                if (!class_name || !class_name_length) {
                    descriptor = rx_graph_operand_text(graph,
                                                       OP_RESOLVEMETHOD_REG_REG_STRING,
                                                       2u,
                                                       member);
                    if (descriptor) {
                        SET_SIGNAL_MSG(RXSIGNAL_FUNCTION_NOT_FOUND, descriptor);
                        free(descriptor);
                    }
                    else {
                        SET_SIGNAL(RXSIGNAL_FAILURE);
                    }
                    RXVM_INSTRUMENTATION_DYNAMIC(
                            RXVM_PROFILE_DYNAMIC_METHOD_SELECTION,
                            RXVM_PROFILE_DYNAMIC_FAILURE);
                    DISPATCH;
                }

                called_function = op2R->object_type &&
                                  op2R->object_type->graph == graph
                    ? resolve_runtime_graph_method_cached(
                          context,
                          current_module->graph_binding,
                          site_cache,
                          op2R,
                          member)
                    : (RXVM_PANEL_COUNT(RXVM_PANEL_METHOD_CACHE_BYPASS, 1, 0), NULL);
                if (!called_function) {
                    descriptor = rx_graph_operand_text(graph,
                                                       OP_RESOLVEMETHOD_REG_REG_STRING,
                                                       2u,
                                                       member);
                    if (descriptor) {
                        called_function = resolve_runtime_method(context,
                                                                 class_name,
                                                                 class_name_length,
                                                                 descriptor,
                                                                 strlen(descriptor));
                    }
                }
                if (!called_function) {
                    if (!descriptor) {
                        SET_SIGNAL(RXSIGNAL_FAILURE);
                        RXVM_INSTRUMENTATION_DYNAMIC(
                                RXVM_PROFILE_DYNAMIC_METHOD_SELECTION,
                                RXVM_PROFILE_DYNAMIC_FAILURE);
                        DISPATCH;
                    }
                    SET_SIGNAL_MSG(RXSIGNAL_FUNCTION_NOT_FOUND, descriptor);
                    free(descriptor);
                    RXVM_INSTRUMENTATION_DYNAMIC(
                            RXVM_PROFILE_DYNAMIC_METHOD_SELECTION,
                            RXVM_PROFILE_DYNAMIC_FAILURE);
                    DISPATCH;
                }
                free(descriptor);

                value_zero(op1R);
                op1R->int_value = (rxinteger)(uintptr_t) called_function;
                RXVM_INSTRUMENTATION_DYNAMIC(
                        RXVM_PROFILE_DYNAMIC_METHOD_SELECTION,
                        RXVM_PROFILE_DYNAMIC_SUCCESS);
            }
            DISPATCH;


)

RXVM_HANDLER(RESOLVEFACTORY_REG_STRING_REG, VM_ADVANCE(3);
            {
                proc_runtime *called_function;
                char *error_message;
                char *descriptor;
                RxGraph *graph;
                RxFactoryId factory;
                int graph_result;
                rxvm_dynamic_site_cache *site_cache;
                const rxvm_graph_factory_binding *factory_binding;

                graph = runtime_module_graph(current_module);
                factory = (RxFactoryId)(pc + 2)->index;
                site_cache = rxvm_dynamic_cache_for_site(
                    current_module, VM_CANONICAL_INDEX(pc));
                DEBUG("TRACE - SRCFPROCSEL R%lu,FACTORY#%u,R%lu\n",
                      REG_IDX(1), factory, REG_IDX(3));
                RXVM_INSTRUMENTATION_DYNAMIC(
                        RXVM_PROFILE_DYNAMIC_FACTORY_SELECTION,
                        RXVM_PROFILE_DYNAMIC_ATTEMPT);

                called_function = 0;
                error_message = 0;
                descriptor = 0;
                factory_binding = 0;

                if (site_cache &&
                    site_cache->generation != context->semantic_generation) {
                    memset(&site_cache->value, 0, sizeof(site_cache->value));
                    site_cache->generation = context->semantic_generation;
                }
                if (site_cache) {
                    if (site_cache->value.factory.state ==
                        RXVM_FACTORY_CACHE_UNKNOWN) {
                        RXVM_PANEL_COUNT(RXVM_PANEL_FACTORY_CACHE_MISS, 1, 0);
                        factory_binding = rxvm_bound_graph_factory(
                            current_module->graph_binding, factory);
                        site_cache->value.factory.binding = factory_binding;
                        if (factory_binding && factory_binding->direct_target) {
                            site_cache->value.factory.target =
                                factory_binding->direct_target;
                            site_cache->value.factory.state =
                                RXVM_FACTORY_CACHE_DIRECT;
                        } else {
                            site_cache->value.factory.state =
                                RXVM_FACTORY_CACHE_GENERAL;
                        }
                    } else {
                        RXVM_PANEL_COUNT(
                            site_cache->value.factory.state == RXVM_FACTORY_CACHE_DIRECT
                                ? RXVM_PANEL_FACTORY_DIRECT_CACHE_HIT
                                : RXVM_PANEL_FACTORY_BINDING_CACHE_HIT,
                            1, 0);
                        factory_binding = site_cache->value.factory.binding;
                    }
                    if (site_cache->value.factory.state ==
                        RXVM_FACTORY_CACHE_DIRECT) {
                        called_function = site_cache->value.factory.target;
                    }
                } else {
                    RXVM_PANEL_COUNT(RXVM_PANEL_FACTORY_CACHE_BYPASS, 1, 0);
                    factory_binding = rxvm_bound_graph_factory(
                        current_module->graph_binding, factory);
                    if (factory_binding) {
                        called_function = factory_binding->direct_target;
                    }
                }
                if (called_function) {
                    graph_result = 1;
                } else {
                    RXVM_PANEL_COUNT(RXVM_PANEL_FACTORY_GENERAL_RESOLUTION, 1, 0);
                    graph_result = resolve_runtime_graph_factory(
                        context,
                        factory_binding,
                        (rxinteger) op3R->int_value,
                        (&(op3R)) + 1,
                        &called_function,
                        &error_message);
                }
                if (graph_result < 0) {
                    descriptor = rx_graph_operand_text(graph,
                                                       OP_RESOLVEFACTORY_REG_STRING_REG,
                                                       1u,
                                                       factory);
                    if (descriptor &&
                        resolve_runtime_factory(context,
                                                descriptor,
                                                strlen(descriptor),
                                                (rxinteger) op3R->int_value,
                                                (&(op3R)) + 1,
                                                &called_function,
                                                &error_message)) {
                        graph_result = 1;
                    } else {
                        graph_result = 0;
                    }
                }
                free(descriptor);
                if (!graph_result) {
                    if (error_message) {
                        SET_SIGNAL_MSG(RXSIGNAL_FUNCTION_NOT_FOUND, error_message);
                        rxvm_internal_free(error_message);
                    } else {
                        SET_SIGNAL(RXSIGNAL_FAILURE);
                    }
                    RXVM_INSTRUMENTATION_DYNAMIC(
                            RXVM_PROFILE_DYNAMIC_FACTORY_SELECTION,
                            RXVM_PROFILE_DYNAMIC_FAILURE);
                    DISPATCH;
                }

                value_zero(op1R);
                op1R->int_value = (rxinteger)(uintptr_t) called_function;
                RXVM_INSTRUMENTATION_DYNAMIC(
                        RXVM_PROFILE_DYNAMIC_FACTORY_SELECTION,
                        RXVM_PROFILE_DYNAMIC_SUCCESS);
            }
            DISPATCH;


)

RXVM_HANDLER(TYPEOF_REG_REG, VM_ADVANCE(2);
            {
                char *type_name;
                const char *internal_type_name;
                size_t internal_type_name_length;

                DEBUG("TRACE - TYPEOF R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));

                internal_type_name = runtime_value_type_name(
                    op2R, &internal_type_name_length);
                if (internal_type_name && internal_type_name_length > 0) {
                    type_name = runtime_internal_type_to_source_name(
                        internal_type_name, internal_type_name_length);
                } else {
                    type_name = dup_runtime_name(".object", sizeof(".object") - 1u);
                }

                if (!type_name) {
                    SET_SIGNAL(RXSIGNAL_FAILURE);
                    DISPATCH;
                }

                value_zero(op1R);
                set_null_string(op1R, type_name);
                rxvm_internal_free(type_name);
            }
            DISPATCH;


)

RXVM_HANDLER(ISTYPE_REG_REG_STRING, VM_ADVANCE(3);
            {
                RxGraph *graph = runtime_module_graph(current_module);
                RxGraphId type = (RxGraphId)(pc + 3)->index;
                DEBUG("TRACE - ISTYPE R%lu,R%lu,TYPE#%u\n",
                      REG_IDX(1), REG_IDX(2), type);
                value_zero(op1R);
                set_int(op1R, runtime_value_matches_graph_type(context,
                                                               op2R,
                                                               graph,
                                                               type));
            }
            DISPATCH;


)

RXVM_HANDLER(CHECKTYPE_REG_STRING, VM_ADVANCE(2);
            {
                RxGraph *graph = runtime_module_graph(current_module);
                RxGraphId type = (RxGraphId)(pc + 2)->index;
                const char *type_name = rx_graph_type_name(graph, type);
                DEBUG("TRACE - ASSERTTYPE R%lu,TYPE#%u(%s)\n",
                      REG_IDX(1), type, type_name ? type_name : "?");
                if (!runtime_value_matches_graph_type(context, op1R, graph, type)) {
                char *error_message = build_runtime_cast_error(op1R,
                                                               type_name ? type_name : "?",
                                                               type_name ? strlen(type_name) : 1u);
                if (error_message) {
                    SET_SIGNAL_MSG(RXSIGNAL_CONVERSION_ERROR, error_message);
                    rxvm_internal_free(error_message);
                } else {
                    SET_SIGNAL(RXSIGNAL_CONVERSION_ERROR);
                }
                DISPATCH;
                }
            }
            DISPATCH;


)

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKNEW_REG, VM_ADVANCE(1);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKNEW_REG, VM_ADVANCE(1);
            DEBUG("TRACE - SOCKNEW R%lu\n", REG_IDX(1));
            set_int(op1R, rxvm_socket_new(context));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKCLOSE_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKCLOSE_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SOCKCLOSE R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
            set_int(op1R, rxvm_socket_close(context, op2R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKCONNECT_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKCONNECT_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKCONNECT R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            rxvm_socket_connect(context, op1R->int_value, op2R, op3R->int_value);
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKBIND_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKBIND_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKBIND R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            rxvm_socket_bind(context, op1R->int_value, op2R, op3R->int_value);
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKLISTEN_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKLISTEN_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKLISTEN R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            set_int(op1R, rxvm_socket_listen(context, op2R->int_value, op3R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKACCEPT_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKACCEPT_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SOCKACCEPT R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
            set_int(op1R, rxvm_socket_accept(context, op2R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKSHUTDOWN_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKSHUTDOWN_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKSHUTDOWN R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            set_int(op1R, rxvm_socket_shutdown(context, op2R->int_value, op3R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKSEND_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKSEND_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKSEND R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            set_int(op1R, rxvm_socket_send_string(context, op2R->int_value, op3R));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKSENDB_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKSENDB_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKSENDB R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            set_int(op1R, rxvm_socket_send_binary(context, op2R->int_value, op3R));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKRECV_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKRECV_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKRECV R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            rxvm_socket_recv_string(context, op1R, op2R->int_value, op3R->int_value);
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKRECVB_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKRECVB_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKRECVB R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            rxvm_socket_recv_binary(context, op1R, op2R->int_value, op3R->int_value);
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKPENDING_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKPENDING_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SOCKPENDING R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
            set_int(op1R, rxvm_socket_pending(context, op2R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKTIMEOUT_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKTIMEOUT_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKTIMEOUT R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            set_int(op1R, rxvm_socket_timeout(context, op2R->int_value, op3R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKBLOCKING_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKBLOCKING_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKBLOCKING R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            set_int(op1R, rxvm_socket_blocking(context, op2R->int_value, op3R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKNODELAY_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKNODELAY_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKNODELAY R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            set_int(op1R, rxvm_socket_nodelay(context, op2R->int_value, op3R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKKEEPALIVE_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKKEEPALIVE_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKKEEPALIVE R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            set_int(op1R, rxvm_socket_keepalive(context, op2R->int_value, op3R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKPEER_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKPEER_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SOCKPEER R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
            rxvm_socket_peer(context, op1R, op2R->int_value);
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKLOCAL_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKLOCAL_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SOCKLOCAL R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
            rxvm_socket_local(context, op1R, op2R->int_value);
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKSTATUS_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKSTATUS_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SOCKSTATUS R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
            set_int(op1R, rxvm_socket_status(context, op2R->int_value));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKERROR_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKERROR_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SOCKERROR R%lu,R%lu\n", REG_IDX(1), REG_IDX(2));
            rxvm_socket_error(context, op1R, op2R->int_value);
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKSTARTTLS_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKSTARTTLS_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKSTARTTLS R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            set_int(op1R, rxvm_socket_starttls(context, op2R->int_value, op3R));
            DISPATCH;


)
#endif

#ifdef CREXX_VM_NO_SOCKETS
RXVM_HANDLER(SOCKCONNECTTLS_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Sockets are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(SOCKCONNECTTLS_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SOCKCONNECTTLS R%lu,R%lu,R%lu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            rxvm_socket_connect_tls(context, op1R->int_value, op2R, op3R->int_value);
            DISPATCH;


)
#endif



























RXVM_HANDLER(ITOF_REG_REG, VM_ADVANCE(2);
            {
                double fv = (double)REG_OP(2)->int_value;
                value_zero(REG_OP(1));
                REG_OP(1)->float_value = fv;
            }
            DISPATCH;


)

RXVM_HANDLER(STOI_REG_REG, VM_ADVANCE(2);
            {
                rxinteger iv = 0;
                if (string2integer(&iv,
                                   REG_OP(2)->string_value,
                                   REG_OP(2)->string_length)) {
                    SET_SIGNAL(RXSIGNAL_CONVERSION_ERROR);
                } else {
                    value_zero(REG_OP(1));
                    REG_OP(1)->int_value = iv;
                }
            }
            DISPATCH;


)

RXVM_HANDLER(BTOI_REG_REG, VM_ADVANCE(2);
            {
                rxinteger iv = REG_OP(2)->int_value ? 1 : 0;
                value_zero(REG_OP(1));
                REG_OP(1)->int_value = iv;
            }
            DISPATCH;
)

RXVM_HANDLER(BTOF_REG_REG, VM_ADVANCE(2);
            {
                double fv = REG_OP(2)->int_value ? 1.0 : 0.0;
                value_zero(REG_OP(1));
                REG_OP(1)->float_value = fv;
            }
            DISPATCH;
)

RXVM_HANDLER(BTOS_REG_REG, VM_ADVANCE(2);
            {
                int b = REG_OP(2)->int_value != 0;
                value_zero(REG_OP(1));
                set_null_string(REG_OP(1), b ? "1" : "0");
            }
            DISPATCH;
)

RXVM_HANDLER(ITOS_REG_REG, VM_ADVANCE(2);
            {
                rxinteger iv = REG_OP(2)->int_value;
                value_zero(REG_OP(1));
                REG_OP(1)->int_value = iv;
                int_to_string(&(current_frame->num_context), work1, REG_OP(1));
                REG_OP(1)->int_value = 0;
            }
            DISPATCH;
)

RXVM_HANDLER(FTOS_REG_REG, VM_ADVANCE(2);
            {
                double fv = REG_OP(2)->float_value;
                value_zero(REG_OP(1));
                REG_OP(1)->float_value = fv;
                float_to_string(&(current_frame->num_context), work1, REG_OP(1));
                REG_OP(1)->float_value = 0.0;
            }
            DISPATCH;
)

RXVM_HANDLER(FTOI_REG_REG, VM_ADVANCE(2);
            {
                double fv = REG_OP(2)->float_value;
                if (isnan(fv) || isinf(fv) ||
                    fv < -9223372036854775808.0 || fv >= 9223372036854775808.0) {
                    value_zero(REG_OP(1));
                    SET_SIGNAL(RXSIGNAL_CONVERSION_ERROR);
                } else {
                    value_zero(REG_OP(1));
                    REG_OP(1)->float_value = fv;
                    int_from_float(REG_OP(1));
                    REG_OP(1)->float_value = 0.0;
                    if (fv != (double)REG_OP(1)->int_value) {
                        SET_SIGNAL(RXSIGNAL_CONVERSION_ERROR);
                    }
                }
            }
            DISPATCH;
)

RXVM_HANDLER(FTOB_REG_REG, VM_ADVANCE(2);
            {
                rxinteger iv = REG_OP(2)->float_value ? 1 : 0;
                value_zero(REG_OP(1));
                REG_OP(1)->int_value = iv;
            }
            DISPATCH;
)

RXVM_HANDLER(ITOB_REG_REG, VM_ADVANCE(2);
            {
                rxinteger iv = REG_OP(2)->int_value ? 1 : 0;
                value_zero(REG_OP(1));
                REG_OP(1)->int_value = iv;
            }
            DISPATCH;
)

RXVM_HANDLER(STOB_REG_REG, VM_ADVANCE(2);
            {
                rxinteger iv = (REG_OP(2)->string_length == 1u &&
                                REG_OP(2)->string_value[0] == '1') ? 1 : 0;
                value_zero(REG_OP(1));
                REG_OP(1)->int_value = iv;
            }
            DISPATCH;
)

RXVM_HANDLER(STOF_REG_REG, VM_ADVANCE(2);
            {
                double fv = 0.0;
                if (string2float(&fv, REG_OP(2)->string_value, REG_OP(2)->string_length)) {
                    SET_SIGNAL(RXSIGNAL_CONVERSION_ERROR);
                } else {
                    value_zero(REG_OP(1));
                    REG_OP(1)->float_value = fv;
                }
            }
            DISPATCH;
)

RXVM_HANDLER(STOBIN_REG_REG, VM_ADVANCE(2);
            {
                value *dst = REG_OP(1);
                value *src = REG_OP(2);
                if (dst == src) {
                    if (set_binary(dst, dst->string_value, dst->string_length) != 0) {
                        SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
                    } else {
                        size_t ai;
                        if (dst->num_attributes && dst->attributes) {
                            for (ai = 0; ai < dst->num_attributes; ai++)
                                if (dst->attributes[ai]) reset_value_storage_for_reuse(dst->attributes[ai]);
                        }
                        dst->status.all_type_flags = 0;
                        dst->int_value = 0;
                        dst->float_value = 0.0;
                        dst->object_type = 0;
                        dst->string_length = 0;
                        string_cache_reset(dst);
#ifndef NUTF8
                        dst->string_chars = 0;
                        mark_string_normalization_certificates(dst, RXFLAG_LANG_NORMAL_FORM_MASK);
#endif
                        dst->num_attributes = 0;
                        rxvm_value_set_decimal_length(dst, 0u);
                    }
                } else {
                    value_zero(dst);
                    if (set_binary(dst, src->string_value, src->string_length) != 0) {
                        SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
                    }
                }
            }
            DISPATCH;
)

RXVM_HANDLER(BINTOS_REG_REG, VM_ADVANCE(2);
            {
                value *dst = REG_OP(1);
                value *src = REG_OP(2);
                if (!rxvm_value_string_metric_fits(src->binary_length)) {
                    SET_SIGNAL_MSG(RXSIGNAL_OUT_OF_RANGE,
                                   "Binary is too large for a string value");
                } else {
                    RXVM_UTF8_ONLY(
                    {
                        size_t chars = 0;
                        if (validate_utf8_bytes(src->binary_value, src->binary_length, &chars) != 0) {
                            SET_SIGNAL_MSG(RXSIGNAL_UNICODE_ERROR,
                                           "Invalid UTF-8 in binary-to-string conversion");
                        } else if (dst == src) {
                            size_t ai;
                            if (dst->num_attributes && dst->attributes) {
                                for (ai = 0; ai < dst->num_attributes; ai++)
                                    if (dst->attributes[ai]) reset_value_storage_for_reuse(dst->attributes[ai]);
                            }
                            dst->status.all_type_flags = 0;
                            dst->int_value = 0;
                            dst->float_value = 0.0;
                            dst->object_type = 0;
                            dst->num_attributes = 0;
                            rxvm_value_set_decimal_length(dst, 0u);
                            set_string_from_validated_binary(dst, chars);
                            dst->binary_length = 0;
                        } else {
                            value_zero(dst);
                            set_known_utf8_string(dst, src->binary_value, src->binary_length, chars);
                        }
                    }
                    )
                    RXVM_BYTE_ONLY(
                    if (dst == src) {
                        size_t ai;
                        if (dst->num_attributes && dst->attributes) {
                            for (ai = 0; ai < dst->num_attributes; ai++)
                                if (dst->attributes[ai]) reset_value_storage_for_reuse(dst->attributes[ai]);
                        }
                        dst->status.all_type_flags = 0;
                        dst->int_value = 0;
                        dst->float_value = 0.0;
                        dst->object_type = 0;
                        dst->num_attributes = 0;
                        rxvm_value_set_decimal_length(dst, 0u);
                        set_string_from_validated_binary(dst, dst->binary_length);
                        dst->binary_length = 0;
                    } else {
                        value_zero(dst);
                        set_known_utf8_string(dst, src->binary_value, src->binary_length, src->binary_length);
                    }
                    )
                }
            }
            DISPATCH;
)


#define RXVM_FIXED_CALL_BODY(ARITY_)                                           \
        do {                                                                    \
            proc_runtime *explicit_called__ = PROC_OP(2);                      \
            value *explicit_result__ = REG_OP(1);                              \
            value *explicit_args__[4];                                         \
            size_t explicit_i__;                                               \
            size_t explicit_j__;                                               \
            if ((ARITY_) > 0) explicit_args__[0] = REG_OP(3);                  \
            if ((ARITY_) > 1) explicit_args__[1] = REG_OP(4);                  \
            if ((ARITY_) > 2) explicit_args__[2] = REG_OP(5);                  \
            if ((ARITY_) > 3) explicit_args__[3] = REG_OP(6);                  \
            if (explicit_called__->start == SIZE_MAX) {                        \
                RXVM_INSTRUMENTATION_CALL(                                      \
                        explicit_called__->binarySpace                          \
                            ? RXVM_PROFILE_CALL_DIRECT_BYTECODE                 \
                            : RXVM_PROFILE_CALL_DIRECT_NATIVE,                  \
                        explicit_called__,                                      \
                        (ARITY_), RXVM_PROFILE_FRAME_NONE_FAILED,               \
                        RXVM_PROFILE_CALL_UNRESOLVED, current_frame,            \
                        current_module->module_number, VM_CANONICAL_INDEX(pc),  \
                        0, 0);                                                  \
                SET_SIGNAL_MSG(RXSIGNAL_FUNCTION_NOT_FOUND, explicit_called__->name); \
                DISPATCH;                                                       \
            }                                                                   \
            if (!explicit_called__->binarySpace) {                             \
                RXVM_INSTRUMENTATION_CALL(                                      \
                        RXVM_PROFILE_CALL_DIRECT_NATIVE, explicit_called__,     \
                        (ARITY_), RXVM_PROFILE_FRAME_NO_CHILD_NATIVE,           \
                        RXVM_PROFILE_CALL_SUCCESS, current_frame,               \
                        current_module->module_number, VM_CANONICAL_INDEX(pc),  \
                        0, 0);                                                  \
                RXVM_INSTRUMENTATION_NATIVE_BEGIN(explicit_called__);           \
                RXVM_SCOPED_NATIVE_CALL(explicit_called__, (ARITY_),            \
                                           explicit_args__, explicit_result__,  \
                                           signal_value);                       \
                RXVM_INSTRUMENTATION_NATIVE_END();                              \
                INTERRUPT_FROM_RXPA_SIGNAL(signal_value);                       \
                RXVM_EXTERNAL_SAFEPOINT();                                      \
                DISPATCH;                                                       \
            }                                                                   \
            if (context->initialized_module_count != context->num_modules &&  \
                rxvm_ensure_callee_initialized(context, current_module,        \
                                                explicit_called__) != 0) {      \
                SET_SIGNAL_MSG(RXSIGNAL_FAILURE,                               \
                               "Module initialization failed");               \
                DISPATCH;                                                       \
            }                                                                   \
            RXVM_NATIVE_CALL_ENTRY(explicit_called__, explicit_result__, (ARITY_), \
                                   explicit_args__, UINT32_MAX, RXVM_JIT_FIXED_CALL); \
            temp_frame = frame_f(explicit_called__, (ARITY_), current_frame,   \
                                 next_pc, explicit_result__);                   \
            if (!temp_frame) {                                                  \
                RXVM_INSTRUMENTATION_CALL(                                      \
                        RXVM_PROFILE_CALL_DIRECT_BYTECODE, explicit_called__,  \
                        (ARITY_), RXVM_PROFILE_FRAME_NONE_FAILED,               \
                        RXVM_PROFILE_CALL_FRAME_FAILED, current_frame,          \
                        current_module->module_number, VM_CANONICAL_INDEX(pc),  \
                        0, 0);                                                  \
                SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Unable to allocate stack frame"); \
                DISPATCH;                                                       \
            }                                                                   \
            RXVM_INSTRUMENTATION_CALL(                                          \
                    RXVM_PROFILE_CALL_DIRECT_BYTECODE, explicit_called__,      \
                    temp_frame->number_args,                                   \
                    RXVM_PROFILE_FRAME_LAST_ACTIVATION,                        \
                    RXVM_PROFILE_CALL_SUCCESS, current_frame,                  \
                    current_module->module_number, VM_CANONICAL_INDEX(pc),      \
                    0, 0);                                                      \
            VM_ACTIVATE_FRAME(temp_frame, RXVM_TRANSITION_CALL);                \
            VM_SELECT_INDEX(explicit_called__->start, RXVM_TRANSITION_CALL);    \
            explicit_j__ = current_frame->procedure->binarySpace->globals +    \
                           current_frame->procedure->locals + 1;                \
            for (explicit_i__ = 0; explicit_i__ < (size_t)(ARITY_);            \
                 explicit_i__++, explicit_j__++) {                             \
                current_frame->baselocals[explicit_j__] =                      \
                        explicit_args__[explicit_i__];                         \
                current_locals[explicit_j__] =                                 \
                        current_frame->baselocals[explicit_j__];               \
            }                                                                   \
        } while (0)


RXVM_HANDLER(CALL1_REG_FUNC_REG, VM_ADVANCE(3);
            RXVM_FIXED_CALL_BODY(1);
            DISPATCH;


)

RXVM_HANDLER(CALL2_REG_FUNC_REG_REG, VM_ADVANCE(4);
            RXVM_FIXED_CALL_BODY(2);
            DISPATCH;


)

RXVM_HANDLER(CALL3_REG_FUNC_REG_REG_REG, VM_ADVANCE(5);
            RXVM_FIXED_CALL_BODY(3);
            DISPATCH;


)

RXVM_HANDLER(CALL4_REG_FUNC_REG_REG_REG_REG, VM_ADVANCE(6);
            RXVM_FIXED_CALL_BODY(4);
            DISPATCH;


)
#undef RXVM_FIXED_CALL_BODY

RXVM_HANDLER(ATTRSETI_REG_INT_REG, VM_ADVANCE(3);
            if (INT_OP(2) < 1 || (uintmax_t)INT_OP(2) > (uintmax_t)REG_OP(1)->num_attributes) {
                RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                              "Attribute index out of range");
            }
            REG_OP(1)->attributes[(size_t)INT_OP(2) - 1u]->int_value = REG_OP(3)->int_value;
            DISPATCH;


)



RXVM_HANDLER(PARSEPLAN_REG_REG_STRING, VM_ADVANCE(3);
            {
                rxvm_parse_diagnostic parse_result__ = rxvm_parse_plan_execute(op1R, op2R, op3S);
                if (parse_result__.signal != RXSIGNAL_NONE) {
                    SET_SIGNAL_MSG(parse_result__.signal, parse_result__.message);
                }
            }
            DISPATCH;

)

















































RXVM_HANDLER(ATTRGETI_REG_INT_REG, VM_ADVANCE(3);
    {
        rxinteger index = INT_OP(2);
        value *object = REG_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        rxinteger source = selected->int_value;
        REG_OP(1)->int_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRGETI_REG_REG_REG, VM_ADVANCE(3);
    {
        rxinteger index = REG_OP(2)->int_value;
        value *object = REG_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        rxinteger source = selected->int_value;
        REG_OP(1)->int_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRGETF_REG_INT_REG, VM_ADVANCE(3);
    {
        rxinteger index = INT_OP(2);
        value *object = REG_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        double source = selected->float_value;
        REG_OP(1)->float_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRGETF_REG_REG_REG, VM_ADVANCE(3);
    {
        rxinteger index = REG_OP(2)->int_value;
        value *object = REG_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        double source = selected->float_value;
        REG_OP(1)->float_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRGETS_REG_INT_REG, VM_ADVANCE(3);
    {
        rxinteger index = INT_OP(2);
        value *object = REG_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        copy_string_component(REG_OP(1), selected);
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRGETS_REG_REG_REG, VM_ADVANCE(3);
    {
        rxinteger index = REG_OP(2)->int_value;
        value *object = REG_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        copy_string_component(REG_OP(1), selected);
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETI_REG_REG_REG, VM_ADVANCE(3);
    {
        rxinteger index = REG_OP(2)->int_value;
        value *object = REG_OP(1);
        rxinteger source = REG_OP(3)->int_value;
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        selected->int_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETI_REG_INT_INT, VM_ADVANCE(3);
    {
        rxinteger index = INT_OP(2);
        value *object = REG_OP(1);
        rxinteger source = INT_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        selected->int_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETI_REG_REG_INT, VM_ADVANCE(3);
    {
        rxinteger index = REG_OP(2)->int_value;
        value *object = REG_OP(1);
        rxinteger source = INT_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        selected->int_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETF_REG_INT_REG, VM_ADVANCE(3);
    {
        rxinteger index = INT_OP(2);
        value *object = REG_OP(1);
        double source = REG_OP(3)->float_value;
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        selected->float_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETF_REG_REG_REG, VM_ADVANCE(3);
    {
        rxinteger index = REG_OP(2)->int_value;
        value *object = REG_OP(1);
        double source = REG_OP(3)->float_value;
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        selected->float_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETF_REG_INT_FLOAT, VM_ADVANCE(3);
    {
        rxinteger index = INT_OP(2);
        value *object = REG_OP(1);
        double source = FLOAT_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        selected->float_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETF_REG_REG_FLOAT, VM_ADVANCE(3);
    {
        rxinteger index = REG_OP(2)->int_value;
        value *object = REG_OP(1);
        double source = FLOAT_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        selected->float_value = source;
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETS_REG_INT_REG, VM_ADVANCE(3);
    {
        rxinteger index = INT_OP(2);
        value *object = REG_OP(1);
        const value *source = REG_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        copy_string_component(selected, source);
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETS_REG_REG_REG, VM_ADVANCE(3);
    {
        rxinteger index = REG_OP(2)->int_value;
        value *object = REG_OP(1);
        const value *source = REG_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        copy_string_component(selected, source);
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETS_REG_INT_STRING, VM_ADVANCE(3);
    {
        rxinteger index = INT_OP(2);
        value *object = REG_OP(1);
        const string_constant *source = CONSTSTRING_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        copy_const_string_component(selected, source);
    }
    DISPATCH;
)

RXVM_HANDLER(ATTRSETS_REG_REG_STRING, VM_ADVANCE(3);
    {
        rxinteger index = REG_OP(2)->int_value;
        value *object = REG_OP(1);
        const string_constant *source = CONSTSTRING_OP(3);
        value *selected;
        if (index < 1 || (uint64_t)index > object->num_attributes) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Attribute index out of range");
        }
        selected = object->attributes[(size_t)index - 1u];
        copy_const_string_component(selected, source);
    }
    DISPATCH;
)
