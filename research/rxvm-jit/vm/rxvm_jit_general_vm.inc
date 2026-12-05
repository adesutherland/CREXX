/* Included by the research switch owner after its handler and frame helpers. */
#include "rxvm_jit_owner_inline.h"
_Static_assert((unsigned)RXVM_JIT_REFERENCE_DIRTY == (unsigned)RXVM_FRAME_REFERENCE_DIRTY,
               "native reference bind must use the VM lifetime bit");

typedef struct {
    const rxvm_jit_general *general;
    rxvm_jit_state *state;
    stack_frame *frames[RXVM_JIT_GENERAL_MAX_FRAMES];
    rxvm_jit_general_live_frame live[RXVM_JIT_GENERAL_MAX_FRAMES];
    stack_frame *reserved[RXVM_JIT_GENERAL_MAX_FRAMES - 1];
    size_t reserved_count;
} rxvm_jit_general_frames;

enum { RXVM_JIT_OWNER_FRAME_DEPTH = 3 };

typedef struct {
    stack_frame *frame;
    struct rxvm_jit_virtual_census *census;
    const rxvm_jit_general_frame *layout;
    bin_code *return_pc;
    value *return_reg;
    uint32_t caller_arg_base;
    unsigned init;
} rxvm_jit_owner_activation;

typedef struct {
    rxvm_handler_state handler;
    rxvm_jit_general_frames *cross;
    bin_code *image, *canonical;
    bin_code *pc, *next_pc, *fault_pc;
    stack_frame *frame;
    stack_frame *recursive_frame;
    bin_code *recursive_return_pc;
    struct rxvm_jit_virtual_bank *virtual_bank;
    const rxvm_jit_recursive *recursive_group;
    uint64_t direct_pair_generation;
    unsigned int virtual_depth;
    unsigned int owner_frame_depth;
    rxvm_jit_owner_activation owner_frames[RXVM_JIT_OWNER_FRAME_DEPTH];
    bin_space *space;
    value **locals;
    value *scratch;
    unsigned char *const_pool;
    module *module;
    int decimal_allowed;
    rxvm_jit_general_fault fault;
} rxvm_jit_general_run;

RX_INLINE void rxvm_jit_general_sync_decimal(stack_frame *frame) {
    rxvm_restore_frame_numeric_context(frame);
}

RX_INLINE void rxvm_jit_general_bind_frame(rxvm_jit_general_run *run,
                                           stack_frame *frame) {
    bin_space *space = frame->procedure->binarySpace;
    run->frame = frame;
    run->space = space;
    run->image = space->module->execution_image;
    run->canonical = space->binary;
    run->module = space->module;
    run->locals = frame->locals;
    run->const_pool = space->const_pool;
#if !RXVM_HANDLER_USE_POINTER_FACADE
    run->handler.current_binary_space = space;
    run->handler.current_execution_base = run->image;
    run->handler.current_canonical_base = run->canonical;
    run->handler.current_frame = frame;
    run->handler.current_locals = run->locals;
    run->handler.current_module = run->module;
    run->handler.current_const_pool = run->const_pool;
#endif
}

#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
static void rxvm_jit_prepare_general(rxvm_jit_general_run *run, rxvm_context *vm,
        volatile sig_atomic_t *pending, value **interrupt_object,
        value *diagnostic_owners) {
    run->handler = (rxvm_handler_state) {
#if RXVM_HANDLER_USE_POINTER_FACADE
        .pc = &run->pc, .next_pc = &run->next_pc, .interrupted_pc = &run->fault_pc,
        .current_binary_space = &run->space,
        .current_execution_base = &run->image, .current_frame = &run->frame,
        .current_canonical_base = &run->canonical, .current_module = &run->module,
        .current_locals = &run->locals, .current_const_pool = &run->const_pool,
        .work1 = &run->scratch,
#else
        .work1 = run->scratch,
#endif
        .context = vm, .pending_interrupts = pending,
        .interrupt_object = interrupt_object, .diagnostic_owners = diagnostic_owners,
        .jit_general_fault = &run->fault,
    };
    rxvm_jit_general_bind_frame(run, run->frame);
}
#endif

RX_INLINE void rxvm_jit_general_select_helper_frame(rxvm_jit_general_run *run) {
    if (run->recursive_frame) {
        if (run->frame != run->recursive_frame) rxvm_jit_general_bind_frame(run, run->recursive_frame);
    } else if (run->cross) {
        stack_frame *frame = run->cross->frames[run->cross->state->general_frame];
        if (run->frame != frame) rxvm_jit_general_bind_frame(run, frame);
    }
}

RX_INLINE int rxvm_jit_general_enable_decimal(rxvm_jit_general_run *run) {
    if (!run->decimal_allowed || run->owner_frame_depth ||
        (run->recursive_group && run->recursive_group->owner_inline &&
         run->recursive_group->owner_inline->depth)) return 0;
    if (run->cross || run->recursive_frame) rxvm_jit_general_sync_decimal(run->frame);
    return 1;
}

RX_INLINE int rxvm_jit_general_can_replace(const value *v) {
    /* Releasing a native payload or a reference can run external cleanup. */
    return !v->reference_payload && !rxvm_value_native_ops(v);
}

static int rxvm_jit_general_can_zero(value *const *locals,
                                    const bin_code *instruction, size_t count) {
    /* Preflight every operand before the handler can write. Active attributes
     * can reach native finalizers. The handler owns reference retains, sticky
     * buffers, and ordered resets even when multiple operands share a cell. */
    for (size_t i = 1; i <= count; ++i) {
        const value *v = locals[instruction[i].index];
        if (!v || v->num_attributes || rxvm_value_native_ops(v)) return 0;
    }
    return 1;
}

static int rxvm_jit_general_can_get_string_attr(const value *object, rxinteger index) {
    /* The handler owns the out-of-range signal and its continuation. */
    return index < 1 || (uint64_t)index > object->num_attributes ||
           (object->attributes && object->attributes[(size_t)index - 1]);
}

static int rxvm_jit_general_can_minlinkattr1(const value *object, const value *base,
                                             rxinteger offset) {
    if (!object || !base) return 0;
    rxinteger index;
    if (!rxinteger_checked_add(base->int_value, offset, &index)) return 1;
    /* The legacy handler converts a negative index to size_t in its growth
     * test. Leave that case and malformed in-range storage to the VM. */
    if (index < 0 || (uint64_t)index > SIZE_MAX) return 0;
    return !index || (size_t)index > object->num_attributes;
}

