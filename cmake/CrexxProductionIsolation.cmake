include_guard(GLOBAL)

function(_crexx_production_directories directory)
    get_property(_binary DIRECTORY "${directory}" PROPERTY BINARY_DIR)
    set_property(GLOBAL APPEND PROPERTY CREXX_PRODUCTION_DIRECTORIES "${directory}\t${_binary}")
    get_property(_children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(_child IN LISTS _children)
        _crexx_production_directories("${_child}")
    endforeach()
endfunction()

# Record the actual configured directories, including EXCLUDE_FROM_ALL children.
# The regression inspects their generated rules and test/install registrations;
# it does not recurse into unrelated scratch builds created by other QA tests.
function(crexx_register_production_isolation)
    if(CREXX_BUILD_RESEARCH_COMPILERS OR CREXX_BUILD_TARGET_IO OR CREXX_BUILD_RXIR_POC OR
       CREXX_ENABLE_NATIVE_SSA_KERNEL_CONTROL OR CREXX_ENABLE_OWNERSHIP_KERNEL_CONTROL OR
       CREXX_ENABLE_LIVENESS_CURRENT_CONTROL OR CREXX_RXVM_JIT_TEST)
        return()
    endif()
    _crexx_production_directories("${CMAKE_SOURCE_DIR}")
    get_property(_directories GLOBAL PROPERTY CREXX_PRODUCTION_DIRECTORIES)
    string(JOIN "\n" _text ${_directories})
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/production-directories.tsv" CONTENT "${_text}\n")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME production_research_isolation
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/tests/check_production_isolation.py"
            --build "${CMAKE_BINARY_DIR}")
    set_tests_properties(production_research_isolation PROPERTIES
        CREXX_PREP_NONE TRUE LABELS "repository;cmake;essential" TIMEOUT 60)
endfunction()
