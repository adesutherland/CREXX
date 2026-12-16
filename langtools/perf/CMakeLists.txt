cmake_minimum_required(VERSION 3.24)

# Level L & RXVM Performance Toolkit:
# - rxbvm_audit: zero-LLVM O(1) statistical CPU sampler + deterministic bytecode/call/value/memo census VM
# - llperf: unified static Level L anti-pattern scanner, dynamic profiler, and asymptotic scaling runner

add_executable(rxbvm_audit
    "${CMAKE_SOURCE_DIR}/interpreter/rxvmmain.c"
    "${CMAKE_SOURCE_DIR}/interpreter/rxvmintp.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/rxvm_audit.c")
set_target_properties(rxbvm_audit PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
if(MSVC)
    target_compile_options(rxbvm_audit PRIVATE /experimental:c11atomics)
elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
    target_compile_options(rxbvm_audit PRIVATE -O3 -DNDEBUG)
endif()
crexx_apply_vm_compile_resource_pool(rxbvm_audit)
target_compile_definitions(rxbvm_audit PRIVATE
    $<TARGET_PROPERTY:rxbvm_core_objects,COMPILE_DEFINITIONS>
    "RXVM_INSTRUMENTATION_BACKEND=\"${CMAKE_CURRENT_SOURCE_DIR}/rxvm_audit.h\"")
target_include_directories(rxbvm_audit PRIVATE
    $<TARGET_PROPERTY:rxbvm_core_objects,INCLUDE_DIRECTORIES>)
target_link_libraries(rxbvm_audit rxbvml rxpashim)
crexx_enable_vm_platform(rxbvm_audit)
set_target_properties(rxbvm_audit PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(_llperf_stem "${CMAKE_CURRENT_BINARY_DIR}/llperf-cli")
set(_llperf_image "${CMAKE_CURRENT_BINARY_DIR}/llperf-linked.rxbin")
crexx_add_import_root(llperf_imports
    DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports"
    OUTPUT_VARIABLE _llperf_imports
    FILES
        "${CMAKE_BINARY_DIR}/bin/library.rxbin"
        "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
        "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
    DEPENDS library compiler_exit_bin fs)

crexx_add_fixture_command(OUTPUT "${_llperf_stem}.rxbin"
    BYPRODUCTS "${_llperf_stem}.rxas"
    COMMAND $<TARGET_FILE:rxc> ${_ll_flags} --no-exe-import
        -i "${CMAKE_CURRENT_BINARY_DIR}/imports"
        -o "${_llperf_stem}"
        "${CMAKE_CURRENT_SOURCE_DIR}/llperf.crexx"
    COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_llperf_stem}"
    DEPENDS rxc rxas llperf_imports ${_llperf_imports}
        "${CMAKE_CURRENT_SOURCE_DIR}/llperf.crexx"
    VERBATIM)

crexx_add_fixture_command(OUTPUT "${_llperf_image}"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_llperf_image}"
        "${_llperf_stem}.rxbin" "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    DEPENDS rxlink "${_llperf_stem}.rxbin" library "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    VERBATIM)

include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")
crexx_add_packed_executable(llperf
    IMAGE_STEM "${CMAKE_CURRENT_BINARY_DIR}/llperf-linked"
    STEM "${CMAKE_CURRENT_BINARY_DIR}/llperf-launcher")
configure_linker_for_static_lib(llperf fs)
target_link_libraries(llperf rxvml rxpashim)
set_target_properties(llperf PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_custom_target(llperf_cli DEPENDS llperf)

crexx_install_targets(rxbvm_audit llperf)

if(BUILD_TESTING)
    include("${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake")
    set(_test_llperf_stem "${CMAKE_CURRENT_BINARY_DIR}/test_llperf")
    crexx_add_fixture_command(OUTPUT "${_test_llperf_stem}.rxbin"
        BYPRODUCTS "${_test_llperf_stem}.rxas"
        COMMAND $<TARGET_FILE:rxc> ${_ll_flags} --no-exe-import
            -i "${CMAKE_CURRENT_BINARY_DIR}/imports"
            -o "${_test_llperf_stem}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_llperf.crexx"
        COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${_test_llperf_stem}"
        DEPENDS rxc rxas llperf_imports ${_llperf_imports}
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_llperf.crexx"
        VERBATIM)
    add_custom_target(test_llperf_bin DEPENDS "${_test_llperf_stem}.rxbin")

    add_test(NAME langtools_perf_toolkit
        COMMAND $<TARGET_FILE:rxbvm>
            "${CMAKE_CURRENT_BINARY_DIR}/test_llperf.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin"
            $<TARGET_FILE:fs>
            -a
            --rxc $<TARGET_FILE:rxc>
            --rxas $<TARGET_FILE:rxas>
            --audit-vm $<TARGET_FILE:rxbvm_audit>
            --llperf $<TARGET_FILE:llperf>
            --library "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set_tests_properties(langtools_perf_toolkit PROPERTIES
        PASS_REGULAR_EXPRESSION "LLPERF_TOOLKIT[|]PASS"
        FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        TIMEOUT 90
        LABELS "level-l;interpreter")
    crexx_label_smoke_tests(langtools_perf_toolkit
        PREP_TARGETS rxc rxas rxbvm library fs rxbvm_audit llperf test_llperf_bin)
    crexx_finalize_directory_qa_tiers()
endif()
