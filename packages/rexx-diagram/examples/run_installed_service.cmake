# cREXX License (MIT). Consume the installed Service example with owning tools.
cmake_minimum_required(VERSION 3.20)
foreach(required TOOLS OUTPUT_ROOT)
    if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
        message(FATAL_ERROR "Set ${required} for the installed Service example")
    endif()
endforeach()
get_filename_component(tools "${TOOLS}" ABSOLUTE)
get_filename_component(output_root "${OUTPUT_ROOT}" ABSOLUTE)
get_filename_component(prefix "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
set(providers "${prefix}/bin/providers")
set(imports "${output_root}/imports")

# Admit only the matching core metadata and the installed diagram inputs.
file(MAKE_DIRECTORY "${imports}")
foreach(module library classlib rxfnsg rxfnsl rxcexits)
    configure_file("${tools}/${module}.rxbin" "${imports}/${module}.rxbin" COPYONLY)
endforeach()
foreach(module diagram_shapes diagram_chart diagram_text diagram_syntax diagram_grammar
        diagram_v2_grammar diagram_v2_schema diagram_v2_syntax diagram_v2_conversion)
    configure_file("${prefix}/bin/${module}.rxbin" "${imports}/${module}.rxbin" COPYONLY)
endforeach()
configure_file("${providers}/rxdiagram.rxplugin" "${imports}/rxdiagram.rxplugin" COPYONLY)
configure_file("${CMAKE_CURRENT_LIST_DIR}/service.diagram" "${output_root}/service.diagram" COPYONLY)

function(run label)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${output_root}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    if(NOT status STREQUAL "0" OR "${output}${errors}" MATCHES "FAIL:|PANIC:|ERROR:")
        message(FATAL_ERROR "${label} failed (${status})\n${output}${errors}")
    endif()
    if(NOT "${output}${errors}" STREQUAL "")
        message(STATUS "${label}: ${output}${errors}")
    endif()
    set(last_output "${output}" PARENT_SCOPE)
endfunction()

function(compile source stem)
    run("${source} compile" "${tools}/rxc" --no-exe-import -i "${imports}"
        -o "${stem}" "${CMAKE_CURRENT_LIST_DIR}/${source}.crexx")
    run("${source} assemble" "${tools}/rxas" -o "${stem}" "${stem}")
endfunction()

set(program "${output_root}/service_authoring")
compile(service_shapes "${imports}/service_shapes")
compile(service_authoring "${program}")
run("Service link" "${tools}/rxlink" -o "${program}-linked" "${program}"
    "${imports}/library" "${imports}/classlib" "${imports}/rxfnsg" "${imports}/rxfnsl"
    "${imports}/diagram_shapes" "${imports}/diagram_chart" "${imports}/diagram_text" "${imports}/diagram_syntax"
    "${imports}/diagram_grammar" "${imports}/diagram_v2_grammar" "${imports}/diagram_v2_schema"
    "${imports}/diagram_v2_syntax" "${imports}/diagram_v2_conversion" "${imports}/service_shapes")
run("Service run" "${CMAKE_COMMAND}" -E env --unset=CREXX_PROVIDER_PATH
    "${tools}/rxvm" --provider-path "${providers}" "${program}-linked" -a "${output_root}")
if(NOT last_output MATCHES "RXDIAGRAM_AUTHORING_OK")
    message(FATAL_ERROR "Service example did not report RXDIAGRAM_AUTHORING_OK")
endif()
foreach(stem service-shared service-daylight service-midnight)
    foreach(extension svg json)
        set(artifact "${output_root}/${stem}.${extension}")
        file(SIZE "${artifact}" size)
        if(size EQUAL 0)
            message(FATAL_ERROR "Empty Service artifact ${artifact}")
        endif()
    endforeach()
endforeach()
