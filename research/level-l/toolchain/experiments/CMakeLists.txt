cmake_minimum_required(VERSION 3.24)

# Root-owned opt-in switches admit only these experiment closures.
if(NOT BUILD_TESTING)
  return()
endif()

if(CREXX_ENABLE_NATIVE_SSA_KERNEL_CONTROL AND TARGET rxbvm AND UNIX)
  set(_kernel_experiments "${CMAKE_CURRENT_SOURCE_DIR}")
  set(_kernel_native_targets levell_native_ssa_kernel)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    list(APPEND _kernel_native_targets levell_native_ssa_kernel_counts)
  endif()
  foreach(_kernel_target IN LISTS _kernel_native_targets)
    add_executable(${_kernel_target} "${_kernel_experiments}/native/ssa-kernel.c")
    target_include_directories(${_kernel_target} PRIVATE
      "${CMAKE_SOURCE_DIR}/assembler" "${CMAKE_BINARY_DIR}/assembler"
      "${CMAKE_BINARY_DIR}/generated" "${CMAKE_SOURCE_DIR}/binutils/include"
      "${CMAKE_SOURCE_DIR}/platform" "${CMAKE_SOURCE_DIR}/third_party/avl_tree"
      "${CMAKE_SOURCE_DIR}/third_party/utf8")
    target_link_libraries(${_kernel_target} PRIVATE rxaslib avl_tree platform)
    add_dependencies(${_kernel_target} rxaslib)
  endforeach()
  if(TARGET levell_native_ssa_kernel_counts)
    target_compile_definitions(levell_native_ssa_kernel_counts PRIVATE SSA_KERNEL_COUNTS=1)
    target_compile_options(levell_native_ssa_kernel_counts PRIVATE -finstrument-functions)
  endif()
  set(_kernel_runtime "${CMAKE_BINARY_DIR}/bin/library.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
    "${CMAKE_BINARY_DIR}/bin/rxfnsl-analysis.rxbin")
  crexx_add_import_root(levell_native_ssa_kernel_imports
    DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/kernel-imports"
    OUTPUT_VARIABLE _kernel_imports FILES ${_kernel_runtime}
    DEPENDS library rxfnsl rxfnsl_analysis)
  set(_kernel_image "${CMAKE_CURRENT_BINARY_DIR}/ssa-kernel.rxbin")
  crexx_add_fixture_command(OUTPUT "${_kernel_image}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ssa-kernel.rxas"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/kernel-imports"
      -o "${CMAKE_CURRENT_BINARY_DIR}/ssa-kernel"
      "${_kernel_experiments}/rexx/ssa-kernel.crexx"
    COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/ssa-kernel"
    DEPENDS rxc rxas levell_native_ssa_kernel_imports ${_kernel_imports}
      "${_kernel_experiments}/rexx/ssa-kernel.crexx" VERBATIM)
  add_custom_target(levell_native_ssa_kernel_prep DEPENDS "${_kernel_image}")
  foreach(_kernel_shape IN ITEMS baseline5-state transfer-chain join-backedge matched-chain)
    set(_kernel_size 4)
    if(_kernel_shape STREQUAL "baseline5-state")
      set(_kernel_size 1)
    endif()
    set(_kernel_l_test "levell_native_ssa_kernel_L_${_kernel_shape}")
    add_test(NAME ${_kernel_l_test}
      COMMAND $<TARGET_FILE:rxbvm> "${_kernel_image}" ${_kernel_runtime}
        -a ${_kernel_shape} ${_kernel_size} 1 2)
    set_tests_properties(${_kernel_l_test} PROPERTIES
      PASS_REGULAR_EXPRESSION "SSA_KERNEL[|]engine=L[|]status=ok.*[|]failures=0"
      FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
      TIMEOUT 300 LABELS "level-l;research;ssa;component")
    crexx_register_test_prep_targets(TESTS ${_kernel_l_test}
      TARGETS levell_native_ssa_kernel_prep rxbvm)
    foreach(_kernel_target IN LISTS _kernel_native_targets)
      set(_kernel_c_test "${_kernel_target}_${_kernel_shape}")
      add_test(NAME ${_kernel_c_test}
        COMMAND $<TARGET_FILE:${_kernel_target}> ${_kernel_shape} ${_kernel_size} 1 2)
      set_tests_properties(${_kernel_c_test} PROPERTIES
        PASS_REGULAR_EXPRESSION "SSA_KERNEL[|]engine=C[|]status=ok.*[|]failures=0"
        FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
        TIMEOUT 120 LABELS "level-l;research;ssa;component")
      crexx_register_test_prep_targets(TESTS ${_kernel_c_test} TARGETS ${_kernel_target})
    endforeach()
  endforeach()
  add_test(NAME levell_native_ssa_kernel_L_batch
    COMMAND $<TARGET_FILE:rxbvm> "${_kernel_image}" ${_kernel_runtime}
      -a matched-chain 16 1 3 batch 0)
  set_tests_properties(levell_native_ssa_kernel_L_batch PROPERTIES
    PASS_REGULAR_EXPRESSION "SSA_KERNEL[|]engine=L[|]status=ok.*[|]failures=0"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 300 LABELS "level-l;research;ssa;component")
  crexx_register_test_prep_targets(TESTS levell_native_ssa_kernel_L_batch
    TARGETS levell_native_ssa_kernel_prep rxbvm)
  foreach(_kernel_target IN LISTS _kernel_native_targets)
    set(_kernel_batch_test "${_kernel_target}_batch")
    add_test(NAME ${_kernel_batch_test}
      COMMAND $<TARGET_FILE:${_kernel_target}> matched-chain 16 1 3 batch 0)
    set_tests_properties(${_kernel_batch_test} PROPERTIES
      PASS_REGULAR_EXPRESSION "SSA_KERNEL[|]engine=C[|]status=ok.*[|]failures=0"
      FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
      TIMEOUT 120 LABELS "level-l;research;ssa;component")
    crexx_register_test_prep_targets(TESTS ${_kernel_batch_test} TARGETS ${_kernel_target})
  endforeach()
