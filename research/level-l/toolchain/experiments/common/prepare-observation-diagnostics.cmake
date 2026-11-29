# Included only by prepare-cleanup-cost.cmake with OBSERVATION_DIAGNOSTICS=ON.
# Existing negative returns only: no new fact query, permission or policy.
foreach(_argument TRANSFER_INPUT TRANSFER_OUTPUT)
  if(NOT DEFINED ${_argument})
    message(FATAL_ERROR "observation diagnostics require ${_argument}")
  endif()
endforeach()
if("${TRANSFER_OUTPUT}" STREQUAL "${TRANSFER_INPUT}")
  message(FATAL_ERROR "observation diagnostics must not overwrite the transfer source")
endif()
if("${TRANSFER_OUTPUT}" STREQUAL "${OUTPUT}")
  message(FATAL_ERROR "observation transfer and cleanup outputs must differ")
endif()
file(READ "${TRANSFER_INPUT}" _observation_transfer_code)
string(SHA256 _observation_transfer_identity "${_observation_transfer_code}")
if(NOT _observation_transfer_identity STREQUAL "ea24bdc41b902b9b6afb42eefcb9c69b9aa84683fe18d1212d7bc94fcf33bcf8" AND
   NOT _observation_transfer_identity STREQUAL "219595674ad4387b8d5b01fe28880e8d2df2dcf70db5b862b7f01a09479f0fc4")
  message(FATAL_ERROR "observation transfer source changed; review negative-return seams")
