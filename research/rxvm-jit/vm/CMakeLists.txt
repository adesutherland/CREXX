if(CREXX_VM_PROFILING)
    message(FATAL_ERROR "Configure the JIT research VM with CREXX_VM_PROFILING=OFF. It supplies its own site profile.")
endif()
# The global generated directory contains a text file named "version", which
# shadows the C++ standard header <version>. Only the VM's C sources need it.
get_directory_property(_rxvm_jit_includes INCLUDE_DIRECTORIES)
list(REMOVE_ITEM _rxvm_jit_includes "${CMAKE_BINARY_DIR}/generated")
set_directory_properties(PROPERTIES INCLUDE_DIRECTORIES "${_rxvm_jit_includes}")

find_package(LLVM REQUIRED CONFIG)
if(CMAKE_SYSTEM_NAME MATCHES "^(Darwin|Linux)$")
    set(_rxvm_jit_lazy ON)
    add_library(rxvm_jit_research_orc MODULE rxvm_jit_orc.cc)
    set_target_properties(rxvm_jit_research_orc PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
    target_compile_definitions(rxvm_jit_research_orc PRIVATE CREXX_RXVM_JIT_ADJACENT_BACKEND=1)

    add_library(rxvm_jit_research_loader STATIC rxvm_jit_loader.c)
    target_include_directories(rxvm_jit_research_loader PRIVATE "${CMAKE_SOURCE_DIR}/platform")
    target_compile_definitions(rxvm_jit_research_loader PRIVATE
        CREXX_RXVM_JIT_BACKEND_FILE="$<TARGET_FILE_NAME:rxvm_jit_research_orc>")
    target_link_libraries(rxvm_jit_research_loader PRIVATE platform rxbin Threads::Threads ${CMAKE_DL_LIBS})
    add_dependencies(rxvm_jit_research_loader rxvm_jit_research_orc)
    if(TARGET rxvm_jit_orc)
        add_dependencies(rxvm_jit_research_loader rxvm_jit_orc)
    endif()
    set(_rxvm_jit_frontend rxvm_jit_research_loader)
else()
    set(_rxvm_jit_lazy OFF)
    add_library(rxvm_jit_research_orc STATIC rxvm_jit_orc.cc)
    set(_rxvm_jit_frontend rxvm_jit_research_orc)
endif()
target_compile_features(rxvm_jit_research_orc PRIVATE cxx_std_17)
target_include_directories(rxvm_jit_research_orc SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})
if(TARGET LLVM)
    target_link_libraries(rxvm_jit_research_orc PRIVATE LLVM)
else()
    llvm_map_components_to_libnames(_rxvm_jit_llvm_libs orcjit native passes)
    target_link_libraries(rxvm_jit_research_orc PRIVATE ${_rxvm_jit_llvm_libs})
endif()

function(crexx_link_jit_research_vm target)
    set(_rxvm_src "${CMAKE_SOURCE_DIR}/interpreter")
    add_executable(${target} "${_rxvm_src}/rxvmmain.c" rxvm_jit_object_identity.c ${ARGN})
    crexx_apply_vm_compile_resource_pool(${target})
    target_compile_definitions(${target} PRIVATE CREXX_RXVM_JIT_TEST=1
            $<TARGET_PROPERTY:rxbvm_core_objects,COMPILE_DEFINITIONS>)
    target_include_directories(${target} PRIVATE
            $<TARGET_PROPERTY:rxbvm_core_objects,INCLUDE_DIRECTORIES>)
    target_link_libraries(${target} PRIVATE rxbvml rxpashim ${_rxvm_jit_frontend} Threads::Threads)
endfunction()

# Only the dispatch translation unit differs from the ordinary switch core.
# The stock archive supplies the other objects, including platform and auto-JIT support.
function(crexx_add_jit_research_vm target)
    crexx_link_jit_research_vm(${target} "${CMAKE_SOURCE_DIR}/interpreter/rxvmintp.c"
                               rxvm_jit_sites.c ${ARGN})
