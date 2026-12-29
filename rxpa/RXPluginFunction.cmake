# Functions to add a plugin target
function(_crexx_configure_rxpa_plugin_target target)
    if(TARGET CREXX::RXPA)
        target_link_libraries(${target} PRIVATE CREXX::RXPA)
    elseif(TARGET crexx_rxpa_sdk)
        target_link_libraries(${target} PRIVATE crexx_rxpa_sdk)
    else()
        # Compatibility path for existing source-tree users that include this
        # helper before the RXPA SDK target exists.
        target_include_directories(${target} PRIVATE
                "${CMAKE_SOURCE_DIR}/rxpa"
                "${CMAKE_BINARY_DIR}/generated")
    endif()
endfunction()

function(_crexx_set_dynamic_plugin_output target)
    if(DEFINED CREXX_RXPA_PLUGIN_OUTPUT_DIRECTORY AND
       NOT CREXX_RXPA_PLUGIN_OUTPUT_DIRECTORY STREQUAL "")
        set(_crexx_plugin_output "${CREXX_RXPA_PLUGIN_OUTPUT_DIRECTORY}")
    else()
        set(_crexx_plugin_output "${CMAKE_CURRENT_BINARY_DIR}/bin")
    endif()
    set_target_properties(${target} PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY "${_crexx_plugin_output}"
            RUNTIME_OUTPUT_DIRECTORY "${_crexx_plugin_output}")
endfunction()

# Attach a native-host export after the effective plugin output path is known.
# Alternate providers may publish the same identity into isolated directories.
function(_crexx_export_rxpa_contract target provider_id)
    if(CMAKE_CROSSCOMPILING)
        return()
    elseif(CREXX_QA_AUDIT_NATIVE_SOURCES AND TARGET crexx-host-rxpa-contract)
        # The exporter dlopens the newly built provider. An ordinary host
        # cannot initialise ASan after process startup on macOS.
        set(tool rxpa-contract)
    elseif(TARGET crexx-host-rxpa-contract)
        set(tool crexx-host-rxpa-contract)
    elseif(TARGET CREXX::rxpa-contract)
        set(tool CREXX::rxpa-contract)
    elseif(TARGET rxpa-contract OR CMAKE_SOURCE_DIR STREQUAL CREXX_SOURCE_DIR)
        set(tool rxpa-contract)
    else()
        # Standalone projects may include the legacy helper without the SDK.
        return()
    endif()
    set(directory "$<TARGET_FILE_DIR:${target}>/contracts")
    set(output "${directory}/${provider_id}.rxbin")
    set_property(TARGET ${target} PROPERTY CREXX_RXPA_CONTRACT "${output}")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "$<TARGET_FILE:${tool}>")
    # Callers can relocate the plugin after this helper returns. Defer the
    # BYPRODUCTS declaration until those final target properties are visible.
    cmake_language(EVAL CODE
        "cmake_language(DEFER CALL _crexx_attach_rxpa_export [[${target}]] [[${provider_id}]] [[${tool}]])")
endfunction()

function(_crexx_attach_rxpa_export target provider_id tool)
    if(WIN32)
        set(kind RUNTIME)
    else()
        set(kind LIBRARY)
    endif()
    get_target_property(base ${target} ${kind}_OUTPUT_DIRECTORY)
    set(byproducts)
    if(CMAKE_CONFIGURATION_TYPES)
        foreach(cfg IN LISTS CMAKE_CONFIGURATION_TYPES)
            string(TOUPPER "${cfg}" upper)
            get_target_property(dir ${target} ${kind}_OUTPUT_DIRECTORY_${upper})
            if(NOT dir)
                set(dir "${base}")
                if(NOT base MATCHES "[$]<")
                    string(APPEND dir "/${cfg}")
                endif()
            endif()
            list(APPEND byproducts "$<$<CONFIG:${cfg}>:${dir}/contracts/${provider_id}.rxbin>")
        endforeach()
    else()
        set(byproducts "${base}/contracts/${provider_id}.rxbin")
    endif()
    set(directory "$<TARGET_FILE_DIR:${target}>/contracts")
    set(output "${directory}/${provider_id}.rxbin")
    add_custom_command(TARGET ${target} POST_BUILD BYPRODUCTS ${byproducts}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${directory}"
        COMMAND "$<TARGET_FILE:${tool}>" --rxbin --provider "${provider_id}"
                "$<TARGET_FILE:${target}>" -o "${output}"
        VERBATIM COMMENT "Exporting RXPA declarations for ${provider_id}")
