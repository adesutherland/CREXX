# The build-tree and standalone commands share one set of application modules,
# one link, one launcher and one set of assets. Only their execution engine differs.
set(_alpha_cmake "${CMAKE_CURRENT_LIST_DIR}")
set(_alpha_sources "${CMAKE_CURRENT_SOURCE_DIR}/alpha")
set(_alpha_work "${CMAKE_CURRENT_BINARY_DIR}/alpha-work")
set(_alpha_stem "${_alpha_work}/diagram_alpha")
set(_alpha_linked "${_alpha_work}/diagram_alpha-linked.rxbin")
set(_alpha_rxlink "${REXX_DIAGRAM_TOOLS_DIR}/rxlink")
if(_diagram_core_targets)
    set(_alpha_rxlink "$<TARGET_FILE:rxlink>")
endif()
set(_alpha_modules)
foreach(_module diagram_grammar diagram_syntax diagram_strategy diagram_drawing
        diagram_v2_grammar diagram_v2_schema diagram_v2_syntax diagram_model)
    list(APPEND _alpha_modules "${_diagram_imports}/${_module}.rxbin")
endforeach()
set(_diagram_hash "${REXX_DIAGRAM_TOOLS_DIR}/contracts/rx_hash.rxbin")
set(_diagram_hash_plugin "${REXX_DIAGRAM_TOOLS_DIR}/providers/rx_hash.rxplugin")
set(_hash_inputs "${_diagram_hash}" "${_diagram_hash_plugin}")
if(_diagram_core_targets)
    list(APPEND _hash_inputs _hash)
endif()
add_custom_command(OUTPUT "${_diagram_imports}/rx_hash.rxbin" "${_diagram_imports}/rx_hash.rxplugin"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_diagram_imports}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_diagram_hash}" "${_diagram_hash_plugin}" "${_diagram_imports}"
    DEPENDS ${_hash_inputs} VERBATIM)
foreach(_module diagram_proofs diagram_views diagram_settings diagram_evidence diagram_export
        diagram_ownership diagram_composition diagram_publication diagram_style diagram_assurance diagram_assess
        diagram_guide diagram_snapshot diagram_board diagram_exchange diagram_gallery diagram_improve diagram_vsdx
        diagram_branch diagram_scorecard)
    set(_image "${_diagram_imports}/${_module}")
    set(_module_dependencies)
    if(_module STREQUAL diagram_assess)
        list(APPEND _module_dependencies "${_drawing_stem}.rxbin" "${_diagram_imports}/diagram_ownership.rxbin"
            "${_diagram_imports}/diagram_composition.rxbin" "${_diagram_imports}/diagram_publication.rxbin"
            "${_diagram_imports}/diagram_style.rxbin" "${_diagram_imports}/diagram_assurance.rxbin")
    elseif(_module STREQUAL diagram_publication)
        list(APPEND _module_dependencies "${_diagram_imports}/diagram_export.rxbin")
    elseif(_module STREQUAL diagram_scorecard)
        list(APPEND _module_dependencies "${_diagram_imports}/diagram_ownership.rxbin" "${_diagram_imports}/diagram_style.rxbin")
    elseif(_module STREQUAL diagram_board)
        list(APPEND _module_dependencies "${_diagram_imports}/rx_hash.rxbin" "${_diagram_imports}/rx_hash.rxplugin")
    elseif(_module STREQUAL diagram_exchange)
        list(APPEND _module_dependencies "${_diagram_imports}/diagram_board.rxbin")
    elseif(_module STREQUAL diagram_improve)
        list(APPEND _module_dependencies "${_diagram_imports}/diagram_snapshot.rxbin")
    elseif(_module STREQUAL diagram_branch)
        list(APPEND _module_dependencies "${_diagram_imports}/diagram_replay.rxbin")
    endif()
    add_custom_command(OUTPUT "${_image}.rxbin" BYPRODUCTS "${_image}.rxas"
        COMMAND "${_diagram_rxc}" --no-exe-import -i "${_diagram_imports}" -o "${_image}"
            "${_alpha_sources}/${_module}.crexx"
        COMMAND "${_diagram_rxas}" -o "${_image}" "${_image}"
        DEPENDS "${_alpha_sources}/${_module}.crexx" "${_diagram_rxc}" "${_diagram_rxas}"
            "${_diagram_imports}/diagram_model.rxbin" rexx_diagram_install_artifacts ${_module_dependencies}
        COMMENT "Building ${_module}" VERBATIM)
    list(APPEND _alpha_modules "${_image}.rxbin")
