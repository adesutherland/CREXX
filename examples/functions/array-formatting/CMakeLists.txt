cmake_minimum_required(VERSION 3.24)

set(_array_formatting_import_root "${CMAKE_CURRENT_BINARY_DIR}/imports/base")
crexx_add_import_root(example_array_formatting_imports
        DIRECTORY "${_array_formatting_import_root}"
        OUTPUT_VARIABLE _array_formatting_import_files
        FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
        DEPENDS library)
set(_array_formatting_modules)
foreach(_selector IN ITEMS arraydump arrayformat)
    set(_module "${CMAKE_CURRENT_BINARY_DIR}/${_selector}.rxbin")
    crexx_add_tool_command(
            OUTPUT "${_module}"
            COMMAND $<TARGET_FILE:rxc> -x --no-exe-import -i "${_array_formatting_import_root}"
                    -o "${_selector}" "${CMAKE_CURRENT_SOURCE_DIR}/${_selector}.crexx"
            COMMAND $<TARGET_FILE:rxas> -o "${_selector}" "${_selector}"
            DEPENDS rxc rxas example_array_formatting_imports ${_array_formatting_import_files}
                    "${CMAKE_CURRENT_SOURCE_DIR}/${_selector}.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${_selector}.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            COMMENT "Building optimized ${_selector} function example")
    list(APPEND _array_formatting_modules "${_module}")
endforeach()

add_custom_command(
        OUTPUT "${CREXX_ARRAY_FORMATTING_MODULE}"
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CREXX_EXAMPLE_ARTIFACT_ROOT}/functions/array-formatting"
        COMMAND ${CMAKE_COMMAND} -E cat ${_array_formatting_modules}
                > "${CREXX_ARRAY_FORMATTING_MODULE}"
        DEPENDS ${_array_formatting_modules}
        COMMENT "Bundling array-formatting function example")

set(_array_formatting_program
    "${CMAKE_CURRENT_BINARY_DIR}/array_formatting_example.rxbin")
set(_array_formatting_program_import_root "${CMAKE_CURRENT_BINARY_DIR}/imports/program")
crexx_add_import_root(example_array_formatting_program_imports
        DIRECTORY "${_array_formatting_program_import_root}"
        OUTPUT_VARIABLE _array_formatting_program_import_files
        FILES "${CREXX_ARRAY_FORMATTING_MODULE}")
crexx_add_tool_command(
        OUTPUT "${_array_formatting_program}"
        COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
                -i "${_array_formatting_program_import_root}"
                -i "${_array_formatting_import_root}"
                -o array_formatting_example
                "${CMAKE_CURRENT_SOURCE_DIR}/array_formatting_example.crexx"
        COMMAND $<TARGET_FILE:rxas> -o array_formatting_example array_formatting_example
        DEPENDS rxc rxas example_array_formatting_imports ${_array_formatting_import_files}
                example_array_formatting_program_imports ${_array_formatting_program_import_files}
                "${CMAKE_CURRENT_SOURCE_DIR}/array_formatting_example.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/array_formatting_example.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Building optimized array-formatting example program")

add_custom_target(example_array_formatting_artifacts
        DEPENDS "${CREXX_ARRAY_FORMATTING_MODULE}" "${_array_formatting_program}")

if(BUILD_TESTING)
    add_test(
            NAME example_array_formatting
            COMMAND ${CMAKE_COMMAND}
                    -DRXVM=${CREXX_RXVM_EXECUTABLE}
                    -DPROGRAM=${_array_formatting_program}
                    -DMODULE1=${CREXX_ARRAY_FORMATTING_MODULE}
                    -DMODULE2=${CMAKE_BINARY_DIR}/bin/library.rxbin
                    -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/array_formatting_example.out
                    -P ${CMAKE_SOURCE_DIR}/examples/RunExample.cmake)
    set_property(TEST example_array_formatting APPEND PROPERTY LABELS examples smoke qa-applications)
endif()

install(FILES "${CREXX_ARRAY_FORMATTING_MODULE}"
        DESTINATION examples/functions/array-formatting)


crexx_register_test_prep_targets(
    TESTS example_array_formatting
    TARGETS example_array_formatting_artifacts rxvm)

crexx_finalize_directory_qa_tiers()

set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS example_array_formatting_artifacts)
