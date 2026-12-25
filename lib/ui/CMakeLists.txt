cmake_minimum_required(VERSION 3.24)

project(crexx_ui NONE)

set(CREXX_UI_CORE_IMAGE "${CMAKE_BINARY_DIR}/bin/ui.rxbin")
set(CREXX_UI_TUI_IMAGE "${CMAKE_BINARY_DIR}/bin/ui_tui.rxbin")
# Prevent obsolete generated metadata from satisfying imports after reconfigure.
file(REMOVE "${CMAKE_BINARY_DIR}/bin/ui_compat.rxbin")

# RXPP resolves `##LOADMACRO ui` relative to the executable's `bin/ui`
# directory.  Keep the source macro package available in an ordinary build as
# well as in an install tree, so direct `crexx file.rxpp` invocations use the
# same UI vocabulary as graph builds.
set(CREXX_UI_RXPP_MACRO_DIR "${CMAKE_BINARY_DIR}/bin/ui")
set(CREXX_UI_RXPP_MACRO_OUTPUTS)
foreach(_crexx_ui_rxpp_macro IN ITEMS ui_command ui_gui ui_gui_host ui_launcher ui_node)
    set(_crexx_ui_rxpp_source
            "${CMAKE_CURRENT_SOURCE_DIR}/rxpp/ui/${_crexx_ui_rxpp_macro}.rxpm")
    set(_crexx_ui_rxpp_output
            "${CREXX_UI_RXPP_MACRO_DIR}/${_crexx_ui_rxpp_macro}.rxpm")
    add_custom_command(
            OUTPUT "${_crexx_ui_rxpp_output}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${CREXX_UI_RXPP_MACRO_DIR}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_crexx_ui_rxpp_source}" "${_crexx_ui_rxpp_output}"
            DEPENDS "${_crexx_ui_rxpp_source}"
            VERBATIM)
    list(APPEND CREXX_UI_RXPP_MACRO_OUTPUTS "${_crexx_ui_rxpp_output}")
endforeach()
add_custom_target(ui_rxpp_macros DEPENDS ${CREXX_UI_RXPP_MACRO_OUTPUTS})

crexx_add_tool_command(
        OUTPUT "${CREXX_UI_CORE_IMAGE}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_BINARY_DIR}/bin"
                -o ui "${CMAKE_CURRENT_SOURCE_DIR}/ui.crexx"
        COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_BINARY_DIR}/bin/ui" ui
        DEPENDS rxc rxas library compiler_exit_bin
                "${CMAKE_CURRENT_SOURCE_DIR}/ui.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ui.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Building experimental backend-neutral Level G UI library"
        VERBATIM)

crexx_add_tool_command(
        OUTPUT "${CREXX_UI_TUI_IMAGE}"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_BINARY_DIR}/bin"
                -o ui_tui "${CMAKE_CURRENT_SOURCE_DIR}/ui_tui.crexx"
        COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_BINARY_DIR}/bin/ui_tui" ui_tui
        DEPENDS rxc rxas library compiler_exit_bin
                "${CREXX_UI_CORE_IMAGE}" ui_contract ui_local_resources
                "${CMAKE_BINARY_DIR}/bin/ui_contract.rxbin"
                "${CMAKE_BINARY_DIR}/bin/ui_local_resources.rxbin"
                "${CMAKE_CURRENT_SOURCE_DIR}/ui_tui.crexx"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ui_tui.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Building portable Level G cREXX TUI driver"
        VERBATIM)

add_custom_target(ui ALL DEPENDS "${CREXX_UI_CORE_IMAGE}")
add_custom_target(ui_tui ALL DEPENDS "${CREXX_UI_TUI_IMAGE}")
add_dependencies(ui library ui_rxpp_macros)
add_dependencies(ui_tui ui ui_contract ui_local_resources)