endforeach()
include("${_alpha_cmake}/DiagramPalette.cmake")
set(_alpha_stdlib)
foreach(_module library classlib rxfnsl)
    list(APPEND _alpha_stdlib "${REXX_DIAGRAM_TOOLS_DIR}/${_module}.rxbin")
endforeach()

add_custom_command(OUTPUT "${_alpha_linked}"
    BYPRODUCTS "${_alpha_stem}.rxas" "${_alpha_stem}.rxbin"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_alpha_work}"
    COMMAND "${_diagram_rxc}" --no-exe-import -i "${_diagram_imports}" -o "${_alpha_stem}"
        "${_alpha_sources}/diagram_alpha.crexx"
    COMMAND "${_diagram_rxas}" -o "${_alpha_stem}" "${_alpha_stem}"
    COMMAND "${_alpha_rxlink}" -r diagram_alpha -o "${_alpha_linked}"
        "${_alpha_stem}.rxbin" ${_alpha_modules} ${_alpha_stdlib}
    DEPENDS "${_alpha_sources}/diagram_alpha.crexx" "${_diagram_rxc}" "${_diagram_rxas}" "${_alpha_rxlink}"
        ${_alpha_modules} ${_alpha_stdlib} diagram_provider rexx_diagram_install_artifacts
    COMMENT "Linking the cREXX diagram application for RXVM and RXForge" VERBATIM)

set(_vm_bundle "${CMAKE_CURRENT_BINARY_DIR}/rxvm-bundle")
set(_vm_binary "${REXX_DIAGRAM_TOOLS_DIR}/rxvm${CMAKE_EXECUTABLE_SUFFIX}")
if(_diagram_core_targets)
    set(_vm_binary "$<TARGET_FILE:rxvm>")
endif()
find_program(REXX_DIAGRAM_RSVG_CONVERT NAMES rsvg-convert)
if(REXX_DIAGRAM_BUILD_ALPHA)
    if(NOT REXX_DIAGRAM_RSVG_CONVERT)
        message(FATAL_ERROR "The standalone application needs rsvg-convert")
    endif()
    include("${_alpha_cmake}/DiagramAlpha.cmake")
endif()
add_custom_target(rexx_diagram_tools
    COMMAND ${CMAKE_COMMAND} "-DBUNDLE=${_vm_bundle}" "-DCLI=${_alpha_sources}/crexx-diagram"
        "-DRXVM=${_vm_binary}" "-DIMAGE=${_alpha_linked}" "-DPROVIDER=$<TARGET_FILE:diagram_provider>"
        "-DRSVG=${REXX_DIAGRAM_RSVG_CONVERT}" "-DREPOSITORY=${_diagram_repository}"
        "-DEXAMPLES=${CMAKE_CURRENT_SOURCE_DIR}/examples" "-DFONTS=${_alpha_cmake}/diagram-alpha-fonts.conf"
        -P "${_alpha_cmake}/StageDiagramVM.cmake"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/bin"
    COMMAND ${CMAKE_COMMAND} -E create_symlink "../rxvm-bundle/bin/crexx-diagram"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
    DEPENDS "${_alpha_linked}" ${_diagram_consumer_targets}
    COMMENT "Preparing the RXVM diagram command" VERBATIM)
