# Only native packaging is specific to RXForge. The program is linked once in DiagramApp.
if(NOT APPLE OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64" OR CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "The diagram alpha is built on macOS ARM64")
endif()
if(CMAKE_OSX_ARCHITECTURES AND NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    message(FATAL_ERROR "The diagram alpha requires an ARM64 build")
endif()

pkg_get_variable(_graphviz_libdir libgvc libdir)
set(_graphviz_plugins "${_graphviz_libdir}/graphviz")
file(GLOB _graphviz_registries "${_graphviz_plugins}/config[0-9]*")
list(LENGTH _graphviz_registries _registry_count)
if(NOT _registry_count EQUAL 1)
    message(FATAL_ERROR "Expected one Graphviz plugin registry in ${_graphviz_plugins}")
endif()
list(GET _graphviz_registries 0 _graphviz_registry)

set(_alpha_bundle "${CMAKE_CURRENT_BINARY_DIR}/alpha-bundle")
set(_alpha_forged "${_alpha_work}/crexx-diagram-forged")
set(_alpha_link "${CMAKE_CURRENT_BINARY_DIR}/alpha-forge-link")
configure_file("${_alpha_cmake}/diagram-forge-link.sh.in" "${_alpha_link}" COPYONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

set(_alpha_forge "${REXX_DIAGRAM_TOOLS_DIR}/rxforge")
set(_alpha_forge_deps "${_alpha_forge}"
    "${REXX_DIAGRAM_TOOLS_DIR}/librxstdlib_forge.a" "${REXX_DIAGRAM_TOOLS_DIR}/librxvml.a")
if(_diagram_core_targets)
    list(APPEND _alpha_forge_deps rxlink)
    if(NOT TARGET rxstdlib_forge)
        message(FATAL_ERROR "The diagram alpha requires the RXForge backend (CREXX_ENABLE_JIT=ON)")
    endif()
    list(APPEND _alpha_forge_deps rxforge rxvm_jit_orc rxstdlib_forge rxvml fs_static _hash_static)
else()
    # The linked application needs filesystem access and SHA-256 for revisions.
    # A dynamic plugin cannot satisfy the final native link on a clean SDK.
    list(APPEND _alpha_forge_deps "${REXX_DIAGRAM_TOOLS_DIR}/rxfs_static.a" "${REXX_DIAGRAM_TOOLS_DIR}/rx_hash_static.a")
    foreach(_input IN LISTS _alpha_forge_deps)
        if(NOT EXISTS "${_input}")
            message(FATAL_ERROR "Missing RXForge SDK input ${_input}")
        endif()
    endforeach()
endif()

# RXForge selects and force-loads the static RXPA archives. The linker adapter
# supplies the provider's C++ driver and external link inputs.
set(_alpha_link_inputs "${REXX_DIAGRAM_AVOID_LIBRARY}" "${REXX_DIAGRAM_VPSC_LIBRARY}" ${GVC_LINK_LIBRARIES} ${PANGOCAIRO_LINK_LIBRARIES} ${RSVG_LINK_LIBRARIES})
add_custom_command(OUTPUT "${_alpha_forged}"
    COMMAND ${CMAKE_COMMAND} -E env --unset=CREXX_PROVIDER_PATH
        "REXX_DIAGRAM_FORGE_CXX=${CMAKE_CXX_COMPILER}" "REXX_DIAGRAM_FORGE_LIBRARIES=${_alpha_link_inputs}"
        "${_alpha_forge}" -O1 --cc "${_alpha_link}" --provider-path "${CMAKE_CURRENT_BINARY_DIR}/providers"
        -l "${_diagram_imports}" -o "${_alpha_forged}" "${_alpha_linked}"
    DEPENDS "${_alpha_linked}" "${_alpha_link}" ${_alpha_forge_deps} ${_alpha_link_inputs} diagram_provider_static
    COMMENT "Forging the diagram CLI and Level L model for macOS ARM64" VERBATIM)

# Stage from a fresh, owned tree on each packaging invocation so a changed
# runtime dylib closure cannot leave stale libraries in the bundle.
add_custom_target(rexx_diagram_alpha
    COMMAND ${CMAKE_COMMAND} "-DBUNDLE=${_alpha_bundle}" "-DCLI=${_alpha_sources}/crexx-diagram"
        "-DFORGED=${_alpha_forged}" "-DRSVG=${REXX_DIAGRAM_RSVG_CONVERT}"
        "-DGRAPHVIZ_REGISTRY=${_graphviz_registry}"
        "-DADAPTAGRAMS=${REXX_DIAGRAM_AVOID_INCLUDE_DIR}" "-DREPOSITORY=${_diagram_repository}"
        "-DEXAMPLES=${CMAKE_CURRENT_SOURCE_DIR}/examples" "-DFONTS=${_alpha_cmake}/diagram-alpha-fonts.conf"
        -P "${_alpha_cmake}/StageDiagramAlpha.cmake"
    DEPENDS "${_alpha_forged}"
    COMMENT "Staging the relocatable diagram alpha in ${_alpha_bundle}" VERBATIM)

add_custom_target(rexx_diagram_alpha_check
    COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_bundle.sh" "${_alpha_bundle}"
    DEPENDS rexx_diagram_alpha
    COMMENT "Checking the installed diagram starters, review guidance and graph proofs" VERBATIM)
