# Exercise the production tools directly. This gate needs no matrix images,
# application libraries, external plugins or experimental compilers.
set(_tools rxc rxas rxdas rxlink rxbvm)
if(TARGET rxtvm)
    list(APPEND _tools rxtvm)
endif()
add_dependencies(qa-prep-optimizer-focused ${_tools})
set(_paths)
foreach(_tool IN LISTS _tools)
    string(TOUPPER "${_tool}" _key)
    list(APPEND _paths "-D${_key}=$<TARGET_FILE:${_tool}>")
endforeach()

foreach(_mode IN ITEMS O0 O1 O2 compiler)
    set(_name optimizer_focused_${_mode})
    add_test(NAME ${_name}
        COMMAND "${CMAKE_COMMAND}" ${_paths} "-DMODE=${_mode}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/${_mode}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/check_focused.cmake")
    set_tests_properties(${_name} PROPERTIES
        LABELS "optimizer-focused;optimizer-parity;rxas;regression"
        CREXX_PREP_TARGETS "${_tools}" TIMEOUT 180)
endforeach()
crexx_finalize_directory_qa_tiers()
