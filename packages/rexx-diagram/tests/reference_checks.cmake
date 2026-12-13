# Historical oracles are opt-in and run after the normal cREXX consumers.
if(MODE STREQUAL "tools")
    prepare_program(diagram_v2_tool "${SOURCE_ROOT}/examples/rexx/diagram_v2_tool.crexx" ${diagram_source_libraries})
    prepare_program(diagram_model_cli "${SOURCE_ROOT}/examples/rexx/diagram_model_cli.crexx" "${diagram_model}" ${diagram_source_libraries})
    compile_module(examples/rexx/uml_objects)
    compile_module(examples/rexx/service_shapes)
    configure_file("${APP_IMAGE}" "${OUTPUT_ROOT}/diagram_alpha-linked.rxbin" COPYONLY)
    prepare_program(diagram_replay "${SOURCE_ROOT}/examples/rexx/diagram_replay.crexx")
    consumer(reading_profiles "${SOURCE_ROOT}/examples/rexx/reading_profiles.crexx"
        "${OUTPUT_ROOT}/profiles" RXDIAGRAM_READING_PROFILES_OK)
endif()
if(MODE STREQUAL "tools")
    prepare_program(uml_structure "${SOURCE_ROOT}/examples/rexx/uml_structure.crexx"
        ${diagram_source_libraries} "${diagram_uml_structure}")
    prepare_program(uml_behavior "${SOURCE_ROOT}/examples/rexx/uml_behavior.crexx"
        ${diagram_source_libraries} "${diagram_behavior_shapes}" "${diagram_lanes}" "${diagram_uml_behavior}")
    prepare_program(business "${SOURCE_ROOT}/examples/rexx/business.crexx" ${diagram_source_libraries}
        "${diagram_org}" "${diagram_gantt}" "${diagram_strategy}" "${diagram_archimate}" "${diagram_business}")
    prepare_program(chart "${SOURCE_ROOT}/examples/rexx/chart.crexx" ${diagram_source_libraries})
    prepare_program(c4 "${SOURCE_ROOT}/examples/rexx/c4.crexx" ${diagram_source_libraries} "${diagram_c4}")
    prepare_program(object_example "${SOURCE_ROOT}/examples/rexx/object_example.crexx"
        ${diagram_source_libraries} "${uml_objects}")
    prepare_program(sequence_example "${SOURCE_ROOT}/examples/rexx/sequence_example.crexx"
        ${diagram_source_libraries} "${diagram_sequence}")
    prepare_program(service_authoring "${SOURCE_ROOT}/examples/rexx/service_authoring.crexx"
        ${diagram_source_libraries} "${service_shapes}")
    prepare_program(diagram_check "${SOURCE_ROOT}/examples/rexx/diagram_check.crexx" ${diagram_source_libraries})
endif()
if(MODE STREQUAL "business")
    get_filename_component(component_build "${OUTPUT_ROOT}" DIRECTORY)
    set(tool "${component_build}/bin/diagram-reference")
    set(gallery "${OUTPUT_ROOT}/business")
    prepare_program(strategy_extension "${SOURCE_ROOT}/tests/strategy_extension.crexx"
        ${diagram_source_libraries} "${diagram_strategy}")
    run("Rexx-defined strategy template" "${CMAKE_COMMAND}" -E env "CREXX_PROVIDER_PATH=${provider_directory}"
        "${TOOLS}/rxvm" "${OUTPUT_ROOT}/strategy_extension-linked" -a "${SOURCE_ROOT}/tests/strategy-extension.diagram")
    if(NOT last_output MATCHES "RXDIAGRAM_STRATEGY_EXTENSION_OK")
        message(FATAL_ERROR "Rexx strategy extension did not finish")
    endif()
    foreach(check swimlanes org_gantt strategy_archimate)
        run("Business diagram ${check}" "${PYTHON}" "${SOURCE_ROOT}/tests/check_${check}.py"
            "${tool}" "${SOURCE_ROOT}" "${OUTPUT_ROOT}")
    endforeach()
    run("Business gallery" "${PYTHON}" "${SOURCE_ROOT}/examples/business_gallery.py"
        "${tool}" "${SOURCE_ROOT}/examples" "${gallery}")
    run("Reporting branch recognition" "${PYTHON}" "${SOURCE_ROOT}/tests/check_reporting_score.py")
    run("ArchiMate symbol recognition" "${PYTHON}" "${SOURCE_ROOT}/tests/check_symbol_score.py"
        "${gallery}/archimate-library" "${gallery}/archimate-application")
