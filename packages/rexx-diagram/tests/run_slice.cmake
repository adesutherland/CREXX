# cREXX License (MIT). Isolated four-tool consumer for the optional package.
foreach(required TOOLS PROVIDER SOURCE_ROOT OUTPUT_ROOT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "Missing ${required}")
    endif()
endforeach()
if(NOT DEFINED MODE)
    set(MODE all)
endif()
# As with the install imports, rxc indexes the whole directory. An older
# consumer's service_shapes or uml_objects must not poison a different SDK.
file(READ "${TOOLS}/library.rxbin" image_format LIMIT 8 HEX)
set(imports "${OUTPUT_ROOT}/imports-${image_format}")
file(MAKE_DIRECTORY "${imports}")
# Placed drawings must replay against the same font directories and backend
# used by the public launcher, including in the independent Parcel consumer.
configure_file("${SOURCE_ROOT}/cmake/diagram-alpha-fonts.conf" "${OUTPUT_ROOT}/fonts.conf" COPYONLY)
file(COPY "${SOURCE_ROOT}/fonts/plex/" DESTINATION "${OUTPUT_ROOT}/fonts" FILES_MATCHING PATTERN "*.ttf")
set(ENV{FONTCONFIG_FILE} "${OUTPUT_ROOT}/fonts.conf")
set(ENV{PANGOCAIRO_BACKEND} fontconfig)
foreach(library library classlib rxfnsg rxcexits)
    if(NOT EXISTS "${TOOLS}/${library}.rxbin")
        message(FATAL_ERROR "Missing prepared library: ${TOOLS}/${library}.rxbin")
    endif()
    configure_file("${TOOLS}/${library}.rxbin" "${imports}/${library}.rxbin" COPYONLY)
endforeach()
configure_file("${PROVIDER}" "${imports}/rxdiagram.rxplugin" COPYONLY)
get_filename_component(provider_directory "${PROVIDER}" DIRECTORY)
if(NOT MODE STREQUAL "example")
    if(NOT DEFINED MODULE_DIR)
        message(FATAL_ERROR "Set MODULE_DIR to the prepared diagram import directory")
    endif()
    foreach(module rxfnsl diagram_shapes diagram_drawing diagram_grammar diagram_syntax diagram_chart diagram_text diagram_sequence
            diagram_positioners diagram_behavior_shapes diagram_lanes diagram_uml_structure diagram_uml_behavior
            diagram_org diagram_gantt diagram_strategy diagram_archimate diagram_business diagram_c4
            diagram_v2_grammar diagram_v2_schema diagram_v2_syntax diagram_v2_conversion diagram_model)
        set(${module} "${imports}/${module}")
        configure_file("${MODULE_DIR}/${module}.rxbin" "${${module}}.rxbin" COPYONLY)
    endforeach()
    set(diagram_source_libraries "${diagram_shapes}" "${diagram_chart}" "${diagram_text}" "${diagram_syntax}"
        "${diagram_grammar}" "${diagram_v2_grammar}" "${diagram_v2_schema}" "${diagram_v2_syntax}"
        "${diagram_v2_conversion}" "${rxfnsl}")
endif()

function(run label)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${OUTPUT_ROOT}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    if(NOT status STREQUAL "0" OR "${output}${errors}" MATCHES "FAIL:|PANIC:|ERROR:")
        message(FATAL_ERROR "${label} failed (${status})\n${output}${errors}")
    endif()
    if(NOT "${output}${errors}" STREQUAL "")
        message(STATUS "${label}: ${output}${errors}")
    endif()
    set(last_output "${output}" PARENT_SCOPE)
endfunction()

function(prepare_program name source)
    set(program "${OUTPUT_ROOT}/${name}")
    run("${name} compile" "${TOOLS}/rxc" --no-exe-import -i "${imports}"
        -o "${program}" "${source}")
    run("${name} assemble" "${TOOLS}/rxas" -o "${program}" "${program}")
    run("${name} link" "${TOOLS}/rxlink" -o "${program}-linked" "${program}"
        "${TOOLS}/library" "${TOOLS}/classlib" "${TOOLS}/rxfnsg" ${ARGN})
