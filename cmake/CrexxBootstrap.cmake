include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/CrexxRxasCatalog.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/CrexxBootstrapManifest.cmake")

set(CREXX_BOOTSTRAP_DIR "" CACHE PATH "Relocated prefix of a cREXX bootstrap component")
set(CREXX_RXBIN_HOST "" CACHE PATH "Extracted core VM, native and bootstrap packages for the B/L RXBIN build")
set(CREXX_DISTRIBUTION_ROOT "" CACHE PATH "Extracted B/L, C and G packages for the remaining product targets")
if(CREXX_DISTRIBUTION_ROOT)
    if(CREXX_RXBIN_HOST OR CREXX_LEVEL_PACKAGE OR CREXX_BOOTSTRAP_DIR OR CREXX_PORTABLE_BUNDLE OR BUILD_TESTING)
        message(FATAL_ERROR "Use a fresh distribution build with BUILD_TESTING=OFF")
    endif()
    cmake_path(ABSOLUTE_PATH CREXX_DISTRIBUTION_ROOT NORMALIZE)
    include("${CMAKE_CURRENT_LIST_DIR}/CrexxDistributionImages.cmake")
endif()
set(CREXX_CORE_NATIVE_TOOLS rxpa-contract crexx-import-image llrxascataloggen)

# These are host producers, separate from the product's own targets even in
# a native build. Keep one list for the stage, install and import contracts.
set(CREXX_BOOTSTRAP_TOOLS
    rxc rxc-boot rxc-b rxc-g rxc-c rxas rxas-boot rxlink rxdas rxcpack rxbvm rxvme rxbvme rxforge
    rxlang rxpp llrxascataloggen
    crexx-import-image rxpa-contract crexx-provider-package crexx-contract)
if(CREXX_THREADED_VM_SUPPORTED)
    list(APPEND CREXX_BOOTSTRAP_TOOLS rxtvm)
endif()
if(CREXX_DISTRIBUTION_ROOT)
    # These native generators belong to the seed build.
    list(REMOVE_ITEM CREXX_CORE_NATIVE_TOOLS llrxascataloggen)
    list(REMOVE_ITEM CREXX_BOOTSTRAP_TOOLS llrxascataloggen rxc-boot rxas-boot)
endif()

if(CREXX_RXBIN_HOST)
    if(CREXX_BOOTSTRAP_DIR OR CREXX_PORTABLE_BUNDLE)
        message(FATAL_ERROR "The B/L RXBIN build needs its own build directory and one set of host packages")
    endif()
    cmake_path(ABSOLUTE_PATH CREXX_RXBIN_HOST NORMALIZE)
    foreach(_file IN ITEMS bin/rxfs.rxplugin bootstrap/bin/library-boot.rxbin)
        if(NOT EXISTS "${CREXX_RXBIN_HOST}/${_file}")
            message(FATAL_ERROR "Missing RXBIN host input: ${CREXX_RXBIN_HOST}/${_file}")
        endif()
    endforeach()
    set(_host_tools rxbvm rxc-boot rxas-boot ${CREXX_CORE_NATIVE_TOOLS})
    if(CREXX_THREADED_VM_SUPPORTED)
        list(APPEND _host_tools rxtvm)
    endif()
    foreach(_tool IN LISTS _host_tools)
        set(_prefix "${CREXX_RXBIN_HOST}")
        if(_tool MATCHES "-boot$")
            string(APPEND _prefix "/bootstrap")
        endif()
        set(_path "${_prefix}/bin/${_tool}${CMAKE_EXECUTABLE_SUFFIX}")
        if(NOT EXISTS "${_path}")
            message(FATAL_ERROR "Missing RXBIN host tool: ${_path}")
        endif()
        add_executable(crexx-host-${_tool} IMPORTED GLOBAL)
        set_target_properties(crexx-host-${_tool} PROPERTIES IMPORTED_LOCATION "${_path}")
    endforeach()
    add_library(crexx-host-fs MODULE IMPORTED GLOBAL)
    set_target_properties(crexx-host-fs PROPERTIES IMPORTED_LOCATION "${CREXX_RXBIN_HOST}/bin/rxfs.rxplugin")

    # Commands use these images directly through the packaged VM. The normal
    # product build still creates its native launchers from the same images.
    set(_rxbin_rxlink "${CMAKE_BINARY_DIR}/langtools/rxlink/llrxlink-linked.rxbin")
    set(_rxbin_rxas "${CMAKE_BINARY_DIR}/langtools/rxas/llrxas-linked.rxbin")
    set(_rxbin_rxc "${CMAKE_BINARY_DIR}/langtools/stage1-levelb/rxc-linked.rxbin")
    set(_rxbin_rxc-b "${CMAKE_BINARY_DIR}/langtools/stage1-levelb/rxc-b-linked.rxbin")
    set(_rxbin_rxlang "${CMAKE_BINARY_DIR}/langtools/bootstrap/L2/rxlang-linked.rxbin")
    set(_rxbin_target_rxlink llrxlink_bytecode)
    set(_rxbin_target_rxas llrxas_bytecode)
    set(_rxbin_target_rxc rxc_bytecode)
    set(_rxbin_target_rxc-b rxc_b_bytecode)
    set(_rxbin_target_rxlang rxlang_bootstrap)
