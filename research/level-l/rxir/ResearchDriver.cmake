# Optional source-to-execution development consumer. Reuse an explicitly
# selected prepared frontend closure instead of rebuilding the whole SDK.
set(CREXX_RXIR_SEED_BUILD "" CACHE PATH "Prepared C/G research compiler build for the RXIR PoC")
if(NOT CREXX_RXIR_SEED_BUILD)
  message(STATUS "RXIR native tool selected; set CREXX_RXIR_SEED_BUILD for the source-to-execution check")
  return()
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(_rxir_seed "${CREXX_RXIR_SEED_BUILD}")
set(_rxir_seed_imports "${_rxir_seed}/research/level-l/compilers/test-support/opt/imports-lltestfrontend")
file(GLOB _rxir_images CONFIGURE_DEPENDS "${_rxir_seed_imports}/*.rxbin")
if(NOT _rxir_images)
  message(FATAL_ERROR "CREXX_RXIR_SEED_BUILD requires the prepared mixed C/G frontend import closure")
endif()
list(APPEND _rxir_images "${_rxir_seed}/langtools/common/llfileoutput.rxbin")
set(_rxir_tools)
set(_rxir_tool_deps)
foreach(_tool rxc rxas rxlink rxtvm)
  if(TARGET ${_tool})
    set(_rxir_${_tool} "$<TARGET_FILE:${_tool}>")
    list(APPEND _rxir_tool_deps ${_tool})
  else()
    set(_rxir_${_tool} "${_rxir_seed}/bin/${_tool}")
    if(NOT EXISTS "${_rxir_${_tool}}")
      message(FATAL_ERROR "Missing RXIR seed tool ${_rxir_${_tool}}")
    endif()
  endif()
endforeach()
if(TARGET fs)
  set(_rxir_fs "$<TARGET_FILE:fs>")
  list(APPEND _rxir_tool_deps fs)
else()
  set(_rxir_fs "${_rxir_seed}/bin/rxfs.rxplugin")
endif()
if(TARGET llcontract)
  set(_rxir_contract "$<TARGET_FILE:llcontract>")
  list(APPEND _rxir_tool_deps llcontract)
else()
  set(_rxir_contract "${_rxir_seed}/bin/providers/rxcontract.rxplugin")
endif()
if(TARGET cstream)
  set(_rxir_cstream "$<TARGET_FILE:cstream>")
  list(APPEND _rxir_tool_deps cstream)
else()
  set(_rxir_cstream "${_rxir_seed}/bin/providers/rxcstream.rxplugin")
endif()

set(_rxir_imports "${CMAKE_CURRENT_BINARY_DIR}/research-imports")
set(_rxir_runtime "${CMAKE_CURRENT_BINARY_DIR}/runtime")
set(_rxir_runtime_images)
foreach(_name library rxfnsl rxfnsl-analysis rxfnsl-rxas rxfnsc classlib rxunicode-core)
  list(APPEND _rxir_runtime_images "${_rxir_seed}/bin/${_name}.rxbin")
endforeach()
foreach(_language c g)
  list(APPEND _rxir_runtime_images "${_rxir_seed}/research/level-l/compilers/frontends/ll${_language}grammar.rxbin")
endforeach()
list(APPEND _rxir_runtime_images "${_rxir_seed}/research/level-l/compilers/backend/opt/llctarget.rxbin")
foreach(_input IN LISTS _rxir_images _rxir_runtime_images)
  if(NOT EXISTS "${_input}")
    message(FATAL_ERROR "Incomplete prepared RXIR seed: ${_input}")
  endif()
endforeach()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/research-inputs.stamp"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_rxir_imports}" "${_rxir_runtime}" "${CMAKE_CURRENT_BINARY_DIR}/providers"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_rxir_images} "${_rxir_imports}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_rxir_fs}" "${_rxir_imports}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_rxir_fs}" "${_rxir_runtime}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_rxir_runtime_images} "${_rxir_runtime}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_rxir_contract}" "${CMAKE_CURRENT_BINARY_DIR}/providers/rxcontract.rxplugin"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_rxir_cstream}" "${CMAKE_CURRENT_BINARY_DIR}/providers/rxcstream.rxplugin"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_rxir_runtime}/providers"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_rxir_cstream}" "${_rxir_runtime}/providers/rxcstream.rxplugin"
  COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_CURRENT_BINARY_DIR}/research-inputs.stamp"
  DEPENDS ${_rxir_images} ${_rxir_runtime_images} "${_rxir_fs}" "${_rxir_contract}" "${_rxir_cstream}"
  VERBATIM)
