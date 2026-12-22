include("${CMAKE_CURRENT_LIST_DIR}/CrexxToolDependencies.cmake")
include_guard(GLOBAL)

# An ordinary donor is deliberately opt-in. Original/full builds retain every
# instrumented producer invocation. Only audited callers use this helper.
set(CREXX_QA_FIXTURE_TREE "" CACHE PATH "Prepared ordinary bytecode donor for runtime sanitizer QA")
option(CREXX_QA_OWNERS "Prepare only the selected sanitizer owners with an installed bootstrap" OFF)
set(CREXX_QA_PROVIDER_BYTECODE "" CACHE PATH "Verified product prefix for the sustained VM provider fixture")
set(CREXX_QA_PROVIDER_SHA256 "")
if(CREXX_QA_PROVIDER_BYTECODE)
    # Only these four bytecode files participate. An unpaired product or a
    # mixture of different bootstrap/library generations uses the source rules.
    set(_qa_hashes "")
    foreach(_image library rxcexits classlib rxfnsg)
        set(_file "${CREXX_QA_PROVIDER_BYTECODE}/bin/${_image}.rxbin")
        if(NOT CREXX_BOOTSTRAP_DIR OR NOT EXISTS "${_file}" OR IS_DIRECTORY "${_file}" OR IS_SYMLINK "${_file}")
            break()
        endif()
        file(SIZE "${_file}" _size)
        if(NOT _size)
            break()
        endif()
        file(SHA256 "${_file}" _sha)
        if(_image MATCHES "^(library|rxcexits)$")
            # A native-only seed has no provider pair to authenticate.
            set(_bootstrap_file "${CREXX_BOOTSTRAP_DIR}/bin/${_image}.rxbin")
            if(NOT EXISTS "${_bootstrap_file}" OR IS_DIRECTORY "${_bootstrap_file}")
                break()
            endif()
            file(SHA256 "${_bootstrap_file}" _bootstrap_sha)
            if(NOT _sha STREQUAL _bootstrap_sha)
                break()
            endif()
        endif()
        list(APPEND _qa_hashes "${_sha}")
    endforeach()
    list(LENGTH _qa_hashes _count)
    if(_count EQUAL 4)
        string(SHA256 CREXX_QA_PROVIDER_SHA256 "${_qa_hashes}")
    else()
        message(STATUS "QA provider bytecode unavailable or incompatible. Using source libraries.")
        set(CREXX_QA_PROVIDER_BYTECODE "")
    endif()
endif()
set(CREXX_QA_FIXTURE_HELPER "${CMAKE_CURRENT_LIST_DIR}/../tools/sanitizer-fixtures.cjs")
string(TOUPPER "${CMAKE_BUILD_TYPE}" _qa_configuration)
set(_qa_native_flags "${CMAKE_C_FLAGS} ${CMAKE_CXX_FLAGS} ${CMAKE_C_FLAGS_${_qa_configuration}} ${CMAKE_CXX_FLAGS_${_qa_configuration}}")
if(_qa_native_flags MATCHES "-fsanitize=address")
    set(CREXX_QA_AUDIT_NATIVE_SOURCES TRUE)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()
if(CREXX_QA_PORTABLE_DIR OR CREXX_QA_PORTABLE_SHA256)
    include("${CMAKE_CURRENT_LIST_DIR}/CrexxQaPortable.cmake")
endif()
if(CREXX_QA_FIXTURE_TREE)
    if(CMAKE_CONFIGURATION_TYPES OR NOT CMAKE_GENERATOR STREQUAL "Ninja")
        message(FATAL_ERROR "External QA fixtures require the qualified single-config Ninja build")
    endif()
    crexx_developer_test_runtime()
    get_filename_component(CREXX_QA_FIXTURE_TREE "${CREXX_QA_FIXTURE_TREE}" ABSOLUTE)
    file(WRITE "${CMAKE_BINARY_DIR}/.crexx-external-fixtures-used" "${CREXX_QA_FIXTURE_TREE}\n")
    add_custom_target(qa-fixture-identity
        COMMAND "${CREXX_NODE}" "${CREXX_QA_FIXTURE_HELPER}"
            validate --build-dir "${CMAKE_BINARY_DIR}"
        VERBATIM)
