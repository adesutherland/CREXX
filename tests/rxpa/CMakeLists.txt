cmake_minimum_required(VERSION 3.24)
project(rxpatest C)
add_subdirectory(multplugins)
find_package(Threads REQUIRED)

set(CMAKE_C_STANDARD 90)

include(${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxConcurrencyTests.cmake)

# The SDK consumer is a separate CMake project. Instrument its first-party C
# and C++ providers/child executables too, retaining ordinary consumer defaults.
set(_sdk_sanitizer_cache "")
string(TOUPPER "${CMAKE_BUILD_TYPE}" _sdk_configuration)
set(_sdk_effective_flags "${CMAKE_C_FLAGS} ${CMAKE_CXX_FLAGS} ${CMAKE_C_FLAGS_${_sdk_configuration}} ${CMAKE_CXX_FLAGS_${_sdk_configuration}}")
if(_sdk_effective_flags MATCHES "-fsanitize=address")
    set(_sdk_sanitizer_cache "${CMAKE_CURRENT_BINARY_DIR}/sdk-sanitizer-cache.cmake")
    set(_sdk_cache_text "# Owning sanitizer build flags for first-party external SDK fixtures.\n")
    set(_sdk_variables CMAKE_C_COMPILER CMAKE_CXX_COMPILER CMAKE_BUILD_TYPE
        CMAKE_CONFIGURATION_TYPES CMAKE_EXPORT_COMPILE_COMMANDS)
    set(_sdk_configurations Debug Release RelWithDebInfo MinSizeRel Asan Ubsan
        ${CMAKE_CONFIGURATION_TYPES} ${CMAKE_BUILD_TYPE})
    foreach(_stem IN ITEMS CMAKE_C_FLAGS CMAKE_CXX_FLAGS CMAKE_EXE_LINKER_FLAGS
            CMAKE_SHARED_LINKER_FLAGS CMAKE_MODULE_LINKER_FLAGS)
        list(APPEND _sdk_variables "${_stem}")
        foreach(_configuration IN LISTS _sdk_configurations)
            string(TOUPPER "${_configuration}" _configuration)
            list(APPEND _sdk_variables "${_stem}_${_configuration}")
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES _sdk_variables)
    foreach(_variable IN LISTS _sdk_variables)
        string(APPEND _sdk_cache_text
            "set(${_variable} [==[${${_variable}}]==] CACHE STRING \"Owning sanitizer fixture configuration\" FORCE)\n")
    endforeach()
    file(GENERATE OUTPUT "${_sdk_sanitizer_cache}" CONTENT "${_sdk_cache_text}")
endif()

# Including RXPlugin Build System
include(${CMAKE_SOURCE_DIR}/rxpa/RXPluginFunction.cmake)

# Mandatory core cursor: two authored B images, one producer per image, then
# individual VM tests. No optional provider/package or runtime autoload path.
set(_parse_cursor_artifacts)
foreach(mode IN ITEMS opt noopt)
    set(_parse_flags)
    if(mode STREQUAL "noopt")
        set(_parse_flags -n)
    endif()
    set(_parse_program "${CMAKE_CURRENT_BINARY_DIR}/parse_cursor_${mode}")
    crexx_add_tool_command(OUTPUT "${_parse_program}-linked.rxbin"
        BYPRODUCTS "${_parse_program}.rxas" "${_parse_program}.rxbin"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import ${_parse_flags}
            -i "${CMAKE_BINARY_DIR}/bin" -o "${_parse_program}"
            "${CMAKE_CURRENT_SOURCE_DIR}/parse_cursor.crexx"
        COMMAND $<TARGET_FILE:rxas> -n -o "${_parse_program}" "${_parse_program}"
        COMMAND $<TARGET_FILE:rxlink> -o "${_parse_program}-linked" "${_parse_program}"
            "${CMAKE_BINARY_DIR}/bin/library" "${CMAKE_BINARY_DIR}/bin/classlib"
            "${CMAKE_BINARY_DIR}/bin/rxfnsc" "${CMAKE_BINARY_DIR}/bin/rxunicode-core"
        DEPENDS rxc rxas rxlink compiler_exit_bin library classlib rxfnsc rxunicode_core
            "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
            "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
            "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin" "${CMAKE_BINARY_DIR}/bin/rxunicode-core.rxbin"
            "${CMAKE_CURRENT_SOURCE_DIR}/parse_cursor.crexx"
        VERBATIM)
    list(APPEND _parse_cursor_artifacts "${_parse_program}-linked.rxbin")
    foreach(engine IN ITEMS rxbvm rxtvm)
        if(NOT TARGET ${engine})
            continue()
        endif()
        add_test(NAME rxparse_cursor_${engine}_${mode}
            COMMAND $<TARGET_FILE:${engine}> --no-autoload "${_parse_program}-linked")
        set_tests_properties(rxparse_cursor_${engine}_${mode} PROPERTIES
            LABELS "parse;rxpa;core;ownership;regression;optimizer-parity"
            PASS_REGULAR_EXPRESSION "PARSE_CURSOR\\|checks=[0-9]+\\|failures=0"
            FAIL_REGULAR_EXPRESSION "FAIL\\||PANIC:|ERROR:"
            TIMEOUT 0)
        crexx_register_test_prep_targets(TESTS rxparse_cursor_${engine}_${mode}
            TARGETS rxparse_cursor_artifacts ${engine})
    endforeach()
endforeach()
add_custom_target(rxparse_cursor_artifacts DEPENDS ${_parse_cursor_artifacts})
set(_parse_core "${CMAKE_CURRENT_BINARY_DIR}/parse_cursor_core")
# Dispatch profiling uses the authenticated bootstrap alone. The LLVM
# panel takes this same program through the ordinary fixture seal.
if(CREXX_QA_RXVM_ONLY AND CREXX_VM_PROFILING AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/parse_cursor_core.rxbin")
    add_custom_command(OUTPUT "${_parse_core}.rxbin"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CREXX_BOOTSTRAP_DIR}/bin/parse_cursor_core.rxbin" "${_parse_core}.rxbin"
        DEPENDS "${CREXX_BOOTSTRAP_DIR}/bin/parse_cursor_core.rxbin" VERBATIM)
else()
    crexx_add_fixture_command(OUTPUT "${_parse_core}.rxbin"
        BYPRODUCTS "${_parse_core}.rxas"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import -x -o "${_parse_core}"
            "${CMAKE_CURRENT_SOURCE_DIR}/parse_cursor_core.crexx"
        COMMAND $<TARGET_FILE:rxas> -n -o "${_parse_core}" "${_parse_core}"
        DEPENDS rxc rxas "${CMAKE_CURRENT_SOURCE_DIR}/parse_cursor_core.crexx"
        VERBATIM)
endif()
add_custom_target(rxparse_cursor_core_artifact DEPENDS "${_parse_core}.rxbin")

# Private host-failure injection compiles the actual binding source; no public
# hook, extra provider or alternate cursor implementation enters the product.
add_executable(test_parse_cursor_native EXCLUDE_FROM_ALL parse_cursor_native.c)
target_compile_features(test_parse_cursor_native PRIVATE c_std_11)
if(MSVC)
    target_compile_options(test_parse_cursor_native PRIVATE /experimental:c11atomics)
endif()
target_include_directories(test_parse_cursor_native PRIVATE
    ${CMAKE_SOURCE_DIR}/interpreter ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin
    ${CMAKE_SOURCE_DIR}/binutils/include ${CMAKE_SOURCE_DIR}/assembler
    ${CMAKE_SOURCE_DIR}/rxpa ${CMAKE_SOURCE_DIR}/platform
    ${CMAKE_SOURCE_DIR}/third_party/avl_tree ${CMAKE_SOURCE_DIR}/third_party/utf8)
