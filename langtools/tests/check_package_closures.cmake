# Check prepared SDK/compiler package boundaries without a nested build.
#
# Real link controls, exact staged imports and owning source imports establish
# selection/freshness boundaries. Independent executable fixtures establish the
# packages' semantics; this check does not claim installed or platform delivery.
cmake_minimum_required(VERSION 3.24)

if(NOT DEFINED BUILD OR "${BUILD}" STREQUAL "")
    message(FATAL_ERROR "Missing required -DBUILD=<build-dir>")
endif()
if(NOT DEFINED CONFIG OR "${CONFIG}" STREQUAL "")
    message(FATAL_ERROR "Missing required -DCONFIG=<config>")
endif()
if(NOT DEFINED ROOT OR "${ROOT}" STREQUAL "")
    get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
endif()

file(REAL_PATH "${ROOT}" _root)
file(REAL_PATH "${BUILD}" _build)

set(_languages "")
if(DEFINED LANGUAGES AND NOT "${LANGUAGES}" STREQUAL "")
    foreach(_raw_lang IN LISTS LANGUAGES)
        if("${_raw_lang}" STREQUAL "")
            continue()
        endif()
        string(TOLOWER "${_raw_lang}" _lang)
        if(NOT "${_lang}" MATCHES "^(b|c|g)$")
            message(FATAL_ERROR "Unsupported language in -DLANGUAGES: ${_raw_lang}")
        endif()
        list(APPEND _languages "${_lang}")
    endforeach()
endif()

set(_target_io FALSE)
if(DEFINED TARGET_IO AND TARGET_IO)
    set(_target_io TRUE)
endif()

# Independent package contract: do not derive expected membership from the
# producer being checked, or an accidental selector change would bless itself.
set(ANALYSIS llirgraph llireffects llirinline)
set(OPTIONAL
    ${ANALYSIS}
    llrxascatalog llrxas llrxbin llrxgraph llrxi1capsule llrxi1splice llrxlink
    llirexecute
    llrxasgrammar llrxasrecords llrxasprojection llrxasinput llrxasassemble
)

function(_closures_split_lines text out_var)
    string(ASCII 28 _fs)
    string(ASCII 31 _us)
    string(REPLACE "\r\n" "\n" _s "${text}")
    string(REPLACE "\r" "\n" _s "${_s}")
    string(REPLACE "\\" "${_fs}" _s "${_s}")
    string(REPLACE ";" "${_us}" _s "${_s}")
    string(REPLACE "\n" ";" _raw_lines "${_s}")
    set(_result "")
    foreach(_raw IN LISTS _raw_lines)
        if(NOT "${_raw}" STREQUAL "")
            list(APPEND _result "${_raw}")
        endif()
    endforeach()
    set(${out_var} "${_result}" PARENT_SCOPE)
endfunction()

function(_closures_unescape_line raw_line out_var)
    string(ASCII 28 _fs)
    string(ASCII 31 _us)
    string(REPLACE "${_us}" ";" _line "${raw_line}")
    string(REPLACE "${_fs}" "\\" _line "${_line}")
    set(${out_var} "${_line}" PARENT_SCOPE)
endfunction()

function(_closures_resolve_path path out_var)
    if(EXISTS "${path}")
        file(REAL_PATH "${path}" _resolved)
    else()
        get_filename_component(_dir "${path}" DIRECTORY)
        get_filename_component(_name "${path}" NAME)
        if(NOT "${_dir}" STREQUAL "" AND EXISTS "${_dir}")
            file(REAL_PATH "${_dir}" _rdir)
            set(_resolved "${_rdir}/${_name}")
        else()
            get_filename_component(_resolved "${path}" ABSOLUTE)
        endif()
    endif()
    set(${out_var} "${_resolved}" PARENT_SCOPE)
endfunction()

function(_closures_norm_set items out_var)
    set(_copy ${items})
    if(_copy)
        list(REMOVE_DUPLICATES _copy)
        list(SORT _copy)
    endif()
    set(${out_var} "${_copy}" PARENT_SCOPE)
endfunction()

function(_closures_assert_sets_equal label actual expected)
    _closures_norm_set("${actual}" _na)
    _closures_norm_set("${expected}" _ne)
    if(NOT "${_na}" STREQUAL "${_ne}")
        message(FATAL_ERROR "${label}: set mismatch\n  actual:   ${_na}\n  expected: ${_ne}")
    endif()
endfunction()

function(_closures_assert_subset label sub sup)
    foreach(_item IN LISTS sub)
        if(NOT _item IN_LIST sup)
            message(FATAL_ERROR "${label}: missing expected element '${_item}' from [${sup}]")
        endif()
    endforeach()
endfunction()

function(_closures_assert_disjoint label set_a set_b)
    set(_overlap "")
    foreach(_item IN LISTS set_a)
        if(_item IN_LIST set_b)
            list(APPEND _overlap "${_item}")
        endif()
    endforeach()
    if(_overlap)
        message(FATAL_ERROR "${label}: forbidden overlap: ${_overlap}")
    endif()
endfunction()

