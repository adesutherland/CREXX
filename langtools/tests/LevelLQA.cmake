# Resolve dependencies from the test in its owning directory (CMake 3.24).
foreach(_panel level-l level-l-deep)
  add_custom_target(qa-prep-${_panel})
  add_custom_target(qa-${_panel}
    COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${CMAKE_BINARY_DIR}" -C "$<CONFIG>"
      --parallel "${CREXX_QA_CTEST_JOBS}" --no-tests=error --output-on-failure
      --label-regex "^qa-${_panel}$"
    DEPENDS qa-prep-${_panel} USES_TERMINAL VERBATIM)
endforeach()

function(levell_select_qa profile)
  set(_panels level-l-deep)
  if(profile STREQUAL "focused")
    list(APPEND _panels level-l)
  elseif(NOT profile STREQUAL "deep")
    message(FATAL_ERROR "Unknown Level L QA profile ${profile}")
  endif()
  foreach(_name IN LISTS ARGN)
    get_property(_prep TEST "${_name}" PROPERTY CREXX_PREP_TARGETS)
    if(NOT _prep)
      message(FATAL_ERROR "Missing Level L QA test or preparation targets for ${_name}")
    endif()
    foreach(_panel IN LISTS _panels)
      set_property(TEST "${_name}" APPEND PROPERTY LABELS "qa-${_panel}")
      add_dependencies(qa-prep-${_panel} ${_prep})
    endforeach()
  endforeach()
endfunction()
