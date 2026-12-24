include_guard(GLOBAL)
set(CREXX_PUBLISH_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/CrexxPublish.cmake")

# Only -i directories use projections. Executable compiler exits and native
# providers stay whole, as do all inputs to the linker, VM and packagers.

function(crexx_import_command result input output)
    get_filename_component(_name "${input}" NAME)
    if(CREXX_IMPORT_PROJECTOR AND _name MATCHES "[.]rxbin$" AND NOT _name STREQUAL "rxcexits.rxbin")
        set(_command "$<TARGET_FILE:${CREXX_IMPORT_PROJECTOR}>")
    else()
        set(_command "${CMAKE_COMMAND}" -E copy_if_different)
    endif()
    set(${result} COMMAND ${_command} "${input}" "${output}" PARENT_SCOPE)
endfunction()

# Publish an exact set of compiler metadata inputs into a private directory.
# Consumers must still name the returned files in DEPENDS so Ninja can verify
# the generated-file relationship as well as the target-level ordering edge.
function(crexx_add_import_root TARGET_NAME)
    set(options)
    set(one_value_args DIRECTORY OUTPUT_VARIABLE COMMENT OBSOLETE)
    set(multi_value_args FILES DEPENDS)
    cmake_parse_arguments(
            CREXX_IMPORT
            "${options}"
            "${one_value_args}"
            "${multi_value_args}"
            ${ARGN})

    if(NOT CREXX_IMPORT_DIRECTORY)
        message(FATAL_ERROR
                "crexx_add_import_root(${TARGET_NAME}) requires DIRECTORY")
    endif()
    if(NOT CREXX_IMPORT_FILES)
        message(FATAL_ERROR
                "crexx_add_import_root(${TARGET_NAME}) requires FILES")
    endif()

    # The exit VM loads library by name from the same search root as
    # rxcexits. It executes those procedures during compilation. A projected
    # stub there would silently change syntax (notably ADDRESS CREXX).
    set(_runtime FALSE)
    foreach(_input IN LISTS CREXX_IMPORT_FILES)
        if(_input MATCHES "(^|/)rxcexits[.]rxbin$")
            set(_runtime TRUE)
        endif()
    endforeach()
    set(_outputs)
    set(_commands)
    set(_output_names)
    foreach(_input IN LISTS CREXX_IMPORT_FILES)
        get_filename_component(_name "${_input}" NAME)
        if(_name IN_LIST _output_names)
            message(FATAL_ERROR
                    "crexx_add_import_root(${TARGET_NAME}) has duplicate output ${_name}")
        endif()
        if(_runtime AND _name STREQUAL "library.rxbin")
            set(_stage COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${_input}" "${CREXX_IMPORT_DIRECTORY}/${_name}")
        else()
            crexx_import_command(_stage "${_input}" "${CREXX_IMPORT_DIRECTORY}/${_name}")
        endif()
        list(APPEND _commands ${_stage})
        if(CMAKE_GENERATOR MATCHES "Makefiles")
            # A missing projection needs its own recovery rule. Make orders
            # the refresh target first, without comparing its stamp to the
            # projected file or touching the other members of the root.
            add_custom_command(OUTPUT "${CREXX_IMPORT_DIRECTORY}/${_name}"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${CREXX_IMPORT_DIRECTORY}"
                ${_stage}
                DEPENDS ${TARGET_NAME}_refresh
                COMMENT "Staging deterministic compiler imports for ${TARGET_NAME} (missing ${_name})"
                VERBATIM)
        endif()
        list(APPEND _output_names "${_name}")
        list(APPEND _outputs "${CREXX_IMPORT_DIRECTORY}/${_name}")
    endforeach()

    set(_comment "Staging deterministic compiler imports for ${TARGET_NAME} ...")
    # A retired provider can shadow the declarations in this private root.
    # Only remove the named obsolete build output, never a directory sweep.
    if(CREXX_IMPORT_OBSOLETE)
        if(NOT CREXX_IMPORT_OBSOLETE MATCHES "^[A-Za-z0-9_-]+[.]rxbin$"
                OR CREXX_IMPORT_OBSOLETE IN_LIST _output_names)
            message(FATAL_ERROR "Invalid obsolete import for ${TARGET_NAME}")
        endif()
        set(_prune "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}-prune.cmake")
        file(GENERATE OUTPUT "${_prune}" CONTENT
            "file(REMOVE [==[${CREXX_IMPORT_DIRECTORY}/${CREXX_IMPORT_OBSOLETE}]==])\n")
        list(APPEND _commands COMMAND "${CMAKE_COMMAND}" -P "${_prune}")
    endif()
    if(CREXX_IMPORT_COMMENT)
        set(_comment "${CREXX_IMPORT_COMMENT}")
    endif()

    # CMake's Makefile generators touch secondary OUTPUTs when the primary
    # advances. Keep the freshness stamp separate so unchanged interfaces
    # retain their timestamps and do not recompile consumers.
    set(_rule_outputs ${_outputs})
    if(CMAKE_GENERATOR MATCHES "Makefiles")
        set(_stamp "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}-imports.stamp")
        set(_rule_outputs "${_stamp}")
        list(APPEND _commands COMMAND "${CMAKE_COMMAND}" -E touch "${_stamp}")
        add_custom_target(${TARGET_NAME}_refresh DEPENDS "${_stamp}")
    endif()
    add_custom_command(
            OUTPUT ${_rule_outputs}
            COMMAND ${CMAKE_COMMAND} -E make_directory
                    "${CREXX_IMPORT_DIRECTORY}"
            ${_commands}
            DEPENDS ${CREXX_IMPORT_PROJECTOR} ${CREXX_IMPORT_FILES} ${CREXX_IMPORT_DEPENDS}
            COMMENT "${_comment}"
            VERBATIM)
    add_custom_target(${TARGET_NAME} DEPENDS ${_outputs})

    if(CREXX_IMPORT_OUTPUT_VARIABLE)
        set(${CREXX_IMPORT_OUTPUT_VARIABLE} ${_outputs} PARENT_SCOPE)
    endif()
endfunction()

# Share each member projection between its declared direct consumers. The
# per-member directories prevent old, unrelated outputs shadowing symbols.
# Preserve explicit target ordering (including generated grammar owners).
function(crexx_member_imports prefix roots_var deps_var)
    set(_roots "${${roots_var}}")
    set(_dependencies)
    foreach(_input IN LISTS ${deps_var})
        if(TARGET "${_input}")
            list(APPEND _dependencies "${_input}")
            continue()
        endif()
        get_filename_component(_member "${_input}" NAME_WE)
        set(_owner "${prefix}_${_member}_interface")
        set(_path "${CMAKE_CURRENT_BINARY_DIR}/interfaces/${_member}")
        if(NOT TARGET "${_owner}")
            crexx_add_import_root("${_owner}" DIRECTORY "${_path}" FILES "${_input}")
        endif()
        list(APPEND _roots "${_path}")
        list(APPEND _dependencies "${_owner}" "${_path}/${_member}.rxbin")
    endforeach()
    set(${roots_var} "${_roots}" PARENT_SCOPE)
    set(${deps_var} "${_dependencies}" PARENT_SCOPE)
endfunction()
