cmake_minimum_required(VERSION 3.24)
if(CREXX_DISTRIBUTION_ROOT)
    set(CMAKE_INSTALL_DEFAULT_COMPONENT_NAME examples)
    get_property(_before_examples GLOBAL PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS)
endif()

set(CREXX_EXAMPLE_ARTIFACT_ROOT "${CMAKE_BINARY_DIR}/example-artifacts")
set(CREXX_ARRAY_FORMATTING_MODULE
    "${CREXX_EXAMPLE_ARTIFACT_ROOT}/functions/array-formatting/arrayformatdemo.rxbin")

# Only the opt-in application build runs examples with the verified host.
# Product and sanitizer tests must keep their own concrete VM and linker.
if(CREXX_EXAMPLE_HOST_TOOLS)
    set(CREXX_TEST_VM_TARGET crexx-host-${CREXX_DEFAULT_VM_TARGET})
    set(CREXX_TEST_LINKER_TARGET crexx-host-rxlink)
    if(NOT TARGET ${CREXX_TEST_VM_TARGET} OR NOT TARGET ${CREXX_TEST_LINKER_TARGET})
        message(FATAL_ERROR "Application examples require a verified host VM and linker")
    endif()
    set(CREXX_RXVM_EXECUTABLE "$<TARGET_FILE:${CREXX_TEST_VM_TARGET}>")
else()
    set(CREXX_TEST_VM_TARGET rxvm)
endif()

set(CREXX_DISTRIBUTION_B "${CREXX_DISTRIBUTION_ROOT}")
add_subdirectory(functions/array-formatting)
add_subdirectory(exits/pprint)
unset(CREXX_DISTRIBUTION_B)
add_subdirectory(ui/text-inspector)
add_subdirectory(ui/scene)
add_subdirectory(ui/process-designer)
add_subdirectory(ui/space-campaign)
add_subdirectory(ui/app-effects)
add_subdirectory(ui/rag-query)
add_subdirectory(franz-lotto)
add_subdirectory(fortran)
add_subdirectory(forth)
add_subdirectory(php)

add_custom_target(crexx-examples)
add_dependencies(crexx-examples
        example_array_formatting_artifacts
        example_pprint_exit_artifacts
        example_franz_lotto_artifacts
        example_text_inspector_artifacts)
if(CREXX_ENABLE_SPACE_CAMPAIGN_TESTS AND TARGET example_ui_space_campaign)
    add_dependencies(crexx-examples example_ui_space_campaign)
endif()

if(BUILD_TESTING)
    add_custom_target(qa-prep-examples)
    add_custom_target(qa-applications
            COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${CMAKE_BINARY_DIR}" -C "$<CONFIG>"
                --label-regex "^qa-applications$" --no-tests=error --output-on-failure
            DEPENDS qa-prep-examples ${CREXX_TEST_VM_TARGET} USES_TERMINAL VERBATIM)
    add_dependencies(qa-prep-examples
            example_array_formatting_artifacts
            example_pprint_exit_artifacts
            example_franz_lotto_artifacts
            example_text_inspector_artifacts)
    if(CREXX_ENABLE_SPACE_CAMPAIGN_TESTS AND TARGET example_ui_space_campaign)
        add_dependencies(qa-prep-examples example_ui_space_campaign)
    endif()
endif()

# Install source demonstrations alongside their category documentation. Built
# example modules are installed by their owning subdirectories.
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/"
        DESTINATION examples
        FILES_MATCHING
        PATTERN "*.crexx"
        PATTERN "*.rxpp"
        PATTERN "*.rexx"
        PATTERN "*.c"
        PATTERN "*.h"
        PATTERN "*.md")

# Existing demo targets remain compatible; sources have one examples owner.
add_subdirectory(llm)
add_subdirectory(native/sqlite)
add_custom_target(crexx-demos)
add_dependencies(crexx-demos llm_generate_demos_bin llm_address_demos_bin sqlite_address_demo_bin)

if(CREXX_DISTRIBUTION_ROOT)
    # Include the examples registered for installation by their owners.
    get_property(_examples GLOBAL PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS)
    list(REMOVE_ITEM _examples ${_before_examples})
    add_dependencies(crexx-examples ${_examples})
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/functions/array-formatting/array_formatting_example.rxbin"
        DESTINATION examples/functions/array-formatting)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/exits/pprint/pprint_example_program.rxbin"
        DESTINATION examples/exits/pprint)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/franz-lotto/Lotto-console.rxbin"
        "${CMAKE_CURRENT_BINARY_DIR}/franz-lotto/Lotto-line.rxbin" DESTINATION examples/franz-lotto)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/native/sqlite/sqlite_address_demo.rxbin"
        DESTINATION examples/native/sqlite)
    install(DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/llm/" DESTINATION examples/llm
        FILES_MATCHING PATTERN "*.rxbin" PATTERN "CMakeFiles" EXCLUDE)
endif()
