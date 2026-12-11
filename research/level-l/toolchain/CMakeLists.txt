cmake_minimum_required(VERSION 3.24)

# The stopped inliner sources and fixtures are retained as closed research,
# without active service, CLI, import, build or test registrations.

# Independent ordinary optimization consumer. No inliner service dependency.
if(BUILD_TESTING AND TARGET rxbvm)
  set(_optconf_images
    "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-target.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-target-io.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
    "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin")
  crexx_add_import_root(ordinary_optimization_imports
    DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/optimization-imports"
    OUTPUT_VARIABLE _optconf_imports FILES ${_optconf_images}
      "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
    DEPENDS library rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_target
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
