cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(CrexxDiagram LANGUAGES C CXX)
    include(CTest)
endif()
get_filename_component(_diagram_repository "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

set(REXX_DIAGRAM_AVOID_INCLUDE_DIR "" CACHE PATH "Adaptagrams cola include root")
set(REXX_DIAGRAM_AVOID_LIBRARY "" CACHE FILEPATH "Prepared pinned libavoid archive")
set(REXX_DIAGRAM_VPSC_LIBRARY "" CACHE FILEPATH "Prepared pinned libvpsc archive")
set(REXX_DIAGRAM_TOOLS_DIR "${CMAKE_BINARY_DIR}/bin" CACHE PATH "Prepared owning cREXX tool/library directory")
set(REXX_DIAGRAM_DSLSH_MODULE_DIR "" CACHE PATH "Optional DSLSH cREXX core modules built with the diagram SDK")
set(REXX_DIAGRAM_DSLSH_PARSER_TESTER "" CACHE FILEPATH "Optional DSLSH parser_tester executable for the live edit check")
option(REXX_DIAGRAM_BUILD_ALPHA "Enable the private macOS ARM64 alpha bundle target" OFF)
get_filename_component(_diagram_tool_build "${REXX_DIAGRAM_TOOLS_DIR}/.." ABSOLUTE)
set(REXX_DIAGRAM_VERSION_HEADER "${_diagram_tool_build}/generated/crexx_version.h"
    CACHE FILEPATH "Generated version header matching the prepared tools")
foreach(_input REXX_DIAGRAM_AVOID_LIBRARY REXX_DIAGRAM_VPSC_LIBRARY REXX_DIAGRAM_VERSION_HEADER)
    if(NOT EXISTS "${${_input}}")
        message(FATAL_ERROR "Set ${_input} to an existing prepared input; this package does not download dependencies")
    endif()
endforeach()
if(NOT EXISTS "${REXX_DIAGRAM_AVOID_INCLUDE_DIR}/libavoid/libavoid.h")
    message(FATAL_ERROR "REXX_DIAGRAM_AVOID_INCLUDE_DIR must contain libavoid/libavoid.h and libvpsc headers")
endif()
find_package(PkgConfig REQUIRED)
pkg_check_modules(GVC REQUIRED IMPORTED_TARGET libgvc)

# A generated directory can contain a plain-text 'version' file, which shadows
# libc++ <version>. Keep this correction local; do not change the shared SDK.
get_directory_property(_diagram_includes INCLUDE_DIRECTORIES)
list(REMOVE_ITEM _diagram_includes "${CMAKE_BINARY_DIR}/generated")
set_property(DIRECTORY PROPERTY INCLUDE_DIRECTORIES "${_diagram_includes}")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sdk")
configure_file("${REXX_DIAGRAM_VERSION_HEADER}" "${CMAKE_CURRENT_BINARY_DIR}/sdk/crexx_version.h" COPYONLY)
add_library(diagram_rxpa_headers INTERFACE)
target_include_directories(diagram_rxpa_headers INTERFACE
    "${_diagram_repository}/rxpa" "${CMAKE_CURRENT_BINARY_DIR}/sdk")
if(NOT COMMAND add_dynamic_plugin_target)
    include("${_diagram_repository}/rxpa/RXPluginFunction.cmake")
endif()

add_library(diagram_engine OBJECT native/diagram_engine.cpp native/diagram_refinement.cpp native/connector_path.cpp)
set_target_properties(diagram_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(diagram_engine PRIVATE cxx_std_17)
target_include_directories(diagram_engine SYSTEM PRIVATE "${REXX_DIAGRAM_AVOID_INCLUDE_DIR}")
target_link_libraries(diagram_engine PRIVATE PkgConfig::GVC)
add_dynamic_plugin_target(diagram_provider PROVIDER_ID rxdiagram
    native/diagram_rxpa.cpp $<TARGET_OBJECTS:diagram_engine>)
add_static_plugin_target(diagram_provider PROVIDER_ID rxdiagram
    native/diagram_rxpa.cpp $<TARGET_OBJECTS:diagram_engine>)
foreach(_target diagram_provider diagram_provider_static)
    # The owning helper sets provider identity/output/linker behavior. Substitute
    # only this target's header interface to avoid the broad generated include.
    get_target_property(_diagram_links ${_target} LINK_LIBRARIES)
    if(_diagram_links)
        list(REMOVE_ITEM _diagram_links CREXX::RXPA crexx_rxpa_sdk)
        set_property(TARGET ${_target} PROPERTY LINK_LIBRARIES "${_diagram_links}")
    else()
        set_property(TARGET ${_target} PROPERTY LINK_LIBRARIES "")
    endif()
    target_compile_features(${_target} PRIVATE cxx_std_17)
    target_link_libraries(${_target} PRIVATE diagram_rxpa_headers PkgConfig::GVC
        "${REXX_DIAGRAM_AVOID_LIBRARY}" "${REXX_DIAGRAM_VPSC_LIBRARY}")
endforeach()
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    foreach(_target diagram_engine diagram_provider diagram_provider_static)
        target_compile_options(${_target} PRIVATE -Wall -Wextra -Wpedantic)
    endforeach()
endif()
add_rxpa_provider_package(diagram_provider PROVIDER_ID rxdiagram
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/providers"
    LINK_FILES ${GVC_LINK_LIBRARIES} "${REXX_DIAGRAM_AVOID_LIBRARY}" "${REXX_DIAGRAM_VPSC_LIBRARY}")

set(_diagram_rxc "${REXX_DIAGRAM_TOOLS_DIR}/rxc${CMAKE_EXECUTABLE_SUFFIX}")
set(_diagram_rxas "${REXX_DIAGRAM_TOOLS_DIR}/rxas${CMAKE_EXECUTABLE_SUFFIX}")
set(_diagram_rxlang "${REXX_DIAGRAM_TOOLS_DIR}/rxlang${CMAKE_EXECUTABLE_SUFFIX}")
set(_diagram_core_targets)
set(_diagram_consumer_targets)
set(_diagram_generator_target)
if(TARGET rxc AND REXX_DIAGRAM_TOOLS_DIR STREQUAL "${CMAKE_BINARY_DIR}/bin")
    set(_diagram_rxc "$<TARGET_FILE:rxc>")
    set(_diagram_rxas "$<TARGET_FILE:rxas>")
    set(_diagram_rxlang "$<TARGET_FILE:rxlang>")
    set(_diagram_core_targets rxc rxas library classlib rxfnsg rxfnsl compiler_exit_bin)
    set(_diagram_consumer_targets rxlink rxvm)
    set(_diagram_generator_target rxlang)
endif()
if(REXX_DIAGRAM_BUILD_ALPHA AND NOT _diagram_core_targets AND NOT EXISTS "${_diagram_rxc}")
    message(FATAL_ERROR "Set REXX_DIAGRAM_TOOLS_DIR to the prepared cREXX SDK to build the diagram alpha")
endif()

if(_diagram_core_targets OR EXISTS "${_diagram_rxc}")
    set(_diagram_imports "${CMAKE_CURRENT_BINARY_DIR}/install-imports")
    set(_diagram_generate "${_diagram_repository}/langtools/cmake/generate.cmake")
    set(_diagram_grammar_images)
    set(_diagram_specs)
    foreach(_basename diagram diagram_v2)
        set(_spec "${CMAKE_CURRENT_SOURCE_DIR}/grammar/${_basename}.rxl")
        set(_stem "${CMAKE_CURRENT_BINARY_DIR}/grammar/${_basename}_grammar")
        set(_image "${_diagram_imports}/${_basename}_grammar.rxbin")
        list(APPEND _diagram_grammar_images "${_image}")
        list(APPEND _diagram_specs "${_spec}")
        add_custom_command(OUTPUT "${_stem}.rxas"
            COMMAND ${CMAKE_COMMAND} "-DLEVEL_L=${_diagram_rxlang}" "-DSPEC=${_spec}"
                "-DOUTPUT=${_stem}.rxas" -DFORMAT=rxas -DGENERATOR_LIMITS=grammar.clauses=1024
                -P "${_diagram_generate}"
            DEPENDS ${_diagram_generator_target} "${_diagram_rxlang}" "${_spec}" "${_diagram_generate}"
            COMMENT "Generating the Level L ${_basename} grammar"
            VERBATIM)
        add_custom_command(OUTPUT "${_image}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_diagram_imports}"
            COMMAND "${_diagram_rxas}" -o "${_stem}-staged" "${_stem}"
            COMMAND ${CMAKE_COMMAND} -E rename "${_stem}-staged.rxbin" "${_image}"
            DEPENDS "${_diagram_rxas}" "${_stem}.rxas"
            COMMENT "Assembling the Level L ${_basename} grammar"
            VERBATIM)
    endforeach()
    set(_diagram_core_files)
    foreach(_module library classlib rxfnsg rxfnsl rxcexits)
        list(APPEND _diagram_core_files "${REXX_DIAGRAM_TOOLS_DIR}/${_module}.rxbin")
    endforeach()
    set(_diagram_module_sources)
    set(_diagram_module_images)
    set(_diagram_module_assembly)
    set(_diagram_module_commands)
    # Compile serially within the private import root so each reader sees the
    # completed syntax adapter and its other dependencies.
    foreach(_module diagram_shapes diagram_syntax diagram_chart diagram_text diagram_sequence diagram_positioners
            diagram_behavior_shapes diagram_lanes diagram_uml_structure diagram_uml_behavior
            diagram_org diagram_gantt diagram_strategy diagram_archimate diagram_business diagram_c4)
        set(_source "${CMAKE_CURRENT_SOURCE_DIR}/rexx/${_module}.crexx")
        set(_stem "${_diagram_imports}/${_module}")
        list(APPEND _diagram_module_sources "${_source}")
        list(APPEND _diagram_module_images "${_stem}.rxbin")
        list(APPEND _diagram_module_assembly "${_stem}.rxas")
        list(APPEND _diagram_module_commands
            COMMAND "${_diagram_rxc}" --no-exe-import -i "${_diagram_imports}" -o "${_stem}" "${_source}"
            COMMAND "${_diagram_rxas}" -o "${_stem}" "${_stem}")
    endforeach()
    add_custom_command(OUTPUT ${_diagram_module_images}
        BYPRODUCTS ${_diagram_module_assembly}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_diagram_imports}"
        COMMAND ${CMAKE_COMMAND} -E rm -f ${_diagram_module_images}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_diagram_core_files} "$<TARGET_FILE:diagram_provider>" "${_diagram_imports}"
        ${_diagram_module_commands}
        DEPENDS diagram_provider ${_diagram_core_targets} "${_diagram_rxc}" "${_diagram_rxas}"
            "${_diagram_imports}/diagram_grammar.rxbin" ${_diagram_core_files} ${_diagram_module_sources}
        COMMENT "Compiling and assembling the diagram library modules"
        VERBATIM)
    set(_v2_dependencies "${_diagram_imports}/diagram_syntax.rxbin" "${_diagram_imports}/diagram_v2_grammar.rxbin")
    foreach(_module diagram_v2_schema diagram_v2_syntax diagram_v2_conversion diagram_model)
        set(_source "${CMAKE_CURRENT_SOURCE_DIR}/rexx/${_module}.crexx")
        set(_stem "${_diagram_imports}/${_module}")
        add_custom_command(OUTPUT "${_stem}.rxbin" BYPRODUCTS "${_stem}.rxas"
            COMMAND "${_diagram_rxc}" --no-exe-import -i "${_diagram_imports}" -o "${_stem}" "${_source}"
            COMMAND "${_diagram_rxas}" -o "${_stem}" "${_stem}"
            DEPENDS "${_source}" ${_v2_dependencies} "${_diagram_rxc}" "${_diagram_rxas}"
            COMMENT "Building ${_module}"
            VERBATIM)
        if(_module STREQUAL "diagram_v2_schema" OR _module STREQUAL "diagram_v2_syntax")
            list(APPEND _v2_dependencies "${_stem}.rxbin")
        endif()
        list(APPEND _diagram_module_images "${_stem}.rxbin")
    endforeach()
    add_custom_target(rexx_diagram_install_artifacts ALL DEPENDS ${_diagram_module_images})
    set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS rexx_diagram_install_artifacts)

    if(REXX_DIAGRAM_BUILD_ALPHA)
        include(cmake/DiagramAlpha.cmake)
    endif()

    # Graphviz remains a host dependency. Keep the link search path for local
    # Graphviz installs outside the system loader's default directories.
    set_target_properties(diagram_provider PROPERTIES INSTALL_RPATH_USE_LINK_PATH TRUE)
    install(TARGETS diagram_provider
        LIBRARY DESTINATION bin/providers COMPONENT rexx-diagram
        RUNTIME DESTINATION bin/providers COMPONENT rexx-diagram)
    install(FILES ${_diagram_grammar_images} ${_diagram_module_images} DESTINATION bin COMPONENT rexx-diagram)
    install(FILES ${_diagram_specs} DESTINATION share/crexx/diagram/grammar COMPONENT rexx-diagram)
    install(FILES examples/rexx/service_authoring.crexx examples/rexx/service_shapes.crexx examples/rexx/diagram_check.crexx
        examples/service.diagram examples/authoring.md examples/business.md examples/run_installed_service.cmake
        DESTINATION share/crexx/diagram/examples COMPONENT rexx-diagram)
    install(FILES tests/strategy_extension.crexx tests/strategy-extension.diagram
        DESTINATION share/crexx/diagram/tests COMPONENT rexx-diagram)
    install(DIRECTORY examples/business/ DESTINATION share/crexx/diagram/examples/business
        COMPONENT rexx-diagram FILES_MATCHING PATTERN "*.diagram")
    install(DIRECTORY examples/astronomy-shop/ DESTINATION share/crexx/diagram/examples/astronomy-shop
        COMPONENT rexx-diagram FILES_MATCHING PATTERN "c4-*.diagram" PATTERN "charts" EXCLUDE)
    install(DIRECTORY examples/astronomy-shop/shared/ DESTINATION share/crexx/diagram/examples/astronomy-shop/shared
        COMPONENT rexx-diagram FILES_MATCHING PATTERN "*.diagram" PATTERN "*.model")
    install(DIRECTORY examples/astronomy-shop/charts/ DESTINATION share/crexx/diagram/examples/astronomy-shop/charts
        COMPONENT rexx-diagram FILES_MATCHING PATTERN "*.diagram")
    install(FILES examples/rexx/business.crexx examples/rexx/uml_structure.crexx examples/rexx/uml_behavior.crexx
        examples/rexx/uml_objects.crexx examples/rexx/object_example.crexx examples/rexx/sequence_example.crexx
        examples/rexx/c4.crexx examples/rexx/chart.crexx
        examples/rexx/diagram_v2_tool.crexx examples/rexx/diagram_model_cli.crexx
        DESTINATION share/crexx/diagram/examples COMPONENT rexx-diagram)
    install(DIRECTORY examples/uml/ DESTINATION share/crexx/diagram/examples/uml
        COMPONENT rexx-diagram FILES_MATCHING PATTERN "*.uml" PATTERN "*.sequence" PATTERN "*.objects" PATTERN "*.md")
