include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)

add_test(NAME crexx_native_stack
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/native_stack.cmake")
set_tests_properties(crexx_native_stack PROPERTIES LABELS "driver;regression")

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/rexx_src/headerless_simple.crx
               ${CMAKE_CURRENT_BINARY_DIR}/headerless_simple.crx
               COPYONLY)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/rexx_src/headerless_levelc.rexx
               ${CMAKE_CURRENT_BINARY_DIR}/headerless_levelc.rexx
               COPYONLY)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/rexx_src/explicit_header.crexx
               ${CMAKE_CURRENT_BINARY_DIR}/explicit_header.crexx
               COPYONLY)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/rexx_src/rxunicode_default_runtime.crexx
               ${CMAKE_CURRENT_BINARY_DIR}/rxunicode_default_runtime.crexx
               COPYONLY)
configure_file(${CMAKE_SOURCE_DIR}/driver/crxc.rexx
               ${CMAKE_CURRENT_BINARY_DIR}/crxc.rexx
               COPYONLY)

set(CREXX_BIN_TEST_RESOURCE_LOCK "crexx_bin_workspace")

set(CREXX_HELP_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_help_smoke.cmake")
set(CREXX_HELP_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_HELP_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx help invocation failed: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_HELP_SMOKE_CONTENT "string(FIND \"\${out}\" \"Arguments are:\" pos)\n")
string(APPEND CREXX_HELP_SMOKE_CONTENT "if(pos EQUAL -1)\n  message(FATAL_ERROR \"Missing help banner in output: \\n\${out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_HELP_SMOKE_SCRIPT}" CONTENT "${CREXX_HELP_SMOKE_CONTENT}")

add_test(NAME crexx_help_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_HELP_SMOKE_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_test(NAME crexx_build_dispatch
    COMMAND ${CMAKE_COMMAND}
        "-DCREXX=$<TARGET_FILE:crexx>"
        "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/build_dispatch_ws"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/crexx_build_dispatch.cmake")
set_tests_properties(crexx_build_dispatch PROPERTIES
    PASS_REGULAR_EXPRESSION "CREXX_BUILD_DISPATCH[|]PASS"
    LABELS "driver;rxbuild;regression" TIMEOUT 0
    CREXX_PREP_TARGETS "crexx;rxbuild")

set(CREXX_HEADERLESS_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_headerless_smoke.cmake")
set(CREXX_HEADERLESS_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"${CMAKE_CURRENT_BINARY_DIR}/headerless_simple.crx\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_HEADERLESS_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx headerless script failed: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_HEADERLESS_SMOKE_CONTENT "if(NOT out STREQUAL \"HELLO\\n\")\n  message(FATAL_ERROR \"Unexpected headerless output. Got: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_HEADERLESS_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"-verbose2\" \"${CMAKE_CURRENT_BINARY_DIR}/headerless_simple.crx\" OUTPUT_VARIABLE verbose_out ERROR_VARIABLE verbose_err RESULT_VARIABLE verbose_res)\n")
string(APPEND CREXX_HEADERLESS_SMOKE_CONTENT "if(NOT verbose_res EQUAL 0)\n  message(FATAL_ERROR \"crexx verbose headerless .crx smoke failed.\\nstdout:\\n\${verbose_out}\\nstderr:\\n\${verbose_err}\")\nendif()\n")
string(APPEND CREXX_HEADERLESS_SMOKE_CONTENT "string(FIND \"\${verbose_out}\" \"--level levelb\" levelb_pos)\n")
string(APPEND CREXX_HEADERLESS_SMOKE_CONTENT "if(NOT levelb_pos EQUAL -1)\n  message(FATAL_ERROR \"crexx forced headerless .crx through Level B. Got: \\n\${verbose_out}\")\nendif()\n")
string(APPEND CREXX_HEADERLESS_SMOKE_CONTENT "string(FIND \"\${verbose_out}\" \"--import rxfnsb\" import_pos)\n")
string(APPEND CREXX_HEADERLESS_SMOKE_CONTENT "if(NOT import_pos EQUAL -1)\n  message(FATAL_ERROR \"crexx injected rxfnsb for headerless .crx. Got: \\n\${verbose_out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_HEADERLESS_SMOKE_SCRIPT}" CONTENT "${CREXX_HEADERLESS_SMOKE_CONTENT}")

add_test(NAME crexx_headerless_simple_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_HEADERLESS_SMOKE_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_HEADERLESS_REXX_LEVELC_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_headerless_rexx_levelc_smoke.cmake")
set(CREXX_HEADERLESS_REXX_LEVELC_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"${CMAKE_CURRENT_BINARY_DIR}/headerless_levelc.rexx\" OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE res)\n")
string(APPEND CREXX_HEADERLESS_REXX_LEVELC_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx headerless .rexx Level C smoke failed.\\nstdout:\\n\${out}\\nstderr:\\n\${err}\")\nendif()\n")
string(APPEND CREXX_HEADERLESS_REXX_LEVELC_CONTENT "if(NOT out STREQUAL \"3\\n\")\n  message(FATAL_ERROR \"Unexpected headerless .rexx Level C output. Got: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_HEADERLESS_REXX_LEVELC_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"-verbose2\" \"${CMAKE_CURRENT_BINARY_DIR}/headerless_levelc.rexx\" OUTPUT_VARIABLE verbose_out ERROR_VARIABLE verbose_err RESULT_VARIABLE verbose_res)\n")
string(APPEND CREXX_HEADERLESS_REXX_LEVELC_CONTENT "if(NOT verbose_res EQUAL 0)\n  message(FATAL_ERROR \"crexx verbose headerless .rexx Level C smoke failed.\\nstdout:\\n\${verbose_out}\\nstderr:\\n\${verbose_err}\")\nendif()\n")
string(APPEND CREXX_HEADERLESS_REXX_LEVELC_CONTENT "string(FIND \"\${verbose_out}\" \"--level levelb\" levelb_pos)\n")
string(APPEND CREXX_HEADERLESS_REXX_LEVELC_CONTENT "if(NOT levelb_pos EQUAL -1)\n  message(FATAL_ERROR \"crexx forced headerless .rexx through Level B. Got: \\n\${verbose_out}\")\nendif()\n")
string(APPEND CREXX_HEADERLESS_REXX_LEVELC_CONTENT "string(FIND \"\${verbose_out}\" \"--import rxfnsb\" import_pos)\n")
string(APPEND CREXX_HEADERLESS_REXX_LEVELC_CONTENT "if(NOT import_pos EQUAL -1)\n  message(FATAL_ERROR \"crexx injected rxfnsb for headerless .rexx. Got: \\n\${verbose_out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_HEADERLESS_REXX_LEVELC_SCRIPT}" CONTENT "${CREXX_HEADERLESS_REXX_LEVELC_CONTENT}")

add_test(NAME crexx_headerless_rexx_levelc_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_HEADERLESS_REXX_LEVELC_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_EXPLICIT_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_explicit_smoke.cmake")
set(CREXX_EXPLICIT_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"${CMAKE_CURRENT_BINARY_DIR}/explicit_header.crexx\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_EXPLICIT_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx explicit-header script failed: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_EXPLICIT_SMOKE_CONTENT "if(NOT out STREQUAL \"EXPLICIT\\n\")\n  message(FATAL_ERROR \"Unexpected explicit-header output. Got: \\n\${out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_EXPLICIT_SMOKE_SCRIPT}" CONTENT "${CREXX_EXPLICIT_SMOKE_CONTENT}")

add_test(NAME crexx_explicit_header_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_EXPLICIT_SMOKE_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_RXUNICODE_DEFAULT_RUNTIME_SCRIPT
    "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_rxunicode_default_runtime.cmake")
set(CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT
    "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"${CMAKE_CURRENT_BINARY_DIR}/rxunicode_default_runtime.crexx\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT
    "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx default rxunicode runtime failed: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT
    "if(NOT out STREQUAL \"1\\n\")\n  message(FATAL_ERROR \"Unexpected default rxunicode output. Got: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT
    "execute_process(COMMAND \"$<TARGET_FILE:rxvme>\" \"${CMAKE_CURRENT_BINARY_DIR}/rxunicode_default_runtime.rxbin\" -a OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT
    "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"rxvme embedded rxunicode runtime failed: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT
    "if(NOT out STREQUAL \"1\\n\")\n  message(FATAL_ERROR \"Unexpected embedded rxunicode output. Got: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT
    "execute_process(COMMAND \"$<TARGET_FILE:rxbvme>\" \"${CMAKE_CURRENT_BINARY_DIR}/rxunicode_default_runtime.rxbin\" -a OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT
    "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"rxbvme embedded rxunicode runtime failed: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT
    "if(NOT out STREQUAL \"1\\n\")\n  message(FATAL_ERROR \"Unexpected embedded rxbvme rxunicode output. Got: \\n\${out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_RXUNICODE_DEFAULT_RUNTIME_SCRIPT}"
     CONTENT "${CREXX_RXUNICODE_DEFAULT_RUNTIME_CONTENT}")

add_test(NAME crexx_rxunicode_default_runtime
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_RXUNICODE_DEFAULT_RUNTIME_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_ARGS_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_args_smoke.cmake")
set(CREXX_ARGS_SMOKE_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/args_smoke_ws\")\n")
string(APPEND CREXX_ARGS_SMOKE_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
string(APPEND CREXX_ARGS_SMOKE_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
string(APPEND CREXX_ARGS_SMOKE_CONTENT "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_if_different \"${CMAKE_CURRENT_SOURCE_DIR}/rexx_src/args_echo.crexx\" \"\${work}/args_echo.crexx\" RESULT_VARIABLE res)\n")
string(APPEND CREXX_ARGS_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"Failed to stage args smoke source\")\nendif()\n")
string(APPEND CREXX_ARGS_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"args_echo.crexx\" \"--args\" \"alpha beta\" \"and&&pipes|stay\" \"two  spaces\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE res)\n")
string(APPEND CREXX_ARGS_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx args smoke failed.\\nstdout:\\n\${out}\\nstderr:\\n\${err}\")\nendif()\n")
string(APPEND CREXX_ARGS_SMOKE_CONTENT "string(REPLACE \"\\r\" \"\" out_normalized \"\${out}\")\n")
string(APPEND CREXX_ARGS_SMOKE_CONTENT "if(NOT out_normalized STREQUAL [=[3\n[alpha beta]\n[and&&pipes|stay]\n[two  spaces]\n]=])\n  message(FATAL_ERROR \"Unexpected crexx args output. Got:\\n\${out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_ARGS_SMOKE_SCRIPT}" CONTENT "${CREXX_ARGS_SMOKE_CONTENT}")

add_test(NAME crexx_args_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_ARGS_SMOKE_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_REXXSCRIPT_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_rexxscript_smoke.cmake")
set(CREXX_REXXSCRIPT_SMOKE_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/rexxscript_smoke_ws\")\n")
string(APPEND CREXX_REXXSCRIPT_SMOKE_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
string(APPEND CREXX_REXXSCRIPT_SMOKE_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
# The REXXSCRIPT instruction uses a user exit, which belongs to Level G.
string(APPEND CREXX_REXXSCRIPT_SMOKE_CONTENT "file(WRITE \"\${work}/rexxscript_smoke.crexx\" \"options levelg\\nimport rexxscript\\nrule = \\\"say 'inside'; a = a + 2\\\"\\na = \\\"3\\\"\\nout = .string[]\\nraw = .string[]\\nREXXSCRIPT rule EXPOSE a OUTPUT out RESULT raw\\nsay raw[1] || \\\"-\\\" || a || \\\"-\\\" || out[1]\\n\")\n")
string(APPEND CREXX_REXXSCRIPT_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"rexxscript_smoke.crexx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_REXXSCRIPT_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx RexxScript smoke failed: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_REXXSCRIPT_SMOKE_CONTENT "if(NOT out STREQUAL \"OK-5-inside\\n\")\n  message(FATAL_ERROR \"Unexpected RexxScript smoke output. Got: \\n\${out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_REXXSCRIPT_SMOKE_SCRIPT}" CONTENT "${CREXX_REXXSCRIPT_SMOKE_CONTENT}")

add_test(NAME crexx_rexxscript_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_REXXSCRIPT_SMOKE_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_LEVELC_CLASSIC_RUNTIME_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_levelc_classic_runtime_smoke.cmake")
set(CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/levelc_classic_runtime_ws\")\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "file(WRITE \"\${work}/classic_bif.rexx\" \"a = \\\"abcdef\\\"\\nb = substr(a, 2, 3)\\nc = substr(a, 5, 3, \\\".\\\")\\nd = substr(a, 2,, \\\".\\\")\\nsay b\\nsay c\\nsay d\\n\")\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"classic_bif.rexx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx Level C Classic runtime smoke failed: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "if(NOT out STREQUAL \"bcd\\nef.\\nbcdef\\n\")\n  message(FATAL_ERROR \"Unexpected Level C Classic runtime output. Got: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"-verbose2\" \"classic_bif.rexx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE verbose_out ERROR_VARIABLE verbose_out RESULT_VARIABLE verbose_res)\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "if(NOT verbose_res EQUAL 0)\n  message(FATAL_ERROR \"crexx verbose Level C Classic runtime smoke failed: \\n\${verbose_out}\")\nendif()\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "string(REPLACE [[\\]] \"/\" verbose_out_normalized \"\${verbose_out}\")\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "string(FIND \"\${verbose_out}\" \"--level levelb\" levelb_pos)\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "if(NOT levelb_pos EQUAL -1)\n  message(FATAL_ERROR \"crexx forced headerless Classic .rexx through Level B. Got: \\n\${verbose_out}\")\nendif()\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "string(FIND \"\${verbose_out}\" \"--import rxfnsb\" import_pos)\n")
string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "if(NOT import_pos EQUAL -1)\n  message(FATAL_ERROR \"crexx injected a source import for headerless Classic .rexx. Got: \\n\${verbose_out}\")\nendif()\n")
foreach(_needle IN ITEMS "crexx executes:" "bin/rxvme")
    string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "string(FIND \"\${verbose_out_normalized}\" \"${_needle}\" pos)\n")
    string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "if(pos EQUAL -1)\n  message(FATAL_ERROR \"crexx verbose Level C Classic runtime output missing ${_needle}. Got: \\n\${verbose_out}\")\nendif()\n")
endforeach()
foreach(_needle IN ITEMS "bin/rxfnsc" "bin/classlib")
    string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "string(FIND \"\${verbose_out_normalized}\" \"${_needle}\" pos)\n")
    string(APPEND CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT "if(NOT pos EQUAL -1)\n  message(FATAL_ERROR \"crexx passed embedded core library ${_needle} explicitly. Got: \\n\${verbose_out}\")\nendif()\n")
endforeach()
file(GENERATE OUTPUT "${CREXX_LEVELC_CLASSIC_RUNTIME_SCRIPT}" CONTENT "${CREXX_LEVELC_CLASSIC_RUNTIME_CONTENT}")

add_test(NAME crexx_levelc_classic_runtime_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_LEVELC_CLASSIC_RUNTIME_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_STATUS_DIAGNOSTICS_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_status_diagnostics.cmake")
set(CREXX_STATUS_DIAGNOSTICS_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/status_diagnostics_ws\")\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "file(WRITE \"\${work}/exit7.crexx\" \"options levelb\\nexit 7\\n\")\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"exit7.crexx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE res)\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "if(NOT res EQUAL 7)\n  message(FATAL_ERROR \"crexx exit 7 returned \${res}.\\nstdout:\\n\${out}\\nstderr:\\n\${err}\")\nendif()\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "file(WRITE \"\${work}/return9.crexx\" \"options levelb\\nmain: procedure = .int\\n  return 9\\n\")\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"return9.crexx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE res)\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "if(NOT res EQUAL 9)\n  message(FATAL_ERROR \"crexx return 9 returned \${res}.\\nstdout:\\n\${out}\\nstderr:\\n\${err}\")\nendif()\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "file(WRITE \"\${work}/bad.crexx\" \"options levelb\\nthis is invalid\\n\")\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"bad.crexx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE res)\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "if(NOT res EQUAL 1)\n  message(FATAL_ERROR \"crexx invalid source returned \${res}, expected 1\")\nendif()\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "if(NOT out STREQUAL \"\")\n  message(FATAL_ERROR \"crexx bad syntax wrote diagnostics to stdout:\\n\${out}\")\nendif()\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "string(FIND \"\${err}\" \"> rxc: bad.crexx: TYPE at line 2, column 9\" pos)\n")
string(APPEND CREXX_STATUS_DIAGNOSTICS_CONTENT "if(pos EQUAL -1)\n  message(FATAL_ERROR \"crexx bad syntax missing stderr diagnostic. stderr:\\n\${err}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_STATUS_DIAGNOSTICS_SCRIPT}" CONTENT "${CREXX_STATUS_DIAGNOSTICS_CONTENT}")

add_test(NAME crexx_status_diagnostics
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_STATUS_DIAGNOSTICS_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_SPACED_SOURCE_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_spaced_source_smoke.cmake")
set(CREXX_SPACED_SOURCE_SMOKE_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/spaced_source_ws\")\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_if_different \"${CMAKE_CURRENT_SOURCE_DIR}/rexx_src/headerless_simple.crx\" \"\${work}/hel lo.crx\" RESULT_VARIABLE res)\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"Failed to stage spaced source\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"hel lo.crx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx spaced source failed with rc \${res}:\\n\${out}\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT out STREQUAL \"HELLO\\n\")\n  message(FATAL_ERROR \"Unexpected spaced source output. Got: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT EXISTS \"\${work}/hel lo.rxbin\")\n  message(FATAL_ERROR \"Expected spaced rxbin was not produced\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/spaced_source_nokeep_ws\")\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_if_different \"${CMAKE_CURRENT_SOURCE_DIR}/rexx_src/headerless_simple.crx\" \"\${work}/hel lo.crx\" RESULT_VARIABLE res)\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"Failed to stage spaced source for -nokeep\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"-nokeep\" \"hel lo.crx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx spaced source -nokeep failed with rc \${res}:\\n\${out}\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT out STREQUAL \"HELLO\\n\")\n  message(FATAL_ERROR \"Unexpected spaced source -nokeep output. Got: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(EXISTS \"\${work}/hel lo.rxas\" OR EXISTS \"\${work}/hel lo.rxbin\")\n  message(FATAL_ERROR \"Spaced -nokeep left compile intermediates behind\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/spaced_source_native_ws\")\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_if_different \"${CMAKE_CURRENT_SOURCE_DIR}/rexx_src/headerless_simple.crx\" \"\${work}/hel lo.crx\" RESULT_VARIABLE res)\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"Failed to stage spaced source for native\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"-native\" \"hel lo.crx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx spaced source native failed with rc \${res}:\\n\${out}\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT EXISTS \"\${work}/hel lo${CMAKE_EXECUTABLE_SUFFIX}\")\n  message(FATAL_ERROR \"Expected spaced native executable was not produced.\\ncrexx output:\\n\${out}\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "execute_process(COMMAND \"\${work}/hel lo${CMAKE_EXECUTABLE_SUFFIX}\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE native_out ERROR_VARIABLE native_err RESULT_VARIABLE native_res)\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT native_res EQUAL 0)\n  message(FATAL_ERROR \"Spaced native executable failed.\\nstdout:\\n\${native_out}\\nstderr:\\n\${native_err}\")\nendif()\n")
string(APPEND CREXX_SPACED_SOURCE_SMOKE_CONTENT "if(NOT native_out STREQUAL \"HELLO\\n\")\n  message(FATAL_ERROR \"Unexpected spaced native output. Got: \\n\${native_out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_SPACED_SOURCE_SMOKE_SCRIPT}" CONTENT "${CREXX_SPACED_SOURCE_SMOKE_CONTENT}")

add_test(NAME crexx_spaced_source_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_SPACED_SOURCE_SMOKE_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_CRXC_NOARGS_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_crxc_noargs_smoke.cmake")
set(CREXX_CRXC_NOARGS_SMOKE_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"${CMAKE_CURRENT_BINARY_DIR}/crxc.rexx\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
string(APPEND CREXX_CRXC_NOARGS_SMOKE_CONTENT "if(NOT res EQUAL 99)\n  message(FATAL_ERROR \"crexx crxc noargs expected rc 99, got \${res}. Output: \\n\${out}\")\nendif()\n")
string(APPEND CREXX_CRXC_NOARGS_SMOKE_CONTENT "if(NOT out STREQUAL \"usage: crxc.rexx crexx_home execName[.ext]\\n\")\n  message(FATAL_ERROR \"Unexpected crxc noargs output. Got: \\n\${out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_CRXC_NOARGS_SMOKE_SCRIPT}" CONTENT "${CREXX_CRXC_NOARGS_SMOKE_CONTENT}")

add_test(NAME crexx_crxc_noargs_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_CRXC_NOARGS_SMOKE_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

set(CREXX_LICENSE_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_license_summary_smoke.cmake")
set(CREXX_LICENSE_SMOKE_CONTENT "set(expected_license \"cREXX License (MIT)\")\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "set(expected_copyright \"Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen\")\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "set(expected_project \"See https://github.com/adesutherland/CREXX for project details\")\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "function(check_license label)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "  execute_process(COMMAND \${ARGN} OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res ENCODING UTF-8)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "  if(NOT res EQUAL 0)\n    message(FATAL_ERROR \"\${label} failed with rc \${res}:\\n\${out}\")\n  endif()\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "  foreach(expected IN ITEMS \"\${expected_license}\" \"\${expected_copyright}\" \"\${expected_project}\")\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "    string(FIND \"\${out}\" \"\${expected}\" pos)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "    if(pos EQUAL -1)\n      message(FATAL_ERROR \"\${label} did not print expected license summary line: \${expected}\\nOutput:\\n\${out}\")\n    endif()\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "  endforeach()\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "endfunction()\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "check_license(\"rxc -c\" \"$<TARGET_FILE:rxc>\" -c)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "check_license(\"rxas -c\" \"$<TARGET_FILE:rxas>\" -c)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "check_license(\"rxcpack -c\" \"$<TARGET_FILE:rxcpack>\" -c)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "check_license(\"rxdas -c\" \"$<TARGET_FILE:rxdas>\" -c)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "check_license(\"rxvm -c\" \"${CREXX_RXVM_EXECUTABLE}\" -c)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "check_license(\"rxbvm -c\" \"$<TARGET_FILE:rxbvm>\" -c)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "check_license(\"rxvme -c\" \"$<TARGET_FILE:rxvme>\" -c)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "check_license(\"rxbvme -c\" \"$<TARGET_FILE:rxbvme>\" -c)\n")
string(APPEND CREXX_LICENSE_SMOKE_CONTENT "check_license(\"crexx -version\" \"$<TARGET_FILE:crexx>\" -version)\n")
file(GENERATE OUTPUT "${CREXX_LICENSE_SMOKE_SCRIPT}" CONTENT "${CREXX_LICENSE_SMOKE_CONTENT}")

add_test(NAME crexx_license_summary_smoke
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_LICENSE_SMOKE_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME crexx_tool_output_path_policy
         COMMAND ${CMAKE_COMMAND}
                 -DRXC=$<TARGET_FILE:rxc>
                 -DRXAS=$<TARGET_FILE:rxas>
                 -DRXLINK=$<TARGET_FILE:rxlink>
                 -DCREXX=$<TARGET_FILE:crexx>
                 -DBIN_DIR=${CMAKE_BINARY_DIR}/bin
                 -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tool_output_path_policy.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set(CREXX_DIAGNOSTIC_PLUMBING_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/run_crexx_diagnostic_plumbing.cmake")
set(CREXX_DIAGNOSTIC_PLUMBING_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/diagnostic_plumbing_ws\")\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "file(WRITE \"\${work}/warn.crexx\" \"options levelb\\nimport unused_driver_dep\\nmain: procedure\\n  return\\n\")\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E env \"CREXX_DIAGNOSTICS=raw\" \"$<TARGET_FILE:crexx>\" \"--diagnostics\" \"localized\" \"--diagnostic-locale\" \"en_US\" \"-noexec\" \"warn.crexx\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE res)\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "set(full_out \"\${out}\${err}\")\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx diagnostics plumbing failed with \${res}:\\n\${full_out}\")\nendif()\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "string(FIND \"\${full_out}\" \"recognized\" recognized_pos)\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "if(recognized_pos EQUAL -1)\n  message(FATAL_ERROR \"crexx did not forward en_US localized diagnostics to rxc:\\n\${full_out}\")\nendif()\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "string(FIND \"\${full_out}\" \"recognised\" recognised_pos)\n")
string(APPEND CREXX_DIAGNOSTIC_PLUMBING_CONTENT "if(NOT recognised_pos EQUAL -1)\n  message(FATAL_ERROR \"crexx used en_GB text despite en_US locale:\\n\${full_out}\")\nendif()\n")
file(GENERATE OUTPUT "${CREXX_DIAGNOSTIC_PLUMBING_SCRIPT}" CONTENT "${CREXX_DIAGNOSTIC_PLUMBING_CONTENT}")
add_test(NAME crexx_diagnostic_plumbing
         COMMAND ${CMAKE_COMMAND} -P "${CREXX_DIAGNOSTIC_PLUMBING_SCRIPT}"
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME crexx_driver_compile_progress
         COMMAND ${CMAKE_COMMAND}
                 -DCREXX=$<TARGET_FILE:crexx>
                 -DSOURCE=${CMAKE_SOURCE_DIR}/tests/benchmarks/rexxcps_levelb.crexx
                 -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/crexx_driver_compile_progress_ws
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/crexx_driver_compile_progress.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(crexx_driver_compile_progress PROPERTIES
        LABELS "driver;regression;diagnostics;cri-18"
        RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK}
        TIMEOUT 0)
crexx_add_driver_test(crexx_single_program crexx_single_program
        "$<TARGET_FILE:crexx>" "$<TARGET_FILE:rxvme>")
set_tests_properties(crexx_single_program PROPERTIES
        LABELS "driver;build;incremental;regression"
        CREXX_PREP_TARGETS "crexx;rxc;rxas;rxlink;rxvme;rxfnsl"
        RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
add_test(NAME crexx_project_build_contract
         COMMAND ${CMAKE_COMMAND}
                 -DCREXX=$<TARGET_FILE:crexx>
                 -DRXVME=$<TARGET_FILE:rxvme>
                 -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/crexx_project_build_ws
                 -DSOURCE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}/rexx_src
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/crexx_project_build.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(crexx_project_build_contract PROPERTIES
        LABELS "driver;build;incremental;parallel;autoload;regression"
        CREXX_PREP_TARGETS "crexx;rxvme;rxc"
        RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK}
        # The expanded matrix runs many complete project actions, including
        # tool/environment changes. Keep all scenarios in the ASan gate and
        # isolate the aggregate from other compiler-heavy CTests.
        RUN_SERIAL TRUE
        TIMEOUT 0)
add_test(NAME crexx_native_gc_procs
         COMMAND ${CMAKE_COMMAND}
                 -DCREXX=$<TARGET_FILE:crexx>
                 -DRXDAS=$<TARGET_FILE:rxdas>
                 -DRXC_C=$<TARGET_FILE:rxc-c>
                 -DRXAS=$<TARGET_FILE:rxas>
                 -DEXE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}
                 -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/crexx_gc_procs_ws
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/crexx_project_build.cmake)
set_tests_properties(crexx_native_gc_procs PROPERTIES
        LABELS "driver;build;native;incremental;regression"
        CREXX_PREP_TARGETS "crexx;rxc;rxc-c;rxas;rxlink;rxdas;llctarget;llcdynamic;rxunicode_core"
        RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK}
        TIMEOUT 0)
add_test(NAME crexx_rxpp_builddir
         COMMAND ${CMAKE_COMMAND}
                 -DCREXX=$<TARGET_FILE:crexx>
                 -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/crexx_rxpp_builddir_ws
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/crexx_rxpp_builddir.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(crexx_rxpp_builddir PROPERTIES
        LABELS "driver;preprocessor;build;regression"
        CREXX_PREP_TARGETS "crexx;rxpp"
        RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK}
        TIMEOUT 0)
foreach(metadata_case IN ITEMS link link_invalid_source external_bare
        external_spaces external_names external_missing norun)
    add_test(NAME crexx_rxpp_metadata_${metadata_case}
            COMMAND ${CMAKE_COMMAND}
                    -DCREXX=$<TARGET_FILE:crexx>
                    -DRXVME=$<TARGET_FILE:rxvme>
                    -DRXPP=$<TARGET_FILE:rxpp>
                    -DMACLIB=${CMAKE_BINARY_DIR}/bin/maclib.rexx
                    -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/rxpp_metadata_${metadata_case}
                    -DCASE=${metadata_case}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/crexx_rxpp_metadata.cmake)
    set_tests_properties(crexx_rxpp_metadata_${metadata_case} PROPERTIES
            LABELS "driver;preprocessor;build;regression"
            CREXX_PREP_TARGETS "crexx;rxpp;rxvme"
            RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK}
            TIMEOUT 0)
    crexx_label_smoke_tests(crexx_rxpp_metadata_${metadata_case}
            PREP_TARGETS crexx rxpp rxvme)
endforeach()
set_tests_properties(crexx_help_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_headerless_simple_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_headerless_rexx_levelc_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_explicit_header_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_rxunicode_default_runtime PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_rxunicode_default_runtime PROPERTIES
        LABELS "driver;runtime;library;unicode;levelg")
set_tests_properties(crexx_args_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_rexxscript_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_levelc_classic_runtime_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_status_diagnostics PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_spaced_source_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_crxc_noargs_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_license_summary_smoke PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_tool_output_path_policy PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
set_tests_properties(crexx_diagnostic_plumbing PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})

function(add_crexx_compile_only_import_test NAME MAIN_FILE DEP_FILE MODE)
    get_filename_component(MAIN_BASENAME "${MAIN_FILE}" NAME)
    get_filename_component(MAIN_MODULE "${MAIN_FILE}" NAME_WE)
    get_filename_component(DEP_BASENAME "${DEP_FILE}" NAME)

    set(SCRIPT_FILE "${CMAKE_CURRENT_BINARY_DIR}/run_${NAME}.cmake")
    set(SCRIPT_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/${NAME}_ws\")\n")
    string(APPEND SCRIPT_CONTENT "set(dep \"\${work}/dep\")\n")
    string(APPEND SCRIPT_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
    string(APPEND SCRIPT_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
    string(APPEND SCRIPT_CONTENT "file(MAKE_DIRECTORY \"\${dep}\")\n")
    string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_if_different \"${CMAKE_CURRENT_SOURCE_DIR}/${MAIN_FILE}\" \"\${work}/${MAIN_BASENAME}\" RESULT_VARIABLE res)\n")
    string(APPEND SCRIPT_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"Failed to stage main source\")\nendif()\n")
    string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_if_different \"${CMAKE_CURRENT_SOURCE_DIR}/${DEP_FILE}\" \"\${dep}/${DEP_BASENAME}\" RESULT_VARIABLE res)\n")
    string(APPEND SCRIPT_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"Failed to stage dependency source\")\nendif()\n")

    if(MODE STREQUAL "source")
        string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"--source\" \"\${dep}\" \"-noexec\" \"${MAIN_BASENAME}\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
    elseif(MODE STREQUAL "rxas")
        string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"--import-rxas\" \"-i\${dep}\" \"-noexec\" \"${MAIN_BASENAME}\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
    else()
        message(FATAL_ERROR "Unknown mode for add_crexx_compile_only_import_test: ${MODE}")
    endif()

    string(APPEND SCRIPT_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx compile-only import test failed: \\n\${out}\")\nendif()\n")
    string(APPEND SCRIPT_CONTENT "if(NOT EXISTS \"\${work}/${MAIN_MODULE}.rxbin\")\n  message(FATAL_ERROR \"Expected ${MAIN_MODULE}.rxbin was not produced\")\nendif()\n")

    file(GENERATE OUTPUT "${SCRIPT_FILE}" CONTENT "${SCRIPT_CONTENT}")

    add_test(NAME ${NAME}
             COMMAND ${CMAKE_COMMAND} -P "${SCRIPT_FILE}"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${NAME} PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
endfunction()

function(add_crexx_nocompile_test NAME SOURCE_FILE)
    set(options NATIVE)
    set(oneValueArgs EXPECT_OUTPUT)
    cmake_parse_arguments(CREXXNC "${options}" "${oneValueArgs}" "" ${ARGN})

    get_filename_component(SOURCE_BASENAME "${SOURCE_FILE}" NAME)
    get_filename_component(SOURCE_MODULE "${SOURCE_FILE}" NAME_WE)
    set(SOURCE_EXECUTABLE "${SOURCE_MODULE}${CMAKE_EXECUTABLE_SUFFIX}")

    set(SCRIPT_FILE "${CMAKE_CURRENT_BINARY_DIR}/run_${NAME}.cmake")
    set(SCRIPT_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/${NAME}_ws\")\n")
    string(APPEND SCRIPT_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
    string(APPEND SCRIPT_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
    string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_if_different \"${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_FILE}\" \"\${work}/${SOURCE_BASENAME}\" RESULT_VARIABLE res)\n")
    string(APPEND SCRIPT_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"Failed to stage source for ${NAME}\")\nendif()\n")
    string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"-noexec\" \"${SOURCE_BASENAME}\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
    string(APPEND SCRIPT_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"Failed to prepare rxbin for ${NAME}.\\n\${out}\")\nendif()\n")

    string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\"")
    if(CREXXNC_NATIVE)
        string(APPEND SCRIPT_CONTENT " \"--verbose2\"")
    endif()
    string(APPEND SCRIPT_CONTENT " \"-nocompile\"")
    if(CREXXNC_NATIVE)
        string(APPEND SCRIPT_CONTENT " \"-native\"")
    endif()
    string(APPEND SCRIPT_CONTENT " \"${SOURCE_BASENAME}\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
    string(APPEND SCRIPT_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx -nocompile test ${NAME} failed: \\n\${out}\")\nendif()\n")

    if(CREXXNC_NATIVE)
        string(APPEND SCRIPT_CONTENT "if(NOT EXISTS \"\${work}/${SOURCE_EXECUTABLE}\")\n  message(FATAL_ERROR \"Expected native executable ${SOURCE_EXECUTABLE} was not produced.\\ncrexx output:\\n\${out}\")\nendif()\n")
        if(CREXXNC_EXPECT_OUTPUT)
            string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"\${work}/${SOURCE_EXECUTABLE}\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE native_out ERROR_VARIABLE native_err RESULT_VARIABLE native_res)\n")
            string(APPEND SCRIPT_CONTENT "if(NOT native_res EQUAL 0)\n  message(FATAL_ERROR \"Native executable ${SOURCE_EXECUTABLE} failed.\\nstdout:\\n\${native_out}\\nstderr:\\n\${native_err}\")\nendif()\n")
            string(APPEND SCRIPT_CONTENT "if(NOT native_out STREQUAL [=[${CREXXNC_EXPECT_OUTPUT}]=])\n  message(FATAL_ERROR \"Unexpected native output for ${NAME}.\\nGot:\\n\${native_out}\")\nendif()\n")
        endif()
    else()
        if(CREXXNC_EXPECT_OUTPUT)
            string(APPEND SCRIPT_CONTENT "if(NOT out STREQUAL [=[${CREXXNC_EXPECT_OUTPUT}]=])\n  message(FATAL_ERROR \"Unexpected crexx output for ${NAME}.\\nGot:\\n\${out}\")\nendif()\n")
        endif()
    endif()

    file(GENERATE OUTPUT "${SCRIPT_FILE}" CONTENT "${SCRIPT_CONTENT}")

    add_test(NAME ${NAME}
             COMMAND ${CMAKE_COMMAND} -P "${SCRIPT_FILE}"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${NAME} PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
endfunction()

function(add_crexx_native_test NAME SOURCE_FILE)
    set(options EXPECT_NO_LINKED_INTERMEDIATE)
    set(oneValueArgs EXPECT_OUTPUT MAP_FILE)
    set(multiValueArgs CREXX_ARGS EXPECT_DAS_CONTAINS EXPECT_DAS_ABSENT EXPECT_EXISTS EXPECT_ABSENT)
    cmake_parse_arguments(CREXXN "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    get_filename_component(SOURCE_BASENAME "${SOURCE_FILE}" NAME)
    get_filename_component(SOURCE_MODULE "${SOURCE_FILE}" NAME_WE)
    set(SOURCE_EXECUTABLE "${SOURCE_MODULE}${CMAKE_EXECUTABLE_SUFFIX}")

    set(SCRIPT_FILE "${CMAKE_CURRENT_BINARY_DIR}/run_${NAME}.cmake")
    set(SCRIPT_CONTENT "set(work \"${CMAKE_CURRENT_BINARY_DIR}/${NAME}_ws\")\n")
    string(APPEND SCRIPT_CONTENT "file(REMOVE_RECURSE \"\${work}\")\n")
    string(APPEND SCRIPT_CONTENT "file(MAKE_DIRECTORY \"\${work}\")\n")
    string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_if_different \"${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_FILE}\" \"\${work}/${SOURCE_BASENAME}\" RESULT_VARIABLE res)\n")
    string(APPEND SCRIPT_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"Failed to stage source for ${NAME}\")\nendif()\n")

    string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:crexx>\" \"--verbose2\"")
    foreach(_arg IN LISTS CREXXN_CREXX_ARGS)
        string(APPEND SCRIPT_CONTENT " \"${_arg}\"")
    endforeach()
    string(APPEND SCRIPT_CONTENT " \"-native\" \"${SOURCE_BASENAME}\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE res)\n")
    string(APPEND SCRIPT_CONTENT "if(NOT res EQUAL 0)\n  message(FATAL_ERROR \"crexx native test ${NAME} failed: \\n\${out}\")\nendif()\n")
    string(APPEND SCRIPT_CONTENT "if(NOT EXISTS \"\${work}/${SOURCE_EXECUTABLE}\")\n  message(FATAL_ERROR \"Expected native executable ${SOURCE_EXECUTABLE} was not produced.\\ncrexx output:\\n\${out}\")\nendif()\n")
    if(NOT CREXXN_EXPECT_NO_LINKED_INTERMEDIATE)
        string(APPEND SCRIPT_CONTENT "if(NOT EXISTS \"\${work}/${SOURCE_MODULE}_linked.rxbin\")\n  message(FATAL_ERROR \"Expected linked intermediate ${SOURCE_MODULE}_linked.rxbin was not produced\")\nendif()\n")
    endif()

    if(CREXXN_EXPECT_OUTPUT)
        string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"\${work}/${SOURCE_EXECUTABLE}\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE native_out ERROR_VARIABLE native_err RESULT_VARIABLE native_res)\n")
        string(APPEND SCRIPT_CONTENT "if(NOT native_res EQUAL 0)\n  message(FATAL_ERROR \"Native executable ${SOURCE_EXECUTABLE} failed.\\nstdout:\\n\${native_out}\\nstderr:\\n\${native_err}\")\nendif()\n")
        string(APPEND SCRIPT_CONTENT "if(NOT native_out STREQUAL [=[${CREXXN_EXPECT_OUTPUT}]=])\n  message(FATAL_ERROR \"Unexpected native output for ${NAME}.\\nGot:\\n\${native_out}\")\nendif()\n")
    endif()

    if(CREXXN_MAP_FILE)
        string(APPEND SCRIPT_CONTENT "if(NOT EXISTS \"\${work}/${CREXXN_MAP_FILE}\")\n  message(FATAL_ERROR \"Expected link map ${CREXXN_MAP_FILE} was not produced\")\nendif()\n")
    endif()

    foreach(_path IN LISTS CREXXN_EXPECT_EXISTS)
        string(APPEND SCRIPT_CONTENT "if(NOT EXISTS \"\${work}/${_path}\")\n  message(FATAL_ERROR \"Expected file ${_path} was not produced\")\nendif()\n")
    endforeach()

    foreach(_path IN LISTS CREXXN_EXPECT_ABSENT)
        string(APPEND SCRIPT_CONTENT "if(EXISTS \"\${work}/${_path}\")\n  message(FATAL_ERROR \"Unexpected file ${_path} remains after native build\")\nendif()\n")
    endforeach()

    if(CREXXN_EXPECT_DAS_CONTAINS OR CREXXN_EXPECT_DAS_ABSENT)
        string(APPEND SCRIPT_CONTENT "execute_process(COMMAND \"$<TARGET_FILE:rxdas>\" \"${SOURCE_MODULE}_linked\" WORKING_DIRECTORY \"\${work}\" OUTPUT_VARIABLE das_out ERROR_VARIABLE das_err RESULT_VARIABLE das_res)\n")
        string(APPEND SCRIPT_CONTENT "if(NOT das_res EQUAL 0)\n  message(FATAL_ERROR \"rxdas failed for ${NAME}.\\nstdout:\\n\${das_out}\\nstderr:\\n\${das_err}\")\nendif()\n")
        foreach(_needle IN LISTS CREXXN_EXPECT_DAS_CONTAINS)
            string(APPEND SCRIPT_CONTENT "string(FIND \"\${das_out}\" [=[${_needle}]=] pos)\n")
            string(APPEND SCRIPT_CONTENT "if(pos EQUAL -1)\n  message(FATAL_ERROR \"Missing expected rxdas text for ${NAME}.\\nOutput:\\n\${das_out}\")\nendif()\n")
        endforeach()
        foreach(_needle IN LISTS CREXXN_EXPECT_DAS_ABSENT)
            string(APPEND SCRIPT_CONTENT "string(FIND \"\${das_out}\" [=[${_needle}]=] pos)\n")
            string(APPEND SCRIPT_CONTENT "if(NOT pos EQUAL -1)\n  message(FATAL_ERROR \"Unexpected rxdas text for ${NAME}.\\nOutput:\\n\${das_out}\")\nendif()\n")
        endforeach()
    endif()

    file(GENERATE OUTPUT "${SCRIPT_FILE}" CONTENT "${SCRIPT_CONTENT}")

    add_test(NAME ${NAME}
             COMMAND ${CMAKE_COMMAND} -P "${SCRIPT_FILE}"
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${NAME} PROPERTIES RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK})
endfunction()

add_crexx_compile_only_import_test(crexx_source_root_compile_only rexx_src/source_import_main.crexx rexx_src/source_import_dep.crexx source)
add_crexx_compile_only_import_test(crexx_rxas_import_compile_only rexx_src/rxas_import_main.crexx rexx_src/wrapperasm.rxas rxas)
add_crexx_nocompile_test(
        crexx_nocompile_exec_smoke
        rexx_src/explicit_header.crexx
        EXPECT_OUTPUT "EXPLICIT\n"
)
add_crexx_nocompile_test(
        crexx_native_nocompile_smoke
        rexx_src/explicit_header.crexx
        NATIVE
        EXPECT_OUTPUT "EXPLICIT\n"
)
add_crexx_native_test(
        crexx_native_explicit_header_smoke
        rexx_src/explicit_header.crexx
        EXPECT_OUTPUT "EXPLICIT\n"
)
add_crexx_native_test(
        crexx_native_address_crexx_smoke
        rexx_src/native_address_crexx.crexx
        EXPECT_OUTPUT "native address ok\n"
)
add_crexx_native_test(
        crexx_native_rx_hash_provider
        rexx_src/native_rx_hash.crexx
        EXPECT_OUTPUT "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD\n"
)
add_crexx_native_test(
        crexx_native_default_link_strip
        rexx_src/explicit_header.crexx
        EXPECT_DAS_ABSENT ".srcstep"
)
add_crexx_native_test(
        crexx_native_linkmap_keep_source
        rexx_src/explicit_header.crexx
        CREXX_ARGS "--linkmap" "explicit_header.map" "--link-keep-source"
        MAP_FILE "explicit_header.map"
        EXPECT_DAS_CONTAINS ".srcstep"
)
add_crexx_native_test(
        crexx_native_link_keep_inline
        rexx_src/native_inline_helper.crexx
        CREXX_ARGS "--link-keep-inline"
        EXPECT_OUTPUT "7\n"
        EXPECT_DAS_CONTAINS ".meta \"native_inline_helper.helper\"=\".inline\""
)
add_crexx_native_test(
        crexx_native_nokeep_cleanup
        rexx_src/explicit_header.crexx
        CREXX_ARGS "-nokeep"
        EXPECT_OUTPUT "EXPLICIT\n"
        EXPECT_NO_LINKED_INTERMEDIATE
        EXPECT_ABSENT "explicit_header.rxas" "explicit_header.rxbin" "explicit_header_linked.rxbin" "explicit_header.c"
)

crexx_label_smoke_tests(
        crexx_help_smoke
        crexx_headerless_simple_smoke
        crexx_args_smoke
        crexx_rexxscript_smoke
        crexx_levelc_classic_runtime_smoke
        crexx_status_diagnostics
        crexx_source_root_compile_only
        crexx_native_explicit_header_smoke
        crexx_native_rx_hash_provider
        crexx_native_default_link_strip
        crexx_project_build_contract
        crexx_rxpp_builddir
        PREP_TARGETS crexx rxdas rxpp
)

add_test(NAME crexx_process_runtime
    COMMAND ${CMAKE_COMMAND}
        -DCREXX=$<TARGET_FILE:crexx>
        -DRXC=$<TARGET_FILE:rxc>
        -DRXAS=$<TARGET_FILE:rxas>
        -DRXVM=${CREXX_RXVM_EXECUTABLE}
        -DRXVME=$<TARGET_FILE:rxvme>
        -DRXBVME=$<TARGET_FILE:rxbvme>
        -DBIN_DIR=${CMAKE_BINARY_DIR}/bin
        -DEXAMPLE_DIR=${CMAKE_SOURCE_DIR}/docs/books/crexx_programming_guide/examples
        -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/rexx_src
        -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/crexx_process_runtime_ws
        -P ${CMAKE_CURRENT_SOURCE_DIR}/crexx_process_runtime.cmake)
set_tests_properties(crexx_process_runtime PROPERTIES
    LABELS "driver;concurrency;process;regression"
    CREXX_PREP_TARGETS "crexx;rxvme;rxbvme;rxvm"
    # Avoid overlapping nested compiler and process tests on a busy runner.
    RUN_SERIAL TRUE
    TIMEOUT 0)

# Measured as a standalone aggregate in normal Debug and macOS ASan before
# registration. Its deliberate process contention must not compete with other
# compiler or VM aggregates in the broad pool.

crexx_add_driver_test(crexx_driver_output_lock crexx_driver_output_lock
        --crexx "$<TARGET_FILE:crexx>"
        --rxvme "$<TARGET_FILE:rxvme>"
        --work "${CMAKE_CURRENT_BINARY_DIR}/crexx_driver_output_lock_ws")
set_tests_properties(crexx_driver_output_lock PROPERTIES
    LABELS "driver;concurrency;regression"
    CREXX_PREP_TARGETS "crexx;rxpp;rxvme"
    RUN_SERIAL TRUE
    TIMEOUT 0)
crexx_label_smoke_tests(crexx_driver_output_lock
    PREP_TARGETS crexx rxpp rxvme)

add_executable(project_failure_helper project_failure_helper.c)
set(issue701_diagnostic_command ${CMAKE_COMMAND}
        -DCREXX=$<TARGET_FILE:crexx>
        -DHELPER=$<TARGET_FILE:project_failure_helper>
        -DWORKER=${_crexx_build_worker_rxbin}
        -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/issue701-diagnostics
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/rexx_src/project_worker_failures.crexx
        -P ${CMAKE_CURRENT_SOURCE_DIR}/project_worker_failures.cmake)
add_custom_target(qa-issue701-diagnostics
        COMMAND ${issue701_diagnostic_command}
        DEPENDS crexx project_failure_helper)

add_test(NAME crexx_project_worker_diagnostics COMMAND ${issue701_diagnostic_command})
set_tests_properties(crexx_project_worker_diagnostics PROPERTIES
        LABELS "driver;spawn;diagnostics;concurrency;regression;smoke"
        CREXX_PREP_TARGETS "crexx;project_failure_helper"
        RESOURCE_LOCK ${CREXX_BIN_TEST_RESOURCE_LOCK}
        # Isolated matrix: Debug 2.99s, Apple ASan 14s. Keep nested compiler
        # work out of the broad pool; 180s is a functional hang guard.
        RUN_SERIAL TRUE TIMEOUT 0)

function(crexx_isolate_bin_test_environment)
    get_property(_crexx_tests DIRECTORY PROPERTY TESTS)
    foreach(_crexx_test IN LISTS _crexx_tests)
        get_test_property(${_crexx_test} ENVIRONMENT _crexx_env)
        if(NOT _crexx_env OR _crexx_env MATCHES "NOTFOUND$")
            set(_crexx_env)
        endif()
        list(APPEND _crexx_env "CREXX_DIAGNOSTICS=raw")
        list(APPEND _crexx_env "CREXX_HOME=${CMAKE_BINARY_DIR}")
        set_tests_properties(${_crexx_test} PROPERTIES ENVIRONMENT "${_crexx_env}")
    endforeach()
endfunction()

crexx_isolate_bin_test_environment()


crexx_register_test_prep_targets(
    TESTS crexx_headerless_rexx_levelc_smoke crexx_explicit_header_smoke crexx_rxunicode_default_runtime crexx_spaced_source_smoke crexx_nocompile_exec_smoke crexx_native_nocompile_smoke crexx_native_address_crexx_smoke crexx_native_linkmap_keep_source crexx_native_link_keep_inline crexx_native_nokeep_cleanup
    TARGETS crexx rxc rxc-c rxas rxlink rxvm rxvme rxbvme rxdas stage-product stage-optional)

crexx_finalize_directory_qa_tiers()