set(_rxir_driver "${CMAKE_CURRENT_BINARY_DIR}/rxir-research")
add_custom_command(OUTPUT "${_rxir_driver}.rxas" "${_rxir_driver}.rxbin"
  COMMAND "${_rxir_rxc}" -n -x --no-exe-import -i "${_rxir_imports}"
    -o "${_rxir_driver}" "${CMAKE_CURRENT_SOURCE_DIR}/driver/rxir-research.crexx"
  COMMAND "${_rxir_rxas}" -n "${_rxir_driver}"
  DEPENDS ${_rxir_tool_deps} "${CMAKE_CURRENT_BINARY_DIR}/research-inputs.stamp"
    "${CMAKE_CURRENT_SOURCE_DIR}/driver/rxir-research.crexx"
  VERBATIM)
add_custom_command(OUTPUT "${_rxir_driver}-linked.rxbin"
  COMMAND "${_rxir_rxlink}" -o "${_rxir_driver}-linked"
    "${_rxir_driver}.rxbin" ${_rxir_images}
  DEPENDS "${_rxir_driver}.rxbin" ${_rxir_images} "${_rxir_fs}"
  VERBATIM)
add_custom_target(rxir-research-driver DEPENDS "${_rxir_driver}-linked.rxbin")
set(_rxir_diagnostic "${CMAKE_CURRENT_BINARY_DIR}/rxir-diagnose")
add_custom_command(OUTPUT "${_rxir_diagnostic}.rxas" "${_rxir_diagnostic}.rxbin"
  COMMAND "${_rxir_rxc}" -n -x --no-exe-import -i "${_rxir_imports}"
    -o "${_rxir_diagnostic}" "${CMAKE_CURRENT_SOURCE_DIR}/driver/rxir-diagnose.crexx"
  COMMAND "${_rxir_rxas}" -n "${_rxir_diagnostic}"
  DEPENDS ${_rxir_tool_deps} "${CMAKE_CURRENT_BINARY_DIR}/research-inputs.stamp"
    "${CMAKE_CURRENT_SOURCE_DIR}/driver/rxir-diagnose.crexx"
  VERBATIM)
add_custom_command(OUTPUT "${_rxir_diagnostic}-linked.rxbin"
  COMMAND "${_rxir_rxlink}" -o "${_rxir_diagnostic}-linked"
    "${_rxir_diagnostic}.rxbin" ${_rxir_images}
  DEPENDS "${_rxir_diagnostic}.rxbin" ${_rxir_images}
  VERBATIM)
add_custom_target(rxir-diagnostic-bridge DEPENDS "${_rxir_diagnostic}-linked.rxbin")
if(UNIX AND TARGET rxbin)
  add_executable(rxir-native-import-control EXCLUDE_FROM_ALL tests/native-import-control.c)
  target_compile_features(rxir-native-import-control PRIVATE c_std_99)
  target_link_libraries(rxir-native-import-control PRIVATE rxbin)
endif()
set(_rxir_check "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-poc.py"
  --vm "${_rxir_rxtvm}" --driver "${_rxir_driver}-linked.rxbin"
  --rxir-opt "$<TARGET_FILE:rxir-opt>" --rxas "${_rxir_rxas}" --rxlink "${_rxir_rxlink}"
  --imports "${_rxir_runtime}" --runtime-dir "${_rxir_runtime}")
add_custom_target(check-rxir-poc COMMAND ${_rxir_check}
  DEPENDS rxir-opt rxir-research-driver USES_TERMINAL VERBATIM)
if(BUILD_TESTING)
  add_test(NAME rxir_poc_e2e COMMAND ${_rxir_check})
  set_tests_properties(rxir_poc_e2e PROPERTIES TIMEOUT 600 LABELS "level-l;rxir;development")
  if(COMMAND crexx_register_test_prep_targets)
    crexx_register_test_prep_targets(TESTS rxir_poc_e2e TARGETS rxir-opt rxir-research-driver)
  endif()
endif()