endif()
if(MODE STREQUAL "uml_suite")
    set(suite_dir "${OUTPUT_ROOT}/uml-suite")
    get_filename_component(component_build "${OUTPUT_ROOT}" DIRECTORY)
    set(suite_command "${CMAKE_COMMAND}" -E env "CREXX_PROVIDER_PATH=${provider_directory}"
        "DIAGRAM_RXVM=${TOOLS}/rxvm" "DIAGRAM_UML_IMAGE_DIR=${OUTPUT_ROOT}" "${PYTHON}")
    run("UML gallery" ${suite_command} "${SOURCE_ROOT}/examples/uml_gallery.py" "${SOURCE_ROOT}/examples/uml" "${suite_dir}")
    run("UML structure" ${suite_command} "${SOURCE_ROOT}/tests/check_uml_structure.py" "${TOOLS}/rxvm"
        "${OUTPUT_ROOT}/uml_structure-linked.rxbin" "${SOURCE_ROOT}/examples/uml" "${suite_dir}")
    run("UML behavior" ${suite_command} "${SOURCE_ROOT}/tests/check_uml_behavior.py" "${SOURCE_ROOT}"
        "${TOOLS}/rxvm" "${OUTPUT_ROOT}/uml_behavior-linked.rxbin" "${suite_dir}")
    run("Diagram syntax" ${suite_command} "${SOURCE_ROOT}/tests/check_dsl_syntax.py" "${TOOLS}/rxvm" "${OUTPUT_ROOT}"
        "${component_build}/bin/diagram-reference")
    run("UML purpose and catalogue" ${suite_command} "${SOURCE_ROOT}/tests/check_uml_suite.py" "${suite_dir}")
endif()
if(MODE MATCHES "^(all|parcel|review)$")
    run("Parcel iteration gallery" "${PYTHON}" "${SOURCE_ROOT}/examples/parcel_gallery.py" "${parcel_dir}")
    run("Parcel iteration checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_parcel.py" "${parcel_dir}")
endif()
if(MODE STREQUAL "review")
    set(uml_dir "${OUTPUT_ROOT}/uml")
    file(MAKE_DIRECTORY "${uml_dir}")
    configure_file("${SOURCE_ROOT}/examples/service.sequence" "${uml_dir}/service.sequence" COPYONLY)
    consumer(sequence_example "${SOURCE_ROOT}/examples/rexx/sequence_example.crexx" "${uml_dir}"
        RXDIAGRAM_SEQUENCE_OK ${diagram_source_libraries} "${diagram_sequence}")
    get_filename_component(component_build "${OUTPUT_ROOT}" DIRECTORY)
    run("Diagram authoring and review guide" "${PYTHON}" "${SOURCE_ROOT}/tests/check_guide.py"
        "${component_build}/bin/diagram-reference")
    run("Box alignment, size and spacing evidence" "${PYTHON}" "${SOURCE_ROOT}/tests/check_layout_aesthetics.py")
    run("Inferred outer-edge alignment" "${PYTHON}" "${SOURCE_ROOT}/tests/check_margin_alignment.py")
    run("Reviewer-declared polish guides" "${PYTHON}" "${SOURCE_ROOT}/tests/check_polish_guides.py")
    run("Relationship-supported alignment warnings" "${PYTHON}" "${SOURCE_ROOT}/tests/check_alignment_warnings.py")
    run("Interface arrival edit candidates" "${PYTHON}" "${SOURCE_ROOT}/tests/check_arrival_aesthetics.py")
    run("Caption association evidence" "${PYTHON}" "${SOURCE_ROOT}/tests/check_caption_association.py")
    run("Typography and palette evidence" "${PYTHON}" "${SOURCE_ROOT}/tests/check_style_aesthetics.py")
    run("Whole-diagram inspection" "${PYTHON}" "${SOURCE_ROOT}/tests/check_scan.py" "${OUTPUT_ROOT}")
    run("Display-size graph and sequence readings" "${PYTHON}" "${SOURCE_ROOT}/tests/check_reading.py"
        "${parcel_dir}" "${uml_dir}" "${OUTPUT_ROOT}/profiles")
    run("Display-size reporting and symbol readings" "${PYTHON}" "${SOURCE_ROOT}/tests/check_notation_reading.py"
        "${component_build}/bin/diagram-reference" "${SOURCE_ROOT}/examples/business")
    run("Display-size UML triangle readings" "${PYTHON}" "${SOURCE_ROOT}/tests/check_component_reading.py"
        "${component_build}/bin/diagram-reference" "${SOURCE_ROOT}/examples/kubernetes/overview-before.diagram"
        "${SOURCE_ROOT}/examples/uml/class.uml")
    run("Reversible diagram edits" "${CMAKE_COMMAND}" -E env "CREXX_PROVIDER_PATH=${provider_directory}"
        "${PYTHON}" "${SOURCE_ROOT}/tests/check_edits.py" "${parcel_dir}/ports.json"
        "${TOOLS}/rxvm" "${OUTPUT_ROOT}/diagram_replay-linked.rxbin")
    run("Reading task and candidate selection" "${PYTHON}" "${SOURCE_ROOT}/tests/check_improvement.py"
        "${component_build}/bin/diagram-reference" "${SOURCE_ROOT}/examples" "${OUTPUT_ROOT}")