endif()

# A relocated seed supplies rxc without the target's library and certified
# exits. Give small fixtures that use the default exits an explicit runtime
# root, even when their source has no IMPORT statement.
function(crexx_fixture_exit_imports target directory dependencies)
    set(_dir "${CMAKE_CURRENT_BINARY_DIR}/imports/${target}")
    crexx_add_import_root("${target}" DIRECTORY "${_dir}" OUTPUT_VARIABLE _files
        FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin" "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"
        DEPENDS library compiler_exit_bin)
    set(${directory} "${_dir}" PARENT_SCOPE)
    set(${dependencies} "${target}" ${_files} PARENT_SCOPE)
endfunction()

function(crexx_add_fixture_command)
    # Preserve argument boundaries when forwarding the ordinary command,
    # including literal/escaped semicolons in import paths.
    set(_original)
    math(EXPR _last "${ARGC} - 1")
    foreach(_i RANGE 0 ${_last})
        string(REPLACE ";" "\\;" _item "${ARGV${_i}}")
        list(APPEND _original "${_item}")
    endforeach()
    cmake_parse_arguments(PARSE_ARGV 0 FIX "VERBATIM;COMMAND_EXPAND_LISTS;USES_TERMINAL"
        "WORKING_DIRECTORY;COMMENT;JOB_POOL" "OUTPUT;BYPRODUCTS;DEPENDS;COMMAND")
    if(NOT FIX_OUTPUT)
        message(FATAL_ERROR "Audited QA fixture command requires OUTPUT")
    endif()
    set(_files)
    # ABSOLUTE expands Windows DOS short names. Normalize the root with the
    # same operation as outputs before comparing containment.
    get_filename_component(_build_absolute "${CMAKE_BINARY_DIR}" ABSOLUTE)
    foreach(_file IN LISTS FIX_OUTPUT FIX_BYPRODUCTS)
        if(NOT _file MATCHES "\\.(rxbin|rxas|crexx|rexx|c|qa-output)$" OR _file MATCHES "\\$<")
            message(FATAL_ERROR "Unaudited QA fixture output: ${_file}")
        endif()
        get_filename_component(_absolute "${_file}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
        file(RELATIVE_PATH _relative "${_build_absolute}" "${_absolute}")
        if(_relative MATCHES "^\\.\\./" OR IS_ABSOLUTE "${_relative}")
            message(FATAL_ERROR "QA fixture must belong to the build tree: ${_file}")
        endif()
        list(APPEND _files "${_relative}")
    endforeach()
    set_property(GLOBAL APPEND PROPERTY CREXX_QA_FIXTURE_FILES ${_files})
    if(CREXX_QA_PORTABLE_DIR)
        list(GET _files 0 _portable)
        if(_portable STREQUAL "lib/classlib/linked/main/classlib.rxbin")
            set(_portable "bin/classlib.rxbin")
        endif()
        if(_portable IN_LIST CREXX_QA_PORTABLE_FILES)
            crexx_portable_copy("${_portable}" "${FIX_OUTPUT}" ${FIX_BYPRODUCTS})
            return()
        endif()
    endif()
    # Import the exact final images, preserving private seed vs public
    # paths. The original publication commands still own the atomic copy.
    if(CREXX_QA_IMPORT AND CMAKE_BUILD_TYPE STREQUAL "Release" AND NOT CREXX_QA_FIXTURE_TREE)
        set(_image "")
        if(_files MATCHES "^(stage0/)?bin/[^/;]+[.]rxbin$")
            set(_image "${_files}")
        elseif(_files STREQUAL "langtools/stage1-levelb/rxc-b-linked.rxbin" OR
                _files STREQUAL "langtools/compilers/levelc/backend/opt/rxc-c-command-linked.rxbin")
            set(_image "${_files}")
        elseif(_files MATCHES "^lib/rxfnsb/(rxas/library-rxas|rexx/library-rexx)[.]rxbin$")
            set(_image "${_files}")
        elseif(FIX_OUTPUT MATCHES "/rxfnsl/rexx/ll[a-z]+[.]rxbin$")
            # Preserve the compiler output inspected by Level L QA alongside
            # the assembled member. The two stages have distinct import roots.
            list(GET _files 0 _image)
        elseif(_files MATCHES "^lib/rxfnsl/(analysis|rxas|assemble|execute)/ll[a-z0-9]+[.]rxbin$")
            set(_image "${_files}")
        elseif(_files MATCHES "^(lib|stage0)/(rxfnsl/[^/]+|rxfnsc|classlib)/linked/((main|native)/)?(rxfnsl[-a-z]*|rxfnsc|classlib|classlib_native)[.]rxbin$")
            set(_image "bin/${CMAKE_MATCH_5}.rxbin")
            if(CMAKE_MATCH_1 STREQUAL "stage0")
                set(_image "stage0/${_image}")
            endif()
        elseif(FIX_OUTPUT STREQUAL "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin")
            set(_image "bin/rxfnsg.rxbin")
        endif()
        if(_image)
            set(_members ${_files})
            list(POP_FRONT _members)
            set(_copies)
            set(_inputs)
            foreach(_member IN LISTS _members)
                if(NOT _member MATCHES "^(lib/rxfnsg/rexx/stage-g/work/members/|(stage0|lib)/rxfnsl/rexx/ll[a-z]+[.]rxas$)" OR
                        NOT EXISTS "${CREXX_QA_IMPORT}/${_member}")
                    set(_image "")
                    break()
                endif()
                list(APPEND _inputs "${CREXX_QA_IMPORT}/${_member}")
                list(APPEND _copies COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CREXX_QA_IMPORT}/${_member}" "${CMAKE_BINARY_DIR}/${_member}")
            endforeach()
            foreach(_root IN ITEMS . product libraries host)
                set(_cached "${CREXX_QA_IMPORT}/${_root}/${_image}")
                if(_image AND EXISTS "${_cached}")
                    set(_paired_inputs ${_inputs})
                    if(_image STREQUAL "bin/rxcexits.rxbin")
                        list(APPEND _paired_inputs "${CMAKE_BINARY_DIR}/bin/library.rxbin")
                        if(TARGET library)
                            list(APPEND _paired_inputs library)
                        endif()
                    endif()
                    add_custom_command(OUTPUT ${FIX_OUTPUT} BYPRODUCTS ${FIX_BYPRODUCTS}
                        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_cached}" "${FIX_OUTPUT}"
                        ${_copies} DEPENDS "${_cached}" ${_paired_inputs}
                        COMMENT "Reusing verified ${_image}" VERBATIM)
                    return()
                endif()
            endforeach()
        endif()
    endif()
    if(NOT CREXX_QA_FIXTURE_TREE)
        crexx_add_tool_command(${_original})
        return()
    endif()
    if(FIX_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "Unaudited QA fixture command options: ${FIX_UNPARSED_ARGUMENTS}")
    endif()
    # TARGET_FILE creates implicit native prerequisites in the original rule.
    # Retain those prerequisites even though the execution is now a copy.
    string(REGEX MATCHALL "\\$<TARGET_FILE:[A-Za-z0-9_.+-]+>" _tools "${ARGN}")
    # In the dedicated owner build these are complete sealed inputs. Their
    # original producers and import roots belong to the donor. The receiving
    # tree still compiles and links the selected native launchers and VMs.
    if(CREXX_QA_OWNERS AND TARGET crexx-host-rxlink)
        list(GET _files 0 _primary)
        if(_primary MATCHES "^tests/memory/[^/]+[.]rxbin$" OR
           _primary MATCHES "^langtools/(rxlink|rxas|rxdas)/ll(rxlink|rxas|rxdas)-linked[.]rxbin$" OR
           _primary STREQUAL "bin/library.rxbin")
            set(_tools)
            set(FIX_DEPENDS)
        elseif(_primary MATCHES "^tests/san002_[^/]+[.]rxbin$" AND NOT CREXX_QA_PROVIDER_SHA256)
            set(_tools)
            set(FIX_DEPENDS library)
        endif()
    endif()
    # A focused VM build consumes these sealed, self-contained images.
    # Their original link/import prerequisites belong to the donor. The
    # instrumented harnesses link their own native providers independently.
    if(CREXX_QA_RXVM_ONLY AND CREXX_BOOTSTRAP_DIR AND
       (FIX_OUTPUT STREQUAL "${CMAKE_BINARY_DIR}/bin/library.rxbin" OR
        FIX_OUTPUT MATCHES "/langtools/tests/sustained-vm/(values|providers)-linked[.]rxbin$"))
        set(FIX_DEPENDS)
    endif()
    set(_depends ${FIX_DEPENDS} qa-fixture-identity
        "${CREXX_QA_FIXTURE_TREE}/qa-fixtures.json")
    foreach(_tool IN LISTS _tools)
        string(REGEX REPLACE "^\\$<TARGET_FILE:(.*)>$" "\\1" _target "${_tool}")
        list(APPEND _depends "${_target}")
    endforeach()
    foreach(_file IN LISTS _files)
        list(APPEND _depends "${CREXX_QA_FIXTURE_TREE}/${_file}")
    endforeach()
    # Resolve the retained tool dependencies in the same stage as the
    # original rule. Seed fixtures precede the finished rxas executable.
    crexx_add_tool_command(OUTPUT ${FIX_OUTPUT} BYPRODUCTS ${FIX_BYPRODUCTS}
        COMMAND "${CREXX_NODE}" "${CREXX_QA_FIXTURE_HELPER}"
            copy --build-dir "${CMAKE_BINARY_DIR}" --files ${_files}
        DEPENDS ${_depends}
        COMMENT "Taking checked ordinary QA fixtures"
        VERBATIM)
