# Host executables come from the same platform as the receiving build.
function(crexx_distribution_host name directory)
    set(path "${CREXX_DISTRIBUTION_ROOT}/${directory}/${name}${CMAKE_EXECUTABLE_SUFFIX}")
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "Missing package input: ${path}")
    endif()
    add_executable(crexx-host-${name} IMPORTED GLOBAL)
    set_target_properties(crexx-host-${name} PROPERTIES IMPORTED_LOCATION "${path}")
endfunction()
crexx_distribution_host(rxcpack native/bin)
crexx_distribution_host(rxbvm bin)
crexx_distribution_host(rxpa-contract bin)
crexx_distribution_host(crexx-import-image bin)

# The Mac ARM job publishes the final linked images. Consumers still use
# the owning targets for C array generation, native linking and installation.
set(CREXX_DISTRIBUTION_IMAGES
    bin/rxnano-pack.rxbin
    bin/ui.rxbin bin/ui_tui.rxbin bin/ui_catalog.rxbin bin/ui_contract.rxbin
    bin/ui_scene.rxbin bin/ui_web.rxbin bin/ui_dialogs.rxbin
    bin/ui_terminal_view.rxbin bin/ui_local_resources.rxbin bin/ui_ansi.rxbin
    lib/veclib/veclib.rxbin
    lib/classlib/linked/native/classlib_native.rxbin
    rexxscript/linked/rexxscript.rxbin
    bin/rexxscript1.rxbin
    rexxscript/RexxScriptRunner_linked.rxbin
    rexxscript/modern/RexxScript1Runner-linked.rxbin
    langtools/rxdas/llrxdas-linked.rxbin
    langtools/contract/llcrexx-contract-linked.rxbin
    langtools/perf/llperf-linked.rxbin
    debugger/rxdb_linked.rxbin
    crexx_driver/crexx_linked.rxbin
    tools/rxbuild/rxbuild/rxbuild-linked.rxbin
    tools/rxbuild/rxgraphbuild/graph_reader-linked.rxbin
    preprocessor/linked/rxpp/rxpp_linked.rxbin
    preprocessor/rxexpand/rxppe/rxexpand-linked.rxbin
    preprocessor/rxexpand/rxppe/rxexpandgrammar.rxbin
    preprocessor/rxexpand/rxppe-driver/rxppe-linked.rxbin)

option(CREXX_USE_PORTABLE_TOOLS "Load the Mac ARM tool images instead of compiling them" OFF)
option(CREXX_BUILD_EXAMPLES "Include examples in this package build" OFF)
foreach(image IN LISTS CREXX_DISTRIBUTION_IMAGES)
    if(CREXX_USE_PORTABLE_TOOLS)
        configure_file("${CREXX_DISTRIBUTION_ROOT}/portable/${image}"
            "${CMAKE_BINARY_DIR}/${image}" COPYONLY)
    else()
        get_filename_component(dir "${image}" DIRECTORY)
        install(FILES "${CMAKE_BINARY_DIR}/${image}" DESTINATION "${dir}"
            COMPONENT portable-tools EXCLUDE_FROM_ALL)
    endif()
endforeach()
