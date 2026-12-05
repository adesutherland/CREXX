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

if(EXISTS "${REXX_DIAGRAM_TOOLS_DIR}/rxc${CMAKE_EXECUTABLE_SUFFIX}")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_diagram_driver "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_slice.cmake")
    set(_diagram_arguments
        "-DTOOLS=${REXX_DIAGRAM_TOOLS_DIR}"
        "-DPROVIDER=$<TARGET_FILE:diagram_provider>"
        "-DSOURCE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUTPUT_ROOT=${CMAKE_CURRENT_BINARY_DIR}/slice"
        "-DPYTHON=${Python3_EXECUTABLE}")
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
else()
    message(STATUS "Set REXX_DIAGRAM_TOOLS_DIR to prepared tools to enable diagram example/check targets")
endif()