function(closures_parse_control ctl_path out_inputs out_selectors out_output)
    if(NOT EXISTS "${ctl_path}" OR IS_DIRECTORY "${ctl_path}")
        message(FATAL_ERROR "${ctl_path}: missing control file")
    endif()
    file(READ "${ctl_path}" _text)
    _closures_split_lines("${_text}" _raw_rows)

    set(_inputs "")
    set(_selectors "")
    set(_outputs "")
    set(_preserve_inline FALSE)

    foreach(_raw_row IN LISTS _raw_rows)
        _closures_unescape_line("${_raw_row}" _row)
        if("${_row}" STREQUAL "PRESERVE INLINE")
            set(_preserve_inline TRUE)
        elseif("${_row}" MATCHES "^INPUT ")
            string(SUBSTRING "${_row}" 6 -1 _raw_in)
            _closures_resolve_path("${_raw_in}" _res_in)
            list(APPEND _inputs "${_res_in}")
        elseif("${_row}" MATCHES "^INCLUDE ")
            string(SUBSTRING "${_row}" 8 -1 _sel)
            list(APPEND _selectors "${_sel}")
        elseif("${_row}" MATCHES "^OUTPUT ")
            string(SUBSTRING "${_row}" 7 -1 _raw_out)
            _closures_resolve_path("${_raw_out}" _res_out)
            list(APPEND _outputs "${_res_out}")
        endif()
    endforeach()

    list(LENGTH _inputs _in_count)
    list(LENGTH _selectors _sel_count)
    list(LENGTH _outputs _out_count)
    if(_in_count EQUAL 0 OR _sel_count EQUAL 0 OR NOT _out_count EQUAL 1)
        message(FATAL_ERROR "${ctl_path}: incomplete control")
    endif()

    _closures_norm_set("${_inputs}" _uniq_inputs)
    list(LENGTH _uniq_inputs _uniq_in_count)
    if(NOT _in_count EQUAL _uniq_in_count)
        message(FATAL_ERROR "${ctl_path}: duplicate input producer")
    endif()

    _closures_norm_set("${_selectors}" _uniq_selectors)
    list(LENGTH _uniq_selectors _uniq_sel_count)
    if(NOT _sel_count EQUAL _uniq_sel_count)
        message(FATAL_ERROR "${ctl_path}: duplicate selector")
    endif()

    foreach(_inp IN LISTS _inputs)
        if(NOT EXISTS "${_inp}" OR IS_DIRECTORY "${_inp}")
            message(FATAL_ERROR "${ctl_path}: unprepared input ${_inp}")
        endif()
    endforeach()

    list(GET _outputs 0 _out_stem)
    get_filename_component(_out_dir "${_out_stem}" DIRECTORY)
    get_filename_component(_out_we "${_out_stem}" NAME_WE)
    set(_out_image "${_out_dir}/${_out_we}.rxbin")
    if(NOT EXISTS "${_out_image}" OR IS_DIRECTORY "${_out_image}")
        message(FATAL_ERROR "${ctl_path}: unprepared image ${_out_image}")
    endif()
    if(NOT _preserve_inline)
        message(FATAL_ERROR "${ctl_path}: lost SDK metadata")
    endif()

    set(${out_inputs} "${_inputs}" PARENT_SCOPE)
    set(${out_selectors} "${_uniq_selectors}" PARENT_SCOPE)
    set(${out_output} "${_out_stem}" PARENT_SCOPE)
endfunction()

function(closures_check_imports directory originals expected_subdirs)
    if(NOT IS_DIRECTORY "${directory}")
        message(FATAL_ERROR "${directory}: missing import directory")
    endif()
    file(GLOB _entries LIST_DIRECTORIES true "${directory}/*")
    file(GLOB _dot_entries LIST_DIRECTORIES true "${directory}/.*")
    foreach(_d IN LISTS _dot_entries)
        get_filename_component(_dn "${_d}" NAME)
        if(NOT "${_dn}" STREQUAL "." AND NOT "${_dn}" STREQUAL "..")
            list(APPEND _entries "${_d}")
        endif()
    endforeach()
    if(_entries)
        list(REMOVE_DUPLICATES _entries)
    endif()

    set(_actual_files "")
    set(_nested_dirs "")
    foreach(_entry IN LISTS _entries)
        get_filename_component(_ename "${_entry}" NAME)
        if(IS_SYMLINK "${_entry}" AND NOT EXISTS "${_entry}")
            message(FATAL_ERROR "${directory}: unsupported broken symlink ${_entry}")
        elseif(IS_DIRECTORY "${_entry}")
            list(APPEND _nested_dirs "${_ename}")
        elseif(EXISTS "${_entry}")
            list(APPEND _actual_files "${_ename}")
        else()
            message(FATAL_ERROR "${directory}: unsupported import entry ${_entry}")
        endif()
    endforeach()

    _closures_assert_sets_equal("${directory}: foreign module roots" "${_nested_dirs}" "${expected_subdirs}")

    set(_expected_files "")
    foreach(_orig IN LISTS originals)
        if(NOT EXISTS "${_orig}" OR IS_DIRECTORY "${_orig}")
            message(FATAL_ERROR "${directory}: missing original producer ${_orig}")
        endif()
        get_filename_component(_oname "${_orig}" NAME)
        list(APPEND _expected_files "${_oname}")
    endforeach()
    _closures_assert_sets_equal("${directory}: staged import inventory" "${_actual_files}" "${_expected_files}")

    foreach(_orig IN LISTS originals)
        get_filename_component(_oname "${_orig}" NAME)
        file(SHA256 "${directory}/${_oname}" _staged_sha)
        # Compare against a fresh import image, independently of staging.
        # The exit VM executes its library. Both images stay whole there.
        if(PROJECTOR AND _oname MATCHES "[.]rxbin$" AND
           NOT _oname STREQUAL "rxcexits.rxbin" AND
           NOT (_oname STREQUAL "library.rxbin" AND "rxcexits.rxbin" IN_LIST _expected_files))
            string(SHA256 _key "${_orig}")
            get_property(_orig_sha GLOBAL PROPERTY "expected_import_${_key}")
            if(NOT _orig_sha)
                string(RANDOM LENGTH 20 ALPHABET 0123456789abcdef _nonce)
                # CTest gives B, C and L separate working directories. Keep
                # both the projection and its temporary sibling there.
                set(_expected "${CMAKE_CURRENT_BINARY_DIR}/closure-${_nonce}.rxbin")
                execute_process(COMMAND "${PROJECTOR}" "${_orig}" "${_expected}"
                    COMMAND_ERROR_IS_FATAL ANY)
                file(SHA256 "${_expected}" _orig_sha)
                file(REMOVE "${_expected}")
                set_property(GLOBAL PROPERTY "expected_import_${_key}" "${_orig_sha}")
            endif()
        else()
            file(SHA256 "${_orig}" _orig_sha)
        endif()
        if(NOT "${_staged_sha}" STREQUAL "${_orig_sha}")
            message(FATAL_ERROR "${directory}: ${_oname}: stale staged import")
        endif()
    endforeach()