endfunction()

function(consumer name source artifact_directory marker)
    file(MAKE_DIRECTORY "${artifact_directory}")
    set(program "${OUTPUT_ROOT}/${name}")
    prepare_program("${name}" "${source}" ${ARGN})
    run("${name} execute" "${CMAKE_COMMAND}" -E env "CREXX_PROVIDER_PATH=${provider_directory}"
        "${TOOLS}/rxvm" "${program}-linked" -a "${artifact_directory}")
    if(NOT last_output MATCHES "${marker}")
        message(FATAL_ERROR "${name} did not report ${marker}")
    endif()
endfunction()

function(compile_module source)
    get_filename_component(module "${source}" NAME)
    set(target "${imports}/${module}")
    run("${module} compile" "${TOOLS}/rxc" --no-exe-import -i "${imports}"
        -o "${target}" "${SOURCE_ROOT}/${source}.crexx")
    run("${module} assemble" "${TOOLS}/rxas" -o "${target}" "${target}")
    set(${module} "${target}" PARENT_SCOPE)
endfunction()

if(MODE STREQUAL "all" OR MODE STREQUAL "example")
    consumer(layout_lab "${SOURCE_ROOT}/examples/rexx/layout_lab.crexx"
        "${OUTPUT_ROOT}/example" RXDIAGRAM_EXAMPLE_OK)
endif()
if(MODE MATCHES "^(all|parcel)$")
    set(parcel_dir "${OUTPUT_ROOT}/parcel")
    consumer(parcel_iterations "${SOURCE_ROOT}/examples/rexx/parcel_iterations.crexx" "${parcel_dir}"
        RXDIAGRAM_PARCEL_OK "${diagram_shapes}")
endif()
if(MODE STREQUAL "all" OR MODE STREQUAL "compare" OR MODE STREQUAL "authoring")
    set(authoring_dir "${OUTPUT_ROOT}/authoring")
    file(MAKE_DIRECTORY "${authoring_dir}")
    configure_file("${SOURCE_ROOT}/examples/service.diagram" "${authoring_dir}/service.diagram" COPYONLY)
    compile_module(examples/rexx/service_shapes)
    set(authoring_modules ${diagram_source_libraries} "${service_shapes}")
    consumer(service_authoring "${SOURCE_ROOT}/examples/rexx/service_authoring.crexx"
        "${authoring_dir}" RXDIAGRAM_AUTHORING_OK ${authoring_modules})
    consumer(retained_drawing "${SOURCE_ROOT}/tests/retained_drawing.crexx"
        "${authoring_dir}" RXDIAGRAM_RETAINED_DRAWING_OK ${authoring_modules} "${diagram_drawing}")
endif()
if(MODE STREQUAL "all" OR MODE STREQUAL "uml")
    set(uml_dir "${OUTPUT_ROOT}/uml")
    file(MAKE_DIRECTORY "${uml_dir}")
    foreach(fixture service.objects service.sequence)
        configure_file("${SOURCE_ROOT}/examples/${fixture}" "${uml_dir}/${fixture}" COPYONLY)
    endforeach()
    compile_module(examples/rexx/uml_objects)
    consumer(object_example "${SOURCE_ROOT}/examples/rexx/object_example.crexx" "${uml_dir}"
        RXDIAGRAM_OBJECTS_OK ${diagram_source_libraries} "${uml_objects}")
    consumer(sequence_example "${SOURCE_ROOT}/examples/rexx/sequence_example.crexx" "${uml_dir}"
        RXDIAGRAM_SEQUENCE_OK ${diagram_source_libraries} "${diagram_sequence}")
