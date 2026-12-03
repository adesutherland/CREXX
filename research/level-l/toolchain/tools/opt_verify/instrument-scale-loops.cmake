# Shared, exact-source-qualified controlled-loop seams. This intentionally
# handles DO after THEN, semicolons and another controlled DO on the same line.
# It is not a general Rexx parser: callers must qualify source identities and
# review candidate headers in strings/comments and continuation syntax.
function(opt_verify_instrument_loops source owner output)
  set(_header "((^|[ \t;\n])do[ \t]+(while[ \t]+|until[ \t]+|forever|[A-Za-z_][A-Za-z_0-9]*[ \t]*=|[0-9]+)[^;\n]*)")
  string(REGEX REPLACE "${_header}" "\\1; call opt_meter..tick()" _instrumented "${source}")
  # Enumerate original locations in the generated build input itself, not a
  # retained result report. Counting marker replacements also retains multiple
  # headers at one source line, including the nested calibration control.
  string(REPLACE ";" "\\;" _escaped "${source}")
  string(REPLACE "\n" ";" _lines "${_escaped}")
  set(_line 0)
  set(_total 0)
  set(_locations "/* Reviewed loop-body seams (original source locations):\n")
  foreach(_text IN LISTS _lines)
    math(EXPR _line "${_line} + 1")
    string(REGEX REPLACE "${_header}" "\\1 OPT_VERIFY_LOOP_SITE" _marked "${_text}")
    string(REGEX MATCHALL "OPT_VERIFY_LOOP_SITE" _sites "${_marked}")
    list(LENGTH _sites _count)
    if(_count GREATER 0)
      math(EXPR _total "${_total} + ${_count}")
      string(APPEND _locations " * ${owner}:${_line} bodies=${_count}\n")
    endif()
  endforeach()
  if(_total LESS 1)
    message(FATAL_ERROR "scale overlay has no reviewed loop sites: ${owner}")
  endif()
  string(APPEND _locations " * total bodies=${_total}\n */\n")
  set(${output} "${_locations}${_instrumented}" PARENT_SCOPE)
endfunction()
