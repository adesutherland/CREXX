# Keep the earlier implementation and its independent regression inputs
# outside every normal application, package and test target. The separate
# session broker also needs its own interpreter to run its integration checks.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
list(APPEND _diagram_arguments "-DPYTHON=${Python3_EXECUTABLE}")
get_target_property(_review_provider_dir diagram_provider LIBRARY_OUTPUT_DIRECTORY)
configure_file(tests/diagram-reference.in "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference" @ONLY)
add_custom_target(rexx_diagram_reference
    COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=tools -P "${_diagram_driver}"
    DEPENDS ${_diagram_consumer_dependencies} "${_alpha_linked}" VERBATIM)
if(APPLE)
    add_custom_target(rexx_diagram_booking_dev
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_booking_development.sh"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference" "${CMAKE_CURRENT_SOURCE_DIR}/examples/booking"
        DEPENDS rexx_diagram_reference VERBATIM)
endif()
add_custom_target(rexx_diagram_reference_review
    COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=review -P "${_diagram_driver}"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_business_suite
    COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=business -P "${_diagram_driver}"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_kubernetes
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/examples/kubernetes_gallery.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference" "${CMAKE_CURRENT_BINARY_DIR}/slice/kubernetes"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_kubernetes.py"
        "${CMAKE_CURRENT_BINARY_DIR}/slice/kubernetes"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_kind_reviews
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_kind_reviews.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference" "${CMAKE_CURRENT_BINARY_DIR}/slice/kind-reviews"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_c4
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_c4.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference" --output "${CMAKE_CURRENT_BINARY_DIR}/slice/astronomy-shop-c4"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/examples/astronomy_gallery.py"
        "${CMAKE_CURRENT_BINARY_DIR}/slice/astronomy-shop-c4"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_palette
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_charts.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference" --output "${CMAKE_CURRENT_BINARY_DIR}/slice/astronomy-shop-c4"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/examples/astronomy_gallery.py"
        "${CMAKE_CURRENT_BINARY_DIR}/slice/astronomy-shop-c4" --charts
    DEPENDS rexx_diagram_c4 VERBATIM)
add_custom_target(rexx_diagram_shared_views
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_v2_language.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_model_semantics.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference"
    COMMAND ${CMAKE_COMMAND} -E env "CREXX_PROVIDER_PATH=${_review_provider_dir}"
        "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_placement.py"
        "${REXX_DIAGRAM_TOOLS_DIR}/rxvm" "${CMAKE_CURRENT_BINARY_DIR}/slice/diagram_replay-linked.rxbin"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_shared_views.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_exports
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_exports.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_miro
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_miro.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_session_broker
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../session-broker/test_broker.py"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../session-broker/test_session_cli.py"
    COMMAND node "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_hosted_miro_panel.mjs"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_checkout_broker.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_demo_launcher.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
    DEPENDS rexx_diagram_tools VERBATIM)
add_custom_target(rexx_diagram_connectors
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_graph_connectors.py"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_graph_connector_authoring.py"
        "${CMAKE_CURRENT_BINARY_DIR}/bin/diagram-reference"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_uml_suite
    COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=uml_suite -P "${_diagram_driver}"
    DEPENDS rexx_diagram_reference VERBATIM)
add_custom_target(rexx_diagram_reference_check
    COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=all -P "${_diagram_driver}"
    DEPENDS rexx_diagram_reference VERBATIM)
if(BUILD_TESTING)
    add_test(NAME rexx_diagram_shared_views
        COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --target rexx_diagram_shared_views)
    set_tests_properties(rexx_diagram_shared_views PROPERTIES TIMEOUT 420 LABELS "rxpa;diagram;component")
    set_tests_properties(rexx_diagram_slice rexx_diagram_shared_views PROPERTIES RESOURCE_LOCK diagram_slice_files)
endif()
