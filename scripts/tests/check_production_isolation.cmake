# Reject research inputs in the configured production build, test and install graph.
cmake_minimum_required(VERSION 3.24)

if(NOT DEFINED BUILD OR "${BUILD}" STREQUAL "")
    message(FATAL_ERROR "Missing required -DBUILD=<build-dir>")
endif()

set(CREXX_FORBIDDEN_TARGETS
    rxfnsl_target
    rxfnsl_target_io
    rrxas
    rrxasopt
    rrxaspost
    rrxaspost-image
    rrxas_self_assemble
    rrxas_aggregate_observe
    performance_prepared_inlining_runner
    performance_rrxas_selfbuild_runner
    llrxasopt
    llrxaspost
    llrxaspost-image
    llrxas_self_assemble
    llrxas_aggregate_observe
    performance_llrxas_selfbuild_runner
    stage-research-compilers
    stage-research-target-tools
)

function(_crexx_split_lines text out_var)
    string(ASCII 28 _fs)
    string(ASCII 31 _us)
    string(REPLACE "\r\n" "\n" _s "${text}")
    string(REPLACE "\r" "\n" _s "${_s}")
    string(REPLACE "\\" "${_fs}" _s "${_s}")
    string(REPLACE ";" "${_us}" _s "${_s}")
    string(REPLACE "\n" ";" _raw_lines "${_s}")
    set(_result)
    foreach(_raw IN LISTS _raw_lines)
        if(NOT "${_raw}" STREQUAL "")
            list(APPEND _result "${_raw}")
        endif()
    endforeach()
    set(${out_var} "${_result}" PARENT_SCOPE)
endfunction()

function(_crexx_unescape_line raw_line out_var)
    string(ASCII 28 _fs)
    string(ASCII 31 _us)
    string(REPLACE "${_us}" ";" _line "${raw_line}")
    string(REPLACE "${_fs}" "\\" _line "${_line}")
    set(${out_var} "${_line}" PARENT_SCOPE)
endfunction()

function(_crexx_has_research_reference text source build out_var)
    string(REPLACE "\\" "/" _src_norm "${source}")
    string(REGEX REPLACE "/+$" "" _src_norm "${_src_norm}")
    string(REPLACE "\\" "/" _bld_norm "${build}")
    string(REGEX REPLACE "/+$" "" _bld_norm "${_bld_norm}")

    string(REPLACE "\\" "/" _norm "${text}")
    string(REPLACE "$ " " " _norm "${_norm}")
    string(REPLACE "$:" ":" _norm "${_norm}")

    string(LENGTH "${_src_norm}" _src_len)
    string(LENGTH "${_bld_norm}" _bld_len)
    if(_src_len GREATER_EQUAL _bld_len)
        string(REPLACE "${_src_norm}/" "<SOURCE>/" _norm "${_norm}")
        string(REPLACE "${_bld_norm}/" "<BUILD>/" _norm "${_norm}")
    else()
        string(REPLACE "${_bld_norm}/" "<BUILD>/" _norm "${_norm}")
        string(REPLACE "${_src_norm}/" "<SOURCE>/" _norm "${_norm}")
    endif()

    # Only repository/build children and relative paths are research inputs.
    # A user's checkout or build parent may itself be called "research".
    string(FIND "${_norm}" "research/" _pos)
    if(_pos EQUAL -1)
        set(${out_var} FALSE PARENT_SCOPE)
        return()
    endif()
    string(FIND "${_norm}" "<SOURCE>/research/" _src_hit)
    if(NOT _src_hit EQUAL -1)
        set(${out_var} TRUE PARENT_SCOPE)
        return()
    endif()
    string(FIND "${_norm}" "<BUILD>/research/" _bld_hit)
    if(NOT _bld_hit EQUAL -1)
        set(${out_var} TRUE PARENT_SCOPE)
        return()
    endif()

    set(_allowed_prev "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_./-")
    while(NOT _pos EQUAL -1)
        if(_pos EQUAL 0)
            set(${out_var} TRUE PARENT_SCOPE)
            return()
        endif()
        math(EXPR _prev_idx "${_pos} - 1")
        string(SUBSTRING "${_norm}" ${_prev_idx} 1 _prev_ch)
        string(FIND "${_allowed_prev}" "${_prev_ch}" _ch_pos)
        if(_ch_pos EQUAL -1)
            set(${out_var} TRUE PARENT_SCOPE)
            return()
        endif()
        math(EXPR _next_idx "${_pos} + 9")
        string(LENGTH "${_norm}" _norm_len)
        if(_next_idx GREATER_EQUAL _norm_len)
            break()
        endif()
        string(SUBSTRING "${_norm}" ${_next_idx} -1 _norm)
        string(FIND "${_norm}" "research/" _pos)
    endwhile()

    set(${out_var} FALSE PARENT_SCOPE)
