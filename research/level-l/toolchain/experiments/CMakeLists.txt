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
  # All native controls and the optional provider share one equation owner.
  add_library(levell_ownership_core STATIC
    "${_ownership_experiments}/native/ownership-core.c")
  add_library(levell_ownership_bulk STATIC
    "${_ownership_experiments}/native/ownership-bulk.c")
  target_link_libraries(levell_ownership_bulk PUBLIC levell_ownership_core)
  set_target_properties(levell_ownership_core levell_ownership_bulk PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED YES POSITION_INDEPENDENT_CODE YES
    C_VISIBILITY_PRESET hidden)
  add_executable(levell_ownership_kernel
    "${_ownership_experiments}/native/ownership-kernel.c")
  target_link_libraries(levell_ownership_kernel PRIVATE levell_ownership_core)
  add_executable(levell_ownership_bulk_direct
    "${_ownership_experiments}/native/ownership-bulk-direct.c"
    "${_ownership_experiments}/native/ownership-bulk-fixture.c")
  target_link_libraries(levell_ownership_bulk_direct PRIVATE levell_ownership_bulk)
  add_dynamic_plugin_target(levell_ownership_rxpa PROVIDER_ID rxrperfownership
    "${_ownership_experiments}/native/ownership-rxpa.c")
  target_link_libraries(levell_ownership_rxpa PRIVATE levell_ownership_bulk)
  set(_ownership_rxpa_dir "${CMAKE_CURRENT_BINARY_DIR}/ownership-rxpa-imports")
  # Keep this research provider out of installed/default provider discovery.
  set_target_properties(levell_ownership_rxpa PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${_ownership_rxpa_dir}/$<0:>"
    RUNTIME_OUTPUT_DIRECTORY "${_ownership_rxpa_dir}/$<0:>")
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
  set(_ownership_borrowed_source "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-borrowed.crexx")
  set(_ownership_borrowed_image "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-borrowed.rxbin")
  crexx_add_fixture_command(OUTPUT "${_ownership_borrowed_image}"
    BYPRODUCTS "${_ownership_borrowed_source}"
      "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-borrowed.rxas"
    COMMAND "${CMAKE_COMMAND}"
      "-DINPUT=${_ownership_experiments}/rexx/ownership-kernel.crexx"
      "-DOUTPUT=${_ownership_borrowed_source}" -DLINK_REUSE=1
      -P "${_ownership_experiments}/common/prepare-ownership-packed.cmake"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -i "${CMAKE_CURRENT_BINARY_DIR}/ownership-imports"
      -o "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-borrowed"
      "${_ownership_borrowed_source}"
    COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/ownership-kernel-borrowed"
    DEPENDS rxc rxas levell_ownership_kernel_imports ${_ownership_imports}
      "${_ownership_experiments}/rexx/ownership-kernel.crexx"
      "${_ownership_experiments}/common/prepare-ownership-packed.cmake" VERBATIM)
  add_custom_target(levell_ownership_kernel_borrowed_prep DEPENDS "${_ownership_borrowed_image}")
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
  # A source-level borrow and its independent handwritten target qualify the
  # existing-ISA lifetime window before any representation timing is interpreted.
  set(_ownership_link_witness "${CMAKE_CURRENT_BINARY_DIR}/ownership-link-witness.rxbin")
  set(_ownership_link_hand "${CMAKE_CURRENT_BINARY_DIR}/ownership-link-witness-hand.rxbin")
  crexx_add_fixture_command(OUTPUT "${_ownership_link_witness}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ownership-link-witness.rxas"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
      -o "${CMAKE_CURRENT_BINARY_DIR}/ownership-link-witness"
      "${_ownership_experiments}/rexx/ownership-link-witness.crexx"
    COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/ownership-link-witness"
    DEPENDS rxc rxas "${_ownership_experiments}/rexx/ownership-link-witness.crexx" VERBATIM)
  crexx_add_fixture_command(OUTPUT "${_ownership_link_hand}"
    COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_CURRENT_BINARY_DIR}/ownership-link-witness-hand"
      "${_ownership_experiments}/common/ownership-link-witness.expected.rxas"
    DEPENDS rxas "${_ownership_experiments}/common/ownership-link-witness.expected.rxas" VERBATIM)
  add_custom_target(levell_ownership_link_witness_prep
    DEPENDS "${_ownership_link_witness}" "${_ownership_link_hand}")
  add_test(NAME levell_ownership_link_witness_L
    COMMAND $<TARGET_FILE:rxbvm> --no-autoload "${_ownership_link_witness}")
  add_test(NAME levell_ownership_link_witness_hand
    COMMAND $<TARGET_FILE:rxbvm> --no-autoload "${_ownership_link_hand}")
  set_tests_properties(levell_ownership_link_witness_L PROPERTIES
    PASS_REGULAR_EXPRESSION "OWNERSHIP_LINK_WITNESS[|]status=ok.*[|]failures=0")
  set_tests_properties(levell_ownership_link_witness_hand PROPERTIES
    PASS_REGULAR_EXPRESSION "PASS: ownership link witness")
  set_tests_properties(levell_ownership_link_witness_L levell_ownership_link_witness_hand PROPERTIES
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 120 LABELS "level-l;research;ownership;component")
  crexx_register_test_prep_targets(
    TESTS levell_ownership_link_witness_L levell_ownership_link_witness_hand
    TARGETS levell_ownership_link_witness_prep rxbvm)
  crexx_add_import_root(levell_ownership_rxpa_imports
    DIRECTORY "${_ownership_rxpa_dir}"
    OUTPUT_VARIABLE _ownership_rxpa_imports FILES ${_ownership_runtime}
    DEPENDS library)
  set(_ownership_rxpa_image "${CMAKE_CURRENT_BINARY_DIR}/ownership-rxpa.rxbin")
  crexx_add_fixture_command(OUTPUT "${_ownership_rxpa_image}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ownership-rxpa.rxas"
    COMMAND $<TARGET_FILE:rxc> -x --no-exe-import -i "${_ownership_rxpa_dir}"
      -o "${CMAKE_CURRENT_BINARY_DIR}/ownership-rxpa"
      "${_ownership_experiments}/rexx/ownership-rxpa.crexx"
    COMMAND $<TARGET_FILE:rxas> "${CMAKE_CURRENT_BINARY_DIR}/ownership-rxpa"
    DEPENDS rxc rxas levell_ownership_rxpa levell_ownership_rxpa_imports
      ${_ownership_rxpa_imports} $<TARGET_FILE:levell_ownership_rxpa>
      "${_ownership_experiments}/rexx/ownership-rxpa.crexx" VERBATIM)
  add_custom_target(levell_ownership_rxpa_prep DEPENDS "${_ownership_rxpa_image}")
  set(_ownership_bulk_args --size 32 --case feedback --algorithm worklist
    --index dense --counts 1 --iterations 2 --checks 1)
  add_test(NAME levell_ownership_bulk_C
    COMMAND $<TARGET_FILE:levell_ownership_bulk_direct> ${_ownership_bulk_args})
  add_test(NAME levell_ownership_bulk_RXPA
    COMMAND $<TARGET_FILE:rxbvm> --no-autoload --provider-path "${_ownership_rxpa_dir}"
      "${_ownership_rxpa_image}" ${_ownership_runtime} -a ${_ownership_bulk_args})
  set_tests_properties(levell_ownership_bulk_C levell_ownership_bulk_RXPA PROPERTIES
    PASS_REGULAR_EXPRESSION "OWNERSHIP_BULK[|]engine=(C|RXPA)[|]status=ok.*[|]failures=0"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 120 LABELS "level-l;research;ownership;component")
  crexx_register_test_prep_targets(TESTS levell_ownership_bulk_C
    TARGETS levell_ownership_bulk_direct)
  crexx_register_test_prep_targets(TESTS levell_ownership_bulk_RXPA
    TARGETS levell_ownership_rxpa_prep rxbvm)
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
  add_test(NAME levell_ownership_kernel_L_borrowed
    COMMAND $<TARGET_FILE:rxbvm> "${_ownership_borrowed_image}" ${_ownership_runtime} -a ${_ownership_args})
  set_tests_properties(levell_ownership_kernel_L_borrowed PROPERTIES
    PASS_REGULAR_EXPRESSION "OWNERSHIP_KERNEL[|]engine=L[|]status=ok.*[|]storage=packed-borrowed.*[|]failures=0"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 120 LABELS "level-l;research;ownership;component")
  crexx_register_test_prep_targets(TESTS levell_ownership_kernel_L_borrowed
    TARGETS levell_ownership_kernel_borrowed_prep rxbvm)
  add_test(NAME levell_ownership_packed_bounds
    COMMAND $<TARGET_FILE:rxbvm> "${_ownership_bounds_image}" ${_ownership_runtime})
  set_tests_properties(levell_ownership_packed_bounds PROPERTIES
    PASS_REGULAR_EXPRESSION "OWNERSHIP_PACKED_BOUNDS[|]status=ok.*[|]failures=0"
    FAIL_REGULAR_EXPRESSION "FAIL:|PANIC:"
    TIMEOUT 120 LABELS "level-l;research;ownership;component")
  crexx_register_test_prep_targets(TESTS levell_ownership_packed_bounds
    TARGETS levell_ownership_packed_bounds_prep rxbvm)
  include("${_ownership_experiments}/common/ownership-real-targets.cmake")
