# Minimum CMake version requirement
cmake_minimum_required(VERSION 3.24)

# Project name declaration (optional for subdirectories)
project(CREXX_PLUGIN_ARCHITECTURE)

find_package(Threads REQUIRED)

# The bootstrap declaration exporter consumes the registration ABI and the
# binutils field parser/writer directly. It runs before any Rexx tool exists.
add_executable(rxpa-contract contract_main.c contract_capture.c contract_rxas.c contract_rxbin.c)
target_compile_features(rxpa-contract PRIVATE c_std_99)
target_link_libraries(rxpa-contract PRIVATE rxbin ${CMAKE_DL_LIBS})
set_target_properties(rxpa-contract PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
install(TARGETS rxpa-contract EXPORT CREXXTargets RUNTIME DESTINATION bin)
set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS rxpa-contract)

# The native driver consumes generic .native.json packages even without llama.
# Reuse the existing shared validator/copier unchanged; its JSON header is the
# pinned MIT-licensed single-header dependency retained in this core source.
add_executable(crexx-provider-package
        "${CMAKE_SOURCE_DIR}/lib/plugins/llama/provider_package.cpp"
        "${CMAKE_SOURCE_DIR}/binutils/rxsha256.c")
target_compile_features(crexx-provider-package PRIVATE cxx_std_17)
if(MSVC)
    # Validator failures use C++ exceptions and owned streams/argv. Preserve
    # their destructors even when the product's global flags omit /EHsc.
    target_compile_options(crexx-provider-package PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
endif()
# This standalone C++ tool needs no generated cREXX headers. On case-insensitive
# filesystems generated/VERSION otherwise shadows the standard <version> header.
set_target_properties(crexx-provider-package PROPERTIES INCLUDE_DIRECTORIES
        "${CMAKE_CURRENT_SOURCE_DIR}/vendor;${CMAKE_SOURCE_DIR}/binutils/include")
target_compile_definitions(crexx-provider-package PRIVATE
        CREXX_LLAMA_PLATFORM="${CMAKE_SYSTEM_NAME}"
        CREXX_LLAMA_ARCH="${CMAKE_SYSTEM_PROCESSOR}")
if(WIN32)
    target_link_libraries(crexx-provider-package PRIVATE shell32)
endif()
set_target_properties(crexx-provider-package PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
if(MINGW)
    # This is the first mandatory C++ executable in the parser-free core.
    # Stage the selected GNU compiler's runtime alongside it, so native package
    # validation also works with an isolated/system-only Windows PATH.
    get_filename_component(_crexx_cxx_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(_runtime IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        execute_process(COMMAND "${CMAKE_CXX_COMPILER}" "-print-file-name=${_runtime}"
                OUTPUT_VARIABLE _runtime_path OUTPUT_STRIP_TRAILING_WHITESPACE
                RESULT_VARIABLE _runtime_query)
        if(NOT _runtime_query EQUAL 0 OR NOT IS_ABSOLUTE "${_runtime_path}" OR
           NOT EXISTS "${_runtime_path}")
            set(_runtime_path "${_crexx_cxx_bin}/${_runtime}")
        endif()
        if(EXISTS "${_runtime_path}")
            set_property(TARGET crexx-provider-package APPEND PROPERTY
                    LINK_DEPENDS "${_runtime_path}")
            add_custom_command(TARGET crexx-provider-package POST_BUILD
                    BYPRODUCTS "${CMAKE_BINARY_DIR}/bin/${_runtime}"
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_runtime_path}"
                            "${CMAKE_BINARY_DIR}/bin/${_runtime}"
                    VERBATIM)
            install(FILES "${_runtime_path}" DESTINATION bin)
        endif()
    endforeach()
endif()
install(TARGETS crexx-provider-package RUNTIME DESTINATION bin)
install(FILES vendor/nlohmann/LICENSE vendor/nlohmann/provenance.json
        DESTINATION share/crexx/licenses/nlohmann-json)

# Build library for the RX Plugin Architecture
add_library(rxpa STATIC rxpa.c rxpa.h crexxpa.h)
target_link_libraries(rxpa PUBLIC Threads::Threads)

# Public header-only development surface for external dynamic RXPA plugins.
# Dynamic plugins receive their callbacks from the VM at load time and do not
# link the internal rxpa archive.
add_library(crexx_rxpa_sdk INTERFACE)
add_library(CREXX::RXPA ALIAS crexx_rxpa_sdk)
set_target_properties(crexx_rxpa_sdk PROPERTIES EXPORT_NAME RXPA)
target_include_directories(crexx_rxpa_sdk INTERFACE
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}>
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/rxpa>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/generated>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/rxpa>)

install(TARGETS crexx_rxpa_sdk EXPORT CREXXTargets)
install(FILES contract_table_adapter.c DESTINATION "${CREXX_CMAKE_PACKAGE_INSTALL_DIR}")
install(FILES crexxpa.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/rxpa")
install(FILES "${CMAKE_SOURCE_DIR}/platform/rxinteger.h"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/platform")
# Keep direct `-I<prefix>/include/rxpa` consumers self-contained while the
# imported target also exposes the canonical top-level generated header.
install(FILES "${CMAKE_BINARY_DIR}/generated/crexx_version.h"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/rxpa")

# rxpa is linked into shared objects such as libcrexxsaa on ELF platforms.
set_target_properties(rxpa PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Published products owned by this component.
crexx_install_targets(rxpa)
