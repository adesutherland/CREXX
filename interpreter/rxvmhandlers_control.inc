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

/* Control-flow RXAS handler definitions; body text is compiled by RXVM_HANDLER. */
RXVM_HANDLER(BPON, VM_ADVANCE(0);
            DEBUG("TRACE - BPON\n");
            rxvm_signal_pending_or(&pending_interrupts,
                                   rxsignal_mask(RXSIGNAL_BREAKPOINT));
            DISPATCH;

        /* Enable Breakpoints with op1 handler */

)

RXVM_HANDLER(BPON_FUNC, VM_ADVANCE(1);
            {
                proc_runtime *signal_function = PROC_OP(1);
                if (!rxsignal_valid_handler(signal_function)) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS,
                                                  "Invalid signal handler target");
                }
                DEBUG("TRACE - BPON %s()\n", signal_function->name);
                if (!rxsignal_ensure_private_interrupt_table(current_frame))
                    RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                current_frame->interrupt_table[RXSIGNAL_BREAKPOINT-1].response = RXSIGNAL_RESPONSE_CALL;
                current_frame->interrupt_table[RXSIGNAL_BREAKPOINT-1].function = signal_function;
                current_frame->interrupt_table[RXSIGNAL_BREAKPOINT-1].jump = 0;
                current_frame->interrupt_table[RXSIGNAL_BREAKPOINT-1].frame = 0;
                current_frame->interrupt_table[RXSIGNAL_BREAKPOINT-1].value_register = 0;
                current_frame->interrupt_table[RXSIGNAL_BREAKPOINT-1].stack_marker = 0;
                rxvm_signal_pending_or(&pending_interrupts,
                                       rxsignal_mask(RXSIGNAL_BREAKPOINT));
            }
            DISPATCH;

        /* Disable Breakpoints */

)

RXVM_HANDLER(BPOFF, VM_ADVANCE(0);
            DEBUG("TRACE - BPOFF\n");
            rxvm_signal_pending_and(&pending_interrupts,
                                    ~rxsignal_mask(RXSIGNAL_BREAKPOINT));
            DISPATCH;

        /* Set Signal op1 Handle to Ignore */

)

RXVM_HANDLER(SIGIGNORE_STRING, VM_ADVANCE(1);
            DEBUG("TRACE - SIGIGNORE \"%.*s\"\n", (int) op1S->string_len, op1S->string);
            {
                size_t sig = rxsignal_operand_code(op1S->string, op1S->string_len);
                if (sig == RXSIGNAL_MAX || sig == RXSIGNAL_KILL) { // KILL cannot be masked
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                }
                else {
                    if (!rxsignal_ensure_private_interrupt_table(current_frame))
                        RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                    if (ignore_interrupt((int)sig) != 0)
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to install native signal mode");
                    current_frame->interrupt_table[sig-1].response = RXSIGNAL_RESPONSE_IGNORE;
                    current_frame->interrupt_table[sig-1].function = 0;
                    current_frame->interrupt_table[sig-1].jump = 0;
                    current_frame->interrupt_table[sig-1].frame = 0;
                    current_frame->interrupt_table[sig-1].value_register = 0;
                    current_frame->interrupt_table[sig-1].stack_marker = 0;
                }
            }
            DISPATCH;

        /* Set Signal op1 Handle to Halt */

)

RXVM_HANDLER(SIGHALT_STRING, VM_ADVANCE(1);
            DEBUG("TRACE - SIGHALT \"%.*s\"\n", (int) op1S->string_len, op1S->string);
            {
                size_t sig = rxsignal_operand_code(op1S->string, op1S->string_len);
                if (sig == RXSIGNAL_MAX) { // Kill can be set to halt
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                }
                else {
                    if (!rxsignal_ensure_private_interrupt_table(current_frame))
                        RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                    if (enable_interrupt((int)sig) != 0)
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to install native signal mode");
                    current_frame->interrupt_table[sig-1].response = RXSIGNAL_RESPONSE_HALT;
                    current_frame->interrupt_table[sig-1].function = 0;
                    current_frame->interrupt_table[sig-1].jump = 0;
                    current_frame->interrupt_table[sig-1].frame = 0;
                    current_frame->interrupt_table[sig-1].value_register = 0;
                    current_frame->interrupt_table[sig-1].stack_marker = 0;
                }
            }
            DISPATCH;

        /* Set Signal op1 Handle to Silent Halt */

)

RXVM_HANDLER(SIGSHALT_STRING, VM_ADVANCE(1);
            DEBUG("TRACE - SIGSHALT \"%.*s\"\n", (int) op1S->string_len, op1S->string);
            {
                size_t sig = rxsignal_operand_code(op1S->string, op1S->string_len);
                if (sig == RXSIGNAL_MAX) { // KILL can be set to silent halt
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                }
                else {
                    if (!rxsignal_ensure_private_interrupt_table(current_frame))
                        RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                    if (enable_interrupt((int)sig) != 0)
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to install native signal mode");
                    current_frame->interrupt_table[sig-1].response = RXSIGNAL_RESPONSE_SILENT_HALT;
                    current_frame->interrupt_table[sig-1].function = 0;
                    current_frame->interrupt_table[sig-1].jump = 0;
                    current_frame->interrupt_table[sig-1].frame = 0;
                    current_frame->interrupt_table[sig-1].value_register = 0;
                    current_frame->interrupt_table[sig-1].stack_marker = 0;
                }
            }
            DISPATCH;

        /* Set Signal op2 Handle to Branch to op1 */

)

RXVM_HANDLER(SIGBR_ID_STRING, VM_ADVANCE(2);
            DEBUG("TRACE - SIGBR 0x%x,\"%.*s\"\n", (unsigned int)REG_IDX(1), (int)op2S->string_len, op2S->string);
            {
                size_t sig = rxsignal_operand_code(op2S->string, op2S->string_len);
                if (sig == RXSIGNAL_MAX || sig == RXSIGNAL_KILL) { // KILL cannot be masked
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                }
                else {
                    if (!runtime_procedure_contains(current_module, current_frame->procedure, REG_IDX(1)))
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS, "Invalid signal branch target");
                    if (!rxsignal_ensure_private_interrupt_table(current_frame))
                        RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                    if (enable_interrupt((int)sig) != 0)
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to install native signal mode");
                    current_frame->interrupt_table[sig-1].response = RXSIGNAL_RESPONSE_BRANCH;
                    current_frame->interrupt_table[sig-1].jump = REG_IDX(1);
                    current_frame->interrupt_table[sig-1].function = 0;
                    current_frame->interrupt_table[sig-1].frame = current_frame;
                    current_frame->interrupt_table[sig-1].value_register = 0;
                    current_frame->interrupt_table[sig-1].stack_marker = current_frame->interrupt_stack;
                }
            }
            DISPATCH;

        /* Set Signal op3 Handle to Branch to op1 and bind a .signal object to op2 */

)

RXVM_HANDLER(SIGCATCH_ID_REG_STRING, VM_ADVANCE(3);
            DEBUG("TRACE - SIGBRV 0x%x,R%d,\"%.*s\"\n", (unsigned int)REG_IDX(1), (int)REG_IDX(2), (int)op3S->string_len, op3S->string);
            {
                size_t sig = rxsignal_operand_code(op3S->string, op3S->string_len);
                if (sig == RXSIGNAL_MAX || sig == RXSIGNAL_KILL) { // KILL cannot be masked
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                }
                else {
                    if (!runtime_procedure_contains(current_module, current_frame->procedure, REG_IDX(1)))
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS, "Invalid signal branch target");
                    if (REG_IDX(2) >= current_frame->number_locals)
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS, "Invalid signal destination register");
                    if (!rxsignal_ensure_private_interrupt_table(current_frame))
                        RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                    if (enable_interrupt((int)sig) != 0)
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to install native signal mode");
                    current_frame->interrupt_table[sig-1].response = RXSIGNAL_RESPONSE_BRANCH_VALUE;
                    current_frame->interrupt_table[sig-1].jump = REG_IDX(1);
                    current_frame->interrupt_table[sig-1].function = 0;
                    current_frame->interrupt_table[sig-1].frame = current_frame;
                    current_frame->interrupt_table[sig-1].value_register = REG_IDX(2);
                    current_frame->interrupt_table[sig-1].stack_marker = current_frame->interrupt_stack;
                }
            }
            DISPATCH;

        /* Set Signal op2 Handle to Call op1 */

)

RXVM_HANDLER(SIGCALL_FUNC_STRING, VM_ADVANCE(2);
            {
                proc_runtime *signal_function = PROC_OP(1);
                if (!rxsignal_valid_handler(signal_function)) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS,
                                                  "Invalid signal handler target");
                }
                DEBUG("TRACE - SIGCALL %s(),\"%.*s\"\n", signal_function->name, (int)op2S->string_len, op2S->string);

                size_t sig = rxsignal_operand_code(op2S->string, op2S->string_len);
                if (sig == RXSIGNAL_MAX || sig == RXSIGNAL_KILL) { // KILL cannot be masked
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                }
                else {
                    if (!rxsignal_ensure_private_interrupt_table(current_frame))
                        RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                    if (enable_interrupt((int)sig) != 0)
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to install native signal mode");
                    current_frame->interrupt_table[sig-1].response = RXSIGNAL_RESPONSE_CALL;
                    current_frame->interrupt_table[sig-1].function = signal_function;
                    current_frame->interrupt_table[sig-1].jump = 0;
                    current_frame->interrupt_table[sig-1].frame = 0;
                    current_frame->interrupt_table[sig-1].value_register = 0;
                    current_frame->interrupt_table[sig-1].stack_marker = 0;
                }
            }
            DISPATCH;

        /* Set Signal op2 Handle to action-aware Call op1 */

)

RXVM_HANDLER(SIGTRAP_FUNC_STRING, VM_ADVANCE(2);
            {
                proc_runtime *signal_function = PROC_OP(1);
                if (!rxsignal_valid_handler(signal_function)) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS,
                                                  "Invalid signal handler target");
                }
                DEBUG("TRACE - SIGCALLA %s(),\"%.*s\"\n", signal_function->name, (int)op2S->string_len, op2S->string);

                size_t sig = rxsignal_operand_code(op2S->string, op2S->string_len);
                if (sig == RXSIGNAL_MAX || sig == RXSIGNAL_KILL) { // KILL cannot be masked
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                }
                else {
                    if (!rxsignal_ensure_private_interrupt_table(current_frame))
                        RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                    if (enable_interrupt((int)sig) != 0)
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to install native signal mode");
                    current_frame->interrupt_table[sig-1].response = RXSIGNAL_RESPONSE_CALL_ACTION;
                    current_frame->interrupt_table[sig-1].function = signal_function;
                    current_frame->interrupt_table[sig-1].jump = 0;
                    current_frame->interrupt_table[sig-1].frame = 0;
                    current_frame->interrupt_table[sig-1].value_register = 0;
                    current_frame->interrupt_table[sig-1].stack_marker = 0;
                }
            }
            DISPATCH;

        /* Set Signal op3 Handle to Call op2 returning to op1 */

)

RXVM_HANDLER(SIGCALLBR_ID_FUNC_STRING, VM_ADVANCE(3);
            {
                proc_runtime *signal_function = PROC_OP(2);
                if (!rxsignal_valid_handler(signal_function)) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS,
                                                  "Invalid signal handler target");
                }
                DEBUG("TRACE - SIGCALLBR 0x%x,%s(),\"%.*s\"\n", (unsigned int)REG_IDX(1), signal_function->name, (int)op3S->string_len, op3S->string);
                size_t sig = rxsignal_operand_code(op3S->string, op3S->string_len);
                if (sig == RXSIGNAL_MAX || sig == RXSIGNAL_KILL) { // KILL cannot be masked
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                }
                else {
                    if (!runtime_procedure_contains(current_module, current_frame->procedure, REG_IDX(1)))
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS, "Invalid signal branch target");
                    if (!rxsignal_ensure_private_interrupt_table(current_frame))
                        RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                    if (enable_interrupt((int)sig) != 0)
                        RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to install native signal mode");
                    current_frame->interrupt_table[sig-1].response = RXSIGNAL_RESPONSE_CALL_BRANCH;
                    current_frame->interrupt_table[sig-1].function = signal_function;
                    current_frame->interrupt_table[sig-1].jump = REG_IDX(1);
                    current_frame->interrupt_table[sig-1].frame = current_frame;
                    current_frame->interrupt_table[sig-1].value_register = 0;
                    current_frame->interrupt_table[sig-1].stack_marker = current_frame->interrupt_stack;
                }
            }
            DISPATCH;

        /* Push current Signal op1 handler on the current frame handler stack */

)

/* Reserved dispatch sentinel; source/codec validation rejects opcode 502. */
RXVM_HANDLER(SIGPUSH_STRING, VM_ADVANCE(1);
            DEBUG("TRACE - SIGPUSH \"%.*s\"\n", (int)op1S->string_len, op1S->string);
            {
                size_t sig = rxsignal_operand_code(op1S->string, op1S->string_len);
                if (sig == RXSIGNAL_MAX || sig == RXSIGNAL_KILL) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                } else {
                    if (!rxsignal_push_handler(current_frame, (unsigned char)sig))
                        RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                }
            }
            DISPATCH;

        /* Pop and restore current Signal op1 handler from the current frame handler stack */

)

RXVM_HANDLER(SIGPOP_STRING, VM_ADVANCE(1);
            DEBUG("TRACE - SIGPOP \"%.*s\"\n", (int)op1S->string_len, op1S->string);
            {
                size_t sig = rxsignal_operand_code(op1S->string, op1S->string_len);
                rxsignal_pop_result pop_result = RXSIGNAL_POP_NOT_FOUND;
                if (sig != RXSIGNAL_MAX && sig != RXSIGNAL_KILL)
                    pop_result = rxsignal_pop_handler(current_frame, (unsigned char)sig);
                if (pop_result == RXSIGNAL_POP_NO_MEMORY) RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                if (pop_result == RXSIGNAL_POP_NATIVE_ERROR)
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to restore native signal mode");
                if (sig == RXSIGNAL_MAX || sig == RXSIGNAL_KILL ||
                    pop_result == RXSIGNAL_POP_NOT_FOUND) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                }
            }
            DISPATCH;

)

/* Trappable signals occupy bits 1..30 (signal codes 2..31); bit 0 (RXSIGNAL_KILL)
 * and bits >= 31 (plus empty/negative masks) are rejected as terminal instruction errors. */
RXVM_HANDLER(SIGPUSHM_INT, VM_ADVANCE(1);
            DEBUG("TRACE - SIGPUSHM 0x%llx\n", (unsigned long long)op1I);
            {
                rxinteger raw_mask = op1I;
                uint32_t mask;
                unsigned char sig;
                if (raw_mask <= 0 || ((uint64_t)raw_mask & ~UINT64_C(0x7FFFFFFE)) != 0u) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE,
                                                  "Invalid or untrappable signal bitmask");
                }
                mask = (uint32_t)raw_mask;
                for (sig = 2; sig < RXSIGNAL_MAX; ++sig) {
                    if (mask & ((uint32_t)1u << (sig - 1u))) {
                        if (!rxsignal_push_handler(current_frame, sig))
                            RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                    }
                }
            }
            DISPATCH;

)

RXVM_HANDLER(SIGCATCHM_ID_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - SIGCATCHM 0x%x,R%d,0x%llx\n", (unsigned int)REG_IDX(1), (int)REG_IDX(2), (unsigned long long)op3I);
            {
                rxinteger raw_mask = op3I;
                uint32_t mask;
                unsigned char sig;
                if (raw_mask <= 0 || ((uint64_t)raw_mask & ~UINT64_C(0x7FFFFFFE)) != 0u) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE,
                                                  "Invalid or untrappable signal bitmask");
                }
                if (!runtime_procedure_contains(current_module, current_frame->procedure, REG_IDX(1)))
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS, "Invalid signal branch target");
                if (REG_IDX(2) >= current_frame->number_locals)
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS, "Invalid signal destination register");
                if (!rxsignal_ensure_private_interrupt_table(current_frame))
                    RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                mask = (uint32_t)raw_mask;
                for (sig = 2; sig < RXSIGNAL_MAX; ++sig) {
                    if (mask & ((uint32_t)1u << (sig - 1u))) {
                        if (enable_interrupt((int)sig) != 0)
                            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to install native signal mode");
                        current_frame->interrupt_table[sig - 1u].response = RXSIGNAL_RESPONSE_BRANCH_VALUE;
                        current_frame->interrupt_table[sig - 1u].jump = REG_IDX(1);
                        current_frame->interrupt_table[sig - 1u].function = 0;
                        current_frame->interrupt_table[sig - 1u].frame = current_frame;
                        current_frame->interrupt_table[sig - 1u].value_register = REG_IDX(2);
                        current_frame->interrupt_table[sig - 1u].stack_marker = current_frame->interrupt_stack;
                    }
                }
            }
            DISPATCH;

)

