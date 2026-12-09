cmake_minimum_required(VERSION 3.24)
project(CrexxSingleThreadVM C)

# Experimental, opt-in application-port build. The normal product build is
# unchanged. Use its generated version header and RXAS for test inputs.
set(CREXX_GENERATED_DIR "" CACHE PATH "Generated headers from a normal cREXX build")
if(NOT EXISTS "${CREXX_GENERATED_DIR}/crexx_version.h")
    message(FATAL_ERROR "Set CREXX_GENERATED_DIR to a cREXX build's generated directory")
endif()
get_filename_component(CREXX_SOURCE "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
option(CREXX_VM_CAP_REFLECTION "Include RXAS 1.0 reflection instructions (METALOAD*)" OFF)
option(CREXX_VM_CAP_FS_IO "Include RXAS 1.0 file stream instructions (FOPEN..FERROR)" ON)
option(CREXX_VM_CAP_CLOCK "Include RXAS 1.0 clock instructions (TIME/DATE sources, automatic random seed)" OFF)
option(CREXX_VM_CAP_NET_TLS "Include RXAS 1.0 socket and TLS instructions (SOCK*)" OFF)
option(CREXX_VM_CAP_CONCURRENCY "Include in-process pthread worker channels (CHAN* local/byte providers, without child-process fork/spawn)" OFF)
set(CREXX_ENABLE_TLS "AUTO" CACHE STRING
    "TLS backend when CREXX_VM_CAP_NET_TLS=ON (AUTO, OFF, NETWORK, ANDROID, OPENSSL, SCHANNEL)")
set_property(CACHE CREXX_ENABLE_TLS PROPERTY STRINGS AUTO OFF NETWORK ANDROID OPENSSL SCHANNEL)

if(CREXX_VM_CAP_CONCURRENCY OR CREXX_VM_CAP_NET_TLS)
    set(CMAKE_C_STANDARD 11)
    set(CMAKE_C_STANDARD_REQUIRED ON)
    set(CMAKE_C_EXTENSIONS ON)
else()
    set(CMAKE_C_STANDARD 99)
    set(CMAKE_C_STANDARD_REQUIRED ON)
    set(CMAKE_C_EXTENSIONS OFF)
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CREXX_VM_SLAB_SIZE 4096 CACHE STRING "Bytes per aligned VM allocator slab")
set(CREXX_VM_MAX_POOLED_SIZE 2048 CACHE STRING "Maximum pooled byte/value allocation")
set(CREXX_VM_HANDLER_PANEL 0 CACHE STRING "VM handler placement panel for rxlean (0=single flat switch, 20=hybrid)")

set(CREXX_DECIMAL_BACKEND "mc_dec64" CACHE STRING
    "Static decimal backend for constrained VM (mc_dec64, ibm_bcd370, hw_dfp128)")
set_property(CACHE CREXX_DECIMAL_BACKEND PROPERTY STRINGS mc_dec64 ibm_bcd370 hw_dfp128)
if(CREXX_DECIMAL_BACKEND STREQUAL "mc_dec64")
    set(_single_decimal_sources
        interpreter/rxvmplugin/rxvmplugins/mc_decimal/mc_decimal.c
        interpreter/rxvmplugin/rxvmplugins/mc_decimal/mc_decimal_engine.c)
    set(_single_decimal_defs
        CREXX_STATIC_DECIMAL_PLUGIN_ID=decnumber
        "CREXX_DECIMAL_BACKEND_NAME=\"mc_dec64\"")
elseif(CREXX_DECIMAL_BACKEND STREQUAL "ibm_bcd370")
    set(_single_decimal_sources
        interpreter/rxvmplugin/rxvmplugins/bcd370_decimal/bcd370_decimal.c)
    set(_single_decimal_defs
        CREXX_STATIC_DECIMAL_PLUGIN_ID=bcd370number
        CREXX_NO_BUILTIN_MC_FASTPATH=1
        "CREXX_DECIMAL_BACKEND_NAME=\"ibm_bcd370\"")
elseif(CREXX_DECIMAL_BACKEND STREQUAL "hw_dfp128")
    set(_single_decimal_sources
        interpreter/rxvmplugin/rxvmplugins/dfp128_decimal/dfp128_decimal.c
        interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber/decQuad.c
        interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber/decDouble.c
        interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber/decimal64.c
        interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber/decimal128.c)
    set(_single_decimal_defs
        CREXX_STATIC_DECIMAL_PLUGIN_ID=dfp128number
        CREXX_NO_BUILTIN_MC_FASTPATH=1
        "CREXX_DECIMAL_BACKEND_NAME=\"hw_dfp128\"")