target_link_libraries(test_parse_cursor_native PRIVATE rxbvml rxpashim)
add_test(NAME rxparse_cursor_native_boundary COMMAND test_parse_cursor_native)
set_tests_properties(rxparse_cursor_native_boundary PROPERTIES
    LABELS "parse;rxpa;core;ownership;regression" TIMEOUT 0)
crexx_register_test_prep_targets(TESTS rxparse_cursor_native_boundary
    TARGETS test_parse_cursor_native)

if(CREXX_BUILD_LEGACY_RXC)
    add_executable(test_parse_cursor_imports EXCLUDE_FROM_ALL parse_cursor_imports.c)
    target_link_libraries(test_parse_cursor_imports PRIVATE rxclib)
    add_test(NAME rxparse_cursor_repeated_import COMMAND test_parse_cursor_imports)
    set_tests_properties(rxparse_cursor_repeated_import PROPERTIES
        LABELS "parse;compiler;metadata;core;regression" TIMEOUT 0)
    crexx_register_test_prep_targets(TESTS rxparse_cursor_repeated_import
        TARGETS test_parse_cursor_imports)
endif()

add_executable(test_parse_cursor_bytes EXCLUDE_FROM_ALL parse_cursor_bytes.c
    ${CMAKE_SOURCE_DIR}/interpreter/rxvmparse.c ${CMAKE_SOURCE_DIR}/platform/rxinteger.c)
target_compile_definitions(test_parse_cursor_bytes PRIVATE NUTF8=1)
target_compile_features(test_parse_cursor_bytes PRIVATE c_std_99)
target_include_directories(test_parse_cursor_bytes PRIVATE
    ${CMAKE_SOURCE_DIR}/interpreter ${CMAKE_SOURCE_DIR}/platform
    ${CMAKE_SOURCE_DIR}/binutils/include)
add_test(NAME rxparse_cursor_byte_units COMMAND test_parse_cursor_bytes)
set_tests_properties(rxparse_cursor_byte_units PROPERTIES
    LABELS "parse;core;portability;regression" TIMEOUT 0)
crexx_register_test_prep_targets(TESTS rxparse_cursor_byte_units TARGETS test_parse_cursor_bytes)

add_custom_target(cri07_rxpa_sdk_consumer_prereqs
        DEPENDS rxc rxas rxvm rxbvm crexx rxpa-contract library rxfnsg
                _hash _hash_static
                stats stats_static
                vector vector_static
                id id_static
                fs fs_static
                _platform _platform_static
                sqlite sqlite_static rxsqlite_address)

add_test(
        NAME rxpa_external_sdk_consumer
        COMMAND ${CMAKE_COMMAND}
                -DCREXX_BUILD_DIR=${CMAKE_BINARY_DIR}
                -DCREXX_VERSION=${CREXX_VERSION}
                -DCREXX_VERSION_CORE=${CREXX_VERSION_CORE}
                -DCREXX_VERSION_DISPLAY=${CREXX_VERSION_DISPLAY}
                -DCREXX_SOURCE_DIR=${CMAKE_SOURCE_DIR}
                -DCMAKE_GENERATOR_NAME=${CMAKE_GENERATOR}
                -DEXE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
                -DSTATIC_SUFFIX=${CMAKE_STATIC_LIBRARY_SUFFIX}
                -DPACKAGE_RELATIVE_DIR=${CREXX_CMAKE_PACKAGE_INSTALL_DIR}
                -DCONSUMER_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/external_sdk
                -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/rxpa_external_sdk_consumer_ws
                -DPARENT_SANITIZER_CACHE=${_sdk_sanitizer_cache}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_external_sdk_consumer.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpa_external_sdk_consumer PROPERTIES
        LABELS "install;package;rxpa;external-consumer;hash;crexx-rag;rcc-5d;rcc-5e;rcc-5f;stats;vector;packed;sqlite;native"
        RUN_SERIAL TRUE
        TIMEOUT 0)
crexx_register_test_prep_targets(
        TESTS rxpa_external_sdk_consumer
        TARGETS cri07_rxpa_sdk_consumer_prereqs stage-optional)

# Scan both providers together, including the Rexx owner of packedfloat.
# Keep the regression independent of any unrelated products in bin/.
set(_return_class_root "${CMAKE_CURRENT_BINARY_DIR}/imports/return-class")
crexx_add_import_root(rxpa_return_class_imports
        DIRECTORY "${_return_class_root}"
        FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
              "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
              "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
              "$<TARGET_FILE_DIR:stats>/rxstats.rxplugin"
              "$<TARGET_FILE_DIR:vector>/rxvector.rxplugin"
        DEPENDS library compiler_exit_bin rxfnsg stats vector)
add_test(
        NAME rxpa_native_return_class_import
        COMMAND ${CMAKE_COMMAND}
                -DRXC=$<TARGET_FILE:rxc>
                -DIMPORT_PATH=${_return_class_root}
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/rxpa_native_return_class_import.crexx
                -DOUTPUT_BASE=${CMAKE_CURRENT_BINARY_DIR}/rxpa_native_return_class_import
                -P ${CMAKE_CURRENT_SOURCE_DIR}/check_native_return_class_import.cmake)
set_tests_properties(rxpa_native_return_class_import PROPERTIES
        LABELS "compiler;rxpa;provider;metadata;class;regression;rcc-5f"
        TIMEOUT 0)

function(localize_test_plugin_output target)
    # Keep test-only plugins out of the shared release bin directory.
    set_target_properties(${target} PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )
endfunction()

# Native fixture compilers need declarations, never sibling fixture bytecode.
# Keep normal certified exits and track both published inputs and producer targets.
set(_rxpa_fixture_modules "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")
set(_rxpa_base_import_root "${CMAKE_CURRENT_BINARY_DIR}/imports/native-base")
crexx_add_import_root(rxpa_base_fixture_imports
        DIRECTORY "${_rxpa_base_import_root}" OUTPUT_VARIABLE _rxpa_base_import_files
        FILES ${_rxpa_fixture_modules} DEPENDS library compiler_exit_bin)
set(_rxpa_fixture_families dynlink callmethod functions classdecl)
set(_rxpa_fixture_providers _rxpa_dynlink _rxpa_callmethod _testfuncs_dynamic _rxpa_classdecl)
set(_rxpa_fixture_provider_names rx_rxpa_dynlink.rxplugin rx_rxpa_callmethod.rxplugin
        rx_testfuncs_dynamic.rxplugin rx_rxpa_classdecl.rxplugin)
foreach(_rxpa_import_index RANGE 0 3)
    list(GET _rxpa_fixture_families ${_rxpa_import_index} _rxpa_import_family)
    list(GET _rxpa_fixture_providers ${_rxpa_import_index} _rxpa_import_provider)
    list(GET _rxpa_fixture_provider_names ${_rxpa_import_index} _rxpa_import_name)
    set(_rxpa_${_rxpa_import_family}_import_root "${CMAKE_CURRENT_BINARY_DIR}/imports/native-${_rxpa_import_family}")
    crexx_add_import_root(rxpa_${_rxpa_import_family}_fixture_imports
            DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports/native-${_rxpa_import_family}"
            OUTPUT_VARIABLE _rxpa_${_rxpa_import_family}_import_files
            FILES ${_rxpa_fixture_modules} "$<TARGET_FILE_DIR:${_rxpa_import_provider}>/${_rxpa_import_name}"
            DEPENDS library compiler_exit_bin ${_rxpa_import_provider})
endforeach()

