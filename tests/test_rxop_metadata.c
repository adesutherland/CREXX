/*
 * Generated-database consistency checks for the canonical opcode effects
 * inventory and its RXAS optimizer consumers.
 */

#include <stdio.h>
#include <string.h>

#include "rxdefs.h"
#include "rxflags.h"

static int failures;

static void check(int condition, const char *message, const OpInfo *op) {
    if (condition) return;
    if (op) fprintf(stderr, "%s: %s (%d)\n", message, op->mnemonic, op->opcode);
    else fprintf(stderr, "%s\n", message);
    failures++;
}

static unsigned int format_register_mask(OpFormat format) {
    unsigned int mask = RXOP_OP_NONE;
    size_t i;
    size_t count = rxop_format_operand_count(format);
    for (i = 0; i < count && i < 3; i++) {
        if (rxop_format_operand_type(format, i) == OP_REG) mask |= 1u << i;
    }
    return mask;
}

static unsigned int format_label_mask(OpFormat format) {
    unsigned int mask = RXOP_OP_NONE;
    size_t i;
    size_t count = rxop_format_operand_count(format);
    for (i = 0; i < count && i < 3; i++) {
        if (rxop_format_operand_type(format, i) == OP_ID) mask |= 1u << i;
    }
    return mask;
}

static int is_internal_opcode(int opcode) {
    return opcode == OP_INULL || opcode == OP_INTERRUPT || opcode == OP_IUNKNOWN;
}

static int effect_has_any_branch_target(const RxOpEffects *effects, OpFormat format) {
    size_t i;
    for (i = 0; i < rxop_format_operand_count(format); i++) {
        if (rxop_effect_branch_target_operand(effects, i)) return 1;
    }
    return 0;
}

static int valid_effect_signature(const char *signature, size_t operand_count) {
    size_t i;
    if (!signature) return 1;
    if (strlen(signature) != operand_count) return 0;
    for (i = 0; i < operand_count; i++) {
        if (signature[i] != '0' && signature[i] != '1') return 0;
    }
    return 1;
}

/* One database-wide structural audit. Component projections and signal
 * precision are reported separately: neither is a value evaluator or a
 * reason to equate an ordinary external effect with a physical-frame read. */
static void check_clone_contract(const OpInfo *op, int *categories,
                                int *unknown_signals, int *unknown_writes) {
    RxOpEffects effects = rxop_effects(op->opcode);
    RxOpSignalContract signal = rxop_signal_contract(op->opcode);
    RxOpCloneCategory category = rxop_clone_category(op->opcode);
    RxOpBindingAction binding = rxop_binding_action(op->opcode);
    unsigned int activation = rxop_activation_effects(op->opcode);
    size_t i, count = rxop_format_operand_count(op->format);
    int targets = 0, successors = rxop_normal_successors(op->opcode);
    int fallthrough = rxop_normal_fallthrough(op->opcode);
    check(category >= RXOP_CLONE_MISSING && category <= RXOP_CLONE_RETAINED,
          "source opcode has no structural clone treatment", op);
    if (category >= RXOP_CLONE_MISSING && category <= RXOP_CLONE_RETAINED)
        ++categories[category];
    check(binding >= RXOP_BINDING_NONE && binding <= RXOP_BINDING_LIFETIME,
          "source opcode has an unknown binding action", op);
    check(effects.implicit >= RXOP_IMPLICIT_NONE &&
              effects.implicit <= RXOP_IMPLICIT_QUALIFIED_GLOBAL,
          "source opcode has an unknown implicit selector", op);
    if (signal.state == RXOP_SIGNAL_STATE_UNKNOWN) ++*unknown_signals;
    for (i = 0; i < count; ++i) {
        if (rxop_effect_branch_target_operand(&effects, i)) {
            ++targets;
            check(rxop_format_operand_type(op->format, i) == OP_ID,
                  "normal/exceptional relocation target is not a label", op);
        }
        if (rxop_effect_writes_operand(&effects, i) &&
            !rxop_component_write_is_known(op->opcode, i)) ++*unknown_writes;
        if (!rxop_effect_writes_operand(&effects, i))
            check(rxop_component_write_is_known(op->opcode, i) ==
                      (effects.state == RXOP_EFFECT_CLASSIFIED),
                  "known no-write is confused with missing write projection", op);
    }
    if (effects.state != RXOP_EFFECT_CLASSIFIED) {
        check(category == RXOP_CLONE_MISSING &&
                  (activation & RXOP_ACTIVATION_UNKNOWN),
              "unclassified opcode silently claims ordinary cloning", op);
        return;
    }
    if (effects.semantics & RXOP_SEM_INDIRECT_BRANCH) {
        check(successors == -2 && !fallthrough &&
                  category == RXOP_CLONE_RETAINED,
              "indirect jump invents a complete direct-label CFG", op);
    } else if (op->flow == FLOW_NEXT) {
        check(successors == -1 && !fallthrough,
              "normal fallthrough invents exceptional label successors", op);
    } else if (op->flow == FLOW_TERM) {
        check(successors == 0 && !fallthrough,
              "terminal opcode has normal successors", op);
    } else if (op->flow == FLOW_JUMP) {
        check(targets == 1 && successors == 1 && !fallthrough,
              "direct jump lacks its declared target edge", op);
    } else if (op->flow == FLOW_COND) {
        check((targets == 1 || targets == 2) && successors == 2 &&
                  fallthrough == (targets == 1),
              "direct conditional lacks ordered targets/fallthrough", op);
    }
    if (category == RXOP_CLONE_ORDINARY)
        check((activation & ~RXOP_ACTIVATION_CODE) == RXOP_ACTIVATION_NONE &&
                  effects.implicit == RXOP_IMPLICIT_NONE &&
                  binding == RXOP_BINDING_NONE && successors != -2,
              "ordinary clone hides an operational activation adapter/observation", op);
    if (binding != RXOP_BINDING_NONE)
        check((activation & RXOP_ACTIVATION_BINDING) &&
                  category != RXOP_CLONE_ORDINARY,
              "binding action silently claims ordinary cloning", op);
    if (effects.semantics & RXOP_SEM_CALL)
        check(category == RXOP_CLONE_CALL &&
                  (activation & RXOP_ACTIVATION_CALL),
              "call lacks its activation adapter", op);
    if (effects.semantics & RXOP_SEM_RETURN)
        check(category == RXOP_CLONE_RETURN &&
                  (activation & RXOP_ACTIVATION_RETURN),
              "return lacks its activation adapter", op);
}

static void check_unknown_effects(int opcode) {
    RxOpEffects effects;
    RxOpSignalContract signal;

    effects = rxop_effects(opcode);
    check(effects.opcode == opcode, "unknown effect preserves queried opcode", NULL);
    check(effects.state == RXOP_EFFECT_CONSERVATIVE,
          "unknown effect must be conservative", NULL);
    check(effects.reads == RXOP_OP_ALL && effects.writes == RXOP_OP_ALL,
          "unknown effect must expose worst-case explicit access", NULL);
    check(effects.kills == RXOP_OP_NONE,
          "unknown effect must not claim a kill", NULL);
    check(effects.branch_targets == RXOP_OP_ALL,
          "unknown effect must expose worst-case branch operands", NULL);
    check(effects.flow == FLOW_TERM && effects.optimizer_barrier,
          "unknown effect must stop flow and optimization", NULL);
    check(effects.semantics == RXOP_SEM_OPAQUE,
          "unknown effect must expose opaque behavior", NULL);
    signal = rxop_signal_contract(opcode);
    check(signal.opcode == opcode &&
              signal.state == RXOP_SIGNAL_STATE_UNKNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_UNKNOWN &&
              signal.source == RXOP_SIGNAL_SOURCE_UNKNOWN &&
              signal.policy_effect == RXOP_POLICY_EFFECT_UNKNOWN &&
              signal.policy_source == RXOP_SIGNAL_SOURCE_UNKNOWN &&
              signal.continuations == RXOP_SIGNAL_CONT_ALL,
          "unknown signal contract must fail closed", NULL);
}

static void check_target_contract(const OpInfo *op) {
    RxOpEffects effects = rxop_effects(op->opcode);
    RxOpCallContract call = rxop_call_contract(op->opcode);
    RxOpSelectionContract selection = rxop_selection_contract(op->opcode);
    size_t i, count = rxop_format_operand_count(op->format);
    if (effects.state != RXOP_EFFECT_CLASSIFIED) return;
    check(rxop_binding_recipe(op->opcode) != NULL,
          "classified binding lacks an ordered canonical recipe", op);
    check(rxop_implicit_recipe(op->opcode) != NULL,
          "classified implicit selector lacks a canonical recipe", op);
    check(rxop_call_invokes(op->opcode) == !!(effects.semantics & RXOP_SEM_CALL),
          "canonical call recipe disagrees with call semantics", op);
    if (call.kind != RXOP_CALL_NONE) {
        check(call.target_operand > 0 && call.target_operand <= count &&
                  call.result_operand <= count && call.count_operand <= count &&
                  call.window_operand == call.count_operand &&
                  call.capture_after_prefix && call.atomic_prefix &&
                  call.actual_operands && call.prefix,
              "call recipe has invalid selectors or capture boundary", op);
        if (call.kind == RXOP_CALL_DIRECT)
            check(rxop_format_operand_type(op->format, call.target_operand - 1) == OP_FUNC,
                  "direct call target is not a procedure reference", op);
    }
    if (selection.kind != RXOP_SELECTION_NONE) {
        RxOpSignalContract signal = rxop_signal_contract(op->opcode);
        check(!rxop_call_invokes(op->opcode) &&
                  !(effects.semantics & (RXOP_SEM_CALL | RXOP_SEM_DYNAMIC_CALL)),
              "procedure selection must not invoke an activation", op);
        check(selection.result_operand > 0 && selection.result_operand <= count &&
                  selection.descriptor_operand > 0 && selection.descriptor_operand <= count &&
                  selection.receiver_operand <= count && selection.count_operand <= count &&
                  selection.window_operand == selection.count_operand &&
                  rxop_format_operand_type(op->format, selection.result_operand - 1) == OP_REG &&
                  rxop_format_operand_type(op->format, selection.descriptor_operand - 1) == OP_STRING,
              "procedure selection roles must be typed valid operands", op);
        check(rxop_component_clears(op->opcode, selection.result_operand - 1) == RXOP_COMPONENT_ALL &&
                  rxop_definition_components(op->opcode, selection.result_operand - 1) == RXOP_COMPONENT_INTEGER,
              "selection success resets then defines pointer integer", op);
        if (selection.kind == RXOP_SELECTION_METHOD)
            check(!rxop_selection_callbacks(op->opcode) &&
                      signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
                      !rxop_signal_failure_writes_operand(&signal, selection.result_operand - 1),
                  "method resolver failure preserves result before result finalization", op);
        else
            check(rxop_selection_callbacks(op->opcode) &&
                      signal.state == RXOP_SIGNAL_STATE_UNKNOWN,
                  "factory match callback has unknown mutation/failure phase", op);
    }
    for (i = 0; i < count; ++i) {
        RxOpRelocationKind relocation = rxop_operand_relocation(op->opcode, i);
        unsigned int definition = rxop_definition_components(op->opcode, i);
        check(relocation != RXOP_RELOC_UNKNOWN,
              "classified operand lacks a typed relocation contract", op);
        check(!(definition & ~rxop_component_may_writes(op->opcode, i)),
              "normal definition is outside conservative may-write coverage", op);
        if (rxop_effect_writes_operand(&effects, i)) {
            RxOpFlagContract flag = rxop_flag_contract(op->opcode);
            RxOpAttributeContract attribute = rxop_attribute_contract(op->opcode);
            unsigned int expected_components =
                    rxop_component_write_is_known(op->opcode, i) &&
                    rxop_component_writes(op->opcode, i) == RXOP_COMPONENT_NONE &&
                    rxop_component_clears(op->opcode, i) == RXOP_COMPONENT_NONE
                            ? RXOP_COMPONENT_NONE : RXOP_COMPONENT_ALL;
            uint32_t expected_flags = RXFLAG_READABLE_MASK;
            if (flag.target_operand == i + 1u) {
                if (flag.rule == RXOP_FLAG_MASKED_READ) expected_flags = UINT32_C(0);
                if (flag.rule == RXOP_FLAG_BAND_REPLACE || flag.rule == RXOP_FLAG_OR)
                    expected_flags = rxop_value_writer(op->opcode, i) == RXOP_VALUE_WRITER_SETTER
                            ? RXFLAG_READABLE_MASK : RXFLAG_PUBLIC_WRITABLE_MASK;
            }
            /* The selected-child descriptor publishes a complete exact
             * component/flag transfer, independently checked below for all
             * six family members. It has no setter cleanup or native hook. */
            if (attribute.kind == RXOP_ATTRIBUTE_GET && attribute.value_operand == i + 1u) {
                expected_components = attribute.component;
                expected_flags = attribute.flag_mask;
            }
            /* These component copies, byte reads and arithmetic writers
             * have exact I-only writes, independently checked below. */
            if (op->opcode == OP_ICOPY_REG_REG ||
                    op->opcode == OP_BGETU8_REG_REG_REG || op->opcode == OP_BGETU8_REG_BINARY_REG ||
                    (op->opcode >= OP_IADD_REG_REG_REG && op->opcode <= OP_IMULT_REG_REG_INT)) {
                expected_components = RXOP_COMPONENT_INTEGER;
                expected_flags = UINT32_C(0);
            }
            check(rxop_component_may_writes(op->opcode, i) ==
                      expected_components &&
                      rxop_flag_may_writes(op->opcode, i) == expected_flags,
                  "explicit write lacks conservative component/flag coverage", op);
        }
        if (rxop_format_operand_type(op->format, i) == OP_REG)
            check(relocation == RXOP_RELOC_REGISTER,
                  "explicit register relocation loses its typed selector", op);
    }
}

static void check_conversion_metadata(int opcode, unsigned int source,
                                      unsigned int target,
                                      RxOpValueDerivation derivation) {
    check(rxop_component_reads(opcode, 0) == source,
          "conversion source-component metadata regression",
          &op_table[opcode]);
    check(rxop_component_writes(opcode, 0) == target,
          "conversion target-component metadata regression",
          &op_table[opcode]);
    check(rxop_value_derivation(opcode) == derivation,
          "conversion derivation metadata regression", &op_table[opcode]);
    check(rxop_derivation_source_operand(opcode) == 0 &&
              rxop_derivation_source_component(opcode) == source,
          "conversion derivation-source metadata regression",
          &op_table[opcode]);
}

static void check_same_storage_copy_metadata(int opcode) {
    check(rxop_same_storage_copy_is_noop(opcode),
          "same-storage copy no-op metadata regression", &op_table[opcode]);
    check(rxop_component_reads(opcode, 1) != RXOP_COMPONENT_NONE &&
              rxop_component_writes(opcode, 0) != RXOP_COMPONENT_NONE,
          "same-storage copy component metadata regression", &op_table[opcode]);
}

static void check_propagated_call_metadata(int opcode, int writes_result) {
    RxOpSignalContract signal;
    signal = rxop_signal_contract(opcode);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_PARTIAL_WRITES &&
              signal.source == RXOP_SIGNAL_SOURCE_PROPAGATED_CALL &&
              signal.source_operand == SIZE_MAX &&
              signal.dependencies == RXOP_SIGNAL_DEP_UNKNOWN &&
              signal.continuations == RXOP_SIGNAL_CONT_ALL &&
              signal.policy_effect == RXOP_POLICY_EFFECT_NONE &&
              signal.policy_source == RXOP_SIGNAL_SOURCE_NONE,
          "propagated call signal contract regression", &op_table[opcode]);
    check(rxop_signal_failure_writes_operand(&signal, 0) == writes_result,
          "propagated call result failure phase regression",
          &op_table[opcode]);
}

static void check_native_stem_signal_contract(int opcode) {
    RxOpSignalContract signal = rxop_signal_contract(opcode);

    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
              signal.static_names &&
              strcmp(signal.static_names, "UNICODE_ERROR|FAILURE") == 0 &&
              signal.failure_writes == RXOP_OP_NONE &&
              signal.failure_component_writes == RXOP_COMPONENT_NONE &&
              signal.failure_context_writes == RXOP_CONTEXT_NONE &&
              signal.dependencies == RXOP_SIGNAL_DEP_EXTERNAL_STATE &&
              !(signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "native stem access must expose its exact failure-atomic contract",
          &op_table[opcode]);
}

static void check_checked_integer_opcode(int opcode) {
    const OpInfo *op = &op_table[opcode];
    RxOpSignalContract signal = rxop_signal_contract(opcode);
    RxOpEffects effects = rxop_effects(opcode);
    int partial = opcode >= OP_IPOW_REG_REG_REG && opcode <= OP_IPOW_REG_INT_REG;
    int setter = opcode >= OP_IDIV_REG_REG_REG && opcode <= OP_IMOD_REG_INT_REG;
    const char *names = opcode >= OP_IDIV_REG_REG_REG && opcode <= OP_IMOD_REG_INT_REG
            ? "DIVISION_BY_ZERO|OVERFLOW_UNDERFLOW" : "OVERFLOW_UNDERFLOW";
    size_t operand;
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == (partial ? RXOP_SIGNAL_PHASE_PARTIAL_WRITES
                                       : RXOP_SIGNAL_PHASE_BEFORE_WRITES) &&
              signal.source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
              signal.static_names && !strcmp(signal.static_names, names) &&
              signal.failure_writes == (partial ? RXOP_OP_1 : RXOP_OP_NONE) &&
              signal.failure_component_writes == (partial ? RXOP_COMPONENT_INTEGER
                                                          : RXOP_COMPONENT_NONE) &&
              signal.failure_context_writes == RXOP_CONTEXT_NONE &&
              signal.dependencies == RXOP_SIGNAL_DEP_NONE &&
              signal.continuations == RXOP_SIGNAL_CONT_ALL,
          "checked integer arithmetic has exact failure phase, names and writes", op);
    check(rxop_component_clears(opcode, 0) ==
              (setter ? RXOP_COMPONENT_REFERENCE | RXOP_COMPONENT_NATIVE_PAYLOAD
                      : RXOP_COMPONENT_NONE),
          "integer setter versus direct-field payload lifetime contract", op);
    for (operand = 0; operand < rxop_format_operand_count(op->format); ++operand) {
        if (rxop_effect_reads_operand(&effects, operand))
            check(rxop_component_may_reads(opcode, operand) == RXOP_COMPONENT_INTEGER &&
                      rxop_observed_components(opcode, operand) == RXOP_COMPONENT_INTEGER &&
                      rxop_observation_is_known(opcode, operand),
                  "checked integer source is a known integer observation", op);
        if (rxop_effect_writes_operand(&effects, operand))
            check(rxop_component_writes(opcode, operand) == RXOP_COMPONENT_INTEGER,
                  "checked integer destination defines only its integer component", op);
    }
}

static void check_checked_integer_family(void) {
    int opcode;
    for (opcode = OP_IADD_REG_REG_REG; opcode <= OP_DEC2; ++opcode) {
        check_checked_integer_opcode(opcode);
        if (opcode <= OP_IMULT_REG_REG_INT) {
            unsigned int expected_identity = 0u;
            if (opcode == OP_IADD_REG_REG_INT || opcode == OP_ISUB_REG_REG_INT)
                expected_identity = 50u; /* source2, literal3, integer0 */
            if (opcode == OP_IMULT_REG_REG_INT)
                expected_identity = 306u; /* source2, literal3, integer1 */
            check(rxop_value_writer(opcode, 0) == RXOP_VALUE_WRITER_FIELD &&
                      rxop_component_may_writes(opcode, 0) == RXOP_COMPONENT_INTEGER &&
                      rxop_definition_components(opcode, 0) == RXOP_COMPONENT_INTEGER &&
                      rxop_component_clears(opcode, 0) == RXOP_COMPONENT_NONE &&
                      rxop_flag_may_reads(opcode, 1) == 0 &&
                      rxop_flag_may_writes(opcode, 0) == 0,
                  "add/subtract/multiply write only I, preserving payloads and flags",
                  &op_table[opcode]);
            check(rxop_integer_identity(opcode) == expected_identity,
                  "canonical immediate integer identity descriptor", &op_table[opcode]);
        }
    }
    check(rxop_integer_identity(OP_IDIV_REG_REG_INT) == 0u &&
              rxop_integer_identity(-1) == 0u && rxop_integer_identity(OP_MAX_INSTRUCTIONS) == 0u,
          "integer identities do not broaden to other families or invalid opcodes",
          &op_table[OP_IDIV_REG_REG_INT]);
    for (opcode = OP_IPOW_REG_REG_REG; opcode <= OP_ISEX_REG; ++opcode)
        check_checked_integer_opcode(opcode);
    check(rxop_component_may_reads(OP_ICOPY_REG_REG, 1) == RXOP_COMPONENT_INTEGER &&
              rxop_component_may_writes(OP_ICOPY_REG_REG, 0) == RXOP_COMPONENT_INTEGER &&
              rxop_component_clears(OP_ICOPY_REG_REG, 0) == RXOP_COMPONENT_NONE &&
              rxop_flag_may_reads(OP_ICOPY_REG_REG, 1) == 0 &&
              rxop_flag_may_writes(OP_ICOPY_REG_REG, 0) == 0 &&
              rxop_transport_source_operand(OP_ICOPY_REG_REG) == 2 &&
              rxop_transport_components(OP_ICOPY_REG_REG) == RXOP_COMPONENT_INTEGER,
          "ICOPY transports only I, preserving other payloads and flags",
          &op_table[OP_ICOPY_REG_REG]);
}

static size_t abi_operation_index(RxOpAbiContract contract, RxOpAbiOperation operation,
                                   size_t begin) {
    size_t row;
    for (row = begin; row < contract.count; ++row)
        if (contract.steps[row].operation == operation) return row;
    return contract.count;
}

static void check_root_abi_contracts(void) {
    static const int returns[] = { OP_RET, OP_RET_REG, OP_RET_INT, OP_RET_FLOAT, OP_RET_STRING };
    static const size_t counts[] = { 8u, 10u, 9u, 9u, 8u };
    RxOpAbiContract retired_sigret = rxop_abi_contract(OP_IADD_REG_REG_REG, RXOP_ABI_RESERVED_ROOT_SIGRETURN);
    RxOpAbiContract unwind = rxop_abi_contract(OP_EXIT_INT, RXOP_ABI_ROOT_UNWIND);
    RxOpAbiContract finish = rxop_abi_contract(OP_EXIT, RXOP_ABI_EXECUTION_FINISH);
    size_t form, row, copy_count, copy, free_count, release, retire;
    int value;
    for (form = 0u; form < sizeof(returns) / sizeof(*returns); ++form) {
        int opcode = returns[form];
        RxOpAbiContract contract = rxop_abi_contract(opcode, RXOP_ABI_ROOT_RETURN);
        check(contract.state == RXOP_ABI_KNOWN && contract.count == counts[form],
              "root RET has its own complete result/status/deactivation/argument program", &op_table[opcode]);
        if (contract.state != RXOP_ABI_KNOWN || contract.count != counts[form]) continue;
        copy_count = abi_operation_index(contract, RXOP_ABI_CAPTURE_ROOT_COUNT, 0u);
        copy = abi_operation_index(contract, RXOP_ABI_COPY_ROOT_ARGUMENT, 0u);
        free_count = abi_operation_index(contract, RXOP_ABI_CAPTURE_ROOT_COUNT, copy_count + 1u);
        release = abi_operation_index(contract, RXOP_ABI_FREE_ROOT_ARGUMENT, 0u);
        retire = abi_operation_index(contract, RXOP_ABI_RETIRE_FRAME, 0u);
        check(abi_operation_index(contract, RXOP_ABI_DEACTIVATE_ROOT, 0u) < copy_count &&
                  copy_count < copy && copy < free_count && free_count < release && release < retire,
              "root value copyback precedes the independent later free-count snapshot", &op_table[opcode]);
        if (copy_count < contract.count && free_count < contract.count && copy < contract.count && release < contract.count) {
            check(contract.steps[copy_count].source == RXOP_ABI_ROOT_ORIGINAL_A0 &&
                      contract.steps[copy_count].destination == RXOP_ABI_ROOT_COPYBACK_COUNT_VALUE &&
                      contract.steps[copy_count].rule == RXOP_ABI_ROOT_EXTERNAL_COPYBACK &&
                      contract.steps[copy].source == RXOP_ABI_ROOT_ACTIVE_ARGUMENT &&
                      contract.steps[copy].destination == RXOP_ABI_EXTERNAL_ARGUMENT &&
                      contract.steps[copy].source_extent == RXOP_ABI_ACTIVE_TREE &&
                      contract.steps[copy].destination_extent == RXOP_ABI_FULL_CAPACITY &&
                      contract.steps[copy].repeat == RXOP_ABI_COPYBACK_ARGUMENTS &&
                      contract.steps[free_count].source == RXOP_ABI_ROOT_ORIGINAL_A0 &&
                      contract.steps[free_count].destination == RXOP_ABI_ROOT_FREE_COUNT_VALUE &&
                      contract.steps[release].source == RXOP_ABI_ROOT_ORIGINAL_ARGUMENT &&
                      contract.steps[release].source_extent == RXOP_ABI_FULL_CAPACITY &&
                      contract.steps[release].repeat == RXOP_ABI_ROOT_FREE_ARGUMENTS,
                  "root roles distinguish active copyback, original free and both live-a0 counts", &op_table[opcode]);
        }
        for (row = 0u; row < contract.count; ++row)
            check(contract.steps[row].rule != RXOP_ABI_INTERNAL_PARENT &&
                      contract.steps[row].operation != RXOP_ABI_RESTORE_NUMERIC,
                  "root cleanup never borrows the parent restore/retirement premise", &op_table[opcode]);
        if (opcode == OP_RET_REG) {
            check(contract.steps[0].operation == RXOP_ABI_CAPTURE_ROOT_STATUS &&
                      contract.steps[0].destination == RXOP_ABI_ROOT_SAVED_RETURN_STATUS &&
                      contract.steps[1].operation == RXOP_ABI_RETURN_REGISTER &&
                      contract.steps[1].destination == RXOP_ABI_ROOT_RETURN_RECEIVER &&
                      contract.steps[1].rule == RXOP_ABI_ROOT_RESULT_PRESENT &&
                      contract.steps[2].operation == RXOP_ABI_DEACTIVATE_ROOT &&
                      contract.steps[3].operation == RXOP_ABI_PUBLISH_ROOT_STATUS &&
                      contract.steps[3].source == RXOP_ABI_ROOT_SELECTED_RETURN_STATUS &&
                      contract.steps[3].rule == RXOP_ABI_ROOT_STATUS_RECEIVER_OR_SAVED,
                  "root register status is captured before COPY assignment and published before copyback", &op_table[opcode]);
        }
        if (opcode == OP_RET_INT || opcode == OP_RET_FLOAT || opcode == OP_RET_STRING)
            check(contract.steps[0].destination == RXOP_ABI_ROOT_RETURN_RECEIVER &&
                      contract.steps[0].rule == RXOP_ABI_ROOT_RESULT_PRESENT,
                  "CLI absent receiver and external copied receiver remain conditional", &op_table[opcode]);
        if (opcode == OP_RET_STRING)
            check(abi_operation_index(contract, RXOP_ABI_PUBLISH_ROOT_STATUS, 0u) == contract.count,
                  "root string RET preserves the existing status field rather than inventing a setter", &op_table[opcode]);
    }
    check(retired_sigret.state == RXOP_ABI_NONE && retired_sigret.count == 0u,
          "retired root signal-return mode publishes no active ABI program", NULL);
    check(unwind.state == RXOP_ABI_KNOWN && unwind.count == 3u &&
              unwind.steps[0].operation == RXOP_ABI_FREE_ROOT_ARGUMENT_UNBIND &&
              unwind.steps[0].rule == RXOP_ABI_ROOT_EXTERNAL_COPIED &&
              unwind.steps[0].repeat == RXOP_ABI_SAVED_ROOT_ARGUMENTS &&
              unwind.steps[1].operation == RXOP_ABI_RETIRE_FRAME &&
              unwind.steps[1].rule == RXOP_ABI_ROOT_FRAME &&
              unwind.steps[2].operation == RXOP_ABI_DEACTIVATE_ROOT,
          "EXIT/HALT external cleanup uses saved arity before retirement, never live-a0 copyback", NULL);
    check(finish.state == RXOP_ABI_KNOWN && finish.count == 10u &&
              finish.steps[0].operation == RXOP_ABI_CLEANUP_EXECUTION_SIGNALS &&
              finish.steps[1].repeat == RXOP_ABI_RECYCLED_BEGIN &&
              finish.steps[2].operation == RXOP_ABI_CLEAR_FRAME_CONTROL &&
              finish.steps[3].destination == RXOP_ABI_RECYCLED_OWNED_BACKING &&
              finish.steps[3].destination_extent == RXOP_ABI_FULL_CAPACITY &&
              finish.steps[3].repeat == RXOP_ABI_EACH_RECYCLED_OWNED &&
              finish.steps[4].destination == RXOP_ABI_RECYCLED_A0_BACKING &&
              finish.steps[4].destination_extent == RXOP_ABI_FULL_CAPACITY &&
              finish.steps[5].operation == RXOP_ABI_RELEASE_FRAME_PLUGINS &&
              finish.steps[6].repeat == RXOP_ABI_RECYCLED_END &&
              finish.steps[7].operation == RXOP_ABI_FINISH_RUNTIME_STORAGE &&
              finish.steps[8].destination == RXOP_ABI_CLI_ARGV_OWNER &&
              finish.steps[8].rule == RXOP_ABI_ROOT_CLI_ARGV &&
              finish.steps[9].operation == RXOP_ABI_FINISH_RUNTIME_CONTROL,
          "execution finish drains each whole frame's owned prefix and a0 before runtime/CLI tails", NULL);
    for (value = 0; value <= RXOP_ABI_RESET_STORAGE; ++value)
        check(strcmp(rxop_abi_operation_name((RxOpAbiOperation)value), "unknown") != 0,
              "every native ABI operation has a generated name", NULL);
    for (value = 0; value <= RXOP_ABI_ROOT_SIGNAL_DIAGNOSTIC; ++value)
        check(strcmp(rxop_abi_role_name((RxOpAbiRole)value), "unknown") != 0,
              "every native ABI role has a generated name", NULL);
    for (value = 0; value < RXOP_ABI_MODE_COUNT; ++value)
        check(strcmp(rxop_abi_mode_name((RxOpAbiMode)value), "unknown") != 0,
              "every native ABI mode has a generated name", NULL);
    for (value = 0; value <= RXOP_ABI_ROOT_SIGNAL_CLEAR; ++value)
        check(strcmp(rxop_abi_checkpoint_name((RxOpAbiCheckpoint)value), "unknown") != 0,
              "every native ABI checkpoint has a generated name", NULL);
    for (value = 0; value <= RXOP_ABI_RECYCLED_FRAME_PRESENT; ++value)
        check(strcmp(rxop_abi_rule_name((RxOpAbiRule)value), "unknown") != 0,
              "every native ABI rule has a generated name", NULL);
    for (value = 0; value <= RXOP_ABI_RECYCLED_END; ++value)
        check(strcmp(rxop_abi_repeat_name((RxOpAbiRepeat)value), "unknown") != 0,
              "every native ABI repeat has a generated name", NULL);
    check(rxop_abi_contract(OP_ICOPY_REG_REG, RXOP_ABI_ROOT_RETURN).state == RXOP_ABI_NONE &&
              rxop_abi_contract(OP_RESERVED_088, RXOP_ABI_ROOT_UNWIND).state == RXOP_ABI_UNKNOWN &&
              rxop_abi_contract(OP_RESERVED_661, RXOP_ABI_EXECUTION_FINISH).state == RXOP_ABI_UNKNOWN &&
              rxop_abi_contract(-1, RXOP_ABI_RESERVED_ROOT_SIGRETURN).state == RXOP_ABI_UNKNOWN &&
              rxop_abi_contract(OP_RET, RXOP_ABI_MODE_COUNT).state == RXOP_ABI_UNKNOWN,
          "root table modes refuse malformed/unclassified inputs and nonreturn has no root RET", NULL);
}

