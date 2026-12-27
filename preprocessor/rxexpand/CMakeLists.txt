set(RXPPE_BUILD_ROOT "${CMAKE_CURRENT_BINARY_DIR}/rxppe")
set(RXPPE_IMPORT_ROOT "${RXPPE_BUILD_ROOT}/imports")
set(RXPPE_GRAMMAR_RXAS "${RXPPE_BUILD_ROOT}/rxexpandgrammar.rxas")
set(RXPPE_GRAMMAR_RXBIN "${RXPPE_BUILD_ROOT}/rxexpandgrammar.rxbin")
set(RXPPE_RXAS "${RXPPE_BUILD_ROOT}/rxexpand.rxas")
set(RXPPE_RXBIN "${RXPPE_BUILD_ROOT}/rxexpand.rxbin")
set(RXPPE_LINKED "${RXPPE_BUILD_ROOT}/rxexpand-linked.rxbin")

crexx_add_tool_command(
  OUTPUT "${RXPPE_GRAMMAR_RXBIN}"
  BYPRODUCTS "${RXPPE_GRAMMAR_RXAS}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${RXPPE_BUILD_ROOT}"
  COMMAND ${CMAKE_COMMAND}
    -DLEVEL_L=$<TARGET_FILE:rxlang>
    -DSPEC=${CMAKE_CURRENT_SOURCE_DIR}/rxexpand.rxl
    -DOUTPUT=${RXPPE_GRAMMAR_RXAS}
    -DFORMAT=rxas
    -P ${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake
  COMMAND $<TARGET_FILE:rxas> -o "${RXPPE_BUILD_ROOT}/rxexpandgrammar"
    "${RXPPE_GRAMMAR_RXAS}"
  DEPENDS rxlang rxas
    "${CMAKE_CURRENT_SOURCE_DIR}/rxexpand.rxl"
    ${CMAKE_SOURCE_DIR}/langtools/cmake/generate.cmake
  VERBATIM)

crexx_add_import_root(rxppe_imports
  DIRECTORY "${RXPPE_IMPORT_ROOT}"
  OUTPUT_VARIABLE RXPPE_IMPORT_FILES
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
        "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
        "${CMAKE_BINARY_DIR}/bin/rexxscript.rxbin"
        "${RXPPE_GRAMMAR_RXBIN}"
  DEPENDS library rxfnsl rexxscript "${RXPPE_GRAMMAR_RXBIN}")

crexx_add_tool_command(
  OUTPUT "${RXPPE_RXBIN}"
  BYPRODUCTS "${RXPPE_RXAS}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${RXPPE_BUILD_ROOT}"
  COMMAND $<TARGET_FILE:rxc> -x --no-exe-import
    -i "${RXPPE_IMPORT_ROOT}"
    -o "${RXPPE_BUILD_ROOT}/rxexpand"
    "${CMAKE_CURRENT_SOURCE_DIR}/rxppe.crexx"
  COMMAND $<TARGET_FILE:rxas> -o "${RXPPE_BUILD_ROOT}/rxexpand"
    "${RXPPE_RXAS}"
  DEPENDS rxc rxas rxppe_imports ${RXPPE_IMPORT_FILES}
    "${CMAKE_CURRENT_SOURCE_DIR}/rxppe.crexx"
  VERBATIM)

# Script macros call RexxScript, which uses the Classic runtime and codecs.
set(RXPPE_LIBRARIES
  "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin"
  "${CMAKE_BINARY_DIR}/bin/library.rxbin"
  "${CMAKE_BINARY_DIR}/bin/classlib.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxfnsc.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rxunicode-core.rxbin"
  "${CMAKE_BINARY_DIR}/bin/rexxscript.rxbin")
crexx_add_tool_command(
  OUTPUT "${RXPPE_LINKED}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${RXPPE_BUILD_ROOT}/rxexpand-linked"
    "${RXPPE_RXBIN}" "${RXPPE_GRAMMAR_RXBIN}" ${RXPPE_LIBRARIES}
  DEPENDS rxlink rxfnsl library classlib rxfnsc rxunicode_core rexxscript
    "${RXPPE_RXBIN}" "${RXPPE_GRAMMAR_RXBIN}" ${RXPPE_LIBRARIES}
  VERBATIM)

set(RXPPE_RUNTIME "${CMAKE_BINARY_DIR}/bin/rxexpand.rxbin")
set(RXPPE_GRAMMAR_RUNTIME "${CMAKE_BINARY_DIR}/bin/rxexpandgrammar.rxbin")
add_custom_command(
  OUTPUT "${RXPPE_RUNTIME}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${RXPPE_LINKED}" "${RXPPE_RUNTIME}"
  DEPENDS "${RXPPE_LINKED}"
  VERBATIM)
add_custom_command(
  OUTPUT "${RXPPE_GRAMMAR_RUNTIME}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${RXPPE_GRAMMAR_RXBIN}" "${RXPPE_GRAMMAR_RUNTIME}"
  DEPENDS "${RXPPE_GRAMMAR_RXBIN}"
  VERBATIM)
add_custom_target(rxexpand_runtime
  DEPENDS "${RXPPE_RUNTIME}" "${RXPPE_GRAMMAR_RUNTIME}")

set(RXPPE_DRIVER_BUILD_ROOT "${CMAKE_CURRENT_BINARY_DIR}/rxppe-driver")
set(RXPPE_DRIVER_IMPORT_ROOT "${RXPPE_DRIVER_BUILD_ROOT}/imports")
set(RXPPE_DRIVER_RXAS "${RXPPE_DRIVER_BUILD_ROOT}/rxppe.rxas")
set(RXPPE_DRIVER_RXBIN "${RXPPE_DRIVER_BUILD_ROOT}/rxppe.rxbin")
crexx_add_import_root(rxppe_driver_imports
  DIRECTORY "${RXPPE_DRIVER_IMPORT_ROOT}"
  OUTPUT_VARIABLE RXPPE_DRIVER_IMPORT_FILES
  FILES "${CMAKE_BINARY_DIR}/bin/library.rxbin"
        "${CMAKE_BINARY_DIR}/bin/rxfs.rxplugin"
  DEPENDS library fs)
crexx_add_tool_command(
  OUTPUT "${RXPPE_DRIVER_RXBIN}"
  BYPRODUCTS "${RXPPE_DRIVER_RXAS}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${RXPPE_DRIVER_BUILD_ROOT}"
  COMMAND $<TARGET_FILE:rxc-b> --no-exe-import
    -i "${RXPPE_DRIVER_IMPORT_ROOT}"
    -o "${RXPPE_DRIVER_BUILD_ROOT}/rxppe"
    "${CMAKE_CURRENT_SOURCE_DIR}/rxppe-driver.crexx"
  COMMAND $<TARGET_FILE:rxas> -o "${RXPPE_DRIVER_BUILD_ROOT}/rxppe"
    "${RXPPE_DRIVER_RXAS}"
  DEPENDS rxc-b rxas rxppe_driver_imports ${RXPPE_DRIVER_IMPORT_FILES}
    "${CMAKE_CURRENT_SOURCE_DIR}/rxppe-driver.crexx"
  VERBATIM)
set(RXPPE_DRIVER_LINKED "${RXPPE_DRIVER_BUILD_ROOT}/rxppe-linked.rxbin")
crexx_add_tool_command(
  OUTPUT "${RXPPE_DRIVER_LINKED}"
  COMMAND $<TARGET_FILE:rxlink> -s -o "${RXPPE_DRIVER_BUILD_ROOT}/rxppe-linked"
    "${RXPPE_DRIVER_RXBIN}" "${CMAKE_BINARY_DIR}/bin/library.rxbin"
  DEPENDS rxlink library "${RXPPE_DRIVER_RXBIN}" "${CMAKE_BINARY_DIR}/bin/library.rxbin"
  VERBATIM)
add_custom_target(rxppe_driver DEPENDS "${RXPPE_DRIVER_LINKED}")

# The crexx driver needs this launcher at run time. Package its image directly
# so a clean build never has to invoke crexx to produce its own prerequisite.
crexx_add_tool_command(
  OUTPUT "${RXPPE_DRIVER_BUILD_ROOT}/rxppe.c"
  COMMAND $<TARGET_FILE:rxcpack> -o "${RXPPE_DRIVER_BUILD_ROOT}/rxppe"
    "${RXPPE_DRIVER_BUILD_ROOT}/rxppe-linked"
  DEPENDS rxcpack "${RXPPE_DRIVER_LINKED}"
  VERBATIM)
add_executable(rxppe "${RXPPE_DRIVER_BUILD_ROOT}/rxppe.c")
configure_linker_for_static_lib(rxppe fs)
target_link_libraries(rxppe rxvml rxpashim)
# The embedded RexxScript runtime uses the filesystem and Classic stream
# providers even when the first input has no script macros.
add_dependencies(rxppe rxexpand_runtime rxpp_support_files rxvme rxc rxas
  fs_provider_package cstream_provider_package id_provider_package
  _platform_provider_package _keyaccess_provider_package)
add_custom_target(rxppe_native DEPENDS rxppe)
crexx_install_targets(rxppe)
crexx_install_bytecode(rxexpand_runtime "${RXPPE_RUNTIME}")
crexx_install_bytecode(rxexpand_runtime "${RXPPE_GRAMMAR_RUNTIME}")
