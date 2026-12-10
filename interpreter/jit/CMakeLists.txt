enable_language(CXX)

# Let CMake deduplicate LLVM archives when generating the Apple link command.
if(APPLE AND POLICY CMP0156)
    cmake_policy(SET CMP0156 NEW)
endif()

# The global generated directory contains a text file named "VERSION", which
# shadows the C++ standard header <version> on case-insensitive filesystems.
get_directory_property(_rxvm_jit_orc_includes INCLUDE_DIRECTORIES)
if(_rxvm_jit_orc_includes)
    list(REMOVE_ITEM _rxvm_jit_orc_includes "${CMAKE_BINARY_DIR}/generated")
    set_directory_properties(PROPERTIES INCLUDE_DIRECTORIES "${_rxvm_jit_orc_includes}")
endif()

add_library(rxvm_jit_orc MODULE rxvm_jit_orc.cc)
set_target_properties(rxvm_jit_orc PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
target_compile_definitions(rxvm_jit_orc PRIVATE CREXX_RXVM_JIT_ADJACENT_BACKEND=1)
set(_rxvm_jit_orc_san_flags
    "${CMAKE_CXX_FLAGS} ${CMAKE_C_FLAGS} ${CMAKE_MODULE_LINKER_FLAGS} ${CMAKE_SHARED_LINKER_FLAGS}")
if(CMAKE_BUILD_TYPE)
    string(TOUPPER "${CMAKE_BUILD_TYPE}" _rxvm_jit_orc_btype)
    string(APPEND _rxvm_jit_orc_san_flags
        " ${CMAKE_CXX_FLAGS_${_rxvm_jit_orc_btype}}"
        " ${CMAKE_C_FLAGS_${_rxvm_jit_orc_btype}}"
        " ${CMAKE_MODULE_LINKER_FLAGS_${_rxvm_jit_orc_btype}}"
        " ${CMAKE_SHARED_LINKER_FLAGS_${_rxvm_jit_orc_btype}}")
endif()
set(_rxvm_jit_orc_host_asan OFF)
if(CREXX_QA_AUDIT_NATIVE_SOURCES OR _rxvm_jit_orc_san_flags MATCHES "-fsanitize=address")
    set(_rxvm_jit_orc_host_asan ON)
    # System LLVM archives/shared libraries are built without ASan container
    # annotations, while rxvm_jit_orc passes std::vector-backed PassManager
    # pipelines across the LLVM C++ boundary. Disable only libc++ unused-capacity
    # container annotations on rxvm_jit_orc while keeping full -fsanitize=address.
    target_compile_definitions(rxvm_jit_orc PRIVATE
        RXVM_JIT_HOST_ASAN=1
        __SANITIZER_DISABLE_CONTAINER_OVERFLOW__=1)

    # Probe a tiny host C object compiled with CMAKE_C_COMPILER -fsanitize=address so
    # native rxforge object emission preserves the exact host ASan runtime ABI guard
    # (e.g. ___asan_version_mismatch_check_apple_clang_* on AppleClang,
    # __asan_version_mismatch_check_v8 on Linux) and global registration convention.
    set(_rxvm_jit_probe_dir "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/CMakeTmp/asan_abi_probe")
    file(REMOVE_RECURSE "${_rxvm_jit_probe_dir}")
    file(MAKE_DIRECTORY "${_rxvm_jit_probe_dir}")
    set(_rxvm_jit_probe_c "${_rxvm_jit_probe_dir}/probe.c")
    set(_rxvm_jit_probe_o "${_rxvm_jit_probe_dir}/probe.o")
    file(WRITE "${_rxvm_jit_probe_c}"
        "int crexx_asan_probe_g = 1;\nint crexx_asan_probe_f(int *p) { return *p + crexx_asan_probe_g; }\n")
    set(_rxvm_jit_probe_cmd "${CMAKE_C_COMPILER}" -fsanitize=address -c "${_rxvm_jit_probe_c}" -o "${_rxvm_jit_probe_o}")
    if(APPLE AND CMAKE_OSX_ARCHITECTURES AND NOT CMAKE_OSX_ARCHITECTURES MATCHES ";")
        list(INSERT _rxvm_jit_probe_cmd 1 -arch "${CMAKE_OSX_ARCHITECTURES}")
    endif()
    execute_process(
        COMMAND ${_rxvm_jit_probe_cmd}
        RESULT_VARIABLE _rxvm_jit_probe_rc
        OUTPUT_QUIET ERROR_QUIET)
    set(_rxvm_jit_asan_ver_sym "")
    set(_rxvm_jit_asan_elf_globals 0)
    set(_rxvm_jit_asan_odr_ind 0)
    if(_rxvm_jit_probe_rc EQUAL 0 AND EXISTS "${_rxvm_jit_probe_o}")
        set(_rxvm_jit_nm_tool "${CMAKE_NM}")
        if(NOT _rxvm_jit_nm_tool)
            find_program(_rxvm_jit_nm_tool nm)
        endif()
        if(_rxvm_jit_nm_tool)
            execute_process(
                COMMAND "${_rxvm_jit_nm_tool}" -a "${_rxvm_jit_probe_o}"
                RESULT_VARIABLE _rxvm_jit_nm_rc
                OUTPUT_VARIABLE _rxvm_jit_nm_out
                ERROR_QUIET)
            if(_rxvm_jit_nm_rc EQUAL 0)
                if(_rxvm_jit_nm_out MATCHES "(__asan_version_mismatch_check[A-Za-z0-9_]*)")
                    set(_rxvm_jit_asan_ver_sym "${CMAKE_MATCH_1}")
                endif()
                if(_rxvm_jit_nm_out MATCHES "__asan_register_elf_globals")
                    set(_rxvm_jit_asan_elf_globals 1)
                endif()
                if(_rxvm_jit_nm_out MATCHES "__odr_asan_gen_")
                    set(_rxvm_jit_asan_odr_ind 1)
                endif()
            endif()
        endif()
    endif()
    file(REMOVE_RECURSE "${_rxvm_jit_probe_dir}")

    target_compile_definitions(rxvm_jit_orc PRIVATE
        RXVM_JIT_HOST_ASAN_VERSION_SYMBOL="${_rxvm_jit_asan_ver_sym}"
        RXVM_JIT_HOST_ASAN_ELF_GLOBALS=${_rxvm_jit_asan_elf_globals}
        RXVM_JIT_HOST_ASAN_ODR_INDICATOR=${_rxvm_jit_asan_odr_ind})
    if(CMAKE_C_COMPILER_ID MATCHES "^(Clang|AppleClang)$")
        target_compile_definitions(rxvm_jit_orc PRIVATE
            RXVM_JIT_HOST_ASAN_IR_CC="${CMAKE_C_COMPILER}")
        if(APPLE AND CMAKE_OSX_ARCHITECTURES AND NOT CMAKE_OSX_ARCHITECTURES MATCHES ";")
            target_compile_definitions(rxvm_jit_orc PRIVATE
                RXVM_JIT_HOST_ASAN_OSX_ARCH="${CMAKE_OSX_ARCHITECTURES}")
        endif()
    endif()
    message(STATUS
        "cREXX RXForge host ASan ABI: guard='${_rxvm_jit_asan_ver_sym}', compiler='${CMAKE_C_COMPILER_ID}'")
endif()
target_compile_features(rxvm_jit_orc PRIVATE cxx_std_17)
target_include_directories(rxvm_jit_orc PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(rxvm_jit_orc SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})

option(CREXX_JIT_STATIC_LLVM
        "Prefer static LLVM component archives for rxvm_jit_orc so portable builds need no external libLLVM"
        ON)

set(_rxvm_jit_use_static_llvm OFF)
if(CREXX_JIT_STATIC_LLVM AND TARGET LLVMOrcJIT)
    get_target_property(_orc_type LLVMOrcJIT TYPE)
    if(_orc_type STREQUAL "STATIC_LIBRARY")
        set(_orc_loc "")
        foreach(_prop IN ITEMS IMPORTED_LOCATION IMPORTED_LOCATION_RELEASE IMPORTED_LOCATION_RELWITHDEBINFO IMPORTED_LOCATION_NOCONFIG IMPORTED_LOCATION_DEBUG)
            get_target_property(_cand LLVMOrcJIT ${_prop})
            if(_cand AND EXISTS "${_cand}")
                set(_orc_loc "${_cand}")
                break()
            endif()
        endforeach()
        if(_orc_loc)
            set(_rxvm_jit_use_static_llvm ON)
        endif()
    endif()
endif()

set(_rxvm_jit_orc_components orcjit native passes object instrumentation)
set(_rxvm_jit_has_wasm32 OFF)
if("WebAssembly" IN_LIST LLVM_TARGETS_TO_BUILD)
    list(APPEND _rxvm_jit_orc_components WebAssembly)
    target_compile_definitions(rxvm_jit_orc PRIVATE CREXX_LLVM_HAS_WASM32=1)
    set(_rxvm_jit_has_wasm32 ON)
endif()
set(CREXX_LLVM_HAS_WASM32 "${_rxvm_jit_has_wasm32}"
    CACHE INTERNAL "Whether rxvm_jit_orc includes LLVM WebAssembly target codegen" FORCE)

if(_rxvm_jit_use_static_llvm)
    # Official LLVM Windows MSVC prebuilts can embed the release builder's absolute
    # Visual Studio DIA SDK path for diaguids.lib; normalize missing paths to bare diaguids.lib.
    if(MSVC AND TARGET LLVMDebugInfoPDB)
        get_target_property(_llvm_pdb_iface LLVMDebugInfoPDB INTERFACE_LINK_LIBRARIES)
        if(_llvm_pdb_iface)
            set(_llvm_pdb_fixed)
            foreach(_dep IN LISTS _llvm_pdb_iface)
                if(_dep MATCHES "[/\\\\]diaguids\\.lib$" AND NOT EXISTS "${_dep}")
                    list(APPEND _llvm_pdb_fixed "diaguids.lib")
                else()
                    list(APPEND _llvm_pdb_fixed "${_dep}")
                endif()
            endforeach()
            set_target_properties(LLVMDebugInfoPDB PROPERTIES INTERFACE_LINK_LIBRARIES "${_llvm_pdb_fixed}")
        endif()
    endif()
    # Prefer static zstd when LLVMSupport's imported interface pulls in shared Homebrew/ports zstd,
    # and drop unreferenced optional solver dylibs (such as libz3) via dead_strip_dylibs / as-needed.
    if(TARGET LLVMSupport AND TARGET zstd::libzstd_static)
        get_target_property(_llvm_sup_iface LLVMSupport INTERFACE_LINK_LIBRARIES)
        if(_llvm_sup_iface)
            string(REPLACE "zstd::libzstd_shared" "zstd::libzstd_static" _llvm_sup_iface "${_llvm_sup_iface}")
            set_target_properties(LLVMSupport PROPERTIES INTERFACE_LINK_LIBRARIES "${_llvm_sup_iface}")
        endif()
    endif()
    llvm_map_components_to_libnames(_rxvm_jit_orc_llvm_libs ${_rxvm_jit_orc_components})
    target_link_libraries(rxvm_jit_orc PRIVATE ${_rxvm_jit_orc_llvm_libs})
    if(APPLE)
        target_link_options(rxvm_jit_orc PRIVATE -Wl,-dead_strip -Wl,-dead_strip_dylibs)
        if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
            add_custom_command(TARGET rxvm_jit_orc POST_BUILD
                    COMMAND strip -x "$<TARGET_FILE:rxvm_jit_orc>"
                    VERBATIM)
        endif()
    elseif(UNIX)
        target_compile_options(rxvm_jit_orc PRIVATE -ffunction-sections -fdata-sections)
        target_link_options(rxvm_jit_orc PRIVATE -Wl,--gc-sections -Wl,--as-needed -Wl,-Bsymbolic-functions)
        if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
            add_custom_command(TARGET rxvm_jit_orc POST_BUILD
                    COMMAND "${CMAKE_STRIP}" --strip-unneeded "$<TARGET_FILE:rxvm_jit_orc>"
                    VERBATIM)
        endif()
    endif()
    message(STATUS "cREXX rxvm_jit_orc linking mode: static LLVM components (self-contained, wasm32=${_rxvm_jit_has_wasm32})")
elseif(TARGET LLVM)
    target_link_libraries(rxvm_jit_orc PRIVATE LLVM)
    message(STATUS "cREXX rxvm_jit_orc linking mode: shared libLLVM (wasm32=${_rxvm_jit_has_wasm32})")
else()
    llvm_map_components_to_libnames(_rxvm_jit_orc_llvm_libs ${_rxvm_jit_orc_components})
    target_link_libraries(rxvm_jit_orc PRIVATE ${_rxvm_jit_orc_llvm_libs})
    message(STATUS "cREXX rxvm_jit_orc linking mode: mapped LLVM components (wasm32=${_rxvm_jit_has_wasm32})")
endif()

crexx_install_targets(rxvm_jit_orc)
