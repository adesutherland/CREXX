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
set(CREXX_QA_FIXTURE_HELPER "${CMAKE_CURRENT_LIST_DIR}/../tools/sanitizer_fixture_integrity.crexx")
string(TOUPPER "${CMAKE_BUILD_TYPE}" _qa_configuration)
set(_qa_native_flags "${CMAKE_C_FLAGS} ${CMAKE_CXX_FLAGS} ${CMAKE_C_FLAGS_${_qa_configuration}} ${CMAKE_CXX_FLAGS_${_qa_configuration}}")
if(_qa_native_flags MATCHES "-fsanitize=address")
    set(CREXX_QA_AUDIT_NATIVE_SOURCES TRUE)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()
if(CREXX_QA_PORTABLE_DIR OR CREXX_QA_PORTABLE_SHA256)
    include("${CMAKE_CURRENT_LIST_DIR}/CrexxQaPortable.cmake")
endif()
set(CREXX_QA_PREBUILT_VALIDATOR FALSE)
set(CREXX_QA_VALIDATOR_MAIN_REL "qa-fixture-validator/sanitizer_fixture_integrity.rxbin")
set(CREXX_QA_VALIDATOR_COMMON_REL "qa-fixture-validator/qa_common.rxbin")
set(CREXX_QA_ADMITTED_VALIDATOR_DIR "${CMAKE_BINARY_DIR}/CMakeFiles/qa-admitted-validator")
set(CREXX_QA_ADMITTED_VALIDATOR_MAIN "${CREXX_QA_ADMITTED_VALIDATOR_DIR}/sanitizer_fixture_integrity.rxbin")
set(CREXX_QA_ADMITTED_VALIDATOR_COMMON "${CREXX_QA_ADMITTED_VALIDATOR_DIR}/qa_common.rxbin")
set(CREXX_QA_ADMITTED_VALIDATOR_SEAL "${CREXX_QA_ADMITTED_VALIDATOR_DIR}/qa-fixtures.json")
foreach(_qfv_prev_admitted IN ITEMS
        "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}"
        "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}"
        "${CREXX_QA_ADMITTED_VALIDATOR_SEAL}")
    if(EXISTS "${_qfv_prev_admitted}" OR IS_SYMLINK "${_qfv_prev_admitted}")
        if(NOT IS_SYMLINK "${_qfv_prev_admitted}")
            file(CHMOD "${_qfv_prev_admitted}" PERMISSIONS OWNER_READ OWNER_WRITE)
        endif()
        file(REMOVE "${_qfv_prev_admitted}")
    endif()
endforeach()
if(CREXX_QA_FIXTURE_TREE)
    if(CMAKE_CONFIGURATION_TYPES OR NOT CMAKE_GENERATOR STREQUAL "Ninja")
        message(FATAL_ERROR "External QA fixtures require the qualified single-config Ninja build")
    endif()
    get_filename_component(CREXX_QA_FIXTURE_TREE "${CREXX_QA_FIXTURE_TREE}" ABSOLUTE)
    file(WRITE "${CMAKE_BINARY_DIR}/.crexx-external-fixtures-used" "${CREXX_QA_FIXTURE_TREE}\n")
    add_custom_target(qa-fixture-identity)

    set(_qfv_donor_main "${CREXX_QA_FIXTURE_TREE}/${CREXX_QA_VALIDATOR_MAIN_REL}")
    set(_qfv_donor_common "${CREXX_QA_FIXTURE_TREE}/${CREXX_QA_VALIDATOR_COMMON_REL}")
    set(_qfv_donor_seal "${CREXX_QA_FIXTURE_TREE}/qa-fixtures.json")
    set(_qfv_has_main FALSE)
    set(_qfv_has_common FALSE)
    if(EXISTS "${_qfv_donor_main}" OR IS_SYMLINK "${_qfv_donor_main}")
        set(_qfv_has_main TRUE)
    endif()
    if(EXISTS "${_qfv_donor_common}" OR IS_SYMLINK "${_qfv_donor_common}")
        set(_qfv_has_common TRUE)
    endif()
    set(_qfv_sealed_main "")
    set(_qfv_sealed_common "")
    set(_qfv_has_sealed_entry FALSE)
    if(EXISTS "${_qfv_donor_seal}" AND NOT IS_SYMLINK "${_qfv_donor_seal}" AND NOT IS_DIRECTORY "${_qfv_donor_seal}")
        file(READ "${_qfv_donor_seal}" _qfv_seal_json)
        string(JSON _qfv_exp_main ERROR_VARIABLE _qfv_err1 GET "${_qfv_seal_json}" "artifacts" "${CREXX_QA_VALIDATOR_MAIN_REL}")
        string(JSON _qfv_exp_common ERROR_VARIABLE _qfv_err2 GET "${_qfv_seal_json}" "artifacts" "${CREXX_QA_VALIDATOR_COMMON_REL}")
        if(NOT _qfv_err1)
            set(_qfv_sealed_main "${_qfv_exp_main}")
            set(_qfv_has_sealed_entry TRUE)
        endif()
        if(NOT _qfv_err2)
            set(_qfv_sealed_common "${_qfv_exp_common}")
            set(_qfv_has_sealed_entry TRUE)
        endif()
    elseif(IS_SYMLINK "${_qfv_donor_seal}" OR IS_DIRECTORY "${_qfv_donor_seal}")
        file(REMOVE
            "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_MAIN_REL}"
            "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_COMMON_REL}")
        message(FATAL_ERROR "Invalid qa-fixtures.json in ${CREXX_QA_FIXTURE_TREE}")
    endif()

    # VM-only consumers MUST receive the complete sealed validator pair from the donor
    # and must never fall back to invoking any compiler, Node.js, or unsealed bytecode.
    # Non-VM consumers accept a legacy donor only when neither validator file exists
    # on disk nor in qa-fixtures.json; any partial, unsealed, symlinked, or mismatched
    # donated validator pair fails closed. Admitted bytes are snapshotted read-only into
    # CMakeFiles/qa-admitted-validator at configure time and verified before staging/use.
    if(CREXX_QA_RXVM_ONLY OR _qfv_has_main OR _qfv_has_common OR _qfv_has_sealed_entry)
        set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${_qfv_donor_seal}" "${_qfv_donor_main}" "${_qfv_donor_common}")
        if(NOT _qfv_has_main OR NOT _qfv_has_common
                OR IS_SYMLINK "${_qfv_donor_main}" OR IS_DIRECTORY "${_qfv_donor_main}"
                OR IS_SYMLINK "${_qfv_donor_common}" OR IS_DIRECTORY "${_qfv_donor_common}")
            file(REMOVE
                "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_MAIN_REL}"
                "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_COMMON_REL}")
            message(FATAL_ERROR
                "External fixture donor ${CREXX_QA_FIXTURE_TREE} is missing a complete regular-file validator pair (${CREXX_QA_VALIDATOR_MAIN_REL}, ${CREXX_QA_VALIDATOR_COMMON_REL})")
        endif()
        if(NOT _qfv_sealed_main MATCHES "^[0-9a-f]+$" OR NOT _qfv_sealed_common MATCHES "^[0-9a-f]+$")
            file(REMOVE
                "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_MAIN_REL}"
                "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_COMMON_REL}")
            message(FATAL_ERROR
                "External fixture donor ${CREXX_QA_FIXTURE_TREE} has unsealed validator bytecode in qa-fixtures.json")
        endif()
        file(MAKE_DIRECTORY "${CREXX_QA_ADMITTED_VALIDATOR_DIR}")
        file(COPY_FILE "${_qfv_donor_seal}" "${CREXX_QA_ADMITTED_VALIDATOR_SEAL}")
        file(COPY_FILE "${_qfv_donor_main}" "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}")
        file(COPY_FILE "${_qfv_donor_common}" "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}")
        file(SHA256 "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}" _qfv_act_main)
        file(SHA256 "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}" _qfv_act_common)
        if(NOT _qfv_sealed_main STREQUAL _qfv_act_main OR NOT _qfv_sealed_common STREQUAL _qfv_act_common)
            file(REMOVE
                "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}"
                "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}"
                "${CREXX_QA_ADMITTED_VALIDATOR_SEAL}"
                "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_MAIN_REL}"
                "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_COMMON_REL}")
            message(FATAL_ERROR
                "Prebuilt validator bytecode in ${CREXX_QA_FIXTURE_TREE} failed qa-fixtures.json SHA-256 verification")
        endif()
        file(CHMOD
            "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}"
            "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}"
            "${CREXX_QA_ADMITTED_VALIDATOR_SEAL}"
            PERMISSIONS OWNER_READ GROUP_READ WORLD_READ)
        set(CREXX_QA_PREBUILT_VALIDATOR TRUE)
    endif()