else()
    message(FATAL_ERROR "CREXX_DECIMAL_BACKEND must be mc_dec64, ibm_bcd370, or hw_dfp128")
endif()

set(_single_cap_defs)
set(_single_extra_sources)
set(_single_platform_libs)
if(NOT CREXX_VM_CAP_REFLECTION)
    list(APPEND _single_cap_defs CREXX_VM_NO_REFLECTION=1)
endif()
if(NOT CREXX_VM_CAP_FS_IO)
    list(APPEND _single_cap_defs CREXX_VM_NO_FS_IO=1)
endif()
if(NOT CREXX_VM_CAP_CLOCK)
    list(APPEND _single_cap_defs CREXX_VM_NO_CLOCK=1)
endif()

if(CREXX_VM_CAP_CONCURRENCY)
    find_package(Threads REQUIRED)
    list(APPEND _single_platform_libs Threads::Threads)
    list(APPEND _single_cap_defs CREXX_VM_NO_PROCESS_SPAWN=1)
    set(_single_interrupt_source interpreter/interrupt.c)
    list(APPEND _single_extra_sources
        interpreter/rxvmexecutor.c
        interpreter/rxvmchannel.c
        interpreter/rxvmbyteendpoint.c
        interpreter/rxvmchannel_byte.c)
else()
    list(APPEND _single_cap_defs CREXX_VM_SINGLE_THREADED=1)
    set(_single_interrupt_source interpreter/interrupt_single.c)
endif()

if(CREXX_VM_CAP_NET_TLS)
    list(APPEND _single_extra_sources interpreter/rxvmsock.c)
    string(TOUPPER "${CREXX_ENABLE_TLS}" _single_tls_mode)
    if(_single_tls_mode STREQUAL "AUTO")
        if(APPLE)
            set(_single_tls_mode "NETWORK")
        elseif(ANDROID)
            set(_single_tls_mode "ANDROID")
        elseif(WIN32)
            set(_single_tls_mode "SCHANNEL")
        else()
            set(_single_tls_mode "OPENSSL")
        endif()
    endif()
    if(_single_tls_mode STREQUAL "NETWORK")
        list(APPEND _single_cap_defs CREXX_TLS_NETWORK=1)
        list(APPEND _single_platform_libs "-framework Network" "-framework Security" "-framework CoreFoundation")
    elseif(_single_tls_mode STREQUAL "ANDROID")
        list(APPEND _single_cap_defs CREXX_TLS_ANDROID=1)
    elseif(_single_tls_mode STREQUAL "SCHANNEL")
        list(APPEND _single_cap_defs CREXX_TLS_SCHANNEL=1)
        list(APPEND _single_platform_libs ws2_32 secur32 crypt32 advapi32)
    elseif(_single_tls_mode STREQUAL "OPENSSL")
        find_package(OpenSSL REQUIRED)
        list(APPEND _single_cap_defs CREXX_TLS_OPENSSL=1)
        list(APPEND _single_platform_libs OpenSSL::SSL OpenSSL::Crypto)
    elseif(NOT _single_tls_mode STREQUAL "OFF")
        message(FATAL_ERROR "Unsupported CREXX_ENABLE_TLS '${CREXX_ENABLE_TLS}'")
    endif()
    if(WIN32 AND NOT _single_tls_mode STREQUAL "SCHANNEL")
        list(APPEND _single_platform_libs ws2_32 advapi32)
    endif()
else()
    list(APPEND _single_cap_defs CREXX_VM_NO_SOCKETS=1)
endif()