static int rxvm_jit_general_can_recycle(const value *v) {
    if (!rxvm_jit_general_can_replace(v)) return 0;
    for (size_t i = 0; i < v->max_num_attributes; ++i) {
        const value *child = v->unlinked_attributes[i];
        if (child && !rxvm_jit_general_can_recycle(child)) return 0;
    }
    return 1;
}

/* The stock growth code reclaims inactive owned cells. Check only those that
 * the operation can reclaim, including their inactive descendants. */
static int rxvm_jit_general_can_resize_stem_attributes(const value *v,
                                                       size_t count) {
    if (v->num_attributes > count) return 0;
    if (count > v->max_num_attributes) count = v->max_num_attributes;
    for (size_t i = v->num_attributes; i < count; ++i) {
        if (!rxvm_jit_general_can_recycle(v->unlinked_attributes[i])) return 0;
    }
    return 1;
}

static int rxvm_jit_general_can_init_stem(const value *stem) {
    return !stem->num_attributes && rxvm_jit_general_can_resize_stem_attributes(
            stem, RXSTEM_ATTRIBUTE_COUNT);
}

static int rxvm_jit_general_can_set_stem(value *stem, const value *key) {
    if (!rxvm_jit_general_can_replace(stem)) return 0;
    /* rxstem_load lazily initializes an empty cell. Keep that write, and
     * any allocation failure, in the handler after this read-only guard. */
    if (!stem->binary_length) return rxvm_jit_general_can_init_stem(stem);
    rxstem_header header;
    if (rxstem_load(stem, &header) != RXSTEM_OK) return 0;

    uint32_t found;
    const rxstem_key_parts parts = rxstem_one_part(key);
    if (rxstem_find(stem, &header, &parts, rxstem_hash_parts(&parts), &found) != RXSTEM_OK)
        return 0;
    const value *values = stem->attributes[RXSTEM_VALUES_ATTRIBUTE];
    if (found != UINT32_MAX) return rxvm_jit_general_can_replace(values->attributes[found]);
    if (header.count == UINT32_MAX) return 1; /* The handler reports overflow. */

    const value *keys = stem->attributes[RXSTEM_KEYS_ATTRIBUTE];
    return keys->num_attributes == header.count && values->num_attributes == header.count &&
           rxvm_jit_general_can_resize_stem_attributes(keys, (size_t)header.count + 1) &&
           rxvm_jit_general_can_resize_stem_attributes(values, (size_t)header.count + 1);
}

static int rxvm_jit_general_can_reset_stem(value *stem) {
    if (!rxvm_jit_general_can_replace(stem)) return 0;
    if (!stem->binary_length) return rxvm_jit_general_can_init_stem(stem);
    rxstem_header header;
    return rxstem_load(stem, &header) == RXSTEM_OK && rxvm_jit_general_can_replace(
            stem->attributes[RXSTEM_DEFAULT_ATTRIBUTE]);
}

#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
static int rxvm_jit_execute_virtual_helper(rxvm_jit_general_run *, int opcode, size_t pc);
#define RXVM_JIT_VIRTUAL_HELPER(run_, opcode_, pc_)                             \
    if ((run_)->virtual_depth)                                                 \
        return rxvm_jit_execute_virtual_helper((run_), (opcode_), (pc_));
#else
#define RXVM_JIT_VIRTUAL_HELPER(run_, opcode_, pc_)
#endif

/* Each helper address is bound once at decode. The existing handler consumes
 * prepared operands and writes to the live frame. The admitted operations
 * use only staged synchronous faults that end the instruction. An external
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
#define RXVM_JIT_GENERAL_CONSTANT(operand_)                                     \
    ((const string_constant *)(run->const_pool + instruction[operand_].index))
#define RXVM_JIT_GENERAL_HELPER(name_, registers_, guard_)                       \
    static int rxvm_jit_general_##name_(void *opaque, size_t canonical_pc) {     \
        rxvm_jit_general_run *run = opaque;                                      \
        RXVM_JIT_VIRTUAL_HELPER(run, OP_##name_, canonical_pc)                   \
        rxvm_jit_general_select_helper_frame(run);                               \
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
#define RXVM_JIT_GENERAL_PARSE_DESTINATIONS(count_)                             \
    (RXVM_JIT_GENERAL_SCALAR_DESTINATION() &&                                   \
     rxvm_jit_general_can_replace(RXVM_JIT_GENERAL_VALUE(2)) &&                  \
     ((count_) == 2 || rxvm_jit_general_can_replace(RXVM_JIT_GENERAL_VALUE(3))))
#define RXVM_JIT_GENERAL_CONCAT_FITS(left_, right_)                             \
    ((right_) <= UINT32_MAX && (left_) <= UINT32_MAX - (right_))
#define RXVM_JIT_GENERAL_DECIMAL_COMPARE()                                      \
    (RXVM_JIT_GENERAL_SCALAR_DESTINATION() && rxvm_jit_general_enable_decimal(run))

/* LOADSETTP2 can release its payload as ordinary cleanup. The canonical
 * handler then applies the flags to the live binding, which may share a cell. */
