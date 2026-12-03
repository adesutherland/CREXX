if(NOT DEFINED OPT_IMAGE OR NOT DEFINED NOOPT_IMAGE OR
   NOT DEFINED OPT_BINARY OR NOT DEFINED RXDAS)
    message(FATAL_ERROR
            "OPT_IMAGE, NOOPT_IMAGE, OPT_BINARY and RXDAS are required")
endif()

file(READ "${OPT_IMAGE}" opt_rxas)
file(READ "${NOOPT_IMAGE}" noopt_rxas)

foreach(accessor IN ITEMS
        "scalarintbox\\.read\\(\\)"
        "scalarintbox\\.write\\(\\)"
        "scalarfloatbox\\.read\\(\\)"
        "scalarfloatbox\\.write\\(\\)")
    if(opt_rxas MATCHES "call[0-9]* [^\n]*${accessor}")
        message(FATAL_ERROR
                "Optimized POSTPERF-04 image retains exact scalar accessor ${accessor}")
    endif()
    if(NOT noopt_rxas MATCHES "call[0-9]* [^\n]*${accessor}")
        message(FATAL_ERROR
                "No-opt POSTPERF-04 control does not retain scalar accessor ${accessor}")
    endif()
endforeach()

get_filename_component(opt_binary_directory "${OPT_BINARY}" DIRECTORY)
set(opt_disassembly "${opt_binary_directory}/postperf04_scalar_access_compare_opt.dis.rxas")
execute_process(
        COMMAND "${RXDAS}" -o "${opt_disassembly}" "${OPT_BINARY}"
        RESULT_VARIABLE rxdas_rc
        OUTPUT_VARIABLE rxdas_out
        ERROR_VARIABLE rxdas_err
)
if(NOT rxdas_rc EQUAL 0)
    message(FATAL_ERROR
            "POSTPERF-04 optimized disassembly failed\n"
            "stdout:\n${rxdas_out}\nstderr:\n${rxdas_err}")
endif()
file(READ "${opt_disassembly}" opt_rxbin_rxas)
string(FIND "${opt_rxbin_rxas}" "\nmain()" main_start)
string(FIND "${opt_rxbin_rxas}" "\nelapsedus()" main_end)
if(main_start LESS 0 OR main_end LESS 0 OR main_end LESS_EQUAL main_start)
    message(FATAL_ERROR
            "Could not isolate main() in optimized POSTPERF-04 disassembly")
endif()
math(EXPR main_length "${main_end} - ${main_start}")
string(SUBSTRING "${opt_rxbin_rxas}" ${main_start} ${main_length} main_rxas)
# Publicly callable main inherits signal policy. A resumed handler can mutate
# even an otherwise private receiver through METALINKPREG. Only these final
# validation reads therefore retain required guards; the measured loops must
# remain guard-free. The signal-contract runtime separately exercises both the
# inherited-handler negative and an exact no-resume zero-guard positive.
set(unexpected_guard_rxas "${main_rxas}")
foreach(receiver IN ITEMS int_box float_box)
    if(receiver STREQUAL "int_box")
        set(receiver_type scalarintbox)
        set(validation_text "if int_direct_value <> dimension [|] int_box[.]read[(][)] <> dimension then")
    else()
        set(receiver_type scalarfloatbox)
        set(validation_text "if float_direct_value <> dimension [|] float_box[.]read[(][)] <> dimension then")
    endif()
    string(REGEX MATCHALL
            "\n[ \t]*[.]meta \"postperf04_scalar_access_compare[.]main[.]${receiver}\"=\"b\" \"[.]${receiver_type}\" r[0-9]+"
            receiver_metadata "${main_rxas}")
    list(LENGTH receiver_metadata receiver_metadata_count)
    if(NOT receiver_metadata_count EQUAL 1)
        message(FATAL_ERROR "POSTPERF-04 requires one owning declaration for ${receiver}")
    endif()
    string(REGEX MATCH "r[0-9]+$" receiver_register "${receiver_metadata}")
    string(REGEX MATCHALL
            "\n[ \t]*[.]srcstep [0-9]+ [0-9]+ 33 \"postperf04_scalar_access_compare[.]crexx\" [0-9]+ [0-9]+ [0-9]+ \"${validation_text}\"[^\n]*\n"
            validation_markers "${main_rxas}")
    list(LENGTH validation_markers validation_marker_count)
    if(NOT validation_marker_count EQUAL 1)
        message(FATAL_ERROR "POSTPERF-04 requires the exact validation read span for ${receiver}")
    endif()
    string(FIND "${main_rxas}" "${validation_markers}" validation_start)
    string(LENGTH "${validation_markers}" validation_marker_length)
    math(EXPR validation_body_start "${validation_start} + ${validation_marker_length}")
    string(SUBSTRING "${main_rxas}" ${validation_body_start} -1 validation_tail)
    string(REGEX MATCH
            "^([ \t]*[.](srcstep|traceevent)[^\n]*\n)*[ \t]*assertinitialized[ \t]+${receiver_register}([ \t]+[*][^\n]*)?\n"
            guarded_validation_entry "${validation_tail}")
    if(guarded_validation_entry STREQUAL "")
        message(FATAL_ERROR "POSTPERF-04 validation read must guard its exact ${receiver} receiver")
    endif()
    string(REPLACE "${validation_markers}${guarded_validation_entry}" ""
            unexpected_guard_rxas "${unexpected_guard_rxas}")
endforeach()
string(REGEX MATCHALL "(^|\n)[ \t]*([^ \t\n]+:[ \t]*)?assertinitialized[ \t]+"
        unexpected_initialization_guards "${unexpected_guard_rxas}")
list(LENGTH unexpected_initialization_guards unexpected_initialization_guard_count)
if(NOT unexpected_initialization_guard_count EQUAL 0)
    message(FATAL_ERROR
            "Optimized POSTPERF-04 main() retains ${unexpected_initialization_guard_count} initialization guards outside its exact final validation reads")
endif()

foreach(control IN ITEMS
        "packedi64probe\\.read\\(\\)"
        "packedi64probe\\.write\\(\\)"
        "packedf32probe\\.read\\(\\)"
        "packedf32probe\\.write\\(\\)")
    if(NOT opt_rxas MATCHES "call[0-9]* [^\n]*${control}")
        message(FATAL_ERROR
                "Optimized POSTPERF-04 image unexpectedly rewrote packed control ${control}")
    endif()
endforeach()
