cmake_minimum_required(VERSION 3.24)
if(NOT BUILD_TESTING)
  return()
endif()

set(_runtime "${CMAKE_BINARY_DIR}/bin/library.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-rxas.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-target.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsl-target-io.rxbin"
  "${CMAKE_BINARY_DIR}/langtools/common/llrxastext.rxbin"
)
crexx_add_import_root(levell_rxas_io_test_imports
  DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imports" OUTPUT_VARIABLE _imports
  FILES ${_runtime}
  DEPENDS library rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_target
    rxfnsl_target_io llrxastext)
crexx_add_fixture_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/io-service.rxbin"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${CMAKE_CURRENT_BINARY_DIR}/imports"
    -o "${CMAKE_CURRENT_BINARY_DIR}/io-service"
    "${CMAKE_CURRENT_SOURCE_DIR}/io-service.crexx"
  COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/io-service"
  DEPENDS rxc rxas levell_rxas_io_test_imports ${_imports}
    "${CMAKE_CURRENT_SOURCE_DIR}/io-service.crexx" VERBATIM)
add_custom_target(levell_rxas_io_test_prep
  DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/io-service.rxbin")
if(TARGET rxbvm)
  add_test(NAME levell_rxas_io_service
    COMMAND $<TARGET_FILE:rxbvm> "${CMAKE_CURRENT_BINARY_DIR}/io-service.rxbin" ${_runtime})
  set_tests_properties(levell_rxas_io_service PROPERTIES
    PASS_REGULAR_EXPRESSION "RXAS_IO[|].*failures=0"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 120 LABELS "level-l;research;target-foundation;rxas-io")
  crexx_register_test_prep_targets(TESTS levell_rxas_io_service
    TARGETS levell_rxas_io_test_prep rxbvm)
endif()

option(CREXX_ENABLE_NATIVE_SSA_KERNEL_CONTROL
  "Register the single POSIX prepared-state native/L SSA kernel control" OFF)
if(CREXX_ENABLE_NATIVE_SSA_KERNEL_CONTROL AND TARGET rxbvm AND UNIX)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_executable(levell_native_ssa_kernel native-ssa-kernel.c)
  target_include_directories(levell_native_ssa_kernel PRIVATE
    "${CMAKE_SOURCE_DIR}/assembler" "${CMAKE_BINARY_DIR}/assembler"
    "${CMAKE_SOURCE_DIR}/binutils/include" "${CMAKE_SOURCE_DIR}/platform"
    "${CMAKE_SOURCE_DIR}/third_party/avl_tree" "${CMAKE_SOURCE_DIR}/third_party/utf8")
  target_link_libraries(levell_native_ssa_kernel PRIVATE rxaslib avl_tree platform)
  add_dependencies(levell_native_ssa_kernel rxaslib)
  set(_kernel_runtime "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin")
  crexx_add_import_root(levell_native_ssa_kernel_imports
    DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/kernel-imports"
    OUTPUT_VARIABLE _kernel_imports FILES ${_kernel_runtime}
    DEPENDS library rxfnsl rxfnsl_analysis)
  set(_kernel_image "${CMAKE_CURRENT_BINARY_DIR}/native-ssa-kernel.rxbin")
  crexx_add_fixture_command(OUTPUT "${_kernel_image}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/native-ssa-kernel.rxas"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/kernel-imports"
      -o "${CMAKE_CURRENT_BINARY_DIR}/native-ssa-kernel"
      "${CMAKE_CURRENT_SOURCE_DIR}/native-ssa-kernel.crexx"
    COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/native-ssa-kernel"
    DEPENDS rxc rxas levell_native_ssa_kernel_imports ${_kernel_imports}
      "${CMAKE_CURRENT_SOURCE_DIR}/native-ssa-kernel.crexx" VERBATIM)
  add_custom_target(levell_native_ssa_kernel_prep DEPENDS "${_kernel_image}")
  set(_kernel_runtime_args)
  foreach(_kernel_image_path IN LISTS _kernel_runtime)
    list(APPEND _kernel_runtime_args --runtime "${_kernel_image_path}")
  endforeach()
  add_test(NAME levell_native_ssa_kernel_control
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run-native-ssa-kernel.py"
      --native $<TARGET_FILE:levell_native_ssa_kernel> --vm $<TARGET_FILE:rxbvm>
      --image "${_kernel_image}" ${_kernel_runtime_args}
      --context "CMake $<CONFIG> $<TARGET_FILE_NAME:rxbvm>")
  set_tests_properties(levell_native_ssa_kernel_control PROPERTIES
    PASS_REGULAR_EXPRESSION "SSA_KERNEL_PARITY[|]status=ok[|]queries=8[|]failures=0"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 300 LABELS "level-l;research;ssa;component")
  crexx_register_test_prep_targets(TESTS levell_native_ssa_kernel_control
    TARGETS levell_native_ssa_kernel levell_native_ssa_kernel_prep rxbvm)
endif()

crexx_finalize_directory_qa_tiers()