#define RXVM_JIT_GENERAL_OPERATIONS(operation_)                                  \
    operation_(DGT_REG_REG_REG, 3, RXVM_JIT_GENERAL_DECIMAL_COMPARE())             \
    operation_(DLT_REG_REG_REG, 3, RXVM_JIT_GENERAL_DECIMAL_COMPARE())             \
    operation_(DEQ_REG_REG_REG, 3, RXVM_JIT_GENERAL_DECIMAL_COMPARE())             \
    operation_(DADD_REG_REG_REG, 3, rxvm_jit_general_enable_decimal(run))         \
    operation_(DMULT_REG_REG_REG, 3, RXVM_JIT_GENERAL_VALUE(2)->decimal_value &&   \
            RXVM_JIT_GENERAL_VALUE(3)->decimal_value &&                          \
            RXVM_JIT_GENERAL_DECIMAL_COMPARE())                                  \
    operation_(DCOPY_REG_REG, 2, 1)                                               \
    operation_(DTOS_REG, 1, rxvm_jit_general_enable_decimal(run))                 \
    operation_(STOD_REG, 1, rxvm_jit_general_enable_decimal(run))                 \
    operation_(STOI_REG, 1, 1)                                                  \
    operation_(STOI_REG_REG, 2, 1)                                              \
    operation_(ITOS_REG, 1, 1)                                                  \
    operation_(IDIV_REG_REG_REG, 3, RXVM_JIT_GENERAL_SCALAR_DESTINATION())        \
    operation_(IEQ_REG_REG_INT, 2, !rxvm_value_native_ops(RXVM_JIT_GENERAL_VALUE(1))) \
    operation_(LOAD_REG_STRING, 1, RXVM_JIT_GENERAL_SCALAR_DESTINATION())         \
    operation_(LOADSETTP_REG_INT_INT, 1, RXVM_JIT_GENERAL_SCALAR_DESTINATION())   \
    operation_(LOADSETTP_REG_STRING_INT, 1, RXVM_JIT_GENERAL_SCALAR_DESTINATION()) \
    operation_(LOADSETTP2_REG_INT_REG_INT, 1, RXVM_JIT_GENERAL_VALUE(3))           \
    operation_(LOADSETTPSWAP_REG_INT_REG_INT_REG, 1,                             \
            RXVM_JIT_GENERAL_VALUE(3) && RXVM_JIT_GENERAL_VALUE(5) &&            \
            RXVM_JIT_GENERAL_SCALAR_DESTINATION())                               \
    operation_(SWAPN_REG_REG_REG_REG, 4, 1)                                      \
    operation_(SWAPN_REG_REG_REG_REG_REG_REG, 6, 1)                              \
    operation_(SWAPN_REG_REG_REG_REG_REG_REG_REG_REG, 8, 1)                      \
    operation_(SETTPSWAP_REG_INT_REG, 1, RXVM_JIT_GENERAL_VALUE(3))              \
    operation_(SWAPSETTP_REG_REG_REG_INT, 3, 1)                                  \
    operation_(COPY_REG_REG, 2, !rxvm_native_payload_scan_required() || (       \
            rxvm_jit_fused_can_discard(RXVM_JIT_GENERAL_VALUE(1)) &&             \
            rxvm_jit_fused_can_discard(RXVM_JIT_GENERAL_VALUE(2))))               \
    operation_(SCOPY_REG_REG, 2, 1)                                               \
    operation_(MINLINKATTR1_REG_REG_REG_INT, 0, rxvm_jit_general_can_minlinkattr1(   \
            RXVM_JIT_GENERAL_VALUE(2), RXVM_JIT_GENERAL_VALUE(3),                 \
            instruction[4].iconst))                                                \
    operation_(SGETATTR1_REG_INT_REG, 1, RXVM_JIT_GENERAL_VALUE(3) &&               \
            rxvm_jit_general_can_get_string_attr(RXVM_JIT_GENERAL_VALUE(3),       \
                                                instruction[2].iconst))         \
    operation_(CONCAT_REG_REG_REG, 3, RXVM_JIT_GENERAL_SCALAR_DESTINATION() &&    \
            RXVM_JIT_GENERAL_CONCAT_FITS(RXVM_JIT_GENERAL_VALUE(2)->string_length, \
                                        RXVM_JIT_GENERAL_VALUE(3)->string_length)) \
    operation_(CONCAT_REG_REG_STRING, 2, RXVM_JIT_GENERAL_SCALAR_DESTINATION() && \
            RXVM_JIT_GENERAL_CONCAT_FITS(RXVM_JIT_GENERAL_VALUE(2)->string_length, \
                                        RXVM_JIT_GENERAL_CONSTANT(3)->string_len)) \
    operation_(CONCAT_REG_STRING_REG, 1, RXVM_JIT_GENERAL_SCALAR_DESTINATION() && \
            RXVM_JIT_GENERAL_VALUE(3) &&                                        \
            RXVM_JIT_GENERAL_CONCAT_FITS(RXVM_JIT_GENERAL_VALUE(3)->string_length, \
                                        RXVM_JIT_GENERAL_CONSTANT(2)->string_len)) \
    operation_(APPEND_REG_REG, 2, RXVM_JIT_GENERAL_SCALAR_DESTINATION() &&        \
            RXVM_JIT_GENERAL_CONCAT_FITS(RXVM_JIT_GENERAL_VALUE(1)->string_length, \
                                        RXVM_JIT_GENERAL_VALUE(2)->string_length)) \
    operation_(STRLEN_REG_REG, 2, 1)                                              \
    operation_(SNE_REG_REG_STRING, 2, RXVM_JIT_GENERAL_SCALAR_DESTINATION())     \
    operation_(STRPOS_REG_REG_REG, 3, RXVM_JIT_GENERAL_SCALAR_DESTINATION())       \
    operation_(FNDBLNK_REG_REG_REG, 3, RXVM_JIT_GENERAL_SCALAR_DESTINATION() &&    \
            RXVM_JIT_GENERAL_VALUE(3)->int_value >= 0)                           \
    operation_(FNDNBLNK_REG_REG_REG, 3, RXVM_JIT_GENERAL_SCALAR_DESTINATION() &&   \
            RXVM_JIT_GENERAL_VALUE(3)->int_value >= 0)                           \
    operation_(SUBSTRING_REG_REG_REG_REG, 4, RXVM_JIT_GENERAL_SCALAR_DESTINATION()) \
    operation_(NULL_REG, 0, rxvm_jit_general_can_zero(run->locals, instruction, 1)) \
    operation_(REFVALID_REG_REG, 2, rxvm_jit_general_can_zero(run->locals, instruction, 1)) \
    operation_(REFSAME_REG_REG_REG, 3, rxvm_jit_general_can_zero(run->locals, instruction, 1)) \
    operation_(ENDLIFE_REG, 1, 1)                                               \
    operation_(ISINITIALIZED_REG_REG, 2, rxvm_jit_general_can_zero(run->locals, instruction, 1)) \
    /* Only same-graph matching stays in the compiled region. The generic
     * cross-graph path can relink, and resetting an aliased destination can
     * remove the source type before the lookup. */                          \
    operation_(ISTYPE_REG_REG_STRING, 2,                                         \
            RXVM_JIT_GENERAL_VALUE(1) != RXVM_JIT_GENERAL_VALUE(2) &&             \
            RXVM_JIT_GENERAL_VALUE(2)->object_type &&                           \
            RXVM_JIT_GENERAL_VALUE(2)->object_type->graph == runtime_module_graph(run->module) && \
            rxvm_jit_general_can_zero(run->locals, instruction, 1))             \
    operation_(NULLN_REG_REG, 0, rxvm_jit_general_can_zero(                       \
            run->locals, instruction, 2))                                       \
    operation_(NULLN_REG_REG_REG, 0, rxvm_jit_general_can_zero(                   \
            run->locals, instruction, 3))                                       \
    operation_(NULLN_REG_REG_REG_REG, 0, rxvm_jit_general_can_zero(               \
            run->locals, instruction, 4))                                       \
    operation_(REQ_REG_REG_STRING, 2, RXVM_JIT_GENERAL_SCALAR_DESTINATION())       \
    operation_(REQ_REG_REG_REG, 3, RXVM_JIT_GENERAL_SCALAR_DESTINATION())          \
    operation_(RNE_REG_REG_STRING, 2, RXVM_JIT_GENERAL_SCALAR_DESTINATION())       \
    operation_(SEQ_REG_REG_STRING, 2, RXVM_JIT_GENERAL_SCALAR_DESTINATION())       \
    operation_(PARSEPOS2_REG_REG_REG_INT, 3, RXVM_JIT_GENERAL_PARSE_DESTINATIONS(2)) \
    operation_(PARSEWORDS3_REG_REG_REG_REG, 4, RXVM_JIT_GENERAL_PARSE_DESTINATIONS(3)) \
    operation_(PARSEWORDS3D_REG_REG_REG_REG, 4, RXVM_JIT_GENERAL_PARSE_DESTINATIONS(3)) \
    operation_(STEMGET_REG_REG_REG, 3, RXVM_JIT_GENERAL_SCALAR_DESTINATION() &&    \
            RXVM_JIT_GENERAL_VALUE(2)->binary_length &&                           \
            rxvm_jit_general_can_replace(RXVM_JIT_GENERAL_VALUE(2)))              \
    operation_(STEMSET_REG_REG_REG, 3, rxvm_jit_general_can_set_stem(             \
            RXVM_JIT_GENERAL_VALUE(1), RXVM_JIT_GENERAL_VALUE(2)))               \
    operation_(STEMRESET_REG_REG, 2, rxvm_jit_general_can_reset_stem(              \
            RXVM_JIT_GENERAL_VALUE(1)))                                         \
    operation_(MKREF_REG_REG, 2, rxvm_jit_fused_can_discard(                      \
            RXVM_JIT_GENERAL_VALUE(1)))                                         \
    operation_(SIGNAL_STRING_STRING, 0, rxsignal_operand_code(                    \
            RXVM_JIT_GENERAL_CONSTANT(1)->string,                                \
            RXVM_JIT_GENERAL_CONSTANT(1)->string_len) != RXSIGNAL_MAX)