endfunction()

function(closures_check_source_imports paths allowed)
    set(_allowed_lower "")
    foreach(_a IN LISTS allowed)
        string(TOLOWER "${_a}" _al)
        list(APPEND _allowed_lower "${_al}")
    endforeach()

    foreach(_path IN LISTS paths)
        if(NOT EXISTS "${_path}" OR IS_DIRECTORY "${_path}")
            message(FATAL_ERROR "Missing source file for import check: ${_path}")
        endif()
        file(READ "${_path}" _src)
        _closures_split_lines("${_src}" _raw_lines)
        set(_rejected "")
        foreach(_raw_line IN LISTS _raw_lines)
            _closures_unescape_line("${_raw_line}" _line)
            string(TOLOWER "${_line}" _lline)
            if("${_lline}" MATCHES "^[ \t]*import[ \t]+([a-z0-9_]+)")
                set(_imp "${CMAKE_MATCH_1}")
                if(NOT _imp IN_LIST _allowed_lower)
                    list(APPEND _rejected "${_imp}")
                endif()
            endif()
        endforeach()
        if(_rejected)
            _closures_norm_set("${_rejected}" _rejected)
            message(FATAL_ERROR "${_path}: foreign source dependency: ${_rejected}")
        endif()
    endforeach()
endfunction()

function(closures_check_core_dependencies root sdk base expected_core)
    set(_owner "${root}/lib/rxfnsl/rexx/CMakeLists.txt")
    if(NOT EXISTS "${_owner}")
        message(FATAL_ERROR "Missing core owner: ${_owner}")
    endif()
    file(READ "${_owner}" _owner_text)
    string(REPLACE "\r\n" "\n" _owner_text "${_owner_text}")
    string(REPLACE "\r" "\n" _owner_text "${_owner_text}")
    set(_prefixed "\n${_owner_text}")

    string(REGEX MATCHALL "\nset\\((RXFNSL_REXX_MODULES|RXFNSL_DEPS_[A-Za-z0-9_]+)[ \t\n]+([^)]*)\\)" _matches "${_prefixed}")
    set(_seen_keys "")
    set(_declared_modules "")
    set(_dep_modules "")

    foreach(_match IN LISTS _matches)
        if(NOT "${_match}" MATCHES "^\nset\\((RXFNSL_REXX_MODULES|RXFNSL_DEPS_[A-Za-z0-9_]+)[ \t\n]+([^)]*)\\)$")
            message(FATAL_ERROR "${_owner}: failed to parse declaration")
        endif()
        set(_key "${CMAKE_MATCH_1}")
        set(_vals_raw "${CMAKE_MATCH_2}")
        if(_key IN_LIST _seen_keys)
            message(FATAL_ERROR "${_owner}: duplicate core declaration ${_key}")
        endif()
        list(APPEND _seen_keys "${_key}")
        string(REGEX MATCHALL "[^ \t\r\n]+" _tokens "${_vals_raw}")
        if("${_key}" STREQUAL "RXFNSL_REXX_MODULES")
            set(_declared_modules "${_tokens}")
        else()
            string(REGEX REPLACE "^RXFNSL_DEPS_" "" _mod "${_key}")
            list(APPEND _dep_modules "${_mod}")
            set(_DIRECT_${_mod} "${_tokens}")
        endif()
    endforeach()

    if(NOT "RXFNSL_REXX_MODULES" IN_LIST _seen_keys)
        message(FATAL_ERROR "${_owner}: missing RXFNSL_REXX_MODULES")
    endif()

    _closures_assert_subset("${_owner}: foreign core dependency key" "${_dep_modules}" "${_declared_modules}")
    foreach(_mod IN LISTS _dep_modules)
        _closures_assert_subset("${_owner}: foreign core dependency value for ${_mod}" "${_DIRECT_${_mod}}" "${_declared_modules}")
    endforeach()

    # Compute transitive closures and verify acyclic graph (Kahn / bounded DFS).
    list(LENGTH _declared_modules _max_depth)
    foreach(_mod IN LISTS _declared_modules)
        set(_closure "")
        set(_queue ${_DIRECT_${_mod}})
        while(_queue)
            list(POP_FRONT _queue _dep)
            if("${_dep}" STREQUAL "${_mod}")
                message(FATAL_ERROR "${_owner}: cyclic core dependency on ${_mod}")
            endif()
            if(NOT _dep IN_LIST _closure)
                list(APPEND _closure "${_dep}")
                foreach(_next IN LISTS _DIRECT_${_dep})
                    list(APPEND _queue "${_next}")
                endforeach()
            endif()
        endwhile()
        _closures_norm_set("${_closure}" _CLOSURE_${_mod})
    endforeach()

    _closures_assert_sets_equal("core image declared module inventory" "${expected_core}" "${_declared_modules}")

    # Source-compiled modules have private sibling import roots. Maintained
    # RXAS modules assemble directly and do not acquire a compiler import root.
    file(GLOB _asm_paths "${root}/lib/rxfnsl/rexx/*.rxas")
    set(_asm_modules "")
    foreach(_ap IN LISTS _asm_paths)
        get_filename_component(_stem "${_ap}" NAME_WE)
        list(APPEND _asm_modules "${_stem}")
    endforeach()
    _closures_assert_subset("unpackaged core RXAS module" "${_asm_modules}" "${expected_core}")

    set(_compiled_modules "")
    foreach(_m IN LISTS expected_core)
        if(NOT _m IN_LIST _asm_modules)
            list(APPEND _compiled_modules "${_m}")
        endif()
    endforeach()
    _closures_norm_set("${_compiled_modules}" _compiled_modules)

    closures_check_imports("${sdk}/rexx/imports" "${base}" "${_compiled_modules}")
    foreach(_mod IN LISTS _compiled_modules)
        set(_originals "${base}")
        foreach(_dep IN LISTS _CLOSURE_${_mod})
            list(APPEND _originals "${sdk}/rexx/${_dep}.rxbin")
        endforeach()
        closures_check_imports("${sdk}/rexx/imports/${_mod}" "${_originals}" "")
    endforeach()