endfunction()

# Build a provider's registration table with the host toolchain for a static
# or foreign target. The adapter references the table in the static archive.
# The exporter loads this host adapter only, never the target's runtime image.
function(add_rxpa_decl_contract_target target provider_id)
    if(CMAKE_CROSSCOMPILING)
        message(FATAL_ERROR "Configure the RXPA declaration-table project with a host C toolchain")
    endif()
    add_library(${target}_table STATIC ${ARGN})
    _crexx_configure_rxpa_plugin_target(${target}_table)
    target_compile_definitions(${target}_table PRIVATE BUILD_DLL DECL_ONLY RXPA_CONTRACT_TABLE "PLUGIN_ID=${provider_id}")
    set_target_properties(${target}_table PROPERTIES POSITION_INDEPENDENT_CODE ON)
    add_library(${target} MODULE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/contract_table_adapter.c")
    _crexx_configure_rxpa_plugin_target(${target})
    target_compile_definitions(${target} PRIVATE BUILD_DLL)
    target_link_libraries(${target} PRIVATE ${target}_table)
    set_target_properties(${target} PROPERTIES PREFIX "" OUTPUT_NAME "${provider_id}" SUFFIX ".rxplugin"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${target}"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${target}")
    _crexx_export_rxpa_contract(${target} "${provider_id}")
endfunction()

# Create a dynamic link module
function(add_dynamic_plugin_target plugin_name)
    # A test or alternate implementation may deliberately publish the stable
    # identity of another provider while retaining a distinct CMake target.
    cmake_parse_arguments(RXPA_PLUGIN "NO_CONTRACT" "PROVIDER_ID" "" ${ARGN})
    set(sources ${RXPA_PLUGIN_UNPARSED_ARGUMENTS})
    if(RXPA_PLUGIN_PROVIDER_ID)
        set(_crexx_plugin_id "${RXPA_PLUGIN_PROVIDER_ID}")
    else()
        set(_crexx_plugin_id "rx${plugin_name}")
    endif()

    if(NOT sources)
        message(FATAL_ERROR "No source files provided for dynamic rxpa plugin ${plugin_name}")
    endif()

    # Create the plugin module
    add_library(${plugin_name} MODULE ${sources})
    _crexx_configure_rxpa_plugin_target(${plugin_name})
    target_compile_definitions(${plugin_name} PRIVATE BUILD_DLL)
    target_compile_definitions(${plugin_name} PRIVATE "PLUGIN_ID=${_crexx_plugin_id}")
    if(RXPA_PLUGIN_PROVIDER_ID)
        set_target_properties(${plugin_name} PROPERTIES
                PREFIX "" OUTPUT_NAME "${_crexx_plugin_id}")
    else()
        set_target_properties(${plugin_name} PROPERTIES PREFIX "rx")
    endif()
    set_target_properties(${plugin_name} PROPERTIES SUFFIX ".rxplugin")
    _crexx_set_dynamic_plugin_output(${plugin_name})

    if(NOT RXPA_PLUGIN_NO_CONTRACT)
        _crexx_export_rxpa_contract(${plugin_name} "${_crexx_plugin_id}")
    endif()
endfunction()

# Create a static link module - declaration only
function(add_decl_plugin_target plugin_name)
    # Assuming the rest of the source files are passed as additional arguments
    set(sources ${ARGN})

    if(NOT sources)
        message(FATAL_ERROR "No source files provided for static rxpa plugin decl ${plugin_name}")
    endif()

    # Create a static library version of the plugin declaration
    add_library(${plugin_name}_decl STATIC ${sources})
    _crexx_configure_rxpa_plugin_target(${plugin_name}_decl)
    target_compile_definitions(${plugin_name}_decl PRIVATE "PLUGIN_ID=rx${plugin_name}")
    target_compile_definitions(${plugin_name}_decl PRIVATE "DECL_ONLY")
    set_target_properties(${plugin_name}_decl PROPERTIES PREFIX "rx")
endfunction()

# Create a static link module - declaration and definition/implementation
function(add_static_plugin_target plugin_name)
    # A static provider can use a stable provider identity which differs from
    # its CMake target name (for example when the natural target name is
    # already occupied by a core library).
    cmake_parse_arguments(RXPA_PLUGIN "" "PROVIDER_ID" "" ${ARGN})
    set(sources ${RXPA_PLUGIN_UNPARSED_ARGUMENTS})
    if(RXPA_PLUGIN_PROVIDER_ID)
        set(_crexx_plugin_id "${RXPA_PLUGIN_PROVIDER_ID}")
    else()
        set(_crexx_plugin_id "rx${plugin_name}")
    endif()

    if(NOT sources)
        message(FATAL_ERROR "No source files provided for static rxpa plugin ${plugin_name}")
    endif()

    # Create a static library version of the plugin
    add_library(${plugin_name}_static STATIC ${sources})
    _crexx_configure_rxpa_plugin_target(${plugin_name}_static)
    target_compile_definitions(${plugin_name}_static PRIVATE "PLUGIN_ID=${_crexx_plugin_id}")
    if(RXPA_PLUGIN_PROVIDER_ID)
        set_target_properties(${plugin_name}_static PROPERTIES
                PREFIX "" OUTPUT_NAME "${_crexx_plugin_id}_static")
    else()
        set_target_properties(${plugin_name}_static PROPERTIES PREFIX "rx")
    endif()
endfunction()

function(_crexx_target_artifact_filename out_var target default_prefix default_suffix)
    get_property(_has_prefix TARGET ${target} PROPERTY PREFIX SET)
    if(_has_prefix)
        get_property(_prefix TARGET ${target} PROPERTY PREFIX)
    else()
        set(_prefix "${default_prefix}")
    endif()
    get_property(_has_name TARGET ${target} PROPERTY OUTPUT_NAME SET)
    if(_has_name)
        get_property(_name TARGET ${target} PROPERTY OUTPUT_NAME)
    else()
        set(_name "${target}")
    endif()
    get_property(_has_suffix TARGET ${target} PROPERTY SUFFIX SET)
    if(_has_suffix)
        get_property(_suffix TARGET ${target} PROPERTY SUFFIX)
    else()
        set(_suffix "${default_suffix}")
    endif()
    set(${out_var} "${_prefix}${_name}${_suffix}" PARENT_SCOPE)
endfunction()

# Publish a dynamic/static RXPA pair as one declarative provider.  The stable
# provider ID is both the PLUGIN_ID compiled into the targets and the canonical
# artifact stem: <id>.rxplugin for dynamic loading and <id>.a/.lib for native
# packaging.  The historical <id>_static.a/.lib archive remains available for
# compatibility with existing consumers.
function(add_rxpa_provider_package plugin_name)
    cmake_parse_arguments(RXPA_PROVIDER "INSTALL" "OUTPUT_DIRECTORY;PROVIDER_ID;ENGINE_ID"
        "LINK_TARGETS;LINK_FILES;RUNTIME_TARGETS;BACKEND_TARGETS;RUNTIME_FILES;RUNTIME_SEARCH_DIRECTORIES;SYSTEM_LIBS" ${ARGN})
    set(_crexx_dynamic_target ${plugin_name})
    set(_crexx_static_target ${plugin_name}_static)
    if(RXPA_PROVIDER_PROVIDER_ID)
        set(_crexx_provider_id "${RXPA_PROVIDER_PROVIDER_ID}")
    else()
        set(_crexx_provider_id "rx${plugin_name}")
    endif()
    if(RXPA_PROVIDER_OUTPUT_DIRECTORY)
        set(_crexx_provider_dir "${RXPA_PROVIDER_OUTPUT_DIRECTORY}")
    else()
        set(_crexx_provider_dir "${CMAKE_BINARY_DIR}/bin/providers")
    endif()

    if(NOT TARGET ${_crexx_dynamic_target} OR
       NOT TARGET ${_crexx_static_target})
        message(FATAL_ERROR
                "add_rxpa_provider_package(${plugin_name}) requires both dynamic and static targets")
    endif()

    _crexx_target_artifact_filename(_crexx_dynamic_filename ${_crexx_dynamic_target}
            "${CMAKE_SHARED_MODULE_PREFIX}" "${CMAKE_SHARED_MODULE_SUFFIX}")
    _crexx_target_artifact_filename(_crexx_static_filename ${_crexx_static_target}
            "${CMAKE_STATIC_LIBRARY_PREFIX}" "${CMAKE_STATIC_LIBRARY_SUFFIX}")
    set(_crexx_provider_dynamic "${_crexx_provider_dir}/${_crexx_dynamic_filename}")
    set(_crexx_provider_static
            "${_crexx_provider_dir}/${_crexx_provider_id}${CMAKE_STATIC_LIBRARY_SUFFIX}")
    set(_crexx_provider_static_compat "${_crexx_provider_dir}/${_crexx_static_filename}")
    set(_crexx_provider_static_outputs "${_crexx_provider_static}")
    if(NOT _crexx_provider_static_compat STREQUAL _crexx_provider_static)
        list(APPEND _crexx_provider_static_outputs "${_crexx_provider_static_compat}")
    endif()

    file(MAKE_DIRECTORY "${_crexx_provider_dir}")
    # This helper owned the version-1 sidecar in older build trees.  Remove
    # that exact generated artifact so an incremental build/install cannot
    # accidentally republish the retired discovery mechanism.
    file(REMOVE "${_crexx_provider_dir}/${_crexx_provider_id}.rxprovider")
    add_custom_command(TARGET ${_crexx_dynamic_target} POST_BUILD
            BYPRODUCTS "${_crexx_provider_dynamic}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                    "${_crexx_provider_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "$<TARGET_FILE:${_crexx_dynamic_target}>"
                    "${_crexx_provider_dynamic}"
            VERBATIM)
    set(_crexx_static_copy_commands
            COMMAND ${CMAKE_COMMAND} -E make_directory
                    "${_crexx_provider_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "$<TARGET_FILE:${_crexx_static_target}>"
                    "${_crexx_provider_static}")
    if(NOT _crexx_provider_static_compat STREQUAL _crexx_provider_static)
        list(APPEND _crexx_static_copy_commands
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "$<TARGET_FILE:${_crexx_static_target}>"
                        "${_crexx_provider_static_compat}")
    endif()
    add_custom_command(TARGET ${_crexx_static_target} POST_BUILD
            BYPRODUCTS ${_crexx_provider_static_outputs}
            ${_crexx_static_copy_commands}
            VERBATIM)
    set_property(TARGET ${_crexx_dynamic_target} PROPERTY
            CREXX_RXPA_PROVIDER_DYNAMIC "${_crexx_provider_dynamic}")
    set_property(TARGET ${_crexx_static_target} PROPERTY
            CREXX_RXPA_PROVIDER_STATIC "${_crexx_provider_static}")
    set_property(TARGET ${_crexx_static_target} PROPERTY
            CREXX_RXPA_PROVIDER_STATIC_COMPAT "${_crexx_provider_static_compat}")
    set_property(TARGET ${_crexx_static_target} PROPERTY
            CREXX_RXPA_PROVIDER_FILES "${_crexx_provider_dynamic};${_crexx_provider_static_outputs}")
    if(RXPA_PROVIDER_LINK_TARGETS OR RXPA_PROVIDER_LINK_FILES OR RXPA_PROVIDER_RUNTIME_TARGETS OR RXPA_PROVIDER_SYSTEM_LIBS)
        set(_package_input "${CMAKE_CURRENT_BINARY_DIR}/${_crexx_provider_id}-package-$<CONFIG>.cmake")
        set(_package_content "set(provider \"${_crexx_provider_id}\")\nset(output \"${_crexx_provider_dir}\")\nset(platform \"${CMAKE_SYSTEM_NAME}\")\nset(arch \"${CMAKE_SYSTEM_PROCESSOR}\")\nset(engine \"${RXPA_PROVIDER_ENGINE_ID}\")\n")
        foreach(_syslib IN LISTS RXPA_PROVIDER_SYSTEM_LIBS)
            string(REPLACE "\\" "\\\\" _syslib_escaped "${_syslib}")
            string(REPLACE "\"" "\\\"" _syslib_escaped "${_syslib_escaped}")
            string(APPEND _package_content "list(APPEND system_libs \"${_syslib_escaped}\")\n")
        endforeach()
        foreach(_target IN LISTS RXPA_PROVIDER_LINK_TARGETS)
            string(APPEND _package_content "list(APPEND link_files \"$<TARGET_LINKER_FILE:${_target}>\")\n")
        endforeach()
        # INTERFACE packages (for example PkgConfig::GTK3) have no linker file.
        # Their concrete import/archive paths use the same manifest entries.
        foreach(_file IN LISTS RXPA_PROVIDER_LINK_FILES)
            string(APPEND _package_content "list(APPEND link_files \"${_file}\")\n")
        endforeach()
        foreach(_target IN LISTS RXPA_PROVIDER_RUNTIME_TARGETS)
            string(APPEND _package_content "list(APPEND runtime_files \"$<TARGET_FILE:${_target}>\")\n")
            get_target_property(_type ${_target} TYPE)
            if(_type STREQUAL "SHARED_LIBRARY")
                string(APPEND _package_content "list(APPEND runtime_files \"$<TARGET_LINKER_FILE:${_target}>\")\n")
                if(NOT WIN32)
                    string(APPEND _package_content "list(APPEND runtime_files \"$<TARGET_SONAME_FILE:${_target}>\")\n")
                endif()
            endif()
        endforeach()
        foreach(_file IN LISTS RXPA_PROVIDER_RUNTIME_FILES)
            string(APPEND _package_content "list(APPEND runtime_files \"${_file}\")\n")
        endforeach()
        foreach(_directory IN LISTS RXPA_PROVIDER_RUNTIME_SEARCH_DIRECTORIES)
            string(APPEND _package_content "list(APPEND runtime_search_directories \"${_directory}\")\n")
        endforeach()
        foreach(_target IN LISTS RXPA_PROVIDER_BACKEND_TARGETS)
            string(REGEX REPLACE "^ggml-" "" _backend "${_target}")
            string(APPEND _package_content "list(APPEND backend_files \"${_backend}|$<TARGET_FILE:${_target}>\")\n")
        endforeach()
        file(GENERATE OUTPUT "${_package_input}" CONTENT "${_package_content}")
        set(_package_outputs "${_crexx_provider_dir}/${_crexx_provider_id}.native.json")
        if(RXPA_PROVIDER_BACKEND_TARGETS)
            list(APPEND _package_outputs "${_crexx_provider_dir}/${_crexx_provider_id}.runtime.json")
        endif()
        set(_package_files ${RXPA_PROVIDER_RUNTIME_FILES} ${RXPA_PROVIDER_LINK_FILES})
        foreach(_target IN LISTS RXPA_PROVIDER_LINK_TARGETS)
            list(APPEND _package_files "$<TARGET_LINKER_FILE:${_target}>")
        endforeach()
        foreach(_target IN LISTS RXPA_PROVIDER_RUNTIME_TARGETS RXPA_PROVIDER_BACKEND_TARGETS)
            list(APPEND _package_files "$<TARGET_FILE:${_target}>")
        endforeach()
        set(_package_provider_file_deps)
        if(CMAKE_GENERATOR MATCHES "^Ninja")
            set(_package_provider_file_deps
                "${_crexx_provider_dynamic}" ${_crexx_provider_static_outputs})
        endif()
        add_custom_command(OUTPUT ${_package_outputs}
            COMMAND ${CMAKE_COMMAND} "-DINPUT=${_package_input}"
                -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/WriteProviderPackage.cmake"
            DEPENDS "${_package_input}" ${_package_files}
                "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/WriteProviderPackage.cmake"
                "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/RuntimePackagePaths.cmake"
                ${_package_provider_file_deps}
                ${_crexx_dynamic_target} ${_crexx_static_target}
                ${RXPA_PROVIDER_LINK_TARGETS} ${RXPA_PROVIDER_RUNTIME_TARGETS}
            VERBATIM
            COMMENT "Generating ${_crexx_provider_id} provider package metadata")
        add_custom_target(${plugin_name}_runtime_package ALL DEPENDS ${_package_outputs})
    endif()
    if(CMAKE_GENERATOR MATCHES "^Ninja")
        add_custom_target(${plugin_name}_provider_package
            DEPENDS ${_crexx_dynamic_target} ${_crexx_static_target}
                    "${_crexx_provider_dynamic}" ${_crexx_provider_static_outputs}
                    ${_package_outputs})
    else()
        # Makefile and multi-config IDE generators do not create file rules from
        # POST_BUILD BYPRODUCTS. Order strictly after both library targets so
        # there is never a concurrent writer, then repair any missing copy.
        add_custom_target(${plugin_name}_provider_package
            COMMAND ${CMAKE_COMMAND} -E make_directory
                    "${_crexx_provider_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "$<TARGET_FILE:${_crexx_dynamic_target}>"
                    "${_crexx_provider_dynamic}"
            ${_crexx_static_copy_commands}
            DEPENDS ${_package_outputs}
            VERBATIM)
        add_dependencies(${plugin_name}_provider_package
            ${_crexx_dynamic_target} ${_crexx_static_target})
    endif()
    if(TARGET ${plugin_name}_runtime_package)
        add_dependencies(${plugin_name}_provider_package ${plugin_name}_runtime_package)
        if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
            add_dependencies(${plugin_name}_runtime_package
                ${_crexx_dynamic_target} ${_crexx_static_target})
        endif()
    endif()
    if(RXPA_PROVIDER_INSTALL)
        get_target_property(contract "${_crexx_dynamic_target}" CREXX_RXPA_CONTRACT)
        if(contract)
            install(FILES "${contract}" DESTINATION bin/contracts)
        endif()
        # Install the declared pair directly from targets, so missing stale
        # POST_BUILD copies cannot change a package's identity.
        install(FILES "$<TARGET_FILE:${_crexx_dynamic_target}>"
            "$<TARGET_FILE:${_crexx_static_target}>" DESTINATION bin/providers)
        install(FILES "$<TARGET_FILE:${_crexx_static_target}>"
            DESTINATION bin/providers RENAME "${_crexx_provider_id}${CMAKE_STATIC_LIBRARY_SUFFIX}")
        set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS
            "${plugin_name}_provider_package")
        if(_package_outputs)
            set_property(GLOBAL APPEND PROPERTY CREXX_INSTALLED_PRODUCT_TARGETS
                "${plugin_name}_runtime_package")
            install(CODE "set(provider_manifest \"${_crexx_provider_dir}/${_crexx_provider_id}.native.json\")
include(\"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/InstallProviderPackage.cmake\")")
        endif()
    endif()
endfunction()

# Function to configure the linker for a static declaration library ensuring the library is linked into the executable
function(configure_linker_for_decl_lib target pluginId)
    # Linker flags containing a target path do not give Unix generators a
    # relink dependency. Keep both build order and archive freshness explicit.
    add_dependencies(${target} ${pluginId}_decl)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS
        "$<TARGET_FILE:${pluginId}_decl>")
    if(MSVC OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
        # For Visual Studio Compiler
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            set(_crexx_plugin_init_symbol "rx${pluginId}_init_")
        else()
            set(_crexx_plugin_init_symbol "_rx${pluginId}_init_")
        endif()
        target_link_libraries(${target} ${pluginId}_decl)
        target_link_options(${target} PRIVATE "/INCLUDE:${_crexx_plugin_init_symbol}")
    elseif(APPLE)
        # For Apple linkers
        target_link_libraries(${target} "-Wl,-force_load,\"$<TARGET_FILE:${pluginId}_decl>\"")
    else()
        # For GNU-like ELF linkers, including GCC and Clang on Linux
        target_link_libraries(${target} "-Wl,--whole-archive \"$<TARGET_FILE:${pluginId}_decl>\" -Wl,--no-whole-archive")
    endif()
endfunction()

# Function to configure the linker for a static definition library ensuring the library is linked into the executable
function(configure_linker_for_static_lib target pluginId)
    add_dependencies(${target} ${pluginId}_static)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS
        "$<TARGET_FILE:${pluginId}_static>")
    cmake_parse_arguments(RXPA_STATIC_LINK "" "PROVIDER_ID" "" ${ARGN})
    if(RXPA_STATIC_LINK_PROVIDER_ID)
        set(_crexx_static_provider_id "${RXPA_STATIC_LINK_PROVIDER_ID}")
    else()
        set(_crexx_static_provider_id "rx${pluginId}")
    endif()
    if(MSVC OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
        # For Visual Studio Compiler
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            set(_crexx_plugin_init_symbol "${_crexx_static_provider_id}_init_")
        else()
            set(_crexx_plugin_init_symbol "_${_crexx_static_provider_id}_init_")
        endif()
        target_link_libraries(${target} ${pluginId}_static)
        target_link_options(${target} PRIVATE "/INCLUDE:${_crexx_plugin_init_symbol}")
    elseif(APPLE)
        # For Apple linkers
        target_link_libraries(${target} "-Wl,-force_load,\"$<TARGET_FILE:${pluginId}_static>\"")
    else()
        # For GNU-like ELF linkers, including GCC and Clang on Linux
        target_link_libraries(${target} "-Wl,--whole-archive \"$<TARGET_FILE:${pluginId}_static>\" -Wl,--no-whole-archive")
    endif()
endfunction()


# Function to configure the linker for a static definition library ensuring the library is linked into the executable
function(configure_linker_for_static_lib_rel target dirId pluginId)
    add_dependencies(${target} ${pluginId}_static)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS
        "$<TARGET_FILE:${pluginId}_static>")
    if(MSVC OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
        # For Visual Studio Compiler
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            set(_crexx_plugin_init_symbol "rx${pluginId}_init_")
        else()
            set(_crexx_plugin_init_symbol "_rx${pluginId}_init_")
        endif()
        target_link_libraries(${target} ${pluginId}_static)
        target_link_options(${target} PRIVATE "/INCLUDE:${_crexx_plugin_init_symbol}")
    elseif(APPLE)
        # For Apple linkers
        target_link_libraries(${target} "-Wl,-force_load,\"$<TARGET_FILE:${pluginId}_static>\"")
    else()
        # For GNU-like ELF linkers, including GCC and Clang on Linux
        target_link_libraries(${target} "-Wl,--whole-archive \"$<TARGET_FILE:${pluginId}_static>\" -Wl,--no-whole-archive")
    endif()
endfunction()