if(APPLE)
    # The generator is a separate test program, never a product dependency.
    set(_matrix_stem "${CMAKE_CURRENT_BINARY_DIR}/inspection_matrix")
    set(_matrix_image "${_matrix_stem}-linked.rxbin")
    set(_matrix_source "${CMAKE_CURRENT_SOURCE_DIR}/tests/inspection_matrix.crexx")
    add_custom_command(OUTPUT "${_matrix_image}"
        BYPRODUCTS "${_matrix_stem}.rxas" "${_matrix_stem}.rxbin"
        COMMAND "${_diagram_rxc}" --no-exe-import -i "${REXX_DIAGRAM_TOOLS_DIR}" -o "${_matrix_stem}" "${_matrix_source}"
        COMMAND "${_diagram_rxas}" -o "${_matrix_stem}" "${_matrix_stem}"
        COMMAND "${_alpha_rxlink}" -r inspection_matrix -o "${_matrix_image}" "${_matrix_stem}.rxbin" ${_alpha_stdlib}
        DEPENDS "${_matrix_source}" "${_diagram_rxc}" "${_diagram_rxas}" "${_alpha_rxlink}" ${_alpha_stdlib}
        VERBATIM)
    add_custom_target(rexx_diagram_matrix
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_inspection_matrix.sh"
            "${_vm_bundle}/bin/crexx-diagram" "${_vm_binary}" "${_matrix_image}" deep "${CMAKE_COMMAND}"
        DEPENDS rexx_diagram_tools "${_matrix_image}" VERBATIM)
    add_custom_target(rexx_diagram_inspector_palette
        COMMAND ${CMAKE_COMMAND} "-DCLI=${_vm_bundle}/bin/crexx-diagram"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_inspector_palette.cmake"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_solution
        COMMAND ${CMAKE_COMMAND} "-DCLI=${_vm_bundle}/bin/crexx-diagram"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_solution.cmake"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_review
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_catalogue.sh" "${_vm_bundle}"
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_parcel_trials.sh"
            "${_vm_bundle}/bin/crexx-diagram" "${CMAKE_CURRENT_BINARY_DIR}/slice/parcel/ports.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/parcel-ledger-task.json"
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_gallery.sh"
            "${_vm_bundle}/bin/crexx-diagram" "${CMAKE_CURRENT_SOURCE_DIR}/examples"
        DEPENDS rexx_diagram_tools rexx_diagram_parcel rexx_diagram_solution
            rexx_diagram_matrix rexx_diagram_inspector_palette VERBATIM)
    add_custom_target(rexx_diagram_vm_check
        COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_alpha_bundle.sh" "${_vm_bundle}"
        DEPENDS rexx_diagram_tools VERBATIM)
    if(BUILD_TESTING)
        add_test(NAME rexx_diagram_matrix
            COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --target rexx_diagram_matrix)
        set_tests_properties(rexx_diagram_matrix PROPERTIES TIMEOUT 900 LABELS "diagram;component"
            RESOURCE_LOCK diagram_slice_files)
        add_test(NAME rexx_diagram_inspector_palette
            COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --target rexx_diagram_inspector_palette)
        set_tests_properties(rexx_diagram_inspector_palette PROPERTIES TIMEOUT 1200 LABELS "diagram;component"
            RESOURCE_LOCK diagram_slice_files)
        add_test(NAME rexx_diagram_app
            COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --target rexx_diagram_vm_check)
        set_tests_properties(rexx_diagram_app PROPERTIES TIMEOUT 900 LABELS "diagram;component"
            RESOURCE_LOCK diagram_slice_files)
    endif()
    if(REXX_DIAGRAM_BUILD_ALPHA)
        add_custom_target(rexx_diagram_parity
            COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_inspection_matrix.sh"
                "${_alpha_bundle}/bin/crexx-diagram" "${_vm_binary}" "${_matrix_image}" deep "${CMAKE_COMMAND}"
            COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_command_parity.sh"
                "${_vm_bundle}" "${_alpha_bundle}"
            DEPENDS rexx_diagram_tools rexx_diagram_alpha "${_matrix_image}" VERBATIM)
        if(BUILD_TESTING)
            add_test(NAME rexx_diagram_parity
                COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --target rexx_diagram_parity)
            set_tests_properties(rexx_diagram_parity PROPERTIES TIMEOUT 900 LABELS "diagram;component"
                RESOURCE_LOCK diagram_slice_files)
        endif()
    endif()
endif()