endfunction()

set(_sdk "${_build}/lib/rxfnsl")
set(_base "${_build}/bin/library.rxbin")
set(_core_image "${_build}/bin/rxfnsl.rxbin")
set(_analysis_image "${_build}/bin/rxfnsl-analysis.rxbin")
set(_rxas_image "${_build}/bin/rxfnsl-rxas.rxbin")
set(_assemble_image "${_build}/bin/rxfnsl-rxas-assemble.rxbin")
set(_execute_image "${_build}/bin/rxfnsl-execute.rxbin")

# 1. Core rxfnsl closure
closures_parse_control("${_sdk}/rexx/rxfnsl_link_${CONFIG}.ctl" _core_inputs _core _core_output)
_closures_resolve_path("${_sdk}/rexx/linked/rxfnsl" _expected_core_output)
if(NOT "${_core_output}" STREQUAL "${_expected_core_output}")
    message(FATAL_ERROR "Unexpected core output: ${_core_output} vs ${_expected_core_output}")
endif()
file(SHA256 "${_core_output}.rxbin" _core_linked_sha)
file(SHA256 "${_core_image}" _core_pub_sha)
if(NOT "${_core_linked_sha}" STREQUAL "${_core_pub_sha}")
    message(FATAL_ERROR "stale published core image")
endif()

set(_core_input_stems "")
_closures_resolve_path("${_sdk}/rexx" _sdk_rexx_dir)
foreach(_inp IN LISTS _core_inputs)
    get_filename_component(_stem "${_inp}" NAME_WE)
    get_filename_component(_pdir "${_inp}" DIRECTORY)
    if(NOT "${_pdir}" STREQUAL "${_sdk_rexx_dir}")
        message(FATAL_ERROR "Unexpected core input parent: ${_inp}")
    endif()
    list(APPEND _core_input_stems "${_stem}")
endforeach()
_closures_assert_sets_equal("core selectors vs input stems" "${_core}" "${_core_input_stems}")
_closures_assert_disjoint("core vs OPTIONAL" "${_core}" "${OPTIONAL}")
if(NOT "llrecords" IN_LIST _core)
    message(FATAL_ERROR "missing shared reduction-record API")
endif()

file(GLOB _core_sources "${_root}/lib/rxfnsl/rexx/*.crexx")
if(NOT _core_sources)
    message(FATAL_ERROR "No core .crexx sources found under ${_root}/lib/rxfnsl/rexx")
endif()
closures_check_source_imports("${_core_sources}" "${_core};rxfnsb")
closures_check_core_dependencies("${_root}" "${_sdk}" "${_base}" "${_core}")

# 2. Optional SDK package closures
function(closures_check_optional_package directory filename image members allowed dependencies)
    closures_parse_control("${_sdk}/${directory}/${filename}" _pkg_inputs _pkg_selectors _pkg_output)
    set(_input_stems "")
    _closures_resolve_path("${_sdk}/${directory}" _expected_parent)
    foreach(_inp IN LISTS _pkg_inputs)
        get_filename_component(_stem "${_inp}" NAME_WE)
        get_filename_component(_pdir "${_inp}" DIRECTORY)
        if(NOT "${_pdir}" STREQUAL "${_expected_parent}")
            message(FATAL_ERROR "${image}: unexpected input directory for ${_inp}")
        endif()
        list(APPEND _input_stems "${_stem}")
    endforeach()
    _closures_assert_sets_equal("${image}: selectors vs members" "${_pkg_selectors}" "${members}")
    _closures_assert_sets_equal("${image}: selectors vs inputs" "${_pkg_selectors}" "${_input_stems}")

    set(_public_image "${_build}/bin/${image}.rxbin")
    _closures_resolve_path("${_sdk}/${directory}/linked/${image}" _expected_output)
    if(NOT "${_pkg_output}" STREQUAL "${_expected_output}")
        message(FATAL_ERROR "${image}: unexpected output ${_pkg_output} vs ${_expected_output}")
    endif()
    if(NOT EXISTS "${_public_image}" OR IS_DIRECTORY "${_public_image}")
        message(FATAL_ERROR "${image}: missing published image ${_public_image}")
    endif()
    file(SHA256 "${_pkg_output}.rxbin" _linked_sha)
    file(SHA256 "${_public_image}" _pub_sha)
    if(NOT "${_linked_sha}" STREQUAL "${_pub_sha}")
        message(FATAL_ERROR "${image}: stale published image")
    endif()

    file(GLOB _pkg_sources "${_root}/lib/rxfnsl/${directory}/*.crexx")
    if(NOT _pkg_sources)
        message(FATAL_ERROR "${image}: no .crexx sources found in ${_root}/lib/rxfnsl/${directory}")
    endif()
    set(_imports "${_sdk}/${directory}/imports")
    if("${directory}" STREQUAL "rxas")
        set(_imports "${_sdk}/rxas/stage0-imports")
        list(APPEND _pkg_sources "${_sdk}/rxas/llrxascatalog.crexx")
    endif()
    closures_check_source_imports("${_pkg_sources}" "${allowed}")
    closures_check_imports("${_imports}" "${dependencies}" "")