RXVM_JIT_GENERAL_OPERATIONS(RXVM_JIT_GENERAL_HELPER)

RX_INLINE void rxvm_jit_general_finish_itos(value *v, rxvm_string_metric length) {
    rxvm_value_set_string_length_known(v, length);
    string_cache_reset(v);
#ifndef NUTF8
    mark_ascii_string_valid_count(v);
#endif
}

RX_INLINE int rxvm_jit_general_write_small_itos(value *result, value *scratch, rxinteger integer) {
    /* Both significant digits fit, so the canonical formatter selects
     * plain notation. Preserve its normalized scratch and output fields. */
    const unsigned sign = integer < 0;
    const unsigned magnitude = (unsigned)(sign ? -integer : integer);
    const unsigned exponent = magnitude >= 10;
    const rxvm_string_metric coefficient_length = sign + 1 + 2 * exponent;
    /* RexxDecimalFormat reserves coefficient length + exponent digits + 5. */
    if (RXVM_VALUE_STRING_CAPACITY(result) < coefficient_length + 6)
        return RXVM_JIT_GENERAL_HELPER_GUARD;

    char *out = result->string_value;
    char *coefficient = scratch->string_value;
    if (sign) out[0] = coefficient[0] = '-';
    const char first = (char)('0' + (exponent ? magnitude / 10 : magnitude));
    out[sign] = coefficient[sign] = first;
    if (exponent) {
        const char last = (char)('0' + magnitude % 10);
        out[sign + 1] = last;
        coefficient[sign + 1] = '.';
        coefficient[sign + 2] = last;
    }
    const rxvm_string_metric result_length = sign + 1 + exponent;
    out[result_length] = '\0';
    coefficient[coefficient_length] = '\0';
    scratch->int_value = (rxinteger)exponent;
    rxvm_jit_general_finish_itos(scratch, coefficient_length);
    rxvm_jit_general_finish_itos(result, result_length);
    return RXVM_JIT_GENERAL_HELPER_RETIRED;
}