static void check_observation_masks(void) {
    check(rxop_observation_mask(OP_METALINKPREG_REG_REG) == RXOP_ACTIVATION_FRAME &&
              rxop_observation_mask(OP_METALOADMODULE_REG_REG) == RXOP_ACTIVATION_MODULE &&
              rxop_observation_mask(OP_METALOADINST_REG_REG_REG) == RXOP_ACTIVATION_CODE &&
              rxop_observation_mask(OP_METALOADCALLERADDR_REG) == RXOP_ACTIVATION_CODE &&
              rxop_observation_mask(OP_BPON_FUNC) == RXOP_ACTIVATION_DEBUG &&
              rxop_observation_mask(OP_RESERVED_088) == RXOP_ACTIVATION_UNKNOWN,
          "named observation bits distinguish frame/module/code/debug/unknown", NULL);
    check(rxop_clone_category(OP_METALOADINST_REG_REG_REG) == RXOP_CLONE_ORDINARY &&
              rxop_clone_category(OP_METALOADCALLERADDR_REG) == RXOP_CLONE_ORDINARY &&
              rxop_clone_category(OP_METALINKPREG_REG_REG) == RXOP_CLONE_RETAINED &&
              rxop_clone_category(OP_METALOADMODULE_REG_REG) == RXOP_CLONE_RETAINED,
          "current-image descriptions do not freeze code while actual frame/module effects remain", NULL);
    check(rxop_observation_mask(OP_BPON) == RXOP_ACTIVATION_NONE &&
              rxop_observation_mask(OP_BPOFF) == RXOP_ACTIVATION_NONE,
          "pending breakpoint enable/disable does not observe physical code or frames", NULL);
    check(rxop_observation_mask(OP_SAY_REG) == RXOP_ACTIVATION_NONE &&
              rxop_callback_obligations(OP_SAY_REG) == RXOP_CALLBACK_HOST,
          "empty intrinsic activation observation does not remove SAY's host route", NULL);
    check(!(RXOP_ACTIVATION_CODE & (RXOP_ACTIVATION_FRAME | RXOP_ACTIVATION_MODULE |
              RXOP_ACTIVATION_DEBUG | RXOP_ACTIVATION_UNKNOWN)),
          "a CODE projection cannot accidentally clear a physical/unknown observation", NULL);
}

static void check_abi_contracts(void) {
    RxOpAbiContract reg = rxop_abi_contract(OP_RET_REG, RXOP_ABI_PHYSICAL_RETURN);
    RxOpAbiContract scalar = rxop_abi_contract(OP_RET_INT, RXOP_ABI_PHYSICAL_RETURN);
    RxOpAbiContract floating = rxop_abi_contract(OP_RET_FLOAT, RXOP_ABI_PHYSICAL_RETURN);
    RxOpAbiContract string = rxop_abi_contract(OP_RET_STRING, RXOP_ABI_PHYSICAL_RETURN);
    RxOpAbiContract physical = rxop_abi_contract(OP_RET, RXOP_ABI_PHYSICAL_RETURN);
    RxOpAbiContract absent = rxop_abi_contract(OP_ICOPY_REG_REG, RXOP_ABI_ENTRY);
    RxOpAbiContract unwind = rxop_abi_contract(OP_IADD_REG_REG_REG, RXOP_ABI_FRAME_UNWIND);
    RxOpAbiContract return_unwind = rxop_abi_contract(OP_RET_REG, RXOP_ABI_FRAME_UNWIND);
    check(rxop_abi_contract(OP_RET_REG, RXOP_ABI_SCOPED_RETURN).state == RXOP_ABI_NONE &&
              rxop_abi_contract(OP_IADD_REG_REG_REG, RXOP_ABI_SCOPE_LEAVE).state == RXOP_ABI_NONE &&
              rxop_abi_contract(OP_RET, RXOP_ABI_ENTRY).state == RXOP_ABI_NONE,
          "retired scope modes expose no executable activation or return program", NULL);
    check(reg.state == RXOP_ABI_KNOWN && reg.count == 3u &&
              reg.steps[0].operation == RXOP_ABI_RETURN_REGISTER &&
              reg.steps[0].source == RXOP_ABI_RETURN_ACTIVE &&
              reg.steps[0].destination == RXOP_ABI_CAPTURED_RESULT &&
              reg.steps[0].rule == RXOP_ABI_RESULT_PRESENT &&
              reg.steps[0].source_extent == RXOP_ABI_ACTIVE_TREE &&
              reg.steps[0].destination_extent == RXOP_ABI_FULL_CAPACITY &&
              reg.steps[1].operation == RXOP_ABI_RESTORE_NUMERIC &&
              reg.steps[2].operation == RXOP_ABI_RETIRE_FRAME,
          "physical register return transfers its exact result before numeric restore and frame retirement", NULL);
    check(scalar.state == RXOP_ABI_KNOWN && floating.state == RXOP_ABI_KNOWN &&
              scalar.count == 3u && floating.count == 3u &&
              scalar.steps[0].operation == RXOP_ABI_RETURN_INTEGER &&
              floating.steps[0].operation == RXOP_ABI_RETURN_FLOAT &&
              scalar.steps[0].destination_extent == RXOP_ABI_EXTENT_NONE &&
              floating.steps[0].destination_extent == RXOP_ABI_EXTENT_NONE &&
              string.state == RXOP_ABI_KNOWN && string.count == 3u &&
              string.steps[0].operation == RXOP_ABI_RETURN_STRING &&
              string.steps[0].destination_extent == RXOP_ABI_TOP,
          "direct numeric return setters differ from native-payload-releasing string setter", NULL);
    check(physical.state == RXOP_ABI_KNOWN && physical.count == 2u &&
              physical.steps[0].operation == RXOP_ABI_RESTORE_NUMERIC &&
              physical.steps[0].source == RXOP_ABI_PARENT_NUMERIC &&
              physical.steps[0].destination == RXOP_ABI_ACTIVE_NUMERIC &&
              physical.steps[0].rule == RXOP_ABI_INTERNAL_PARENT &&
              physical.steps[1].operation == RXOP_ABI_RETIRE_FRAME &&
              physical.steps[1].destination_extent == RXOP_ABI_EXTENT_NONE,
          "void return restores parent numeric context before retiring reusable backing", NULL);
    check(unwind.state == RXOP_ABI_KNOWN && unwind.count == 2u &&
              unwind.steps[0].operation == RXOP_ABI_RESTORE_NUMERIC &&
              unwind.steps[0].checkpoint == RXOP_ABI_PHYSICAL_NUMERIC &&
              unwind.steps[0].source == RXOP_ABI_PARENT_NUMERIC &&
              unwind.steps[0].destination == RXOP_ABI_ACTIVE_NUMERIC &&
              unwind.steps[0].rule == RXOP_ABI_INTERNAL_PARENT &&
              unwind.steps[0].repeat == RXOP_ABI_ONCE &&
              unwind.steps[1].operation == RXOP_ABI_RETIRE_FRAME &&
              unwind.steps[1].checkpoint == RXOP_ABI_PHYSICAL_RETIRE &&
              unwind.steps[1].source == RXOP_ABI_PHYSICAL_FRAME &&
              unwind.steps[1].destination == RXOP_ABI_ROLE_NONE &&
              unwind.steps[1].source_extent == RXOP_ABI_EXTENT_NONE &&
              unwind.steps[1].destination_extent == RXOP_ABI_EXTENT_NONE &&
              return_unwind.state == RXOP_ABI_KNOWN && return_unwind.count == 2u &&
              return_unwind.steps[0].operation == RXOP_ABI_RESTORE_NUMERIC &&
              return_unwind.steps[1].operation == RXOP_ABI_RETIRE_FRAME,
          "nested unwind restores parent numeric context before retirement without result transfer or backing clear", NULL);
    check(absent.state == RXOP_ABI_NONE && absent.count == 0u &&
              rxop_abi_contract(-1, RXOP_ABI_FRAME_UNWIND).state == RXOP_ABI_UNKNOWN &&
              rxop_abi_contract(OP_RESERVED_088, RXOP_ABI_FRAME_UNWIND).state == RXOP_ABI_UNKNOWN &&
              rxop_abi_contract(-1, RXOP_ABI_ENTRY).state == RXOP_ABI_UNKNOWN &&
              rxop_abi_contract(OP_RET, RXOP_ABI_MODE_COUNT).state == RXOP_ABI_UNKNOWN &&
              rxop_abi_contract(OP_RESERVED_088, RXOP_ABI_ENTRY).state == RXOP_ABI_UNKNOWN &&
              !strcmp(rxop_abi_mode_name(RXOP_ABI_SCOPE_LEAVE), "scope-leave") &&
              !strcmp(rxop_abi_role_name((RxOpAbiRole)-1), "unknown"),
          "ABI absence is distinct from invalid instructions; nested rows retain their parent premise", NULL);
}

/* Handwritten family oracle: hidden child access is a typed projection, while
 * the explicit container access reads only selection/count state. */
static void check_typed_attribute_contracts(void) {
    static const struct {
        int opcode;
        RxOpAttributeKind kind;
        unsigned int component;
    } cases[] = {
        { OP_IGETATTR1_REG_INT_REG, RXOP_ATTRIBUTE_GET, RXOP_COMPONENT_INTEGER },
        { OP_IGETATTR1_REG_REG_REG, RXOP_ATTRIBUTE_GET, RXOP_COMPONENT_INTEGER },
        { OP_FGETATTR1_REG_INT_REG, RXOP_ATTRIBUTE_GET, RXOP_COMPONENT_FLOAT },
        { OP_FGETATTR1_REG_REG_REG, RXOP_ATTRIBUTE_GET, RXOP_COMPONENT_FLOAT },
        { OP_SGETATTR1_REG_INT_REG, RXOP_ATTRIBUTE_GET, RXOP_COMPONENT_STRING },
        { OP_SGETATTR1_REG_REG_REG, RXOP_ATTRIBUTE_GET, RXOP_COMPONENT_STRING },
        { OP_ISETATTR1_REG_INT_REG, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_INTEGER },
        { OP_ISETATTR1_REG_REG_REG, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_INTEGER },
        { OP_ISETATTR1_REG_INT_INT, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_INTEGER },
        { OP_ISETATTR1_REG_REG_INT, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_INTEGER },
        { OP_FSETATTR1_REG_INT_REG, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_FLOAT },
        { OP_FSETATTR1_REG_REG_REG, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_FLOAT },
        { OP_FSETATTR1_REG_INT_FLOAT, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_FLOAT },
        { OP_FSETATTR1_REG_REG_FLOAT, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_FLOAT },
        { OP_SSETATTR1_REG_INT_REG, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_STRING },
        { OP_SSETATTR1_REG_REG_REG, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_STRING },
        { OP_SSETATTR1_REG_INT_STRING, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_STRING },
        { OP_SSETATTR1_REG_REG_STRING, RXOP_ATTRIBUTE_SET, RXOP_COMPONENT_STRING }
    };
    size_t i, operand;
    check(OP_ISETATTR1_REG_INT_REG == 406 &&
              OP_IGETATTR1_REG_INT_REG > OP_RESERVED_664 &&
              rxop_attribute_contract(OP_ICOPY_REG_REG).kind == RXOP_ATTRIBUTE_NONE &&
              rxop_attribute_contract(-1).kind == RXOP_ATTRIBUTE_NONE,
          "typed attributes append opcodes and do not claim unrelated instructions", NULL);
    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        int code = cases[i].opcode;
        const OpInfo *op = &op_table[code];
        RxOpAttributeContract attribute = rxop_attribute_contract(code);
        RxOpEffects effects = rxop_effects(code);
        RxOpSignalContract signal = rxop_execution_signal_contract(code);
        int getter = cases[i].kind == RXOP_ATTRIBUTE_GET;
        unsigned int object = getter ? 3u : 1u;
        unsigned int value_operand = getter ? 1u : 3u;
        uint32_t flag_mask = cases[i].component == RXOP_COMPONENT_STRING
                ? RXFLAG_VM_UTF8_VALID | RXFLAG_VM_UTF8_COUNT_VALID |
                  RXFLAG_LANG_NORMAL_FORM_MASK : 0u;
        check(attribute.kind == cases[i].kind &&
                  attribute.object_operand == object && attribute.index_operand == 2u &&
                  attribute.value_operand == value_operand &&
                  attribute.component == cases[i].component &&
                  attribute.flag_mask == flag_mask,
              "typed attribute selected-child projection differs from its authored contract", op);
        if (code == OP_IGETATTR1_REG_INT_REG || code == OP_IGETATTR1_REG_REG_REG) {
            check(signal.state == RXOP_SIGNAL_STATE_NONE &&
                      signal.phase == RXOP_SIGNAL_PHASE_NONE &&
                      signal.source == RXOP_SIGNAL_SOURCE_NONE && !signal.static_names &&
                      signal.failure_writes == RXOP_OP_NONE &&
                      signal.failure_component_writes == RXOP_COMPONENT_NONE &&
                      signal.failure_context_writes == RXOP_CONTEXT_NONE &&
                      signal.dependencies == RXOP_SIGNAL_DEP_NONE &&
                      signal.continuations == RXOP_SIGNAL_CONT_NORMAL,
                  "trusted existing-child integer GET has no catchable bounds edge", op);
        } else {
            check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
                      signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
                      signal.static_names && !strcmp(signal.static_names, "OUT_OF_RANGE") &&
                      signal.failure_writes == RXOP_OP_NONE &&
                      signal.failure_component_writes == RXOP_COMPONENT_NONE &&
                      signal.failure_context_writes == RXOP_CONTEXT_NONE &&
                      (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
                  "checked typed attribute bounds failure must precede all writes", op);
        }
        check(effects.state == RXOP_EFFECT_CLASSIFIED &&
                  effects.callback_inventory_complete && !rxop_callback_obligations(code) &&
                  !(effects.semantics & (RXOP_SEM_ALIAS_CREATE | RXOP_SEM_ALIAS_RELEASE |
                        RXOP_SEM_REFERENCE_CREATE | RXOP_SEM_REFERENCE_RELEASE |
                        RXOP_SEM_LIFETIME_END | RXOP_SEM_OPAQUE)) &&
                  rxop_binding_action(code) == RXOP_BINDING_NONE &&
                  !rxop_context_read_mask(code) && !rxop_context_write_mask(code),
              "typed attribute transfer has no binding, native hook or numeric-context duty", op);
        check(rxop_component_reads(code, object - 1u) == RXOP_COMPONENT_ATTRIBUTE_COUNT &&
                  rxop_component_writes(code, object - 1u) == RXOP_COMPONENT_NONE &&
                  rxop_component_reads(code, 1u) ==
                        (rxop_format_operand_type(op->format, 1u) == OP_REG
                         ? RXOP_COMPONENT_INTEGER : RXOP_COMPONENT_NONE),
              "typed attribute root/count and register index are distinct from the selected child", op);
        if (getter) {
            check(rxop_component_writes(code, value_operand - 1u) == cases[i].component &&
                      rxop_value_writer(code, value_operand - 1u) == RXOP_VALUE_WRITER_FIELD &&
                      rxop_definition_components(code, value_operand - 1u) == RXOP_COMPONENT_NONE,
                  "typed attribute getter replaces only the destination component", op);
        } else {
            check(rxop_component_reads(code, value_operand - 1u) ==
                        (rxop_format_operand_type(op->format, value_operand - 1u) == OP_REG
                         ? cases[i].component : RXOP_COMPONENT_NONE) &&
                      (effects.semantics & RXOP_SEM_INDIRECT_WRITE),
                  "typed attribute setter reads its typed source and writes through the selected child", op);
        }
        for (operand = 0u; operand < 3u; ++operand) {
            check(rxop_component_clears(code, operand) == RXOP_COMPONENT_NONE,
                  "typed attribute transfer must preserve other destination facets", op);
            check(rxop_flag_may_reads(code, operand) ==
                        (!getter && operand + 1u == value_operand &&
                         rxop_format_operand_type(op->format, operand) == OP_REG ? flag_mask : 0u) &&
                      rxop_flag_may_writes(code, operand) ==
                        (getter && operand + 1u == value_operand ? flag_mask : 0u),
                  "typed attribute string facts are distinct from unrelated status", op);
        }
    }
}

static void check_retired_inline_opcodes(void) {
    static const int retired[] = { OP_RESERVED_502, OP_RESERVED_661, OP_RESERVED_662,
        OP_RESERVED_663, OP_RESERVED_664 };
    size_t i;
    check(OP_RESERVED_502 == 502 && OP_SIGNALORIGIN_STRING_REG_REG == 660 && OP_RESERVED_661 == 661 &&
              OP_RESERVED_662 == 662 && OP_RESERVED_663 == 663 && OP_RESERVED_664 == 664,
          "retired inline operations preserve their RXBIN numeric identities", NULL);
    for (i = 0u; i < sizeof(retired) / sizeof(retired[0]); ++i) {
        int opcode = retired[i];
        RxOpEffects effects = rxop_effects(opcode);
        RxOpCallContract call = rxop_call_contract(opcode);
        check(!rxop_is_source_mnemonic(op_table[opcode].mnemonic) &&
                  rxop_format_operand_count(op_table[opcode].format) == 0u &&
                  effects.state == RXOP_EFFECT_RESERVED && effects.optimizer_barrier &&
                  rxop_signal_contract(opcode).state == RXOP_SIGNAL_STATE_UNKNOWN &&
                  !rxop_call_invokes(opcode) && call.kind == RXOP_CALL_NONE &&
                  !call.result_operand && !call.target_operand &&
                  !rxop_scope_continuation_operand(opcode) && !rxop_recipe_operand(opcode) &&
                  rxop_binding_action(opcode) == RXOP_BINDING_NONE &&
                  !strcmp(rxop_binding_recipe(opcode), "") &&
                  rxop_operand_relocation(opcode, 0u) == RXOP_RELOC_UNKNOWN &&
                  rxop_abi_contract(opcode, RXOP_ABI_ENTRY).state == RXOP_ABI_UNKNOWN &&
                  rxop_observation_mask(opcode) == RXOP_ACTIVATION_UNKNOWN &&
                  rxop_callback_obligations(opcode) == RXOP_CALLBACK_UNKNOWN,
              "retired operation is unavailable and grants no executable or optimizer contract", &op_table[opcode]);
    }
    for (i = 0u; i < OP_MAX_INSTRUCTIONS; ++i)
        check(strncmp(op_table[i].mnemonic, "INLENTER", 8u) &&
                  strncmp(op_table[i].mnemonic, "LINKARGV", 8u) &&
                  strncmp(op_table[i].mnemonic, "QGLOBBIND", 9u),
              "retired inline mnemonics are absent from the opcode catalogue", &op_table[i]);
}

static void check_value_writer_inventory(void) {
    static const int stem_outputs[] = {
        OP_STEMGET_REG_REG_REG, OP_STEMGET2_REG_REG_REG_REG,
        OP_STEMKEYAT_REG_REG_REG, OP_STEMVALUEAT_REG_REG_REG
    };
    int opcode;
    size_t setter_count = 0, field_count = 0, stem;
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        RxOpEffects effects = rxop_effects(opcode);
        size_t operand, count = rxop_format_operand_count(op_table[opcode].format);
        const char *signature = effects.value_writers_signature;
        if (signature) {
            check(strlen(signature) == count, "writer signature covers the complete explicit operand vector", &op_table[opcode]);
            for (operand = 0; operand < strlen(signature); ++operand)
                check(strchr("0fs?", signature[operand]) != NULL,
                      "writer signature contains only canonical kinds", &op_table[opcode]);
        }
        for (operand = 0; operand < count; ++operand) {
            RxOpValueWriter writer = rxop_value_writer(opcode, operand);
            if (!rxop_effect_writes_operand(&effects, operand)) {
                if (effects.state == RXOP_EFFECT_CLASSIFIED)
                    check(writer == RXOP_VALUE_WRITER_NONE,
                          "unwritten explicit operand has no value writer", &op_table[opcode]);
                if (signature && operand < strlen(signature))
                    check(signature[operand] == '0', "writer annotation cannot create an explicit output", &op_table[opcode]);
            }
            if (writer == RXOP_VALUE_WRITER_SETTER) {
                ++setter_count;
                check(rxop_effect_writes_operand(&effects, operand) &&
                          (rxop_component_clears(opcode, operand) &
                           (RXOP_COMPONENT_REFERENCE | RXOP_COMPONENT_NATIVE_PAYLOAD)) ==
                              (RXOP_COMPONENT_REFERENCE | RXOP_COMPONENT_NATIVE_PAYLOAD) &&
                          !rxop_callback_outputs(opcode, operand),
                      "shared setter keeps reference/native release without a Rexx finalizer callback", &op_table[opcode]);
            } else if (writer == RXOP_VALUE_WRITER_FIELD) {
                ++field_count;
                check(!(rxop_component_clears(opcode, operand) &
                        (RXOP_COMPONENT_REFERENCE | RXOP_COMPONENT_NATIVE_PAYLOAD)),
                      "field/copy writer does not invent an unrelated payload release", &op_table[opcode]);
            }
        }
    }
    check(setter_count >= 200u && field_count >= 25u,
          "VM setter inventory covers scalar/string setters and independent field controls", NULL);
    for (stem = 0; stem < sizeof(stem_outputs) / sizeof(stem_outputs[0]); ++stem) {
        opcode = stem_outputs[stem];
        check(rxop_value_writer(opcode, 0) == RXOP_VALUE_WRITER_UNKNOWN &&
                  rxop_component_clears(opcode, 0) == RXOP_COMPONENT_NONE &&
                  !rxop_callback_outputs(opcode, 0),
              "selected stem child keeps alias-conditional writer facts without a finalizer callback",
              &op_table[opcode]);
    }
    check(rxop_value_writer(OP_IAND_REG_REG_INT, 0) == RXOP_VALUE_WRITER_SETTER &&
              rxop_value_writer(OP_IAND_REG_REG_REG, 0) == RXOP_VALUE_WRITER_SETTER &&
              rxop_value_writer(OP_LOAD_REG_INT, 0) == RXOP_VALUE_WRITER_SETTER &&
              rxop_value_writer(OP_LOAD_REG_FLOAT, 0) == RXOP_VALUE_WRITER_SETTER &&
              rxop_value_writer(OP_LOAD_REG_STRING, 0) == RXOP_VALUE_WRITER_SETTER &&
              rxop_value_writer(OP_SETLINKILOAD_REG_REG_INT_REG_REG_INT, 4) == RXOP_VALUE_WRITER_SETTER,
          "representative scalar/string and non-first shared setters have authoritative writer kinds", NULL);
    check(rxop_value_writer(OP_STRLEN_REG_REG, 0) == RXOP_VALUE_WRITER_FIELD &&
              rxop_value_writer(OP_GETNUMDGTS_REG, 0) == RXOP_VALUE_WRITER_FIELD &&
              rxop_value_writer(OP_ICOPY_REG_REG, 0) == RXOP_VALUE_WRITER_FIELD &&
              !rxop_callback_outputs(OP_STRLEN_REG_REG, 0) &&
              !rxop_callback_outputs(OP_GETNUMDGTS_REG, 0) &&
              !rxop_callback_outputs(OP_ICOPY_REG_REG, 0),
          "reviewed raw field writes remain distinct from shared setters", NULL);
    check(rxop_value_writer(OP_METALOADDATA_REG_REG_REG, 0) == RXOP_VALUE_WRITER_UNKNOWN &&
              rxop_value_writer(OP_STRUPPER_REG_REG, 0) == RXOP_VALUE_WRITER_UNKNOWN &&
              !rxop_callback_outputs(OP_STRUPPER_REG_REG, 0) &&
              (rxop_callback_obligations(OP_STRUPPER_REG_REG) & RXOP_CALLBACK_UNKNOWN) &&
              rxop_value_writer(-1, 0) == RXOP_VALUE_WRITER_UNKNOWN &&
              rxop_value_writer(OP_LOAD_REG_INT, 9) == RXOP_VALUE_WRITER_UNKNOWN &&
              rxop_signal_contract(OP_IAND_REG_REG_INT).state == RXOP_SIGNAL_STATE_UNKNOWN,
          "hidden, alias-conditional and unreviewed writers retain uncertainty without changing signal contracts", NULL);
}

