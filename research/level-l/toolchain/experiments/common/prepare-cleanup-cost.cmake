cmake_minimum_required(VERSION 3.24)
# Private current-algorithm diagnostic image; no production source edits.
if((LIVENESS_SOLVER OR LIVENESS_SOLVER_COUNTS) AND NOT LIVENESS_CAPTURE)
  message(FATAL_ERROR "prepared solver requires the separate capture image")
endif()
if(LIVENESS_SOLVER_COUNTS AND NOT LIVENESS_SOLVER)
  message(FATAL_ERROR "prepared solver counts require LIVENESS_SOLVER")
endif()
if(LIVENESS_COUNTS AND NOT LIVENESS_CAPTURE)
  message(FATAL_ERROR "liveness work counts require the separate capture image")
endif()
if(LIVENESS_ROW_OPCODE_COUNTS AND (LIVENESS_PHASES OR LIVENESS_COUNTS OR LIVENESS_AUDIT OR LIVENESS_SOLVER))
  message(FATAL_ERROR "row opcode counts require a separate diagnostic image")
endif()
if(BRANCH_PHASES AND (LIVENESS_PHASES OR LIVENESS_CAPTURE OR LIVENESS_COUNTS OR LIVENESS_AUDIT OR LIVENESS_ROW_OPCODE_COUNTS))
  message(FATAL_ERROR "branch phases require a separate diagnostic image")
endif()
if(NOT DEFINED INPUT OR NOT DEFINED OUTPUT)
  message(FATAL_ERROR "cleanup cost generation requires INPUT and OUTPUT")
endif()
file(READ "${INPUT}" _code)
string(SHA256 _identity "${_code}")
set(_typed_getters OFF)
set(_row_opcode_source OFF)
set(_site_count 34)
if(_identity STREQUAL "a2ad7bdd8baca20add750ae54b99adc9207697d4f2af78563bff90729cd28b66" OR
   _identity STREQUAL "d37b83c5ebb57468892446d0db6bdd917dfc77b036526a4ec34949bb2f8aed4f")
  set(_typed_getters ON)
  set(_site_count 35)
  if(_identity STREQUAL "d37b83c5ebb57468892446d0db6bdd917dfc77b036526a4ec34949bb2f8aed4f")
    set(_row_opcode_source ON)
  endif()
elseif(NOT _identity STREQUAL "8080797b4e447fa410d0ba3efa1012c49ef52350fa14c99c59ca33c096303b1d")
  message(FATAL_ERROR "cleanup cost source changed; review receiver and phase seams")
endif()
if(_row_opcode_source AND DEFINED LIVENESS_ROW_OPCODE AND NOT LIVENESS_ROW_OPCODE)
  message(FATAL_ERROR "B3 opcode baseline requires the frozen uncached cleanup input")
