# VM-RETAIN-01 focused native/embedding fixtures. No broad benchmark aggregate.
crexx_add_tool_command(OUTPUT vm_retained_storage.rxbin
  COMMAND $<TARGET_FILE:rxas> -o vm_retained_storage
    "${CMAKE_SOURCE_DIR}/tests/performance/vm_retained_storage.rxas"
  DEPENDS rxas "${CMAKE_SOURCE_DIR}/tests/performance/vm_retained_storage.rxas"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "Assembling retained-storage Release controls" VERBATIM)
add_custom_target(vm_retained_storage_bin DEPENDS vm_retained_storage.rxbin)

# test_vm_reaper.c inspects baselocals[1] after the frame retires. Preserve
# the authored CALL destination even when the program never reads it again.
crexx_add_tool_command(OUTPUT tests_vm_reaper.rxbin
  COMMAND $<TARGET_FILE:rxas> -n -o tests_vm_reaper
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_vm_reaper.rxas"
  DEPENDS rxas "${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_vm_reaper.rxas"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "Assembling continuous frame pressure-relief regression" VERBATIM)
add_custom_target(vm_reaper_fixture_bin DEPENDS tests_vm_reaper.rxbin)

function(crexx_configure_vm_reaper_driver target)
  target_include_directories(${target} PRIVATE
    "${CMAKE_SOURCE_DIR}/interpreter" "${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin"
    "${CMAKE_SOURCE_DIR}/interpreter/rxvml" "${CMAKE_SOURCE_DIR}/assembler"
    "${CMAKE_SOURCE_DIR}/binutils/include" "${CMAKE_SOURCE_DIR}/rxpa"
    "${CMAKE_SOURCE_DIR}/platform" "${CMAKE_SOURCE_DIR}/third_party/avl_tree"
    "${CMAKE_SOURCE_DIR}/third_party/utf8")
  target_link_libraries(${target} Threads::Threads)
  if(CREXX_VM_PROFILING)
    target_compile_definitions(${target} PRIVATE CREXX_VM_PROFILING=1)
  endif()
endfunction()

foreach(_reaper_engine rxbvm rxtvm)
  if(NOT TARGET ${_reaper_engine}_core_objects)
    continue()
  endif()
  set(_reaper_bench vm_reaper_bench_${_reaper_engine})
  add_executable(${_reaper_bench} EXCLUDE_FROM_ALL
    tests/test_vm_reaper_bench.c rxvml.c
    $<TARGET_OBJECTS:${_reaper_engine}_core_objects>)
  crexx_configure_vm_reaper_driver(${_reaper_bench})
  target_link_libraries(${_reaper_bench}
    rxvmplugin mc_decimal_manual avl_tree rxpa rxvmref rxbin)
  crexx_enable_vm_platform(${_reaper_bench})
  if(_reaper_engine STREQUAL "rxbvm")
    target_compile_definitions(${_reaper_bench} PRIVATE NTHREADED=1)
  endif()
  add_dependencies(${_reaper_bench} vm_retained_storage_bin)

  set(_reaper_test vm_reaper_${_reaper_engine})
  add_executable(${_reaper_test} tests/test_vm_reaper.c rxvml.c
    $<TARGET_OBJECTS:${_reaper_engine}_core_objects>)
  crexx_configure_vm_reaper_driver(${_reaper_test})
  target_link_libraries(${_reaper_test}
    rxvmplugin mc_decimal_manual avl_tree rxpa rxvmref rxbin)
  crexx_enable_vm_platform(${_reaper_test})
  if(_reaper_engine STREQUAL "rxbvm")
    target_compile_definitions(${_reaper_test} PRIVATE NTHREADED=1)
  endif()
  add_dependencies(${_reaper_test} vm_reaper_fixture_bin)
  add_test(NAME ${_reaper_test} COMMAND $<TARGET_FILE:${_reaper_test}>
    "${CMAKE_CURRENT_BINARY_DIR}/tests_vm_reaper.rxbin")
  set_tests_properties(${_reaper_test} PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE
    PASS_REGULAR_EXPRESSION "PASS: VM retained frame pressure relief"
    LABELS "interpreter;ownership;retained-storage")
  crexx_register_test_prep_targets(TESTS ${_reaper_test}
    TARGETS ${_reaper_test} vm_reaper_fixture_bin)
endforeach()
