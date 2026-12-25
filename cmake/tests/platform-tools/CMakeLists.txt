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
foreach(tool IN ITEMS crexx llrexx crexx-contract rxpp rxdb rxdas rxlang rxbuild
        rxc-b rxc-c rxc-g rxas rxlink rxvm rxbvm rxvme rxbvme rexxscript rexxscript1)
    if(NOT EXISTS "${bin}/${tool}${exe}")
        message(FATAL_ERROR "Missing installed command: ${tool}")
    endif()
endforeach()
if(NOT CORE_ONLY)
    set(headers include/rxvml.h include/rxpa/crexxpa.h)
endif()
foreach(file IN ITEMS ${headers} bin/library.rxbin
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

if(CHECK_EXAMPLES)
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
