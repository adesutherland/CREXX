/* Included by the research switch owner after the outlined RXVM handlers. */
typedef struct {
    rxvm_handler_state handler;
    bin_code *image;
    bin_code *pc, *next_pc, *fault_pc;
    stack_frame *frame;
    value **locals;
    unsigned char *const_pool;
    int decimal_allowed;
    rxvm_jit_general_fault fault;
} rxvm_jit_general_run;

RX_INLINE int rxvm_jit_owned_decimal_provider(const rxvm_context *vm,
        const stack_frame *frame) {
    /* Admit the owned, static provider. Dynamic providers can have callouts
     * beyond the effects of the VM's ordinary decimal operations. */
    const rxvmplugin_instance *decimal = &vm->plugin_instances.entries[RXVM_PLUGIN_DECIMAL];
    return frame->decimal && decimal->plugin == &frame->decimal->base &&
           decimal->descriptor && !decimal->descriptor->library &&
           strcmp(decimal->descriptor->name, "decnumber") == 0 &&
           frame->decimal->base.version &&
           strcmp(frame->decimal->base.version, "Plugin:0.1 Library:3.64") == 0;
}

static void rxvm_jit_prepare_general(rxvm_jit_general_run *run, rxvm_context *vm,
        volatile sig_atomic_t *pending, value **interrupt_object,
        value *diagnostic_owners) {
    run->handler = (rxvm_handler_state) {
#if RXVM_HANDLER_USE_POINTER_FACADE
        .pc = &run->pc, .next_pc = &run->next_pc, .interrupted_pc = &run->fault_pc,
        .current_execution_base = &run->image, .current_frame = &run->frame,
        .current_locals = &run->locals, .current_const_pool = &run->const_pool,
#else
        .current_execution_base = run->image, .current_frame = run->frame,
        .current_locals = run->locals, .current_const_pool = run->const_pool,
#endif
        .context = vm, .pending_interrupts = pending,
        .interrupt_object = interrupt_object, .diagnostic_owners = diagnostic_owners,
        .jit_general_fault = &run->fault,
    };
    run->decimal_allowed = rxvm_jit_owned_decimal_provider(vm, run->frame);
}

RX_INLINE int rxvm_jit_general_can_replace(const value *v) {
    /* Releasing a native payload or a reference can run external cleanup. */
    return !v->reference_payload && !rxvm_value_native_ops(v);
}

static int rxvm_jit_general_can_set_stem(value *stem, const value *key) {
    rxstem_header header;
    uint32_t found;

    /* The preflight must be read-only. Lazy initialization and insertion may
     * grow or recycle attributes containing provider-managed values. */
    if (!stem->binary_length || !rxvm_jit_general_can_replace(stem)) return 0;
#ifndef NUTF8
    if (!has_utf8_valid_count_or_empty(key)) return 0;
#endif
    if (rxstem_load(stem, &header) != RXSTEM_OK) return 0;
    const rxstem_key_parts parts = rxstem_one_part(key);
    if (rxstem_find(stem, &header, &parts, rxstem_hash_parts(&parts), &found) != RXSTEM_OK ||
        found == UINT32_MAX) return 0;
    return rxvm_jit_general_can_replace(
            stem->attributes[RXSTEM_VALUES_ATTRIBUTE]->attributes[found]);
}

/* Each helper address is bound once at decode. The existing handler consumes
 * prepared operands and writes to the live frame. The admitted operations
 * signal only through the staged message and plugin fault paths. An external
 * event is checked by the next generated boundary. */
#if RXVM_HANDLER_USE_POINTER_FACADE
#define RXVM_JIT_GENERAL_SET_PC(run_, instruction_) (run_)->pc = (instruction_)
#define RXVM_JIT_GENERAL_SAVE_FAULT(run_) ((void)0)
#else
#define RXVM_JIT_GENERAL_SET_PC(run_, instruction_) (run_)->handler.pc = (instruction_)
#define RXVM_JIT_GENERAL_SAVE_FAULT(run_)                                       \
    (run_)->fault_pc = (run_)->handler.interrupted_pc;                         \
    (run_)->next_pc = (run_)->handler.next_pc
#endif

