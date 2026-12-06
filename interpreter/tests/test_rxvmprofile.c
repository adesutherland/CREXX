/* Keep the accounting assertions active in Release profiling builds. */
#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "platform.h"
#include "rxvmprofile.h"
#include "rxvmintp.h"
#include "rxvmvars.h"

static void test_value_census_reinitialization(void) {
    rxvm_profile_state state;
    value live;
    value reused;
    uint64_t binary_capacity;
    unsigned int metric;

    /* No context selects counts mode; both values use the real lifecycle. */
    rxvm_profile_begin(&state, 1, NULL);
    value_init(&live);
    value_init(&reused);
    assert(set_binary(&live, "x", 1u) == 0);
    binary_capacity = (uint64_t)RXVM_VALUE_BINARY_CAPACITY(&live);
    assert(binary_capacity >= 1u);
    destroy_value_storage(&reused);

    /* A later allocation may reuse this registered address with arbitrary raw
     * scalar bytes. Poison lengths/status only: no invalid pointer is created,
     * dereferenced or freed. These bytes are not a published live payload. */
    reused.status.all_type_flags = UINT32_MAX;
    reused.string_length = UINT32_MAX;
    reused.binary_length = SIZE_MAX;
#ifndef NUTF8
    reused.string_chars = UINT32_MAX;
    reused.string_cache_byte_pos = UINT32_MAX;
    reused.string_cache_char_pos = UINT32_MAX;
#endif
    value_init(&reused);

    assert(!reused.string_value && !reused.string_length);
    assert(!RXVM_VALUE_STRING_CAPACITY(&reused));
    assert(!reused.binary_value && !reused.binary_length);
    assert(!RXVM_VALUE_BINARY_CAPACITY(&reused));
    assert(!reused.decimal_value && !rxvm_value_decimal_length(&reused));
    assert(!rxvm_value_decimal_capacity(&reused));
    assert(!reused.native_payload_ops && !reused.native_payload_flags);
    assert(!reused.reference_identity && !reused.reference_payload);
    assert(!reused.object_type && !reused.attributes);
    assert(!reused.unlinked_attributes && !reused.attribute_buffers);
    assert(!reused.num_attributes && !reused.max_num_attributes);
    assert(!reused.num_attribute_buffers);
#ifndef NUTF8
    assert(reused.status.all_type_flags == RXFLAG_LANG_NORMAL_FORM_MASK);
    assert(!reused.string_chars && !reused.string_cache_byte_pos);
    assert(!reused.string_cache_char_pos);
#else
    assert(!reused.status.all_type_flags);
#endif
    assert(live.binary_length == 1u && live.binary_value[0] == 'x');
    assert(!state.overflowed && !state.value_census_tracking_unavailable);
    for (metric = 0; metric < 8u; metric++) {
        uint64_t expected = metric == 4u ? 1u
                : metric == 5u ? binary_capacity : 0u;
        assert(state.value_census_current_totals[metric] == expected);
        assert(state.value_census_peak_totals[metric] == expected);
    }

    destroy_value_storage(&reused);
    destroy_value_storage(&live);
    for (metric = 0; metric < 8u; metric++)
        assert(state.value_census_current_totals[metric] == 0u);
    assert(!state.overflowed && !state.value_census_tracking_unavailable);
    rxvm_profile_destroy(&state);
}

