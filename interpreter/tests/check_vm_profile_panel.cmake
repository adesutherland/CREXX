# Keep workflow and exact byte expectations independent of the profiler.
file(MAKE_DIRECTORY "${WORK}")
execute_process(COMMAND "${AS}" -n -o "${WORK}/panel" "${SOURCE}"
    RESULT_VARIABLE assemble_result OUTPUT_VARIABLE assemble_output ERROR_VARIABLE assemble_error)
if(NOT assemble_result EQUAL 0)
    message(FATAL_ERROR "Profile panel fixture assembly failed\n${assemble_output}${assemble_error}")
endif()

set(input "${WORK}/panel.rxbin")
set(selected "--profile-select=profile_panel.main,profile_panel.worker")
foreach(replay RANGE 1 2)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=CREXX_PROFILE_LOOP
        "${VM}" --profile=panel "${selected}" "--profile-output=${WORK}/panel-${replay}.csv" "${input}"
        RESULT_VARIABLE run_result OUTPUT_VARIABLE run_output ERROR_VARIABLE run_error)
    if(NOT run_result EQUAL 0 OR run_output OR run_error)
        message(FATAL_ERROR "Profile panel changed fixture behavior (${run_result})\n${run_output}${run_error}")
    endif()
endforeach()

file(READ "${WORK}/panel-1.csv" report)
file(READ "${WORK}/panel-2.csv" replay_report)
if(NOT report STREQUAL replay_report)
    message(FATAL_ERROR "Selected count profiles differ across replay")
endif()

function(require_panel_row expression)
    if(NOT report MATCHES "${expression}")
        message(FATAL_ERROR "Missing selected profile row matching ${expression}")
    endif()
endfunction()

# 15 main instructions, 11 worker instructions, one incoming pointer link.
require_panel_row("panel_run,\"unattributed\",exclusive_instructions,0,26,")
require_panel_row("panel_procedure,\"profile_panel.worker\",exclusive_instructions,0,11,")
require_panel_row("panel_procedure,\"profile_panel.worker\",argument_pointer_bindings,0,1,")
require_panel_row("panel_return,\"profile_panel.worker\",ret_reg_copy,3,1,")
require_panel_row("panel_depth,\"profile_panel.worker\",entry_depth_bit_length,2,1,")
require_panel_row("panel_sample,\"profile_panel.worker\",sampled_max_exclusive_work,0,1,")
require_panel_row("panel_edge,\"profile_panel.main\",transfers,0,1,")
require_panel_row("panel_staged_call,\"profile_panel.main\",staged_argument_copy_actual_bytes,0,2,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.worker\",result_copy_actual_bytes,0,2,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.worker\",binary_zero_fill_actual_bytes,0,2,[^\n]*,71,0,0,complete")
require_panel_row("panel_procedure,\"profile_panel.worker\",binary_move_actual_bytes,0,1,[^\n]*,2,0,0,complete")
require_panel_row("panel_procedure,\"profile_panel.worker\",value_move_logical_flat_bytes,0,1,[^\n]*,13,0,0,complete")
require_panel_row("panel_procedure,\"profile_panel.worker\",value_move_actual_bytes,0,1,[^\n]*,[1-9][0-9]*,0,0,complete")
require_panel_row("panel_procedure,\"profile_panel.worker\",binary_backing_reuse,0,2,[^\n]*,16,0,0,complete")
require_panel_row("panel_procedure,\"profile_panel.worker\",binary_backing_relocation_actual_bytes,0,1,[^\n]*,4,0,0,complete")
require_panel_row("panel_procedure,\"profile_panel.worker\",frame_release,0,1,[^\n]*,complete")

execute_process(COMMAND "${VM}" --profile=panel --profile-select=profile_panel.missing
    "--profile-output=${WORK}/invalid.csv" "${input}"
    RESULT_VARIABLE invalid_result OUTPUT_VARIABLE invalid_output ERROR_VARIABLE invalid_error)
if(invalid_result EQUAL 0 OR invalid_output OR NOT invalid_error MATCHES "unresolved bytecode callables")
    message(FATAL_ERROR "Invalid profile selector was accepted")
endif()

execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=CREXX_PROFILE_LOOP
    "${VM}" --profile=panel --profile-select=profile_panel.main,profile_panel.fault
    "--profile-output=${WORK}/fault.csv" "${input}" -a range
    RESULT_VARIABLE fault_result OUTPUT_VARIABLE fault_output ERROR_VARIABLE fault_error)
if(NOT fault_result EQUAL 8 OR NOT fault_error MATCHES "OUT_OF_RANGE")
    message(FATAL_ERROR "Bad binary range changed result under profiling (${fault_result})")
endif()
file(READ "${WORK}/fault.csv" report)
require_panel_row("panel_procedure,\"profile_panel.fault\",calls,2,1,[^\n]*,0,1,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.fault\",frame_release,0,1,")
if(report MATCHES "panel_procedure,\"profile_panel.fault\",binary_move_actual_bytes")
    message(FATAL_ERROR "Failed binary move was counted as a successful transfer")
endif()

get_filename_component(source_dir "${SOURCE}" DIRECTORY)
execute_process(COMMAND "${AS}" -n -o "${WORK}/duplicate" "${source_dir}/profile_panel_duplicate.rxas"
    RESULT_VARIABLE duplicate_result OUTPUT_VARIABLE duplicate_output ERROR_VARIABLE duplicate_error)
if(NOT duplicate_result EQUAL 0)
    message(FATAL_ERROR "Profile panel duplicate binding fixture assembly failed\n${duplicate_output}${duplicate_error}")
endif()

execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=CREXX_PROFILE_LOOP
    "${VM}" --profile=panel --profile-select=profile_panel.main,profile_panel.recur,profile_panel.leaf
    "--profile-output=${WORK}/recursion.csv" "${input}" "${WORK}/duplicate.rxbin" -a recursion
    RESULT_VARIABLE recursion_result OUTPUT_VARIABLE recursion_output ERROR_VARIABLE recursion_error)
if(NOT recursion_result EQUAL 0 OR recursion_output OR recursion_error)
    message(FATAL_ERROR "Profile panel changed recursion fixture behavior (${recursion_result})\n${recursion_output}${recursion_error}")
endif()
file(READ "${WORK}/recursion.csv" report)
# The first call unwinds. The next call nests three instances. A signal
# branch in main and eight serial leaf calls never re-enter their own frames.
require_panel_row("panel_procedure,\"profile_panel.recur\",calls,4,4,[^\n]*,3,1,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.recur\",recursive_entries,0,2,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.recur\",max_simultaneous_activations,0,3,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.main\",recursive_entries,0,0,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.main\",max_simultaneous_activations,0,1,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.leaf\",calls,2,8,[^\n]*,8,0,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.leaf\",recursive_entries,0,0,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.leaf\",max_simultaneous_activations,0,1,[^\n]*,complete")
# A second loaded body with identical callable metadata remains uncalled.
require_panel_row("panel_procedure,\"profile_panel.leaf\",calls,0,0,[^\n]*,0,0,[^\n]*,complete")
require_panel_row("panel_procedure,\"profile_panel.leaf\",max_simultaneous_activations,0,0,[^\n]*,complete")

file(REMOVE "${input}" "${WORK}/duplicate.rxbin" "${WORK}/panel-1.csv" "${WORK}/panel-2.csv"
            "${WORK}/fault.csv" "${WORK}/invalid.csv" "${WORK}/recursion.csv")
