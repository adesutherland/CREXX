# A verified QA transfer is an explicit Release-only input. Resolve only the
# allowlist produced by our inspector. No donor CMake code is ever included.
include_guard(GLOBAL)
if(NOT CREXX_QA_PORTABLE_DIR OR NOT CREXX_QA_PORTABLE_SHA256 OR
   NOT CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_CONFIGURATION_TYPES OR
   CMAKE_CROSSCOMPILING OR CREXX_QA_FIXTURE_TREE OR CREXX_QA_AUDIT_NATIVE_SOURCES OR
   CREXX_BUILD_RESEARCH_COMPILERS OR CREXX_LEVEL_L_NOOPT OR CREXX_E5_TEST_RXBIN)
    message(FATAL_ERROR "Portable RXBIN requires a pinned ordinary native Release cohort")
endif()
if(NOT COMMAND crexx_ensure_qa_bootstrap_launcher)
    include("${CMAKE_CURRENT_LIST_DIR}/CrexxToolDependencies.cmake")
endif()
crexx_ensure_qa_bootstrap_launcher(_crexx_qa_portable_launcher)
cmake_path(ABSOLUTE_PATH CREXX_QA_PORTABLE_DIR NORMALIZE)
cmake_path(SET _portable_tool NORMALIZE "${CMAKE_CURRENT_LIST_DIR}/../scripts/qa_portable.crexx")
set(_portable_args --input "${CREXX_QA_PORTABLE_DIR}" --digest "${CREXX_QA_PORTABLE_SHA256}")
set(_portable_profile "$ENV{CREXX_QA_PROFILE}")
execute_process(COMMAND "${_crexx_qa_portable_launcher}" "${_portable_tool}" inspect ${_portable_args}
    OUTPUT_VARIABLE CREXX_QA_PORTABLE_FILES OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
file(GLOB_RECURSE _portable_inputs CONFIGURE_DEPENDS "${CREXX_QA_PORTABLE_DIR}/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_portable_inputs} "${_portable_tool}")
set(_portable_stamp "${CMAKE_BINARY_DIR}/portable-${CREXX_QA_PORTABLE_SHA256}.stamp")

# Called after target registration. Only native inputs are prerequisites,
# preventing cycles through rxc, the Level L generator and the exit bundle.
function(crexx_portable_admission)
    set(_native rxbvm fs rxpa-contract llrxascataloggen)
    if(TARGET rxtvm)
        list(APPEND _native rxtvm)
    endif()
    if(TARGET _hash)
        list(APPEND _native _hash)
    endif()
    add_custom_command(OUTPUT "${_portable_stamp}"
        COMMAND "${CMAKE_COMMAND}" -E env "CREXX_QA_PROFILE=${_portable_profile}"
            "${_crexx_qa_portable_launcher}" "${_portable_tool}" admit ${_portable_args}
            --build "${CMAKE_BINARY_DIR}"
        COMMAND "${CMAKE_COMMAND}" -E touch "${_portable_stamp}"
        DEPENDS ${_native} ${_portable_inputs} "${_portable_tool}"
        COMMENT "Checking portable RXBIN against local provider and concrete VMs" VERBATIM)
    add_custom_target(qa-portable-admission DEPENDS "${_portable_stamp}")
endfunction()

# Keep each existing output and its byproducts under a single Ninja rule.
# A changed G member list must fail here, never silently fall back to source.
function(crexx_portable_copy image output)
    cmake_parse_arguments(PORTABLE "" "" "DEPENDS" ${ARGN})
    set(_byproducts ${PORTABLE_UNPARSED_ARGUMENTS})
    set(_inputs "${CREXX_QA_PORTABLE_DIR}/${image}")
    set(_copies)
    if(NOT image IN_LIST CREXX_QA_PORTABLE_FILES OR "${output}" MATCHES ";")
        message(FATAL_ERROR "Unexpected portable image rule for ${image}")
    endif()
    foreach(_file IN LISTS _byproducts)
        file(RELATIVE_PATH _rel "${CMAKE_BINARY_DIR}" "${_file}")
        if(NOT _rel IN_LIST CREXX_QA_PORTABLE_FILES)
            message(FATAL_ERROR "Missing portable byproduct ${_rel}")
        endif()
        set(_src "${CREXX_QA_PORTABLE_DIR}/${_rel}")
        list(APPEND _inputs "${_src}")
        list(APPEND _copies COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_src}" "${_file}")
    endforeach()
    if(image STREQUAL "bin/rxfnsg.rxbin")
        # rxfnsg.rxbin (and rxfnsc.rxbin) autoload bin/rxunicode-core.rxbin at
        # runtime and during rxforge stdlib archive linking; preserve LevelGBuilder's
        # runtime prerequisites when reusing the portable rxfnsg image.
        list(APPEND PORTABLE_DEPENDS
            "${CMAKE_BINARY_DIR}/bin/library.rxbin"
            "${CMAKE_BINARY_DIR}/bin/classlib.rxbin")
        if(TARGET library)
            list(APPEND PORTABLE_DEPENDS library)
        endif()
        if(TARGET classlib)
            list(APPEND PORTABLE_DEPENDS classlib)
        endif()
        if(TARGET rxunicode_core)
            list(APPEND PORTABLE_DEPENDS rxunicode_core "${CMAKE_BINARY_DIR}/bin/rxunicode-core.rxbin")
        endif()
    endif()
    add_custom_command(OUTPUT "${output}" BYPRODUCTS ${_byproducts}
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CREXX_QA_PORTABLE_DIR}/${image}" "${output}"
        ${_copies}
        DEPENDS qa-portable-admission "${_portable_stamp}" ${_inputs} ${PORTABLE_DEPENDS}
        COMMENT "Reusing portable ${image}" VERBATIM)
endfunction()