endif()

option(REXX_DIAGRAM_PYTHON_TOOLS "Enable the legacy Python review tools and their development fixtures when available" ON)
if(REXX_DIAGRAM_PYTHON_TOOLS AND (_diagram_core_targets OR EXISTS "${_diagram_rxc}"))
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(NOT Python3_Interpreter_FOUND)
        message(STATUS "Python unavailable: legacy diagram review tools and their tests are disabled")
    endif()
endif()
if(REXX_DIAGRAM_PYTHON_TOOLS AND Python3_Interpreter_FOUND AND (_diagram_core_targets OR EXISTS "${_diagram_rxc}"))
    set(_diagram_driver "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_slice.cmake")
    set(_diagram_arguments
        "-DTOOLS=${REXX_DIAGRAM_TOOLS_DIR}"
        "-DPROVIDER=$<TARGET_FILE:diagram_provider>"
        "-DMODULE_DIR=${_diagram_imports}"
        "-DSOURCE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUTPUT_ROOT=${CMAKE_CURRENT_BINARY_DIR}/slice"
        "-DPYTHON=${Python3_EXECUTABLE}")
    set(_diagram_consumer_dependencies rexx_diagram_install_artifacts ${_diagram_consumer_targets})
    get_target_property(_review_provider_dir diagram_provider LIBRARY_OUTPUT_DIRECTORY)
    configure_file(examples/crexx-diagram.in "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram" @ONLY)
    add_custom_target(rexx_diagram_tools
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=tools -P "${_diagram_driver}"
        DEPENDS ${_diagram_consumer_dependencies} VERBATIM)
    if(APPLE)
        add_custom_target(rexx_diagram_booking_dev
            COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_booking_development.sh"
                "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram" "${CMAKE_CURRENT_SOURCE_DIR}/examples/booking"
            DEPENDS rexx_diagram_tools VERBATIM)
    endif()
    if(REXX_DIAGRAM_DSLSH_MODULE_DIR)
        include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/DiagramHighlight.cmake")
    endif()
    add_custom_target(rexx_diagram_review
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=review -P "${_diagram_driver}"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_business_suite
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=business -P "${_diagram_driver}"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_kubernetes
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/examples/kubernetes_gallery.py"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram" "${CMAKE_CURRENT_BINARY_DIR}/slice/kubernetes"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_kubernetes.py"
            "${CMAKE_CURRENT_BINARY_DIR}/slice/kubernetes"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_kind_reviews
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_kind_reviews.py"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram" "${CMAKE_CURRENT_BINARY_DIR}/slice/kind-reviews"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_c4
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_c4.py"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram" --output "${CMAKE_CURRENT_BINARY_DIR}/slice/astronomy-shop-c4"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/examples/astronomy_gallery.py"
            "${CMAKE_CURRENT_BINARY_DIR}/slice/astronomy-shop-c4"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_palette
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_charts.py"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram" --output "${CMAKE_CURRENT_BINARY_DIR}/slice/astronomy-shop-c4"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/examples/astronomy_gallery.py"
            "${CMAKE_CURRENT_BINARY_DIR}/slice/astronomy-shop-c4" --charts
        DEPENDS rexx_diagram_c4 VERBATIM)
    add_custom_target(rexx_diagram_shared_views
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_v2_language.py"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_model_semantics.py"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
        COMMAND ${CMAKE_COMMAND} -E env "CREXX_PROVIDER_PATH=${_review_provider_dir}"
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_placement.py"
            "${REXX_DIAGRAM_TOOLS_DIR}/rxvm" "${CMAKE_CURRENT_BINARY_DIR}/slice/diagram_replay-linked.rxbin"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_shared_views.py"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_exports
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_exports.py"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_miro
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_miro.py"
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
        DEPENDS rexx_diagram_tools VERBATIM)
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
            "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_uml_suite
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=uml_suite -P "${_diagram_driver}"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_example
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=example -P "${_diagram_driver}"
        DEPENDS diagram_provider ${_diagram_core_targets} ${_diagram_consumer_targets} VERBATIM)
    add_custom_target(rexx_diagram_compare
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=compare -P "${_diagram_driver}"
        DEPENDS ${_diagram_consumer_dependencies} VERBATIM)
    add_custom_target(rexx_diagram_authoring
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=authoring -P "${_diagram_driver}"
        DEPENDS ${_diagram_consumer_dependencies} VERBATIM)
    add_custom_target(rexx_diagram_uml
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=uml -P "${_diagram_driver}"
        DEPENDS ${_diagram_consumer_dependencies} VERBATIM)
    add_custom_target(rexx_diagram_parcel
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=parcel -P "${_diagram_driver}"
        DEPENDS ${_diagram_consumer_dependencies} VERBATIM)
    add_custom_target(rexx_diagram_check
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=all -P "${_diagram_driver}"
        DEPENDS ${_diagram_consumer_dependencies} VERBATIM)
    if(BUILD_TESTING)
        add_test(NAME rexx_diagram_slice
            COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=all -P "${_diagram_driver}")
        set_tests_properties(rexx_diagram_slice PROPERTIES TIMEOUT 120
            LABELS "rxpa;diagram;component")
        add_test(NAME rexx_diagram_shared_views
            COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --target rexx_diagram_shared_views)
        set_tests_properties(rexx_diagram_shared_views PROPERTIES TIMEOUT 420 LABELS "rxpa;diagram;component")
        set_tests_properties(rexx_diagram_slice rexx_diagram_shared_views PROPERTIES RESOURCE_LOCK diagram_slice_files)
        if(COMMAND crexx_register_test_prep_targets)
            crexx_register_test_prep_targets(TESTS rexx_diagram_slice TARGETS ${_diagram_consumer_dependencies})
        endif()
    endif()
elseif(NOT _diagram_core_targets AND NOT EXISTS "${_diagram_rxc}")
    message(STATUS "Set REXX_DIAGRAM_TOOLS_DIR to prepared tools to enable diagram example, check and install targets")
endif()