endfunction()

set(_rxas_members llrxascatalog llrxas llrxbin llrxgraph llrxi1capsule llrxi1splice llrxlink)
set(_assemble_members llrxasgrammar llrxasrecords llrxasprojection llrxasinput llrxasassemble)

closures_check_optional_package(
    "analysis" "analysis.ctl" "rxfnsl-analysis"
    "${ANALYSIS}"
    "${_core};${ANALYSIS};rxfnsb"
    "${_base};${_core_image}"
)
set(_seed_library "${_build}/stage0/rxfnsb/stage0/library.rxbin")
set(_seed_base "${_build}/stage0/bin/library.rxbin")
set(_seed_core "${_build}/stage0/bin/rxfnsl.rxbin")
set(_publication "${_build}/langtools/common/llpublish.rxbin")
closures_check_optional_package(
    "rxas" "rxas.ctl" "rxfnsl-rxas"
    "${_rxas_members}"
    "${_rxas_members};rxfnsb"
    "${_base}"
)
# Check the CLI's smaller, link-free closure against independent projections.
# With a relocated host, both consumers import declarations exported from
# its plugin before the target product exists.
if(NOT DEFINED SEED_FS_IMPORT)
    set(SEED_FS_IMPORT "${_build}/bin/rxfs.rxplugin")
endif()
file(REAL_PATH "${SEED_FS_IMPORT}" _fs_import)
if(NOT _fs_import STREQUAL "${_build}/bin/rxfs.rxplugin" AND
   NOT _fs_import STREQUAL "${_build}/langtools/seed-contracts/rxfs.rxbin")
    message(FATAL_ERROR "Unexpected seed filesystem import: ${SEED_FS_IMPORT}")
endif()
closures_check_imports("${_build}/langtools/common/llpublish-imports" "${_seed_library};${SEED_FS_IMPORT}" "")
set(_seed_inputs "${_seed_library};${_publication}")
foreach(_member IN ITEMS llrxascatalog llrxbin llrxgraph llrxi1capsule llrxi1splice llrxlink)
    list(APPEND _seed_inputs "${_build}/stage0/rxfnsl/rxas/${_member}.rxbin")
endforeach()
closures_check_imports("${_build}/langtools/rxlink/stage0-imports" "${_seed_inputs}" "")
closures_check_optional_package(
    "assemble" "assemble.ctl" "rxfnsl-rxas-assemble"
    "${_assemble_members}"
    "${_core};rxfnsb;llrxascatalog;llrxas;llrxbin;llrxgraph;llrxi1capsule;llrxi1splice;${_assemble_members}"
    "${_base};${_core_image};${_rxas_image}"
)
closures_check_optional_package(
    "execute" "execute.ctl" "rxfnsl-execute"
    "llirexecute"
    "${_core};llirgraph;llireffects;llirexecute;rxfnsb"
    "${_base};${_core_image};${_analysis_image}"
)

# 3. Hash the current source files in the canonical owner's declared order,
# independently of the prepared view and its compiled-in fingerprint.
set(_catalog_owner "${_root}/cmake/CrexxRxasCatalog.cmake")
if(NOT EXISTS "${_catalog_owner}")
    message(FATAL_ERROR "Missing catalog owner: ${_catalog_owner}")
endif()
file(READ "${_catalog_owner}" _cat_text)
string(REPLACE "\r\n" "\n" _cat_text "${_cat_text}")
string(REPLACE "\r" "\n" _cat_text "${_cat_text}")
if(NOT "\n${_cat_text}" MATCHES "\nset\\(_crexx_catalog_inputs[ \t\n]+([^)]*)\\)")
    message(FATAL_ERROR "${_catalog_owner}: missing fingerprint input inventory")
endif()
set(_cat_body "${CMAKE_MATCH_1}")
string(REGEX MATCHALL "\"\\$\\{CMAKE_SOURCE_DIR\\}/([^\" \t\r\n]+)\"" _cat_matches "${_cat_body}")
set(_cat_inputs "")
foreach(_cm IN LISTS _cat_matches)
    if("${_cm}" MATCHES "^\"\\$\\{CMAKE_SOURCE_DIR\\}/([^\" \t\r\n]+)\"$")
        list(APPEND _cat_inputs "${CMAKE_MATCH_1}")
    endif()
endforeach()
list(LENGTH _cat_inputs _cat_len)
_closures_norm_set("${_cat_inputs}" _cat_uniq)
list(LENGTH _cat_uniq _cat_uniq_len)
if(_cat_len EQUAL 0 OR NOT _cat_len EQUAL _cat_uniq_len)
    message(FATAL_ERROR "${_catalog_owner}: invalid fingerprint input inventory")
endif()
_closures_assert_subset(
    "${_catalog_owner}: missing canonical opcode owner"
    "binutils/include/rxops.h;binutils/include/rxopeffects.h;binutils/include/rxopsignals.h;binutils/rxopmeta.c"
    "${_cat_inputs}"
)
set(_digest_concat "")
foreach(_rel_in IN LISTS _cat_inputs)
    if(NOT EXISTS "${_root}/${_rel_in}")
        message(FATAL_ERROR "${_catalog_owner}: missing input ${_root}/${_rel_in}")
    endif()
    file(SHA256 "${_root}/${_rel_in}" _in_sha)
    string(APPEND _digest_concat "${_in_sha}")
