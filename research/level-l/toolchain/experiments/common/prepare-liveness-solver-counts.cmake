# Bounded active-only observation of the unchanged prepared solver body.
# The ordinary generated graph/helper contains no counter calls or active tests.
function(_solver_once variable old new)
  set(_text "${${variable}}")
  string(FIND "${_text}" "${old}" _at)
  if(_at LESS 0)
    message(FATAL_ERROR "prepared solver counter seam missing: ${old}")
  endif()
  string(LENGTH "${old}" _length)
  math(EXPR _after "${_at} + ${_length}")
  string(SUBSTRING "${_text}" ${_after} -1 _tail)
  string(FIND "${_tail}" "${old}" _again)
  if(NOT _again EQUAL -1)
    message(FATAL_ERROR "prepared solver counter seam repeated: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _text "${_text}")
  set(${variable} "${_text}" PARENT_SCOPE)
endfunction()
string(FIND "${_source_llirgraph}" "live: class\n" _solver_live_at)
if(_solver_live_at LESS 0)
  message(FATAL_ERROR "prepared solver live class changed")
endif()
string(SUBSTRING "${_source_llirgraph}" ${_solver_live_at} -1 _solver_original_live)
set(_solver_live "${_solver_original_live}")
_solver_once(_solver_live "    if _status <> 'building' then return\n    work = _worklimit; bytes = _bytelimit; owner = _owner\n" "    if _status <> 'building' then return\n    call livenesscapture..counternote(1)\n    work = _worklimit; bytes = _bytelimit; owner = _owner\n")
_solver_once(_solver_live "    arg amount = .int\n    policy_guard1 = .int\n" "    arg amount = .int\n    call livenesscapture..counternote(2)\n    policy_guard1 = .int\n")
_solver_once(_solver_live "    do b = 1 to _blocks\n      queued[b] = 0\n" "    do b = 1 to _blocks\n      call livenesscapture..counternote(3)\n      queued[b] = 0\n")
_solver_once(_solver_live "        do while op > 0\n          if spend(1) = 0 then return\n" "        do while op > 0\n          call livenesscapture..counternote(4)\n          if spend(1) = 0 then return\n")
_solver_once(_solver_live "            do i = 1 to accesscount\n              if spend(1) = 0 then return\n" "            do i = 1 to accesscount\n              call livenesscapture..counternote(5)\n              if spend(1) = 0 then return\n")
_solver_once(_solver_live "      tail = tail + 1; pending[tail] = b; queued[b] = 1; waiting = waiting + 1\n" "      tail = tail + 1; pending[tail] = b; queued[b] = 1; waiting = waiting + 1\n      call livenesscapture..counternote(6)\n")
_solver_once(_solver_live "      waiting = waiting - 1; queued[b] = 0; changed = 0\n" "      waiting = waiting - 1; queued[b] = 0; changed = 0\n      call livenesscapture..counternote(7)\n")
_solver_once(_solver_live "      do i = 1 to domaincount\n        if spend(1) = 0 then return\n" "      do i = 1 to domaincount\n        call livenesscapture..counternote(8)\n        if spend(1) = 0 then return\n")
_solver_once(_solver_live "          do j = 1 to successorcount\n            if spend(1) = 0 then return\n" "          do j = 1 to successorcount\n            call livenesscapture..counternote(9)\n            if spend(1) = 0 then return\n")
_solver_once(_solver_live "            pending[tail] = source; queued[source] = 1; waiting = waiting + 1\n" "            pending[tail] = source; queued[source] = 1; waiting = waiting + 1\n            call livenesscapture..counternote(10)\n")
string(REPLACE "${_solver_original_live}" "${_solver_live}" _source_llirgraph "${_source_llirgraph}")
# Both trusted and checked scans are observed. Only trusted projected solves
# are admitted here; zero edge rows must produce zero calls/probes in this cell.
_solver_once(_source_llirgraph [=[walkhas: procedure = .int
  arg expose domains = .int[], expose kinds = .int[], first = .int, count = .int, domain = .int, kind = .int
  do i = first to first + count - 1
]=] [=[walkhas: procedure = .int
  arg expose domains = .int[], expose kinds = .int[], first = .int, count = .int, domain = .int, kind = .int
  call livenesscapture..counternote(11)
  do i = first to first + count - 1
    call livenesscapture..counternote(12)
]=])
_solver_once(_source_llirgraph [=[  edgehas: method = .int
    arg op = .int, ordinal = .int, d = .int, kind = .int
    i = .int; edge = .int
]=] [=[  edgehas: method = .int
    arg op = .int, ordinal = .int, d = .int, kind = .int
    call livenesscapture..counternote(11)
    i = .int; edge = .int
]=])
_solver_once(_source_llirgraph "    do i = _edgestart[edge] to _edgestart[edge] + _edgecount[edge] - 1\n      if _edgedomain[i] = d & _edgekind[i] = kind then return 1\n" "    do i = _edgestart[edge] to _edgestart[edge] + _edgecount[edge] - 1\n      call livenesscapture..counternote(12)\n      if _edgedomain[i] = d & _edgekind[i] = kind then return 1\n")
_solver_once(_solver_helper "import llirgraph\n" "import llirgraph\nimport livenesscapture\n")
_solver_once(_solver_helper "  /* LPREP first begin */" "  call livenesscapture..counterbegin()")
_solver_once(_solver_helper "  /* LPREP first end */" "  call livenesscapture..counterend(site,scope || ':warmup',_solver_rows)")
_solver_once(_solver_helper "  /* LPREP repeat begin */" "  call livenesscapture..counterbegin()")
_solver_once(_solver_helper "  /* LPREP repeat end */" "  call livenesscapture..counterend(site,scope || ':reused',_solver_rows)")
file(READ "${CMAKE_CURRENT_LIST_DIR}/../rexx/liveness-work-counters.crexx.in" _counter_helper)
_solver_once(_counter_helper "'LIVENESS_WORK|site='" "'LIVENESS_SOLVER_WORK|site='")
_solver_once(_counter_helper " || '|graph.queue_pushes=' || (_countervalues[13] + _countervalues[14]) || '|graph.queue_pops=' || _countervalues[15]" "")
set(_solver_names solve_calls spend_checks initial_blocks operations access_rows queue_initial_pushes queue_pops domain_visits successor_domain_visits queue_requeues edgehas_calls edgehas_probes)
set(_solver_index 0)
set(_solver_fields "")
foreach(_solver_name IN LISTS _solver_names)
  math(EXPR _solver_index "${_solver_index} + 1")
  string(APPEND _solver_fields "'|${_solver_name}=' || _countervalues[${_solver_index}] || ")
endforeach()
string(REGEX REPLACE " \\|\\| $" "" _solver_fields "${_solver_fields}")
string(REPLACE "@WORK_FIELDS@" "${_solver_fields}" _counter_helper "${_counter_helper}")