static void test_reference_cleanup_accounting(void) {
    rxvm_profile_state state = {0};
    rxvm_profile_procedure procedure = {0};
    rxvm_profile_reference_walk walk = {3, 1, 1, 2};
    rxvm_profile_reference_walk empty = {0};
    rxvm_context context = {0};
    module owner = {0};
    module foreign = {0};
    module *modules[] = {&owner};
    proc_runtime runtime = {0};
    proc_runtime foreign_runtime = {0};
    uint64_t *totals = state.reference_cleanup;

    owner.module_number = foreign.module_number = 1;
    owner.segment.module = &owner;
    foreign.segment.module = &foreign;
    runtime.binarySpace = &owner.segment;
    foreign_runtime.binarySpace = &foreign.segment;
    context.modules = modules;
    context.num_modules = 1;
    state.context = &context;
    state.enabled = 1;
    state.procedures = &procedure;
    state.procedure_count = 1;
    totals[RXVM_PROFILE_REFERENCE_ATTRIBUTE_CAPACITY_SLOTS] = UINT64_MAX - 1;
    procedure.reference_frame.capacity_slots = UINT64_MAX - 1;
    rxvm_profile_record_reference_frame(&state, NULL, 0, NULL);
    rxvm_profile_record_reference_frame(&state, &runtime, 2, &walk);
    rxvm_profile_record_reference_walk(&state, &walk);

    assert(state.overflowed);
    assert(!state.procedure_tracking_unavailable);
    assert(totals[RXVM_PROFILE_REFERENCE_FRAMES_FLAGGED] == 1);
    assert(totals[RXVM_PROFILE_REFERENCE_FRAMES_SKIPPED] == 1);
    assert(totals[RXVM_PROFILE_REFERENCE_FRAME_OWNED_SLOTS] == 2);
    assert(totals[RXVM_PROFILE_REFERENCE_ATTRIBUTE_CAPACITY_SLOTS] == UINT64_MAX);
    assert(totals[RXVM_PROFILE_REFERENCE_ATTRIBUTE_ACTIVE_SLOTS] == 2);
    assert(totals[RXVM_PROFILE_REFERENCE_ATTRIBUTE_INACTIVE_SLOTS] == 4);
    assert(totals[RXVM_PROFILE_REFERENCE_IDENTITIES_RELEASED] == 2);
    assert(totals[RXVM_PROFILE_REFERENCE_PAYLOADS_RELEASED] == 4);
    assert(procedure.reference_frame.flagged == 1);
    assert(procedure.reference_frame.owned_slots == 2);
    assert(procedure.reference_frame.capacity_slots == UINT64_MAX);
    assert(procedure.reference_frame.inactive_slots == 2);
    assert(!state.reference_cleanup_attribution_unavailable);

    /* A nested unprofiled module can have the same numeric catalogue ID. */
    rxvm_profile_record_reference_frame(&state, &foreign_runtime, 0, &empty);
    assert(totals[RXVM_PROFILE_REFERENCE_FRAMES_FLAGGED] == 2);
    assert(procedure.reference_frame.flagged == 1);
    assert(state.reference_cleanup_attribution_unavailable);
    assert(!state.procedure_tracking_unavailable);
}

static void test_balanced_procedure_accounting(void) {
    rxvm_profile_state state;
    rxvm_profile_procedure procedures[3];
    rxvm_profile_activation activations[4];
    int root_frame;
    int child_frame;

    memset(&state, 0, sizeof(state));
    memset(procedures, 0, sizeof(procedures));
    memset(activations, 0, sizeof(activations));
    state.enabled = 1;
    state.procedures = procedures;
    state.procedure_count = 3;
    state.procedure_capacity = 3;
    state.activations = activations;
    state.activation_capacity = 4;

    rxvm_profile_frame_activate_at(&state, &root_frame, 0,
                                   RXVM_TRANSITION_EXTERNAL_ENTRY, 0);
    rxvm_profile_instruction_begin_at(&state, 1, 10, OP_CALL_FUNC, 1, 10);
    rxvm_profile_frame_activate_at(&state, &child_frame, 1,
                                   RXVM_TRANSITION_CALL, 10);
    rxvm_profile_instruction_retire_at(&state, 1, 20, RXVM_TRANSITION_CALL, 20);

    rxvm_profile_instruction_begin_at(&state, 1, 30, OP_LOAD_REG_INT, 1, 30);
    rxvm_profile_instruction_retire_at(&state, 1, 40, RXVM_TRANSITION_SEQUENTIAL, 40);
    rxvm_profile_instruction_begin_at(&state, 1, 45, OP_RET, 0, 45);
    rxvm_profile_frame_activate_at(&state, &root_frame, 0,
                                   RXVM_TRANSITION_RETURN, 45);
    rxvm_profile_instruction_retire_at(&state, 1, 50, RXVM_TRANSITION_RETURN, 50);

    rxvm_profile_instruction_begin_at(&state, 1, 60, OP_CALL_REG_FUNC, 1, 60);
    rxvm_profile_native_begin_at(&state, 2, 62);
    rxvm_profile_native_end_at(&state, 72);
    rxvm_profile_instruction_retire_at(&state, 1, 82, RXVM_TRANSITION_SEQUENTIAL, 82);
    rxvm_profile_instruction_begin_at(&state, 1, 85, OP_RET, 0, 85);
    rxvm_profile_instruction_terminal_at(&state, 95);

    assert(procedures[0].calls == 1);
    assert(procedures[0].completed == 1);
    assert(procedures[0].entry_overhead.total_ns == 10);
    assert(procedures[0].inclusive_body.total_ns == 75);
    assert(procedures[0].self.total_ns == 15);
    assert(procedures[0].native_child.total_ns == 10);
    assert(procedures[0].exit_overhead.total_ns == 10);
    assert(procedures[0].elapsed.total_ns == 95);

    assert(procedures[1].calls == 1);
    assert(procedures[1].completed == 1);
    assert(procedures[1].entry_overhead.total_ns == 20);
    assert(procedures[1].inclusive_body.total_ns == 15);
    assert(procedures[1].self.total_ns == 15);
    assert(procedures[1].native_child.total_ns == 0);
    assert(procedures[1].exit_overhead.total_ns == 15);
    assert(procedures[1].elapsed.total_ns == 50);

    assert(procedures[2].calls == 1);
    assert(procedures[2].completed == 1);
    assert(procedures[2].native_total.total_ns == 10);
    assert(procedures[2].elapsed.total_ns == 10);
    assert(state.invalid_events == 0);
}

