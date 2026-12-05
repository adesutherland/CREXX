/* Virtual activations are private to the recursive research VM. The existing
 * native bodies operate on independent value backing and live borrowed cells.
 * No VM frame is acquired until an exit must preserve an active child. */
enum {
    RXVM_JIT_VIRTUAL_DEPTH = 3,
    RXVM_JIT_VIRTUAL_OWNED = 40,
    RXVM_JIT_VIRTUAL_REGISTERS = 64,
    RXVM_JIT_VIRTUAL_REPORT_SITES = 256,
};

typedef enum rxvm_jit_virtual_refusal {
    RXVM_JIT_VIRTUAL_CYCLE,
    RXVM_JIT_VIRTUAL_DEPTH_LIMIT,
    RXVM_JIT_VIRTUAL_LAYOUT,
    RXVM_JIT_VIRTUAL_SPARE,
    RXVM_JIT_VIRTUAL_BACKING,
    RXVM_JIT_VIRTUAL_ACTIVE_RECYCLER,
    RXVM_JIT_VIRTUAL_REFUSAL_COUNT
} rxvm_jit_virtual_refusal;

typedef struct rxvm_jit_virtual_census {
    size_t module, pc;
    uint64_t activations, returns, materializations;
    uint64_t refused[RXVM_JIT_VIRTUAL_REFUSAL_COUNT];
} rxvm_jit_virtual_census;

typedef struct rxvm_jit_virtual_activation {
    proc_runtime *procedure;
    const rxvm_jit_general_frame *layout;
    stack_frame *spare;
    rxvm_jit_virtual_census *census;
    size_t argument_count, extent;
    uint32_t caller_arg_base;
    bin_code *return_pc;
    value *return_reg;
    numeric_context numeric;
    value *base[RXVM_JIT_VIRTUAL_REGISTERS];
    value *active[RXVM_JIT_VIRTUAL_REGISTERS];
    value owned[RXVM_JIT_VIRTUAL_OWNED + 1]; /* a0 is last active backing. */
} rxvm_jit_virtual_activation;

typedef struct rxvm_jit_virtual_bank {
    rxvm_jit_virtual_activation activations[RXVM_JIT_VIRTUAL_DEPTH];
    uint32_t empty_status;
    const char *report_path;
    uint64_t activations_started, virtual_returns, materializations;
    rxvm_jit_virtual_census targets[RXVM_JIT_VIRTUAL_REPORT_SITES];
    size_t target_count;
    int report_overflow, stack_mode, owner_mode;
} rxvm_jit_virtual_bank;

static rxvm_jit_virtual_bank *rxvm_jit_virtual_create(void) {
    const char *enabled = getenv("CREXX_RXVM_JIT_RECURSIVE_VIRTUAL");
    const char *stack_mode = getenv("CREXX_RXVM_JIT_RECURSIVE_STACK");
    const int lower_stack = stack_mode && strcmp(stack_mode, "1") == 0;
    const char *owner = getenv("CREXX_RXVM_JIT_RECURSIVE_OWNER_FRAMES");
    const char *inlined = getenv("CREXX_RXVM_JIT_RECURSIVE_OWNER_INLINE");
    const int virtual_enabled = enabled && !strcmp(enabled, "1");
    const int defer_owner = !lower_stack && !virtual_enabled && owner && !strcmp(owner, "1") &&
                            (!inlined || strcmp(inlined, "1"));
    if (!lower_stack && !virtual_enabled && !defer_owner) return NULL;
    rxvm_jit_virtual_bank *bank = calloc(1, sizeof(*bank));
    if (!bank) return NULL;
    bank->stack_mode = lower_stack;
    bank->owner_mode = defer_owner;
    for (size_t depth = 0; depth < RXVM_JIT_VIRTUAL_DEPTH; ++depth)
        for (size_t i = 0; i <= RXVM_JIT_VIRTUAL_OWNED; ++i)
            value_init(&bank->activations[depth].owned[i]);
    bank->empty_status = bank->activations[0].owned[0].status.all_type_flags;
    const char *report = getenv("CREXX_RXVM_JIT_RECURSIVE_VIRTUAL_REPORT");
    if (report && *report) bank->report_path = report;
    return bank;
}

