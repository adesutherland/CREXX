cmake_minimum_required(VERSION 3.24)
project(crexx_ui_web_vm C)
if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "Configure with the Emscripten toolchain (emcmake cmake)")
endif()

get_filename_component(CREXX_SOURCE "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(CREXX_HOST_BUILD_DIR "" CACHE PATH
        "Optional host cREXX build directory (supplies generated/ headers, rxas/rxforge, and staging bin/)")
if(CREXX_HOST_BUILD_DIR AND NOT CREXX_GENERATED_DIR)
    set(CREXX_GENERATED_DIR "${CREXX_HOST_BUILD_DIR}/generated" CACHE PATH
            "Generated headers from a normal cREXX build" FORCE)
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
option(CREXX_VM_CAP_CLOCK "Include TIME, MTIME and XTIME clock services" ON)
option(CREXX_WASM_BUILD_TESTING "Register Node.js / WebAssembly qualification CTests" ON)
option(CREXX_WASM_REQUIRE_FORGE "Require all Forge and driver convergence cases" OFF)

# Emscripten's strict C headers gate timezone and realpath on XSI visibility.
add_compile_definitions(_XOPEN_SOURCE=700)

# Keep single-threaded's host-executable CTests disabled under Emscripten cross-compilation.
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CREXX_BUILD_COMPILER OFF CACHE BOOL "" FORCE)
set(CREXX_VM_CLASSIC_PROVIDERS OFF CACHE BOOL "" FORCE)
set(CREXX_VM_CLASSIC_FULL_PROVIDERS OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../single-threaded" crexx-vm EXCLUDE_FROM_ALL)

# 1. Browser UI Worker VM (Asyncify stdin stream + embedded rxvml API, unified onto librxlean.a).
add_executable(crexx_ui_vm ui_vm.c streams.c)
target_link_libraries(crexx_ui_vm PRIVATE rxlean_lib)
set_target_properties(crexx_ui_vm PROPERTIES SUFFIX ".mjs")
target_compile_options(crexx_ui_vm PRIVATE
        $<$<OR:$<CONFIG:MinSizeRel>,$<CONFIG:Release>>:-Oz -ffunction-sections -fdata-sections>
        $<$<CONFIG:MinSizeRel>:-flto>)
target_link_options(crexx_ui_vm PRIVATE --no-entry
        $<$<OR:$<CONFIG:MinSizeRel>,$<CONFIG:Release>>:-Oz -Wl,--gc-sections>
        $<$<CONFIG:MinSizeRel>:-flto>
        -sASYNCIFY=1 -sASYNCIFY_STACK_SIZE=1048576 -sSTACK_SIZE=1048576
        -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=67108864
        -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=worker,node
        "-sEXPORTED_FUNCTIONS=['_ui_vm_create','_ui_vm_destroy','_ui_vm_load','_ui_vm_run','_ui_vm_program_rc','_ui_vm_error','_malloc','_free']"
        "-sEXPORTED_RUNTIME_METHODS=['ccall','HEAPU8','HEAPU32']"
        -Wl,--wrap=__wasi_fd_read,--wrap=__wasi_fd_write)

# 2. rxwasm (4a): Compact (<400 KiB .wasm) dynamic WebAssembly VM CLI built on rxlean
#    (UTF8=ON, INT64=ON, 64-bit WASM i64 mc_dec64, graceful capability degradation).
add_executable(rxwasm "${CREXX_SOURCE}/interpreter/rxvmmain.c")
target_compile_definitions(rxwasm PRIVATE _POSIX_C_SOURCE=200809L)
target_link_libraries(rxwasm PRIVATE rxlean_lib m)
set_target_properties(rxwasm PROPERTIES SUFFIX ".js")
target_compile_options(rxwasm PRIVATE
        $<$<OR:$<CONFIG:MinSizeRel>,$<CONFIG:Release>>:-Oz -ffunction-sections -fdata-sections>
        $<$<CONFIG:MinSizeRel>:-flto>)
target_link_options(rxwasm PRIVATE
        $<$<OR:$<CONFIG:MinSizeRel>,$<CONFIG:Release>>:-Oz -Wl,--gc-sections -sMALLOC=emmalloc>
        $<$<CONFIG:MinSizeRel>:-flto>
        -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1048576
        -sEXIT_RUNTIME=1 -sNODERAWFS=1 -sENVIRONMENT=node)

# 3. librxlean_forge_wasm.a (4b): Prebuilt WebAssembly AOT runtime archive for rxforge --target=wasm32.
set(_crexx_wasm_forge_archive "${CMAKE_CURRENT_BINARY_DIR}/librxlean_forge_wasm.a")
# Homebrew's wrapper selects a compatible Python. Only use a wrapper from
# the configured toolchain's keg, even when another emcc is first on PATH.
set(CREXX_WASM_LINK_COMPILER "" CACHE FILEPATH
        "Override the Emscripten launcher used by rxforge and WebAssembly link tests")
if(NOT CREXX_WASM_LINK_COMPILER)
    set(CREXX_WASM_LINK_COMPILER "${CMAKE_C_COMPILER}")
    file(REAL_PATH "${CMAKE_C_COMPILER}" _emcc_real)
    if(_emcc_real MATCHES "^(.+)/Cellar/emscripten/([^/]+)/libexec/emcc$")
        set(_brew_emcc "${CMAKE_MATCH_1}/bin/emcc")
        set(_keg_emcc "${CMAKE_MATCH_1}/Cellar/emscripten/${CMAKE_MATCH_2}/bin/emcc")
        if(EXISTS "${_keg_emcc}")
            set(CREXX_WASM_LINK_COMPILER "${_keg_emcc}")
            if(EXISTS "${_brew_emcc}")
                file(REAL_PATH "${_brew_emcc}" _brew_real)
                if(_brew_real STREQUAL _keg_emcc)
                    set(CREXX_WASM_LINK_COMPILER "${_brew_emcc}")
                endif()
            endif()
        endif()
    endif()
endif()
# Build these archives only for the port. Inheriting the VM's single-thread
# definitions would turn RXPA registration constructors into unused functions.
set(_provider_dir "${CMAKE_CURRENT_BINARY_DIR}/providers/wasm32")
foreach(plugin IN ITEMS cstream fs)
    set(provider "rx${plugin}")
    add_library(${provider}_wasm STATIC "${CREXX_SOURCE}/lib/plugins/${plugin}/${provider}.c")
    target_compile_definitions(${provider}_wasm PRIVATE PLUGIN_ID=${provider} _POSIX_C_SOURCE=200809L)
    target_include_directories(${provider}_wasm PRIVATE
            "$<TARGET_PROPERTY:rxvm_single_core,INTERFACE_INCLUDE_DIRECTORIES>")
    target_compile_options(${provider}_wasm PRIVATE -ffunction-sections -fdata-sections -fno-lto)
    set_target_properties(${provider}_wasm PROPERTIES
            ARCHIVE_OUTPUT_DIRECTORY "${_provider_dir}" PREFIX "" OUTPUT_NAME "${provider}" SUFFIX ".a")
endforeach()

# Each staged file owns a build rule so deleting one never requires a reconfigure.
function(stage_forge_file source destination)
    get_filename_component(directory "${destination}" DIRECTORY)
    add_custom_command(OUTPUT "${destination}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${directory}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${source}" "${destination}"
            DEPENDS "${source}"
            VERBATIM)
    set(_forge_outputs ${_forge_outputs} "${destination}" PARENT_SCOPE)
endfunction()

set(_forge_outputs rxcstream_wasm rxfs_wasm)
stage_forge_file("$<TARGET_FILE:rxlean_forge_lib>" "${_crexx_wasm_forge_archive}")
if(CREXX_HOST_BUILD_DIR)
    set(_host_bin "${CREXX_HOST_BUILD_DIR}/bin")
    set(_launcher "${CMAKE_CURRENT_BINARY_DIR}/crexx_wasm_compiler")
    file(GENERATE OUTPUT "${_launcher}" CONTENT "${CREXX_WASM_LINK_COMPILER}\n")
    stage_forge_file("${_launcher}" "${_host_bin}/crexx_wasm_compiler")
    stage_forge_file("${_crexx_wasm_forge_archive}" "${_host_bin}/librxlean_forge_wasm.a")
    foreach(provider IN ITEMS rxcstream rxfs)
        stage_forge_file("$<TARGET_FILE:${provider}_wasm>" "${_host_bin}/providers/wasm32/${provider}.a")
    endforeach()
    add_custom_command(TARGET rxwasm POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_BINARY_DIR}/rxwasm.js"
                    "${CREXX_HOST_BUILD_DIR}/bin/rxwasm.js"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_BINARY_DIR}/rxwasm.wasm"
                    "${CREXX_HOST_BUILD_DIR}/bin/rxwasm.wasm"
            VERBATIM)