RXVM_HANDLER(SIGPOPM_INT, VM_ADVANCE(1);
            DEBUG("TRACE - SIGPOPM 0x%llx\n", (unsigned long long)op1I);
            {
                rxinteger raw_mask = op1I;
                uint32_t mask;
                unsigned char sig;
                if (raw_mask <= 0 || ((uint64_t)raw_mask & ~UINT64_C(0x7FFFFFFE)) != 0u) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE,
                                                  "Invalid or untrappable signal bitmask");
                }
                mask = (uint32_t)raw_mask;
                for (sig = RXSIGNAL_MAX - 1; sig >= 2; --sig) {
                    if (mask & ((uint32_t)1u << (sig - 1u))) {
                        rxsignal_pop_result pop_result = rxsignal_pop_handler(current_frame, sig);
                        if (pop_result == RXSIGNAL_POP_NO_MEMORY) RXVM_HANDLER_INTERRUPT_TABLE_OOM();
                        if (pop_result == RXSIGNAL_POP_NATIVE_ERROR)
                            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "Unable to restore native signal mode");
                        if (pop_result == RXSIGNAL_POP_NOT_FOUND)
                            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE,
                                                          "Invalid signal instruction bitmask or missing save");
                    }
                }
            }
            DISPATCH;

)

RXVM_HANDLER(FIBERFORK_REG_REG_INT_REG,
            if (context->auto_subcall_depth != 0u) RXVM_HANDLER_FINISH();
            VM_ADVANCE(4);
            DEBUG("TRACE - FIBERFORK(REPLY) R%zu,R%zu,%d,R%zu\n", REG_IDX(1), REG_IDX(2), (int)op3I, REG_IDX(4));
            {
                stack_frame *target_frame__ = current_frame;
                size_t next_pc_idx__ = VM_CANONICAL_INDEX(next_pc);
                const char *err_msg__ = 0;
                int ferr__ = rxvm_fiber_fork_reply(context, &target_frame__, next_pc_idx__,
                                                   REG_IDX(1), REG_IDX(2), op3I, op4R,
                                                   &next_pc_idx__, &err_msg__);
                if (target_frame__ != current_frame) {
                    VM_ACTIVATE_FRAME(target_frame__, RXVM_TRANSITION_BRANCH);
                    rxvm_restore_frame_numeric_context(current_frame);
                }
                VM_SELECT_INDEX(next_pc_idx__, RXVM_TRANSITION_BRANCH);
                if (ferr__ != 0) SET_SIGNAL_MSG(ferr__, err_msg__ ? err_msg__ : "FIBERFORK REPLY failed");
            }
            DISPATCH;

)

RXVM_HANDLER(FIBERFORK_REG_REG_PROC_REG,
            if (context->auto_subcall_depth != 0u) RXVM_HANDLER_FINISH();
            VM_ADVANCE(4);
            {
                proc_runtime *entry_proc__ = PROC_OP(3);
                const char *err_msg__ = 0;
                DEBUG("TRACE - FIBERFORK(SPAWN) R%zu,R%zu,%s(),R%zu\n",
                      REG_IDX(1), REG_IDX(2),
                      entry_proc__ && entry_proc__->name ? entry_proc__->name : "<null>",
                      REG_IDX(4));
                if (entry_proc__ && entry_proc__->binarySpace &&
                    context->initialized_module_count != context->num_modules &&
                    rxvm_ensure_callee_initialized(context, current_module, entry_proc__) != 0) {
                    set_int(op1R, RXVM_FIBER_ERR_INVALID_MODE);
                    SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Module initialization failed");
                    DISPATCH;
                }
                int ferr__ = rxvm_fiber_fork_spawn(context, current_frame, entry_proc__,
                                                   op4R, op1R, op2R, &err_msg__);
                if (ferr__ != 0) SET_SIGNAL_MSG(ferr__, err_msg__ ? err_msg__ : "FIBERFORK SPAWN failed");
            }
            DISPATCH;

)

RXVM_HANDLER(FIBERPARK_REG_REG_REG,
            if (context->auto_subcall_depth != 0u) RXVM_HANDLER_FINISH();
            VM_ADVANCE(3);
            DEBUG("TRACE - FIBERPARK R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            {
                stack_frame *target_frame__ = current_frame;
                size_t next_pc_idx__ = VM_CANONICAL_INDEX(next_pc);
                const char *err_msg__ = 0;
                int ferr__ = rxvm_fiber_park(context, &target_frame__, next_pc_idx__,
                                             REG_IDX(1), op2RI, op3RI,
                                             &next_pc_idx__, &err_msg__);
                if (target_frame__ != current_frame) {
                    VM_ACTIVATE_FRAME(target_frame__, RXVM_TRANSITION_BRANCH);
                    rxvm_restore_frame_numeric_context(current_frame);
                }
                VM_SELECT_INDEX(next_pc_idx__, RXVM_TRANSITION_BRANCH);
                if (ferr__ != 0) SET_SIGNAL_MSG(ferr__, err_msg__ ? err_msg__ : "FIBERPARK failed");
            }
            DISPATCH;

)

RXVM_HANDLER(FIBERYIELD_REG_REG,
            if (context->auto_subcall_depth != 0u) RXVM_HANDLER_FINISH();
            VM_ADVANCE(2);
            DEBUG("TRACE - FIBERYIELD R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                stack_frame *target_frame__ = current_frame;
                size_t next_pc_idx__ = VM_CANONICAL_INDEX(next_pc);
                rxinteger wake_tag__ = op2RI;
                const char *err_msg__ = 0;
                int ferr__ = rxvm_fiber_yield(context, &target_frame__, next_pc_idx__,
                                              op1R, wake_tag__,
                                              &next_pc_idx__, &err_msg__);
                if (target_frame__ != current_frame) {
                    VM_ACTIVATE_FRAME(target_frame__, RXVM_TRANSITION_BRANCH);
                    rxvm_restore_frame_numeric_context(current_frame);
                }
                VM_SELECT_INDEX(next_pc_idx__, RXVM_TRANSITION_BRANCH);
                if (ferr__ != 0) SET_SIGNAL_MSG(ferr__, err_msg__ ? err_msg__ : "FIBERYIELD failed");
            }
            DISPATCH;

        /* RXSIGNAL_STRING Signal type op1 */

)

RXVM_HANDLER(SIGNAL_REG, VM_ADVANCE(1);
            DEBUG("TRACE - SIGNAL R%d\n", (int)REG_IDX(1));
            SET_SIGNAL_FROM_NAME(rxvm_str_ptr(op1R), rxvm_str_len(op1R));
            DISPATCH;

        /* SIGNALT_STRING_REG Signal type op1 if op2 true */

)

RXVM_HANDLER(SIGNALT_STRING_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SIGNALT \"%.*s\",R%d\n", (int)op1S->string_len, op1S->string, (int)REG_IDX(2));
            if (op2RI) {
                SET_SIGNAL_FROM_NAME(op1S->string, op1S->string_len);
            }
            DISPATCH;

        /* SIGNALF_STRING_REG Signal type op1 if op2 true */

)

RXVM_HANDLER(SIGNAL_STRING_STRING, VM_ADVANCE(2);
            DEBUG("TRACE - SIGNAL \"%.*s\",\"%.*s\"\n", (int)op1S->string_len, op1S->string, (int)op2S->string_len, op2S->string);
            SET_SIGNAL_MSG_FROM_NAME(op1S->string, op1S->string_len, op2S->string);
            DISPATCH;

        /* SIGNAL_STRING_REG Signal type op1 (payload op2) */

)

RXVM_HANDLER(SIGNAL_STRING_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SIGNAL \"%.*s\",R%d\n", (int)op1S->string_len, op1S->string, (int)REG_IDX(2));
            SET_SIGNAL_PAYLOAD_FROM_NAME(op1S->string, op1S->string_len, op2R);
            DISPATCH;

        /* Raise with the source location carried by a bound runtime signal. */

)

RXVM_HANDLER(SIGRAISEAT_STRING_REG_REG, VM_ADVANCE(3);
            {
                rxinteger source_module;
                rxinteger source_address;
                unsigned char signal_name = rxsignal_operand_code(op1S->string, op1S->string_len);
                if (signal_name == RXSIGNAL_MAX) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_SIGNAL_CODE, "Invalid signal instruction name or missing save");
                } else if (!rxsignal_runtime_origin(op3R, &source_module,
                                                    &source_address)) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_INVALID_ARGUMENTS, "Invalid SIGRAISEAT event");
                } else {
                    value diagnostic = {0};
                    /* Retain before copying the payload: both operands can
                     * alias, including the handler's destination register. */
                    rxvm_signal_diagnostic_copy(&diagnostic, rxvm_attr_at(op3R, 4));
                    if (!diagnostic_has_owner(&diagnostic))
                        diagnostic_mark(&diagnostic, &diagnostic_empty_ops);
                    SET_SIGNAL_PAYLOAD(signal_name, op2R);
                    rxvm_signal_diagnostic_copy(&diagnostic_owners[signal_name], &diagnostic);
                    diagnostic_seeded[signal_name] = 1;
                    clear_value(&diagnostic);
                    last_interrupted_module[signal_name] = source_module;
                    last_interrupted_address[signal_name] = source_address;
                    origin_override[signal_name] = 1;
                }
            }
            DISPATCH;

        /* SIGNAL_REG_REG Signal type op1 (payload op2) */

)

RXVM_HANDLER(SIGNAL_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SIGNAL R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2));
            SET_SIGNAL_PAYLOAD_FROM_NAME(rxvm_str_ptr(op1R), rxvm_str_len(op1R), op2R);
            DISPATCH;

        /* SIGNALT_STRING_STRING_REG Signal type op1 (message op2) if op3 true */

)

RXVM_HANDLER(SIGNALT_STRING_STRING_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SIGNALT \"%.*s\",\"%.*s\",R%d\n", (int)op1S->string_len, op1S->string, (int)op2S->string_len, op2S->string, (int)REG_IDX(2));
            if (op3RI) {
                SET_SIGNAL_MSG_FROM_NAME(op1S->string, op1S->string_len, op2S->string);
            }
            DISPATCH;

        /* SIGNALF_STRING_STRING_REG Signal type op1 (message op2) if op3 true */

)

#ifdef CREXX_VM_NO_REFLECTION
/* Preserve exact RXAS 1.0 reflection opcode identities & operand widths; signal NOT_IMPLEMENTED on execution. */
RXVM_HANDLER(METALOADMODULE_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METALOADINST_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METALOADEDMODULES_REG, VM_ADVANCE(1);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METALOADEDPROCS_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METADECODEINST_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METALOADIOPERAND_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METALOADFOPERAND_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METALOADSOPERAND_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METALOADPOPERAND_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METALOADDATA_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(METALOADCALLERADDR_REG, VM_ADVANCE(1);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "Reflection instructions are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(METALOADMODULE_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - METALOADMODULE R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2));
            {
                rxinteger loaded;
                null_terminate_string_buffer(op2R);
                /* Load the module */
                loaded = rxldmod(context, (char *)rxvm_str_ptr(op2R));
                set_int(op1R, loaded);
                if (loaded > 0) {
                    /* Resolve canonical operands before copying the execution image. */
                    rxvm_link(context);
                    /* If successfully loaded, prepare execution state inside run(). */
                    int mod;
                    DEBUG("Preparing execution images\n");
                    for (mod = 0; mod < loaded; mod++) {
                        module *loaded_module = context->modules[mod];
                        VM_PREPARE_EXECUTION_IMAGE(loaded_module);
                    }
                    /* LOADMODULE is the source-level publication boundary:
                     * do not report success until every newly loaded module
                     * has completed its once-only initialization. */
                    if (rxvm_initialize(context) != 0) {
                        set_int(op1R, -1);
                    }
                    RXVM_INSTRUMENTATION_MODULES_CHANGED(context);
                }
            }
            DISPATCH;

            /* Load Instruction Code (op1 = (inst)op2[op3]) */

)

RXVM_HANDLER(METALOADINST_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - METALOADINST R%d,R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2), (int) REG_IDX(3));
            {
                bin_code inst = context->modules[rxvm_get_int(op2R) - 1]->segment.binary[rxvm_get_int(op3R)];
                set_int(op1R, inst.instruction.opcode);
            }
            DISPATCH;

            /* Loaded Modules (op1=array loaded modules) */

)

RXVM_HANDLER(METALOADEDMODULES_REG, VM_ADVANCE(1);
            DEBUG("TRACE - METALOADEDMODULES R%d\n", (int) REG_IDX(1));
            /* op1R will become an array of module names */
            value_zero(op1R);
            set_num_attributes(op1R, context->num_modules);
            for (mod_index = 0; mod_index < context->num_modules; mod_index++) {
                set_null_string(rxvm_attr_at(op1R, mod_index), context->modules[mod_index]->name);
            }
            DISPATCH;

        /* Loaded Exposed Procedures (op1 = array procedures in module op2) */

)

RXVM_HANDLER(METALOADEDPROCS_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - METALOADEDPROCS R%d\n", (int) REG_IDX(1));
            {
                chameleon_constant *c_entry;
                proc_constant *p_entry;
                int i;
                size_t entries;
                value *entry;

                /* Module to be listed */
                size_t mod = (size_t)rxvm_get_int(op2R) - 1u;

                /* op1R will become an array of procedure names and pointers */
                value_zero(op1R);

                /* How many entries are needed? */
                i = context->modules[mod]->proc_head;
                entries = 0;
                while (i != -1) {
                    c_entry = (chameleon_constant *) (context->modules[mod]->segment.const_pool + i);
                    if (c_entry->type == PROC_CONST) {
                        entries++;
                    }
                    i = ((proc_constant *) c_entry)->next;
                }

                /* Set up array */
                set_num_attributes(op1R, entries);

                /* Populate array */
                i = context->modules[mod]->proc_head;
                entries = 0;
                while (i != -1) {
                    c_entry = (chameleon_constant *) (context->modules[mod]->segment.const_pool + i);
                    if (c_entry->type == PROC_CONST) {
                        /* Exposed Procedure */
                        p_entry = (proc_constant *) c_entry;
                        entry = rxvm_attr_at(op1R, entries);
                        set_num_attributes(entry, 2);
                        set_null_string(rxvm_attr_at(entry, 0), p_entry->name);
                        set_int(rxvm_attr_at(entry, 1),
                                (rxinteger)(uintptr_t) rxvm_get_module_runtime_procedure(context->modules[mod], (size_t)i));
                        entries++;
                    }
                    i = ((proc_constant *) c_entry)->next;
                }
            }
            DISPATCH;

            /* Decode opcode (op1 decoded op2) */

)

RXVM_HANDLER(METADECODEINST_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - METADECODEINST R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2));
            {
                rxinteger op_idx = rxvm_get_int(op2R);
                /*
                 * Preserve the historical seven-attribute object for callers that
                 * read all three legacy type slots, then extend it for wide forms.
                 */
                value_zero(op1R);
                set_num_attributes(op1R, (size_t)4 +
                        (meta_map[op_idx].operands < 3
                             ? 3
                             : meta_map[op_idx].operands));

                /* Populate the object */
                set_int(rxvm_attr_at(op1R, 0), meta_map[op_idx].opcode);
                set_null_string(rxvm_attr_at(op1R, 1), meta_map[op_idx].instruction);
                set_null_string(rxvm_attr_at(op1R, 2), meta_map[op_idx].desc);
                set_int(rxvm_attr_at(op1R, 3), (rxinteger)meta_map[op_idx].operands);
                {
                    size_t operand_index;
                    for (operand_index = 0;
                         operand_index < meta_map[op_idx].operands;
                         operand_index++) {
                        set_int(rxvm_attr_at(op1R, 4 + operand_index),
                                rxop_format_operand_type(meta_map[op_idx].format,
                                                         operand_index));
                    }
                }
            }
            DISPATCH;

            /* Load Integer/Index Operand (op1 = (int)op2[op3]) */

)