static void rxvm_jit_virtual_destroy(rxvm_jit_virtual_bank *bank) {
    if (!bank) return;
    if (bank->report_path) {
        FILE *out = fopen(bank->report_path, "w");
        if (out) {
            fprintf(out, "activations,returns,materializations,overflow,by_target\n"
                    "%llu,%llu,%llu,%d,",
                    (unsigned long long)bank->activations_started,
                    (unsigned long long)bank->virtual_returns,
                    (unsigned long long)bank->materializations, bank->report_overflow);
            for (size_t i = 0; i < bank->target_count; ++i) {
                const rxvm_jit_virtual_census *row = &bank->targets[i];
                fprintf(out, "%s%zu:%zu=%llu:%llu:%llu", i ? "|" : "", row->module, row->pc,
                        (unsigned long long)row->activations, (unsigned long long)row->returns,
                        (unsigned long long)row->materializations);
                for (size_t j = 0; j < RXVM_JIT_VIRTUAL_REFUSAL_COUNT; ++j)
                    fprintf(out, ":%llu", (unsigned long long)row->refused[j]);
            }
            fputc('\n', out);
            (void)fclose(out);
        }
    }
    free(bank);
}

RX_INLINE rxvm_jit_virtual_activation *rxvm_jit_virtual_top(rxvm_jit_general_run *run) {
    return &run->virtual_bank->activations[run->virtual_depth - 1];
}

RX_INLINE void rxvm_jit_virtual_select(rxvm_jit_state *state,
                                       rxvm_jit_virtual_activation *activation) {
    state->locals = activation->active;
    state->recursive_base = activation->base;
    state->recursive_numeric = &activation->numeric;
}

static rxvm_jit_virtual_census *rxvm_jit_virtual_target(rxvm_jit_virtual_bank *bank,
                                                         const proc_runtime *procedure) {
    const size_t module = procedure->binarySpace->module->module_number;
    const size_t pc = procedure->start;
    for (size_t i = 0; i < bank->target_count; ++i)
        if (bank->targets[i].module == module && bank->targets[i].pc == pc)
            return &bank->targets[i];
    if (bank->target_count == RXVM_JIT_VIRTUAL_REPORT_SITES) {
        bank->report_overflow = 1;
        return NULL;
    }
    rxvm_jit_virtual_census *census = &bank->targets[bank->target_count++];
    census->module = module;
    census->pc = pc;
    return census;
}

RX_INLINE stack_frame *rxvm_jit_virtual_decline(rxvm_jit_virtual_census *census,
                                       rxvm_jit_virtual_refusal reason) {
    if (census) ++census->refused[reason];
    return NULL;
}

static stack_frame *rxvm_jit_virtual_spare(const rxvm_jit_general_run *run,
        proc_runtime *procedure, const rxvm_jit_general_frame *layout,
        size_t callee, size_t argument_count, unsigned call_form, rxvm_jit_virtual_census *census) {
    const rxvm_jit_virtual_bank *bank = run->virtual_bank;
    const size_t extent = layout->argument_reg + argument_count;
    if (callee < run->recursive_group->cycle_count)
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_CYCLE);
    if (run->virtual_depth == RXVM_JIT_VIRTUAL_DEPTH)
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_DEPTH_LIMIT);
    if (call_form == RXVM_JIT_SWAPPED_CALL ||
        argument_count > NOMINAL_NUM_ARGS || extent > RXVM_JIT_VIRTUAL_REGISTERS ||
        layout->locals_count > extent || layout->owned_locals > RXVM_JIT_VIRTUAL_OWNED ||
        layout->owned_locals != (size_t)procedure->locals)
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_LAYOUT);
    stack_frame *spare = *procedure->frame_free_list;
    if (!spare || spare->nominal_number_locals < extent)
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_SPARE);
    if (!rxvm_jit_general_can_reset_a0(spare->baselocals[layout->argument_reg - 1]))
        return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_BACKING);
    /* Exact materialization writes only scalar storage. Admit a spare whose
     * owned cells can be prepared without retiring identities or calling a
     * native finalizer. Do not consult global callback/finalizer residency. */
    for (size_t i = 0; i < layout->owned_locals; ++i) {
        const value *owned = spare->baselocals[i];
        if (!rxvm_jit_fused_can_discard(owned) || owned->reference_identity || owned->reference_payload)
            return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_BACKING);
    }

    /* Canonical child creation can reuse one warm frame per procedure with
     * this nominal extent. No foreign call runs while virtual frames are
     * active, so those recycled heads stay available for a cold exit. */
    for (size_t i = 0; i < run->virtual_depth; ++i)
        if (bank->activations[i].procedure->frame_free_list == procedure->frame_free_list)
            return rxvm_jit_virtual_decline(census, RXVM_JIT_VIRTUAL_ACTIVE_RECYCLER);

    return spare;
}

