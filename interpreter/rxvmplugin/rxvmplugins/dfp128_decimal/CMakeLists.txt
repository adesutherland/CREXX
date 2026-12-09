cmake_minimum_required(VERSION 3.24)

project(dfp128_decimal C)

set(CMAKE_C_STANDARD 99)

include(${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin/RxvmPluginFunction.cmake)

set(_dfp128_decnum_dir "${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin/rxvmplugins/mc_decimal/decnumber")
set(_dfp128_sources
        dfp128_decimal.c
        "${_dfp128_decnum_dir}/decQuad.c"
        "${_dfp128_decnum_dir}/decDouble.c"
        "${_dfp128_decnum_dir}/decimal64.c"
        "${_dfp128_decnum_dir}/decimal128.c")

set(_dfp128_inc
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/interpreter
        ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin
        ${_dfp128_decnum_dir}
        ${CMAKE_SOURCE_DIR}/third_party/utf8
        ${CMAKE_SOURCE_DIR}/platform
        ${CMAKE_SOURCE_DIR}/binutils/include)

add_dynamic_rxvmplugin_target(dfp128_decimal_dynamic ${_dfp128_sources})
target_include_directories(dfp128_decimal_dynamic PRIVATE ${_dfp128_inc})
target_link_libraries(dfp128_decimal_dynamic decnumber ${CREXX_MATH_LIBRARY})
set_target_properties(dfp128_decimal_dynamic PROPERTIES OUTPUT_NAME dfp128_decimal)

add_static_rxvmplugin_target(dfp128_decimal_manual ${_dfp128_sources})
target_include_directories(dfp128_decimal_manual PRIVATE ${_dfp128_inc})
target_link_libraries(dfp128_decimal_manual decnumber ${CREXX_MATH_LIBRARY})
target_compile_definitions(dfp128_decimal_manual PRIVATE MANUAL_PLUGIN_LINK)

add_executable(dfp128_decimal_tests dfp128_decimal_tests.c)
set_target_properties(dfp128_decimal_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
target_include_directories(dfp128_decimal_tests PRIVATE ${_dfp128_inc})
target_link_libraries(dfp128_decimal_tests rxvmplugin dfp128_decimal_manual decnumber ${CREXX_MATH_LIBRARY})

enable_testing()

add_test(NAME dfp128_decimal_selftest COMMAND dfp128_decimal_tests)
add_test(NAME dfp128_decimal_full_tests
         COMMAND $<TARGET_FILE:mc_decimal_full_tests> rxvm_dfp128_decimal)
set_tests_properties(dfp128_decimal_full_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

crexx_register_test_prep_targets(TESTS dfp128_decimal_selftest TARGETS dfp128_decimal_tests)
crexx_register_test_prep_targets(TESTS dfp128_decimal_full_tests TARGETS mc_decimal_full_tests dfp128_decimal_dynamic)

crexx_finalize_directory_qa_tiers()

crexx_install_targets(dfp128_decimal_dynamic dfp128_decimal_manual)
