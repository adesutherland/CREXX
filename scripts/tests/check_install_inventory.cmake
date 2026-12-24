# Install twice from a populated build tree; reject accidental output harvesting.
cmake_minimum_required(VERSION 3.24)

if(NOT DEFINED BUILD OR "${BUILD}" STREQUAL "")
    message(FATAL_ERROR "Missing required -DBUILD=<build-dir>")
endif()

foreach(_module IN LISTS EXPECT_BYTECODE)
    if(NOT "${_module}" MATCHES "^[A-Za-z][A-Za-z0-9_-]*$")
        message(FATAL_ERROR "expected a bytecode module name without a path or extension: ${_module}")
    endif()
endforeach()

if(NOT CREXX_INNER_INSTALL_CHECK)
    file(REAL_PATH "${BUILD}" _resolved_build)
    string(RANDOM LENGTH 32 ALPHABET "0123456789abcdef" _rand)
    set(_name "test_obsolete_${_rand}")
    set(_sentinel_bin "${_resolved_build}/bin/${_name}.rxbin")
    set(_sentinel_plugin "${_resolved_build}/bin/providers/${_name}.rxplugin")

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
            set(_tmp_root "${_resolved_build}")
        endif()
    endif()
    file(REAL_PATH "${_tmp_root}" _tmp_root)
    string(REGEX REPLACE "/+$" "" _tmp_root "${_tmp_root}")
    set(_temp_dir "${_tmp_root}/crexx install inventory ${_rand}")
    set(_prefix "${_temp_dir}/prefix with spaces")

    file(MAKE_DIRECTORY "${_resolved_build}/bin" "${_resolved_build}/bin/providers" "${_temp_dir}")
    file(WRITE "${_sentinel_bin}" "not a product\n")
    file(WRITE "${_sentinel_plugin}" "not a product\n")

    execute_process(
        COMMAND "${CMAKE_COMMAND}"
            -DCREXX_INNER_INSTALL_CHECK=ON
            "-DBUILD=${_resolved_build}"
            "-DPREFIX=${_prefix}"
            "-DSENTINEL_NAME=${_name}"
            "-DEXPECT_BYTECODE=${EXPECT_BYTECODE}"
            -P "${CMAKE_CURRENT_LIST_FILE}"
        RESULT_VARIABLE _inner_rc
    )

    file(REMOVE "${_sentinel_bin}" "${_sentinel_plugin}")
    if(EXISTS "${_temp_dir}")
        file(REMOVE_RECURSE "${_temp_dir}")
    endif()

    if(NOT _inner_rc EQUAL 0)
        message(FATAL_ERROR "Install inventory check failed (rc=${_inner_rc})")
    endif()
    return()
endif()

if(NOT DEFINED PREFIX OR "${PREFIX}" STREQUAL "" OR NOT DEFINED SENTINEL_NAME OR "${SENTINEL_NAME}" STREQUAL "")
    message(FATAL_ERROR "Inner install check missing PREFIX or SENTINEL_NAME")
endif()

set(_research_products
    rrxas
    rrxasopt
    rrxaspost
    rrxaspost-image
    llrxasopt
    llrxaspost
    llrxaspost-image
    rxfnsl-target.rxbin
    rxfnsl-target-io.rxbin
)

set(_core_commands
    crexx
    rxc
    rxc-b
    rxc-c
    llrexx
    rxas
    rxas-boot
    rxlink
    rxdas
    rxvm
    rxforge
    rxlean
    rxlang
    rxbuild
    crexx-contract
)

set(_core_headers
    crexx_version.h
    crexxsaa.h
    rxvml.h
    rxvalue.h
    rxvmcaps.h
    rxvm.h
)

set(_core_bytecode
    library
    classlib
    classlib_native
    llbcompiler
    rxfnsc
    llctarget
    llrexx
    llcbrowser
    llccompiler
    llcdynamic
    rxfnsg
    rxfnsl
    rxlanglib
)

set(_have_previous FALSE)
set(_previous_inventory)

