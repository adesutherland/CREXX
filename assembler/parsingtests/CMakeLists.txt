function(add_rxas_parser_test NAME SOURCE GOLDEN SCRIPT)
    set(parser rxas-boot)
    if(ARGC GREATER 4)
        set(parser "${ARGV4}")
    endif()
    set(_script "${CMAKE_CURRENT_BINARY_DIR}/${CREXX_TEST_CONFIG_DIR}${NAME}.cmake")
    set(_content "")
    string(APPEND _content
            "execute_process(\n"
            "  COMMAND \"$<TARGET_FILE:parser_tester>\" -q -p \"$<TARGET_FILE:${parser}>\" -s \"${SOURCE}\" \"${SCRIPT}\"\n"
            "  WORKING_DIRECTORY \"${CMAKE_CURRENT_BINARY_DIR}\"\n"
            "  OUTPUT_VARIABLE out\n"
            "  ERROR_VARIABLE err\n"
            "  RESULT_VARIABLE res\n"
            ")\n")
    string(APPEND _content
            "if(NOT res EQUAL 0)\n"
            "  message(FATAL_ERROR \"parser_tester failed with exit code \${res}\\nSTDERR:\\n\${err}\\nSTDOUT:\\n\${out}\")\n"
            "endif()\n"
            "string(REPLACE \"\\r\\n\" \"\\n\" out \"\${out}\")\n"
            "string(REGEX REPLACE \"(^|\\n)STATUS: [^\\n]*(\\n|$)\" \"\\\\1\" out \"\${out}\")\n"
            "file(READ \"${GOLDEN}\" golden)\n"
            "string(REPLACE \"\\r\\n\" \"\\n\" golden \"\${golden}\")\n"
            "if(NOT out STREQUAL golden)\n"
            "  message(FATAL_ERROR \"Output mismatch for ${NAME}\\nExpected:\\n\${golden}\\nGot:\\n\${out}\\nSTDERR:\\n\${err}\")\n"
            "endif()\n")
    file(GENERATE OUTPUT "${_script}" CONTENT "${_content}")

    add_test(NAME ${NAME}
             COMMAND ${CMAKE_COMMAND} -P "${_script}")
endfunction()

include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)

add_rxas_parser_test(test_rxas_01_init
        "${CMAKE_CURRENT_SOURCE_DIR}/test_01_init.rxas"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_01_init.golden"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_01_init.txt")

add_rxas_parser_test(test_rxas_02_edits
        "${CMAKE_CURRENT_SOURCE_DIR}/test_01_init.rxas"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_02_edits.golden"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_02_edits.txt")

add_rxas_parser_test(test_rxas_03_token_types
        "${CMAKE_CURRENT_SOURCE_DIR}/test_03_token_types.rxas"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_03_token_types.golden"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_03_token_types.txt")

add_rxas_parser_test(test_rxas_04_errors
        "${CMAKE_CURRENT_SOURCE_DIR}/test_04_errors.rxas"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_04_errors.golden"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_04_errors.txt")

# The installed frontend forwards editor requests to the native service.
foreach(case IN ITEMS 03_token_types 04_errors)
    set(fixture "${CMAKE_CURRENT_SOURCE_DIR}/test_${case}")
    add_rxas_parser_test("test_rxas_${case}_product"
            "${fixture}.rxas" "${fixture}.golden" "${fixture}.txt" rxas)
endforeach()

foreach(assembler IN ITEMS rxas rxas-boot)
    foreach(contract IN ITEMS reject_non_source_mnemonics constant_aliases)
        set(name "${assembler}_${contract}")
        add_test(NAME "${name}" COMMAND "${CMAKE_COMMAND}"
            "-DRXAS=$<TARGET_FILE:${assembler}>" "-DASSEMBLER=${assembler}"
            "-DWORKING_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/${assembler}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/${contract}.cmake")
        crexx_register_test_prep_targets(TESTS "${name}" TARGETS "${assembler}")
    endforeach()
endforeach()

crexx_label_smoke_tests(
        test_rxas_01_init
        test_rxas_03_token_types
        test_rxas_04_errors
        test_rxas_03_token_types_product
        test_rxas_04_errors_product
        rxas_reject_non_source_mnemonics
        rxas_constant_aliases
        PREP_TARGETS parser_tester rxas-boot rxas
)

crexx_register_test_prep_targets(TESTS test_rxas_02_edits TARGETS parser_tester rxas-boot)

crexx_finalize_directory_qa_tiers()