static void check_output_intrinsic_footprints(void) {
    static const int outputs[] = {
        OP_SAY_REG, OP_SAYX_REG, OP_SAYX_STRING, OP_SAY_INT,
        OP_SAY_FLOAT, OP_SAY_STRING, OP_SAY_CHAR
    };
    static const int getters[] = {
        OP_GETNUMDGTS_REG, OP_GETNUMFUZ_REG, OP_GETNUMFRM_REG,
        OP_GETNUMCAS_REG, OP_GETNUMSTD_REG
    };
    static const unsigned int contexts[] = {
        RXOP_CONTEXT_DIGITS, RXOP_CONTEXT_FUZZ, RXOP_CONTEXT_FORM,
        RXOP_CONTEXT_CASE, RXOP_CONTEXT_STANDARD
    };
    size_t i;
    for (i = 0; i < sizeof(outputs) / sizeof(outputs[0]); ++i) {
        int opcode = outputs[i];
        int register_input = opcode == OP_SAY_REG || opcode == OP_SAYX_REG;
        RxOpEffects effects = rxop_effects(opcode);
        check(rxop_intrinsic_value_footprint_is_known(opcode) &&
                  effects.state == RXOP_EFFECT_CLASSIFIED &&
                  effects.implicit == RXOP_IMPLICIT_NONE &&
                  rxop_effect_reads_operand(&effects, 0) == register_input &&
                  !rxop_effect_writes_operand(&effects, 0) &&
                  !rxop_effect_kills_operand(&effects, 0) &&
                  rxop_component_may_reads(opcode, 0) ==
                      (register_input ? RXOP_COMPONENT_STRING : RXOP_COMPONENT_NONE) &&
                  rxop_observed_components(opcode, 0) ==
                      (register_input ? RXOP_COMPONENT_STRING : RXOP_COMPONENT_NONE) &&
                  rxop_observation_is_known(opcode, 0) &&
                  rxop_observed_flags(opcode, 0) == 0 &&
                  rxop_component_may_writes(opcode, 0) == RXOP_COMPONENT_NONE,
              "output intrinsic value footprint is complete and observes only its typed input",
              &op_table[opcode]);
        check((effects.semantics & RXOP_SEM_OPAQUE) &&
                  rxop_host_callbacks(opcode) && rxop_residual_observable(opcode) &&
                  rxop_signal_contract(opcode).state == RXOP_SIGNAL_STATE_UNKNOWN,
              "known intrinsic output footprint retains opaque host, signal and observable residuals",
              &op_table[opcode]);
        check(rxop_context_read_mask(opcode) ==
                      (RXOP_CONTEXT_EXTERNAL | RXOP_CONTEXT_LOCALE) &&
                  rxop_context_write_mask(opcode) == RXOP_CONTEXT_READ_NONE &&
                  rxop_callback_obligations(opcode) == RXOP_CALLBACK_HOST &&
                  rxop_execution_signal_contract(opcode).state == RXOP_SIGNAL_STATE_UNKNOWN,
              "known intrinsic output context access retains external dependencies and the host envelope",
              &op_table[opcode]);
    }
    for (i = 0; i < sizeof(getters) / sizeof(getters[0]); ++i) {
        int opcode = getters[i];
        RxOpEffects effects = rxop_effects(opcode);
        check(rxop_intrinsic_value_footprint_is_known(opcode) &&
                  !rxop_effect_reads_operand(&effects, 0) &&
                  rxop_effect_writes_operand(&effects, 0) &&
                  rxop_component_writes(opcode, 0) == RXOP_COMPONENT_INTEGER &&
                  rxop_value_writer(opcode, 0) == RXOP_VALUE_WRITER_FIELD &&
                  rxop_context_read_mask(opcode) == contexts[i] &&
                  rxop_context_write_mask(opcode) == RXOP_CONTEXT_NONE &&
                  (effects.semantics & RXOP_SEM_OPAQUE) &&
                  !rxop_host_callbacks(opcode) &&
                  !rxop_callback_obligations(opcode) &&
                  rxop_signal_contract(opcode).state == RXOP_SIGNAL_STATE_NONE,
              "numeric getter has an empty value footprint and retains its context/effect contract",
              &op_table[opcode]);
    }
    check(!rxop_intrinsic_value_footprint_is_known(-1) &&
              !rxop_intrinsic_value_footprint_is_known(OP_MAX_INSTRUCTIONS) &&
              !rxop_intrinsic_value_footprint_is_known(OP_RESERVED_088) &&
              !rxop_intrinsic_value_footprint_is_known(OP_READLINE_REG) &&
              !rxop_intrinsic_value_footprint_is_known(OP_CALL_FUNC),
          "unclassified external footprints remain unknown rather than empty", NULL);
}

static void check_callback_execution_contracts(void) {
    int opcode;
    RxOpSignalContract intrinsic, execution;
    unsigned int obligations;
    static const int calls[] = {
        OP_CALL_FUNC, OP_CALL_REG_FUNC, OP_CALL_REG_FUNC_REG,
        OP_DCALL_REG_REG_REG, OP_SWAPCALL_REG_FUNC_REG_REG_REG,
        OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG,
        OP_SETTPCALL_REG_FUNC_REG_REG_INT, OP_CALL1_REG_FUNC_REG,
        OP_CALL2_REG_FUNC_REG_REG, OP_CALL3_REG_FUNC_REG_REG_REG,
        OP_CALL4_REG_FUNC_REG_REG_REG_REG
    };
    static const int returns[] = {
        OP_RET, OP_RET_REG, OP_RET_INT, OP_RET_FLOAT, OP_RET_STRING
    };
    static const int exits[] = { OP_EXIT, OP_EXIT_REG, OP_EXIT_INT };
    static const int byte_appends[] = { OP_APPEND_REG_REG, OP_SAPPEND_REG_REG };
    static const int intrinsic_only[] = {
        OP_MINLINKATTR1_REG_REG_INT, OP_STOI_REG_REG, OP_STOI_REG,
        OP_STOF_REG, OP_BSETI64_REG_REG_REG, OP_BSETF32_REG_REG_REG
    };
    size_t member;
    check(rxop_ignored_successor_operand(OP_BCTP_ID_REG) == 0 &&
              rxop_ignored_successor_operand(OP_INC_REG) == -1,
          "fused INC/BR ignored failure selects its label; ordinary INC skips lexically",
          &op_table[OP_BCTP_ID_REG]);
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; opcode++) {
        size_t operand;
        size_t count = rxop_format_operand_count(op_table[opcode].format);
        RxOpEffects effects = rxop_effects(opcode);
        const char *recipe = rxop_binding_recipe(opcode);
        obligations = rxop_callback_obligations(opcode);
        intrinsic = rxop_signal_contract(opcode);
        execution = rxop_execution_signal_contract(opcode);
        if (!effects.callback_inventory_complete && (!recipe || !recipe[0]))
            check(obligations & RXOP_CALLBACK_UNKNOWN,
                  "missing callback inventory is not empty", &op_table[opcode]);
        for (operand = 0; operand < count; operand++) {
            check(!rxop_callback_outputs(opcode, operand) && !rxop_callback_capacity(opcode, operand),
                  "conforming destination and retained-capacity cleanup never add Rexx callbacks", &op_table[opcode]);
            check(!rxop_callback_inputs(opcode, operand),
                  "transparent source ownership hooks add no Rexx callback route", &op_table[opcode]);
        }
        if (obligations)
            check(execution.state == RXOP_SIGNAL_STATE_UNKNOWN &&
                      execution.phase == RXOP_SIGNAL_PHASE_UNKNOWN &&
                      execution.source == RXOP_SIGNAL_SOURCE_UNKNOWN &&
                      execution.continuations ==
                          ((effects.flow == FLOW_TERM &&
                            (effects.semantics & RXOP_SEM_RETURN))
                              ? RXOP_SIGNAL_CONT_NORMAL | RXOP_SIGNAL_CONT_UNWIND |
                                    RXOP_SIGNAL_CONT_TERMINAL
                              : RXOP_SIGNAL_CONT_ALL) &&
                      execution.policy_effect == RXOP_POLICY_EFFECT_UNKNOWN,
                  "possible hook carries independent unknown execution control", &op_table[opcode]);
        else
            check(execution.state == intrinsic.state && execution.phase == intrinsic.phase &&
                      execution.source == intrinsic.source &&
                      execution.continuations == intrinsic.continuations,
                  "complete no-hook inventory preserves intrinsic execution control", &op_table[opcode]);
    }
    opcode = OP_LINKREF_REG_REG;
    execution = rxop_execution_signal_contract(opcode);
    check(rxop_effects(opcode).callback_inventory_complete &&
              rxop_callback_obligations(opcode) == RXOP_CALLBACK_NONE &&
              execution.state == RXOP_SIGNAL_STATE_KNOWN &&
              execution.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              execution.source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
              execution.static_names && !strcmp(execution.static_names, "REFERENCE_INVALID") &&
              rxop_binding_recipe(opcode) && !strcmp(rxop_binding_recipe(opcode), "reference:1:2"),
          "LINKREF pointer assignment has no callback and retains prewrite reference validation",
          &op_table[opcode]);
    for (member = 0; member < sizeof(byte_appends) / sizeof(byte_appends[0]); ++member) {
        opcode = byte_appends[member];
        intrinsic = rxop_signal_contract(opcode);
        execution = rxop_execution_signal_contract(opcode);
        check(rxop_effects(opcode).callback_inventory_complete &&
                  rxop_callback_obligations(opcode) == RXOP_CALLBACK_NONE,
              "byte append helpers have complete no-callback inventories", &op_table[opcode]);
        check(intrinsic.state == RXOP_SIGNAL_STATE_UNKNOWN &&
                  execution.state == intrinsic.state && execution.phase == intrinsic.phase &&
                  execution.source == intrinsic.source &&
                  execution.continuations == intrinsic.continuations &&
                  execution.policy_effect == intrinsic.policy_effect,
              "byte append callback completeness preserves unknown intrinsic signals", &op_table[opcode]);
    }
    /* These native bodies only grow/bind attribute storage, parse scalars or
     * write checked packed bytes. Allocation/cleanup is not Rexx execution;
     * their separately declared intrinsic failure contracts remain independent. */
    for (member = 0; member < sizeof(intrinsic_only) / sizeof(intrinsic_only[0]); ++member) {
        opcode = intrinsic_only[member];
        intrinsic = rxop_signal_contract(opcode);
        execution = rxop_execution_signal_contract(opcode);
        check(rxop_effects(opcode).callback_inventory_complete &&
                  rxop_callback_obligations(opcode) == RXOP_CALLBACK_NONE,
              "attribute binding, scalar parse and packed stores have no callback route",
              &op_table[opcode]);
        check(execution.state == intrinsic.state && execution.phase == intrinsic.phase &&
                  execution.source == intrinsic.source &&
                  execution.failure_writes == intrinsic.failure_writes &&
                  execution.failure_component_writes == intrinsic.failure_component_writes &&
                  execution.dependencies == intrinsic.dependencies &&
                  execution.continuations == intrinsic.continuations,
              "no-callback inventory preserves intrinsic failure and mutation obligations",
              &op_table[opcode]);
    }
    for (member = 0; member < sizeof(calls) / sizeof(calls[0]); ++member) {
        opcode = calls[member];
        obligations = rxop_callback_obligations(opcode);
        check(rxop_effects(opcode).callback_inventory_complete &&
                  !(obligations & RXOP_CALLBACK_UNKNOWN) &&
                  (obligations & RXOP_CALLBACK_INVOCATION),
              "complete CALL inventory retains provider invocation", &op_table[opcode]);
    }
    for (member = 0; member < sizeof(returns) / sizeof(returns[0]); ++member) {
        opcode = returns[member];
        obligations = rxop_callback_obligations(opcode);
        check(rxop_effects(opcode).callback_inventory_complete &&
                  obligations == RXOP_CALLBACK_NONE &&
                  !rxop_abi_callbacks(opcode) && !rxop_departure_callbacks(opcode),
              "RET result/copyback ownership and cleanup add no Rexx callback", &op_table[opcode]);
        intrinsic = rxop_signal_contract(opcode);
        execution = rxop_execution_signal_contract(opcode);
        check(execution.state == intrinsic.state && execution.phase == intrinsic.phase &&
                  execution.source == intrinsic.source &&
                  execution.continuations == intrinsic.continuations &&
                  execution.policy_effect == intrinsic.policy_effect,
              "transparent return hooks preserve intrinsic departure control", &op_table[opcode]);
    }
    for (member = 0; member < sizeof(exits) / sizeof(exits[0]); ++member) {
        RxOpEffects effects;
        opcode = exits[member];
        effects = rxop_effects(opcode);
        intrinsic = rxop_signal_contract(opcode);
        execution = rxop_execution_signal_contract(opcode);
        check(effects.callback_inventory_complete &&
                  rxop_callback_obligations(opcode) == RXOP_CALLBACK_NONE &&
                  effects.flow == FLOW_TERM &&
                  !(effects.semantics & RXOP_SEM_RETURN) &&
                  rxop_normal_successors(opcode) == 0 &&
                  !rxop_normal_fallthrough(opcode),
              "EXIT finishes execution without a Rexx callback or caller return", &op_table[opcode]);
        check(intrinsic.state == RXOP_SIGNAL_STATE_NONE &&
                  execution.state == intrinsic.state && execution.phase == intrinsic.phase &&
                  execution.source == intrinsic.source &&
                  execution.continuations == intrinsic.continuations &&
                  execution.policy_effect == intrinsic.policy_effect,
              "EXIT cleanup invents no resumable callback or handler policy", &op_table[opcode]);
    }
    check(rxop_execution_signal_contract(OP_COPY_REG_REG).state == RXOP_SIGNAL_STATE_NONE &&
              rxop_callback_obligations(OP_COPY_REG_REG) == RXOP_CALLBACK_NONE,
          "ordinary COPY adds no catchable source-hook continuation", NULL);
    {
        static const int pure[] = {
            OP_BPON_FUNC, OP_BPON, OP_BPOFF, OP_SIGIGNORE_STRING,
            OP_SIGHALT_STRING, OP_SIGSHALT_STRING, OP_SIGBR_ID_STRING,
            OP_SIGBRV_ID_REG_STRING, OP_SIGCALL_FUNC_STRING,
            OP_SIGCALLA_FUNC_STRING, OP_SIGCALLBR_ID_FUNC_STRING,
            OP_SIGPUSH_STRING, OP_SIGPOP_STRING,
            OP_INC0, OP_DEC0, OP_INC1, OP_DEC1, OP_INC2, OP_DEC2,
            OP_ITOF_REG_REG, OP_SUBSTRING_REG_REG_REG_REG,
            OP_SETTPSWAP_REG_INT_REG, OP_IGETUNLINK_REG_REG,
            OP_ISETUNLINK_REG_REG, OP_ISETUNLINKN_REG_REG_REG,
            OP_LINKATTR_REG_REG_INT, OP_LINKATTR1_REG_REG_INT,
            OP_LINKTOATTR_REG_REG_REG, OP_UNLINKATTR_REG_REG
        };
        size_t index;
        for (index = 0; index < sizeof(pure) / sizeof(pure[0]); index++) {
            int code = pure[index];
            intrinsic = rxop_signal_contract(code);
            execution = rxop_execution_signal_contract(code);
            check(!rxop_callback_obligations(code) &&
                      execution.state == intrinsic.state &&
                      execution.phase == intrinsic.phase &&
                      execution.policy_effect == intrinsic.policy_effect,
                  "reviewed COW policy/raw-field/pointer recipe has no hidden value hook", &op_table[code]);
        }
        check((rxop_callback_obligations(OP_ILOADSETUNLINK_REG_INT) & RXOP_CALLBACK_UNKNOWN) &&
                  (rxop_callback_obligations(OP_DTOS_REG) & RXOP_CALLBACK_UNKNOWN) &&
                  !rxop_callback_obligations(OP_CONCAT_REG_STRING_REG) &&
                  !rxop_callback_obligations(OP_SETATTRS_REG_INT) &&
                  !rxop_callback_obligations(OP_NULL_REG),
              "unreviewed routes remain unknown while reviewed string/resize cleanup has no callback", NULL);
    }
    intrinsic = rxop_signal_contract(OP_LOAD_REG_INT);
    execution = rxop_execution_signal_contract(OP_LOAD_REG_INT);
    check(intrinsic.state == RXOP_SIGNAL_STATE_NONE &&
              rxop_callback_obligations(OP_LOAD_REG_INT) == RXOP_CALLBACK_NONE &&
              execution.state == RXOP_SIGNAL_STATE_NONE,
          "scalar setter release has no Rexx callback or secondary catchable outcome", NULL);
    check(!rxop_callback_obligations(OP_ITOS_REG) &&
              !rxop_callback_obligations(OP_FTOS_REG) &&
              !rxop_callback_obligations(OP_FTOI_REG) &&
              !rxop_callback_obligations(OP_SETOBJTYPE_REG_STRING) &&
              !rxop_callback_obligations(OP_GETNUMDGTS_REG) &&
              !rxop_callback_obligations(OP_ICOPY_REG_REG) &&
              !rxop_callback_obligations(OP_SWAP_REG_REG),
          "reviewed field/formatting/context/pointer operations preserve no-hook positives", NULL);
    check(rxop_component_may_reads(OP_SETTP_REG_INT, 0) == RXOP_COMPONENT_NONE &&
              rxop_component_writes(OP_SETTP_REG_INT, 0) == RXOP_COMPONENT_NONE &&
              rxop_component_write_is_known(OP_SETTP_REG_INT, 0) &&
              !rxop_callback_obligations(OP_SETTP_REG_INT) &&
              rxop_component_may_reads(OP_SETORTP_REG_INT, 0) == RXOP_COMPONENT_NONE &&
              rxop_component_write_is_known(OP_SETORTP_REG_INT, 0) &&
              !rxop_callback_obligations(OP_SETORTP_REG_INT) &&
              rxop_component_may_reads(OP_GETTP_REG_REG, 1) == RXOP_COMPONENT_NONE &&
              rxop_component_may_reads(OP_BRTPT_ID_REG, 1) == RXOP_COMPONENT_NONE,
          "public status operations leave value components and payload hooks untouched", NULL);
    check(rxop_signal_contract(OP_FTOI_REG).state == RXOP_SIGNAL_STATE_KNOWN &&
              rxop_execution_signal_contract(OP_FTOI_REG).state == RXOP_SIGNAL_STATE_KNOWN,
          "float-to-integer conversion retains its intrinsic error after callback audit", NULL);
    check(rxop_callback_obligations(OP_COPY_REG_REG) == RXOP_CALLBACK_NONE &&
              !(rxop_callback_obligations(OP_COPY_REG_REG) & RXOP_CALLBACK_CAPACITY) &&
              (rxop_callback_obligations(OP_SAYX_STRING) & RXOP_CALLBACK_HOST) &&
              (rxop_callback_obligations(OP_CALL_FUNC) & RXOP_CALLBACK_INVOCATION) &&
              rxop_callback_obligations(OP_RET_REG) == RXOP_CALLBACK_NONE,
          "explicit host/invocation callbacks survive transparent copy/return hooks", NULL);
    check((rxop_callback_obligations(OP_SWAPCALL_REG_FUNC_REG_REG_REG) & RXOP_CALLBACK_INVOCATION) &&
              rxop_execution_signal_contract(OP_SWAPCALL_REG_FUNC_REG_REG_REG).state == RXOP_SIGNAL_STATE_UNKNOWN,
          "pointer-only call prefix cannot suppress the fused invocation hook", NULL);
    check(!rxop_callback_postwrite_operand(OP_LOAD_REG_INT) &&
              !rxop_callback_postwrite_operand(OP_LOAD_REG_FLOAT) &&
              !rxop_callback_postwrite_operand(OP_LOAD_REG_STRING) &&
              !rxop_callback_postwrite_operand(OP_LOAD_REG_BINARY) &&
              !rxop_callback_postwrite_operand(OP_IAND_REG_REG_INT) &&
              !rxop_callback_postwrite_operand(OP_COPY_REG_REG) &&
              !rxop_callback_postwrite_operand(OP_NULL_REG) &&
              !rxop_callback_postwrite_operand(OP_CONCAT_REG_STRING_REG) &&
              !rxop_callback_postwrite_operand(OP_BSLICE_REG_REG_REG_REG) &&
              !rxop_callback_postwrite_operand(OP_STOBIN_REG) &&
              !rxop_callback_postwrite_operand(OP_SWAPCALL_REG_FUNC_REG_REG_REG) &&
              !rxop_callback_postwrite_operand(OP_RESERVED_661),
          "retired cleanup-callback postwrite profile no longer publishes a callback checkpoint", NULL);
    check(rxop_callback_obligations(OP_LOAD_REG_BINARY) == RXOP_CALLBACK_NONE &&
              !rxop_callback_normal_preserves_frame(OP_LOAD_REG_BINARY) &&
              rxop_signal_contract(OP_LOAD_REG_BINARY).phase == RXOP_SIGNAL_PHASE_PARTIAL_WRITES,
          "binary literal retains partial resource retirement without a cleanup callback", NULL);
    check(!rxop_callback_normal_preserves_frame(OP_LOAD_REG_INT) &&
              !rxop_callback_normal_preserves_frame(OP_COPY_REG_REG) &&
              rxop_callback_normal_preserves_frame(OP_SAYX_STRING) &&
              rxop_callback_normal_preserves_frame(OP_SAY_REG) &&
              !rxop_callback_normal_preserves_frame(OP_SWAPCALL_REG_FUNC_REG_REG_REG) &&
              !rxop_callback_normal_preserves_frame(OP_RESERVED_661) &&
              !rxop_callback_normal_preserves_frame(-1),
          "callback frame-table premise covers bytes-output routes, not absent COPY callbacks", NULL);
    check(!rxop_callback_preserves_signal_policy(OP_LOAD_REG_INT) &&
              !rxop_callback_preserves_signal_policy(OP_COPY_REG_REG) &&
              rxop_callback_preserves_signal_policy(OP_SAY_REG) &&
              rxop_callback_preserves_signal_policy(OP_SAYX_REG) &&
              rxop_callback_preserves_signal_policy(OP_SAYX_STRING) &&
              rxop_callback_preserves_signal_policy(OP_SAY_INT) &&
              rxop_callback_preserves_signal_policy(OP_SAY_FLOAT) &&
              rxop_callback_preserves_signal_policy(OP_SAY_STRING) &&
              rxop_callback_preserves_signal_policy(OP_SAY_CHAR),
          "public bytes-output callbacks preserve policy; COPY needs no callback premise", NULL);
    check(!rxop_callback_preserves_signal_policy(-1) &&
              !rxop_callback_preserves_signal_policy(OP_MAX_INSTRUCTIONS) &&
              !rxop_callback_preserves_signal_policy(OP_RESERVED_088) &&
              !rxop_callback_preserves_signal_policy(OP_SRCFPROCSEL_REG_STRING_REG) &&
              !rxop_callback_preserves_signal_policy(OP_CALL_FUNC) &&
              !rxop_callback_preserves_signal_policy(OP_SWAPCALL_REG_FUNC_REG_REG_REG) &&
              !rxop_callback_preserves_signal_policy(OP_RESERVED_661) &&
              !rxop_callback_preserves_signal_policy(OP_SETNUMDGTS_INT) &&
              rxop_callback_normal_preserves_frame(OP_SAYX_STRING) &&
              rxop_callback_obligations(OP_SAYX_STRING) == RXOP_CALLBACK_HOST &&
              rxop_execution_signal_contract(OP_SAYX_STRING).state == RXOP_SIGNAL_STATE_UNKNOWN,
          "policy-only premise leaves unknown routes, ABI, host observations and queued signals independent", NULL);
    {
        static const int byte_output[] = {
            OP_SAY_REG, OP_SAYX_REG, OP_SAYX_STRING, OP_SAY_INT,
            OP_SAY_FLOAT, OP_SAY_STRING, OP_SAY_CHAR
        };
        for (member = 0; member < sizeof(byte_output) / sizeof(byte_output[0]); member++) {
            opcode = byte_output[member];
            intrinsic = rxop_signal_contract(opcode);
            execution = rxop_execution_signal_contract(opcode);
            check(intrinsic.state == RXOP_SIGNAL_STATE_UNKNOWN &&
                      intrinsic.phase == RXOP_SIGNAL_PHASE_UNKNOWN &&
                      intrinsic.source == RXOP_SIGNAL_SOURCE_UNKNOWN &&
                      intrinsic.static_names == NULL &&
                      intrinsic.failure_writes == RXOP_OP_NONE &&
                      intrinsic.failure_component_writes == RXOP_COMPONENT_NONE &&
                      intrinsic.failure_context_writes == RXOP_CONTEXT_NONE &&
                      !rxop_signal_failure_writes_operand(&intrinsic, 0),
                  "unknown byte-output delivery does not invent intrinsic data writes", &op_table[opcode]);
            check(execution.state == RXOP_SIGNAL_STATE_UNKNOWN &&
                      execution.failure_writes == RXOP_OP_ALL &&
                      execution.failure_component_writes == RXOP_COMPONENT_ALL &&
                      rxop_callback_obligations(opcode) == RXOP_CALLBACK_HOST &&
                      (rxop_effects(opcode).semantics & RXOP_SEM_OPAQUE),
                  "byte-output callback execution retains its conservative independent envelope", &op_table[opcode]);
        }
    }
    check(rxop_callback_obligations(-1) == RXOP_CALLBACK_UNKNOWN &&
              rxop_callback_obligations(OP_MAX_INSTRUCTIONS) == RXOP_CALLBACK_UNKNOWN &&
              (rxop_callback_obligations(OP_RESERVED_088) & RXOP_CALLBACK_UNKNOWN),
          "invalid and reserved callback inventories fail closed", NULL);
    {
        static const int setters[] = {
            OP_SETNUMDGTS_REG, OP_SETNUMDGTS_INT, OP_SETNUMFUZ_REG, OP_SETNUMFUZ_INT,
            OP_SETNUMFRM_REG, OP_SETNUMFRM_INT, OP_SETNUMCAS_REG, OP_SETNUMCAS_INT,
            OP_SETNUMSTD_REG, OP_SETNUMSTD_INT, OP_NUMSCI_INT_INT_INT, OP_NUMENG_INT_INT_INT
        };
        static const unsigned int setter_contexts[] = {
            RXOP_CONTEXT_DIGITS, RXOP_CONTEXT_DIGITS, RXOP_CONTEXT_FUZZ, RXOP_CONTEXT_FUZZ,
            RXOP_CONTEXT_FORM, RXOP_CONTEXT_FORM, RXOP_CONTEXT_CASE, RXOP_CONTEXT_CASE,
            RXOP_CONTEXT_STANDARD, RXOP_CONTEXT_STANDARD,
            RXOP_CONTEXT_ALL_NUMERIC, RXOP_CONTEXT_ALL_NUMERIC
        };
        size_t index;
        for (index = 0u; index < sizeof(setters) / sizeof(*setters); ++index) {
            int code = setters[index];
            int register_input = index < 10u && index % 2u == 0u;
            RxOpEffects effects = rxop_effects(code);
            intrinsic = rxop_signal_contract(code);
            check(rxop_intrinsic_value_footprint_is_known(code) &&
                      rxop_effect_reads_operand(&effects, 0) == register_input &&
                      rxop_component_may_reads(code, 0) ==
                          (register_input ? RXOP_COMPONENT_INTEGER : RXOP_COMPONENT_NONE) &&
                      rxop_observed_components(code, 0) ==
                          (register_input ? RXOP_COMPONENT_INTEGER : RXOP_COMPONENT_NONE) &&
                      rxop_observation_is_known(code, 0) &&
                      !rxop_effect_writes_operand(&effects, 0) &&
                      !rxop_effect_kills_operand(&effects, 0) &&
                      !rxop_component_may_writes(code, 0) &&
                      (effects.semantics & RXOP_SEM_OPAQUE),
                  "numeric setter has a complete integer-only input footprint without Rexx value writes",
                  &op_table[code]);
            check(effects.callback_inventory_complete &&
                      !rxop_context_sync_callbacks(code) &&
                      rxop_callback_obligations(code) == RXOP_CALLBACK_NONE &&
                      !rxop_callback_normal_preserves_frame(code),
                  "numeric setter uses the total non-reentrant ABI-3 synchronization contract",
                  &op_table[code]);
            check(intrinsic.source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
                      intrinsic.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
                      intrinsic.static_names && !strcmp(intrinsic.static_names, "INVALID_ARGUMENTS") &&
                      rxop_execution_signal_contract(code).state == intrinsic.state &&
                      rxop_context_writes(code) == RXOP_CONTEXT_NUMERIC &&
                      rxop_context_read_mask(code) == RXOP_CONTEXT_READ_NONE &&
                      rxop_context_write_mask(code) == setter_contexts[index],
                  "numeric validation and writes survive without an invented sync callback", &op_table[code]);
        }
        check(!rxop_context_sync_callbacks(OP_GETNUMDGTS_REG) &&
                  !rxop_context_sync_callbacks(OP_CALL_FUNC) &&
                  !rxop_context_sync_callbacks(-1),
              "numeric getter and unrelated/invalid rows do not acquire a numeric sync route", NULL);
    }
}

