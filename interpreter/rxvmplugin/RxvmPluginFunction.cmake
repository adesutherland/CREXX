# Functions to add a rxvm plugin target
# Create a dynamic link module
function(add_dynamic_rxvmplugin_target plugin_name)
    cmake_parse_arguments(PARSE_ARGV 1 plugin "" "" "LINK_LIBRARIES")
    set(sources ${plugin_UNPARSED_ARGUMENTS})

    if(NOT sources)
        message(FATAL_ERROR "No source files provided for dynamic plugin ${plugin_name}")
    endif()

    # Create the plugin module
    add_library(${plugin_name} MODULE ${sources}
            ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin/rxvmplugin.h
            ${CMAKE_SOURCE_DIR}/interpreter/rxsignal.h)
    add_dependencies(${plugin_name} rxvmplugin)
    target_include_directories(${plugin_name} PRIVATE .)
    target_include_directories(${plugin_name} PRIVATE ${CMAKE_SOURCE_DIR}/interpreter)
    target_include_directories(${plugin_name} PRIVATE ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin)
    target_include_directories(${plugin_name} PRIVATE ${CMAKE_SOURCE_DIR}/platform)
    # Put consumers such as decnumber first so the linker needs platform only once.
    target_link_libraries(${plugin_name} ${plugin_LINK_LIBRARIES} platform)
    target_compile_definitions(${plugin_name} PRIVATE BUILD_DLL)
    set_target_properties(${plugin_name} PROPERTIES PREFIX "rxvm_")
    set_target_properties(${plugin_name} PROPERTIES SUFFIX ".rxvmplugin")
    set_target_properties(${plugin_name} PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endfunction()

# Create a static link module
function(add_static_rxvmplugin_target plugin_name)
    # Assuming the rest of the source files are passed as additional arguments
    set(sources ${ARGN})

    # Check if sources are provided
    if(NOT sources)
        message(FATAL_ERROR "No source files provided for static plugin ${plugin_name}")
    endif()

    # Create a static library version of the plugin
    add_library(${plugin_name} STATIC ${sources}
            ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin/rxvmplugin.h
            ${CMAKE_SOURCE_DIR}/interpreter/rxsignal.h)
    add_dependencies(${plugin_name} rxvmplugin)
    target_include_directories(${plugin_name} PRIVATE .)
    target_include_directories(${plugin_name} PRIVATE ${CMAKE_SOURCE_DIR}/interpreter)
    target_include_directories(${plugin_name} PRIVATE ${CMAKE_SOURCE_DIR}/interpreter/rxvmplugin)
    target_include_directories(${plugin_name} PRIVATE ${CMAKE_SOURCE_DIR}/platform)
    target_link_libraries(${plugin_name} platform)
    set_target_properties(${plugin_name} PROPERTIES PREFIX "rxvm_")
endfunction()

# Function to configure the linker for a static definition library ensuring the library is linked into the executable
function(configure_linker_for_static_rxvmplugin target pluginId)
    if(MSVC OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC")
        # For Visual Studio Compiler
        if(ARGC GREATER 2)
            set(_crexx_rxvm_factory_id "${ARGV2}")
        else()
            set(_crexx_rxvm_factory_id "${pluginId}")
        endif()
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            set(_crexx_rxvm_plugin_anchor "${_crexx_rxvm_factory_id}_register_rxvm_plugin_")
        else()
            set(_crexx_rxvm_plugin_anchor "_${_crexx_rxvm_factory_id}_register_rxvm_plugin_")
        endif()
        target_link_libraries(${target} ${pluginId})
        target_link_options(${target} PRIVATE "/INCLUDE:${_crexx_rxvm_plugin_anchor}")
    elseif(APPLE)
        # For Apple linkers
        target_link_libraries(${target} "-Wl,-force_load,\"$<TARGET_FILE:${pluginId}>\"")
    else()
        # For GNU-like ELF linkers, including GCC and Clang on Linux
        target_link_libraries(${target} "-Wl,--whole-archive \"$<TARGET_FILE:${pluginId}>\" -Wl,--no-whole-archive")
    endif()
endfunction()