# One normal producer per checked-call fixture. Extra engine coverage is for
# the changed native frame/window mechanism, not a compiler-mode matrix.
add_dynamic_plugin_target(_rxpa_invoke_native PROVIDER_ID rxinvoketest rxpa_invocation_native.c)
add_static_plugin_target(_rxpa_invoke_native PROVIDER_ID rxinvoketest rxpa_invocation_native.c)
localize_test_plugin_output(_rxpa_invoke_native)
add_rxpa_provider_package(_rxpa_invoke_native
        PROVIDER_ID rxinvoketest
        OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/providers")
foreach(_invoke_case core native values)
    set(_invoke_program "${CMAKE_CURRENT_BINARY_DIR}/rxpa_invocation_${_invoke_case}")
    crexx_add_fixture_command(OUTPUT "${_invoke_program}-linked.rxbin"
        BYPRODUCTS "${_invoke_program}.rxas" "${_invoke_program}.rxbin"
        COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
            -i "${CMAKE_BINARY_DIR}/bin;${CMAKE_BINARY_DIR}/bin/providers;${CMAKE_CURRENT_BINARY_DIR}/providers"
            -o "${_invoke_program}" "${CMAKE_CURRENT_SOURCE_DIR}/rxpa_invocation_${_invoke_case}.crexx"
        COMMAND $<TARGET_FILE:rxas> "${_invoke_program}"
        COMMAND $<TARGET_FILE:rxlink> -s -o "${_invoke_program}-linked" "${_invoke_program}"
            "${CMAKE_BINARY_DIR}/bin/library"
        DEPENDS rxc rxas rxlink library compiler_exit_bin _rxpa_invoke_native
            "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
            "${CMAKE_CURRENT_SOURCE_DIR}/rxpa_invocation_${_invoke_case}.crexx"
        VERBATIM)
    add_custom_target(rxpa_invocation_${_invoke_case}_artifact
        DEPENDS "${_invoke_program}-linked.rxbin")
    foreach(_invoke_engine rxbvm rxtvm)
        if(TARGET ${_invoke_engine})
            add_test(NAME rxpa_invocation_${_invoke_case}_${_invoke_engine}
                COMMAND $<TARGET_FILE:${_invoke_engine}> "${_invoke_program}-linked")
            set_tests_properties(rxpa_invocation_${_invoke_case}_${_invoke_engine} PROPERTIES
                ENVIRONMENT "CREXX_PROVIDER_PATH=${CMAKE_CURRENT_BINARY_DIR}/providers"
                PASS_REGULAR_EXPRESSION "CHECKED_INVOCATION_.*_PASS" TIMEOUT 0
                LABELS "rxpa;core;ownership;component")
            crexx_register_test_prep_targets(TESTS rxpa_invocation_${_invoke_case}_${_invoke_engine}
                TARGETS rxpa_invocation_${_invoke_case}_artifact ${_invoke_engine})
        endif()
    endforeach()
endforeach()

function(enable_rxpa_test_vm_platform target)
    # These static-plugin harness VMs need the core socket symbols, but they
    # intentionally keep the historical no-TLS test configuration.
    target_sources(${target} PRIVATE $<TARGET_OBJECTS:rxvm_platform_notls_objects>
            $<TARGET_OBJECTS:crexx_build_identity>)
    if(WIN32)
        target_link_libraries(${target} ws2_32)
    endif()
endfunction()

# Create dynamic plugin module
add_dynamic_plugin_target(_rxpa_dynlink rxpa_dynlink.c)

# RCC-1/RCC-2 fixture: one stable provider identity with dynamic and static
# delivery forms published through the production provider-package helper.
add_dynamic_plugin_target(_rcc_provider rcc_provider.c)
add_static_plugin_target(_rcc_provider rcc_provider.c)
add_rxpa_provider_package(_rcc_provider
        OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/providers")

# CRI-17: a session-aware provider used from attached local-task workers.
# The controller and every worker must resolve the same declarative provider
# identity while owning a distinct RXPA V2 session.
add_dynamic_plugin_target(_cri17_attached
        PROVIDER_ID rx_cri17provider
        cri17_attached_provider.c)
add_static_plugin_target(_cri17_attached
        PROVIDER_ID rx_cri17provider
        cri17_attached_provider.c)
localize_test_plugin_output(_cri17_attached)
add_rxpa_provider_package(_cri17_attached
        OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/providers")

set(_cri17_attached_import_root "${CMAKE_CURRENT_BINARY_DIR}/imports/cri17_attached")
crexx_add_import_root(cri17_attached_provider_imports
        DIRECTORY "${_cri17_attached_import_root}"
        OUTPUT_VARIABLE _cri17_attached_import_files
        FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
                "$<TARGET_FILE_DIR:_cri17_attached>/rx_cri17provider.rxplugin"
        DEPENDS library classlib _cri17_attached)
add_custom_target(cri17_attached_provider_test ALL)
crexx_add_rexx_opt_matrix(
        NAME cri17_attached_provider
        LIMIT_LINK_CONCURRENCY
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/cri17_attached_provider.crexx
        TARGET_GROUP cri17_attached_provider_test
        IMPORT_PATHS "${_cri17_attached_import_root}"
        RXC_FLAGS -x --no-exe-import
        DEPENDS cri17_attached_provider_imports ${_cri17_attached_import_files} _cri17_attached_static
        RUNTIME_ARGS
                ${CMAKE_BINARY_DIR}/bin/library
                ${CMAKE_BINARY_DIR}/bin/classlib
        TEST_LABELS "interpreter;concurrency;rxpa;provider;cri-17;regression"
        REQUIRED_OUTPUT_REGEX
                "PASS: CRI-17 attached workers resolve distinct RXPA V2 sessions")
set_tests_properties(
        cri17_attached_provider_noopt
        cri17_attached_provider_opt
        PROPERTIES
        ENVIRONMENT "CREXX_PROVIDER_PATH=${CMAKE_CURRENT_BINARY_DIR}/providers")
# Keep native TLS/session isolation in the fast publication gate as well as
# overnight comprehensive QA; artifact prerequisites are already registered.
crexx_label_smoke_tests(cri17_attached_provider_noopt cri17_attached_provider_opt)

function(crexx_configure_cri17_attached_control TARGET_NAME)
    # The private VM header exposes C11 atomics to this test harness.
    target_compile_features(${TARGET_NAME} PRIVATE c_std_11)
    if(MSVC)
        target_compile_options(${TARGET_NAME} PRIVATE /experimental:c11atomics)
    endif()
    target_include_directories(${TARGET_NAME} PRIVATE
            ${CMAKE_SOURCE_DIR}/interpreter
            ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin
            ${CMAKE_SOURCE_DIR}/interpreter/rxvml
            ${CMAKE_SOURCE_DIR}/assembler
            ${CMAKE_SOURCE_DIR}/binutils/include
            ${CMAKE_SOURCE_DIR}/rxpa
            ${CMAKE_SOURCE_DIR}/platform
            ${CMAKE_SOURCE_DIR}/third_party/avl_tree
            ${CMAKE_SOURCE_DIR}/third_party/utf8)
    target_link_libraries(${TARGET_NAME} PRIVATE Threads::Threads)
    add_dependencies(${TARGET_NAME}
            cri17_attached_provider_noopt_artifact
            _cri17_attached
            library
            classlib)
    add_test(
            NAME ${TARGET_NAME}
            COMMAND ${TARGET_NAME}
                    ${CMAKE_CURRENT_BINARY_DIR}/cri17_attached_provider_noopt.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/providers
                    ${CMAKE_BINARY_DIR}/bin/library.rxbin
                    ${CMAKE_BINARY_DIR}/bin/classlib.rxbin
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${TARGET_NAME} PROPERTIES
            LABELS "interpreter;concurrency;rxpa;provider;cri-17;regression;negative"
            TIMEOUT 0)
endfunction()

add_executable(cri17_attached_provider_control-rxvml
        cri17_attached_provider_control.c)
target_link_libraries(cri17_attached_provider_control-rxvml PRIVATE rxvml)
crexx_configure_cri17_attached_control(
        cri17_attached_provider_control-rxvml)

add_executable(cri17_attached_provider_control-rxbvml
        cri17_attached_provider_control.c)
target_link_libraries(cri17_attached_provider_control-rxbvml PRIVATE rxbvml)
target_compile_definitions(cri17_attached_provider_control-rxbvml PRIVATE
        NTHREADED=1)
crexx_configure_cri17_attached_control(
        cri17_attached_provider_control-rxbvml)

set(_rcc_provider_import_root "${CMAKE_CURRENT_BINARY_DIR}/imports/rcc_provider")
crexx_add_import_root(rcc_provider_autoload_imports
        DIRECTORY "${_rcc_provider_import_root}"
        OUTPUT_VARIABLE _rcc_provider_import_files
        FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
                "$<TARGET_FILE_DIR:_rcc_provider>/rx_rcc_provider.rxplugin"
        DEPENDS library compiler_exit_bin _rcc_provider)
add_custom_target(rcc_provider_autoload_test ALL)
crexx_add_rexx_opt_matrix(
        NAME rcc_provider_autoload
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/rcc_provider.crexx
        TARGET_GROUP rcc_provider_autoload_test
        IMPORT_PATHS "${_rcc_provider_import_root}"
        RXC_FLAGS --no-exe-import
        DEPENDS rcc_provider_autoload_imports ${_rcc_provider_import_files} _rcc_provider_static
        TEST_LABELS "rxpa;provider;autoload")
# The optimized matrix deliberately stages the linked image under linked_opt/;
# exercise the explicit trusted-path route for that isolated container.
set_tests_properties(rcc_provider_autoload_opt PROPERTIES
        ENVIRONMENT "CREXX_PROVIDER_PATH=${CMAKE_CURRENT_BINARY_DIR}/providers")

add_test(
        NAME rcc_provider_wrong_identity_rejected
        COMMAND ${CMAKE_COMMAND}
                -DRUNNER=${CREXX_RXVM_EXECUTABLE}
                -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/rcc_provider_autoload_noopt.rxbin
                -DWRONG_PLUGIN=$<TARGET_FILE:_rxpa_dynlink>
                -DSCRATCH=${CMAKE_CURRENT_BINARY_DIR}/rcc_provider_rejection
                -P ${CMAKE_CURRENT_SOURCE_DIR}/check_provider_rejection.cmake)
set_tests_properties(rcc_provider_wrong_identity_rejected PROPERTIES
        LABELS "rxpa;provider;autoload;negative")

add_test(
        NAME rcc_provider_package_names
        COMMAND ${CMAKE_COMMAND}
                -DPROVIDER_DIR=${CMAKE_CURRENT_BINARY_DIR}/providers
                -DPROVIDER_ID=rx_rcc_provider
                -DSTATIC_SUFFIX=${CMAKE_STATIC_LIBRARY_SUFFIX}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/check_provider_package_names.cmake)
set_tests_properties(rcc_provider_package_names PROPERTIES
        LABELS "rxpa;provider;package")
crexx_register_test_prep_targets(
        TESTS rcc_provider_package_names
        TARGETS _rcc_provider _rcc_provider_static)

add_test(
        NAME rcc_provider_unused_import_elided
        COMMAND ${CMAKE_COMMAND}
                -DRXC=$<TARGET_FILE:rxc>
                -DRXAS=$<TARGET_FILE:rxas>
                -DRXLINK=$<TARGET_FILE:rxlink>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/rcc_provider_unused.crexx
                "-DIMPORT_PATH=${CMAKE_BINARY_DIR}/bin"
                -DSCRATCH=${CMAKE_CURRENT_BINARY_DIR}/rcc_provider_unused
                -P ${CMAKE_CURRENT_SOURCE_DIR}/check_unused_provider.cmake)
set_tests_properties(rcc_provider_unused_import_elided PROPERTIES
        LABELS "compiler;rxpa;provider;negative")
localize_test_plugin_output(_rxpa_dynlink)
add_dependencies(_rxpa_dynlink rxpa library rxvm rxc) # The test (not plugin) depends on rxpa, library, rxvm, and rxc

add_dynamic_plugin_target(_rxpa_invalid_manifest rxpa_invalid_manifest.c)
localize_test_plugin_output(_rxpa_invalid_manifest)
add_dependencies(_rxpa_invalid_manifest rxpa rxvm)

add_dynamic_plugin_target(_rxpa_bench_reentrant rxpa_call_kernel.c)
target_compile_definitions(_rxpa_bench_reentrant PRIVATE
        RXPA_BENCH_PROCESS_REENTRANT=1)
localize_test_plugin_output(_rxpa_bench_reentrant)

add_dynamic_plugin_target(_rxpa_bench_legacy rxpa_call_kernel.c)
localize_test_plugin_output(_rxpa_bench_legacy)

add_dynamic_plugin_target(_rxpa_bench_session rxpa_call_kernel.c)
target_compile_definitions(_rxpa_bench_session PRIVATE
        RXPA_BENCH_SESSION_AWARE=1)
localize_test_plugin_output(_rxpa_bench_session)

add_test(NAME rxpa_process_reentrant_manifest
        COMMAND $<TARGET_FILE:test_rxpa_concurrency>
                manifest
                $<TARGET_FILE_DIR:_rxpa_dynlink>
                $<TARGET_FILE_NAME:_rxpa_dynlink>)
set_tests_properties(rxpa_process_reentrant_manifest PROPERTIES
        LABELS "interpreter;worker;plugins;rxpa")
add_test(NAME rxpa_invalid_manifest_is_legacy
        COMMAND $<TARGET_FILE:test_rxpa_concurrency>
                invalid-manifest
                $<TARGET_FILE_DIR:_rxpa_invalid_manifest>
                $<TARGET_FILE_NAME:_rxpa_invalid_manifest>)
set_tests_properties(rxpa_invalid_manifest_is_legacy PROPERTIES
        LABELS "interpreter;worker;plugins;rxpa")
add_test(NAME rxpa_dynamic_context_ownership
        COMMAND $<TARGET_FILE:test_rxpa_concurrency>
                dynamic
                $<TARGET_FILE_DIR:_rxpa_dynlink>
                $<TARGET_FILE_NAME:_rxpa_dynlink>)
set_tests_properties(rxpa_dynamic_context_ownership PROPERTIES
        LABELS "interpreter;worker;plugins;rxpa")
crexx_label_concurrency_tests(SP01
        rxpa_process_reentrant_manifest
        rxpa_invalid_manifest_is_legacy
        rxpa_dynamic_context_ownership)

# Native declaration plugin used to prove RXPA class/interface metadata is
# visible to the compiler without a Rexx-side contract shim.
add_dynamic_plugin_target(_rxpa_classdecl rxpa_classdecl.c)
localize_test_plugin_output(_rxpa_classdecl)
add_dependencies(_rxpa_classdecl rxpa library rxvm rxc)

# Runnable C-only objects, unlike the metadata-only classdecl fixture above.
# The explicit four-tool matrix is not registered as a nested CTest aggregate
# until isolated sanitizer scheduling evidence is obtained in STEP-06.
add_dynamic_plugin_target(_rxpa_objects rxpa_objects.c)
add_static_plugin_target(_rxpa_objects rxpa_objects.c)
localize_test_plugin_output(_rxpa_objects)
add_rxpa_provider_package(_rxpa_objects
        OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/providers")
add_decl_plugin_target(_rxpa_objects rxpa_objects.c)
if(CREXX_BUILD_LEGACY_RXC)
    add_executable(rxc_objects_static EXCLUDE_FROM_ALL "${CMAKE_SOURCE_DIR}/compiler/rxc_main.c")
    target_include_directories(rxc_objects_static PRIVATE ${CMAKE_SOURCE_DIR}/platform)
    configure_linker_for_decl_lib(rxc_objects_static _rxpa_objects)
    target_link_libraries(rxc_objects_static rxclib _rxpa_objects_decl)
endif()
foreach(engine IN ITEMS rxbvm rxtvm)
    if(engine STREQUAL "rxtvm" AND MSVC)
        continue()
    endif()
    set(object_vm objects_${engine})
    add_executable(${object_vm} EXCLUDE_FROM_ALL
            ${CMAKE_SOURCE_DIR}/interpreter/rxvmmain.c
            $<TARGET_OBJECTS:${engine}_core_objects>)
    target_compile_features(${object_vm} PRIVATE c_std_11)
    if(MSVC)
        target_compile_options(${object_vm} PRIVATE /experimental:c11atomics)
    endif()
    if(engine STREQUAL "rxbvm")
        target_compile_definitions(${object_vm} PRIVATE NTHREADED=1)
    endif()
    configure_linker_for_static_lib(${object_vm} _rxpa_objects)
    # The linked Level G library uses rxfs for optional LLM provider discovery.
    configure_linker_for_static_lib(${object_vm} fs)
    enable_rxpa_test_vm_platform(${object_vm})
    target_link_libraries(${object_vm} rxvmplugin rxvmref rxbin mc_decimal_manual
            avl_tree rxpa rxpashim _rxpa_objects_static)
    target_include_directories(${object_vm} PRIVATE
            ${CMAKE_SOURCE_DIR}/interpreter ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin
            ${CMAKE_SOURCE_DIR}/binutils/include ${CMAKE_SOURCE_DIR}/assembler
            ${CMAKE_SOURCE_DIR}/rxpa ${CMAKE_SOURCE_DIR}/platform
            ${CMAKE_SOURCE_DIR}/third_party/avl_tree ${CMAKE_SOURCE_DIR}/third_party/utf8 ${CMAKE_SOURCE_DIR}/interpreter/rxvml)
endforeach()

# Scan only declared metadata, never sibling RXBIN outputs being written by
# parallel fixture producers. Stage the actual provider target, not its
# undeclared POST_BUILD package copy, so a missing import is recoverable.
set(_rxpa_object_import_root "${CMAKE_CURRENT_BINARY_DIR}/imports/rxpa_objects")
crexx_add_import_root(rxpa_objects_imports
        DIRECTORY "${_rxpa_object_import_root}"
        OUTPUT_VARIABLE _rxpa_object_import_files
        FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
                "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
                "$<TARGET_FILE_DIR:_rxpa_objects>/rx_rxpa_objects.rxplugin"
        DEPENDS library classlib compiler_exit_bin _rxpa_objects)

# Individual VM regressions build their artifacts through the normal QA prep
# targets. CTest itself launches one VM per case: no nested build or matrix.
# The larger explicit toolchain/package scripts remain unregistered aggregates.
set(_object_artifacts)
foreach(fixture IN ITEMS rxpa_objects rxpa_objects_class_only rxpa_objects_workers rxpa_objects_text_worker)
    foreach(mode IN ITEMS noopt opt)
        set(_object_flags)
        if(mode STREQUAL "noopt")
            set(_object_flags -n)
        endif()
        set(_object_program "${CMAKE_CURRENT_BINARY_DIR}/${fixture}_${mode}")
        # Only bytecode crosses the donor boundary. Native declaration and
        # runtime provider targets remain prerequisites in the native tree.
        crexx_add_fixture_command(OUTPUT "${_object_program}-linked.rxbin"
                BYPRODUCTS "${_object_program}.rxas" "${_object_program}.rxbin"
                COMMAND $<TARGET_FILE:rxc> --no-exe-import ${_object_flags}
                        -i "${_rxpa_object_import_root}"
                        -o "${_object_program}" "${CMAKE_CURRENT_SOURCE_DIR}/${fixture}.crexx"
                COMMAND $<TARGET_FILE:rxas> -o "${_object_program}" "${_object_program}"
                COMMAND $<TARGET_FILE:rxlink> -o "${_object_program}-linked" "${_object_program}"
                        "${CMAKE_BINARY_DIR}/bin/library"
                        "${CMAKE_BINARY_DIR}/bin/classlib"
                        "${CMAKE_BINARY_DIR}/bin/rxfnsg"
                DEPENDS rxc rxas rxlink compiler_exit_bin _rxpa_objects library classlib rxfnsg
                        rxpa_objects_imports ${_rxpa_object_import_files}
                        "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
                        "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                        "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
                        "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
                        "${CMAKE_CURRENT_SOURCE_DIR}/${fixture}.crexx"
                VERBATIM)
        list(APPEND _object_artifacts "${_object_program}-linked.rxbin")
        foreach(engine IN ITEMS rxbvm rxtvm)
            if(NOT TARGET objects_${engine})
                continue()
            endif()
            foreach(delivery IN ITEMS dynamic static)
                set(_object_runner ${engine})
                if(delivery STREQUAL "static")
                    set(_object_runner objects_${engine})
                endif()
                set(_object_test "${fixture}_${delivery}_${engine}_${mode}")
                add_test(NAME ${_object_test}
                        COMMAND $<TARGET_FILE:${_object_runner}> "${_object_program}-linked")
                set_tests_properties(${_object_test} PROPERTIES
                        LABELS "rxpa;native-objects;classes;regression;${delivery};optimizer-parity"
                        ENVIRONMENT "CREXX_PROVIDER_PATH=${CMAKE_CURRENT_BINARY_DIR}/providers"
                        FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:|ERROR:"
                        TIMEOUT 0)
                if(fixture STREQUAL "rxpa_objects_workers" OR fixture STREQUAL "rxpa_objects_text_worker")
                    set_tests_properties(${_object_test} PROPERTIES PROCESSORS 3)
                endif()
                crexx_register_test_prep_targets(TESTS ${_object_test}
                        TARGETS rxpa_objects_artifacts ${_object_runner})
            endforeach()
        endforeach()
    endforeach()
endforeach()
add_custom_target(rxpa_objects_artifacts ALL DEPENDS ${_object_artifacts})

# Native-to-cREXX callback fixture. The native procedure synchronously calls a
# descriptor-checked method on the interface object supplied by Rexx.
add_dynamic_plugin_target(_rxpa_callmethod rxpa_callmethod.c)
add_static_plugin_target(_rxpa_callmethod rxpa_callmethod.c)
localize_test_plugin_output(_rxpa_callmethod)
add_dependencies(_rxpa_callmethod rxpa library rxvm rxc)

add_custom_target(rxpa_callmethod_run ALL)
crexx_add_rexx_opt_matrix(
        NAME rxpa_callmethod_run
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_callmethod.crexx
        TARGET_GROUP rxpa_callmethod_run
        IMPORT_PATHS "${_rxpa_callmethod_import_root}"
        RXC_FLAGS --no-exe-import
        DEPENDS library _rxpa_callmethod rxpa_callmethod_fixture_imports
            ${_rxpa_callmethod_import_files} ${_rxpa_fixture_modules}
        RUNTIME_ARGS rx_rxpa_callmethod ${CMAKE_BINARY_DIR}/bin/library
        TEST_LABELS "interpreter;rxpa;callback;classes;regression"
        REQUIRED_OUTPUT_REGEX
                "PASS: RXPA CALLMETHOD invokes a cREXX object method"
        FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")

# Reuse the unstripped noopt image for independent callback source observations.
set_tests_properties(rxpa_callmethod_run_opt rxpa_callmethod_run_noopt PROPERTIES
        ENVIRONMENT "CREXX_PROVIDER_PATH=$<TARGET_FILE_DIR:_rxpa_callmethod>")
foreach(_callback_diag_vm rxbvm rxtvm)
    if(TARGET ${_callback_diag_vm})
        set(_callback_diag_test callmethod_diagnostics_${_callback_diag_vm})
        add_test(NAME ${_callback_diag_test} COMMAND ${CMAKE_COMMAND}
                -DRUNNER=$<TARGET_FILE:${_callback_diag_vm}>
                -DBINARY=${CMAKE_CURRENT_BINARY_DIR}/rxpa_callmethod_run_noopt.rxbin
                -DPROVIDER=$<TARGET_FILE:_rxpa_callmethod>
                -DLIBRARY=${CMAKE_BINARY_DIR}/bin/library.rxbin
                -P ${CMAKE_CURRENT_SOURCE_DIR}/run_callmethod_diagnostics.cmake)
        set_tests_properties(${_callback_diag_test} PROPERTIES TIMEOUT 0
                ENVIRONMENT "CREXX_PROVIDER_PATH=$<TARGET_FILE_DIR:_rxpa_callmethod>"
                LABELS "interpreter;rxpa;callback;signal;diagnostics;regression")
        crexx_register_test_prep_targets(TESTS ${_callback_diag_test} TARGETS
                ${_callback_diag_vm} rxpa_callmethod_run_noopt_artifact _rxpa_callmethod library)
    endif()
endforeach()

# Compiler-facing signature validation fixture. The deliberately malformed
# declarations are never invoked; they exercise import diagnostics alongside
# three valid declarations that compile and run through both VM engines.
add_dynamic_plugin_target(_rxpa_bad_signatures NO_CONTRACT rxpa_bad_signatures.c)
localize_test_plugin_output(_rxpa_bad_signatures)
add_dependencies(_rxpa_bad_signatures rxpa library rxvm rxbvm rxc rxas)

# Create a version of rxc that statically links the _rxpa_static library
if(CREXX_BUILD_LEGACY_RXC)
    # Create static link module for rxc
    # The static declaration library
    add_decl_plugin_target(_rxpalink rxpa_staticlink.c)
    # The static link test - a version of rxc that statically links the _rxpa_decl library
    add_executable(rxc_staticlink "${CMAKE_SOURCE_DIR}/compiler/rxc_main.c")
    target_include_directories(rxc_staticlink PRIVATE ${CMAKE_SOURCE_DIR}/platform)
    # Ensure the linker includes the plugin
    configure_linker_for_decl_lib(rxc_staticlink _rxpalink)
    # Add the dependencies and link libraries
    add_dependencies(rxc_staticlink rxclib _rxpalink_decl rxpa library rxvm)
    target_link_libraries(rxc_staticlink rxclib _rxpalink_decl)

    add_decl_plugin_target(_rxpa_classdecl_static rxpa_classdecl.c)
    add_executable(rxc_classdecl_static "${CMAKE_SOURCE_DIR}/compiler/rxc_main.c")
    target_include_directories(rxc_classdecl_static PRIVATE ${CMAKE_SOURCE_DIR}/platform)
    configure_linker_for_decl_lib(rxc_classdecl_static _rxpa_classdecl_static)
    add_dependencies(rxc_classdecl_static rxclib _rxpa_classdecl_static_decl rxpa library rxvm)
    target_link_libraries(rxc_classdecl_static rxclib _rxpa_classdecl_static_decl)
endif()

# Create static link module for rxvm
# The static definition library
add_static_plugin_target(_rxpalink rxpa_staticlink.c)

# Create a version of rxvm that statically links the _rxpa_static library
# Basic Build
add_executable(testvm
        ${CMAKE_SOURCE_DIR}/interpreter/rxvmmain.c
        $<TARGET_OBJECTS:${CREXX_DEFAULT_VM_CORE_OBJECT_TARGET}>)
target_compile_features(testvm PRIVATE c_std_11)
if(MSVC)
    target_compile_options(testvm PRIVATE /experimental:c11atomics)
endif()
if(CREXX_DEFAULT_VM_USES_SWITCH)
    target_compile_definitions(testvm PRIVATE NTHREADED=1)
endif()

# Set the performance properties
# set_property(TARGET testvm PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
# set_property(TARGET testvm PROPERTY INTERPROCEDURAL_OPTIMIZATION_DEBUG FALSE)
# set_property(TARGET testvm PROPERTY INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL TRUE)
# Ensure the linker includes the plugin
configure_linker_for_static_lib(testvm _rxpalink)
enable_rxpa_test_vm_platform(testvm)
# Add the dependencies and link libraries
add_dependencies(testvm avl_tree rxpa platform _rxpalink_static)
target_link_libraries(testvm rxvmplugin rxvmref rxbin mc_decimal_manual avl_tree rxpa rxpashim _rxpalink_static)
target_include_directories(testvm PRIVATE
        ${CMAKE_SOURCE_DIR}/interpreter
        ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin
        ${CMAKE_SOURCE_DIR}/binutils/include
        ${CMAKE_SOURCE_DIR}/assembler
        ${CMAKE_SOURCE_DIR}/rxpa
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/third_party/avl_tree
        ${CMAKE_SOURCE_DIR}/third_party/utf8
        ${CMAKE_SOURCE_DIR}/interpreter/rxvml)

add_custom_target(rxpa_dynlink_run ALL)
crexx_add_rexx_opt_matrix(
        NAME rxpa_dynlink_run
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_dynlink.crexx
        TARGET_GROUP rxpa_dynlink_run
        IMPORT_PATHS "${_rxpa_dynlink_import_root}"
        RXC_FLAGS --no-exe-import
        DEPENDS library _rxpa_dynlink rxpa_dynlink_fixture_imports
            ${_rxpa_dynlink_import_files} ${_rxpa_fixture_modules}
        RUNTIME_ARGS rx_rxpa_dynlink ${CMAKE_BINARY_DIR}/bin/library
)

if(CREXX_BUILD_LEGACY_RXC)
    add_custom_target(rxpa_staticlink_run ALL)
    crexx_add_rexx_opt_matrix(
            NAME rxpa_staticlink_run
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_staticlink.crexx
            TARGET_GROUP rxpa_staticlink_run
            COMPILER_TARGET rxc_staticlink
            IMPORT_PATHS "${_rxpa_base_import_root}"
            RXC_FLAGS --no-exe-import
            DEPENDS library compiler_exit_bin rxpa_base_fixture_imports
                ${_rxpa_base_import_files} ${_rxpa_fixture_modules}
            RUNNER testvm
            RUNTIME_ARGS ${CMAKE_BINARY_DIR}/bin/library
    )
endif()

# Enable testing functionality
enable_testing()

if(CREXX_BUILD_LEGACY_RXC)
    set(_rxpa_sig_diag_rxc "$<TARGET_FILE:rxc>")
    if(TARGET rxc-legacy)
        set(_rxpa_sig_diag_rxc "$<TARGET_FILE:rxc-legacy>")
    endif()
    add_test(
            NAME rxpa_signature_diagnostics
            COMMAND ${CMAKE_COMMAND}
                    -DRXC=${_rxpa_sig_diag_rxc}
                    -DRXAS=$<TARGET_FILE:rxas>
                    -DRXVM=${CREXX_RXVM_EXECUTABLE}
                    -DRXBVM=$<TARGET_FILE:rxbvm>
                    -DLIBRARY=${CMAKE_BINARY_DIR}/bin
                    -DPLUGIN_DIR=$<TARGET_FILE_DIR:_rxpa_bad_signatures>
                    -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                    -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/rxpa_signature_diagnostics_ws
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_signature_diagnostics.cmake
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(rxpa_signature_diagnostics PROPERTIES
            LABELS "compiler;diagnostics;rxpa;runtime;optimizer"
            # Run nested compiler and VM processes without competing test groups.
            RUN_SERIAL TRUE
            TIMEOUT 0)
endif()

foreach(_mode IN ITEMS noopt opt)
    set(_mode_flag)
    if(_mode STREQUAL "noopt")
        set(_mode_flag -n)
    endif()

    add_test(
            NAME rxpa_dynlink_compile_${_mode}
            COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${_rxpa_dynlink_import_root}" ${_mode_flag} -o rxpa_dynlink_compile_${_mode} ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_dynlink
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )

    if(CREXX_BUILD_LEGACY_RXC)
        add_test(
                NAME rxpa_staticlink_compile_${_mode}
                COMMAND rxc_staticlink --no-exe-import -i "${_rxpa_base_import_root}" ${_mode_flag} -o rxpa_staticlink_compile_${_mode} ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_staticlink
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        )
    endif()

    add_test(
            NAME rxpa_classdecl_dynamic_compile_${_mode}
            COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${_rxpa_classdecl_import_root}" ${_mode_flag} -o rxpa_classdecl_dynamic_compile_${_mode} ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_classdecl.crexx
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )

    if(CREXX_BUILD_LEGACY_RXC)
        add_test(
                NAME rxpa_classdecl_static_compile_${_mode}
                COMMAND $<TARGET_FILE:rxc_classdecl_static> --no-exe-import -i "${_rxpa_base_import_root}" ${_mode_flag} -o rxpa_classdecl_static_compile_${_mode} ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_classdecl.crexx
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        )
    endif()
endforeach()

crexx_label_smoke_tests(rxpa_dynlink_run_noopt PREP_TARGETS rxc)
if(CREXX_BUILD_LEGACY_RXC)
    crexx_label_smoke_tests(rxpa_staticlink_run_noopt rxpa_classdecl_static_compile_opt
        PREP_TARGETS rxc_classdecl_static)
endif()

# Function Tests
# Create dynamic plugin module
add_dynamic_plugin_target(_testfuncs_dynamic rxpa_functests.c)
localize_test_plugin_output(_testfuncs_dynamic)
add_dependencies(_testfuncs_dynamic rxpa library rxvm rxc) # The test (not plugin) depends on rxpa, library, rxvm, and rxc

# Create static plugin module for rxvm
# Both forms satisfy the provider identity in the shared import contract.
add_static_plugin_target(_testfuncs PROVIDER_ID rx_testfuncs_dynamic rxpa_functests.c)

# Create a version of rxvm that statically links the _testfuncs_static library
# Basic Build
add_executable(funcvm
        ${CMAKE_SOURCE_DIR}/interpreter/rxvmmain.c
        $<TARGET_OBJECTS:${CREXX_DEFAULT_VM_CORE_OBJECT_TARGET}>)
target_compile_features(funcvm PRIVATE c_std_11)
if(MSVC)
    target_compile_options(funcvm PRIVATE /experimental:c11atomics)
endif()
if(CREXX_DEFAULT_VM_USES_SWITCH)
    target_compile_definitions(funcvm PRIVATE NTHREADED=1)
endif()
# Set the performance properties
# set_property(TARGET funcvm PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
# set_property(TARGET funcvm PROPERTY INTERPROCEDURAL_OPTIMIZATION_DEBUG FALSE)
# set_property(TARGET funcvm PROPERTY INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL TRUE)
# Ensure the linker includes the plugin
configure_linker_for_static_lib(funcvm _testfuncs PROVIDER_ID rx_testfuncs_dynamic)
configure_linker_for_static_lib(funcvm _rxpa_callmethod)
enable_rxpa_test_vm_platform(funcvm)
# Add the dependencies and link libraries
add_dependencies(funcvm avl_tree rxpa platform _testfuncs_static
        _rxpa_callmethod_static)
target_link_libraries(funcvm rxvmplugin rxvmref rxbin mc_decimal_manual avl_tree rxpa rxpashim _testfuncs_static)
target_include_directories(funcvm PRIVATE
        ${CMAKE_SOURCE_DIR}/interpreter
        ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin
        ${CMAKE_SOURCE_DIR}/binutils/include
        ${CMAKE_SOURCE_DIR}/assembler
        ${CMAKE_SOURCE_DIR}/rxpa
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/third_party/avl_tree
        ${CMAKE_SOURCE_DIR}/third_party/utf8
        ${CMAKE_SOURCE_DIR}/interpreter/rxvml)

add_custom_target(rxpa_callmethod_static_run ALL)
crexx_add_rexx_opt_matrix(
        NAME rxpa_callmethod_static_run
        SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/rxpa_callmethod.crexx
        TARGET_GROUP rxpa_callmethod_static_run
        IMPORT_PATHS "${_rxpa_callmethod_import_root}"
        RXC_FLAGS --no-exe-import
        DEPENDS library funcvm _rxpa_callmethod rxpa_callmethod_fixture_imports
            ${_rxpa_callmethod_import_files} ${_rxpa_fixture_modules}
        RUNNER funcvm
        RUNTIME_ARGS ${CMAKE_BINARY_DIR}/bin/library
        TEST_LABELS "interpreter;rxpa;callback;classes;static;regression"
        REQUIRED_OUTPUT_REGEX
                "PASS: RXPA CALLMETHOD invokes a cREXX object method"
        FORBIDDEN_OUTPUT_REGEX "FAIL:|PANIC:")

# Additional functional tests (of callback functions)
set(FUNC_TESTS
        signal_funcs
        string_funcs
        int_funcs
        float_funcs
        array_push_funcs
        native_payload_funcs
        native_unwind_funcs
)
set(OUTPUTS
        Signal
        OK
        OK
        OK
        OK
        OK
        "PASS: Native Signal Call Mapping"
)

list(LENGTH FUNC_TESTS num_tests)
math(EXPR num_tests "${num_tests} - 1") # Correct upper bound for RANGE
foreach(idx RANGE 0 ${num_tests})  # Iterate from 0 to len-1
    list(GET FUNC_TESTS ${idx} _rexxtest)
    list(GET OUTPUTS ${idx} _expected_output)
    set(_rexxtest_source ${_rexxtest}.crexx)
    set(_runtime_expectations)
    if(_rexxtest STREQUAL "signal_funcs")
        list(APPEND _runtime_expectations
                EXPECTED_EXIT_CODE 3
                EXPECTED_FAILURE_DESCRIPTION "native SIGNAL ERROR message"
                REQUIRED_OUTPUT_REGEX
                    "PANIC: .*\\(SIGNAL ERROR\\)"
                FORBIDDEN_OUTPUT_REGEX
                    "Error - should not reach here"
        )
    endif()
    add_custom_target(rxpa_${_rexxtest}_dynamic ALL)
    crexx_add_rexx_opt_matrix(
            NAME rxpa_${_rexxtest}_dynamic
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/${_rexxtest_source}
            TARGET_GROUP rxpa_${_rexxtest}_dynamic
            IMPORT_PATHS "${_rxpa_functions_import_root}"
            RXC_FLAGS --no-exe-import
            DEPENDS library funcvm _testfuncs_dynamic rxpa_functions_fixture_imports
                ${_rxpa_functions_import_files} ${_rxpa_fixture_modules}
            RUNTIME_ARGS rx_testfuncs_dynamic ${CMAKE_BINARY_DIR}/bin/library
            ${_runtime_expectations}
    )
    if(NOT _rexxtest STREQUAL "signal_funcs")
        set_tests_properties(
                rxpa_${_rexxtest}_dynamic_noopt
                rxpa_${_rexxtest}_dynamic_opt
                PROPERTIES PASS_REGULAR_EXPRESSION ".*${_expected_output}.*"
        )
    endif()

    add_custom_target(rxpa_${_rexxtest}_static ALL)
    set_tests_properties(rxpa_${_rexxtest}_dynamic_opt rxpa_${_rexxtest}_dynamic_noopt PROPERTIES
            ENVIRONMENT "CREXX_PROVIDER_PATH=$<TARGET_FILE_DIR:_testfuncs_dynamic>")
    crexx_add_rexx_opt_matrix(
            NAME rxpa_${_rexxtest}_static
            SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/${_rexxtest_source}
            TARGET_GROUP rxpa_${_rexxtest}_static
            IMPORT_PATHS "${_rxpa_functions_import_root}"
            RXC_FLAGS --no-exe-import
            DEPENDS library funcvm _testfuncs_dynamic rxpa_functions_fixture_imports
                ${_rxpa_functions_import_files} ${_rxpa_fixture_modules}
            RUNNER funcvm
            RUNTIME_ARGS ${CMAKE_BINARY_DIR}/bin/library
            ${_runtime_expectations}
    )
    if(NOT _rexxtest STREQUAL "signal_funcs")
        set_tests_properties(
                rxpa_${_rexxtest}_static_noopt
                rxpa_${_rexxtest}_static_opt
                PROPERTIES PASS_REGULAR_EXPRESSION ".*${_expected_output}.*"
        )
    endif()

endforeach()

crexx_label_smoke_tests(
        rxpa_signal_funcs_dynamic_noopt
        rxpa_native_payload_funcs_dynamic_noopt
        rxpa_native_unwind_funcs_dynamic_noopt
)

if(CREXX_VM_PROFILING)
    foreach(_vm_target rxvm)
        if(_vm_target STREQUAL "rxvm")
            set(_vm_executable "${CREXX_RXVM_EXECUTABLE}")
        else()
            set(_vm_executable "$<TARGET_FILE:${_vm_target}>")
        endif()
        add_test(
                NAME ${_vm_target}callcensusnativeunwind
                COMMAND ${CMAKE_COMMAND}
                        "-DVM=${_vm_executable}"
                        "-DINPUT=${CMAKE_CURRENT_BINARY_DIR}/rxpa_native_unwind_funcs_dynamic_noopt.rxbin"
                        "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${_vm_target}-call-census-native-unwind.csv"
                        "-DCASE=native_unwind"
                        "-DRUNTIME_ARGS=rx_testfuncs_dynamic;${CMAKE_BINARY_DIR}/bin/library"
                        -P ${CMAKE_SOURCE_DIR}/interpreter/tests/check_vm_call_census.cmake)
        set_tests_properties(${_vm_target}callcensusnativeunwind PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
                LABELS "interpreter;profiling;call-census;rxpa")
    endforeach()
endif()


crexx_register_test_prep_targets(
    TESTS rxpa_native_return_class_import
    TARGETS rxc rxpa_return_class_imports)
crexx_register_test_prep_targets(
    TESTS rcc_provider_unused_import_elided
    TARGETS rxc rxas rxlink library _rcc_provider _rcc_provider_static)

crexx_register_test_prep_targets(
    TESTS rcc_provider_wrong_identity_rejected
    TARGETS rcc_provider_autoload_test _rxpa_dynlink rxvm)

if(CREXX_BUILD_LEGACY_RXC)
    set(_rxpa_sig_diag_rxc_tgt rxc)
    if(TARGET rxc-legacy)
        set(_rxpa_sig_diag_rxc_tgt rxc-legacy)
    endif()
    crexx_register_test_prep_targets(
        TESTS rxpa_signature_diagnostics
        TARGETS ${_rxpa_sig_diag_rxc_tgt} rxas rxvm rxbvm library classlib _rxpa_bad_signatures)
endif()

crexx_register_test_prep_targets(
    TESTS rxpa_external_sdk_consumer
    TARGETS stage-product)

# Native owners must be known before their executables exist.
crexx_register_test_prep_targets(TESTS cri17_attached_provider_control-rxbvml TARGETS cri17_attached_provider_control-rxbvml)
crexx_register_test_prep_targets(TESTS cri17_attached_provider_control-rxvml TARGETS cri17_attached_provider_control-rxvml)
crexx_register_test_prep_targets(TESTS rxpa_process_reentrant_manifest rxpa_dynamic_context_ownership
    TARGETS test_rxpa_concurrency _rxpa_dynlink)
crexx_register_test_prep_targets(TESTS rxpa_invalid_manifest_is_legacy
    TARGETS test_rxpa_concurrency _rxpa_invalid_manifest)
foreach(_qa_mode noopt opt)
    crexx_register_test_prep_targets(TESTS rxpa_dynlink_compile_${_qa_mode} TARGETS rxc _rxpa_dynlink library rxpa_dynlink_fixture_imports)
    crexx_register_test_prep_targets(TESTS rxpa_classdecl_dynamic_compile_${_qa_mode} TARGETS rxc _rxpa_classdecl library rxpa_classdecl_fixture_imports)
    if(CREXX_BUILD_LEGACY_RXC)
        crexx_register_test_prep_targets(TESTS rxpa_staticlink_compile_${_qa_mode} TARGETS rxc_staticlink library rxpa_base_fixture_imports)
        crexx_register_test_prep_targets(TESTS rxpa_classdecl_static_compile_${_qa_mode} TARGETS rxc_classdecl_static library rxpa_base_fixture_imports)
    endif()
endforeach()

# Read-only registration capture and native RXBIN delivery, including the
# actual static DECL_ONLY tables used by a host exporting for a foreign target.
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(check_rxpa_contract_image check_contract_image.c)
    target_compile_features(check_rxpa_contract_image PRIVATE c_std_11)
    target_link_libraries(check_rxpa_contract_image PRIVATE rxbin)
    add_library(rxpa_contract_no_init MODULE provider-package-copy/dependency.c)
    set_target_properties(rxpa_contract_no_init PROPERTIES PREFIX "" SUFFIX ".rxplugin")
    add_rxpa_decl_contract_target(rxpa_contract_fs_table_host rxfs
        "${CMAKE_SOURCE_DIR}/lib/plugins/fs/rxfs.c")
    add_rxpa_decl_contract_target(rxpa_contract_objects_table_host rx_rxpa_objects rxpa_objects.c)
    add_dynamic_plugin_target(rxpa_contract_probe contract_probe.c)
    localize_test_plugin_output(rxpa_contract_probe)
    set_target_properties(check_rxpa_contract_image rxpa_contract_no_init rxpa_contract_probe
        rxpa_contract_fs_table_host rxpa_contract_fs_table_host_table
        rxpa_contract_objects_table_host rxpa_contract_objects_table_host_table
        PROPERTIES EXCLUDE_FROM_ALL TRUE)
    add_test(NAME rxpa_contract_export
        COMMAND check_rxpa_contract_image
            "$<TARGET_FILE:rxpa-contract>" "$<TARGET_FILE:rxdas>"
            "$<TARGET_FILE:fs>" "$<TARGET_FILE:rxpa_contract_fs_table_host>"
            "$<TARGET_FILE:_rxpa_objects>" "$<TARGET_FILE:rxpa_contract_objects_table_host>"
            "$<TARGET_FILE:rxpa_contract_probe>" "$<TARGET_FILE:rxpa_contract_no_init>")
    set_tests_properties(rxpa_contract_export PROPERTIES TIMEOUT 0
        LABELS "rxpa;provider;binutils;metadata;regression")
    crexx_register_test_prep_targets(TESTS rxpa_contract_export TARGETS
        rxpa-contract rxdas check_rxpa_contract_image fs _rxpa_objects rxpa_contract_fs_table_host
        rxpa_contract_objects_table_host rxpa_contract_probe rxpa_contract_no_init)
endif()

crexx_finalize_directory_qa_tiers()