/* Keep the digit buffer and conversion loop off the two-digit path. */
static RXVM_HELPER_NOINLINE int rxvm_jit_general_write_wide_itos(
        value *result, value *scratch, int digits, rxinteger integer) {
    const unsigned sign = integer < 0;
    uint64_t magnitude = (uint64_t)integer;
    if (sign) magnitude = UINT64_C(0) - magnitude;
    if (scratch) {
        static const uint64_t decimal_limit[] = {
            1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000,
            UINT64_C(1000000000), UINT64_C(10000000000), UINT64_C(100000000000),
            UINT64_C(1000000000000), UINT64_C(10000000000000), UINT64_C(100000000000000),
            UINT64_C(1000000000000000), UINT64_C(10000000000000000), UINT64_C(100000000000000000),
        };
        _Static_assert(DIGITS_STRIKE_POINT <= sizeof(decimal_limit) / sizeof(decimal_limit[0]),
                       "plain ITOS needs a decimal limit for every admitted precision");
        if (magnitude >= decimal_limit[digits])
            return RXVM_JIT_GENERAL_HELPER_GUARD;
    }

    /* Convert in pairs. Unsigned subtraction covers INT64_MIN without negating it. */
    char decimal[20];
    char *const end = decimal + sizeof(decimal);
    char *first = end;
    while (magnitude >= 100) {
        const uint64_t quotient = magnitude / 100;
        const unsigned pair = (unsigned)(magnitude - quotient * 100);
        *--first = (char)('0' + pair % 10);
        *--first = (char)('0' + pair / 10);
        magnitude = quotient;
    }
    *--first = (char)('0' + magnitude % 10);
    if (magnitude >= 10) *--first = (char)('0' + magnitude / 10);
    const rxvm_string_metric count = (rxvm_string_metric)(end - first);
    if (sign) *--first = '-';
    const rxvm_string_metric length = count + sign;

    if (scratch) {
        /* With all digits in range, RexxDecimalFormat uses plain notation.
         * Preserve the normalized coefficient and exponent in its scratch. */
        const rxvm_string_metric exponent = count - 1;
        const rxvm_string_metric coefficient_length = length + (exponent != 0);
        const rxvm_string_metric capacity = coefficient_length + 6 + (exponent >= 10);
        if (RXVM_VALUE_STRING_CAPACITY(result) < capacity)
            return RXVM_JIT_GENERAL_HELPER_GUARD;
        char *const coefficient = scratch->string_value;
        const unsigned prefix = sign + 1;
        memcpy(coefficient, first, prefix);
        if (exponent) {
            coefficient[prefix] = '.';
            memcpy(coefficient + prefix + 1, first + prefix, exponent);
        }
        coefficient[coefficient_length] = '\0';
        scratch->int_value = (rxinteger)exponent;
        rxvm_jit_general_finish_itos(scratch, coefficient_length);
    }

    memcpy(result->string_value, first, length);
    result->string_value[length] = '\0';
    rxvm_jit_general_finish_itos(result, length);
    return RXVM_JIT_GENERAL_HELPER_RETIRED;
}

RX_INLINE int rxvm_jit_general_format_itos(void *opaque, size_t canonical_pc, int wide) {
    rxvm_jit_general_run *run = opaque;
    RXVM_JIT_VIRTUAL_HELPER(run, OP_ITOS_REG, canonical_pc)
    rxvm_jit_general_select_helper_frame(run);
    const bin_code *instruction = run->image + canonical_pc;
    value *result = RXVM_JIT_GENERAL_VALUE(1);
    const int digits = run->frame->num_context.digits;
    if (!result || !result->string_value || digits < (wide ? DIGITS_MINIMUM : 2))
        return rxvm_jit_general_ITOS_REG(opaque, canonical_pc);

    const rxinteger integer = result->int_value;
    if (digits >= DIGITS_STRIKE_POINT) {
        if (wide && RXVM_VALUE_STRING_CAPACITY(result) >= SMALLEST_STRING_BUFFER_LENGTH)
            return rxvm_jit_general_write_wide_itos(result, NULL, digits, integer);
    } else {
        value *scratch = run->scratch;
        if (scratch && scratch->string_value && scratch->string_value != result->string_value &&
            RXVM_VALUE_STRING_CAPACITY(scratch) >= SMALLEST_STRING_BUFFER_LENGTH) {
            if (digits >= 2 && integer >= -99 && integer <= 99) {
                if (rxvm_jit_general_write_small_itos(result, scratch, integer))
                    return RXVM_JIT_GENERAL_HELPER_RETIRED;
            } else if (wide && rxvm_jit_general_write_wide_itos(result, scratch, digits, integer)) {
                return RXVM_JIT_GENERAL_HELPER_RETIRED;
            }
        }
    }
    return rxvm_jit_general_ITOS_REG(opaque, canonical_pc);
}

static int rxvm_jit_general_small_itos(void *opaque, size_t canonical_pc) {
    return rxvm_jit_general_format_itos(opaque, canonical_pc, 0);
}

static int rxvm_jit_general_wide_itos(void *opaque, size_t canonical_pc) {
    return rxvm_jit_general_format_itos(opaque, canonical_pc, 1);
}

#include "rxvm_jit_stoi_vm.inc"

static int rxvm_jit_general_swap(void *opaque, size_t canonical_pc) {
    rxvm_jit_general_run *run = opaque;
    RXVM_JIT_VIRTUAL_HELPER(run, OP_SWAP_REG_REG, canonical_pc)
    rxvm_jit_general_select_helper_frame(run);
    const bin_code *instruction = run->image + canonical_pc;
    rxvm_jit_swap_frame_slots(run->frame, instruction[1].index, instruction[2].index);
    return RXVM_JIT_GENERAL_HELPER_RETIRED;
}

/* A read-only lookup returns an in-procedure PC, or -1 so the original
 * instruction handles an external target, malformed table or missing cell. */
static int rxvm_jit_general_jumpr(void *opaque, size_t pc) {
    rxvm_jit_general_run *run = opaque;
    rxvm_jit_general_select_helper_frame(run);
    const bin_code *words = run->canonical + pc;
    const value *key = run->locals[words[1].index];
    if (!key || (key->string_length && !key->string_value)) return -1;
    size_t length = key->string_length, target;
    while (length && key->string_value[length - 1] == ' ') --length;
    string_constant *table = (string_constant *)(run->const_pool + words[2].index);
    int found = rxvm_jtable_lookup(table, (const unsigned char *)key->string_value, length, &target);
    if (found < 0) return -1;
    if (!found) target = pc + 3;
    const proc_runtime *owner = run->frame->procedure;
    return target >= owner->start && target < owner->end && target <= INT_MAX ? (int)target : -1;
}

#undef RXVM_JIT_GENERAL_DECIMAL_COMPARE
#undef RXVM_JIT_GENERAL_CONCAT_FITS
#undef RXVM_JIT_GENERAL_PARSE_DESTINATIONS
#undef RXVM_JIT_GENERAL_SCALAR_DESTINATION
#undef RXVM_JIT_GENERAL_HELPER
#undef RXVM_JIT_VIRTUAL_HELPER
#undef RXVM_JIT_GENERAL_CONSTANT
#undef RXVM_JIT_GENERAL_VALUE
#undef RXVM_JIT_GENERAL_SAVE_FAULT
#undef RXVM_JIT_GENERAL_SET_PC