static void test_unwound_procedure_accounting(void) {
    rxvm_profile_state state;
    rxvm_profile_procedure procedures[2];
    rxvm_profile_activation activations[2];
    int root_frame;
    int child_frame;

    memset(&state, 0, sizeof(state));
    memset(procedures, 0, sizeof(procedures));
    memset(activations, 0, sizeof(activations));
    state.enabled = 1;
    state.procedures = procedures;
    state.procedure_count = 2;
    state.procedure_capacity = 2;
    state.activations = activations;
    state.activation_capacity = 2;

    rxvm_profile_frame_activate_at(&state, &root_frame, 0,
                                   RXVM_TRANSITION_EXTERNAL_ENTRY, 0);
    rxvm_profile_instruction_begin_at(&state, 1, 10, OP_CALL_FUNC, 1, 10);
    rxvm_profile_frame_activate_at(&state, &child_frame, 1,
                                   RXVM_TRANSITION_CALL, 10);
    rxvm_profile_instruction_retire_at(&state, 1, 20, RXVM_TRANSITION_CALL, 20);
    rxvm_profile_instruction_begin_at(&state, 1, 30, OP_LOAD_REG_INT, 1, 30);
    rxvm_profile_frame_unwind_at(&state, &child_frame, 40);
    rxvm_profile_instruction_terminal_at(&state, 40);

    assert(procedures[1].calls == 1);
    assert(procedures[1].completed == 0);
    assert(procedures[1].unwound == 1);
    assert(procedures[1].inclusive_body.total_ns == 10);
    assert(procedures[1].self.total_ns == 10);
    assert(procedures[1].elapsed.total_ns == 30);
    assert(procedures[0].unwound == 1);
    assert(state.invalid_events == 0);
}

static void test_allocation_and_frame_accounting(void) {
    rxvm_profile_state state;

    memset(&state, 0, sizeof(state));
    state.enabled = 1;

    rxvm_profile_add_allocation_at(
            &state, RXVM_PROFILE_ALLOC_VALUE, 2 * sizeof(value), 2);
    rxvm_profile_add_allocation_at(
            &state, RXVM_PROFILE_ALLOC_STRING_BUFFER, 64, 0);
    rxvm_profile_frame_activation_at(&state, 0, 512, 3);
    rxvm_profile_frame_activation_at(&state, 1, 0, 0);

    assert(state.allocations[RXVM_PROFILE_ALLOC_VALUE].count == 1);
    assert(state.allocations[RXVM_PROFILE_ALLOC_VALUE].bytes ==
           2 * sizeof(value));
    assert(state.allocations[RXVM_PROFILE_ALLOC_STRING_BUFFER].max_bytes == 64);
    assert(state.allocations[RXVM_PROFILE_ALLOC_FRAME_BLOCK].count == 1);
    assert(state.allocations[RXVM_PROFILE_ALLOC_FRAME_BLOCK].bytes == 512);
    assert(state.value_slots == 5);
    assert(state.value_slot_bytes == 5 * sizeof(value));
    assert(state.max_value_slots_per_block == 3);
    assert(state.frame_activations == 2);
    assert(state.frame_reuses == 1);
    assert(state.frame_high_water == 2);
    assert(state.active_frames == 2);

    rxvm_profile_frame_release_at(&state);
    rxvm_profile_frame_release_at(&state);
    assert(state.active_frames == 0);
    assert(state.invalid_events == 0);

    state.allocations[RXVM_PROFILE_ALLOC_BINARY_BUFFER].count = UINT64_MAX;
    rxvm_profile_add_allocation_at(
            &state, RXVM_PROFILE_ALLOC_BINARY_BUFFER, 32, 0);
    assert(state.overflowed);
}