RXVM_HANDLER(METALOADIOPERAND_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - METALOADIOPERAND R%d,R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2), (int) REG_IDX(3));
            set_int(op1R, context->modules[rxvm_get_int(op2R) - 1]->segment.binary[rxvm_get_int(op3R)].iconst);
            DISPATCH;

            /* Load Float Operand (op1 = (float)op2[op3]) */

)

RXVM_HANDLER(METALOADFOPERAND_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - METALOADFOPERAND R%d,R%dR%d\n", (int) REG_IDX(1), (int) REG_IDX(2), (int) REG_IDX(3));
            set_float(op1R,
                      FLOAT_CONST_VALUE(context->modules[rxvm_get_int(op2R) - 1]->segment.const_pool,
                                        context->modules[rxvm_get_int(op2R) - 1]->segment.binary[rxvm_get_int(op3R)].index));
            DISPATCH;

            /* Load String Operand (op1 = (string)op2[op3]) */

)

RXVM_HANDLER(METALOADSOPERAND_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - METALOADSOPERAND R%d,R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2), (int) REG_IDX(3));
            set_const_string(op1R,
                             (string_constant *) (
                                     context->modules[rxvm_get_int(op2R) - 1]->segment.const_pool +
                                     context->modules[rxvm_get_int(op2R) - 1]->segment.binary[rxvm_get_int(op3R)].index
                             ));

            DISPATCH;

            /* Load Procedure Operand (op1 = (proc)op2[op3]) */
            /* TODO needs to do more that get the function name - a function object is needed */

)

RXVM_HANDLER(METALOADPOPERAND_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - METALOADPOPERAND R%d,R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2), (int) REG_IDX(3));
            {
                proc_constant
                        *proc =
                        (proc_constant *) (
                                context->modules[rxvm_get_int(op2R) - 1]->segment.const_pool +
                                context->modules[rxvm_get_int(op2R) - 1]->segment.binary[rxvm_get_int(op3R)].index
                        );
                set_null_string(op1R, proc->name);
            }
            DISPATCH;

            /* Load Metadata (op1 = (metadata)op2[op3]) */

)

#define RXVM_META_SET_RECORD_TAG(rec_, tag_id_, nattrs_) \
        do { \
            static const RxGraphTypeRef k_meta_type_refs[15] = { \
                { "", 0u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_source_step", 16u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_trace_event", 16u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_func", 9u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_reg", 8u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_const", 10u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_clear", 10u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_interface", 14u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_implements", 15u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_member", 11u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_inline", 11u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_provider", 13u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_initializer", 16u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_autoload", 13u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u }, \
                { "meta_extends", 12u, 0, 0, 0, RX_GRAPH_NONE, 0u, 0u } \
            }; \
            set_num_attributes((rec_), (nattrs_)); \
            rxvm_value_set_object_type((rec_), &k_meta_type_refs[(tag_id_)]); \
        } while (0)

RXVM_HANDLER(METALOADDATA_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - METALOADDATA R%d,R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2), (int) REG_IDX(3));
            {
                module *metadata_module = context->modules[rxvm_get_int(op2R) - 1];
                rxinteger target_addr = rxvm_get_int(op3R);
                unsigned char *pool = metadata_module->segment.const_pool;
                int i;
                int j;
                size_t x;
                meta_entry *meta = 0;
                int size = 0;
                string_constant *string_entry;

                /* Clear return object */
                value_zero(op1R);

                /* Accelerate only the first-row search. Count/projection keep
                 * canonical same-address order; unavailable indexes fall back. */
                i = rxvm_meta_index_first(metadata_module,
                        rxvm_ensure_module_meta_index(metadata_module), target_addr);
                if (i == -1) {
                    /* No metadata for the address */
                    DISPATCH;
                }
                int start = i;

                /* Count the canonical-order records at this address. */
                size = 0;
                while (i != -1) {
                    meta = (meta_entry *) (pool + i);
                    if ((rxinteger)meta->address == target_addr) {
                        i = meta->next;
                        size++;
                    } else break;
                }
                set_num_attributes(op1R, (size_t)size);

                /* Populate output with the metadata */
                for (j = 0, i = start; j < size; j++, i = ((meta_entry *) (pool + i))->next) {
                    value *rec = rxvm_attr_at(op1R, (size_t)j);
                    value_zero(rec);
                    switch (((meta_entry *) (pool + i))->base.type) {
                        case META_SOURCE_STEP:
                            RXVM_META_SET_RECORD_TAG(rec, 1u, 8);
                            set_int(rxvm_attr_at(rec, 0),
                                    (rxinteger) ((meta_source_step_constant *) (pool + i))->step_id);
                            set_int(rxvm_attr_at(rec, 1),
                                    (rxinteger) ((meta_source_step_constant *) (pool + i))->clause_id);
                            set_int(rxvm_attr_at(rec, 2),
                                    (rxinteger) ((meta_source_step_constant *) (pool + i))->flags);
                            x = (size_t) ((meta_source_step_constant *) (pool + i))->file;
                            set_const_string(rxvm_attr_at(rec, 3), (string_constant *) (pool + x));
                            set_int(rxvm_attr_at(rec, 4),
                                    (rxinteger) ((meta_source_step_constant *) (pool + i))->line);
                            set_int(rxvm_attr_at(rec, 5),
                                    (rxinteger) ((meta_source_step_constant *) (pool + i))->active_start_column);
                            set_int(rxvm_attr_at(rec, 6),
                                    (rxinteger) ((meta_source_step_constant *) (pool + i))->active_end_column);
                            x = (size_t) ((meta_source_step_constant *) (pool + i))->source_line;
                            set_const_string(rxvm_attr_at(rec, 7), (string_constant *) (pool + x));
                            break;
                        case META_TRACE_EVENT:
                            RXVM_META_SET_RECORD_TAG(rec, 2u, 11);
                            set_int(rxvm_attr_at(rec, 0),
                                    (rxinteger) ((meta_trace_event_constant *) (pool + i))->kind);
                            set_int(rxvm_attr_at(rec, 1),
                                    (rxinteger) ((meta_trace_event_constant *) (pool + i))->mode_mask);
                            set_int(rxvm_attr_at(rec, 2),
                                    (rxinteger) ((meta_trace_event_constant *) (pool + i))->value_source);
                            set_int(rxvm_attr_at(rec, 3),
                                    (rxinteger) ((meta_trace_event_constant *) (pool + i))->value_type);
                            set_int(rxvm_attr_at(rec, 4),
                                    (rxinteger) ((meta_trace_event_constant *) (pool + i))->register_type);
                            set_int(rxvm_attr_at(rec, 5),
                                    ((meta_trace_event_constant *) (pool + i))->value_ref == RXBIN_TRACE_REF_NONE ?
                                    (rxinteger)-1 : (rxinteger) ((meta_trace_event_constant *) (pool + i))->value_ref);
                            set_int(rxvm_attr_at(rec, 6),
                                    (rxinteger) ((meta_trace_event_constant *) (pool + i))->source_step_id);
                            set_int(rxvm_attr_at(rec, 7),
                                    (rxinteger) ((meta_trace_event_constant *) (pool + i))->clause_id);
                            set_int(rxvm_attr_at(rec, 8),
                                    (rxinteger) ((meta_trace_event_constant *) (pool + i))->flags);
                            x = (size_t) ((meta_trace_event_constant *) (pool + i))->symbol;
                            if (x == RXBIN_TRACE_REF_NONE) set_null_string(rxvm_attr_at(rec, 9), "");
                            else {
                                string_entry = get_runtime_string_constant(metadata_module, x);
                                if (string_entry) set_const_string(rxvm_attr_at(rec, 9), string_entry);
                                else set_null_string(rxvm_attr_at(rec, 9), "");
                            }
                            x = (size_t) ((meta_trace_event_constant *) (pool + i))->resolved_name;
                            if (x == RXBIN_TRACE_REF_NONE) set_null_string(rxvm_attr_at(rec, 10), "");
                            else {
                                string_entry = get_runtime_string_constant(metadata_module, x);
                                if (string_entry) set_const_string(rxvm_attr_at(rec, 10), string_entry);
                                else set_null_string(rxvm_attr_at(rec, 10), "");
                            }
                            break;
                        case META_FUNC:
                            RXVM_META_SET_RECORD_TAG(rec, 3u, 5);
                            x = (size_t) ((meta_func_constant *) (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0), (string_constant *) (pool + x));
                            x = (size_t) ((meta_func_constant *) (pool + i))->option;
                            set_const_string(rxvm_attr_at(rec, 1), (string_constant *) (pool + x));
                            x = (size_t) ((meta_func_constant *) (pool + i))->type;
                            set_const_string(rxvm_attr_at(rec, 2), (string_constant *) (pool + x));
                            x = (size_t) ((meta_func_constant *) (pool + i))->args;
                            set_const_string(rxvm_attr_at(rec, 3), (string_constant *) (pool + x));
                            set_int(rxvm_attr_at(rec, 4),
                                    (rxinteger) ((meta_func_constant *) (pool + i))->func);
                            break;
                        case META_REG:
                            RXVM_META_SET_RECORD_TAG(rec, 4u, 4);
                            x = (size_t) ((meta_reg_constant *) (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0), (string_constant *) (pool + x));
                            x = (size_t) ((meta_reg_constant *) (pool + i))->option;
                            set_const_string(rxvm_attr_at(rec, 1), (string_constant *) (pool + x));
                            x = (size_t) ((meta_reg_constant *) (pool + i))->type;
                            set_const_string(rxvm_attr_at(rec, 2), (string_constant *) (pool + x));
                            set_int(rxvm_attr_at(rec, 3),
                                    (rxinteger) ((meta_reg_constant *) (pool + i))->reg);
                            break;
                        case META_CONST:
                            RXVM_META_SET_RECORD_TAG(rec, 5u, 4);
                            x = (size_t) ((meta_const_constant *) (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0), (string_constant *) (pool + x));
                            x = (size_t) ((meta_const_constant *) (pool + i))->option;
                            set_const_string(rxvm_attr_at(rec, 1), (string_constant *) (pool + x));
                            x = (size_t) ((meta_const_constant *) (pool + i))->type;
                            set_const_string(rxvm_attr_at(rec, 2), (string_constant *) (pool + x));
                            x = (size_t) ((meta_const_constant *) (pool + i))->constant;
                            set_const_string(rxvm_attr_at(rec, 3), (string_constant *) (pool + x));
                            break;
                        case META_CLEAR:
                            RXVM_META_SET_RECORD_TAG(rec, 6u, 1);
                            x = (size_t) ((meta_clear_constant *) (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0), (string_constant *) (pool + x));
                            break;
                        case META_CLASS:
                            /* TODO: Implement META_CLASS */
                            break;
                        case META_ATTR:
                            /* TODO: Implement META_ATTR */
                            break;
                        case META_INTERFACE:
                            RXVM_META_SET_RECORD_TAG(rec, 7u, 3);
                            x = (size_t) ((meta_interface_constant *) (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0), (string_constant *) (pool + x));
                            x = (size_t) ((meta_interface_constant *) (pool + i))->option;
                            set_const_string(rxvm_attr_at(rec, 1), (string_constant *) (pool + x));
                            x = (size_t) ((meta_interface_constant *) (pool + i))->type;
                            set_const_string(rxvm_attr_at(rec, 2), (string_constant *) (pool + x));
                            break;
                        case META_IMPLEMENTS:
                            RXVM_META_SET_RECORD_TAG(rec, 8u, 2);
                            x = (size_t) ((meta_implements_constant *) (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0), (string_constant *) (pool + x));
                            x = (size_t) ((meta_implements_constant *) (pool + i))->interface_symbol;
                            set_const_string(rxvm_attr_at(rec, 1), (string_constant *) (pool + x));
                            break;
                        case META_MEMBER:
                            RXVM_META_SET_RECORD_TAG(rec, 9u, 5);
                            x = (size_t) ((meta_member_constant *) (pool + i))->owner;
                            set_const_string(rxvm_attr_at(rec, 0), (string_constant *) (pool + x));
                            x = (size_t) ((meta_member_constant *) (pool + i))->kind;
                            set_const_string(rxvm_attr_at(rec, 1), (string_constant *) (pool + x));
                            x = (size_t) ((meta_member_constant *) (pool + i))->member;
                            set_const_string(rxvm_attr_at(rec, 2), (string_constant *) (pool + x));
                            x = (size_t) ((meta_member_constant *) (pool + i))->type;
                            set_const_string(rxvm_attr_at(rec, 3), (string_constant *) (pool + x));
                            x = (size_t) ((meta_member_constant *) (pool + i))->args;
                            set_const_string(rxvm_attr_at(rec, 4), (string_constant *) (pool + x));
                            break;
                        case META_INLINE:
                            RXVM_META_SET_RECORD_TAG(rec, 10u, 2);
                            x = (size_t) ((meta_inline_constant *) (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0), (string_constant *) (pool + x));
                            x = (size_t) ((meta_inline_constant *) (pool + i))->payload;
                            if (((chameleon_constant *) (pool + x))->type == BINARY_CONST) {
                                string_constant *bin_entry = (string_constant *) (pool + x);
                                if (set_binary(rxvm_attr_at(rec, 1),
                                               bin_entry->string, bin_entry->string_len) != 0) {
                                    SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
                                    DISPATCH;
                                }
                            } else {
                                set_const_string(rxvm_attr_at(rec, 1), (string_constant *) (pool + x));
                            }
                            break;
                        case META_TASK_TARGET:
                            /* Compiler/linker relocation metadata is consumed
                             * before execution and has no source reflection. */
                            break;
                        case META_PROVIDER:
                            RXVM_META_SET_RECORD_TAG(rec, 11u, 3);
                            x = (size_t) ((meta_provider_constant *)
                                    (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0),
                                             (string_constant *) (pool + x));
                            x = (size_t) ((meta_provider_constant *)
                                    (pool + i))->provider;
                            set_const_string(rxvm_attr_at(rec, 1),
                                             (string_constant *) (pool + x));
                            set_int(rxvm_attr_at(rec, 2),
                                    (rxinteger) ((meta_provider_constant *)
                                            (pool + i))->flags);
                            break;
                        case META_INITIALIZER:
                            RXVM_META_SET_RECORD_TAG(rec, 12u, 2);
                            x = (size_t) ((meta_initializer_constant *)
                                    (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0),
                                             (string_constant *) (pool + x));
                            set_int(rxvm_attr_at(rec, 1),
                                    (rxinteger) ((meta_initializer_constant *)
                                            (pool + i))->function);
                            break;
                        case META_AUTOLOAD:
                            RXVM_META_SET_RECORD_TAG(rec, 13u, 2);
                            x = (size_t) ((meta_autoload_constant *)
                                    (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0),
                                             (string_constant *) (pool + x));
                            x = (size_t) ((meta_autoload_constant *)
                                    (pool + i))->artifact;
                            set_const_string(rxvm_attr_at(rec, 1),
                                             (string_constant *) (pool + x));
                            break;
                        case META_EXTENDS:
                            RXVM_META_SET_RECORD_TAG(rec, 14u, 2);
                            x = (size_t) ((meta_extends_constant *)
                                    (pool + i))->symbol;
                            set_const_string(rxvm_attr_at(rec, 0),
                                             (string_constant *) (pool + x));
                            x = (size_t) ((meta_extends_constant *)
                                    (pool + i))->parent_symbol;
                            set_const_string(rxvm_attr_at(rec, 1),
                                             (string_constant *) (pool + x));
                            break;
                        case STRING_CONST:
                        case FLOAT_CONST:
                        case PROC_CONST:
                        case BINARY_CONST:
                        case DECIMAL_CONST:
                        case EXPOSE_REG_CONST:
                        case EXPOSE_PROC_CONST:
                            break;

                    }
                }
            }
            DISPATCH;

            /* METALOADCALLERADDR - Load caller address object to op1 */

)
#undef RXVM_META_SET_RECORD_TAG

RXVM_HANDLER(METALOADCALLERADDR_REG, VM_ADVANCE(1);
            DEBUG("TRACE - METALOADCALLERADDR R%d\n", (int) REG_IDX(1));
            {
                rxinteger mod_no = -1;
                rxinteger addr = -1;

                if (current_frame->parent != 0) {
                    mod_no = (rxinteger) current_frame->parent->procedure->binarySpace->module->module_number;
                    module *caller_module =
                            current_frame->parent->procedure->binarySpace->module;
                    addr = (rxinteger) (current_frame->return_pc -
                                        VM_MODULE_EXECUTION_BASE(caller_module));
                }

                /* Populate the result object */
                value_zero(op1R);
                set_num_attributes(op1R, 2);
                set_int(rxvm_attr_at(op1R, 0), mod_no);
                set_int(rxvm_attr_at(op1R, 1), addr);
            }
            DISPATCH;

        /* Regular Instructions */

        /* NULL (Clear the register) */

)
#endif /* !CREXX_VM_NO_REFLECTION */

RXVM_HANDLER(NULL_REG, VM_ADVANCE(1);
            DEBUG("TRACE - NULL R%zu\n", REG_IDX(1));
            value_zero(op1R);
            DISPATCH;

        /* LOAD */

)

RXVM_HANDLER(LOAD_REG_STRING, VM_ADVANCE(2);
            DEBUG("TRACE - LOAD R%zu,\"%.*s\"\n",
                  REG_IDX(1), (int) (CONSTSTRING_OP(2))->string_len,
                  (CONSTSTRING_OP(2))->string);
            set_const_string(op1R, CONSTSTRING_OP(2));
            DISPATCH;


)

RXVM_HANDLER(LOAD_REG_BINARY, VM_ADVANCE(2);
            DEBUG("TRACE - LOAD R%zu,binary[%zu]\n",
                  REG_IDX(1), (CONSTSTRING_OP(2))->string_len);
            if (set_binary(op1R, (CONSTSTRING_OP(2))->string, (CONSTSTRING_OP(2))->string_len) != 0) {
                SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
            }
            DISPATCH;


)

RXVM_HANDLER(LOAD_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - LOAD R%zu,R%zu\n",
                  REG_IDX(1), REG_IDX(2));
            op1R=op2R;
            DISPATCH;


)

