# Private macOS ARM64 alpha staging target.
if(NOT APPLE OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64" OR CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "The diagram alpha is built on macOS ARM64")
endif()
if(CMAKE_OSX_ARCHITECTURES AND NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    message(FATAL_ERROR "The diagram alpha requires an ARM64 build")
endif()

find_program(REXX_DIAGRAM_RSVG_CONVERT NAMES rsvg-convert REQUIRED)
pkg_get_variable(_graphviz_libdir libgvc libdir)
set(_graphviz_plugins "${_graphviz_libdir}/graphviz")
file(GLOB _graphviz_registries "${_graphviz_plugins}/config[0-9]*")
list(LENGTH _graphviz_registries _registry_count)
if(NOT _registry_count EQUAL 1)
    message(FATAL_ERROR "Expected one Graphviz plugin registry in ${_graphviz_plugins}")
endif()
list(GET _graphviz_registries 0 _graphviz_registry)

set(_alpha_cmake "${CMAKE_CURRENT_LIST_DIR}")
set(_alpha_sources "${CMAKE_CURRENT_SOURCE_DIR}/alpha")
set(_alpha_work "${CMAKE_CURRENT_BINARY_DIR}/alpha-work")
set(_alpha_bundle "${CMAKE_CURRENT_BINARY_DIR}/alpha-bundle")
set(_alpha_stem "${_alpha_work}/diagram_alpha")
set(_alpha_linked "${_alpha_work}/diagram_alpha-linked.rxbin")
set(_alpha_forged "${_alpha_work}/crexx-diagram-forged")
set(_alpha_link "${CMAKE_CURRENT_BINARY_DIR}/alpha-forge-link")
configure_file("${_alpha_cmake}/diagram-forge-link.sh.in" "${_alpha_link}" COPYONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

set(_alpha_forge "${REXX_DIAGRAM_TOOLS_DIR}/rxforge")
set(_alpha_rxlink "${REXX_DIAGRAM_TOOLS_DIR}/rxlink")
set(_alpha_forge_deps "${_alpha_forge}"
    "${REXX_DIAGRAM_TOOLS_DIR}/librxstdlib_forge.a" "${REXX_DIAGRAM_TOOLS_DIR}/librxvml.a")
if(_diagram_core_targets)
    set(_alpha_rxlink "$<TARGET_FILE:rxlink>")
    list(APPEND _alpha_forge_deps rxlink)
    if(NOT TARGET rxstdlib_forge)
        message(FATAL_ERROR "The diagram alpha requires the RXForge backend (CREXX_ENABLE_JIT=ON)")
    endif()
    list(APPEND _alpha_forge_deps rxforge rxvm_jit_orc rxstdlib_forge rxvml)
else()
    foreach(_input IN LISTS _alpha_forge_deps)
        if(NOT EXISTS "${_input}")
            message(FATAL_ERROR "Missing RXForge SDK input ${_input}")
        endif()
    endforeach()
endif()
set(_alpha_modules)
foreach(_module diagram_grammar diagram_syntax diagram_strategy
        diagram_v2_grammar diagram_v2_schema diagram_v2_syntax diagram_model)
    list(APPEND _alpha_modules "${_diagram_imports}/${_module}.rxbin")
endforeach()
foreach(_module diagram_proofs diagram_views diagram_settings diagram_evidence diagram_assess)
    set(_image "${_diagram_imports}/${_module}")
    add_custom_command(OUTPUT "${_image}.rxbin" BYPRODUCTS "${_image}.rxas"
        COMMAND "${_diagram_rxc}" --no-exe-import -i "${_diagram_imports}" -o "${_image}"
            "${_alpha_sources}/${_module}.crexx"
        COMMAND "${_diagram_rxas}" -o "${_image}" "${_image}"
        DEPENDS "${_alpha_sources}/${_module}.crexx" "${_diagram_rxc}" "${_diagram_rxas}"
            "${_diagram_imports}/diagram_model.rxbin" rexx_diagram_install_artifacts
        COMMENT "Building ${_module}" VERBATIM)
    list(APPEND _alpha_modules "${_image}.rxbin")
endforeach()
include("${_alpha_cmake}/DiagramPalette.cmake")
set(_alpha_stdlib)
foreach(_module library classlib rxfnsl)
    list(APPEND _alpha_stdlib "${REXX_DIAGRAM_TOOLS_DIR}/${_module}.rxbin")
endforeach()

# RXForge selects and force-loads the static RXPA archives. The linker adapter
# supplies the provider's C++ driver and external link inputs.
set(_alpha_link_inputs "${REXX_DIAGRAM_AVOID_LIBRARY}" "${REXX_DIAGRAM_VPSC_LIBRARY}" ${GVC_LINK_LIBRARIES})
add_custom_command(OUTPUT "${_alpha_forged}"
    BYPRODUCTS "${_alpha_stem}.rxas" "${_alpha_stem}.rxbin" "${_alpha_linked}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_alpha_work}"
    COMMAND "${_diagram_rxc}" --no-exe-import -i "${_diagram_imports}" -o "${_alpha_stem}"
        "${_alpha_sources}/diagram_alpha.crexx"
    COMMAND "${_diagram_rxas}" -o "${_alpha_stem}" "${_alpha_stem}"
    COMMAND "${_alpha_rxlink}" -r diagram_alpha -o "${_alpha_linked}"
        "${_alpha_stem}.rxbin" ${_alpha_modules} ${_alpha_stdlib}
    COMMAND ${CMAKE_COMMAND} -E env --unset=CREXX_PROVIDER_PATH
        "REXX_DIAGRAM_FORGE_CXX=${CMAKE_CXX_COMPILER}" "REXX_DIAGRAM_FORGE_LIBRARIES=${_alpha_link_inputs}"
        "${_alpha_forge}" -O1 --cc "${_alpha_link}" --provider-path "${CMAKE_CURRENT_BINARY_DIR}/providers"
        -l "${_diagram_imports}" -o "${_alpha_forged}" "${_alpha_linked}"
    DEPENDS "${_alpha_sources}/diagram_alpha.crexx" "${_alpha_link}" "${_diagram_rxc}" "${_diagram_rxas}" "${_alpha_rxlink}"
        ${_alpha_forge_deps} ${_alpha_modules} ${_alpha_stdlib} ${_alpha_link_inputs}
        diagram_provider diagram_provider_static rexx_diagram_install_artifacts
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
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_runtime.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_evidence.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_assess.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_clinic.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_tables.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_data.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_palette.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_review.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_strategy_proof.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_forge_shop.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_booking_model.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_booking_views.sh" "${_alpha_bundle}"
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_graph_proofs.sh"
        "${_alpha_bundle}/bin/crexx-diagram" "${_alpha_bundle}/Graph-proofs" "${_alpha_bundle}/Booking"
    DEPENDS rexx_diagram_alpha
    COMMENT "Checking the installed diagram starters, review guidance and graph proofs" VERBATIM)
