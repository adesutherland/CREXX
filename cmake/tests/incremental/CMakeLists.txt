cmake_minimum_required(VERSION 3.24)
project(IncrementalFixture C)

set(CMAKE_C_STANDARD 99)
add_library(crexx_build_identity OBJECT identity.c)
target_compile_definitions(crexx_build_identity PRIVATE FIXTURE_SHA="${FIXTURE_SHA}")
add_executable(rxc compiler.c $<TARGET_OBJECTS:crexx_build_identity>)
target_compile_definitions(rxc PRIVATE REAL_COMPILER="${REAL_RXC}" FIXTURE_FLAG=${FIXTURE_FLAG})

add_executable(crexx-import-image IMPORTED)
set_target_properties(crexx-import-image PROPERTIES IMPORTED_LOCATION "${PROJECTOR}")
set(CREXX_IMPORT_PROJECTOR crexx-import-image)
include("${HELPERS}/CrexxToolDependencies.cmake")
include("${HELPERS}/CrexxImportRoots.cmake")

function(compile_source name root)
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/${name}.crexx")
    set(recipe OUTPUT "${name}.rxas"
        COMMAND "$<TARGET_FILE:rxc>" --no-exe-import -x -i "${root}"
            -o "${name}" "${input}"
        DEPENDS rxc "${input}" ${ARGN} COMMENT "compile ${name}" VERBATIM)
    if(BASELINE)
        add_custom_command(${recipe})
    else()
        crexx_add_tool_command(${recipe})
    endif()
endfunction()

function(assemble name source)
    add_custom_command(OUTPUT "${name}.rxbin" COMMAND "${RXAS}" -o "${name}" "${source}"
        DEPENDS "${RXAS}" "${source}" COMMENT "assemble ${name}" VERBATIM)
endfunction()

# Only the caller imports the providers. Keep arith's own search root empty
# so that a previous build cannot become an undeclared source of declarations.
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/empty")
set(import_dir "${CMAKE_BINARY_DIR}/imports")
file(MAKE_DIRECTORY "${import_dir}")
compile_source(arith "${CMAKE_BINARY_DIR}/empty")
assemble(arith arith.rxas)
assemble(api "${CMAKE_CURRENT_SOURCE_DIR}/api.rxas")
set(images "${CMAKE_BINARY_DIR}/api.rxbin" "${CMAKE_BINARY_DIR}/arith.rxbin")
if(BASELINE)
    set(imports "${import_dir}/api.rxbin" "${import_dir}/arith.rxbin")
    add_custom_command(OUTPUT ${imports}
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${images} "${import_dir}"
        DEPENDS ${images} COMMENT "stage imports" VERBATIM)
else()
    crexx_add_import_root(fixture-imports DIRECTORY "${import_dir}" FILES ${images}
        OUTPUT_VARIABLE imports COMMENT "stage imports")
endif()
compile_source(caller "${import_dir}" ${imports})
assemble(caller caller.rxas)
add_custom_command(OUTPUT program.rxbin
    COMMAND "${RXLINK}" -o program.rxbin caller.rxbin api.rxbin arith.rxbin
    DEPENDS "${RXLINK}" caller.rxbin ${images} COMMENT "link program" VERBATIM)
add_custom_target(product ALL DEPENDS program.rxbin)
if(NOT BASELINE)
    # Model a separate compiler selected by a stable dispatcher.
    add_executable(rxc-b IMPORTED)
    set_property(TARGET rxc-b PROPERTY IMPORTED_LOCATION "${REAL_RXC}")
    crexx_define_tool_stamp(rxc-b)
    crexx_define_tool_stamp(rxc)
endif()

# Compilers with exits execute library procedures while parsing the source.
if(RUNTIME)
    crexx_add_import_root(exit-imports DIRECTORY "${CMAKE_BINARY_DIR}/exit-imports"
        FILES "${RUNTIME}/library.rxbin" "${RUNTIME}/rxcexits.rxbin")
endif()