RXVM_HANDLER(READLINE_REG, VM_ADVANCE(1);
            DEBUG("TRACE - READLINE R%zu\n", REG_IDX(1));
            {
                size_t pos = 0;
                int ch;
                prep_string_buffer(op1R, 0u);
                rxvm_value_set_string_length_known(op1R, 0u);
                while ((ch = RXVM_UTF8_ONLY(platform_text_getc(stdin))
                             RXVM_BYTE_ONLY(getchar())) != EOF) {
                    if (ch == '\n') break;
                    extend_string_buffer_metric(
                            op1R,
                            rxvm_value_string_size_add_or_fail(pos, 1u));
                    rxvm_mutable_str_ptr(op1R)[pos] = (char) ch;
                    pos++;
                }
                string_cache_reset(op1R);
                RXVM_UTF8_ONLY(
                refresh_utf8_flags(op1R);
                )
                RXVM_BYTE_ONLY(
                clear_vm_private_flags(op1R);
                )
            }
            DISPATCH;


)

RXVM_HANDLER(SAY_REG, VM_ADVANCE(1);
            DEBUG("TRACE - SAY R%zu\n", REG_IDX(1));
            rxvm_say_write(rxvm_str_ptr(op1R), rxvm_str_len(op1R), 1);
            DISPATCH;


)

RXVM_HANDLER(SAY_STRING, VM_ADVANCE(1);
            DEBUG("TRACE - SAY \"%.*s\"\n",
                  (int) op1S->string_len, op1S->string);
            rxvm_say_write(op1S->string, op1S->string_len, 1);
            DISPATCH;


)

RXVM_HANDLER(SAYX_REG, VM_ADVANCE(1);
            DEBUG("TRACE - SAYX R%zu\n", REG_IDX(1));
            rxvm_say_write(rxvm_str_ptr(op1R), rxvm_str_len(op1R), 0);
            DISPATCH;


)

RXVM_HANDLER(SAYX_STRING, VM_ADVANCE(1);
            DEBUG("TRACE - SAYX \"%.*s\"\n",
                  (int) op1S->string_len, op1S->string);
            rxvm_say_write(op1S->string, op1S->string_len, 0);
            DISPATCH;


)

RXVM_HANDLER(SCONCAT_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SCONCAT R%zu,R%zu,R%zu\n", REG_IDX(1),
                  REG_IDX(2), REG_IDX(3));
            string_sconcat(op1R, op2R, op3R);
            DISPATCH;


)

RXVM_HANDLER(CONCAT_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - CONCAT R%zu,R%zu,R%zu\n", REG_IDX(1),
                  REG_IDX(2), REG_IDX(3));
            string_concat(op1R, op2R, op3R);
            DISPATCH;


)

RXVM_HANDLER(SCONCAT_REG_REG_STRING, VM_ADVANCE(3);
            DEBUG("TRACE - SCONCAT R%zu,R%zu,\"%.*s\"\n", REG_IDX(1),
                  REG_IDX(2), (int) (CONSTSTRING_OP(3))->string_len,
                  (CONSTSTRING_OP(3))->string);
            string_sconcat_var_const(op1R, op2R, op3S);
            DISPATCH;


)

RXVM_HANDLER(CONCAT_REG_REG_STRING, VM_ADVANCE(3);
            DEBUG("TRACE - CONCAT R%zu,R%zu,\"%.*s\"\n", REG_IDX(1),
                  REG_IDX(2), (int) (CONSTSTRING_OP(3))->string_len,
                  (CONSTSTRING_OP(3))->string);
            string_concat_var_const(op1R, op2R, op3S);
            DISPATCH;


)

RXVM_HANDLER(SCONCAT_REG_STRING_REG, VM_ADVANCE(3);
            DEBUG("TRACE - SCONCAT R%zu,\"%.*s\",R%zu\n", REG_IDX(1),
                  (int) (CONSTSTRING_OP(2))->string_len,
                  (CONSTSTRING_OP(2))->string, REG_IDX(3));
            string_sconcat_const_var(op1R, op2S, op3R);
            DISPATCH;


)

RXVM_HANDLER(CONCAT_REG_STRING_REG, VM_ADVANCE(3);
            DEBUG("TRACE - CONCAT R%zu,\"%.*s\",R%zu\n", REG_IDX(1),
                  (int) (CONSTSTRING_OP(2))->string_len,
                  (CONSTSTRING_OP(2))->string, REG_IDX(3));
            string_concat_const_var(op1R, op2S, op3R);
            DISPATCH;


)

RXVM_HANDLER(IMULT_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - IMULT R%zu,R%zu,R%zu\n", REG_IDX(1),
                  REG_IDX(2), REG_IDX(3));
            {
                rxinteger result;
                int ok = rxinteger_checked_mul(op2RI, op3RI, &result);
                set_int(op1R, result);
                if (!ok) SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
            }
            DISPATCH;


)

RXVM_HANDLER(IMULT_REG_REG_INT, {
            VM_ADVANCE(3);
            DEBUG("TRACE - IMULT R%zu,R%zu,%ld\n", REG_IDX(1),
                  REG_IDX(2), (long)op3I);
            {
                rxinteger result;
                int ok = rxinteger_checked_mul(op2RI, op3I, &result);
                set_int(op1R, result);
                if (!ok) SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
            }
            DISPATCH;
        }


)

RXVM_HANDLER(IADD_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - IADD R%zu,R%zu,R%zu\n", REG_IDX(1),
                  REG_IDX(2), REG_IDX(3));
            {
                rxinteger result;
                int ok = rxinteger_checked_add(op2RI, op3RI, &result);
                set_int(op1R, result);
                if (!ok) SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
            }
            DISPATCH;


)

RXVM_HANDLER(ISUB_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - ISUB R%zu,R%zu,R%zu\n", REG_IDX(1),
                  REG_IDX(2), REG_IDX(3));
            {
                rxinteger result;
                int ok = rxinteger_checked_sub(op2RI, op3RI, &result);
                set_int(op1R, result);
                if (!ok) SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
            }
            DISPATCH;


)

RXVM_HANDLER(IADD_REG_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - IADD R%zu,R%zu,%d\n", REG_IDX(1),
                  REG_IDX(2), (int)op3I);
            {
                rxinteger result;
                int ok = rxinteger_checked_add(op2RI, op3I, &result);
                set_int(op1R, result);
                if (!ok) SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
            }
            DISPATCH;


)

RXVM_HANDLER(ERASE_REG, VM_ADVANCE(1);
            DEBUG("TRACE - ERASE R%zu\n", REG_IDX(1));
            value_zero(op1R);
            DISPATCH;

/* ====================================================================================
 * Numeric Mode instructions
 * ==================================================================================== */

/* ------------------------------------------------------------------------------------
 *  SETNUMDGTS_REG Set Numeric Digits digits=op1 (>4)
 *  ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMDGTS_REG, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMDGTS R%zu\n", REG_IDX(1));
    if (rxvm_get_int(op1R) < 1) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Digits must be greater than 0");
        DISPATCH;
    }
    current_frame->num_context.digits = rxvm_get_int(op1R);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  SETNUMDGTS_INT Set Numeric Digits digits=op1 (>4)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMDGTS_INT, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMDGTS %d\n", (int)op1I);
    if (op1I < 1) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Digits must be greater than 0");
        DISPATCH;
    }
    current_frame->num_context.digits = op1I;
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  GETNUMDGTS_REG Get Numeric Digits op1=digits
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(GETNUMDGTS_REG, VM_ADVANCE(1);
    DEBUG("TRACE - GETNUMDGTS R%zu\n", REG_IDX(1));
    set_int(op1R, (rxinteger)current_frame->num_context.digits);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * SETNUMFUZ_REG Set Numeric Fuzz digits=op1 (>=0)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMFUZ_REG, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMFUZ R%zu\n", REG_IDX(1));
    if (rxvm_get_int(op1R) < 0) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Fuzz must be zero or greater");
        DISPATCH;
    }
    current_frame->num_context.fuzz = rxvm_get_int(op1R);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * SETNUMFUZ_INT Set Numeric Fuzz digits=op1 (>=0)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMFUZ_INT, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMFUZ %d\n", (int)op1I);
    if (op1I < 0) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Fuzz must be zero or greater");
        DISPATCH;
    }
    current_frame->num_context.fuzz = op1I;
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * GETNUMFUZ_REG Get Numeric Fuzz op1=digits
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(GETNUMFUZ_REG, VM_ADVANCE(1);
    DEBUG("TRACE - GETNUMFUZ R%zu\n", REG_IDX(1));
    set_int(op1R, (rxinteger)current_frame->num_context.fuzz);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * SETNUMFRM_REG Set Numeric Form=op1 (1=sci,2=eng)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMFRM_REG, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMFRM R%zu\n", REG_IDX(1));
    if (rxvm_get_int(op1R) < 1 || rxvm_get_int(op1R) > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Form must be 1 (scientific) or 2 (engineering)");
        DISPATCH;
    }
    current_frame->num_context.form = (int)rxvm_get_int(op1R);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * SETNUMFRM_INT Set Numeric Form=op1 (1=sci,2=eng)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMFRM_INT, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMFRM %d\n", (int)op1I);
    if (op1I < 1 || op1I > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Form must be 1 (scientific) or 2 (engineering)");
        DISPATCH;
    }
    current_frame->num_context.form = (int)op1I;
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * GETNUMFRM_REG Get Numeric Form=op1 (1=sci,2=eng)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(GETNUMFRM_REG, VM_ADVANCE(1);
    DEBUG("TRACE - GETNUMFRM R%zu\n", REG_IDX(1));
    set_int(op1R, (rxinteger)current_frame->num_context.form);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * SETNUMCAS_REG Set Numeric Case=op1 (1=lower,2=upper)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMCAS_REG, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMCAS R%zu\n", REG_IDX(1));
    if (rxvm_get_int(op1R) < 1 || rxvm_get_int(op1R) > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Case must be 1 (lower) or 2 (upper)");
        DISPATCH;
    }
    current_frame->num_context.casetype = (int)rxvm_get_int(op1R);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * SETNUMCAS_INT Set Numeric Case=op1 (1=lower,2=upper)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMCAS_INT, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMCAS %d\n", (int)op1I);
    if (op1I < 1 || op1I > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Case must be 1 (lower) or 2 (upper)");
        DISPATCH;
    }
    current_frame->num_context.casetype = (int)op1I;
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * GETNUMCAS_REG Get Numeric Case=op1 (1=lower,2=upper)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(GETNUMCAS_REG, VM_ADVANCE(1);
    DEBUG("TRACE - GETNUMCAS R%zu\n", REG_IDX(1));
    set_int(op1R, (rxinteger)current_frame->num_context.casetype);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * SETNUMSTD_REG Set Numeric Standard=op1 (1=common,2=classic)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMSTD_REG, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMSTD R%zu\n", REG_IDX(1));
    if (rxvm_get_int(op1R) < 1 || rxvm_get_int(op1R) > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Standard must be 1 (common) or 2 (classic)");
        DISPATCH;
    }
    current_frame->num_context.standard = (int)rxvm_get_int(op1R);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * SETNUMSTD_INT Set Numeric Standard=op1 (1=common,2=classic)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETNUMSTD_INT, VM_ADVANCE(1);
    DEBUG("TRACE - SETNUMSTD %d\n", (int)op1I);
    if (op1I < 1 || op1I > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Standard must be 1 (common) or 2 (classic)");
        DISPATCH;
    }
    current_frame->num_context.standard = (int)op1I;
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * GETNUMSTD_REG Get Numeric Standard=op1 (1=common,2=classic)
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(GETNUMSTD_REG, VM_ADVANCE(1);
    DEBUG("TRACE - GETNUMSTD R%zu\n", REG_IDX(1));
    set_int(op1R, (rxinteger)current_frame->num_context.standard);
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * NUMSCI_INT_INT_INT Setup Scientific Numeric digits=op1, case=op2, std=op3, fuzz=0, form=sci
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(NUMSCI_INT_INT_INT, VM_ADVANCE(3);
    DEBUG("TRACE - NUMSCI %d,%d,%d\n", (int)op1I, (int)op2I, (int)op3I);
    if (op1I < 5) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Digits must be greater than 4");
        DISPATCH;
    }
    if (op2I < 1 || op2I > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Case must be 1 (lower) or 2 (upper)");
        DISPATCH;
    }
    if (op3I < 1 || op3I > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Standard must be 1 (common) or 2 (classic)");
        DISPATCH;
    }
    RXVM_APPLY_SCIENTIFIC_CONTEXT(current_frame, op1I, op2I, op3I)
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * NUMENG_INT_INT_INT Setup Engineering Numeric digits=op1, case=op2, std=op3, fuzz=0, form=eng
 * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(NUMENG_INT_INT_INT, VM_ADVANCE(3);
    DEBUG("TRACE - NUMENG %d,%d,%d\n", (int)op1I, (int)op2I, (int)op3I);
    if (op1I < 5) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Digits must be greater than 4");
        DISPATCH;
    }
    if (op2I < 1 || op2I > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Case must be 1 (lower) or 2 (upper)");
        DISPATCH;
    }
    if (op3I < 1 || op3I > 2) {
        SET_SIGNAL_MSG(RXSIGNAL_INVALID_ARGUMENTS, "Numeric Standard must be 1 (common) or 2 (classic)");
        DISPATCH;
    }
    current_frame->num_context.digits = op1I;
    current_frame->num_context.fuzz = 0;
    current_frame->num_context.form = 2; // engineering
    current_frame->num_context.casetype = (int)op2I;
    current_frame->num_context.standard = (int)op3I;
    DISPATCH;

/* ====================================================================================
 * Decimal instructions (Direct built-in mc_decimal + ABI-3 external plugin fallback)
 * ==================================================================================== */

)