foreach(_attempt IN ITEMS 1 2)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" --install "${BUILD}" --prefix "${PREFIX}"
        RESULT_VARIABLE _inst_rc
        OUTPUT_VARIABLE _inst_out
        ERROR_VARIABLE _inst_err
    )
    if(NOT _inst_rc EQUAL 0)
        string(CONCAT _combined "${_inst_out}" "${_inst_err}")
        string(LENGTH "${_combined}" _clen)
        if(_clen GREATER 5000)
            math(EXPR _cstart "${_clen} - 5000")
            string(SUBSTRING "${_combined}" ${_cstart} -1 _combined)
        endif()
        message(FATAL_ERROR "install failed:\n${_combined}")
    endif()

    file(GLOB_RECURSE _inventory LIST_DIRECTORIES false RELATIVE "${PREFIX}" "${PREFIX}/*")
    list(SORT _inventory)

    foreach(_rel IN LISTS _inventory)
        string(FIND "${_rel}" "${SENTINEL_NAME}" _sentinel_pos)
        if(NOT _sentinel_pos EQUAL -1)
            message(FATAL_ERROR "stale artifact installed: ${_rel}")
        endif()

        get_filename_component(_fname "${_rel}" NAME)
        if("${_rel}" MATCHES "^bin/" AND "${_fname}" MATCHES "^(test_|rxbvm_instrumented|rxtvm_instrumented)")
            message(FATAL_ERROR "test harness installed: ${_rel}")
        endif()

        string(REGEX REPLACE "\\.exe$" "" _name_no_exe "${_fname}")
        if(_name_no_exe IN_LIST _research_products)
            message(FATAL_ERROR "research tool installed in the production payload: ${_rel}")
        endif()
    endforeach()

    foreach(_command IN LISTS _core_commands)
        if(NOT EXISTS "${PREFIX}/bin/${_command}" AND NOT EXISTS "${PREFIX}/bin/${_command}.exe")
            message(FATAL_ERROR "missing installed core command: ${_command}")
        endif()
    endforeach()

    foreach(_header IN LISTS _core_headers)
        if(NOT EXISTS "${PREFIX}/include/${_header}" OR IS_DIRECTORY "${PREFIX}/include/${_header}")
            message(FATAL_ERROR "missing installed header: ${_header}")
        endif()
    endforeach()

    foreach(_module IN LISTS _core_bytecode)
        if(NOT EXISTS "${PREFIX}/bin/${_module}.rxbin" OR IS_DIRECTORY "${PREFIX}/bin/${_module}.rxbin")
            message(FATAL_ERROR "missing installed core bytecode: ${_module}")
        endif()
    endforeach()

    foreach(_module IN LISTS EXPECT_BYTECODE)
        set(_original "${BUILD}/bin/${_module}.rxbin")
        set(_installed "${PREFIX}/bin/${_module}.rxbin")
        if(NOT EXISTS "${_original}" OR IS_DIRECTORY "${_original}")
            message(FATAL_ERROR "selected bytecode was not built: ${_module}")
        endif()
        if(NOT EXISTS "${_installed}" OR IS_DIRECTORY "${_installed}")
            message(FATAL_ERROR "selected bytecode was not installed: ${_module}")
        endif()
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E compare_files "${_installed}" "${_original}"
            RESULT_VARIABLE _cmp_rc
        )
        if(NOT _cmp_rc EQUAL 0)
            message(FATAL_ERROR "installed bytecode differs: ${_module}")
        endif()
    endforeach()

    foreach(_provider IN ITEMS rxcstream rxconsole rxfloat)
        set(_has_a FALSE)
        set(_has_lib FALSE)
        if(EXISTS "${PREFIX}/bin/providers/${_provider}.a" AND NOT IS_DIRECTORY "${PREFIX}/bin/providers/${_provider}.a")
            set(_has_a TRUE)
        endif()
        if(EXISTS "${PREFIX}/bin/providers/${_provider}.lib" AND NOT IS_DIRECTORY "${PREFIX}/bin/providers/${_provider}.lib")
            set(_has_lib TRUE)
        endif()
        if(NOT _has_a AND NOT _has_lib)
            message(FATAL_ERROR "missing installed provider static archive: ${_provider}")
        endif()
    endforeach()

    if(NOT EXISTS "${PREFIX}/bin/rxprecomp.rxplugin" OR IS_DIRECTORY "${PREFIX}/bin/rxprecomp.rxplugin")
        message(FATAL_ERROR "preprocessor provider missing: rxprecomp.rxplugin")
    endif()
    set(_has_precomp_a FALSE)
    set(_has_precomp_lib FALSE)
    if(EXISTS "${PREFIX}/bin/rxprecomp_static.a" AND NOT IS_DIRECTORY "${PREFIX}/bin/rxprecomp_static.a")
        set(_has_precomp_a TRUE)
    endif()
    if(EXISTS "${PREFIX}/bin/rxprecomp_static.lib" AND NOT IS_DIRECTORY "${PREFIX}/bin/rxprecomp_static.lib")
        set(_has_precomp_lib TRUE)
    endif()
    if(NOT _has_precomp_a AND NOT _has_precomp_lib)
        message(FATAL_ERROR "missing installed static preprocessor archive: rxprecomp_static")
    endif()

    set(_alias_plugin "${PREFIX}/bin/rx_rxmath.rxplugin")
    set(_canonical_plugin "${PREFIX}/bin/rxfloat.rxplugin")
    if(NOT EXISTS "${_alias_plugin}" OR IS_DIRECTORY "${_alias_plugin}" OR
       NOT EXISTS "${_canonical_plugin}" OR IS_DIRECTORY "${_canonical_plugin}")
        message(FATAL_ERROR "missing rx_rxmath.rxplugin or rxfloat.rxplugin")
    endif()
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E compare_files "${_alias_plugin}" "${_canonical_plugin}"
        RESULT_VARIABLE _alias_cmp_rc
    )
    if(NOT _alias_cmp_rc EQUAL 0)
        message(FATAL_ERROR "rx_rxmath.rxplugin differs from rxfloat.rxplugin")
    endif()

    foreach(_ext IN ITEMS .a .lib)
        set(_canonical_static "${PREFIX}/bin/rxfloat_static${_ext}")
        if(EXISTS "${_canonical_static}")
            # CMake may run ranlib on installed TARGET archives. The
            # compatibility FILE copy must preserve the original input.
            set(_alias_static "${PREFIX}/bin/rx_rxmath_static${_ext}")
            set(_build_static "${BUILD}/bin/rxfloat_static${_ext}")
            if(NOT EXISTS "${_alias_static}" OR IS_DIRECTORY "${_alias_static}")
                message(FATAL_ERROR "missing compatibility archive: ${_alias_static}")
            endif()
            execute_process(
                COMMAND "${CMAKE_COMMAND}" -E compare_files "${_alias_static}" "${_build_static}"
                RESULT_VARIABLE _static_cmp_rc
            )
            if(NOT _static_cmp_rc EQUAL 0)
                message(FATAL_ERROR "rx_rxmath_static${_ext} differs from build rxfloat_static${_ext}")
            endif()
        endif()
    endforeach()

    file(GLOB _native_manifests "${PREFIX}/bin/providers/*.native.json")
    list(SORT _native_manifests)
    foreach(_manifest_path IN LISTS _native_manifests)
        file(READ "${_manifest_path}" _manifest_json)
        get_filename_component(_manifest_dir "${_manifest_path}" DIRECTORY)
        foreach(_kind IN ITEMS link_libraries runtime_files)
            string(JSON _entry_count LENGTH "${_manifest_json}" "${_kind}")
            if(_entry_count GREATER 0)
                math(EXPR _last_entry "${_entry_count} - 1")
                foreach(_idx RANGE 0 ${_last_entry})
                    string(JSON _entry_rel GET "${_manifest_json}" "${_kind}" ${_idx} path)
                    string(JSON _expected_sha GET "${_manifest_json}" "${_kind}" ${_idx} sha256)
                    set(_entry_file "${_manifest_dir}/${_entry_rel}")
                    if(NOT EXISTS "${_entry_file}" OR IS_DIRECTORY "${_entry_file}")
                        message(FATAL_ERROR "missing provider closure file in ${_manifest_path}: ${_entry_rel}")
                    endif()
                    file(SHA256 "${_entry_file}" _actual_sha)
                    if(NOT "${_actual_sha}" STREQUAL "${_expected_sha}")
                        message(FATAL_ERROR "provider closure sha256 mismatch in ${_manifest_path}: ${_entry_rel}")
                    endif()
                endforeach()
            endif()
        endforeach()
    endforeach()

    if(_have_previous)
        if(NOT "${_inventory}" STREQUAL "${_previous_inventory}")
            message(FATAL_ERROR "repeated install inventory changed")
        endif()
    endif()
    set(_previous_inventory "${_inventory}")
    set(_have_previous TRUE)
endforeach()

list(LENGTH _previous_inventory _installed_count)
message(STATUS "PASS: fresh/repeated install, spaces, ${_installed_count} files, provider closure and stale-artifact exclusion")