endfunction()
crexx_add_jit_research_vm(rxbvm_jit)

# rxbvm_audit is packaged in langtools/perf; define a fallback only for CREXX_LEVEL_L_STANDALONE.
if(CREXX_LEVEL_L_STANDALONE AND NOT TARGET rxbvm_audit)
    add_executable(rxbvm_audit
                   "${CMAKE_SOURCE_DIR}/interpreter/rxvmmain.c"
                   "${CMAKE_SOURCE_DIR}/interpreter/rxvmintp.c"
                   rxvm_jit_audit.c)
    crexx_apply_vm_compile_resource_pool(rxbvm_audit)
    target_compile_definitions(rxbvm_audit PRIVATE
            $<TARGET_PROPERTY:rxbvm_core_objects,COMPILE_DEFINITIONS>
            "RXVM_INSTRUMENTATION_BACKEND=\"${CMAKE_CURRENT_SOURCE_DIR}/rxvm_jit_audit.h\"")
    target_include_directories(rxbvm_audit PRIVATE
            $<TARGET_PROPERTY:rxbvm_core_objects,INCLUDE_DIRECTORIES>)
    target_link_libraries(rxbvm_audit rxvmref rxbin rxbvml rxpashim)
    crexx_enable_vm_platform(rxbvm_audit)
endif()

