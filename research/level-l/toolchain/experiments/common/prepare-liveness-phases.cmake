# Optional coarse pass CPU observation. Never compose with capture/counts/audit.
if(LIVENESS_CAPTURE OR LIVENESS_COUNTS OR LIVENESS_AUDIT)
  message(FATAL_ERROR "liveness phase clocks require a separate diagnostic image")
endif()
_once("  _costconstructedticks = .int\n" [=[  _costconstructedticks = .int
  _livephaseinvocations = .int
  _livephasescope = .string[]
  _livephasecalls = .int[]
  _livephaseclosed = .int[]
  _livephaseticks = .int[]
]=])
_once("    costindex = .int; _costclockon = 0\n" [=[    costindex = .int; _costclockon = 0
    _livephaseinvocations = 0
    do costindex = 1 to 4; _livephasescope[costindex] = ''; end
    do costindex = 1 to 20; _livephasecalls[costindex] = 0; _livephaseclosed[costindex] = 0; _livephaseticks[costindex] = 0; end
]=])
string(FIND "${_code}" "  liveness: method = .int\n" _start)
string(FIND "${_code}" "  /** Pay the actual duplicate-search frontier" _end)
if(_start LESS 0 OR _end LESS _start)
  message(FATAL_ERROR "liveness phase method boundaries changed")
endif()
math(EXPR _length "${_end} - ${_start}")
string(SUBSTRING "${_code}" ${_start} ${_length} _original_live)
set(_live "${_original_live}")
function(_live_once old new)
  string(FIND "${_live}" "${old}" _at)
  if(_at LESS 0)
    message(FATAL_ERROR "liveness phase seam missing: ${old}")
  endif()
  string(LENGTH "${old}" _length)
  math(EXPR _after "${_at} + ${_length}")
  string(SUBSTRING "${_live}" ${_after} -1 _tail)
  string(FIND "${_tail}" "${old}" _again)
  if(NOT _again EQUAL -1)
    message(FATAL_ERROR "liveness phase seam repeated: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _live "${_live}")
  set(_live "${_live}" PARENT_SCOPE)
endfunction()
_live_once("    catalog = .llrxascatalog..catalog(); indexref = _cfg.index(); index = dereference indexref\n" [=[    _livephaseinvocations = _livephaseinvocations + 1
    if _livephaseinvocations > 4 then assembler signal 'ERROR','liveness phase invocation bound'
    _livephasescope[_livephaseinvocations] = _phase
    livephasebase = (_livephaseinvocations - 1) * 5; livephasemark = .int; livephaseresult = .int
    _livephasecalls[livephasebase + 1] = _livephasecalls[livephasebase + 1] + 1
    livephasebegin = costclock()
    catalog = .llrxascatalog..catalog(); indexref = _cfg.index(); index = dereference indexref
]=])
set(_boundaries
  "    /* Only a retained definite definition of an eligible scalar can consume\n"
  "    _access = .llirgraph..access(indexref,'rxas.cleanup.closed-owned.v1',_entries,lllimits..remaining(_bytelimit,_bytes),lllimits..remaining(_worklimit,_work))\n"
  "    _readcensus = .llirgraph..readcensus(indexref,reference _access,lllimits..remaining(_worklimit,_work),lllimits..remaining(_bytelimit,_bytes))\n"
  "    _live = index.accessliveness(reference _access,lllimits..remaining(_worklimit,_work),lllimits..remaining(_bytelimit,_bytes))\n")
set(_phase 0)
foreach(_boundary IN LISTS _boundaries)
  math(EXPR _phase "${_phase} + 1")
  math(EXPR _next "${_phase} + 1")
  set(_marker "    livephasemark = costclock(); _livephaseticks[livephasebase + ${_phase}] = _livephaseticks[livephasebase + ${_phase}] + livephasemark - livephasebegin\n    _livephaseclosed[livephasebase + ${_phase}] = _livephaseclosed[livephasebase + ${_phase}] + 1\n    _livephasecalls[livephasebase + ${_next}] = _livephasecalls[livephasebase + ${_next}] + 1; livephasebegin = livephasemark\n")
  _live_once("${_boundary}" "${_marker}${_boundary}")
endforeach()
_live_once("    return settle()\n" [=[    livephaseresult = settle()
    livephasemark = costclock(); _livephaseticks[livephasebase + 5] = _livephaseticks[livephasebase + 5] + livephasemark - livephasebegin
    _livephaseclosed[livephasebase + 5] = _livephaseclosed[livephasebase + 5] + 1
    return livephaseresult
]=])
string(REPLACE "${_original_live}" "${_live}" _code "${_code}")
_once("    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks\n" [=[    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks
    liveinvocation = .int; livesection = .int; livephaseat = .int; livesectionname = .string
    do liveinvocation = 1 to _livephaseinvocations
      do livesection = 1 to 5
        select
          when livesection = 1 then livesectionname = 'census'
          when livesection = 2 then livesectionname = 'discard-settle'
          when livesection = 3 then livesectionname = 'access'
          when livesection = 4 then livesectionname = 'readcensus'
          otherwise livesectionname = 'live-settle'
        end
        livephaseat = (liveinvocation - 1) * 5 + livesection
        diagnostics[diagnostics[0] + 1] = 'LIVENESS_PHASE|invocation=' || liveinvocation || '|scope=' || _livephasescope[liveinvocation] || '|section=' || livesectionname || '|attempted=' || _livephasecalls[livephaseat] || '|closed=' || _livephaseclosed[livephaseat] || '|ticks=' || _livephaseticks[livephaseat]
      end
    end
]=])