endif()

if(CREXX_ENABLE_OWNERSHIP_KERNEL_CONTROL AND TARGET rxbvm AND UNIX)
  set(_ownership_experiments "${CMAKE_CURRENT_SOURCE_DIR}")
  add_executable(levell_ownership_kernel
    "${_ownership_experiments}/native/ownership-kernel.c")
  set(_ownership_runtime "${CMAKE_BINARY_DIR}/bin/library.rxbin")
  crexx_add_import_root(levell_ownership_kernel_imports
    DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/ownership-imports"
    OUTPUT_VARIABLE _ownership_imports FILES ${_ownership_runtime}
    DEPENDS library)
  set(_ownership_image "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel.rxbin")
  crexx_add_fixture_command(OUTPUT "${_ownership_image}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel.rxas"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/ownership-imports"
      -o "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel"
      "${_ownership_experiments}/rexx/ownership-kernel.crexx"
    COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel"
    DEPENDS rxc rxas levell_ownership_kernel_imports ${_ownership_imports}
      "${_ownership_experiments}/rexx/ownership-kernel.crexx" VERBATIM)
  add_custom_target(levell_ownership_kernel_prep DEPENDS "${_ownership_image}")
  # The array source is the single algorithm/oracle owner. Generate only the
  # storage representation and compile it through the same prepared imports.
  set(_ownership_packed_source "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-packed.crexx")
  set(_ownership_packed_image "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-packed.rxbin")
  crexx_add_fixture_command(OUTPUT "${_ownership_packed_image}"
    BYPRODUCTS "${_ownership_packed_source}"
      "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-packed.rxas"
    COMMAND "${CMAKE_COMMAND}"
      "-DINPUT=${_ownership_experiments}/rexx/ownership-kernel.crexx"
      "-DOUTPUT=${_ownership_packed_source}"
      -P "${_ownership_experiments}/common/prepare-ownership-packed.cmake"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/ownership-imports"
      -o "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-packed"
      "${_ownership_packed_source}"
    COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-packed"
    DEPENDS rxc rxas levell_ownership_kernel_imports ${_ownership_imports}
      "${_ownership_experiments}/rexx/ownership-kernel.crexx"
      "${_ownership_experiments}/common/prepare-ownership-packed.cmake" VERBATIM)
  add_custom_target(levell_ownership_kernel_packed_prep DEPENDS "${_ownership_packed_image}")
  set(_ownership_bounds_image "${CMAKE_CURRENT_BINARY_DIR}/ownership-packed-bounds.rxbin")
  crexx_add_fixture_command(OUTPUT "${_ownership_bounds_image}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ownership-packed-bounds.rxas"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/ownership-imports"
      -o "${CMAKE_CURRENT_BINARY_DIR}/ownership-packed-bounds"
      "${_ownership_experiments}/rexx/ownership-packed-bounds.crexx"
    COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/ownership-packed-bounds"
    DEPENDS rxc rxas levell_ownership_kernel_imports ${_ownership_imports}
      "${_ownership_experiments}/rexx/ownership-packed-bounds.crexx" VERBATIM)
  add_custom_target(levell_ownership_packed_bounds_prep DEPENDS "${_ownership_bounds_image}")
  set(_ownership_args --size 32 --case feedback --algorithm worklist --index dense --counts 1)
  add_test(NAME levell_ownership_kernel_C
    COMMAND $<TARGET_FILE:levell_ownership_kernel> ${_ownership_args})
  add_test(NAME levell_ownership_kernel_L
    COMMAND $<TARGET_FILE:rxbvm> "${_ownership_image}" ${_ownership_runtime} -a ${_ownership_args})
  set_tests_properties(levell_ownership_kernel_C levell_ownership_kernel_L PROPERTIES
    PASS_REGULAR_EXPRESSION "OWNERSHIP_KERNEL[|]engine=[CL][|]status=ok.*[|]failures=0"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 120 LABELS "level-l;research;ownership;component")
  crexx_register_test_prep_targets(TESTS levell_ownership_kernel_C TARGETS levell_ownership_kernel)
  crexx_register_test_prep_targets(TESTS levell_ownership_kernel_L
    TARGETS levell_ownership_kernel_prep rxbvm)
  add_test(NAME levell_ownership_kernel_L_packed
    COMMAND $<TARGET_FILE:rxbvm> "${_ownership_packed_image}" ${_ownership_runtime} -a ${_ownership_args})
  set_tests_properties(levell_ownership_kernel_L_packed PROPERTIES
    PASS_REGULAR_EXPRESSION "OWNERSHIP_KERNEL[|]engine=L[|]status=ok.*[|]storage=packed.*[|]failures=0"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 120 LABELS "level-l;research;ownership;component")
  crexx_register_test_prep_targets(TESTS levell_ownership_kernel_L_packed
    TARGETS levell_ownership_kernel_packed_prep rxbvm)
  add_test(NAME levell_ownership_packed_bounds
    COMMAND $<TARGET_FILE:rxbvm> "${_ownership_bounds_image}" ${_ownership_runtime})
  set_tests_properties(levell_ownership_packed_bounds PROPERTIES
    PASS_REGULAR_EXPRESSION "OWNERSHIP_PACKED_BOUNDS[|]status=ok.*[|]failures=0"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 120 LABELS "level-l;research;ownership;component")
  crexx_register_test_prep_targets(TESTS levell_ownership_packed_bounds
    TARGETS levell_ownership_packed_bounds_prep rxbvm)
endif()

crexx_finalize_directory_qa_tiers()