set(vm_sources
    interpreter/rxvmintp.c interpreter/rxvmparse.c interpreter/rxvmparse_cursor.c
    interpreter/rxvmlinkindex.c interpreter/rxvmmetaindex.c interpreter/rxvmworker.c interpreter/rxvmprogram.c
    interpreter/rxvmactive.c interpreter/rxvmload.c ${_single_interrupt_source}
    interpreter/rxvminvoke.c ports/single-threaded/resource_single.c
    interpreter/rxenv.c interpreter/exitfunc.c interpreter/rxpacallmethod.c interpreter/rxpafuncs.c
    interpreter/rxvml/rxvm_run.c
    ${_single_extra_sources}
    interpreter/rxvmref.c interpreter/rxpacompat.c interpreter/rxvmmemory.c
    interpreter/rxpashim.c interpreter/rxvmplugin/rxvmplugin_framework.c
    ${_single_decimal_sources}
    interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber/decNumber.c
    interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber/decContext.c
    platform/platform.c platform/platform_tso.c platform/platform_native.c platform/text_codec.c platform/oom.c platform/rxinteger.c third_party/avl_tree/avl_tree.c rxpa/rxpa.c
    binutils/rxbin.c binutils/rxbin008.c binutils/rxsignature.c
    binutils/rxcore_bindings.c binutils/rxcore_parse_decl.c binutils/rxcore_invoke_decl.c
    binutils/rxcontract.c
    binutils/rxsha256.c binutils/rxgraph.c)
list(TRANSFORM vm_sources PREPEND "${CREXX_SOURCE}/")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/vm_sources.txt"
    CONTENT "$<JOIN:${vm_sources},\n>\n")
add_library(rxvm_single_core STATIC ${vm_sources})
target_include_directories(rxvm_single_core PUBLIC
    "${CREXX_GENERATED_DIR}" "${CREXX_SOURCE}/interpreter"
    "${CREXX_SOURCE}/interpreter/rxvmplugin" "${CREXX_SOURCE}/assembler"
    "${CREXX_SOURCE}/binutils/include" "${CREXX_SOURCE}/rxpa"
    "${CREXX_SOURCE}/platform" "${CREXX_SOURCE}/third_party/avl_tree"
    "${CREXX_SOURCE}/third_party/utf8" "${CREXX_SOURCE}/interpreter/rxvml"
    "${CREXX_SOURCE}/interpreter/rxvmplugin/rxvmplugins/mc_decimal"
    "${CREXX_SOURCE}/interpreter/rxvmplugin/rxvmplugins/bcd370_decimal"
    "${CREXX_SOURCE}/interpreter/rxvmplugin/rxvmplugins/dfp128_decimal"
    "${CREXX_SOURCE}/interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber")
target_compile_definitions(rxvm_single_core PUBLIC
    NTHREADED=1 CREXX_VM_HANDLER_PANEL=${CREXX_VM_HANDLER_PANEL} MANUAL_PLUGIN_LINK=1
    CREXX_VM_STATIC_ONLY=1
    CREXX_VM_PORTABLE_ALLOC=1 CREXX_VM_COMPACT=1
    ${_single_cap_defs}
    ${_single_decimal_defs}
    RXVM_MEMORY_SLAB_SIZE=${CREXX_VM_SLAB_SIZE}
    RXVM_MEMORY_MAX_STANDARD_SIZE=${CREXX_VM_MAX_POOLED_SIZE})
if(_single_platform_libs)
    target_link_libraries(rxvm_single_core PUBLIC ${_single_platform_libs})
endif()
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(rxvm_single_core PRIVATE
        $<$<CONFIG:MinSizeRel>:-ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables>
        $<$<AND:$<CONFIG:MinSizeRel>,$<C_COMPILER_ID:Clang,AppleClang>>:-Oz>)
endif()
if(EMSCRIPTEN)
    # Strict C99 otherwise hides the POSIX stream declarations used by the core.
    target_compile_definitions(rxvm_single_core PRIVATE _POSIX_C_SOURCE=200809L)
endif()
option(CREXX_MAINFRAME_ADDRESS "Link the selected CMS31/TSO31 native ADDRESS provider" OFF)
option(CREXX_VM_CLASSIC_PROVIDERS "Link portable Classic stream and native logical-file bindings" OFF)
option(CREXX_VM_CLASSIC_FULL_PROVIDERS "Link full static Classic stream, filesystem and contract providers" OFF)
if(CREXX_VM_CLASSIC_PROVIDERS AND CREXX_VM_CLASSIC_FULL_PROVIDERS)
    message(FATAL_ERROR "Select either reduced native or full Classic providers")
endif()
if(CREXX_VM_CLASSIC_PROVIDERS OR CREXX_VM_CLASSIC_FULL_PROVIDERS)
    target_sources(rxvm_single_core PRIVATE
        "${CREXX_SOURCE}/lib/plugins/cstream/rxcstream.c")
    set_source_files_properties("${CREXX_SOURCE}/lib/plugins/cstream/rxcstream.c"
        PROPERTIES COMPILE_DEFINITIONS "PLUGIN_ID=rxcstream")
