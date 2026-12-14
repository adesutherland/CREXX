# Link the installed Rexx readers and their transitive imports into the alpha.
foreach(_module diagram_shapes diagram_chart diagram_text diagram_sequence
        diagram_behavior_shapes diagram_lanes diagram_uml_behavior diagram_uml_structure
        diagram_c4 diagram_org diagram_gantt diagram_archimate diagram_v2_conversion)
    list(APPEND _alpha_modules "${_diagram_imports}/${_module}.rxbin")
endforeach()

# Keep the registered shapes identical in the worked examples and the command.
foreach(_module uml_objects service_shapes diagram_replay)
    set(_shape_source "${CMAKE_CURRENT_SOURCE_DIR}/examples/rexx/${_module}.crexx")
    set(_shape_image "${_diagram_imports}/${_module}")
    add_custom_command(OUTPUT "${_shape_image}.rxbin" BYPRODUCTS "${_shape_image}.rxas"
        COMMAND "${_diagram_rxc}" --no-exe-import -i "${_diagram_imports}" -o "${_shape_image}" "${_shape_source}"
        COMMAND "${_diagram_rxas}" -o "${_shape_image}" "${_shape_image}"
        DEPENDS "${_shape_source}" "${_diagram_rxc}" "${_diagram_rxas}"
            "${_diagram_imports}/diagram_shapes.rxbin" rexx_diagram_install_artifacts
        COMMENT "Building the ${_module} application module" VERBATIM)
    list(APPEND _alpha_modules "${_shape_image}.rxbin")
endforeach()

set(_palette_image "${_diagram_imports}/diagram_palette")
add_custom_command(OUTPUT "${_palette_image}.rxbin" BYPRODUCTS "${_palette_image}.rxas"
    COMMAND "${_diagram_rxc}" --no-exe-import -i "${_diagram_imports}" -o "${_palette_image}"
        "${_alpha_sources}/diagram_palette.crexx"
    COMMAND "${_diagram_rxas}" -o "${_palette_image}" "${_palette_image}"
    DEPENDS "${_alpha_sources}/diagram_palette.crexx" "${_diagram_rxc}" "${_diagram_rxas}"
        ${_alpha_modules} rexx_diagram_install_artifacts
    COMMENT "Building the portable notation palette" VERBATIM)
list(APPEND _alpha_modules "${_palette_image}.rxbin")
