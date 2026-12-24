include_guard(GLOBAL)

option(CREXX_FORGE_LEVEL_L_TOOLS
        "Package pure-Rexx Level L CLI executables via rxforge -O2 native AOT instead of rxcpack"
        OFF)
option(CREXX_FORGE_DEBUG_TOOLS
        "Package pure-Rexx Level L CLI executables via rxforge -O2 in non-sanitizer native Debug builds"
        ON)
option(CREXX_BOOTSTRAP_HOST_TOOLS "Build stripped native host tools when LLVM is available" OFF)
option(CREXX_FORGE_PRODUCTION_RXAS
        "Compile production pure-Rexx rxas to native via rxforge -O2 when available"
        ON)

# Package a linked RXBIN image as a native executable target, either via the
# default rxcpack C byte-array launcher or rxforge -O2 native AOT.
function(crexx_add_packed_executable TARGET_NAME)
    set(options FORGE_BY_DEFAULT NO_GC_PROCS NO_STRIP)
    set(one_value_args IMAGE_STEM IMAGE STEM)
    set(multi_value_args DEPENDS)
    cmake_parse_arguments(
            CREXX_PACK
            "${options}"
            "${one_value_args}"
            "${multi_value_args}"
            ${ARGN})

    if(CREXX_PACK_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
                "crexx_add_packed_executable(${TARGET_NAME}) received unexpected arguments: ${CREXX_PACK_UNPARSED_ARGUMENTS}")
    endif()

    if(CREXX_PACK_IMAGE_STEM)
        set(_image_stem "${CREXX_PACK_IMAGE_STEM}")
        set(_image_rxbin "${CREXX_PACK_IMAGE_STEM}.rxbin")
    elseif(CREXX_PACK_IMAGE)
        set(_image_rxbin "${CREXX_PACK_IMAGE}")
        string(REGEX REPLACE "\\.rxbin$" "" _image_stem "${_image_rxbin}")
    else()
        message(FATAL_ERROR
                "crexx_add_packed_executable(${TARGET_NAME}) requires IMAGE_STEM or IMAGE")
    endif()

    if(CREXX_PACK_STEM)
        set(_launcher_stem "${CREXX_PACK_STEM}")
    else()
        set(_launcher_stem "${_image_stem}-launcher")
    endif()

    string(TOUPPER "${CMAKE_BUILD_TYPE}" _cfg_upper)
    # Make the choice per configuration, including Xcode and Ninja Multi-Config.
    # Instrumented and cross builds must not accidentally execute a target AOT tool.
    set(_forge 0)
    if(TARGET rxforge AND TARGET rxvm_jit_orc AND NOT CREXX_LEVEL_L_STANDALONE
            AND NOT CMAKE_CROSSCOMPILING AND NOT CREXX_ENABLE_ASAN
            AND NOT CREXX_QA_AUDIT_NATIVE_SOURCES AND NOT CMAKE_C_FLAGS MATCHES "fsanitize"
            AND NOT CMAKE_C_FLAGS_${_cfg_upper} MATCHES "fsanitize")
        if(CREXX_FORGE_LEVEL_L_TOOLS OR CREXX_BOOTSTRAP_HOST_TOOLS)
            set(_forge 1)
        elseif(NOT CREXX_PACK_FORGE_BY_DEFAULT OR CREXX_FORGE_PRODUCTION_RXAS)
            set(_forge "$<OR:$<CONFIG:Release,MinSizeRel>,$<AND:$<CONFIG:Debug>,$<BOOL:${CREXX_FORGE_DEBUG_TOOLS}>>>")
        endif()
    endif()

    set(_pack_deps ${CREXX_PACK_DEPENDS})
    set(_pack_input_rxbin "${_image_rxbin}")
    set(_pack_input_stem "${_image_stem}")
    # Only the GC and C-array writers for these sealed inputs run on the
    # ordinary host. The compiler, runtime and static providers linked into
    # the launcher remain the receiver's instrumented products.
    set(_pack_host "")
    if(CREXX_QA_OWNERS AND CREXX_QA_FIXTURE_TREE AND CREXX_QA_AUDIT_NATIVE_SOURCES
            AND TARGET crexx-host-rxlink AND TARGET_NAME MATCHES "^(rxlink|rxas|rxdas)$")
        set(_pack_host "crexx-host-")
    endif()
    if(NOT CREXX_PACK_NO_GC_PROCS AND NOT CREXX_LEVEL_L_STANDALONE)
        get_filename_component(_gc_dir "${_launcher_stem}" DIRECTORY)
        if(_gc_dir)
            file(MAKE_DIRECTORY "${_gc_dir}")
        endif()
        set(_pack_gc_stem "${_launcher_stem}-pack-gc")
        set(_pack_gc_rxbin "${_pack_gc_stem}.rxbin")
        # rxlink bootstraps from its own bytecode even when a reviewed
        # host VM runs that bytecode. Only a changed payload needs repacking.
        set(_gc_command)
        if(TARGET_NAME STREQUAL "rxlink" AND TARGET rxbvm)
            set(_gc_command $<TARGET_FILE:${_pack_host}rxbvm> --no-autoload "${_image_rxbin}" $<TARGET_FILE:${_pack_host}fs> -a)
            set(_gc_deps ${_pack_host}rxbvm ${_pack_host}fs llrxlink_bytecode)
        elseif(TARGET rxlink AND NOT TARGET_NAME STREQUAL "rxlink")
            set(_gc_command $<TARGET_FILE:${_pack_host}rxlink>)
            set(_gc_deps ${_pack_host}rxlink)
        endif()
        if(_gc_command)
            set(_temporary "${_pack_gc_stem}.new.rxbin")
            set(_publish "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/CrexxPublish.cmake")
            crexx_add_tool_command(OUTPUT "${_pack_gc_rxbin}"
                    COMMAND ${_gc_command} -s --no-inline --gc-procs
                            -o "${_temporary}" "${_image_rxbin}"
                    COMMAND "${CMAKE_COMMAND}" "-DINPUT=${_temporary}" "-DOUTPUT=${_pack_gc_rxbin}" -P "${_publish}"
                    DEPENDS ${_gc_deps} "${_image_rxbin}" ${CREXX_PACK_DEPENDS} "${_publish}"
                    VERBATIM)
            set(_pack_input_rxbin "${_pack_gc_rxbin}")
            set(_pack_input_stem "${_pack_gc_stem}")
            set(_pack_deps)
        endif()
    endif()

    add_executable(${TARGET_NAME})
    set_property(TARGET ${TARGET_NAME} PROPERTY CREXX_PACK_INPUT "${_pack_input_rxbin}")
    if(NOT _forge STREQUAL "0")
        get_filename_component(_launcher_dir "${_launcher_stem}" DIRECTORY)
        if(_launcher_dir)
            file(MAKE_DIRECTORY "${_launcher_dir}")
        endif()
        set(_obj_ext "${CMAKE_C_OUTPUT_EXTENSION}")
        if(NOT _obj_ext)
            if(MSVC)
                set(_obj_ext ".obj")
            else()
                set(_obj_ext ".o")
            endif()
        endif()
        set(_forge_main_c "${_launcher_stem}-forge-main.c")
        set(_forge_obj "${_launcher_stem}-forge${_obj_ext}")
        file(GENERATE OUTPUT "${_forge_main_c}" CONTENT
"#include <stdint.h>
struct rxvm_forge_package_v1;
extern const struct rxvm_forge_package_v1 rxforge_pkg_app;
extern int rxvm_forge_entry_main(int argc, char **argv, uint32_t pkg_count,
                                 const struct rxvm_forge_package_v1 *const *pkgs);
int main(int argc, char **argv) {
    const struct rxvm_forge_package_v1 *pkgs[1] = { &rxforge_pkg_app };
    return rxvm_forge_entry_main(argc, argv, 1u, pkgs);
}
")
        set(_forge_provider_deps)
        set(_forge_provider_path "${CMAKE_BINARY_DIR}/bin/providers\;${CMAKE_BINARY_DIR}/bin")
        foreach(_prov_target IN ITEMS fs cstream)
            if(TARGET ${_prov_target})
                list(APPEND _forge_provider_deps ${_prov_target})
                # A selected tool can depend on an imported provider without
                # staging its own copy. Search the declared target's directory.
                crexx_resolve_producer(_provider ${_prov_target})
                get_target_property(_imported_provider ${_provider} IMPORTED)
                if(_imported_provider)
                    string(APPEND _forge_provider_path "\;$<TARGET_FILE_DIR:${_provider}>")
                endif()
            endif()
        endforeach()
        set(_forge_strip_args)
        if(NOT CREXX_PACK_NO_STRIP)
            list(APPEND _forge_strip_args "$<$<OR:$<CONFIG:Release,MinSizeRel>,$<BOOL:${CREXX_BOOTSTRAP_HOST_TOOLS}>>:-s>")
        endif()
        # Expand the optional flag to zero arguments in unstripped builds.
        # Escape the provider separator so the search path stays one argument.
        crexx_add_tool_command(
                OUTPUT "$<${_forge}:${_forge_obj}>"
                COMMAND $<TARGET_FILE:rxforge>
                        -O2 ${_forge_strip_args} --no-stdlib --emit-obj
                        --package-symbol rxforge_pkg_app
                        -l "${CMAKE_BINARY_DIR}/bin"
                        --provider-path "${_forge_provider_path}"
                        -o "${_forge_obj}"
                        "${_pack_input_rxbin}"
                DEPENDS rxforge rxvm_jit_orc "${_pack_input_rxbin}"
                        ${_forge_provider_deps} ${_pack_deps}
                COMMAND_EXPAND_LISTS VERBATIM)
        set_source_files_properties("${_forge_main_c}" PROPERTIES GENERATED TRUE)
        set_source_files_properties("${_forge_obj}" PROPERTIES
                EXTERNAL_OBJECT TRUE
                GENERATED TRUE)
        target_sources(${TARGET_NAME} PRIVATE "$<${_forge}:${_forge_main_c}>" "$<${_forge}:${_forge_obj}>")
        if(NOT CREXX_PACK_NO_STRIP)
            if(APPLE)
                target_link_options(${TARGET_NAME} PRIVATE
                        -Wl,-dead_strip
                        "$<$<CONFIG:Release,MinSizeRel>:-Wl,-x>")
            elseif(MSVC)
                target_link_options(${TARGET_NAME} PRIVATE
                        "$<$<CONFIG:Release,MinSizeRel>:/OPT:REF>"
                        "$<$<CONFIG:Release,MinSizeRel>:/OPT:ICF>")
            elseif(UNIX OR MINGW)
                target_link_options(${TARGET_NAME} PRIVATE
                        -Wl,--gc-sections
                        "$<$<CONFIG:Release,MinSizeRel>:-Wl,-s>")
            endif()
        endif()
    endif()
    if(NOT _forge STREQUAL "1")
        crexx_add_tool_command(
                OUTPUT "$<$<NOT:${_forge}>:${_launcher_stem}.c>"
                COMMAND $<TARGET_FILE:${_pack_host}rxcpack> -o "${_launcher_stem}" "${_pack_input_stem}"
                DEPENDS ${_pack_host}rxcpack "${_pack_input_rxbin}" ${_pack_deps}
                VERBATIM)
        set_source_files_properties("${_launcher_stem}.c" PROPERTIES GENERATED TRUE)
        target_sources(${TARGET_NAME} PRIVATE "$<$<NOT:${_forge}>:${_launcher_stem}.c>")
    endif()
endfunction()
