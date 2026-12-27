cmake_minimum_required(VERSION 3.24)
project(preprocessor_tests C)
include(${CMAKE_SOURCE_DIR}/cmake/CrexxSmokeTests.cmake)

# Register rxpp smoke tests here.
# This test runs the native rxpp precompiler on a tiny .rxpp input and validates
# the generated Rexx snippet contains expected lines.

enable_testing()

add_test(NAME rxpp_smoke
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DRXC_BIN=$<TARGET_FILE:rxc>
             -DINPUT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rxpp_smoke.rxpp
             -DOUTPUT_FILE=${CMAKE_CURRENT_BINARY_DIR}/rxpp_smoke.out.crexx
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_smoke.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_test(NAME rxpp_fortran_block
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DINPUT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rxpp_fortran_block.rxpp
             -DOUTPUT_FILE=${CMAKE_CURRENT_BINARY_DIR}/rxpp_fortran_block.out.crexx
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_fortran_block.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_fortran_block PROPERTIES LABELS "preprocessor;fortran;regression")

add_test(NAME rxpp_rexxscript_block
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DRXC_BIN=$<TARGET_FILE:rxc>
             -DINPUT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rxpp_rexxscript_block.rxpp
             -DOUTPUT_FILE=${CMAKE_CURRENT_BINARY_DIR}/rxpp_rexxscript_block.out.crexx
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_rexxscript_block.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_rexxscript_block PROPERTIES LABELS "preprocessor;rexxscript;regression")

add_test(NAME rxpp_command_pcl
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DINPUT_FILE=${CMAKE_SOURCE_DIR}/tools/command-poc/command_xmas_demo.rxpp
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/command-pcl
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_command_pcl.cmake)
set_tests_properties(rxpp_command_pcl PROPERTIES LABELS "preprocessor;regression")

add_test(NAME rxpp_srcmap
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DRXC_BIN=$<TARGET_FILE:rxc>
             -DINPUT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rxpp_srcmap.rxpp
             -DOUTPUT_FILE=${CMAKE_CURRENT_BINARY_DIR}/rxpp_srcmap.out.crexx
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_srcmap.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# Measured separately in Debug and macOS ASan before registration. Each mode
# runs RXPP, the compiler, assembler and VM, so isolate the nested work.
foreach(_rxpp_dalias_mode IN ITEMS opt noopt)
    add_test(NAME rxpp_dalias_${_rxpp_dalias_mode}
        COMMAND ${CMAKE_COMMAND}
            -DCREXX_BIN=$<TARGET_FILE:crexx>
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_dalias_${_rxpp_dalias_mode}
            -DMODE=${_rxpp_dalias_mode}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_dalias.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(rxpp_dalias_${_rxpp_dalias_mode} PROPERTIES
        LABELS "preprocessor;data;regression"
        CREXX_PREP_TARGETS "crexx;rxpp"
        RUN_SERIAL TRUE
        TIMEOUT 0)
    crexx_label_smoke_tests(rxpp_dalias_${_rxpp_dalias_mode}
        PREP_TARGETS crexx rxpp)
endforeach()

add_test(NAME rxpp_relative_include
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DSOURCE_ROOT=${CMAKE_SOURCE_DIR}
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_relative_include
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_relative_include.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_relative_include PROPERTIES
        LABELS "preprocessor;includes;regression")

add_test(NAME rxpp_script_macro_exact_match
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DSOURCE_ROOT=${CMAKE_SOURCE_DIR}
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_script_macro_exact_match
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_script_macro_exact_match.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_script_macro_exact_match PROPERTIES
        LABELS "preprocessor;macros;regression")

add_test(NAME rxpp_mnote
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DINPUT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rxpp_mnote.rxpp
             -DOUTPUT_FILE=${CMAKE_CURRENT_BINARY_DIR}/rxpp_mnote.out.crexx
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_mnote.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_mnote PROPERTIES
        LABELS "preprocessor;rexxscript;macros;regression")

add_test(NAME rxpp_variadic_forwarding
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DRXC_BIN=$<TARGET_FILE:rxc>
             -DINPUT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rxpp_variadic_forwarding.rxpp
             -DOUTPUT_FILE=${CMAKE_CURRENT_BINARY_DIR}/rxpp_variadic_forwarding.out.crexx
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_variadic_forwarding.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_variadic_forwarding PROPERTIES
        LABELS "preprocessor;macros;regression")

add_test(NAME rxpp_unset
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_unset
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_unset.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_unset PROPERTIES
        LABELS "preprocessor;directives;regression")

add_test(NAME rxpp_assert
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_assert
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_assert.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_assert PROPERTIES
        LABELS "preprocessor;directives;diagnostics;regression")

add_test(NAME rxpp_diagnostic_directives
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_diagnostic_directives
             -DOK_INPUT=${CMAKE_CURRENT_SOURCE_DIR}/rxpp_diagnostic_directives.rxpp
             -DERROR_INPUT=${CMAKE_CURRENT_SOURCE_DIR}/rxpp_diagnostic_error.rxpp
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_diagnostic_directives.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_diagnostic_directives PROPERTIES
        LABELS "preprocessor;directives;diagnostics;regression")

add_test(NAME rxpp_loadmacro
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DSOURCE_ROOT=${CMAKE_SOURCE_DIR}
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_loadmacro
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_loadmacro.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_loadmacro PROPERTIES
        LABELS "preprocessor;macros;regression")

add_test(NAME rxpp_mcall_depth
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DSOURCE_ROOT=${CMAKE_SOURCE_DIR}
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_mcall_depth
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_mcall_depth.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_mcall_depth PROPERTIES
        LABELS "preprocessor;macros;regression")

if (ENABLE_PARSER_MODE)
    add_test(NAME rxpp_sh_srcmap
             COMMAND ${CMAKE_COMMAND}
                 -DRXPP_BIN=$<TARGET_FILE:rxpp>
                 -DRXPP_SH_BIN=$<TARGET_FILE:rxpp_sh>
                 -DPARSER_TESTER_BIN=$<TARGET_FILE:parser_tester>
                 -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
                 -DDUMP_AST_FILE=${CMAKE_SOURCE_DIR}/compiler/tests/highlighting/dump_ast.txt
                 -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_sh_srcmap
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_sh_srcmap.cmake
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(rxpp_sh_srcmap PROPERTIES
            LABELS "preprocessor;syntax_highlighting;srcmap"
            RESOURCE_LOCK syntax_highlighting_parser
            RUN_SERIAL TRUE)

    add_test(NAME rxpp_sh_default_lookup
             COMMAND ${CMAKE_COMMAND}
                 -DRXPP_BIN=$<TARGET_FILE:rxpp>
                 -DRXPP_SH_BIN=$<TARGET_FILE:rxpp_sh>
                 -DPARSER_TESTER_BIN=$<TARGET_FILE:parser_tester>
                 -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
                 -DDUMP_AST_FILE=${CMAKE_SOURCE_DIR}/compiler/tests/highlighting/dump_ast.txt
                 -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_sh_default_lookup
                 -DRXPP_SH_USE_ENV=OFF
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_sh_srcmap.cmake
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(rxpp_sh_default_lookup PROPERTIES
            LABELS "preprocessor;syntax_highlighting;srcmap"
            RESOURCE_LOCK syntax_highlighting_parser
            RUN_SERIAL TRUE)

    add_test(NAME rxpp_sh_tokens
             COMMAND ${CMAKE_COMMAND}
                 -DRXPP_BIN=$<TARGET_FILE:rxpp>
                 -DRXPP_SH_BIN=$<TARGET_FILE:rxpp_sh>
                 -DPARSER_TESTER_BIN=$<TARGET_FILE:parser_tester>
                 -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
                 -DDUMP_AST_FILE=${CMAKE_SOURCE_DIR}/compiler/tests/highlighting/dump_ast.txt
                 -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_sh_tokens
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_sh_tokens.cmake
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(rxpp_sh_tokens PROPERTIES
            LABELS "preprocessor;syntax_highlighting"
            RESOURCE_LOCK syntax_highlighting_parser
            RUN_SERIAL TRUE)

    # Exercise the Unix alarm and the per-request wait once in qualification.
    # Keep the ordinary token smoke test free of the artificial delay.
    if(UNIX)
        add_test(NAME rxpp_sh_driver
                 COMMAND ${CMAKE_COMMAND}
                     -DRXPP_BIN=$<TARGET_FILE:rxpp>
                     -DRXPP_SH_BIN=$<TARGET_FILE:rxpp_sh>
                     -DPARSER_TESTER_BIN=$<TARGET_FILE:parser_tester>
                     -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
                     -DDUMP_AST_FILE=${CMAKE_SOURCE_DIR}/compiler/tests/highlighting/dump_ast.txt
                     -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_sh_driver
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_sh_driver.cmake)
        set_tests_properties(rxpp_sh_driver PROPERTIES
                LABELS "preprocessor;syntax_highlighting;qualification"
                RESOURCE_LOCK syntax_highlighting_parser)
        crexx_register_test_prep_targets(TESTS rxpp_sh_driver
                TARGETS rxpp_sh parser_tester library compiler_exit_bin)
    endif()
endif()

add_test(NAME rxpp_diagnostics
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_diagnostics
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -DMESSAGE_PATH=${CMAKE_SOURCE_DIR}/messages
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_diagnostics.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_diagnostics PROPERTIES LABELS "preprocessor;diagnostics")

add_test(NAME rxpp_flow_stats
         COMMAND ${CMAKE_COMMAND}
             -DRXPP_BIN=$<TARGET_FILE:rxpp>
             -DINPUT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rxpp_flow_stats.rxpp
             -DMACLIB_FILE=${CMAKE_SOURCE_DIR}/preprocessor/maclib.rexx
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_flow_stats
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_flow_stats.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_flow_stats PROPERTIES LABELS "preprocessor;diagnostics")

add_test(NAME rxpp_diagnostic_catalogs
         COMMAND ${CMAKE_COMMAND}
             -DRXC_BIN=$<TARGET_FILE:rxc>
             -DRXAS_BIN=$<TARGET_FILE:rxas>
             -DRXVM_BIN=${CREXX_RXVM_EXECUTABLE}
             -DBIN_DIR=${CMAKE_BINARY_DIR}/bin
             -DSOURCE_ROOT=${CMAKE_SOURCE_DIR}
             -DWORK=${CMAKE_CURRENT_BINARY_DIR}/rxpp_diagnostic_catalogs
             -P ${CMAKE_CURRENT_SOURCE_DIR}/run_rxpp_diagnostic_catalogs.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(rxpp_diagnostic_catalogs PROPERTIES LABELS "preprocessor;diagnostics")

crexx_label_smoke_tests(
        rxpp_smoke
        rxpp_fortran_block
        rxpp_rexxscript_block
        rxpp_command_pcl
        rxpp_srcmap
        rxpp_relative_include
        rxpp_script_macro_exact_match
        rxpp_variadic_forwarding
        rxpp_unset
        rxpp_assert
        rxpp_loadmacro
        rxpp_mcall_depth
        rxpp_sh_tokens
        rxpp_diagnostics
        rxpp_flow_stats
        PREP_TARGETS rxpp
)
crexx_register_test_prep_targets(
        TESTS rxpp_smoke rxpp_srcmap rxpp_relative_include
              rxpp_script_macro_exact_match rxpp_variadic_forwarding rxpp_loadmacro
              rxpp_mcall_depth
        TARGETS rxc)
if(ENABLE_PARSER_MODE)
    crexx_register_test_prep_targets(
            TESTS rxpp_sh_tokens rxpp_sh_srcmap rxpp_sh_default_lookup
            TARGETS rxpp_sh parser_tester library compiler_exit_bin)
endif()

crexx_finalize_directory_qa_tiers()