endif()

set(_crexx_jit_file "bin/${CMAKE_SHARED_MODULE_PREFIX}rxvm_jit_orc${CMAKE_SHARED_MODULE_SUFFIX}")
set(_crexx_runtime library.rxbin rxcexits.rxbin maclib.rexx macsys.rexx mathlib.rexx syslib.rexx)

function(_crexx_bootstrap_inventory jit)
    get_property(_fingerprint GLOBAL PROPERTY CREXX_RXAS_CATALOG_FINGERPRINT)
    set(_rxbin_header "${CMAKE_SOURCE_DIR}/binutils/include/rxbin.h")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_rxbin_header}")
    file(STRINGS "${_rxbin_header}" _version REGEX "^#define BIN_VERSION ")
    if(NOT _version MATCHES "^#define BIN_VERSION \"([0-9]+)\"$")
        message(FATAL_ERROR "Cannot determine RXBIN format from ${_rxbin_header}")
    endif()
    set(_rxbin "${CMAKE_MATCH_1}")
    math(EXPR _bits "${CMAKE_SIZEOF_VOID_P} * 8")
    set(_abi "${CMAKE_C_COMPILER_ABI}-${CMAKE_LIBRARY_ARCHITECTURE}-${CMAKE_C_BYTE_ORDER}")
    if(APPLE)
        set(_archs "${CMAKE_HOST_SYSTEM_PROCESSOR}")
        if(CMAKE_OSX_ARCHITECTURES)
            string(REPLACE ";" "," _archs "${CMAKE_OSX_ARCHITECTURES}")
        endif()
        set(_abi "MachO-${CMAKE_C_BYTE_ORDER}-${_archs}")
    elseif(WIN32)
        set(_abi "PE-${CMAKE_C_COMPILER_ID}-${CMAKE_C_BYTE_ORDER}")
    endif()
    set(_bootstrap_header
        "FORMAT=1" "CREXX_VERSION_CORE=${CREXX_VERSION_CORE}"
        "HOST_OS=${CMAKE_HOST_SYSTEM_NAME}" "HOST_ARCH=${CMAKE_HOST_SYSTEM_PROCESSOR}"
        "HOST_POINTER_BITS=${_bits}" "HOST_ABI=${_abi}" "RXBIN=${_rxbin}"
        "CREXX_RXAS_CATALOG_FINGERPRINT=${_fingerprint}" "JIT=${jit}" PARENT_SCOPE)
    # Both build controllers run on the host VM and hash their inputs.
    # Explicit unlinked linker execution also needs the host filesystem provider.
    set(_paths "bin/providers/rx_hash.rxplugin" "bin/rxfs.rxplugin")
    foreach(_tool IN LISTS CREXX_BOOTSTRAP_TOOLS)
        list(APPEND _paths "bin/${_tool}${CMAKE_EXECUTABLE_SUFFIX}")
    endforeach()
    foreach(_file IN LISTS _crexx_runtime)
        list(APPEND _paths "bin/${_file}")
    endforeach()
    foreach(_catalog IN LISTS CREXX_MESSAGE_CATALOGS)
        get_filename_component(_name "${_catalog}" NAME)
        list(APPEND _paths "bin/messages/${_name}")
    endforeach()
    if(jit)
        list(APPEND _paths "${_crexx_jit_file}")
    endif()
    set(_bootstrap_files "${_paths}" PARENT_SCOPE)
endfunction()