endif()
if(CREXX_VM_CLASSIC_PROVIDERS)
    target_sources(rxvm_single_core PRIVATE "${CMAKE_CURRENT_LIST_DIR}/mainframe_fs.c")
    target_compile_definitions(rxvm_single_core PUBLIC CREXX_VM_CLASSIC_PROVIDERS=1)
    set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/mainframe_fs.c"
        PROPERTIES COMPILE_DEFINITIONS "PLUGIN_ID=rxfs")
endif()
if(CREXX_VM_CLASSIC_FULL_PROVIDERS)
    target_sources(rxvm_single_core PRIVATE
        "${CREXX_SOURCE}/lib/plugins/fs/rxfs.c"
        "${CREXX_SOURCE}/langtools/native/rxcontract.c")
    target_compile_definitions(rxvm_single_core PUBLIC CREXX_VM_CLASSIC_FULL_PROVIDERS=1)
    set_source_files_properties("${CREXX_SOURCE}/lib/plugins/fs/rxfs.c"
        PROPERTIES COMPILE_DEFINITIONS "PLUGIN_ID=rxfs")
    set_source_files_properties("${CREXX_SOURCE}/langtools/native/rxcontract.c"
        PROPERTIES COMPILE_DEFINITIONS "PLUGIN_ID=rxcontract")
endif()
set(CREXX_COMMAND_INCLUDE "" CACHE PATH "Verified selected SDK include directory with command.h")
set(CREXX_COMMAND_LIBRARIES "" CACHE STRING "Selected SDK command adapter libraries/objects")
option(CREXX_BUILD_COMPILER "Build RXC against the constrained embedded VM" OFF)
if(CREXX_MAINFRAME_ADDRESS)
    if(CREXX_BUILD_COMPILER)
        message(FATAL_ERROR "Native RXC needs declaration metadata separate from the runtime provider; use mainframe-build.crexx")
    endif()
    if(NOT EXISTS "${CREXX_COMMAND_INCLUDE}/command.h")
        message(FATAL_ERROR "Native ADDRESS requires the current selected SDK command.h")
    endif()
    target_sources(rxvm_single_core PRIVATE
        "${CREXX_SOURCE}/platform/mainframe_command.c"
        "${CREXX_SOURCE}/platform/mainframe_command_cms.c"
        "${CREXX_SOURCE}/platform/mainframe_command_tso.c"
        "${CREXX_SOURCE}/lib/plugins/mainframe_address/mainframe_address.c")
    target_include_directories(rxvm_single_core PRIVATE "${CREXX_COMMAND_INCLUDE}")
    target_compile_definitions(rxvm_single_core PUBLIC CREXX_MAINFRAME_ADDRESS=1)
    set_source_files_properties("${CREXX_SOURCE}/lib/plugins/mainframe_address/mainframe_address.c"
        PROPERTIES COMPILE_DEFINITIONS "PLUGIN_ID=rxmainframe_address")
    target_link_libraries(rxvm_single_core PUBLIC ${CREXX_COMMAND_LIBRARIES})
endif()
# RXC calls the public embedding API; this does not include a VM CLI main.
add_library(rxvm_single_embed STATIC "${CREXX_SOURCE}/interpreter/rxvml.c")
target_link_libraries(rxvm_single_embed PUBLIC rxvm_single_core)
if(EMSCRIPTEN)
    target_compile_definitions(rxvm_single_embed PRIVATE _POSIX_C_SOURCE=200809L)
endif()