endforeach()
string(SHA256 _fingerprint "${_digest_concat}")
file(READ "${_sdk}/rxas/llrxascatalog.crexx" _generated_cat_text)
string(FIND "${_generated_cat_text}" "${_fingerprint}" _fp_pos)
if(_fp_pos EQUAL -1)
    message(FATAL_ERROR "stale canonical RXAS view")
endif()

# 4. Explicit tool and helper source-import boundaries
closures_check_source_imports(
    "${_root}/lib/rxfnsl/rxas/llrxgraph.crexx"
    "llrxbin;llrxascatalog"
)
# The Stage 0 link job must compile before a grammar, language compiler
# or host plugin is available. Keep its source dependencies explicit.
closures_check_source_imports(
    "${_root}/lib/rxfnsl/rxas/llrxlink.crexx"
    "rxfnsb;llrxascatalog;llrxbin;llrxgraph;llrxi1capsule;llrxi1splice"
)
closures_check_source_imports(
    "${_root}/langtools/rxlink/llrxlink-cli.crexx"
    "rxfnsb;llrxlink;llpublish"
)
closures_check_source_imports(
    "${_root}/langtools/rxas/llrxas-cli.crexx"
    "rxfnsb;_rxsysb;rxfs;llrxascatalog;lllimits;llrxasassemble;llfileoutput;llsource"
)
file(GLOB _disassembler "${_root}/langtools/rxdas/*.crexx")
closures_check_source_imports(
    "${_disassembler}"
    "rxfnsb;rxfs;llir;llfileoutput;llrxas;llrxascatalog;llrxbin;llrxgraph;lldabytes;lldaliterals;lldatables;lldapool;lldameta;llrxdas"
)
closures_check_source_imports(
    "${_root}/langtools/contract/llcrexx-contract.crexx"
    "rxfnsb;rxjson;llrxbin;llrxgraph;llpublish"
)

closures_check_imports("${_build}/langtools/bootstrap/imports" "${_seed_base};${_seed_core}" "")
file(GLOB _tool_rexx_sources "${_root}/langtools/rexx/*.crexx")
file(GLOB _tool_common_sources "${_root}/langtools/common/*.crexx")
closures_check_source_imports(
    "${_tool_rexx_sources};${_tool_common_sources}"
    "${_core};rxfnsb;rxfs;llpublish;llfront;llsyntax;llgenerate"
)
# The command reports file failures through _rxsysb.raise in library.rxbin.
# Keep this dependency confined to the command's I/O boundary.
closures_check_source_imports(
    "${_root}/langtools/rxlang.crexx"
    "rxfnsb;_rxsysb;lllimits;llir;llgenerate"
)
foreach(_helper IN ITEMS llrxastext llbinmeta llfileoutput)
    if("${_helper}" STREQUAL "llfileoutput")
        set(_helper_deps "${_seed_base};${_seed_core};${SEED_FS_IMPORT};${_publication}")
    else()
        set(_helper_deps "${_base};${_core_image}")
    endif()
    closures_check_imports("${_build}/langtools/common/${_helper}-imports" "${_helper_deps}" "")
endforeach()
if(NOT _languages OR "b" IN_LIST _languages OR "g" IN_LIST _languages)
    closures_check_source_imports(
        "${_build}/langtools/common/llcoredecl.crexx"
        "rxfnsb"
    )
    closures_check_imports("${_build}/langtools/common/llcoredecl-imports" "${_base}" "")
endif()

# 5. Optional research target-io packages
if(_target_io)
    # The research optimizer/post tools have a separate physical target closure.
    # These images must never displace the SDK imports in a compiler.
    set(_toolchain "${_build}/research/level-l/toolchain")
    set(_target_dir "${_toolchain}/lib/rxfnsl/target")

    set(_t_members lltarget lltargettransfer lltargetcfg lltargetremap lltargetflow
        rrxasssa lltargetbodyview lltargetsummary lltargetnormalize lltargetcleanup)
    set(_tio_members rrxasgrammar rrxasrecords rrxasprojection rrxasinput
        rrxasoutput rrxasopt rrxaspost)

    foreach(_tcase IN ITEMS "target" "target_io")
        if("${_tcase}" STREQUAL "target")
            set(_cdir "${_target_dir}")
            set(_cname "rxfnsl-target")
            set(_cmembers "${_t_members}")
        else()
            set(_cdir "${_target_dir}/io")
            set(_cname "rxfnsl-target-io")
            set(_cmembers "${_tio_members}")
        endif()
        closures_parse_control("${_cdir}/${_cname}.ctl" _t_inputs _t_selectors _t_output)
        _closures_resolve_path("${_toolchain}/packages/${_cname}" _exp_tout)
        if(NOT "${_t_output}" STREQUAL "${_exp_tout}")
            message(FATAL_ERROR "${_cname}: unexpected output ${_t_output} vs ${_exp_tout}")
        endif()
        set(_t_stems "")
        _closures_resolve_path("${_cdir}" _res_cdir)
        foreach(_tinp IN LISTS _t_inputs)
            get_filename_component(_tstem "${_tinp}" NAME_WE)
            get_filename_component(_tpdir "${_tinp}" DIRECTORY)
            if(NOT "${_tpdir}" STREQUAL "${_res_cdir}")
                message(FATAL_ERROR "${_cname}: unexpected input directory for ${_tinp}")
            endif()
            list(APPEND _t_stems "${_tstem}")
        endforeach()
        _closures_assert_sets_equal("${_cname}: selectors vs members" "${_t_selectors}" "${_cmembers}")
        _closures_assert_sets_equal("${_cname}: selectors vs inputs" "${_t_selectors}" "${_t_stems}")
    endforeach()