endif()
add_custom_target(rxlean_forge_wasm ALL DEPENDS ${_forge_outputs})

if(CREXX_WASM_BUILD_TESTING)
    enable_testing()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    find_program(CREXX_NODE_EXECUTABLE NAMES node HINTS /opt/homebrew/bin /usr/local/bin)
    if(CREXX_WASM_REQUIRE_FORGE AND
            (NOT CREXX_NODE_EXECUTABLE OR NOT CREXX_HOST_BUILD_DIR OR NOT CREXX_VM_CAP_CLOCK))
        message(FATAL_ERROR "Full Forge qualification requires Node, CREXX_HOST_BUILD_DIR and CLOCK=ON")
    endif()
    if(CREXX_NODE_EXECUTABLE AND CREXX_HOST_BUILD_DIR)
        set(_test_args)
        if(CREXX_VM_CAP_CLOCK)
            list(APPEND _test_args --clock-enabled)
        endif()
        if(CREXX_WASM_REQUIRE_FORGE)
            list(APPEND _test_args --require-forge)
        endif()
        add_test(NAME rxwasm_convergence
                COMMAND "${Python3_EXECUTABLE}" -B
                    "${CREXX_SOURCE}/interpreter/tests/test_rxwasm_convergence.py"
                    ${_test_args}
                    --node "${CREXX_NODE_EXECUTABLE}"
                    --emcc "${CREXX_WASM_LINK_COMPILER}"
                    --wasm-build-dir "${CMAKE_CURRENT_BINARY_DIR}"
                    --host-build-dir "${CREXX_HOST_BUILD_DIR}")
        set_tests_properties(rxwasm_convergence PROPERTIES
                LABELS "interpreter;rxwasm;rxlean;rxforge;wasm;decimal;regression"
                TIMEOUT 180)
    endif()
endif()
