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

file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/stage-llperf.cmake" CONTENT
"file(COPY_FILE \"${CMAKE_CURRENT_SOURCE_DIR}/llperf.py\" \"${CMAKE_BINARY_DIR}/bin/llperf\" ONLY_IF_DIFFERENT)\nfile(CHMOD \"${CMAKE_BINARY_DIR}/bin/llperf\" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)\n")

add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/llperf"
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_BINARY_DIR}/stage-llperf.cmake"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/llperf.py" "${CMAKE_CURRENT_BINARY_DIR}/stage-llperf.cmake"
    VERBATIM)
add_custom_target(llperf_cli ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/llperf")

crexx_install_targets(rxbvm_audit)
install(PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/llperf.py"
    DESTINATION bin
    RENAME llperf)
set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS llperf_cli)

if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    include("${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake")
    add_test(NAME langtools_perf_toolkit
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_llperf.py"
            --rxc "$<TARGET_FILE:rxc>"
            --rxas "$<TARGET_FILE:rxas>"
            --audit-vm "$<TARGET_FILE:rxbvm_audit>"
            --llperf "${CMAKE_BINARY_DIR}/bin/llperf"
            --library "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set_tests_properties(langtools_perf_toolkit PROPERTIES
        PASS_REGULAR_EXPRESSION "LLPERF_TOOLKIT[|]PASS"
        TIMEOUT 90
        LABELS "level-l;interpreter;smoke")
    crexx_label_smoke_tests(langtools_perf_toolkit
        PREP_TARGETS rxc rxas library rxbvm_audit llperf_cli)
endif()