endif()

# 6. Promoted and research compiler service closures
set(_compilers "${_build}/research/level-l/compilers")
set(_promoted_compilers "${_build}/langtools/compilers")
_closures_resolve_path("${_build}/research/level-l/toolchain" _toolchain_dir)
_closures_resolve_path("${_root}/research" _research_src_dir)
_closures_resolve_path("${_build}/research" _research_bld_dir)
_closures_resolve_path("${_compilers}" _compilers_dir)
_closures_resolve_path("${_promoted_compilers}" _promoted_compilers_dir)
_closures_resolve_path("${_analysis_image}" _res_analysis_img)
_closures_resolve_path("${_rxas_image}" _res_rxas_img)
_closures_resolve_path("${_assemble_image}" _res_assemble_img)
_closures_resolve_path("${_execute_image}" _res_execute_img)

foreach(_lang IN LISTS _languages)
    set(_is_promoted FALSE)
    if("${_lang}" STREQUAL "b")
        set(_owner "levelb")
        set(_is_promoted TRUE)
        set(_ctl_path "${_promoted_compilers}/levelb/opt/service.ctl")
        _closures_resolve_path("${_build}/bin/llbcompiler" _exp_cout)
    elseif("${_lang}" STREQUAL "c")
        set(_owner "levelc")
        set(_is_promoted TRUE)
        set(_ctl_path "${_promoted_compilers}/levelc/opt/service.ctl")
        _closures_resolve_path("${_build}/bin/llccompiler" _exp_cout)
    elseif("${_lang}" STREQUAL "g")
        set(_owner "levelg")
        set(_is_promoted TRUE)
        set(_ctl_path "${_promoted_compilers}/levelg/opt/service.ctl")
        _closures_resolve_path("${_build}/bin/llgcompiler" _exp_cout)
    else()
        set(_owner "typed")
        set(_ctl_path "${_compilers}/${_owner}/opt/service.ctl")
        _closures_resolve_path("${_compilers}/products/ll${_lang}compiler" _exp_cout)
    endif()

    closures_parse_control("${_ctl_path}" _c_inputs _c_selectors _c_output)
    if(NOT "${_c_output}" STREQUAL "${_exp_cout}")
        message(FATAL_ERROR "ll${_lang}compiler: unexpected output ${_c_output} vs ${_exp_cout}")
    endif()

    set(_required_sel llirgraph llireffects llirinline
        llrxascatalog llrxas llrxbin llrxgraph llrxi1capsule llrxi1splice llrxlink)
    _closures_assert_subset("ll${_lang}compiler required selectors" "${_required_sel}" "${_c_selectors}")
    if("llirexecute" IN_LIST _c_selectors)
        message(FATAL_ERROR "ll${_lang}compiler: forbidden llirexecute selector")
    endif()

    _closures_assert_subset("ll${_lang}compiler required SDK images" "${_res_analysis_img};${_res_rxas_img}" "${_c_inputs}")
    if(_res_execute_img IN_LIST _c_inputs)
        message(FATAL_ERROR "ll${_lang}compiler: forbidden rxfnsl-execute.rxbin input")
    endif()
    if(_res_assemble_img IN_LIST _c_inputs)
        message(FATAL_ERROR "ll${_lang}compiler: forbidden rxfnsl-rxas-assemble.rxbin input")
    endif()

    foreach(_cinp IN LISTS _c_inputs)
        cmake_path(IS_PREFIX _toolchain_dir "${_cinp}" NORMALIZE _in_toolchain)
        if(_in_toolchain)
            message(FATAL_ERROR "ll${_lang}compiler: research toolchain input ${_cinp}")
        endif()
        if(_is_promoted)
            cmake_path(IS_PREFIX _research_src_dir "${_cinp}" NORMALIZE _in_res_src)
            cmake_path(IS_PREFIX _research_bld_dir "${_cinp}" NORMALIZE _in_res_bld)
            if(_in_res_src OR _in_res_bld)
                message(FATAL_ERROR "ll${_lang}compiler: promoted compiler has research input ${_cinp}")
            endif()
        endif()
    endforeach()

    _closures_assert_disjoint(
        "ll${_lang}compiler package names as selectors"
        "${_c_selectors}"
        "rxfnsl-analysis;rxfnsl-rxas;rxfnsl-rxas-assemble;rxfnsl-execute"
    )
    _closures_assert_disjoint(
        "ll${_lang}compiler retired native contract exclusion"
        "${_c_selectors}"
        "rxcontract;llcontract;llcompilercontracts"
    )

    set(_foreign typed levelg levelb levelc)
    list(REMOVE_ITEM _foreign "${_owner}" "level${_lang}")
    foreach(_cinp IN LISTS _c_inputs)
        foreach(_check_dir IN ITEMS "${_compilers_dir}" "${_promoted_compilers_dir}")
            cmake_path(IS_PREFIX _check_dir "${_cinp}" NORMALIZE _in_compilers)
            if(_in_compilers)
                file(RELATIVE_PATH _rel_comp "${_check_dir}" "${_cinp}")
                string(REPLACE "/" ";" _parts "${_rel_comp}")
                foreach(_part IN LISTS _parts)
                    if(_part IN_LIST _foreign)
                        message(FATAL_ERROR "ll${_lang}compiler: foreign frontend input ${_cinp}")
                    endif()
                endforeach()
            endif()
        endforeach()
    endforeach()

    set(_grammar_hits "")
    foreach(_g IN ITEMS llbgrammar llcgrammar llggrammar)
        if(_g IN_LIST _c_selectors)
            list(APPEND _grammar_hits "${_g}")
        endif()
    endforeach()
    _closures_assert_sets_equal("ll${_lang}compiler grammar selector" "${_grammar_hits}" "ll${_lang}grammar")

    if("${_lang}" STREQUAL "b")
        _closures_assert_subset(
            "llbcompiler core frontend selectors"
            "llbcompiler;llcompile;llbfront;llsymbols;llbir;llbemit;llbbody;llcoredecl"
            "${_c_selectors}"
        )
        _closures_assert_disjoint(
            "llbcompiler foreign dialect exclusion"
            "${_c_selectors}"
            "llbsymbols;llgsymbols;llgfront;llgbody;llggraph;llgemit;lldialect;llfront;llbody;llprogir;llrxasemit"
        )
        _closures_assert_disjoint(
            "llbcompiler native contract exclusion"
            "${_c_selectors}"
            "rxcontract;llcontract;rxcexits;llcompilercontracts"
        )
        foreach(_cinp IN LISTS _c_inputs)
            if(NOT "${_cinp}" MATCHES "\\.rxbin$")
                message(FATAL_ERROR "llbcompiler: non-rxbin input ${_cinp}")
            endif()
        endforeach()
    elseif("${_lang}" STREQUAL "g")
        _closures_assert_subset(
            "llgcompiler core frontend selectors"
            "llgcompiler;llcompile;llgfront;lltypedimports;llsymbols;llgparse;llgexits;llggraph;llgtask;llgemit;llgbody;llcoredecl"
            "${_c_selectors}"
        )
        _closures_assert_disjoint(
            "llgcompiler foreign dialect exclusion"
            "${_c_selectors}"
            "llbsymbols;llgsymbols;llbfront;llbbody;llbir;llbemit;lldialect;llfront;llbody;llprogir;llrxasemit"
        )
        _closures_assert_disjoint(
            "llgcompiler native contract exclusion"
            "${_c_selectors}"
            "rxcontract;llcontract;rxcexits;llcompilercontracts"
        )
        foreach(_cinp IN LISTS _c_inputs)
            if(NOT "${_cinp}" MATCHES "\\.rxbin$")
                message(FATAL_ERROR "llgcompiler: non-rxbin input ${_cinp}")
            endif()
        endforeach()

        # Verify Level G direct-execution package (dynamic.ctl -> bin/llgdynamic.rxbin)
        # stays completely free of emitter, assembler, linker, and rxfnsl-rxas closure.
        set(_g_dyn_ctl "${_promoted_compilers}/levelg/dynamic/opt/dynamic.ctl")
        _closures_resolve_path("${_build}/bin/llgdynamic" _exp_g_dyn_out)
        closures_parse_control("${_g_dyn_ctl}" _gd_inputs _gd_selectors _gd_output)
        if(NOT "${_gd_output}" STREQUAL "${_exp_g_dyn_out}")
            message(FATAL_ERROR "llgdynamic: unexpected output ${_gd_output} vs ${_exp_g_dyn_out}")
        endif()
        _closures_assert_subset(
            "llgdynamic required selectors"
            "llirgraph;llireffects;llirexecute;llcoredecl;lltypedimports;llsymbols;llgfront;llgbody;llgparse;llgexits;llggraph;llgtask;llgdynamic"
            "${_gd_selectors}"
        )
        _closures_assert_subset(
            "llgdynamic required SDK images"
            "${_res_analysis_img};${_res_execute_img}"
            "${_gd_inputs}"
        )
        if(_res_rxas_img IN_LIST _gd_inputs)
            message(FATAL_ERROR "llgdynamic: forbidden rxfnsl-rxas.rxbin input")
        endif()
        if(_res_assemble_img IN_LIST _gd_inputs)
            message(FATAL_ERROR "llgdynamic: forbidden rxfnsl-rxas-assemble.rxbin input")
        endif()
        _closures_assert_disjoint(
            "llgdynamic forbidden emitter/assembler/linker selectors"
            "${_gd_selectors}"
            "llrxascatalog;llrxas;llrxbin;llrxgraph;llrxi1capsule;llrxi1splice;llrxlink;llrxasgrammar;llrxasrecords;llrxasprojection;llrxasinput;llrxasassemble;llbemit;llgemit;llrxasemit;lldialect;rxfnsl-rxas;rxfnsl-rxas-assemble"
        )
    endif()