static void check_callback_value_surfaces(void) {
    static const int bytes[] = {
        OP_SAY_REG, OP_SAYX_REG, OP_SAY_STRING, OP_SAYX_STRING,
        OP_SAY_INT, OP_SAY_FLOAT, OP_SAY_CHAR
    };
    static const int unknown[] = {
        OP_CALL3_REG_FUNC_REG_REG_REG, OP_DCALL_REG_REG_REG,
        OP_RESERVED_661, OP_SRCFPROCSEL_REG_STRING_REG,
        OP_RESERVED_088
    };
    size_t index, byte_routes = 0u;
    int opcode;
    check(rxop_callback_value_surface(OP_COPY_REG_REG) == RXOP_CALLBACK_VALUES_NONE &&
              rxop_callback_value_surface(OP_BCOPY_REG_REG) == RXOP_CALLBACK_VALUES_NONE,
          "transparent COPY/BCOPY expose no callback value handles", NULL);
    for (index = 0u; index < sizeof(bytes) / sizeof(*bytes); ++index) {
        opcode = bytes[index];
        check(rxop_callback_value_surface(opcode) == RXOP_CALLBACK_VALUES_BYTES_SNAPSHOT &&
                  !strcmp(rxop_callback_value_surface_name(rxop_callback_value_surface(opcode)),
                          "bytes-snapshot"),
              "SAY/SAYX public callback surface is copied bytes without a value handle", &op_table[opcode]);
        check(rxop_callback_obligations(opcode) == RXOP_CALLBACK_HOST &&
                  rxop_execution_signal_contract(opcode).state == RXOP_SIGNAL_STATE_UNKNOWN &&
                  rxop_callback_normal_preserves_frame(opcode) &&
                  rxop_callback_preserves_signal_policy(opcode),
              "bytes surface retains HOST control and value uncertainty while preserving frame", &op_table[opcode]);
    }
    for (index = 0u; index < sizeof(unknown) / sizeof(*unknown); ++index) {
        opcode = unknown[index];
        check(rxop_callback_value_surface(opcode) == RXOP_CALLBACK_VALUES_UNKNOWN,
              "resource, provider, ABI and unclassified routes have unknown value reach", &op_table[opcode]);
    }
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        unsigned int mask = rxop_callback_obligations(opcode);
        RxOpCallbackValueSurface surface = rxop_callback_value_surface(opcode);
        check((surface == RXOP_CALLBACK_VALUES_NONE) == (mask == RXOP_CALLBACK_NONE),
              "empty callback surface requires the complete no-callback route", &op_table[opcode]);
        if (surface == RXOP_CALLBACK_VALUES_BYTES_SNAPSHOT) {
            ++byte_routes;
            check(mask == RXOP_CALLBACK_HOST,
                  "combined callback routes cannot borrow the bytes-only surface", &op_table[opcode]);
        } else if (mask != RXOP_CALLBACK_NONE) {
            check(surface == RXOP_CALLBACK_VALUES_UNKNOWN,
                  "unreviewed nonempty callback routes retain unknown reach", &op_table[opcode]);
        }
    }
    check(byte_routes == sizeof(bytes) / sizeof(*bytes),
          "only the reviewed output family receives the byte-snapshot surface", NULL);
    check(rxop_callback_value_surface(-1) == RXOP_CALLBACK_VALUES_UNKNOWN &&
              rxop_callback_value_surface(OP_MAX_INSTRUCTIONS) == RXOP_CALLBACK_VALUES_UNKNOWN &&
              !strcmp(rxop_callback_value_surface_name((RxOpCallbackValueSurface)-1), "unknown"),
          "invalid callback surface queries retain unknown reach", NULL);
}

static void check_call_frame_contracts(void) {
    int opcode;
    check(RXOP_CALL_FRAME_REUSED_LOCALS_CLEAR == 0,
          "frame preparation follows the VM's disabled SAFE recycled-local mode", NULL);
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        RxOpCallFrameContract frame = rxop_call_frame_contract(opcode);
        RxOpCallCauseContract causes = rxop_call_cause_contract(opcode);
        if (!rxop_call_invokes(opcode)) {
            check(frame.state == (causes.state == RXOP_CALL_CAUSES_NONE
                      ? RXOP_CALL_FRAME_NONE : RXOP_CALL_FRAME_UNKNOWN) &&
                      frame.clear_role == RXOP_ABI_ROLE_NONE &&
                      frame.clear_extent == RXOP_ABI_EXTENT_NONE &&
                      frame.count_role == RXOP_ABI_ROLE_NONE,
                  "non-call/unclassified rows acquire no frame preparation sequence", &op_table[opcode]);
            continue;
        }
        check(frame.state == RXOP_CALL_FRAME_KNOWN &&
                  causes.state == RXOP_CALL_CAUSES_KNOWN &&
                  frame.fresh_mode == RXOP_CALL_FRAME_VALUE_INIT &&
                  frame.clear_role == RXOP_ABI_A0_ORIGINAL_BACKING &&
                  frame.clear_extent == RXOP_ABI_ACTIVE_TREE &&
                  frame.clear_when == RXOP_CALL_FRAME_REUSED_FRAME &&
                  frame.local_mode == RXOP_CALL_FRAME_RELINK_ORIGINAL &&
                  frame.count_role == frame.clear_role,
              "every invoking CALL has the bytecode fresh/reused a0-before-count sequence", &op_table[opcode]);
        check(!strcmp(rxop_call_frame_state_name(frame.state), "known") &&
                  !strcmp(rxop_call_frame_fresh_mode_name(frame.fresh_mode), "value-init") &&
                  !strcmp(rxop_abi_role_name(frame.clear_role), "a0-original-backing") &&
                  !strcmp(rxop_abi_extent_name(frame.clear_extent), "active-tree") &&
                  !strcmp(rxop_call_frame_clear_when_name(frame.clear_when), "reused-frame") &&
                  !strcmp(rxop_call_frame_local_mode_name(frame.local_mode), "relink-original") &&
                  !strcmp(rxop_abi_role_name(frame.count_role), "a0-original-backing"),
              "generated frame preparation names retain native roles, extent and reuse condition", &op_table[opcode]);
        check((rxop_callback_obligations(opcode) & RXOP_CALLBACK_INVOCATION) &&
                  rxop_execution_signal_contract(opcode).state == RXOP_SIGNAL_STATE_UNKNOWN,
              "known frame preparation does not suppress hooks or provider control", &op_table[opcode]);
    }
    check(rxop_call_frame_contract(-1).state == RXOP_CALL_FRAME_UNKNOWN &&
              rxop_call_frame_contract(OP_MAX_INSTRUCTIONS).state == RXOP_CALL_FRAME_UNKNOWN &&
              rxop_call_frame_contract(OP_RESERVED_088).state == RXOP_CALL_FRAME_UNKNOWN,
          "invalid and unclassified frame preparation queries remain unknown", NULL);
    check(rxop_call_frame_contract(OP_RESERVED_661).state == RXOP_CALL_FRAME_UNKNOWN &&
              rxop_call_frame_contract(OP_RET_REG).state == RXOP_CALL_FRAME_NONE,
          "reserved operation and ordinary return do not borrow CALL preparation", NULL);
    check(!strcmp(rxop_call_frame_state_name((RxOpCallFrameState)-1), "unknown") &&
              !strcmp(rxop_call_frame_fresh_mode_name((RxOpCallFrameFreshMode)-1), "unknown") &&
              !strcmp(rxop_call_frame_clear_when_name((RxOpCallFrameClearWhen)-1), "unknown") &&
              !strcmp(rxop_call_frame_local_mode_name((RxOpCallFrameLocalMode)-1), "unknown"),
          "invalid typed frame modes have no invented canonical name", NULL);
}

static void check_frame_control_contracts(void) {
    static const RxOpFrameControlEntryValue expected[] = {
        RXOP_FRAME_ENTRY_PARENT_BORROWED, RXOP_FRAME_ENTRY_NONE, RXOP_FRAME_ENTRY_EMPTY,
        RXOP_FRAME_ENTRY_NONE, RXOP_FRAME_ENTRY_EMPTY, RXOP_FRAME_ENTRY_PARENT_BORROWED_COW,
        RXOP_FRAME_ENTRY_UNMARKED, RXOP_FRAME_ENTRY_PARENT_INHERITED, RXOP_FRAME_ENTRY_OFF
    };
    static const RxOpAbiOperation retire_ops[] = {
        RXOP_ABI_CLEAR_FRAME_HANDLERS,
        RXOP_ABI_RELEASE_FRAME_POLICY, RXOP_ABI_RESTORE_NATIVE_POLICY,
        RXOP_ABI_RELEASE_FRAME_REFERENCES,
        RXOP_ABI_ABANDON_FRAME_INVOCATION, RXOP_ABI_UNPIN_FRAME_INVOCATION,
        RXOP_ABI_FINALIZE_FRAME_PAYLOADS,
        RXOP_ABI_RECYCLE_FRAME
    };
    static const char *const mask_names[] = { "plugin-owners", "policy", "handlers", "scope",
        "references", "ancestor-references", "child", "retire", "foreign", "signal", "unknown" };
    unsigned int seen = 0u;
    int opcode;
    size_t i;
    RxOpAbiContract retire = rxop_abi_contract(OP_RET_INT, RXOP_ABI_FRAME_RETIRE);
    check(rxop_frame_plugin_ownership() == RXOP_FRAME_PLUGIN_OWNERSHIP_NONE_PUBLISHED_INTERFACE_V1 &&
              !strcmp(rxop_frame_plugin_ownership_name(rxop_frame_plugin_ownership()), "none-published-interface.v1") &&
              !strcmp(rxop_frame_plugin_ownership_name(RXOP_FRAME_PLUGIN_OWNERSHIP_UNKNOWN), "unknown") &&
              !strcmp(rxop_frame_plugin_ownership_name((RxOpFramePluginOwnership)-1), "unknown") &&
              !strcmp(rxop_frame_plugin_ownership_name((RxOpFramePluginOwnership)2), "unknown"),
          "published frame plugin nonownership is typed and invalid states remain unknown", NULL);
    check(!rxop_callback_obligations(OP_LOAD_REG_INT) && rxop_host_callbacks(OP_SAY_REG) &&
              !rxop_context_sync_callbacks(OP_SETNUMDGTS_INT) &&
              (rxop_observation_mask(OP_METALINKPREG_REG_REG) & RXOP_ACTIVATION_FRAME),
          "provider convention removes only cleanup/sync callbacks and retains host/physical observations", NULL);
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        RxOpCallFrameState state = rxop_call_frame_control_state(opcode);
        RxOpFrameControlContract control = rxop_frame_control_contract(opcode);
        check(state == rxop_call_frame_contract(opcode).state,
              "child control entry has the exact bytecode frame-preparation guard", &op_table[opcode]);
        for (i = 0u; i < RXOP_FRAME_ENTRY_FIELD_COUNT; ++i) {
            RxOpFrameControlEntryValue value = rxop_call_frame_control_entry(opcode, (RxOpFrameControlEntryField)i);
            if (state == RXOP_CALL_FRAME_KNOWN) {
                RxOpFrameControlEntryValue wanted = i < sizeof(expected) / sizeof(expected[0])
                        ? expected[i] : (rxop_call_contract(opcode).window_operand
                                ? RXOP_FRAME_ENTRY_MAPPED_WINDOW : RXOP_FRAME_ENTRY_NONE);
                check(value == wanted,
                      "ordinary child inherits nonowners and resets control independently of recycled values", &op_table[opcode]);
            } else check(value == (state == RXOP_CALL_FRAME_NONE ? RXOP_FRAME_ENTRY_NONE : RXOP_FRAME_ENTRY_UNKNOWN),
                         "unavailable child entry grants no reset or plugin ownership fact", &op_table[opcode]);
        }
        if (control.state == RXOP_FRAME_CONTROL_KNOWN) {
            check(!(control.mask & RXOP_FRAME_CONTROL_UNCLASSIFIED),
                  "complete intrinsic control has no unknown-inventory bit", &op_table[opcode]);
            if (rxop_callback_obligations(opcode))
                check(control.mask & RXOP_FRAME_CONTROL_FOREIGN,
                      "a known intrinsic control inventory retains every callback route", &op_table[opcode]);
            if (rxop_call_invokes(opcode))
                check(control.mask & RXOP_FRAME_CONTROL_CHILD,
                      "ordinary invocation requires independent transitive control closure", &op_table[opcode]);
            check(!(control.mask & RXOP_FRAME_CONTROL_SCOPE),
                  "surviving instructions do not mutate a retired inline scope", &op_table[opcode]);
        } else check(control.mask == RXOP_FRAME_CONTROL_UNCLASSIFIED,
                     "incomplete control inventory is never an empty preservation mask", &op_table[opcode]);
    }
    check(rxop_call_frame_control_entry(OP_CALL3_REG_FUNC_REG_REG_REG, RXOP_FRAME_ENTRY_CALLER_WINDOW) == RXOP_FRAME_ENTRY_NONE &&
              rxop_call_frame_control_entry(OP_CALL_REG_FUNC_REG, RXOP_FRAME_ENTRY_CALLER_WINDOW) == RXOP_FRAME_ENTRY_MAPPED_WINDOW &&
              rxop_call_frame_control_entry(OP_DCALL_REG_REG_REG, RXOP_FRAME_ENTRY_CALLER_WINDOW) == RXOP_FRAME_ENTRY_MAPPED_WINDOW &&
              rxop_call_frame_control_entry(OP_SWAPCALL_REG_FUNC_REG_REG_REG, RXOP_FRAME_ENTRY_CALLER_WINDOW) == RXOP_FRAME_ENTRY_MAPPED_WINDOW,
          "fixed and counted/fused caller window ownership remain distinct", NULL);
    check(rxop_frame_control_contract(OP_GETNUMDGTS_REG).state == RXOP_FRAME_CONTROL_KNOWN &&
              rxop_frame_control_contract(OP_GETNUMDGTS_REG).mask == RXOP_FRAME_CONTROL_NONE &&
              rxop_frame_control_contract(OP_LOAD_REG_INT).mask == RXOP_FRAME_CONTROL_NONE &&
              (rxop_frame_control_contract(OP_SAY_REG).mask & RXOP_FRAME_CONTROL_FOREIGN),
          "getter and cleanup-only setter have no callback while byte host output keeps its route", NULL);
    check((rxop_frame_control_contract(OP_MKREF_REG_REG).mask &
              (RXOP_FRAME_CONTROL_REFERENCES | RXOP_FRAME_CONTROL_ANCESTOR_REFERENCES)) ==
              (RXOP_FRAME_CONTROL_REFERENCES | RXOP_FRAME_CONTROL_ANCESTOR_REFERENCES) &&
              (rxop_frame_control_contract(OP_RET_REG).mask & RXOP_FRAME_CONTROL_ANCESTOR_REFERENCES) &&
              (rxop_frame_control_contract(OP_SIGPUSH_STRING).mask & RXOP_FRAME_CONTROL_HANDLERS) &&
              (rxop_frame_control_contract(OP_SIGPOP_STRING).mask &
                  (RXOP_FRAME_CONTROL_POLICY | RXOP_FRAME_CONTROL_HANDLERS)) ==
                  (RXOP_FRAME_CONTROL_POLICY | RXOP_FRAME_CONTROL_HANDLERS),
          "reference ancestors and saved-handler/private-policy mutations are explicit", NULL);
    check(rxop_frame_control_contract(-1).state == RXOP_FRAME_CONTROL_UNKNOWN &&
              rxop_frame_control_contract(OP_MAX_INSTRUCTIONS).mask == RXOP_FRAME_CONTROL_UNCLASSIFIED &&
              rxop_frame_control_contract(OP_RESERVED_088).state == RXOP_FRAME_CONTROL_UNKNOWN &&
              rxop_frame_control_contract(OP_RESERVED_661).state == RXOP_FRAME_CONTROL_UNKNOWN &&
              rxop_call_frame_control_state(-1) == RXOP_CALL_FRAME_UNKNOWN &&
              rxop_call_frame_control_entry(OP_CALL3_REG_FUNC_REG_REG_REG, RXOP_FRAME_ENTRY_FIELD_COUNT) == RXOP_FRAME_ENTRY_UNKNOWN,
          "invalid, unclassified, reserved and unknown field queries cannot create an ordinary child theorem", NULL);
    for (i = 0u; i < sizeof(mask_names) / sizeof(mask_names[0]); ++i) {
        unsigned int bit = rxop_frame_control_mask_named(mask_names[i]);
        check(bit && !(bit & (bit - 1u)) && !(seen & bit),
              "named control obligations are independent known bits", NULL);
        seen |= bit;
    }
    check(!rxop_frame_control_mask_named(NULL) && !rxop_frame_control_mask_named("invented") &&
              !strcmp(rxop_frame_control_entry_field_name(RXOP_FRAME_ENTRY_FIELD_COUNT), "unknown") &&
              !strcmp(rxop_frame_control_entry_value_name((RxOpFrameControlEntryValue)-1), "unknown") &&
              !strcmp(rxop_frame_control_state_name((RxOpFrameControlState)-1), "unknown"),
          "unknown names/fields preserve explicit unavailable state", NULL);
    check(retire.state == RXOP_ABI_KNOWN && retire.count == sizeof(retire_ops) / sizeof(retire_ops[0]),
          "free_frame has an ordered control subprogram separate from clear_frame", NULL);
    if (retire.state == RXOP_ABI_KNOWN && retire.count == sizeof(retire_ops) / sizeof(retire_ops[0])) {
        for (i = 0u; i < retire.count; ++i)
            check(retire.steps[i].operation == retire_ops[i] && retire.steps[i].repeat == RXOP_ABI_ONCE,
                  "retirement preserves handler, policy, reference, invocation and recycler order", NULL);
        check(retire.steps[2].rule == RXOP_ABI_RETIRING_PRIVATE_CHILD &&
                  retire.steps[2].source == RXOP_ABI_PARENT_POLICY &&
                  retire.steps[3].rule == RXOP_ABI_FRAME_REFERENCES_MARKED &&
                  retire.steps[4].rule == RXOP_ABI_FRAME_INVOCATION_PRESENT &&
                  retire.steps[5].rule == RXOP_ABI_FRAME_INVOCATION_PRESENT &&
                  retire.steps[6].source == RXOP_ABI_FRAME_OWNED_BACKING &&
                  retire.steps[6].source_extent == RXOP_ABI_FULL_CAPACITY &&
                  retire.steps[6].checkpoint == RXOP_ABI_RETIRE_PAYLOADS &&
                  retire.steps[7].destination == RXOP_ABI_PROCEDURE_RECYCLER &&
                  abi_operation_index(retire, RXOP_ABI_DESTROY_STORAGE, 0u) == retire.count &&
                  abi_operation_index(retire, RXOP_ABI_RELEASE_FRAME_PLUGINS, 0u) == retire.count,
              "retirement finalizes owned payloads before recycling while retaining ordinary values/plugins", NULL);
    }
    check(!strcmp(rxop_abi_mode_name(RXOP_ABI_FRAME_RETIRE), "frame-retire") &&
              !strcmp(rxop_abi_operation_name(RXOP_ABI_FINALIZE_FRAME_PAYLOADS), "finalize-frame-payloads") &&
              !strcmp(rxop_abi_operation_name(RXOP_ABI_RESTORE_NATIVE_POLICY), "restore-native-policy") &&
              !strcmp(rxop_abi_checkpoint_name(RXOP_ABI_RETIRE_PAYLOADS), "retire-payloads") &&
              !strcmp(rxop_abi_checkpoint_name(RXOP_ABI_RETIRE_NATIVE_POLICY), "retire-native-policy") &&
              !strcmp(rxop_abi_role_name(RXOP_ABI_FRAME_OWNED_BACKING), "frame-owned-backing") &&
              !strcmp(rxop_abi_role_name(RXOP_ABI_PARENT_POLICY), "parent-policy") &&
              !strcmp(rxop_abi_rule_name(RXOP_ABI_RETIRING_PRIVATE_CHILD), "retiring-private-child") &&
              rxop_abi_contract(OP_LOAD_REG_INT, RXOP_ABI_FRAME_RETIRE).state == RXOP_ABI_KNOWN &&
              rxop_abi_contract(OP_RESERVED_661, RXOP_ABI_FRAME_RETIRE).state == RXOP_ABI_UNKNOWN,
          "retire subprogram is selected by exact lifecycle mode, never an opcode-derived retirement permission", NULL);
}

static void check_call_cause_contracts(void) {
    int opcode;
    for (opcode = 0; opcode < OP_MAX_INSTRUCTIONS; ++opcode) {
        RxOpCallCauseContract contract = rxop_call_cause_contract(opcode);
        size_t row;
        unsigned int kinds[RXOP_CALL_CAUSE_CONTEXT_SYNC + 1] = {0};
        if (!rxop_call_invokes(opcode)) {
            check(!contract.count && !contract.causes &&
                      contract.state == (rxop_effects(opcode).state == RXOP_EFFECT_CLASSIFIED
                          ? RXOP_CALL_CAUSES_NONE : RXOP_CALL_CAUSES_UNKNOWN),
                  "non-call/unclassified cause inventory has no invented ingress proof", &op_table[opcode]);
            continue;
        }
        check(contract.state == RXOP_CALL_CAUSES_KNOWN && contract.causes && contract.count,
              "every invoking call has a typed native cause inventory", &op_table[opcode]);
        for (row = 0u; row < contract.count; ++row) {
            const RxOpCallCause *cause = &contract.causes[row];
            check(cause->kind >= RXOP_CALL_CAUSE_PREPARATION_CALLBACK &&
                      cause->kind <= RXOP_CALL_CAUSE_CONTEXT_SYNC &&
                      strcmp(rxop_call_cause_kind_name(cause->kind), "unknown") &&
                      strcmp(rxop_call_checkpoint_name(cause->checkpoint), "unknown") &&
                      strcmp(rxop_call_cause_condition_name(cause->condition), "unknown"),
                  "call cause has a named kind/checkpoint/condition", &op_table[opcode]);
            if (cause->kind >= RXOP_CALL_CAUSE_PREPARATION_CALLBACK && cause->kind <= RXOP_CALL_CAUSE_CONTEXT_SYNC)
                ++kinds[cause->kind];
            check(cause->kind != RXOP_CALL_CAUSE_FRAME_CALLBACK &&
                      cause->kind != RXOP_CALL_CAUSE_PREPARATION_CALLBACK &&
                      cause->kind != RXOP_CALL_CAUSE_CONTEXT_SYNC,
                  "cleanup-only preparation and total numeric sync add no call callback cause", &op_table[opcode]);
            if (cause->kind == RXOP_CALL_CAUSE_PROVIDER)
                check(cause->callbacks == RXOP_CALLBACK_INVOCATION,
                      "provider execution is a distinct invocation route", &op_table[opcode]);
            else
                check(cause->callbacks == RXOP_CALLBACK_NONE,
                      "non-callback ingress cause has no invented callback route", &op_table[opcode]);
            if (cause->kind == RXOP_CALL_CAUSE_FRAME_ALLOCATION)
                check(cause->source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
                          cause->static_names && !strcmp(cause->static_names, "FAILURE") &&
                          cause->checkpoint == RXOP_CALL_POINT_FRAME_ALLOCATION &&
                          cause->condition == RXOP_CALL_CONDITION_BYTECODE_ALLOCATION_FAILED,
                      "only allocation cause identifies removable frame pressure", &op_table[opcode]);
            if (cause->kind == RXOP_CALL_CAUSE_INITIALIZER)
                check(cause->source == RXOP_SIGNAL_SOURCE_PROPAGATED_CALL &&
                          cause->static_names && !strcmp(cause->static_names, "FAILURE") &&
                          cause->condition == RXOP_CALL_CONDITION_BYTECODE_INITIALIZER_NEEDED,
                      "initializer propagation and wrapper failure remain an independent obligation", &op_table[opcode]);
            if (cause->kind == RXOP_CALL_CAUSE_PROVIDER)
                check(cause->source == RXOP_SIGNAL_SOURCE_PROPAGATED_CALL && !cause->static_names,
                      "provider signals stay unbounded by ingress allocation names", &op_table[opcode]);
        }
        check(kinds[RXOP_CALL_CAUSE_TARGET] == 1u && kinds[RXOP_CALL_CAUSE_INITIALIZER] == 1u &&
                  kinds[RXOP_CALL_CAUSE_FRAME_LAYOUT] == 1u && kinds[RXOP_CALL_CAUSE_FRAME_ALLOCATION] == 1u &&
                  kinds[RXOP_CALL_CAUSE_FRAME_CALLBACK] == 0u && kinds[RXOP_CALL_CAUSE_CONTEXT_SYNC] == 0u &&
                  kinds[RXOP_CALL_CAUSE_PROVIDER] == 1u,
              "call validation, allocation and body propagation retain their distinct causes", &op_table[opcode]);
        check(kinds[RXOP_CALL_CAUSE_WINDOW] ==
                  (unsigned int)(opcode == OP_CALL_REG_FUNC_REG || opcode == OP_DCALL_REG_REG_REG),
              "only handlers with an actual count/window check publish that cause", &op_table[opcode]);
        check(kinds[RXOP_CALL_CAUSE_TARGET_KIND] ==
                  (unsigned int)!!rxop_call_contract(opcode).actual_operands[0] &&
                  kinds[RXOP_CALL_CAUSE_PREPARATION_CALLBACK] == 0u,
              "fixed native-target validation remains while result clear adds no callback cause", &op_table[opcode]);
        check(rxop_signal_contract(opcode).source == RXOP_SIGNAL_SOURCE_PROPAGATED_CALL &&
                  rxop_execution_signal_contract(opcode).state == RXOP_SIGNAL_STATE_UNKNOWN,
              "additive cause inventory does not weaken aggregate call execution control", &op_table[opcode]);
    }
    check(rxop_call_cause_contract(-1).state == RXOP_CALL_CAUSES_UNKNOWN &&
              rxop_call_cause_contract(OP_MAX_INSTRUCTIONS).state == RXOP_CALL_CAUSES_UNKNOWN,
          "invalid call cause query remains unknown", NULL);
}