static void test_call_census_accounting(void) {
    rxvm_profile_state state;
    rxvm_profile_procedure procedures[3];
    size_t i;

    memset(&state, 0, sizeof(state));
    memset(procedures, 0, sizeof(procedures));
    state.enabled = 1;
    state.procedures = procedures;
    state.procedure_count = 3;
    state.procedure_capacity = 3;
    procedures[0].kind = RXVM_PROFILE_PROCEDURE;
    procedures[1].kind = RXVM_PROFILE_METHOD;
    procedures[2].kind = RXVM_PROFILE_FACTORY;

    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_DIRECT_BYTECODE, 0, 0,
            RXVM_PROFILE_FRAME_FRESH, RXVM_PROFILE_CALL_SUCCESS,
            0, 1, 10, 0, 0);
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_DIRECT_BYTECODE, 0, 0,
            RXVM_PROFILE_FRAME_FRESH, RXVM_PROFILE_CALL_SUCCESS,
            0, 1, 10, 0, 0);
    assert(state.call_row_count == 1);
    assert(state.call_rows[0].count == 2);

    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_DYNAMIC_BYTECODE, 1, 2,
            RXVM_PROFILE_FRAME_REUSED, RXVM_PROFILE_CALL_SUCCESS,
            0, 1, 20, 0, 0);
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_DYNAMIC_NATIVE, 0, 1,
            RXVM_PROFILE_FRAME_NO_CHILD_NATIVE, RXVM_PROFILE_CALL_SUCCESS,
            0, 1, 30, 0, 0);
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_EXTERNAL_ROOT, 0, 1,
            RXVM_PROFILE_FRAME_FRESH, RXVM_PROFILE_CALL_SUCCESS,
            0, 1, 0, 0, 0);
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_SIGNAL_BYTECODE, 2, 1,
            RXVM_PROFILE_FRAME_FRESH, RXVM_PROFILE_CALL_SUCCESS,
            0, 1, 40, 0, 0);
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_SIGNAL_NATIVE, 0, 1,
            RXVM_PROFILE_FRAME_NO_CHILD_NATIVE, RXVM_PROFILE_CALL_SUCCESS,
            0, 1, 50, 0, 0);
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_DIRECT_NATIVE, SIZE_MAX, 0,
            RXVM_PROFILE_FRAME_NONE_FAILED, RXVM_PROFILE_CALL_UNRESOLVED,
            0, 1, 60, 0, 0);
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_DIRECT_BYTECODE, 0, 1,
            RXVM_PROFILE_FRAME_NONE_FAILED, RXVM_PROFILE_CALL_FRAME_FAILED,
            0, 1, 70, 0, 0);
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_DIRECT_BYTECODE, 0, -1,
            RXVM_PROFILE_FRAME_NONE_FAILED, RXVM_PROFILE_CALL_SUCCESS,
            0, 1, 80, 0, 0);
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_DIRECT_BYTECODE, SIZE_MAX, 0,
            RXVM_PROFILE_FRAME_NONE_FAILED, RXVM_PROFILE_CALL_UNRESOLVED,
            0, 1, 90, 0, 0);

    assert(state.call_path_totals[RXVM_PROFILE_CALL_DIRECT_BYTECODE] == 5);
    for (i = 0; i < RXVM_PROFILE_CALL_PATH_COUNT; i++)
        assert(state.call_path_totals[i] > 0);
    assert(state.callable_kind_totals[RXVM_PROFILE_CENSUS_PROCEDURE] == 5);
    assert(state.callable_kind_totals[RXVM_PROFILE_CENSUS_METHOD] == 1);
    assert(state.callable_kind_totals[RXVM_PROFILE_CENSUS_FACTORY] == 1);
    assert(state.callable_kind_totals[RXVM_PROFILE_CENSUS_NATIVE] == 3);
    assert(state.callable_kind_totals[RXVM_PROFILE_CENSUS_UNKNOWN] == 1);
    assert(state.frame_disposition_totals[RXVM_PROFILE_FRAME_FRESH] == 4);
    assert(state.frame_disposition_totals[RXVM_PROFILE_FRAME_REUSED] == 1);
    assert(state.frame_disposition_totals[
                   RXVM_PROFILE_FRAME_NO_CHILD_NATIVE] == 2);
    assert(state.frame_disposition_totals[RXVM_PROFILE_FRAME_NONE_FAILED] == 4);
    assert(state.call_outcome_totals[RXVM_PROFILE_CALL_SUCCESS] == 7);
    assert(state.call_outcome_totals[RXVM_PROFILE_CALL_UNRESOLVED] == 2);
    assert(state.call_outcome_totals[RXVM_PROFILE_CALL_FRAME_FAILED] == 1);
    assert(state.call_outcome_totals[RXVM_PROFILE_CALL_INVALID] == 1);
    assert(state.census_tracking_unavailable);

    for (i = 0; i < RXVM_PROFILE_RETURN_PLACEMENT_COUNT; i++)
        rxvm_profile_record_return_at(
                &state, (rxvm_profile_return_placement)i);
    for (i = 0; i < RXVM_PROFILE_RETURN_PLACEMENT_COUNT; i++)
        assert(state.return_placements[i] == 1);

    for (i = 0; i < RXVM_PROFILE_DYNAMIC_KIND_COUNT; i++) {
        size_t outcome;
        for (outcome = 0; outcome < RXVM_PROFILE_DYNAMIC_OUTCOME_COUNT;
             outcome++)
            rxvm_profile_record_dynamic_at(
                    &state, (rxvm_profile_dynamic_kind)i,
                    (rxvm_profile_dynamic_outcome)outcome);
    }
    for (i = 0; i < RXVM_PROFILE_DYNAMIC_KIND_COUNT; i++) {
        size_t outcome;
        for (outcome = 0; outcome < RXVM_PROFILE_DYNAMIC_OUTCOME_COUNT;
             outcome++)
            assert(state.dynamic_resolution[i][outcome] == 1);
    }

    rxvm_profile_record_signal_unwind_at(&state, 2, 1, 3, 0);
    rxvm_profile_record_signal_native_restore_at(&state, 1, 2, 0);
    assert(state.signal_unwind_events == 1);
    assert(state.signal_bytecode_frames_discarded == 2);
    assert(state.signal_argument_windows_restored == 1);
    assert(state.signal_argument_slots_restored == 3);
    assert(state.signal_native_windows_restored == 1);
    assert(state.signal_native_slots_restored == 2);
    assert(state.signal_restoration_failures == 0);
    free(state.call_rows);
}