# Self-contained embeddable librxlean.a archive (core + public rxvml API).
add_library(rxlean_lib STATIC ${vm_sources} "${CREXX_SOURCE}/interpreter/rxvml.c")
set_target_properties(rxlean_lib PROPERTIES OUTPUT_NAME rxlean)
target_include_directories(rxlean_lib PUBLIC
    $<TARGET_PROPERTY:rxvm_single_core,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_definitions(rxlean_lib PUBLIC
    $<TARGET_PROPERTY:rxvm_single_core,INTERFACE_COMPILE_DEFINITIONS>)
if(_single_platform_libs)
    target_link_libraries(rxlean_lib PUBLIC ${_single_platform_libs})
endif()
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(rxlean_lib PRIVATE
        $<$<OR:$<CONFIG:MinSizeRel>,$<CONFIG:Release>>:-ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables>
        $<$<AND:$<CONFIG:MinSizeRel>,$<C_COMPILER_ID:Clang,AppleClang>>:-Oz>)
endif()
if(EMSCRIPTEN)
    target_compile_definitions(rxlean_lib PRIVATE _POSIX_C_SOURCE=200809L)
    target_compile_options(rxlean_lib PRIVATE $<$<CONFIG:MinSizeRel>:-flto>)
endif()

# Self-contained forge runtime archive (librxlean_forge.a / librxlean_forge_wasm.a)
# pairing rxlean with static rxvm_forge_package_v1 AOT binding and launcher entry.
add_library(rxlean_forge_lib STATIC
    ${vm_sources}
    "${CREXX_SOURCE}/interpreter/rxvml.c"
    "${CREXX_SOURCE}/binutils/rxjtable.c"
    "${CREXX_SOURCE}/interpreter/jit/rxvm_jit_auto.c"
    "${CREXX_SOURCE}/interpreter/jit/rxvm_jit_loader.c"
    "${CREXX_SOURCE}/interpreter/rxvmforge_entry.c")
if(EMSCRIPTEN)
    set_target_properties(rxlean_forge_lib PROPERTIES OUTPUT_NAME rxlean_forge_wasm)
else()
    set_target_properties(rxlean_forge_lib PROPERTIES OUTPUT_NAME rxlean_forge)
endif()
target_include_directories(rxlean_forge_lib PUBLIC
    $<TARGET_PROPERTY:rxvm_single_core,INTERFACE_INCLUDE_DIRECTORIES>
    "${CREXX_SOURCE}/interpreter/jit")
target_compile_definitions(rxlean_forge_lib PUBLIC
    $<TARGET_PROPERTY:rxvm_single_core,INTERFACE_COMPILE_DEFINITIONS>
    CREXX_VM_FORGE_RUNTIME=1)
if(_single_platform_libs)
    target_link_libraries(rxlean_forge_lib PUBLIC ${_single_platform_libs})
endif()
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(rxlean_forge_lib PRIVATE
        $<$<OR:$<CONFIG:MinSizeRel>,$<CONFIG:Release>>:-ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables>
        $<$<AND:$<CONFIG:MinSizeRel>,$<C_COMPILER_ID:Clang,AppleClang>>:-Oz>)
endif()
if(EMSCRIPTEN)
    target_compile_definitions(rxlean_forge_lib PRIVATE _POSIX_C_SOURCE=200809L)
endif()

if(CREXX_BUILD_COMPILER)
    include("${CMAKE_CURRENT_LIST_DIR}/compiler.cmake")
endif()

add_executable(rxlean "${CREXX_SOURCE}/interpreter/rxvmmain.c")
target_link_libraries(rxlean PRIVATE rxvm_single_core ${CMAKE_DL_LIBS} m)

add_executable(rxbvm_single "${CREXX_SOURCE}/interpreter/rxvmmain.c")
target_link_libraries(rxbvm_single PRIVATE rxvm_single_core ${CMAKE_DL_LIBS} m)

foreach(_lean_exe IN ITEMS rxlean rxbvm_single)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${_lean_exe} PRIVATE
            $<$<CONFIG:MinSizeRel>:-ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables>
            $<$<AND:$<CONFIG:MinSizeRel>,$<C_COMPILER_ID:Clang,AppleClang>>:-Oz>)
        if(APPLE)
            target_link_options(${_lean_exe} PRIVATE $<$<CONFIG:MinSizeRel>:-Wl,-dead_strip>)
        elseif(EMSCRIPTEN)
            target_link_options(${_lean_exe} PRIVATE $<$<CONFIG:MinSizeRel>:-Oz -Wl,--gc-sections>)
        else()
            target_link_options(${_lean_exe} PRIVATE $<$<CONFIG:MinSizeRel>:-Wl,--gc-sections>)
        endif()
    endif()
endforeach()

include(CTest)
set(CREXX_PARSE_CURSOR_FIXTURE "" CACHE FILEPATH "Core-only native PARSE cursor smoke bytecode")
if(BUILD_TESTING AND CREXX_PARSE_CURSOR_FIXTURE)
    add_test(NAME single_vm_parse_cursor COMMAND rxbvm_single --no-autoload "${CREXX_PARSE_CURSOR_FIXTURE}")
    set_tests_properties(single_vm_parse_cursor PROPERTIES
        PASS_REGULAR_EXPRESSION "PARSE_CURSOR_CORE_PASS" TIMEOUT 90)
