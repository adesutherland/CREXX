cmake_minimum_required(VERSION 3.24)

if(CREXX_RXBIN_HOST AND CREXX_BOOTSTRAP_PRODUCERS)
    # Use the downloaded module stream for the first linker and seed imports.
    # The product library below is still rebuilt by the Rexx compiler.
    set(_unlinked "${CREXX_RXBIN_HOST}/bootstrap/bin/library-boot.rxbin")
    add_custom_target(library-unlinked DEPENDS "${_unlinked}")
    set_property(TARGET library-unlinked PROPERTY CREXX_SEED_INPUTS "${_unlinked}")
    crexx_add_tool_command(OUTPUT "${_stage_bin}/library.rxbin"
            COMMAND $<TARGET_FILE:rxlink> -i -o "${_stage_bin}/library" "${_unlinked}"
            DEPENDS rxlink "${_unlinked}" VERBATIM)
    add_custom_target(${_stage_prefix}library DEPENDS "${_stage_bin}/library.rxbin")
    return()
endif()

crexx_add_staged_subdirectory(rexx)
crexx_add_staged_subdirectory(rxas)
# add_subdirectory(native)

if(CREXX_BOOTSTRAP_PRODUCERS)
    # The first linker runs before the shared-pool library exists. Preserve the
    # public import basename but give its unlinked modules a private directory.
    set(_unlinked "${CMAKE_CURRENT_BINARY_DIR}/stage0/library.rxbin")
    crexx_add_tool_command(OUTPUT "${_unlinked}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/stage0"
            COMMAND "${CMAKE_COMMAND}" -E cat "${RXXFNSB_REXX_ARCHIVE}" "${RXXFNSB_RXAS_ARCHIVE}"
                    > "${_unlinked}.tmp-$<CONFIG>"
            COMMAND "${CMAKE_COMMAND}" "-DINPUT=${_unlinked}.tmp-$<CONFIG>" "-DOUTPUT=${_unlinked}"
                    -P "${CREXX_PUBLISH_SCRIPT}"
            DEPENDS ${_stage_prefix}library-rexx ${_stage_prefix}library-rxas "${RXXFNSB_REXX_ARCHIVE}" "${RXXFNSB_RXAS_ARCHIVE}"
                    "${CREXX_PUBLISH_SCRIPT}"
            VERBATIM)
    add_custom_target(library-unlinked DEPENDS "${_unlinked}")
    set_property(TARGET library-unlinked PROPERTY CREXX_SEED_INPUTS "${_unlinked}")
endif()

# Consolidate Rexx Library through the linker so the shared constant pool is
# converged before downstream consumers package it.
set(_library_control_file ${CMAKE_CURRENT_BINARY_DIR}/library_link_$<CONFIG>.ctl)
string(CONCAT _library_control_text
        "* Auto-generated control file for the consolidated cREXX library\n"
        "INPUT ${RXXFNSB_REXX_ARCHIVE}\n"
        "INPUT ${RXXFNSB_RXAS_ARCHIVE}\n")

foreach(_selector ${RXXFNSB_REXX_SELECTORS})
    string(APPEND _library_control_text "INCLUDE ${_selector}\n")
endforeach()
foreach(_selector ${RXXFNSB_RXAS_SELECTORS})
    string(APPEND _library_control_text "INCLUDE ${_selector}\n")
endforeach()

string(APPEND _library_control_text
        "PRESERVE INLINE\n"
        "$<$<NOT:$<CONFIG:Debug>>:STRIP SOURCE\n>"
        "OUTPUT ${_stage_bin}/library\n")

file(GENERATE OUTPUT ${_library_control_file} CONTENT "${_library_control_text}")

crexx_add_fixture_command(
        OUTPUT ${_stage_bin}/library.rxbin
        COMMAND $<TARGET_FILE:rxlink> -c ${_library_control_file}
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        DEPENDS rxlink ${_stage_prefix}library-rexx ${_stage_prefix}library-rxas "${RXXFNSB_REXX_ARCHIVE}" "${RXXFNSB_RXAS_ARCHIVE}" ${_library_control_file}
        COMMENT "cREXX Linked Library Image ..."
)

add_custom_target(${_stage_prefix}library ALL DEPENDS ${_stage_bin}/library.rxbin)
if(CREXX_BOOTSTRAP_PRODUCERS)
    return()
endif()
crexx_install_bytecode(library "${_stage_bin}/library.rxbin")

# Test fixtures still exercise the normal optimizing product tools.
add_subdirectory(tests_functional)
add_subdirectory(tests_performance)
