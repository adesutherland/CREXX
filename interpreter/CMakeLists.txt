cmake_minimum_required(VERSION 3.24)

project(Interpreter C)

include(${CMAKE_SOURCE_DIR}/cmake/CrexxLinkedRuntime.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxConcurrencyTests.cmake)
find_package(Threads REQUIRED)

# Normal product tests exercise the local tools. The focused ASan pair
# assembles standalone inputs with the donor's installed bootstrap tools.
set(_qa_compiler rxc)
set(_qa_assembler rxas)
set(_qa_linker rxlink)
set(_qa_disassembler rxdas)
if(CREXX_QA_RXVM_ONLY)
    if(NOT CREXX_QA_AUDIT_NATIVE_SOURCES OR NOT TARGET crexx-host-rxas)
        message(FATAL_ERROR "RXVM-only QA requires ASan and the ordinary bootstrap")
    endif()
    crexx_resolve_producer(_qa_compiler rxc)
    crexx_resolve_producer(_qa_assembler rxas)
    crexx_resolve_producer(_qa_linker rxlink)
    crexx_resolve_producer(_qa_disassembler rxdas)
    set(_qa_forge_options --no-stdlib)
endif()

set(CMAKE_C_STANDARD 11) # required by the concurrency atomics
set(CMAKE_C_STANDARD_REQUIRED ON)
if(MSVC)
    # Visual Studio exposes its C11 atomic implementation behind this switch.
    add_compile_options($<$<COMPILE_LANGUAGE:C>:/experimental:c11atomics>)
    set(CMAKE_C_FLAGS_RELEASE "/O2 /Ob2 /DNDEBUG")
else()
    set(CMAKE_C_FLAGS_RELEASE "-O3 -DNDEBUG") # Can do more I am sure but this is about as good as it get in practice
endif()
option(CREXX_VM_PROFILING
        "Compile timing and dynamic sequence profiling into the VM (runtime default remains off)"
        OFF)
set(CREXX_VM_HANDLER_PANEL "profile-20" CACHE STRING
        "VM instruction handler placement panel")
set_property(CACHE CREXX_VM_HANDLER_PANEL PROPERTY STRINGS
        all-inline all-outline profile-5 profile-10 profile-15 profile-20
        profile-30 max-eligible)
if(CREXX_VM_HANDLER_PANEL STREQUAL "all-inline")
    set(CREXX_VM_HANDLER_PANEL_VALUE 0)
elseif(CREXX_VM_HANDLER_PANEL STREQUAL "all-outline")
    set(CREXX_VM_HANDLER_PANEL_VALUE 1)
elseif(CREXX_VM_HANDLER_PANEL STREQUAL "profile-5")
    set(CREXX_VM_HANDLER_PANEL_VALUE 5)
elseif(CREXX_VM_HANDLER_PANEL STREQUAL "profile-10")
    set(CREXX_VM_HANDLER_PANEL_VALUE 10)
elseif(CREXX_VM_HANDLER_PANEL STREQUAL "profile-15")
    set(CREXX_VM_HANDLER_PANEL_VALUE 15)
elseif(CREXX_VM_HANDLER_PANEL STREQUAL "profile-20")
    set(CREXX_VM_HANDLER_PANEL_VALUE 20)
elseif(CREXX_VM_HANDLER_PANEL STREQUAL "profile-30")
    set(CREXX_VM_HANDLER_PANEL_VALUE 30)
elseif(CREXX_VM_HANDLER_PANEL STREQUAL "max-eligible")
    set(CREXX_VM_HANDLER_PANEL_VALUE 90)
else()
    message(FATAL_ERROR
            "CREXX_VM_HANDLER_PANEL must be all-inline, all-outline, profile-5, profile-10, profile-15, profile-20, profile-30, or max-eligible")
endif()
message(STATUS "cREXX VM handler panel: ${CREXX_VM_HANDLER_PANEL}")

if(CREXX_DEFAULT_VM_TARGET STREQUAL "rxtvm" AND NOT CREXX_THREADED_VM_SUPPORTED)
    message(FATAL_ERROR
            "The selected rxtvm default requires GNU/Clang labels-as-values support")
endif()

set(_rxvmintp_sanitizer_flags
        "${CMAKE_C_FLAGS} ${CMAKE_EXE_LINKER_FLAGS} ${CMAKE_SHARED_LINKER_FLAGS}")
if(CMAKE_BUILD_TYPE)
    string(TOUPPER "${CMAKE_BUILD_TYPE}" _rxvmintp_build_type)
    string(APPEND _rxvmintp_sanitizer_flags
            " ${CMAKE_C_FLAGS_${_rxvmintp_build_type}}"
            " ${CMAKE_EXE_LINKER_FLAGS_${_rxvmintp_build_type}}"
            " ${CMAKE_SHARED_LINKER_FLAGS_${_rxvmintp_build_type}}")