endif()
set(CREXX_CLASSIC_PROVIDER_FIXTURE "" CACHE FILEPATH "Linked canonical Classic/G provider smoke bytecode")
if(BUILD_TESTING AND CREXX_VM_CLASSIC_PROVIDERS AND CREXX_CLASSIC_PROVIDER_FIXTURE)
    add_test(NAME single_vm_classic_providers COMMAND rxbvm_single ${CREXX_CLASSIC_PROVIDER_FIXTURE})
    set_tests_properties(single_vm_classic_providers PROPERTIES
        PASS_REGULAR_EXPRESSION "NATIVE CLASSIC PROVIDERS PASS")
endif()
set(CREXX_BROWSER_FIXTURE "" CACHE FILEPATH "Prepared standalone llcbrowser.rxbin image")
if(BUILD_TESTING AND CREXX_VM_CLASSIC_FULL_PROVIDERS AND CREXX_BROWSER_FIXTURE)
    add_executable(test_single_browser test_browser.c)
    target_link_libraries(test_single_browser PRIVATE rxvm_single_embed ${CMAKE_DL_LIBS} m)
    add_test(NAME single_vm_browser_entry COMMAND test_single_browser "${CREXX_BROWSER_FIXTURE}")
    set_tests_properties(single_vm_browser_entry PROPERTIES
        PASS_REGULAR_EXPRESSION "BROWSER EMBEDDING PASS" TIMEOUT 180)
endif()
if(BUILD_TESTING)
    add_executable(test_single_state test_state.c)
    target_link_libraries(test_single_state PRIVATE rxvm_single_core ${CMAKE_DL_LIBS} m)
    add_test(NAME single_vm_state COMMAND test_single_state)
    add_executable(test_single_embed test_embed.c)
    target_link_libraries(test_single_embed PRIVATE rxvm_single_embed ${CMAKE_DL_LIBS} m)
    set(CREXX_EMBEDDING_FIXTURE "" CACHE FILEPATH "Compiled embedding.crexx bytecode")
    if(CREXX_EMBEDDING_FIXTURE)
        add_test(NAME single_vm_embedding COMMAND test_single_embed "${CREXX_EMBEDDING_FIXTURE}")
    endif()
endif()
set(CREXX_REFERENCE_VM "" CACHE FILEPATH "Normal switch VM for comparison")
set(CREXX_RXAS "" CACHE FILEPATH "Native RXAS for test fixtures")
if(BUILD_TESTING AND CREXX_REFERENCE_VM AND CREXX_RXAS)
    add_test(NAME single_vm_parity COMMAND "${CMAKE_COMMAND}"
        "-DVM=$<TARGET_FILE:rxbvm_single>" "-DREFERENCE=${CREXX_REFERENCE_VM}"
        "-DRXAS=${CREXX_RXAS}" "-DSOURCE=${CREXX_SOURCE}"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/tests" -P "${CMAKE_CURRENT_SOURCE_DIR}/TestVM.cmake")
    set_tests_properties(single_vm_parity PROPERTIES RUN_SERIAL TRUE TIMEOUT 180)
endif()

# This explicit target also allows isolated Debug/sanitizer timing before a
# larger compiler test is registered in a broad CTest schedule.
set(CREXX_REFERENCE_COMPILER "" CACHE FILEPATH "Normal pinned compiler for parity")
if(BUILD_TESTING AND CREXX_BUILD_COMPILER AND CREXX_REFERENCE_COMPILER)
    add_custom_target(check_single_rxc
        COMMAND "${CMAKE_COMMAND}" "-DCOMPILER=$<TARGET_FILE:rxc_single>"
        "-DREFERENCE=${CREXX_REFERENCE_COMPILER}" "-DRXAS=${CREXX_HOST_BUILD}/bin/rxas"
        "-DVM=$<TARGET_FILE:rxbvm_single>" "-DLIBDIR=${CREXX_HOST_BUILD}/bin"
        "-DSOURCE=${CREXX_SOURCE}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/compiler-tests"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/TestCompiler.cmake"
        DEPENDS rxc_single rxbvm_single VERBATIM)
endif()
