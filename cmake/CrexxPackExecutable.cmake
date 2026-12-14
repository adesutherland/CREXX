include_guard(GLOBAL)

option(CREXX_FORGE_LEVEL_L_TOOLS
        "Package pure-Rexx Level L CLI executables via rxforge -O2 native AOT instead of rxcpack"
        OFF)

# Package a linked RXBIN image as a native executable target, either via the
# default rxcpack C byte-array launcher or opt-in rxforge -O2 native AOT.
function(crexx_add_packed_executable TARGET_NAME)
    set(options)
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

    if(CREXX_FORGE_LEVEL_L_TOOLS
            AND TARGET rxforge
            AND TARGET rxvm_jit_orc
            AND NOT CREXX_LEVEL_L_STANDALONE)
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
        foreach(_prov_target IN ITEMS fs cstream llcontract)
            if(TARGET ${_prov_target})
                list(APPEND _forge_provider_deps ${_prov_target})
            endif()
        endforeach()
        add_custom_command(
                OUTPUT "${_forge_obj}"
                COMMAND $<TARGET_FILE:rxforge>
                        -O2 --no-stdlib --emit-obj
                        --package-symbol rxforge_pkg_app
                        -l "${CMAKE_BINARY_DIR}/bin"
                        --provider-path "${CMAKE_BINARY_DIR}/bin/providers;${CMAKE_BINARY_DIR}/bin"
                        -o "${_forge_obj}"
                        "${_image_rxbin}"
                DEPENDS rxforge rxvm_jit_orc "${_image_rxbin}"
                        ${_forge_provider_deps} ${CREXX_PACK_DEPENDS}
                VERBATIM)
        set_source_files_properties("${_forge_main_c}" PROPERTIES GENERATED TRUE)
        set_source_files_properties("${_forge_obj}" PROPERTIES
                EXTERNAL_OBJECT TRUE
                GENERATED TRUE)
        add_executable(${TARGET_NAME} "${_forge_main_c}" "${_forge_obj}")
    else()
        add_custom_command(
                OUTPUT "${_launcher_stem}.c"
                COMMAND $<TARGET_FILE:rxcpack> -o "${_launcher_stem}" "${_image_stem}"
                DEPENDS rxcpack "${_image_rxbin}" ${CREXX_PACK_DEPENDS}
                VERBATIM)
        add_executable(${TARGET_NAME} "${_launcher_stem}.c")
    endif()
endfunction()