endif()
function(_observation_once variable old new)
  # Keep indentation significant: a six-space row must not also match an
  # eight-space handler row merely because it contains the same suffix.
  if("${old}" MATCHES "^ ")
    set(old "\n${old}")
    set(new "\n${new}")
  endif()
  set(_source "${${variable}}")
  string(FIND "${_source}" "${old}" _position)
  if(_position LESS 0)
    message(FATAL_ERROR "observation diagnostics missing anchor: ${old}")
  endif()
  string(LENGTH "${old}" _length)
  math(EXPR _following "${_position} + ${_length}")
  string(SUBSTRING "${_source}" ${_following} -1 _tail)
  string(FIND "${_tail}" "${old}" _again)
  if(NOT _again EQUAL -1)
    message(FATAL_ERROR "observation diagnostics duplicated anchor: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _result "${_source}")
  set(${variable} "${_result}" PARENT_SCOPE)
endfunction()
function(_observation_extract name following output)
  string(FIND "${_observation_transfer_code}" "  ${name}: method = .int\n" _begin)
  string(FIND "${_observation_transfer_code}" "${following}" _end)
  if(_begin LESS 0 OR _end LESS _begin)
    message(FATAL_ERROR "observation diagnostics ${name} boundaries missing")
  endif()
  math(EXPR _length "${_end} - ${_begin}")
  string(SUBSTRING "${_observation_transfer_code}" ${_begin} ${_length} _method)
  set(${output} "${_method}" PARENT_SCOPE)
endfunction()
_observation_extract(procedureobservations "  callobservations: method = .int\n" _observation_procedure)
_observation_extract(callobservations "  handlerobservations: method = .int\n" _observation_call)
_observation_extract(handlerobservations "  /** Select only ownership-relevant residual operations" _observation_handler)
set(_observation_old_procedure "${_observation_procedure}")
set(_observation_old_call "${_observation_call}")
set(_observation_old_handler "${_observation_handler}")
_observation_once(_observation_procedure
  "    if functionid < 2 | depth < 1 | ownershipvalid() = 0 then return -1\n"
  "    if functionid < 2 then do; call observationpath('procedure.function.invalid',_identity,_linkedmember,functionid,0,depth); return -1; end\n    if depth < 1 then do; call observationpath('procedure.depth',_identity,_linkedmember,functionid,0,depth); return -1; end\n    if ownershipvalid() = 0 then do; call observationpath('procedure.owner.stale',_identity,_linkedmember,functionid,0,depth); return -1; end\n")
_observation_once(_observation_procedure
  "    if functionid > source.procedures() + 1 then return -1\n"
  "    if functionid > source.procedures() + 1 then do; call observationpath('procedure.function.bounds',_identity,_linkedmember,functionid,0,depth); return -1; end\n")
_observation_once(_observation_procedure
  "    if account.charge(1) = 0 then return -1\n"
  "    if account.charge(1) = 0 then do; call observationpath('procedure.budget',_identity,_linkedmember,functionid,0,depth); return -1; end\n")
_observation_once(_observation_procedure
  "      if _observationready[functionid] = 1 then return -1\n      if _observationready[functionid] = 2 then return _observationmask[functionid]\n"
  "      if _observationready[functionid] = 1 then do; call observationpath('procedure.recursive',_identity,_linkedmember,functionid,0,depth); return -1; end\n      if _observationready[functionid] = 2 then do\n        if _observationmask[functionid] < 0 then call observationpath('procedure.cached.unknown',_identity,_linkedmember,functionid,0,depth)\n        return _observationmask[functionid]\n      end\n")
_observation_once(_observation_procedure
  "    if account.charge(1,max(0,functionid - _observationready[0]) * 16) = 0 then return -1\n"
  "    if account.charge(1,max(0,functionid - _observationready[0]) * 16) = 0 then do; call observationpath('procedure.cache.budget',_identity,_linkedmember,functionid,0,depth); return -1; end\n")
_observation_once(_observation_procedure
  "      if account.charge(1) = 0 then do; _observationready[functionid] = 0; return -1; end\n"
  "      if account.charge(1) = 0 then do; _observationready[functionid] = 0; call observationpath('procedure.row.budget',_identity,_linkedmember,functionid,0,depth); return -1; end\n")
_observation_once(_observation_procedure
  "        if account.charge(1) = 0 then do; _observationready[functionid] = 0; return -1; end\n"
  "        if account.charge(1) = 0 then do; _observationready[functionid] = 0; call observationpath('procedure.handler.budget',_identity,_linkedmember,functionid,0,depth); return -1; end\n")
_observation_once(_observation_procedure
  "      if observes < 0 then leave\n"
  "      if observes < 0 then do; call observationpath('procedure.child.unknown',_identity,_linkedmember,functionid,item.id(),depth); leave; end\n")
_observation_once(_observation_call
  "    if account.charge(1) = 0 then return -1\n"
  "    if account.charge(1) = 0 then do; call observationpath('call.budget',_identity,_linkedmember,0,opid,depth); return -1; end\n")
_observation_once(_observation_call
  "      if selected.valid() = 0 | selected.typeoperation() <> 0 then return -1\n"
  "      if selected.valid() = 0 then do; call observationpath('call.selection.stale',_identity,_linkedmember,0,opid,depth); return -1; end\n      if selected.typeoperation() <> 0 then do; call observationpath('call.selection.typeoperation',_identity,_linkedmember,0,opid,depth,observationlocation(_owner,opid)); return -1; end\n")
_observation_once(_observation_call
  "      if callinitializerfree(opid) = 0 & callinitializeringress(opid) = 0 then return -1\n"
  "      if callinitializerfree(opid) = 0 & callinitializeringress(opid) = 0 then do; call observationpath('call.selection.initializer',_identity,_linkedmember,0,opid,depth); return -1; end\n")
_observation_once(_observation_call
  "      if <refvalid>(points) = 0 then return -1\n"
  "      if <refvalid>(points) = 0 then do; call observationpath('call.provider.expired',_identity,_linkedmember,0,opid,depth); return -1; end\n")
_observation_once(_observation_call
  "      if profile.matches(provider) = 0 then return -1\n"
  "      if profile.matches(provider) = 0 then do; call observationpath('call.provider.changed',_identity,_linkedmember,0,opid,depth); return -1; end\n")
_observation_once(_observation_call
  "      if account.charge(1,96) = 0 then return -1\n"
  "      if account.charge(1,96) = 0 then do; call observationpath('call.proof.budget',_identity,_linkedmember,0,opid,depth); return -1; end\n")
_observation_once(_observation_call
  "        if providers.initializerfree(_linkedmember,name) = 0 then return -1\n        return providers.observations(_linkedmember,name,budget,depth)\n"
  "        if providers.initializerfree(_linkedmember,name) = 0 then do; call observationpath('call.linked.initializer',_identity,_linkedmember,0,opid,depth,name); return -1; end\n        observationanswer = providers.observations(_linkedmember,name,budget,depth)\n        if observationanswer < 0 then call observationpath('call.linked.unknown',_identity,_linkedmember,0,opid,depth,name)\n        return observationanswer\n")
_observation_once(_observation_call
  "    return -1\n"
  "    call observationpath('call.target.unresolved',_identity,_linkedmember,0,opid,depth,observationlocation(_owner,opid))\n    return -1\n")
_observation_once(_observation_handler
  "        if providers.initializerfree(_linkedmember,value.text()) = 0 then return -1\n        return providers.observations(_linkedmember,value.text(),budget,depth)\n"
  "        if providers.initializerfree(_linkedmember,value.text()) = 0 then do; call observationpath('handler.linked.initializer',_identity,_linkedmember,0,opid,depth); return -1; end\n        observationanswer = providers.observations(_linkedmember,value.text(),budget,depth)\n        if observationanswer < 0 then call observationpath('handler.linked.unknown',_identity,_linkedmember,0,opid,depth)\n        return observationanswer\n")
_observation_once(_observation_handler
  "    return -1\n"
  "    call observationpath('handler.target.unresolved',_identity,_linkedmember,0,opid,depth,observationlocation(_owner,opid))\n    return -1\n")
_observation_once(_observation_transfer_code "${_observation_old_procedure}" "${_observation_procedure}")
_observation_once(_observation_transfer_code "${_observation_old_call}" "${_observation_call}")
_observation_once(_observation_transfer_code "${_observation_old_handler}" "${_observation_handler}")
_observation_once(_observation_transfer_code
  "boot: initialiser expose serial\n  serial = 0\n"
  "boot: initialiser expose serial observationpathlines\n  serial = 0; observationpathlines = 0\n")
set(_observation_helper [=[/* Read-only source provenance at an already valid unresolved call site.
 * No transfer, point, ownership or provider fact is requested here. */
observationlocation: procedure = .string
  arg owner = reference .lltarget..module, operation = .int
  source = dereference owner; pathitem = source.at(operation); pathorigin = pathitem.origin()
  return 'record.function:' || pathitem.procedureid() || ';opcode:' || pathitem.opcode() || ';file:' || pathorigin.filename() || ';offset:' || pathorigin.first()

/* Private diagnostic output only. Saturation is explicit and bounded; it
 * never changes a negative result or treats an incomplete path as proved. */
observationpath: procedure = .void expose observationpathlines
  arg pathcode = .string, owner = .int, member = .int, functionid = .int, operation = .int, depth = .int, detail = ''
  if observationpathlines >= 33 then return
  observationpathlines = observationpathlines + 1
  if observationpathlines = 33 then do
    say 'POSTLINK_OBSERVATION_TRUNCATED|printed=32|seen.at.least=33|complete=0'
    return
  end
  say 'POSTLINK_OBSERVATION_PATH|line=' || observationpathlines || '|branch=' || pathcode || '|owner=' || owner || '|member=' || member || '|function=' || functionid || '|operation=' || operation || '|depth=' || depth || '|detail=' || detail
  return

]=])
_observation_once(_observation_transfer_code
  "nextidentity: procedure = .int expose serial\n"
  "${_observation_helper}nextidentity: procedure = .int expose serial\n")
# One gate interval, not one clock per procedure/instruction. This diagnostic
# interval includes the existing flow/settle work inside this gate only.
_once("      catalog = .llrxascatalog..catalog(); observationmask = catalog.observationmask('code')\n"
  "      observationbegin = costclock(); observationgatework = _work\n      catalog = .llrxascatalog..catalog(); observationmask = catalog.observationmask('code')\n")
# The inventory is already prepared. Its general residual reason is not the
# observation producer's cause; label those two kinds of evidence separately.
_once("        ownership = _flow.ownershipinventory(body.functionid())\n"
  "        observationfunction = body.functionid()\n        ownership = _flow.ownershipinventory(observationfunction)\n")
_once("        if mask < 0 then return stop('cleanup.linked.executable.observation.unproved','keep')\n"
  "        if mask < 0 then do\n          say 'POSTLINK_OBSERVATION_REFUSAL|ordinal=' || i || '|gate.ticks=' || (costclock() - observationbegin) || '|gate.work=' || (_work - observationgatework) || '|inventory.work=' || (_work - inventorywork) || '|procedure=' || body.name() || '|function=' || observationfunction || '|mask=' || mask || '|inventory.status=' || status || '|inventory.reason.residual=' || ownership.reason()\n          return stop('cleanup.linked.executable.observation.unproved','keep')\n        end\n")
_once("        if overlap <> 0 then return stop('cleanup.linked.executable.observation','keep')\n"
  "        if overlap <> 0 then do\n          say 'POSTLINK_OBSERVATION_REFUSAL|ordinal=' || i || '|gate.ticks=' || (costclock() - observationbegin) || '|gate.work=' || (_work - observationgatework) || '|inventory.work=' || (_work - inventorywork) || '|procedure=' || body.name() || '|function=' || observationfunction || '|mask=' || mask || '|inventory.status=' || status || '|inventory.reason.residual=' || ownership.reason()\n          return stop('cleanup.linked.executable.observation','keep')\n        end\n")
