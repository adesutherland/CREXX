# Host simulations for the same five native memory checks on Apple and Linux.
# Only the two stdio fixtures use the SDK's BSD stream interface. Keep the
# Linux adapter private to test executables, including the CMS tool harnesses.
function(crexx_test_funopen target)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_sources(${target} PRIVATE tests/funopen_compat.c)
        target_compile_options(${target} PRIVATE
            -include "${CMAKE_CURRENT_SOURCE_DIR}/tests/funopen_compat.h")
    endif()
endfunction()

# Select real handler bodies; every other handler is discarded by the
# preprocessor, so the fixture tests wiring without replacing those bodies.
set(handler_selectors "")
foreach(group IN ITEMS control string system)
    set(handler_file "${CMAKE_SOURCE_DIR}/interpreter/rxvmhandlers_${group}.inc")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${handler_file}")
    file(READ "${handler_file}" handler_source)
    string(REGEX MATCHALL "RXVM_HANDLER\\([A-Z0-9_]+" handler_names "${handler_source}")
    foreach(declaration IN LISTS handler_names)
        string(REPLACE "RXVM_HANDLER(" "" handler_name "${declaration}")
        string(APPEND handler_selectors "#define FIXTURE_${handler_name}(...)\n")
    endforeach()
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/mainframe_handler_selectors.h" "${handler_selectors}")
foreach(mode IN ITEMS utf8 byte)
    add_executable(test_mainframe_handlers_${mode} tests/test_mainframe_handlers.c ${platform_sources})
    target_include_directories(test_mainframe_handlers_${mode} PRIVATE . "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(test_mainframe_handlers_${mode} PRIVATE CREXX_CMS_ELF=1)
    if(mode STREQUAL "byte")
        target_compile_definitions(test_mainframe_handlers_${mode} PRIVATE NUTF8=1)
    endif()
    set_property(TARGET test_mainframe_handlers_${mode} PROPERTY C_STANDARD 99)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mainframe-handlers-${mode}")
    add_test(NAME mainframe_handlers_${mode} COMMAND test_mainframe_handlers_${mode})
    set_tests_properties(mainframe_handlers_${mode} PROPERTIES LABELS "platform;text;cms;vm"
        TIMEOUT 0 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mainframe-handlers-${mode}"
        CREXX_PREP_TARGETS test_mainframe_handlers_${mode})
endforeach()
add_executable(test_mainframe_stdio tests/test_mainframe_stdio.c ${platform_sources})
target_include_directories(test_mainframe_stdio PRIVATE .)
target_compile_definitions(test_mainframe_stdio PRIVATE CREXX_CMS_ELF=1 CREXX_CMS_TEXT_IO=1)
crexx_test_funopen(test_mainframe_stdio)
set_property(TARGET test_mainframe_stdio PROPERTY C_STANDARD 99)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mainframe-stdio")
add_test(NAME mainframe_stdio COMMAND test_mainframe_stdio)
set_tests_properties(mainframe_stdio PROPERTIES LABELS "platform;text;cms"
    TIMEOUT 0 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mainframe-stdio"
    CREXX_PREP_TARGETS test_mainframe_stdio)
# Use the same native file mock; batch standard streams reach the SDK in
# UTF-8 while named-file codecs keep their existing native policy.
add_executable(test_mainframe_batch_stdio tests/test_mainframe_stdio.c ${platform_sources})
target_include_directories(test_mainframe_batch_stdio PRIVATE .)
target_compile_definitions(test_mainframe_batch_stdio PRIVATE
    CREXX_CMS_ELF=1 CREXX_CMS_TEXT_IO=1 CREXX_MAINFRAME_BATCH=1)
crexx_test_funopen(test_mainframe_batch_stdio)
set_property(TARGET test_mainframe_batch_stdio PROPERTY C_STANDARD 99)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mainframe-batch-stdio")
add_test(NAME mainframe_batch_stdio COMMAND test_mainframe_batch_stdio)
set_tests_properties(mainframe_batch_stdio PROPERTIES LABELS "platform;text;batch"
    TIMEOUT 0 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mainframe-batch-stdio"
    CREXX_PREP_TARGETS test_mainframe_batch_stdio)

# Reuse the ordinary VM core; replace only entry/SAY/platform console code
# with its native-page build to test real execution and signal transport.
add_executable(rxvm_mainframe_console_harness EXCLUDE_FROM_ALL
        ../interpreter/rxvmmain.c ../interpreter/exitfunc.c
        ${platform_sources} rxinteger.c tests/mainframe_console_mock.c)
target_include_directories(rxvm_mainframe_console_harness PRIVATE . tests
        ../interpreter ../interpreter/rxvmplugin ../assembler
        ../binutils/include ../third_party/avl_tree ../rxpa ../third_party/utf8 ../interpreter/rxvml)
target_compile_definitions(rxvm_mainframe_console_harness PRIVATE
        CREXX_CMS_ELF=1 NTHREADED=1)
set_property(TARGET rxvm_mainframe_console_harness PROPERTY C_STANDARD 99)
target_link_libraries(rxvm_mainframe_console_harness PRIVATE rxbvml)

set(_console_assembler rxas)
if(CREXX_QA_OWNERS)
    crexx_resolve_producer(_console_assembler rxas)
endif()
set(_console_prep ${_console_assembler} rxvm_mainframe_console_harness text_fixture_codec)
list(FILTER _console_prep EXCLUDE REGEX "^crexx-host-")
crexx_add_driver_test(mainframe_console_signals console_signals
        --assembler $<TARGET_FILE:${_console_assembler}> --vm $<TARGET_FILE:rxvm_mainframe_console_harness>
        --codec $<TARGET_FILE:text_fixture_codec>
        --work ${CMAKE_CURRENT_BINARY_DIR}/console-signals)
# Debug 0.37 s; Apple ASan 4.09 s (2026-09-30).
# Serialize the tool/VM matrix on shared hosts.
set_tests_properties(mainframe_console_signals PROPERTIES
        LABELS "platform;text;cms;vm" RUN_SERIAL TRUE TIMEOUT 0
        CREXX_PREP_TARGETS "${_console_prep}")
