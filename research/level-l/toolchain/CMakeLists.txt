cmake_minimum_required(VERSION 3.24)

# The extended research namespaces substitute for the corresponding production
# images in these consumers only. Each package keeps its component modules and
# inline import metadata. Optional installation never replaces a production file.
set(RRXAS_PACKAGE_DIR "${CMAKE_CURRENT_BINARY_DIR}/packages")
function(rrxas_link_package target name)
  set(_inputs "")
  set(_includes "")
  foreach(_image IN LISTS ARGN)
    get_filename_component(_selector "${_image}" NAME_WE)
    string(APPEND _inputs "INPUT ${_image}\n")
    string(APPEND _includes "INCLUDE ${_selector}\n")
  endforeach()
  set(_output "${RRXAS_PACKAGE_DIR}/${name}")
  set(_control "${CMAKE_CURRENT_BINARY_DIR}/${name}.ctl")
  file(GENERATE OUTPUT "${_control}" CONTENT
    "${_inputs}${_includes}PRESERVE INLINE\nOUTPUT ${_output}\n")
  crexx_add_fixture_command(OUTPUT "${_output}.rxbin"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${RRXAS_PACKAGE_DIR}"
    COMMAND $<TARGET_FILE:rxlink> -c "${_control}"
    DEPENDS rxlink ${ARGN} "${_control}" VERBATIM)
  add_custom_target(${target} DEPENDS "${_output}.rxbin")
  install(FILES "${_output}.rxbin" DESTINATION bin COMPONENT ResearchRxas EXCLUDE_FROM_ALL)
endfunction()

add_subdirectory(lib/rxfnsl/analysis)
add_subdirectory(lib/rxfnsl/rxas)
add_subdirectory(lib/rxfnsl/target)
add_subdirectory(lib/rxfnsl/target/io)
add_subdirectory(langtools/rxas)
add_subdirectory(tests)

# Independent ordinary optimization consumer. No inliner service dependency.
if(BUILD_TESTING AND TARGET rxbvm)
  set(_optconf_images
    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
    "${RRXAS_PACKAGE_DIR}/rxfnsl-research-analysis.rxbin"
    "${RRXAS_PACKAGE_DIR}/rxfnsl-research-rxas.rxbin"
    "${RRXAS_PACKAGE_DIR}/rxfnsl-target.rxbin"
    "${RRXAS_PACKAGE_DIR}/rxfnsl-target-io.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin")
  crexx_add_import_root(ordinary_optimization_imports
    DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/optimization-imports"
    OUTPUT_VARIABLE _optconf_imports FILES ${_optconf_images}
      "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
    DEPENDS library rxfnsl rrxas_analysis rrxas_constraints rxfnsl_target
      rxfnsl_target_io llrxastext llfileoutput fs)
  set(_optconf_driver "${CMAKE_CURRENT_BINARY_DIR}/ordinary-optimization-confidence")
  crexx_add_fixture_command(OUTPUT "${_optconf_driver}-linked.rxbin"
    BYPRODUCTS "${_optconf_driver}.rxbin" "${_optconf_driver}.rxas"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/optimization-imports"
      -o "${_optconf_driver}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/ordinary-optimization-confidence.crexx"
    COMMAND $<TARGET_FILE:rxas> "${_optconf_driver}"
    COMMAND $<TARGET_FILE:rxlink> -s -o "${_optconf_driver}-linked"
      "${_optconf_driver}.rxbin" ${_optconf_images}
    DEPENDS rxc rxas rxlink ordinary_optimization_imports ${_optconf_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/ordinary-optimization-confidence.crexx"
    VERBATIM)
  add_custom_target(ordinary_optimization_confidence
    DEPENDS "${_optconf_driver}-linked.rxbin")
  # Manual capability/cost assessment. Keep the ordinary 1M confidence panel
  # unchanged; this target neither runs jobs nor installs a timing gate.
  set(_optcap_driver "${CMAKE_CURRENT_BINARY_DIR}/levell-rxas-optimise")
  set(_optcap_source "${CMAKE_SOURCE_DIR}/tests/performance/levell_rxas_optimise.crexx")
  crexx_add_fixture_command(OUTPUT "${_optcap_driver}-linked.rxbin"
    BYPRODUCTS "${_optcap_driver}.rxbin" "${_optcap_driver}.rxas"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/optimization-imports"
      -o "${_optcap_driver}" "${_optcap_source}"
    COMMAND $<TARGET_FILE:rxas> "${_optcap_driver}"
    COMMAND $<TARGET_FILE:rxlink> -o "${_optcap_driver}-linked"
      "${_optcap_driver}.rxbin" ${_optconf_images}
    DEPENDS rxc rxas rxlink ordinary_optimization_imports ${_optconf_imports}
      "${_optcap_source}"
    VERBATIM)
  add_custom_target(levell_rxas_optimise
    DEPENDS "${_optcap_driver}-linked.rxbin")
  # Explicit assessment: known capability misses retain a strict failure
  # result, without making this an always-failing default regression.
  add_custom_target(assess_ordinary_optimization_confidence
    COMMAND ${CMAKE_COMMAND}
      "-DVM=$<TARGET_FILE:rxbvm>" "-DASSEMBLER=$<TARGET_FILE:rxas>"
      "-DLINKER=$<TARGET_FILE:rxlink>" "-DDRIVER=${_optconf_driver}-linked.rxbin"
      "-DBACKEND=current" "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/tests/optimization-confidence"
      "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/optimization-confidence-work"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-optimization-confidence.cmake"
    DEPENDS ordinary_optimization_confidence rxas rxlink rxbvm
    COMMENT "Assessing ordinary optimization confidence; unmet capabilities fail"
    USES_TERMINAL VERBATIM)
endif()
