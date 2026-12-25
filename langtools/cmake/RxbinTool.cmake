# Build ordered Level B services and the CLI against projected interfaces.
# The final link always receives complete executable images, never import stubs.
include("${CMAKE_SOURCE_DIR}/cmake/CrexxPackExecutable.cmake")
function(crexx_add_rxbin_tool target)
  cmake_parse_arguments(TOOL "" "CLI" "MODULES" ${ARGN})
  set(bin "${_stage_bin}")
  set(dir "${CMAKE_CURRENT_BINARY_DIR}")
  set(packages "${bin}/rxfnsl-rxas.rxbin" "${bin}/rxfnsl.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin" "${bin}/library.rxbin")
  set(producers seed_rxfnsl_rxas seed_rxfnsl llfileoutput seed_library fs)
  if(CREXX_DISTRIBUTION_ROOT)
    set(producers rxfnsl_rxas rxfnsl llfileoutput library fs)
  endif()
  set(objects)
  foreach(module IN LISTS TOOL_MODULES TOOL_CLI)
    set(stem "${dir}/${module}")
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/${module}.crexx")
    set(imports "${target}_${module}_imports")
    crexx_add_import_root(${imports} DIRECTORY "${stem}-imports" OUTPUT_VARIABLE inputs
      FILES ${packages} "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin" ${objects} DEPENDS ${producers})
    crexx_add_fixture_command(OUTPUT "${stem}.rxbin"
      COMMAND $<TARGET_FILE:rxc> ${_ll_flags} -x --no-exe-import -i "${stem}-imports"
        -o "${stem}" "${source}"
      COMMAND $<TARGET_FILE:rxas> ${_ll_flags} "${stem}"
      DEPENDS rxc rxas ${imports} ${inputs} "${source}" VERBATIM)
    list(PREPEND objects "${stem}.rxbin")
  endforeach()
  set(image "${dir}/${target}-linked")
  crexx_add_fixture_command(OUTPUT "${image}.rxbin"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${image}" ${objects} ${packages}
    DEPENDS rxlink ${objects} ${packages} ${producers} VERBATIM)
  add_custom_target(${target}_bytecode DEPENDS "${image}.rxbin")
  string(REGEX REPLACE "^ll" "" command "${target}")
  crexx_add_packed_executable(${command} IMAGE_STEM "${image}" STEM "${dir}/${target}-launcher")
  add_dependencies(${command} ${target}_bytecode)
  configure_linker_for_static_lib(${command} fs)
  target_link_libraries(${command} rxvml rxpashim)
  crexx_install_targets(${command})
  add_executable(${target} ALIAS ${command})
endfunction()
