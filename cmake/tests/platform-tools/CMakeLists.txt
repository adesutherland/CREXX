cmake_minimum_required(VERSION 3.24)
project(InstalledToolChecks NONE)
enable_testing()

get_filename_component(sources "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(bin "${ROOT}/bin")
set(exe "${CMAKE_EXECUTABLE_SUFFIX}")
if(EXPECTED_VM)
    file(READ_SYMLINK "${bin}/rxvm" default_vm)
    if(NOT default_vm STREQUAL EXPECTED_VM)
        message(FATAL_ERROR "rxvm points to ${default_vm}, expected ${EXPECTED_VM}")
    endif()
elseif(WIN32)
    # The MinGW kit ships both engines. MSVC builds only the switch VM.
    set(default_vm rxbvm)
    if(EXISTS "${bin}/rxtvm.exe")
        set(default_vm rxtvm)
    endif()
    add_test(NAME default-vm COMMAND "${CMAKE_COMMAND}" -E compare_files
        "${bin}/rxvm.exe" "${bin}/${default_vm}.exe")
endif()
foreach(tool IN ITEMS crexx llrexx crexx-contract rxpp rxppe rxdb rxdas rxlang rxbuild
        rxc rxc-b rxc-c rxc-g rxas rxlink rxvm rxbvm rxnano rxvme rxbvme rexxscript rexxscript1)
    if(NOT EXISTS "${bin}/${tool}${exe}")
        message(FATAL_ERROR "Missing installed command: ${tool}")
    endif()
endforeach()
foreach(retired IN ITEMS rxc-legacy rxc-c-legacy lemon re2c)
    if(EXISTS "${bin}/${retired}${exe}")
        message(FATAL_ERROR "Optional tool in the installed SDK: ${retired}")
    endif()
endforeach()
if(NOT CORE_ONLY)
    set(headers include/rxvml.h include/rxpa/crexxpa.h include/rxnano.h)
endif()
if(NOT EXISTS "${bin}/librxnano.a" AND NOT EXISTS "${bin}/rxnano.lib")
    message(FATAL_ERROR "Missing RXNano static library in ${bin}")
endif()
foreach(file IN ITEMS ${headers} include/rxnano_forge_rt.h bin/library.rxbin
        bin/rxexpand.rxbin bin/rxexpandgrammar.rxbin bin/maclib.rexx bin/macsys.rexx
        bin/classlib.rxbin bin/classlib_native.rxbin bin/rxfnsl.rxbin
        bin/rxfnsc.rxbin bin/rxfnsg.rxbin bin/ui.rxbin bin/rexxscript.rxbin
        bin/llgcompiler.rxbin bin/llgdynamic.rxbin
        bin/veclib.rxbin bin/rexxscript1.rxbin share/crexx/ui/contracts/ui-contract.ts
        share/crexx/ui/contracts/ui-contract.schema.json share/crexx/ui/contracts/CATALOGUE.md)
    if(NOT EXISTS "${ROOT}/${file}")
        message(FATAL_ERROR "Missing installed file: ${file}")
    endif()
endforeach()

# An unrelated RXPP link recipe beside the input must not suppress .rxppe execution.
set(expand_work "${CMAKE_CURRENT_BINARY_DIR}/RXEXPAND example")
configure_file("${sources}/preprocessor/rxexpand/tests/installed.rxppe" "${expand_work}/installed.rxppe" COPYONLY)
configure_file("${sources}/preprocessor/rxexpand/tests/installed.inc" "${expand_work}/installed.inc" COPYONLY)
add_test(NAME rxexpand-installed COMMAND "${bin}/crexx${exe}" "${expand_work}/installed.rxppe")
set_tests_properties(rxexpand-installed PROPERTIES WORKING_DIRECTORY "${expand_work}"
    PASS_REGULAR_EXPRESSION "RXEXPAND 42[\r\n]+SCRIPT 17[\r\n]+JOIN a b")
# Exercise Windows source lines even when the runner checks out files with LF.
configure_file("${sources}/preprocessor/rxexpand/erexx_matrix_assert.rxppe"
    "${expand_work}/matrix.rxppe" @ONLY NEWLINE_STYLE CRLF)
add_test(NAME rxexpand-matrix COMMAND "${bin}/rxppe${exe}"
    "${expand_work}/matrix.rxppe" "${expand_work}/matrix.crexx")
configure_file("${sources}/preprocessor/rxexpand/erexx_features.rxppe"
    "${expand_work}/features.rxppe" @ONLY NEWLINE_STYLE CRLF)
add_test(NAME rxexpand-features COMMAND "${bin}/rxppe${exe}"
    "${expand_work}/features.rxppe" "${expand_work}/features.crexx")
set_tests_properties(rxexpand-matrix rxexpand-features PROPERTIES WORKING_DIRECTORY "${expand_work}")
set_tests_properties(rxexpand-features PROPERTIES PASS_REGULAR_EXPRESSION "PASS: RXEXPAND eREXX features")

# Exercise the public command with just the installed siblings. Keep
# source roots private so dependency checks have one known source each.
foreach(level IN ITEMS b g)
    set(work "${CMAKE_CURRENT_BINARY_DIR}/dispatch-${level}")
    file(MAKE_DIRECTORY "${work}")
    file(WRITE "${work}/original.txt" "options level${level}\nmain: procedure\n  say 'original'\n")
    file(WRITE "${work}/changed.txt" "options level${level}\nmain: procedure\n  say 'changed'\n")
    set(compiler "${bin}/rxc${exe}" -x --no-exe-import)
    add_test(NAME reset-${level} COMMAND "${CMAKE_COMMAND}" -E copy original.txt sample.crexx)
    add_test(NAME dispatch-${level} COMMAND ${compiler} --project-dependencies sample.dep
        --import-resolution-report imports.json -o sample sample.crexx)
    add_test(NAME reuse-${level} COMMAND ${compiler} --check-project-dependencies sample.dep sample.crexx)
    add_test(NAME edit-${level} COMMAND "${CMAKE_COMMAND}" -E copy changed.txt sample.crexx)
    add_test(NAME stale-${level} COMMAND ${compiler} --check-project-dependencies sample.dep sample.crexx)
    set_tests_properties(reset-${level} dispatch-${level} reuse-${level} edit-${level} stale-${level}
        PROPERTIES WORKING_DIRECTORY "${work}")
    set_tests_properties(dispatch-${level} PROPERTIES DEPENDS reset-${level})
    set_tests_properties(reuse-${level} PROPERTIES DEPENDS dispatch-${level})
    set_tests_properties(edit-${level} PROPERTIES DEPENDS reuse-${level})
    set_tests_properties(stale-${level} PROPERTIES DEPENDS edit-${level} WILL_FAIL TRUE)
endforeach()
add_test(NAME dispatch-classic COMMAND "${bin}/rxc${exe}" --no-exe-import -i "${bin}"
    -o classic "${sources}/compiler/tests/rexx_src/levelc_labels_literals.rexx")
add_test(NAME assemble-classic COMMAND "${bin}/rxas${exe}" classic)
set_tests_properties(assemble-classic PROPERTIES DEPENDS dispatch-classic)
add_test(NAME run-classic-unlinked COMMAND "${bin}/rxvm${exe}" -l "${bin}" classic.rxbin)
set_tests_properties(run-classic-unlinked PROPERTIES DEPENDS assemble-classic
    PASS_REGULAR_EXPRESSION "start[\r\n]+double" FAIL_REGULAR_EXPRESSION "PANIC:|ERROR:")
add_test(NAME dispatch-explicit COMMAND "${bin}/rxc${exe}" --level levelg --no-exe-import
    -i "${bin}" -o dispatch-explicit "${CMAKE_CURRENT_LIST_DIR}/branch-g.crexx")
add_test(NAME dispatch-invalid COMMAND "${bin}/rxc${exe}" --level unknown
    -o dispatch-invalid "${CMAKE_CURRENT_LIST_DIR}/branch-g.crexx")
set_tests_properties(dispatch-invalid PROPERTIES WILL_FAIL TRUE)

# Build a fresh independent program using just the installed commands.
add_test(NAME compile-b COMMAND "${bin}/rxc-b${exe}" -x --no-exe-import -i "${bin}"
    -o check "${sources}/lib/rxfnsb/tests_functional/ts_reverse.crexx")
add_test(NAME assemble-b COMMAND "${bin}/rxas${exe}" check)
set_tests_properties(assemble-b PROPERTIES DEPENDS compile-b)
add_test(NAME link-b COMMAND "${bin}/rxlink${exe}" -s -o check-linked check.rxbin "${bin}/library.rxbin")
set_tests_properties(link-b PROPERTIES DEPENDS assemble-b)
add_test(NAME link-b-be COMMAND "${bin}/rxlink${exe}" -s --xip --endian=be -o check-linked-be check.rxbin "${bin}/library.rxbin")
set_tests_properties(link-b-be PROPERTIES DEPENDS assemble-b)
add_test(NAME reverse-rxnano COMMAND "${bin}/rxnano${exe}" --no-autoload check-linked.rxbin)
set_tests_properties(reverse-rxnano PROPERTIES DEPENDS link-b PASS_REGULAR_EXPRESSION "PASS: reverse")
add_test(NAME reverse-rxnano-be COMMAND "${bin}/rxnano${exe}" --no-autoload check-linked-be.rxbin)
set_tests_properties(reverse-rxnano-be PROPERTIES DEPENDS link-b-be PASS_REGULAR_EXPRESSION "PASS: reverse")
# A source checkout or another SDK must not supply a missing runtime header.
# Installer inspection can run without a host compiler, particularly on Windows.
file(STRINGS "${bin}/crexx_native_compiler" nano_cc_name LIMIT_COUNT 1)
find_program(nano_cc NAMES "${nano_cc_name}" NO_CACHE)
set(nano_output check-nano.c)
if(nano_cc)
    set(nano_output "check-nano${exe}")
    add_test(NAME reverse-nano-c90 COMMAND "${CMAKE_CURRENT_BINARY_DIR}/${nano_output}")
    set_tests_properties(reverse-nano-c90 PROPERTIES DEPENDS forge-nano-c90
        PASS_REGULAR_EXPRESSION "PASS: reverse")
endif()
add_test(NAME forge-nano-c90 COMMAND "${CMAKE_COMMAND}" -E env
    --unset=CREXX_HOME --unset=CREXX_REPO_ROOT --unset=CREXX_FORGE_CC
    "${bin}/rxforge${exe}" --runtime=rxnano --target=c90 -s --no-stdlib -o "${nano_output}" check-linked.rxbin)
set_tests_properties(forge-nano-c90 PROPERTIES DEPENDS link-b)
foreach(vm IN ITEMS rxvm rxbvm rxtvm)
    if(EXISTS "${bin}/${vm}${exe}")
        add_test(NAME reverse-${vm} COMMAND "${bin}/${vm}${exe}" --no-autoload check-linked.rxbin)
        set_tests_properties(reverse-${vm} PROPERTIES DEPENDS link-b PASS_REGULAR_EXPRESSION "PASS: reverse")
    endif()
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/check.rxs" "say 6 * 7\n")
add_test(NAME script COMMAND "${bin}/rexxscript${exe}" check.rxs)
set_tests_properties(script PROPERTIES PASS_REGULAR_EXPRESSION "^42[\r\n]+$")
add_test(NAME run-g-rexxscript COMMAND "${bin}/rxc-g${exe}" --run
    "${sources}/langtools/compilers/levelg/tests/run_rexxscript.crexx")
add_test(NAME classic COMMAND "${bin}/llrexx${exe}"
    "${sources}/compiler/tests/rexx_src/levelc_labels_literals.rexx")
set_tests_properties(classic PROPERTIES PASS_REGULAR_EXPRESSION "double")
add_test(NAME run-g COMMAND "${bin}/crexx${exe}" --run --
    "${CMAKE_CURRENT_LIST_DIR}/branch-g.crexx" -n "" "two words" demo.graph.build)
set_tests_properties(run-g PROPERTIES
    ENVIRONMENT "CREXX_HOME=${ROOT}"
    PASS_REGULAR_EXPRESSION "^4[|]-n[|][|]two words[|]demo[.]graph[.]build[\r\n]+$")

set(INSTALLED_SDK ON)
add_subdirectory(../native-components providers)

if(CHECK_EXAMPLES)
    # Exercise the installed --program driver with a single source (#758).
    # Use the reviewed VM from the PR when checking a promotion.
    if(NOT PROGRAM_VM)
        set(PROGRAM_VM "${bin}/rxbvm")
    endif()
    configure_file("${sources}/lib/rxfnsb/tests_functional/ts_reverse.crexx"
        "program-source/reverse.crexx" COPYONLY)
    # #763 checks both sides of a Classic external call. Reuse those results
    # only for identical installed tools, libraries and plugins. All relocation
    # and example tests below still run on each extracted installation.
    if(CLASSIC_PROVIDER_REFERENCE)
        find_program(DIFF_EXECUTABLE diff REQUIRED)
        add_test(NAME classic-provider-identical COMMAND "${DIFF_EXECUTABLE}"
            -qr "${CLASSIC_PROVIDER_REFERENCE}/bin" "${bin}")
    else()
        foreach(mode IN ITEMS optimize nooptimize)
            add_test(NAME classic-provider-${mode} COMMAND "${CMAKE_COMMAND}"
                "-DRXC=${bin}/rxc${exe}" "-DRXAS=${bin}/rxas${exe}"
                "-DRXLINK=${bin}/rxlink${exe}" "-DRXVM=${PROGRAM_VM}${exe}"
                "-DBINDIR=${bin}" "-DSOURCE_DIR=${sources}/compiler/tests/rexx_src"
                "-DBUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}" "-DNOOPT=$<STREQUAL:${mode},nooptimize>"
                -P "${sources}/compiler/tests/levelc_parse_source_external.cmake")
        endforeach()
    endif()
    foreach(mode IN ITEMS optimize nooptimize)
        add_test(NAME program-build-${mode} COMMAND "${bin}/crexx${exe}"
            --program "program-${mode}" --${mode} --rebuild
            "program-source/reverse.crexx" -l "${bin}/library.rxbin")
        add_test(NAME program-run-${mode} COMMAND "${PROGRAM_VM}${exe}"
            --no-autoload "program-${mode}.rxbin")
        set_tests_properties(program-run-${mode} PROPERTIES
            DEPENDS program-build-${mode} PASS_REGULAR_EXPRESSION "^PASS: reverse[\r\n]+$")
    endforeach()

    set(array "${ROOT}/examples/functions/array-formatting")
    foreach(vm IN ITEMS rxbvm rxtvm)
        if(EXISTS "${bin}/${vm}${exe}")
            add_test(NAME formatting-${vm} COMMAND "${bin}/${vm}${exe}" --no-autoload
                "${array}/array_formatting_example.rxbin" "${array}/arrayformatdemo.rxbin" "${bin}/library.rxbin")
            add_test(NAME pprint-${vm} COMMAND "${bin}/${vm}${exe}" --no-autoload
                "${ROOT}/examples/exits/pprint/pprint_example_program.rxbin"
                "${array}/arrayformatdemo.rxbin" "${bin}/library.rxbin")
            set_tests_properties(formatting-${vm} PROPERTIES PASS_REGULAR_EXPRESSION "PASS: array formatting example")
            set_tests_properties(pprint-${vm} PROPERTIES PASS_REGULAR_EXPRESSION "PASS: pprint exit example")
        endif()
    endforeach()
endif()