static void test_call_census_overflow(void) {
    rxvm_profile_state state;
    rxvm_profile_procedure procedure;

    memset(&state, 0, sizeof(state));
    memset(&procedure, 0, sizeof(procedure));
    state.enabled = 1;
    state.procedures = &procedure;
    state.procedure_count = 1;
    state.procedure_capacity = 1;
    state.call_path_totals[RXVM_PROFILE_CALL_DIRECT_BYTECODE] = UINT64_MAX;
    rxvm_profile_record_call_at(
            &state, RXVM_PROFILE_CALL_DIRECT_BYTECODE, 0, 0,
            RXVM_PROFILE_FRAME_FRESH, RXVM_PROFILE_CALL_SUCCESS,
            0, 1, 1, 0, 0);
    assert(state.overflowed);
    assert(state.call_path_totals[RXVM_PROFILE_CALL_DIRECT_BYTECODE] ==
           UINT64_MAX);
    free(state.call_rows);
}

static void test_restoration_sequence_accounting(void) {
    rxvm_profile_state state;
    rxvm_profile_activation activation;
    rxvm_profile_call_row row;
    rxvm_profile_trace_record trace[3];
    size_t mapping[4] = {0, 3, 1, 2};
    size_t trace_indices[3];
    int frame;

    memset(&state, 0, sizeof(state));
    memset(&activation, 0, sizeof(activation));
    memset(&row, 0, sizeof(row));
    memset(trace, 0, sizeof(trace));
    state.enabled = 1;
    state.activations = &activation;
    state.activation_count = 1;
    state.activation_capacity = 1;
    state.call_rows = &row;
    state.call_row_count = 1;
    state.call_row_capacity = 1;
    activation.frame = &frame;
    activation.trace = trace;
    activation.trace_capacity = 3;
    activation.trace_count = 1;
    activation.restoration_mapping = mapping;
    activation.restoration_mapping_capacity = 4;
    activation.restoration_mapping_count = 4;
    activation.restoration_trace_indices = trace_indices;
    activation.restoration_trace_capacity = 3;
    activation.restoration_call_row = 0;
    activation.restoration_pending = 1;
    activation.restoration_ready = 1;
    trace[0].opcode = OP_SWAP_REG_REG;
    trace[1].opcode = OP_SWAP_REG_REG;
    trace[2].opcode = OP_SWAP_REG_REG;

    rxvm_profile_record_swap_at(&state, &frame, 1, 2);
    assert(state.normal_restoration_swaps == 0);
    assert(row.normal_restoration_swaps == 0);
    assert(activation.restoration_pending);

    activation.trace_count = 2;
    rxvm_profile_record_swap_at(&state, &frame, 2, 3);
    assert(state.normal_restoration_swaps == 2);
    assert(row.normal_restoration_swaps == 2);
    assert(!activation.restoration_pending);
    assert((trace[0].attribution & RXVM_PROFILE_ATTR_RESTORE_SWAP) != 0);
    assert((trace[1].attribution & RXVM_PROFILE_ATTR_RESTORE_SWAP) != 0);

    activation.trace_count = 3;
    rxvm_profile_record_swap_at(&state, &frame, 3, 1);
    assert(state.normal_restoration_swaps == 2);
    assert(row.normal_restoration_swaps == 2);
}

