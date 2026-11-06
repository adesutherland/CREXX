cmake_minimum_required(VERSION 3.24)

# Explicit research consumers. Core Level L packages have no reverse edge.
set(_images "${CMAKE_BINARY_DIR}/bin/library.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-target.rxbin")
crexx_add_import_root(inliner2_service_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/service-imports"
  OUTPUT_VARIABLE _service_imports FILES ${_images}
  DEPENDS library rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_target)
crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/llinliner2.rxbin"
  BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/llinliner2.rxas"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/service-imports"
    -o "${CMAKE_CURRENT_BINARY_DIR}/llinliner2"
    "${CMAKE_CURRENT_SOURCE_DIR}/llinliner2.crexx"
  COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/llinliner2"
  DEPENDS rxc rxas inliner2_service_imports ${_service_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/llinliner2.crexx" VERBATIM)
add_custom_target(rxfnsl_inliner2
  DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/llinliner2.rxbin")

list(APPEND _images "${CMAKE_BINARY_DIR}/bin/rxfnsl-target-io.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llfileoutput.rxbin"
  "${CMAKE_CURRENT_BINARY_DIR}/llinliner2.rxbin")
crexx_add_import_root(inliner2_cli_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cli-imports"
  OUTPUT_VARIABLE _cli_imports FILES ${_images}
    "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
  DEPENDS library rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_target
    rxfnsl_target_io llrxastext llfileoutput rxfnsl_inliner2 fs)
crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-linked.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/cli-imports"
    -o "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-cli"
    "${CMAKE_CURRENT_SOURCE_DIR}/llinliner2-cli.crexx"
  COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-cli"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-linked"
    "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-cli.rxbin" ${_images}
  DEPENDS rxc rxas rxlink inliner2_cli_imports ${_cli_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/llinliner2-cli.crexx" VERBATIM)
add_custom_target(llinliner2
  DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-linked.rxbin")

if(BUILD_TESTING AND TARGET rxbvm)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME levell_inliner2_scalar
    COMMAND ${Python3_EXECUTABLE}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/run-inliner2-scalar.py"
      $<TARGET_FILE:rxbvm> "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-linked.rxbin"
      $<TARGET_FILE:rxas> $<TARGET_FILE:rxlink>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/inliner2-loop.rxas"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/inliner2-loop.stdout")
  set_tests_properties(levell_inliner2_scalar PROPERTIES
    PASS_REGULAR_EXPRESSION "INLINER2_SCALAR[|]failures=0"
    TIMEOUT 240 LABELS "level-l;research;inliner2")
  add_test(NAME levell_inliner2_block1
    COMMAND ${Python3_EXECUTABLE}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/run-inliner2-block1.py"
      $<TARGET_FILE:rxbvm> "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-linked.rxbin"
      $<TARGET_FILE:rxas> $<TARGET_FILE:rxlink>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests" --core)
  set_tests_properties(levell_inliner2_block1 PROPERTIES
    PASS_REGULAR_EXPRESSION "INLINER2_BLOCK1[|]failures=0"
    TIMEOUT 1200 LABELS "level-l;research;inliner2")
  add_test(NAME levell_inliner2_block2
    COMMAND ${Python3_EXECUTABLE}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/run-inliner2-block2.py"
      $<TARGET_FILE:rxbvm> "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-linked.rxbin"
      $<TARGET_FILE:rxas> $<TARGET_FILE:rxlink>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests" "${CMAKE_SOURCE_DIR}/interpreter/tests")
  set_tests_properties(levell_inliner2_block2 PROPERTIES
    PASS_REGULAR_EXPRESSION "INLINER2_BLOCK2[|]failures=0"
    TIMEOUT 1200 LABELS "level-l;research;inliner2")
  add_test(NAME levell_inliner2_import
    COMMAND ${Python3_EXECUTABLE}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/run-inliner2-import.py"
      $<TARGET_FILE:rxbvm> "${CMAKE_CURRENT_BINARY_DIR}/llinliner2-linked.rxbin"
      $<TARGET_FILE:rxas> $<TARGET_FILE:rxlink> $<TARGET_FILE:rxdas>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests")
  set_tests_properties(levell_inliner2_import PROPERTIES
    PASS_REGULAR_EXPRESSION "INLINER2_IMPORT[|]failures=0"
    TIMEOUT 600 LABELS "level-l;research;inliner2;linker")
  set_tests_properties(levell_inliner2_scalar levell_inliner2_block1 levell_inliner2_block2 levell_inliner2_import PROPERTIES
    RESOURCE_LOCK levell_inliner2_vm)
  crexx_register_test_prep_targets(TESTS levell_inliner2_scalar levell_inliner2_block1 levell_inliner2_block2
    TARGETS llinliner2 rxas rxlink rxbvm)
  crexx_register_test_prep_targets(TESTS levell_inliner2_import
    TARGETS llinliner2 rxas rxlink rxdas rxbvm)
  crexx_finalize_directory_qa_tiers()
endif()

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