endfunction()

function(_crexx_qa_native_outputs directory)
    get_property(_targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_target IN LISTS _targets)
        get_target_property(_type "${_target}" TYPE)
        set(_path "")
        if(_type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY)$")
            set(_path "$<TARGET_FILE:${_target}>")
        endif()
        set_property(GLOBAL APPEND PROPERTY CREXX_QA_BUILD_TARGETS "${_target}\t${_type}\t${_path}")
        if(CREXX_QA_AUDIT_NATIVE_SOURCES AND NOT _type MATCHES "^(UTILITY|INTERFACE_LIBRARY)$")
            set_property(TARGET "${_target}" PROPERTY EXPORT_COMPILE_COMMANDS ON)
        endif()
        if(_type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY)$")
            set_property(GLOBAL APPEND PROPERTY CREXX_QA_NATIVE_OUTPUTS "$<TARGET_FILE:${_target}>")
        endif()
    endforeach()
    crexx_build_subdirectories(_children "${directory}")
    foreach(_child IN LISTS _children)
        _crexx_qa_native_outputs("${_child}")
    endforeach()
endfunction()

# CTest semantic PASS expressions can override a late nonzero sanitizer exit.
# Keep those semantic oracles and reject diagnostic headers before CTest output
# truncation, appending to any owning failure expressions. Ordinary builds retain
# their original properties.
function(crexx_apply_sanitizer_failure_guards)
    if(NOT CREXX_QA_AUDIT_NATIVE_SOURCES)
        return()
    endif()
    get_property(_tests DIRECTORY PROPERTY TESTS)
    foreach(_test IN LISTS _tests)
        set_property(TEST "${_test}" APPEND PROPERTY
            FAIL_REGULAR_EXPRESSION
            "ERROR: (AddressSanitizer|LeakSanitizer):"
            "SUMMARY: (AddressSanitizer|LeakSanitizer):"
            "AddressSanitizer:DEADLYSIGNAL"
            "AddressSanitizer: CHECK failed"
            "LeakSanitizer has encountered a fatal error")
    endforeach()