option(CREXX_RXVM_JIT_DISPATCH_CONTROLS "Build RXVM JIT dispatch comparison executables" OFF)
if(CREXX_RXVM_JIT_DISPATCH_CONTROLS)
    # Resolve the interpreter from rxbvml, the archive containing the very
    # switch objects used by rxbvm. The CLI and JIT front end link normally.
    crexx_link_jit_research_vm(rxbvm_jit_stock_dispatch
                               rxvm_jit_stock_control.c rxvm_jit_sites.c)
    crexx_add_jit_research_vm(rxbvm_jit_dispatch_request)
    target_compile_definitions(rxbvm_jit_dispatch_request PRIVATE CREXX_RXVM_JIT_DISPATCH_REQUEST=1)
    crexx_add_jit_research_vm(rxbvm_jit_no_general)
    target_compile_definitions(rxbvm_jit_no_general PRIVATE CREXX_RXVM_JIT_NO_GENERAL_ENTRY=1)
    crexx_add_jit_research_vm(rxbvm_jit_no_probes)
    target_compile_definitions(rxbvm_jit_no_probes PRIVATE
                               CREXX_RXVM_JIT_NO_REQUEST=1 CREXX_RXVM_JIT_NO_BACKEDGE=1)
    crexx_add_jit_research_vm(rxbvm_jit_no_request)
    target_compile_definitions(rxbvm_jit_no_request PRIVATE CREXX_RXVM_JIT_NO_REQUEST=1)
    crexx_add_jit_research_vm(rxbvm_jit_no_backedge)
    target_compile_definitions(rxbvm_jit_no_backedge PRIVATE
                               CREXX_RXVM_JIT_DISPATCH_REQUEST=1 CREXX_RXVM_JIT_NO_BACKEDGE=1)
    crexx_add_jit_research_vm(rxbvm_jit_rejected_storage)
    target_compile_definitions(rxbvm_jit_rejected_storage PRIVATE CREXX_RXVM_JIT_REJECT_STORAGE=1)
    set_target_properties(rxbvm_jit_stock_dispatch rxbvm_jit_dispatch_request rxbvm_jit_no_general
                          rxbvm_jit_no_probes rxbvm_jit_no_request
                          rxbvm_jit_no_backedge rxbvm_jit_rejected_storage
                          PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()

if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME rxvm_jit_sample_report COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sample_report.py")
    set_tests_properties(rxvm_jit_sample_report PROPERTIES
        LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_audit COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/audit_tool.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm_audit>)
    set_tests_properties(rxvm_jit_audit PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm_audit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_auto COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/auto_jit.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_auto PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    add_test(NAME rxvm_jit_call_cost COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/call_cost.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm>)
    set_tests_properties(rxvm_jit_call_cost PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm" LABELS "interpreter;jit" TIMEOUT 60)
    add_executable(test_rxvm_jit_native_exits tests/native_exits.cc)
    target_compile_features(test_rxvm_jit_native_exits PRIVATE cxx_std_17)
    target_include_directories(test_rxvm_jit_native_exits PRIVATE .)
    target_link_libraries(test_rxvm_jit_native_exits PRIVATE ${_rxvm_jit_frontend})
    add_test(NAME rxvm_jit_native_exits COMMAND test_rxvm_jit_native_exits)
    add_test(NAME rxvm_jit_native_private_temp COMMAND test_rxvm_jit_native_exits)
    set_tests_properties(rxvm_jit_native_exits PROPERTIES
        ENVIRONMENT_MODIFICATION "CREXX_RXVM_JIT_PRIVATE_TEMP=unset:")
    set_tests_properties(rxvm_jit_native_private_temp PROPERTIES
        ENVIRONMENT "CREXX_RXVM_JIT_PRIVATE_TEMP=1")
    add_test(NAME rxvm_jit_hot_signals COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/hot_signals.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    if(_rxvm_jit_lazy)
        add_test(NAME rxvm_jit_prebuilt_call COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/prebuilt_call.py"
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
        set_tests_properties(rxvm_jit_prebuilt_call PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
        add_test(NAME rxvm_jit_missing_backend COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/missing_backend.py"
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>
                $<TARGET_FILE:rxvm_jit_research_orc>)
        set_tests_properties(rxvm_jit_missing_backend PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit"
            LABELS "interpreter;jit" TIMEOUT 60)
    endif()
    set_tests_properties(rxvm_jit_hot_signals PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit")
    set_tests_properties(rxvm_jit_native_exits rxvm_jit_native_private_temp PROPERTIES
        CREXX_PREP_TARGETS test_rxvm_jit_native_exits)
    set_tests_properties(rxvm_jit_hot_signals rxvm_jit_native_exits rxvm_jit_native_private_temp PROPERTIES
        LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_attribute_prefix COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/attribute_prefix.py" fixture
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    add_test(NAME rxvm_jit_stock_bounce COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/attribute_prefix.py" bounce
            $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>
            "${CMAKE_BINARY_DIR}/tests/benchmarks/benchmark_awfy_bounce_opt.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set_tests_properties(rxvm_jit_attribute_prefix PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit")
    set_tests_properties(rxvm_jit_stock_bounce PROPERTIES
        CREXX_PREP_TARGETS "benchmark_awfy_bounce_opt_artifact;rxbvm;rxbvm_jit")
    set_tests_properties(rxvm_jit_attribute_prefix rxvm_jit_stock_bounce PROPERTIES
        LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_method_fields COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/method_trace.py" fixture
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    add_test(NAME rxvm_jit_method_bounce COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/method_trace.py" bounce
            $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>
            "${CMAKE_BINARY_DIR}/tests/benchmarks/benchmark_awfy_bounce_opt.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set_tests_properties(rxvm_jit_method_fields PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    set_tests_properties(rxvm_jit_method_bounce PROPERTIES
        CREXX_PREP_TARGETS "benchmark_awfy_bounce_opt_artifact;rxbvm;rxbvm_jit"
        LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_fused_loop COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fused_loop.py" fixture
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_fused_loop PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_fused_bounce COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fused_loop.py" bounce
            $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>
            "${CMAKE_BINARY_DIR}/tests/benchmarks/benchmark_awfy_bounce_opt.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set_tests_properties(rxvm_jit_fused_bounce PROPERTIES
        CREXX_PREP_TARGETS "benchmark_awfy_bounce_opt_artifact;rxbvm;rxbvm_jit"
        LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_bounce_sweep COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/bounce_sweep.py" fixture
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxdas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>
            "${CMAKE_BINARY_DIR}/tests/benchmarks/benchmark_awfy_bounce_opt.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set_tests_properties(rxvm_jit_bounce_sweep PROPERTIES
        CREXX_PREP_TARGETS "benchmark_awfy_bounce_opt_artifact;rxas;rxdas;rxbvm;rxbvm_jit"
        LABELS "interpreter;jit" TIMEOUT 90)
    add_test(NAME rxvm_jit_general_calls COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/bounce_sweep.py" general
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxdas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>
            "${CMAKE_BINARY_DIR}/tests/benchmarks/benchmark_awfy_bounce_opt.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set_tests_properties(rxvm_jit_general_calls PROPERTIES
        CREXX_PREP_TARGETS "benchmark_awfy_bounce_opt_artifact;rxas;rxdas;rxbvm;rxbvm_jit"
        LABELS "interpreter;jit" TIMEOUT 90)
    add_test(NAME rxvm_jit_general_loop COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_loop.py" fixture
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_general_loop PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_general_attribute_unlink COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_loop.py" attribute-unlink
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_general_attribute_unlink PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_call_region COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/call_region.py" sync
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_call_region PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_group COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_group.py" sync
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_group PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_return_rejoin COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_group.py" return-rejoin
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_return_rejoin PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_call_window COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_group.py" call-windows
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_call_window PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_owner_frames COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/owner_frames.py" sync
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_owner_frames PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    set(_rxvm_jit_object_tools)
    if(EXISTS "${LLVM_TOOLS_BINARY_DIR}/llvm-nm${CMAKE_EXECUTABLE_SUFFIX}" AND
       EXISTS "${LLVM_TOOLS_BINARY_DIR}/llvm-objdump${CMAKE_EXECUTABLE_SUFFIX}")
        set(_rxvm_jit_object_tools "${LLVM_TOOLS_BINARY_DIR}")
    endif()
    add_test(NAME rxvm_jit_recursive_owner_inline COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/owner_inline.py" sync
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit> ${_rxvm_jit_object_tools})
    set_tests_properties(rxvm_jit_recursive_owner_inline PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_owner_checks COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_owner_checks.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_owner_checks PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_jumpr COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_owner_checks.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit> jumpr)
    set_tests_properties(rxvm_jit_recursive_jumpr PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_loadsettp2 COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_loadsettp2.py" sync
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_loadsettp2 PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_minlinkattr1 COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_minlinkattr1.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_minlinkattr1 PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_direct_pair COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/direct_pair.py" sync
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_direct_pair PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_native_stack COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/native_stack.py" sync
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxlink> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_native_stack PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxlink;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    add_test(NAME rxvm_jit_recursive_call_entry COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/call_entry.py" sync
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_recursive_call_entry PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    add_test(NAME rxvm_jit_general_nulln COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_loop.py" nulln
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_general_nulln PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_general_cps_helpers COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_cps_helpers.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_general_cps_helpers PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_general_itos COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_itos.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_general_itos PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_general_strlen COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_strlen.py" fixture
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_general_strlen PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit" TIMEOUT 60)
    add_test(NAME rxvm_jit_general_stoi COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_stoi.py"
            $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit>)
    set_tests_properties(rxvm_jit_general_stoi PROPERTIES
        CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit" LABELS "interpreter;jit;signal" TIMEOUT 60)
    add_test(NAME rxvm_jit_general_rexxcps COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_loop.py" cps
            $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit> $<TARGET_FILE:rxdas>
            "${CMAKE_BINARY_DIR}/tests/benchmarks/benchmark_rexxcps_levelb_opt.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin")
    set_tests_properties(rxvm_jit_general_rexxcps PROPERTIES
        CREXX_PREP_TARGETS "benchmark_rexxcps_levelb_opt_artifact;rxbvm;rxbvm_jit;rxdas"
        LABELS "interpreter;jit" TIMEOUT 90)
    if(UNIX)
        crexx_add_jit_research_vm(rxbvm_jit_async tests/async_signal.c)
        add_test(NAME rxvm_jit_recursive_group_async COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_group.py" async
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_recursive_group_async PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_recursive_owner_frames_async COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/owner_frames.py" async
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_recursive_owner_frames_async PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_recursive_owner_inline_async COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/owner_inline.py" async
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_recursive_owner_inline_async PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_recursive_call_window_async COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_group.py" call-windows-async
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_recursive_call_window_async PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_recursive_loadsettp2_async COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/recursive_loadsettp2.py" async
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_recursive_loadsettp2_async PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_recursive_direct_pair_async COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/direct_pair.py" async
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_recursive_direct_pair_async PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_recursive_native_stack_async COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/native_stack.py" async
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxlink> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_recursive_native_stack_async PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_recursive_call_entry_async COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/call_entry.py" async
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_recursive_call_entry_async PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_call_region_async COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/call_region.py" async
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_call_region_async PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit_async"
            LABELS "interpreter;jit;signal" TIMEOUT 60)
        if(_rxvm_jit_lazy)
            add_test(NAME rxvm_jit_prebuilt_call_async COMMAND "${Python3_EXECUTABLE}" -B
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/prebuilt_call.py"
                    $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async> async)
            set_tests_properties(rxvm_jit_prebuilt_call_async PROPERTIES
                CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit_async"
                LABELS "interpreter;jit;signal" TIMEOUT 60)
        endif()
        add_test(NAME rxvm_jit_general_signal COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_loop.py" signal
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_general_signal PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 90)
        add_test(NAME rxvm_jit_general_nulln_signal COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_loop.py" nulln-signal
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_general_nulln_signal PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 90)
        add_test(NAME rxvm_jit_general_strlen_signal COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/general_strlen.py" signal
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_general_strlen_signal PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm_jit_async" LABELS "interpreter;jit;signal" TIMEOUT 60)
        target_compile_definitions(rxbvm_jit_async PRIVATE CREXX_RXVM_JIT_ASYNC_TEST=1)
        add_test(NAME rxvm_jit_async_signal COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/async_signal.py"
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_async_signal PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm_jit_async"
            LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_method_signal COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/method_trace.py" signal
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_method_signal PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit_async"
            LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_fused_signal COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fused_loop.py" signal
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>)
        set_tests_properties(rxvm_jit_fused_signal PROPERTIES
            CREXX_PREP_TARGETS "rxas;rxbvm;rxbvm_jit_async"
            LABELS "interpreter;jit;signal" TIMEOUT 60)
        add_test(NAME rxvm_jit_bounce_sweep_signal COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/bounce_sweep.py" signal
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxdas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>
                "${CMAKE_BINARY_DIR}/tests/benchmarks/benchmark_awfy_bounce_opt.rxbin"
                "${CMAKE_BINARY_DIR}/bin/library.rxbin")
        set_tests_properties(rxvm_jit_bounce_sweep_signal PROPERTIES
            CREXX_PREP_TARGETS "benchmark_awfy_bounce_opt_artifact;rxas;rxdas;rxbvm;rxbvm_jit_async"
            LABELS "interpreter;jit;signal" TIMEOUT 120)
        add_test(NAME rxvm_jit_general_calls_signal COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/bounce_sweep.py" general-signal
                $<TARGET_FILE:rxas> $<TARGET_FILE:rxdas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxbvm_jit_async>
                "${CMAKE_BINARY_DIR}/tests/benchmarks/benchmark_awfy_bounce_opt.rxbin"
                "${CMAKE_BINARY_DIR}/bin/library.rxbin")
        set_tests_properties(rxvm_jit_general_calls_signal PROPERTIES
            CREXX_PREP_TARGETS "benchmark_awfy_bounce_opt_artifact;rxas;rxdas;rxbvm;rxbvm_jit_async"
            LABELS "interpreter;jit;signal" TIMEOUT 120)
    endif()
endif()