static int rxvm_jit_virtual_push(rxvm_jit_general_run *run, rxvm_jit_state *state,
        proc_runtime *procedure, const rxvm_jit_general_frame *layout,
        size_t callee, size_t argument_count, unsigned call_form,
        value *const *arguments, value *result,
        uint32_t argument_base, bin_code *return_pc, int stack_only) {
    rxvm_jit_virtual_bank *bank = run->virtual_bank;
    rxvm_jit_virtual_census *census = bank->report_path
            ? rxvm_jit_virtual_target(bank, procedure) : NULL;
    stack_frame *spare = rxvm_jit_virtual_spare(run, procedure, layout, callee,
                                               argument_count, call_form, census);
    if (!spare) return 0;
    const size_t extent = layout->argument_reg + argument_count;
    const numeric_context inherited = *(numeric_context *)state->recursive_numeric;
    rxvm_jit_virtual_activation *activation = &bank->activations[run->virtual_depth++];
    activation->procedure = procedure;
    activation->layout = layout;
    activation->spare = spare;
    activation->census = census;
    activation->argument_count = argument_count;
    activation->extent = extent;
    activation->caller_arg_base = argument_base;
    activation->numeric = inherited;
    activation->return_pc = return_pc;
    activation->return_reg = result;
    for (size_t i = 0; !stack_only && i < layout->owned_locals; ++i) {
        value *owned = &activation->owned[i];
        /* Admitted instructions only write the integer and status components
         * of private cells. Helpers that would allocate or retain side-exit. */
        owned->int_value = 0;
        owned->status.all_type_flags = bank->empty_status;
        activation->active[i] = activation->base[i] = owned;
    }
    module *mod = procedure->binarySpace->module;
    const size_t a0 = layout->argument_reg - 1;
    for (size_t i = layout->owned_locals; i < a0; ++i)
        activation->active[i] = activation->base[i] = mod->globals[i - layout->owned_locals];
    value *count = &activation->owned[layout->owned_locals];
    count->int_value = (rxinteger)argument_count;
    count->status.all_type_flags = bank->empty_status;
    activation->active[a0] = activation->base[a0] = count;
    for (size_t i = 0; i < argument_count; ++i)
        activation->active[layout->argument_reg + i] = activation->base[layout->argument_reg + i] =
                arguments[i];
    rxvm_jit_virtual_select(state, activation);
    if (census) ++census->activations;
    if (bank->report_path) ++bank->activations_started;
    return 1;
}

static int rxvm_jit_virtual_plain_value(const value *cell) {
    return cell && !cell->reference_payload && !cell->reference_identity &&
           !rxvm_value_native_ops(cell) && !cell->object_type && !cell->float_value &&
           !cell->num_attributes && !cell->binary_length && !cell->string_length &&
           !rxvm_value_decimal_length(cell);
}