endif()
if(MODE STREQUAL "all")
    consumer(reading_profiles "${SOURCE_ROOT}/examples/rexx/reading_profiles.crexx"
        "${OUTPUT_ROOT}/profiles" RXDIAGRAM_READING_PROFILES_OK)
    prepare_program(strategy_extension "${SOURCE_ROOT}/tests/strategy_extension.crexx"
        ${diagram_source_libraries} "${diagram_strategy}")
    run("Rexx-defined strategy template" "${CMAKE_COMMAND}" -E env "CREXX_PROVIDER_PATH=${provider_directory}"
        "${TOOLS}/rxvm" "${OUTPUT_ROOT}/strategy_extension-linked" -a "${SOURCE_ROOT}/tests/strategy-extension.diagram")
    if(NOT last_output MATCHES "RXDIAGRAM_STRATEGY_EXTENSION_OK")
        message(FATAL_ERROR "Rexx strategy extension did not finish")
    endif()
    consumer(uml_contracts "${SOURCE_ROOT}/tests/uml_contracts.crexx" "${uml_dir}" RXDIAGRAM_UML_CONTRACTS_OK)
    consumer(diagram_slice "${SOURCE_ROOT}/tests/diagram_slice.crexx"
        "${OUTPUT_ROOT}/checks" RXDIAGRAM_SLICE_OK)
    consumer(node_ports "${SOURCE_ROOT}/tests/node_ports.crexx"
        "${OUTPUT_ROOT}/positioning" RXDIAGRAM_NODE_PORTS_OK)
    consumer(authoring_errors "${SOURCE_ROOT}/tests/authoring_errors.crexx"
        "${authoring_dir}" RXDIAGRAM_AUTHORING_ERRORS_OK ${authoring_modules})
    file(REMOVE "${authoring_dir}/reader-test.diagram")
endif()
if(MODE STREQUAL "all" OR MODE STREQUAL "compare")
    consumer(compare_positioners "${SOURCE_ROOT}/examples/rexx/compare_positioners.crexx"
        "${OUTPUT_ROOT}/compare" RXDIAGRAM_COMPARE_OK "${diagram_positioners}")
    consumer(controlled_layout "${SOURCE_ROOT}/examples/rexx/controlled_layout.crexx"
        "${OUTPUT_ROOT}/compare" RXDIAGRAM_CONTROLLED_OK)
    set(score_dir "${OUTPUT_ROOT}/scorecard")
    consumer(service_score_profile "${SOURCE_ROOT}/examples/rexx/service_score_profile.crexx"
        "${score_dir}" RXDIAGRAM_SERVICE_PROFILE_OK)
    configure_file("${SOURCE_ROOT}/examples/connector-styles.html"
        "${OUTPUT_ROOT}/compare/connector-styles.html" COPYONLY)
    if(MODE STREQUAL "all")
        consumer(positioning_slice "${SOURCE_ROOT}/tests/positioning_slice.crexx"
            "${OUTPUT_ROOT}/positioning" RXDIAGRAM_POSITIONING_OK "${diagram_positioners}")
        consumer(frame_ports "${SOURCE_ROOT}/tests/frame_ports.crexx"
            "${OUTPUT_ROOT}/positioning" RXDIAGRAM_FRAME_PORTS_OK)
        consumer(compound_layout "${SOURCE_ROOT}/tests/compound_layout.crexx"
            "${OUTPUT_ROOT}/positioning" RXDIAGRAM_COMPOUND_OK "${diagram_positioners}")
        consumer(constraint_refinement "${SOURCE_ROOT}/tests/constraint_refinement.crexx"
            "${OUTPUT_ROOT}/positioning" RXDIAGRAM_CONSTRAINT_REFINEMENT_OK)
    endif()
endif()
if(NOT MODE MATCHES "^(example|all|compare|authoring|uml|parcel)$")
    message(FATAL_ERROR "Unknown diagram consumer mode ${MODE}")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/check_layout_examples.cmake")