endif()
string(FIND "${_rxvmintp_sanitizer_flags}" "-fsanitize=address" _rxvmintp_asan_flag)
if(NOT _rxvmintp_asan_flag EQUAL -1
        AND (CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo"))
    # GCC 11 spends tens of minutes compiling this translation unit at -O2 with ASan.
    set_source_files_properties(rxvmintp.c PROPERTIES COMPILE_OPTIONS "-O1")
endif()

set(RXVM_CORE_OBJECT_SOURCES
        rxvmintp.h
        rxvmlinkindex.c
        rxvmlinkindex.h
        rxvmmetaindex.c
        rxvmmetaindex.h
        rxvmintp.c
        rxvmparse.c
        rxvmparse.h
        rxvmparse_cursor.c
        rxvmparse_bindings.h
        rxvminvoke.c
        rxvminvoke.h
        rxvmroots.c
        rxvmroots.h
        rxvmfiber.c
        rxvmfiber.h
        rxvmhandlerpolicy.h
        rxvmhandlers_core.inc
        rxvmhandlers_control.inc
        rxvmhandlers_numeric.inc
        rxvmhandlers_string.inc
        rxvmhandlers_system.inc
        rxvmhandlers_channel.inc
        rxvmworker.h
        rxvmworker.c
        rxvmprogram.h
        rxvmprogram.c
        rxvmexecutor.h
        rxvmexecutor.c
        rxvmchannel.h
        rxvmchannel_internal.h
        rxvmchannel.c
        rxvmchannel_process.h
        rxvmchannel_process.c
        rxvmprocessprotocol.h
        rxvmprocessprotocol.c
        rxvmprocessworker.h
        rxvmprocessworker.c
        rxvmbyteendpoint.c
        rxvmchannel_byte.c
        rxvmchannel_child.c
        rxvmactive.c
        rxvmstem.h
        rxvmload.c
        interrupt.c
        ../third_party/avl_tree/rxastree.h
        rxsignal.h
        ../third_party/utf8/utf.h
        ../binutils/include/rxbin.h
        ../binutils/include/rxsignature.h
        rxspawn.c
        rxenv.c
        rxcrexxcmd.c
        rxcrexxcmd.h
        exitfunc.c
        rxpacallmethod.c
        rxpafuncs.c
        rxvml/rxvm_run.c
        jit/rxvm_jit_auto.h
        jit/rxvm_jit_auto.c
        jit/rxvm_jit_loader.c)
if(CREXX_VM_PROFILING)
    list(APPEND RXVM_CORE_OBJECT_SOURCES
            ../binutils/include/opdata.c
            ../binutils/rxopmeta.c
            rxvmprofile.h
            rxvmprofile.c
            rxvminstrument_profile.h
            rxseqfile.h
            rxseqfile.c
            rxvmsequence.h
            rxvmsequence.c)
endif()

function(crexx_add_rxvm_core_objects target_name)
    add_library(${target_name} OBJECT ${RXVM_CORE_OBJECT_SOURCES})
    crexx_apply_vm_compile_resource_pool(${target_name})
    target_compile_definitions(${target_name} PRIVATE
            CREXX_VM_HANDLER_PANEL=${CREXX_VM_HANDLER_PANEL_VALUE}
            CREXX_AOT_CC_DEFAULT="${CMAKE_C_COMPILER}")
    if(CREXX_VM_PROFILING)
        target_compile_definitions(${target_name} PRIVATE
                CREXX_VM_MEMORY_CENSUS=1)
    endif()
    target_include_directories(${target_name} PRIVATE
            .
            ./jit
            ./rxvmplugin
            ../assembler
            ../binutils/include
            ${CMAKE_SOURCE_DIR}/rxpa
            ../platform
            ../third_party/avl_tree
            ../third_party/utf8
            ../interpreter/rxvml
            rxvmplugin/rxvmplugins/mc_decimal/decnumber)
    # These objects are also archived into rxvml, which is linked into
    # libcrexxsaa.so on ELF platforms.
    set_target_properties(${target_name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
endfunction()

set(RXVM_PLATFORM_OBJECT_SOURCES
        rxvmsock.c
        rxvmsock.h)

function(crexx_add_rxvm_platform_objects target_name)
    add_library(${target_name} OBJECT ${RXVM_PLATFORM_OBJECT_SOURCES})
    target_include_directories(${target_name} PRIVATE
            .
            ./rxvmplugin
            ../assembler
            ../binutils/include
            ${CMAKE_SOURCE_DIR}/rxpa
            ../platform
            ../third_party/avl_tree
            ../third_party/utf8
            ../interpreter/rxvml
            rxvmplugin/rxvmplugins/mc_decimal/decnumber)
    # These objects are also archived into rxvml, which is linked into
    # libcrexxsaa.so on ELF platforms.
    set_target_properties(${target_name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
endfunction()

crexx_add_rxvm_core_objects(rxbvm_core_objects)
target_compile_definitions(rxbvm_core_objects PRIVATE NTHREADED=1)
if(CREXX_THREADED_VM_SUPPORTED)
    crexx_add_rxvm_core_objects(rxtvm_core_objects)
endif()
if(CREXX_VM_PROFILING)
    target_compile_definitions(rxbvm_core_objects PRIVATE
            CREXX_VM_PROFILING=1
            RXVM_INSTRUMENTATION_BACKEND="rxvminstrument_profile.h")
    if(CREXX_THREADED_VM_SUPPORTED)
        target_compile_definitions(rxtvm_core_objects PRIVATE
                CREXX_VM_PROFILING=1
                RXVM_INSTRUMENTATION_BACKEND="rxvminstrument_profile.h")
    endif()
endif()
if(BUILD_TESTING)
    add_executable(test_program_defaults tests/test_program_defaults.c)
    target_include_directories(test_program_defaults PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME program_defaults COMMAND test_program_defaults)
    set_tests_properties(program_defaults PROPERTIES
            PASS_REGULAR_EXPRESSION "PROGRAM_DEFAULTS[|]failures=0"
            TIMEOUT 0 LABELS "unit;interpreter;entry;regression")
    crexx_register_test_prep_targets(TESTS program_defaults TARGETS test_program_defaults)

    crexx_add_rxvm_core_objects(rxbvm_instrumented_core_objects)
    target_compile_definitions(rxbvm_instrumented_core_objects PRIVATE
            NTHREADED=1
            RXVM_INSTRUMENTATION_BACKEND="rxvminstrument_test.h")
    if(CREXX_THREADED_VM_SUPPORTED)
        crexx_add_rxvm_core_objects(rxtvm_instrumented_core_objects)
        target_compile_definitions(rxtvm_instrumented_core_objects PRIVATE
                RXVM_INSTRUMENTATION_BACKEND="rxvminstrument_test.h")
    endif()
endif()
if(CREXX_DEFAULT_VM_TARGET STREQUAL "rxtvm")
    set(CREXX_DEFAULT_VM_CORE_OBJECT_TARGET rxtvm_core_objects)
    set(CREXX_DEFAULT_VM_USES_SWITCH OFF)
else()
    set(CREXX_DEFAULT_VM_CORE_OBJECT_TARGET rxbvm_core_objects)
    set(CREXX_DEFAULT_VM_USES_SWITCH ON)
endif()
set(CREXX_DEFAULT_VM_CORE_OBJECT_TARGET "${CREXX_DEFAULT_VM_CORE_OBJECT_TARGET}"
        CACHE INTERNAL "Object target used by compiler-selected VM consumers" FORCE)
set(CREXX_DEFAULT_VM_USES_SWITCH "${CREXX_DEFAULT_VM_USES_SWITCH}"
        CACHE INTERNAL "Whether the compiler-selected VM uses switch dispatch" FORCE)
crexx_add_rxvm_platform_objects(rxvm_platform_notls_objects)

add_library(rxvmref STATIC rxvmref.c rxvmref.h rxpacompat.c rxpacompat.h)
target_include_directories(rxvmref PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(rxvmmemory STATIC rxvmmemory.c rxvmmemory.h)
target_include_directories(rxvmmemory PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(rxvmmemory PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(CREXX_VM_PROFILING)
    # Keep the detailed allocator census out of the ordinary product.  The
    # public definition keeps the diagnostic stats structure consistent for
    # direct consumers of rxvmmemory in this profiling-only build.
    target_compile_definitions(rxvmmemory PUBLIC
            CREXX_VM_MEMORY_CENSUS=1)
endif()
target_link_libraries(rxvmref PUBLIC rxvmmemory Threads::Threads)

add_subdirectory(rxvmplugin)

set(CREXX_SOCKET_TARGET_LIBS)
set(CREXX_SOCKET_MANUAL_LINK_LIBS)
set(CREXX_NATIVE_RUNTIME_LINK_FLAGS)
if(WIN32)
    # advapi32 supplies the OS CSPRNG used for runtime-scoped channel
    # capability identities; every VM embedding must retain that dependency.
    set(CREXX_SOCKET_TARGET_LIBS ws2_32 advapi32)
    set(CREXX_SOCKET_MANUAL_LINK_LIBS -lws2_32 -ladvapi32)
    if(MSVC OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
        list(APPEND CREXX_NATIVE_RUNTIME_LINK_FLAGS advapi32.lib)
    else()
        list(APPEND CREXX_NATIVE_RUNTIME_LINK_FLAGS -ladvapi32)
    endif()
elseif(UNIX)
    if(CMAKE_THREAD_LIBS_INIT)
        list(APPEND CREXX_SOCKET_MANUAL_LINK_LIBS ${CMAKE_THREAD_LIBS_INIT})
        list(APPEND CREXX_NATIVE_RUNTIME_LINK_FLAGS ${CMAKE_THREAD_LIBS_INIT})
    endif()
    foreach(_dl_lib IN LISTS CMAKE_DL_LIBS)
        if(_dl_lib MATCHES "^-")
            list(APPEND CREXX_SOCKET_MANUAL_LINK_LIBS "${_dl_lib}")
            list(APPEND CREXX_NATIVE_RUNTIME_LINK_FLAGS "${_dl_lib}")
        else()
            list(APPEND CREXX_SOCKET_MANUAL_LINK_LIBS "-l${_dl_lib}")
            list(APPEND CREXX_NATIVE_RUNTIME_LINK_FLAGS "-l${_dl_lib}")
        endif()
    endforeach()
endif()

if(WIN32)
    set(CREXX_DEFAULT_TLS_BACKEND SCHANNEL)
elseif(APPLE)
    set(CREXX_DEFAULT_TLS_BACKEND NETWORK)
else()
    set(CREXX_DEFAULT_TLS_BACKEND OPENSSL)
endif()

set(CREXX_ENABLE_TLS "${CREXX_DEFAULT_TLS_BACKEND}" CACHE STRING "TLS backend for VM core sockets: OFF, OPENSSL, NETWORK, or SCHANNEL")
set_property(CACHE CREXX_ENABLE_TLS PROPERTY STRINGS OFF OPENSSL NETWORK SCHANNEL)
option(CREXX_TLS_STATIC_OPENSSL "Prefer static OpenSSL libraries for the VM core socket TLS backend" OFF)
string(TOUPPER "${CREXX_ENABLE_TLS}" CREXX_ENABLE_TLS_NORMALIZED)
if(CREXX_ENABLE_TLS_NORMALIZED STREQUAL "ON")
    set(CREXX_ENABLE_TLS_NORMALIZED "OPENSSL")
endif()

if(CREXX_ENABLE_TLS_NORMALIZED STREQUAL "OPENSSL")
    set(OPENSSL_USE_STATIC_LIBS ${CREXX_TLS_STATIC_OPENSSL})
    find_package(OpenSSL REQUIRED)
    list(APPEND CREXX_SOCKET_TARGET_LIBS OpenSSL::SSL OpenSSL::Crypto)
    list(APPEND CREXX_SOCKET_MANUAL_LINK_LIBS ${OPENSSL_SSL_LIBRARY} ${OPENSSL_CRYPTO_LIBRARY})
    list(APPEND CREXX_NATIVE_RUNTIME_LINK_FLAGS -lssl -lcrypto)
elseif(CREXX_ENABLE_TLS_NORMALIZED STREQUAL "NETWORK")
    if(NOT APPLE)
        message(FATAL_ERROR "CREXX_ENABLE_TLS=NETWORK is only supported on Apple platforms.")
    endif()
    find_library(CREXX_NETWORK_FRAMEWORK Network REQUIRED)
    find_library(CREXX_SECURITY_FRAMEWORK Security REQUIRED)
    find_library(CREXX_COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    list(APPEND CREXX_SOCKET_TARGET_LIBS
            ${CREXX_NETWORK_FRAMEWORK}
            ${CREXX_SECURITY_FRAMEWORK}
            ${CREXX_COREFOUNDATION_FRAMEWORK})
    list(APPEND CREXX_SOCKET_MANUAL_LINK_LIBS
            -framework Network
            -framework Security
            -framework CoreFoundation)
    list(APPEND CREXX_NATIVE_RUNTIME_LINK_FLAGS
            -framework Network
            -framework Security
            -framework CoreFoundation)
elseif(CREXX_ENABLE_TLS_NORMALIZED STREQUAL "SCHANNEL")
    if(NOT WIN32)
        message(FATAL_ERROR "CREXX_ENABLE_TLS=SCHANNEL is only supported on Windows.")
    endif()
    list(APPEND CREXX_SOCKET_TARGET_LIBS secur32 crypt32)
    list(APPEND CREXX_SOCKET_MANUAL_LINK_LIBS -lsecur32 -lcrypt32)
    if(MSVC OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
        list(APPEND CREXX_NATIVE_RUNTIME_LINK_FLAGS secur32.lib crypt32.lib)
    else()
        list(APPEND CREXX_NATIVE_RUNTIME_LINK_FLAGS -lsecur32 -lcrypt32)
    endif()
elseif(NOT CREXX_ENABLE_TLS_NORMALIZED STREQUAL "OFF")
    message(FATAL_ERROR "Unsupported CREXX_ENABLE_TLS value '${CREXX_ENABLE_TLS}'. Use OFF, OPENSSL, NETWORK, or SCHANNEL.")
endif()
string(JOIN " " CREXX_NATIVE_RUNTIME_LINK_FLAGS_TEXT ${CREXX_NATIVE_RUNTIME_LINK_FLAGS})
set(CREXX_NATIVE_RUNTIME_LINK_FLAGS_TEXT "${CREXX_NATIVE_RUNTIME_LINK_FLAGS_TEXT}"
        CACHE INTERNAL "Native executable link flags required by the configured VM runtime" FORCE)
set(CREXX_NATIVE_RUNTIME_LINK_FLAGS_ARGS "${CREXX_NATIVE_RUNTIME_LINK_FLAGS}"
        CACHE INTERNAL "Native executable link flags as an argv-safe CMake list" FORCE)
message(STATUS "cREXX VM core socket TLS backend: ${CREXX_ENABLE_TLS_NORMALIZED}")

crexx_add_rxvm_platform_objects(rxvm_platform_objects)
if(CREXX_VM_PROFILING)
    target_compile_definitions(rxvm_platform_objects PRIVATE CREXX_VM_PROFILING=1)
    target_compile_definitions(rxvm_platform_notls_objects PRIVATE CREXX_VM_PROFILING=1)
endif()
if(CREXX_ENABLE_TLS_NORMALIZED STREQUAL "OPENSSL")
    target_compile_definitions(rxvm_platform_objects PRIVATE CREXX_TLS_OPENSSL=1)
elseif(CREXX_ENABLE_TLS_NORMALIZED STREQUAL "NETWORK")
    target_compile_definitions(rxvm_platform_objects PRIVATE CREXX_TLS_NETWORK=1)
    target_compile_options(rxvm_platform_objects PRIVATE -fblocks)
elseif(CREXX_ENABLE_TLS_NORMALIZED STREQUAL "SCHANNEL")
    target_compile_definitions(rxvm_platform_objects PRIVATE CREXX_TLS_SCHANNEL=1)
endif()

##########################################
# Bare Interpreter
# Portable switch-dispatch version.
add_executable(rxbvm rxvmmain.c $<TARGET_OBJECTS:rxbvm_core_objects>)
add_test(NAME rxvm_cli_input_failure_bytecode
    COMMAND ${CMAKE_COMMAND} -DVM=$<TARGET_FILE:rxbvm> -DKIND=bytecode
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_cli_input_failure.cmake)
set_tests_properties(rxvm_cli_input_failure_bytecode PROPERTIES TIMEOUT 0 LABELS "smoke;mainframe")
target_link_libraries(rxbvm rxvmplugin mc_decimal_manual avl_tree rxpa rxpashim)
target_include_directories(rxbvm PRIVATE . ./rxvmplugin
        ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
target_compile_definitions(rxbvm PRIVATE NTHREADED=1)
set(CREXX_CONCRETE_VM_TARGETS rxbvm)

# Direct-threaded version.  MSVC and unknown compilers deliberately do not
# compile this GNU/Clang extension.
if(CREXX_THREADED_VM_SUPPORTED)
    add_executable(rxtvm rxvmmain.c $<TARGET_OBJECTS:rxtvm_core_objects>)
    add_test(NAME rxvm_cli_input_failure_threaded
        COMMAND ${CMAKE_COMMAND} -DVM=$<TARGET_FILE:rxtvm> -DKIND=threaded
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_cli_input_failure.cmake)
    set_tests_properties(rxvm_cli_input_failure_threaded PROPERTIES TIMEOUT 0 LABELS "smoke;mainframe")
    target_link_libraries(rxtvm rxvmplugin mc_decimal_manual avl_tree rxpa rxpashim)
    target_include_directories(rxtvm PRIVATE . ./rxvmplugin
            ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
    list(APPEND CREXX_CONCRETE_VM_TARGETS rxtvm)
endif()

# Keep rxvm as the stable build and executable product path.  Model the
# compatibility entry point as an output so an unchanged build is a real no-op,
# while removing it still makes Ninja recreate it from the selected concrete VM.
set(_crexx_rxvm_compatibility_path
        "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/rxvm${CMAKE_EXECUTABLE_SUFFIX}")
if(WIN32)
    add_custom_command(
            OUTPUT "${_crexx_rxvm_compatibility_path}"
            COMMAND ${CMAKE_COMMAND} -E copy
                    "$<TARGET_FILE:${CREXX_DEFAULT_VM_TARGET}>"
                    "${_crexx_rxvm_compatibility_path}"
            DEPENDS ${CREXX_DEFAULT_VM_TARGET}
            COMMENT "Creating rxvm copy of ${CREXX_DEFAULT_VM_TARGET}"
            VERBATIM)
else()
    add_custom_command(
            OUTPUT "${_crexx_rxvm_compatibility_path}"
            COMMAND ${CMAKE_COMMAND} -E rm -f
                    "${_crexx_rxvm_compatibility_path}"
            COMMAND ${CMAKE_COMMAND} -E create_symlink
                    "$<TARGET_FILE_NAME:${CREXX_DEFAULT_VM_TARGET}>"
                    "${_crexx_rxvm_compatibility_path}"
            DEPENDS ${CREXX_DEFAULT_VM_TARGET}
            COMMENT "Creating rxvm symlink to ${CREXX_DEFAULT_VM_TARGET}"
            VERBATIM)
endif()
add_custom_target(rxvm ALL DEPENDS "${_crexx_rxvm_compatibility_path}")
message(STATUS
        "cREXX product VM: rxvm -> ${CREXX_DEFAULT_VM_TARGET} (${CMAKE_C_COMPILER_ID})")

# Offline second-stage analyser for dynamic instruction-sequence profiles.
add_executable(rxseq rxseqmain.c rxseqfile.c)
target_include_directories(rxseq PRIVATE . ../binutils/include ../platform ../interpreter/rxvml)
target_link_libraries(rxseq PRIVATE rxbin)

if(BUILD_TESTING)
    add_executable(test_rxseqfile tests/test_rxseqfile.c rxseqfile.c)
    target_include_directories(test_rxseqfile PRIVATE
            . ../binutils/include ../platform ../interpreter/rxvml)
    target_link_libraries(test_rxseqfile PRIVATE rxbin)
    add_test(NAME rxseqfileformat COMMAND test_rxseqfile)
    set_tests_properties(rxseqfileformat PROPERTIES
            LABELS "interpreter;profiling;sequence")
endif()

if(BUILD_TESTING)
    add_executable(rxbvm_instrumented rxvmmain.c $<TARGET_OBJECTS:rxbvm_instrumented_core_objects>)
    target_link_libraries(rxbvm_instrumented rxvmplugin mc_decimal_manual avl_tree rxpa rxpashim)
    target_include_directories(rxbvm_instrumented PRIVATE . ./rxvmplugin
            ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
    target_compile_definitions(rxbvm_instrumented PRIVATE NTHREADED=1)

    if(CREXX_THREADED_VM_SUPPORTED)
        add_executable(rxtvm_instrumented rxvmmain.c $<TARGET_OBJECTS:rxtvm_instrumented_core_objects>)
        target_link_libraries(rxtvm_instrumented rxvmplugin mc_decimal_manual avl_tree rxpa rxpashim)
        target_include_directories(rxtvm_instrumented PRIVATE . ./rxvmplugin
                ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
    endif()

    if(CREXX_DEFAULT_VM_TARGET STREQUAL "rxtvm")
        add_executable(rxvm_instrumented ALIAS rxtvm_instrumented)
        set(_crexx_default_instrumented_vm_target rxtvm_instrumented)
    else()
        add_executable(rxvm_instrumented ALIAS rxbvm_instrumented)
        set(_crexx_default_instrumented_vm_target rxbvm_instrumented)
    endif()
endif()

if(BUILD_TESTING AND CREXX_VM_PROFILING)
    add_executable(test_rxvmprofile
            tests/test_rxvmprofile.c
            $<TARGET_OBJECTS:${CREXX_DEFAULT_VM_CORE_OBJECT_TARGET}>
            $<TARGET_OBJECTS:rxvm_platform_objects>
            $<TARGET_OBJECTS:crexx_build_identity>)
    target_include_directories(test_rxvmprofile PRIVATE
            .
            ../assembler
            ../third_party/utf8
            ../binutils/include
            ../platform
            ../third_party/avl_tree
            ${CMAKE_SOURCE_DIR}/rxpa)
    target_compile_definitions(test_rxvmprofile PRIVATE CREXX_VM_PROFILING=1)
    if(CREXX_DEFAULT_VM_USES_SWITCH)
        target_compile_definitions(test_rxvmprofile PRIVATE NTHREADED=1)
    endif()
    target_link_libraries(test_rxvmprofile PRIVATE
            rxvmplugin mc_decimal_manual avl_tree rxpa rxpashim rxvmref rxbin
            ${CREXX_SOCKET_TARGET_LIBS})
    add_test(NAME rxvmprofileaccounting COMMAND test_rxvmprofile)
    set_tests_properties(rxvmprofileaccounting PROPERTIES
            LABELS "interpreter;profiling")
endif()

##########################################
# Interpreters linked to the shipped cREXX core libraries

# Packed core libraries.  The extended VMs must be self-contained for the
# shipped Level B, C, and G runtime surfaces; external application libraries
# and metadata-selected native providers remain separate runtime inputs.
set(CREXX_EMBEDDED_LIBRARY_STEMS
        ${CMAKE_BINARY_DIR}/bin/library
        ${CMAKE_BINARY_DIR}/bin/classlib
        ${CMAKE_BINARY_DIR}/bin/classlib_native
        ${CMAKE_BINARY_DIR}/bin/rxfnsc
        ${CMAKE_BINARY_DIR}/bin/rxfnsg
        ${CMAKE_BINARY_DIR}/bin/rexxscript)
set(CREXX_EMBEDDED_LIBRARY_RXBINS)
foreach(_crexx_embedded_library IN LISTS CREXX_EMBEDDED_LIBRARY_STEMS)
    list(APPEND CREXX_EMBEDDED_LIBRARY_RXBINS
            "${_crexx_embedded_library}.rxbin")
endforeach()
crexx_add_tool_command(
        OUTPUT library.c
        COMMAND $<TARGET_FILE:rxcpack> -o library
                ${CREXX_EMBEDDED_LIBRARY_STEMS}
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        DEPENDS
                library
                classlib
                classlib_native
                rxfnsc
                rxfnsg
                rexxscript
                rxcpack
                ${CREXX_EMBEDDED_LIBRARY_RXBINS}
        COMMENT "C Packing cREXX Core Libraries ..."
)
add_custom_target(packed_library ALL DEPENDS library.c)

string(FIND "${_rxvmintp_sanitizer_flags}" "-fsanitize=" _rxvmintp_any_sanitizer)
set(CREXX_ENABLE_JIT "AUTO" CACHE STRING
        "Build optional LLVM ORC JIT/AOT backend plugin rxvm_jit_orc (AUTO, ON, OFF)")
set_property(CACHE CREXX_ENABLE_JIT PROPERTY STRINGS AUTO ON OFF)
string(TOUPPER "${CREXX_ENABLE_JIT}" _crexx_enable_jit_mode)
set(_crexx_build_jit_orc OFF)
if(_crexx_enable_jit_mode STREQUAL "OFF")
    set(_crexx_build_jit_orc OFF)
elseif(_crexx_enable_jit_mode STREQUAL "ON")
    if(CREXX_VM_PROFILING OR CREXX_VM_SINGLE_THREADED)
        message(FATAL_ERROR
                "CREXX_ENABLE_JIT=ON is incompatible with CREXX_VM_PROFILING or CREXX_VM_SINGLE_THREADED")
    endif()
    find_package(LLVM REQUIRED CONFIG
            HINTS /opt/homebrew/opt/llvm/lib/cmake/llvm
                  /usr/local/opt/llvm/lib/cmake/llvm)
    set(_crexx_build_jit_orc ON)
elseif(_crexx_enable_jit_mode STREQUAL "AUTO")
    if(_rxvmintp_any_sanitizer EQUAL -1
            AND NOT CREXX_VM_PROFILING
            AND NOT CREXX_VM_SINGLE_THREADED)
        find_package(LLVM QUIET CONFIG
                HINTS /opt/homebrew/opt/llvm/lib/cmake/llvm
                      /usr/local/opt/llvm/lib/cmake/llvm)
        if(LLVM_FOUND)
            set(_crexx_build_jit_orc ON)
        endif()
    endif()
else()
    message(FATAL_ERROR
            "Unsupported CREXX_ENABLE_JIT value '${CREXX_ENABLE_JIT}'. Use AUTO, ON, or OFF.")
endif()

if(CREXX_DECIMAL_BACKEND STREQUAL "ibm_bcd370")
    set(_crexx_forge_dec_archive_base "rxvm_bcd370_decimal_manual")
elseif(CREXX_DECIMAL_BACKEND STREQUAL "hw_dfp128")
    set(_crexx_forge_dec_archive_base "rxvm_dfp128_decimal_manual")
else()
    set(_crexx_forge_dec_archive_base "rxvm_mc_decimal_manual")
endif()

# Standalone zero-LLVM AOT compiler CLI (RXFORGE-01).
add_executable(rxforge rxforgemain.c
        $<TARGET_OBJECTS:${CREXX_DEFAULT_VM_CORE_OBJECT_TARGET}>)
if(CREXX_DEFAULT_VM_USES_SWITCH)
    target_compile_definitions(rxforge PRIVATE NTHREADED=1)
endif()
target_compile_definitions(rxforge PRIVATE
        CREXX_AOT_CC_DEFAULT="${CMAKE_C_COMPILER}"
        CREXX_FORGE_DECIMAL_ARCHIVE_BASENAME="${_crexx_forge_dec_archive_base}")
target_link_libraries(rxforge rxvmplugin mc_decimal_manual avl_tree rxpa rxpashim)
target_include_directories(rxforge PRIVATE . ./jit ./rxvmplugin
        ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa ../platform
        ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)

# Compiler-selected product version.
if(_crexx_build_jit_orc)
    add_executable(rxvme rxvmmain.c
            $<TARGET_OBJECTS:${CREXX_DEFAULT_VM_CORE_OBJECT_TARGET}>)
    target_compile_definitions(rxvme PRIVATE LINK_CREXX_LIB=1 LINK_CREXX_FORGE_STDLIB=1)
else()
    add_executable(rxvme rxvmmain.c ${CMAKE_CURRENT_BINARY_DIR}/library.c
            $<TARGET_OBJECTS:${CREXX_DEFAULT_VM_CORE_OBJECT_TARGET}>)
    target_compile_definitions(rxvme PRIVATE LINK_CREXX_LIB=1)
    add_dependencies(rxvme packed_library)
endif()
if(CREXX_DEFAULT_VM_USES_SWITCH)
    target_compile_definitions(rxvme PRIVATE NTHREADED=1)
endif()
target_link_libraries(rxvme rxvmplugin mc_decimal_manual avl_tree rxpa rxpashim)
target_include_directories(rxvme PRIVATE . ./jit ./rxvmplugin
		../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)

# Bytecode Version
add_executable(rxbvme rxvmmain.c ${CMAKE_CURRENT_BINARY_DIR}/library.c $<TARGET_OBJECTS:rxbvm_core_objects>)
target_compile_definitions(rxbvme PRIVATE NTHREADED=1 LINK_CREXX_LIB=1)
target_link_libraries(rxbvme rxvmplugin mc_decimal_manual avl_tree rxpa rxpashim)
target_include_directories(rxbvme PRIVATE . ./rxvmplugin
		../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
add_dependencies(rxbvme packed_library)

##########################################
# C Library Interpreter -  to be linked to make a standalone CREXX exe

# Compiler-selected product library.
add_library(rxvml STATIC rxvmlib.c rxvml.c rxvmforge_entry.c
        $<TARGET_OBJECTS:${CREXX_DEFAULT_VM_CORE_OBJECT_TARGET}>)
if(CREXX_DEFAULT_VM_USES_SWITCH)
    target_compile_definitions(rxvml PRIVATE NTHREADED=1)
endif()
target_link_libraries(rxvml rxvmplugin mc_decimal_manual avl_tree rxpa)
target_include_directories(rxvml PRIVATE . ./jit ./rxvmplugin
		../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)

# Bytecode Version
add_library(rxbvml STATIC rxvmlib.c rxvml.c rxvmforge_entry.c $<TARGET_OBJECTS:rxbvm_core_objects>)
target_link_libraries(rxbvml rxvmplugin mc_decimal_manual avl_tree rxpa)
target_include_directories(rxbvml PRIVATE . ./jit ./rxvmplugin
		../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
target_compile_definitions(rxbvml PRIVATE NTHREADED=1)

function(crexx_enable_vm_platform target_name)
    target_sources(${target_name} PRIVATE $<TARGET_OBJECTS:rxvm_platform_objects>
            $<TARGET_OBJECTS:crexx_build_identity>)
    if(CMAKE_DL_LIBS)
        target_link_libraries(${target_name} ${CMAKE_DL_LIBS})
    endif()
    if(CREXX_SOCKET_TARGET_LIBS)
        target_link_libraries(${target_name} ${CREXX_SOCKET_TARGET_LIBS})
    endif()
endfunction()

set(_crexx_vm_core_targets rxbvm rxforge rxvme rxbvme rxvml rxbvml)
if(CREXX_THREADED_VM_SUPPORTED)
    list(APPEND _crexx_vm_core_targets rxtvm)
endif()
foreach(_rxvm_core_target IN LISTS _crexx_vm_core_targets)
    target_link_libraries(${_rxvm_core_target} rxvmref rxbin)
    crexx_enable_vm_platform(${_rxvm_core_target})
    if(CREXX_VM_PROFILING)
        target_compile_definitions(${_rxvm_core_target} PRIVATE CREXX_VM_PROFILING=1)
    endif()
endforeach()

##########################################
# rxlean & librxlean.a — Minimal-Footprint Single-Threaded C99 VM & Embeddable Archive (RXLEAN-01)
if(NOT CREXX_VM_PROFILING)
    if(CREXX_DECIMAL_BACKEND STREQUAL "ibm_bcd370")
        set(_rxlean_dec_sources rxvmplugin/rxvmplugins/bcd370_decimal/bcd370_decimal.c)
        set(_rxlean_dec_defs
                CREXX_STATIC_DECIMAL_PLUGIN_ID=bcd370number
                CREXX_NO_BUILTIN_MC_FASTPATH=1
                "CREXX_DECIMAL_BACKEND_NAME=\"ibm_bcd370\"")
    elseif(CREXX_DECIMAL_BACKEND STREQUAL "hw_dfp128")
        set(_rxlean_dec_sources
                rxvmplugin/rxvmplugins/dfp128_decimal/dfp128_decimal.c
                rxvmplugin/rxvmplugins/mc_decimal/decnumber/decQuad.c
                rxvmplugin/rxvmplugins/mc_decimal/decnumber/decDouble.c
                rxvmplugin/rxvmplugins/mc_decimal/decnumber/decimal64.c
                rxvmplugin/rxvmplugins/mc_decimal/decnumber/decimal128.c)
        set(_rxlean_dec_defs
                CREXX_STATIC_DECIMAL_PLUGIN_ID=dfp128number
                CREXX_NO_BUILTIN_MC_FASTPATH=1
                "CREXX_DECIMAL_BACKEND_NAME=\"hw_dfp128\"")
    else()
        set(_rxlean_dec_sources
                rxvmplugin/rxvmplugins/mc_decimal/mc_decimal.c
                rxvmplugin/rxvmplugins/mc_decimal/mc_decimal_engine.c)
        set(_rxlean_dec_defs
                CREXX_STATIC_DECIMAL_PLUGIN_ID=decnumber
                "CREXX_DECIMAL_BACKEND_NAME=\"mc_dec64\"")
    endif()

    set(RXLEAN_LIB_SOURCES
            $<TARGET_OBJECTS:crexx_build_identity>
            rxvmintp.c rxvmparse.c rxvmparse_cursor.c
            rxvmlinkindex.c rxvmmetaindex.c rxvmworker.c rxvmprogram.c
            rxvmactive.c rxvmload.c interrupt_single.c
            rxvminvoke.c rxvmroots.c rxvmfiber.c resource_single.c
            rxenv.c exitfunc.c rxpacallmethod.c rxpafuncs.c
            rxvml/rxvm_run.c rxvml.c
            rxvmref.c rxpacompat.c rxvmmemory.c
            rxpashim.c rxvmplugin/rxvmplugin_framework.c
            ${_rxlean_dec_sources}
            rxvmplugin/rxvmplugins/mc_decimal/decnumber/decNumber.c
            rxvmplugin/rxvmplugins/mc_decimal/decnumber/decContext.c
            ../platform/platform.c ../platform/platform_tso.c ../platform/platform_native.c
            ../platform/text_codec.c ../platform/oom.c ../platform/rxinteger.c
            ../third_party/avl_tree/avl_tree.c ../rxpa/rxpa.c
            ../binutils/rxbin.c ../binutils/rxbin008.c ../binutils/rxsignature.c
            ../binutils/rxcore_bindings.c ../binutils/rxcore_parse_decl.c ../binutils/rxcore_invoke_decl.c ../binutils/rxcore_roots_decl.c
            ../binutils/rxcontract.c ../binutils/rxsha256.c ../binutils/rxgraph.c)

    set(RXLEAN_COMPILE_DEFS
            CREXX_VM_SINGLE_THREADED=1
            NTHREADED=1
            CREXX_VM_HANDLER_PANEL=0
            MANUAL_PLUGIN_LINK=1
            CREXX_VM_STATIC_ONLY=1
            CREXX_VM_NO_SOCKETS=1
            CREXX_VM_NO_CLOCK=1
            CREXX_VM_NO_REFLECTION=1
            CREXX_VM_PORTABLE_ALLOC=1
            CREXX_VM_COMPACT=1
            ${_rxlean_dec_defs}
            RXVM_MEMORY_SLAB_SIZE=4096
            RXVM_MEMORY_MAX_STANDARD_SIZE=2048)

    set(RXLEAN_INCLUDE_DIRS
            ${CMAKE_BINARY_DIR}/generated
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin
            ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin/rxvmplugins/mc_decimal
            ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin/rxvmplugins/bcd370_decimal
            ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin/rxvmplugins/dfp128_decimal
            ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin/rxvmplugins/mc_decimal/decnumber
            ${CMAKE_CURRENT_SOURCE_DIR}/rxvml
            ${CMAKE_SOURCE_DIR}/assembler
            ${CMAKE_SOURCE_DIR}/binutils/include
            ${CMAKE_SOURCE_DIR}/rxpa
            ${CMAKE_SOURCE_DIR}/platform
            ${CMAKE_SOURCE_DIR}/third_party/avl_tree
            ${CMAKE_SOURCE_DIR}/third_party/utf8)

    add_library(rxlean_lib STATIC ${RXLEAN_LIB_SOURCES})
    crexx_apply_vm_compile_resource_pool(rxlean_lib)
    set_target_properties(rxlean_lib PROPERTIES OUTPUT_NAME rxlean)
    target_include_directories(rxlean_lib PRIVATE ${RXLEAN_INCLUDE_DIRS})
    target_compile_definitions(rxlean_lib PRIVATE ${RXLEAN_COMPILE_DEFS})

    add_library(rxlean_forge_lib STATIC
            ${RXLEAN_LIB_SOURCES}
            ../binutils/rxjtable.c
            jit/rxvm_jit_auto.c
            jit/rxvm_jit_loader.c
            rxvmforge_entry.c)
    crexx_apply_vm_compile_resource_pool(rxlean_forge_lib)
    set_target_properties(rxlean_forge_lib PROPERTIES OUTPUT_NAME rxlean_forge)
    target_include_directories(rxlean_forge_lib PRIVATE
            ${RXLEAN_INCLUDE_DIRS}
            ${CMAKE_CURRENT_SOURCE_DIR}/jit)
    target_compile_definitions(rxlean_forge_lib PRIVATE
            ${RXLEAN_COMPILE_DEFS}
            CREXX_VM_FORGE_RUNTIME=1)

    add_executable(rxlean rxvmmain.c)
    target_include_directories(rxlean PRIVATE ${RXLEAN_INCLUDE_DIRS})
    target_compile_definitions(rxlean PRIVATE ${RXLEAN_COMPILE_DEFS})
    target_link_libraries(rxlean PRIVATE rxlean_lib ${CREXX_MATH_LIBRARY})

    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU" AND _rxvmintp_any_sanitizer EQUAL -1)
        foreach(_rxlean_tgt IN ITEMS rxlean_lib rxlean_forge_lib rxlean)
            target_compile_options(${_rxlean_tgt} PRIVATE
                    $<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables>
                    $<$<AND:$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>,$<C_COMPILER_ID:Clang,AppleClang>>:-Oz>
                    $<$<AND:$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>,$<C_COMPILER_ID:GNU>>:-Os>)
        endforeach()
        if(APPLE)
            target_link_options(rxlean PRIVATE $<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-Wl,-dead_strip>)
        elseif(NOT WIN32 AND NOT EMSCRIPTEN)
            target_link_options(rxlean PRIVATE $<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-Wl,--gc-sections>)
        endif()
    endif()
    if(EMSCRIPTEN)
        target_compile_definitions(rxlean_lib PRIVATE _POSIX_C_SOURCE=200809L)
        target_compile_definitions(rxlean_forge_lib PRIVATE _POSIX_C_SOURCE=200809L)
        target_compile_definitions(rxlean PRIVATE _POSIX_C_SOURCE=200809L)
    endif()
endif()

# =============================================================================
# rxnano & librxnano.a — Ultra-Compact Freestanding & XIP Engine (RXNANO-01 / NFG-01)
# =============================================================================
set(RXNANO_DECIMAL_BACKEND "nano" CACHE STRING
        "Select rxnano decimal backend (nano, full, bcd370)")
set_property(CACHE RXNANO_DECIMAL_BACKEND PROPERTY STRINGS nano full bcd370)
string(TOLOWER "${RXNANO_DECIMAL_BACKEND}" _rxnano_dec_backend)
if(_rxnano_dec_backend STREQUAL "nano")
    set(_rxnano_dec_def RXNANO_DEC_BACKEND_NANO=1)
elseif(_rxnano_dec_backend STREQUAL "full")
    set(_rxnano_dec_def RXNANO_DEC_BACKEND_FULL=1)
elseif(_rxnano_dec_backend STREQUAL "bcd370")
    set(_rxnano_dec_def RXNANO_DEC_BACKEND_BCD370=1)
else()
    message(FATAL_ERROR
            "Unsupported RXNANO_DECIMAL_BACKEND='${RXNANO_DECIMAL_BACKEND}'. Use nano, full, or bcd370.")
endif()

set(RXNANO_LIB_SOURCES
        rxnano/rxnano_mem.c
        rxnano/rxnano_value.c
        rxnano/rxnano_ops_table.c
        rxnano/rxnano_load.c
        rxnano/rxnano_parse.c
        rxnano/rxnano_rxpa.c
        rxnano/rxnano_decimal.c
        rxnano/rxnano_exec.c
        rxnano/rxnano_forge_rt.c
        rxnano/rxnano_forge_interp.c
        rxnano/rxnano_rxpa_static.c)

set(RXNANO_PRIV_INCLUDES
        ${CMAKE_SOURCE_DIR}/binutils/include
        ${CMAKE_SOURCE_DIR}/rxpa
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin/rxvmplugins/mc_decimal/decnumber)

add_library(rxnano_lib STATIC ${RXNANO_LIB_SOURCES})
set_target_properties(rxnano_lib PROPERTIES OUTPUT_NAME rxnano)
target_compile_definitions(rxnano_lib PUBLIC ${_rxnano_dec_def})
target_include_directories(rxnano_lib PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/rxnano
        PRIVATE ${RXNANO_PRIV_INCLUDES})

configure_file(rxnano/rxnano.h "${CMAKE_BINARY_DIR}/include/rxnano.h" COPYONLY)
configure_file(rxnano/rxnano_forge_rt.h "${CMAKE_BINARY_DIR}/include/rxnano_forge_rt.h" COPYONLY)

target_sources(rxforge PRIVATE
        jit/rxvm_forge_nano_driver.c
        jit/rxvm_forge_nano_c90.c
        jit/rxvm_forge_nano_cms370.c)
target_link_libraries(rxforge rxnano_lib)

set(_rxnano_cli_sources rxnano/rxnano_main.c)
set(_rxnano_cli_defs ${_rxnano_dec_def})
set(_rxnano_cli_libs rxnano_lib ${CREXX_MATH_LIBRARY})
if(NOT EMSCRIPTEN)
    list(APPEND _rxnano_cli_sources rxnano/rxnano_dlopen.c)
    list(APPEND _rxnano_cli_defs RXNANO_ENABLE_DLOPEN=1)
    if(NOT WIN32 AND CMAKE_DL_LIBS)
        list(APPEND _rxnano_cli_libs ${CMAKE_DL_LIBS})
    endif()
endif()

add_executable(rxnano ${_rxnano_cli_sources})
target_include_directories(rxnano PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/rxnano
        ${RXNANO_PRIV_INCLUDES})
target_compile_definitions(rxnano PRIVATE ${_rxnano_cli_defs})
target_link_libraries(rxnano PRIVATE ${_rxnano_cli_libs})

if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU" AND _rxvmintp_any_sanitizer EQUAL -1)
    foreach(_rxnano_tgt IN ITEMS rxnano_lib rxnano)
        target_compile_options(${_rxnano_tgt} PRIVATE
                $<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables>
                $<$<AND:$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>,$<C_COMPILER_ID:Clang,AppleClang>>:-Oz>
                $<$<AND:$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>,$<C_COMPILER_ID:GNU>>:-Os>)
    endforeach()
    if(APPLE)
        target_link_options(rxnano PRIVATE $<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-Wl,-dead_strip>)
    elseif(NOT WIN32 AND NOT EMSCRIPTEN)
        target_link_options(rxnano PRIVATE $<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-Wl,--gc-sections>)
    endif()
endif()

if(NOT CREXX_QA_RXVM_ONLY AND NOT CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
    set(_rxnano_pack_stem "${CMAKE_BINARY_DIR}/bin/rxnano-pack")
    crexx_add_tool_command(OUTPUT "${_rxnano_pack_stem}.rxbin"
            BYPRODUCTS "${_rxnano_pack_stem}.rxas"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${CMAKE_BINARY_DIR}/bin"
                    -o "${_rxnano_pack_stem}" "${CMAKE_SOURCE_DIR}/tools/rxnano-pack.crexx"
            COMMAND $<TARGET_FILE:rxas> -o "${_rxnano_pack_stem}" "${_rxnano_pack_stem}"
            DEPENDS rxc rxas library rxfnsl rxfnsl_rxas fs "${CMAKE_SOURCE_DIR}/tools/rxnano-pack.crexx"
            VERBATIM)
    add_custom_target(rxnano_pack_bin ALL DEPENDS "${_rxnano_pack_stem}.rxbin")
    crexx_install_bytecode(rxnano_pack_bin "${_rxnano_pack_stem}.rxbin")
endif()

if(_crexx_build_jit_orc)
    add_subdirectory(jit)
    message(STATUS "cREXX RXVM LLVM JIT/AOT backend: ON (LLVM ${LLVM_PACKAGE_VERSION})")
    target_compile_definitions(rxbvm_core_objects PRIVATE
            CREXX_RXVM_JIT_BACKEND_FILE="$<TARGET_FILE_NAME:rxvm_jit_orc>")
    if(TARGET rxtvm_core_objects)
        target_compile_definitions(rxtvm_core_objects PRIVATE
                CREXX_RXVM_JIT_BACKEND_FILE="$<TARGET_FILE_NAME:rxvm_jit_orc>")
    endif()
    foreach(_rxvm_jit_host IN ITEMS rxbvm rxtvm rxforge rxvme rxbvme)
        if(TARGET ${_rxvm_jit_host})
            if(TARGET rxvm_jit_orc_runtime)
                add_dependencies(${_rxvm_jit_host} rxvm_jit_orc_runtime)
            else()
                add_dependencies(${_rxvm_jit_host} rxvm_jit_orc)
            endif()
        endif()
    endforeach()

    set(CREXX_FORGE_STDLIB_RXBINS
            "${CMAKE_BINARY_DIR}/bin/library.rxbin"
            "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
            "${CMAKE_BINARY_DIR}/bin/classlib_native.rxbin"
            "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin"
            "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"
            "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
            "${CMAKE_BINARY_DIR}/bin/rexxscript.rxbin")
    set(CREXX_FORGE_STDLIB_DEPENDS
            rxforge
            rxvm_jit_orc
            library
            classlib
            classlib_native
            rxfnsc
            rxfnsg
            rxfnsl
            rexxscript
            float
            fs
            _platform
            _hash
            stats
            vector
            cstream
            console
            globalv
            id
            _keyaccess
            _keyaccess_static
            ${CREXX_FORGE_STDLIB_RXBINS})
    set(_crexx_stdlib_forge_archive "${CMAKE_BINARY_DIR}/bin/librxstdlib_forge.a")
    crexx_add_tool_command(
            OUTPUT "${_crexx_stdlib_forge_archive}"
            COMMAND $<TARGET_FILE:rxforge>
                    --emit-lib -O1
                    -l "${CMAKE_BINARY_DIR}/bin"
                    --provider-path "${CMAKE_BINARY_DIR}/bin/providers"
                    -o "${_crexx_stdlib_forge_archive}"
                    ${CREXX_FORGE_STDLIB_RXBINS}
            DEPENDS ${CREXX_FORGE_STDLIB_DEPENDS}
            WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
            COMMENT "Forging native standard library archive librxstdlib_forge.a ..."
            VERBATIM)
    add_custom_target(rxstdlib_forge ALL DEPENDS "${_crexx_stdlib_forge_archive}")
    install(FILES "${_crexx_stdlib_forge_archive}" DESTINATION bin)

    add_dependencies(rxvme rxstdlib_forge)
    target_link_libraries(rxvme "${_crexx_stdlib_forge_archive}")
    set_property(TARGET rxvme APPEND PROPERTY LINK_DEPENDS "${_crexx_stdlib_forge_archive}")

    if(CREXX_LLVM_HAS_WASM32)
        set(_crexx_stdlib_forge_wasm_archive "${CMAKE_BINARY_DIR}/bin/librxstdlib_forge_wasm.a")
        crexx_add_tool_command(
                OUTPUT "${_crexx_stdlib_forge_wasm_archive}"
                COMMAND $<TARGET_FILE:rxforge>
                        --target=wasm32 --emit-lib -O1
                        -l "${CMAKE_BINARY_DIR}/bin"
                        --provider-path "${CMAKE_BINARY_DIR}/bin/providers"
                        -o "${_crexx_stdlib_forge_wasm_archive}"
                        ${CREXX_FORGE_STDLIB_RXBINS}
                DEPENDS ${CREXX_FORGE_STDLIB_DEPENDS}
                WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
                COMMENT "Forging WebAssembly standard library archive librxstdlib_forge_wasm.a ..."
                VERBATIM)
        add_custom_target(rxstdlib_forge_wasm ALL DEPENDS "${_crexx_stdlib_forge_wasm_archive}")
        install(FILES "${_crexx_stdlib_forge_wasm_archive}" DESTINATION bin)
        install(FILES
                "${CMAKE_BINARY_DIR}/bin/librxlean_forge_wasm.a"
                "${CMAKE_BINARY_DIR}/bin/rxwasm.js"
                "${CMAKE_BINARY_DIR}/bin/rxwasm.wasm"
                "${CMAKE_BINARY_DIR}/bin/crexx_wasm_compiler"
                DESTINATION bin
                OPTIONAL)
    endif()
    if(BUILD_TESTING)

        set(_rxforge_test_prep_targets rxas rxlink rxdas rxforge rxvm_jit_orc rxstdlib_forge rxvml)
        if(TARGET rxlean_forge_lib)
            list(APPEND _rxforge_test_prep_targets rxlean_forge_lib)
        endif()
        if(TARGET rxstdlib_forge_wasm)
            list(APPEND _rxforge_test_prep_targets rxstdlib_forge_wasm)
        endif()
        # Each VM's harness launches a sequence of native Forge compilations.
        # Keep their wall-clock limits independent of other concurrent tests.
        crexx_add_driver_test(rxvm_jit_aot_rxbvm test_rxvm_jit_aot
                    $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm>
                    $<TARGET_FILE:rxvm_jit_orc> $<TARGET_FILE:rxforge>
                    $<TARGET_FILE:rxvme> "${CMAKE_BINARY_DIR}/bin/crexx${CMAKE_EXECUTABLE_SUFFIX}")
        set_tests_properties(rxvm_jit_aot_rxbvm PROPERTIES
                LABELS "interpreter;jit;aot;rxforge;regression" RUN_SERIAL TRUE TIMEOUT 0)
        crexx_register_test_prep_targets(TESTS rxvm_jit_aot_rxbvm
                TARGETS rxbvm rxvme fs fs_static ${_rxforge_test_prep_targets})

        set(_shared_cpool_decoy_rxbin "${CMAKE_CURRENT_BINARY_DIR}/test_shared_cpool_decoy.rxbin")
        crexx_add_tool_command(
                OUTPUT "${_shared_cpool_decoy_rxbin}"
                COMMAND $<TARGET_FILE:rxas> -n
                        -o "${CMAKE_CURRENT_BINARY_DIR}/test_shared_cpool_decoy"
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/rxas/test_shared_cpool_decoy.rxas"
                DEPENDS rxas "${CMAKE_CURRENT_SOURCE_DIR}/tests/rxas/test_shared_cpool_decoy.rxas"
                WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
                COMMENT "Assembling test_shared_cpool_decoy.rxas ..."
                VERBATIM)
        add_custom_target(test_shared_cpool_decoy_bin DEPENDS "${_shared_cpool_decoy_rxbin}")
        # Native payload finalizers post events at deterministic compact polls.
        set(_root_pending "${CMAKE_CURRENT_BINARY_DIR}/forge_root_pending")
        crexx_add_tool_command(
                OUTPUT "${_root_pending}.o"
                BYPRODUCTS "${_root_pending}.rxbin"
                COMMAND $<TARGET_FILE:rxas> -n -o "${_root_pending}"
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/rxas/forge_root_pending.rxas"
                COMMAND $<TARGET_FILE:rxforge> -s --no-stdlib --emit-obj
                        --package-symbol rxforge_pkg_root_pending
                        -o "${_root_pending}.o" "${_root_pending}.rxbin"
                DEPENDS rxas rxforge rxvm_jit_orc
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/rxas/forge_root_pending.rxas"
                VERBATIM)
        set_source_files_properties("${_root_pending}.o" PROPERTIES EXTERNAL_OBJECT TRUE)
        add_executable(test_rxvm_shared_cpool_forge tests/test_rxvm_shared_cpool_forge.c
                "${_root_pending}.o")
        target_include_directories(test_rxvm_shared_cpool_forge PRIVATE
                . ./jit ./rxvmplugin ../assembler ../binutils/include
                ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree
                ../third_party/utf8 ../interpreter/rxvml)
        target_link_libraries(test_rxvm_shared_cpool_forge PRIVATE
                rxvml rxpashim "${_crexx_stdlib_forge_archive}")
        set_property(TARGET test_rxvm_shared_cpool_forge APPEND PROPERTY
                LINK_DEPENDS "${_crexx_stdlib_forge_archive}")
        add_dependencies(test_rxvm_shared_cpool_forge rxstdlib_forge test_shared_cpool_decoy_bin)
        add_test(NAME rxvm_shared_cpool_forge
                COMMAND test_rxvm_shared_cpool_forge
                        "${_shared_cpool_decoy_rxbin}"
                        "${CMAKE_BINARY_DIR}/bin/providers")
        set_tests_properties(rxvm_shared_cpool_forge PROPERTIES
                LABELS "interpreter;jit;aot;rxforge;regression"
                PASS_REGULAR_EXPRESSION "RXVM_SHARED_CPOOL_FORGE_PASS"
                TIMEOUT 0)
        crexx_register_test_prep_targets(TESTS rxvm_shared_cpool_forge
                TARGETS test_rxvm_shared_cpool_forge test_shared_cpool_decoy_bin rxstdlib_forge)
        crexx_add_driver_test(rxvm_decimal_regression_pack_rxbvm test_rxvm_decimal_regression_pack
                    $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm> $<TARGET_FILE:rxvm_jit_orc>
                    $<TARGET_FILE_DIR:db_decimal_dynamic> $<TARGET_FILE:rxforge>)
        set_tests_properties(rxvm_decimal_regression_pack_rxbvm PROPERTIES
                LABELS "interpreter;decimal;jit;aot;rxforge;regression" TIMEOUT 0)
        crexx_register_test_prep_targets(TESTS rxvm_decimal_regression_pack_rxbvm
                TARGETS rxbvm ${_rxforge_test_prep_targets} db_decimal_dynamic
                        bcd370_decimal_dynamic dfp128_decimal_dynamic)
        crexx_add_driver_test(rxvm_copy_cow_and_bytecopy_rxbvm test_rxvm_copy_cow_and_bytecopy
                    $<TARGET_FILE:${_qa_assembler}> $<TARGET_FILE:${_qa_disassembler}> $<TARGET_FILE:rxbvm>
                    $<TARGET_FILE:rxvm_jit_orc> $<TARGET_FILE:rxforge> ${_qa_forge_options})
        set_tests_properties(rxvm_copy_cow_and_bytecopy_rxbvm PROPERTIES
                LABELS "interpreter;memory;rxas;jit;aot;rxforge;regression" TIMEOUT 0)
        crexx_register_test_prep_targets(TESTS rxvm_copy_cow_and_bytecopy_rxbvm
                TARGETS rxdas rxbvm ${_rxforge_test_prep_targets})
        crexx_add_driver_test(rxvm_safety_panics_rxbvm test_rxvm_safety_panics
                    $<TARGET_FILE:rxas> $<TARGET_FILE:rxbvm>
                    $<TARGET_FILE:rxvm_jit_orc> $<TARGET_FILE:rxforge>)
        set_tests_properties(rxvm_safety_panics_rxbvm PROPERTIES
                LABELS "interpreter;safety;jit;aot;rxforge;regression" TIMEOUT 0)
        crexx_register_test_prep_targets(TESTS rxvm_safety_panics_rxbvm
                TARGETS rxbvm ${_rxforge_test_prep_targets})
        if(TARGET rxtvm)
            crexx_add_driver_test(rxvm_jit_aot_rxtvm test_rxvm_jit_aot
                        $<TARGET_FILE:rxas> $<TARGET_FILE:rxtvm>
                        $<TARGET_FILE:rxvm_jit_orc> $<TARGET_FILE:rxforge>
                        $<TARGET_FILE:rxvme> "${CMAKE_BINARY_DIR}/bin/crexx${CMAKE_EXECUTABLE_SUFFIX}")
            set_tests_properties(rxvm_jit_aot_rxtvm PROPERTIES
                    LABELS "interpreter;jit;aot;rxforge;regression" RUN_SERIAL TRUE TIMEOUT 0)
            crexx_register_test_prep_targets(TESTS rxvm_jit_aot_rxtvm
                    TARGETS rxtvm rxvme fs fs_static ${_rxforge_test_prep_targets})
            crexx_add_driver_test(rxvm_decimal_regression_pack_rxtvm test_rxvm_decimal_regression_pack
                        $<TARGET_FILE:rxas> $<TARGET_FILE:rxtvm> $<TARGET_FILE:rxvm_jit_orc>
                        $<TARGET_FILE_DIR:db_decimal_dynamic> $<TARGET_FILE:rxforge>)
            set_tests_properties(rxvm_decimal_regression_pack_rxtvm PROPERTIES
                    LABELS "interpreter;decimal;jit;aot;rxforge;regression" TIMEOUT 0)
            crexx_register_test_prep_targets(TESTS rxvm_decimal_regression_pack_rxtvm
                    TARGETS rxtvm ${_rxforge_test_prep_targets} db_decimal_dynamic
                            bcd370_decimal_dynamic dfp128_decimal_dynamic)
            crexx_add_driver_test(rxvm_copy_cow_and_bytecopy_rxtvm test_rxvm_copy_cow_and_bytecopy
                        $<TARGET_FILE:${_qa_assembler}> $<TARGET_FILE:${_qa_disassembler}> $<TARGET_FILE:rxtvm>
                        $<TARGET_FILE:rxvm_jit_orc> $<TARGET_FILE:rxforge> ${_qa_forge_options})
            set_tests_properties(rxvm_copy_cow_and_bytecopy_rxtvm PROPERTIES
                    LABELS "interpreter;memory;rxas;jit;aot;rxforge;regression" TIMEOUT 0)
            crexx_register_test_prep_targets(TESTS rxvm_copy_cow_and_bytecopy_rxtvm
                    TARGETS rxdas rxtvm ${_rxforge_test_prep_targets})
            crexx_add_driver_test(rxvm_safety_panics_rxtvm test_rxvm_safety_panics
                        $<TARGET_FILE:rxas> $<TARGET_FILE:rxtvm>
                        $<TARGET_FILE:rxvm_jit_orc> $<TARGET_FILE:rxforge>)
            set_tests_properties(rxvm_safety_panics_rxtvm PROPERTIES
                    LABELS "interpreter;safety;jit;aot;rxforge;regression" TIMEOUT 0)
            crexx_register_test_prep_targets(TESTS rxvm_safety_panics_rxtvm
                    TARGETS rxtvm ${_rxforge_test_prep_targets})
        endif()
    endif()
else()
    message(STATUS "cREXX RXVM LLVM JIT/AOT backend: OFF")
endif()

if(BUILD_TESTING)
    add_executable(test_rxspawn_inheritance tests/test_rxspawn_inheritance.c)
    target_include_directories(test_rxspawn_inheritance PRIVATE
            . ./rxvmplugin ../assembler ../binutils/include
            ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
    target_link_libraries(test_rxspawn_inheritance PRIVATE rxvml Threads::Threads)
    add_test(NAME rxspawn_resource_inheritance COMMAND test_rxspawn_inheritance)
    set_tests_properties(rxspawn_resource_inheritance PROPERTIES
            LABELS "interpreter;spawn;sanitizer;concurrency;smoke"
            CREXX_PREP_TARGETS test_rxspawn_inheritance TIMEOUT 0)
    add_executable(test_rxvmfile tests/test_rxvmfile.c)
    target_include_directories(test_rxvmfile PRIVATE . ../platform)
    add_test(NAME rxvmfile_private_open COMMAND test_rxvmfile)
    set_tests_properties(rxvmfile_private_open PROPERTIES
            LABELS "interpreter;spawn;sanitizer;concurrency;smoke"
            CREXX_PREP_TARGETS test_rxvmfile TIMEOUT 0)
    if(RXSPAWN_BASELINE_SOURCE)
        add_executable(test_rxspawn_inheritance_baseline EXCLUDE_FROM_ALL
                tests/test_rxspawn_inheritance.c)
        target_include_directories(test_rxspawn_inheritance_baseline PRIVATE
                . ./rxvmplugin ../assembler ../binutils/include
                ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
        target_compile_definitions(test_rxspawn_inheritance_baseline PRIVATE
                RXSPAWN_TEST_SOURCE="${RXSPAWN_BASELINE_SOURCE}"
                RXSPAWN_TEST_BASELINE=1)
        target_link_libraries(test_rxspawn_inheritance_baseline PRIVATE rxvml Threads::Threads)
    endif()

    add_executable(test_rxcrexxcmd_flush tests/test_rxcrexxcmd_flush.c)
    target_include_directories(test_rxcrexxcmd_flush PRIVATE
            . ./rxvmplugin ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa
            ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
    target_link_libraries(test_rxcrexxcmd_flush PRIVATE rxvml)
    add_test(NAME crexx_address_unredirected_flush COMMAND test_rxcrexxcmd_flush)
    set_tests_properties(crexx_address_unredirected_flush PROPERTIES
            LABELS "interpreter;address;runtime")

    if(NOT WIN32)
        add_executable(test_rxspawn_posix_termination
                tests/test_rxspawn_posix_termination.c)
        target_include_directories(test_rxspawn_posix_termination PRIVATE .)
        add_test(NAME rxspawn_posix_termination
                COMMAND test_rxspawn_posix_termination)
        set_tests_properties(rxspawn_posix_termination PROPERTIES
                LABELS "interpreter;spawn;posix;sanitizer;concurrency"
                CREXX_PREP_TARGETS test_rxspawn_posix_termination
                TIMEOUT 0)
        add_executable(test_rxspawn_diagnostics
                tests/test_rxspawn_diagnostics.c)
        target_include_directories(test_rxspawn_diagnostics PRIVATE
                . ./rxvmplugin ../assembler ../binutils/include
                ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
        target_link_libraries(test_rxspawn_diagnostics PRIVATE rxvml)
        add_test(NAME rxspawn_posix_launch_diagnostic
                COMMAND test_rxspawn_diagnostics)
        set_tests_properties(rxspawn_posix_launch_diagnostic PROPERTIES
                LABELS "interpreter;spawn;diagnostic;posix"
                PASS_REGULAR_EXPRESSION
                        "PASS: POSIX child setup diagnostic names stage and errno")
    endif()
endif()
if(BUILD_TESTING)
    set(_crexx_vm_instrumented_targets rxbvm_instrumented)
    if(CREXX_THREADED_VM_SUPPORTED)
        list(APPEND _crexx_vm_instrumented_targets rxtvm_instrumented)
    endif()
    foreach(_rxvm_instrumented_target IN LISTS _crexx_vm_instrumented_targets)
        target_link_libraries(${_rxvm_instrumented_target} rxvmref rxbin)
        crexx_enable_vm_platform(${_rxvm_instrumented_target})
    endforeach()
endif()

# libcrexxsaa is intentionally thin and shared. On ELF platforms, every static
# archive pulled into it must be compiled as PIC.
foreach(_crexxsaa_static_dep rxvml rxvmref rxvmplugin mc_decimal_manual avl_tree rxpa rxbin platform decnumber)
    if(TARGET ${_crexxsaa_static_dep})
        set_target_properties(${_crexxsaa_static_dep} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    endif()
endforeach()

add_library(crexxsaa SHARED crexxsaa.c crexxsaa.h)
target_compile_definitions(crexxsaa PRIVATE CREXXSAA_BUILDING_LIBRARY)
target_link_libraries(crexxsaa PUBLIC rxvml rxvmplugin mc_decimal_manual avl_tree rxpa)
target_include_directories(crexxsaa PUBLIC
        .
        ./rxvmplugin
        ../assembler
        ../binutils/include
        ${CMAKE_SOURCE_DIR}/rxpa
        ../platform
        ../third_party/avl_tree
        ../third_party/utf8
        ../interpreter/rxvml)
set_target_properties(crexxsaa PROPERTIES
        OUTPUT_NAME crexxsaa
        POSITION_INDEPENDENT_CODE ON)
install(TARGETS crexxsaa
        RUNTIME DESTINATION bin
        LIBRARY DESTINATION bin
        ARCHIVE DESTINATION lib)
install(FILES crexxsaa.h rxvml.h rxvalue.h rxvmcaps.h rxvml/rxvm.h DESTINATION include)

add_executable(crexxsaa_tool crexxsaa_tool.c)
target_link_libraries(crexxsaa_tool PRIVATE crexxsaa)
target_include_directories(crexxsaa_tool PRIVATE .)
set_target_properties(crexxsaa_tool PROPERTIES
        OUTPUT_NAME crexxsaa
        ARCHIVE_OUTPUT_NAME crexxsaa_tool)
if(APPLE)
    set_target_properties(crexxsaa_tool PROPERTIES
            BUILD_RPATH "${CMAKE_BINARY_DIR}/bin"
            INSTALL_RPATH "@loader_path")
elseif(UNIX)
    set_target_properties(crexxsaa_tool PROPERTIES
            BUILD_RPATH "${CMAKE_BINARY_DIR}/bin"
            INSTALL_RPATH "$ORIGIN")
endif()
install(TARGETS crexxsaa_tool RUNTIME DESTINATION bin)

# RXPA Shim Library - Provides standard rxpa_ symbols for standalone targets
add_library(rxpashim STATIC rxpashim.c)
target_include_directories(rxpashim PUBLIC . ${CMAKE_SOURCE_DIR}/rxpa)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)

add_executable(test_value_factory_allocation tests/test_value_factory_allocation.c)
target_include_directories(test_value_factory_allocation PRIVATE . ../third_party/utf8 ../platform ../binutils/include)
target_link_libraries(test_value_factory_allocation PRIVATE rxvmref platform ${CREXX_MATH_LIBRARY})
add_test(NAME value_factory_allocation_failure COMMAND test_value_factory_allocation)
set_tests_properties(value_factory_allocation_failure PROPERTIES
        LABELS "unit;interpreter;allocation" TIMEOUT 0 CREXX_PREP_TARGETS test_value_factory_allocation)

# Value test executable
add_executable(ts_regvalue_tester tests/ts_regvalue_tester.c rxvalue.h rxvmvars.h)
target_include_directories(ts_regvalue_tester PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} . ../third_party/utf8 ../platform ../binutils/include)
target_link_libraries(ts_regvalue_tester rxvmref platform ${CREXX_MATH_LIBRARY})

add_executable(test_rxvmstem tests/test_rxvmstem.c rxvalue.h rxvmvars.h rxvmstem.h)
target_include_directories(test_rxvmstem PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} . ../third_party/utf8 ../platform ../binutils/include)
target_link_libraries(test_rxvmstem rxvmref platform ${CREXX_MATH_LIBRARY})

add_executable(test_rxvmstem_allocator_family
        tests/test_rxvmstem_allocator_family.c
        rxvalue.h rxvmvars.h rxvmstem.h)
target_include_directories(test_rxvmstem_allocator_family PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} . ../third_party/utf8 ../platform ../binutils/include)
target_link_libraries(test_rxvmstem_allocator_family
        rxvmref platform ${CREXX_MATH_LIBRARY})

add_executable(test_rxvm_cow
        tests/test_rxvm_cow.c
        rxvalue.h rxvmvars.h rxvmstem.h)
target_include_directories(test_rxvm_cow PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} . ../third_party/utf8 ../platform ../binutils/include)
target_link_libraries(test_rxvm_cow
        rxvmref platform ${CREXX_MATH_LIBRARY})

add_executable(test_rxvmmemory tests/test_rxvmmemory.c)
target_include_directories(test_rxvmmemory PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_rxvmmemory PRIVATE rxvmmemory Threads::Threads)

add_executable(test_rxvmmetaindex tests/test_rxvmmetaindex.c)
target_include_directories(test_rxvmmetaindex PRIVATE
        . ./rxvmplugin ../assembler ../binutils/include
        ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8)
target_link_libraries(test_rxvmmetaindex PRIVATE rxvmmemory Threads::Threads)
add_test(NAME rxvm_metadata_address_index COMMAND test_rxvmmetaindex)

add_executable(test_rxnano_unit rxnano/tests/test_rxnano_unit.c)
target_include_directories(test_rxnano_unit PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/rxnano
        ${RXNANO_PRIV_INCLUDES})
target_link_libraries(test_rxnano_unit PRIVATE rxnano_lib rxbin ${CREXX_MATH_LIBRARY})
add_test(NAME rxnano_unit COMMAND test_rxnano_unit)
set_tests_properties(rxnano_unit PROPERTIES
        LABELS "unit;interpreter;rxnano;decimal;regression"
        PASS_REGULAR_EXPRESSION "RXNANO_UNIT_PASS"
        TIMEOUT 0)
crexx_register_test_prep_targets(TESTS rxnano_unit TARGETS test_rxnano_unit)

if(BUILD_TESTING)
    foreach(_dec_var_spec IN ITEMS "nano:RXNANO_DEC_BACKEND_NANO=1"
                                   "full:RXNANO_DEC_BACKEND_FULL=1"
                                   "bcd370:RXNANO_DEC_BACKEND_BCD370=1")
        string(REPLACE ":" ";" _dec_pair "${_dec_var_spec}")
        list(GET _dec_pair 0 _dec_tag)
        list(GET _dec_pair 1 _dec_macro)

        add_library(rxnano_lib_${_dec_tag} STATIC EXCLUDE_FROM_ALL ${RXNANO_LIB_SOURCES})
        target_compile_definitions(rxnano_lib_${_dec_tag} PUBLIC ${_dec_macro})
        target_include_directories(rxnano_lib_${_dec_tag} PUBLIC
                ${CMAKE_CURRENT_SOURCE_DIR}/rxnano
                PRIVATE ${RXNANO_PRIV_INCLUDES})

        set(_v_cli_libs rxnano_lib_${_dec_tag} ${CREXX_MATH_LIBRARY})
        set(_v_cli_defs ${_dec_macro})
        if(NOT EMSCRIPTEN)
            list(APPEND _v_cli_defs RXNANO_ENABLE_DLOPEN=1)
            if(NOT WIN32 AND CMAKE_DL_LIBS)
                list(APPEND _v_cli_libs ${CMAKE_DL_LIBS})
            endif()
        endif()
        add_executable(rxnano_${_dec_tag} EXCLUDE_FROM_ALL ${_rxnano_cli_sources})
        target_include_directories(rxnano_${_dec_tag} PRIVATE
                ${CMAKE_CURRENT_SOURCE_DIR}/rxnano ${RXNANO_PRIV_INCLUDES})
        target_compile_definitions(rxnano_${_dec_tag} PRIVATE ${_v_cli_defs})
        target_link_libraries(rxnano_${_dec_tag} PRIVATE ${_v_cli_libs})

        add_executable(test_rxnano_unit_${_dec_tag} EXCLUDE_FROM_ALL rxnano/tests/test_rxnano_unit.c)
        target_include_directories(test_rxnano_unit_${_dec_tag} PRIVATE
                ${CMAKE_CURRENT_SOURCE_DIR}/rxnano ${RXNANO_PRIV_INCLUDES})
        target_link_libraries(test_rxnano_unit_${_dec_tag} PRIVATE
                rxnano_lib_${_dec_tag} rxbin ${CREXX_MATH_LIBRARY})
        add_test(NAME rxnano_unit_${_dec_tag} COMMAND test_rxnano_unit_${_dec_tag})
        set_tests_properties(rxnano_unit_${_dec_tag} PROPERTIES
                LABELS "unit;interpreter;rxnano;decimal;regression"
                PASS_REGULAR_EXPRESSION "RXNANO_UNIT_PASS"
                TIMEOUT 0)
        crexx_register_test_prep_targets(TESTS rxnano_unit_${_dec_tag}
                TARGETS test_rxnano_unit_${_dec_tag})
    endforeach()
endif()
set_tests_properties(rxvm_metadata_address_index PROPERTIES
        TIMEOUT 0 LABELS "interpreter;memory;regression"
        CREXX_PREP_TARGETS test_rxvmmetaindex)

add_executable(test_rxvmworker tests/test_rxvmworker.c rxvmworker.c)
target_include_directories(test_rxvmworker PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_rxvmworker PRIVATE rxvmmemory Threads::Threads)

add_executable(test_rxvmchannel_registry
        tests/test_rxvmchannel_registry.c)
target_include_directories(test_rxvmchannel_registry PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ../interpreter/rxvml ../assembler ../binutils/include ../platform ../third_party/avl_tree
        ../third_party/utf8 ${CMAKE_SOURCE_DIR}/rxpa)
target_link_libraries(test_rxvmchannel_registry PRIVATE rxvml Threads::Threads)

add_executable(test_rxvmchannel_process
        tests/test_rxvmchannel_process.c)
target_include_directories(test_rxvmchannel_process PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ../interpreter/rxvml ../assembler ../binutils/include ../platform ../third_party/avl_tree
        ../third_party/utf8 ${CMAKE_SOURCE_DIR}/rxpa)
target_link_libraries(test_rxvmchannel_process PRIVATE rxvml Threads::Threads)

add_executable(test_rxvmbyteendpoint tests/test_rxvmbyteendpoint.c)
target_include_directories(test_rxvmbyteendpoint PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ../interpreter/rxvml ../assembler ../binutils/include ../platform ../third_party/avl_tree
        ../third_party/utf8 ${CMAKE_SOURCE_DIR}/rxpa)
target_link_libraries(test_rxvmbyteendpoint PRIVATE rxvml Threads::Threads)

add_executable(test_rxvmchannel_byte tests/test_rxvmchannel_byte.c)
target_include_directories(test_rxvmchannel_byte PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ../interpreter/rxvml ../assembler ../binutils/include ../platform ../third_party/avl_tree
        ../third_party/utf8 ${CMAKE_SOURCE_DIR}/rxpa)
target_link_libraries(test_rxvmchannel_byte PRIVATE rxvml Threads::Threads)

add_executable(test_rxvmchannel_lifetime tests/test_rxvmchannel_lifetime.c)
target_include_directories(test_rxvmchannel_lifetime PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ../interpreter/rxvml ../assembler ../binutils/include ../platform ../third_party/avl_tree
        ../third_party/utf8 ${CMAKE_SOURCE_DIR}/rxpa)
target_link_libraries(test_rxvmchannel_lifetime PRIVATE rxvml Threads::Threads)

add_executable(test_rxvmactive tests/test_rxvmactive.c)
target_include_directories(test_rxvmactive PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ./rxvmplugin ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa
        ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
target_link_libraries(test_rxvmactive PRIVATE rxvml Threads::Threads)

add_executable(test_rxvmplugin_context tests/test_rxvmplugin_context.c)
target_include_directories(test_rxvmplugin_context PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ./rxvmplugin ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa
        ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
target_link_libraries(test_rxvmplugin_context PRIVATE
        rxvml rxvmplugin mc_decimal_manual Threads::Threads)
add_dependencies(test_rxvmplugin_context mc_decimal_dynamic)

add_executable(test_rxpa_concurrency tests/test_rxpa_concurrency.c)
target_include_directories(test_rxpa_concurrency PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ./rxvmplugin ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa
        ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
target_link_libraries(test_rxpa_concurrency rxvml Threads::Threads)

# Direct S4-D01 ABI/text tests: no nested builds or model inference.
add_executable(test_rxpa_host_services tests/test_rxpa_host_services.c)
target_include_directories(test_rxpa_host_services PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ./rxvmplugin ../assembler ../binutils/include
        ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
target_link_libraries(test_rxpa_host_services rxvml Threads::Threads)
foreach(kind IN ITEMS modern old)
    add_library(rxpa_host_fixture_${kind} MODULE tests/rxpa_host_service_fixture.c)
    target_link_libraries(rxpa_host_fixture_${kind} PRIVATE CREXX::RXPA)
    target_compile_definitions(rxpa_host_fixture_${kind} PRIVATE
        BUILD_DLL PLUGIN_ID=host_fixture_${kind})
    if(kind STREQUAL "old")
        target_compile_definitions(rxpa_host_fixture_${kind} PRIVATE OLD_MANIFEST)
    endif()
    set_target_properties(rxpa_host_fixture_${kind} PROPERTIES
        PREFIX "" SUFFIX ".rxplugin")
    add_dependencies(test_rxpa_host_services rxpa_host_fixture_${kind})
endforeach()
add_test(NAME rxpa_host_text_services COMMAND test_rxpa_host_services
        $<TARGET_FILE:rxpa_host_fixture_old> $<TARGET_FILE:rxpa_host_fixture_modern>)
set_tests_properties(rxpa_host_text_services PROPERTIES TIMEOUT 0
        LABELS "interpreter;plugins;rxpa;regression")
crexx_register_test_prep_targets(TESTS rxpa_host_text_services TARGETS test_rxpa_host_services)

add_executable(test_rxpa_worker_startup tests/test_rxpa_worker_startup.c)
target_include_directories(test_rxpa_worker_startup PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ./rxvmplugin ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa
        ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
target_link_libraries(test_rxpa_worker_startup rxvml Threads::Threads)
foreach(mode IN ITEMS attached callback)
    add_test(NAME rxpa_worker_startup_${mode}
        COMMAND test_rxpa_worker_startup ${mode}
                ${CMAKE_CURRENT_BINARY_DIR}/test_program_generation_control.rxbin)
    set_tests_properties(rxpa_worker_startup_${mode} PROPERTIES
        TIMEOUT 0 LABELS "interpreter;worker;plugins;rxpa;regression")
    crexx_register_test_prep_targets(TESTS rxpa_worker_startup_${mode}
        TARGETS test_rxpa_worker_startup test_program_generation_control_bins)
endforeach()

add_executable(test_rxpa_odbc tests/test_rxpa_odbc.c)
target_include_directories(test_rxpa_odbc PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ./rxvmplugin ../assembler ../binutils/include ${CMAKE_SOURCE_DIR}/rxpa
        ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
target_link_libraries(test_rxpa_odbc rxvml Threads::Threads)

add_executable(test_rxpa_odbc_old_host tests/test_rxpa_odbc_old_host.c)
target_include_directories(test_rxpa_odbc_old_host PRIVATE
        ${CMAKE_SOURCE_DIR}/rxpa ../platform)
target_link_libraries(test_rxpa_odbc_old_host rxpa Threads::Threads)

add_executable(test_jtable_policy tests/test_jtable_policy.c)
target_include_directories(test_jtable_policy PRIVATE ../binutils/include)

add_executable(test_signal_mask tests/test_signal_mask.c rxsignal.h)
target_include_directories(test_signal_mask PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(mutate_jtable_rxbin tests/mutate_jtable_rxbin.c)
target_link_libraries(mutate_jtable_rxbin PRIVATE rxbin)
target_include_directories(mutate_jtable_rxbin PRIVATE
        ../binutils/include
        ../platform)

add_executable(mutate_retired_process_opcode
        tests/mutate_retired_process_opcode.c)
target_link_libraries(mutate_retired_process_opcode PRIVATE rxbin)
target_include_directories(mutate_retired_process_opcode PRIVATE
        ../binutils/include
        ../platform)

add_executable(test_rxpa_utf_validation
        tests/test_rxpa_utf_validation.c
        rxpafuncs.c
        rxvmactive.c
        rxvmworker.c
        rxvalue.h
        rxvmvars.h)
target_include_directories(test_rxpa_utf_validation PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        .
        ../assembler
        ../binutils/include
        ${CMAKE_SOURCE_DIR}/rxpa
        ../platform
        ../third_party/avl_tree
        ../third_party/utf8
        ../interpreter/rxvml)
target_link_libraries(test_rxpa_utf_validation rxvmref platform ${CREXX_MATH_LIBRARY})

# Enable testing
enable_testing()

add_test(
        NAME rxvm_product_entry_point
        COMMAND ${CMAKE_COMMAND}
                "-DRXVM=${CREXX_RXVM_EXECUTABLE}"
                "-DCONCRETE_VM=$<TARGET_FILE:${CREXX_DEFAULT_VM_TARGET}>"
                "-DCONCRETE_NAME=$<TARGET_FILE_NAME:${CREXX_DEFAULT_VM_TARGET}>"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxvm_product.cmake)
set_tests_properties(rxvm_product_entry_point PROPERTIES
        LABELS "interpreter;build;dispatch")

add_test(NAME rxvmstem_storage COMMAND test_rxvmstem)
add_test(NAME rxvmstem_allocator_family COMMAND test_rxvmstem_allocator_family)
add_test(NAME rxvm_cow_copy_and_ownership COMMAND test_rxvm_cow)
set_tests_properties(rxvm_cow_copy_and_ownership PROPERTIES
        LABELS "unit;interpreter;memory;regression" TIMEOUT 0)
crexx_register_test_prep_targets(TESTS rxvm_cow_copy_and_ownership TARGETS test_rxvm_cow)
add_test(NAME rxvmmemory_allocator COMMAND test_rxvmmemory)
add_test(NAME rxvmworker_lifecycle COMMAND test_rxvmworker)
add_test(NAME rxvmchannel_provider_registry COMMAND test_rxvmchannel_registry)
set_tests_properties(rxvmchannel_provider_registry PROPERTIES
        LABELS "interpreter;perf3;gate-f;f1c;channels;provider-registry")
add_test(NAME rxvmbyteendpoint_substrate COMMAND test_rxvmbyteendpoint)
set_tests_properties(rxvmbyteendpoint_substrate PROPERTIES
        LABELS "interpreter;perf3;gate-f;f1d;channels;byte-endpoint;lifecycle")
add_test(NAME rxvmchannel_byte_provider COMMAND test_rxvmchannel_byte)
add_test(NAME rxvmchannel_request_lifetime COMMAND test_rxvmchannel_lifetime)
set_tests_properties(rxvmchannel_request_lifetime PROPERTIES
        TIMEOUT 0 LABELS "interpreter;channels;byte-endpoint;lifecycle"
        CREXX_PREP_TARGETS test_rxvmchannel_lifetime)
set_tests_properties(rxvmchannel_byte_provider PROPERTIES
        LABELS "interpreter;perf3;gate-f;f1d;channels;byte-endpoint;provider-reference")
add_test(NAME rxvmactive_isolation COMMAND test_rxvmactive)
add_test(NAME rxvmplugin_context_ownership
        COMMAND test_rxvmplugin_context
                "$<TARGET_FILE_DIR:mc_decimal_dynamic>"
                "rxvm_mc_decimal"
                "decnumber")
add_test(NAME rxpa_static_catalogue_replay
        COMMAND test_rxpa_concurrency static)
add_test(NAME rxpa_static_session_lifecycle
        COMMAND test_rxpa_concurrency session)
add_test(NAME rxpa_session_factory_failure_rollback
        COMMAND test_rxpa_concurrency session-failure)
add_test(NAME rxpa_session_manifest_fail_closed
        COMMAND test_rxpa_concurrency session-malformed)
add_test(NAME rxpa_float_static_alias_binding
        COMMAND test_rxpa_concurrency float-static)
add_test(NAME rxpa_legacy_call_serialization
        COMMAND test_rxpa_concurrency legacy)
add_test(NAME rxpa_process_reentrant_overlap
        COMMAND test_rxpa_concurrency reentrant)
add_test(NAME rxpa_legacy_recursive_reentry
        COMMAND test_rxpa_concurrency recursive)
add_test(NAME rxpa_branch_free_load_binding
        COMMAND test_rxpa_concurrency binding)
add_test(NAME rxpa_bound_legacy_serialization
        COMMAND test_rxpa_concurrency bound-legacy)
add_test(NAME rxpa_legacy_transition_quiescence
        COMMAND test_rxpa_concurrency transition)
add_test(NAME rxpa_worker_startup_transition
        COMMAND test_rxpa_concurrency startup-transition)
set_tests_properties(rxpa_worker_startup_transition PROPERTIES
        TIMEOUT 0 LABELS "interpreter;worker;plugins;rxpa;regression")
crexx_register_test_prep_targets(TESTS rxpa_worker_startup_transition
        TARGETS test_rxpa_concurrency)
add_test(NAME rxpa_main_thread_affinity
        COMMAND test_rxpa_concurrency main-thread)
set_tests_properties(rxpa_main_thread_affinity PROPERTIES
        TIMEOUT 0 LABELS "interpreter;worker;plugins;rxpa;regression")
crexx_register_test_prep_targets(TESTS rxpa_main_thread_affinity
        TARGETS test_rxpa_concurrency)
set_tests_properties(rxvmmemory_allocator PROPERTIES
        LABELS "interpreter;memory")
set_tests_properties(rxvmworker_lifecycle PROPERTIES
        LABELS "interpreter;memory;worker")
set_tests_properties(rxvmactive_isolation PROPERTIES
        LABELS "interpreter;worker;signals")
set_tests_properties(rxvmplugin_context_ownership PROPERTIES
        LABELS "interpreter;worker;plugins;decimal")
set_tests_properties(
        rxpa_static_catalogue_replay
        rxpa_static_session_lifecycle
        rxpa_session_factory_failure_rollback
        rxpa_session_manifest_fail_closed
        rxpa_float_static_alias_binding
        rxpa_legacy_call_serialization
        rxpa_process_reentrant_overlap
        rxpa_legacy_recursive_reentry
        rxpa_branch_free_load_binding
        rxpa_bound_legacy_serialization
        rxpa_legacy_transition_quiescence
        PROPERTIES LABELS "interpreter;worker;plugins;rxpa")
set_tests_properties(
        rxpa_static_session_lifecycle
        rxpa_legacy_call_serialization
        rxpa_process_reentrant_overlap
        rxpa_bound_legacy_serialization
        rxpa_legacy_transition_quiescence
        PROPERTIES TIMEOUT 0)
set_tests_properties(rxvmstem_storage PROPERTIES
        LABELS "interpreter;stem;nr15")
set_tests_properties(rxvmstem_allocator_family PROPERTIES
        LABELS "interpreter;stem;memory")

crexx_label_concurrency_tests(SP01
        rxvmmemory_allocator
        rxvmworker_lifecycle
        rxvmactive_isolation
        rxvmplugin_context_ownership
        rxpa_static_catalogue_replay
        rxpa_static_session_lifecycle
        rxpa_session_factory_failure_rollback
        rxpa_session_manifest_fail_closed
        rxpa_float_static_alias_binding
        rxpa_legacy_call_serialization
        rxpa_process_reentrant_overlap
        rxpa_legacy_recursive_reentry
        rxpa_branch_free_load_binding
        rxpa_bound_legacy_serialization
        rxpa_legacy_transition_quiescence)
crexx_label_concurrency_tests(SP02 rxvmchannel_provider_registry)
crexx_label_concurrency_tests(SP03
        rxvmchannel_provider_registry
        rxvmbyteendpoint_substrate
        rxvmchannel_byte_provider)
crexx_label_concurrency_tests(SP04
        rxvmchannel_provider_registry
        rxvmbyteendpoint_substrate
        rxvmchannel_byte_provider)

add_test(
        NAME crexxsaa_cache_tool_location
        COMMAND crexxsaa_tool --cache-dir ${CMAKE_CURRENT_BINARY_DIR}/crexxsaa-cache-tool-test --location)
set_tests_properties(crexxsaa_cache_tool_location PROPERTIES
        PASS_REGULAR_EXPRESSION "crexxsaa-cache-tool-test")

add_test(
        NAME crexxsaa_cache_tool_clear
        COMMAND crexxsaa_tool --cache-dir ${CMAKE_CURRENT_BINARY_DIR}/crexxsaa-cache-tool-test --clear --list)
set_tests_properties(crexxsaa_cache_tool_clear PROPERTIES
        PASS_REGULAR_EXPRESSION "cleared")

add_test(
        NAME rxpa_utf_validation
        COMMAND test_rxpa_utf_validation
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpa_utf_validation PROPERTIES LABELS "interpreter;rxpa;utf")

function(crexx_add_vm_expected_failure_test)
    set(options)
    set(oneValueArgs NAME RUNNER EXPECTED_EXIT_CODE EXPECTED_FAILURE_DESCRIPTION)
    set(multiValueArgs RXVM_ARGS REQUIRED_OUTPUT_REGEX FORBIDDEN_OUTPUT_REGEX TEST_LABELS PREP_TARGETS)
    cmake_parse_arguments(CREXX "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT CREXX_NAME OR NOT CREXX_RUNNER OR "${CREXX_EXPECTED_EXIT_CODE}" STREQUAL "")
        message(FATAL_ERROR
                "crexx_add_vm_expected_failure_test requires NAME, RUNNER, and EXPECTED_EXIT_CODE")
    endif()

    set(_crexx_script "${CMAKE_CURRENT_BINARY_DIR}/${CREXX_NAME}_expected_failure.cmake")
    crexx_write_runtime_script(
            OUTPUT "${_crexx_script}"
            NAME "${CREXX_NAME}"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            RUNNER "${CREXX_RUNNER}"
            PROGRAM "${CREXX_RXVM_ARGS}"
            EXPECTED_EXIT_CODE "${CREXX_EXPECTED_EXIT_CODE}"
            EXPECTED_FAILURE_DESCRIPTION "${CREXX_EXPECTED_FAILURE_DESCRIPTION}"
            REQUIRED_OUTPUT_REGEX ${CREXX_REQUIRED_OUTPUT_REGEX}
            FORBIDDEN_OUTPUT_REGEX ${CREXX_FORBIDDEN_OUTPUT_REGEX}
    )
    add_test(
            NAME ${CREXX_NAME}
            COMMAND ${CMAKE_COMMAND} -P "${_crexx_script}"
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )
    if(CREXX_TEST_LABELS)
        set_tests_properties(${CREXX_NAME} PROPERTIES LABELS "${CREXX_TEST_LABELS}")
    endif()
    if(CREXX_PREP_TARGETS)
        crexx_register_test_prep_targets(TESTS ${CREXX_NAME}
                TARGETS ${CREXX_PREP_TARGETS})
    endif()
endfunction()

function(crexx_add_vm_test)
    set(options)
    set(oneValueArgs NAME PASS_REGULAR_EXPRESSION EXPECTED_EXIT_CODE EXPECTED_FAILURE_DESCRIPTION)
    set(multiValueArgs RXVM_ARGS REQUIRED_OUTPUT_REGEX FORBIDDEN_OUTPUT_REGEX PREP_TARGETS)
    cmake_parse_arguments(CREXX "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(CREXX_PASS_REGULAR_EXPRESSION AND NOT "${CREXX_EXPECTED_EXIT_CODE}" STREQUAL "")
        message(FATAL_ERROR
                "${CREXX_NAME}: expected-failure tests must not use PASS_REGULAR_EXPRESSION")
    endif()

    if(NOT "${CREXX_EXPECTED_EXIT_CODE}" STREQUAL "")
        crexx_add_vm_expected_failure_test(
                NAME ${CREXX_NAME}
                RUNNER ${CREXX_RXVM_EXECUTABLE}
                RXVM_ARGS ${CREXX_RXVM_ARGS}
                EXPECTED_EXIT_CODE ${CREXX_EXPECTED_EXIT_CODE}
                EXPECTED_FAILURE_DESCRIPTION "${CREXX_EXPECTED_FAILURE_DESCRIPTION}"
                REQUIRED_OUTPUT_REGEX ${CREXX_REQUIRED_OUTPUT_REGEX}
                FORBIDDEN_OUTPUT_REGEX ${CREXX_FORBIDDEN_OUTPUT_REGEX}
        )
    else()
        add_test(
                NAME ${CREXX_NAME}
                COMMAND ${CREXX_RXVM_EXECUTABLE} ${CREXX_RXVM_ARGS}
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        )

        if(CREXX_PASS_REGULAR_EXPRESSION)
            set_tests_properties(${CREXX_NAME} PROPERTIES
                    PASS_REGULAR_EXPRESSION "${CREXX_PASS_REGULAR_EXPRESSION}")
        endif()
    endif()
    crexx_register_test_prep_targets(TESTS ${CREXX_NAME}
            TARGETS rxvm ${CREXX_PREP_TARGETS})
endfunction()

function(crexx_add_rxas_vm_binary SOURCE_NAME DESCRIPTION)
    crexx_add_tool_command(
            OUTPUT ${SOURCE_NAME}.rxbin
            COMMAND $<TARGET_FILE:rxas> -o ${SOURCE_NAME} ${CMAKE_CURRENT_SOURCE_DIR}/tests/${SOURCE_NAME}
            DEPENDS tests/${SOURCE_NAME}.rxas rxas rxvm mc_decimal_dynamic
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "cREXX RXAS Instruction Tests (${DESCRIPTION}) ..."
    )

    add_custom_target(run_${SOURCE_NAME} ALL DEPENDS ${SOURCE_NAME}.rxbin)
    add_dependencies(run_${SOURCE_NAME} rxvm)
endfunction()

function(crexx_add_generated_jtable_matrix ALGORITHM DISPLAY_NAME)
    set(SOURCE_NAME tests_jump_table_${ALGORITHM}_sources)
    set(GENERATED_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/${SOURCE_NAME}.rxas)
    file(READ ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_jump_table_linear_sources.rxas MATRIX_SOURCE)
    string(REPLACE " linear" " ${ALGORITHM}" MATRIX_SOURCE "${MATRIX_SOURCE}")
    string(REPLACE "Linear" "${DISPLAY_NAME}" MATRIX_SOURCE "${MATRIX_SOURCE}")
    file(GENERATE OUTPUT ${GENERATED_SOURCE} CONTENT "${MATRIX_SOURCE}")

    crexx_add_tool_command(
            OUTPUT ${SOURCE_NAME}.rxbin
            COMMAND $<TARGET_FILE:rxas> -o ${SOURCE_NAME} ${GENERATED_SOURCE}
            DEPENDS tests/tests_jump_table_linear_sources.rxas rxas rxvm mc_decimal_dynamic
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "cREXX RXAS Instruction Tests (${ALGORITHM} jump table source matrix) ..."
    )
    add_custom_target(run_${SOURCE_NAME} ALL DEPENDS ${SOURCE_NAME}.rxbin)
    add_dependencies(run_${SOURCE_NAME} rxvm)
    crexx_add_vm_test(
            NAME rxasjumptable${ALGORITHM}sources
            PREP_TARGETS run_${SOURCE_NAME} RXVM_ARGS ${SOURCE_NAME}
            PASS_REGULAR_EXPRESSION "PASS: Jump Table ${DISPLAY_NAME} Source Matrix")
endfunction()

function(crexx_add_jtable_corruption_base ALGORITHM)
    set(BASE_NAME tests_jump_table_corruption_${ALGORITHM})
    set(BASE_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/${BASE_NAME}.rxas")
    set(BASE_RXBIN "${CMAKE_CURRENT_BINARY_DIR}/${BASE_NAME}.rxbin")
    set(BASE_TARGET prepare_${BASE_NAME})

    if(TARGET ${BASE_TARGET})
        return()
    endif()

    set(ALGORITHM "${ALGORITHM}")
    configure_file(
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_jump_table_corruption.rxas.in
            ${BASE_SOURCE}
            @ONLY)

    crexx_add_tool_command(
            OUTPUT ${BASE_RXBIN}
            COMMAND $<TARGET_FILE:rxas> -o ${BASE_NAME} ${BASE_SOURCE}
            DEPENDS ${BASE_SOURCE} rxas
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "cREXX RXAS jump-table corruption base (${ALGORITHM}) ...")

    add_custom_target(${BASE_TARGET} DEPENDS ${BASE_RXBIN})
endfunction()

function(crexx_add_jtable_corruption_fixture NAME ALGORITHM MUTATION)
    set(BASE_NAME tests_jump_table_corruption_${ALGORITHM})
    set(BASE_RXBIN "${CMAKE_CURRENT_BINARY_DIR}/${BASE_NAME}.rxbin")
    set(BASE_TARGET prepare_${BASE_NAME})
    set(CORRUPT_RXBIN "${CMAKE_CURRENT_BINARY_DIR}/${NAME}.rxbin")

    crexx_add_jtable_corruption_base(${ALGORITHM})

    add_custom_command(
            OUTPUT ${CORRUPT_RXBIN}
            COMMAND $<TARGET_FILE:mutate_jtable_rxbin>
                    ${BASE_RXBIN} ${CORRUPT_RXBIN} ${MUTATION}
            DEPENDS ${BASE_RXBIN} ${BASE_TARGET} mutate_jtable_rxbin
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "Mutating jump table ${NAME} (${MUTATION}) ...")

    add_custom_target(run_${NAME} ALL DEPENDS ${CORRUPT_RXBIN})
    add_dependencies(run_${NAME} ${BASE_TARGET})
    add_test(
            NAME ${NAME}_rxvm
            COMMAND ${CMAKE_COMMAND}
                    -DRUNNER=${CREXX_RXVM_EXECUTABLE}
                    -DRXBIN=${CORRUPT_RXBIN}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_jtable_corruption.cmake
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${NAME}_rxvm PROPERTIES
            LABELS "interpreter;rxas;jtable;corruption")
    crexx_register_test_prep_targets(TESTS ${NAME}_rxvm
            TARGETS run_${NAME} rxvm)
endfunction()

function(crexx_add_rxas_vm_failure_regex NAME SOURCE_NAME EXPECTED_REGEX)
    set(SCRIPT_FILE "${CMAKE_CURRENT_BINARY_DIR}/${NAME}.cmake")
    set(SCRIPT_CONTENT "")
    set(DOLLAR "$")

    string(APPEND SCRIPT_CONTENT
            "execute_process(\n"
            "  COMMAND \"$<TARGET_FILE:${_qa_assembler}>\" -o \"${SOURCE_NAME}\" \"${CMAKE_CURRENT_SOURCE_DIR}/tests/${SOURCE_NAME}.rxas\"\n"
            "  WORKING_DIRECTORY \"${CMAKE_CURRENT_BINARY_DIR}\"\n"
            "  OUTPUT_VARIABLE rxas_out\n"
            "  ERROR_VARIABLE rxas_err\n"
            "  RESULT_VARIABLE rxas_res\n"
            ")\n"
            "if(NOT rxas_res EQUAL 0)\n"
            "  message(FATAL_ERROR \"rxas failed for ${SOURCE_NAME}.\\nSTDOUT:\\n${DOLLAR}{rxas_out}\\nSTDERR:\\n${DOLLAR}{rxas_err}\")\n"
            "endif()\n"
            "execute_process(\n"
            "  COMMAND \"${CREXX_RXVM_EXECUTABLE}\" \"${SOURCE_NAME}\"\n"
            "  WORKING_DIRECTORY \"${CMAKE_CURRENT_BINARY_DIR}\"\n"
            "  OUTPUT_VARIABLE rxvm_out\n"
            "  ERROR_VARIABLE rxvm_err\n"
            "  RESULT_VARIABLE rxvm_res\n"
            ")\n"
            "set(full_out \"${DOLLAR}{rxvm_out}${DOLLAR}{rxvm_err}\")\n"
            "string(REPLACE \"\\r\\n\" \"\\n\" full_out \"${DOLLAR}{full_out}\")\n"
            "if(NOT full_out MATCHES \"${EXPECTED_REGEX}\")\n"
            "  message(FATAL_ERROR \"Expected ${SOURCE_NAME} to report ${EXPECTED_REGEX}.\\nSTDOUT/STDERR:\\n${DOLLAR}{full_out}\\nExit: ${DOLLAR}{rxvm_res}\")\n"
            "endif()\n")

    file(GENERATE OUTPUT "${SCRIPT_FILE}" CONTENT "${SCRIPT_CONTENT}")

    add_test(
            NAME ${NAME}
            COMMAND ${CMAKE_COMMAND} -P "${SCRIPT_FILE}"
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${NAME} PROPERTIES LABELS "interpreter;rxas;utf")
    if(CREXX_QA_RXVM_ONLY)
        set_property(TEST ${NAME} PROPERTY CREXX_RXVM_PREP_TARGETS rxvm)
    endif()
    # This wrapper assembles at runtime before launching the product VM.
    crexx_register_test_prep_targets(TESTS ${NAME} TARGETS rxas rxvm)
endfunction()

function(crexx_add_rxas_rejection name source line reason)
    set(extra_args)
    set(prep rxas)
    if(source STREQUAL "tests_jump_table_bad_numeric_key")
        list(APPEND extra_args "-DVM=${CREXX_RXVM_EXECUTABLE}")
        list(APPEND prep rxvm)
    endif()
    add_test(NAME ${name}
            COMMAND ${CMAKE_COMMAND}
                "-DRXAS=$<TARGET_FILE:rxas>"
                "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/${source}.rxas"
                "-DERROR_LINE=${line}"
                "-DREASON=${reason}"
                ${extra_args}
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxas_rejection.cmake"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(${name} PROPERTIES LABELS "interpreter;rxas;jtable")
    crexx_register_test_prep_targets(TESTS ${name} TARGETS ${prep})
endfunction()

# Value Tests
add_test(
		NAME ts_regvalue_tester
		COMMAND ts_regvalue_tester
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)
add_test(
        NAME test_jtable_policy
        COMMAND test_jtable_policy
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)
set_tests_properties(test_jtable_policy PROPERTIES LABELS "interpreter;rxas;jtable")
add_test(
        NAME test_signal_mask
        COMMAND test_signal_mask
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)
set_tests_properties(test_signal_mask PROPERTIES LABELS "interpreter;signal")

# Instruction Sanity Tests - Raise uncaptured signal
crexx_add_tool_command(
		OUTPUT tests_signals.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_signals ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_signals
		DEPENDS tests/tests_signals.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Instruction Tests (raise uncaptured signal) ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_signals ALL DEPENDS tests_signals.rxbin)

crexx_add_vm_test(
        NAME rxassignalstests
        PREP_TARGETS run_tests_signals RXVM_ARGS tests_signals
        EXPECTED_EXIT_CODE 30
        EXPECTED_FAILURE_DESCRIPTION "uncaught SIGNAL OTHER from tests_signals"
        REQUIRED_OUTPUT_REGEX
            "7\\. Should signal with a PANIC"
            "PANIC: Test 7 message \\(SIGNAL OTHER\\)"
)
if(BUILD_TESTING)
    set(_instrumented_signal_required_output
            "PANIC: Test 7 message \\(SIGNAL OTHER\\)"
            "VM instrumentation: PASS .*branches=[1-9][0-9]* calls=[1-9][0-9]* returns=[1-9][0-9]* interrupts=[1-9][0-9]*/[1-9][0-9]*/[1-9][0-9]*/[1-9][0-9]*")
    crexx_add_vm_expected_failure_test(
            NAME rxvminstrumentedsignaltests
            RUNNER $<TARGET_FILE:rxvm_instrumented>
            RXVM_ARGS tests_signals
            EXPECTED_EXIT_CODE 30
            EXPECTED_FAILURE_DESCRIPTION "instrumented VM uncaught SIGNAL OTHER"
            REQUIRED_OUTPUT_REGEX ${_instrumented_signal_required_output}
            TEST_LABELS interpreter instrumentation signal)
    crexx_add_vm_expected_failure_test(
            NAME rxbvminstrumentedsignaltests
            RUNNER $<TARGET_FILE:rxbvm_instrumented>
            RXVM_ARGS tests_signals
            EXPECTED_EXIT_CODE 30
            EXPECTED_FAILURE_DESCRIPTION "instrumented threaded VM uncaught SIGNAL OTHER"
            REQUIRED_OUTPUT_REGEX ${_instrumented_signal_required_output}
            TEST_LABELS interpreter instrumentation signal)
    crexx_register_test_prep_targets(
            TESTS rxvminstrumentedsignaltests
            TARGETS ${_crexx_default_instrumented_vm_target} run_tests_signals)
    crexx_register_test_prep_targets(
            TESTS rxbvminstrumentedsignaltests
            TARGETS rxbvm_instrumented run_tests_signals)
endif()

# Instruction Sanity Tests - fallback panic location and source reporting
crexx_add_tool_command(
		OUTPUT tests_panic_source.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_panic_source ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_panic_source
		DEPENDS tests/tests_panic_source.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Instruction Tests (fallback panic source reporting) ..."
)

add_custom_target(run_tests_panic_source ALL DEPENDS tests_panic_source.rxbin)

crexx_add_vm_test(
        NAME rxaspanicaddresstests
        PREP_TARGETS run_tests_panic_source RXVM_ARGS tests_panic_source
        EXPECTED_EXIT_CODE 6
        EXPECTED_FAILURE_DESCRIPTION "conversion panic with bytecode address"
        REQUIRED_OUTPUT_REGEX
            "PANIC: \\(SIGNAL CONVERSION_ERROR\\)"
            "address [0-9]+ \\(0x[0-9a-fA-F]+\\)"
)
crexx_add_vm_test(
        NAME rxaspanicsourcetests
        PREP_TARGETS run_tests_panic_source RXVM_ARGS tests_panic_source
        EXPECTED_EXIT_CODE 6
        EXPECTED_FAILURE_DESCRIPTION "conversion panic with source location"
        REQUIRED_OUTPUT_REGEX
            "PANIC: \\(SIGNAL CONVERSION_ERROR\\)"
            "source: panic_source\\.rexx:7:3:"
)

# Breakpoint metadata describes the assembled image. A register-backed
# TRACE event is available under -n and omitted by physical optimization.
crexx_add_tool_command(
        OUTPUT tests_breakpoint_address.rxbin tests_breakpoint_address_optimized.rxbin
        COMMAND $<TARGET_FILE:rxas> -n -o tests_breakpoint_address ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_breakpoint_address.rxas
        COMMAND $<TARGET_FILE:rxas> -O1 -o tests_breakpoint_address_optimized ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_breakpoint_address.rxas
        DEPENDS tests/tests_breakpoint_address.rxas rxas rxvm mc_decimal_dynamic
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Assembling breakpoint metadata with and without physical optimization"
)
add_custom_target(run_tests_breakpoint_address ALL DEPENDS
        tests_breakpoint_address.rxbin tests_breakpoint_address_optimized.rxbin)

add_test(NAME rxasbreakpointaddresstests COMMAND ${CMAKE_COMMAND}
        "-DVM=${CREXX_RXVM_EXECUTABLE}" "-DIMAGE=${CMAKE_CURRENT_BINARY_DIR}/tests_breakpoint_address_optimized.rxbin"
        -DMODE=O1 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_breakpoint.cmake")
add_test(NAME rxasbreakpointtraceeventtests COMMAND ${CMAKE_COMMAND}
        "-DVM=${CREXX_RXVM_EXECUTABLE}" "-DIMAGE=${CMAKE_CURRENT_BINARY_DIR}/tests_breakpoint_address.rxbin"
        -DMODE=n -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_breakpoint.cmake")
crexx_register_test_prep_targets(TESTS rxasbreakpointaddresstests rxasbreakpointtraceeventtests
        TARGETS rxvm run_tests_breakpoint_address)
if(BUILD_TESTING)
    add_test(NAME rxvminstrumentedbreakpointtests
            COMMAND $<TARGET_FILE:rxvm_instrumented> tests_breakpoint_address
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    add_test(NAME rxbvminstrumentedbreakpointtests
            COMMAND $<TARGET_FILE:rxbvm_instrumented> tests_breakpoint_address
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(rxvminstrumentedbreakpointtests rxbvminstrumentedbreakpointtests PROPERTIES
            PASS_REGULAR_EXPRESSION "VM instrumentation: PASS .*returns=[1-9][0-9]* interrupts=[1-9][0-9]*/[1-9][0-9]*/[1-9][0-9]*/0"
            LABELS "interpreter;instrumentation;breakpoint")
    crexx_register_test_prep_targets(
            TESTS rxvminstrumentedbreakpointtests
            TARGETS ${_crexx_default_instrumented_vm_target} run_tests_breakpoint_address)
    crexx_register_test_prep_targets(
            TESTS rxbvminstrumentedbreakpointtests
            TARGETS rxbvm_instrumented run_tests_breakpoint_address)
endif()

# Instruction Sanity Tests - register flag partitioning
crexx_add_rxas_vm_binary(tests_register_flags "register flag partitioning")
crexx_add_vm_test(NAME rxasregisterflagtests PREP_TARGETS run_tests_register_flags RXVM_ARGS tests_register_flags PASS_REGULAR_EXPRESSION "PASS: Register Flag Partition")

# Instruction Sanity Tests - UTF status cache flags
crexx_add_rxas_vm_binary(tests_utf_flags "UTF flag cache")
crexx_add_vm_test(NAME rxasutfflagtests PREP_TARGETS run_tests_utf_flags RXVM_ARGS tests_utf_flags PASS_REGULAR_EXPRESSION "PASS: UTF Flag Cache")
crexx_add_rxas_vm_failure_regex(rxasutfboundaryfreadlinetests tests_utf_freadline_boundary "UNICODE_ERROR")
crexx_add_rxas_vm_failure_regex(rxasutfboundaryfreadcdpttests tests_utf_freadcdpt_boundary "UNICODE_ERROR")

# Instruction Sanity Tests - bulk attribute insert/delete
crexx_add_rxas_vm_binary(tests_attributes "attribute bulk insert/delete")
crexx_add_vm_test(NAME rxasattributebulktests PREP_TARGETS run_tests_attributes RXVM_ARGS tests_attributes PASS_REGULAR_EXPRESSION "PASS: Attribute Bulk Ops")

# Instruction Sanity Tests - reference values
crexx_add_rxas_vm_binary(tests_references "reference value instructions")
crexx_add_vm_test(NAME rxasreferencetests PREP_TARGETS run_tests_references RXVM_ARGS tests_references PASS_REGULAR_EXPRESSION "PASS: Reference RXAS Ops")
crexx_add_vm_test(NAME rxasreferencecatchtests PREP_TARGETS run_tests_references RXVM_ARGS tests_references PASS_REGULAR_EXPRESSION "caught-reference-invalid.*PASS: Reference RXAS Ops")

# PERF2-02 exact direct MKREF guards and mandatory fallback paths
crexx_add_rxas_vm_binary(tests_perf2_reference_guards "PERF2-02 direct reference guards")
crexx_add_vm_test(NAME rxasperf2referenceguardtests PREP_TARGETS run_tests_perf2_reference_guards RXVM_ARGS tests_perf2_reference_guards PASS_REGULAR_EXPRESSION "PASS: PERF2-02 Reference Guards")

crexx_add_rxas_vm_binary(tests_reference_owner_cost "bounded reference owner lifetime")
foreach(_reference_vm rxbvm rxtvm)
    if(TARGET ${_reference_vm})
        add_test(NAME reference_owner_cost_${_reference_vm}
                COMMAND $<TARGET_FILE:${_reference_vm}>
                        "${CMAKE_CURRENT_BINARY_DIR}/tests_reference_owner_cost.rxbin")
        set_tests_properties(reference_owner_cost_${_reference_vm} PROPERTIES
                PASS_REGULAR_EXPRESSION "PASS: Reference Owner Cost"
                TIMEOUT 0 LABELS "interpreter;reference;regression")
        crexx_register_test_prep_targets(TESTS reference_owner_cost_${_reference_vm}
                TARGETS ${_reference_vm} run_tests_reference_owner_cost)
    endif()
endforeach()

# PERF2-05 R2a private reference-descriptor materialization and fallbacks
crexx_add_rxas_vm_binary(tests_perf2_partial_reference_materialization "PERF2-05 partial reference materialization")
crexx_add_vm_test(NAME rxasperf2partialreferencetests PREP_TARGETS run_tests_perf2_partial_reference_materialization RXVM_ARGS tests_perf2_partial_reference_materialization PASS_REGULAR_EXPRESSION "PASS: PERF2-05 Partial Reference Materialization")

# PERF2-05 R1a private exact local-reference relink and fallbacks
crexx_add_rxas_vm_binary(tests_perf2_exact_relink "PERF2-05 exact reference relink")
crexx_add_vm_test(NAME rxasperf2exactrelinktests PREP_TARGETS run_tests_perf2_exact_relink RXVM_ARGS tests_perf2_exact_relink PASS_REGULAR_EXPRESSION "PASS: PERF2-05 Exact Reference Relink")

# Instruction Sanity Tests - object initialization lifecycle
crexx_add_rxas_vm_binary(tests_object_initialization "object initialization lifecycle instructions")
crexx_add_vm_test(NAME rxasobjectinitializationtests PREP_TARGETS run_tests_object_initialization RXVM_ARGS tests_object_initialization PASS_REGULAR_EXPRESSION "PASS: Object Initialization RXAS Ops")
crexx_add_vm_test(NAME rxasobjectinitializationcatchtests PREP_TARGETS run_tests_object_initialization RXVM_ARGS tests_object_initialization PASS_REGULAR_EXPRESSION "caught-object-not-initialized.*PASS: Object Initialization RXAS Ops")

# Instruction Sanity Tests - focused signal handler mode coverage
crexx_add_rxas_vm_binary(tests_signal_call_attrs "signal call argument attributes")
crexx_add_vm_test(NAME rxassignalattrcodetests PREP_TARGETS run_tests_signal_call_attrs RXVM_ARGS tests_signal_call_attrs PASS_REGULAR_EXPRESSION "attr-code: 30.*attr-source: signal other")
crexx_add_vm_test(NAME rxassignalattrnametests PREP_TARGETS run_tests_signal_call_attrs RXVM_ARGS tests_signal_call_attrs PASS_REGULAR_EXPRESSION "attr-name: OTHER.*attr-source: signal other")
crexx_add_vm_test(NAME rxassignalattrpayloadtests PREP_TARGETS run_tests_signal_call_attrs RXVM_ARGS tests_signal_call_attrs PASS_REGULAR_EXPRESSION "attr-payload: attr payload.*attr-source: signal other")
crexx_add_vm_test(NAME rxassignalattrsourcetests PREP_TARGETS run_tests_signal_call_attrs RXVM_ARGS tests_signal_call_attrs PASS_REGULAR_EXPRESSION "attr-source: signal other")

crexx_add_rxas_vm_binary(tests_signal_handler_modes "signal handler response modes")
crexx_add_vm_test(NAME rxassignalmodeignoretests PREP_TARGETS run_tests_signal_handler_modes RXVM_ARGS tests_signal_handler_modes PASS_REGULAR_EXPRESSION "mode-ignore-ok.*mode-callbr-after")
crexx_add_vm_test(NAME rxassignalmodebranchtests PREP_TARGETS run_tests_signal_handler_modes RXVM_ARGS tests_signal_handler_modes PASS_REGULAR_EXPRESSION "mode-branch-hit.*mode-callbr-after")
crexx_add_vm_test(NAME rxassignalmodecallbranchtests PREP_TARGETS run_tests_signal_handler_modes RXVM_ARGS tests_signal_handler_modes PASS_REGULAR_EXPRESSION "mode-callbr-handler: callbr payload.*mode-callbr-after")

crexx_add_rxas_vm_binary(tests_signal_call_unwind "signal call-window mapping unwind")
crexx_add_vm_test(NAME rxassignalcallunwindtests PREP_TARGETS run_tests_signal_call_unwind RXVM_ARGS tests_signal_call_unwind PASS_REGULAR_EXPRESSION "PASS: Signal Call Mapping Unwind")

crexx_add_rxas_vm_binary(tests_numeric_context_restore "numeric context after return and signal unwind")
add_test(NAME rxasnumericcontextrestoretests
        COMMAND $<TARGET_FILE:rxbvm> tests_numeric_context_restore
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxasnumericcontextrestoretests PROPERTIES
        PASS_REGULAR_EXPRESSION "PASS: numeric context restored"
        FAIL_REGULAR_EXPRESSION "FAIL:"
        LABELS "interpreter;rxas;numeric;signals")
crexx_register_test_prep_targets(TESTS rxasnumericcontextrestoretests
        TARGETS rxbvm run_tests_numeric_context_restore)

crexx_add_rxas_vm_binary(tests_signal_mask_bounds "signal mask boundary handling")
crexx_add_vm_test(NAME rxassignalmaskotherignoretests PREP_TARGETS run_tests_signal_mask_bounds RXVM_ARGS tests_signal_mask_bounds PASS_REGULAR_EXPRESSION "mask-other-ignore-ok.*mask-tests-passed")
crexx_add_vm_test(NAME rxassignalmaskbreakpointignoretests PREP_TARGETS run_tests_signal_mask_bounds RXVM_ARGS tests_signal_mask_bounds PASS_REGULAR_EXPRESSION "mask-breakpoint-ignore-ok.*mask-tests-passed")

crexx_add_rxas_vm_binary(tests_signal_silent_halt "signal silent halt response")
crexx_add_vm_test(NAME rxassignalsilenthalttests PREP_TARGETS run_tests_signal_silent_halt RXVM_ARGS tests_signal_silent_halt)

crexx_add_rxas_vm_binary(tests_signal_frame_scope "signal frame handler table scope")
crexx_add_vm_test(NAME rxassignalframescopechildtests PREP_TARGETS run_tests_signal_frame_scope RXVM_ARGS tests_signal_frame_scope PASS_REGULAR_EXPRESSION "frame-handler: from child.*frame-main-after")
crexx_add_vm_test(NAME rxassignalframescopeparenttests PREP_TARGETS run_tests_signal_frame_scope RXVM_ARGS tests_signal_frame_scope PASS_REGULAR_EXPRESSION "frame-handler: after child ignore.*frame-main-after")

crexx_add_rxas_vm_binary(tests_signal_nested_pending "nested pending signal delivery")
crexx_add_vm_test(NAME rxassignalnestedpendingtests PREP_TARGETS run_tests_signal_nested_pending RXVM_ARGS tests_signal_nested_pending PASS_REGULAR_EXPRESSION "nested:outer-before>outer-after>inner>main-after")

crexx_add_rxas_vm_binary(tests_signal_actions "action-aware signal handlers")
crexx_add_vm_test(NAME rxassignalactionskiptests PREP_TARGETS run_tests_signal_actions RXVM_ARGS tests_signal_actions PASS_REGULAR_EXPRESSION "action-skip-after.*action-dynamic-after")
crexx_add_vm_test(NAME rxassignalactiondynamictests PREP_TARGETS run_tests_signal_actions RXVM_ARGS tests_signal_actions PASS_REGULAR_EXPRESSION "action-handler: dynamic payload.*action-dynamic-after")

crexx_add_rxas_vm_binary(tests_signal_retry_retired "retired signal retry marker")
crexx_add_vm_test(
        NAME rxassignalretryretiredtests
        PREP_TARGETS run_tests_signal_retry_retired RXVM_ARGS tests_signal_retry_retired
        EXPECTED_EXIT_CODE 30
        EXPECTED_FAILURE_DESCRIPTION "retired signal retry marker fails safely"
        REQUIRED_OUTPUT_REGEX
            "PANIC: retired retry marker \\(SIGNAL OTHER\\)"
        FORBIDDEN_OUTPUT_REGEX
            "FAIL: retired retry marker resumed execution")

crexx_add_rxas_vm_binary(tests_signal_pushpop "signal handler push/pop scope")
crexx_add_vm_test(NAME rxassignalpushpoprestoretests PREP_TARGETS run_tests_signal_pushpop RXVM_ARGS tests_signal_pushpop PASS_REGULAR_EXPRESSION "pushpop-restored-ignore.*pushpop-after-restored-ignore")
crexx_add_vm_test(NAME rxassignalpushpopbranchtests PREP_TARGETS run_tests_signal_pushpop RXVM_ARGS tests_signal_pushpop PASS_REGULAR_EXPRESSION "pushpop-branch-hit.*pushpop-after-restored-ignore")
crexx_add_vm_test(NAME rxassignalpushpophandlerrestoretests PREP_TARGETS run_tests_signal_pushpop RXVM_ARGS tests_signal_pushpop PASS_REGULAR_EXPRESSION "pushpop-after-restored-ignore")
crexx_add_vm_test(NAME rxassignalpushpopmarkertests PREP_TARGETS run_tests_signal_pushpop RXVM_ARGS tests_signal_pushpop PASS_REGULAR_EXPRESSION "pushpop-marker-lifetime-ok")

crexx_add_rxas_vm_binary(tests_signal_branch_value "signal branch with bound value")
crexx_add_rxas_vm_binary(tests_signal_delivery "signal event publication and payload COPY")
crexx_add_fixture_command(OUTPUT tests_signal_delivery-linked.rxbin
        COMMAND $<TARGET_FILE:rxlink> -o tests_signal_delivery-linked.rxbin
                tests_signal_delivery.rxbin
        DEPENDS tests_signal_delivery.rxbin rxlink
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_custom_target(run_tests_signal_delivery_linked
        DEPENDS tests_signal_delivery-linked.rxbin)
add_executable(signal_delivery_ownership-rxbvml EXCLUDE_FROM_ALL
        tests/test_signal_delivery.c)
target_include_directories(signal_delivery_ownership-rxbvml PRIVATE
        . ./rxvmplugin ./rxvml ../binutils/include ../rxpa
        ../platform ../third_party/avl_tree ../third_party/utf8)
target_link_libraries(signal_delivery_ownership-rxbvml PRIVATE rxbvml Threads::Threads)
add_dependencies(signal_delivery_ownership-rxbvml
        run_tests_signal_delivery run_tests_signal_delivery_linked)
add_test(NAME signal_delivery_ownership-rxbvml
        COMMAND signal_delivery_ownership-rxbvml
                ${CMAKE_CURRENT_BINARY_DIR}/tests_signal_delivery.rxbin
                ${CMAKE_CURRENT_BINARY_DIR}/tests_signal_delivery-linked.rxbin)
set_tests_properties(signal_delivery_ownership-rxbvml PROPERTIES
        TIMEOUT 0 LABELS "interpreter;signal;ownership;embedding;regression"
        PASS_REGULAR_EXPRESSION "SIGNAL_DELIVERY[|]failures=0"
        FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:")
crexx_register_test_prep_targets(TESTS signal_delivery_ownership-rxbvml
        TARGETS signal_delivery_ownership-rxbvml)
crexx_add_vm_test(NAME rxassignalbrvrawtests PREP_TARGETS run_tests_signal_branch_value RXVM_ARGS tests_signal_branch_value PASS_REGULAR_EXPRESSION "brv-has-raw: 1.*brv-payload: value payload")
crexx_add_vm_test(NAME rxassignalbrvnametests PREP_TARGETS run_tests_signal_branch_value RXVM_ARGS tests_signal_branch_value PASS_REGULAR_EXPRESSION "brv-name: OTHER.*brv-payload: value payload")
crexx_add_vm_test(NAME rxassignalbrvpayloadtests PREP_TARGETS run_tests_signal_branch_value RXVM_ARGS tests_signal_branch_value PASS_REGULAR_EXPRESSION "brv-payload: value payload")

crexx_add_rxas_vm_binary(tests_signal_origin "source-preserving signal validation")
crexx_add_vm_test(NAME rxassignaloriginrelaytests
        PREP_TARGETS run_tests_signal_origin RXVM_ARGS tests_signal_origin
        PASS_REGULAR_EXPRESSION "PASS: Signal Origin Payload")
crexx_add_rxas_vm_binary(tests_signal_origin_invalid "terminal invalid signal origin")
crexx_add_vm_test(NAME rxassignalorigininvalidtests
        PREP_TARGETS run_tests_signal_origin_invalid RXVM_ARGS tests_signal_origin_invalid
        EXPECTED_EXIT_CODE 7
        EXPECTED_FAILURE_DESCRIPTION "invalid SIGNALORIGIN is a terminal VM error"
        REQUIRED_OUTPUT_REGEX "VM ERROR:.*INVALID_ARGUMENTS"
        FORBIDDEN_OUTPUT_REGEX "FAIL:")

crexx_add_rxas_vm_binary(tests_signal_diagnostics "event-owned terminal source context")
crexx_add_rxas_vm_binary(tests_signal_diagnostic_initializer "scoped diagnostic initializer failure")
crexx_add_rxas_vm_binary(tests_signal_diagnostic_import "local diagnostic across an imported start")
crexx_add_rxas_vm_binary(tests_signal_diagnostic_provider "foreign diagnostic import provider")
foreach(_diagnostic_vm rxbvm rxtvm)
    if(TARGET ${_diagnostic_vm})
        set(_diagnostic_test signal_diagnostics_${_diagnostic_vm})
        add_test(NAME ${_diagnostic_test} COMMAND ${CMAKE_COMMAND}
                -DRUNNER=$<TARGET_FILE:${_diagnostic_vm}>
                -DBINARY=${CMAKE_CURRENT_BINARY_DIR}/tests_signal_diagnostics.rxbin
                -DORIGIN_BINARY=${CMAKE_CURRENT_BINARY_DIR}/tests_signal_origin.rxbin
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_signal_diagnostics.cmake)
        set_tests_properties(${_diagnostic_test} PROPERTIES TIMEOUT 0
                LABELS "interpreter;signal;diagnostics;regression")
        crexx_register_test_prep_targets(TESTS ${_diagnostic_test}
                TARGETS ${_diagnostic_vm} run_tests_signal_diagnostics run_tests_signal_origin)
        set(_import_test signal_diagnostic_import_${_diagnostic_vm})
        add_test(NAME ${_import_test} COMMAND ${CMAKE_COMMAND}
                -DRUNNER=$<TARGET_FILE:${_diagnostic_vm}>
                -DCONSUMER=${CMAKE_CURRENT_BINARY_DIR}/tests_signal_diagnostic_import.rxbin
                -DPROVIDER=${CMAKE_CURRENT_BINARY_DIR}/tests_signal_diagnostic_provider.rxbin
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_signal_diagnostic_import.cmake)
        set_tests_properties(${_import_test} PROPERTIES TIMEOUT 0
                LABELS "interpreter;signal;diagnostics;regression")
        crexx_register_test_prep_targets(TESTS ${_import_test}
                TARGETS ${_diagnostic_vm} run_tests_signal_diagnostic_import
                        run_tests_signal_diagnostic_provider)
    endif()
endforeach()

crexx_add_rxas_vm_binary(tests_signal_instruction_errors "signal self-errors and native policy recovery")
crexx_add_rxas_vm_binary(tests_signal_extent_import "signal target extent through a foreign import")
function(crexx_configure_signal_instruction_test target)
    target_include_directories(${target} PRIVATE . ./rxvmplugin ./rxvml
            ../assembler ../binutils/include ../rxpa ../platform
            ../third_party/avl_tree ../third_party/utf8)
    target_link_libraries(${target} Threads::Threads)
    add_dependencies(${target} run_tests_signal_instruction_errors run_tests_signal_extent_import)
    add_test(NAME ${target} COMMAND ${target}
            ${CMAKE_CURRENT_BINARY_DIR}/tests_signal_instruction_errors.rxbin
            ${CMAKE_CURRENT_BINARY_DIR}/tests_signal_extent_import.rxbin)
    set_tests_properties(${target} PROPERTIES TIMEOUT 0
            LABELS "interpreter;signal;ownership;regression"
            PASS_REGULAR_EXPRESSION "SIGNAL_INSTRUCTION_ERRORS[|]failures=0")
    crexx_register_test_prep_targets(TESTS ${target} TARGETS ${target})
endfunction()
add_executable(signal_instruction_errors-rxbvml EXCLUDE_FROM_ALL tests/test_signal_instruction_errors.c)
target_link_libraries(signal_instruction_errors-rxbvml rxbvml)
target_compile_definitions(signal_instruction_errors-rxbvml PRIVATE NTHREADED=1)
crexx_configure_signal_instruction_test(signal_instruction_errors-rxbvml)
if(CREXX_THREADED_VM_SUPPORTED)
    add_executable(signal_instruction_errors-rxvml EXCLUDE_FROM_ALL tests/test_signal_instruction_errors.c)
    target_link_libraries(signal_instruction_errors-rxvml rxvml)
    crexx_configure_signal_instruction_test(signal_instruction_errors-rxvml)
endif()
if(BUILD_TESTING)
    add_executable(signal_instruction_errors-faults EXCLUDE_FROM_ALL
            tests/test_signal_instruction_errors.c rxvml.c
            $<TARGET_OBJECTS:rxbvm_instrumented_core_objects>)
    target_compile_definitions(signal_instruction_errors-faults PRIVATE NTHREADED=1
            CREXX_VM_INSTRUMENTATION_TEST=1)
    target_link_libraries(signal_instruction_errors-faults
            rxvmplugin mc_decimal_manual avl_tree rxpa rxvmref rxbin)
    crexx_enable_vm_platform(signal_instruction_errors-faults)
    if(CREXX_VM_PROFILING)
        target_compile_definitions(signal_instruction_errors-faults PRIVATE CREXX_VM_PROFILING=1)
    endif()
    crexx_configure_signal_instruction_test(signal_instruction_errors-faults)
endif()

function(crexx_configure_signal_diagnostic_test target)
    target_include_directories(${target} PRIVATE . ./rxvmplugin ./rxvml
            ../assembler ../binutils/include ../rxpa ../platform
            ../third_party/avl_tree ../third_party/utf8)
    target_link_libraries(${target} Threads::Threads)
    add_dependencies(${target} run_tests_signal_diagnostics run_tests_signal_diagnostic_initializer)
    add_test(NAME ${target} COMMAND ${CMAKE_COMMAND}
            -DRUNNER=$<TARGET_FILE:${target}>
            -DBINARY=${CMAKE_CURRENT_BINARY_DIR}/tests_signal_diagnostics.rxbin
            -DINITIALIZER=${CMAKE_CURRENT_BINARY_DIR}/tests_signal_diagnostic_initializer.rxbin
            -DINSTRUMENTED=${ARGN}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_signal_diagnostic_native.cmake)
    set_tests_properties(${target} PROPERTIES TIMEOUT 0
            LABELS "interpreter;signal;diagnostics;ownership;regression")
    crexx_register_test_prep_targets(TESTS ${target} TARGETS ${target}
            run_tests_signal_diagnostics run_tests_signal_diagnostic_initializer)
endfunction()

add_executable(signal_diagnostic_ownership-rxbvml tests/test_signal_diagnostics.c)
target_link_libraries(signal_diagnostic_ownership-rxbvml rxbvml)
target_compile_definitions(signal_diagnostic_ownership-rxbvml PRIVATE NTHREADED=1)
crexx_configure_signal_diagnostic_test(signal_diagnostic_ownership-rxbvml OFF)
if(CREXX_THREADED_VM_SUPPORTED)
    add_executable(signal_diagnostic_ownership-rxvml tests/test_signal_diagnostics.c)
    target_link_libraries(signal_diagnostic_ownership-rxvml rxvml)
    crexx_configure_signal_diagnostic_test(signal_diagnostic_ownership-rxvml OFF)
endif()
if(BUILD_TESTING)
    # Reuse the maintained instrumented core; ordinary libraries own silence proof.
    add_executable(signal_diagnostic_faults tests/test_signal_diagnostics.c rxvml.c
            $<TARGET_OBJECTS:rxbvm_instrumented_core_objects>)
    target_compile_definitions(signal_diagnostic_faults PRIVATE NTHREADED=1
            CREXX_VM_INSTRUMENTATION_TEST=1)
    target_link_libraries(signal_diagnostic_faults
            rxvmplugin mc_decimal_manual avl_tree rxpa rxvmref rxbin)
    crexx_enable_vm_platform(signal_diagnostic_faults)
    if(CREXX_VM_PROFILING)
        target_compile_definitions(signal_diagnostic_faults PRIVATE CREXX_VM_PROFILING=1)
    endif()
    crexx_configure_signal_diagnostic_test(signal_diagnostic_faults ON)
endif()

crexx_add_rxas_vm_binary(tests_inline_entry_resume_call "ordinary failed call resumption")
crexx_add_vm_test(NAME rxasinlineentryresumecall
        PREP_TARGETS run_tests_inline_entry_resume_call
        RXVM_ARGS tests_inline_entry_resume_call
        PASS_REGULAR_EXPRESSION "PASS: ordinary rejected entry resume")

# Basic Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_basic.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_basic ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_basic
		DEPENDS tests/tests_basic.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Basic Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_basic ALL DEPENDS tests_basic.rxbin)

crexx_add_vm_test(NAME rxasbasictests PREP_TARGETS run_tests_basic RXVM_ARGS tests_basic)

# The broad functional suite follows the product rxvm target.  Keep one small
# explicit contract test per concrete engine so dispatch-specific build or
# preparation failures are still caught.
foreach(_crexx_concrete_vm IN LISTS CREXX_CONCRETE_VM_TARGETS)
    add_test(
            NAME rxasdispatchcontract-${_crexx_concrete_vm}
            COMMAND $<TARGET_FILE:${_crexx_concrete_vm}> tests_basic
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(rxasdispatchcontract-${_crexx_concrete_vm} PROPERTIES
            LABELS "interpreter;rxas;dispatch")
    crexx_register_test_prep_targets(TESTS rxasdispatchcontract-${_crexx_concrete_vm}
            TARGETS ${_crexx_concrete_vm} run_tests_basic)
    crexx_label_concurrency_tests(SP02
            rxasdispatchcontract-${_crexx_concrete_vm})
endforeach()

if(BUILD_TESTING AND CREXX_VM_PROFILING)
    crexx_add_rxas_vm_binary(tests_sequence_profile "dynamic sequence profile")
    crexx_add_rxas_vm_binary(tests_procedure_profile "procedure timing profile")
    crexx_add_rxas_vm_binary(tests_call_census "NR-05 call census")

    set(PROFILING_DOC_EXAMPLE
            ${CMAKE_SOURCE_DIR}/docs/books/crexx_programming_guide/examples/profiling_demo.rxas)
    crexx_add_tool_command(
            OUTPUT profiling_demo.rxbin
            COMMAND $<TARGET_FILE:rxas> -o profiling_demo ${PROFILING_DOC_EXAMPLE}
            DEPENDS ${PROFILING_DOC_EXAMPLE} rxas rxvm mc_decimal_dynamic
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "cREXX VM profiling documentation example ...")
    add_custom_target(run_profiling_demo ALL DEPENDS profiling_demo.rxbin)
    add_dependencies(run_profiling_demo rxvm rxbvm)

    add_test(NAME rxvmprofiletable
            COMMAND ${CREXX_RXVM_EXECUTABLE} --profile tests_procedure_profile)
    add_test(NAME rxbvmprofiletable
            COMMAND $<TARGET_FILE:rxbvm> --profile tests_procedure_profile)
    set_tests_properties(rxvmprofiletable PROPERTIES
            PASS_REGULAR_EXPRESSION "Procedures and methods.*procedure_profile.worker.*[ ]2[ ]+2[ ]+0"
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            LABELS "interpreter;profiling")
    set_tests_properties(rxbvmprofiletable PROPERTIES
            PASS_REGULAR_EXPRESSION "Procedures and methods.*procedure_profile.worker.*[ ]2[ ]+2[ ]+0"
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            LABELS "interpreter;profiling")

    add_test(NAME rxvmprofilecsv
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=${CREXX_RXVM_EXECUTABLE}"
                    "-DINPUT=${CMAKE_CURRENT_BINARY_DIR}/tests_procedure_profile.rxbin"
                    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/rxvm-profile.CSV"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_vm_profile_csv.cmake)
    add_test(NAME rxbvmprofilecsv
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=$<TARGET_FILE:rxbvm>"
                    "-DINPUT=${CMAKE_CURRENT_BINARY_DIR}/tests_procedure_profile.rxbin"
                    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/rxbvm-profile.csv"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_vm_profile_csv.cmake)
    set_tests_properties(rxvmprofilecsv rxbvmprofilecsv PROPERTIES
            LABELS "interpreter;profiling")

    add_test(NAME rxbvmpanelloop
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=$<TARGET_FILE:rxbvm>"
                    "-DAS=$<TARGET_FILE:rxas>"
                    "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/profile_loop.rxas"
                    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/profile-loop-test"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_vm_panel_loop.cmake)
    set_tests_properties(rxbvmpanelloop PROPERTIES LABELS "interpreter;profiling")

    add_test(NAME rxbvmprofilepanel
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=$<TARGET_FILE:rxbvm>"
                    "-DAS=$<TARGET_FILE:rxas>"
                    "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/profile_panel.rxas"
                    "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/profile-panel-test"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_vm_profile_panel.cmake)
    set_tests_properties(rxbvmprofilepanel PROPERTIES LABELS "interpreter;profiling")

    function(crexx_add_vm_call_census_test NAME VM_TARGET INPUT_TARGET CASE)
        if(VM_TARGET STREQUAL "rxvm")
            set(_vm_executable "${CREXX_RXVM_EXECUTABLE}")
        else()
            set(_vm_executable "$<TARGET_FILE:${VM_TARGET}>")
        endif()
        add_test(
                NAME ${NAME}
                COMMAND ${CMAKE_COMMAND}
                        "-DVM=${_vm_executable}"
                        "-DINPUT=${CMAKE_CURRENT_BINARY_DIR}/${INPUT_TARGET}.rxbin"
                        "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${NAME}.csv"
                        "-DCASE=${CASE}"
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_vm_call_census.cmake)
        set_tests_properties(${NAME} PROPERTIES
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
                LABELS "interpreter;profiling;call-census")
    endfunction()

    crexx_add_vm_call_census_test(
            rxvmcallcensus rxvm tests_call_census mechanics)
    crexx_add_vm_call_census_test(
            rxbvmcallcensus rxbvm tests_call_census mechanics)
    crexx_add_vm_call_census_test(
            rxvmcallcensusselectors rxvm tests_selector_descriptors selectors)
    crexx_add_vm_call_census_test(
            rxbvmcallcensusselectors rxbvm tests_selector_descriptors selectors)
    crexx_add_vm_call_census_test(
            rxvmcallcensussignalunwind rxvm tests_signal_call_unwind signal_unwind)
    crexx_add_vm_call_census_test(
            rxbvmcallcensussignalunwind rxbvm tests_signal_call_unwind signal_unwind)

    add_test(NAME rxvmsequence2
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=${CREXX_RXVM_EXECUTABLE}"
                    "-DRXSEQ=$<TARGET_FILE:rxseq>"
                    "-DINPUT=${CMAKE_CURRENT_BINARY_DIR}/tests_sequence_profile.rxbin"
                    -DLENGTH=2
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxseq.cmake)
    add_test(NAME rxbvmsequence3
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=$<TARGET_FILE:rxbvm>"
                    "-DRXSEQ=$<TARGET_FILE:rxseq>"
                    "-DINPUT=${CMAKE_CURRENT_BINARY_DIR}/tests_sequence_profile.rxbin"
                    -DLENGTH=3
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxseq.cmake)
    add_test(NAME rxvmsequence4
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=${CREXX_RXVM_EXECUTABLE}"
                    "-DRXSEQ=$<TARGET_FILE:rxseq>"
                    "-DINPUT=${CMAKE_CURRENT_BINARY_DIR}/tests_sequence_profile.rxbin"
                    -DLENGTH=4
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxseq.cmake)
    add_test(NAME rxseqmodulemismatch
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=${CREXX_RXVM_EXECUTABLE}"
                    "-DRXSEQ=$<TARGET_FILE:rxseq>"
                    "-DINPUT=${CMAKE_CURRENT_BINARY_DIR}/tests_sequence_profile.rxbin"
                    "-DWRONG_INPUT=${CMAKE_CURRENT_BINARY_DIR}/tests_basic.rxbin"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxseq_mismatch.cmake)
    add_test(NAME rxbvmsequenceprivate
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=$<TARGET_FILE:rxbvm>"
                    "-DRXSEQ=$<TARGET_FILE:rxseq>"
                    "-DR1=${CMAKE_CURRENT_BINARY_DIR}/tests_perf2_exact_relink.rxbin"
                    "-DR2=${CMAKE_CURRENT_BINARY_DIR}/tests_perf2_partial_reference_materialization.rxbin"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_rxseq_private.cmake)
    crexx_register_test_prep_targets(TESTS rxbvmsequenceprivate TARGETS
            rxbvm rxseq run_tests_perf2_exact_relink run_tests_perf2_partial_reference_materialization)
    add_test(NAME vmprofilingdocumentation
            COMMAND ${CMAKE_COMMAND}
                    "-DVM=${CREXX_RXVM_EXECUTABLE}"
                    "-DRXSEQ=$<TARGET_FILE:rxseq>"
                    "-DINPUT=${CMAKE_CURRENT_BINARY_DIR}/profiling_demo.rxbin"
                    "-DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_vm_profiling_docs.cmake)
    set_tests_properties(
            rxvmsequence2 rxbvmsequence3 rxvmsequence4 rxseqmodulemismatch
            rxbvmsequenceprivate vmprofilingdocumentation
            PROPERTIES LABELS "interpreter;profiling;sequence")
endif()

# Integer Math Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_int_math.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_int_math ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_int_math
		DEPENDS tests/tests_int_math.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Integer Math Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_int_math ALL DEPENDS tests_int_math.rxbin)

crexx_add_vm_test(NAME rxasintmathtests PREP_TARGETS run_tests_int_math RXVM_ARGS tests_int_math)

crexx_add_rxas_vm_binary(tests_int_contract "signed 64-bit integer contract")
crexx_add_vm_test(
        NAME rxasintcontracttests
        PREP_TARGETS run_tests_int_contract RXVM_ARGS tests_int_contract
        PASS_REGULAR_EXPRESSION "PASS: Signed 64-bit Integer Contract")
crexx_add_rxas_rejection(rxasintoverflowpositive tests_int_overflow_positive 2 "LL_RXAS_SYNTAX: ERROR: LL_IR_CONSTANT: integer exceeds int64")
crexx_add_rxas_rejection(rxasintoverflownegative tests_int_overflow_negative 2 "LL_RXAS_SYNTAX: ERROR: LL_IR_CONSTANT: integer exceeds int64")
set_tests_properties(rxasintoverflowpositive rxasintoverflownegative PROPERTIES
        LABELS "interpreter;rxas;integer;negative")

# Float Math Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_float_math.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_float_math ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_float_math
		DEPENDS tests/tests_float_math.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Float Math Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_float_math ALL DEPENDS tests_float_math.rxbin)

crexx_add_vm_test(NAME rxasfloatmathtests PREP_TARGETS run_tests_float_math RXVM_ARGS tests_float_math)

# Float Constant Pool Format and Runtime Tests
crexx_add_tool_command(
        OUTPUT tests_float_pool.rxbin
        COMMAND $<TARGET_FILE:rxas> -o tests_float_pool ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_float_pool
        DEPENDS tests/tests_float_pool.rxas rxas rxvm mc_decimal_dynamic
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXAS Float Constant Pool Tests ..."
)

add_custom_target(run_tests_float_pool ALL DEPENDS tests_float_pool.rxbin)

crexx_add_vm_test(NAME rxasfloatpooltests PREP_TARGETS run_tests_float_pool RXVM_ARGS tests_float_pool)

add_executable(test_float_pool_format tests/test_float_pool_format.c)
target_link_libraries(test_float_pool_format PRIVATE rxbin)
target_include_directories(test_float_pool_format PRIVATE
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/binutils/include)
add_dependencies(test_float_pool_format run_tests_float_pool)
add_test(NAME float_pool_format_check COMMAND test_float_pool_format WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# The decoder checks the authored signed immediates at fixed instruction
# offsets. Constant folding can reduce this entire fixture to a return.
crexx_add_tool_command(
        OUTPUT tests_compact_format.rxbin
        COMMAND $<TARGET_FILE:rxas> -n -o tests_compact_format ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_compact_format
        DEPENDS tests/tests_compact_format.rxas rxas rxvm mc_decimal_dynamic
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "cREXX RXBIN 008 portable-format tests ..."
)

add_custom_target(run_tests_compact_format ALL DEPENDS tests_compact_format.rxbin)

crexx_add_vm_test(NAME rxascompactformattests PREP_TARGETS run_tests_compact_format RXVM_ARGS tests_compact_format)

add_executable(test_compact_format tests/test_compact_format.c)
target_link_libraries(test_compact_format PRIVATE rxbin)
target_include_directories(test_compact_format PRIVATE
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/binutils/include)
add_dependencies(test_compact_format run_tests_compact_format)
add_test(NAME compact_format_check COMMAND test_compact_format WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# String Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_string.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_string ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_string
		DEPENDS tests/tests_string.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS String Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_string ALL DEPENDS tests_string.rxbin)

crexx_add_vm_test(NAME rxasstringtests PREP_TARGETS run_tests_string RXVM_ARGS tests_string)

# Logic and Flow Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_logic_flow.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_logic_flow ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_logic_flow
		DEPENDS tests/tests_logic_flow.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Logic and Flow Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_logic_flow ALL DEPENDS tests_logic_flow.rxbin)

crexx_add_vm_test(NAME rxaslogicflowtests PREP_TARGETS run_tests_logic_flow RXVM_ARGS tests_logic_flow)

# System and I/O Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_system_io.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_system_io ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_system_io
		DEPENDS tests/tests_system_io.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS System and I/O Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_system_io ALL DEPENDS tests_system_io.rxbin)

crexx_add_vm_test(NAME rxassystemiotests PREP_TARGETS run_tests_system_io RXVM_ARGS tests_system_io)

# Binary buffer, I/O, and explicit slice instruction tests
crexx_add_rxas_vm_binary(tests_binary "binary buffer and I/O")
crexx_add_vm_test(NAME rxasbinaryslicetests PREP_TARGETS run_tests_binary RXVM_ARGS tests_binary PASS_REGULAR_EXPRESSION "PASS: Binary Buffer IO and Explicit Slice")
# The authored RXAS uses fixed scratch filenames.  Keep repeated or overlapping
# invocations from truncating those files.
set_tests_properties(rxasbinaryslicetests PROPERTIES
        RESOURCE_LOCK rxas_binary_slice_scratch)
crexx_add_rxas_vm_binary(tests_binary_memory "typed binary memory operations")
crexx_add_vm_test(NAME rxasbinarymemorytests PREP_TARGETS run_tests_binary_memory RXVM_ARGS tests_binary_memory PASS_REGULAR_EXPRESSION "PASS: Binary Memory Typed Ops")

# Gate F F1c executes the same local-channel image on both concrete VMs.
crexx_add_tool_command(
        OUTPUT test_gate_f_channel_local.rxbin
        COMMAND $<TARGET_FILE:rxas> -o test_gate_f_channel_local
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gate_f_channel_local
        DEPENDS tests/test_gate_f_channel_local.rxas rxas rxbvm
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Assembling Gate F F1c local channel fixture ...")
add_custom_target(test_gate_f_channel_local_bin ALL
        DEPENDS test_gate_f_channel_local.rxbin)
add_test(NAME gate_f_channel_local_rxbvm
        COMMAND $<TARGET_FILE:rxbvm> test_gate_f_channel_local
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(gate_f_channel_local_rxbvm PROPERTIES
        LABELS "interpreter;perf3;gate-f;f1c;channels;lifecycle"
        PASS_REGULAR_EXPRESSION "PASS: Gate F F1c local channel"
        TIMEOUT 0)
crexx_label_concurrency_tests(SP02 gate_f_channel_local_rxbvm)
crexx_label_concurrency_tests(SP04 gate_f_channel_local_rxbvm)
crexx_label_concurrency_tests(SP08 gate_f_channel_local_rxbvm)
if(CREXX_THREADED_VM_SUPPORTED)
    add_dependencies(test_gate_f_channel_local_bin rxtvm)
    add_test(NAME gate_f_channel_local_rxtvm
            COMMAND $<TARGET_FILE:rxtvm> test_gate_f_channel_local
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(gate_f_channel_local_rxtvm PROPERTIES
            LABELS "interpreter;perf3;gate-f;f1c;channels;lifecycle"
            PASS_REGULAR_EXPRESSION "PASS: Gate F F1c local channel"
            TIMEOUT 0)
    crexx_label_concurrency_tests(SP02 gate_f_channel_local_rxtvm)
    crexx_label_concurrency_tests(SP04 gate_f_channel_local_rxtvm)
    crexx_label_concurrency_tests(SP08 gate_f_channel_local_rxtvm)
endif()

# Gate F F1e executes one transport/conformance image on both concrete VMs.
crexx_add_tool_command(
        OUTPUT test_gate_f_channel_process.rxbin
        COMMAND $<TARGET_FILE:rxas> -o test_gate_f_channel_process
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gate_f_channel_process
        DEPENDS tests/test_gate_f_channel_process.rxas rxas rxbvm
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Assembling Gate F F1e process channel fixture ...")
add_custom_target(test_gate_f_channel_process_bin ALL
        DEPENDS test_gate_f_channel_process.rxbin)
add_dependencies(test_rxvmchannel_process
        test_gate_f_channel_process_bin rxbvm)
add_test(NAME rxvmchannel_process_crash_replacement
        COMMAND test_rxvmchannel_process
                ${CMAKE_CURRENT_BINARY_DIR}/test_gate_f_channel_process.rxbin)
set_tests_properties(rxvmchannel_process_crash_replacement PROPERTIES
        LABELS "interpreter;perf3;gate-f;f1e;channels;process;crash;lifecycle"
        PASS_REGULAR_EXPRESSION
        "PASS: Gate F F1e process crash and replacement"
        TIMEOUT 0)
crexx_label_concurrency_tests(SP04 rxvmchannel_process_crash_replacement)
crexx_label_concurrency_tests(SP08 rxvmchannel_process_crash_replacement)
add_test(NAME gate_f_channel_process_rxbvm
        COMMAND $<TARGET_FILE:rxbvm> test_gate_f_channel_process
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(gate_f_channel_process_rxbvm PROPERTIES
        LABELS "interpreter;perf3;gate-f;f1e;channels;process;lifecycle"
        PASS_REGULAR_EXPRESSION "PASS: Gate F F1e process channel"
        TIMEOUT 0)
crexx_label_concurrency_tests(SP04 gate_f_channel_process_rxbvm)
crexx_label_concurrency_tests(SP08 gate_f_channel_process_rxbvm)
if(CREXX_THREADED_VM_SUPPORTED)
    add_dependencies(test_gate_f_channel_process_bin rxtvm)
    add_test(NAME gate_f_channel_process_rxtvm
            COMMAND $<TARGET_FILE:rxtvm> test_gate_f_channel_process
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(gate_f_channel_process_rxtvm PROPERTIES
            LABELS "interpreter;perf3;gate-f;f1e;channels;process;lifecycle"
            PASS_REGULAR_EXPRESSION "PASS: Gate F F1e process channel"
            TIMEOUT 0)
    crexx_label_concurrency_tests(SP04 gate_f_channel_process_rxtvm)
    crexx_label_concurrency_tests(SP08 gate_f_channel_process_rxtvm)
endif()

# With compacted RXAS 1.0 opcodes (no RESERVED_* tombstones), any opcode ID >=
# OP_MAX_INSTRUCTIONS (530) in a stale or corrupted RXBIN 008 image must be
# rejected cleanly during module decoding before execution begins.
crexx_add_tool_command(
        OUTPUT tests_retired_process_opcode_base.rxbin
        COMMAND $<TARGET_FILE:rxas> -o tests_retired_process_opcode_base
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_retired_process_opcode
        DEPENDS tests/tests_retired_process_opcode.rxas rxas
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Assembling out-of-range opcode base fixture ...")
set(_retired_process_opcode_bins)
foreach(_retired_process_opcode IN ITEMS 546 682)
    set(_retired_process_opcode_bin
            "tests_retired_process_opcode_${_retired_process_opcode}.rxbin")
    add_custom_command(
            OUTPUT "${_retired_process_opcode_bin}"
            COMMAND $<TARGET_FILE:mutate_retired_process_opcode>
                    ${CMAKE_CURRENT_BINARY_DIR}/tests_retired_process_opcode_base.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/${_retired_process_opcode_bin}
                    ${_retired_process_opcode}
            DEPENDS tests_retired_process_opcode_base.rxbin
                    mutate_retired_process_opcode
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "Injecting out-of-range opcode ${_retired_process_opcode} into RXBIN fixture ...")
    list(APPEND _retired_process_opcode_bins
            "${_retired_process_opcode_bin}")
endforeach()
add_custom_target(test_retired_process_opcode_bin ALL
        DEPENDS ${_retired_process_opcode_bins})
add_dependencies(test_retired_process_opcode_bin rxbvm)
foreach(_retired_process_opcode IN ITEMS 546 682)
    crexx_add_vm_expected_failure_test(
            NAME retired_process_opcode_${_retired_process_opcode}_rxbvm
            RUNNER $<TARGET_FILE:rxbvm>
            PREP_TARGETS rxbvm test_retired_process_opcode_bin
            RXVM_ARGS tests_retired_process_opcode_${_retired_process_opcode}
            EXPECTED_EXIT_CODE 2
            EXPECTED_FAILURE_DESCRIPTION "out-of-range opcode is rejected by RXBIN decoding"
            REQUIRED_OUTPUT_REGEX "ERROR reading module file"
            TEST_LABELS "interpreter;rxas;gate-f;f1d;compatibility")
    crexx_label_concurrency_tests(SP02
            retired_process_opcode_${_retired_process_opcode}_rxbvm)
    if(CREXX_THREADED_VM_SUPPORTED)
        crexx_add_vm_expected_failure_test(
                NAME retired_process_opcode_${_retired_process_opcode}_rxtvm
                RUNNER $<TARGET_FILE:rxtvm>
                PREP_TARGETS rxtvm test_retired_process_opcode_bin
                RXVM_ARGS tests_retired_process_opcode_${_retired_process_opcode}
                EXPECTED_EXIT_CODE 2
                EXPECTED_FAILURE_DESCRIPTION "out-of-range opcode is rejected by RXBIN decoding"
                REQUIRED_OUTPUT_REGEX "ERROR reading module file"
                TEST_LABELS "interpreter;rxas;gate-f;f1d;compatibility")
        crexx_label_concurrency_tests(SP02
                retired_process_opcode_${_retired_process_opcode}_rxtvm)
    endif()
endforeach()
if(CREXX_THREADED_VM_SUPPORTED)
    add_dependencies(test_retired_process_opcode_bin rxtvm)
endif()

crexx_add_tool_command(
        OUTPUT test_gate_f_channel_benchmark.rxbin
        COMMAND $<TARGET_FILE:rxas> -o test_gate_f_channel_benchmark
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gate_f_channel_benchmark
        DEPENDS tests/test_gate_f_channel_benchmark.rxas rxas rxbvm
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Assembling Gate F F1b channel benchmark ...")
add_custom_target(test_gate_f_channel_benchmark_bin ALL
        DEPENDS test_gate_f_channel_benchmark.rxbin)
crexx_add_rxas_vm_binary(tests_jump_table "linear jump table dispatch")
crexx_add_vm_test(NAME rxasjumptabletests PREP_TARGETS run_tests_jump_table RXVM_ARGS tests_jump_table PASS_REGULAR_EXPRESSION "PASS: Jump Table Linear Ops")
crexx_add_rxas_vm_binary(tests_jump_table_linear_sources "linear jump table source matrix")
crexx_add_vm_test(NAME rxasjumptablelinearsources PREP_TARGETS run_tests_jump_table_linear_sources RXVM_ARGS tests_jump_table_linear_sources PASS_REGULAR_EXPRESSION "PASS: Jump Table Linear Source Matrix")
crexx_add_generated_jtable_matrix(openhash OpenHash)
crexx_add_generated_jtable_matrix(acph ACPH)
crexx_add_generated_jtable_matrix(auto Auto)
crexx_add_rxas_vm_binary(tests_jump_table_hash_edges "open-hash and ACPH jump table edge cases")
crexx_add_vm_test(NAME rxasjumptablehashedges PREP_TARGETS run_tests_jump_table_hash_edges RXVM_ARGS tests_jump_table_hash_edges PASS_REGULAR_EXPRESSION "PASS: Jump Table Hash Edge Cases")
crexx_add_rxas_vm_binary(tests_jump_table_auto_edges "auto jump table policy paths")
crexx_add_vm_test(NAME rxasjumptableautoedges PREP_TARGETS run_tests_jump_table_auto_edges RXVM_ARGS tests_jump_table_auto_edges PASS_REGULAR_EXPRESSION "PASS: Jump Table Auto Policy Paths")
crexx_add_rxas_vm_binary(tests_jump_table_rexx_strings "Rexx padded and numeric string jump tables")
crexx_add_vm_test(NAME rxasjumptablerexxstrings PREP_TARGETS run_tests_jump_table_rexx_strings RXVM_ARGS tests_jump_table_rexx_strings PASS_REGULAR_EXPRESSION "PASS: Jump Table Rexx String Ops")
crexx_add_rxas_vm_binary(tests_jump_table_boundaries "jump table syntax and value boundaries")
crexx_add_vm_test(NAME rxasjumptableboundaries PREP_TARGETS run_tests_jump_table_boundaries RXVM_ARGS tests_jump_table_boundaries PASS_REGULAR_EXPRESSION "PASS: Jump Table Boundaries")
crexx_add_jtable_corruption_fixture(rxasjtablecorruptalgorithm linear algorithm)
crexx_add_jtable_corruption_fixture(rxasjtablecorruptheader linear header)
crexx_add_jtable_corruption_fixture(rxasjtablecorruptlinearkey linear linear-key-offset)
crexx_add_jtable_corruption_fixture(rxasjtablecorruptlineartarget linear linear-target)
crexx_add_jtable_corruption_fixture(rxasjtablecorruptopenslot openhash open-slot-offset)
crexx_add_jtable_corruption_fixture(rxasjtablecorruptacphslot acph acph-slot-kind)
crexx_add_jtable_corruption_fixture(rxasjtablecorruptacphtarget acph acph-target)
crexx_add_rxas_rejection(rxasjumptablebadnolabel tests_jump_table_bad_no_label 5 "LL_RXAS_SYNTAX: .jcase requires a same-line label")
crexx_add_rxas_rejection(rxasjumptablebadunknown tests_jump_table_bad_unknown 5 "unresolved assembly symbol: t|1|missing_table")
crexx_add_rxas_rejection(rxasjumptablebadjumpbsvariable tests_jump_table_bad_jumpbs_variable 8 "jumpbs requires nonempty fixed-width keys")
crexx_add_rxas_rejection(rxasjumptablebadduplicate tests_jump_table_bad_duplicate 12 "duplicate jump table case after canonicalization")
crexx_add_rxas_rejection(rxasjumptablebadtypemismatch tests_jump_table_bad_type_mismatch 10 "jump table key type does not match instruction")
crexx_add_rxas_rejection(rxasjumptablebadempty tests_jump_table_bad_empty 8 "jump table has no cases")
crexx_add_rxas_rejection(rxasjumptablebadduplicatebinary tests_jump_table_bad_duplicate_binary 12 "duplicate jump table case after canonicalization")
crexx_add_rxas_rejection(rxasjumptablebadduplicatetable tests_jump_table_bad_duplicate_table 9 "duplicate assembly symbol: t|1|words")
crexx_add_rxas_rejection(rxasjumptablebadalgorithmname tests_jump_table_bad_algorithm_name 8 "unknown jump table algorithm")
crexx_add_rxas_rejection(rxasjumptablebadoperand tests_jump_table_bad_operand 9 "invalid declared table instruction shape")
crexx_add_rxas_rejection(rxasjumptablebadnumerickey tests_jump_table_bad_numeric_key 5 "jumpn case must be a non-NaN numeric string")
crexx_add_rxas_rejection(rxasjumptablebadnumericduplicate tests_jump_table_bad_numeric_duplicate 7 "duplicate jump table case after canonicalization")
crexx_add_rxas_rejection(rxasjumptablebadpaddedduplicate tests_jump_table_bad_padded_duplicate 7 "duplicate jump table case after canonicalization")
crexx_add_rxas_rejection(rxasjumptablebadmatchmode tests_jump_table_bad_match_mode 10 "incompatible jump table use modes")
crexx_add_rxas_rejection(rxasjumptablebadoutsideprocedure tests_jump_table_bad_outside_procedure 3 "LL_RXAS_SYNTAX: .jtable requires a local procedure")
crexx_add_rxas_rejection(rxasjumptablebadcaseonly tests_jump_table_bad_case_only 4 "unresolved assembly symbol: t|1|missing")
crexx_add_rxas_rejection(rxasjumptablebadprocedurescope tests_jump_table_bad_procedure_scope 13 "unresolved assembly symbol: t|2|local_words")
crexx_add_rxas_rejection(rxasjumptablebadjumpbsempty tests_jump_table_bad_jumpbs_empty 6 "jumpbs requires nonempty fixed-width keys")
crexx_add_rxas_rejection(rxasjumptablebadutf8 tests_jump_table_bad_utf8 6 "LL_RXAS_LITERAL: jump table string key is not valid UTF-8 at byte 0")
crexx_add_rxas_rejection(rxasjumptablebadnumericzeroduplicate tests_jump_table_bad_numeric_zero_duplicate 8 "duplicate jump table case after canonicalization")

# Socket Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_socket.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_socket ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_socket
		DEPENDS tests/tests_socket.rxas rxas rxvm rxbvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Socket Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_socket ALL DEPENDS tests_socket.rxbin)

crexx_add_vm_test(NAME rxassockettests PREP_TARGETS run_tests_socket RXVM_ARGS tests_socket PASS_REGULAR_EXPRESSION "PASS: Core Socket Instructions")

# Decimal Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_decimal.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_decimal ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_decimal
		DEPENDS tests/tests_decimal.rxas rxas rxvm mc_decimal_dynamic db_decimal_dynamic db_decimal_manual
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Decimal Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_decimal ALL DEPENDS tests_decimal.rxbin)

crexx_add_vm_test(NAME rxasdecimaltests PREP_TARGETS run_tests_decimal RXVM_ARGS tests_decimal)
crexx_add_vm_test(NAME rxasdecimaltests-mc PREP_TARGETS run_tests_decimal mc_decimal_dynamic RXVM_ARGS -p rxvm_mc_decimal tests_decimal)
crexx_add_vm_test(NAME rxasdecimaltests-db PREP_TARGETS run_tests_decimal db_decimal_dynamic RXVM_ARGS -p rxvm_db_decimal tests_decimal)

# Conversion and Formatting Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_conversion.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_conversion ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_conversion
		DEPENDS tests/tests_conversion.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Conversion Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_conversion ALL DEPENDS tests_conversion.rxbin)

crexx_add_vm_test(NAME rxasconversiontests PREP_TARGETS run_tests_conversion RXVM_ARGS tests_conversion)

# Object and Attribute Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_objects.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_objects ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_objects
		DEPENDS tests/tests_objects.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Object Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_objects ALL DEPENDS tests_objects.rxbin)

crexx_add_vm_test(NAME rxasobjecttests PREP_TARGETS run_tests_objects RXVM_ARGS tests_objects)

# Reflection and Introspection Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_reflection.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_reflection ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_reflection
		DEPENDS tests/tests_reflection.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Reflection Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_reflection ALL DEPENDS tests_reflection.rxbin)

crexx_add_vm_test(NAME rxasreflectiontests PREP_TARGETS run_tests_reflection RXVM_ARGS tests_reflection)

# Interface dispatch instruction tests
crexx_add_tool_command(
		OUTPUT tests_interfaces.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_interfaces ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_interfaces
		DEPENDS tests/tests_interfaces.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Interface Dispatch Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_interfaces ALL DEPENDS tests_interfaces.rxbin)

# Public embedding contract: one switch VM, exact spans, cleanup and owner ingress.
crexx_add_tool_command(OUTPUT tests_counted_call_snapshot.rxbin
        COMMAND $<TARGET_FILE:rxas> -n -o tests_counted_call_snapshot
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_counted_call_snapshot.rxas
        DEPENDS rxas tests/tests_counted_call_snapshot.rxas
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        VERBATIM)
add_custom_target(counted_call_snapshot_bin DEPENDS tests_counted_call_snapshot.rxbin)
add_executable(test_counted_call_snapshot EXCLUDE_FROM_ALL tests/test_counted_call_snapshot.c)
target_link_libraries(test_counted_call_snapshot PRIVATE rxbvml rxpashim)
target_include_directories(test_counted_call_snapshot PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin
        ${CMAKE_CURRENT_SOURCE_DIR}/rxvml ${CMAKE_SOURCE_DIR}/assembler
        ${CMAKE_SOURCE_DIR}/binutils/include ${CMAKE_SOURCE_DIR}/rxpa
        ${CMAKE_SOURCE_DIR}/platform ${CMAKE_SOURCE_DIR}/third_party/avl_tree
        ${CMAKE_SOURCE_DIR}/third_party/utf8)
add_dependencies(test_counted_call_snapshot counted_call_snapshot_bin)
add_test(NAME counted_call_snapshot COMMAND test_counted_call_snapshot
        ${CMAKE_CURRENT_BINARY_DIR}/tests_counted_call_snapshot.rxbin)
set_tests_properties(counted_call_snapshot PROPERTIES TIMEOUT 0
        LABELS "interpreter;calls;regression;ownership"
        PASS_REGULAR_EXPRESSION "COUNTED_CALL_SNAPSHOT[|]failures=0"
        CREXX_PREP_TARGETS test_counted_call_snapshot)

add_executable(test_retired_native_payload EXCLUDE_FROM_ALL
        tests/test_retired_native_payload.c)
target_link_libraries(test_retired_native_payload PRIVATE rxbvml Threads::Threads)
target_compile_definitions(test_retired_native_payload PRIVATE NTHREADED=1)
target_include_directories(test_retired_native_payload PRIVATE
        . ./rxvmplugin ./rxvml ../assembler ../binutils/include ../rxpa
        ../platform ../third_party/avl_tree ../third_party/utf8)
add_test(NAME retired_native_payload COMMAND test_retired_native_payload)
set_tests_properties(retired_native_payload PROPERTIES TIMEOUT 0
        LABELS "interpreter;calls;regression;ownership"
        PASS_REGULAR_EXPRESSION "RETIRED_NATIVE_PAYLOAD[|]failures=0"
        CREXX_PREP_TARGETS test_retired_native_payload)

crexx_add_fixture_command(OUTPUT tests_return_retirement.rxbin
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_return_retirement.rxas
            ${CMAKE_CURRENT_BINARY_DIR}/tests_return_retirement.rxas
        COMMAND $<TARGET_FILE:rxas> -n -o tests_return_retirement-unlinked tests_return_retirement.rxas
        COMMAND $<TARGET_FILE:rxlink> -r tests_return_retirement.rxas
            -o tests_return_retirement tests_return_retirement-unlinked.rxbin
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        DEPENDS rxas rxlink tests/tests_return_retirement.rxas)
add_custom_target(run_tests_return_retirement DEPENDS tests_return_retirement.rxbin)
add_executable(test_return_retirement tests/test_return_retirement.c)
target_link_libraries(test_return_retirement PRIVATE rxbvml rxpashim)
target_compile_definitions(test_return_retirement PRIVATE NTHREADED=1)
target_include_directories(test_return_retirement PRIVATE
        . ./rxvmplugin ./rxvml ../assembler ../binutils/include ../rxpa
        ../platform ../third_party/avl_tree ../third_party/utf8)
add_dependencies(test_return_retirement run_tests_return_retirement)
add_test(NAME return_retirement COMMAND test_return_retirement
        ${CMAKE_CURRENT_BINARY_DIR}/tests_return_retirement.rxbin)
set_tests_properties(return_retirement PROPERTIES TIMEOUT 0
        LABELS "interpreter;calls;ownership;references;regression"
        PASS_REGULAR_EXPRESSION "RETURN_RETIREMENT[|]failures=0"
        CREXX_PREP_TARGETS test_return_retirement)

crexx_add_fixture_command(
        OUTPUT test_rxvml_spans.rxbin
        COMMAND $<TARGET_FILE:rxc> -i ${CMAKE_BINARY_DIR}/bin
                -o test_rxvml_spans ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_rxvml_spans.crexx
        COMMAND $<TARGET_FILE:rxas> test_rxvml_spans
        DEPENDS tests/rexx/test_rxvml_spans.crexx rxc rxas library compiler_exit_bin
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Compiling RXVML span callback contract ...")
add_custom_target(test_rxvml_spans_bin DEPENDS test_rxvml_spans.rxbin)
add_executable(test_rxvml_spans tests/test_rxvml_spans.c)
target_link_libraries(test_rxvml_spans PRIVATE rxbvml rxpashim Threads::Threads)
target_include_directories(test_rxvml_spans PRIVATE
        . ./rxvmplugin ../assembler ../binutils/include
        ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
add_dependencies(test_rxvml_spans test_rxvml_spans_bin)
add_test(NAME rxvml_span_callbacks COMMAND test_rxvml_spans
        ${CMAKE_BINARY_DIR}/bin/library.rxbin ${CMAKE_CURRENT_BINARY_DIR}/test_rxvml_spans.rxbin)
set_tests_properties(rxvml_span_callbacks PROPERTIES TIMEOUT 0
        LABELS "interpreter;embedding;regression;smoke" CREXX_PREP_TARGETS test_rxvml_spans)

crexx_add_fixture_command(
        OUTPUT test_context_output.rxbin
        COMMAND $<TARGET_FILE:rxc> -i ${CMAKE_BINARY_DIR}/bin
                -o test_context_output ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_context_output.crexx
        COMMAND $<TARGET_FILE:rxas> test_context_output
        DEPENDS tests/rexx/test_context_output.crexx rxc rxas library compiler_exit_bin
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Compiling context console output contract ...")
add_custom_target(test_context_output_bin DEPENDS test_context_output.rxbin)
add_executable(test_context_output tests/test_context_output.c)
target_link_libraries(test_context_output PRIVATE crexxsaa rxpashim)
add_dependencies(test_context_output test_context_output_bin)
add_test(NAME rxvml_context_output COMMAND ${CMAKE_COMMAND}
        -DHOST=$<TARGET_FILE:test_context_output>
        -DLIBRARY=${CMAKE_BINARY_DIR}/bin/library.rxbin
        -DFIXTURE=${CMAKE_CURRENT_BINARY_DIR}/test_context_output.rxbin
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_context_output.cmake)
set_tests_properties(rxvml_context_output PROPERTIES TIMEOUT 0
        LABELS "interpreter;embedding;regression;smoke" CREXX_PREP_TARGETS test_context_output)
if(WIN32)
    # The host is in interpreter/, while its crexxsaa DLL is in the product bin/.
    set_tests_properties(rxvml_context_output PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:crexxsaa>")
endif()

crexx_add_tool_command(
        OUTPUT test_local_thread_concurrency_linked.rxbin
        COMMAND $<TARGET_FILE:rxc> -i ${CMAKE_BINARY_DIR}/bin
                -o test_local_thread_concurrency
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_local_thread_concurrency.crexx
        COMMAND $<TARGET_FILE:rxas> -o test_local_thread_concurrency.rxbin test_local_thread_concurrency
        COMMAND $<TARGET_FILE:rxlink> -s -o test_local_thread_concurrency_linked
                test_local_thread_concurrency.rxbin
                ${CMAKE_BINARY_DIR}/bin/library.rxbin
                ${CMAKE_BINARY_DIR}/bin/classlib.rxbin
        DEPENDS tests/rexx/test_local_thread_concurrency.crexx rxc rxas rxlink library classlib compiler_exit_bin
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Compiling local-thread concurrency embedding contract ...")
add_custom_target(test_local_thread_concurrency_bin DEPENDS test_local_thread_concurrency_linked.rxbin)
add_executable(test_local_thread_concurrency tests/test_local_thread_concurrency.c)
target_link_libraries(test_local_thread_concurrency PRIVATE rxvml rxpashim Threads::Threads)
target_include_directories(test_local_thread_concurrency PRIVATE
        . ./rxvmplugin ../assembler ../binutils/include
        ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
add_dependencies(test_local_thread_concurrency test_local_thread_concurrency_bin)
add_test(NAME local_thread_concurrency
        COMMAND test_local_thread_concurrency
        ${CMAKE_CURRENT_BINARY_DIR}/test_local_thread_concurrency_linked.rxbin)
set_tests_properties(local_thread_concurrency PROPERTIES
        TIMEOUT 0
        PASS_REGULAR_EXPRESSION "LOCAL_THREAD_CONCURRENCY_PASS"
        LABELS "interpreter;embedding;concurrency;regression"
        CREXX_PREP_TARGETS test_local_thread_concurrency)
crexx_label_concurrency_tests(SP04 local_thread_concurrency)
crexx_label_concurrency_tests(SP08 local_thread_concurrency)

add_executable(test_rxvmlinkindex tests/test_rxvmlinkindex.c)
target_link_libraries(test_rxvmlinkindex PRIVATE rxvml rxpashim)
target_include_directories(test_rxvmlinkindex PRIVATE
        . ./rxvmplugin ../assembler ../binutils/include
        ${CMAKE_SOURCE_DIR}/rxpa ../platform ../third_party/avl_tree ../third_party/utf8 ../interpreter/rxvml)
add_dependencies(test_rxvmlinkindex run_tests_interfaces)
add_test(NAME rxvm_link_index_fallback_context
        COMMAND test_rxvmlinkindex ${CMAKE_CURRENT_BINARY_DIR}/tests_interfaces.rxbin)
set_tests_properties(rxvm_link_index_fallback_context PROPERTIES
        TIMEOUT 0 LABELS "interpreter;interfaces;memory;regression"
        CREXX_PREP_TARGETS test_rxvmlinkindex)

crexx_add_vm_test(NAME rxasinterfacetests PREP_TARGETS run_tests_interfaces RXVM_ARGS tests_interfaces PASS_REGULAR_EXPRESSION "PASS: Interface Dispatch Suite")
crexx_add_rxas_vm_binary(tests_selector_descriptors "descriptor selector contracts")
crexx_add_vm_test(NAME rxasselectordescriptortests PREP_TARGETS run_tests_selector_descriptors RXVM_ARGS tests_selector_descriptors PASS_REGULAR_EXPRESSION "PASS: Descriptor Selector Contracts")
crexx_add_rxas_vm_failure_regex(rxasselectordescriptorbadmethod tests_selector_descriptor_bad_method "rxsig1\\|describe\\|\\.string\\|")
crexx_add_rxas_vm_failure_regex(rxasselectordescriptorbadfactory tests_selector_descriptor_bad_factory "selector_bad_factory\\.shape")

# Stress and Edge Case Instruction Tests
crexx_add_tool_command(
		OUTPUT tests_stress.rxbin
		COMMAND $<TARGET_FILE:rxas> -o tests_stress ${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_stress
		DEPENDS tests/tests_stress.rxas rxas rxvm mc_decimal_dynamic
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
		COMMENT "cREXX RXAS Stress Instruction Tests ..."
)

# Create a custom target that depends on the custom command's output
add_custom_target(run_tests_stress ALL DEPENDS tests_stress.rxbin)

crexx_add_vm_test(NAME rxasstresstests PREP_TARGETS run_tests_stress RXVM_ARGS tests_stress)

# Focused deterministic coverage for remaining RXAS instruction families
crexx_add_rxas_vm_binary(tests_instruction_gaps "remaining deterministic instruction gaps")
crexx_add_vm_test(NAME rxasinstructiongaptests PREP_TARGETS run_tests_instruction_gaps RXVM_ARGS tests_instruction_gaps PASS_REGULAR_EXPRESSION "PASS: RXAS Instruction Gap Coverage")
crexx_add_rxas_vm_binary(tests_bctp_signal_continuation "BCTP ignored and directed overflow continuation")
crexx_add_vm_test(NAME rxasbctpsignalcontinuation
        PREP_TARGETS run_tests_bctp_signal_continuation
        RXVM_ARGS tests_bctp_signal_continuation
        PASS_REGULAR_EXPRESSION "PASS: BCTP signal continuation")
set_tests_properties(rxasbctpsignalcontinuation PROPERTIES
        FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:" LABELS "rxas;vm;signal;regression" TIMEOUT 0)
crexx_add_rxas_vm_binary(tests_wide_operands "arbitrary operand pipeline")
crexx_add_vm_test(NAME rxaswideoperandtests PREP_TARGETS run_tests_wide_operands RXVM_ARGS tests_wide_operands PASS_REGULAR_EXPRESSION "PASS: Arbitrary Operand Pipeline")

# VM-RETAIN-01 focused pressure-relief correctness and Release controls.
include(tests/vm_reaper.cmake)

crexx_fixture_exit_imports(vm_fixture_exits _vm_exit_root _vm_exit_deps)

# Re-entrancy Test
crexx_add_fixture_command(
        OUTPUT test_reentrancy.rxbin
        COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${_vm_exit_root}" -o test_reentrancy ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_reentrancy.crexx
        COMMAND $<TARGET_FILE:rxas> test_reentrancy
        DEPENDS tests/rexx/test_reentrancy.crexx rxc rxas ${_vm_exit_deps}
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Compiling test_reentrancy.crexx ..."
)
add_custom_target(test_reentrancy_bin ALL DEPENDS test_reentrancy.rxbin)

add_executable(test_reentrancy tests/test_reentrancy.c)
target_include_directories(test_reentrancy PRIVATE ${CMAKE_SOURCE_DIR}/interpreter/rxvml)
target_link_libraries(test_reentrancy rxvml)
add_dependencies(test_reentrancy test_reentrancy_bin)

add_test(NAME reentrancy_check COMMAND test_reentrancy WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# RCC-3: declarative module initializers. Compile the source surface, preserve
# per-module metadata through rxlink, and retain an RXAS-only cycle fixture so
# cycle rejection does not depend on source-level circular imports.
crexx_add_fixture_command(
        OUTPUT test_initializer_dependency.rxbin
               test_initializer_root.rxbin
               test_initializer_late.rxbin
               test_initializer_failure.rxbin
               test_initializers_linked.rxbin
               test_initializer_cycle_a.rxbin
               test_initializer_cycle_b.rxbin
        COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${_vm_exit_root}" -o test_initializer_dependency
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_initializer_dependency.crexx
        COMMAND $<TARGET_FILE:rxas> test_initializer_dependency
        COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${_vm_exit_root}" -o test_initializer_root
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_initializer_root.crexx
        COMMAND $<TARGET_FILE:rxas> test_initializer_root
        COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${_vm_exit_root}" -o test_initializer_late
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_initializer_late.crexx
        COMMAND $<TARGET_FILE:rxas> test_initializer_late
        COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${_vm_exit_root}" -o test_initializer_failure
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_initializer_failure.crexx
        COMMAND $<TARGET_FILE:rxas> test_initializer_failure
        COMMAND $<TARGET_FILE:rxlink> -o test_initializers_linked
                test_initializer_root test_initializer_dependency
        COMMAND $<TARGET_FILE:rxas> -o test_initializer_cycle_a
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_initializer_cycle_a
        COMMAND $<TARGET_FILE:rxas> -o test_initializer_cycle_b
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_initializer_cycle_b
        DEPENDS tests/rexx/test_initializer_dependency.crexx
                tests/rexx/test_initializer_root.crexx
                tests/rexx/test_initializer_late.crexx
                tests/rexx/test_initializer_failure.crexx
                tests/test_initializer_cycle_a.rxas
                tests/test_initializer_cycle_b.rxas
                rxc rxas rxlink ${_vm_exit_deps}
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Compiling RCC-3 module initializer fixtures ..."
)
add_custom_target(test_module_initializer_bins ALL
        DEPENDS test_initializer_dependency.rxbin
                test_initializer_root.rxbin
                test_initializer_late.rxbin
                test_initializer_failure.rxbin
                test_initializers_linked.rxbin
                test_initializer_cycle_a.rxbin
                test_initializer_cycle_b.rxbin)

function(crexx_configure_module_initializer_test TARGET_NAME)
    target_include_directories(${TARGET_NAME} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin
            ${CMAKE_SOURCE_DIR}/interpreter/rxvml
            ${CMAKE_SOURCE_DIR}/assembler
            ${CMAKE_SOURCE_DIR}/binutils/include
            ${CMAKE_SOURCE_DIR}/rxpa
            ${CMAKE_SOURCE_DIR}/platform
            ${CMAKE_SOURCE_DIR}/third_party/avl_tree
            ${CMAKE_SOURCE_DIR}/third_party/utf8)
    add_dependencies(${TARGET_NAME} test_module_initializer_bins)
    add_test(
            NAME ${TARGET_NAME}
            COMMAND ${TARGET_NAME}
                    ${CMAKE_CURRENT_BINARY_DIR}/test_initializer_root.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/test_initializer_dependency.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/test_initializers_linked.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/test_initializer_late.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/test_initializer_cycle_a.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/test_initializer_cycle_b.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/test_initializer_failure.rxbin
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${TARGET_NAME} PROPERTIES
            LABELS "interpreter;rcc-3;initializers")
    crexx_register_test_prep_targets(TESTS ${TARGET_NAME}
            TARGETS ${TARGET_NAME} test_module_initializer_bins)
endfunction()

add_executable(module_initializers-rxvml tests/test_module_initializers.c)
target_link_libraries(module_initializers-rxvml PRIVATE rxvml)
crexx_configure_module_initializer_test(module_initializers-rxvml)

if(BUILD_TESTING)
    add_test(NAME inline_initializer_contract
            COMMAND ${CMAKE_COMMAND}
                -DVM=$<TARGET_FILE:rxbvm> -DASSEMBLER=$<TARGET_FILE:rxas>
                -DLINKER=$<TARGET_FILE:rxlink>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/inline-initializer-work
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/inline_initializers.cmake)
    set_tests_properties(inline_initializer_contract PROPERTIES
            PASS_REGULAR_EXPRESSION "INLINE_INITIALIZER_CONTRACT[|]failures=0"
            TIMEOUT 0 LABELS "interpreter;initializers;regression")
    crexx_register_test_prep_targets(TESTS inline_initializer_contract
            TARGETS rxbvm rxas rxlink)
endif()

add_executable(module_initializers-rxbvml tests/test_module_initializers.c)
target_link_libraries(module_initializers-rxbvml PRIVATE rxbvml)
target_compile_definitions(module_initializers-rxbvml PRIVATE NTHREADED=1)
crexx_configure_module_initializer_test(module_initializers-rxbvml)

# An initializer may call its own helpers, while a host callback cannot borrow
# that call lineage to enter the still-initializing module.
crexx_add_fixture_command(
        OUTPUT test_initializer_lineage.rxbin
        COMMAND $<TARGET_FILE:rxas> -o test_initializer_lineage
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_initializer_lineage
        DEPENDS tests/test_initializer_lineage.rxas rxas
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Assembling initializer lineage fixture ...")
add_custom_target(test_initializer_lineage_bin
        DEPENDS test_initializer_lineage.rxbin)
add_executable(initializer_lineage-rxbvml tests/test_initializer_lineage.c)
target_link_libraries(initializer_lineage-rxbvml PRIVATE rxbvml)
target_compile_definitions(initializer_lineage-rxbvml PRIVATE NTHREADED=1)
target_include_directories(initializer_lineage-rxbvml PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin
        ${CMAKE_SOURCE_DIR}/interpreter/rxvml
        ${CMAKE_SOURCE_DIR}/assembler
        ${CMAKE_SOURCE_DIR}/binutils/include
        ${CMAKE_SOURCE_DIR}/rxpa
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/third_party/avl_tree
        ${CMAKE_SOURCE_DIR}/third_party/utf8)
add_dependencies(initializer_lineage-rxbvml test_initializer_lineage_bin)
add_test(NAME initializer_lineage-rxbvml
        COMMAND initializer_lineage-rxbvml
                ${CMAKE_CURRENT_BINARY_DIR}/test_initializer_lineage.rxbin)
set_tests_properties(initializer_lineage-rxbvml PROPERTIES
        LABELS "interpreter;initializers;regression")
crexx_register_test_prep_targets(TESTS initializer_lineage-rxbvml
        TARGETS initializer_lineage-rxbvml test_initializer_lineage_bin)

if(CREXX_THREADED_VM_SUPPORTED)
    add_executable(module_initializers-rxtvml
            tests/test_module_initializers.c
            rxvml.c
            $<TARGET_OBJECTS:rxtvm_core_objects>)
    target_link_libraries(module_initializers-rxtvml
            rxvmplugin mc_decimal_manual avl_tree rxpa rxvmref rxbin)
    crexx_enable_vm_platform(module_initializers-rxtvml)
    if(CREXX_VM_PROFILING)
        target_compile_definitions(module_initializers-rxtvml PRIVATE
                CREXX_VM_PROFILING=1)
    endif()
    crexx_configure_module_initializer_test(module_initializers-rxtvml)
endif()

# PERF3-13 E4a/E4b: retain independent loads as the correctness control, then
# prove runtime-owned immutable generations with worker-owned overlays.
crexx_add_fixture_command(
        OUTPUT test_program_generation_control.rxbin
               test_program_generation_late.rxbin
        COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${_vm_exit_root}" -o test_program_generation_control
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_program_generation_control.crexx
        COMMAND $<TARGET_FILE:rxas> test_program_generation_control
        COMMAND $<TARGET_FILE:rxc> --no-exe-import -i "${_vm_exit_root}" -o test_program_generation_late
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_program_generation_late.crexx
        COMMAND $<TARGET_FILE:rxas> test_program_generation_late
        DEPENDS tests/rexx/test_program_generation_control.crexx
                tests/rexx/test_program_generation_late.crexx
                rxc rxas ${_vm_exit_deps}
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Compiling PERF3-13 E4 program-generation controls ..."
)
add_custom_target(test_program_generation_control_bins ALL
        DEPENDS test_program_generation_control.rxbin
                test_program_generation_late.rxbin)

function(crexx_configure_program_generation_control TARGET_NAME)
    target_include_directories(${TARGET_NAME} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin
            ${CMAKE_SOURCE_DIR}/interpreter/rxvml
            ${CMAKE_SOURCE_DIR}/assembler
            ${CMAKE_SOURCE_DIR}/binutils/include
            ${CMAKE_SOURCE_DIR}/rxpa
            ${CMAKE_SOURCE_DIR}/platform
            ${CMAKE_SOURCE_DIR}/third_party/avl_tree
            ${CMAKE_SOURCE_DIR}/third_party/utf8)
    add_dependencies(${TARGET_NAME} test_program_generation_control_bins)
    add_test(
            NAME ${TARGET_NAME}
            COMMAND ${TARGET_NAME}
                    ${CMAKE_CURRENT_BINARY_DIR}/test_program_generation_control.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/test_program_generation_late.rxbin
                    ${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}-archive.rxbin
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${TARGET_NAME} PROPERTIES
            LABELS "interpreter;perf3;gate-e;e4a;e4b")
    crexx_register_test_prep_targets(TESTS ${TARGET_NAME}
            TARGETS ${TARGET_NAME} test_program_generation_control_bins)
    crexx_label_concurrency_tests(SP01 ${TARGET_NAME})
endfunction()

add_executable(program_generation_control-rxvml
        tests/test_program_generation_control.c)
target_link_libraries(program_generation_control-rxvml PRIVATE rxvml)
crexx_configure_program_generation_control(program_generation_control-rxvml)

add_executable(program_generation_control-rxbvml
        tests/test_program_generation_control.c)
target_link_libraries(program_generation_control-rxbvml PRIVATE rxbvml)
target_compile_definitions(program_generation_control-rxbvml PRIVATE NTHREADED=1)
crexx_configure_program_generation_control(program_generation_control-rxbvml)

# The compiler-selected rxvml may itself use switch dispatch. Build a test-only
# direct-threaded RXVML executable where supported so E4 always covers both
# concrete execution-image forms without adding another product library.
if(CREXX_THREADED_VM_SUPPORTED)
    add_executable(program_generation_control-rxtvml
            tests/test_program_generation_control.c
            rxvml.c
            $<TARGET_OBJECTS:rxtvm_core_objects>)
    target_link_libraries(program_generation_control-rxtvml
            rxvmplugin mc_decimal_manual avl_tree rxpa rxvmref rxbin)
    crexx_enable_vm_platform(program_generation_control-rxtvml)
    if(CREXX_VM_PROFILING)
        target_compile_definitions(program_generation_control-rxtvml PRIVATE
                CREXX_VM_PROFILING=1)
    endif()
    crexx_configure_program_generation_control(program_generation_control-rxtvml)
endif()

# PERF3-13 E5 private industrial executor. It uses the native
# POSIX carrier on Apple/Linux. Windows resolves QueueUserAPC2 dynamically and
# uses a special user APC when the runtime probe succeeds; when it cannot, the
# worker immutably selects the duplicate sparse compatibility owner before
# preparation. Native-capable and non-targetable execution retain the ordinary
# E4 owner. This is test-only and introduces no public worker, channel or RXVML
# ABI.
if(BUILD_TESTING AND
   (APPLE OR WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    include(${CMAKE_SOURCE_DIR}/rxpa/RXPluginFunction.cmake)
    add_dynamic_plugin_target(_e5native
            tests/e5_native_return_plugin.c)
    add_static_plugin_target(_e5native
            tests/e5_native_return_plugin.c)
    if(APPLE)
        set(_crexx_e5_doorbell_platform_label macos)
        set(_crexx_e5_doorbell_backend posix)
    elseif(WIN32)
        set(_crexx_e5_doorbell_platform_label windows)
        set(_crexx_e5_doorbell_backend windows-special-apc)
    else()
        set(_crexx_e5_doorbell_platform_label linux)
        set(_crexx_e5_doorbell_backend posix)
    endif()
    set(CREXX_E5_TEST_RXBIN "" CACHE FILEPATH
            "Qualified E5 worker RXBIN to reuse across Windows compiler lanes")
    if(CREXX_E5_TEST_RXBIN)
        add_custom_command(
                OUTPUT test_persistent_worker_executor.rxbin
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        ${CREXX_E5_TEST_RXBIN}
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin
                DEPENDS ${CREXX_E5_TEST_RXBIN}
                COMMENT "Copying qualified PERF3-13 E5 RXBIN fixture ...")
    else()
        crexx_add_fixture_command(
                OUTPUT test_persistent_worker_executor.rxbin
                COMMAND $<TARGET_FILE:rxc> -i ${CMAKE_BINARY_DIR}/bin
                        -o test_persistent_worker_executor
                        ${CMAKE_CURRENT_SOURCE_DIR}/tests/rexx/test_persistent_worker_executor.crexx
                COMMAND $<TARGET_FILE:rxas> test_persistent_worker_executor
                DEPENDS tests/rexx/test_persistent_worker_executor.crexx
                        rxc rxas library compiler_exit_bin _e5native
                        "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                        "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
                COMMENT "Compiling PERF3-13 E5 native-doorbell control ...")
    endif()
    add_custom_target(test_persistent_worker_executor_bin ALL
            DEPENDS test_persistent_worker_executor.rxbin)

    set(CREXX_E5_SPARSE_TEST_RXBIN "" CACHE FILEPATH
            "Qualified E5 sparse-progress RXBIN to reuse across Windows compiler lanes")
    if(CREXX_E5_SPARSE_TEST_RXBIN)
        add_custom_command(
                OUTPUT test_persistent_worker_sparse.rxbin
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        ${CREXX_E5_SPARSE_TEST_RXBIN}
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_sparse.rxbin
                DEPENDS ${CREXX_E5_SPARSE_TEST_RXBIN}
                COMMENT "Copying qualified PERF3-13 E5 sparse-progress RXBIN ...")
    else()
        crexx_add_tool_command(
                OUTPUT test_persistent_worker_sparse.rxbin
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_persistent_worker_sparse.rxas
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_sparse.rxas
                COMMAND $<TARGET_FILE:rxas> test_persistent_worker_sparse
                DEPENDS tests/test_persistent_worker_sparse.rxas rxas
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
                COMMENT "Assembling PERF3-13 E5 sparse progress fixture ...")
    endif()
    add_custom_target(test_persistent_worker_sparse_bin ALL
            DEPENDS test_persistent_worker_sparse.rxbin)

    function(crexx_configure_persistent_worker_executor TARGET_NAME)
        target_include_directories(${TARGET_NAME} PRIVATE
                ${CMAKE_CURRENT_SOURCE_DIR}
                ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin
                ${CMAKE_SOURCE_DIR}/interpreter/rxvml
                ${CMAKE_SOURCE_DIR}/assembler
                ${CMAKE_SOURCE_DIR}/binutils/include
                ${CMAKE_SOURCE_DIR}/rxpa
                ${CMAKE_SOURCE_DIR}/platform
                ${CMAKE_SOURCE_DIR}/third_party/avl_tree
                ${CMAKE_SOURCE_DIR}/third_party/utf8)
        target_link_libraries(${TARGET_NAME} Threads::Threads)
        configure_linker_for_static_lib(${TARGET_NAME} _e5native)
        target_link_libraries(${TARGET_NAME} rxpashim)
        add_dependencies(${TARGET_NAME} _e5native_static)
        add_dependencies(${TARGET_NAME}
                test_persistent_worker_executor_bin
                test_persistent_worker_sparse_bin)
        add_test(
                NAME ${TARGET_NAME}
                COMMAND ${CMAKE_COMMAND} -E env
                        CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                        $<TARGET_FILE:${TARGET_NAME}>
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
        set_tests_properties(${TARGET_NAME} PROPERTIES
                LABELS "interpreter;perf3;gate-e;e5;private;industrial;${_crexx_e5_doorbell_platform_label}"
                TIMEOUT 0)
        crexx_label_concurrency_tests(SP01 ${TARGET_NAME})
        add_test(
                NAME ${TARGET_NAME}-doorbell-stress
                COMMAND ${CMAKE_COMMAND} -E env
                        CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                        $<TARGET_FILE:${TARGET_NAME}>
                        --doorbell-stress
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin
                        100)
        set_tests_properties(${TARGET_NAME}-doorbell-stress PROPERTIES
                LABELS "interpreter;perf3;gate-e;e5;private;industrial;race;lifecycle;${_crexx_e5_doorbell_platform_label}"
                TIMEOUT 0)
        crexx_label_concurrency_stress_tests(SP01
                ${TARGET_NAME}-doorbell-stress)
        crexx_label_concurrency_tests(SP08
                ${TARGET_NAME}-doorbell-stress)
        add_test(
                NAME ${TARGET_NAME}-sparse-owner
                COMMAND ${CMAKE_COMMAND} -E env
                        CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                        CREXX_VM_E5_FORCE_SPARSE_OWNER=1
                        $<TARGET_FILE:${TARGET_NAME}>
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
        set_tests_properties(${TARGET_NAME}-sparse-owner PROPERTIES
                LABELS "interpreter;perf3;gate-e;e5;private;industrial;fallback;sparse;${_crexx_e5_doorbell_platform_label}"
                TIMEOUT 0)
        crexx_label_concurrency_tests(SP01 ${TARGET_NAME}-sparse-owner)
        add_test(
                NAME ${TARGET_NAME}-sparse-owner-stress
                COMMAND ${CMAKE_COMMAND} -E env
                        CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                        CREXX_VM_E5_FORCE_SPARSE_OWNER=1
                        $<TARGET_FILE:${TARGET_NAME}>
                        --doorbell-stress
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin
                        100)
        set_tests_properties(${TARGET_NAME}-sparse-owner-stress PROPERTIES
                LABELS "interpreter;perf3;gate-e;e5;private;industrial;fallback;sparse;race;lifecycle;${_crexx_e5_doorbell_platform_label}"
                TIMEOUT 0)
        crexx_label_concurrency_stress_tests(SP01
                ${TARGET_NAME}-sparse-owner-stress)
        crexx_label_concurrency_tests(SP08
                ${TARGET_NAME}-sparse-owner-stress)
        add_test(
                NAME ${TARGET_NAME}-sparse-progress
                COMMAND ${CMAKE_COMMAND} -E env
                        CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                        CREXX_VM_E5_FORCE_SPARSE_OWNER=1
                        $<TARGET_FILE:${TARGET_NAME}>
                        --sparse-progress
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_sparse.rxbin)
        set_tests_properties(${TARGET_NAME}-sparse-progress PROPERTIES
                LABELS "interpreter;perf3;gate-e;e5;private;industrial;fallback;sparse;${_crexx_e5_doorbell_platform_label}"
                TIMEOUT 0)
        crexx_label_concurrency_tests(SP01 ${TARGET_NAME}-sparse-progress)
        crexx_label_concurrency_tests(SP08 ${TARGET_NAME}-sparse-progress)
        add_test(
                NAME ${TARGET_NAME}-native-return
                COMMAND ${CMAKE_COMMAND} -E env
                        CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                        CREXX_VM_E5_FORCE_SPARSE_OWNER=1
                        $<TARGET_FILE:${TARGET_NAME}>
                        --native-return
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin)
        set_tests_properties(${TARGET_NAME}-native-return PROPERTIES
                LABELS "interpreter;perf3;gate-e;e5;private;industrial;fallback;sparse;native;lifecycle;${_crexx_e5_doorbell_platform_label}"
                TIMEOUT 0)
        crexx_label_concurrency_tests(SP01 ${TARGET_NAME}-native-return)
        crexx_label_concurrency_tests(SP08 ${TARGET_NAME}-native-return)
        add_test(
                NAME ${TARGET_NAME}-e6-worker-topology-w8
                COMMAND ${CMAKE_COMMAND} -E env
                        CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                        $<TARGET_FILE:${TARGET_NAME}>
                        --worker-topology
                        ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin
                        8)
        set_tests_properties(
                ${TARGET_NAME}-e6-worker-topology-w8
                PROPERTIES
                LABELS "interpreter;gate-e;e6;private;worker;topology;${_crexx_e5_doorbell_platform_label}"
                PROCESSORS 8
                TIMEOUT 0)
        crexx_label_concurrency_tests(
                SP01 ${TARGET_NAME}-e6-worker-topology-w8)
        crexx_label_concurrency_tests(
                SP08 ${TARGET_NAME}-e6-worker-topology-w8)
        foreach(_crexx_e6_workers IN ITEMS 1 2 4 8)
            foreach(_crexx_e6_workload IN ITEMS spin churn)
                if("${_crexx_e6_workload}" STREQUAL "spin")
                    set(_crexx_e6_iterations 65536)
                else()
                    set(_crexx_e6_iterations 8192)
                endif()
                add_test(
                        NAME ${TARGET_NAME}-e6-scale-${_crexx_e6_workload}-w${_crexx_e6_workers}
                        COMMAND ${CMAKE_COMMAND} -E env
                                CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                                $<TARGET_FILE:${TARGET_NAME}>
                                --benchmark executor${_crexx_e6_workers}
                                ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin
                                256 ${_crexx_e6_iterations}
                                ${_crexx_e6_workload})
                set_tests_properties(
                        ${TARGET_NAME}-e6-scale-${_crexx_e6_workload}-w${_crexx_e6_workers}
                        PROPERTIES
                        LABELS "interpreter;perf3;performance-measurement;gate-e;e6;private;scale;${_crexx_e6_workload};${_crexx_e5_doorbell_platform_label}"
                        PROCESSORS ${_crexx_e6_workers}
                        # These are timing-sensitive performance measurements.
                        # Running multiple cells beside compiler-heavy tests makes
                        # their recorded wall time meaningless,
                        # especially under sanitizer instrumentation.
                        RUN_SERIAL TRUE
                        TIMEOUT 0)
                crexx_register_test_prep_targets(
                        TESTS ${TARGET_NAME}-e6-scale-${_crexx_e6_workload}-w${_crexx_e6_workers}
                        TARGETS ${TARGET_NAME} test_persistent_worker_executor_bin
                                test_persistent_worker_sparse_bin)
                # Routine smoke keeps the product embedding and the other
                # actual dispatch engine, at serial/maximal worker counts.
                if((_crexx_e6_workers EQUAL 1 OR _crexx_e6_workers EQUAL 8) AND
                   (TARGET_NAME STREQUAL "persistent_worker_executor-rxvml" OR
                    (CREXX_DEFAULT_VM_TARGET STREQUAL "rxbvm" AND
                     TARGET_NAME STREQUAL "persistent_worker_executor-rxtvml") OR
                    (CREXX_DEFAULT_VM_TARGET STREQUAL "rxtvm" AND
                     TARGET_NAME STREQUAL "persistent_worker_executor-rxbvml")))
                    set_property(TEST ${TARGET_NAME}-e6-scale-${_crexx_e6_workload}-w${_crexx_e6_workers}
                            APPEND PROPERTY LABELS performance-smoke)
                    set_property(GLOBAL APPEND PROPERTY CREXX_PERFORMANCE_SMOKE_TARGETS
                            ${TARGET_NAME} test_persistent_worker_executor_bin
                            test_persistent_worker_sparse_bin)
                endif()
            endforeach()
        endforeach()
        if(WIN32)
            add_test(
                    NAME ${TARGET_NAME}-doorbell-fallback
                    COMMAND ${CMAKE_COMMAND} -E env
                            CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                            CREXX_VM_E5_WINDOWS_APC_FORCE_UNAVAILABLE=1
                            $<TARGET_FILE:${TARGET_NAME}>
                            --doorbell-fallback
                            ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin)
            set_tests_properties(
                    ${TARGET_NAME}-doorbell-fallback PROPERTIES
                    LABELS "interpreter;perf3;gate-e;e5;private;industrial;fallback;windows"
                    TIMEOUT 0)
            crexx_label_concurrency_tests(SP01
                    ${TARGET_NAME}-doorbell-fallback)
            add_test(
                    NAME ${TARGET_NAME}-fallback
                    COMMAND ${CMAKE_COMMAND} -E env
                            CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                            CREXX_VM_E5_WINDOWS_APC_FORCE_UNAVAILABLE=1
                            $<TARGET_FILE:${TARGET_NAME}>
                            ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin
                    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
            set_tests_properties(${TARGET_NAME}-fallback PROPERTIES
                    LABELS "interpreter;perf3;gate-e;e5;private;industrial;fallback;windows"
                    TIMEOUT 0)
            crexx_label_concurrency_tests(SP01 ${TARGET_NAME}-fallback)
            add_test(
                    NAME ${TARGET_NAME}-fallback-stress
                    COMMAND ${CMAKE_COMMAND} -E env
                            CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                            CREXX_VM_E5_WINDOWS_APC_FORCE_UNAVAILABLE=1
                            $<TARGET_FILE:${TARGET_NAME}>
                            --doorbell-stress
                            ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin
                            100)
            set_tests_properties(${TARGET_NAME}-fallback-stress PROPERTIES
                    LABELS "interpreter;perf3;gate-e;e5;private;industrial;fallback;race;lifecycle;windows"
                    TIMEOUT 0)
            crexx_label_concurrency_stress_tests(SP01
                    ${TARGET_NAME}-fallback-stress)
            crexx_label_concurrency_tests(SP08
                    ${TARGET_NAME}-fallback-stress)
            add_test(
                    NAME ${TARGET_NAME}-sparse-progress-fallback
                    COMMAND ${CMAKE_COMMAND} -E env
                            CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                            CREXX_VM_E5_WINDOWS_APC_FORCE_UNAVAILABLE=1
                            $<TARGET_FILE:${TARGET_NAME}>
                            --sparse-progress
                            ${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_sparse.rxbin)
            set_tests_properties(
                    ${TARGET_NAME}-sparse-progress-fallback PROPERTIES
                    LABELS "interpreter;perf3;gate-e;e5;private;industrial;fallback;sparse;windows"
                    TIMEOUT 0)
            crexx_label_concurrency_tests(SP01
                    ${TARGET_NAME}-sparse-progress-fallback)
            crexx_label_concurrency_tests(SP08
                    ${TARGET_NAME}-sparse-progress-fallback)
        endif()
        set(_crexx_worker_runtime_tests
                ${TARGET_NAME}
                ${TARGET_NAME}-doorbell-stress
                ${TARGET_NAME}-sparse-owner
                ${TARGET_NAME}-sparse-owner-stress
                ${TARGET_NAME}-sparse-progress
                ${TARGET_NAME}-native-return
                ${TARGET_NAME}-e6-worker-topology-w8)
        if(WIN32)
            list(APPEND _crexx_worker_runtime_tests
                    ${TARGET_NAME}-doorbell-fallback
                    ${TARGET_NAME}-fallback
                    ${TARGET_NAME}-fallback-stress
                    ${TARGET_NAME}-sparse-progress-fallback)
        endif()
        crexx_register_test_prep_targets(TESTS ${_crexx_worker_runtime_tests}
                TARGETS ${TARGET_NAME} test_persistent_worker_executor_bin
                        test_persistent_worker_sparse_bin)
    endfunction()

    add_executable(persistent_worker_executor-rxvml
            tests/test_persistent_worker_executor.c)
    target_link_libraries(persistent_worker_executor-rxvml rxvml)
    crexx_configure_persistent_worker_executor(persistent_worker_executor-rxvml)

    add_executable(persistent_worker_executor-rxbvml
            tests/test_persistent_worker_executor.c)
    target_link_libraries(persistent_worker_executor-rxbvml rxbvml)
    target_compile_definitions(persistent_worker_executor-rxbvml PRIVATE NTHREADED=1)
    crexx_configure_persistent_worker_executor(persistent_worker_executor-rxbvml)

    if(CREXX_THREADED_VM_SUPPORTED)
        add_executable(persistent_worker_executor-rxtvml
                tests/test_persistent_worker_executor.c
                rxvml.c
                $<TARGET_OBJECTS:rxtvm_core_objects>)
        target_link_libraries(persistent_worker_executor-rxtvml
                rxvmplugin mc_decimal_manual avl_tree rxpa rxvmref rxbin)
        crexx_enable_vm_platform(persistent_worker_executor-rxtvml)
        if(CREXX_VM_PROFILING)
            target_compile_definitions(persistent_worker_executor-rxtvml PRIVATE
                    CREXX_VM_PROFILING=1)
        endif()
        crexx_configure_persistent_worker_executor(persistent_worker_executor-rxtvml)
    endif()
endif()

# Archive-link regression test for manual db_decimal packaging.
if(MSVC OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
    add_executable(test_db_decimal_archive_link
            tests/test_db_decimal_archive_link.c)
    target_include_directories(test_db_decimal_archive_link PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin
            ${CMAKE_SOURCE_DIR}/interpreter/rxvml)
    target_link_libraries(test_db_decimal_archive_link
            rxvml
            rxpashim
            rxvmplugin
            rxvmref
            rxvmmemory
            rxbin
            platform
            decnumber
            avl_tree
            rxpa
            db_decimal_manual
            ${CREXX_SOCKET_TARGET_LIBS})
    add_custom_target(test_db_decimal_archive_link_bin ALL
            DEPENDS test_db_decimal_archive_link)
    add_test(NAME db_decimal_archive_link
            COMMAND $<TARGET_FILE:test_db_decimal_archive_link>
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
else()
    set(_crexx_archive_link_c_flags_text "${CMAKE_C_FLAGS}")
    set(_crexx_archive_link_exe_flags_text "${CMAKE_EXE_LINKER_FLAGS}")
    if(CMAKE_BUILD_TYPE)
        string(TOUPPER "${CMAKE_BUILD_TYPE}" _crexx_archive_link_build_type)
        string(APPEND _crexx_archive_link_c_flags_text " ${CMAKE_C_FLAGS_${_crexx_archive_link_build_type}}")
        string(APPEND _crexx_archive_link_exe_flags_text " ${CMAKE_EXE_LINKER_FLAGS_${_crexx_archive_link_build_type}}")
    endif()
    separate_arguments(_crexx_archive_link_c_flags NATIVE_COMMAND "${_crexx_archive_link_c_flags_text}")
    separate_arguments(_crexx_archive_link_exe_flags NATIVE_COMMAND "${_crexx_archive_link_exe_flags_text}")
    add_custom_command(
            OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/test_db_decimal_archive_link
            COMMAND ${CMAKE_C_COMPILER}
                    ${_crexx_archive_link_c_flags}
                    -O0
                    -I${CMAKE_CURRENT_SOURCE_DIR}
                    -I${CMAKE_CURRENT_SOURCE_DIR}/rxvmplugin
                    -I${CMAKE_SOURCE_DIR}/interpreter/rxvml
                    -o ${CMAKE_CURRENT_BINARY_DIR}/test_db_decimal_archive_link
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_db_decimal_archive_link.c
                    $<TARGET_FILE:rxvml>
                    $<TARGET_FILE:rxpashim>
                    $<TARGET_FILE:rxvmplugin>
                    $<TARGET_FILE:rxvmref>
                    $<TARGET_FILE:rxvmmemory>
                    $<TARGET_FILE:rxbin>
                    $<TARGET_FILE:platform>
                    $<TARGET_FILE:decnumber>
                    $<TARGET_FILE:avl_tree>
                    $<TARGET_FILE:rxpa>
                    ${_crexx_archive_link_exe_flags}
                    -lm
                    $<TARGET_FILE:db_decimal_manual>
                    ${CREXX_SOCKET_MANUAL_LINK_LIBS}
            DEPENDS
                    tests/test_db_decimal_archive_link.c
                    rxvml
                    rxpashim
                    rxvmplugin
                    rxvmref
                    rxvmmemory
                    rxbin
                    platform
                    decnumber
                    avl_tree
                    rxpa
                    db_decimal_manual
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "Linking archive-level db_decimal regression harness ..."
            VERBATIM
    )
    add_custom_target(test_db_decimal_archive_link_bin ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/test_db_decimal_archive_link)
    add_test(NAME db_decimal_archive_link COMMAND ${CMAKE_CURRENT_BINARY_DIR}/test_db_decimal_archive_link WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()

crexx_label_smoke_tests(
        crexxsaa_cache_tool_location
        rxpa_utf_validation
        ts_regvalue_tester
        rxassignalstests
        rxasregisterflagtests
        rxasutfflagtests
        rxasreferencetests
        rxasbasictests
        rxasstringtests
        rxasdecimaltests-mc
        rxasinterfacetests
        compact_format_check
        reentrancy_check
        db_decimal_archive_link
)

# Exact hand-written runtime/embedding preparation owners. Native libraries
# and declared artifact dependencies remain on their existing owning targets.
crexx_register_test_prep_targets(TESTS rxseqfileformat
        TARGETS test_rxseqfile)
crexx_register_test_prep_targets(TESTS crexx_address_unredirected_flush
        TARGETS test_rxcrexxcmd_flush)
crexx_register_test_prep_targets(TESTS rxspawn_posix_launch_diagnostic
        TARGETS test_rxspawn_diagnostics)
crexx_register_test_prep_targets(TESTS rxvm_product_entry_point
        TARGETS rxvm ${CREXX_DEFAULT_VM_TARGET})
crexx_register_test_prep_targets(TESTS rxvmstem_storage
        TARGETS test_rxvmstem)
crexx_register_test_prep_targets(TESTS rxvmstem_allocator_family
        TARGETS test_rxvmstem_allocator_family)
crexx_register_test_prep_targets(TESTS rxvmmemory_allocator
        TARGETS test_rxvmmemory)
crexx_register_test_prep_targets(TESTS rxvmworker_lifecycle
        TARGETS test_rxvmworker)
crexx_register_test_prep_targets(TESTS rxvmchannel_provider_registry
        TARGETS test_rxvmchannel_registry)
crexx_register_test_prep_targets(TESTS rxvmbyteendpoint_substrate
        TARGETS test_rxvmbyteendpoint)
crexx_register_test_prep_targets(TESTS rxvmchannel_byte_provider
        TARGETS test_rxvmchannel_byte)
crexx_register_test_prep_targets(TESTS rxvmactive_isolation
        TARGETS test_rxvmactive)
crexx_register_test_prep_targets(TESTS rxvmplugin_context_ownership
        TARGETS test_rxvmplugin_context mc_decimal_dynamic)
crexx_register_test_prep_targets(TESTS crexxsaa_cache_tool_location
        TARGETS crexxsaa_tool)
crexx_register_test_prep_targets(TESTS crexxsaa_cache_tool_clear
        TARGETS crexxsaa_tool)
crexx_register_test_prep_targets(TESTS rxpa_utf_validation
        TARGETS test_rxpa_utf_validation)
crexx_register_test_prep_targets(TESTS ts_regvalue_tester
        TARGETS ts_regvalue_tester)
crexx_register_test_prep_targets(TESTS test_jtable_policy
        TARGETS test_jtable_policy)
crexx_register_test_prep_targets(TESTS test_signal_mask
        TARGETS test_signal_mask)
crexx_register_test_prep_targets(TESTS float_pool_format_check
        TARGETS test_float_pool_format)
crexx_register_test_prep_targets(TESTS compact_format_check
        TARGETS test_compact_format)
crexx_register_test_prep_targets(TESTS reentrancy_check
        TARGETS test_reentrancy)
crexx_register_test_prep_targets(TESTS db_decimal_archive_link
        TARGETS test_db_decimal_archive_link_bin)
crexx_register_test_prep_targets(TESTS gate_f_channel_local_rxbvm
        TARGETS rxbvm test_gate_f_channel_local_bin)
crexx_register_test_prep_targets(TESTS gate_f_channel_local_rxtvm
        TARGETS rxtvm test_gate_f_channel_local_bin)
crexx_register_test_prep_targets(TESTS gate_f_channel_process_rxbvm
        TARGETS rxbvm test_gate_f_channel_process_bin)
crexx_register_test_prep_targets(TESTS gate_f_channel_process_rxtvm
        TARGETS rxtvm test_gate_f_channel_process_bin)
crexx_register_test_prep_targets(TESTS rxvmchannel_process_crash_replacement
        TARGETS test_rxvmchannel_process test_gate_f_channel_process_bin rxvm)
crexx_register_test_prep_targets(
        TESTS rxpa_static_catalogue_replay rxpa_static_session_lifecycle
              rxpa_session_factory_failure_rollback rxpa_session_manifest_fail_closed
              rxpa_float_static_alias_binding rxpa_legacy_call_serialization
              rxpa_process_reentrant_overlap rxpa_legacy_recursive_reentry
              rxpa_branch_free_load_binding rxpa_bound_legacy_serialization
              rxpa_legacy_transition_quiescence
        TARGETS test_rxpa_concurrency)

crexx_label_smoke_tests(rxvm_cli_input_failure_bytecode PREP_TARGETS rxbvm)
if(TARGET rxtvm)
    crexx_label_smoke_tests(rxvm_cli_input_failure_threaded PREP_TARGETS rxtvm)
endif()
if(_crexx_build_jit_orc AND BUILD_TESTING)
    crexx_label_smoke_tests(rxvm_jit_aot_rxbvm
            PREP_TARGETS rxbvm rxvme fs fs_static ${_rxforge_test_prep_targets})
    crexx_label_smoke_tests(rxvm_decimal_regression_pack_rxbvm
            PREP_TARGETS rxbvm ${_rxforge_test_prep_targets} db_decimal_dynamic
                         bcd370_decimal_dynamic dfp128_decimal_dynamic)
    if(TARGET rxtvm)
        crexx_label_smoke_tests(rxvm_jit_aot_rxtvm
                PREP_TARGETS rxtvm rxvme fs fs_static ${_rxforge_test_prep_targets})
        crexx_label_smoke_tests(rxvm_decimal_regression_pack_rxtvm
                PREP_TARGETS rxtvm ${_rxforge_test_prep_targets} db_decimal_dynamic
                             bcd370_decimal_dynamic dfp128_decimal_dynamic)
    endif()
endif()
if(TARGET rxlean AND BUILD_TESTING AND NOT CMAKE_SYSTEM_NAME STREQUAL "Emscripten")

    set(_rxlean_test_cc "")
    set(_rxlean_test_flags)
    if(CREXX_QA_RXVM_ONLY)
        set(_rxlean_test_cc "${CMAKE_C_COMPILER}")
        set(_rxlean_test_flags -fsanitize=address -fno-omit-frame-pointer)
    endif()
    if(_rxvmintp_any_sanitizer EQUAL -1)
        set(_rxlean_test_cc "${CMAKE_C_COMPILER}")
    endif()
    crexx_add_driver_test(rxvm_rxlean_graceful_caps test_rxlean_graceful_caps
                $<TARGET_FILE:${_qa_assembler}>
                $<TARGET_FILE:rxlean>
                $<TARGET_FILE:rxlean_lib>
                "${_rxlean_test_cc}"
                "${CMAKE_SOURCE_DIR}"
                "${CMAKE_BINARY_DIR}/generated" ${_rxlean_test_flags})
    if(CREXX_QA_RXVM_ONLY)
        set_property(TEST rxvm_rxlean_graceful_caps PROPERTY CREXX_RXVM_PREP_TARGETS rxlean rxlean_lib library)
    endif()
    set_tests_properties(rxvm_rxlean_graceful_caps PROPERTIES
            LABELS "interpreter;rxlean;decimal;regression" TIMEOUT 0)
    crexx_register_test_prep_targets(TESTS rxvm_rxlean_graceful_caps
            TARGETS rxas rxlean rxlean_lib library)
    crexx_label_smoke_tests(rxvm_rxlean_graceful_caps
            PREP_TARGETS rxas rxlean rxlean_lib library)

    set(_rfam_jit_backend "")
    set(_rfam_forge_exe "")
    set(_rfam_prep_common rxlean rxlean_lib library compiler_exit_bin)
    if(NOT CREXX_QA_RXVM_ONLY)
        list(APPEND _rfam_prep_common rxc rxas rxlink)
    endif()
    if(_crexx_build_jit_orc)
        set(_rfam_jit_backend "$<TARGET_FILE:rxvm_jit_orc>")
        set(_rfam_forge_exe "$<TARGET_FILE:rxforge>")
        list(APPEND _rfam_prep_common ${_rxforge_test_prep_targets})
    endif()
    foreach(_rfam_vm IN ITEMS rxbvm rxtvm)
        if(TARGET ${_rfam_vm})
            crexx_add_driver_test(rxvm_rfam_p0_${_rfam_vm} test_rxvm_rfam_p0
                        $<TARGET_FILE:${_qa_compiler}>
                        $<TARGET_FILE:${_qa_assembler}>
                        $<TARGET_FILE:${_qa_linker}>
                        $<TARGET_FILE:${_rfam_vm}>
                        "${CMAKE_BINARY_DIR}/bin"
                        $<TARGET_FILE:rxlean>
                        "${_rfam_jit_backend}"
                        "${_rfam_forge_exe}"
                        "${_rxlean_test_cc}"
                        $<TARGET_FILE:rxlean_lib>
                        "${CMAKE_BINARY_DIR}/generated" ${_rxlean_test_flags})
            if(CREXX_QA_RXVM_ONLY)
                set_property(TEST rxvm_rfam_p0_${_rfam_vm}
                        PROPERTY CREXX_RXVM_PREP_TARGETS ${_rfam_vm} rxlean rxlean_lib library compiler_exit_bin)
            endif()
            set_tests_properties(rxvm_rfam_p0_${_rfam_vm} PROPERTIES
                    LABELS "interpreter;rxas;rxlean;rxforge;concurrency;regression"
                    PASS_REGULAR_EXPRESSION "RXVM_RFAM_P0_PASS"
                    TIMEOUT 0)
            crexx_register_test_prep_targets(TESTS rxvm_rfam_p0_${_rfam_vm}
                    TARGETS ${_rfam_vm} ${_rfam_prep_common})
            crexx_label_smoke_tests(rxvm_rfam_p0_${_rfam_vm}
                    PREP_TARGETS ${_rfam_vm} ${_rfam_prep_common})
        endif()
    endforeach()
endif()

if(TARGET rxnano AND TARGET rxnano_pack_bin AND BUILD_TESTING AND NOT CREXX_QA_RXVM_ONLY AND NOT CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
    set(_rxnano_parity_stem "${CREXX_QA_DRIVERS}/test_rxnano_parity")
    add_custom_command(OUTPUT "${_rxnano_parity_stem}/test_rxnano_parity.rxbin"
            BYPRODUCTS "${_rxnano_parity_stem}/test_rxnano_parity.rxas"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${_rxnano_parity_stem}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${CREXX_QA_DRIVERS}/imports"
                    -i "${CREXX_QA_DRIVERS}/qa_common"
                    -i "${CREXX_QA_DRIVERS}/jit_aot_fixtures"
                    -o "${_rxnano_parity_stem}/test_rxnano_parity"
                    "${CMAKE_CURRENT_SOURCE_DIR}/rxnano/tests/test_rxnano_parity.crexx"
            COMMAND $<TARGET_FILE:rxas-boot>
                    -o "${_rxnano_parity_stem}/test_rxnano_parity"
                    "${_rxnano_parity_stem}/test_rxnano_parity"
            DEPENDS rxc rxas-boot qa_driver_imports
                    qa-driver-qa_common qa-driver-jit_aot_fixtures
                    "${CMAKE_CURRENT_SOURCE_DIR}/rxnano/tests/test_rxnano_parity.crexx"
            VERBATIM)
    add_custom_target(qa-driver-test_rxnano_parity
            DEPENDS "${_rxnano_parity_stem}/test_rxnano_parity.rxbin" rxbvm)
    add_test(NAME rxnano_parity
            COMMAND "${CMAKE_COMMAND}" -E env "CREXX_REPO_ROOT=${CMAKE_SOURCE_DIR}"
                    $<TARGET_FILE:rxbvm> --no-autoload
                    "${_rxnano_parity_stem}/test_rxnano_parity.rxbin"
                    "${CREXX_QA_DRIVERS}/jit_aot_fixtures/jit_aot_fixtures.rxbin"
                    "${CREXX_QA_DRIVERS}/qa_common/qa_common.rxbin"
                    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                    $<TARGET_FILE:fs> $<TARGET_FILE:_hash> $<TARGET_FILE:_platform>
                    -a
                    $<TARGET_FILE:${_qa_compiler}>
                    $<TARGET_FILE:${_qa_assembler}>
                    $<TARGET_FILE:${_qa_linker}>
                    $<TARGET_FILE:rxbvm>
                    $<TARGET_FILE:rxnano>
                    "${CMAKE_BINARY_DIR}/bin/rxnano-pack.rxbin"
                    "${CMAKE_BINARY_DIR}/bin")
    set_property(TEST rxnano_parity PROPERTY CREXX_QA_DRIVER "qa-driver-test_rxnano_parity")
    set_tests_properties(rxnano_parity PROPERTIES
            LABELS "interpreter;rxnano;decimal;concurrency;regression"
            PASS_REGULAR_EXPRESSION "RXNANO_PARITY_PASS"
            TIMEOUT 0)
    crexx_register_test_prep_targets(TESTS rxnano_parity
            TARGETS rxc rxas rxlink rxbvm rxnano rxnano_lib rxnano_pack_bin
                    library rxfnsl rxfnsl_rxas compiler_exit_bin fs _hash _platform)
    crexx_label_smoke_tests(rxnano_parity
            PREP_TARGETS rxc rxas rxlink rxbvm rxnano rxnano_lib rxnano_pack_bin
                    library rxfnsl rxfnsl_rxas compiler_exit_bin fs _hash _platform)

    set(_rxnano_dec_stem "${CREXX_QA_DRIVERS}/test_rxnano_decimal_backends")
    crexx_add_tool_command(
            OUTPUT "${_rxnano_dec_stem}/test_rxnano_decimal_backends.rxbin"
            BYPRODUCTS "${_rxnano_dec_stem}/test_rxnano_decimal_backends.rxas"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${_rxnano_dec_stem}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${CREXX_QA_DRIVERS}/imports"
                    -i "${CREXX_QA_DRIVERS}/qa_common"
                    -i "${CREXX_QA_DRIVERS}/jit_aot_fixtures"
                    -o "${_rxnano_dec_stem}/test_rxnano_decimal_backends"
                    "${CMAKE_CURRENT_SOURCE_DIR}/rxnano/tests/test_rxnano_decimal_backends.crexx"
            COMMAND $<TARGET_FILE:rxas-boot>
                    -o "${_rxnano_dec_stem}/test_rxnano_decimal_backends"
                    "${_rxnano_dec_stem}/test_rxnano_decimal_backends"
            DEPENDS rxc rxas-boot qa_driver_imports
                    qa-driver-qa_common qa-driver-jit_aot_fixtures
                    "${CMAKE_CURRENT_SOURCE_DIR}/rxnano/tests/test_rxnano_decimal_backends.crexx"
            VERBATIM)
    add_custom_target(qa-driver-test_rxnano_decimal_backends
            DEPENDS "${_rxnano_dec_stem}/test_rxnano_decimal_backends.rxbin" rxbvm)
    add_test(NAME rxnano_decimal_backends
            COMMAND "${CMAKE_COMMAND}" -E env "CREXX_REPO_ROOT=${CMAKE_SOURCE_DIR}"
                    $<TARGET_FILE:rxbvm> --no-autoload
                    "${_rxnano_dec_stem}/test_rxnano_decimal_backends.rxbin"
                    "${CREXX_QA_DRIVERS}/jit_aot_fixtures/jit_aot_fixtures.rxbin"
                    "${CREXX_QA_DRIVERS}/qa_common/qa_common.rxbin"
                    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                    $<TARGET_FILE:fs> $<TARGET_FILE:_hash> $<TARGET_FILE:_platform>
                    -a
                    $<TARGET_FILE:${_qa_compiler}>
                    $<TARGET_FILE:${_qa_assembler}>
                    $<TARGET_FILE:rxbvm>
                    $<TARGET_FILE:rxnano_nano>
                    $<TARGET_FILE:rxnano_full>
                    $<TARGET_FILE:rxnano_bcd370>
                    "${CMAKE_BINARY_DIR}/bin/rxnano-pack.rxbin"
                    "${CMAKE_BINARY_DIR}/bin")
    set_property(TEST rxnano_decimal_backends
            PROPERTY CREXX_QA_DRIVER "qa-driver-test_rxnano_decimal_backends")
    set_tests_properties(rxnano_decimal_backends PROPERTIES
            LABELS "interpreter;rxnano;decimal;regression"
            PASS_REGULAR_EXPRESSION "RXNANO_DECIMAL_BACKENDS_PASS"
            TIMEOUT 0)
    crexx_register_test_prep_targets(TESTS rxnano_decimal_backends
            TARGETS rxc rxas rxbvm rxnano_nano rxnano_full rxnano_bcd370
                    rxnano_pack_bin library rxfnsl rxfnsl_rxas fs _hash _platform)

    if(TARGET rxforge)
        set(_rxnano_forge_has_llvm 0)
        set(_rxnano_forge_has_wasm32 0)
        set(_rxnano_forge_llvm_targets)
        if(TARGET rxvm_jit_orc)
            set(_rxnano_forge_has_llvm 1)
            set(_rxnano_forge_llvm_targets rxvm_jit_orc)
            if(CREXX_LLVM_HAS_WASM32)
                set(_rxnano_forge_has_wasm32 1)
            endif()
        endif()
        # The separate strict C90 check uses GCC-style flags, also supported by Clang.
        set(_rxnano_c90_cc "${CMAKE_C_COMPILER}")
        if(MSVC OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
            set(_rxnano_c90_cc "")
        endif()
        set(_rxnano_forge_stem "${CREXX_QA_DRIVERS}/test_rxnano_forge_parity")
        crexx_add_tool_command(
                OUTPUT "${_rxnano_forge_stem}/test_rxnano_forge_parity.rxbin"
                BYPRODUCTS "${_rxnano_forge_stem}/test_rxnano_forge_parity.rxas"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${_rxnano_forge_stem}"
                COMMAND $<TARGET_FILE:rxc> --no-exe-import
                        -i "${CREXX_QA_DRIVERS}/imports"
                        -i "${CREXX_QA_DRIVERS}/qa_common"
                        -i "${CREXX_QA_DRIVERS}/jit_aot_fixtures"
                        -o "${_rxnano_forge_stem}/test_rxnano_forge_parity"
                        "${CMAKE_CURRENT_SOURCE_DIR}/rxnano/tests/test_rxnano_forge_parity.crexx"
                COMMAND $<TARGET_FILE:rxas-boot>
                        -o "${_rxnano_forge_stem}/test_rxnano_forge_parity"
                        "${_rxnano_forge_stem}/test_rxnano_forge_parity"
                DEPENDS rxc rxas-boot qa_driver_imports
                        qa-driver-qa_common qa-driver-jit_aot_fixtures
                        "${CMAKE_CURRENT_SOURCE_DIR}/rxnano/tests/test_rxnano_forge_parity.crexx"
                VERBATIM)
        add_custom_target(qa-driver-test_rxnano_forge_parity
                DEPENDS "${_rxnano_forge_stem}/test_rxnano_forge_parity.rxbin" rxbvm)
        add_test(NAME rxnano_forge_parity
                COMMAND "${CMAKE_COMMAND}" -E env "CREXX_REPO_ROOT=${CMAKE_SOURCE_DIR}"
                        $<TARGET_FILE:rxbvm> --no-autoload
                        "${_rxnano_forge_stem}/test_rxnano_forge_parity.rxbin"
                        "${CREXX_QA_DRIVERS}/jit_aot_fixtures/jit_aot_fixtures.rxbin"
                        "${CREXX_QA_DRIVERS}/qa_common/qa_common.rxbin"
                        "${CMAKE_BINARY_DIR}/bin/library.rxbin"
                        $<TARGET_FILE:fs> $<TARGET_FILE:_hash> $<TARGET_FILE:_platform>
                        -a
                        $<TARGET_FILE:${_qa_compiler}>
                        $<TARGET_FILE:${_qa_assembler}>
                        $<TARGET_FILE:${_qa_linker}>
                        $<TARGET_FILE:rxbvm>
                        $<TARGET_FILE:rxnano>
                        $<TARGET_FILE:rxforge>
                        "${CMAKE_BINARY_DIR}/bin"
                        "${CMAKE_BINARY_DIR}/include"
                        "${_rxnano_forge_has_llvm}"
                        "${_rxnano_c90_cc}"
                        "${_rxnano_forge_has_wasm32}")
        set_property(TEST rxnano_forge_parity
                PROPERTY CREXX_QA_DRIVER "qa-driver-test_rxnano_forge_parity")
        set_tests_properties(rxnano_forge_parity PROPERTIES
                LABELS "interpreter;rxnano;rxforge;decimal;concurrency;regression"
                PASS_REGULAR_EXPRESSION "RXNANO_FORGE_PARITY_PASS"
                TIMEOUT 0)
        crexx_register_test_prep_targets(TESTS rxnano_forge_parity
                TARGETS rxc rxas rxlink rxbvm rxnano rxnano_lib rxforge
                        ${_rxnano_forge_llvm_targets}
                        library rxfnsl rxfnsl_rxas compiler_exit_bin
                        fs fs_static cstream _hash _platform)
        crexx_label_smoke_tests(rxnano_forge_parity
                PREP_TARGETS rxc rxas rxlink rxbvm rxnano rxnano_lib rxforge
                        ${_rxnano_forge_llvm_targets}
                        library rxfnsl rxfnsl_rxas compiler_exit_bin
                        fs fs_static cstream _hash _platform)

        add_executable(test_rxnano_forge_cms370 EXCLUDE_FROM_ALL
                rxnano/tests/test_rxnano_forge_cms370.c)
        add_test(NAME rxnano_forge_cms370
                COMMAND test_rxnano_forge_cms370
                        $<TARGET_FILE:${_qa_compiler}>
                        $<TARGET_FILE:${_qa_assembler}>
                        $<TARGET_FILE:rxforge>
                        "${CMAKE_BINARY_DIR}/bin"
                        "${CMAKE_CURRENT_BINARY_DIR}/cms370_witness_work")
        set_tests_properties(rxnano_forge_cms370 PROPERTIES
                LABELS "unit;interpreter;rxnano;rxforge;decimal;regression"
                PASS_REGULAR_EXPRESSION "RXNANO_FORGE_CMS370_PASS"
                TIMEOUT 0)
        crexx_register_test_prep_targets(TESTS rxnano_forge_cms370
                TARGETS test_rxnano_forge_cms370 rxc rxas rxforge library
                        rxfnsl rxfnsl_rxas compiler_exit_bin)
        crexx_label_smoke_tests(rxnano_forge_cms370
                PREP_TARGETS test_rxnano_forge_cms370 rxc rxas rxforge library
                        rxfnsl rxfnsl_rxas compiler_exit_bin)
    endif()
endif()

# Count real dispatches separately. LLVM execution and VM counters cannot
# coexist in one build. The semantic fixtures also run in the normal engine.
if(BUILD_TESTING AND CREXX_QA_RXVM_ONLY AND CREXX_VM_PROFILING AND TARGET rxtvm)

    set(_dispatch_cases
        register_flags utf_flags attributes references perf2_reference_guards
        perf2_partial_reference_materialization perf2_exact_relink object_initialization
        signal_call_attrs signal_handler_modes signal_call_unwind signal_mask_bounds
        signal_silent_halt signal_frame_scope signal_nested_pending signal_actions
        signal_pushpop signal_branch_value basic int_math int_contract float_math
        float_pool compact_format string logic_flow system_io binary binary_memory
        jump_table jump_table_linear_sources jump_table_openhash_sources
        jump_table_acph_sources jump_table_auto_sources jump_table_hash_edges
        jump_table_auto_edges jump_table_rexx_strings jump_table_boundaries socket decimal
        conversion objects reflection interfaces selector_descriptors stress
        instruction_gaps wide_operands numeric_context_restore signal_origin
        inline_entry_resume_call
        bctp_signal_continuation)
    set(_dispatch_targets ${_dispatch_cases})
    list(TRANSFORM _dispatch_targets PREPEND "run_tests_")
    crexx_add_driver_test(rxvm_dispatch_coverage test_rxvm_dispatch_coverage
                "${CMAKE_BINARY_DIR}" $<TARGET_FILE:${_qa_assembler}> ${_dispatch_cases})
    set_tests_properties(rxvm_dispatch_coverage PROPERTIES RUN_SERIAL TRUE
        LABELS "interpreter;coverage")
    crexx_register_test_prep_targets(TESTS rxvm_dispatch_coverage
        TARGETS rxbvm rxtvm mc_decimal_dynamic test_gate_f_channel_local_bin
                rxparse_cursor_core_artifact ${_dispatch_targets})
endif()
crexx_finalize_directory_qa_tiers()

# Published products owned by this component.
crexx_install_targets(rxbvm rxforge rxseq rxvme rxbvme rxvml rxbvml rxvmref rxvmmemory rxpashim)
if(TARGET rxlean)
    crexx_install_targets(rxlean rxlean_lib rxlean_forge_lib)
endif()
if(TARGET rxnano)
    crexx_install_targets(rxnano rxnano_lib)
    install(FILES rxnano/rxnano.h rxnano/rxnano_forge_rt.h DESTINATION include)
endif()
if(TARGET rxtvm)
    crexx_install_targets(rxtvm)
endif()
install(PROGRAMS "${CREXX_RXVM_EXECUTABLE}" DESTINATION bin)

if(BUILD_TESTING AND CREXX_QA_RXVM_ONLY AND NOT CREXX_VM_PROFILING)

    foreach(_engine rxbvm rxtvm rxlean)
        if(TARGET ${_engine})
            add_test(NAME rxvm_parse_core_${_engine}
                COMMAND $<TARGET_FILE:${_engine}> --no-autoload
                    "${CMAKE_BINARY_DIR}/tests/rxpa/parse_cursor_core.rxbin")
            set_tests_properties(rxvm_parse_core_${_engine} PROPERTIES
                PASS_REGULAR_EXPRESSION "PARSE_CURSOR_CORE_PASS"
                FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:")
            crexx_register_test_prep_targets(TESTS rxvm_parse_core_${_engine}
                TARGETS ${_engine} rxparse_cursor_core_artifact)
        endif()
        if(TARGET persistent_worker_executor-${_engine}l)
            foreach(_workers 1 8)
                set(_churn rxvm_churn_${_engine}_w${_workers})
                add_test(NAME ${_churn}
                    COMMAND ${CMAKE_COMMAND} -E env CREXX_VM_E5_DOORBELL=${_crexx_e5_doorbell_backend}
                        $<TARGET_FILE:persistent_worker_executor-${_engine}l>
                        --benchmark executor${_workers}
                        "${CMAKE_CURRENT_BINARY_DIR}/test_persistent_worker_executor.rxbin"
                        64 1024 churn)
                set_tests_properties(${_churn} PROPERTIES RUN_SERIAL TRUE TIMEOUT 0
                    PASS_REGULAR_EXPRESSION "E5_BENCHMARK result=PASS .*checksum=65536 ")
                crexx_register_test_prep_targets(TESTS ${_churn}
                    TARGETS persistent_worker_executor-${_engine}l test_persistent_worker_executor_bin)
            endforeach()
        endif()
        if(TEST rxvm_copy_cow_and_bytecopy_${_engine})
            set_property(TEST rxvm_copy_cow_and_bytecopy_${_engine}
                PROPERTY CREXX_RXVM_PREP_TARGETS "${_engine};rxvm_jit_orc;rxforge;rxvml")
        endif()
    endforeach()
endif()