static void check_flag_contracts(void) {
    static const struct {
        int opcode;
        RxOpFlagRule rule;
        unsigned int target, source, literal, mask_operand;
        uint32_t mask, may_flags;
    } expected[] = {
        { OP_SETTP_REG_INT, RXOP_FLAG_BAND_REPLACE, 1u, 0u, 2u, 0u, RXFLAG_PUBLIC_WRITABLE_MASK, RXFLAG_PUBLIC_WRITABLE_MASK },
        { OP_SETORTP_REG_INT, RXOP_FLAG_OR, 1u, 0u, 2u, 0u, RXFLAG_PUBLIC_WRITABLE_MASK, RXFLAG_PUBLIC_WRITABLE_MASK },
        { OP_LOADSETTP_REG_INT_INT, RXOP_FLAG_BAND_REPLACE, 1u, 0u, 3u, 0u, RXFLAG_PUBLIC_WRITABLE_MASK, RXFLAG_PUBLIC_WRITABLE_MASK },
        { OP_LOADSETTP_REG_FLOAT_INT, RXOP_FLAG_BAND_REPLACE, 1u, 0u, 3u, 0u, RXFLAG_PUBLIC_WRITABLE_MASK, RXFLAG_PUBLIC_WRITABLE_MASK },
        { OP_LOADSETTP_REG_STRING_INT, RXOP_FLAG_BAND_REPLACE, 1u, 0u, 3u, 0u, RXFLAG_PUBLIC_WRITABLE_MASK, RXFLAG_READABLE_MASK },
        { OP_GETTP_REG_REG, RXOP_FLAG_MASKED_READ, 1u, 2u, 0u, 0u, RXFLAG_READABLE_MASK, 0u },
        { OP_GETANDTP_REG_REG_INT, RXOP_FLAG_MASKED_READ, 1u, 2u, 0u, 3u, RXFLAG_READABLE_MASK, 0u },
        { OP_BRTPT_ID_REG, RXOP_FLAG_ANY_SET, 0u, 2u, 0u, 0u, RXFLAG_PUBLIC_TEST_MASK, 0u },
        { OP_BRTPANDT_ID_REG_INT, RXOP_FLAG_ANY_SET, 0u, 2u, 0u, 3u, RXFLAG_READABLE_MASK, 0u }
    };
    size_t i;
    RxOpFlagContract flag;
    for (i = 0u; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        flag = rxop_flag_contract(expected[i].opcode);
        check(flag.rule == expected[i].rule && flag.target_operand == expected[i].target &&
                  flag.source_operand == expected[i].source && flag.literal_operand == expected[i].literal &&
                  flag.mask_operand == expected[i].mask_operand && flag.mask == expected[i].mask,
              "public flag family has exact typed operands, rule and readable mask", &op_table[expected[i].opcode]);
        if (expected[i].target)
            check(rxop_flag_may_writes(expected[i].opcode, expected[i].target - 1u) == expected[i].may_flags,
                  "final public band update retains distinct prior setter flag duties", &op_table[expected[i].opcode]);
    }
    check(rxop_flag_contract(-1).rule == RXOP_FLAG_UNKNOWN &&
              rxop_flag_contract(OP_MAX_INSTRUCTIONS).rule == RXOP_FLAG_UNKNOWN &&
              rxop_flag_contract(OP_LOAD_REG_INT).rule == RXOP_FLAG_NONE,
          "unavailable flag rules remain unknown and ordinary instructions have no flag rule", NULL);
    check(!strcmp(rxop_flag_rule_name(RXOP_FLAG_BAND_REPLACE), "band-replace") &&
              !strcmp(rxop_flag_rule_name(RXOP_FLAG_MASKED_READ), "masked-read") &&
              !strcmp(rxop_flag_rule_name(RXOP_FLAG_UNKNOWN), "unknown"),
          "flag rule names preserve typed unknown and projection identities", NULL);
    check(rxop_flag_mask_named("private") == RXFLAG_VM_PRIVATE_MASK &&
              rxop_flag_mask_named("compiler-abi") == RXFLAG_COMPILER_ABI_MASK &&
              rxop_flag_mask_named("language") == RXFLAG_LANGUAGE_MASK &&
              rxop_flag_mask_named("library") == RXFLAG_LIBRARY_MASK &&
              rxop_flag_mask_named("user") == RXFLAG_USER_MASK &&
              rxop_flag_mask_named("readable") == RXFLAG_READABLE_MASK &&
              rxop_flag_mask_named("public-writable") == RXFLAG_PUBLIC_WRITABLE_MASK &&
              rxop_flag_mask_named("public-test") == RXFLAG_PUBLIC_TEST_MASK &&
              rxop_flag_mask_named("value") == REGTP_VAL &&
              rxop_flag_mask_named("not-symbol") == REGTP_NOTSYM &&
              rxop_flag_mask_named("unknown") == 0u &&
              !(rxop_flag_mask_named("readable") & RXFLAG_RESERVED_SIGN_MASK),
          "named public bands and ABI flags come from the native status owner", NULL);
    check(rxop_flag_may_writes(OP_SETTP_REG_INT, 0u) == RXFLAG_PUBLIC_WRITABLE_MASK &&
              rxop_flag_may_writes(OP_SETORTP_REG_INT, 0u) == RXFLAG_PUBLIC_WRITABLE_MASK &&
              !rxop_flag_may_writes(OP_GETTP_REG_REG, 0u) &&
              !rxop_flag_may_writes(OP_GETANDTP_REG_REG_INT, 0u),
          "public flag writes exclude private state and integer status getters preserve every flag", NULL);
    check(!strcmp(rxop_binding_recipe(OP_SETTPSWAPSETTPSWAP_REG_INT_REG_REG_REG),
                  "flags:1:2;swap:1:3;flags:4:2;swap:4:5"),
          "multiple fused band writes retain their complete ordered recipe", NULL);
    check(!strcmp(rxop_binding_recipe(OP_LOADSETTP2_REG_INT_REG_INT), "setint:1:2;flags:3:4") &&
              rxop_component_writes(OP_LOADSETTP_REG_INT_INT, 0u) == RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_LOADSETTP_REG_FLOAT_INT, 0u) == RXOP_COMPONENT_FLOAT &&
              rxop_component_writes(OP_LOADSETTP_REG_STRING_INT, 0u) == RXOP_COMPONENT_STRING,
          "fused load/status forms retain typed payload fields and prior setter ordering", NULL);
    check(rxop_effects(OP_LOADSETTP2_REG_INT_REG_INT).callback_inventory_complete &&
              rxop_callback_obligations(OP_LOADSETTP2_REG_INT_REG_INT) == RXOP_CALLBACK_NONE &&
              rxop_execution_signal_contract(OP_LOADSETTP2_REG_INT_REG_INT).state == RXOP_SIGNAL_STATE_NONE,
          "LOADSETTP2 has no Rexx callback after its cleanup-only setter and public flag update", NULL);
}