# The vocabulary has one source. Generate language bindings and transport docs
# with CMake itself, so building the native product does not require Node/Python.
set(CREXX_UI_CONTRACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/contracts")
set(CREXX_UI_CATALOG_SOURCE "${CREXX_UI_CONTRACT_DIR}/ui_catalog.crexx")
add_custom_command(
        OUTPUT "${CREXX_UI_CATALOG_SOURCE}"
               "${CREXX_UI_CONTRACT_DIR}/ui-contract.ts"
               "${CREXX_UI_CONTRACT_DIR}/ui-contract.schema.json"
               "${CREXX_UI_CONTRACT_DIR}/CATALOGUE.md"
        COMMAND ${CMAKE_COMMAND}
                "-DCATALOGUE=${CMAKE_CURRENT_SOURCE_DIR}/contracts/catalogue.json"
                "-DOUT=${CREXX_UI_CONTRACT_DIR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/contracts/Generate.cmake"
        DEPENDS contracts/catalogue.json contracts/Generate.cmake
        COMMENT "Generating UI contract v0 bindings and schema"
        VERBATIM)
foreach(module IN ITEMS ui_catalog ui_contract)
    set(module_inputs "${CREXX_UI_CORE_IMAGE}")
    if(module STREQUAL "ui_catalog")
        set(module_source "${CREXX_UI_CATALOG_SOURCE}")
        set(module_dependencies ui)
    elseif(module STREQUAL "ui_contract")
        set(module_source "${CMAKE_CURRENT_SOURCE_DIR}/ui_contract.crexx")
        set(module_dependencies ui ui_catalog)
        list(APPEND module_inputs "${CMAKE_BINARY_DIR}/bin/ui_catalog.rxbin")
    endif()
    crexx_add_tool_command(
            OUTPUT "${CMAKE_BINARY_DIR}/bin/${module}.rxbin"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${CMAKE_BINARY_DIR}/bin" -o ${module} "${module_source}"
            COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_BINARY_DIR}/bin/${module}" ${module}
            DEPENDS rxc rxas library compiler_exit_bin ${module_dependencies}
                    ${module_inputs} "${module_source}"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${module}.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            VERBATIM)
    add_custom_target(${module} ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/${module}.rxbin")
    add_dependencies(${module} ${module_dependencies})
    crexx_install_bytecode(${module} "${CMAKE_BINARY_DIR}/bin/${module}.rxbin")
endforeach()
# The SDK installs the generated bindings even when ui_catalog.rxbin was
# supplied by the Mac ARM package.
if(CREXX_DISTRIBUTION_ROOT AND CREXX_USE_PORTABLE_TOOLS)
    add_custom_target(ui_contract_files DEPENDS "${CREXX_UI_CATALOG_SOURCE}")
    add_dependencies(ui_catalog ui_contract_files)
endif()

# Version 1 operation/scene contract is an additive Level G module. Existing
# form consumers keep their v0 imports and ABI.
crexx_add_tool_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/ui_scene.rxbin"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_BINARY_DIR}/bin" -o ui_scene
                "${CMAKE_CURRENT_SOURCE_DIR}/ui_scene.crexx"
        COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_BINARY_DIR}/bin/ui_scene" ui_scene
        DEPENDS rxc rxas library compiler_exit_bin ui ui_scene.crexx
                "${CMAKE_BINARY_DIR}/bin/ui.rxbin"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ui_scene.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(ui_scene ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/ui_scene.rxbin")
crexx_install_bytecode(ui_scene "${CMAKE_BINARY_DIR}/bin/ui_scene.rxbin")
set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS ui_scene)

crexx_add_tool_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/ui_web.rxbin"
        COMMAND $<TARGET_FILE:rxc> --no-exe-import
                -i "${CMAKE_BINARY_DIR}/bin" -o ui_web
                "${CMAKE_CURRENT_SOURCE_DIR}/ui_web.crexx"
        COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_BINARY_DIR}/bin/ui_web" ui_web
        DEPENDS rxc rxas library compiler_exit_bin ui_contract ui_scene ui_web.crexx
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ui_web.rxas"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
add_custom_target(ui_web ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/ui_web.rxbin")
crexx_install_bytecode(ui_web "${CMAKE_BINARY_DIR}/bin/ui_web.rxbin")
set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS ui_web)
install(FILES contracts/catalogue.json contracts/README.md contracts/conformance.jsonl
        "${CREXX_UI_CONTRACT_DIR}/ui-contract.ts"
        "${CREXX_UI_CONTRACT_DIR}/ui-contract.schema.json"
        "${CREXX_UI_CONTRACT_DIR}/CATALOGUE.md"
        DESTINATION share/crexx/ui/contracts)