endfunction()

function(crexx_finalize_qa_fixtures)
    if(CREXX_QA_PORTABLE_DIR)
        crexx_portable_admission()
    endif()
    get_property(_files GLOBAL PROPERTY CREXX_QA_FIXTURE_FILES)
    list(REMOVE_DUPLICATES _files)
    list(SORT _files)
    string(JOIN "\n" _file_text ${_files})
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/qa-fixture-files.txt" CONTENT "${_file_text}\n")
    _crexx_qa_native_outputs("${CMAKE_SOURCE_DIR}")
    get_property(_build_targets GLOBAL PROPERTY CREXX_QA_BUILD_TARGETS)
    if(TARGET rxvm)
        list(APPEND _build_targets "rxvm\tUTILITY\t${CMAKE_BINARY_DIR}/bin/rxvm${CMAKE_EXECUTABLE_SUFFIX}")
        # Replace the utility entry with the concrete product alias entry.
        list(REMOVE_ITEM _build_targets "rxvm\tUTILITY\t")
    endif()
    string(JOIN "\n" _build_target_text ${_build_targets})
    set(_build_registry "${CMAKE_BINARY_DIR}/qa-build-targets.tsv")
    if(CMAKE_CONFIGURATION_TYPES)
        set(_build_registry "${CMAKE_BINARY_DIR}/qa-build-targets-$<CONFIG>.tsv")
    endif()
    file(GENERATE OUTPUT "${_build_registry}" CONTENT "${_build_target_text}\n")
    get_property(_native GLOBAL PROPERTY CREXX_QA_NATIVE_OUTPUTS)
    if(TARGET rxvm)
        list(APPEND _native "${CMAKE_BINARY_DIR}/bin/rxvm${CMAKE_EXECUTABLE_SUFFIX}")
    endif()
    list(REMOVE_DUPLICATES _native)
    string(JOIN "\n" _native_text ${_native})
    set(_native_inventory "${CMAKE_BINARY_DIR}/qa-native-files.txt")
    if(CMAKE_CONFIGURATION_TYPES)
        set(_native_inventory "${CMAKE_BINARY_DIR}/qa-native-files-$<CONFIG>.txt")
    endif()
    file(GENERATE OUTPUT "${_native_inventory}" CONTENT "${_native_text}\n")

    set(_config "{}")
    if(CREXX_QA_OWNERS AND TARGET crexx-host-rxlink)
        string(JSON _config SET "${_config}" CREXX_QA_OWNERS "\"ON\"")
    endif()
    set(CREXX_QA_LLVM_VERSION "")
    if(TARGET rxvm_jit_orc)
        get_directory_property(CREXX_QA_LLVM_VERSION DIRECTORY "${CMAKE_SOURCE_DIR}/interpreter"
                DEFINITION LLVM_PACKAGE_VERSION)
    endif()
    set(CREXX_QA_HOST_SHA256 "")
    if(CREXX_BOOTSTRAP_DIR)
        file(SHA256 "${CREXX_BOOTSTRAP_DIR}/bootstrap.manifest" CREXX_QA_HOST_SHA256)
    endif()
    get_cmake_property(_variables VARIABLES)
    list(APPEND _variables CMAKE_BUILD_TYPE CMAKE_GENERATOR CMAKE_MAKE_PROGRAM CMAKE_BINARY_DIR CMAKE_HOME_DIRECTORY
        CMAKE_SYSTEM_NAME CMAKE_SYSTEM_PROCESSOR CMAKE_SIZEOF_VOID_P
        CMAKE_C_COMPILER CMAKE_C_COMPILER_ID CMAKE_C_COMPILER_VERSION CMAKE_C_COMPILER_TARGET
        CMAKE_CXX_COMPILER CMAKE_CXX_COMPILER_ID CMAKE_CXX_COMPILER_VERSION CMAKE_CXX_COMPILER_TARGET
        CMAKE_OSX_ARCHITECTURES CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_OSX_SYSROOT
        DSLSH_SOURCE_DIR CREXX_QA_FIXTURE_TREE CREXX_VERSION_OVERRIDE
        CREXX_BOOTSTRAP_DIR CREXX_QA_HOST_SHA256 CREXX_QA_LLVM_VERSION LLVM_DIR
        CREXX_QA_PROVIDER_BYTECODE CREXX_QA_PROVIDER_SHA256
        CREXX_VERSION CREXX_VERSION_CORE CREXX_VERSION_DISPLAY CREXX_BUILD_CHANNEL
        CREXX_BUILD_TIMESTAMP CREXX_BUILD_COMMIT CREXX_BUILD_DIRTY CREXX_BUILD_RESEARCH_COMPILERS
        CREXX_BUILD_TARGET_IO CREXX_BUILD_RXIR_POC)
    list(REMOVE_DUPLICATES _variables)
    foreach(_variable IN LISTS _variables)
        if(_variable MATCHES "^(CREXX_BOOTSTRAP_DIR|CREXX_QA_HOST_SHA256|CREXX_QA_LLVM_VERSION|CREXX_QA_PROVIDER_BYTECODE|CREXX_QA_PROVIDER_SHA256|LLVM_DIR)$" OR
           _variable MATCHES "^(CMAKE_(C|CXX|EXE_LINKER|SHARED_LINKER|MODULE_LINKER)_FLAGS($|_)|ENABLE_|CREXX_LEVEL_|CREXX_VM_)" OR
           _variable MATCHES "^(CMAKE_(BUILD_TYPE|GENERATOR|MAKE_PROGRAM|BINARY_DIR|HOME_DIRECTORY|SYSTEM_NAME|SYSTEM_PROCESSOR|SIZEOF_VOID_P|(C|CXX)_COMPILER(_ID|_VERSION|_TARGET)?|OSX_.*)|DSLSH_SOURCE_DIR|CREXX_QA_FIXTURE_TREE|CREXX_VERSION.*|CREXX_BUILD_(CHANNEL|TIMESTAMP|COMMIT|DIRTY|RESEARCH_COMPILERS|TARGET_IO|RXIR_POC))$")
            set(_value "${${_variable}}")
            string(REPLACE "\\" "\\\\" _value "${_value}")
            string(REPLACE "\"" "\\\"" _value "${_value}")
            string(REPLACE "\n" "\\n" _value "${_value}")
            string(JSON _config SET "${_config}" "${_variable}" "\"${_value}\"")
        endif()
    endforeach()
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/qa-fixture-config.json" CONTENT "${_config}\n")
    if(BUILD_TESTING)
        crexx_developer_test_runtime()
        add_test(NAME sanitizer_strategy_contract
            COMMAND "${CREXX_NODE}" "${CMAKE_SOURCE_DIR}/tools/tests/test_sanitizer_strategy.cjs")
        set_tests_properties(sanitizer_strategy_contract PROPERTIES
            CREXX_PREP_NONE TRUE RUN_SERIAL TRUE TIMEOUT 0 LABELS "essential;sanitizer;contract"
            ENVIRONMENT "CREXX_QA_REQUIRE_ASAN=${CREXX_QA_AUDIT_NATIVE_SOURCES};CREXX_QA_RESEARCH_COMPILERS=$<BOOL:${CREXX_BUILD_RESEARCH_COMPILERS}>;CREXX_QA_TARGET_IO=$<BOOL:${CREXX_BUILD_TARGET_IO}>")
        crexx_developer_test_runtime()
        add_test(NAME sanitizer_fixture_integrity
            COMMAND "${CREXX_NODE}" "${CREXX_QA_FIXTURE_HELPER}"
                validate --build-dir "${CMAKE_BINARY_DIR}" --artifacts)
        set_tests_properties(sanitizer_fixture_integrity PROPERTIES
            CREXX_PREP_NONE TRUE FIXTURES_SETUP qa-fixture-integrity TIMEOUT 0 LABELS "essential;sanitizer;contract")
    endif()
    crexx_apply_sanitizer_failure_guards()
endfunction()
