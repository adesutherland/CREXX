include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")

# The platform launcher embeds the linked Mac ARM bytecode unchanged.
function(crexx_distribution_command package name)
    set(image "${CREXX_DISTRIBUTION_ROOT}/${package}/tools/${name}.rxbin")
    if(NOT EXISTS "${image}")
        message(FATAL_ERROR "Missing packaged command: ${image}")
    endif()
    crexx_add_packed_executable(${name} NO_GC_PROCS IMAGE "${image}" STEM "${CMAKE_CURRENT_BINARY_DIR}/${name}-launcher")
    configure_linker_for_static_lib(${name} fs)
    # rxc-g --run can reach Classic streams through RexxScript as well.
    if(package STREQUAL "level-c" OR name STREQUAL "rxc-g")
        configure_linker_for_static_lib(${name} cstream)
    endif()
    target_link_libraries(${name} rxvml rxpashim)
    crexx_install_targets(${name})
endfunction()

foreach(name IN ITEMS rxc rxc-b rxas rxlink rxlang)
    crexx_distribution_command(rxbin "${name}")
endforeach()
crexx_distribution_command(level-c rxc-c)
crexx_distribution_command(level-c llrexx)
crexx_distribution_command(level-g rxc-g)
add_dependencies(rxc rxc-b rxc-g rxc-c)
# RexxScript generates its grammar directly with the portable Level L image.
configure_file("${CREXX_DISTRIBUTION_ROOT}/rxbin/tools/rxlang.rxbin"
    "${CMAKE_CURRENT_BINARY_DIR}/bootstrap/L2/rxlang-linked.rxbin" COPYONLY)
configure_file("${CREXX_DISTRIBUTION_ROOT}/level-c/tools/llrexx.rxbin"
    "${CMAKE_BINARY_DIR}/bin/llrexx.rxbin" COPYONLY)
add_custom_target(llrexx_bytecode DEPENDS "${CMAKE_BINARY_DIR}/bin/llrexx.rxbin")
crexx_install_bytecode(llrexx_bytecode "${CMAKE_BINARY_DIR}/bin/llrexx.rxbin")

set(_stage_bin "${CMAKE_BINARY_DIR}/bin")
set(CREXX_DISTRIBUTION_B ON)
include(cmake/RxbinTool.cmake)
add_subdirectory(rxdas)
add_subdirectory(contract)
add_subdirectory(perf)