static void test_branch_site_accounting(void) {
    rxvm_profile_state state;
    size_t site;
    unsigned int pass;
    int opcode;

    memset(&state, 0, sizeof(state));
    state.active_opcode = OP_BLT_ID_REG_REG;
    rxvm_profile_record_branch_at(&state, 3, 80, RXVM_TRANSITION_BRANCH);
    assert(state.branch_row_count == 0);
    assert(!state.branch_row_index);
    state.enabled = 1;
    rxvm_profile_instruction_begin_at(
            &state, 3, 100, OP_BLT_ID_REG_REG, 0, 10);
    rxvm_profile_instruction_retire_at(
            &state, 3, 80, RXVM_TRANSITION_BRANCH, 20);
    rxvm_profile_instruction_begin_at(
            &state, 3, 100, OP_BLT_ID_REG_REG, 0, 30);
    rxvm_profile_instruction_retire_at(
            &state, 3, 104, RXVM_TRANSITION_SEQUENTIAL, 40);

    assert(state.branch_row_count == 1);
    assert(state.branch_rows[0].module_id == 3);
    assert(state.branch_rows[0].instruction_index == 100);
    assert(state.branch_rows[0].executions == 2);
    assert(state.branch_rows[0].taken == 1);
    assert(state.branch_rows[0].fallthrough == 1);
    assert(state.branch_rows[0].backward == 1);
    assert(state.branch_rows[0].cross_module == 0);

    /* Each instruction coordinate occurs in two modules with two opcodes.
     * Discover in source order, then revisit backwards after row/index growth. */
    for (site = 0; site < 512; site++) {
        state.active_module_id = 3 + site % 2;
        state.active_instruction_index = 100 + site / 4;
        state.active_opcode = site % 4 < 2 ? OP_BLT_ID_REG_REG : OP_BR_ID;
        rxvm_profile_record_branch_at(
                &state, state.active_module_id,
                state.active_instruction_index + 1,
                RXVM_TRANSITION_SEQUENTIAL);
    }
    for (pass = 0; pass < 3; pass++) {
        for (site = 512; site-- > 0;) {
            state.active_module_id = 3 + site % 2;
            state.active_instruction_index = 100 + site / 4;
            state.active_opcode = site % 4 < 2 ? OP_BLT_ID_REG_REG : OP_BR_ID;
            rxvm_profile_record_branch_at(
                    &state, state.active_module_id + (pass == 2),
                    state.active_instruction_index - 1,
                    pass ? RXVM_TRANSITION_BRANCH : RXVM_TRANSITION_SEQUENTIAL);
        }
    }
    assert(state.branch_row_count == 512);
    assert(state.branch_row_capacity >= 512);
    assert(state.branch_row_index_capacity > state.branch_row_count);
    for (site = 0; site < 512; site++) {
        const rxvm_profile_branch_row *row = &state.branch_rows[site];
        assert(row->module_id == 3 + site % 2);
        assert(row->instruction_index == 100 + site / 4);
        assert(row->opcode == (site % 4 < 2 ? OP_BLT_ID_REG_REG : OP_BR_ID));
        assert(row->executions == (site ? 4 : 6));
        assert(row->taken == (site ? 2 : 3));
        assert(row->fallthrough == (site ? 2 : 3));
        assert(row->backward == (site ? 1 : 2));
        assert(row->cross_module == 1);
    }
    assert(!state.branch_tracking_unavailable);
    assert(!state.overflowed);
    assert(state.invalid_events == 0);

    /* Direct flow lookup preserves the canonical effects classification,
     * including reserved catalogue entries and both invalid boundaries. */
    for (opcode = -1; opcode <= OP_MAX_INSTRUCTIONS; opcode++) {
        RxOpEffects effects = rxop_effects(opcode);
        size_t previous = state.branch_row_count;
        int branch = effects.flow == FLOW_JUMP || effects.flow == FLOW_COND;
        state.active_module_id = 5;
        state.active_instruction_index = 200;
        state.active_opcode = opcode;
        rxvm_profile_record_branch_at(&state, 5, 201, RXVM_TRANSITION_SEQUENTIAL);
        assert(state.branch_row_count == previous + (size_t)branch);
    }

    /* Partial reporting does not stop updates to already recorded sites. */
    state.branch_tracking_unavailable = 1;
    state.active_module_id = 3;
    state.active_instruction_index = 100;
    state.active_opcode = OP_BLT_ID_REG_REG;
    rxvm_profile_record_branch_at(&state, 3, 101, RXVM_TRANSITION_SEQUENTIAL);
    assert(state.branch_rows[0].executions == 7);
    assert(state.branch_tracking_unavailable);
    rxvm_profile_destroy(&state);
    assert(!state.branch_rows && !state.branch_row_index);
    assert(state.branch_row_count == 0);
    assert(state.branch_row_capacity == 0);
    assert(state.branch_row_index_capacity == 0);
    rxvm_profile_begin(&state, 0, NULL);
    rxvm_profile_record_branch_at(&state, 3, 80, RXVM_TRANSITION_BRANCH);
    assert(!state.branch_rows && !state.branch_row_index);
    assert(!state.branch_tracking_unavailable);
    rxvm_profile_destroy(&state);
}