# Owner-loop host modules. Console primitives remain a Level B provider;
# dialogs, resource authority, presentation and the host are Level G values.
foreach(module IN ITEMS ui_dialogs ui_terminal_view ui_local_resources ui_ansi)
    set(module_dependencies ui ui_contract ui_catalog)
    set(module_images "${CMAKE_BINARY_DIR}/bin/ui.rxbin"
            "${CMAKE_BINARY_DIR}/bin/ui_contract.rxbin"
            "${CMAKE_BINARY_DIR}/bin/ui_catalog.rxbin")
    if(module STREQUAL "ui_dialogs")
        list(APPEND module_dependencies fs)
        list(APPEND module_images "$<TARGET_FILE:fs>")
    elseif(module STREQUAL "ui_ansi")
        list(APPEND module_dependencies console fs ui_dialogs ui_terminal_view ui_local_resources)
        list(APPEND module_images "$<TARGET_FILE:console>" "$<TARGET_FILE:fs>"
                "${CMAKE_BINARY_DIR}/bin/ui_dialogs.rxbin"
                "${CMAKE_BINARY_DIR}/bin/ui_terminal_view.rxbin"
                "${CMAKE_BINARY_DIR}/bin/ui_local_resources.rxbin")
    endif()
    crexx_add_tool_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/${module}.rxbin"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${CMAKE_BINARY_DIR}/bin" -o ${module}
                    "${CMAKE_CURRENT_SOURCE_DIR}/${module}.crexx"
            COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_BINARY_DIR}/bin/${module}" ${module}
            DEPENDS rxc rxas library compiler_exit_bin ${module_dependencies}
                    ${module_images} "${CMAKE_CURRENT_SOURCE_DIR}/${module}.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/${module}.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" VERBATIM)
    add_custom_target(${module} ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/${module}.rxbin")
    crexx_install_bytecode(${module} "${CMAKE_BINARY_DIR}/bin/${module}.rxbin")
endforeach()

if(ENABLE_GTK)
    add_subdirectory(drivers/gtk)
    set(CREXX_UI_GTK_IMAGE "${CMAKE_BINARY_DIR}/bin/ui_gtk.rxbin")
    crexx_add_tool_command(
            OUTPUT "${CREXX_UI_GTK_IMAGE}"
            COMMAND $<TARGET_FILE:rxc> --no-exe-import
                    -i "${CMAKE_BINARY_DIR}/bin"
                    -o ui_gtk "${CMAKE_CURRENT_SOURCE_DIR}/ui_gtk.crexx"
            COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_BINARY_DIR}/bin/ui_gtk" ui_gtk
            DEPENDS rxc rxas library compiler_exit_bin ui ui_scene _ui_gtk_native ui_contract ui_local_resources
                    "${CREXX_UI_CORE_IMAGE}" "$<TARGET_FILE:_ui_gtk_native>"
                    "${CMAKE_BINARY_DIR}/bin/ui_scene.rxbin"
                    "${CMAKE_BINARY_DIR}/bin/ui_contract.rxbin"
                    "${CMAKE_BINARY_DIR}/bin/ui_local_resources.rxbin"
                    "${CMAKE_CURRENT_SOURCE_DIR}/ui_gtk.crexx"
            BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/ui_gtk.rxas"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            COMMENT "Building Level G cREXX GTK UI driver"
            VERBATIM)
    add_custom_target(ui_gtk ALL DEPENDS "${CREXX_UI_GTK_IMAGE}")
    add_dependencies(ui_gtk ui _ui_gtk_native _ui_gtk_native_static _ui_gtk_native_runtime_package)
endif()

if(BUILD_TESTING)
    add_custom_target(check_ui_schema
        COMMAND ${qa_CheckClient} "${CREXX_UI_CONTRACT_DIR}"
        DEPENDS qa-driver-CheckClient "${CREXX_UI_CATALOG_SOURCE}" VERBATIM)
    add_subdirectory(tests_functional)
endif()

install(FILES
        "${CREXX_UI_CORE_IMAGE}"
        "${CREXX_UI_TUI_IMAGE}"
        DESTINATION bin)
if(ENABLE_GTK)
    install(FILES "${CREXX_UI_GTK_IMAGE}" DESTINATION bin)
    install(TARGETS _ui_gtk_native
            LIBRARY DESTINATION bin
            RUNTIME DESTINATION bin)
    install(TARGETS _ui_gtk_native_static ARCHIVE DESTINATION bin/providers)
endif()
install(FILES README.md TERMINAL.md EXTENDING.md DESTINATION share/crexx/ui)
install(DIRECTORY rxpp/ui DESTINATION share/crexx/ui/rxpp)

crexx_finalize_directory_qa_tiers()

set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS ui ui_tui)
if(ENABLE_GTK)
    set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS ui_gtk _ui_gtk_native_static)
endif()
