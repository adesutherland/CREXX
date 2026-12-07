cmake_minimum_required(VERSION 3.20)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(CrexxDiagram LANGUAGES C CXX)
    include(CTest)
endif()
get_filename_component(_diagram_repository "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

set(REXX_DIAGRAM_AVOID_INCLUDE_DIR "" CACHE PATH "Adaptagrams cola include root")
set(REXX_DIAGRAM_AVOID_LIBRARY "" CACHE FILEPATH "Prepared pinned libavoid archive")
set(REXX_DIAGRAM_VPSC_LIBRARY "" CACHE FILEPATH "Prepared pinned libvpsc archive")
set(REXX_DIAGRAM_TOOLS_DIR "${CMAKE_BINARY_DIR}/bin" CACHE PATH "Prepared owning cREXX tool/library directory")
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
set(_diagram_core_targets)
if(TARGET rxc AND REXX_DIAGRAM_TOOLS_DIR STREQUAL "${CMAKE_BINARY_DIR}/bin")
    set(_diagram_rxc "$<TARGET_FILE:rxc>")
    set(_diagram_rxas "$<TARGET_FILE:rxas>")
    set(_diagram_core_targets rxc rxas library classlib rxfnsg compiler_exit_bin)
endif()

if(_diagram_core_targets OR EXISTS "${_diagram_rxc}")
    set(_diagram_imports "${CMAKE_CURRENT_BINARY_DIR}/install-imports")
    set(_diagram_core_files)
    foreach(_module library classlib rxfnsg rxcexits)
        list(APPEND _diagram_core_files "${REXX_DIAGRAM_TOOLS_DIR}/${_module}.rxbin")
    endforeach()
    set(_diagram_module_sources)
    set(_diagram_module_images)
    set(_diagram_module_assembly)
    set(_diagram_module_commands)
    # Compile serially within the private import root. Shapes precede text, and
    # both precede sequence. No partially written image is scanned by another rxc.
    foreach(_module diagram_shapes diagram_text diagram_sequence diagram_positioners diagram_uml_structure diagram_uml_behavior)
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
            ${_diagram_core_files} ${_diagram_module_sources}
        COMMENT "Compiling and assembling the diagram library modules"
        VERBATIM)
    add_custom_target(rexx_diagram_install_artifacts ALL DEPENDS ${_diagram_module_images})
    set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS rexx_diagram_install_artifacts)

    # Graphviz remains a host dependency. Keep the link search path for local
    # Graphviz installs outside the system loader's default directories.
    set_target_properties(diagram_provider PROPERTIES INSTALL_RPATH_USE_LINK_PATH TRUE)
    install(TARGETS diagram_provider
        LIBRARY DESTINATION bin/providers COMPONENT rexx-diagram
        RUNTIME DESTINATION bin/providers COMPONENT rexx-diagram)
    install(FILES ${_diagram_module_images} DESTINATION bin COMPONENT rexx-diagram)
    install(FILES examples/rexx/service_authoring.crexx examples/rexx/service_shapes.crexx
        examples/service.diagram examples/run_installed_service.cmake
        DESTINATION share/crexx/diagram/examples COMPONENT rexx-diagram)
    install(FILES examples/rexx/uml_structure.crexx examples/rexx/uml_behavior.crexx
        examples/rexx/uml_objects.crexx examples/rexx/object_example.crexx examples/rexx/sequence_example.crexx
        DESTINATION share/crexx/diagram/examples COMPONENT rexx-diagram)
    install(DIRECTORY examples/uml/ DESTINATION share/crexx/diagram/examples/uml
        COMPONENT rexx-diagram FILES_MATCHING PATTERN "*.uml" PATTERN "*.sequence" PATTERN "*.objects" PATTERN "*.md")
endif()

if(EXISTS "${REXX_DIAGRAM_TOOLS_DIR}/rxc${CMAKE_EXECUTABLE_SUFFIX}")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_diagram_driver "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_slice.cmake")
    set(_diagram_arguments
        "-DTOOLS=${REXX_DIAGRAM_TOOLS_DIR}"
        "-DPROVIDER=$<TARGET_FILE:diagram_provider>"
        "-DSOURCE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUTPUT_ROOT=${CMAKE_CURRENT_BINARY_DIR}/slice"
        "-DPYTHON=${Python3_EXECUTABLE}")
    get_target_property(_review_provider_dir diagram_provider LIBRARY_OUTPUT_DIRECTORY)
    configure_file(examples/crexx-diagram.in "${CMAKE_CURRENT_BINARY_DIR}/bin/crexx-diagram" @ONLY)
    add_custom_target(rexx_diagram_tools
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=tools -P "${_diagram_driver}"
        DEPENDS diagram_provider VERBATIM)
    add_custom_target(rexx_diagram_review
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=review -P "${_diagram_driver}"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_uml_suite
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=uml_suite -P "${_diagram_driver}"
        DEPENDS rexx_diagram_tools VERBATIM)
    add_custom_target(rexx_diagram_example
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=example -P "${_diagram_driver}"
        DEPENDS diagram_provider VERBATIM)
    add_custom_target(rexx_diagram_compare
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=compare -P "${_diagram_driver}"
        DEPENDS diagram_provider VERBATIM)
    add_custom_target(rexx_diagram_authoring
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=authoring -P "${_diagram_driver}"
        DEPENDS diagram_provider VERBATIM)
    add_custom_target(rexx_diagram_uml
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=uml -P "${_diagram_driver}"
        DEPENDS diagram_provider VERBATIM)
    add_custom_target(rexx_diagram_parcel
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=parcel -P "${_diagram_driver}"
        DEPENDS diagram_provider VERBATIM)
    add_custom_target(rexx_diagram_check
        COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=all -P "${_diagram_driver}"
        DEPENDS diagram_provider VERBATIM)
    if(BUILD_TESTING)
        add_test(NAME rexx_diagram_slice
            COMMAND ${CMAKE_COMMAND} ${_diagram_arguments} -DMODE=all -P "${_diagram_driver}")
        set_tests_properties(rexx_diagram_slice PROPERTIES TIMEOUT 120
            LABELS "rxpa;diagram;component")
        if(COMMAND crexx_register_test_prep_targets)
            crexx_register_test_prep_targets(TESTS rexx_diagram_slice TARGETS diagram_provider)
        endif()
    endif()
elseif(NOT _diagram_core_targets)
    message(STATUS "Set REXX_DIAGRAM_TOOLS_DIR to prepared tools to enable diagram example, check and install targets")
endif()
