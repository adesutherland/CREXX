cmake_minimum_required(VERSION 3.24)
project(InstalledToolChecks NONE)
enable_testing()

get_filename_component(sources "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(bin "${ROOT}/bin")
set(exe "${CMAKE_EXECUTABLE_SUFFIX}")
foreach(tool IN ITEMS crexx llrexx crexx-contract rxpp rxdb rxdas rxlang rxbuild
        rxc-b rxc-c rxc-g rxas rxlink rxvm rxbvm rxvme rxbvme rexxscript rexxscript1)
    if(NOT EXISTS "${bin}/${tool}${exe}")
        message(FATAL_ERROR "Missing installed command: ${tool}")
    endif()
endforeach()
foreach(file IN ITEMS include/rxvml.h include/rxpa/crexxpa.h bin/library.rxbin
        bin/classlib.rxbin bin/classlib_native.rxbin bin/rxfnsl.rxbin
        bin/rxfnsc.rxbin bin/rxfnsg.rxbin bin/ui.rxbin bin/rexxscript.rxbin
        bin/veclib.rxbin bin/rexxscript1.rxbin share/crexx/ui/contracts/ui-contract.ts
        share/crexx/ui/contracts/ui-contract.schema.json share/crexx/ui/contracts/CATALOGUE.md)
    if(NOT EXISTS "${ROOT}/${file}")
        message(FATAL_ERROR "Missing installed file: ${file}")
    endif()
endforeach()

# Build a fresh independent program using just the installed commands.
add_test(NAME compile-b COMMAND "${bin}/rxc-b${exe}" -x --no-exe-import -i "${bin}"
    -o check "${sources}/lib/rxfnsb/tests_functional/ts_reverse.crexx")
add_test(NAME assemble-b COMMAND "${bin}/rxas${exe}" check)
set_tests_properties(assemble-b PROPERTIES DEPENDS compile-b)
add_test(NAME link-b COMMAND "${bin}/rxlink${exe}" -s -o check-linked check.rxbin "${bin}/library.rxbin")
set_tests_properties(link-b PROPERTIES DEPENDS assemble-b)
foreach(vm IN ITEMS rxvm rxbvm rxtvm)
    if(EXISTS "${bin}/${vm}${exe}")
        add_test(NAME reverse-${vm} COMMAND "${bin}/${vm}${exe}" --no-autoload check-linked.rxbin)
        set_tests_properties(reverse-${vm} PROPERTIES DEPENDS link-b PASS_REGULAR_EXPRESSION "PASS: reverse")
    endif()
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/check.rxs" "say 6 * 7\n")
add_test(NAME script COMMAND "${bin}/rexxscript${exe}" check.rxs)
set_tests_properties(script PROPERTIES PASS_REGULAR_EXPRESSION "^42[\r\n]+$")
add_test(NAME classic COMMAND "${bin}/llrexx${exe}"
    "${sources}/compiler/tests/rexx_src/levelc_labels_literals.rexx")
set_tests_properties(classic PROPERTIES PASS_REGULAR_EXPRESSION "double")

set(INSTALLED_SDK ON)
add_subdirectory(../native-components providers)