elseif(EXISTS "${CMAKE_BINARY_DIR}/.crexx-external-fixtures-used")
    message(FATAL_ERROR
        "Build tree ${CMAKE_BINARY_DIR} previously consumed external QA fixtures (.crexx-external-fixtures-used); use a fresh build directory rather than reconfiguring without CREXX_QA_FIXTURE_TREE")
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
    # Donor and staged validator integrity is already checked once per build by
    # the shared `qa-fixture-identity` prerequisite; copy rules invoke the
    # immutable admitted copy directly without repeating per-fixture comparisons.
    set(_qfv_copy_main "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_MAIN_REL}")
    set(_qfv_copy_common "${CMAKE_BINARY_DIR}/${CREXX_QA_VALIDATOR_COMMON_REL}")
    if(CREXX_QA_PREBUILT_VALIDATOR)
        set(_qfv_copy_main "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}")
        set(_qfv_copy_common "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}")
        list(APPEND _depends
            "${CREXX_QA_ADMITTED_VALIDATOR_SEAL}"
            "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}"
            "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}")
    endif()
    set(_qfv_copy_cmd "")
    if(CREXX_BOOTSTRAP_DIR AND TARGET crexx-host-rxbvm
            AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin"
            AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/providers/rx_hash.rxplugin")
        if(EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/library.rxbin")
            set(_qfv_copy_lib "${CREXX_BOOTSTRAP_DIR}/bin/library.rxbin")
        elseif(CREXX_QA_PROVIDER_BYTECODE AND EXISTS "${CREXX_QA_PROVIDER_BYTECODE}/bin/library.rxbin")
            set(_qfv_copy_lib "${CREXX_QA_PROVIDER_BYTECODE}/bin/library.rxbin")
        else()
            set(_qfv_copy_lib "${CMAKE_BINARY_DIR}/stage0/rxfnsb/stage0/library.rxbin")
            list(APPEND _depends library-unlinked "${_qfv_copy_lib}")
        endif()
        set(_qfv_copy_cmd
            "$<TARGET_FILE:crexx-host-rxbvm>" --no-autoload
            "${_qfv_copy_main}"
            "${_qfv_copy_common}"
            "${_qfv_copy_lib}"
            "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin"
            "${CREXX_BOOTSTRAP_DIR}/bin/providers/rx_hash.rxplugin"
            -a copy --build-dir "${CMAKE_BINARY_DIR}" --files ${_files})
        list(APPEND _depends crexx-host-rxbvm
            "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin"
            "${CREXX_BOOTSTRAP_DIR}/bin/providers/rx_hash.rxplugin"
            "${_qfv_copy_lib}")
    elseif(TARGET rxbvm AND TARGET library-unlinked AND TARGET fs AND TARGET _hash)
        set(_qfv_copy_lib "${CMAKE_BINARY_DIR}/stage0/rxfnsb/stage0/library.rxbin")
        set(_qfv_copy_cmd
            "$<TARGET_FILE:rxbvm>" --no-autoload
            "${_qfv_copy_main}"
            "${_qfv_copy_common}"
            "${_qfv_copy_lib}"
            "$<TARGET_FILE:fs>"
            "$<TARGET_FILE:_hash>"
            -a copy --build-dir "${CMAKE_BINARY_DIR}" --files ${_files})
        list(APPEND _depends rxbvm library-unlinked "${_qfv_copy_lib}" fs _hash)
    elseif(NOT EXISTS "${CMAKE_SOURCE_DIR}/interpreter/CMakeLists.txt")
        # Isolated synthetic CMake macro graph tests (project(... NONE)) emit
        # Ninja dependency edges without configuring interpreter/CMakeLists.txt.
        set(_qfv_copy_cmd "${CMAKE_COMMAND}" -E true)
    else()
        message(FATAL_ERROR "Cannot resolve Rexx VM runtime for checked QA fixture copy")
    endif()
    # Resolve the retained tool dependencies in the same stage as the
    # original rule. Seed fixtures precede the finished rxas executable.
    crexx_add_tool_command(OUTPUT ${FIX_OUTPUT} BYPRODUCTS ${FIX_BYPRODUCTS}
        COMMAND ${_qfv_copy_cmd}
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

    set(_qfv_dir "${CMAKE_BINARY_DIR}/qa-fixture-validator")
    set(_qfv_contracts "${_qfv_dir}/contracts")
    set(_qfv_main_rel "qa-fixture-validator/sanitizer_fixture_integrity.rxbin")
    set(_qfv_common_rel "qa-fixture-validator/qa_common.rxbin")
    set(_qfv_plan_rel "qa-fixture-validator/qa_plan.rxbin")
    set(_qfv_fixtures_rel "qa-fixture-validator/qa_fixtures.rxbin")
    set(_qfv_common_rxbin "${CMAKE_BINARY_DIR}/${_qfv_common_rel}")
    set(_qfv_main_rxbin "${CMAKE_BINARY_DIR}/${_qfv_main_rel}")
    set(_qfv_plan_rxbin "${CMAKE_BINARY_DIR}/${_qfv_plan_rel}")
    set(_qfv_fixtures_rxbin "${CMAKE_BINARY_DIR}/${_qfv_fixtures_rel}")
    set(_qfv_test_rxbin "${_qfv_dir}/test_sanitizer_fixture_integrity.rxbin")
    set(_qfv_fixtures_test_rxbin "${_qfv_dir}/test_qa_fixtures_rexx.rxbin")
    set(_qfv_package_rxbin "${_qfv_dir}/qa_package.rxbin")
    set(_qfv_exchange_rxbin "${_qfv_dir}/qa_package_exchange.rxbin")
    set(_qfv_stage_rxbin "${_qfv_dir}/qa_stage.rxbin")
    set(_qfv_exchange_stage_test_rxbin "${_qfv_dir}/test_qa_exchange_stage_rexx.rxbin")
    set(_qfv_ninja_audit_rxbin "${_qfv_dir}/qa_ninja_audit.rxbin")
    set(_qfv_crexx_dev_rxbin "${_qfv_dir}/crexx_dev.rxbin")
    set(_qfv_crexx_dev_test_rxbin "${_qfv_dir}/test_crexx_dev_rexx.rxbin")
    set(_qfv_policy_rxbin "${_qfv_dir}/sanitizer_policy.rxbin")
    set(_qfv_strategy_test_rxbin "${_qfv_dir}/test_sanitizer_strategy_rexx.rxbin")
    set(_qfv_wave2a_test_rxbin "${_qfv_dir}/test_qa_wave2a_rexx.rxbin")
    set(_qfv_wave2b_test_rxbin "${_qfv_dir}/test_qa_wave2b_rexx.rxbin")

    if(BUILD_TESTING OR CREXX_QA_FIXTURE_TREE)
        set(_qfv_vm "")
        set(_qfv_fs_plugin "")
        set(_qfv_hash_plugin "")
        set(_qfv_lib_rxbin "")
        set(_qfv_lib_dir "")
        set(_qfv_vm_deps "")
        if(CREXX_BOOTSTRAP_DIR AND TARGET crexx-host-rxbvm
                AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin"
                AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/providers/rx_hash.rxplugin")
            set(_qfv_vm "$<TARGET_FILE:crexx-host-rxbvm>")
            set(_qfv_fs_plugin "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin")
            set(_qfv_hash_plugin "${CREXX_BOOTSTRAP_DIR}/bin/providers/rx_hash.rxplugin")
            set(_qfv_vm_deps crexx-host-rxbvm "${_qfv_fs_plugin}" "${_qfv_hash_plugin}")
            if(EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/library.rxbin")
                set(_qfv_lib_rxbin "${CREXX_BOOTSTRAP_DIR}/bin/library.rxbin")
                set(_qfv_lib_dir "${CREXX_BOOTSTRAP_DIR}/bin")
                list(APPEND _qfv_vm_deps "${_qfv_lib_rxbin}")
            elseif(CREXX_QA_PROVIDER_BYTECODE AND EXISTS "${CREXX_QA_PROVIDER_BYTECODE}/bin/library.rxbin")
                set(_qfv_lib_rxbin "${CREXX_QA_PROVIDER_BYTECODE}/bin/library.rxbin")
                set(_qfv_lib_dir "${CREXX_QA_PROVIDER_BYTECODE}/bin")
                list(APPEND _qfv_vm_deps "${_qfv_lib_rxbin}")
            elseif(TARGET library-unlinked)
                set(_qfv_lib_rxbin "${CMAKE_BINARY_DIR}/stage0/rxfnsb/stage0/library.rxbin")
                set(_qfv_lib_dir "${CMAKE_BINARY_DIR}/stage0/rxfnsb/stage0")
                list(APPEND _qfv_vm_deps library-unlinked "${_qfv_lib_rxbin}")
            endif()
        elseif(TARGET rxbvm AND TARGET library-unlinked AND TARGET fs AND TARGET _hash)
            set(_qfv_vm "$<TARGET_FILE:rxbvm>")
            set(_qfv_fs_plugin "$<TARGET_FILE:fs>")
            set(_qfv_hash_plugin "$<TARGET_FILE:_hash>")
            set(_qfv_lib_rxbin "${CMAKE_BINARY_DIR}/stage0/rxfnsb/stage0/library.rxbin")
            set(_qfv_lib_dir "${CMAKE_BINARY_DIR}/stage0/rxfnsb/stage0")
            set(_qfv_vm_deps rxbvm library-unlinked "${_qfv_lib_rxbin}" fs _hash)
        endif()

        set(_qfv_prebuilt_donor "${CREXX_QA_PREBUILT_VALIDATOR}")
        set(_qfv_exec_main "${_qfv_main_rxbin}")
        set(_qfv_exec_common "${_qfv_common_rxbin}")
        set(_qfv_identity_guard)
        if(_qfv_prebuilt_donor)
            set(_qfv_exec_main "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}")
            set(_qfv_exec_common "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}")
            set(_qfv_identity_guard
                COMMAND "${CMAKE_COMMAND}" -E compare_files
                    "${CREXX_QA_ADMITTED_VALIDATOR_SEAL}"
                    "${CREXX_QA_FIXTURE_TREE}/qa-fixtures.json"
                COMMAND "${CMAKE_COMMAND}" -E compare_files
                    "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}"
                    "${_qfv_main_rxbin}"
                COMMAND "${CMAKE_COMMAND}" -E compare_files
                    "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}"
                    "${_qfv_common_rxbin}"
                COMMAND "${CMAKE_COMMAND}" -E compare_files
                    "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}"
                    "${CREXX_QA_FIXTURE_TREE}/${_qfv_main_rel}"
                COMMAND "${CMAKE_COMMAND}" -E compare_files
                    "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}"
                    "${CREXX_QA_FIXTURE_TREE}/${_qfv_common_rel}")
        endif()

        set(_qfv_have_compiler FALSE)
        if(CREXX_BOOTSTRAP_DIR AND TARGET crexx-host-rxc-boot AND TARGET crexx-host-rxas-boot
                AND TARGET crexx-host-rxpa-contract AND _qfv_vm AND _qfv_lib_rxbin)
            set(_qfv_rxc "$<TARGET_FILE:crexx-host-rxc-boot>")
            set(_qfv_rxas "$<TARGET_FILE:crexx-host-rxas-boot>")
            set(_qfv_contract_tool "$<TARGET_FILE:crexx-host-rxpa-contract>")
            set(_qfv_deps ${_qfv_vm_deps} crexx-host-rxc-boot crexx-host-rxas-boot crexx-host-rxpa-contract)
            set(_qfv_have_compiler TRUE)
        elseif(TARGET rxc-boot AND TARGET rxas-boot AND TARGET rxpa-contract AND _qfv_vm AND _qfv_lib_rxbin)
            set(_qfv_rxc "$<TARGET_FILE:rxc-boot>")
            set(_qfv_rxas "$<TARGET_FILE:rxas-boot>")
            set(_qfv_contract_tool "$<TARGET_FILE:rxpa-contract>")
            set(_qfv_deps ${_qfv_vm_deps} rxc-boot rxas-boot rxpa-contract)
            set(_qfv_have_compiler TRUE)
        endif()

        if(_qfv_prebuilt_donor)
            if(NOT _qfv_vm OR NOT _qfv_lib_rxbin)
                message(FATAL_ERROR "Cannot resolve host VM runtime for prebuilt sanitizer_fixture_integrity")
            endif()
            add_custom_command(
                OUTPUT "${_qfv_main_rxbin}" "${_qfv_common_rxbin}"
                COMMAND "${CMAKE_COMMAND}" -E compare_files
                        "${CREXX_QA_ADMITTED_VALIDATOR_SEAL}"
                        "${CREXX_QA_FIXTURE_TREE}/qa-fixtures.json"
                COMMAND "${CMAKE_COMMAND}" -E compare_files
                        "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}"
                        "${CREXX_QA_FIXTURE_TREE}/${_qfv_main_rel}"
                COMMAND "${CMAKE_COMMAND}" -E compare_files
                        "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}"
                        "${CREXX_QA_FIXTURE_TREE}/${_qfv_common_rel}"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${_qfv_dir}"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}" "${_qfv_main_rxbin}"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}" "${_qfv_common_rxbin}"
                DEPENDS ${_qfv_vm_deps}
                        "${CREXX_QA_ADMITTED_VALIDATOR_SEAL}"
                        "${CREXX_QA_ADMITTED_VALIDATOR_MAIN}"
                        "${CREXX_QA_ADMITTED_VALIDATOR_COMMON}"
                        "${CREXX_QA_FIXTURE_TREE}/qa-fixtures.json"
                        "${CREXX_QA_FIXTURE_TREE}/${_qfv_main_rel}"
                        "${CREXX_QA_FIXTURE_TREE}/${_qfv_common_rel}"
                COMMENT "Staging sealed prebuilt Rexx QA fixture integrity validator"
                VERBATIM)
        else()
            if(CREXX_QA_RXVM_ONLY)
                if(CREXX_QA_FIXTURE_TREE)
                    message(FATAL_ERROR "VM-only external-donor build refuses compiler fallback for sanitizer_fixture_integrity")
                endif()
            else()
                if(NOT _qfv_have_compiler)
                    message(FATAL_ERROR "Cannot resolve Stage-0 Rexx producers for sanitizer_fixture_integrity")
                endif()
                if(NOT CREXX_QA_FIXTURE_TREE)
                    set_property(GLOBAL APPEND PROPERTY CREXX_QA_FIXTURE_FILES "${_qfv_main_rel}" "${_qfv_common_rel}")
                endif()
                add_custom_command(
                    OUTPUT "${_qfv_main_rxbin}" "${_qfv_common_rxbin}"
                    BYPRODUCTS
                        "${_qfv_contracts}/rxfs.rxbin"
                        "${_qfv_contracts}/rx_hash.rxbin"
                        "${_qfv_dir}/qa_common.rxas"
                        "${_qfv_dir}/sanitizer_fixture_integrity.rxas"
                    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_qfv_contracts}"
                    COMMAND "${_qfv_contract_tool}" --rxbin --provider rxfs
                            "${_qfv_fs_plugin}" -o "${_qfv_contracts}/rxfs.rxbin"
                    COMMAND "${_qfv_contract_tool}" --rxbin --provider rx_hash
                            "${_qfv_hash_plugin}" -o "${_qfv_contracts}/rx_hash.rxbin"
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxc}" -x --no-exe-import
                            -i "${_qfv_lib_dir}" -i "${_qfv_contracts}"
                            -o qa_common "${CMAKE_SOURCE_DIR}/scripts/lib/qa_common.crexx"
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxas}" -o qa_common qa_common
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxc}" -x --no-exe-import
                            -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                            -o sanitizer_fixture_integrity "${CMAKE_SOURCE_DIR}/tools/sanitizer_fixture_integrity.crexx"
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxas}" -o sanitizer_fixture_integrity sanitizer_fixture_integrity
                    DEPENDS ${_qfv_deps}
                            "${CMAKE_SOURCE_DIR}/scripts/lib/qa_common.crexx"
                            "${CMAKE_SOURCE_DIR}/tools/sanitizer_fixture_integrity.crexx"
                    COMMENT "Compiling Rexx QA fixture integrity validator"
                    VERBATIM)
            endif()
        endif()

        if(_qfv_prebuilt_donor OR NOT CREXX_QA_RXVM_ONLY)
            add_custom_target(crexx_qa_fixture_integrity_bin
                DEPENDS "${_qfv_main_rxbin}" "${_qfv_common_rxbin}")
            if(NOT CREXX_QA_FIXTURE_TREE AND TARGET qa-rxvm-inputs)
                add_dependencies(qa-rxvm-inputs crexx_qa_fixture_integrity_bin)
            endif()
            if(TARGET qa-fixture-identity)
                add_custom_target(crexx_qa_fixture_identity_run
                    ${_qfv_identity_guard}
                    COMMAND "${_qfv_vm}" --no-autoload
                            "${_qfv_exec_main}"
                            "${_qfv_exec_common}"
                            "${_qfv_lib_rxbin}"
                            "${_qfv_fs_plugin}"
                            "${_qfv_hash_plugin}"
                            -a validate --build-dir "${CMAKE_BINARY_DIR}"
                    DEPENDS crexx_qa_fixture_integrity_bin
                    COMMENT "Validating external QA fixture donor identity"
                    VERBATIM)
                add_dependencies(qa-fixture-identity crexx_qa_fixture_identity_run)
            endif()
        endif()

        if(NOT CREXX_QA_RXVM_ONLY AND _qfv_have_compiler)
            if(NOT CREXX_QA_FIXTURE_TREE)
                set_property(GLOBAL APPEND PROPERTY CREXX_QA_FIXTURE_FILES "${_qfv_plan_rel}" "${_qfv_fixtures_rel}")
            endif()
            add_custom_command(
                OUTPUT "${_qfv_plan_rxbin}" "${_qfv_fixtures_rxbin}"
                BYPRODUCTS
                    "${_qfv_dir}/qa_plan.rxas"
                    "${_qfv_dir}/qa_fixtures.rxas"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o qa_plan "${CMAKE_SOURCE_DIR}/scripts/lib/qa_plan.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o qa_plan qa_plan
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o qa_fixtures "${CMAKE_SOURCE_DIR}/scripts/qa_fixtures.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o qa_fixtures qa_fixtures
                DEPENDS crexx_qa_fixture_integrity_bin
                        "${_qfv_common_rxbin}" "${_qfv_main_rxbin}"
                        "${_qfv_contracts}/rxfs.rxbin" "${_qfv_contracts}/rx_hash.rxbin"
                        ${_qfv_deps}
                        "${CMAKE_SOURCE_DIR}/scripts/lib/qa_plan.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_fixtures.crexx"
                COMMENT "Compiling Rexx QA fixtures v2 producer and VM stager"
                VERBATIM)
            add_custom_target(crexx_qa_fixtures_tool_bin
                DEPENDS "${_qfv_plan_rxbin}" "${_qfv_fixtures_rxbin}" crexx_qa_fixture_integrity_bin)
            if(NOT CREXX_QA_FIXTURE_TREE AND TARGET qa-rxvm-inputs)
                add_dependencies(qa-rxvm-inputs crexx_qa_fixtures_tool_bin)
            endif()
        endif()

        if(BUILD_TESTING AND NOT CREXX_QA_RXVM_ONLY AND _qfv_have_compiler)
            add_custom_command(
                OUTPUT "${_qfv_test_rxbin}"
                BYPRODUCTS
                    "${_qfv_dir}/test_sanitizer_fixture_integrity.rxas"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o test_sanitizer_fixture_integrity "${CMAKE_SOURCE_DIR}/tools/tests/test_sanitizer_fixture_integrity.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o test_sanitizer_fixture_integrity test_sanitizer_fixture_integrity
                DEPENDS crexx_qa_fixture_integrity_bin
                        "${_qfv_common_rxbin}" "${_qfv_main_rxbin}"
                        "${_qfv_contracts}/rxfs.rxbin" "${_qfv_contracts}/rx_hash.rxbin"
                        ${_qfv_deps}
                        "${CMAKE_SOURCE_DIR}/tools/tests/test_sanitizer_fixture_integrity.crexx"
                COMMENT "Compiling Rexx QA fixture integrity regression suite"
                VERBATIM)
            add_custom_target(crexx_qa_fixture_integrity_test_bin
                DEPENDS "${_qfv_test_rxbin}" crexx_qa_fixture_integrity_bin)

            add_custom_command(
                OUTPUT "${_qfv_fixtures_test_rxbin}"
                BYPRODUCTS
                    "${_qfv_dir}/test_qa_fixtures_rexx.rxas"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o test_qa_fixtures_rexx "${CMAKE_SOURCE_DIR}/scripts/tests/test_qa_fixtures_rexx.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o test_qa_fixtures_rexx test_qa_fixtures_rexx
                DEPENDS crexx_qa_fixtures_tool_bin
                        "${_qfv_common_rxbin}" "${_qfv_plan_rxbin}" "${_qfv_fixtures_rxbin}"
                        "${_qfv_contracts}/rxfs.rxbin" "${_qfv_contracts}/rx_hash.rxbin"
                        ${_qfv_deps}
                        "${CMAKE_SOURCE_DIR}/scripts/tests/test_qa_fixtures_rexx.crexx"
                COMMENT "Compiling Rexx QA fixtures v2 regression suite"
                VERBATIM)
            add_custom_target(crexx_qa_fixtures_rexx_test_bin
                DEPENDS "${_qfv_fixtures_test_rxbin}" crexx_qa_fixtures_tool_bin)

            add_custom_command(
                OUTPUT "${_qfv_package_rxbin}" "${_qfv_exchange_rxbin}" "${_qfv_stage_rxbin}" "${_qfv_exchange_stage_test_rxbin}"
                BYPRODUCTS
                    "${_qfv_dir}/qa_package.rxas"
                    "${_qfv_dir}/qa_package_exchange.rxas"
                    "${_qfv_dir}/qa_stage.rxas"
                    "${_qfv_dir}/test_qa_exchange_stage_rexx.rxas"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o qa_package "${CMAKE_SOURCE_DIR}/scripts/lib/qa_package.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o qa_package qa_package
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o qa_package_exchange "${CMAKE_SOURCE_DIR}/scripts/qa_package_exchange.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o qa_package_exchange qa_package_exchange
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o qa_stage "${CMAKE_SOURCE_DIR}/scripts/qa_stage.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o qa_stage qa_stage
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o test_qa_exchange_stage_rexx "${CMAKE_SOURCE_DIR}/scripts/tests/test_qa_exchange_stage_rexx.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o test_qa_exchange_stage_rexx test_qa_exchange_stage_rexx
                DEPENDS crexx_qa_fixtures_tool_bin
                        "${_qfv_common_rxbin}" "${_qfv_plan_rxbin}" "${_qfv_fixtures_rxbin}"
                        "${_qfv_contracts}/rxfs.rxbin" "${_qfv_contracts}/rx_hash.rxbin"
                        ${_qfv_deps}
                        "${CMAKE_SOURCE_DIR}/scripts/lib/qa_package.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_package_exchange.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_stage.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/tests/test_qa_exchange_stage_rexx.crexx"
                COMMENT "Compiling Rexx QA package, hardened ORAS exchange, stage, and regression suite"
                VERBATIM)
            add_custom_target(crexx_qa_exchange_stage_rexx_test_bin
                DEPENDS "${_qfv_package_rxbin}" "${_qfv_exchange_rxbin}" "${_qfv_stage_rxbin}"
                        "${_qfv_exchange_stage_test_rxbin}" crexx_qa_fixtures_tool_bin)

            add_custom_command(
                OUTPUT "${_qfv_ninja_audit_rxbin}" "${_qfv_crexx_dev_rxbin}" "${_qfv_crexx_dev_test_rxbin}"
                BYPRODUCTS
                    "${_qfv_dir}/qa_ninja_audit.rxas"
                    "${_qfv_dir}/crexx_dev.rxas"
                    "${_qfv_dir}/test_crexx_dev_rexx.rxas"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o qa_ninja_audit "${CMAKE_SOURCE_DIR}/scripts/lib/qa_ninja_audit.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o qa_ninja_audit qa_ninja_audit
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o crexx_dev "${CMAKE_SOURCE_DIR}/scripts/crexx_dev.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o crexx_dev crexx_dev
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o test_crexx_dev_rexx "${CMAKE_SOURCE_DIR}/scripts/tests/test_crexx_dev_rexx.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o test_crexx_dev_rexx test_crexx_dev_rexx
                DEPENDS crexx_qa_exchange_stage_rexx_test_bin
                        "${_qfv_common_rxbin}" "${_qfv_plan_rxbin}" "${_qfv_fixtures_rxbin}"
                        "${_qfv_package_rxbin}" "${_qfv_exchange_rxbin}" "${_qfv_stage_rxbin}"
                        "${_qfv_contracts}/rxfs.rxbin" "${_qfv_contracts}/rx_hash.rxbin"
                        ${_qfv_deps}
                        "${CMAKE_SOURCE_DIR}/scripts/lib/qa_ninja_audit.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/crexx_dev.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/tests/test_crexx_dev_rexx.crexx"
                COMMENT "Compiling pure-Rexx crexx-dev laptop orchestrator and regression suite"
                VERBATIM)
            add_custom_target(crexx_dev_rexx_test_bin
                DEPENDS "${_qfv_ninja_audit_rxbin}" "${_qfv_crexx_dev_rxbin}"
                        "${_qfv_crexx_dev_test_rxbin}" crexx_qa_exchange_stage_rexx_test_bin)

            add_custom_command(
                OUTPUT "${_qfv_policy_rxbin}" "${_qfv_strategy_test_rxbin}"
                BYPRODUCTS
                    "${_qfv_dir}/sanitizer_policy.rxas"
                    "${_qfv_dir}/test_sanitizer_strategy_rexx.rxas"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o sanitizer_policy "${CMAKE_SOURCE_DIR}/tools/sanitizer_policy.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o sanitizer_policy sanitizer_policy
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxc}" -x --no-exe-import
                        -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                        -o test_sanitizer_strategy_rexx "${CMAKE_SOURCE_DIR}/tools/tests/test_sanitizer_strategy_rexx.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                        "${_qfv_rxas}" -o test_sanitizer_strategy_rexx test_sanitizer_strategy_rexx
                DEPENDS crexx_qa_fixtures_tool_bin
                        "${_qfv_common_rxbin}" "${_qfv_plan_rxbin}" "${_qfv_main_rxbin}"
                        "${_qfv_contracts}/rxfs.rxbin" "${_qfv_contracts}/rx_hash.rxbin"
                        ${_qfv_deps}
                        "${CMAKE_SOURCE_DIR}/tools/sanitizer_policy.crexx"
                        "${CMAKE_SOURCE_DIR}/tools/tests/test_sanitizer_strategy_rexx.crexx"
                COMMENT "Compiling pure-Rexx sanitizer strategy contract suite"
                VERBATIM)
            add_custom_target(crexx_qa_sanitizer_strategy_test_bin
                DEPENDS "${_qfv_policy_rxbin}" "${_qfv_strategy_test_rxbin}" crexx_qa_fixtures_tool_bin)

            add_custom_command(
                OUTPUT "${_qfv_dir}/qa_forge.rxbin"
                       "${_qfv_dir}/qa_portable.rxbin"
                       "${_qfv_dir}/ci_matrix.rxbin"
                       "${_qfv_dir}/qa_actions.rxbin"
                       "${_qfv_dir}/qa_audit_inputs.rxbin"
                       "${_qfv_dir}/qa_preflight.rxbin"
                       "${_qfv_dir}/qa_vm_suite.rxbin"
                       "${_qfv_dir}/qa_vm_bundle.rxbin"
                       "${_qfv_dir}/qa_owner_asan.rxbin"
                       "${_qfv_wave2a_test_rxbin}"
                BYPRODUCTS
                    "${_qfv_dir}/qa_forge.rxas"
                    "${_qfv_dir}/qa_portable.rxas"
                    "${_qfv_dir}/ci_matrix.rxas"
                    "${_qfv_dir}/qa_actions.rxas"
                    "${_qfv_dir}/qa_audit_inputs.rxas"
                    "${_qfv_dir}/qa_preflight.rxas"
                    "${_qfv_dir}/qa_vm_suite.rxas"
                    "${_qfv_dir}/qa_vm_bundle.rxas"
                    "${_qfv_dir}/qa_owner_asan.rxas"
                    "${_qfv_dir}/test_qa_wave2a_rexx.rxas"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_forge "${CMAKE_SOURCE_DIR}/scripts/qa_forge.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_forge qa_forge
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_portable "${CMAKE_SOURCE_DIR}/scripts/qa_portable.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_portable qa_portable
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o ci_matrix "${CMAKE_SOURCE_DIR}/scripts/ci_matrix.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o ci_matrix ci_matrix
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_actions "${CMAKE_SOURCE_DIR}/scripts/qa_actions.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_actions qa_actions
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_audit_inputs "${CMAKE_SOURCE_DIR}/scripts/qa_audit_inputs.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_audit_inputs qa_audit_inputs
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_preflight "${CMAKE_SOURCE_DIR}/scripts/qa_preflight.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_preflight qa_preflight
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_vm_suite "${CMAKE_SOURCE_DIR}/scripts/qa_vm_suite.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_vm_suite qa_vm_suite
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_vm_bundle "${CMAKE_SOURCE_DIR}/scripts/qa_vm_bundle.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_vm_bundle qa_vm_bundle
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_owner_asan "${CMAKE_SOURCE_DIR}/scripts/qa_owner_asan.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_owner_asan qa_owner_asan
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o test_qa_wave2a_rexx "${CMAKE_SOURCE_DIR}/scripts/tests/test_qa_wave2a_rexx.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o test_qa_wave2a_rexx test_qa_wave2a_rexx
                DEPENDS crexx_qa_sanitizer_strategy_test_bin crexx_qa_exchange_stage_rexx_test_bin
                        "${_qfv_common_rxbin}" "${_qfv_plan_rxbin}" "${_qfv_fixtures_rxbin}"
                        "${_qfv_package_rxbin}" "${_qfv_main_rxbin}" "${_qfv_policy_rxbin}"
                        "${_qfv_contracts}/rxfs.rxbin" "${_qfv_contracts}/rx_hash.rxbin"
                        ${_qfv_deps}
                        "${CMAKE_SOURCE_DIR}/scripts/qa_forge.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_portable.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/ci_matrix.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_actions.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_audit_inputs.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_preflight.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_vm_suite.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_vm_bundle.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_owner_asan.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/tests/test_qa_wave2a_rexx.crexx"
                COMMENT "Compiling pure-Rexx Wave 2A replay, preflight, portable, VM-suite, and owner-ASan suite"
                VERBATIM)
            add_custom_target(crexx_qa_wave2a_rexx_test_bin
                DEPENDS "${_qfv_wave2a_test_rxbin}" crexx_qa_sanitizer_strategy_test_bin crexx_qa_exchange_stage_rexx_test_bin)
            if(TARGET crexx-import-image)
                add_dependencies(crexx_qa_wave2a_rexx_test_bin crexx-import-image)
            endif()

            add_custom_command(
                OUTPUT "${_qfv_dir}/publish_snapshot.rxbin"
                       "${_qfv_dir}/qa_seed.rxbin"
                       "${_qfv_dir}/qa_generation_inputs.rxbin"
                       "${_qfv_dir}/qa_generations.rxbin"
                       "${_qfv_dir}/qa_retention.rxbin"
                       "${_qfv_dir}/steward.rxbin"
                       "${_qfv_dir}/release_archive.rxbin"
                       "${_qfv_dir}/release_consumer.rxbin"
                       "${_qfv_dir}/package_acceptance.rxbin"
                       "${_qfv_dir}/package_core_release.rxbin"
                       "${_qfv_dir}/package_sdk_release.rxbin"
                       "${_qfv_dir}/qa_workspace.rxbin"
                       "${_qfv_dir}/check_source_hygiene.rxbin"
                       "${_qfv_dir}/check_missingdeps.rxbin"
                       "${_qfv_dir}/llama_package.rxbin"
                       "${_qfv_dir}/refresh_package_manifests.rxbin"
                       "${_qfv_dir}/windows_release_assets.rxbin"
                       "${_qfv_dir}/package_llama_installer.rxbin"
                       "${_qfv_dir}/sign_windows_packages.rxbin"
                       "${_qfv_dir}/test_macos_stapling.rxbin"
                       "${_qfv_dir}/resolve_installer_qa_source.rxbin"
                       "${_qfv_dir}/build_crexx.rxbin"
                       "${_qfv_dir}/build_classic.rxbin"
                       "${_qfv_dir}/build_netrexx.rxbin"
                       "${_qfv_wave2b_test_rxbin}"
                BYPRODUCTS
                    "${_qfv_dir}/publish_snapshot.rxas"
                    "${_qfv_dir}/qa_seed.rxas"
                    "${_qfv_dir}/qa_generation_inputs.rxas"
                    "${_qfv_dir}/qa_generations.rxas"
                    "${_qfv_dir}/qa_retention.rxas"
                    "${_qfv_dir}/steward.rxas"
                    "${_qfv_dir}/release_archive.rxas"
                    "${_qfv_dir}/release_consumer.rxas"
                    "${_qfv_dir}/package_acceptance.rxas"
                    "${_qfv_dir}/package_core_release.rxas"
                    "${_qfv_dir}/package_sdk_release.rxas"
                    "${_qfv_dir}/qa_workspace.rxas"
                    "${_qfv_dir}/check_source_hygiene.rxas"
                    "${_qfv_dir}/check_missingdeps.rxas"
                    "${_qfv_dir}/llama_package.rxas"
                    "${_qfv_dir}/refresh_package_manifests.rxas"
                    "${_qfv_dir}/windows_release_assets.rxas"
                    "${_qfv_dir}/package_llama_installer.rxas"
                    "${_qfv_dir}/sign_windows_packages.rxas"
                    "${_qfv_dir}/test_macos_stapling.rxas"
                    "${_qfv_dir}/resolve_installer_qa_source.rxas"
                    "${_qfv_dir}/build_crexx.rxas"
                    "${_qfv_dir}/build_classic.rxas"
                    "${_qfv_dir}/build_netrexx.rxas"
                    "${_qfv_dir}/test_qa_wave2b_rexx.rxas"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o publish_snapshot "${CMAKE_SOURCE_DIR}/scripts/publish_snapshot.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o publish_snapshot publish_snapshot
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_seed "${CMAKE_SOURCE_DIR}/scripts/qa_seed.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_seed qa_seed
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_generation_inputs "${CMAKE_SOURCE_DIR}/scripts/qa_generation_inputs.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_generation_inputs qa_generation_inputs
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_generations "${CMAKE_SOURCE_DIR}/scripts/qa_generations.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_generations qa_generations
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_retention "${CMAKE_SOURCE_DIR}/scripts/qa_retention.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_retention qa_retention
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o steward "${CMAKE_SOURCE_DIR}/scripts/steward.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o steward steward
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o release_archive "${CMAKE_SOURCE_DIR}/scripts/release_archive.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o release_archive release_archive
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o release_consumer "${CMAKE_SOURCE_DIR}/scripts/release_consumer.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o release_consumer release_consumer
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o package_acceptance "${CMAKE_SOURCE_DIR}/tests/native-inference/package_acceptance.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o package_acceptance package_acceptance
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o package_core_release "${CMAKE_SOURCE_DIR}/scripts/package_core_release.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o package_core_release package_core_release
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o package_sdk_release "${CMAKE_SOURCE_DIR}/scripts/package_sdk_release.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o package_sdk_release package_sdk_release
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o qa_workspace "${CMAKE_SOURCE_DIR}/tools/qa_workspace.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o qa_workspace qa_workspace
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o check_source_hygiene "${CMAKE_SOURCE_DIR}/scripts/check_source_hygiene.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o check_source_hygiene check_source_hygiene
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o check_missingdeps "${CMAKE_SOURCE_DIR}/tools/build-system/audit/check_missingdeps.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o check_missingdeps check_missingdeps
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o llama_package "${CMAKE_SOURCE_DIR}/scripts/llama_package.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o llama_package llama_package
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o refresh_package_manifests "${CMAKE_SOURCE_DIR}/scripts/refresh_package_manifests.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o refresh_package_manifests refresh_package_manifests
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o windows_release_assets "${CMAKE_SOURCE_DIR}/scripts/windows_release_assets.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o windows_release_assets windows_release_assets
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o package_llama_installer "${CMAKE_SOURCE_DIR}/scripts/package_llama_installer.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o package_llama_installer package_llama_installer
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o sign_windows_packages "${CMAKE_SOURCE_DIR}/scripts/sign_windows_packages.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o sign_windows_packages sign_windows_packages
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o test_macos_stapling "${CMAKE_SOURCE_DIR}/scripts/test_macos_stapling.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o test_macos_stapling test_macos_stapling
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o resolve_installer_qa_source "${CMAKE_SOURCE_DIR}/scripts/resolve_installer_qa_source.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o resolve_installer_qa_source resolve_installer_qa_source
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o build_crexx "${CMAKE_SOURCE_DIR}/packages/rexx-csv/packaging/build_crexx.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o build_crexx build_crexx
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o build_classic "${CMAKE_SOURCE_DIR}/packages/rexx-csv/packaging/build_classic.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o build_classic build_classic
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o build_netrexx "${CMAKE_SOURCE_DIR}/packages/rexx-csv/packaging/build_netrexx.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o build_netrexx build_netrexx
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxc}" -x --no-exe-import -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}" -o test_qa_wave2b_rexx "${CMAKE_SOURCE_DIR}/scripts/tests/test_qa_wave2b_rexx.crexx"
                COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}" "${_qfv_rxas}" -o test_qa_wave2b_rexx test_qa_wave2b_rexx
                DEPENDS crexx_qa_wave2a_rexx_test_bin crexx_qa_exchange_stage_rexx_test_bin
                        "${_qfv_common_rxbin}" "${_qfv_plan_rxbin}" "${_qfv_package_rxbin}" "${_qfv_stage_rxbin}"
                        "${_qfv_dir}/qa_preflight.rxbin"
                        "${_qfv_contracts}/rxfs.rxbin" "${_qfv_contracts}/rx_hash.rxbin"
                        ${_qfv_deps}
                        "${CMAKE_SOURCE_DIR}/scripts/publish_snapshot.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_seed.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_generation_inputs.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_generations.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/qa_retention.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/steward.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/release_archive.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/release_consumer.crexx"
                        "${CMAKE_SOURCE_DIR}/tests/native-inference/package_acceptance.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/package_core_release.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/package_sdk_release.crexx"
                        "${CMAKE_SOURCE_DIR}/tools/qa_workspace.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/check_source_hygiene.crexx"
                        "${CMAKE_SOURCE_DIR}/tools/build-system/audit/check_missingdeps.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/llama_package.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/refresh_package_manifests.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/windows_release_assets.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/package_llama_installer.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/sign_windows_packages.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/test_macos_stapling.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/resolve_installer_qa_source.crexx"
                        "${CMAKE_SOURCE_DIR}/packages/rexx-csv/packaging/build_crexx.crexx"
                        "${CMAKE_SOURCE_DIR}/packages/rexx-csv/packaging/build_classic.crexx"
                        "${CMAKE_SOURCE_DIR}/packages/rexx-csv/packaging/build_netrexx.crexx"
                        "${CMAKE_SOURCE_DIR}/scripts/tests/test_qa_wave2b_rexx.crexx"
                COMMENT "Compiling pure-Rexx Wave 2B publication, retention, packaging, signing, and CSV contract suite"
                VERBATIM)
            add_custom_target(crexx_qa_wave2b_rexx_test_bin
                DEPENDS "${_qfv_wave2b_test_rxbin}" crexx_qa_wave2a_rexx_test_bin crexx_qa_exchange_stage_rexx_test_bin)

            set(_qfv_rxcpack "")
            set(_qfv_rxcpack_dep "")
            if(CREXX_BOOTSTRAP_DIR AND TARGET crexx-host-rxcpack)
                set(_qfv_rxcpack "$<TARGET_FILE:crexx-host-rxcpack>")
                set(_qfv_rxcpack_dep crexx-host-rxcpack)
            elseif(TARGET rxcpack)
                set(_qfv_rxcpack "$<TARGET_FILE:rxcpack>")
                set(_qfv_rxcpack_dep rxcpack)
            endif()
            if(_qfv_rxcpack AND TARGET rxbvml AND TARGET rxpashim AND TARGET fs_static)
                set(_qfv_mock_oras_c "${_qfv_dir}/mock_oras_pack.c")
                set(_qfv_mock_gh_c "${_qfv_dir}/mock_gh_pack.c")
                add_custom_command(
                    OUTPUT "${_qfv_mock_oras_c}" "${_qfv_mock_gh_c}"
                    BYPRODUCTS
                        "${_qfv_dir}/qfv_lib.rxbin"
                        "${_qfv_dir}/mock_oras.rxas"
                        "${_qfv_dir}/mock_oras.rxbin"
                        "${_qfv_dir}/mock_gh.rxas"
                        "${_qfv_dir}/mock_gh.rxbin"
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                            "${_qfv_lib_rxbin}" "${_qfv_dir}/qfv_lib.rxbin"
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxc}" -x --no-exe-import
                            -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                            -o mock_oras "${CMAKE_SOURCE_DIR}/scripts/tests/mock_oras.crexx"
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxas}" -o mock_oras mock_oras
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxcpack}" -o mock_oras_pack mock_oras qa_common qfv_lib
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxc}" -x --no-exe-import
                            -i "${_qfv_lib_dir}" -i "${_qfv_contracts}" -i "${_qfv_dir}"
                            -o mock_gh "${CMAKE_SOURCE_DIR}/scripts/tests/mock_gh.crexx"
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxas}" -o mock_gh mock_gh
                    COMMAND "${CMAKE_COMMAND}" -E chdir "${_qfv_dir}"
                            "${_qfv_rxcpack}" -o mock_gh_pack mock_gh qa_common qfv_lib
                    DEPENDS crexx_qa_fixture_integrity_bin
                            "${_qfv_common_rxbin}"
                            "${_qfv_contracts}/rxfs.rxbin"
                            "${_qfv_lib_rxbin}"
                            ${_qfv_deps} ${_qfv_rxcpack_dep}
                            "${CMAKE_SOURCE_DIR}/scripts/tests/mock_oras.crexx"
                            "${CMAKE_SOURCE_DIR}/scripts/tests/mock_gh.crexx"
                    COMMENT "Packing pure-Rexx mock oras and gh test helper executables"
                    VERBATIM)
                set_source_files_properties("${_qfv_mock_oras_c}" "${_qfv_mock_gh_c}" PROPERTIES GENERATED TRUE)
                add_executable(crexx_qa_mock_oras "${_qfv_mock_oras_c}")
                set_target_properties(crexx_qa_mock_oras PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${_qfv_dir}")
                configure_linker_for_static_lib(crexx_qa_mock_oras fs)
                target_link_libraries(crexx_qa_mock_oras rxbvml rxpashim)
                add_dependencies(crexx_qa_mock_oras fs fs_static)

                add_executable(crexx_qa_mock_gh "${_qfv_mock_gh_c}")
                set_target_properties(crexx_qa_mock_gh PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${_qfv_dir}")
                configure_linker_for_static_lib(crexx_qa_mock_gh fs)
                target_link_libraries(crexx_qa_mock_gh rxbvml rxpashim)
                add_dependencies(crexx_qa_mock_gh fs fs_static)

                add_dependencies(crexx_qa_exchange_stage_rexx_test_bin crexx_qa_mock_oras crexx_qa_mock_gh)
            endif()
        endif()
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
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/CMakeFiles/qa-bootstrap-dir.txt" CONTENT "${CREXX_BOOTSTRAP_DIR}\n")
    set(_qfv_donor_err "")
    if(CREXX_QA_FIXTURE_TREE)
        set(_qfv_donor_err "a fixture donor must use its original producers")
    elseif(NOT CMAKE_GENERATOR STREQUAL "Ninja" OR NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(_qfv_donor_err "RXVM preparation requires an ordinary Ninja Debug build of this checkout")
    elseif(CREXX_QA_AUDIT_NATIVE_SOURCES)
        set(_qfv_donor_err "fixture donor must be an ordinary, uninstrumented build")
    endif()
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/CMakeFiles/qa-vm-donor-error.txt" CONTENT "${_qfv_donor_err}\n")
    if(NOT CREXX_QA_FIXTURE_TREE)
        file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/CMakeFiles/qa-no-donor-config.ref.json" CONTENT "${_config}\n")
    endif()
    if(NOT CREXX_QA_RXVM_ONLY AND NOT CREXX_QA_FIXTURE_TREE AND CREXX_BOOTSTRAP_DIR
            AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/rxc-boot${CMAKE_EXECUTABLE_SUFFIX}"
            AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/rxas-boot${CMAKE_EXECUTABLE_SUFFIX}"
            AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/rxpa-contract${CMAKE_EXECUTABLE_SUFFIX}"
            AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin"
            AND EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/providers/rx_hash.rxplugin")
        set(_qfv_th_lib "")
        if(EXISTS "${CREXX_BOOTSTRAP_DIR}/bin/library.rxbin")
            set(_qfv_th_lib "${CREXX_BOOTSTRAP_DIR}/bin")
        elseif(CREXX_QA_PROVIDER_BYTECODE AND EXISTS "${CREXX_QA_PROVIDER_BYTECODE}/bin/library.rxbin")
            set(_qfv_th_lib "${CREXX_QA_PROVIDER_BYTECODE}/bin")
        endif()
        if(_qfv_th_lib)
            set(_qfv_th_dir "${CMAKE_BINARY_DIR}/CMakeFiles/qa-trusted-helpers")
            set(_qfv_th_ct "${_qfv_th_dir}/contracts")
            foreach(_qfv_th_old IN ITEMS
                    "${_qfv_th_dir}/qa_common.rxbin"
                    "${_qfv_th_dir}/qa_plan.rxbin"
                    "${_qfv_th_dir}/qa_fixtures.rxbin"
                    "${_qfv_th_dir}/sanitizer_fixture_integrity.rxbin")
                if(EXISTS "${_qfv_th_old}" AND NOT IS_SYMLINK "${_qfv_th_old}")
                    file(CHMOD "${_qfv_th_old}" PERMISSIONS OWNER_READ OWNER_WRITE)
                endif()
                file(REMOVE "${_qfv_th_old}")
            endforeach()
            file(MAKE_DIRECTORY "${_qfv_th_ct}")
            set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                "${CMAKE_SOURCE_DIR}/scripts/lib/qa_common.crexx"
                "${CMAKE_SOURCE_DIR}/scripts/lib/qa_plan.crexx"
                "${CMAKE_SOURCE_DIR}/scripts/qa_fixtures.crexx"
                "${CMAKE_SOURCE_DIR}/tools/sanitizer_fixture_integrity.crexx")
            execute_process(
                COMMAND "${CREXX_BOOTSTRAP_DIR}/bin/rxpa-contract${CMAKE_EXECUTABLE_SUFFIX}"
                        --rxbin --provider rxfs "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin"
                        -o "${_qfv_th_ct}/rxfs.rxbin"
                RESULT_VARIABLE _qfv_th_rc1)
            execute_process(
                COMMAND "${CREXX_BOOTSTRAP_DIR}/bin/rxpa-contract${CMAKE_EXECUTABLE_SUFFIX}"
                        --rxbin --provider rx_hash "${CREXX_BOOTSTRAP_DIR}/bin/providers/rx_hash.rxplugin"
                        -o "${_qfv_th_ct}/rx_hash.rxbin"
                RESULT_VARIABLE _qfv_th_rc2)
            if(NOT _qfv_th_rc1 EQUAL 0 OR NOT _qfv_th_rc2 EQUAL 0)
                message(FATAL_ERROR "Failed preparing trusted Rexx contracts from CREXX_BOOTSTRAP_DIR")
            endif()
            foreach(_qfv_th_pair IN ITEMS
                    "qa_common;${CMAKE_SOURCE_DIR}/scripts/lib/qa_common.crexx"
                    "qa_plan;${CMAKE_SOURCE_DIR}/scripts/lib/qa_plan.crexx"
                    "qa_fixtures;${CMAKE_SOURCE_DIR}/scripts/qa_fixtures.crexx"
                    "sanitizer_fixture_integrity;${CMAKE_SOURCE_DIR}/tools/sanitizer_fixture_integrity.crexx")
                list(GET _qfv_th_pair 0 _qfv_th_stem)
                list(GET _qfv_th_pair 1 _qfv_th_src)
                execute_process(
                    COMMAND "${CREXX_BOOTSTRAP_DIR}/bin/rxc-boot${CMAKE_EXECUTABLE_SUFFIX}"
                            -x --no-exe-import
                            -i "${_qfv_th_lib}" -i "${_qfv_th_ct}" -i "${_qfv_th_dir}"
                            -o "${_qfv_th_stem}" "${_qfv_th_src}"
                    WORKING_DIRECTORY "${_qfv_th_dir}"
                    RESULT_VARIABLE _qfv_th_crc)
                execute_process(
                    COMMAND "${CREXX_BOOTSTRAP_DIR}/bin/rxas-boot${CMAKE_EXECUTABLE_SUFFIX}"
                            -o "${_qfv_th_stem}" "${_qfv_th_stem}"
                    WORKING_DIRECTORY "${_qfv_th_dir}"
                    RESULT_VARIABLE _qfv_th_arc)
                if(NOT _qfv_th_crc EQUAL 0 OR NOT _qfv_th_arc EQUAL 0)
                    message(FATAL_ERROR "Failed compiling trusted Rexx helper ${_qfv_th_stem}")
                endif()
                file(REMOVE "${_qfv_th_dir}/${_qfv_th_stem}.rxas")
            endforeach()
            file(CHMOD
                "${_qfv_th_dir}/qa_common.rxbin"
                "${_qfv_th_dir}/qa_plan.rxbin"
                "${_qfv_th_dir}/qa_fixtures.rxbin"
                "${_qfv_th_dir}/sanitizer_fixture_integrity.rxbin"
                PERMISSIONS OWNER_READ GROUP_READ WORLD_READ)
        endif()
    endif()
    if(BUILD_TESTING)
        if(TARGET crexx_qa_sanitizer_strategy_test_bin)
            foreach(_qa_tier_prep IN ITEMS qa-prep-essential qa-prep-smoke qa-prep-nightly qa-prep-comprehensive)
                if(TARGET ${_qa_tier_prep})
                    add_dependencies(${_qa_tier_prep} crexx_qa_sanitizer_strategy_test_bin)
                endif()
            endforeach()
            add_test(NAME sanitizer_strategy_contract
                COMMAND "${_qfv_vm}" --no-autoload
                    "${_qfv_strategy_test_rxbin}"
                    "${_qfv_policy_rxbin}"
                    "${_qfv_main_rxbin}"
                    "${_qfv_plan_rxbin}"
                    "${_qfv_common_rxbin}"
                    "${_qfv_lib_rxbin}"
                    "${_qfv_fs_plugin}"
                    "${_qfv_hash_plugin}"
                    -a "${CMAKE_SOURCE_DIR}")
            set_tests_properties(sanitizer_strategy_contract PROPERTIES
                PASS_REGULAR_EXPRESSION "SANITIZER_STRATEGY_CONTRACT_REXX[|]PASS"
                CREXX_PREP_TARGETS "crexx_qa_sanitizer_strategy_test_bin"
                RUN_SERIAL TRUE TIMEOUT 0 LABELS "essential;sanitizer;contract;rexx"
                ENVIRONMENT "CREXX_QA_REQUIRE_ASAN=${CREXX_QA_AUDIT_NATIVE_SOURCES};CREXX_QA_RESEARCH_COMPILERS=$<BOOL:${CREXX_BUILD_RESEARCH_COMPILERS}>;CREXX_QA_TARGET_IO=$<BOOL:${CREXX_BUILD_TARGET_IO}>")
        else()
            crexx_ensure_qa_bootstrap_launcher(_qfv_strategy_boot)
            add_test(NAME sanitizer_strategy_contract
                COMMAND "${_qfv_strategy_boot}"
                    "${CMAKE_SOURCE_DIR}/tools/tests/test_sanitizer_strategy_rexx.crexx"
                    "${CMAKE_SOURCE_DIR}")
            set_tests_properties(sanitizer_strategy_contract PROPERTIES
                PASS_REGULAR_EXPRESSION "SANITIZER_STRATEGY_CONTRACT_REXX[|]PASS"
                CREXX_PREP_NONE TRUE
                RUN_SERIAL TRUE TIMEOUT 0 LABELS "essential;sanitizer;contract;rexx"
                ENVIRONMENT "CREXX_QA_REQUIRE_ASAN=${CREXX_QA_AUDIT_NATIVE_SOURCES};CREXX_QA_RESEARCH_COMPILERS=$<BOOL:${CREXX_BUILD_RESEARCH_COMPILERS}>;CREXX_QA_TARGET_IO=$<BOOL:${CREXX_BUILD_TARGET_IO}>")
        endif()
        if(CREXX_QA_FIXTURE_TREE)
            foreach(_qa_tier_prep IN ITEMS qa-prep-essential qa-prep-smoke qa-prep-nightly qa-prep-comprehensive qa-prep-optimizer-parity)
                if(TARGET ${_qa_tier_prep})
                    add_dependencies(${_qa_tier_prep} crexx_qa_fixture_integrity_bin)
                endif()
            endforeach()
            add_test(NAME sanitizer_fixture_integrity
                COMMAND "${_qfv_vm}" --no-autoload
                    "${_qfv_exec_main}"
                    "${_qfv_exec_common}"
                    "${_qfv_lib_rxbin}"
                    "${_qfv_fs_plugin}"
                    "${_qfv_hash_plugin}"
                    -a validate --build-dir "${CMAKE_BINARY_DIR}" --artifacts)
            set_tests_properties(sanitizer_fixture_integrity PROPERTIES
                CREXX_PREP_TARGETS "crexx_qa_fixture_integrity_bin"
                FIXTURES_SETUP qa-fixture-integrity TIMEOUT 0 LABELS "essential;sanitizer;contract")
        else()
            add_test(NAME sanitizer_fixture_integrity
                COMMAND "${CMAKE_COMMAND}" -E compare_files
                    "${CMAKE_BINARY_DIR}/qa-fixture-config.json"
                    "${CMAKE_BINARY_DIR}/CMakeFiles/qa-no-donor-config.ref.json")
            set_tests_properties(sanitizer_fixture_integrity PROPERTIES
                CREXX_PREP_NONE TRUE
                FIXTURES_SETUP qa-fixture-integrity TIMEOUT 0 LABELS "essential;sanitizer;contract")
        endif()
        if(TARGET crexx_qa_fixture_integrity_test_bin)
            foreach(_qa_tier_prep IN ITEMS qa-prep-essential qa-prep-smoke qa-prep-nightly qa-prep-comprehensive)
                if(TARGET ${_qa_tier_prep})
                    add_dependencies(${_qa_tier_prep} crexx_qa_fixture_integrity_test_bin)
                endif()
            endforeach()
            add_test(NAME sanitizer_fixture_integrity_rexx
                COMMAND "${_qfv_vm}" --no-autoload
                    "${_qfv_test_rxbin}"
                    "${_qfv_common_rxbin}"
                    "${_qfv_lib_rxbin}"
                    "${_qfv_fs_plugin}"
                    "${_qfv_hash_plugin}"
                    -a "${_qfv_vm}" "${_qfv_main_rxbin}" "${_qfv_common_rxbin}"
                       "${_qfv_lib_rxbin}" "${_qfv_fs_plugin}" "${_qfv_hash_plugin}")
            set_tests_properties(sanitizer_fixture_integrity_rexx PROPERTIES
                PASS_REGULAR_EXPRESSION "SANITIZER_FIXTURE_INTEGRITY_TEST[|]PASS"
                FIXTURES_REQUIRED qa-fixture-integrity
                CREXX_PREP_TARGETS "crexx_qa_fixture_integrity_test_bin"
                RUN_SERIAL TRUE TIMEOUT 0 LABELS "essential;sanitizer;contract;rexx")
        endif()
        if(TARGET crexx_qa_fixtures_rexx_test_bin)
            foreach(_qa_tier_prep IN ITEMS qa-prep-essential qa-prep-smoke qa-prep-nightly qa-prep-comprehensive)
                if(TARGET ${_qa_tier_prep})
                    add_dependencies(${_qa_tier_prep} crexx_qa_fixtures_rexx_test_bin)
                endif()
            endforeach()
            add_test(NAME qa_fixtures_rexx
                COMMAND "${_qfv_vm}" --no-autoload
                    "${_qfv_fixtures_test_rxbin}"
                    "${_qfv_common_rxbin}"
                    "${_qfv_plan_rxbin}"
                    "${_qfv_fixtures_rxbin}"
                    "${_qfv_lib_rxbin}"
                    "${_qfv_fs_plugin}"
                    "${_qfv_hash_plugin}")
            set_tests_properties(qa_fixtures_rexx PROPERTIES
                PASS_REGULAR_EXPRESSION "QA_FIXTURES_REXX_TEST[|]PASS"
                FIXTURES_REQUIRED qa-fixture-integrity
                CREXX_PREP_TARGETS "crexx_qa_fixtures_rexx_test_bin"
                RUN_SERIAL TRUE TIMEOUT 0 LABELS "essential;sanitizer;contract;rexx")
        endif()
        if(TARGET crexx_qa_exchange_stage_rexx_test_bin)
            set(_qfv_exstage_prep "crexx_qa_exchange_stage_rexx_test_bin")
            set(_qfv_mock_args)
            if(TARGET crexx_qa_mock_oras AND TARGET crexx_qa_mock_gh)
                list(APPEND _qfv_exstage_prep crexx_qa_mock_oras crexx_qa_mock_gh)
                set(_qfv_mock_args "$<TARGET_FILE:crexx_qa_mock_oras>" "$<TARGET_FILE:crexx_qa_mock_gh>")
            endif()
            foreach(_qa_tier_prep IN ITEMS qa-prep-essential qa-prep-smoke qa-prep-nightly qa-prep-comprehensive)
                if(TARGET ${_qa_tier_prep})
                    add_dependencies(${_qa_tier_prep} ${_qfv_exstage_prep})
                endif()
            endforeach()
            add_test(NAME qa_exchange_stage_rexx
                COMMAND "${_qfv_vm}" --no-autoload
                    "${_qfv_exchange_stage_test_rxbin}"
                    "${_qfv_common_rxbin}"
                    "${_qfv_plan_rxbin}"
                    "${_qfv_fixtures_rxbin}"
                    "${_qfv_package_rxbin}"
                    "${_qfv_exchange_rxbin}"
                    "${_qfv_stage_rxbin}"
                    "${_qfv_lib_rxbin}"
                    "${_qfv_fs_plugin}"
                    "${_qfv_hash_plugin}"
                    -a "${_qfv_vm}" "${_qfv_exchange_rxbin}" "${_qfv_common_rxbin}"
                       "${_qfv_plan_rxbin}" "${_qfv_package_rxbin}" "${_qfv_lib_rxbin}"
                       "${_qfv_fs_plugin}" "${_qfv_hash_plugin}"
                       ${_qfv_mock_args})
            set_tests_properties(qa_exchange_stage_rexx PROPERTIES
                PASS_REGULAR_EXPRESSION "QA_EXCHANGE_STAGE_REXX_TEST[|]PASS"
                FIXTURES_REQUIRED qa-fixture-integrity
                CREXX_PREP_TARGETS "${_qfv_exstage_prep}"
                RUN_SERIAL TRUE TIMEOUT 0 LABELS "essential;sanitizer;contract;rexx")
        endif()
        if(TARGET crexx_dev_rexx_test_bin)
            foreach(_qa_tier_prep IN ITEMS qa-prep-essential qa-prep-smoke qa-prep-nightly qa-prep-comprehensive)
                if(TARGET ${_qa_tier_prep})
                    add_dependencies(${_qa_tier_prep} crexx_dev_rexx_test_bin)
                endif()
            endforeach()
            add_test(NAME crexx_dev_rexx
                COMMAND "${_qfv_vm}" --no-autoload
                    "${_qfv_crexx_dev_test_rxbin}"
                    "${_qfv_ninja_audit_rxbin}"
                    "${_qfv_common_rxbin}"
                    "${_qfv_lib_rxbin}"
                    "${_qfv_fs_plugin}"
                    "${_qfv_hash_plugin}"
                    -a "${CMAKE_SOURCE_DIR}" "${_qfv_vm}" "${_qfv_crexx_dev_rxbin}"
                       "${_qfv_ninja_audit_rxbin}" "${_qfv_stage_rxbin}" "${_qfv_exchange_rxbin}"
                       "${_qfv_package_rxbin}" "${_qfv_fixtures_rxbin}" "${_qfv_plan_rxbin}"
                       "${_qfv_common_rxbin}" "${_qfv_lib_rxbin}" "${_qfv_fs_plugin}" "${_qfv_hash_plugin}")
            set_tests_properties(crexx_dev_rexx PROPERTIES
                PASS_REGULAR_EXPRESSION "CREXX_DEV_REXX_TEST[|]PASS"
                FIXTURES_REQUIRED qa-fixture-integrity
                CREXX_PREP_TARGETS "crexx_dev_rexx_test_bin"
                RUN_SERIAL TRUE TIMEOUT 0 LABELS "essential;sanitizer;contract;rexx")
        endif()
        if(TARGET crexx_qa_wave2a_rexx_test_bin)
            foreach(_qa_tier_prep IN ITEMS qa-prep-essential qa-prep-smoke qa-prep-nightly qa-prep-comprehensive)
                if(TARGET ${_qa_tier_prep})
                    add_dependencies(${_qa_tier_prep} crexx_qa_wave2a_rexx_test_bin)
                endif()
            endforeach()
            add_test(NAME qa_wave2a_rexx
                COMMAND "${_qfv_vm}" --no-autoload
                    "${_qfv_wave2a_test_rxbin}"
                    "${_qfv_dir}/qa_owner_asan.rxbin"
                    "${_qfv_policy_rxbin}"
                    "${_qfv_main_rxbin}"
                    "${_qfv_dir}/qa_vm_bundle.rxbin"
                    "${_qfv_dir}/qa_vm_suite.rxbin"
                    "${_qfv_dir}/qa_preflight.rxbin"
                    "${_qfv_dir}/qa_audit_inputs.rxbin"
                    "${_qfv_dir}/qa_actions.rxbin"
                    "${_qfv_dir}/ci_matrix.rxbin"
                    "${_qfv_dir}/qa_portable.rxbin"
                    "${_qfv_dir}/qa_forge.rxbin"
                    "${_qfv_package_rxbin}"
                    "${_qfv_fixtures_rxbin}"
                    "${_qfv_plan_rxbin}"
                    "${_qfv_common_rxbin}"
                    "${_qfv_lib_rxbin}"
                    "${_qfv_fs_plugin}"
                    "${_qfv_hash_plugin}"
                    -a "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}")
            set_tests_properties(qa_wave2a_rexx PROPERTIES
                PASS_REGULAR_EXPRESSION "QA_WAVE2A_REXX_TEST[|]PASS"
                FIXTURES_REQUIRED qa-fixture-integrity
                CREXX_PREP_TARGETS "crexx_qa_wave2a_rexx_test_bin"
                RUN_SERIAL TRUE TIMEOUT 0 LABELS "essential;sanitizer;contract;rexx")
        endif()
        if(TARGET crexx_qa_wave2b_rexx_test_bin)
            foreach(_qa_tier_prep IN ITEMS qa-prep-essential qa-prep-smoke qa-prep-nightly qa-prep-comprehensive)
                if(TARGET ${_qa_tier_prep})
                    add_dependencies(${_qa_tier_prep} crexx_qa_wave2b_rexx_test_bin)
                endif()
            endforeach()
            add_test(NAME qa_wave2b_rexx
                COMMAND "${_qfv_vm}" --no-autoload
                    "${_qfv_wave2b_test_rxbin}"
                    "${_qfv_dir}/build_netrexx.rxbin"
                    "${_qfv_dir}/build_classic.rxbin"
                    "${_qfv_dir}/build_crexx.rxbin"
                    "${_qfv_dir}/resolve_installer_qa_source.rxbin"
                    "${_qfv_dir}/test_macos_stapling.rxbin"
                    "${_qfv_dir}/sign_windows_packages.rxbin"
                    "${_qfv_dir}/package_llama_installer.rxbin"
                    "${_qfv_dir}/windows_release_assets.rxbin"
                    "${_qfv_dir}/refresh_package_manifests.rxbin"
                    "${_qfv_dir}/llama_package.rxbin"
                    "${_qfv_dir}/check_missingdeps.rxbin"
                    "${_qfv_dir}/check_source_hygiene.rxbin"
                    "${_qfv_dir}/qa_workspace.rxbin"
                    "${_qfv_dir}/package_sdk_release.rxbin"
                    "${_qfv_dir}/package_core_release.rxbin"
                    "${_qfv_dir}/package_acceptance.rxbin"
                    "${_qfv_dir}/release_consumer.rxbin"
                    "${_qfv_dir}/release_archive.rxbin"
                    "${_qfv_dir}/steward.rxbin"
                    "${_qfv_dir}/qa_retention.rxbin"
                    "${_qfv_dir}/qa_generations.rxbin"
                    "${_qfv_dir}/qa_generation_inputs.rxbin"
                    "${_qfv_dir}/qa_seed.rxbin"
                    "${_qfv_dir}/publish_snapshot.rxbin"
                    "${_qfv_dir}/qa_preflight.rxbin"
                    "${_qfv_dir}/qa_audit_inputs.rxbin"
                    "${_qfv_dir}/qa_actions.rxbin"
                    "${_qfv_stage_rxbin}"
                    "${_qfv_package_rxbin}"
                    "${_qfv_fixtures_rxbin}"
                    "${_qfv_plan_rxbin}"
                    "${_qfv_common_rxbin}"
                    "${_qfv_lib_rxbin}"
                    "${_qfv_fs_plugin}"
                    "${_qfv_hash_plugin}"
                    -a "${CMAKE_SOURCE_DIR}")
            set_tests_properties(qa_wave2b_rexx PROPERTIES
                PASS_REGULAR_EXPRESSION "QA_WAVE2B_REXX_TEST[|]PASS"
                FIXTURES_REQUIRED qa-fixture-integrity
                CREXX_PREP_TARGETS "crexx_qa_wave2b_rexx_test_bin"
                RUN_SERIAL TRUE TIMEOUT 0 LABELS "essential;sanitizer;contract;rexx"
                ENVIRONMENT "CREXX_REPO_ROOT=${CMAKE_SOURCE_DIR}")
        endif()
    endif()
    crexx_apply_sanitizer_failure_guards()
endfunction()