endforeach()

if("c" IN_LIST _languages)
    closures_check_imports("${_promoted_compilers}/levelc/backend/opt/imports-llctarget" "${_base};${_build}/bin/rxfnsc.rxbin" "")
    file(GLOB_RECURSE _rxfnsc_sources "${_root}/lib/rxfnsc/*.crexx")
    file(GLOB _lc_rt_sources "${_root}/langtools/compilers/levelc/runtime/*.crexx")
    foreach(_rt_src IN LISTS _rxfnsc_sources _lc_rt_sources)
        file(READ "${_rt_src}" _rt_text)
        _closures_split_lines("${_rt_text}" _rt_lines)
        foreach(_raw_rt IN LISTS _rt_lines)
            _closures_unescape_line("${_raw_rt}" _rt_line)
            string(TOLOWER "${_rt_line}" _rt_lower)
            if("${_rt_lower}" MATCHES "^[ \t]*import[ \t]+([a-z0-9_]+)")
                if("${CMAKE_MATCH_1}" MATCHES "^ll")
                    message(FATAL_ERROR "${_rt_src}: compiler/SDK runtime dependency '${CMAKE_MATCH_1}'")
                endif()
            endif()
        endforeach()
    endforeach()
endif()

message(STATUS "LEVEL_L_PACKAGE_CLOSURES|PASS")