int main(void) {
    int i;
    int source_count;
    int classified_count;
    int conservative_count;
    int reserved_count;
    int internal_count;
    int clone_categories[RXOP_CLONE_RETAINED + 1] = {0};
    int unknown_clone_signals = 0, unknown_clone_writes = 0;
    unsigned int legal_registers;
    unsigned int legal_labels;
    unsigned int legal_semantics;
    RxOpEffects effects;
    RxOpSignalContract signal;
    RxOpCompareBranchFusion fusion;
    RxOpIntegerBranch integer_branch;
    const OpInfo *op;

    failures = 0;
    check_typed_attribute_contracts();
    check_retired_inline_opcodes();
    check_value_writer_inventory();
    check_output_intrinsic_footprints();
    check_callback_execution_contracts();
    check_callback_value_surfaces();
    check_call_cause_contracts();
    check_call_frame_contracts();
    check_frame_control_contracts();
    check_abi_contracts();
    check_root_abi_contracts();
    check_observation_masks();
    check_checked_integer_family();
    check_flag_contracts();
    {
        static const int branches[][2] = {
            { OP_BEQ_ID_REG_REG, OP_BEQ_ID_REG_INT },
            { OP_BNE_ID_REG_REG, OP_BNE_ID_REG_INT },
            { OP_BGT_ID_REG_REG, OP_BGT_ID_REG_INT },
            { OP_BGE_ID_REG_REG, OP_BGE_ID_REG_INT },
            { OP_BLT_ID_REG_REG, OP_BLT_ID_REG_INT },
            { OP_BLE_ID_REG_REG, OP_BLE_ID_REG_INT }
        };
        static const unsigned int expected[] = { 2u, 5u, 4u, 6u, 1u, 3u };
        size_t relation, form;
        for (relation = 0u; relation < sizeof(expected) / sizeof(*expected); ++relation) {
            for (form = 0u; form < 2u; ++form) {
                integer_branch = rxop_integer_branch(branches[relation][form]);
                check((unsigned int)integer_branch.relation == expected[relation] &&
                          integer_branch.left_operand == 2u && integer_branch.right_operand == 3u,
                      "canonical integer branch family relation inventory",
                      &op_table[branches[relation][form]]);
            }
        }
    }
    integer_branch = rxop_integer_branch(OP_BLE_ID_REG_INT);
    check(integer_branch.relation == (RXOP_INT_RELATION_LT | RXOP_INT_RELATION_EQ) &&
              integer_branch.left_operand == 2u && integer_branch.right_operand == 3u &&
              (7u ^ (unsigned int)integer_branch.relation) == RXOP_INT_RELATION_GT,
          "integer branch relation describes taken and complementary fallthrough", NULL);
    integer_branch = rxop_integer_branch(OP_BNE_ID_REG_REG);
    check(integer_branch.relation == (RXOP_INT_RELATION_LT | RXOP_INT_RELATION_GT) &&
              integer_branch.left_operand == 2u && integer_branch.right_operand == 3u,
          "integer inequality relation preserves compared operand order", NULL);
    integer_branch = rxop_integer_branch(OP_BRT_ID_REG);
    check(integer_branch.relation == RXOP_INT_RELATION_NONE &&
              integer_branch.left_operand == 0u && integer_branch.right_operand == 0u,
          "a Boolean branch does not invent an integer comparison relation", NULL);
    check(rxop_compare_branch_fusion(
                  OP_IEQ_REG_REG_REG, OP_BRT_ID_REG, &fusion) &&
              fusion.fused_opcode == OP_BEQ_ID_REG_REG &&
              fusion.left_source_operand == 1 &&
              fusion.right_source_operand == 2,
          "integer equality branch-fusion metadata regression", NULL);
    check(rxop_compare_branch_fusion(
                  OP_IGT_REG_INT_REG, OP_BRF_ID_REG, &fusion) &&
              fusion.fused_opcode == OP_BGE_ID_REG_INT &&
              fusion.left_source_operand == 2 &&
              fusion.right_source_operand == 1,
          "reversed integer branch-fusion metadata regression", NULL);
    check(!rxop_compare_branch_fusion(
                  OP_FEQ_REG_REG_REG, OP_BRT_ID_REG, &fusion),
          "non-integer comparison must not acquire integer fusion metadata",
          NULL);
    signal = rxop_signal_contract(OP_BGT_ID_REG_REG);
    check(signal.state == RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_BGT_ID_REG_INT).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_BGE_ID_REG_REG).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_BGE_ID_REG_INT).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_BLT_ID_REG_REG).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_BLT_ID_REG_INT).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_BLE_ID_REG_REG).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_BLE_ID_REG_INT).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_component_reads(OP_BGT_ID_REG_REG, 1) ==
                    RXOP_COMPONENT_INTEGER &&
              rxop_component_reads(OP_BGT_ID_REG_REG, 2) ==
                    RXOP_COMPONENT_INTEGER,
          "fused integer branches must be exact and non-signalling",
          &op_table[OP_BGT_ID_REG_REG]);
    check_same_storage_copy_metadata(OP_COPY_REG_REG);
    check_same_storage_copy_metadata(OP_ICOPY_REG_REG);
    check_same_storage_copy_metadata(OP_FCOPY_REG_REG);
    check_same_storage_copy_metadata(OP_SCOPY_REG_REG);
    check_same_storage_copy_metadata(OP_DCOPY_REG_REG);
    check_same_storage_copy_metadata(OP_ACOPY_REG_REG);
    check_same_storage_copy_metadata(OP_BCOPY_REG_REG);
    check_same_storage_copy_metadata(OP_MOVE_REG_REG);
    check(rxop_component_reads(OP_COPY_REG_REG, 1) ==
                  RXOP_COMPONENT_ALL &&
              rxop_component_writes(OP_COPY_REG_REG, 0) ==
                  RXOP_COMPONENT_ALL &&
              rxop_component_reads(OP_ACOPY_REG_REG, 1) ==
                  RXOP_COMPONENT_ATTRIBUTES &&
              rxop_component_writes(OP_ACOPY_REG_REG, 0) ==
                  RXOP_COMPONENT_ATTRIBUTES &&
              (rxop_component_writes(OP_COPY_REG_REG, 0) &
               rxop_component_writes(OP_ACOPY_REG_REG, 0)) ==
                  rxop_component_writes(OP_ACOPY_REG_REG, 0) &&
              rxop_signal_contract(OP_COPY_REG_REG).state ==
                  RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_ACOPY_REG_REG).state ==
                  RXOP_SIGNAL_STATE_NONE,
          "full copy must subsume adjacent same-pair status copy",
          &op_table[OP_COPY_REG_REG]);
    check(!rxop_same_storage_copy_is_noop(OP_LINK_REG_REG),
          "non-copy opcode gained same-storage no-op contract",
          &op_table[OP_LINK_REG_REG]);
    source_count = 0;
    classified_count = 0;
    conservative_count = 0;
    reserved_count = 0;
    internal_count = 0;
    legal_semantics = RXOP_SEM_CALL | RXOP_SEM_DYNAMIC_CALL |
        RXOP_SEM_RETURN | RXOP_SEM_ALIAS_CREATE |
        RXOP_SEM_ALIAS_RELEASE | RXOP_SEM_REFERENCE_CREATE |
        RXOP_SEM_REFERENCE_READ | RXOP_SEM_REFERENCE_WRITE |
        RXOP_SEM_REFERENCE_RELEASE | RXOP_SEM_LIFETIME_END |
        RXOP_SEM_INDIRECT_WRITE | RXOP_SEM_INDIRECT_BRANCH |
        RXOP_SEM_OPAQUE;
    check((legal_semantics & 1u) == 0 && RXOP_SEM_CALL == 2 &&
              RXOP_SEM_OPAQUE == 8192,
          "retired MAY_THROW bit or surviving semantic flag values drifted",
          NULL);

    check_conversion_metadata(OP_BTOI_REG, RXOP_COMPONENT_INTEGER,
                              RXOP_COMPONENT_INTEGER,
                              RXOP_DERIVATION_BOOLEAN_TO_INTEGER);
    check_conversion_metadata(OP_BTOD_REG, RXOP_COMPONENT_INTEGER,
                              RXOP_COMPONENT_DECIMAL,
                              RXOP_DERIVATION_BOOLEAN_TO_DECIMAL);
    check_conversion_metadata(OP_BTOF_REG, RXOP_COMPONENT_INTEGER,
                              RXOP_COMPONENT_FLOAT,
                              RXOP_DERIVATION_BOOLEAN_TO_FLOAT);
    check_conversion_metadata(OP_BTOS_REG, RXOP_COMPONENT_INTEGER,
                              RXOP_COMPONENT_STRING,
                              RXOP_DERIVATION_BOOLEAN_TO_STRING);
    check_conversion_metadata(OP_ITOS_REG, RXOP_COMPONENT_INTEGER,
                              RXOP_COMPONENT_STRING,
                              RXOP_DERIVATION_INTEGER_TO_STRING);
    check_conversion_metadata(OP_FTOS_REG, RXOP_COMPONENT_FLOAT,
                              RXOP_COMPONENT_STRING,
                              RXOP_DERIVATION_FLOAT_TO_STRING);
    check_conversion_metadata(OP_ITOF_REG, RXOP_COMPONENT_INTEGER,
                              RXOP_COMPONENT_FLOAT,
                              RXOP_DERIVATION_INTEGER_TO_FLOAT);
    check_conversion_metadata(OP_FTOI_REG, RXOP_COMPONENT_FLOAT,
                              RXOP_COMPONENT_INTEGER,
                              RXOP_DERIVATION_FLOAT_TO_INTEGER);
    check_conversion_metadata(OP_FTOB_REG, RXOP_COMPONENT_FLOAT,
                              RXOP_COMPONENT_INTEGER,
                              RXOP_DERIVATION_FLOAT_TO_BOOLEAN);
    check_conversion_metadata(OP_ITOB_REG, RXOP_COMPONENT_INTEGER,
                              RXOP_COMPONENT_INTEGER,
                              RXOP_DERIVATION_INTEGER_TO_BOOLEAN);
    check_conversion_metadata(OP_STOB_REG, RXOP_COMPONENT_STRING,
                              RXOP_COMPONENT_INTEGER,
                              RXOP_DERIVATION_STRING_TO_BOOLEAN);
    check_conversion_metadata(OP_STOF_REG, RXOP_COMPONENT_STRING,
                              RXOP_COMPONENT_FLOAT,
                              RXOP_DERIVATION_STRING_TO_FLOAT);
    check_conversion_metadata(OP_STOI_REG, RXOP_COMPONENT_STRING,
                              RXOP_COMPONENT_INTEGER,
                              RXOP_DERIVATION_STRING_TO_INTEGER);
    check_conversion_metadata(OP_STOD_REG, RXOP_COMPONENT_STRING,
                              RXOP_COMPONENT_DECIMAL,
                              RXOP_DERIVATION_STRING_TO_DECIMAL);
    check_conversion_metadata(OP_DTOS_REG, RXOP_COMPONENT_DECIMAL,
                              RXOP_COMPONENT_STRING,
                              RXOP_DERIVATION_DECIMAL_TO_STRING);
    check_conversion_metadata(OP_DTOI_REG, RXOP_COMPONENT_DECIMAL,
                              RXOP_COMPONENT_INTEGER,
                              RXOP_DERIVATION_DECIMAL_TO_INTEGER);
    check_conversion_metadata(OP_DTOB_REG, RXOP_COMPONENT_DECIMAL,
                              RXOP_COMPONENT_INTEGER,
                              RXOP_DERIVATION_DECIMAL_TO_BOOLEAN);
    check_conversion_metadata(OP_ITOD_REG, RXOP_COMPONENT_INTEGER,
                              RXOP_COMPONENT_DECIMAL,
                              RXOP_DERIVATION_INTEGER_TO_DECIMAL);
    check_conversion_metadata(OP_FTOD_REG, RXOP_COMPONENT_FLOAT,
                              RXOP_COMPONENT_DECIMAL,
                              RXOP_DERIVATION_FLOAT_TO_DECIMAL);
    check_conversion_metadata(OP_DTOF_REG, RXOP_COMPONENT_DECIMAL,
                              RXOP_COMPONENT_FLOAT,
                              RXOP_DERIVATION_DECIMAL_TO_FLOAT);
    check((RXOP_COMPONENT_ALL & RXOP_COMPONENT_NATIVE_PAYLOAD) != 0 &&
              (RXOP_COMPONENT_ALL & RXOP_COMPONENT_ATTRIBUTE_COUNT) != 0 &&
              (RXOP_COMPONENT_ALL & RXOP_COMPONENT_OBJECT_TYPE) != 0 &&
              rxop_component_clears(OP_LOAD_REG_INT, 0) ==
                  (RXOP_COMPONENT_REFERENCE |
                   RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              rxop_component_clears(OP_LOAD_REG_FLOAT, 0) ==
                  (RXOP_COMPONENT_REFERENCE |
                   RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              rxop_component_clears(OP_IEQ_REG_REG_INT, 0) ==
                  (RXOP_COMPONENT_REFERENCE |
                   RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              rxop_component_clears(OP_FEQ_REG_REG_FLOAT, 0) ==
                  (RXOP_COMPONENT_REFERENCE |
                   RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              rxop_component_clears(OP_ICOPY_REG_REG, 0) ==
                  RXOP_COMPONENT_NONE &&
              rxop_component_clears(OP_FCOPY_REG_REG, 0) ==
                  RXOP_COMPONENT_NONE &&
              rxop_component_clears(OP_LOAD_REG_INT, 1) ==
                  RXOP_COMPONENT_NONE,
          "scalar producer cleanup-component metadata regression", NULL);
    check(rxop_component_reads(OP_BCOPY_REG_REG, 1) ==
                  (RXOP_COMPONENT_BINARY |
                   RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              rxop_component_writes(OP_BCOPY_REG_REG, 0) ==
                  (RXOP_COMPONENT_BINARY |
                   RXOP_COMPONENT_NATIVE_PAYLOAD),
          "binary copy native-payload metadata regression",
          &op_table[OP_BCOPY_REG_REG]);
    signal = rxop_signal_contract(OP_STRLEN_REG_REG);
    check(rxop_component_reads(OP_STRLEN_REG_REG, 1) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_writes(OP_STRLEN_REG_REG, 0) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_clears(OP_STRLEN_REG_REG, 0) ==
                  RXOP_COMPONENT_NONE &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
              signal.static_names &&
              strcmp(signal.static_names, "UNICODE_ERROR") == 0 &&
              signal.failure_writes == RXOP_OP_NONE &&
              signal.failure_component_writes == RXOP_COMPONENT_NONE &&
              signal.failure_context_writes == RXOP_CONTEXT_NONE &&
              signal.dependencies == RXOP_SIGNAL_DEP_NONE &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "strlen component/failure-atomic signal metadata regression",
          &op_table[OP_STRLEN_REG_REG]);
    signal = rxop_signal_contract(OP_ISUB_REG_REG_INT);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
              signal.static_names &&
              strcmp(signal.static_names, "OVERFLOW_UNDERFLOW") == 0 &&
              signal.failure_writes == RXOP_OP_NONE &&
              signal.failure_component_writes == RXOP_COMPONENT_NONE &&
              signal.failure_context_writes == RXOP_CONTEXT_NONE &&
              signal.dependencies == RXOP_SIGNAL_DEP_NONE &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE) &&
              rxop_signal_contract(OP_ISUB_REG_REG_REG).phase ==
                    RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              rxop_signal_contract(OP_ISUB_REG_INT_REG).phase ==
                    RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              rxop_component_clears(OP_ISUB_REG_REG_REG, 0) == RXOP_COMPONENT_NONE &&
              rxop_component_clears(OP_ISUB_REG_REG_INT, 0) == RXOP_COMPONENT_NONE &&
              rxop_component_clears(OP_ISUB_REG_INT_REG, 0) == RXOP_COMPONENT_NONE,
          "integer subtract component/failure-atomic signal metadata regression",
          &op_table[OP_ISUB_REG_REG_INT]);
    check(rxop_component_reads(OP_REQ_REG_REG_REG, 1) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_reads(OP_REQ_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_reads(OP_RLTE_REG_STRING_REG, 2) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_writes(OP_REQ_REG_REG_STRING, 0) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_RLTE_REG_STRING_REG, 0) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_clears(OP_REQ_REG_REG_STRING, 0) ==
                    (RXOP_COMPONENT_REFERENCE |
                     RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              rxop_component_clears(OP_RLTE_REG_STRING_REG, 0) ==
                    (RXOP_COMPONENT_REFERENCE |
                     RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              rxop_signal_contract(OP_REQ_REG_REG_STRING).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_RLTE_REG_STRING_REG).state ==
                    RXOP_SIGNAL_STATE_NONE,
          "loose string comparison component/signal metadata regression",
          &op_table[OP_REQ_REG_REG_STRING]);
    check(rxop_component_reads(OP_DADD_REG_REG_REG, 1) ==
                  RXOP_COMPONENT_DECIMAL &&
              rxop_component_reads(OP_DMULT_REG_REG_DECIMAL, 1) ==
                  RXOP_COMPONENT_DECIMAL &&
              rxop_component_writes(OP_DADD_REG_REG_REG, 0) ==
                  RXOP_COMPONENT_DECIMAL &&
              rxop_component_writes(OP_DMULT_REG_REG_DECIMAL, 0) ==
                  RXOP_COMPONENT_DECIMAL,
          "decimal arithmetic component metadata regression",
          &op_table[OP_DADD_REG_REG_REG]);
    check(rxop_component_reads(OP_STEMGET_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_reads(OP_STEMSET_REG_REG_REG, 1) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_reads(OP_STEMSET_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_reads(OP_STEMSET2_REG_REG_REG_REG, 3) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_writes(OP_STEMGET_REG_REG_REG, 0) ==
                  RXOP_COMPONENT_STRING &&
              rxop_value_writer(OP_STEMGET_REG_REG_REG, 0) == RXOP_VALUE_WRITER_UNKNOWN &&
              rxop_component_clears(OP_STEMGET_REG_REG_REG, 0) == RXOP_COMPONENT_NONE &&
              !rxop_callback_outputs(OP_STEMGET_REG_REG_REG, 0) &&
              !rxop_callback_obligations(OP_STEMGET_REG_REG_REG),
          "native stem string write keeps alias-conditional release without a source COPY hook",
          &op_table[OP_STEMGET_REG_REG_REG]);
    check(rxop_component_writes(OP_SETATTRS_REG_INT, 0) ==
                  RXOP_COMPONENT_ATTRIBUTE_COUNT &&
              rxop_literal_operand(OP_SETATTRS_REG_INT) == 2 &&
              rxop_literal_components(OP_SETATTRS_REG_INT) == RXOP_COMPONENT_ATTRIBUTE_COUNT &&
              !rxop_literal_operand(OP_SETATTRS_REG_INT_INT) &&
              !rxop_literal_operand(OP_SETATTRS_REG_REG_INT) &&
              rxop_component_reads(OP_LINKATTR1_REG_REG_INT, 1) ==
                  RXOP_COMPONENT_ATTRIBUTE_COUNT &&
              rxop_component_reads(OP_GETATTRS_REG_REG, 1) ==
                  RXOP_COMPONENT_ATTRIBUTE_COUNT,
          "attribute-count and direct literal metadata regression",
          &op_table[OP_SETATTRS_REG_INT]);
    check(rxop_signal_contract(OP_SETATTRS_REG_INT).state ==
                  RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_BCOPY_REG_REG).state ==
                  RXOP_SIGNAL_STATE_NONE,
          "total SETATTRS/BCOPY signal metadata regression",
          &op_table[OP_SETATTRS_REG_INT]);
    signal = rxop_signal_contract(OP_JUMPR_REG_BINARY);
    check(rxop_effects(OP_JUMPR_REG_BINARY).callback_inventory_complete &&
              !rxop_callback_obligations(OP_JUMPR_REG_BINARY) &&
              rxop_component_reads(OP_JUMPR_REG_BINARY, 0) == RXOP_COMPONENT_STRING &&
              rxop_observed_components(OP_JUMPR_REG_BINARY, 0) == RXOP_COMPONENT_STRING &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.static_names && !strcmp(signal.static_names, "RXBIN_CORRUPTION") &&
              signal.failure_writes == RXOP_OP_NONE &&
              signal.failure_component_writes == RXOP_COMPONENT_NONE &&
              signal.failure_context_writes == RXOP_CONTEXT_NONE &&
              signal.dependencies == RXOP_SIGNAL_DEP_NONE &&
              signal.continuations == RXOP_SIGNAL_CONT_ALL &&
              !(signal.properties & RXOP_SIGNAL_PROP_STATIC_NAMES_TERMINAL),
          "JUMPR retains malformed-table delivery alternatives without invented value writes or callbacks",
          &op_table[OP_JUMPR_REG_BINARY]);
    signal = rxop_signal_contract(OP_BCHECKRANGE_REG_REG_REG);
    check(rxop_effects(OP_BCHECKRANGE_REG_REG_REG).callback_inventory_complete &&
              !rxop_callback_obligations(OP_BCHECKRANGE_REG_REG_REG) &&
              rxop_effects(OP_BCHECKRANGE_REG_REG_REG).writes == RXOP_OP_NONE &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.static_names && !strcmp(signal.static_names, "OUT_OF_RANGE") &&
              signal.failure_writes == RXOP_OP_NONE &&
              signal.failure_component_writes == RXOP_COMPONENT_NONE,
          "binary range predicate retains its bounds failure without an invented callback or write",
          &op_table[OP_BCHECKRANGE_REG_REG_REG]);

    for (i = 0; op_table[i].mnemonic != NULL; i++) {
        size_t operand_index;
        op = &op_table[i];
        effects = rxop_effects(op->opcode);
        signal = rxop_signal_contract(op->opcode);
        legal_registers = format_register_mask(op->format);
        legal_labels = format_label_mask(op->format);

        check(op->opcode == i, "opcode table is not dense and index-aligned", op);
        check(effects.opcode == op->opcode,
              "effects table is not dense and index-aligned", op);
        check(signal.opcode == op->opcode,
              "signal table is not dense and index-aligned", op);
        check(effects.flow == op->flow,
              "effect flow disagrees with canonical opcode flow", op);
        check((effects.reads & ~legal_registers) == 0,
              "read mask names a non-register operand", op);
        check((effects.writes & ~legal_registers) == 0,
              "write mask names a non-register operand", op);
        check((effects.kills & ~effects.writes) == 0,
              "kill mask is not a subset of writes", op);
        check((effects.kills & effects.reads) == 0,
              "definite kill also claims to read the same operand", op);
        check((effects.branch_targets & ~legal_labels) == 0,
              "branch-target mask names a non-label operand", op);
        check((effects.semantics & ~legal_semantics) == 0,
              "effect has unknown semantic flags", op);
        if (signal.state != RXOP_SIGNAL_STATE_UNKNOWN) {
            check((signal.failure_writes & ~legal_registers) == 0,
                  "signal failure-write mask names a non-register operand", op);
            check(valid_effect_signature(signal.failure_writes_signature,
                                         rxop_format_operand_count(op->format)),
                  "signal failure-write signature length or bit is invalid", op);
            check(!signal.failure_writes_signature ||
                      signal.failure_writes == RXOP_OP_NONE,
                  "wide signal failure-write signature also carries a legacy mask",
                  op);
        }
        check(valid_effect_signature(effects.reads_signature,
                                     rxop_format_operand_count(op->format)) &&
              valid_effect_signature(effects.writes_signature,
                                     rxop_format_operand_count(op->format)) &&
              valid_effect_signature(effects.kills_signature,
                                     rxop_format_operand_count(op->format)) &&
              valid_effect_signature(effects.branch_targets_signature,
                                     rxop_format_operand_count(op->format)),
              "wide effect signature length or bit is invalid", op);
        check((!effects.reads_signature || effects.reads == RXOP_OP_NONE) &&
              (!effects.writes_signature || effects.writes == RXOP_OP_NONE) &&
              (!effects.kills_signature || effects.kills == RXOP_OP_NONE) &&
              (!effects.branch_targets_signature ||
                   effects.branch_targets == RXOP_OP_NONE),
              "wide effect signature also carries a legacy mask", op);
        for (operand_index = 0;
             operand_index < rxop_format_operand_count(op->format);
             operand_index++) {
            OperandType type = rxop_format_operand_type(op->format, operand_index);
            int reads = rxop_effect_reads_operand(&effects, operand_index);
            int writes = rxop_effect_writes_operand(&effects, operand_index);
            int kills = rxop_effect_kills_operand(&effects, operand_index);
            int branch = rxop_effect_branch_target_operand(&effects, operand_index);
            int failure_writes =
                rxop_signal_failure_writes_operand(&signal, operand_index);
            check(!reads || type == OP_REG,
                  "read effect names a non-register operand", op);
            check(!writes || type == OP_REG,
                  "write effect names a non-register operand", op);
            check(!kills || writes,
                  "kill effect is not a subset of writes", op);
            check(!kills || !reads,
                  "definite kill also claims to read the same operand", op);
            check(!branch || type == OP_ID,
                  "branch effect names a non-label operand", op);
            check(signal.state == RXOP_SIGNAL_STATE_UNKNOWN ||
                      !failure_writes || type == OP_REG,
                  "signal failure write names a non-register operand", op);
        }
        check(signal.state >= RXOP_SIGNAL_STATE_NONE &&
                  signal.state <= RXOP_SIGNAL_STATE_UNKNOWN,
              "invalid signal contract state", op);
        if (signal.state == RXOP_SIGNAL_STATE_NONE) {
            check(signal.phase == RXOP_SIGNAL_PHASE_NONE &&
                      signal.source == RXOP_SIGNAL_SOURCE_NONE &&
                      signal.failure_writes == RXOP_OP_NONE &&
                      signal.failure_writes_signature == NULL &&
                      signal.failure_component_writes == RXOP_COMPONENT_NONE &&
                      signal.failure_context_writes == RXOP_CONTEXT_NONE &&
                      signal.continuations == RXOP_SIGNAL_CONT_NORMAL,
                  "non-signalling contract carries signal state", op);
        } else if (signal.state == RXOP_SIGNAL_STATE_KNOWN) {
            check(signal.phase != RXOP_SIGNAL_PHASE_NONE &&
                      signal.phase != RXOP_SIGNAL_PHASE_UNKNOWN,
                  "known signal contract lacks an exact phase", op);
            check(signal.source != RXOP_SIGNAL_SOURCE_NONE &&
                      signal.source != RXOP_SIGNAL_SOURCE_UNKNOWN,
                  "known signal contract lacks a signal source", op);
        } else {
            check(signal.phase == RXOP_SIGNAL_PHASE_UNKNOWN &&
                      signal.source == RXOP_SIGNAL_SOURCE_UNKNOWN,
                  "unknown signal contract is not explicitly fail closed", op);
        }
        if (signal.source == RXOP_SIGNAL_SOURCE_STATIC_NAMES)
            check(signal.static_names && signal.static_names[0],
                  "static signal contract lacks names", op);
        else if (signal.source == RXOP_SIGNAL_SOURCE_LITERAL_OPERAND ||
                 signal.source == RXOP_SIGNAL_SOURCE_REGISTER_OPERAND)
            check(signal.static_names == NULL || signal.static_names[0],
                  "operand-selected signal validation alternatives are empty", op);
        else
            check(signal.static_names == NULL,
                  "non-operand signal contract carries unexpected static alternatives", op);
        if (signal.source == RXOP_SIGNAL_SOURCE_LITERAL_OPERAND ||
            signal.source == RXOP_SIGNAL_SOURCE_REGISTER_OPERAND) {
            check(signal.source_operand < rxop_format_operand_count(op->format),
                  "dynamic signal source operand is out of range", op);
            if (signal.source_operand < rxop_format_operand_count(op->format))
                check(rxop_format_operand_type(op->format,
                                               signal.source_operand) ==
                          (signal.source == RXOP_SIGNAL_SOURCE_LITERAL_OPERAND
                               ? OP_STRING : OP_REG),
                      "dynamic signal source operand has the wrong type", op);
        } else {
            check(signal.source_operand == SIZE_MAX,
                  "non-operand signal source carries an operand index", op);
        }
        if (signal.properties & RXOP_SIGNAL_PROP_POLICY_WRITE) {
            check(signal.policy_effect > RXOP_POLICY_EFFECT_NONE &&
                      signal.policy_effect < RXOP_POLICY_EFFECT_UNKNOWN,
                  "policy write lacks an exact normal-path effect", op);
            check(signal.policy_source == RXOP_SIGNAL_SOURCE_STATIC_NAMES ||
                      signal.policy_source ==
                          RXOP_SIGNAL_SOURCE_LITERAL_OPERAND ||
                      signal.policy_source ==
                          RXOP_SIGNAL_SOURCE_REGISTER_OPERAND ||
                      signal.policy_source == RXOP_SIGNAL_SOURCE_UNKNOWN,
                  "policy write has an invalid name source", op);
            if (signal.policy_source == RXOP_SIGNAL_SOURCE_STATIC_NAMES) {
                check(signal.policy_static_name &&
                          signal.policy_static_name[0] &&
                          signal.policy_source_operand == SIZE_MAX,
                      "static policy write lacks its exact name", op);
            } else if (signal.policy_source ==
                       RXOP_SIGNAL_SOURCE_LITERAL_OPERAND ||
                       signal.policy_source ==
                           RXOP_SIGNAL_SOURCE_REGISTER_OPERAND) {
                check(signal.policy_static_name == NULL &&
                          signal.policy_source_operand <
                              rxop_format_operand_count(op->format),
                      "operand policy source is out of range", op);
                if (signal.policy_source_operand <
                    rxop_format_operand_count(op->format))
                    check(rxop_format_operand_type(
                                  op->format,
                                  signal.policy_source_operand) ==
                              (signal.policy_source ==
                                       RXOP_SIGNAL_SOURCE_LITERAL_OPERAND
                                   ? OP_STRING : OP_REG),
                          "policy source operand has the wrong type", op);
            }
        } else if (signal.properties & RXOP_SIGNAL_PROP_PENDING_WRITE) {
            check((signal.policy_effect == RXOP_POLICY_EFFECT_BREAKPOINT_ENABLE_EXISTING ||
                       signal.policy_effect == RXOP_POLICY_EFFECT_BREAKPOINT_DISABLE) &&
                      signal.policy_source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
                      signal.policy_source_operand == SIZE_MAX && signal.policy_static_name &&
                      strcmp(signal.policy_static_name, "BREAKPOINT") == 0 &&
                      signal.dependencies == RXOP_SIGNAL_DEP_NONE,
                  "pending-only control carries an invalid effect or structural dependency", op);
        } else {
            check(signal.policy_effect == RXOP_POLICY_EFFECT_NONE &&
                      signal.policy_source == RXOP_SIGNAL_SOURCE_NONE &&
                      signal.policy_source_operand == SIZE_MAX &&
                      signal.policy_static_name == NULL,
                  "non-policy contract carries a policy transfer", op);
        }
        check(effects.const_evaluator >= RXOP_CONST_EVAL_NONE &&
                  effects.const_evaluator <= RXOP_CONST_EVAL_STRUPPER,
              "constant evaluator id is invalid", op);
        check(!(effects.semantics & RXOP_SEM_DYNAMIC_CALL) ||
                  (effects.semantics & RXOP_SEM_CALL),
              "dynamic call is not classified as a call", op);
        check(!(effects.semantics & RXOP_SEM_RETURN) || op->flow == FLOW_TERM,
              "return classification is not terminal", op);

        check(((op->flags & FLG_IMPLICIT_REG_USE) != 0) ==
                  (effects.implicit != RXOP_IMPLICIT_NONE),
              "implicit-register flag and effect metadata disagree", op);
        if (effects.implicit == RXOP_IMPLICIT_LOCAL_RANGE_AFTER_OP3) {
            check(rxop_format_operand_count(op->format) >= 3 &&
                      rxop_format_operand_type(op->format, 2) == OP_REG,
                  "runtime register range requires register operand 3", op);
            check(effects.optimizer_barrier,
                  "runtime register range must remain an optimizer barrier", op);
        }

        if (op->flow == FLOW_JUMP) {
            check(effect_has_any_branch_target(&effects, op->format),
                  "unconditional jump lacks a branch target", op);
        }
        if (op->flow == FLOW_COND) {
            check(effect_has_any_branch_target(&effects, op->format) ||
                      (effects.semantics & RXOP_SEM_INDIRECT_BRANCH),
                  "conditional flow lacks explicit or indirect targets", op);
        }

        if (rxop_is_source_mnemonic(op->mnemonic)) {
            source_count++;
            check_clone_contract(op, clone_categories, &unknown_clone_signals,
                                 &unknown_clone_writes);
            check_target_contract(op);
            check(effects.state == RXOP_EFFECT_CLASSIFIED ||
                      effects.state == RXOP_EFFECT_CONSERVATIVE,
                  "source opcode lacks classified/conservative effects", op);
        } else if (strncmp(op->mnemonic, "RESERVED_", 9) == 0) {
            check(effects.state == RXOP_EFFECT_RESERVED,
                  "reserved opcode lacks reserved effects state", op);
        } else if (is_internal_opcode(op->opcode)) {
            check(effects.state == RXOP_EFFECT_INTERNAL,
                  "internal opcode lacks internal effects state", op);
        } else {
            check(0, "non-source opcode has unknown treatment", op);
        }

        switch (effects.state) {
            case RXOP_EFFECT_CLASSIFIED:
                classified_count++;
                check(effects.optimizer_barrier ==
                          ((op->flags & FLG_OPT_BARRIER) != 0),
                      "classified optimizer barrier disagrees with opcode flags", op);
                break;
            case RXOP_EFFECT_CONSERVATIVE:
                conservative_count++;
                check(effects.optimizer_barrier && effects.kills == RXOP_OP_NONE,
                      "conservative effect must fail closed", op);
                break;
            case RXOP_EFFECT_RESERVED:
                reserved_count++;
                check(effects.optimizer_barrier && effects.kills == RXOP_OP_NONE,
                      "reserved effect must fail closed", op);
                break;
            case RXOP_EFFECT_INTERNAL:
                internal_count++;
                check(effects.optimizer_barrier && effects.kills == RXOP_OP_NONE,
                      "internal effect must fail closed", op);
                break;
            default:
                check(0, "effect has unknown state", op);
                break;
        }
    }

    check(i == OP_MAX_INSTRUCTIONS,
          "opcode table size does not match opcode enum", NULL);
    check(rxop_effect_count() == (size_t)OP_MAX_INSTRUCTIONS,
          "effects inventory size does not match opcode enum", NULL);
    check(rxop_signal_contract_count() == (size_t)OP_MAX_INSTRUCTIONS,
          "signal inventory size does not match opcode enum", NULL);
    check(source_count == classified_count + conservative_count,
          "source effects coverage count does not close", NULL);
    check(i == classified_count + conservative_count + reserved_count + internal_count,
          "effect-state totals do not close", NULL);

    /* Representative handler-level semantic regressions. */
    effects = rxop_effects(OP_LOAD_REG_REG);
    check(effects.reads == RXOP_OP_2 && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_1,
          "load/copy effects regression", &op_table[OP_LOAD_REG_REG]);
    effects = rxop_effects(OP_INC_REG);
    check(effects.reads == RXOP_OP_1 && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE,
          "read-modify-write effects regression", &op_table[OP_INC_REG]);
    effects = rxop_effects(OP_IEQ_REG_REG_REG);
    check(effects.reads == RXOP_OP_23 && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_1,
          "comparison effects regression", &op_table[OP_IEQ_REG_REG_REG]);
    effects = rxop_effects(OP_BRT_ID_REG);
    check(effects.reads == RXOP_OP_2 && effects.branch_targets == RXOP_OP_1 &&
              effects.flow == FLOW_COND,
          "conditional branch effects regression", &op_table[OP_BRT_ID_REG]);
    effects = rxop_effects(OP_CALL_REG_FUNC_REG);
    check(effects.reads == RXOP_OP_3 && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_1 &&
              effects.implicit == RXOP_IMPLICIT_LOCAL_RANGE_AFTER_OP3 &&
              (effects.semantics & RXOP_SEM_CALL) && effects.optimizer_barrier,
          "call/range effects regression", &op_table[OP_CALL_REG_FUNC_REG]);
    effects = rxop_effects(OP_DCALL_REG_REG_REG);
    check((effects.semantics & (RXOP_SEM_CALL | RXOP_SEM_DYNAMIC_CALL)) ==
              (RXOP_SEM_CALL | RXOP_SEM_DYNAMIC_CALL),
          "dynamic-call effects regression", &op_table[OP_DCALL_REG_REG_REG]);
    effects = rxop_effects(OP_RET_REG);
    check(effects.reads == RXOP_OP_1 && effects.flow == FLOW_TERM &&
              (effects.semantics & RXOP_SEM_RETURN),
          "return effects regression", &op_table[OP_RET_REG]);
    effects = rxop_effects(OP_FEXTR_REG_REG_REG);
    check(effects.reads == RXOP_OP_3 && effects.writes == RXOP_OP_12 &&
              effects.kills == RXOP_OP_12,
          "multi-destination effects regression", &op_table[OP_FEXTR_REG_REG_REG]);
    effects = rxop_effects(OP_LINK_REG_REG);
    check(effects.reads == RXOP_OP_2 && effects.writes == RXOP_OP_1 &&
              (effects.semantics & RXOP_SEM_ALIAS_CREATE),
          "alias-create effects regression", &op_table[OP_LINK_REG_REG]);
    effects = rxop_effects(OP_DEREF_REG_REG);
    check(effects.reads == RXOP_OP_2 && effects.kills == RXOP_OP_1 &&
              (effects.semantics & RXOP_SEM_REFERENCE_READ),
          "reference-read effects regression", &op_table[OP_DEREF_REG_REG]);
    effects = rxop_effects(OP_NULL_REG);
    check(effects.reads == RXOP_OP_NONE && effects.kills == RXOP_OP_1,
          "NULL kill effects regression", &op_table[OP_NULL_REG]);
    effects = rxop_effects(OP_ASSERTINITIALIZED_REG);
    signal = rxop_signal_contract(OP_ASSERTINITIALIZED_REG);
    check(effects.reads == RXOP_OP_1 &&
              effects.writes == RXOP_OP_NONE &&
              effects.semantics == RXOP_SEM_NONE &&
              effects.optimizer_barrier &&
              rxop_component_reads(OP_ASSERTINITIALIZED_REG, 0) ==
                    RXOP_COMPONENT_OBJECT_TYPE &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.static_names &&
              strcmp(signal.static_names, "OBJECT_NOT_INITIALIZED") == 0 &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "initialized guard contract regression",
          &op_table[OP_ASSERTINITIALIZED_REG]);
    signal = rxop_signal_contract(OP_ASSERTTYPE_REG_STRING);
    check(rxop_component_reads(OP_ASSERTTYPE_REG_STRING, 0) ==
                    RXOP_COMPONENT_OBJECT_TYPE &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.static_names &&
              strcmp(signal.static_names, "CONVERSION_ERROR") == 0 &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "type guard contract regression",
          &op_table[OP_ASSERTTYPE_REG_STRING]);
    effects = rxop_effects(OP_ICHKRNG_REG_REG_REG);
    signal = rxop_signal_contract(OP_ICHKRNG_REG_REG_REG);
    check(effects.semantics == RXOP_SEM_NONE &&
              effects.optimizer_barrier &&
              rxop_component_reads(OP_ICHKRNG_REG_REG_REG, 0) ==
                    RXOP_COMPONENT_INTEGER &&
              rxop_component_reads(OP_ICHKRNG_REG_REG_REG, 2) ==
                    RXOP_COMPONENT_INTEGER &&
              signal.static_names &&
              strcmp(signal.static_names, "OUT_OF_RANGE") == 0 &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "integer range guard contract regression",
          &op_table[OP_ICHKRNG_REG_REG_REG]);
    effects = rxop_effects(OP_BCHECKRANGE_REG_REG_REG);
    signal = rxop_signal_contract(OP_BCHECKRANGE_REG_REG_REG);
    check(effects.semantics == RXOP_SEM_NONE &&
              effects.optimizer_barrier &&
              rxop_component_reads(OP_BCHECKRANGE_REG_REG_REG, 0) ==
                    RXOP_COMPONENT_BINARY &&
              rxop_component_reads(OP_BCHECKRANGE_REG_REG_REG, 1) ==
                    RXOP_COMPONENT_INTEGER &&
              signal.static_names &&
              strcmp(signal.static_names, "OUT_OF_RANGE") == 0 &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "binary range guard contract regression",
          &op_table[OP_BCHECKRANGE_REG_REG_REG]);
    signal = rxop_signal_contract(OP_SETOBJTYPE_REG_STRING);
    check(signal.state == RXOP_SIGNAL_STATE_NONE &&
              rxop_component_reads(OP_SETOBJTYPE_REG_STRING, 0) ==
                    RXOP_COMPONENT_ATTRIBUTES &&
              rxop_component_writes(OP_SETOBJTYPE_REG_STRING, 0) ==
                    (RXOP_COMPONENT_OBJECT_TYPE | RXOP_COMPONENT_ATTRIBUTES) &&
              rxop_definition_components(OP_SETOBJTYPE_REG_STRING, 0) ==
                    RXOP_COMPONENT_OBJECT_TYPE &&
              rxop_observed_components(OP_SETOBJTYPE_REG_STRING, 0) == RXOP_COMPONENT_NONE,
          "object type producer contract regression",
          &op_table[OP_SETOBJTYPE_REG_STRING]);
    check(rxop_component_reads(OP_TYPEOF_REG_REG, 1) == RXOP_COMPONENT_OBJECT_TYPE &&
              rxop_component_reads(OP_ISTYPE_REG_REG_STRING, 1) == RXOP_COMPONENT_OBJECT_TYPE &&
              rxop_component_reads(OP_SRCMETHODSEL_REG_REG_STRING, 1) == RXOP_COMPONENT_OBJECT_TYPE &&
              !(rxop_component_writes(OP_ACOPY_REG_REG, 0) & RXOP_COMPONENT_OBJECT_TYPE) &&
              !(rxop_transport_components(OP_ACOPY_REG_REG) & RXOP_COMPONENT_OBJECT_TYPE) &&
              (rxop_transport_components(OP_COPY_REG_REG) & RXOP_COMPONENT_OBJECT_TYPE),
          "type stamp remains live through status-only ACOPY and is transported by whole COPY", NULL);
    check(rxop_component_clears(OP_NULL_REG, 0) == RXOP_COMPONENT_ALL &&
              rxop_component_clears(OP_SETOBJUNINIT_REG_STRING, 0) ==
                  (RXOP_COMPONENT_ALL & ~RXOP_COMPONENT_OBJECT_TYPE) &&
              rxop_definition_components(OP_SETOBJUNINIT_REG_STRING, 0) == RXOP_COMPONENT_OBJECT_TYPE &&
              rxop_component_clears(OP_TYPEOF_REG_REG, 0) == RXOP_COMPONENT_ALL &&
              rxop_component_clears(OP_ISTYPE_REG_REG_STRING, 0) == RXOP_COMPONENT_ALL &&
              rxop_component_clears(OP_ISINITIALIZED_REG_REG, 0) == RXOP_COMPONENT_ALL &&
              !(rxop_component_writes(OP_LOAD_REG_INT, 0) & RXOP_COMPONENT_OBJECT_TYPE) &&
              !(rxop_component_clears(OP_LOAD_REG_INT, 0) & RXOP_COMPONENT_OBJECT_TYPE),
          "whole resets clear type; uninitialized stamp restores it; scalar setters preserve it", NULL);
    check(rxop_selection_window_components(OP_SRCFPROCSEL_REG_STRING_REG) == RXOP_COMPONENT_ALL &&
              rxop_selection_window_components(OP_SRCMETHODSEL_REG_REG_STRING) == RXOP_COMPONENT_NONE &&
              rxop_selection_window_components(-1) == RXOP_COMPONENT_ALL,
          "factory match callbacks observe actual type and payload through the canonical window descriptor", NULL);
    check(rxop_selection_callbacks(OP_SRCFPROCSEL_REG_STRING_REG) &&
              !rxop_selection_callbacks(OP_SRCMETHODSEL_REG_REG_STRING) &&
              rxop_host_callbacks(OP_SAYX_STRING) && rxop_host_callbacks(OP_SAY_REG) &&
              !rxop_host_callbacks(OP_MKREF_REG_REG) &&
              rxop_signal_contract(OP_SAYX_STRING).state == RXOP_SIGNAL_STATE_UNKNOWN,
          "resolver and legacy host callback routes remain separate from inert opaque residuals", NULL);
    check(rxop_effects(OP_MKREF_REG_REG).callback_inventory_complete &&
              !rxop_callback_obligations(OP_MKREF_REG_REG) &&
              (rxop_effects(OP_MKREF_REG_REG).semantics & RXOP_SEM_REFERENCE_CREATE) &&
              rxop_effects(OP_MKREF_REG_REG).optimizer_barrier &&
              rxop_context_read_mask(OP_MKREF_REG_REG) == RXOP_CONTEXT_EXTERNAL &&
              rxop_context_write_mask(OP_MKREF_REG_REG) == RXOP_CONTEXT_READ_NONE &&
              rxop_signal_contract(OP_MKREF_REG_REG).state == RXOP_SIGNAL_STATE_UNKNOWN,
          "MKREF creates a reference identity without numeric access or a COPY hook while retaining unresolved intrinsic control", NULL);
    check(!rxop_callback_inputs(OP_COPY_REG_REG, 1) &&
              !rxop_callback_inputs(OP_BCOPY_REG_REG, 1) &&
              !rxop_callback_inputs(OP_MOVE_REG_REG, 1) &&
              !rxop_callback_outputs(OP_MOVE_REG_REG, 0) &&
              !rxop_callback_outputs(OP_LOAD_REG_INT, 0) &&
              !rxop_callback_outputs(OP_ICOPY_REG_REG, 0),
          "transparent source COPY hooks and destination cleanup add no Rexx callback", NULL);
    check(rxop_callback_obligations(OP_BCOPY_REG_REG) ==
              RXOP_CALLBACK_NONE &&
              (rxop_component_reads(OP_BCOPY_REG_REG, 1) & RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              !rxop_callback_outputs(OP_BCOPY_REG_REG, 0),
          "binary copy retains native ownership reads without a Rexx callback", NULL);
    check(!rxop_callback_inputs(OP_LOAD_REG_REG, 1) &&
              !rxop_callback_outputs(OP_LOAD_REG_REG, 0) &&
              !rxop_callback_inputs(OP_LINK_REG_REG, 1) &&
              !rxop_callback_outputs(OP_LINK_REG_REG, 0) &&
              !rxop_callback_outputs(OP_SWAPN_REG_REG_REG_REG, 0) &&
              !rxop_callback_outputs(OP_LOAD_INT_INT, 0),
          "pure ordered pointer bindings do not invoke value copy/finalizer hooks", NULL);
    check(!rxop_callback_capacity(OP_COPY_REG_REG, 0) &&
              !rxop_callback_capacity(OP_MOVE_REG_REG, 0) &&
              !rxop_callback_capacity(OP_NULL_REG, 0) &&
              !rxop_callback_capacity(OP_SRCMETHODSEL_REG_REG_STRING, 0) &&
              !rxop_callback_outputs(OP_NULL_REG, 0) &&
              !rxop_callback_outputs(OP_SRCMETHODSEL_REG_REG_STRING, 0) &&
              rxop_component_clears(OP_NULL_REG, 0) == RXOP_COMPONENT_ALL,
          "cleanup-only output/capacity routes are empty without erasing resource effects", NULL);
    check(!rxop_abi_callbacks(OP_RET) && !rxop_abi_callbacks(OP_RET_INT) &&
              !rxop_abi_callbacks(OP_RET_FLOAT) && !rxop_abi_callbacks(OP_RET_REG) &&
              !rxop_abi_callbacks(OP_RET_STRING) && !rxop_abi_callbacks(OP_RESERVED_661) &&
              !rxop_departure_callbacks(OP_RET) && !rxop_departure_callbacks(OP_RET_INT) &&
              !rxop_departure_callbacks(OP_ICOPY_REG_REG),
          "result/copyback ownership hooks do not turn departure into Rexx reentry", NULL);
    signal = rxop_signal_contract(OP_ISETATTR1_REG_INT_REG);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.static_names &&
              strcmp(signal.static_names, "OUT_OF_RANGE") == 0 &&
              signal.failure_writes == RXOP_OP_NONE &&
              signal.failure_component_writes == RXOP_COMPONENT_NONE &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE) &&
              rxop_component_writes(OP_ISETATTR1_REG_INT_REG, 0) ==
                    RXOP_COMPONENT_NONE &&
              rxop_attribute_contract(OP_ISETATTR1_REG_INT_REG).component ==
                    RXOP_COMPONENT_INTEGER,
          "direct integer attribute store contract regression",
          &op_table[OP_ISETATTR1_REG_INT_REG]);
    effects = rxop_effects(OP_IGETUNLINK_REG_REG);
    signal = rxop_signal_contract(OP_IGETUNLINK_REG_REG);
    check(signal.state == RXOP_SIGNAL_STATE_NONE &&
              effects.reads == RXOP_OP_2 &&
              effects.writes == RXOP_OP_12 &&
              effects.kills == RXOP_OP_1 &&
              (effects.semantics & RXOP_SEM_ALIAS_RELEASE) &&
              !(effects.semantics & RXOP_SEM_OPAQUE) &&
              rxop_component_reads(OP_IGETUNLINK_REG_REG, 1) ==
                    RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_IGETUNLINK_REG_REG, 0) ==
                    RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_IGETUNLINK_REG_REG, 1) ==
                    RXOP_COMPONENT_NONE &&
              rxop_component_write_is_known(OP_IGETUNLINK_REG_REG, 0) &&
              rxop_component_write_is_known(OP_IGETUNLINK_REG_REG, 1),
          "integer read-unlink transfer contract regression",
          &op_table[OP_IGETUNLINK_REG_REG]);
    check(!rxop_callback_inputs(OP_IGETUNLINK_REG_REG, 1) &&
              !rxop_callback_outputs(OP_IGETUNLINK_REG_REG, 0) &&
              !rxop_callback_outputs(OP_IGETUNLINK_REG_REG, 1) &&
              !rxop_callback_capacity(OP_IGETUNLINK_REG_REG, 0) &&
              !rxop_callback_capacity(OP_IGETUNLINK_REG_REG, 1),
          "integer capture and pointer-only unlink have no value hooks",
          &op_table[OP_IGETUNLINK_REG_REG]);
    effects = rxop_effects(OP_ISETUNLINK_REG_REG);
    check(effects.reads == RXOP_OP_12 && effects.writes == RXOP_OP_1 &&
              (effects.semantics & RXOP_SEM_ALIAS_RELEASE) &&
              !(effects.semantics & RXOP_SEM_OPAQUE) &&
              rxop_component_reads(OP_ISETUNLINK_REG_REG, 1) == RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_ISETUNLINK_REG_REG, 0) == RXOP_COMPONENT_INTEGER &&
              rxop_component_write_is_known(OP_ISETUNLINK_REG_REG, 0) &&
              !rxop_component_clears(OP_ISETUNLINK_REG_REG, 0) &&
              !rxop_callback_inputs(OP_ISETUNLINK_REG_REG, 1) &&
              !rxop_callback_outputs(OP_ISETUNLINK_REG_REG, 0) &&
              !rxop_callback_capacity(OP_ISETUNLINK_REG_REG, 0),
          "integer field copy and slot restoration have no opaque or payload-hook effects",
          &op_table[OP_ISETUNLINK_REG_REG]);
    check(!rxop_callback_outputs(OP_ILOADSETUNLINK_REG_INT, 0) &&
              (rxop_component_clears(OP_ILOADSETUNLINK_REG_INT, 0) & RXOP_COMPONENT_NATIVE_PAYLOAD),
          "compound integer setter keeps native release without an invented finalizer callback",
          &op_table[OP_ILOADSETUNLINK_REG_INT]);
    signal = rxop_signal_contract(OP_LOAD_REG_DECIMAL);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.source == RXOP_SIGNAL_SOURCE_PLUGIN &&
              signal.phase == RXOP_SIGNAL_PHASE_PARTIAL_WRITES,
          "decimal literal load must expose plugin-partial failure",
          &op_table[OP_LOAD_REG_DECIMAL]);
    signal = rxop_signal_contract(OP_DCOPY_REG_REG);
    check(signal.state == RXOP_SIGNAL_STATE_NONE,
          "decimal copy must remain total over absent payloads",
          &op_table[OP_DCOPY_REG_REG]);
    signal = rxop_signal_contract(OP_SIGBR_ID_STRING);
    check((signal.properties & RXOP_SIGNAL_PROP_POLICY_WRITE) &&
              signal.policy_effect == RXOP_POLICY_EFFECT_BRANCH &&
              signal.policy_source == RXOP_SIGNAL_SOURCE_LITERAL_OPERAND &&
              signal.policy_source_operand == 1,
          "branch-handler policy metadata regression",
          &op_table[OP_SIGBR_ID_STRING]);
    check(OP_RESERVED_502 == 502 &&
              rxop_signal_contract(OP_RESERVED_502).state == RXOP_SIGNAL_STATE_UNKNOWN &&
              rxop_signal_contract(OP_ENDLIFE_REG).state == RXOP_SIGNAL_STATE_NONE &&
              rxop_callback_obligations(OP_ENDLIFE_REG) == 0,
          "SIGRET identity stays reserved and ENDLIFE cannot synchronously signal or callback", NULL);
    signal = rxop_signal_contract(OP_SIGPUSH_STRING);
    check(signal.policy_effect == RXOP_POLICY_EFFECT_PUSH &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              (signal.properties & RXOP_SIGNAL_PROP_STATIC_NAMES_TERMINAL) &&
              signal.continuations == (RXOP_SIGNAL_CONT_NORMAL | RXOP_SIGNAL_CONT_TERMINAL) &&
              !strcmp(signal.static_names, "INVALID_SIGNAL_CODE|FAILURE"),
          "signal-stack self-errors are terminal and include allocation failure",
          &op_table[OP_SIGPUSH_STRING]);
    {
        static const int pending_controls[] = { OP_BPON, OP_BPOFF };
        static const RxOpSignalPolicyEffect pending_effects[] = {
            RXOP_POLICY_EFFECT_BREAKPOINT_ENABLE_EXISTING,
            RXOP_POLICY_EFFECT_BREAKPOINT_DISABLE
        };
        size_t pending;
        for (pending = 0; pending < sizeof(pending_controls) / sizeof(pending_controls[0]); ++pending) {
            int opcode = pending_controls[pending];
            signal = rxop_signal_contract(opcode);
            check(signal.state == RXOP_SIGNAL_STATE_NONE &&
                      signal.phase == RXOP_SIGNAL_PHASE_NONE &&
                      signal.properties == RXOP_SIGNAL_PROP_PENDING_WRITE &&
                      signal.policy_effect == pending_effects[pending] &&
                      signal.dependencies == RXOP_SIGNAL_DEP_NONE &&
                      signal.policy_source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
                      signal.policy_source_operand == SIZE_MAX &&
                      signal.policy_static_name &&
                      strcmp(signal.policy_static_name, "BREAKPOINT") == 0,
                  "pending breakpoint control preserves structural policy and its exact enable/disable action",
                  &op_table[opcode]);
        }
    }
    check_propagated_call_metadata(OP_CALL_FUNC, 0);
    check_propagated_call_metadata(OP_CALL_REG_FUNC, 1);
    check_propagated_call_metadata(OP_CALL_REG_FUNC_REG, 1);
    check_propagated_call_metadata(OP_DCALL_REG_REG_REG, 1);
    check_propagated_call_metadata(OP_SWAPCALL_REG_FUNC_REG_REG_REG, 1);
    check_propagated_call_metadata(
            OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG, 1);
    check_propagated_call_metadata(
            OP_SETTPCALL_REG_FUNC_REG_REG_INT, 1);
    check_propagated_call_metadata(OP_CALL1_REG_FUNC_REG, 1);
    check_propagated_call_metadata(OP_CALL2_REG_FUNC_REG_REG, 1);
    check_propagated_call_metadata(OP_CALL3_REG_FUNC_REG_REG_REG, 1);
    check_propagated_call_metadata(OP_CALL4_REG_FUNC_REG_REG_REG_REG, 1);
    signal = rxop_signal_contract(OP_CALL_REG_FUNC_REG);
    check(!rxop_signal_failure_writes_operand(&signal, 2),
          "counted CALL may not claim to write its count on failure",
          &op_table[OP_CALL_REG_FUNC_REG]);
    signal = rxop_signal_contract(OP_DCALL_REG_REG_REG);
    check(!rxop_signal_failure_writes_operand(&signal, 1) &&
              !rxop_signal_failure_writes_operand(&signal, 2),
          "dynamic CALL may not claim to write its target/count on failure",
          &op_table[OP_DCALL_REG_REG_REG]);
    signal = rxop_signal_contract(OP_SETTPCALL_REG_FUNC_REG_REG_INT);
    check(!rxop_signal_failure_writes_operand(&signal, 2) &&
              rxop_signal_failure_writes_operand(&signal, 3),
          "SETTPCALL count/set-type failure phase regression",
          &op_table[OP_SETTPCALL_REG_FUNC_REG_REG_INT]);
    signal = rxop_signal_contract(OP_ITOF_REG);
    check(signal.state == RXOP_SIGNAL_STATE_NONE &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "integer-to-float conversion must remain stable and non-signalling",
          &op_table[OP_ITOF_REG]);
    signal = rxop_signal_contract(OP_BTOD_REG);
    check(signal.state == RXOP_SIGNAL_STATE_NONE &&
              signal.dependencies ==
                  (RXOP_SIGNAL_DEP_NUMERIC_CONTEXT | RXOP_SIGNAL_DEP_PLUGIN) &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "boolean-to-decimal conversion must remain total",
          &op_table[OP_BTOD_REG]);
    signal = rxop_signal_contract(OP_SCONCAT_REG_REG_STRING);
    check(signal.state == RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_CONCAT_REG_REG_REG).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_CONCAT_REG_STRING_REG).state ==
                    RXOP_SIGNAL_STATE_NONE &&
              rxop_signal_contract(OP_SCONCAT_REG_REG_REG).state ==
                    RXOP_SIGNAL_STATE_NONE,
          "concat family must match its non-signalling VM implementation",
          &op_table[OP_SCONCAT_REG_REG_STRING]);
    check(rxop_component_reads(OP_CONCAT_REG_STRING_REG, 2) ==
                    RXOP_COMPONENT_STRING &&
              rxop_component_reads(OP_CONCAT_REG_REG_STRING, 1) ==
                    RXOP_COMPONENT_STRING &&
              rxop_component_writes(OP_CONCAT_REG_STRING_REG, 0) ==
                    RXOP_COMPONENT_STRING &&
              rxop_component_writes(OP_SCONCAT_REG_REG_REG, 0) ==
                    RXOP_COMPONENT_STRING,
          "concat family must expose exact string component flow",
          &op_table[OP_CONCAT_REG_STRING_REG]);
    check_native_stem_signal_contract(OP_STEMGET_REG_REG_REG);
    check_native_stem_signal_contract(OP_STEMSET_REG_REG_REG);
    check_native_stem_signal_contract(OP_STEMGET2_REG_REG_REG_REG);
    check_native_stem_signal_contract(OP_STEMSET2_REG_REG_REG_REG);
    signal = rxop_signal_contract(OP_DGT_REG_REG_REG);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.source == RXOP_SIGNAL_SOURCE_PLUGIN &&
              signal.phase == RXOP_SIGNAL_PHASE_AFTER_WRITES &&
              signal.failure_writes == RXOP_OP_1 &&
              signal.failure_component_writes == RXOP_COMPONENT_INTEGER &&
              signal.dependencies == (RXOP_SIGNAL_DEP_NUMERIC_CONTEXT |
                                      RXOP_SIGNAL_DEP_PLUGIN) &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE) &&
              rxop_signal_contract(OP_DLT_REG_REG_DECIMAL).phase ==
                    RXOP_SIGNAL_PHASE_AFTER_WRITES,
          "decimal comparisons must expose their post-result plugin signal",
          &op_table[OP_DGT_REG_REG_REG]);
    effects = rxop_effects(OP_ITOS_REG);
    signal = rxop_signal_contract(OP_ITOS_REG);
    check(rxop_component_reads(OP_ITOS_REG, 0) == RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_ITOS_REG, 0) == RXOP_COMPONENT_STRING &&
              rxop_value_derivation(OP_ITOS_REG) ==
                  RXOP_DERIVATION_INTEGER_TO_STRING &&
              rxop_derivation_context_reads(OP_ITOS_REG) ==
                  RXOP_CONTEXT_NUMERIC &&
              signal.state == RXOP_SIGNAL_STATE_NONE &&
              signal.dependencies == RXOP_SIGNAL_DEP_NUMERIC_CONTEXT &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "integer-to-string component/signal metadata regression",
          &op_table[OP_ITOS_REG]);
    check(rxop_context_writes(OP_SETNUMCAS_INT) == RXOP_CONTEXT_NUMERIC &&
              rxop_context_writes(OP_GETNUMCAS_REG) == RXOP_CONTEXT_NONE,
          "numeric-context component metadata regression", NULL);
    signal = rxop_signal_contract(OP_ITOF_REG_REG);
    check(signal.state == RXOP_SIGNAL_STATE_NONE &&
              rxop_value_derivation(OP_ITOF_REG_REG) ==
                    RXOP_DERIVATION_INTEGER_TO_FLOAT &&
              rxop_derivation_source_operand(OP_ITOF_REG_REG) == 1 &&
              rxop_derivation_source_operand(OP_ITOF_REG) == 0 &&
              rxop_derivation_source_operand(OP_LOAD_REG_INT) == SIZE_MAX,
          "two-register conversion source metadata regression",
          &op_table[OP_ITOF_REG_REG]);
    signal = rxop_signal_contract(OP_FEQ_REG_REG_FLOAT);
    check(signal.state == RXOP_SIGNAL_STATE_NONE,
          "float comparison must remain non-signalling",
          &op_table[OP_FEQ_REG_REG_FLOAT]);
    signal = rxop_signal_contract(OP_FTOS_REG);
    check(rxop_component_reads(OP_FTOS_REG, 0) == RXOP_COMPONENT_FLOAT &&
              rxop_component_writes(OP_FTOS_REG, 0) ==
                  RXOP_COMPONENT_STRING &&
              rxop_value_derivation(OP_FTOS_REG) ==
                  RXOP_DERIVATION_FLOAT_TO_STRING &&
              rxop_derivation_context_reads(OP_FTOS_REG) ==
                  RXOP_CONTEXT_NUMERIC &&
              signal.state == RXOP_SIGNAL_STATE_NONE &&
              signal.dependencies == RXOP_SIGNAL_DEP_NUMERIC_CONTEXT &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "float-to-string component/signal metadata regression",
          &op_table[OP_FTOS_REG]);
    signal = rxop_signal_contract(OP_DTOS_REG);
    check(rxop_component_reads(OP_DTOS_REG, 0) == RXOP_COMPONENT_DECIMAL &&
              rxop_component_writes(OP_DTOS_REG, 0) ==
                  RXOP_COMPONENT_STRING &&
              rxop_value_derivation(OP_DTOS_REG) ==
                  RXOP_DERIVATION_DECIMAL_TO_STRING &&
              rxop_derivation_context_reads(OP_DTOS_REG) ==
                  RXOP_CONTEXT_NUMERIC &&
              signal.state == RXOP_SIGNAL_STATE_NONE &&
              signal.dependencies ==
                  (RXOP_SIGNAL_DEP_NUMERIC_CONTEXT | RXOP_SIGNAL_DEP_PLUGIN) &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "decimal-to-string component/signal metadata regression",
          &op_table[OP_DTOS_REG]);
    signal = rxop_signal_contract(OP_ITOD_REG);
    check(rxop_component_reads(OP_ITOD_REG, 0) == RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_ITOD_REG, 0) ==
                  RXOP_COMPONENT_DECIMAL &&
              rxop_value_derivation(OP_ITOD_REG) ==
                  RXOP_DERIVATION_INTEGER_TO_DECIMAL &&
              rxop_derivation_source_operand(OP_ITOD_REG) == 0 &&
              rxop_derivation_source_component(OP_ITOD_REG) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_derivation_context_reads(OP_ITOD_REG) ==
                  RXOP_CONTEXT_NUMERIC &&
              signal.state == RXOP_SIGNAL_STATE_NONE &&
              signal.phase == RXOP_SIGNAL_PHASE_NONE &&
              signal.failure_component_writes == RXOP_COMPONENT_NONE &&
              signal.dependencies ==
                  (RXOP_SIGNAL_DEP_NUMERIC_CONTEXT | RXOP_SIGNAL_DEP_PLUGIN) &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "integer-to-decimal derivation/signal metadata regression",
          &op_table[OP_ITOD_REG]);
    signal = rxop_signal_contract(OP_INC_REG);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              strcmp(signal.static_names, "OVERFLOW_UNDERFLOW") == 0,
          "checked increment signal metadata regression",
          &op_table[OP_INC_REG]);
    signal = rxop_signal_contract(OP_SETNUMFUZ_INT);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.failure_context_writes == RXOP_CONTEXT_NONE,
          "numeric fuzz signal phase regression",
          &op_table[OP_SETNUMFUZ_INT]);
    {
        /* These helpers resize/clear owned storage, move string bytes or use
         * stdio. F5 cleanup does not acquire a Rexx COPY callback route. */
        static const int no_callback_helpers[] = {
            OP_SETATTRS_REG_REG, OP_SETATTRS_REG_INT,
            OP_SETATTRS_REG_REG_INT, OP_SETATTRS_REG_INT_INT,
            OP_CONCAT_REG_REG_REG, OP_CONCAT_REG_REG_STRING,
            OP_CONCAT_REG_STRING_REG, OP_SCONCAT_REG_REG_REG,
            OP_SCONCAT_REG_REG_STRING, OP_SCONCAT_REG_STRING_REG,
            OP_STEMGET_REG_REG_REG, OP_STEMSET_REG_REG_REG,
            OP_FREADCDPT_REG_REG,
            OP_LINKSETATTRSLINKADD_REG_REG_INT_INT_REG_REG_INT
        };
        size_t helper;
        for (helper = 0; helper < sizeof(no_callback_helpers) / sizeof(*no_callback_helpers); ++helper) {
            int code = no_callback_helpers[helper];
            check(rxop_effects(code).callback_inventory_complete &&
                      rxop_callback_obligations(code) == RXOP_CALLBACK_NONE,
                  "reviewed string/storage helpers retain no invented cleanup callback",
                  &op_table[code]);
        }
        check((rxop_callback_obligations(OP_DTOS_REG) & RXOP_CALLBACK_UNKNOWN) &&
                  (rxop_callback_obligations(OP_LOAD_REG_DECIMAL) & RXOP_CALLBACK_UNKNOWN),
              "decimal conversion providers retain their unresolved callback contract", NULL);
        check(!rxop_callback_inputs(OP_COPY_REG_REG, 1) &&
                  !rxop_callback_inputs(OP_BCOPY_REG_REG, 1) &&
                  !rxop_callback_inputs(OP_ACOPY_REG_REG, 1) &&
                  rxop_transport_components(OP_COPY_REG_REG) == RXOP_COMPONENT_ALL &&
                  rxop_transport_components(OP_ACOPY_REG_REG) == RXOP_COMPONENT_ATTRIBUTES,
              "transparent hooks preserve distinct whole-value and status-only transfers", NULL);
    }
    signal = rxop_signal_contract(OP_FREADCDPT_REG_REG);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_PARTIAL_WRITES &&
              signal.failure_writes == RXOP_OP_1 &&
              signal.failure_component_writes == RXOP_COMPONENT_STRING,
          "partial UTF-8 read signal metadata regression",
          &op_table[OP_FREADCDPT_REG_REG]);
    effects = rxop_effects(OP_ENDLIFE_REG);
    check(effects.reads == RXOP_OP_1 && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE &&
              (effects.semantics & (RXOP_SEM_REFERENCE_RELEASE |
                                     RXOP_SEM_LIFETIME_END)) ==
                  (RXOP_SEM_REFERENCE_RELEASE | RXOP_SEM_LIFETIME_END),
          "ENDLIFE lifetime effects regression", &op_table[OP_ENDLIFE_REG]);
    effects = rxop_effects(OP_TRANSCHAR_REG_REG_REG);
    check(effects.reads == RXOP_OP_ALL && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE,
          "TRANSCHAR must read before writing operand 1",
          &op_table[OP_TRANSCHAR_REG_REG_REG]);
    effects = rxop_effects(OP_CONCCHAR_REG_REG_REG);
    check(effects.reads == RXOP_OP_ALL && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE,
          "CONCCHAR must append through operand 1",
          &op_table[OP_CONCCHAR_REG_REG_REG]);
    effects = rxop_effects(OP_DROPCHAR_REG_REG_REG);
    check(effects.reads == RXOP_OP_ALL && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE,
          "DROPCHAR must append through operand 1",
          &op_table[OP_DROPCHAR_REG_REG_REG]);
    effects = rxop_effects(OP_PADSTR_REG_REG_REG);
    check(effects.reads == RXOP_OP_ALL && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE,
          "PADSTR must append through operand 1",
          &op_table[OP_PADSTR_REG_REG_REG]);
    check(effects.const_evaluator == RXOP_CONST_EVAL_PADSTR,
          "PADSTR evaluator regression",
          &op_table[OP_PADSTR_REG_REG_REG]);
    effects = rxop_effects(OP_STRLEN_REG_REG);
    check(effects.const_evaluator == RXOP_CONST_EVAL_STRLEN,
          "STRLEN evaluator regression",
          &op_table[OP_STRLEN_REG_REG]);
    effects = rxop_effects(OP_STRCHAR_REG_REG_REG);
    check(effects.reads == RXOP_OP_23 && effects.writes == RXOP_OP_1 &&
              effects.const_evaluator == RXOP_CONST_EVAL_STRCHAR_AT,
          "indexed STRCHAR effects/evaluator regression",
          &op_table[OP_STRCHAR_REG_REG_REG]);
    effects = rxop_effects(OP_SUBSTRING_REG_REG_REG_REG);
    signal = rxop_signal_contract(OP_SUBSTRING_REG_REG_REG_REG);
    check(effects.reads_signature &&
              strcmp(effects.reads_signature, "0111") == 0 &&
              effects.writes_signature &&
              strcmp(effects.writes_signature, "1000") == 0 &&
              effects.const_evaluator == RXOP_CONST_EVAL_SUBSTRING &&
              rxop_component_reads(OP_SUBSTRING_REG_REG_REG_REG, 1) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_reads(OP_SUBSTRING_REG_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_reads(OP_SUBSTRING_REG_REG_REG_REG, 3) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_SUBSTRING_REG_REG_REG_REG, 0) ==
                  RXOP_COMPONENT_STRING &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.static_names &&
              strcmp(signal.static_names, "UNICODE_ERROR|FAILURE") == 0 &&
              signal.failure_writes == RXOP_OP_NONE,
          "explicit SUBSTRING effects/component regression",
          &op_table[OP_SUBSTRING_REG_REG_REG_REG]);
    effects = rxop_effects(OP_BSLICE_REG_REG_REG_REG);
    signal = rxop_signal_contract(OP_BSLICE_REG_REG_REG_REG);
    check(effects.reads_signature &&
              strcmp(effects.reads_signature, "0111") == 0 &&
              effects.writes_signature &&
              strcmp(effects.writes_signature, "1000") == 0 &&
              rxop_component_reads(OP_BSLICE_REG_REG_REG_REG, 1) ==
                  RXOP_COMPONENT_BINARY &&
              rxop_component_reads(OP_BSLICE_REG_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_reads(OP_BSLICE_REG_REG_REG_REG, 3) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_BSLICE_REG_REG_REG_REG, 0) ==
                  RXOP_COMPONENT_BINARY &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.static_names &&
              strcmp(signal.static_names, "OUT_OF_RANGE|FAILURE") == 0 &&
              signal.failure_writes == RXOP_OP_NONE,
          "explicit BSLICE effects/component regression",
          &op_table[OP_BSLICE_REG_REG_REG_REG]);
    {
        static const int byte_reads[] = { OP_BGETU8_REG_REG_REG, OP_BGETU8_REG_BINARY_REG };
        size_t byte_index;
        for (byte_index = 0; byte_index < sizeof(byte_reads) / sizeof(byte_reads[0]); ++byte_index) {
            int code = byte_reads[byte_index];
            effects = rxop_effects(code); signal = rxop_execution_signal_contract(code);
            check(effects.callback_inventory_complete && !rxop_callback_obligations(code) &&
                      effects.reads == (code == OP_BGETU8_REG_REG_REG ? RXOP_OP_23 : RXOP_OP_3) &&
                      effects.writes == RXOP_OP_1 &&
                      rxop_component_reads(code, 0) == RXOP_COMPONENT_NONE &&
                      rxop_component_reads(code, 1) == (code == OP_BGETU8_REG_REG_REG
                            ? RXOP_COMPONENT_BINARY : RXOP_COMPONENT_NONE) &&
                      rxop_component_reads(code, 2) == RXOP_COMPONENT_INTEGER &&
                      rxop_component_write_is_known(code, 0) &&
                      rxop_component_writes(code, 0) == RXOP_COMPONENT_INTEGER &&
                      rxop_component_may_writes(code, 0) == RXOP_COMPONENT_INTEGER &&
                      rxop_definition_components(code, 0) == RXOP_COMPONENT_INTEGER &&
                      rxop_component_clears(code, 0) == RXOP_COMPONENT_NONE &&
                      rxop_value_writer(code, 0) == RXOP_VALUE_WRITER_FIELD,
                  "trusted BGETU8 defines only I without payload retirement", &op_table[code]);
            check(signal.state == RXOP_SIGNAL_STATE_NONE &&
                      signal.phase == RXOP_SIGNAL_PHASE_NONE &&
                      signal.source == RXOP_SIGNAL_SOURCE_NONE && !signal.static_names &&
                      signal.failure_writes == RXOP_OP_NONE &&
                      signal.failure_component_writes == RXOP_COMPONENT_NONE &&
                      signal.failure_context_writes == RXOP_CONTEXT_NONE &&
                      signal.dependencies == RXOP_SIGNAL_DEP_NONE &&
                      signal.continuations == RXOP_SIGNAL_CONT_NORMAL,
                  "trusted BGETU8 has no catchable range edge", &op_table[code]);
            for (i = 0; i < 3; ++i)
                check(!rxop_signal_failure_writes_operand(&signal, (size_t)i) &&
                          (i == 0 || rxop_component_writes(code, (size_t)i) == RXOP_COMPONENT_NONE) &&
                          rxop_flag_may_reads(code, (size_t)i) == 0 &&
                          rxop_flag_may_writes(code, (size_t)i) == 0,
                      "BGETU8 preserves source, offset, other payloads and flags", &op_table[code]);
        }
    }
    effects = rxop_effects(OP_LOAD_REG_BINARY);
    signal = rxop_execution_signal_contract(OP_LOAD_REG_BINARY);
    check(effects.callback_inventory_complete &&
              !rxop_callback_obligations(OP_LOAD_REG_BINARY) &&
              effects.reads == RXOP_OP_NONE && effects.writes == RXOP_OP_1 &&
              rxop_component_writes(OP_LOAD_REG_BINARY, 0) == RXOP_COMPONENT_BINARY &&
              rxop_definition_components(OP_LOAD_REG_BINARY, 0) == RXOP_COMPONENT_BINARY &&
              rxop_component_clears(OP_LOAD_REG_BINARY, 0) ==
                  (RXOP_COMPONENT_REFERENCE | RXOP_COMPONENT_NATIVE_PAYLOAD),
          "binary literal defines B and releases destination reference/native state",
          &op_table[OP_LOAD_REG_BINARY]);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_PARTIAL_WRITES &&
              signal.source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
              signal.static_names && !strcmp(signal.static_names, "FAILURE") &&
              signal.failure_writes == RXOP_OP_1 &&
              signal.failure_component_writes ==
                  (RXOP_COMPONENT_BINARY | RXOP_COMPONENT_REFERENCE | RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              signal.failure_context_writes == RXOP_CONTEXT_NONE &&
              signal.dependencies == RXOP_SIGNAL_DEP_NONE &&
              signal.continuations == RXOP_SIGNAL_CONT_ALL &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE) &&
              !rxop_signal_failure_writes_operand(&signal, 1),
          "binary literal allocation failure retains destination-only partial resource writes",
          &op_table[OP_LOAD_REG_BINARY]);
    effects = rxop_effects(OP_BRESIZE_REG_REG);
    signal = rxop_execution_signal_contract(OP_BRESIZE_REG_REG);
    check(effects.callback_inventory_complete &&
              !rxop_callback_obligations(OP_BRESIZE_REG_REG) &&
              effects.reads == RXOP_OP_12 && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE &&
              rxop_component_reads(OP_BRESIZE_REG_REG, 0) ==
                  (RXOP_COMPONENT_BINARY | RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              rxop_component_reads(OP_BRESIZE_REG_REG, 1) == RXOP_COMPONENT_INTEGER &&
              rxop_component_write_is_known(OP_BRESIZE_REG_REG, 0) &&
              rxop_component_writes(OP_BRESIZE_REG_REG, 0) == RXOP_COMPONENT_BINARY &&
              rxop_definition_components(OP_BRESIZE_REG_REG, 0) == RXOP_COMPONENT_BINARY &&
              rxop_component_clears(OP_BRESIZE_REG_REG, 0) == RXOP_COMPONENT_NATIVE_PAYLOAD &&
              rxop_value_writer(OP_BRESIZE_REG_REG, 0) != RXOP_VALUE_WRITER_SETTER,
          "binary resize defines B and retires native state without clearing references",
          &op_table[OP_BRESIZE_REG_REG]);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_PARTIAL_WRITES &&
              signal.source == RXOP_SIGNAL_SOURCE_STATIC_NAMES &&
              signal.static_names && !strcmp(signal.static_names, "OUT_OF_RANGE|FAILURE") &&
              signal.failure_writes == RXOP_OP_1 &&
              signal.failure_component_writes ==
                  (RXOP_COMPONENT_BINARY | RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              signal.failure_context_writes == RXOP_CONTEXT_NONE &&
              signal.dependencies == RXOP_SIGNAL_DEP_NONE &&
              signal.continuations == RXOP_SIGNAL_CONT_ALL &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE) &&
              !rxop_signal_failure_writes_operand(&signal, 1) &&
              rxop_component_writes(OP_BRESIZE_REG_REG, 1) == RXOP_COMPONENT_NONE &&
              rxop_component_clears(OP_BRESIZE_REG_REG, 1) == RXOP_COMPONENT_NONE,
          "binary resize failure union retains partial destination B/N and a read-only length",
          &op_table[OP_BRESIZE_REG_REG]);
    effects = rxop_effects(OP_FNDBLNK_REG_REG_REG);
    check(effects.const_evaluator == RXOP_CONST_EVAL_FNDBLNK,
          "FNDBLNK evaluator regression",
          &op_table[OP_FNDBLNK_REG_REG_REG]);
    effects = rxop_effects(OP_FNDNBLNK_REG_REG_REG);
    check(effects.const_evaluator == RXOP_CONST_EVAL_FNDNBLNK,
          "FNDNBLNK evaluator regression",
          &op_table[OP_FNDNBLNK_REG_REG_REG]);
    effects = rxop_effects(OP_STRPOS_REG_REG_REG);
    check(effects.reads == RXOP_OP_ALL && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE &&
              rxop_component_reads(OP_STRPOS_REG_REG_REG, 0) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_reads(OP_STRPOS_REG_REG_REG, 1) ==
                  RXOP_COMPONENT_STRING &&
              rxop_component_reads(OP_STRPOS_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_STRING,
          "STRPOS must read its operand-1 start position",
          &op_table[OP_STRPOS_REG_REG_REG]);
    check(rxop_component_writes(OP_NULLN_REG_REG, 1) ==
                  RXOP_COMPONENT_ALL &&
              rxop_component_writes(OP_NULLN_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_ALL &&
              rxop_component_writes(OP_NULLN_REG_REG_REG_REG, 3) ==
                  RXOP_COMPONENT_ALL,
          "packed NULL writes every component of every target",
          &op_table[OP_NULLN_REG_REG_REG_REG]);
    effects = rxop_effects(OP_TRIML_REG_REG);
    check(effects.reads == RXOP_OP_12 && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE,
          "deprecated TRIML must read before mutating operand 1",
          &op_table[OP_TRIML_REG_REG]);
    effects = rxop_effects(OP_TRIMR_REG_REG);
    check(effects.reads == RXOP_OP_12 && effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE,
          "deprecated TRIMR must read before mutating operand 1",
          &op_table[OP_TRIMR_REG_REG]);
    effects = rxop_effects(OP_SIGNAL_STRING);
    signal = rxop_signal_contract(OP_SIGNAL_STRING);
    check(effects.semantics == RXOP_SEM_OPAQUE && effects.optimizer_barrier &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.source == RXOP_SIGNAL_SOURCE_LITERAL_OPERAND &&
              signal.source_operand == 0,
          "signal/barrier effects regression", &op_table[OP_SIGNAL_STRING]);
    effects = rxop_effects(OP_JUMPS_REG_BINARY);
    check(effects.flow == FLOW_COND && effects.branch_targets == RXOP_OP_NONE &&
              (effects.semantics & RXOP_SEM_INDIRECT_BRANCH),
          "jump-table indirect-branch effects regression",
          &op_table[OP_JUMPS_REG_BINARY]);
    effects = rxop_effects(OP_RESERVED_466);
    check(effects.state == RXOP_EFFECT_RESERVED && effects.optimizer_barrier,
          "retired process opcode must fail closed",
          &op_table[OP_RESERVED_466]);
    effects = rxop_effects(OP_CHANOPEN_REG_REG_REG_REG_REG);
    signal = rxop_signal_contract(OP_CHANOPEN_REG_REG_REG_REG_REG);
    check(OP_CHANOPEN_REG_REG_REG_REG_REG == 650 &&
              effects.state == RXOP_EFFECT_CLASSIFIED &&
              rxop_effect_reads_operand(&effects, 2) &&
              rxop_effect_reads_operand(&effects, 4) &&
              !rxop_effect_reads_operand(&effects, 0) &&
              rxop_effect_writes_operand(&effects, 0) &&
              rxop_effect_writes_operand(&effects, 1) &&
              !rxop_effect_writes_operand(&effects, 2) &&
              rxop_effect_kills_operand(&effects, 0) &&
              rxop_effect_kills_operand(&effects, 1) &&
              effects.semantics == RXOP_SEM_OPAQUE &&
              effects.optimizer_barrier &&
              signal.state == RXOP_SIGNAL_STATE_NONE &&
              rxop_component_reads(OP_CHANOPEN_REG_REG_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_reads(OP_CHANOPEN_REG_REG_REG_REG_REG, 4) ==
                  RXOP_COMPONENT_BINARY &&
              rxop_component_writes(OP_CHANWAIT_REG_REG_REG_REG, 0) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_CHANWAIT_REG_REG_REG_REG, 1) ==
                  RXOP_COMPONENT_BINARY &&
              rxop_component_clears(OP_CHANWAIT_REG_REG_REG_REG, 1) ==
                  (RXOP_COMPONENT_REFERENCE |
                   RXOP_COMPONENT_NATIVE_PAYLOAD),
          "Gate F channel metadata contract regression",
          &op_table[OP_CHANOPEN_REG_REG_REG_REG_REG]);
    effects = rxop_effects(OP_PGETI_REG_REG_REG);
    signal = rxop_signal_contract(OP_PGETI_REG_REG_REG);
    check(effects.state == RXOP_EFFECT_CLASSIFIED &&
              effects.reads == RXOP_OP_23 &&
              effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_1 &&
              rxop_component_reads(OP_PGETI_REG_REG_REG, 1) ==
                  RXOP_COMPONENT_BINARY &&
              rxop_component_reads(OP_PGETI_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_PGETI_REG_REG_REG, 0) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_clears(OP_PGETI_REG_REG_REG, 0) ==
                  (RXOP_COMPONENT_REFERENCE |
                   RXOP_COMPONENT_NATIVE_PAYLOAD) &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.static_names &&
              strcmp(signal.static_names, "OUT_OF_RANGE") == 0 &&
              (signal.properties & RXOP_SIGNAL_PROP_SUCCESS_STABLE),
          "packed integer read metadata regression",
          &op_table[OP_PGETI_REG_REG_REG]);
    effects = rxop_effects(OP_PSETF_REG_REG_REG);
    signal = rxop_signal_contract(OP_PSETF_REG_REG_REG);
    check(effects.state == RXOP_EFFECT_CLASSIFIED &&
              effects.reads == RXOP_OP_ALL &&
              effects.writes == RXOP_OP_1 &&
              effects.kills == RXOP_OP_NONE &&
              rxop_component_reads(OP_PSETF_REG_REG_REG, 0) ==
                  RXOP_COMPONENT_BINARY &&
              rxop_component_reads(OP_PSETF_REG_REG_REG, 1) ==
                  RXOP_COMPONENT_INTEGER &&
              rxop_component_reads(OP_PSETF_REG_REG_REG, 2) ==
                  RXOP_COMPONENT_FLOAT &&
              rxop_component_writes(OP_PSETF_REG_REG_REG, 0) ==
                  RXOP_COMPONENT_BINARY &&
              signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.static_names &&
              strcmp(signal.static_names, "OUT_OF_RANGE") == 0,
          "packed float write metadata regression",
          &op_table[OP_PSETF_REG_REG_REG]);
    effects = rxop_effects(OP_CNOP_REG_REG_REG_REG_REG_REG_REG_REG_REG);
    check(rxop_format_operand_count(
              op_table[OP_CNOP_REG_REG_REG_REG_REG_REG_REG_REG_REG].format) == 9 &&
              rxop_effect_reads_operand(&effects, 0) &&
              rxop_effect_reads_operand(&effects, 8) &&
              !rxop_effect_writes_operand(&effects, 8) &&
              !rxop_effect_reads_operand(&effects, 9),
          "wide operand signature/effects regression",
          &op_table[OP_CNOP_REG_REG_REG_REG_REG_REG_REG_REG_REG]);
    effects = rxop_effects(OP_RESERVED_088);
    check(effects.state == RXOP_EFFECT_RESERVED && effects.optimizer_barrier,
          "reserved opcode must fail closed", &op_table[OP_RESERVED_088]);

    check_unknown_effects(-1);
    check_unknown_effects(OP_MAX_INSTRUCTIONS);
    check_unknown_effects(OP_MAX_INSTRUCTIONS + 100);
    check(rxop_normal_successors(OP_UNLINKBR_REG_ID) == 1 &&
              rxop_binding_action(OP_UNLINKBR_REG_ID) == RXOP_BINDING_COMPOUND &&
              rxop_normal_successors(OP_BCT_ID_REG) == 2 &&
              rxop_normal_fallthrough(OP_BCT_ID_REG),
          "non-first and fused direct targets use generic normal flow", NULL);
    check(rxop_binding_action(OP_LOAD_REG_REG) == RXOP_BINDING_LINK &&
              rxop_clone_category(OP_LOAD_REG_REG) == RXOP_CLONE_BINDING,
          "register LOAD is rebinding rather than an ordinary value write", NULL);
    check(rxop_clone_category(OP_SAY_REG) == RXOP_CLONE_ORDINARY &&
              rxop_clone_category(OP_TIME_REG) == RXOP_CLONE_ORDINARY &&
              rxop_clone_category(OP_METALOADCALLERADDR_REG) == RXOP_CLONE_ORDINARY &&
              rxop_clone_category(OP_METALINKPREG_REG_REG) == RXOP_CLONE_RETAINED,
          "external/image descriptions are distinct from operational parent-storage observation", NULL);
    check(rxop_component_write_is_known(OP_LOAD_REG_INT, 0) &&
              !rxop_component_write_is_known(OP_FADD_REG_REG_REG, 0) &&
              rxop_clone_category(OP_FADD_REG_REG_REG) == RXOP_CLONE_ORDINARY,
          "missing optional component projection does not gate ordinary cloning", NULL);
    check(!strcmp(rxop_call_contract(OP_CALL_REG_FUNC).prefix, "clear:1") &&
              !strcmp(rxop_call_contract(OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG).prefix,
                      "flags:4:5;swap:4:6") &&
              rxop_call_contract(OP_SETTPSWAPCALL_REG_FUNC_REG_REG_INT_REG).capture_after_prefix &&
              !strcmp(rxop_call_contract(OP_CALL4_REG_FUNC_REG_REG_REG_REG).actual_operands,
                      "3,4,5,6"),
          "call recipes preserve preclear, fused order and explicit pointer order", NULL);
    check(rxop_scoped_diagnostics(),
          "current scoped activation contract includes detached logical diagnostic chain", NULL);
    check(rxop_residual_observable(OP_SAYX_STRING) &&
              rxop_residual_observable(OP_CALL_FUNC) &&
              rxop_residual_observable(OP_EXIT_INT) &&
              rxop_residual_observable(OP_LOAD_REG_INT) &&
              rxop_residual_observable(-1) &&
              !rxop_residual_observable(OP_ICOPY_REG_REG),
          "discard residuals retain literal output, control, calls and released payloads without blocking ordinary cloning", NULL);
    check(rxop_call_variant(OP_CALL1_REG_FUNC_REG, 4u) == OP_CALL4_REG_FUNC_REG_REG_REG_REG &&
              rxop_call_variant(OP_CALL_REG_FUNC_REG, 0u) == 0 &&
              rxop_call_variant(OP_CALL_REG_FUNC, 0u) == 0 &&
              rxop_call_variant(OP_CALL_REG_FUNC_REG, 1u) == 0 &&
              rxop_call_variant(OP_DCALL_REG_REG_REG, 1u) == 0 &&
              rxop_call_variant(OP_CALL1_REG_FUNC_REG, 5u) == 0,
          "fixed call variants preserve invocation family and initializer capture checkpoint", NULL);
    check(rxop_call_invokes(OP_DCALL_REG_REG_REG) &&
              rxop_call_target_components(OP_DCALL_REG_REG_REG) == RXOP_COMPONENT_INTEGER &&
              rxop_observed_components(OP_DCALL_REG_REG_REG, 1) == RXOP_COMPONENT_INTEGER &&
              rxop_call_target_components(OP_CALL1_REG_FUNC_REG) == RXOP_COMPONENT_NONE,
          "dynamic target is an integer procedure pointer; typed direct target is not a scalar", NULL);
    check(rxop_call_contract(OP_SRCFPROCSEL_REG_STRING_REG).kind == RXOP_CALL_FACTORY &&
              !rxop_call_invokes(OP_SRCFPROCSEL_REG_STRING_REG) &&
              !rxop_call_invokes(OP_SRCMETHODSEL_REG_REG_STRING) &&
              rxop_selection_contract(OP_SRCFPROCSEL_REG_STRING_REG).kind == RXOP_SELECTION_FACTORY &&
              rxop_selection_contract(OP_SRCMETHODSEL_REG_REG_STRING).kind == RXOP_SELECTION_METHOD &&
              rxop_selection_contract(OP_SRCMETHODSEL_REG_REG_STRING).descriptor_operand == 3 &&
              rxop_selection_contract(OP_SRCFPROCSEL_REG_STRING_REG).count_operand == 3,
          "legacy factory layout and canonical method/factory selection remain distinct from invocation", NULL);
    check(rxop_return_result_component_invalidations(OP_RET_STRING) == RXOP_COMPONENT_ALL &&
              rxop_return_result_flag_invalidations(OP_RET_STRING) == RXFLAG_READABLE_MASK &&
              rxop_return_result_component_invalidations(OP_RET_INT) == RXOP_COMPONENT_NONE &&
              rxop_return_result_flag_invalidations(OP_RET_INT) == 0 &&
              rxop_return_result_component_invalidations(OP_RET_FLOAT) == RXOP_COMPONENT_NONE &&
              rxop_return_result_flag_invalidations(OP_RET_FLOAT) == 0 &&
              rxop_return_result_component_invalidations(OP_RET_REG) == RXOP_COMPONENT_NONE &&
              rxop_return_result_flag_invalidations(OP_RET_REG) == 0,
          "return result setters invalidate string-owned state while direct scalar and transported returns retain their contracts", NULL);
    check(rxop_return_result_component_invalidations(-1) == RXOP_COMPONENT_ALL &&
              rxop_return_result_flag_invalidations(OP_MAX_INSTRUCTIONS) == RXFLAG_READABLE_MASK,
          "unknown return result effects cannot preserve earlier facts", NULL);
    check(!strcmp(rxop_binding_recipe(OP_IGETUNLINK_REG_REG),
                      "captureint:2;unlink:2;putint:1") &&
              !strcmp(rxop_binding_recipe(OP_ILOADSETUNLINKN_REG_REG_INT_REG),
                      "setint:1:3;icopy:2:1;unlink:2;unlink:4"),
          "compound recipes preserve value capture across binding restoration", NULL);
    check(rxop_operand_relocation(OP_LOAD_INT_INT, 1) == RXOP_RELOC_LOCAL_INDEX &&
              rxop_operand_relocation(OP_SIGCALLBR_ID_FUNC_STRING, 0) == RXOP_RELOC_LABEL &&
              rxop_operand_relocation(OP_SIGCALLBR_ID_FUNC_STRING, 1) == RXOP_RELOC_PROCEDURE &&
              rxop_operand_relocation(OP_JUMPI_REG_BINARY, 1) == RXOP_RELOC_JUMP_TABLE,
          "implicit, exceptional and table relocations retain their owner", NULL);
    check(rxop_context_read_mask(OP_GETNUMCAS_REG) == RXOP_CONTEXT_CASE &&
              rxop_context_write_mask(OP_GETNUMCAS_REG) == 0 &&
              rxop_context_write_mask(OP_SETNUMCAS_INT) == RXOP_CONTEXT_CASE &&
              rxop_context_write_mask(OP_NUMSCI_INT_INT_INT) == RXOP_CONTEXT_ALL_NUMERIC &&
              (rxop_context_read_mask(OP_DADD_REG_REG_REG) & RXOP_CONTEXT_ALL_NUMERIC),
          "context dependencies distinguish getters, setters and decimal reads", NULL);
    check((rxop_context_read_mask(OP_READLINE_REG) & RXOP_CONTEXT_UNKNOWN) &&
              (rxop_context_write_mask(OP_READLINE_REG) & RXOP_CONTEXT_UNKNOWN) &&
              rxop_context_read_mask(OP_RESERVED_088) == RXOP_CONTEXT_UNKNOWN &&
              rxop_context_write_mask(-1) == RXOP_CONTEXT_UNKNOWN,
          "unreviewed and unavailable intrinsic context access cannot borrow a known empty numeric row", NULL);
    check(rxop_definition_components(OP_LOAD_REG_INT, 0) == RXOP_COMPONENT_INTEGER &&
              rxop_literal_operand(OP_LOAD_REG_INT) == 2 &&
              rxop_definition_components(OP_COPY_REG_REG, 0) == 0 &&
              rxop_transport_source_operand(OP_COPY_REG_REG) == 2 &&
              rxop_transport_components(OP_COPY_REG_REG) == RXOP_COMPONENT_ALL &&
              rxop_definition_components(OP_NULLN_REG_REG_REG, 2) == RXOP_COMPONENT_ALL,
          "definitions and transports have independent availability obligations", NULL);
    effects = rxop_effects(OP_MOVE_REG_REG);
    check(rxop_effect_kills_operand(&effects, 0) &&
              !rxop_effect_kills_operand(&effects, 1) &&
              rxop_component_write_is_known(OP_MOVE_REG_REG, 0) &&
              rxop_component_write_is_known(OP_MOVE_REG_REG, 1) &&
              rxop_component_reads(OP_MOVE_REG_REG, 1) == RXOP_COMPONENT_ALL &&
              rxop_component_writes(OP_MOVE_REG_REG, 0) == RXOP_COMPONENT_ALL &&
              rxop_component_writes(OP_MOVE_REG_REG, 1) == RXOP_COMPONENT_ALL &&
              rxop_component_clears(OP_MOVE_REG_REG, 1) == RXOP_COMPONENT_ALL &&
              rxop_transport_source_operand(OP_MOVE_REG_REG) == 2 &&
              rxop_transport_components(OP_MOVE_REG_REG) == RXOP_COMPONENT_ALL &&
              !rxop_callback_inputs(OP_MOVE_REG_REG, 1),
          "MOVE transfers whole ownership and resets its source without a copy callback", NULL);
    check(rxop_component_reads(OP_STRPOS_REG_REG_REG, 0) == RXOP_COMPONENT_INTEGER &&
              rxop_component_writes(OP_STRPOS_REG_REG_REG, 0) == RXOP_COMPONENT_INTEGER,
          "STRPOS exposes its integer start/result, not a VM-private string cache", NULL);
    check(rxop_component_reads(OP_RET_REG, 0) == RXOP_COMPONENT_ALL &&
              rxop_observed_components(OP_RET_REG, 0) == RXOP_COMPONENT_NONE &&
              rxop_observation_is_known(OP_RET_REG, 0),
          "RET transports a complete register without reading unused components", NULL);
    check(rxop_component_may_reads(OP_SIGBRV_ID_REG_STRING, 1) == RXOP_COMPONENT_NONE &&
              rxop_component_reads(OP_SIGBRV_ID_REG_STRING, 1) == RXOP_COMPONENT_NONE &&
              rxop_effects(OP_SIGBRV_ID_REG_STRING).reads == RXOP_OP_NONE &&
              rxop_observed_components(OP_SIGBRV_ID_REG_STRING, 1) == RXOP_COMPONENT_NONE &&
              rxop_observed_flags(OP_SIGBRV_ID_REG_STRING, 1) == 0 &&
              rxop_observation_is_known(OP_SIGBRV_ID_REG_STRING, 1),
          "SIGBRV retains a destination slot without observing its payload", NULL);
    check(rxop_observed_components(OP_SAY_REG, 0) == RXOP_COMPONENT_STRING &&
              rxop_observation_is_known(OP_SAY_REG, 0) &&
              rxop_observed_components(OP_SIGNALORIGIN_STRING_REG_REG, 2) == RXOP_COMPONENT_ALL &&
              rxop_observation_is_known(OP_SIGNALORIGIN_STRING_REG_REG, 2),
          "slot-only policy installation preserves scalar and complete origin-structure observations", NULL);
    check(rxop_component_may_reads(OP_SIGNALORIGIN_STRING_REG_REG, 1) == RXOP_COMPONENT_ALL &&
              rxop_observed_components(OP_SIGNALORIGIN_STRING_REG_REG, 1) == RXOP_COMPONENT_NONE &&
              rxop_observation_is_known(OP_SIGNALORIGIN_STRING_REG_REG, 1),
          "SIGNALORIGIN transports a complete payload without inspecting unused scalar components", NULL);
    check(rxop_policy_binding_operand(OP_SIGBRV_ID_REG_STRING) == 2u &&
              rxop_format_operand_type(op_table[OP_SIGBRV_ID_REG_STRING].format, 1) == OP_REG &&
              !strcmp(rxop_signal_delivery_type_name(OP_SIGBRV_ID_REG_STRING), RXVM_RUNTIME_SIGNAL_TYPE_NAME) &&
              rxop_signal_delivery_attribute_count(OP_SIGBRV_ID_REG_STRING) == RXVM_RUNTIME_SIGNAL_ATTRIBUTE_COUNT &&
              rxop_signal_delivery_initialized_flag(OP_SIGBRV_ID_REG_STRING) == RXFLAG_VM_OBJECT_UNINITIALIZED &&
              !rxop_policy_binding_operand(OP_SIGBR_ID_STRING) &&
              !rxop_signal_delivery_type_name(OP_SIGBR_ID_STRING) &&
              !rxop_signal_delivery_attribute_count(-1) &&
              !rxop_signal_delivery_initialized_flag(OP_MAX_INSTRUCTIONS),
          "bound delivery names a saved slot and one shared initialized runtime-signal shell contract", NULL);
    signal = rxop_signal_contract(OP_SIGNALORIGIN_STRING_REG_REG);
    effects = rxop_effects(OP_SIGNALORIGIN_STRING_REG_REG);
    check(signal.state == RXOP_SIGNAL_STATE_KNOWN &&
              signal.source == RXOP_SIGNAL_SOURCE_LITERAL_OPERAND &&
              signal.source_operand == 0 && signal.static_names &&
              strcmp(signal.static_names, "INVALID_SIGNAL_CODE|INVALID_ARGUMENTS") == 0 &&
              signal.phase == RXOP_SIGNAL_PHASE_BEFORE_WRITES &&
              signal.failure_writes == RXOP_OP_NONE &&
              signal.failure_component_writes == RXOP_COMPONENT_NONE &&
              signal.failure_context_writes == RXOP_CONTEXT_NONE &&
              effects.writes == RXOP_OP_NONE && effects.kills == RXOP_OP_NONE &&
              (signal.properties & RXOP_SIGNAL_PROP_ADDRESS_OBSERVABLE) &&
              (signal.properties & RXOP_SIGNAL_PROP_PAYLOAD_OBSERVABLE) &&
              (signal.properties & RXOP_SIGNAL_PROP_STATIC_NAMES_TERMINAL) &&
              signal.continuations == RXOP_SIGNAL_CONT_ALL,
          "SIGNALORIGIN preserves requested tag plus validation alternatives and pending context without input writes", NULL);
    {
        static const int direct_signal[] = {
            OP_SIGNAL_STRING, OP_SIGNAL_REG, OP_SIGNAL_STRING_STRING,
            OP_SIGNALT_STRING_REG, OP_SIGNALF_STRING_REG,
            OP_SIGNALT_STRING_STRING_REG, OP_SIGNALF_STRING_STRING_REG,
            OP_BPON_FUNC, OP_BPON, OP_BPOFF, OP_SIGIGNORE_STRING,
            OP_SIGHALT_STRING, OP_SIGSHALT_STRING, OP_SIGBR_ID_STRING,
            OP_SIGBRV_ID_REG_STRING, OP_SIGCALL_FUNC_STRING,
            OP_SIGCALLA_FUNC_STRING, OP_SIGCALLBR_ID_FUNC_STRING,
            OP_SIGPUSH_STRING, OP_SIGPOP_STRING
        };
        static const int payload_signal[] = {
            OP_SIGNAL_STRING_REG, OP_SIGNAL_REG_REG,
            OP_SIGNALORIGIN_STRING_REG_REG
        };
        size_t ordinal;
        for (ordinal = 0; ordinal < sizeof(direct_signal) / sizeof(direct_signal[0]); ++ordinal) {
            int code = direct_signal[ordinal];
            RxOpEffects direct = rxop_effects(code);
            check(direct.callback_inventory_complete && !rxop_callback_obligations(code) &&
                      rxop_intrinsic_value_footprint_is_known(code) &&
                      (direct.semantics & RXOP_SEM_OPAQUE) && direct.optimizer_barrier,
                  "direct signal/policy footprint retains control barriers without a fabricated callback", &op_table[code]);
        }
        for (ordinal = 0; ordinal < sizeof(payload_signal) / sizeof(payload_signal[0]); ++ordinal) {
            int code = payload_signal[ordinal];
            RxOpEffects payload = rxop_effects(code);
            RxOpSignalContract requested = rxop_signal_contract(code);
            RxOpSignalContract actual = rxop_execution_signal_contract(code);
            check(payload.callback_inventory_complete &&
                      rxop_callback_obligations(code) == RXOP_CALLBACK_NONE &&
                      !rxop_callback_inputs(code, 1) &&
                      !rxop_callback_inputs(code, 0) && !rxop_callback_outputs(code, 1) &&
                      rxop_intrinsic_value_footprint_is_known(code) &&
                      rxop_observed_components(code, 1) == RXOP_COMPONENT_NONE &&
                      rxop_observation_is_known(code, 1) && payload.optimizer_barrier &&
                      actual.state == requested.state && actual.phase == requested.phase &&
                      actual.source == requested.source &&
                      actual.continuations == requested.continuations,
                  "signal payload retains validation/control without COPY-hook reentry", &op_table[code]);
        }
        check(rxop_observed_components(OP_SIGNAL_REG, 0) == RXOP_COMPONENT_STRING &&
                  rxop_observed_components(OP_SIGNALT_STRING_REG, 1) == RXOP_COMPONENT_INTEGER &&
                  rxop_observed_components(OP_SIGNALF_STRING_STRING_REG, 2) == RXOP_COMPONENT_INTEGER &&
                  rxop_observed_components(OP_SIGNALORIGIN_STRING_REG_REG, 2) == RXOP_COMPONENT_ALL,
              "signal names, conditions and origin structure retain distinct typed observations", NULL);
        check(rxop_effects(OP_ITOF_REG).callback_inventory_complete &&
                  rxop_value_writer(OP_ITOF_REG, 0) == RXOP_VALUE_WRITER_FIELD &&
                  !rxop_callback_obligations(OP_ITOF_REG) &&
                  !rxop_component_clears(OP_ITOF_REG, 0),
              "unary ITOF is a direct field write without a native hook or release", &op_table[OP_ITOF_REG]);
        {
            static const int scalar_boolean[] = { OP_BTOF_REG, OP_FTOB_REG, OP_STOB_REG };
            for (ordinal = 0; ordinal < sizeof(scalar_boolean) / sizeof(scalar_boolean[0]); ++ordinal) {
                int code = scalar_boolean[ordinal];
                check(rxop_effects(code).callback_inventory_complete &&
                          !rxop_callback_obligations(code) &&
                          rxop_value_writer(code, 0) == RXOP_VALUE_WRITER_FIELD &&
                          !rxop_component_clears(code, 0) &&
                          rxop_signal_contract(code).state == RXOP_SIGNAL_STATE_NONE,
                      "scalar boolean conversion uses only intrinsic fields without a provider or COPY hook", &op_table[code]);
            }
        }
    }
    /* Bitwise and logical operations are a single typed integer family even
     * when a source is immediate. Every register read must be observable as
     * integer-only; the result must define the integer component. */
    for (i = OP_IAND_REG_REG_REG; i <= OP_NOT_REG_REG; ++i) {
        size_t operand;
        const OpInfo *bitwise = &op_table[i];
        RxOpEffects bit_effects = rxop_effects(i);
        for (operand = 0; operand < rxop_format_operand_count(bitwise->format);
             ++operand) {
            if (rxop_effect_reads_operand(&bit_effects, operand) &&
                rxop_format_operand_type(bitwise->format, operand) == OP_REG)
                check(rxop_component_reads(i, operand) == RXOP_COMPONENT_INTEGER &&
                          rxop_observed_components(i, operand) == RXOP_COMPONENT_INTEGER &&
                          rxop_observation_is_known(i, operand),
                      "integer bitwise input has an unknown typed observation", bitwise);
            if (rxop_effect_writes_operand(&bit_effects, operand))
                check(rxop_component_writes(i, operand) == RXOP_COMPONENT_INTEGER,
                      "integer bitwise result has an unknown typed write", bitwise);
        }
    }

    if (failures) {
        fprintf(stderr, "%d opcode metadata consistency failure(s)\n", failures);
        return 1;
    }

    printf("opcode effects: total=%d source=%d classified=%d conservative=%d "
           "reserved=%d internal=%d\n",
           i, source_count, classified_count, conservative_count,
           reserved_count, internal_count);
    printf("clone contract: missing=%d ordinary=%d binding=%d call=%d return=%d "
           "context=%d retained=%d unknown-signals=%d unknown-component-writes=%d\n",
           clone_categories[RXOP_CLONE_MISSING], clone_categories[RXOP_CLONE_ORDINARY],
           clone_categories[RXOP_CLONE_BINDING], clone_categories[RXOP_CLONE_CALL],
           clone_categories[RXOP_CLONE_RETURN], clone_categories[RXOP_CLONE_CONTEXT],
           clone_categories[RXOP_CLONE_RETAINED], unknown_clone_signals,
           unknown_clone_writes);
    return 0;
}