endif()

# Private current-algorithm controls have no compiler/library build dependency.
# Capture preparation remains explicit so this option cannot start a broad build.
if(CREXX_ENABLE_LIVENESS_CURRENT_CONTROL AND UNIX)
  foreach(_liveness_variant IN ITEMS ordinary counts)
    set(_liveness_suffix "")
    if(_liveness_variant STREQUAL "counts")
      set(_liveness_suffix "_counts")
    endif()
    set(_liveness_graph "levell_liveness_current_graph${_liveness_suffix}")
    add_executable(${_liveness_graph}
      "native/liveness-current-graph.c"
      "native/liveness-current-graph-test.c")
    set_target_properties(${_liveness_graph} PROPERTIES
      C_STANDARD 11 C_STANDARD_REQUIRED YES)
    if(_liveness_variant STREQUAL "counts")
      target_compile_definitions(${_liveness_graph} PRIVATE LCG_COUNTS=1)
    endif()
    add_test(NAME ${_liveness_graph} COMMAND $<TARGET_FILE:${_liveness_graph}>)
    set_tests_properties(${_liveness_graph} PROPERTIES
      PASS_REGULAR_EXPRESSION "LIVENESS_CURRENT_GRAPH[|]checks=6[|]failures=0"
      TIMEOUT 60 LABELS "level-l;research;liveness;component")
    crexx_register_test_prep_targets(TESTS ${_liveness_graph}
      TARGETS ${_liveness_graph})
    # Exercise the same independent graph cells under the C3-only discipline.
    set(_liveness_trusted_graph "levell_liveness_trusted_graph${_liveness_suffix}")
    add_executable(${_liveness_trusted_graph}
      "native/liveness-current-graph.c" "native/liveness-current-graph-test.c")
    set_target_properties(${_liveness_trusted_graph} PROPERTIES
      C_STANDARD 11 C_STANDARD_REQUIRED YES)
    target_compile_definitions(${_liveness_trusted_graph} PRIVATE
      LCG_TRUSTED_TRAVERSAL=1 LCG_BLOCK_CHARGING=1)
    if(_liveness_variant STREQUAL "counts")
      target_compile_definitions(${_liveness_trusted_graph} PRIVATE LCG_COUNTS=1)
    endif()
    add_test(NAME ${_liveness_trusted_graph} COMMAND $<TARGET_FILE:${_liveness_trusted_graph}>)
    set_tests_properties(${_liveness_trusted_graph} PROPERTIES
      PASS_REGULAR_EXPRESSION "LIVENESS_CURRENT_GRAPH[|]checks=6[|]failures=0"
      TIMEOUT 60 LABELS "level-l;research;liveness;component")
    crexx_register_test_prep_targets(TESTS ${_liveness_trusted_graph}
      TARGETS ${_liveness_trusted_graph})
    foreach(_liveness_algorithm IN ITEMS current binding_demand typed_catalog trusted_traversal)
      set(_liveness_direct "levell_liveness_${_liveness_algorithm}${_liveness_suffix}")
      add_executable(${_liveness_direct}
        "native/liveness-current-direct.c"
        "native/liveness-current-packet.c"
        "native/liveness-current-graph.c"
        "native/liveness-current.c"
        "native/liveness-current-catalog.c")
      target_include_directories(${_liveness_direct} PRIVATE
        "${CMAKE_SOURCE_DIR}/third_party/utf8" "${CMAKE_SOURCE_DIR}/tools")
      set_target_properties(${_liveness_direct} PROPERTIES
        C_STANDARD 11 C_STANDARD_REQUIRED YES)
      if(NOT _liveness_algorithm STREQUAL "current")
        target_compile_definitions(${_liveness_direct} PRIVATE LC_BINDING_DEMAND=1)
      endif()
      if(_liveness_algorithm STREQUAL "typed_catalog" OR
         _liveness_algorithm STREQUAL "trusted_traversal")
        target_compile_definitions(${_liveness_direct} PRIVATE LC_TYPED_CATALOG=1)
      endif()
      if(_liveness_algorithm STREQUAL "trusted_traversal")
        target_compile_definitions(${_liveness_direct} PRIVATE LCG_TRUSTED_TRAVERSAL=1)
      endif()
      if(_liveness_variant STREQUAL "counts")
        target_compile_definitions(${_liveness_direct} PRIVATE
          LC_COUNTS=1 LCG_COUNTS=1)
      endif()
    endforeach()
  endforeach()
  # Coarse cost attribution is deliberately separate from ordinary timing.
  foreach(_liveness_algorithm IN ITEMS binding_demand typed_catalog trusted_traversal)
    set(_liveness_phases "levell_liveness_${_liveness_algorithm}_phases")
    add_executable(${_liveness_phases}
      "native/liveness-current-direct.c" "native/liveness-current-packet.c"
      "native/liveness-current-graph.c" "native/liveness-current.c"
      "native/liveness-current-catalog.c")
    target_include_directories(${_liveness_phases} PRIVATE
      "${CMAKE_SOURCE_DIR}/third_party/utf8" "${CMAKE_SOURCE_DIR}/tools")
    set_target_properties(${_liveness_phases} PROPERTIES
      C_STANDARD 11 C_STANDARD_REQUIRED YES)
    target_compile_definitions(${_liveness_phases} PRIVATE
      LC_BINDING_DEMAND=1 LC_PHASE_TIMERS=1)
    if(_liveness_algorithm STREQUAL "typed_catalog" OR
       _liveness_algorithm STREQUAL "trusted_traversal")
      target_compile_definitions(${_liveness_phases} PRIVATE LC_TYPED_CATALOG=1)
    endif()
    if(_liveness_algorithm STREQUAL "trusted_traversal")
      target_compile_definitions(${_liveness_phases} PRIVATE LCG_TRUSTED_TRAVERSAL=1)
    endif()
  endforeach()
  add_executable(levell_liveness_capture
    "native/liveness-current-direct.c"
    "native/liveness-current-packet.c"
    "native/liveness-current-graph.c")
  target_compile_definitions(levell_liveness_capture PRIVATE LC_PACKET_ONLY=1)
  set_target_properties(levell_liveness_capture PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED YES)
endif()

crexx_finalize_directory_qa_tiers()