if(CREXX_BOOTSTRAP_DIR)
    cmake_path(ABSOLUTE_PATH CREXX_BOOTSTRAP_DIR NORMALIZE)
    set(_host_jit OFF)
    if(EXISTS "${CREXX_BOOTSTRAP_DIR}/${_crexx_jit_file}")
        set(_host_jit ON)
    endif()
    # A QA seed may omit the downstream tools. Keep the installed component
    # contract unchanged and calculate the expected subset locally.
    set(_full_tools "${CREXX_BOOTSTRAP_TOOLS}")
    set(_full_runtime "${_crexx_runtime}")
    file(STRINGS "${CREXX_BOOTSTRAP_DIR}/bootstrap.manifest" _format LIMIT_COUNT 1)
    if(_format STREQUAL "FORMAT=5" AND CREXX_QA_RXVM_ONLY)
        set(CREXX_BOOTSTRAP_TOOLS rxbvm rxas rxdas rxpa-contract)
        set(_crexx_runtime library.rxbin rxcexits.rxbin parse_cursor_core.rxbin)
    elseif(_format MATCHES "^FORMAT=[234]$")
        # The promoted Classic compiler is built from Rexx after the B/L
        # toolchain. Only a complete product host supplies it.
        list(REMOVE_ITEM CREXX_BOOTSTRAP_TOOLS rxc-g rxc-c rxpp rxvme rxbvme)
        list(REMOVE_ITEM _crexx_runtime maclib.rexx macsys.rexx mathlib.rexx syslib.rexx)
        if(_format MATCHES "^FORMAT=[34]$")
            # FORMAT=4 supplies the Stage-1 toolchain without stale product
            # library.rxbin/rxcexits.rxbin when rebuilding product libraries.
            set(_crexx_runtime "")
        endif()
        if(_format STREQUAL "FORMAT=3")
            list(REMOVE_ITEM CREXX_BOOTSTRAP_TOOLS rxc-b rxas rxlink rxdas rxlang crexx-contract)
        endif()
    else()
        set(_format "FORMAT=1")
    endif()
    _crexx_bootstrap_inventory("${_host_jit}")
    list(POP_FRONT _bootstrap_header)
    list(PREPEND _bootstrap_header "${_format}")
    if(MINGW)
        # Runtime DLLs vary by compiler and LLVM package. Inventory them
        # locally and require the entire resulting document to match.
        file(GLOB _dlls RELATIVE "${CREXX_BOOTSTRAP_DIR}" "${CREXX_BOOTSTRAP_DIR}/bin/*.dll")
        list(APPEND _bootstrap_files ${_dlls})
        list(REMOVE_DUPLICATES _bootstrap_files)
    endif()
    crexx_bootstrap_manifest("${CREXX_BOOTSTRAP_DIR}" validate "${_bootstrap_header}" "${_bootstrap_files}")
    foreach(_tool IN LISTS CREXX_BOOTSTRAP_TOOLS)
        set(_path "${CREXX_BOOTSTRAP_DIR}/bin/${_tool}${CMAKE_EXECUTABLE_SUFFIX}")
        if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.29)
            if(NOT IS_EXECUTABLE "${_path}")
                message(FATAL_ERROR "CREXX_BOOTSTRAP_DIR: cannot execute ${_path}")
            endif()
        endif()
        add_executable(crexx-host-${_tool} IMPORTED GLOBAL)
        set_target_properties(crexx-host-${_tool} PROPERTIES IMPORTED_LOCATION "${_path}")
    endforeach()
    set(CREXX_BOOTSTRAP_TOOLS "${_full_tools}")
    set(_crexx_runtime "${_full_runtime}")
    add_library(crexx-host-fs MODULE IMPORTED GLOBAL)
    set_target_properties(crexx-host-fs PROPERTIES IMPORTED_LOCATION "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin")
    if(_host_jit)
        add_library(crexx-host-rxvm_jit_orc MODULE IMPORTED GLOBAL)
        set_target_properties(crexx-host-rxvm_jit_orc PROPERTIES
            IMPORTED_LOCATION "${CREXX_BOOTSTRAP_DIR}/${_crexx_jit_file}")
    endif()
endif()