RXVM_HANDLER(LOAD_REG_DECIMAL, VM_ADVANCE(2);
    DEBUG("TRACE - LOAD R%d,%s\n",(int)REG_IDX(1),op2S->string);
    value_zero(op1R);
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_from_string(current_frame->decimal, op1R, op2S->string);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        current_frame->decimal->decimalFromString(current_frame->decimal, op1R, op2S->string);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 * Decimal addition                                               added August 2024 pej
 * ------------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DADD_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DADD R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_add(current_frame->decimal, op1R, op2R, op3R);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        current_frame->decimal->decimalAdd(current_frame->decimal, op1R, op2R, op3R);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DADD_REG_REG_DECIMAL  Decimal Add (op1=op2+op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DADD_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DADD R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_add_lit(current_frame->decimal, op1R, op2R, op3S->string);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        value *op = decimal_literal_value(current_frame->decimal, op3S->string);
        current_frame->decimal->decimalAdd(current_frame->decimal, op1R, op2R, op);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 * Decimal subtraction                                            added August 2024 pej
 * ------------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DSUB_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DSUB R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_sub(current_frame->decimal, op1R, op2R, op3R);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        current_frame->decimal->decimalSub(current_frame->decimal, op1R, op2R, op3R);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DSUB_REG_REG_DECIMAL  Decimal Subtract (op1=op2-op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DSUB_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DSUB R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_sub_lit(current_frame->decimal, op1R, op2R, op3S->string);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        value *op = decimal_literal_value(current_frame->decimal, op3S->string);
        current_frame->decimal->decimalSub(current_frame->decimal, op1R, op2R, op);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DSUB_REG_DECIMAL_REG  Decimal Subtract (op1=op2-op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DSUB_REG_DECIMAL_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DSUB R%zu,%s,R%zu\n", REG_IDX(1), op2S->string, REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_rsub_lit(current_frame->decimal, op1R, op2S->string, op3R);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        value *op = decimal_literal_value(current_frame->decimal, op2S->string);
        current_frame->decimal->decimalSub(current_frame->decimal, op1R, op, op3R);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * Decimal Multiply                                               added August 2024 pej
 * ------------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DMULT_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DMULT R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_mul(current_frame->decimal, op1R, op2R, op3R);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        current_frame->decimal->decimalMul(current_frame->decimal, op1R, op2R, op3R);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DMULT_REG_REG_DECIMAL Decimal Multiply (op1=op2*op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DMULT_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DMULT R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_mul_lit(current_frame->decimal, op1R, op2R, op3S->string);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        value *op = decimal_literal_value(current_frame->decimal, op3S->string);
        current_frame->decimal->decimalMul(current_frame->decimal, op1R, op2R, op);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 * Decimal division                                               added August 2024 pej
 * ------------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DDIV_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DDIV R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_div(current_frame->decimal, op1R, op2R, op3R);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        current_frame->decimal->decimalDiv(current_frame->decimal, op1R, op2R, op3R);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DDIV_REG_DECIMAL_REG  Decimal Divide  (op1=op2/op3)                   pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DDIV_REG_DECIMAL_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DDIV R%zu,%s,R%zu\n", REG_IDX(1), op2S->string, REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_rdiv_lit(current_frame->decimal, op1R, op2S->string, op3R);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        value *op = decimal_literal_value(current_frame->decimal, op2S->string);
        current_frame->decimal->decimalDiv(current_frame->decimal, op1R, op, op3R);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DDIV_REG_REG_DECIMAL  Decimal Divide (op1=op2/op3)                   pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DDIV_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DDIV R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_div_lit(current_frame->decimal, op1R, op2R, op3S->string);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        value *op = decimal_literal_value(current_frame->decimal, op3S->string);
        current_frame->decimal->decimalDiv(current_frame->decimal, op1R, op2R, op);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 * DIDIV_REG_REG_REG Decimal integer division
 * ------------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DIDIV_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DIDIV R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    decimal_integer_arithmetic(current_frame->decimal, op1R, op2R, op3R, 0);
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DIDIV_REG_DECIMAL_REG  Decimal Integer Divide  (op1=op2/op3)
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DIDIV_REG_DECIMAL_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DIDIV R%zu,%s,R%zu\n", REG_IDX(1), op2S->string, REG_IDX(3));
    {
        value *op = decimal_integer_literal_value(current_frame->decimal, op2S->string);
        if (!current_frame->decimal->base.signal_number)
            decimal_integer_arithmetic(current_frame->decimal, op1R, op, op3R, 0);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DIDIV_REG_REG_DECIMAL  Decimal Integer Divide (op1=op2/op3)
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DIDIV_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DIDIV R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    {
        value *op = decimal_integer_literal_value(current_frame->decimal, op3S->string);
        if (!current_frame->decimal->base.signal_number)
            decimal_integer_arithmetic(current_frame->decimal, op1R, op2R, op, 0);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DEQ_REG_REG_REG  Decimal Equals op1=(op2==op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DEQ_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DEQ R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare(current_frame->decimal, op2R, op3R) == 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompare(current_frame->decimal, op2R, op3R) == 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DNE_REG_REG_REG  Decimal Not equals op1=(op2!=op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DNE_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DNE R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare(current_frame->decimal, op2R, op3R) != 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompare(current_frame->decimal, op2R, op3R) != 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DGT_REG_REG_REG  Decimal Greater than op1=(op2>op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DGT_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DGT R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare(current_frame->decimal, op2R, op3R) > 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompare(current_frame->decimal, op2R, op3R) > 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DGTE_REG_REG_REG  Decimal Greater than equals op1=(op2>=op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DGTE_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DGTE R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare(current_frame->decimal, op2R, op3R) >= 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompare(current_frame->decimal, op2R, op3R) >= 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DLT_REG_REG_REG  Decimal Less than op1=(op2<op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DLT_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DLT R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare(current_frame->decimal, op2R, op3R) < 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompare(current_frame->decimal, op2R, op3R) < 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DLTE_REG_REG_REG  Decimal Less than equals op1=(op2<=op3)              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DLTE_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DLTE R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare(current_frame->decimal, op2R, op3R) <= 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompare(current_frame->decimal, op2R, op3R) <= 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DEQ_REG_REG_DECIMAL  Decimal Equals op1=(op2==op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DEQ_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DEQ R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op2R, op3S->string) == 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op2R, op3S->string) == 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DLTBR_ID_REG_REG  Decimal Less than if (op2<op3) goto op1              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DLTBR_ID_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DLTBR 0x%x,0x%x,R%d\n", (unsigned int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        int cmp;
        if (current_frame->decimal_is_builtin_mc) {
            cmp = rxvm_mc_compare(current_frame->decimal, op2R, op3R);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            cmp = current_frame->decimal->decimalCompare(current_frame->decimal, op2R, op3R);
        }
        if (cmp < 0) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
        }
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DGTBR_ID_REG_REG  Decimal Greater than if (op2>op3) goto op1              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DGTBR_ID_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DLTBR 0x%x,0x%x,R%d\n", (unsigned int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        int cmp;
        if (current_frame->decimal_is_builtin_mc) {
            cmp = rxvm_mc_compare(current_frame->decimal, op2R, op3R);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            cmp = current_frame->decimal->decimalCompare(current_frame->decimal, op2R, op3R);
        }
        if (cmp > 0) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
        }
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DEQBR_ID_REG_REG  Decimal Equal if (op2=op3) goto op1              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DEQBR_ID_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DEQBR 0x%x,0x%x,R%d\n", (unsigned int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        int cmp;
        if (current_frame->decimal_is_builtin_mc) {
            cmp = rxvm_mc_compare(current_frame->decimal, op2R, op3R);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            cmp = current_frame->decimal->decimalCompare(current_frame->decimal, op2R, op3R);
        }
        if (cmp == 0) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
        }
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DNE_REG_REG_DECIMAL  Decimal Not equals op1=(op2!=op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DNE_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DNE R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op2R, op3S->string) != 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op2R, op3S->string) != 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DGT_REG_REG_DECIMAL  Decimal Greater than op1=(op2>op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DGT_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DGT R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op2R, op3S->string) > 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op2R, op3S->string) > 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DGT_REG_DECIMAL_REG  Decimal Greater than op1=(op2>op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DGT_REG_DECIMAL_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DGT R%zu,%s,R%zu\n", REG_IDX(1), op2S->string, REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op3R, op2S->string) < 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op3R, op2S->string) < 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DGTE_REG_REG_DECIMAL  Decimal Greater than equals op1=(op2>=op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DGTE_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DGTE R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op2R, op3S->string) >= 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op2R, op3S->string) >= 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DGTE_REG_DECIMAL_REG  Decimal Greater than equals op1=(op2>=op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DGTE_REG_DECIMAL_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DGTE R%zu,%s,R%zu\n", REG_IDX(1), op2S->string, REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op3R, op2S->string) <= 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op3R, op2S->string) <= 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DLT_REG_REG_DECIMAL  Decimal Less than op1=(op2<op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DLT_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DLT R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op2R, op3S->string) < 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op2R, op3S->string) < 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DLT_REG_DECIMAL_REG  Decimal Less than op1=(op2<op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DLT_REG_DECIMAL_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DLT R%zu,%s,R%zu\n", REG_IDX(1), op2S->string, REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op3R, op2S->string) > 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op3R, op2S->string) > 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DLTE_REG_REG_DECIMAL  Decimal Less than equals op1=(op2<=op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DLTE_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DLTE R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op2R, op3S->string) <= 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op2R, op3S->string) <= 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DLTE_REG_DECIMAL_REG  Decimal Less than equals op1=(op2<=op3)              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DLTE_REG_DECIMAL_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DLTE R%zu,%s,R%zu\n", REG_IDX(1), op2S->string, REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        set_int(op1R, rxvm_mc_compare_string(current_frame->decimal, op3R, op2S->string) >= 0);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        set_int(op1R, current_frame->decimal->decimalCompareString(current_frame->decimal, op3R, op2S->string) >= 0);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DCOPY_REG_REG  Copy Decimal op2 to op1              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DCOPY_REG_REG,
    VM_ADVANCE(2);
    DEBUG("TRACE - DCOPY R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
    if (op1R == op2R) {
        // NOP
        DISPATCH;
    }
    {
        size_t decimal_length = rxvm_value_decimal_length(op2R);
        RXVM_INSTRUMENTATION_VALUE_TYPED(
                RXVM_PROFILE_VALUE_DECIMAL_COPY,
                RXVM_PROFILE_VALUE_DECIMAL,
                decimal_length);
        if (rxvm_value_copy_decimal(op1R, op2R) != 0) {
            RX_PANIC_OOM(
                    "copy decimal sidecar payload", decimal_length,
                    "DCOPY destination");
        }
        if (decimal_length) {
            RXVM_PANEL_COPY_BYTES(decimal_length);
        }
    }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DPOW_REG_REG_REG  Decimal Power op1=op2**op3              pej 17 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DPOW_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DPOW R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_pow(current_frame->decimal, op1R, op2R, op3R);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        current_frame->decimal->decimalPow(current_frame->decimal, op1R, op2R, op3R);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DPOW_REG_REG_DECIMAL  op1=op2**op3              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DPOW_REG_REG_DECIMAL,
    VM_ADVANCE(3);
    DEBUG("TRACE - DPOW R%zu,R%zu,%s\n", REG_IDX(1), REG_IDX(2), op3S->string);
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_pow_lit(current_frame->decimal, op1R, op2R, op3S->string);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        value *op = decimal_literal_value(current_frame->decimal, op3S->string);
        current_frame->decimal->decimalPow(current_frame->decimal, op1R, op2R, op);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  DPOW_REG_DECIMAL_REG  op1=op2**op3              pej 19 Aug 2024
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DPOW_REG_DECIMAL_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DPOW R%zu,%s,R%zu\n", REG_IDX(1), op2S->string, REG_IDX(3));
    if (current_frame->decimal_is_builtin_mc) {
        rxvm_mc_rpow_lit(current_frame->decimal, op1R, op2S->string, op3R);
    } else {
        RXVM_EXT_DEC_SYNC(current_frame);
        value *op = decimal_literal_value(current_frame->decimal, op2S->string);
        current_frame->decimal->decimalPow(current_frame->decimal, op1R, op, op3R);
        free_decimal_literal_value(op);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ------------------------------------------------------------------------------------
 * DEXTR_REG_REG_REG Extract decimal to string coefficient and decimal exponent integer
 * R3 contains the decimal value
 * R1 will store the coefficient as a string (or nan, inf, -inf)
 * R2 will store the decimal exponent as an integer
 * Output normalised, rounded to the digits setting decimal places, and
 * trimmed of trailing zeros
 * This instruction is designed to allow the user to format the float as they wish
 */

)

RXVM_HANDLER(DEXTR_REG_REG_REG,
    VM_ADVANCE(3);
    DEBUG("TRACE - DEXTR R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        rxinteger exp_val = 0;
        value *str_dst = (op1R == op3R) ? work1 : op1R;
        if (current_frame->decimal_is_builtin_mc) {
            prep_string_buffer(str_dst, rxvm_mc_required_string_size(current_frame->decimal, op3R));
            rxvm_mc_extract(current_frame->decimal, rxvm_mutable_str_ptr(str_dst), &exp_val, op3R);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            prep_string_buffer(str_dst, current_frame->decimal->getRequiredStringSize(
                    current_frame->decimal, op3R));
            current_frame->decimal->decimalExtract(current_frame->decimal, rxvm_mutable_str_ptr(str_dst), &exp_val, op3R);
        }
        finish_ascii_string_write(str_dst, strlen(rxvm_str_ptr(str_dst)));
        if (str_dst != op1R) set_value_string(op1R, str_dst);
        set_int(op2R, exp_val);
    }
    DISPATCH;
)

RXVM_HANDLER(BTOD_REG_REG,
    VM_ADVANCE(2);
    {
        rxinteger iv = rxvm_get_int(op2R) ? 1 : 0;
        value_zero(op1R);
        if (current_frame->decimal_is_builtin_mc) {
            rxvm_mc_from_int(current_frame->decimal, op1R, iv);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            current_frame->decimal->decimalFromInt(current_frame->decimal, op1R, iv);
        }
    }
    DISPATCH;
)

RXVM_HANDLER(STOD_REG_REG,
    VM_ADVANCE(2);
    if (op1R == op2R) {
        char *tmp_s = reg2nullstring(op2R);
        value_zero(op1R);
        if (current_frame->decimal_is_builtin_mc) {
            rxvm_mc_from_string(current_frame->decimal, op1R, tmp_s);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            current_frame->decimal->decimalFromString(current_frame->decimal, op1R, tmp_s);
        }
        free(tmp_s);
    } else {
        null_terminate_string_buffer(op2R);
        value_zero(op1R);
        if (current_frame->decimal_is_builtin_mc) {
            rxvm_mc_from_string(current_frame->decimal, op1R, rxvm_str_ptr(op2R));
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            current_frame->decimal->decimalFromString(current_frame->decimal, op1R, rxvm_str_ptr(op2R));
        }
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
)

RXVM_HANDLER(DTOS_REG_REG,
    VM_ADVANCE(2);
    if (op1R == op2R) {
        if (current_frame->decimal_is_builtin_mc) {
            size_t string_size = rxvm_mc_required_string_size(current_frame->decimal, op2R);
            prep_string_buffer(work1, string_size);
            size_t written = rxvm_mc_to_string_len(current_frame->decimal, op2R, rxvm_mutable_str_ptr(work1));
            finish_ascii_string_write(work1, written);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            size_t string_size = current_frame->decimal->getRequiredStringSize(
                    current_frame->decimal, op2R);
            prep_string_buffer(work1, string_size);
            current_frame->decimal->decimalToString(current_frame->decimal, op2R, rxvm_mutable_str_ptr(work1));
            finish_ascii_string_write(work1, strlen(rxvm_str_ptr(work1)));
        }
        value_zero(op1R);
        set_value_string(op1R, work1);
    } else {
        value_zero(op1R);
        if (current_frame->decimal_is_builtin_mc) {
            size_t string_size = rxvm_mc_required_string_size(current_frame->decimal, op2R);
            prep_string_buffer(op1R, string_size);
            size_t written = rxvm_mc_to_string_len(current_frame->decimal, op2R, rxvm_mutable_str_ptr(op1R));
            finish_ascii_string_write(op1R, written);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            size_t string_size = current_frame->decimal->getRequiredStringSize(
                    current_frame->decimal, op2R);
            prep_string_buffer(op1R, string_size);
            current_frame->decimal->decimalToString(current_frame->decimal, op2R, rxvm_mutable_str_ptr(op1R));
            finish_ascii_string_write(op1R, strlen(rxvm_str_ptr(op1R)));
        }
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
)

RXVM_HANDLER(DTOI_REG_REG,
    VM_ADVANCE(2);
    {
        rxinteger iv = 0;
        if (current_frame->decimal_is_builtin_mc) {
            rxvm_mc_to_int(current_frame->decimal, op2R, &iv);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            current_frame->decimal->decimalToInt(current_frame->decimal, op2R, &iv);
        }
        value_zero(op1R);
        set_int(op1R, iv);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
)

RXVM_HANDLER(DTOB_REG_REG,
    VM_ADVANCE(2);
    {
        rxinteger iv;
        if (current_frame->decimal_is_builtin_mc) {
            iv = rxvm_mc_is_zero(current_frame->decimal, op2R) ? 0 : 1;
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            iv = current_frame->decimal->decimalIsZero(current_frame->decimal, op2R) ? 0 : 1;
        }
        value_zero(op1R);
        set_int(op1R, iv);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
)

RXVM_HANDLER(ITOD_REG_REG,
    VM_ADVANCE(2);
    {
        rxinteger iv = rxvm_get_int(op2R);
        value_zero(op1R);
        if (current_frame->decimal_is_builtin_mc) {
            rxvm_mc_from_int(current_frame->decimal, op1R, iv);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            current_frame->decimal->decimalFromInt(current_frame->decimal, op1R, iv);
        }
    }
    DISPATCH;
)

RXVM_HANDLER(FTOD_REG_REG,
    VM_ADVANCE(2);
    {
        double fv = rxvm_get_float(op2R);
        value_zero(op1R);
        if (current_frame->decimal_is_builtin_mc) {
            rxvm_mc_from_double(current_frame->decimal, op1R, fv);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            current_frame->decimal->decimalFromDouble(current_frame->decimal, op1R, fv);
        }
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
)

RXVM_HANDLER(DTOF_REG_REG,
    VM_ADVANCE(2);
    {
        double fv = 0.0;
        if (current_frame->decimal_is_builtin_mc) {
            rxvm_mc_to_double(current_frame->decimal, op2R, &fv);
        } else {
            RXVM_EXT_DEC_SYNC(current_frame);
            current_frame->decimal->decimalToDouble(current_frame->decimal, op2R, &fv);
        }
        value_zero(op1R);
        set_float(op1R, fv);
    }
    RXSIGNAL_IF_RXVM_PLUGIN_ERROR(current_frame->decimal)
    DISPATCH;
/* ====================================================================================
 * End of Decimal Plugin instructions
 * ====================================================================================
 */

)

RXVM_HANDLER(CALL_REG_FUNC, VM_ADVANCE(2);
            {
                proc_runtime *called_function = PROC_OP(2);
                /* Clear target return value register */
                value_zero(op1R);

                DEBUG("TRACE - CALL R%zu,%s()\n", REG_IDX(1), called_function->name);

                if (called_function->start == SIZE_MAX) {
                    RXVM_INSTRUMENTATION_CALL(
                            called_function->binarySpace
                                ? RXVM_PROFILE_CALL_DIRECT_BYTECODE
                                : RXVM_PROFILE_CALL_DIRECT_NATIVE,
                            called_function, 0, RXVM_PROFILE_FRAME_NONE_FAILED,
                            RXVM_PROFILE_CALL_UNRESOLVED, current_frame,
                            current_module->module_number, VM_CANONICAL_INDEX(pc),
                            0, 0);
                    SET_SIGNAL_MSG(RXSIGNAL_FUNCTION_NOT_FOUND, called_function->name);
                    DISPATCH;
                }

                if (called_function->binarySpace == 0) {
                    /* This is a native plugin function */
                    RXVM_INSTRUMENTATION_CALL(
                            RXVM_PROFILE_CALL_DIRECT_NATIVE, called_function, 0,
                            RXVM_PROFILE_FRAME_NO_CHILD_NATIVE,
                            RXVM_PROFILE_CALL_SUCCESS, current_frame,
                            current_module->module_number, VM_CANONICAL_INDEX(pc),
                            0, 0);
                    RXVM_INSTRUMENTATION_NATIVE_BEGIN(called_function);
                    RXVM_SCOPED_NATIVE_CALL(called_function, 0, NULL,
                                               op1R, signal_value);
                    RXVM_INSTRUMENTATION_NATIVE_END();
                    INTERRUPT_FROM_RXPA_SIGNAL(signal_value);
                    RXVM_EXTERNAL_SAFEPOINT();
                } else {
                    /* This is a CREXX Procedure */
                    /* New stackframe - grabbing a procedure object from the caller frame */
                    if (context->initialized_module_count != context->num_modules &&
                        rxvm_ensure_callee_initialized(context, current_module,
                                                        called_function) != 0) {
                        SET_SIGNAL_MSG(RXSIGNAL_FAILURE,
                                       "Module initialization failed")
                        DISPATCH;
                    }
                    RXVM_AUTO_CALL_ENTRY(called_function, op1R, 0, NULL, UINT32_MAX, RXVM_JIT_FIXED_CALL);
                    temp_frame = frame_f(called_function, 0, current_frame, next_pc, op1R);
                    if (!temp_frame) {
                        RXVM_INSTRUMENTATION_CALL(
                                RXVM_PROFILE_CALL_DIRECT_BYTECODE,
                                called_function, 0,
                                RXVM_PROFILE_FRAME_NONE_FAILED,
                                RXVM_PROFILE_CALL_FRAME_FAILED, current_frame,
                                current_module->module_number,
                                VM_CANONICAL_INDEX(pc), 0, 0);
                        SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Unable to allocate stack frame")
                        DISPATCH;
                    }
                    RXVM_INSTRUMENTATION_CALL(
                            RXVM_PROFILE_CALL_DIRECT_BYTECODE, called_function, 0,
                            RXVM_PROFILE_FRAME_LAST_ACTIVATION,
                            RXVM_PROFILE_CALL_SUCCESS, current_frame,
                            current_module->module_number, VM_CANONICAL_INDEX(pc),
                            0, 0);
                    /* Prepare dispatch to procedure as early as possible */
                    VM_ACTIVATE_FRAME(temp_frame, RXVM_TRANSITION_CALL);
                    VM_SELECT_INDEX(called_function->start, RXVM_TRANSITION_CALL);

                    /* No Arguments - so nothing to do */
                }
            }
            DISPATCH;


)
#define RXVM_MAPPED_CALL_BODY(RESULT_, FUNCTION_, ARG_COUNT_, ARG_BASE_)         \
        do {                                                                    \
            proc_runtime *mapped_called__ = (FUNCTION_);                        \
            value *mapped_result__ = (RESULT_);                                 \
            int mapped_arg_count__ = (int)(ARG_COUNT_);                         \
            size_t mapped_arg_base__ = (size_t)(ARG_BASE_);                     \
            value **mapped_args__ = current_locals + mapped_arg_base__;         \
            if (mapped_called__->start == SIZE_MAX) {                           \
                RXVM_INSTRUMENTATION_CALL(                                      \
                        mapped_called__->binarySpace                            \
                            ? RXVM_PROFILE_CALL_DIRECT_BYTECODE                 \
                            : RXVM_PROFILE_CALL_DIRECT_NATIVE,                  \
                        mapped_called__, mapped_arg_count__,                    \
                        RXVM_PROFILE_FRAME_NONE_FAILED,                         \
                        RXVM_PROFILE_CALL_UNRESOLVED, current_frame,            \
                        current_module->module_number, VM_CANONICAL_INDEX(pc),  \
                        mapped_arg_base__, 1);                                  \
                SET_SIGNAL_MSG(RXSIGNAL_FUNCTION_NOT_FOUND, mapped_called__->name); \
                DISPATCH;                                                       \
            }                                                                   \
            if (mapped_called__->binarySpace == 0) {                            \
                RXVM_INSTRUMENTATION_CALL(                                      \
                        RXVM_PROFILE_CALL_DIRECT_NATIVE, mapped_called__,       \
                        mapped_arg_count__, RXVM_PROFILE_FRAME_NO_CHILD_NATIVE, \
                        RXVM_PROFILE_CALL_SUCCESS, current_frame,               \
                        current_module->module_number, VM_CANONICAL_INDEX(pc),  \
                        mapped_arg_base__, 1);                                  \
                RXVM_INSTRUMENTATION_NATIVE_BEGIN(mapped_called__);             \
                RXVM_SCOPED_NATIVE_CALL(mapped_called__,                    \
                              mapped_arg_count__, mapped_args__,                \
                              mapped_result__, signal_value);                   \
                RXVM_INSTRUMENTATION_NATIVE_END();                              \
                INTERRUPT_FROM_RXPA_SIGNAL(signal_value);                       \
                RXVM_EXTERNAL_SAFEPOINT();                                      \
            } else {                                                            \
                size_t mapped_j__;                                              \
                size_t mapped_i__;                                              \
                if (context->initialized_module_count != context->num_modules && \
                    rxvm_ensure_callee_initialized(context, current_module,    \
                                                    mapped_called__) != 0) {     \
                    SET_SIGNAL_MSG(RXSIGNAL_FAILURE,                            \
                                   "Module initialization failed");            \
                    DISPATCH;                                                   \
                }                                                               \
                RXVM_AUTO_CALL_ENTRY(mapped_called__, mapped_result__,          \
                                     mapped_arg_count__, NULL,                  \
                                     mapped_arg_base__, RXVM_JIT_COUNTED_CALL); \
                temp_frame = frame_f(mapped_called__, mapped_arg_count__,       \
                                     current_frame, next_pc, mapped_result__);   \
                if (!temp_frame) {                                              \
                    RXVM_INSTRUMENTATION_CALL(                                  \
                            RXVM_PROFILE_CALL_DIRECT_BYTECODE, mapped_called__, \
                            mapped_arg_count__, RXVM_PROFILE_FRAME_NONE_FAILED, \
                            RXVM_PROFILE_CALL_FRAME_FAILED, current_frame,      \
                            current_module->module_number,                      \
                            VM_CANONICAL_INDEX(pc), mapped_arg_base__, 1);       \
                    SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Unable to allocate stack frame"); \
                    DISPATCH;                                                   \
                }                                                               \
                assert(mapped_arg_base__ <= UINT32_MAX);                        \
                temp_frame->caller_arg_base = (uint32_t)mapped_arg_base__;      \
                RXVM_INSTRUMENTATION_CALL(                                      \
                        RXVM_PROFILE_CALL_DIRECT_BYTECODE, mapped_called__,     \
                        temp_frame->number_args,                                \
                        RXVM_PROFILE_FRAME_LAST_ACTIVATION,                     \
                        RXVM_PROFILE_CALL_SUCCESS, current_frame,               \
                        current_module->module_number, VM_CANONICAL_INDEX(pc),  \
                        mapped_arg_base__, 1);                                  \
                VM_ACTIVATE_FRAME(temp_frame, RXVM_TRANSITION_CALL);            \
                VM_SELECT_INDEX(mapped_called__->start, RXVM_TRANSITION_CALL);  \
                mapped_j__ = current_frame->procedure->binarySpace->globals +   \
                             current_frame->procedure->locals + 1;              \
                for (mapped_i__ = 0; mapped_i__ < (size_t)mapped_arg_count__;   \
                     mapped_i__++, mapped_j__++) {                              \
                    current_frame->baselocals[mapped_j__] =                     \
                            current_frame->parent->locals[mapped_arg_base__ + mapped_i__]; \
                    current_locals[mapped_j__] = current_frame->baselocals[mapped_j__]; \
                }                                                               \
            }                                                                   \
        } while (0)

RXVM_HANDLER(CALL_REG_FUNC_REG, VM_ADVANCE(3);
            {
                proc_runtime *called_function = PROC_OP(2);
                DEBUG("TRACE - CALL R%zu,%s,R%zu\n", REG_IDX(1), called_function->name, REG_IDX(3));
                if (called_function->start == SIZE_MAX) {
                    RXVM_INSTRUMENTATION_CALL(
                            called_function->binarySpace
                                ? RXVM_PROFILE_CALL_DIRECT_BYTECODE
                                : RXVM_PROFILE_CALL_DIRECT_NATIVE,
                            called_function, rxvm_get_int(op3R),
                            RXVM_PROFILE_FRAME_NONE_FAILED,
                            RXVM_PROFILE_CALL_UNRESOLVED, current_frame,
                            current_module->module_number, VM_CANONICAL_INDEX(pc),
                            REG_IDX(3) + 1, 1);
                    SET_SIGNAL_MSG(RXSIGNAL_FUNCTION_NOT_FOUND, called_function->name);
                    DISPATCH;
                }

                if (called_function->binarySpace == 0) {
                    /* This is a native plugin function */
                    RXVM_INSTRUMENTATION_CALL(
                            RXVM_PROFILE_CALL_DIRECT_NATIVE, called_function,
                            rxvm_get_int(op3R),
                            RXVM_PROFILE_FRAME_NO_CHILD_NATIVE,
                            RXVM_PROFILE_CALL_SUCCESS, current_frame,
                            current_module->module_number, VM_CANONICAL_INDEX(pc),
                            REG_IDX(3) + 1, 1);
                    RXVM_INSTRUMENTATION_NATIVE_BEGIN(called_function);
                    RXVM_SCOPED_NATIVE_CALL(called_function,
                                               rxvm_get_int(op3R), (&(op3R)) + 1,
                                               op1R, signal_value);
                    RXVM_INSTRUMENTATION_NATIVE_END();
                    INTERRUPT_FROM_RXPA_SIGNAL(signal_value);
                    RXVM_EXTERNAL_SAFEPOINT();
                } else {
                    /* This is a CREXX Procedure */
                    /* New stackframe - grabbing a procedure object from the caller frame */
                    size_t caller_arg_base = REG_IDX(3) + 1;
                    rxinteger captured_count;
                    if (context->initialized_module_count != context->num_modules &&
                        rxvm_ensure_callee_initialized(context, current_module,
                                                        called_function) != 0) {
                        SET_SIGNAL_MSG(RXSIGNAL_FAILURE,
                                       "Module initialization failed")
                        DISPATCH;
                    }
                    /* frame_f may finalize a recycled a0 and reenter. Never
                     * reload the mutable caller count after that checkpoint. */
                    captured_count = rxvm_get_int(op3R);
                    RXVM_NATIVE_CALL_ENTRY(called_function, op1R, captured_count, NULL,
                                           caller_arg_base, RXVM_JIT_COUNTED_CALL);
                    temp_frame = rxvm_call_count_fits(current_frame, captured_count, caller_arg_base)
                        ? frame_f(called_function, (int)captured_count, current_frame, next_pc, op1R)
                        : NULL;
                    if (!temp_frame) {
                        RXVM_INSTRUMENTATION_CALL(
                                RXVM_PROFILE_CALL_DIRECT_BYTECODE,
                                called_function, captured_count,
                                RXVM_PROFILE_FRAME_NONE_FAILED,
                                RXVM_PROFILE_CALL_FRAME_FAILED, current_frame,
                                current_module->module_number,
                                VM_CANONICAL_INDEX(pc), caller_arg_base, 1);
                        SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Unable to allocate stack frame")
                        DISPATCH;
                    }
                    assert(caller_arg_base <= UINT32_MAX);
                    temp_frame->caller_arg_base = (uint32_t)caller_arg_base;
                    RXVM_INSTRUMENTATION_CALL(
                            RXVM_PROFILE_CALL_DIRECT_BYTECODE, called_function,
                            temp_frame->number_args,
                            RXVM_PROFILE_FRAME_LAST_ACTIVATION,
                            RXVM_PROFILE_CALL_SUCCESS, current_frame,
                            current_module->module_number, VM_CANONICAL_INDEX(pc),
                            caller_arg_base, 1);
                    /* Prepare dispatch to procedure as early as possible */
                    VM_ACTIVATE_FRAME(temp_frame, RXVM_TRANSITION_CALL);
                    VM_SELECT_INDEX(called_function->start, RXVM_TRANSITION_CALL);


                    /* Arguments - complex lets never have to change this code! */
                    size_t j =
                            current_frame->procedure->binarySpace->globals +
                            current_frame->procedure->locals + 1; /* Callee register index */
                    size_t k = (pc + 3)->index + 1; /* Caller register index */
                    size_t i;
                    for (i = 0;
                         i < (size_t)captured_count;
                         i++, j++, k++) {
                        /* Arguments have no frame-owned value storage.  Keep
                         * their entry mapping in baselocals so UNLINK and a
                         * cold signal unwind can restore an argument-slot call
                         * window without copying or losing exposed links. */
                        current_frame->baselocals[j] = current_frame->parent->locals[k];
                        current_locals[j] = current_frame->baselocals[j];
                    }
                }
            }
            DISPATCH;


)

RXVM_HANDLER(DCALL_REG_REG_REG, VM_ADVANCE(3);
            {
                /* Function pointer is in register 2 */
                proc_runtime *called_function = (proc_runtime *) (uintptr_t)rxvm_get_int(op2R);
                DEBUG("TRACE - DCALL R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
                if (called_function->start == SIZE_MAX) {
                    RXVM_INSTRUMENTATION_CALL(
                            called_function->binarySpace
                                ? RXVM_PROFILE_CALL_DYNAMIC_BYTECODE
                                : RXVM_PROFILE_CALL_DYNAMIC_NATIVE,
                            called_function, rxvm_get_int(op3R),
                            RXVM_PROFILE_FRAME_NONE_FAILED,
                            RXVM_PROFILE_CALL_UNRESOLVED, current_frame,
                            current_module->module_number, VM_CANONICAL_INDEX(pc),
                            REG_IDX(3) + 1, 1);
                    SET_SIGNAL_MSG(RXSIGNAL_FUNCTION_NOT_FOUND, called_function->name);
                    DISPATCH;
                }

                if (called_function->binarySpace == 0) {
                    /* This is a native plugin function */
                    RXVM_INSTRUMENTATION_CALL(
                            RXVM_PROFILE_CALL_DYNAMIC_NATIVE, called_function,
                            rxvm_get_int(op3R),
                            RXVM_PROFILE_FRAME_NO_CHILD_NATIVE,
                            RXVM_PROFILE_CALL_SUCCESS, current_frame,
                            current_module->module_number, VM_CANONICAL_INDEX(pc),
                            REG_IDX(3) + 1, 1);
                    RXVM_INSTRUMENTATION_NATIVE_BEGIN(called_function);
                    RXVM_SCOPED_NATIVE_CALL(called_function,
                                               rxvm_get_int(op3R), (&(op3R)) + 1,
                                               op1R, signal_value);
                    RXVM_INSTRUMENTATION_NATIVE_END();
                    INTERRUPT_FROM_RXPA_SIGNAL(signal_value);
                    RXVM_EXTERNAL_SAFEPOINT();
                } else {
                    /* This is a CREXX Procedure */
                    size_t caller_arg_base = REG_IDX(3) + 1;
                    rxinteger captured_count;
                    if (context->initialized_module_count != context->num_modules &&
                        rxvm_ensure_callee_initialized(context, current_module,
                                                        called_function) != 0) {
                        SET_SIGNAL_MSG(RXSIGNAL_FAILURE,
                                       "Module initialization failed")
                        DISPATCH;
                    }
                    /* frame_f may finalize a recycled a0 and reenter. Never
                     * reload the mutable caller count after that checkpoint. */
                    captured_count = rxvm_get_int(op3R);
                    RXVM_NATIVE_CALL_ENTRY(called_function, op1R, captured_count, NULL,
                                           caller_arg_base, RXVM_JIT_COUNTED_CALL);
                    temp_frame = rxvm_call_count_fits(current_frame, captured_count, caller_arg_base)
                        ? frame_f(called_function, (int)captured_count, current_frame, next_pc, op1R)
                        : NULL;
                    if (!temp_frame) {
                        RXVM_INSTRUMENTATION_CALL(
                                RXVM_PROFILE_CALL_DYNAMIC_BYTECODE,
                                called_function, captured_count,
                                RXVM_PROFILE_FRAME_NONE_FAILED,
                                RXVM_PROFILE_CALL_FRAME_FAILED, current_frame,
                                current_module->module_number,
                                VM_CANONICAL_INDEX(pc), caller_arg_base, 1);
                        SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Unable to allocate stack frame")
                        DISPATCH;
                    }
                    assert(caller_arg_base <= UINT32_MAX);
                    temp_frame->caller_arg_base = (uint32_t)caller_arg_base;
                    RXVM_INSTRUMENTATION_CALL(
                            RXVM_PROFILE_CALL_DYNAMIC_BYTECODE, called_function,
                            temp_frame->number_args,
                            RXVM_PROFILE_FRAME_LAST_ACTIVATION,
                            RXVM_PROFILE_CALL_SUCCESS, current_frame,
                            current_module->module_number, VM_CANONICAL_INDEX(pc),
                            caller_arg_base, 1);
                    /* Prepare dispatch to procedure as early as possible */
                    VM_ACTIVATE_FRAME(temp_frame, RXVM_TRANSITION_CALL);
                    VM_SELECT_INDEX(called_function->start, RXVM_TRANSITION_CALL);


                    /* Arguments - complex lets never have to change this code! */
                    size_t j =
                            current_frame->procedure->binarySpace->globals +
                            current_frame->procedure->locals + 1; /* Callee register index */
                    size_t k = (pc + 3)->index + 1; /* Caller register index */
                    size_t i;
                    for (i = 0;
                         i < (size_t)captured_count;
                         i++, j++, k++) {
                        current_frame->baselocals[j] = current_frame->parent->locals[k];
                        current_locals[j] = current_frame->baselocals[j];
                    }
                }
            }
            DISPATCH;


)

RXVM_HANDLER(RET,
            DEBUG("TRACE - RET\n");
            {
                RXVM_INSTRUMENTATION_RETURN(
                        current_frame->parent
                            ? RXVM_PROFILE_RETURN_VOID
                            : RXVM_PROFILE_RETURN_TERMINAL_EXTERNAL);
                RXVM_INSTRUMENTATION_PANEL_RETURN(
                        current_frame->parent ? RXVM_PROFILE_RETURN_VOID
                                              : RXVM_PROFILE_RETURN_TERMINAL_EXTERNAL,
                        NULL, RXVM_PROFILE_VALUE_EMPTY);
                /* Where we return to */
                next_pc = current_frame->return_pc;
                unsigned char is_interrupt = current_frame->is_interrupt;
                /* back to the parent's stack frame */
                if (current_frame->invocation) rxvm_invoke_complete(current_frame->invocation, 0);
                temp_frame = current_frame;
                VM_ACTIVATE_FRAME_OR_NULL(current_frame->parent, RXVM_TRANSITION_RETURN);
                if (!current_frame) {
                    DEBUG("TRACE - RETURNING FROM MAIN()\n");
                    if (!rxvm_fiber_active_is_child(context)) {
                        complete_root_arguments(context, temp_frame);
                        arguments_array = 0; /* We have freed it in the loop above */
                    }
                    stack_frame *next_fiber_frame__ = 0;
                    size_t next_fiber_pc__ = 0;
                    int deadlock_sig__ = 0;
                    const char *deadlock_msg__ = 0;
                    int switched__ = context->fibers
                        ? rxvm_fiber_on_root_return(context, temp_frame, 0, &rc,
                                                    &next_fiber_frame__, &next_fiber_pc__,
                                                    &deadlock_sig__, &deadlock_msg__)
                        : (rc = 0, 0);
                    free_frame(temp_frame);
                    rxvm_reaper_defer_retirements(context, 1u);
                    if (switched__) {
                        VM_ACTIVATE_FRAME(next_fiber_frame__, RXVM_TRANSITION_RETURN);
                        rxvm_restore_frame_numeric_context(current_frame);
                        VM_SELECT_INDEX(next_fiber_pc__, RXVM_TRANSITION_RETURN);
                        if (deadlock_sig__) SET_SIGNAL_MSG(deadlock_sig__, deadlock_msg__);
                        DISPATCH;
                    }
                    RXVM_HANDLER_FINISH();
                }
                rxvm_restore_frame_numeric_context(current_frame);
                HANDLE_INTERRUPT_ACTION_RETURN()
                free_frame(temp_frame);
                RXVM_AUTO_SUBCALL_RETURN_CHECK();
                VM_SELECT_RETURN(next_pc);
                if (is_interrupt == RXSIGNAL_BREAKPOINT) {
                    VM_RESUME_INTERRUPTED(is_interrupt); /* Bypass the still-pending breakpoint check. */
                }
                DISPATCH;
            }


)

RXVM_HANDLER(RET_REG,
            DEBUG("TRACE - RET R%zu\n", REG_IDX(1));
            {
                if (!current_frame->parent) {
                    RXVM_INSTRUMENTATION_RETURN(
                            RXVM_PROFILE_RETURN_TERMINAL_EXTERNAL);
                } else if (!current_frame->return_reg) {
                    RXVM_INSTRUMENTATION_RETURN(
                            RXVM_PROFILE_RETURN_VALUE_IGNORED);
                } else {
                    RXVM_INSTRUMENTATION_RETURN(
                            RXVM_PROFILE_RETURN_COPY_VALUE);
                }
                /* Where we return to */
                next_pc = current_frame->return_pc;
                unsigned char is_interrupt = current_frame->is_interrupt;
                int return_rc = (int)rxvm_get_int(op1R);
                RXVM_INSTRUMENTATION_PANEL_RETURN(
                        !current_frame->parent ? RXVM_PROFILE_RETURN_TERMINAL_EXTERNAL
                        : current_frame->return_reg ? RXVM_PROFILE_RETURN_COPY_VALUE
                                                    : RXVM_PROFILE_RETURN_VALUE_IGNORED,
                        op1R, RXVM_PROFILE_VALUE_EMPTY);
                /* Set the result register */
                if (current_frame->return_reg) {
                    const rxvm_native_payload_ops *return_ops = rxvm_value_native_ops(op1R);
                    int reference_result =
                            (current_frame->reference_lifetime_flags & RXVM_FRAME_REFERENCE_DIRTY) ||
                            rxvm_reference_value_payload(op1R) || rxvm_val_has_ref_target(op1R) ||
                            rxvm_num_attrs(op1R) || (return_ops && return_ops->copy);
                    /* RETURN assigns the value without relocating either
                     * storage identity or active attribute bindings. Required
                     * native copy hooks run before callee-owned expiry. */
                    RXVM_PANEL_COPY_ROLE(RXVM_PANEL_RESULT_COPY);
                    if (__builtin_expect(op1R == current_frame->baselocals[REG_IDX(1)], 1)) {
                        copy_value_noalias(current_frame->return_reg, op1R);
                    } else {
                        copy_value(current_frame->return_reg, op1R);
                    }
                    RXVM_PANEL_COPY_ROLE(RXVM_PANEL_BODY_COPY);
                    /* A copied descriptor may now live in caller backing even
                     * when MKREF marked only the callee. Aggregate contents
                     * may carry nested descriptors, and a real COPY hook can
                     * alter the source or install reference state. Capture
                     * that risk before assignment, without a tree scan or an
                     * ancestor walk on ordinary scalar returns. */
                    if (reference_result) {
                        rxvm_mark_reference_lifetime_ancestors(current_frame->parent);
                    }
                    if (__builtin_expect((op1R->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
                        if (current_frame->parent) {
                            current_frame->parent->reference_lifetime_flags |= RXVM_FRAME_HEAP_HANDLE_DIRTY;
                        }
                    }
                }
                /* back to the parents stack frame */
                if (current_frame->invocation) rxvm_invoke_complete(current_frame->invocation, 1);
                temp_frame = current_frame;
                VM_ACTIVATE_FRAME_OR_NULL(current_frame->parent, RXVM_TRANSITION_RETURN);
                if (!current_frame) {
                    DEBUG("TRACE - RETURNING FROM MAIN()\n");
                    /* Exiting - grab the int rc */
                    int frame_rc__ = temp_frame->return_reg ? (int)rxvm_get_int(temp_frame->return_reg) : return_rc;
                    if (!rxvm_fiber_active_is_child(context)) {
                        complete_root_arguments(context, temp_frame);
                        arguments_array = 0; /* We have freed it in the loop above */
                    }
                    stack_frame *next_fiber_frame__ = 0;
                    size_t next_fiber_pc__ = 0;
                    int deadlock_sig__ = 0;
                    const char *deadlock_msg__ = 0;
                    int switched__ = context->fibers
                        ? rxvm_fiber_on_root_return(context, temp_frame, frame_rc__, &rc,
                                                    &next_fiber_frame__, &next_fiber_pc__,
                                                    &deadlock_sig__, &deadlock_msg__)
                        : (rc = frame_rc__, 0);
                    free_frame(temp_frame);
                    rxvm_reaper_defer_retirements(context, 1u);
                    if (switched__) {
                        VM_ACTIVATE_FRAME(next_fiber_frame__, RXVM_TRANSITION_RETURN);
                        rxvm_restore_frame_numeric_context(current_frame);
                        VM_SELECT_INDEX(next_fiber_pc__, RXVM_TRANSITION_RETURN);
                        if (deadlock_sig__) SET_SIGNAL_MSG(deadlock_sig__, deadlock_msg__);
                        DISPATCH;
                    }
                    RXVM_HANDLER_FINISH();
                }
                rxvm_restore_frame_numeric_context(current_frame);
                HANDLE_INTERRUPT_ACTION_RETURN()
                free_frame(temp_frame);
                RXVM_AUTO_SUBCALL_RETURN_CHECK();
                VM_SELECT_RETURN(next_pc);
                if (is_interrupt == RXSIGNAL_BREAKPOINT) {
                    VM_RESUME_INTERRUPTED(is_interrupt); /* Bypass the still-pending breakpoint check. */
                }
                DISPATCH;
            }


)

RXVM_HANDLER(RET_FLOAT,
            DEBUG("TRACE - RET %.15g\n", op1F);
            {
                RXVM_INSTRUMENTATION_RETURN(
                        !current_frame->parent
                            ? RXVM_PROFILE_RETURN_TERMINAL_EXTERNAL
                            : (current_frame->return_reg
                                ? RXVM_PROFILE_RETURN_IMMEDIATE
                                : RXVM_PROFILE_RETURN_VALUE_IGNORED));
                /* Where we return to */
                RXVM_INSTRUMENTATION_PANEL_RETURN(
                        !current_frame->parent ? RXVM_PROFILE_RETURN_TERMINAL_EXTERNAL
                        : current_frame->return_reg ? RXVM_PROFILE_RETURN_IMMEDIATE
                                                    : RXVM_PROFILE_RETURN_VALUE_IGNORED,
                        NULL, RXVM_PROFILE_VALUE_SCALAR);
                next_pc = current_frame->return_pc;
                unsigned char is_interrupt = current_frame->is_interrupt;
                /* Set the result register */
                if (current_frame->return_reg) {
                    RXVM_PANEL_COPY_ROLE(RXVM_PANEL_RESULT_COPY);
                    set_float(current_frame->return_reg, op1F);
                    RXVM_PANEL_COPY_BYTES(sizeof(double));
                    RXVM_PANEL_COPY_ROLE(RXVM_PANEL_BODY_COPY);
                }
                /* back to the parents stack frame */
                if (current_frame->invocation) rxvm_invoke_complete(current_frame->invocation, 1);
                temp_frame = current_frame;
                VM_ACTIVATE_FRAME_OR_NULL(current_frame->parent, RXVM_TRANSITION_RETURN);
                if (!current_frame) {
                    DEBUG("TRACE - RETURNING FROM MAIN()\n");
                    if (!rxvm_fiber_active_is_child(context)) {
                        complete_root_arguments(context, temp_frame);
                        arguments_array = 0; /* We have freed it in the loop above */
                    }
                    stack_frame *next_fiber_frame__ = 0;
                    size_t next_fiber_pc__ = 0;
                    int deadlock_sig__ = 0;
                    const char *deadlock_msg__ = 0;
                    int switched__ = context->fibers
                        ? rxvm_fiber_on_root_return(context, temp_frame, 0, &rc,
                                                    &next_fiber_frame__, &next_fiber_pc__,
                                                    &deadlock_sig__, &deadlock_msg__)
                        : (rc = 0, 0);
                    free_frame(temp_frame);
                    rxvm_reaper_defer_retirements(context, 1u);
                    if (switched__) {
                        VM_ACTIVATE_FRAME(next_fiber_frame__, RXVM_TRANSITION_RETURN);
                        rxvm_restore_frame_numeric_context(current_frame);
                        VM_SELECT_INDEX(next_fiber_pc__, RXVM_TRANSITION_RETURN);
                        if (deadlock_sig__) SET_SIGNAL_MSG(deadlock_sig__, deadlock_msg__);
                        DISPATCH;
                    }
                    RXVM_HANDLER_FINISH();
                }
                rxvm_restore_frame_numeric_context(current_frame);
                HANDLE_INTERRUPT_ACTION_RETURN()
                free_frame(temp_frame);
                RXVM_AUTO_SUBCALL_RETURN_CHECK();
                VM_SELECT_RETURN(next_pc);
                if (is_interrupt == RXSIGNAL_BREAKPOINT) {
                    VM_RESUME_INTERRUPTED(is_interrupt); /* Bypass the still-pending breakpoint check. */
                }
                DISPATCH;
            }

            /* ------------------------------------------------------------------------------------
            *  RET_STRING                                                        pej 12. April 2021
            *  -----------------------------------------------------------------------------------
            */

)

RXVM_HANDLER(RET_STRING,
            DEBUG("TRACE - RET \"%.*s\"\n", (int)op1S->string_len, op1S->string);
            {
                RXVM_INSTRUMENTATION_RETURN(
                        !current_frame->parent
                            ? RXVM_PROFILE_RETURN_TERMINAL_EXTERNAL
                            : (current_frame->return_reg
                                ? RXVM_PROFILE_RETURN_IMMEDIATE
                                : RXVM_PROFILE_RETURN_VALUE_IGNORED));
                /* Where we return to */
                RXVM_INSTRUMENTATION_PANEL_RETURN(
                        !current_frame->parent ? RXVM_PROFILE_RETURN_TERMINAL_EXTERNAL
                        : current_frame->return_reg ? RXVM_PROFILE_RETURN_IMMEDIATE
                                                    : RXVM_PROFILE_RETURN_VALUE_IGNORED,
                        NULL, RXVM_PROFILE_VALUE_STRING);
                next_pc = current_frame->return_pc;
                unsigned char is_interrupt = current_frame->is_interrupt;
                /* Set the result register */
                if (current_frame->return_reg) {
                    RXVM_PANEL_COPY_ROLE(RXVM_PANEL_RESULT_COPY);
                    set_const_string(current_frame->return_reg, CONSTSTRING_OP(1));
                    RXVM_PANEL_COPY_ROLE(RXVM_PANEL_BODY_COPY);
                }
                /* back to the parents stack frame */
                if (current_frame->invocation) rxvm_invoke_complete(current_frame->invocation, 1);
                temp_frame = current_frame;
                VM_ACTIVATE_FRAME_OR_NULL(current_frame->parent, RXVM_TRANSITION_RETURN);
                if (!current_frame) {
                    DEBUG("TRACE - RETURNING FROM MAIN()\n");
                    if (!rxvm_fiber_active_is_child(context)) {
                        complete_root_arguments(context, temp_frame);
                        arguments_array = 0;
                    }
                    stack_frame *next_fiber_frame__ = 0;
                    size_t next_fiber_pc__ = 0;
                    int deadlock_sig__ = 0;
                    const char *deadlock_msg__ = 0;
                    int switched__ = context->fibers
                        ? rxvm_fiber_on_root_return(context, temp_frame, 0, &rc,
                                                    &next_fiber_frame__, &next_fiber_pc__,
                                                    &deadlock_sig__, &deadlock_msg__)
                        : (rc = 0, 0);
                    free_frame(temp_frame);
                    rxvm_reaper_defer_retirements(context, 1u);
                    if (switched__) {
                        VM_ACTIVATE_FRAME(next_fiber_frame__, RXVM_TRANSITION_RETURN);
                        rxvm_restore_frame_numeric_context(current_frame);
                        VM_SELECT_INDEX(next_fiber_pc__, RXVM_TRANSITION_RETURN);
                        if (deadlock_sig__) SET_SIGNAL_MSG(deadlock_sig__, deadlock_msg__);
                        DISPATCH;
                    }
                    RXVM_HANDLER_FINISH();
                }
                rxvm_restore_frame_numeric_context(current_frame);
                HANDLE_INTERRUPT_ACTION_RETURN()
                free_frame(temp_frame);
                RXVM_AUTO_SUBCALL_RETURN_CHECK();
                VM_SELECT_RETURN(next_pc);
                if (is_interrupt == RXSIGNAL_BREAKPOINT) {
                    VM_RESUME_INTERRUPTED(is_interrupt); /* Bypass the still-pending breakpoint check. */
                }
                DISPATCH;
            }


)

RXVM_HANDLER(MOVE_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - MOVE R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            move_value(op1R, op2R);
            if (__builtin_expect((op1R->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
                current_frame->reference_lifetime_flags |= RXVM_FRAME_HEAP_HANDLE_DIRTY;
                if (op1R != current_frame->baselocals[REG_IDX(1)]) {
                    stack_frame *hf__ = current_frame->parent;
                    while (hf__) {
                        hf__->reference_lifetime_flags |= RXVM_FRAME_HEAP_HANDLE_DIRTY;
                        hf__ = hf__->parent;
                    }
                }
            }
            DISPATCH;


)

RXVM_HANDLER(REFMAKE_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - MKREF R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                size_t site_index = VM_CANONICAL_INDEX(pc);
                const bin_code *pair = 0;
                int linkattr1_pair = 0;
                void *owner = 0;
                rxvm_ref_owner_kind owner_kind;
                rxvm_reference_cell *cell;
                int current_frame_owner = 0;

                if (site_index >= 4u) {
                    pair = current_canonical_base + site_index - 4u;
                    linkattr1_pair =
                            (pair[0].instruction.opcode == OP_ATTRLINK_REG_REG_REG ||
                             pair[0].instruction.opcode == OP_ATTRLINK_REG_REG_INT) &&
                            pair[0].instruction.no_ops == 3 &&
                            pair[1].index == REG_IDX(2);
                }

                if (linkattr1_pair) {
                    size_t root_register = pair[2].index;
                    rxinteger index = 0;
                    int index_ok = 0;
                    value *root = 0;

                    if (pair[0].instruction.opcode == OP_ATTRLINK_REG_REG_INT) {
                        index = pair[3].iconst;
                        index_ok = 1;
                    } else if (pair[3].index < current_frame->number_locals) {
                        index = rxvm_get_int(current_locals[pair[3].index]);
                        index_ok = 1;
                    }

                    if (index_ok &&
                        root_register < (size_t)rxvm_owned_local_count(current_frame->procedure) &&
                        root_register < current_frame->number_locals) {
                        root = current_locals[root_register];
                        if (root == current_frame->baselocals[root_register] &&
                            index >= 1 && (size_t)index <= rxvm_num_attrs(root) &&
                            rxvm_attr_at(root, (size_t)index - 1u) == op2R) {
                            root->u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
                            owner_kind = RXVM_REF_ATTRIBUTE;
                            current_frame_owner = 1;
                        }
                    }
                } else if (REG_IDX(2) < (size_t)rxvm_owned_local_count(current_frame->procedure) &&
                           REG_IDX(2) < current_frame->number_locals &&
                           current_locals[REG_IDX(2)] ==
                                   current_frame->baselocals[REG_IDX(2)] &&
                           op2R == current_frame->baselocals[REG_IDX(2)]) {
                    owner_kind = RXVM_REF_LOCAL;
                    owner = current_frame;
                    current_frame_owner = 1;
                }

                if (!current_frame_owner) {
                    owner_kind = rxvm_reference_owner_kind_for_storage(current_frame,
                                                                       REG_IDX(2),
                                                                       op2R,
                                                                       &owner);
                }
                cell = rxvm_reference_identity_for_context(&context->references,
                                                           op2R,
                                                           owner_kind,
                                                           owner,
                                                           REG_IDX(2),
                                                           0);
                if (!cell) {
                    SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
                    DISPATCH;
                }

                RXVM_BIND_MKREF(current_frame, op1R, cell, current_frame_owner)
            }
            DISPATCH;


)

RXVM_HANDLER(REFCOPY_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - DEREF R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                rxvm_reference_cell *cell = rxvm_reference_payload_cell(op2R);
                value *target = rxvm_reference_cell_target(cell);
                if (!target) {
                    SET_SIGNAL_MSG(RXSIGNAL_REFERENCE_INVALID, "Reference is invalid");
                    DISPATCH;
                }
                copy_value(op1R, target);
            }
            DISPATCH;


)

RXVM_HANDLER(REFLINK_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - LINKREF R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                rxvm_reference_cell *cell = rxvm_reference_payload_cell(op2R);
                value *target = rxvm_reference_cell_target(cell);
                if (!target) {
                    SET_SIGNAL_MSG(RXSIGNAL_REFERENCE_INVALID, "Reference is invalid");
                    DISPATCH;
                }
                op1R = target;
            }
            DISPATCH;


)

RXVM_HANDLER(REFVALID_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - REFVALID R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                int valid = rxvm_reference_cell_is_valid(rxvm_reference_payload_cell(op2R));
                value_zero(op1R);
                set_int(op1R, valid ? 1 : 0);
            }
            DISPATCH;


)

RXVM_HANDLER(REFSAME_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - REFSAME R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            {
                rxvm_reference_cell *left = rxvm_reference_payload_cell(op2R);
                rxvm_reference_cell *right = rxvm_reference_payload_cell(op3R);
                int same = left && right && left == right;
                value_zero(op1R);
                set_int(op1R, same ? 1 : 0);
            }
            DISPATCH;


)

RXVM_HANDLER(REFEXPIRE_REG, VM_ADVANCE(1);
            DEBUG("TRACE - ENDLIFE R%zu\n", REG_IDX(1));
            release_value_reference_lifetime(op1R);
            DISPATCH;

        /* Link attribute op3 of op2 to op1 */

)

RXVM_HANDLER(ATTRLINK_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - ATTRLINK R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
            {
                rxinteger idx = rxvm_get_int(op3R);
                if (idx < 1 || (uintmax_t)idx > (uintmax_t)rxvm_num_attrs(op2R)) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                                  "Attribute index out of range");
                }
                op2R->u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
                op1R = rxvm_attr_at(op2R, (size_t)idx - 1u);
            }
            DISPATCH;

        /* Link attribute op3 (1 base) of op2 to op1 */

)

RXVM_HANDLER(ATTRLINK_REG_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - ATTRLINK R%zu,R%zu,%d\n", REG_IDX(1), REG_IDX(2), (int)op3I);
            if (op3I < 1 || (uintmax_t)op3I > (uintmax_t)rxvm_num_attrs(op2R)) {
                RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                              "Attribute index out of range");
            }
            op2R->u.obj_inline.reserved |= RXVM_OBJ_FLAG_HAS_ATTRLINK;
            op1R = rxvm_attr_at(op2R, (size_t)op3I - 1u);
            DISPATCH;


)

/* Link op2 to op1 */

RXVM_HANDLER(LINK_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - LINK R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            op1R = op2R;
            DISPATCH;

        /* Link parent-frame-register[op2] to op1 */

)

RXVM_HANDLER(LINKPARENT_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - LINKPARENT R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                stack_frame *parent = current_frame->parent;
                rxinteger idx = rxvm_get_int(op2R);
                if (!parent ||
                    (current_frame->is_interrupt != 0 &&
                     current_frame->is_interrupt != RXSIGNAL_BREAKPOINT)) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(
                            RXSIGNAL_INVALID_ARGUMENTS,
                            "LINKPARENT requires a non-interrupt or breakpoint parent frame");
                }
                if (idx < 0 || (uintmax_t)idx >= (uintmax_t)parent->number_locals) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(
                            RXSIGNAL_OUT_OF_RANGE,
                            "LINKPARENT parent register index out of range");
                }
                op1R = parent->locals[(size_t)idx];
            }
            DISPATCH;

        /* Unlink op1 */

)

RXVM_HANDLER(UNLINK_REG, VM_ADVANCE(1);
            DEBUG("TRACE - UNLINK R%zu\n", REG_IDX(1));
            op1R = (current_frame->baselocals[(pc + 1)->index]);
            DISPATCH;

        /* ------------------------------------------------------------------------------------
         *  GETATTRS_REG_REG Get Number Attributes op1 = op2.num_attributes
         *  ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(GETATTRS_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - GETATTRS R%zu,R%zu\n", REG_IDX(1),REG_IDX(2));
            REG_RETURN_INT((rxinteger)rxvm_num_attrs(op2R))
            DISPATCH;

        /* ------------------------------------------------------------------------------------
         *  GETATTRS_REG_REG_INT Get Number Attributes op1 = op2.num_attributes + op3
         *  ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(GETATTRS_REG_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - GETATTRS R%zu,R%zu,%d\n", REG_IDX(1),REG_IDX(2),(int)op3I);
            REG_RETURN_INT((rxinteger)rxvm_num_attrs(op2R) + op3I)
            DISPATCH;

        /* ------------------------------------------------------------------------------------
         *  SETATTRS_REG_REG Set Number Attributes op1.num_attributes = op2
         * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETATTRS_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SETATTRS R%zu,R%zu\n", REG_IDX(1),REG_IDX(2));
            {
                rxinteger target = op2RI;
                if (target < 0 || (uintmax_t)target > (uintmax_t)RXVM_MAX_ATTRIBUTES) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                                  "Attribute count out of range");
                }
                set_num_attributes(op1R, (size_t)target);
            }
            DISPATCH;

        /* ------------------------------------------------------------------------------------
         *  SETATTRS_REG_INT Set Number Attributes op1.num_attributes = op2
         * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETATTRS_REG_INT, VM_ADVANCE(2);
            DEBUG("TRACE - SETATTRS R%zu,%d\n", REG_IDX(1),(int)op2I);
            if (op2I < 0 || (uintmax_t)op2I > (uintmax_t)RXVM_MAX_ATTRIBUTES) {
                RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                              "Attribute count out of range");
            }
            set_num_attributes(op1R, (size_t)op2I);
            DISPATCH;

        /* ------------------------------------------------------------------------------------
         *  SETATTRS_REG_REG_INT Set Number Attributes op1.num_attributes = op2 + op3
         * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETATTRS_REG_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - SETATTRS R%zu,R%zu,%d\n", REG_IDX(1),REG_IDX(2), (int)op3I);
            {
                rxinteger target;
                if (!rxinteger_checked_add(op2RI, op3I, &target) ||
                    target < 0 || (uintmax_t)target > (uintmax_t)RXVM_MAX_ATTRIBUTES) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                                  "Attribute count out of range");
                }
                set_num_attributes(op1R, (size_t)target);
            }
            DISPATCH;

        /* ------------------------------------------------------------------------------------
         *  SETATTRS_REG_INT_INT Set Number Attributes op1.num_attributes = op2 + op3
         * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(SETATTRS_REG_INT_INT, VM_ADVANCE(3);
            DEBUG("TRACE - SETATTRS R%zu,%d,%d\n", REG_IDX(1),(int)op2I, (int)op3I);
            {
                rxinteger target;
                if (!rxinteger_checked_add(op2I, op3I, &target) ||
                    target < 0 || (uintmax_t)target > (uintmax_t)RXVM_MAX_ATTRIBUTES) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                                  "Attribute count out of range");
                }
                set_num_attributes(op1R, (size_t)target);
            }
            DISPATCH;

        /* ------------------------------------------------------------------------------------
         *  MINATTRS_REG_REG Ensure min number attributes op1.num_attributes >= op2
         * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(MINATTRS_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - MINATTRS R%zu,R%zu\n", REG_IDX(1),REG_IDX(2));
            {
                rxinteger target = op2RI;
                if (target < 0 || (uintmax_t)target > (uintmax_t)RXVM_MAX_ATTRIBUTES) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                                  "Attribute count out of range");
                }
                if ((size_t)target > rxvm_num_attrs(op1R)) {
                    set_num_attributes(op1R, (size_t)target);
                }
            }
            DISPATCH;

        /* ------------------------------------------------------------------------------------
         *  MINATTRS_REG_INT Ensure min number attributes op1.num_attributes >= op2
         * ----------------------------------------------------------------------------------- */

)

RXVM_HANDLER(MINATTRS_REG_INT, VM_ADVANCE(2);
            DEBUG("TRACE - MINATTRS R%zu,%d\n", REG_IDX(1),(int)op2I);
            if (op2I < 0 || (uintmax_t)op2I > (uintmax_t)RXVM_MAX_ATTRIBUTES) {
                RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                              "Attribute count out of range");
            }
            if ((size_t)op2I > rxvm_num_attrs(op1R)) {
                set_num_attributes(op1R, (size_t)op2I);
            }
            DISPATCH;

        /* ------------------------------------------------------------------------------------
         *  MINATTRS_REG_REG_INT Ensure min number attributes op1.num_attributes >= op2 + op3
         * ----------------------------------------------------------------------------------- */

)
