cmake_minimum_required(VERSION 3.24)

add_subdirectory(common)
# Stage 1 also configures levelb. Register this binary directory separately
# so QA and tool dependency traversal visit the product targets exactly once.
crexx_add_staged_subdirectory(levelb)
add_subdirectory(levelc)
add_subdirectory(levelg)

if(BUILD_TESTING AND TARGET rxbvm AND TARGET qa-driver-qa_common)
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxTestModes.cmake")
  include("${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake")
  crexx_schedule_directory_qa_tier_finalization()

  set(_bg_test_dir "${CMAKE_CURRENT_BINARY_DIR}/tests")
  file(MAKE_DIRECTORY "${_bg_test_dir}")
  set(_bg_test_src "${CMAKE_CURRENT_SOURCE_DIR}/common/tests/check_bg_shared_contracts.crexx")
  crexx_add_tool_command(
    OUTPUT "${_bg_test_dir}/check_bg_shared_contracts.rxbin"
           "${_bg_test_dir}/check_bg_shared_contracts.rxas"
    COMMAND $<TARGET_FILE:rxc-b> -x --no-exe-import
      -i "${CREXX_QA_DRIVERS}/imports"
      -i "${CREXX_QA_DRIVERS}/qa_common"
      -o "${_bg_test_dir}/check_bg_shared_contracts"
      "${_bg_test_src}"
    COMMAND $<TARGET_FILE:rxas> -o "${_bg_test_dir}/check_bg_shared_contracts"
      "${_bg_test_dir}/check_bg_shared_contracts"
    DEPENDS rxc-b rxas qa-driver-qa_common qa_driver_imports
      "${CREXX_QA_DRIVERS}/qa_common/qa_common.rxbin"
      "${_bg_test_src}"
    VERBATIM)
  add_custom_target(bg_shared_contracts_test_image
    DEPENDS "${_bg_test_dir}/check_bg_shared_contracts.rxbin"
      qa-driver-qa_common library fs)

  foreach(_vm rxbvm rxtvm)
    if(TARGET ${_vm})
      set(_bg_tname "bg_shared_contracts_${_vm}")
      add_test(NAME ${_bg_tname}
        COMMAND $<TARGET_FILE:${_vm}> --no-autoload
          "${_bg_test_dir}/check_bg_shared_contracts.rxbin"
          "${CREXX_QA_DRIVERS}/qa_common/qa_common.rxbin"
          "${CMAKE_BINARY_DIR}/bin/library.rxbin"
          $<TARGET_FILE:fs> -a
          --bin "${CMAKE_BINARY_DIR}/bin"
          --root "${CMAKE_SOURCE_DIR}"
          --vm "$<TARGET_FILE:${_vm}>"
          --work "${_bg_test_dir}/work-${_vm}")
      set_tests_properties(${_bg_tname} PROPERTIES
        PASS_REGULAR_EXPRESSION "BG_SHARED_CONTRACTS[|]checks=[0-9]+[|]failures=0"
        FAIL_REGULAR_EXPRESSION "FAIL[|]|PANIC:"
        TIMEOUT 0
        LABELS "level-l;levelb;levelg;compiler;smoke")
      crexx_label_smoke_tests(${_bg_tname}
        PREP_TARGETS bg_shared_contracts_test_image rxc-boot rxc-b rxc-g llgdynamic
          rxas rxlink library classlib rxfnsg rxfnsl rxfnsl_analysis rxfnsl_rxas rxfnsl_execute
          fs ${_vm})
    endif()
  endforeach()
endif()