endfunction()

function(_crexx_file_has_research_reference filepath source build out_var)
    file(READ "${filepath}" _content)
    _crexx_has_research_reference("${_content}" "${source}" "${build}" _hit)
    set(${out_var} "${_hit}" PARENT_SCOPE)
endfunction()

function(crexx_inspect_isolation build out_errors_var)
    set(_errors)
    set(_directories_file "${build}/production-directories.tsv")
    if(NOT EXISTS "${_directories_file}" OR IS_DIRECTORY "${_directories_file}")
        message(FATAL_ERROR "Missing configured-directory inventory: ${_directories_file}")
    endif()

    file(READ "${_directories_file}" _dir_text)
    _crexx_split_lines("${_dir_text}" _raw_rows)
    if(NOT _raw_rows)
        message(FATAL_ERROR "invalid configured-directory inventory: empty ${_directories_file}")
    endif()

    set(_sources)
    set(_binaries)
    foreach(_raw_row IN LISTS _raw_rows)
        _crexx_unescape_line("${_raw_row}" _row)
        string(FIND "${_row}" "\t" _tab)
        if(_tab LESS 0)
            message(FATAL_ERROR "invalid configured-directory inventory row: ${_row}")
        endif()
        string(SUBSTRING "${_row}" 0 ${_tab} _src)
        math(EXPR _after_tab "${_tab} + 1")
        string(LENGTH "${_row}" _row_len)
        if(_after_tab GREATER _row_len)
            message(FATAL_ERROR "invalid configured-directory inventory row: ${_row}")
        endif()
        if(_after_tab EQUAL _row_len)
            set(_bin "")
        else()
            string(SUBSTRING "${_row}" ${_after_tab} -1 _bin)
        endif()
        string(FIND "${_bin}" "\t" _extra_tab)
        if(NOT _extra_tab EQUAL -1)
            message(FATAL_ERROR "invalid configured-directory inventory row: ${_row}")
        endif()
        list(APPEND _sources "${_src}")
        list(APPEND _binaries "${_bin}")
    endforeach()

    list(GET _sources 0 _source_root)
    set(_manifests "${_directories_file}")

    list(LENGTH _sources _row_count)
    math(EXPR _last_row "${_row_count} - 1")
    foreach(_idx RANGE 0 ${_last_row})
        list(GET _sources ${_idx} _src)
        list(GET _binaries ${_idx} _bin)
        _crexx_has_research_reference("${_src}/" "${_source_root}" "${build}" _src_ref)
        _crexx_has_research_reference("${_bin}/" "${_source_root}" "${build}" _bin_ref)
        if(_src_ref OR _bin_ref)
            list(APPEND _errors "configured research directory: ${_src}")
        endif()
        list(APPEND _manifests
            "${_bin}/CTestTestfile.cmake"
            "${_bin}/cmake_install.cmake")
        file(GLOB _build_makes "${_bin}/CMakeFiles/*.dir/build.make")
        file(GLOB _vcxprojs "${_bin}/*.vcxproj")
        list(APPEND _manifests ${_build_makes} ${_vcxprojs})
    endforeach()

    list(APPEND _manifests
        "${build}/build.ninja"
        "${build}/compile_commands.json"
        "${build}/CMakeFiles/Makefile.cmake"
        "${build}/CMakeFiles/Makefile2"
        "${build}/qa-fixture-files.txt"
        "${build}/qa-native-files.txt"
        "${build}/qa-build-targets.tsv")
    file(GLOB _impl_ninjas "${build}/CMakeFiles/impl-*.ninja")
    file(GLOB _build_ninjas "${build}/build-*.ninja")
    file(GLOB _xcodeprojs "${build}/*.xcodeproj/project.pbxproj")
    file(GLOB _qa_targets "${build}/qa-build-targets-*.tsv")
    file(GLOB _qa_natives "${build}/qa-native-files-*.txt")
    list(APPEND _manifests
        ${_impl_ninjas}
        ${_build_ninjas}
        ${_xcodeprojs}
        ${_qa_targets}
        ${_qa_natives})

    list(REMOVE_DUPLICATES _manifests)
    list(SORT _manifests)

    foreach(_manifest IN LISTS _manifests)
        if(EXISTS "${_manifest}" AND NOT IS_DIRECTORY "${_manifest}")
            _crexx_file_has_research_reference("${_manifest}" "${_source_root}" "${build}" _m_hit)
            if(_m_hit)
                list(APPEND _errors "research dependency in ${_manifest}")
            endif()
        endif()
    endforeach()

    set(_registries "${build}/qa-build-targets.tsv" ${_qa_targets})
    list(REMOVE_DUPLICATES _registries)
    foreach(_registry IN LISTS _registries)
        if(EXISTS "${_registry}" AND NOT IS_DIRECTORY "${_registry}")
            file(READ "${_registry}" _reg_text)
            _crexx_split_lines("${_reg_text}" _reg_rows)
            set(_registered_forbidden)
            foreach(_raw_reg_row IN LISTS _reg_rows)
                _crexx_unescape_line("${_raw_reg_row}" _reg_row)
                string(FIND "${_reg_row}" "\t" _rtab)
                if(_rtab LESS 0)
                    set(_target "${_reg_row}")
                elseif(_rtab EQUAL 0)
                    set(_target "")
                else()
                    string(SUBSTRING "${_reg_row}" 0 ${_rtab} _target)
                endif()
                if(_target IN_LIST CREXX_FORBIDDEN_TARGETS)
                    list(APPEND _registered_forbidden "${_target}")
                endif()
            endforeach()
            if(_registered_forbidden)
                list(REMOVE_DUPLICATES _registered_forbidden)
                list(SORT _registered_forbidden)
                foreach(_target IN LISTS _registered_forbidden)
                    list(APPEND _errors "registered research target: ${_target}")
                endforeach()
            endif()
        endif()
    endforeach()

    set(${out_errors_var} "${_errors}" PARENT_SCOPE)
