# Included only by the checked capture generator, before private image writes.
# Existing packet/schema and production solver algorithm remain unchanged.
if(NOT LIVENESS_TRUSTED_TRAVERSAL OR NOT LIVENESS_CAPTURE OR LIVENESS_COUNTS OR LIVENESS_AUDIT OR LIVENESS_PHASES)
  message(FATAL_ERROR "prepared solver requires separate B3 capture without pass counts/audit/phases")
endif()
set(_solver_live_constructor "    _live = index.accessliveness(reference _access,lllimits..remaining(_worklimit,_work),lllimits..remaining(_bytelimit,_bytes))\n")
_once("${_solver_live_constructor}" "    solverwork = lllimits..remaining(_worklimit,_work); solverbytes = lllimits..remaining(_bytelimit,_bytes)\n    call livenesssolverready()\n${_solver_live_constructor}")
_once("    if _live.valid() = 0 then return stop(_live.message(),_live.status())\n    return settle()\n" "    if _live.valid() = 0 then return stop(_live.message(),_live.status())\n    call livenesssolverdone(indexref,solverwork,solverbytes)\n    return settle()\n")
_once("    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks\n" "    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks\n    call livenessprepared..report(diagnostics)\n")
_once("import livenesscapture\n" "import livenesscapture\nimport livenessprepared\n")
# Reuse the raw packet writer after its pre/post guard. A separate prefix keeps
# the ready-solver states distinct from unchanged full-pass entry snapshots.
string(FIND "${_snapshot}" "    capturepacket = .livenesscapture..packet()\n" _solver_packet_at)
if(_solver_packet_at LESS 0)
  message(FATAL_ERROR "prepared solver raw capture seam changed")
endif()
string(SUBSTRING "${_snapshot}" ${_solver_packet_at} -1 _solver_packet_tail)
string(REPLACE "${CAPTURE_PREFIX}-" "${CAPTURE_PREFIX}-solver-" _solver_packet_tail "${_solver_packet_tail}")
set(_solver_snapshot "  livenesssolversnapshot: method = .void\n    arg site = .int, returned = .int\n${_solver_packet_tail}")
set(_solver_methods [=[  livenesssolversite: method = .int
    site = 0
    do candidate = 12 to 15
      if _capturepre[candidate] & _capturepost[candidate] = 0 then do
        if site <> 0 then do; assembler signal 'ERROR','prepared solver multiple active liveness sites'; return 0; end
        site = candidate
      end
    end
    if site = 0 then assembler signal 'ERROR','prepared solver no active liveness site'
    return site
  livenesssolverready: method = .void
    site = livenesssolversite()
    if site = 0 then return
    if _observing then do; assembler signal 'ERROR','prepared solver requires observer-off consumer'; return; end
    call livenesssolversnapshot(site,-1)
    return
  livenesssolverdone: method = .void
    arg owner = reference .llirgraph..index, worklimit = .int, bytelimit = .int
    site = livenesssolversite()
    if site = 0 then return
    call livenessprepared..run(owner,reference _access,reference _live,worklimit,bytelimit,site,_phase)
    call livenessprepared..check(reference _live,site)
    call livenesssolversnapshot(site,1)
    return
]=])
set(_source_lltargetcleanup "${_code}")
_capture_append(lltargetcleanup request "${_solver_methods}\n${_solver_snapshot}")
set(_code "${_source_lltargetcleanup}")
_capture_append(llirgraph live [=[  /** Private overlay receipt, not a production query or proof request.
   * Every result is consumed before release; aggregate bounds cover N<=4096. */
  livenesssolverreceipt: method = .int
    arg ordinal = .int, expose work = .int, expose bytes = .int, expose sample = .int
    work = _work; bytes = _bytes; sample = 0
    if _status <> 'ok' | ordinal < 1 | work < 0 | bytes < 0 | work > 2251799813685247 | bytes > 2251799813685247 then return 0
    cells = <blen>(_in)
    if cells > 0 then do
      cell = (ordinal - 1) % cells
      sample = (<at..u8>(cell) _in) + 2 * (<at..u8>(cell) _out)
    end
    return 1
]=])
_capture_append(llirgraph live [=[  /** Complete raw result record outside the measured interval. */
  livenesssolverstate: method = .binary
    statepacket = .livenesscapture..packet()
    call livenesscapture(reference statepacket)
    return statepacket.livenesssolverdata()
]=])
set(_solver_packet_export [=[
  livenesssolverdata: method = .binary
    return _data
]=])
file(READ "${CMAKE_CURRENT_LIST_DIR}/../rexx/liveness-prepared-solver.crexx" _solver_helper)
if(LIVENESS_SOLVER_COUNTS)
  include("${CMAKE_CURRENT_LIST_DIR}/prepare-liveness-solver-counts.cmake")
endif()
