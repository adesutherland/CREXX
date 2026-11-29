cmake_minimum_required(VERSION 3.24)
# Private observation image; the ordinary owning source is never edited.
foreach(_argument INPUT TRANSFER_OUTPUT DRIVER_INPUT PLAIN_OUTPUT DIAGNOSTIC_OUTPUT)
  if(NOT DEFINED ${_argument})
    message(FATAL_ERROR "ownership real generation requires ${_argument}")
  endif()
endforeach()
file(READ "${INPUT}" _source)
string(SHA256 _identity "${_source}")
# A source change needs an affected seam review, not a best-effort transform.
if(NOT _identity STREQUAL "ea24bdc41b902b9b6afb42eefcb9c69b9aa84683fe18d1212d7bc94fcf33bcf8" AND
   NOT _identity STREQUAL "219595674ad4387b8d5b01fe28880e8d2df2dcf70db5b862b7f01a09479f0fc4")
  message(FATAL_ERROR "ownership real owning transfer source changed; review observation seams")
endif()
string(FIND "${_source}" "ownershipfact: class\n" _begin)
string(FIND "${_source}" "/** One canonical CALL cause" _end)
if(_begin LESS 0 OR _end LESS _begin)
  message(FATAL_ERROR "ownership real class boundaries missing")
endif()
string(SUBSTRING "${_source}" 0 ${_begin} _prefix)
math(EXPR _length "${_end} - ${_begin}")
string(SUBSTRING "${_source}" ${_begin} ${_length} _code)
string(SUBSTRING "${_source}" ${_end} -1 _suffix)
function(_replace old new expected)
  set(_tail "${_code}")
  set(_count 0)
  string(LENGTH "${old}" _length)
  while(TRUE)
    string(FIND "${_tail}" "${old}" _position)
    if(_position LESS 0)
      break()
    endif()
    math(EXPR _count "${_count} + 1")
    math(EXPR _after "${_position} + ${_length}")
    string(SUBSTRING "${_tail}" ${_after} -1 _tail)
  endwhile()
  if(NOT _count EQUAL expected)
    message(FATAL_ERROR "ownership real anchor expected ${expected}, found ${_count}: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _result "${_code}")
  set(_code "${_result}" PARENT_SCOPE)
endfunction()

# Append fields at the end of this private receiver's existing attributes.
_replace("  _observations = .int\n  *: factory" [=[  _observations = .int
  _diagcounts = .int[]
  _diagticks = .int[]
  _diagclockon = .int
  _diagstarted = .int
  _diagready = .int
  _diagrequest = .binary
  _diagfinal = .binary
  *: factory]=] 1)
_replace("    _identityfree = 1; _ingressfree = 1; _observations = -1\n" [=[    _identityfree = 1; _ingressfree = 1; _observations = -1
    diagindex = .int
    do diagindex = 1 to 24; _diagcounts[diagindex] = 0; end
    do diagindex = 1 to 5; _diagticks[diagindex] = 0; end
    _diagclockon = 0; _diagready = 0
]=] 1)
_replace("    if profile.linkedcontext() then _observations" "    _diagstarted = diagclock()\n    if profile.linkedcontext() then _observations" 1)
_replace("      item = body.record(i); why = residualreason(item)" "      _diagcounts[1] = _diagcounts[1] + 1\n      item = body.record(i); why = residualreason(item)" 1)
_replace("    call rootinventory()\n" "    _diagticks[1] = diagclock() - _diagstarted\n    call rootinventory()\n" 1)
_replace("    arg bank = .string, index = .int\n    i = .int\n    do i = 1 to _rootbanks[0]" "    arg bank = .string, index = .int\n    _diagcounts[5] = _diagcounts[5] + 1\n    i = .int\n    do i = 1 to _rootbanks[0]" 1)
_replace("      if _rootbanks[i] = bank & _rootindices[i] = index then return i" "      _diagcounts[6] = _diagcounts[6] + 1\n      if _rootbanks[i] = bank & _rootindices[i] = index then return i" 1)
_replace("    i = _rootbanks[0] + 1; _rootbanks[i] = bank; _rootindices[i] = index" "    _diagcounts[7] = _diagcounts[7] + 1\n    i = _rootbanks[0] + 1; _rootbanks[i] = bank; _rootindices[i] = index" 1)
_replace("      n = _copyfrom[0] + 1; _copyfrom[n] = source; _copyto[n] = destination" "      _diagcounts[11] = _diagcounts[11] + 1\n      n = _copyfrom[0] + 1; _copyfrom[n] = source; _copyto[n] = destination" 1)
_replace("      n = _payloadfrom[0] + 1; _payloadfrom[n] = source; _payloadto[n] = destination" "      _diagcounts[10] = _diagcounts[10] + 1\n      n = _payloadfrom[0] + 1; _payloadfrom[n] = source; _payloadto[n] = destination" 1)
_replace("      n = _aliasfrom[0] + 1; _aliasfrom[n] = destination; _aliasto[n] = source" "      _diagcounts[9] = _diagcounts[9] + 1\n      n = _aliasfrom[0] + 1; _aliasfrom[n] = destination; _aliasto[n] = source" 1)
_replace("    arg referenceid = .int\n    if referenceid = 0" "    arg referenceid = .int\n    _diagcounts[8] = _diagcounts[8] + 1\n    if referenceid = 0" 1)

# Work only on the reviewed rootinventory method for local loop observations.
string(FIND "${_code}" "  rootinventory: method = .void\n" _begin)
string(FIND "${_code}" "  remainingwork: method = .int\n" _end)
string(SUBSTRING "${_code}" 0 ${_begin} _before_inventory)
math(EXPR _length "${_end} - ${_begin}")
string(SUBSTRING "${_code}" ${_begin} ${_length} _inventory)
string(SUBSTRING "${_code}" ${_end} -1 _after_inventory)
set(_code "${_inventory}")
_replace("  rootinventory: method = .void\n" "  rootinventory: method = .void\n    _diagstarted = diagclock()\n" 1)
_replace("      item = body.record(i); instruction = profile.instruction(item.id())" "      _diagcounts[2] = _diagcounts[2] + 1\n      item = body.record(i); instruction = profile.instruction(item.id())" 1)
_replace("        view = instruction.ref(j)" "        _diagcounts[3] = _diagcounts[3] + 1\n        view = instruction.ref(j)" 3)
_replace("        ownedaction = instruction.action(j);" "        _diagcounts[4] = _diagcounts[4] + 1\n        ownedaction = instruction.action(j);" 1)
_replace("      call rootcall(_calloperations[i],_callflags[i])" "      _diagcounts[21] = _diagcounts[21] + 1\n      call rootcall(_calloperations[i],_callflags[i])" 1)
_replace("        if _rootbanks[i] = 'locals' &" "        _diagcounts[22] = _diagcounts[22] + 1\n        if _rootbanks[i] = 'locals' &" 1)
_replace("    changed = 1\n    do while changed & _status = 'building'" [=[    _diagticks[2] = diagclock() - _diagstarted
    _diagstarted = diagclock(); call diagseed()
    _diagticks[5] = diagclock() - _diagstarted
    _diagstarted = diagclock()
    changed = 1
    do while changed & _status = 'building']=] 1)
_replace("      changed = 0\n" "      _diagcounts[12] = _diagcounts[12] + 1\n      changed = 0\n" 1)
_replace("        destination = _aliasfrom[i]; source = _aliasto[i]" "        _diagcounts[14] = _diagcounts[14] + 1\n        destination = _aliasfrom[i]; source = _aliasto[i]" 1)
_replace("        if _rootpayload[i] > _rootvalues[i]" "        _diagcounts[13] = _diagcounts[13] + 1\n        if _rootpayload[i] > _rootvalues[i]" 1)
_replace("          if _rootowned[j] = 0 | _rootidentity[j] = 0 then iterate" "          _diagcounts[17] = _diagcounts[17] + 1\n          if _rootowned[j] = 0 | _rootidentity[j] = 0 then iterate" 1)
_replace("        source = _payloadfrom[i]; destination = _payloadto[i]" "        _diagcounts[15] = _diagcounts[15] + 1\n        source = _payloadfrom[i]; destination = _payloadto[i]" 1)
_replace("        source = _copyfrom[i]; destination = _copyto[i]" "        _diagcounts[16] = _diagcounts[16] + 1\n        source = _copyfrom[i]; destination = _copyto[i]" 1)
_replace("changed = 1; end" "changed = 1; _diagcounts[18] = _diagcounts[18] + 1; end" 14)
_replace("    do i = 1 to _returnnodes[0]\n" [=[    _diagticks[3] = diagclock() - _diagstarted
    _diagstarted = diagclock(); call diagfinish()
    _diagticks[5] = _diagticks[5] + diagclock() - _diagstarted
    _diagstarted = diagclock()
    do i = 1 to _returnnodes[0]
]=] 1)
_replace("      node = _returnnodes[i]" "      _diagcounts[19] = _diagcounts[19] + 1\n      node = _returnnodes[i]" 1)
_replace("      if _rootowned[i] then iterate" "      _diagcounts[20] = _diagcounts[20] + 1\n      if _rootowned[i] then iterate" 1)
# The final return is uniquely anchored with its preceding outward bit write.
_replace("      if _copywrites[i] > 0 then assembler ior _outwardownership,_outwardownership,32\n    end\n    return" "      if _copywrites[i] > 0 then assembler ior _outwardownership,_outwardownership,32\n    end\n    _diagticks[4] = diagclock() - _diagstarted; if _diagready = 2 then _diagready = 3\n    return" 1)
set(_code "${_before_inventory}${_code}${_after_inventory}")

# Passive accessors never build, validate, charge or grant a proof. Exports are
# independent VALUE snapshots. The source's original selectors remain sidecar.
set(_observers [=[  diagconfigure: method = .void
    arg enabled = .int
    if _prepared | (enabled <> 0 & enabled <> 1) then assembler signal 'ERROR','ownership diagnostic configuration'
    _diagclockon = enabled
    return
  diagclock: method = .int
    if _diagclockon = 0 then return 0
    return time('T') as .int
  diagseed: method = .void
    if _diagready <> 0 then assembler signal 'ERROR','ownership duplicate seed capture'
    roots = _rootbanks[0]; aliases = _aliasfrom[0]; payloads = _payloadfrom[0]; copies = _copyfrom[0]
    if roots < 1 | roots > 4096 | roots + aliases + payloads + copies > 4 * roots then do; _diagready = -1; return; end
    words = 16 + 7 * roots + 2 * (aliases + payloads + copies)
    call binclear _diagrequest; call binresize _diagrequest,words * 8
    <at..i64>(0) _diagrequest = 3544386019770978386
    <at..i64>(8) _diagrequest = 1; <at..i64>(16) _diagrequest = 16; <at..i64>(24) _diagrequest = words
    <at..i64>(32) _diagrequest = _identity; <at..i64>(40) _diagrequest = _identity
    <at..i64>(48) _diagrequest = 1; <at..i64>(56) _diagrequest = _function
    <at..i64>(64) _diagrequest = roots; <at..i64>(72) _diagrequest = roots
    <at..i64>(80) _diagrequest = aliases; <at..i64>(88) _diagrequest = payloads; <at..i64>(96) _diagrequest = copies
    <at..i64>(104) _diagrequest = 0; <at..i64>(112) _diagrequest = 1; <at..i64>(120) _diagrequest = 1
    i = .int; pos = .int; bank = .int; index = .int; exposed = 0; owned = 0
    do i = 1 to roots
      bank = 2; index = i - 1
      if _rootowned[i] then do; bank = 1; owned = owned + 1; end
      else if _rootbanks[i] = 'exposed' then do; bank = 3; index = 0; exposed = exposed + 1; end
      if _rootowned[i] = 0 & (_rootvalues[i] <> 2 | _copyvalues[i] <> 2) then do; _diagready = -1; return; end
      pos = (16 + (i - 1) * 7) * 8
      <at..i64>(pos) _diagrequest = bank; <at..i64>(pos + 8) _diagrequest = index
      <at..i64>(pos + 16) _diagrequest = _rootidentity[i]; <at..i64>(pos + 24) _diagrequest = _rootpayload[i]
      <at..i64>(pos + 32) _diagrequest = _rootvalues[i]; <at..i64>(pos + 40) _diagrequest = _copywrites[i]
      <at..i64>(pos + 48) _diagrequest = _copyvalues[i]
    end
    dependencies = 7 * aliases + 2 * roots + exposed * (1 + 3 * owned) + payloads + copies
    if exposed > 1 | dependencies > 16 * roots + 16 then do; _diagready = -1; return; end
    pos = (16 + 7 * roots) * 8
    do i = 1 to aliases
      <at..i64>(pos) _diagrequest = _aliasfrom[i]; <at..i64>(pos + 8) _diagrequest = _aliasto[i]; pos = pos + 16
    end
    do i = 1 to payloads
      <at..i64>(pos) _diagrequest = _payloadto[i]; <at..i64>(pos + 8) _diagrequest = _payloadfrom[i]; pos = pos + 16
    end
    do i = 1 to copies
      <at..i64>(pos) _diagrequest = _copyto[i]; <at..i64>(pos + 8) _diagrequest = _copyfrom[i]; pos = pos + 16
    end
    _diagcounts[23] = words; _diagready = 1
    return
  diagfinish: method = .void
    if _diagready = -1 then return
    if _diagready <> 1 then assembler signal 'ERROR','ownership final capture order'
    call binclear _diagfinal; call binresize _diagfinal,_rootbanks[0] * 5 * 8
    i = .int; pos = .int
    do i = 1 to _rootbanks[0]
      pos = (i - 1) * 5 * 8
      <at..i64>(pos) _diagfinal = _rootidentity[i]; <at..i64>(pos + 8) _diagfinal = _rootpayload[i]
      <at..i64>(pos + 16) _diagfinal = _rootvalues[i]; <at..i64>(pos + 24) _diagfinal = _copywrites[i]
      <at..i64>(pos + 32) _diagfinal = _copyvalues[i]
    end
    _diagcounts[24] = _rootbanks[0] * 5; _diagready = 2
    return
  diagavailable: method = .int
    return _diagready = 3
  diagpacket: method = .binary
    if _diagready <> 3 then assembler signal 'ERROR','ownership incomplete packet'
    return _diagrequest
  diagfacets: method = .binary
    if _diagready <> 3 then assembler signal 'ERROR','ownership incomplete facets'
    return _diagfinal
  diagbank: method = .string
    arg ordinal = .int
    if _diagready <> 3 | ordinal < 1 | ordinal > _rootbanks[0] then assembler signal 'ERROR','ownership diagnostic ordinal'
    return _rootbanks[ordinal]
  diagindex: method = .int
    arg ordinal = .int
    if _diagready <> 3 | ordinal < 1 | ordinal > _rootbanks[0] then assembler signal 'ERROR','ownership diagnostic ordinal'
    return _rootindices[ordinal]
  diagmetric: method = .int
    arg ordinal = .int
    if _diagready <> 3 | ordinal < 1 | ordinal > 24 then assembler signal 'ERROR','ownership diagnostic metric'
    return _diagcounts[ordinal]
  diagphase: method = .int
    arg ordinal = .int
    if _diagready <> 3 | ordinal < 1 | ordinal > 5 then assembler signal 'ERROR','ownership diagnostic phase'
    return _diagticks[ordinal]
]=])
_replace("  remainingwork: method = .int\n" "${_observers}  remainingwork: method = .int\n" 1)
set(_generated "/* Research observation image, owning source SHA256 ${_identity}. */\n${_prefix}${_code}${_suffix}")

# Both consumers derive from one fixture/oracle/query template. Reject changed
# marker topology instead of silently emitting a partially diagnostic driver.
file(READ "${DRIVER_INPUT}" _driver)
set(_plain "${_driver}")
set(_diagnostic "${_driver}")
set(_blocks 0)
while(_plain MATCHES "/[*] DIAGNOSTIC BEGIN [*]/")
  string(FIND "${_plain}" "/* DIAGNOSTIC BEGIN */" _start)
  string(FIND "${_plain}" "/* DIAGNOSTIC END */" _finish)
  if(_finish LESS _start)
    message(FATAL_ERROR "ownership real driver marker order")
  endif()
  string(SUBSTRING "${_plain}" 0 ${_start} _before)
  math(EXPR _after "${_finish} + 20")
  string(SUBSTRING "${_plain}" ${_after} -1 _aftertext)
  set(_plain "${_before}${_aftertext}")
  math(EXPR _blocks "${_blocks} + 1")
endwhile()
if(NOT _blocks EQUAL 5 OR _plain MATCHES "DIAGNOSTIC (BEGIN|END)")
  message(FATAL_ERROR "ownership real driver expected five reviewed diagnostic regions")
endif()
string(REPLACE "/* DIAGNOSTIC BEGIN */" "" _diagnostic "${_diagnostic}")
string(REPLACE "/* DIAGNOSTIC END */" "" _diagnostic "${_diagnostic}")
string(REPLACE "@MODE@" "plain" _plain "${_plain}")
string(REPLACE "@MODE@" "diagnostic" _diagnostic "${_diagnostic}")
string(REPLACE "@NATIVE@" "0" _plain "${_plain}")
string(REPLACE "@NATIVE@" "1" _diagnostic "${_diagnostic}")
if(_plain MATCHES "diag(available|packet|facets|configure|phase|metric|bank|index)|import rperfownership|solve\\(" OR _plain MATCHES "@(MODE|NATIVE)@" OR _diagnostic MATCHES "@(MODE|NATIVE)@")
  message(FATAL_ERROR "ownership real consumer has unresolved diagnostic/template material")
endif()
foreach(_output TRANSFER_OUTPUT PLAIN_OUTPUT DIAGNOSTIC_OUTPUT)
  get_filename_component(_directory "${${_output}}" DIRECTORY)
  file(MAKE_DIRECTORY "${_directory}")
endforeach()
file(WRITE "${TRANSFER_OUTPUT}" "${_generated}")
file(WRITE "${PLAIN_OUTPUT}" "${_plain}")
file(WRITE "${DIAGNOSTIC_OUTPUT}" "${_diagnostic}")