endif()
function(_once old new)
  string(FIND "${_code}" "${old}" _position)
  if(_position LESS 0)
    message(FATAL_ERROR "cleanup cost missing anchor: ${old}")
  endif()
  string(LENGTH "${old}" _length)
  math(EXPR _after "${_position} + ${_length}")
  string(SUBSTRING "${_code}" ${_after} -1 _tail)
  string(FIND "${_tail}" "${old}" _again)
  if(NOT _again EQUAL -1)
    message(FATAL_ERROR "cleanup cost duplicated anchor: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _result "${_code}")
  set(_code "${_result}" PARENT_SCOPE)
endfunction()
# Sole B1 algorithm change: the binding answer is consumed only by kind2.
# Keep the original call in the default image; all capture/count seams follow.
if(LIVENESS_BINDING_DEMAND)
  _once([=[          binding = bindingdefinition(item,value)
          if _frames[f].kind(value.index()) = 2 then do
]=] [=[          if _frames[f].kind(value.index()) = 2 then do
            binding = bindingdefinition(item,value)
]=])
endif()
if(LIVENESS_ROW_OPCODE OR LIVENESS_ROW_OPCODE_COUNTS)
  if(NOT _typed_getters)
    message(FATAL_ERROR "row opcode control requires the reviewed current cleanup owner")
  endif()
  set(ROW_OPCODE_EMBEDDED ON)
  include("${CMAKE_CURRENT_LIST_DIR}/prepare-liveness-opcode.cmake")
  set(_row_opcode_reuse "${LIVENESS_ROW_OPCODE}")
  if(_row_opcode_source)
    set(_row_opcode_reuse ON)
  endif()
  row_opcode_rewrite(REXX "${_code}" _code "${_row_opcode_reuse}" "${LIVENESS_ROW_OPCODE_COUNTS}")
  unset(ROW_OPCODE_EMBEDDED)
endif()
_once("namespace lltargetcleanup expose cleanup boundedcleanup result effortresult"
  "namespace lltargetcleanup expose cleanup cleanupcost boundedcleanup result effortresult")
_once("  _assign = .int\n  *: factory" [=[  _assign = .int
  _costclockon = .int
  _costcalls = .int[]
  _costclosed = .int[]
  _costticks = .int[]
  _costpasscalls = .int[]
  _costpassclosed = .int[]
  _costpasssuccess = .int[]
  _costpassticks = .int[]
  _costsitenames = .string[]
  _costsitephase = .string[]
  _costconstructedticks = .int
  *: factory]=])
_once("    _observing = 0; _observersession = 0; _observerparent = parent; _observerfacts = 0; _observerrule = 0\n" [=[    _observing = 0; _observersession = 0; _observerparent = parent; _observerfacts = 0; _observerrule = 0
    costindex = .int; _costclockon = 0
    do costindex = 1 to 4; _costcalls[costindex] = 0; _costclosed[costindex] = 0; end
    do costindex = 1 to 5; _costticks[costindex] = 0; end
    do costindex = 1 to 34; _costpasscalls[costindex] = 0; _costpassclosed[costindex] = 0; _costpasssuccess[costindex] = 0; _costpassticks[costindex] = 0; _costsitenames[costindex] = ''; _costsitephase[costindex] = ''; end
    _costconstructedticks = 0
]=])
if(_typed_getters)
  string(REPLACE "do costindex = 1 to 34;" "do costindex = 1 to 35;" _code "${_code}")
endif()
# Every marker is read once and shared by adjacent intervals. The facts
# remainder is measured in segments, never total-minus-inclusive children.
_once("    _flowready = 0; _ssaready = 0; _ssacollecting = 0; _windowready = 0\n" [=[    costbegin = costclock(); costlast = costbegin; costmark = .int
    _costcalls[1] = _costcalls[1] + 1
    _flowready = 0; _ssaready = 0; _ssacollecting = 0; _windowready = 0
]=])
_once("    if _linked then _profile = .lltargettransfer..profile.linked" [=[    costmark = costclock(); _costticks[3] = _costticks[3] + costmark - costlast; costlast = costmark
    _costcalls[2] = _costcalls[2] + 1
    if _linked then _profile = .lltargettransfer..profile.linked]=])
_once("    status = _profile.status()\n" [=[    status = _profile.status()
    costmark = costclock(); _costticks[1] = _costticks[1] + costmark - costlast; costlast = costmark
    _costclosed[2] = _costclosed[2] + 1
]=])
_once("    _cfg = .lltargetcfg..graph(reference _current,reference _profile," [=[    costmark = costclock(); _costticks[3] = _costticks[3] + costmark - costlast; costlast = costmark
    _costcalls[3] = _costcalls[3] + 1
    _cfg = .lltargetcfg..graph(reference _current,reference _profile,]=])
_once("    status = _cfg.status()\n" [=[    status = _cfg.status()
    costmark = costclock(); _costticks[2] = _costticks[2] + costmark - costlast; costlast = costmark
    _costclosed[3] = _costclosed[3] + 1
]=])
_once("    if pointvalues = 0 then return 1\n" [=[    if pointvalues = 0 then do
      costmark = costclock(); _costticks[3] = _costticks[3] + costmark - costlast
      _costticks[4] = _costticks[4] + costmark - costbegin; _costclosed[1] = _costclosed[1] + 1
      return 1
    end
]=])
_once("    return prepared\n" [=[    costmark = costclock(); _costticks[3] = _costticks[3] + costmark - costlast
    _costticks[4] = _costticks[4] + costmark - costbegin; _costclosed[1] = _costclosed[1] + 1
    return prepared
]=])
_once("  render: method = .int\n" [=[  render: method = .int
    costbegin = costclock(); _costcalls[4] = _costcalls[4] + 1
]=])
_once("    _current = candidate; _committed = _changes\n    return 1\n" [=[    _current = candidate; _committed = _changes
    _costticks[5] = _costticks[5] + costclock() - costbegin; _costclosed[4] = _costclosed[4] + 1
    return 1
]=])
set(_names prune permutations forward aliases branches liveness dead emptymaps assignmentbindings coalesce assignment layout facts render)
if(_typed_getters)
  # Append only: the frozen baseline's name and callsite IDs remain stable.
  list(APPEND _names typedgetters)
endif()
set(_name_rows "    names = .string[]\n")
set(_report_index 0)
foreach(_name IN ITEMS codeview ${_names})
  math(EXPR _report_index "${_report_index} + 1")
  string(APPEND _name_rows "    names[${_report_index}] = '${_name}'\n")
endforeach()
set(_methods [=[  costconfigure: method = .void
    arg enabled = .int, constructed = 0
    if enabled <> 0 & enabled <> 1 then assembler signal 'ERROR','cleanup cost clock option'
    _costclockon = enabled; _costconstructedticks = constructed
    return
  costclock: method = .int
    if _costclockon = 0 then return 0
    return time('T') as .int
  costreport: method = .void
    arg expose diagnostics = .string[]
    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_INNER|profile.ticks=' || _costticks[1] || '|cfg.ticks=' || _costticks[2] || '|facts.rest.ticks=' || _costticks[3] || '|facts.total.ticks=' || _costticks[4] || '|render.ticks=' || _costticks[5] || '|facts.calls=' || _costcalls[1] || '|facts.closed=' || _costclosed[1] || '|profile.calls=' || _costcalls[2] || '|profile.closed=' || _costclosed[2] || '|cfg.calls=' || _costcalls[3] || '|cfg.closed=' || _costclosed[3] || '|render.calls=' || _costcalls[4] || '|render.closed=' || _costclosed[4]
@COST_PASS_NAMES@    costreportindex = .int; costsite = .int; costname = .string
    do costreportindex = 1 to 15
      costname = names[costreportindex]; costcalls = 0; costclosed = 0; costsuccess = 0; costticks = 0
      do costsite = 1 to 34
        if _costsitenames[costsite] \== costname then iterate
        costcalls = costcalls + _costpasscalls[costsite]; costclosed = costclosed + _costpassclosed[costsite]
        costsuccess = costsuccess + _costpasssuccess[costsite]; costticks = costticks + _costpassticks[costsite]
      end
      diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_PASS|name=' || costname || '|ticks=' || costticks || '|calls=' || costcalls || '|closed=' || costclosed || '|success=' || costsuccess
    end
    do costsite = 1 to 34
      if _costpasscalls[costsite] = 0 then iterate
      diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_SITE|site=' || costsite || '|scope=' || _costsitephase[costsite] || '|name=' || _costsitenames[costsite] || '|ticks=' || _costpassticks[costsite] || '|calls=' || _costpasscalls[costsite] || '|closed=' || _costpassclosed[costsite] || '|success=' || _costpasssuccess[costsite]
    end
    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks
    return
]=])
if(_typed_getters)
  string(REPLACE "do costreportindex = 1 to 15" "do costreportindex = 1 to 16" _methods "${_methods}")
  string(REPLACE "do costsite = 1 to 34" "do costsite = 1 to 35" _methods "${_methods}")
endif()
string(REPLACE "@COST_PASS_NAMES@" "${_name_rows}" _methods "${_methods}")
_once("  facts: method = .int\n" "${_methods}  facts: method = .int\n")
# Instrument only these existing runpasses callsites, not nested helpers.
# Each original guard evaluates its callee exactly once with the same arguments.
string(FIND "${_code}" "  runpasses: method = .void\n" _begin)
string(FIND "${_code}" "/** Optional, bounded cleanup" _end)
if(_begin LESS 0 OR _end LESS _begin)
  message(FATAL_ERROR "cleanup cost runpasses boundaries missing")
endif()
string(SUBSTRING "${_code}" 0 ${_begin} _before)
math(EXPR _length "${_end} - ${_begin}")
string(SUBSTRING "${_code}" ${_begin} ${_length} _passes)
string(SUBSTRING "${_code}" ${_end} -1 _after)
string(REPLACE "  runpasses: method = .void\n" "  runpasses: method = .void\n    costpassmark = .int; costpassvalue = .int\n" _passes "${_passes}")
set(_counts 1 1 4 2 2 4 4 5 1 1 1 1 3 3)
if(_typed_getters)
  list(APPEND _counts 1)
endif()
set(_index 1)
set(_ordinal 0)
foreach(_name IN LISTS _names)
  list(GET _counts ${_ordinal} _expected)
  math(EXPR _ordinal "${_ordinal} + 1")
  string(REGEX MATCHALL "if ${_name}\\([^()\n]*\\) = 0 then leave" _matches "${_passes}")
  list(LENGTH _matches _actual)
  if(NOT _actual EQUAL _expected)
    message(FATAL_ERROR "cleanup cost ${_name} callsites expected ${_expected}, found ${_actual}")
  endif()
  foreach(_match IN LISTS _matches)
    string(REGEX REPLACE "^if (.+) = 0 then leave$" "\\1" _call "${_match}")
    math(EXPR _index "${_index} + 1")
    set(_replacement "_costsitenames[${_index}] = '${_name}'; _costsitephase[${_index}] = _phase; _costpasscalls[${_index}] = _costpasscalls[${_index}] + 1; costpassmark = costclock(); costpassvalue = ${_call}; _costpassticks[${_index}] = _costpassticks[${_index}] + costclock() - costpassmark; _costpassclosed[${_index}] = _costpassclosed[${_index}] + 1; _costpasssuccess[${_index}] = _costpasssuccess[${_index}] + (costpassvalue <> 0); if costpassvalue = 0 then leave")
    string(FIND "${_passes}" "${_match}" _position)
    string(SUBSTRING "${_passes}" 0 ${_position} _before_match)
    string(LENGTH "${_match}" _length)
    math(EXPR _following "${_position} + ${_length}")
    string(SUBSTRING "${_passes}" ${_following} -1 _after_match)
    set(_passes "${_before_match}${_replacement}${_after_match}")
  endforeach()
endforeach()
if(NOT _index EQUAL _site_count)
  message(FATAL_ERROR "cleanup cost expected ${_site_count} reviewed callsites")
endif()
set(_code "${_before}${_passes}${_after}")
_once("    context = lltargetnormalize..codeview(reference _current," "    _costsitenames[1] = 'codeview'; _costsitephase[1] = 'codeview'; _costpasscalls[1] = _costpasscalls[1] + 1; costpassmark = costclock()\n    context = lltargetnormalize..codeview(reference _current,")
_once("    status = context.status()\n" "    status = context.status()\n    _costpassticks[1] = _costpassticks[1] + costclock() - costpassmark; _costpassclosed[1] = _costpassclosed[1] + 1\n    _costpasssuccess[1] = _costpasssuccess[1] + (status == 'keep')\n")

# All/current/default entries/member are the exact admitted consumer defaults.
# Reuse the original request factory and run; read metrics without status/proof.
set(_wrapper [=[
/** Private observation entry; original cleanup remains available unchanged. */
cleanupcost: procedure = .lltargetcleanup..result
  arg owner = reference .lltarget..module, affected = .string[], work = .int, bytes = .int, ticks = .int, expose diagnostics = .string[], ?observer = reference .llgraphobserve..session, ?providers = .lltargettransfer..linkedproviders
  costconstructstarted = 0
  if ticks then costconstructstarted = time('T') as .int
  request = .request
  if ?providers then do
    if ?observer then request = .request(owner,affected,work,bytes,1000000,observer,0,'current','all',providers,0)
    else request = .request(owner,affected,work,bytes,1000000,,0,'current','all',providers,0)
  end
  else do
    if ?observer then request = .request(owner,affected,work,bytes,1000000,observer,0,'current','all')
    else request = .request(owner,affected,work,bytes,1000000,,0,'current','all')
  end
  costconstructed = 0
  if ticks then costconstructed = (time('T') as .int) - costconstructstarted
  call request.costconfigure(ticks,costconstructed)
  result = request.run()
  call request.costreport(diagnostics)
  return result
]=])
# Optional passive demand audit uses a matching private flow image. Both source
# transformations finish before either output is published.
if(DEFINED OBSERVATION_DIAGNOSTICS)
  string(TOUPPER "${OBSERVATION_DIAGNOSTICS}" _observation_option)
  if(NOT _observation_option MATCHES "^(0|1|OFF|ON|FALSE|TRUE)$")
    message(FATAL_ERROR "observation diagnostics must be OFF or ON")
  endif()
endif()
if(OBSERVATION_DIAGNOSTICS)
  include("${CMAKE_CURRENT_LIST_DIR}/prepare-observation-diagnostics.cmake")
endif()
if(LIVENESS_PHASES)
  include("${CMAKE_CURRENT_LIST_DIR}/prepare-liveness-phases.cmake")
endif()
if(BRANCH_PHASES)
  include("${CMAKE_CURRENT_LIST_DIR}/prepare-branches-phases.cmake")
endif()
if(LIVENESS_AUDIT)
  include("${CMAKE_CURRENT_LIST_DIR}/prepare-liveness-demand.cmake")
endif()
if(LIVENESS_CAPTURE)
  include("${CMAKE_CURRENT_LIST_DIR}/prepare-liveness-current.cmake")
endif()
get_filename_component(_directory "${OUTPUT}" DIRECTORY)
file(MAKE_DIRECTORY "${_directory}")
file(WRITE "${OUTPUT}" "/* Private cleanup observation from source SHA256 ${_identity}. */\n${_code}\n${_wrapper}")
if(LIVENESS_AUDIT)
  get_filename_component(_flow_directory "${FLOW_OUTPUT}" DIRECTORY)
  file(MAKE_DIRECTORY "${_flow_directory}")
  file(WRITE "${FLOW_OUTPUT}" "/* Private liveness demand observation from source SHA256 ${_flow_identity}. */\n${_flow_code}")
endif()
if(OBSERVATION_DIAGNOSTICS)
  get_filename_component(_transfer_directory "${TRANSFER_OUTPUT}" DIRECTORY)
  file(MAKE_DIRECTORY "${_transfer_directory}")
  file(WRITE "${TRANSFER_OUTPUT}" "/* Private observation refusal diagnostics from source SHA256 ${_observation_transfer_identity}. */\n${_observation_transfer_code}")
endif()