static int rxvm_jit_execute_virtual_helper(rxvm_jit_general_run *run, int opcode, size_t pc) {
    rxvm_jit_virtual_activation *activation = rxvm_jit_virtual_top(run);
    const bin_space *space = activation->procedure->binarySpace;
    const bin_code *instruction = space->binary + pc;
    if (opcode != OP_NULL_REG && opcode != OP_SEQ_REG_REG_STRING &&
        opcode != OP_SNE_REG_REG_STRING)
        return RXVM_JIT_GENERAL_HELPER_GUARD;

    value *result = activation->active[instruction[1].index];
    if (opcode == OP_NULL_REG) {
        if (!rxvm_jit_virtual_plain_value(result)) return RXVM_JIT_GENERAL_HELPER_GUARD;
        value_zero(result);
    } else {
        value *source = activation->active[instruction[2].index];
        if (!source || !result || !rxvm_jit_general_can_replace(result))
            return RXVM_JIT_GENERAL_HELPER_GUARD;
        string_constant *literal = (string_constant *)(space->const_pool + instruction[3].index);
        const int equal = string_cmp_const(source, literal) == 0;
        set_int(result, opcode == OP_SEQ_REG_REG_STRING ? equal : !equal);
    }
    return RXVM_JIT_GENERAL_HELPER_RETIRED;
}

/* Borrowed cells may name an older activation's unboxed backing. Rebind them
 * to their reconstructed owner without altering any surviving real value. */
static value *rxvm_jit_virtual_translate(const rxvm_jit_virtual_bank *bank,
        stack_frame *const *real, size_t count, value *slot) {
    for (size_t depth = 0; depth < count; ++depth) {
        const rxvm_jit_virtual_activation *activation = &bank->activations[depth];
        const size_t owned = activation->layout->owned_locals;
        if (slot == &activation->owned[owned])
            return real[depth]->baselocals[activation->layout->argument_reg - 1];
        for (size_t i = 0; i < owned; ++i)
            if (slot == &activation->owned[i]) return real[depth]->baselocals[i];
    }
    return slot;
}

static int rxvm_jit_virtual_materialize(rxvm_jit_general_run *run) {
    rxvm_jit_virtual_bank *bank = run->virtual_bank;
    stack_frame *real[RXVM_JIT_VIRTUAL_DEPTH];
    stack_frame *parent = run->recursive_frame;
    for (size_t depth = 0; depth < run->virtual_depth; ++depth) {
        const rxvm_jit_virtual_activation *activation = &bank->activations[depth];
        const rxvm_jit_general_frame *layout = activation->layout;
        /* No frame-owning code runs until this translation. Keep the
         * invariant explicit before any materialization can allocate. */
        if (*activation->procedure->frame_free_list != activation->spare) return 0;
        value *result = rxvm_jit_virtual_translate(bank, real, depth, activation->return_reg);
        stack_frame *frame = frame_f_prepare(activation->procedure, (int)activation->argument_count,
                                            parent, activation->return_pc, result, 0);
        if (!frame) return 0;
        real[depth] = frame;
        for (size_t i = 0; i < layout->owned_locals; ++i)
            copy_value(frame->baselocals[i], &bank->activations[depth].owned[i]);
        const size_t a0 = layout->argument_reg - 1;
        copy_value(frame->baselocals[a0], &bank->activations[depth].owned[layout->owned_locals]);
        for (size_t i = layout->argument_reg; i < activation->extent; ++i)
            frame->baselocals[i] = rxvm_jit_virtual_translate(bank, real, depth, activation->base[i]);
        for (size_t i = 0; i < activation->extent; ++i)
            frame->locals[i] = rxvm_jit_virtual_translate(bank, real, depth + 1, activation->active[i]);
        frame->caller_arg_base = activation->caller_arg_base;
        frame->num_context = activation->numeric;
        parent = frame;
        run->recursive_frame = frame;
        if (activation->census) ++activation->census->materializations;
    }
    if (bank->report_path) bank->materializations += run->virtual_depth;
    run->virtual_depth = 0;
    return 1;
}
