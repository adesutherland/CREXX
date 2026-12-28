include_guard(GLOBAL)

# Human-facing stage targets name useful product selections without owning files
# or restating the underlying action graph.  CMake/Ninja still schedules each
# real target from its direct dependencies, so these aggregates add no stage
# barrier or shared publication point.
function(crexx_add_build_stage STAGE_NAME)
    set(options)
    set(oneValueArgs DESCRIPTION)
    set(multiValueArgs REQUIRED_TARGETS OPTIONAL_TARGETS)
    cmake_parse_arguments(CREXX_STAGE
            "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(TARGET "${STAGE_NAME}")
        message(FATAL_ERROR "Build stage target already exists: ${STAGE_NAME}")
    endif()

    add_custom_target("${STAGE_NAME}")
    set_property(TARGET "${STAGE_NAME}" PROPERTY FOLDER "Build stages")
    if(CREXX_STAGE_DESCRIPTION)
        set_property(TARGET "${STAGE_NAME}" PROPERTY
                CREXX_STAGE_DESCRIPTION "${CREXX_STAGE_DESCRIPTION}")
    endif()

    foreach(_crexx_stage_dependency IN LISTS CREXX_STAGE_REQUIRED_TARGETS)
        if(NOT TARGET "${_crexx_stage_dependency}")
            message(FATAL_ERROR
                    "Build stage ${STAGE_NAME} requires missing target: ${_crexx_stage_dependency}")
        endif()
        add_dependencies("${STAGE_NAME}" "${_crexx_stage_dependency}")
    endforeach()

    foreach(_crexx_stage_dependency IN LISTS CREXX_STAGE_OPTIONAL_TARGETS)
        if(TARGET "${_crexx_stage_dependency}")
            add_dependencies("${STAGE_NAME}" "${_crexx_stage_dependency}")
        endif()
    endforeach()
endfunction()

crexx_add_build_stage(stage-c0-native
        DESCRIPTION "C0 native foundations"
        REQUIRED_TARGETS platform avl_tree rxbin rxpa)

# Only standalone native VMs belong here. The *vme variants embed Rexx.
set(_core_vm_targets rxbvm)
foreach(_vm IN ITEMS rxtvm rxlean)
    if(TARGET ${_vm})
        list(APPEND _core_vm_targets ${_vm})
    endif()
endforeach()
crexx_add_build_stage(core-vm
        DESCRIPTION "Native VMs and the default rxvm entry point"
        REQUIRED_TARGETS rxvm ${_core_vm_targets})
install(TARGETS ${_core_vm_targets} RUNTIME DESTINATION bin COMPONENT core-vm EXCLUDE_FROM_ALL)
install(PROGRAMS "${CREXX_RXVM_EXECUTABLE}" DESTINATION bin COMPONENT core-vm EXCLUDE_FROM_ALL)
install(FILES ${CREXX_MESSAGE_CATALOGS} DESTINATION bin/messages COMPONENT core-vm EXCLUDE_FROM_ALL)

# The linker needs rxfs, the Unicode and G builders use rx_hash, and
# Classic Rexx uses rxcstream. Keep the native dependencies in one package.
set(_core_plugins fs _hash cstream)
crexx_add_build_stage(core-native
        DESCRIPTION "Native inputs for the Rexx toolchain"
        REQUIRED_TARGETS ${_core_plugins} ${CREXX_CORE_NATIVE_TOOLS})
install(TARGETS ${_core_plugins} ${CREXX_CORE_NATIVE_TOOLS}
        RUNTIME DESTINATION bin COMPONENT core-native EXCLUDE_FROM_ALL
        LIBRARY DESTINATION bin COMPONENT core-native EXCLUDE_FROM_ALL)

# The first Level B library is the module stream consumed before rxlink exists.
if(NOT CREXX_DISTRIBUTION_ROOT)
crexx_add_build_stage(bootstrap-tools
        DESCRIPTION "Bootstrap compiler, assembler and Level B library"
        REQUIRED_TARGETS rxc-boot rxas-boot library-unlinked)
get_target_property(_bootstrap_library library-unlinked CREXX_SEED_INPUTS)
install(TARGETS rxc-boot rxas-boot RUNTIME DESTINATION bin COMPONENT bootstrap-tools EXCLUDE_FROM_ALL)
install(FILES "${_bootstrap_library}" DESTINATION bin RENAME library-boot.rxbin COMPONENT bootstrap-tools EXCLUDE_FROM_ALL)
endif()

if(CREXX_BUILD_LEGACY_RXC)
    crexx_add_build_stage(legacy-rxc REQUIRED_TARGETS rxc-legacy)
    install(TARGETS rxc-legacy RUNTIME DESTINATION bin COMPONENT legacy-rxc EXCLUDE_FROM_ALL)
endif()

# Native runtime and extension inputs for packaging. Select the installed
# plugin targets from their owners so host-specific additions follow the
# same platform conditions as an ordinary install. Test modules stay out.
set(_components platform avl_tree rxbin rxpa rxcpack rxforge rxseq
    rxvml rxbvml rxvmref rxvmmemory rxpashim rxvmplugin crexxsaa crexxsaa_tool
    crexx-provider-package precomp precomp_static)
foreach(_lib IN ITEMS rxlean_lib rxlean_forge_lib)
    if(TARGET ${_lib})
        list(APPEND _components ${_lib})
    endif()
endforeach()
get_property(_installed GLOBAL PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS)
foreach(_target IN LISTS _installed)
    get_target_property(_dir ${_target} SOURCE_DIR)
    get_target_property(_type ${_target} TYPE)
    if(_dir MATCHES "/(lib/plugins|interpreter/rxvmplugin)/" AND
       _type MATCHES "^(STATIC|MODULE|SHARED)_LIBRARY$")
        list(APPEND _components ${_target})
    endif()
endforeach()
list(REMOVE_DUPLICATES _components)
crexx_add_build_stage(native-components REQUIRED_TARGETS ${_components})
foreach(_target IN LISTS _components)
    if(NOT _target IN_LIST _core_plugins)
        install(TARGETS ${_target} DESTINATION bin COMPONENT native-components EXCLUDE_FROM_ALL)
    endif()
    get_target_property(_contract ${_target} CREXX_RXPA_CONTRACT)
    if(_contract)
        install(FILES "${_contract}" DESTINATION bin/contracts COMPONENT native-components EXCLUDE_FROM_ALL)
    endif()
    if(TARGET ${_target}_provider_package)
        install(FILES "$<TARGET_FILE:${_target}>" "$<TARGET_FILE:${_target}_static>"
            DESTINATION bin/providers COMPONENT native-components EXCLUDE_FROM_ALL)
        install(FILES "$<TARGET_FILE:${_target}_static>" DESTINATION bin/providers
            RENAME "$<TARGET_FILE_PREFIX:${_target}>$<TARGET_FILE_BASE_NAME:${_target}>${CMAKE_STATIC_LIBRARY_SUFFIX}"
            COMPONENT native-components EXCLUDE_FROM_ALL)
    endif()
endforeach()

if(CREXX_DISTRIBUTION_ROOT)
    crexx_add_build_stage(stage-1-toolchain REQUIRED_TARGETS rxc-b rxas rxlink rxdas crexx-contract rxlang)
else()
crexx_add_build_stage(stage-0-boot
        DESCRIPTION "Native bootstrap tools and unlinked Rexx linker inputs"
        REQUIRED_TARGETS stage-c0-native rxc-boot rxas-boot rxbvm rxcpack llrxascataloggen
            crexx-import-image rxpa-contract crexx-provider-package llrxlink_seed)

crexx_add_build_stage(stage-1-toolchain
        DESCRIPTION "Rexx tools built from Stage 0"
        REQUIRED_TARGETS stage-0-boot rxlink rxas rxlang rxdas crexx-contract rxc-b)
endif()

crexx_add_build_stage(stage-c1-toolchain
        DESCRIPTION "C1 core toolchain"
        REQUIRED_TARGETS rxc rxc-b rxc-boot rxas rxas-boot rxlink rxdas rxbvm rxvm rxforge rxseq rxcpack crexx-contract crexx-provider-package
        OPTIONAL_TARGETS rxtvm rxlean)

crexx_add_build_stage(stage-b0-bootstrap
        DESCRIPTION "B0 Level B bootstrap library"
        REQUIRED_TARGETS library)

crexx_add_build_stage(stage-x-exits
        DESCRIPTION "X certified exits"
        REQUIRED_TARGETS compiler_exit_bin)

crexx_add_build_stage(stage-b1-substrate
        DESCRIPTION "B1 Level B class and native substrate"
        REQUIRED_TARGETS classlib classlib_native veclib _hash float fs stats vector)

crexx_add_build_stage(stage-c-rexx-tools
        DESCRIPTION "C core REXX-based tools and Level C library"
        # rxfnsc's imports select the dynamic stream provider. Native consumers
        # also need its static archive in a freshly built product payload.
        REQUIRED_TARGETS rxfnsc cstream_static rxc-c llrexx llrexx_bytecode llctarget llcbrowser llccompiler llcdynamic rexxscript rxpp rxdb
        OPTIONAL_TARGETS rxpp_sh)

crexx_add_build_stage(stage-g-library
        DESCRIPTION "G Level G library"
        # The ANSI host imports the dynamic console provider; native consumers
        # also need its static archive in a fresh core distribution.
        REQUIRED_TARGETS rxfnsg ui_tui ui_contract ui_ansi console_static
        OPTIONAL_TARGETS ui_gtk)

crexx_add_build_stage(stage-l-libraries
        DESCRIPTION "Level L SDK libraries"
        # Normal delivery includes the separately selected import/link images.
        # The individual rxfnsl target remains the minimal core/bootstrap root.
        REQUIRED_TARGETS rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_rxas_assemble rxfnsl_execute)

if(CREXX_RXBIN_HOST)
    # Keep linked programs out of the library import path. Only the portable
    # images belong in this package, including on a native build machine.
    crexx_add_build_stage(bl-rxbin
            DESCRIPTION "Level B and L programs and libraries for the packaged VM"
            REQUIRED_TARGETS library compiler_exit_bin classlib stage-l-libraries rxlanglib llbcompiler llrxastext llfileoutput llbinmeta llcoredecl)
    foreach(_tool IN ITEMS rxc rxc-b rxlang rxas rxlink)
        add_dependencies(bl-rxbin ${_rxbin_target_${_tool}})
        install(FILES "${_rxbin_${_tool}}" DESTINATION tools RENAME "${_tool}.rxbin"
                COMPONENT bl-rxbin EXCLUDE_FROM_ALL)
    endforeach()
    foreach(_lib IN ITEMS library rxcexits classlib llbcompiler rxlanglib rxfnsl rxfnsl-analysis rxfnsl-rxas
                          rxfnsl-rxas-assemble rxfnsl-execute)
        install(FILES "${CMAKE_BINARY_DIR}/bin/${_lib}.rxbin" DESTINATION lib COMPONENT bl-rxbin EXCLUDE_FROM_ALL)
    endforeach()
    foreach(_lib IN ITEMS llrxastext llfileoutput llbinmeta llcoredecl)
        install(FILES "${CMAKE_BINARY_DIR}/langtools/common/${_lib}.rxbin" DESTINATION lib COMPONENT bl-rxbin EXCLUDE_FROM_ALL)
    endforeach()
endif()

crexx_add_build_stage(stage-l-tools
        DESCRIPTION "Level L generator and callable tooling"
        REQUIRED_TARGETS rxlanglib rxlang llrxastext llfileoutput llbinmeta llcoredecl llbcompiler
        OPTIONAL_TARGETS rxlink rxas rxdas crexx-contract rxc-b rxc)
if(CREXX_BUILD_RESEARCH_COMPILERS)
    crexx_add_build_stage(stage-research-compilers
        DESCRIPTION "Explicitly selected experimental compilers"
        OPTIONAL_TARGETS llgcompiler llrxc-g)
endif()

# The installer consumes the rxvm compatibility alias as a file.
crexx_add_build_stage(stage-product
        DESCRIPTION "Assembled cREXX product"
        REQUIRED_TARGETS
            stage-1-toolchain
            rxvm
            compiler_exit_bin rxpp_support_files
            rxc rxc-b
            rxc-c
            rxc-g
            llbcompiler
            llgcompiler
            llgdynamic
            crexx-provider-package
            stage-c-rexx-tools
            stage-g-library
            stage-l-libraries
            stage-l-tools
            crexx
            rexxscript_cli
            rexxscript1_cli
            rxvme
            rxbvme
            rxvml
            rxbvml
            crexxsaa
            crexxsaa_tool
        OPTIONAL_TARGETS
            rxstdlib_forge
            rxstdlib_forge_wasm)

if(CREXX_DISTRIBUTION_ROOT)
    crexx_add_build_stage(platform-tools REQUIRED_TARGETS stage-product veclib)
    install(FILES "${CMAKE_BINARY_DIR}/lib/veclib/veclib.rxbin"
        "${CMAKE_BINARY_DIR}/bin/rexxscript1.rxbin" DESTINATION bin)
    if(NOT CREXX_USE_PORTABLE_TOOLS)
        crexx_add_build_stage(portable-tools REQUIRED_TARGETS
            crexx rxpp rxdb rxbuild rxbuild_legacy rexxscript_cli rexxscript1_cli rxnano_pack_bin
            classlib_native veclib rxdas crexx-contract llperf
            ui ui_tui ui_catalog ui_contract ui_scene ui_web ui_dialogs
            ui_terminal_view ui_local_resources ui_ansi)
    endif()
endif()
if(TARGET crexx-examples)
    crexx_add_build_stage(stage-optional
            DESCRIPTION "Optional examples and demonstrations"
            REQUIRED_TARGETS crexx-examples crexx-demos)
endif()