rxvm_jit_general_helper rxvm_jit_general_helper_for(int opcode, rxvm_jit_itos_mode itos_mode, int fast_stoi) {
    if (opcode == OP_ITOS_REG) {
        if (itos_mode == RXVM_JIT_ITOS_WIDE) return rxvm_jit_general_wide_itos;
        if (itos_mode == RXVM_JIT_ITOS_SMALL) return rxvm_jit_general_small_itos;
    }
    if (fast_stoi && opcode == OP_STOI_REG) return rxvm_jit_general_fast_STOI_REG;
    if (fast_stoi && opcode == OP_STOI_REG_REG) return rxvm_jit_general_fast_STOI_REG_REG;
    switch (opcode) {
#define RXVM_JIT_GENERAL_MATCH(name_, registers_, guard_)                        \
    case OP_##name_: return rxvm_jit_general_##name_;
    RXVM_JIT_GENERAL_OPERATIONS(RXVM_JIT_GENERAL_MATCH)
#undef RXVM_JIT_GENERAL_MATCH
    case OP_SWAP_REG_REG: return rxvm_jit_general_swap;
    case OP_JUMPR_REG_BINARY: return rxvm_jit_general_jumpr;
    default: return NULL;
    }
}
#undef RXVM_JIT_GENERAL_OPERATIONS

#ifndef CREXX_RXVM_JIT_NO_GENERAL_ENTRY
RX_INLINE rxvm_jit_general_live_frame rxvm_jit_general_live_row(stack_frame *frame) {
    return (rxvm_jit_general_live_frame) {
        .locals = frame->locals, .base_locals = frame->baselocals,
        .return_reg = frame->return_reg, .reference_lifetimes = &frame->reference_lifetime_flags,
        .numeric = &frame->num_context,
    };
}

RX_INLINE void rxvm_jit_general_set_active(rxvm_jit_state *state, size_t index) {
    state->locals = state->general_frames[index].locals;
    state->general_frame = (uint32_t)index;
}

RX_INLINE int rxvm_jit_general_can_reset_a0(const value *a0) {
    return rxvm_jit_fused_can_discard(a0) && !a0->reference_payload && !a0->reference_identity;
}

RX_INLINE void rxvm_jit_general_reset_a0(value *a0, size_t argument_count) {
    /* a0 can be reached through a value alias, even without an explicit a0
     * operand. Retain the ordinary logical reset and sticky capacity. */
    value_zero(a0);
    a0->int_value = (rxinteger)argument_count;
}

/* A reserved frame has already released its return-time lifetimes. Refresh
 * the fields a compiled activation can change, retaining ordinary buffers
 * just as the recycler does. The allowed operations cannot replace the
 * interrupt policy, install invocation state, or change the providers. */
static void rxvm_jit_general_refresh_frame(stack_frame *frame, stack_frame *parent,
        const rxvm_jit_general_frame *target, bin_code *return_pc) {
    const size_t argument_reg = target->argument_reg;
    const size_t frame_extent = argument_reg + target->argument_count;
    const rxvm_jit_general_frame_reset *reset = &target->reset;
    if (reset->full) {
        memcpy(frame->locals, frame->baselocals, argument_reg * sizeof(*frame->locals));
        for (size_t i = 0; i < frame_extent; ++i) frame->local_identity[i] = (uint32_t)i;
    } else {
        for (size_t i = 0; i < reset->rebound_count; ++i) {
            const size_t reg = reset->rebound[i];
            frame->locals[reg] = frame->baselocals[reg];
        }
        for (size_t i = 0; i < reset->permuted_count; ++i) {
            const uint32_t reg = reset->permuted[i];
            frame->local_identity[reg] = reg;
        }
    }
    rxvm_jit_general_reset_a0(frame->baselocals[argument_reg - 1], target->argument_count);
    frame->number_locals = frame_extent;
    frame->number_args = target->argument_count;
    frame->num_context = parent->num_context;
    /* These fields are stable across activations at the same call site.
     * A different static context can reuse this procedure's reserved frame. */
    if (reset->full || frame->parent != parent || frame->return_pc != return_pc) {
        frame->parent = parent;
        frame->interrupt_table = parent->interrupt_table;
        frame->is_interrupt = parent->is_interrupt;
        frame->decimal = parent->decimal;
        frame->unicode = parent->unicode;
        frame->return_pc = return_pc;
    }
}

static stack_frame *rxvm_jit_general_reserve_frame(rxvm_jit_general_frames *cross,
        size_t index, proc_runtime *procedure, stack_frame *parent, bin_code *return_pc) {
    const rxvm_jit_general_frame *target = &cross->general->frames[index];
    const size_t argument_reg = target->argument_reg;
    stack_frame *frame = cross->frames[index];
    if (!frame) {
        /* Different call paths into the same procedure share reserved storage.
         * Decode disallows the same procedure twice on the active path. */
        for (size_t i = 0; i < cross->reserved_count; ++i) {
            if (cross->reserved[i]->procedure == procedure) {
                frame = cross->reserved[i];
                break;
            }
        }
    }
    const int recycled = !frame;
    if (recycled) frame = *procedure->frame_free_list;
    if (!frame || frame->nominal_number_locals < argument_reg + target->argument_count ||
        !rxvm_jit_general_can_reset_a0(frame->baselocals[argument_reg - 1])) return NULL;
    if (recycled) {
        /* A native return keeps the child's backing for reactivation. Check
         * it before borrowing when the thread has admitted native payloads.
         * The selected operations cannot add provider-owned child storage. */
        if (!rxvm_jit_can_borrow_frame_payloads(frame)) return NULL;
        /* Leave cold allocation and its signals to the original CALL. */
        frame = frame_f_prepare(procedure, (int)target->argument_count, parent, return_pc, NULL, 0);
        if (!frame) return NULL;
        cross->reserved[cross->reserved_count++] = frame;
    } else {
        rxvm_jit_general_refresh_frame(frame, parent, target, return_pc);
    }
    cross->frames[index] = frame;
    return frame;
}

RX_INLINE value *rxvm_jit_general_swapped_slot(value **locals, size_t index,
        size_t first, size_t second) {
    if (index == first) return locals[second];
    if (index == second) return locals[first];
    return locals[index];
}