endfunction()

function(_crexx_fail_oracle tmp_dir msg)
    if(EXISTS "${tmp_dir}")
        file(REMOVE_RECURSE "${tmp_dir}")
    endif()
    message(FATAL_ERROR "Isolation oracle failure: ${msg}")
endfunction()

function(crexx_check_isolation_oracle)
    # Independent negative controls cover a CTest REQUIRED_FILES input, an
    # installed research artifact and an accidentally registered target.
    set(_tmp_root "$ENV{TMPDIR}")
    if("${_tmp_root}" STREQUAL "")
        set(_tmp_root "$ENV{TEMP}")
    endif()
    if("${_tmp_root}" STREQUAL "")
        set(_tmp_root "$ENV{TMP}")
    endif()
    if("${_tmp_root}" STREQUAL "" OR NOT IS_DIRECTORY "${_tmp_root}")
        if(IS_DIRECTORY "/tmp")
            set(_tmp_root "/tmp")
        else()
            set(_tmp_root "${CMAKE_CURRENT_BINARY_DIR}")
        endif()
    endif()
    file(REAL_PATH "${_tmp_root}" _tmp_root)
    string(REGEX REPLACE "/+$" "" _tmp_root "${_tmp_root}")
    string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" _rand)
    set(_temporary "${_tmp_root}/crexx-isolation-contract-${_rand}")
    set(_source "${_temporary}/research/production source")
    set(_build "${_temporary}/research/production build")
    file(MAKE_DIRECTORY "${_source}" "${_build}")

    file(WRITE "${_build}/production-directories.tsv" "${_source}\t${_build}\n")
    string(REPLACE " " "$ " _ninja_input "${_source}/source.c")
    file(WRITE "${_build}/build.ninja" "input ${_ninja_input}")

    crexx_inspect_isolation("${_build}" _errs)
    if(_errs)
        _crexx_fail_oracle("${_temporary}" "expected clean baseline in parent named research, got: ${_errs}")
    endif()

    set(_fixture "${_build}/CTestTestfile.cmake")
    file(WRITE "${_fixture}"
        "set_tests_properties(example PROPERTIES REQUIRED_FILES \"${_source}/research/input.rxbin\")")
    crexx_inspect_isolation("${_build}" _errs)
    set(_found_ctest FALSE)
    foreach(_e IN LISTS _errs)
        string(FIND "${_e}" "CTestTestfile.cmake" _p)
        if(NOT _p EQUAL -1)
            set(_found_ctest TRUE)
        endif()
    endforeach()
    if(NOT _found_ctest)
        _crexx_fail_oracle("${_temporary}" "failed to detect research reference in CTestTestfile.cmake")
    endif()
    file(REMOVE "${_fixture}")

    set(_fixture "${_build}/cmake_install.cmake")
    file(WRITE "${_fixture}"
        "file(INSTALL FILES \"${_build}/research/level-l/tool.rxbin\")")
    crexx_inspect_isolation("${_build}" _errs)
    set(_found_install FALSE)
    foreach(_e IN LISTS _errs)
        string(FIND "${_e}" "cmake_install.cmake" _p)
        if(NOT _p EQUAL -1)
            set(_found_install TRUE)
        endif()
    endforeach()
    if(NOT _found_install)
        _crexx_fail_oracle("${_temporary}" "failed to detect research reference in cmake_install.cmake")
    endif()
    file(REMOVE "${_fixture}")

    file(WRITE "${_build}/qa-build-targets.tsv"
        "rxfnsl_rxas_assemble\tUTILITY\t\nrxas\tEXECUTABLE\t\nrxfnsl_target\tUTILITY\t\n")
    crexx_inspect_isolation("${_build}" _errs)
    if(NOT "registered research target: rxfnsl_target" IN_LIST _errs)
        _crexx_fail_oracle("${_temporary}" "failed to detect registered research target rxfnsl_target")
    endif()
    if("registered research target: rxfnsl_rxas_assemble" IN_LIST _errs OR
       "registered research target: rxas" IN_LIST _errs)
        _crexx_fail_oracle("${_temporary}" "promoted production targets rejected as research")
    endif()

    file(REMOVE_RECURSE "${_temporary}")
