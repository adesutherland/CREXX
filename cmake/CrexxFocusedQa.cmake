# These are selections of ordinary tests. Neither target is part of ALL.
add_custom_target(qa-prep-nightly)
add_dependencies(qa-prep-nightly qa-prep-smoke qa-prep-compiler-import-regressions)
foreach(_family IN ITEMS qa-prep-compiler-exits qa-prep-examples)
    if(TARGET "${_family}")
        add_dependencies(qa-prep-nightly "${_family}")
    endif()
endforeach()

add_custom_target(qa-prep-optimizer-focused)
add_subdirectory(tests/rxas_optimizer)

# Deferred C frontend checks include the older compiler harnesses whose
# imports and runtime modules are supplied from the product bin directory.
add_custom_target(qa-prep-legacy-rxc)
add_dependencies(qa-prep-legacy-rxc crexx_test_driver rxc rxc-c compiler_exit_bin
    rxas rxlink rxvm rxbvm library classlib rxfnsc rxfnsg cstream)
if(TARGET rxtvm)
    add_dependencies(qa-prep-legacy-rxc rxtvm)
endif()

function(_crexx_focused_qa name)
    set(_configuration)
    if(CMAKE_CONFIGURATION_TYPES)
        set(_configuration -C "$<CONFIG>")
    endif()
    add_custom_target(qa-${name}
        COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${CMAKE_BINARY_DIR}"
            ${_configuration} --parallel "${CREXX_QA_CTEST_JOBS}"
            --output-on-failure --no-tests=error ${ARGN}
        DEPENDS qa-prep-${name}
        USES_TERMINAL VERBATIM)
endfunction()

_crexx_focused_qa(optimizer-focused --label-regex "^optimizer-focused$")
_crexx_focused_qa(legacy-rxc --label-regex "^legacy-rxc$")
_crexx_focused_qa(nightly --label-regex "^(essential|smoke|comprehensive)$"
    --label-exclude "^extended-qa$")
