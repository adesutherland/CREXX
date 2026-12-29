cmake_minimum_required(VERSION 3.24)

project(Compiler C)

set(CMAKE_C_STANDARD 90)

if(CREXX_BUILD_LEGACY_RXC)
    include(legacy.cmake)
endif()

add_subdirectory(tests)
if(BUILD_TESTING)

add_executable(test_windows_argv tests/src/test_windows_argv.c)
target_include_directories(test_windows_argv PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME compiler_windows_argv COMMAND test_windows_argv)
set_tests_properties(compiler_windows_argv PROPERTIES
    LABELS "compiler;imports;smoke" TIMEOUT 0 CREXX_PREP_TARGETS "test_windows_argv")
if(CREXX_BUILD_LEGACY_RXC)
add_executable(test_contract_builder tests/src/test_contract_builder.c)
target_include_directories(test_contract_builder PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_contract_builder PRIVATE rxclib)
if(MSVC)
    target_compile_options(test_contract_builder PRIVATE /UNDEBUG)
else()
    target_compile_options(test_contract_builder PRIVATE -UNDEBUG)
endif()
add_test(NAME compiler_contract_builder COMMAND test_contract_builder)
set_tests_properties(compiler_contract_builder PROPERTIES
    LABELS "compiler;imports;smoke" TIMEOUT 0 CREXX_PREP_TARGETS "test_contract_builder")
add_executable(test_rxcc_frontend tests/src/test_rxcc_frontend.c)
target_include_directories(test_rxcc_frontend PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_rxcc_frontend PRIVATE rxcc_lib)
add_test(NAME classic_frontend_service COMMAND test_rxcc_frontend)
set_tests_properties(classic_frontend_service PROPERTIES
    LABELS "compiler;levelc;smoke" TIMEOUT 0 CREXX_PREP_TARGETS "test_rxcc_frontend")
add_custom_target(qa-measure-classic-frontend
    COMMAND ${qa_classic_frontend_parity}
        --bindir ${CMAKE_BINARY_DIR}/bin --source ${CMAKE_SOURCE_DIR}
        --work ${CMAKE_CURRENT_BINARY_DIR}/classic-frontend-measure
    COMMAND $<TARGET_FILE:test_rxcc_frontend>
    COMMAND $<TARGET_FILE:test_contract_builder>
    COMMAND $<TARGET_FILE:test_rxcontract>
    DEPENDS qa-driver-classic_frontend_parity rxc rxc-c-legacy rxas rxlink rxvm library classlib rxfnsc
        test_rxcc_frontend test_contract_builder test_rxcontract
    USES_TERMINAL)
crexx_add_driver_test(classic_frontend_parity classic_frontend_parity
        --bindir ${CMAKE_BINARY_DIR}/bin --source ${CMAKE_SOURCE_DIR}
        --work ${CMAKE_CURRENT_BINARY_DIR}/classic-frontend-parity)
# Every invocation owns a private scratch tree; instrumented runs retain isolation.
set_tests_properties(classic_frontend_parity PROPERTIES
    LABELS "compiler;levelc;imports;comprehensive" RUN_SERIAL TRUE TIMEOUT 0
    CREXX_PREP_TARGETS "rxc;rxc-c-legacy;rxas;rxlink;rxvm;library;classlib;rxfnsc")
if(NOT CREXX_QA_AUDIT_NATIVE_SOURCES)
    # Conservative admission slots, not a measured memory ceiling.
    set_tests_properties(classic_frontend_parity PROPERTIES RUN_SERIAL FALSE PROCESSORS 6)
endif()
endif()
# These tests belong to the compiler directory, outside tests/'s finalizer.
crexx_schedule_directory_qa_tier_finalization()
endif()
add_subdirectory(boot)
add_subdirectory(exits)

# Published products owned by this component.
crexx_install_bytecode(compiler_exit_bin "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")
