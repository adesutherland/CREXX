# Optional coarse branch attribution, included by the source-pinned cost owner.
if(NOT _typed_getters)
  message(FATAL_ERROR "branch phases require the reviewed current cleanup source")
endif()
_once("  _costconstructedticks = .int\n" [=[  _costconstructedticks = .int
  _branchphaseinvocations = .int
  _branchphasescope = .string[]
  _branchphasecalls = .int[]
  _branchphaseclosed = .int[]
  _branchphaseticks = .int[]
  _branchquietaccepted = .int[]
  _branchphaseresults = .string[]
  _branchphasetruncated = .int
]=])
_once("    costindex = .int; _costclockon = 0\n" [=[    costindex = .int; _costclockon = 0
    _branchphaseinvocations = 0
    _branchphasetruncated = 0
    assembler setattrs _branchphaseresults,0
    do costindex = 1 to 4; _branchphasescope[costindex] = ''; _branchquietaccepted[costindex] = 0; end
    do costindex = 1 to 12; _branchphasecalls[costindex] = 0; _branchphaseclosed[costindex] = 0; _branchphaseticks[costindex] = 0; end
]=])
string(FIND "${_code}" "  branches: method = .int\n" _begin)
string(FIND "${_code}" "  /** Only a point-proved identical active storage" _end)
if(_begin LESS 0 OR _end LESS _begin)
  message(FATAL_ERROR "branch phase method boundaries changed")
endif()
math(EXPR _size "${_end} - ${_begin}")
string(SUBSTRING "${_code}" ${_begin} ${_size} _branch)
set(_original_branch "${_branch}")
function(_branch_replace old new expected)
  set(_tail "${_branch}")
  set(_count 0)
  while(TRUE)
    string(FIND "${_tail}" "${old}" _at)
    if(_at LESS 0)
      break()
    endif()
    math(EXPR _count "${_count} + 1")
    string(LENGTH "${old}" _length)
    math(EXPR _after "${_at} + ${_length}")
    string(SUBSTRING "${_tail}" ${_after} -1 _tail)
  endwhile()
  if(NOT _count EQUAL expected)
    message(FATAL_ERROR "branch phase anchor expected ${expected}, found ${_count}: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _branch "${_branch}")
  set(_branch "${_branch}" PARENT_SCOPE)
endfunction()
_branch_replace("  branches: method = .int\n" [=[  branches: method = .int
    branchphasebase = .int; branchphasemark = .int; branchphasebegin = .int
    branchquietbegin = .int; branchquerybegin = .int; branchquietresult = .int
    _branchphaseinvocations = _branchphaseinvocations + 1
    if _branchphaseinvocations > 4 then assembler signal 'ERROR','branch phase invocation bound'
    _branchphasescope[_branchphaseinvocations] = _phase
    branchphasebase = (_branchphaseinvocations - 1) * 3
    _branchphasecalls[branchphasebase + 1] = _branchphasecalls[branchphasebase + 1] + 1
    branchphasebegin = costclock()
]=] 1)
_branch_replace("if quiet(item) = 0 then iterate\n" [=[branchphasemark = costclock()
      _branchphaseticks[branchphasebase + 1] = _branchphaseticks[branchphasebase + 1] + branchphasemark - branchphasebegin
      _branchphasecalls[branchphasebase + 2] = _branchphasecalls[branchphasebase + 2] + 1
      branchquietbegin = branchphasemark
      branchquietresult = quiet(item)
      branchphasemark = costclock()
      _branchphaseticks[branchphasebase + 2] = _branchphaseticks[branchphasebase + 2] + branchphasemark - branchquietbegin
      _branchphaseclosed[branchphasebase + 2] = _branchphaseclosed[branchphasebase + 2] + 1
      _branchquietaccepted[_branchphaseinvocations] = _branchquietaccepted[_branchphaseinvocations] + (branchquietresult <> 0)
      branchphasebegin = branchphasemark
      if branchquietresult = 0 then iterate
]=] 2)
foreach(_kind flags integer)
  if(_kind STREQUAL "flags")
    set(_indent "        ")
    set(_variable outcome)
    set(_query "outcome = pointflags(item.id(),left.bank(),left.index(),mask)")
  else()
    set(_indent "      ")
    set(_variable possible)
    set(_query "possible = pointinteger(item.id(),left.bank(),left.index(),right.index())")
  endif()
  set(_old "${_indent}if settle(1) = 0 then return 0\n${_indent}${_query}\n${_indent}if settle() = 0 then return 0\n")
  set(_new "${_indent}branchphasemark = costclock()\n${_indent}_branchphaseticks[branchphasebase + 1] = _branchphaseticks[branchphasebase + 1] + branchphasemark - branchphasebegin\n${_indent}_branchphasecalls[branchphasebase + 3] = _branchphasecalls[branchphasebase + 3] + 1\n${_indent}branchquerybegin = branchphasemark\n${_old}${_indent}branchphasemark = costclock()\n${_indent}_branchphaseticks[branchphasebase + 3] = _branchphaseticks[branchphasebase + 3] + branchphasemark - branchquerybegin\n${_indent}_branchphaseclosed[branchphasebase + 3] = _branchphaseclosed[branchphasebase + 3] + 1\n${_indent}branchphasebegin = branchphasemark\n${_indent}if _branchphaseresults[0] < 16 then _branchphaseresults[_branchphaseresults[0] + 1] = 'BRANCH_RESULT|invocation=' || _branchphaseinvocations || '|kind=${_kind}|value=' || ${_variable}\n${_indent}else _branchphasetruncated = 1\n")
  _branch_replace("${_old}" "${_new}" 1)
endforeach()
_branch_replace("    return 1\n" [=[    branchphasemark = costclock()
    _branchphaseticks[branchphasebase + 1] = _branchphaseticks[branchphasebase + 1] + branchphasemark - branchphasebegin
    _branchphaseclosed[branchphasebase + 1] = _branchphaseclosed[branchphasebase + 1] + 1
    return 1
]=] 1)
string(REPLACE "${_original_branch}" "${_branch}" _code "${_code}")
_once("    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks\n" [=[    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks
    branchinvocation = .int; branchsection = .int; branchat = .int; branchname = .string
    do branchinvocation = 1 to _branchphaseinvocations
      do branchsection = 1 to 3
        branchname = 'scan-rewrite'
        if branchsection = 2 then branchname = 'quiet'
        if branchsection = 3 then branchname = 'point-settle'
        branchat = (branchinvocation - 1) * 3 + branchsection
        diagnostics[diagnostics[0] + 1] = 'BRANCH_PHASE|invocation=' || branchinvocation || '|scope=' || _branchphasescope[branchinvocation] || '|section=' || branchname || '|attempted=' || _branchphasecalls[branchat] || '|closed=' || _branchphaseclosed[branchat] || '|ticks=' || _branchphaseticks[branchat]
      end
      diagnostics[diagnostics[0] + 1] = 'BRANCH_QUIET|invocation=' || branchinvocation || '|accepted=' || _branchquietaccepted[branchinvocation]
    end
    do branchat = 1 to _branchphaseresults[0]; diagnostics[diagnostics[0] + 1] = _branchphaseresults[branchat]; end
    diagnostics[diagnostics[0] + 1] = 'BRANCH_RESULTS|truncated=' || _branchphasetruncated
]=])
