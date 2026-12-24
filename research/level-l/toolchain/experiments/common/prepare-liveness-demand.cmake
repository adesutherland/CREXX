# Included only by prepare-cleanup-cost.cmake with LIVENESS_AUDIT=ON.
# No output is written until both original source identities and all seams pass.
if(NOT DEFINED FLOW_INPUT OR NOT DEFINED FLOW_OUTPUT)
  message(FATAL_ERROR "liveness demand audit requires FLOW_INPUT and FLOW_OUTPUT")
endif()
if("${FLOW_OUTPUT}" STREQUAL "${OUTPUT}")
  message(FATAL_ERROR "liveness demand flow and cleanup outputs must differ")
endif()
file(READ "${FLOW_INPUT}" _flow_code)
string(SHA256 _flow_identity "${_flow_code}")
if(NOT _flow_identity STREQUAL "38789a31167540d20ae1756fd20d6185e06b46679bb802ec8cb04ee530ab762f")
  message(FATAL_ERROR "liveness demand flow source changed; review all passive seams")
endif()
function(_demand_once variable old new)
  set(_source "${${variable}}")
  string(FIND "${_source}" "${old}" _position)
  if(_position LESS 0)
    message(FATAL_ERROR "liveness demand missing anchor: ${old}")
  endif()
  string(LENGTH "${old}" _length)
  math(EXPR _following "${_position} + ${_length}")
  string(SUBSTRING "${_source}" ${_following} -1 _tail)
  string(FIND "${_tail}" "${old}" _again)
  if(NOT _again EQUAL -1)
    message(FATAL_ERROR "liveness demand duplicated anchor: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _result "${_source}")
  set(${variable} "${_result}" PARENT_SCOPE)
endfunction()
_demand_once(_flow_code "  _zzpointsrestricted = .int\n  *: factory" [=[  _zzpointsrestricted = .int
  _livauditactive = .int
  _livauditsite = .int
  _livauditscope = .string
  _livauditrows = .string[]
  _livauditcounts = .int[]
  _livauditlost = .int
  _livauditwork = .int
  _livauditbytes = .int
  *: factory]=])
# Six factories initialize the appended inactive flag. No original field moves.
set(_factory_anchor "    _entrycertificates = 0; _certificatebuilding = 0; _certificateworkstart = 0\n")
string(REPLACE "${_factory_anchor}" "@LIVENESS_FACTORY@" _factory_scan "${_flow_code}")
string(REGEX MATCHALL "@LIVENESS_FACTORY@" _factories "${_factory_scan}")
list(LENGTH _factories _factory_count)
if(NOT _factory_count EQUAL 6)
  message(FATAL_ERROR "liveness demand expected six flow factories")
endif()
string(REPLACE "${_factory_anchor}" "${_factory_anchor}    _livauditactive = 0\n" _flow_code "${_flow_code}")
set(_flow_methods [=[  /** Private raw-state observation; these methods never prepare facts. */
  livenessauditbegin: method = .void
    arg site = .int, scope = .string
    _livauditactive = 1; _livauditsite = site; _livauditscope = scope
    _livauditlost = 0; _livauditwork = _work; _livauditbytes = _bytes
    assembler setattrs _livauditrows,0
    livauditindex = .int
    do livauditindex = 1 to 15; _livauditcounts[livauditindex] = 0; end
    call livenessauditnote('begin|status=' || _status || '|contract=' || _contractmode || '|projected=' || _projectedfacts || '|before.cells=' || _beforepresent[0] || '|normal.cells=' || _normalactionpresent[0] || '|edge.cells=' || _edgeactionpresent[0] || '|paths=' || _actionpaths[0])
    return
  livenessauditnote: method = .void
    arg text = .string
    if _livauditactive = 0 then return
    if _livauditrows[0] >= 1024 then do; _livauditlost = _livauditlost + 1; return; end
    _livauditrows[_livauditrows[0] + 1] = 'LIVENESS_FLOW|site=' || _livauditsite || '|scope=' || _livauditscope || '|kind=' || text
    return
  livenessauditend: method = .void
    arg expose diagnostics = .string[]
    if _livauditactive = 0 then return
    call livenessauditnote('end|status=' || _status || '|paths=' || _actionpaths[0] || '|work.delta=' || (_work - _livauditwork) || '|bytes.delta=' || (_bytes - _livauditbytes))
    _livauditactive = 0
    livauditindex = .int
    do livauditindex = 1 to _livauditrows[0]
      diagnostics[diagnostics[0] + 1] = _livauditrows[livauditindex]
    end
    diagnostics[diagnostics[0] + 1] = 'LIVENESS_FLOW_COUNTS|site=' || _livauditsite || '|scope=' || _livauditscope || '|run.requests=' || _livauditcounts[1] || '|run.building=' || _livauditcounts[2] || '|solve.starts=' || _livauditcounts[3] || '|callback.requests=' || _livauditcounts[4] || '|action.requests=' || _livauditcounts[5] || '|action.fast.normal=' || _livauditcounts[6] || '|action.fast.edge=' || _livauditcounts[7] || '|action.index.miss=' || _livauditcounts[8] || '|action.before.absent=' || _livauditcounts[9] || '|action.head.probes=' || _livauditcounts[10] || '|action.head.hit=' || _livauditcounts[11] || '|action.replay.build=' || _livauditcounts[12] || '|callback.abi=' || _livauditcounts[13] || '|callback.possible=' || _livauditcounts[14] || '|callback.absent=' || _livauditcounts[15] || '|dropped=' || _livauditlost
    return
]=])
# The factory follows appended fields; place methods before its existing run.
_demand_once(_flow_code "  run: method = .void\n    if _status <> 'building' then do" "${_flow_methods}  run: method = .void\n    if _livauditactive then do\n      _livauditcounts[1] = _livauditcounts[1] + 1\n      if _status = 'building' then _livauditcounts[2] = _livauditcounts[2] + 1\n    end\n    if _status <> 'building' then do")
_demand_once(_flow_code [=[  solve: method = .void
    if _status <> 'building' then do
      if _status = 'ok' then call _arena.bind(reference self)
      return
    end
]=] [=[  solve: method = .void
    if _status <> 'building' then do
      if _status = 'ok' then call _arena.bind(reference self)
      return
    end
    if _livauditactive then do
      _livauditcounts[3] = _livauditcounts[3] + 1
      call livenessauditnote('solve.start|status=' || _status)
    end
]=])
_demand_once(_flow_code [=[  callbackpossibleatbody: method = .int
    arg sourceop = .int, actionOrdinal = .int, edgeId = 0
]=] [=[  callbackpossibleatbody: method = .int
    arg sourceop = .int, actionOrdinal = .int, edgeId = 0
    if _livauditactive then do
      _livauditcounts[4] = _livauditcounts[4] + 1
      call livenessauditnote('callback.request|source=' || sourceop || '|ordinal=' || actionOrdinal || '|edge=' || edgeId || '|status=' || _status)
    end
]=])
_demand_once(_flow_code "    answer = callbackpossibleatbody(sourceop,actionOrdinal,edgeId)\n" [=[    answer = callbackpossibleatbody(sourceop,actionOrdinal,edgeId)
    if _livauditactive then do
      if answer then _livauditcounts[14] = _livauditcounts[14] + 1
      else _livauditcounts[15] = _livauditcounts[15] + 1
      call livenessauditnote('callback.result|source=' || sourceop || '|ordinal=' || actionOrdinal || '|edge=' || edgeId || '|answer=' || answer)
    end
]=])
_demand_once(_flow_code [=[      abi = abicallbackat(sourceop,edgeId)
      return abi.intrinsicpossible()
]=] [=[      if _livauditactive then do
        _livauditcounts[13] = _livauditcounts[13] + 1
        call livenessauditnote('callback.abi|source=' || sourceop || '|edge=' || edgeId)
      end
      abi = abicallbackat(sourceop,edgeId)
      return abi.intrinsicpossible()
]=])
_demand_once(_flow_code [=[  actionplan: method = .actionpath
    arg sourceop = .int, edgeid = .int
]=] [=[  actionplan: method = .actionpath
    arg sourceop = .int, edgeid = .int
    if _livauditactive then do
      _livauditcounts[5] = _livauditcounts[5] + 1
      call livenessauditnote('action.request|source=' || sourceop || '|edge=' || edgeid || '|status=' || _status)
    end
]=])
_demand_once(_flow_code "      if edgeid <= _edgeactionpresent[0] then do; if _edgeactionpresent[edgeid] then return _actionpaths[_edgeactions[edgeid]]; end\n" [=[      if edgeid <= _edgeactionpresent[0] then do
        if _edgeactionpresent[edgeid] then do
          if _livauditactive then do
            _livauditcounts[7] = _livauditcounts[7] + 1
            call livenessauditnote('action.fast.edge|source=' || sourceop || '|edge=' || edgeid)
          end
          return _actionpaths[_edgeactions[edgeid]]
        end
      end
]=])
_demand_once(_flow_code "    else if sourceop <= _normalactionpresent[0] then do; if _normalactionpresent[sourceop] then return _actionpaths[_normalactions[sourceop]]; end\n" [=[    else if sourceop <= _normalactionpresent[0] then do
      if _normalactionpresent[sourceop] then do
        if _livauditactive then do
          _livauditcounts[6] = _livauditcounts[6] + 1
          call livenessauditnote('action.fast.normal|source=' || sourceop || '|edge=' || edgeid)
        end
        return _actionpaths[_normalactions[sourceop]]
      end
    end
    if _livauditactive then _livauditcounts[8] = _livauditcounts[8] + 1
]=])
_demand_once(_flow_code "    if _beforepresent[sourceop] = 0 then return empty\n" [=[    if _beforepresent[sourceop] = 0 then do
      if _livauditactive then _livauditcounts[9] = _livauditcounts[9] + 1
      return empty
    end
]=])
_demand_once(_flow_code [=[    do while cached > 0
      if spend(1) = 0 then return empty
]=] [=[    do while cached > 0
      if _livauditactive then _livauditcounts[10] = _livauditcounts[10] + 1
      if spend(1) = 0 then return empty
]=])
_demand_once(_flow_code [=[      if _actionexceptional[cached] = exceptional & _actionphases[cached] = phase then do
]=] [=[      if _actionexceptional[cached] = exceptional & _actionphases[cached] = phase then do
        if _livauditactive then do
          _livauditcounts[11] = _livauditcounts[11] + 1
          call livenessauditnote('action.head.hit|source=' || sourceop || '|edge=' || edgeid || '|phase=' || phase)
        end
]=])
_demand_once(_flow_code [=[    before = checkpoint(_before[sourceop])
    _actionbuild = .actionpath(); _actionbuilding = 1
]=] [=[    if _livauditactive then do
      _livauditcounts[12] = _livauditcounts[12] + 1
      call livenessauditnote('action.replay.build|source=' || sourceop || '|edge=' || edgeid || '|phase=' || phase || '|exceptional=' || exceptional)
    end
    before = checkpoint(_before[sourceop])
    _actionbuild = .actionpath(); _actionbuilding = 1
]=])

_demand_once(_code "  _costconstructedticks = .int\n" [=[  _costconstructedticks = .int
  _livauditsite = .int
  _livauditphase = .string
  _livauditlost = .int
  _livauditcounts = .int[]
  _livauditrows = .string[]
]=])
_demand_once(_code "    costindex = .int; _costclockon = 0\n" "    costindex = .int; _costclockon = 0; _livauditsite = 0; _livauditlost = 0\n    assembler setattrs _livauditrows,0\n")
set(_cleanup_methods [=[  livenessauditnote: method = .void
    arg text = .string
    if _livauditrows[0] >= 4096 then do; _livauditlost = _livauditlost + 1; return; end
    _livauditrows[_livauditrows[0] + 1] = 'LIVENESS_DEMAND|site=' || _livauditsite || '|scope=' || _livauditphase || '|kind=' || text
    return
  livenessauditbegin: method = .void
    arg site = .int
    _livauditsite = site; _livauditphase = _phase
    livauditindex = .int; livauditready = 0; livaudittrue = 0
    do livauditindex = 1 to 8; _livauditcounts[livauditindex] = 0; end
    do livauditindex = 1 to _discardready[0]
      if _discardready[livauditindex] then do
        livauditready = livauditready + 1
        if livauditindex <= _discardvalue[0] then do
          if _discardvalue[livauditindex] then livaudittrue = livaudittrue + 1
        end
      end
    end
    call livenessauditnote('begin|flow.ready=' || _flowready || '|sparse.ready=' || _ssaready || '|sparse.collecting=' || _ssacollecting || '|window.ready=' || _windowready || '|window.cells=' || _windowcounts[0] || '|discard.cells=' || _discardready[0] || '|discard.ready=' || livauditready || '|discard.true=' || livaudittrue)
    call _flow.livenessauditbegin(site,_phase)
    return
  livenessauditend: method = .void
    arg returned = .int
    call _flow.livenessauditend(_livauditrows)
    call livenessauditnote('end|returned=' || returned || '|flow.ready=' || _flowready || '|sparse.ready=' || _ssaready || '|window.ready=' || _windowready || '|discard.hits=' || _livauditcounts[1] || '|discard.misses=' || _livauditcounts[2] || '|callback.requests=' || _livauditcounts[3] || '|settle.query=' || _livauditcounts[4] || '|settle.normal=' || _livauditcounts[5] || '|window.requests=' || _livauditcounts[6] || '|window.notready=' || _livauditcounts[7] || '|callback.sparse=' || _livauditcounts[8])
    _livauditsite = 0
    return
]=])
_demand_once(_code "  costconfigure: method = .void\n" "${_cleanup_methods}  costconfigure: method = .void\n")
_demand_once(_code [=[    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks
]=] [=[    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks
    livauditindex = .int
    do livauditindex = 1 to _livauditrows[0]
      diagnostics[diagnostics[0] + 1] = _livauditrows[livauditindex]
    end
    diagnostics[diagnostics[0] + 1] = 'LIVENESS_AUDIT|dropped=' || _livauditlost || '|active=' || _livauditsite
]=])
_demand_once(_code "    if _discardready[item.id()] then return _discardvalue[item.id()]\n" [=[    if _discardready[item.id()] then do
      if _livauditsite then _livauditcounts[1] = _livauditcounts[1] + 1
      return _discardvalue[item.id()]
    end
    if _livauditsite then _livauditcounts[2] = _livauditcounts[2] + 1
]=])
# Reuse the one existing item.id() at this assignment, rather than logging a new getter.
_demand_once(_code "    _discardready[item.id()] = 1\n" [=[    livauditoperation = item.id(); _discardready[livauditoperation] = 1
    if _livauditsite then call livenessauditnote('discard.miss|operation=' || livauditoperation)
]=])
_demand_once(_code [=[  settle: method = .int
    arg query = 0
]=] [=[  settle: method = .int
    arg query = 0
    if _livauditsite then do
      if query then _livauditcounts[4] = _livauditcounts[4] + 1
      else _livauditcounts[5] = _livauditcounts[5] + 1
    end
]=])
_demand_once(_code [=[  pointcallback: method = .int
    arg operation = .int, ordinal = .int
]=] [=[  pointcallback: method = .int
    arg operation = .int, ordinal = .int
    if _livauditsite then do
      _livauditcounts[3] = _livauditcounts[3] + 1
      if _ssaready then _livauditcounts[8] = _livauditcounts[8] + 1
      call livenessauditnote('callback.request|operation=' || operation || '|ordinal=' || ordinal || '|flow.ready=' || _flowready || '|sparse.ready=' || _ssaready)
    end
]=])
_demand_once(_code [=[  windowcount: method = .int
    arg operation = .int
]=] [=[  windowcount: method = .int
    arg operation = .int
    if _livauditsite then do
      _livauditcounts[6] = _livauditcounts[6] + 1
      if _windowready = 0 then _livauditcounts[7] = _livauditcounts[7] + 1
      call livenessauditnote('window.request|operation=' || operation || '|ready=' || _windowready)
    end
]=])
# These four static guards are already independently fixed by the cost generator.
# Hooks sit outside the measured call and run even when its ordinary result is 0.
foreach(_site RANGE 12 15)
  _demand_once(_code "costpassmark = costclock(); costpassvalue = liveness(); _costpassticks[${_site}]" "call livenessauditbegin(${_site}); costpassmark = costclock(); costpassvalue = liveness(); _costpassticks[${_site}]")
  _demand_once(_code "_costpassticks[${_site}] = _costpassticks[${_site}] + costclock() - costpassmark; _costpassclosed[${_site}]" "_costpassticks[${_site}] = _costpassticks[${_site}] + costclock() - costpassmark; call livenessauditend(costpassvalue); _costpassclosed[${_site}]")
endforeach()
