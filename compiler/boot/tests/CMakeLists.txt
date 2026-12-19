cmake_minimum_required(VERSION 3.24)

add_executable(test_rxc_boot test_rxc_boot.c)
target_include_directories(test_rxc_boot PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/..
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/binutils/include)
target_link_libraries(test_rxc_boot PRIVATE rxc_boot_lib)
set_target_properties(test_rxc_boot PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES)
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(test_rxc_boot PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

add_test(NAME rxc_boot_regressions
        COMMAND $<TARGET_FILE:test_rxc_boot>
            $<TARGET_FILE:rxc-boot>
            $<TARGET_FILE:rxas-boot>
            $<TARGET_FILE:rxbvm>)
# Keep the standalone seed check usable before the Level B library exists.
# The smoke tier must also run the library-backed ADDRESS consumer.
add_test(NAME rxc_boot_address
        COMMAND $<TARGET_FILE:test_rxc_boot> --address
            $<TARGET_FILE:rxas-boot>
            $<TARGET_FILE:rxbvm>
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
set_tests_properties(rxc_boot_regressions rxc_boot_address PROPERTIES
        LABELS "compiler;bootstrap;smoke;regression"
        TIMEOUT 120)
crexx_register_test_prep_targets(TESTS rxc_boot_regressions rxc_boot_address
        TARGETS test_rxc_boot rxas-boot rxbvm)
crexx_register_test_prep_targets(TESTS rxc_boot_regressions TARGETS rxc-boot)
crexx_register_test_prep_targets(TESTS rxc_boot_address TARGETS library)
crexx_finalize_directory_qa_tiers()