int main(void) {
    rxvm_profile_state state;
    rxvm_profile_procedure procedures[2];
    rxvm_profile_activation activations[4];
    int root_frame;

    memset(&state, 0, sizeof(state));
    memset(procedures, 0, sizeof(procedures));
    memset(activations, 0, sizeof(activations));
    state.enabled = 1;
    state.current_transition = RXVM_TRANSITION_SEQUENTIAL;
    state.procedures = procedures;
    state.procedure_count = 2;
    state.procedure_capacity = 2;
    state.activations = activations;
    state.activation_capacity = 4;

    rxvm_profile_frame_activate_at(&state, &root_frame, 0,
                                   RXVM_TRANSITION_EXTERNAL_ENTRY, 5);
    rxvm_profile_instruction_begin_at(&state, 1, 10, OP_LOAD_REG_INT, 1, 10);
    rxvm_profile_instruction_retire_at(&state, 1, 30, RXVM_TRANSITION_SEQUENTIAL, 30);
    rxvm_profile_interrupt_poll(&state);

    rxvm_profile_instruction_begin_at(&state, 1, 40, OP_COPY_REG_REG, 0, 40);
    rxvm_profile_instruction_retire_at(&state, 1, 70, RXVM_TRANSITION_CALL, 70);
    rxvm_profile_interrupt_poll(&state);

    rxvm_profile_instruction_begin_at(&state, 1, 90, OP_RET, 0, 90);
    rxvm_profile_instruction_terminal_at(&state, 100);

    rxvm_profile_instruction_begin_at(&state, 1, 110, OP_LOAD_REG_INT, 1, 110);
    rxvm_profile_instruction_retire_at(&state, 1, 120, RXVM_TRANSITION_SEQUENTIAL, 120);
    rxvm_profile_interrupt_poll(&state);
    rxvm_profile_interrupt_scan_begin_at(&state, 121);
    rxvm_profile_interrupt_select_at(&state, RXSIGNAL_ERROR, 126);
    rxvm_profile_interrupt_entry(&state, RXSIGNAL_ERROR);
    rxvm_profile_instruction_begin_at(&state, 1, 140, OP_COPY_REG_REG, 1, 140);
    rxvm_profile_instruction_retire_at(&state, 1, 150, RXVM_TRANSITION_INTERRUPT_RESUME, 150);
    rxvm_profile_interrupt_poll(&state);
    rxvm_profile_interrupt_resume_at(&state, RXSIGNAL_ERROR, 152);
    rxvm_profile_instruction_begin_at(&state, 1, 160, OP_RET, 0, 160);
    rxvm_profile_instruction_terminal_at(&state, 170);

    rxvm_profile_instruction_begin_at(&state, 1, 180, OP_LOAD_REG_INT, 1, 180);
    rxvm_profile_instruction_retire_at(&state, 1, 190, RXVM_TRANSITION_SEQUENTIAL, 190);
    rxvm_profile_interrupt_poll(&state);
    rxvm_profile_interrupt_scan_begin_at(&state, 191);
    rxvm_profile_interrupt_select_at(&state, RXSIGNAL_OTHER, 196);
    rxvm_profile_interrupt_entry(&state, RXSIGNAL_OTHER);
    rxvm_profile_interrupt_terminal_at(&state, RXSIGNAL_OTHER, 205);

    rxvm_profile_native_begin_at(&state, 1, 210);
    rxvm_profile_native_end_at(&state, 250);

    assert(state.instructions[OP_LOAD_REG_INT].count == 3);
    assert(state.instructions[OP_LOAD_REG_INT].total_ns == 40);
    assert(state.instructions[OP_COPY_REG_REG].count == 2);
    assert(state.instructions[OP_COPY_REG_REG].total_ns == 40);
    assert(state.instructions[OP_RET].count == 2);
    assert(state.instructions[OP_RET].total_ns == 20);
    assert(state.instruction_placements[OP_LOAD_REG_INT] ==
           RXVM_PROFILE_HANDLER_PLACEMENT_INLINE);
    assert(state.instruction_placements[OP_COPY_REG_REG] ==
           RXVM_PROFILE_HANDLER_PLACEMENT_MIXED);
    assert(state.instruction_placements[OP_RET] ==
           RXVM_PROFILE_HANDLER_PLACEMENT_OUTLINE);

    assert(state.transitions[RXVM_TRANSITION_EXTERNAL_ENTRY].count == 1);
    assert(state.transitions[RXVM_TRANSITION_EXTERNAL_ENTRY].total_ns == 5);
    assert(state.transitions[RXVM_TRANSITION_SEQUENTIAL].count == 1);
    assert(state.transitions[RXVM_TRANSITION_SEQUENTIAL].total_ns == 10);
    assert(state.transitions[RXVM_TRANSITION_CALL].count == 1);
    assert(state.transitions[RXVM_TRANSITION_CALL].total_ns == 20);
    assert(state.transitions[RXVM_TRANSITION_INTERRUPT_ENTRY].count == 2);
    assert(state.transitions[RXVM_TRANSITION_INTERRUPT_ENTRY].total_ns == 35);
    assert(state.transitions[RXVM_TRANSITION_INTERRUPT_RESUME].count == 1);
    assert(state.transitions[RXVM_TRANSITION_INTERRUPT_RESUME].total_ns == 10);
    assert(state.transitions[RXVM_TRANSITION_TERMINAL].count == 2);

    assert(state.interrupt_polls == 5);
    assert(state.interrupt_scans.count == 2);
    assert(state.interrupt_scans.total_ns == 10);
    assert(state.interrupts[RXSIGNAL_ERROR].selected == 1);
    assert(state.interrupts[RXSIGNAL_ERROR].entries == 1);
    assert(state.interrupts[RXSIGNAL_ERROR].resumes == 1);
    assert(state.interrupts[RXSIGNAL_ERROR].mechanics.count == 1);
    assert(state.interrupts[RXSIGNAL_ERROR].mechanics.total_ns == 14);
    assert(state.interrupts[RXSIGNAL_OTHER].selected == 1);
    assert(state.interrupts[RXSIGNAL_OTHER].entries == 1);
    assert(state.interrupts[RXSIGNAL_OTHER].terminals == 1);
    assert(state.interrupts[RXSIGNAL_OTHER].mechanics.count == 1);
    assert(state.interrupts[RXSIGNAL_OTHER].mechanics.total_ns == 9);
    assert(procedures[0].calls == 1);
    assert(procedures[0].completed == 1);
    assert(procedures[0].unwound == 0);
    assert(procedures[0].entry_overhead.total_ns == 5);
    assert(procedures[0].inclusive_body.total_ns == 80);
    assert(procedures[0].self.total_ns == 30);
    assert(procedures[0].native_child.total_ns == 0);
    assert(procedures[0].exit_overhead.total_ns == 10);
    assert(procedures[0].elapsed.total_ns == 95);
    assert(procedures[1].calls == 1);
    assert(procedures[1].completed == 1);
    assert(procedures[1].native_total.count == 1);
    assert(procedures[1].native_total.total_ns == 40);
    assert(procedures[1].elapsed.total_ns == 40);
    assert(state.invalid_events == 0);
    assert(!state.overflowed);

    test_balanced_procedure_accounting();
    test_unwound_procedure_accounting();
    test_allocation_and_frame_accounting();
    test_call_census_accounting();
    test_call_census_overflow();
    test_restoration_sequence_accounting();
    test_branch_site_accounting();
    test_value_census_reinitialization();
    test_reference_cleanup_accounting();

    return 0;
}
