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
option(CREXX_WASM_BUILD_TESTING "Register Node.js / WebAssembly qualification CTests" ON)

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

# 2. rxwasm (4a): Compact (<300 KB .wasm) dynamic WebAssembly VM CLI built on rxlean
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
if(CREXX_HOST_BUILD_DIR AND IS_DIRECTORY "${CREXX_HOST_BUILD_DIR}/bin")
    file(WRITE "${CREXX_HOST_BUILD_DIR}/bin/crexx_wasm_compiler" "${CREXX_WASM_LINK_COMPILER}\n")
    add_custom_command(
            OUTPUT "${_crexx_wasm_forge_archive}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    $<TARGET_FILE:rxlean_forge_lib> "${_crexx_wasm_forge_archive}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    $<TARGET_FILE:rxlean_forge_lib>
                    "${CREXX_HOST_BUILD_DIR}/bin/librxlean_forge_wasm.a"
            DEPENDS rxlean_forge_lib
            COMMENT "Publishing WebAssembly AOT runtime archive librxlean_forge_wasm.a ..."
            VERBATIM)
    add_custom_command(TARGET rxwasm POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_BINARY_DIR}/rxwasm.js"
                    "${CREXX_HOST_BUILD_DIR}/bin/rxwasm.js"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_BINARY_DIR}/rxwasm.wasm"
                    "${CREXX_HOST_BUILD_DIR}/bin/rxwasm.wasm"
            VERBATIM)
else()
    add_custom_command(
            OUTPUT "${_crexx_wasm_forge_archive}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    $<TARGET_FILE:rxlean_forge_lib> "${_crexx_wasm_forge_archive}"
            DEPENDS rxlean_forge_lib
            COMMENT "Publishing WebAssembly AOT runtime archive librxlean_forge_wasm.a ..."
            VERBATIM)
endif()
add_custom_target(rxlean_forge_wasm ALL DEPENDS "${_crexx_wasm_forge_archive}")

if(CREXX_WASM_BUILD_TESTING)
    enable_testing()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    find_program(CREXX_NODE_EXECUTABLE NAMES node HINTS /opt/homebrew/bin /usr/local/bin)
    if(CREXX_NODE_EXECUTABLE AND CREXX_HOST_BUILD_DIR)
        set(_clock_args)
        if(CREXX_VM_CAP_CLOCK)
            set(_clock_args --clock-enabled)
        endif()
        add_test(NAME rxwasm_convergence
                COMMAND "${Python3_EXECUTABLE}" -B
                    "${CREXX_SOURCE}/interpreter/tests/test_rxwasm_convergence.py"
                    ${_clock_args}
                    --node "${CREXX_NODE_EXECUTABLE}"
                    --emcc "${CREXX_WASM_LINK_COMPILER}"
                    --wasm-build-dir "${CMAKE_CURRENT_BINARY_DIR}"
                    --host-build-dir "${CREXX_HOST_BUILD_DIR}")
        set_tests_properties(rxwasm_convergence PROPERTIES
                LABELS "interpreter;rxwasm;rxlean;rxforge;wasm;decimal;regression"
                TIMEOUT 180)
    endif()
endif()
