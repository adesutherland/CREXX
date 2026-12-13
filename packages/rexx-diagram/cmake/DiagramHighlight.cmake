# Optional parser endpoint. Only DSLSH's existing bytecode modules are consumed.
set(_highlight_dir "${CMAKE_CURRENT_BINARY_DIR}/highlight")
set(_highlight_imports "${_highlight_dir}/imports")
set(_highlight_source "${CMAKE_CURRENT_SOURCE_DIR}/examples/rexx/diagram_highlight.crexx")
set(_highlight_main "${_highlight_dir}/diagram_highlight-main")
set(_highlight_image "${_highlight_dir}/diagram_highlight.rxbin")
set(_highlight_modules)
foreach(module dslshmodel dslshwire dslshsession dslshstdio)
    set(_module_path "${REXX_DIAGRAM_DSLSH_MODULE_DIR}/${module}.rxbin")
    if(NOT EXISTS "${_module_path}")
        message(FATAL_ERROR "Missing ${_module_path}. Supply DSLSH's built dslsh_crexx_core modules.")
    endif()
    list(APPEND _highlight_modules "${_module_path}")
endforeach()
foreach(module library classlib rxfnsg rxfnsl)
    list(APPEND _highlight_modules "${REXX_DIAGRAM_TOOLS_DIR}/${module}.rxbin")
endforeach()
foreach(module diagram_grammar diagram_syntax diagram_v2_grammar diagram_v2_schema diagram_v2_syntax)
    list(APPEND _highlight_modules "${_diagram_imports}/${module}.rxbin")
endforeach()
set(_highlight_linker "${REXX_DIAGRAM_TOOLS_DIR}/rxlink${CMAKE_EXECUTABLE_SUFFIX}")
if(_diagram_core_targets)
    set(_highlight_linker "$<TARGET_FILE:rxlink>")
endif()
add_custom_command(OUTPUT "${_highlight_image}"
    BYPRODUCTS "${_highlight_main}.rxas" "${_highlight_main}.rxbin"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_highlight_imports}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_highlight_modules} "${_highlight_imports}"
    COMMAND "${_diagram_rxc}" -x --no-exe-import -i "${_highlight_imports}" -o "${_highlight_main}" "${_highlight_source}"
    COMMAND "${_diagram_rxas}" -o "${_highlight_main}" "${_highlight_main}"
    COMMAND "${_highlight_linker}" -o "${_highlight_dir}/linked" "${_highlight_main}.rxbin" ${_highlight_modules}
    COMMAND ${CMAKE_COMMAND} -E rename "${_highlight_dir}/linked.rxbin" "${_highlight_image}"
    DEPENDS "${_highlight_source}" ${_highlight_modules} ${_diagram_consumer_targets}
        "${_diagram_rxc}" "${_diagram_rxas}" "${_highlight_linker}"
    COMMENT "Building the diagram DSLSH parser endpoint"
    VERBATIM)
add_custom_target(rexx_diagram_highlight DEPENDS "${_highlight_image}")

if(REXX_DIAGRAM_DSLSH_PARSER_TESTER OR TARGET parser_tester)
    find_program(_highlight_bash NAMES bash REQUIRED)
    if(REXX_DIAGRAM_DSLSH_PARSER_TESTER)
        set(_highlight_tester "${REXX_DIAGRAM_DSLSH_PARSER_TESTER}")
    else()
        set(_highlight_tester "$<TARGET_FILE:parser_tester>")
    endif()
    add_custom_target(rexx_diagram_dslsh_check
        COMMAND "${_highlight_bash}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_dslsh.sh"
            "${_highlight_tester}" "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
        DEPENDS rexx_diagram_highlight rexx_diagram_tools "${_highlight_tester}" VERBATIM)
    if(BUILD_TESTING)
        add_test(NAME rexx_diagram_dslsh
            COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --target rexx_diagram_dslsh_check)
        set_tests_properties(rexx_diagram_dslsh PROPERTIES TIMEOUT 300 LABELS "diagram;dslsh;component"
            RESOURCE_LOCK diagram_slice_files)
    endif()
endif()