#define RXVM_JIT_GENERAL_VALUE(operand_) run->locals[instruction[operand_].index]
#define RXVM_JIT_GENERAL_HELPER(name_, registers_, guard_)                       \
    static int rxvm_jit_general_##name_(void *opaque, size_t canonical_pc) {     \
        rxvm_jit_general_run *run = opaque;                                      \
        bin_code *instruction = run->image + canonical_pc;                      \
        for (size_t operand = 1; operand <= (registers_); ++operand) {           \
            if (!RXVM_JIT_GENERAL_VALUE(operand))                                \
                return RXVM_JIT_GENERAL_HELPER_GUARD;                            \
        }                                                                       \
        if (!(guard_)) return RXVM_JIT_GENERAL_HELPER_GUARD;                      \
        RXVM_JIT_GENERAL_SET_PC(run, instruction);                               \
        rxvm_handler_##name_(&run->handler);                                     \
        RXVM_JIT_GENERAL_SAVE_FAULT(run);                                       \
        return run->fault_pc ? RXVM_JIT_GENERAL_HELPER_SIGNAL                    \
                             : RXVM_JIT_GENERAL_HELPER_RETIRED;                 \
    }

#define RXVM_JIT_GENERAL_SCALAR_DESTINATION()                                   \
    rxvm_jit_general_can_replace(RXVM_JIT_GENERAL_VALUE(1))
#define RXVM_JIT_GENERAL_DECIMAL_COMPARE()                                      \
    (run->decimal_allowed && RXVM_JIT_GENERAL_SCALAR_DESTINATION())

#define RXVM_JIT_GENERAL_OPERATIONS(operation_)                                  \
    operation_(DGT_REG_REG_REG, 3, RXVM_JIT_GENERAL_DECIMAL_COMPARE())             \
    operation_(DLT_REG_REG_REG, 3, RXVM_JIT_GENERAL_DECIMAL_COMPARE())             \
    operation_(DEQ_REG_REG_REG, 3, RXVM_JIT_GENERAL_DECIMAL_COMPARE())             \
    operation_(DADD_REG_REG_REG, 3, run->decimal_allowed)                         \
    operation_(DCOPY_REG_REG, 2, 1)                                               \
    operation_(DTOS_REG, 1, run->decimal_allowed)                                 \
    operation_(STOD_REG, 1, run->decimal_allowed)                                 \
    operation_(SCOPY_REG_REG, 2, 1)                                               \
    operation_(STRLEN_REG_REG, 2, 1)                                              \
    operation_(REQ_REG_REG_STRING, 2, RXVM_JIT_GENERAL_SCALAR_DESTINATION())       \
    operation_(STEMGET_REG_REG_REG, 3, RXVM_JIT_GENERAL_SCALAR_DESTINATION() &&    \
            RXVM_JIT_GENERAL_VALUE(2)->binary_length &&                           \
            rxvm_jit_general_can_replace(RXVM_JIT_GENERAL_VALUE(2)))              \
    operation_(STEMSET_REG_REG_REG, 3, rxvm_jit_general_can_set_stem(             \
            RXVM_JIT_GENERAL_VALUE(1), RXVM_JIT_GENERAL_VALUE(2)))

RXVM_JIT_GENERAL_OPERATIONS(RXVM_JIT_GENERAL_HELPER)

#undef RXVM_JIT_GENERAL_DECIMAL_COMPARE
#undef RXVM_JIT_GENERAL_SCALAR_DESTINATION
#undef RXVM_JIT_GENERAL_HELPER
#undef RXVM_JIT_GENERAL_VALUE
#undef RXVM_JIT_GENERAL_SAVE_FAULT
#undef RXVM_JIT_GENERAL_SET_PC

rxvm_jit_general_helper rxvm_jit_general_helper_for(int opcode) {
    switch (opcode) {
#define RXVM_JIT_GENERAL_MATCH(name_, registers_, guard_)                        \
    case OP_##name_: return rxvm_jit_general_##name_;
    RXVM_JIT_GENERAL_OPERATIONS(RXVM_JIT_GENERAL_MATCH)
#undef RXVM_JIT_GENERAL_MATCH
    default: return NULL;
    }
}
#undef RXVM_JIT_GENERAL_OPERATIONS