endfunction()

crexx_check_isolation_oracle()
file(REAL_PATH "${BUILD}" _resolved_build)
# Both builds of the library sources must contribute their own targets, down
# to nested subdirectories. A source-only walk can visit the seed twice.
file(GLOB _configured_registries "${BUILD}/qa-build-targets.tsv" "${BUILD}/qa-build-targets-*.tsv")
if(NOT _configured_registries)
    message(FATAL_ERROR "Missing production build target registry")
endif()
foreach(_registry IN LISTS _configured_registries)
    foreach(_target IN ITEMS seed_library library seed_library-rexx library-rexx
            seed_rxfnsl rxfnsl seed_rxfnsl_rxas_assemble rxfnsl_rxas_assemble)
        file(STRINGS "${_registry}" _rows REGEX "^${_target}\t")
        list(LENGTH _rows _count)
        if(NOT _count EQUAL 1)
            message(FATAL_ERROR "Expected one ${_target} entry in ${_registry}, found ${_count}")
        endif()
    endforeach()
endforeach()
crexx_inspect_isolation("${_resolved_build}" _isolation_errors)
if(_isolation_errors)
    string(JOIN "\n" _joined_errors ${_isolation_errors})
    message(FATAL_ERROR "${_joined_errors}")
endif()
message(STATUS "PRODUCTION_RESEARCH_ISOLATION|PASS")