static RXVM_HELPER_NOINLINE int rxvm_jit_general_call(rxvm_jit_general_run *run, rxvm_jit_state *state,
        const rxvm_jit_general_node *node) {
    rxvm_jit_general_frames *cross = run->cross;
    const rxvm_jit_general *general = cross->general;
    const size_t child = general->nodes[node->edges[0].node].frame;
    const rxvm_jit_general_frame *target = &general->frames[child];
    stack_frame *parent = cross->frames[node->frame];
    value **locals = parent->locals;
    bin_code *call = (bin_code *)general->frames[node->frame].execution + node->pc;
    proc_runtime *procedure = call[2].handler;
    if (!procedure || procedure != target->procedure) return 0;
    if (!cross->frames[child]) {
        /* The site owner checks the generation before every native entry.
         * Verify each reached image once when binding its frame row. */
        const bin_space *callee_space = procedure->binarySpace;
        if (!callee_space || !procedure->frame_free_list ||
            callee_space->binary != target->canonical ||
            callee_space->module->execution_image != target->execution ||
            procedure->start != target->entry_pc ||
            (size_t)rxvm_owned_local_count(procedure) != target->owned_locals ||
            (size_t)procedure->locals + (size_t)callee_space->globals + 1 != target->argument_reg)
            return 0;
    }

    value *arguments[4];
    value *result = locals[call[1].index];
    size_t argument_base = UINT32_MAX;
    const int swap = target->call_form == RXVM_JIT_SWAPPED_CALL;
    if (target->call_form != RXVM_JIT_FIXED_CALL) {
        const size_t count = call[3].index;
        argument_base = count + 1;
        value *count_cell = swap ? rxvm_jit_general_swapped_slot(locals, count, call[4].index,
                                 call[5].index) : locals[count];
        if (!count_cell || count_cell->int_value != (rxinteger)target->argument_count ||
            !rxvm_call_count_fits(parent, count_cell->int_value, argument_base)) return 0;
        if (swap) {
            arguments[0] = rxvm_jit_general_swapped_slot(locals, argument_base, call[4].index,
                                                        call[5].index);
            result = rxvm_jit_general_swapped_slot(locals, call[1].index, call[4].index, call[5].index);
        } else {
            for (size_t i = 0; i < target->argument_count; ++i) arguments[i] = locals[argument_base + i];
        }
    } else {
        for (size_t i = 0; i < target->argument_count; ++i)
            arguments[i] = locals[call[3 + i].index];
    }
    if (!result) return 0;
    for (size_t i = 0; i < target->argument_count; ++i)
        if (!arguments[i]) return 0;

    bin_code *return_pc = (bin_code *)general->frames[node->frame].execution + target->continuation_pc;
    stack_frame *callee = rxvm_jit_general_reserve_frame(cross, child, procedure, parent, return_pc);
    if (!callee) return 0;
    if (swap) rxvm_jit_swap_frame_slots(parent, call[4].index, call[5].index);
    callee->return_reg = result;
    callee->caller_arg_base = (uint32_t)argument_base;
    for (size_t i = 0; i < target->argument_count; ++i) {
        const size_t reg = target->argument_reg + i;
        callee->baselocals[reg] = callee->locals[reg] = arguments[i];
    }
    if (!cross->live[child].locals) cross->live[child] = rxvm_jit_general_live_row(callee);
    cross->live[child].return_reg = result;
    rxvm_jit_general_set_active(state, child);
    return 1;
}

static int rxvm_jit_general_warm_call1(void *opaque, rxvm_jit_state *state,
        const rxvm_jit_general_frame *target, uint32_t child) {
    rxvm_jit_general_run *run = opaque;
    rxvm_jit_general_frames *cross = run->cross;
    stack_frame *callee = cross->frames[child];
    stack_frame *parent = cross->frames[target->parent];
    const bin_code *call = target->warm_call1_pc;
    if (callee && callee->parent == parent && callee->return_pc == call + 4 &&
        call[2].handler == target->procedure) {
        value *argument = parent->locals[target->warm_argument];
        value *result = parent->locals[target->warm_result];
        const size_t argument_reg = target->argument_reg;
        value *a0 = callee->baselocals[argument_reg - 1];
        if (argument && result && rxvm_jit_general_can_reset_a0(a0)) {
            rxvm_jit_general_reset_a0(a0, 1);
            callee->num_context = parent->num_context;
            callee->return_reg = result;
            callee->locals[argument_reg] = callee->baselocals[argument_reg] = argument;
            cross->live[child].return_reg = result;
            rxvm_jit_general_set_active(state, child);
            return RXVM_JIT_GENERAL_WARM_CALL1_RETIRED;
        }
    }

    /* The generic call can bind a cold row or switch the owner of a shared
     * frame. It also owns the canonical exit for guards this call failed. */
    return rxvm_jit_general_call(run, state, &cross->general->nodes[target->call_node]);
}

static int rxvm_jit_general_return(rxvm_jit_general_frames *cross, rxvm_jit_state *state,
        const rxvm_jit_general_node *node) {
    const rxvm_jit_general_frame *scope = &cross->general->frames[node->frame];
    stack_frame *frame = cross->frames[node->frame];
    if (node->operand_count) {
        value *destination = frame->return_reg;
        if (node->operands[0].kind == 'I') {
            if (destination) destination->int_value = node->operands[0].value.literal;
        } else {
            value *source = frame->locals[node->operands[0].value.reg];
            if (!rxvm_jit_fused_can_discard(source) || !rxvm_jit_fused_can_discard(destination)) return 0;
            const int reference_result = (frame->reference_lifetime_flags & RXVM_FRAME_REFERENCE_DIRTY) ||
                                         source->reference_payload || source->reference_identity;
            copy_value(destination, source);
            if (reference_result) rxvm_mark_reference_lifetime_ancestors(frame->parent);
        }
    }
    rxvm_release_frame_reference_lifetimes(frame);
    rxvm_jit_general_set_active(state, scope->parent);
    return 1;
}

static int rxvm_jit_step_general(void *opaque, rxvm_jit_state *state, uint32_t node_index) {
    rxvm_jit_general_run *run = opaque;
    const rxvm_jit_general_node *node = &run->cross->general->nodes[node_index];
    switch (node->op) {
        case RXVM_JIT_G_CALL:
            return rxvm_jit_general_call(run, state, node);
        case RXVM_JIT_G_RETURN:
            return rxvm_jit_general_return(run->cross, state, node);
        case RXVM_JIT_G_MKREF:
            return rxvm_jit_general_MKREF_REG_REG(opaque, node->pc);
        default:
            return RXVM_JIT_GENERAL_HELPER_GUARD;
    }
}