function(crexx_install_bootstrap)
    if(CREXX_DISTRIBUTION_ROOT)
        return()
    endif()
    if(BUILD_TESTING AND TARGET sustained_vm_values_bin AND TARGET rxtvm)
        add_custom_target(qa-rxvm-inputs)
        add_dependencies(qa-rxvm-inputs library
            qa-driver-test_rxvm_dispatch_coverage qa-driver-test_rxvm_copy_cow_and_bytecopy
            qa-driver-test_rxlean_graceful_caps
            compiler_exit_bin test_rxvml_spans_bin test_context_output_bin test_initializer_lineage_bin
            test_persistent_worker_executor_bin sustained_vm_values_bin sustained_vm_providers_bin
            rxparse_cursor_core_artifact test_module_initializer_bins test_program_generation_control_bins
            test_reentrancy_bin run_tests_signal_delivery_linked run_tests_return_retirement)
        # Imported tools already belong to a validated bootstrap. Only a
        # source donor needs to stage a new host for the two ASan trees.
        if(NOT CREXX_BOOTSTRAP_DIR)
            add_dependencies(qa-rxvm-inputs ${CREXX_BOOTSTRAP_TOOLS} fs _hash)
            if(TARGET rxvm_jit_orc)
                add_dependencies(qa-rxvm-inputs rxvm_jit_orc)
            endif()
        endif()
    endif()
    set(_targets ${CREXX_BOOTSTRAP_TOOLS} fs)
    set(_jit OFF)
    if(TARGET rxvm_jit_orc)
        if(CREXX_BOOTSTRAP_DIR AND NOT TARGET crexx-host-rxvm_jit_orc AND NOT CREXX_QA_RXVM_ONLY)
            message(FATAL_ERROR "CREXX_BOOTSTRAP_DIR: missing ${_crexx_jit_file} for rxforge")
        endif()
        set(_jit ON)
        list(APPEND _targets rxvm_jit_orc)
    endif()
    if(APPLE)
        set_target_properties(${_targets} PROPERTIES INSTALL_RPATH "@loader_path" BUILD_WITH_INSTALL_RPATH TRUE)
    elseif(UNIX)
        set_target_properties(${_targets} PROPERTIES INSTALL_RPATH "$ORIGIN")
    endif()
    install(TARGETS ${_targets}
        RUNTIME DESTINATION bin COMPONENT bootstrap EXCLUDE_FROM_ALL
        LIBRARY DESTINATION bin COMPONENT bootstrap EXCLUDE_FROM_ALL)
    install(TARGETS _hash
        RUNTIME DESTINATION bin/providers COMPONENT bootstrap EXCLUDE_FROM_ALL
        LIBRARY DESTINATION bin/providers COMPONENT bootstrap EXCLUDE_FROM_ALL)
    install(FILES ${CREXX_MESSAGE_CATALOGS} DESTINATION bin/messages COMPONENT bootstrap EXCLUDE_FROM_ALL)
    set(_runtime ${_crexx_runtime})
    list(TRANSFORM _runtime PREPEND "${CMAKE_BINARY_DIR}/bin/")
    install(FILES ${_runtime} DESTINATION bin COMPONENT bootstrap EXCLUDE_FROM_ALL)

    # Hash the installed files after any install-time stripping and RPATH edits.
    # Use the actual installation prefix including --prefix and DESTDIR.
    _crexx_bootstrap_inventory("${_jit}")
    set(_runtime_script "")
    if(MINGW)
        # Reuse the exact GNU runtime and LLVM inventories staged by the
        # provider helper and JIT. Never harvest unrelated files in bin/.
        get_property(_dlls TARGET crexx-provider-package PROPERTY LINK_DEPENDS)
        set(_jit_inventory "")
        if(_jit)
            set(_jit_inventory "${CMAKE_BINARY_DIR}/interpreter/jit/jit-runtime-$<CONFIG>.txt")
        endif()
        string(CONFIGURE [=[
            set(_dlls [[@_dlls@]])
            if(NOT "@_jit_inventory@" STREQUAL "")
                file(STRINGS [[@_jit_inventory@]] _jit_dlls)
                list(APPEND _dlls ${_jit_dlls})
            endif()
            foreach(_dll IN LISTS _dlls)
                get_filename_component(_name "${_dll}" NAME)
                file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/bin" TYPE FILE FILES "${_dll}")
                list(APPEND _bootstrap_files "bin/${_name}")
            endforeach()
        ]=] _runtime_script @ONLY)
    endif()
    string(CONFIGURE [=[
        include("@CMAKE_CURRENT_FUNCTION_LIST_DIR@/CrexxBootstrapManifest.cmake")
        set(_bootstrap_files [[@_bootstrap_files@]])
        @_runtime_script@
        list(REMOVE_DUPLICATES _bootstrap_files)
        crexx_bootstrap_manifest("$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}" install
            [[@_bootstrap_header@]] "${_bootstrap_files}")
    ]=] _install_script @ONLY)
    install(CODE "${_install_script}" COMPONENT bootstrap EXCLUDE_FROM_ALL)

    if(CREXX_PORTABLE_BUNDLE AND CMAKE_BUILD_TYPE STREQUAL "Debug" AND UNIX)
        # Only the handwritten dispatch tests need an assembler and disassembler.
        # Pack their verified linked images directly. No source compiler or
        # ordinary toolchain build participates in the VM-only job.
        include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/CrexxPackExecutable.cmake")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/vm-host")
        set(CREXX_FORGE_DEBUG_TOOLS OFF)
        set(CREXX_FORGE_LEVEL_L_TOOLS OFF)
        # The relocated filesystem provider also owns a declaration export
        # rule. Supply its native contract writer with the provider.
        add_custom_target(qa-vm-host DEPENDS rxbvm fs _hash rxpa-contract)
        foreach(_tool rxas rxdas)
            set(_launcher vm-host-${_tool})
            crexx_add_packed_executable(${_launcher} NO_GC_PROCS
                IMAGE "${CREXX_PORTABLE_BUNDLE}/langtools/${_tool}/ll${_tool}-linked.rxbin"
                STEM "${CMAKE_BINARY_DIR}/vm-host/${_tool}")
            set_target_properties(${_launcher} PROPERTIES OUTPUT_NAME "${_tool}"
                RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vm-host" EXCLUDE_FROM_ALL TRUE)
            configure_linker_for_static_lib(${_launcher} fs)
            target_link_libraries(${_launcher} rxvml rxpashim)
            add_dependencies(qa-vm-host ${_launcher})
        endforeach()
        install(TARGETS rxbvm fs rxpa-contract vm-host-rxas vm-host-rxdas
            RUNTIME DESTINATION bin COMPONENT vm-host EXCLUDE_FROM_ALL
            LIBRARY DESTINATION bin COMPONENT vm-host EXCLUDE_FROM_ALL)
        install(TARGETS _hash LIBRARY DESTINATION bin/providers COMPONENT vm-host EXCLUDE_FROM_ALL)
        install(FILES ${CREXX_MESSAGE_CATALOGS} DESTINATION bin/messages COMPONENT vm-host EXCLUDE_FROM_ALL)
        install(FILES "${CREXX_PORTABLE_BUNDLE}/bin/library.rxbin" "${CREXX_PORTABLE_BUNDLE}/bin/rxcexits.rxbin"
            "${CREXX_PORTABLE_BUNDLE}/tests/rxpa/parse_cursor_core.rxbin"
            DESTINATION bin COMPONENT vm-host EXCLUDE_FROM_ALL)
        set(CREXX_BOOTSTRAP_TOOLS rxbvm rxas rxdas rxpa-contract)
        set(_crexx_runtime library.rxbin rxcexits.rxbin parse_cursor_core.rxbin)
        _crexx_bootstrap_inventory(OFF)
        list(POP_FRONT _bootstrap_header)
        list(PREPEND _bootstrap_header "FORMAT=5")
        string(CONFIGURE [=[
            include("@CMAKE_CURRENT_FUNCTION_LIST_DIR@/CrexxBootstrapManifest.cmake")
            crexx_bootstrap_manifest("$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}" install
                [[@_bootstrap_header@]] [[@_bootstrap_files@]])
        ]=] _vm_install @ONLY)
        install(CODE "${_vm_install}" COMPONENT vm-host EXCLUDE_FROM_ALL)
    endif()

    # The dedicated candidate job qualifies only the two stage-0 executors.
    # Keep install-time RPATH handling and the same ABI/inventory owner.
    if(CREXX_NATIVE_QA)
        install(TARGETS rxc-boot rxas-boot RUNTIME DESTINATION bin
            COMPONENT qa-bootstrap-tools EXCLUDE_FROM_ALL)
        set(_pair "bin/rxc-boot${CMAKE_EXECUTABLE_SUFFIX}" "bin/rxas-boot${CMAKE_EXECUTABLE_SUFFIX}")
        string(CONFIGURE [=[
            include("@CMAKE_CURRENT_FUNCTION_LIST_DIR@/CrexxBootstrapManifest.cmake")
            crexx_bootstrap_manifest("$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}" install
                [[@_bootstrap_header@]] [[@_pair@]])
        ]=] _pair_script @ONLY)
        install(CODE "${_pair_script}" COMPONENT qa-bootstrap-tools EXCLUDE_FROM_ALL)
    endif()
endfunction()
