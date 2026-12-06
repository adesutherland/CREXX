enable_language(CXX)

# The global generated directory contains a text file named "VERSION", which
# shadows the C++ standard header <version> on case-insensitive filesystems.
get_directory_property(_rxvm_jit_orc_includes INCLUDE_DIRECTORIES)
if(_rxvm_jit_orc_includes)
    list(REMOVE_ITEM _rxvm_jit_orc_includes "${CMAKE_BINARY_DIR}/generated")
    set_directory_properties(PROPERTIES INCLUDE_DIRECTORIES "${_rxvm_jit_orc_includes}")
endif()

add_library(rxvm_jit_orc MODULE rxvm_jit_orc.cc)
set_target_properties(rxvm_jit_orc PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
target_compile_definitions(rxvm_jit_orc PRIVATE CREXX_RXVM_JIT_ADJACENT_BACKEND=1)
target_compile_features(rxvm_jit_orc PRIVATE cxx_std_17)
target_include_directories(rxvm_jit_orc PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(rxvm_jit_orc SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})

if(TARGET LLVM)
    target_link_libraries(rxvm_jit_orc PRIVATE LLVM)
else()
    llvm_map_components_to_libnames(_rxvm_jit_orc_llvm_libs orcjit native passes)
    target_link_libraries(rxvm_jit_orc PRIVATE ${_rxvm_jit_orc_llvm_libs})
endif()

crexx_install_targets(rxvm_jit_orc)