static void rxvm_jit_general_release_reserved(rxvm_jit_general_frames *cross,
                                               stack_frame *active) {
    for (size_t i = 0; i < cross->reserved_count; ++i) {
        stack_frame *frame = cross->reserved[i];
        stack_frame *ancestor = active;
        while (ancestor && ancestor != cross->frames[0] && ancestor != frame)
            ancestor = ancestor->parent;
        if (ancestor != frame) free_frame(frame);
    }
}

typedef struct {
    stack_frame *frame;
    size_t pc;
    uint32_t outcome;
    int retry_instruction;
    int profiled_work;
    bin_code *fault_pc, *next_pc;
    rxvm_jit_general_fault fault;
} rxvm_jit_general_result;

typedef enum {
    RXVM_JIT_GENERAL_FINISHED,
    RXVM_JIT_GENERAL_RETRY,
    RXVM_JIT_GENERAL_INVALID
} rxvm_jit_general_result_kind;

static rxvm_jit_general_result_kind rxvm_jit_invoke_general(const rxvm_jit_site *site,
        rxvm_context *vm, stack_frame *root, rxvm_jit_poll_state *poll,
        value **interrupt_object, value *diagnostic_owners, value *scratch, int profile,
        rxvm_jit_general_frames *cross, rxvm_jit_general_result *result) {
    const rxvm_jit_general *general = site->region.general;
    rxvm_jit_general_run run = {.cross = cross, .frame = root, .scratch = scratch};
    if (general->helper_nodes || cross)
        run.decimal_allowed = rxvm_jit_owned_decimal_provider(vm, root);
    rxvm_jit_state state = {
        .locals = root->locals, .pending = poll->pending, .general_opaque = &run,
        .general_nodes = general->nodes, .general_descriptors = general->frames,
        .general_frame_counts = general->frame_counts,
    };
    if (cross) {
        if (root->decimal && !run.decimal_allowed) return RXVM_JIT_GENERAL_RETRY;
        cross->state = &state;
        cross->frames[0] = root;
        cross->live[0] = rxvm_jit_general_live_row(root);
        state.general_frames = cross->live;
        state.general_step = rxvm_jit_step_general;
        if (general->warm_call1) state.general_warm_call1 = rxvm_jit_general_warm_call1;
    }
    if (general->helper_nodes || cross)
        rxvm_jit_prepare_general(&run, vm, poll->pending, interrupt_object, diagnostic_owners);

    uint32_t outcome = site->program.entry(&state, rxvm_jit_poll_pending, poll);
    stack_frame *active = root;
    if (cross) active = state.general_frame < general->frame_count
            ? cross->frames[state.general_frame] : NULL;
    const bin_space *space = active ? active->procedure->binarySpace : NULL;
    int valid = space && state.exit_pc < space->inst_size &&
            rxvm_jit_valid_general_exit(&site->region, outcome, &state);
    if (valid && outcome == RXVM_JIT_EXIT_SIGNAL) {
        bin_code *image = space->module->execution_image;
        valid = run.fault.code && run.fault_pc == image + state.exit_pc && run.next_pc &&
                run.next_pc >= image && run.next_pc < image + space->inst_size;
    } else {
        valid = valid && !run.fault.code && !run.fault_pc;
    }
    if (cross) {
        rxvm_jit_general_release_reserved(cross, valid ? active : NULL);
        rxvm_jit_general_sync_decimal(valid ? active : root);
    }
    if (!valid) {
        clear_value(&run.fault.payload);
        return RXVM_JIT_GENERAL_INVALID;
    }

    if (profile) rxvm_jit_site_record(site, outcome, &state);
    *result = (rxvm_jit_general_result) {
        .frame = active, .pc = state.exit_pc, .outcome = outcome,
        .fault_pc = run.fault_pc, .next_pc = run.next_pc, .fault = run.fault,
    };
    return RXVM_JIT_GENERAL_FINISHED;
}

static RXVM_HELPER_NOINLINE rxvm_jit_general_result_kind rxvm_jit_execute_general_cross(
        const rxvm_jit_site *site, rxvm_context *vm, stack_frame *root,
        rxvm_jit_poll_state *poll, value **interrupt_object, value *diagnostic_owners, value *scratch,
        int profile, rxvm_jit_general_result *result) {
    const rxvm_jit_general *general = site->region.general;
    const rxvm_jit_general_frame *entry = &general->frames[0];
    const bin_space *space = root->procedure->binarySpace;
    if (!general->frame_count || general->frame_count > RXVM_JIT_GENERAL_MAX_FRAMES ||
        root->procedure != entry->procedure || root->number_locals < entry->locals_count ||
        space->binary != entry->canonical || space->module->execution_image != entry->execution ||
        vm->initialized_module_count != vm->num_modules)
        return RXVM_JIT_GENERAL_RETRY;
#ifdef SAFE_RECYCLED_STACKFRAMES
    if (general->frame_count > 1) return RXVM_JIT_GENERAL_RETRY;
#endif
    rxvm_jit_general_frames frames = {.general = general};
    return rxvm_jit_invoke_general(site, vm, root, poll, interrupt_object, diagnostic_owners,
                                   scratch, profile, &frames, result);
}

static RXVM_HELPER_NOINLINE rxvm_jit_general_result_kind rxvm_jit_execute_general(
        const rxvm_jit_site *site, rxvm_context *vm, stack_frame *root,
        rxvm_jit_poll_state *poll, value **interrupt_object, value *diagnostic_owners, value *scratch,
        int profile, rxvm_jit_general_result *result) {
    const rxvm_jit_general *general = site->region.general;
    if (!general || !root->locals || root->number_locals < general->locals_count)
        return RXVM_JIT_GENERAL_RETRY;
    if (general->frames)
        return rxvm_jit_execute_general_cross(site, vm, root, poll, interrupt_object,
                                              diagnostic_owners, scratch, profile, result);
    return rxvm_jit_invoke_general(site, vm, root, poll, interrupt_object, diagnostic_owners,
                                   scratch, profile, NULL, result);
}

#include "rxvm_jit_virtual_vm.inc"
#include "rxvm_jit_owner_frames.inc"
#include "rxvm_jit_recursive_vm.inc"
#endif