endif()
if(MODE MATCHES "^(all|compare|authoring)$")
    run("Service authoring gallery" "${PYTHON}" "${SOURCE_ROOT}/examples/authoring_gallery.py" "${authoring_dir}")
endif()
if(MODE STREQUAL "all")
    run("UML output checks" "${CMAKE_COMMAND}" -E env "CREXX_PROVIDER_PATH=${provider_directory}"
        "${PYTHON}" "${SOURCE_ROOT}/tests/check_uml.py" "${uml_dir}" "${TOOLS}/rxvm"
        "${OUTPUT_ROOT}/sequence_example-linked")
    run("geometry/output checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_geometry.py" "${OUTPUT_ROOT}/checks")
    if(NOT last_output MATCHES "RXDIAGRAM_GEOMETRY_OK")
        message(FATAL_ERROR "Geometry checker did not report completion")
    endif()
    run("node port checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_node_ports.py" "${OUTPUT_ROOT}/positioning")
    run("Rexx authoring geometry checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_authoring.py" "${authoring_dir}")
    prepare_program(diagram_check "${SOURCE_ROOT}/examples/rexx/diagram_check.crexx" ${diagram_source_libraries})
    prepare_program(diagram_replay "${SOURCE_ROOT}/examples/rexx/diagram_replay.crexx")
    get_filename_component(component_build "${OUTPUT_ROOT}" DIRECTORY)
    run("Connector corridors at publication scale" "${PYTHON}" "${SOURCE_ROOT}/tests/check_graph_connectors.py")
    run("Editable connector groups and ports" "${PYTHON}" "${SOURCE_ROOT}/tests/check_graph_connector_authoring.py"
        "${component_build}/bin/diagram-reference")
endif()
if(MODE STREQUAL "all" OR MODE STREQUAL "compare")
    run("refinement comparison gallery" "${PYTHON}" "${SOURCE_ROOT}/examples/refinement_gallery.py"
        "${OUTPUT_ROOT}/compare")
    run("soft preference gallery" "${PYTHON}" "${SOURCE_ROOT}/examples/preference_gallery.py"
        "${OUTPUT_ROOT}/compare")
    run("container movement comparison" "${PYTHON}" "${SOURCE_ROOT}/examples/container_gallery.py"
        "${OUTPUT_ROOT}/compare")
    run("visual edit comparison" "${PYTHON}" "${SOURCE_ROOT}/examples/visual_edit_gallery.py"
        "${OUTPUT_ROOT}/compare")
    set(compare_dir "${OUTPUT_ROOT}/compare")
    run("Database connector inspection" "${PYTHON}" "${SOURCE_ROOT}/examples/inspect_comparison.py"
        "${compare_dir}/spacing-db-compact.svg" "${compare_dir}/spacing-db-adaptive.svg"
        --target db --labels Compact Adaptive --output "${compare_dir}/database-inspection.svg")
    run("Service scorecard" "${PYTHON}" "${SOURCE_ROOT}/examples/service_scorecard.py"
        "${compare_dir}" "${authoring_dir}" "${score_dir}")
    if(MODE STREQUAL "all")
        run("frame port geometry checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_frame_ports.py"
            "${OUTPUT_ROOT}/positioning")
        run("visual edit geometry checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_visual_edits.py"
            "${OUTPUT_ROOT}/compare")
        if(NOT last_output MATCHES "RXDIAGRAM_VISUAL_EDITS_OK")
            message(FATAL_ERROR "Visual edit checker did not report completion")
        endif()
        run("Database inspection checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_inspection.py" "${compare_dir}")
        run("deterministic Service scorecard checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_scorecard.py"
            "${compare_dir}" "${authoring_dir}" "${score_dir}")
        run("positioning geometry/metrics checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_positioning.py"
            "${OUTPUT_ROOT}/compare" "${OUTPUT_ROOT}/positioning")
        if(NOT last_output MATCHES "RXDIAGRAM_POSITIONING_GEOMETRY_OK")
            message(FATAL_ERROR "Positioning checker did not report completion")
        endif()
        run("connector path checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_connectors.py"
            "${OUTPUT_ROOT}/compare")
        if(NOT last_output MATCHES "RXDIAGRAM_CONNECTORS_OK")
            message(FATAL_ERROR "Connector checker did not report completion")
        endif()
        run("refinement comparison checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_refinement.py"
            "${OUTPUT_ROOT}/compare")
        if(NOT last_output MATCHES "RXDIAGRAM_REFINEMENT_OK")
            message(FATAL_ERROR "Refinement checker did not report completion")
        endif()
        run("container geometry and routing checks" "${PYTHON}" "${SOURCE_ROOT}/tests/check_containers.py"
            "${OUTPUT_ROOT}/compare" "${OUTPUT_ROOT}/positioning")
        if(NOT last_output MATCHES "RXDIAGRAM_CONTAINERS_OK")
            message(FATAL_ERROR "Container checker did not report completion")
        endif()
    endif()
endif()
