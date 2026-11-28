# Bounded source-work counters. Capture/source identities were already checked.
# These calls observe only liveness; they never query an analysis or read a
# semantic getter for instrumentation. The ordinary timing image is unchanged.
function(_work_once variable old new)
  set(_text "${${variable}}")
  string(FIND "${_text}" "${old}" _at)
  if(_at LESS 0)
    message(FATAL_ERROR "liveness work missing seam: ${old}")
  endif()
  string(LENGTH "${old}" _length)
  math(EXPR _after "${_at} + ${_length}")
  string(SUBSTRING "${_text}" ${_after} -1 _tail)
  string(FIND "${_tail}" "${old}" _again)
  if(NOT _again EQUAL -1)
    message(FATAL_ERROR "liveness work repeated seam: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _text "${_text}")
  set(${variable} "${_text}" PARENT_SCOPE)
endfunction()
_work_once(_source_lltarget [=[  prepare: method = .void
    graph_ref = reference _graph; graph = dereference graph_ref
]=] [=[  prepare: method = .void
    call livenesscapture..counternote(6)
    graph_ref = reference _graph; graph = dereference graph_ref
]=])
_work_once(_source_lltarget [=[  require: method = .void
    if valid() = 0 then call bad('LL_TARGET_OWNER: stale or foreign record')
]=] [=[  require: method = .void
    call livenesscapture..counternote(7)
    if valid() = 0 then call bad('LL_TARGET_OWNER: stale or foreign record')
]=])
_work_once(_source_lltarget [=[unpack: procedure = .operand
  arg vector = reference .binary, ordinal = .int, owner = .int
]=] [=[unpack: procedure = .operand
  arg vector = reference .binary, ordinal = .int, owner = .int
  call livenesscapture..counternote(4)
]=])
_work_once(_source_lltarget [=[  do i = 1 to ordinal - 1
    at = at + 28 + (<at..u32>(at + 24) bits)
]=] [=[  do i = 1 to ordinal - 1
    call livenesscapture..counternote(5)
    at = at + 28 + (<at..u32>(at + 24) bits)
]=])
_work_once(_source_llir [=[  get: method = .int
    arg row = .int, col = .int
]=] [=[  get: method = .int
    arg row = .int, col = .int
    call livenesscapture..counternote(8)
]=])
_work_once(_source_llir [=[  attribute: method = .binary
    arg op = .int, name = .string
]=] [=[  attribute: method = .binary
    arg op = .int, name = .string
    call livenesscapture..counternote(9)
]=])
_work_once(_source_llir [=[        id = <at..u32>((first + ordinal - 1) * 4) _fieldids
        if _names[id] = name then return ordinal
]=] [=[        id = <at..u32>((first + ordinal - 1) * 4) _fieldids
        call livenesscapture..counternote(10)
        if _names[id] = name then return ordinal
]=])
_work_once(_source_llir [=[    do id = 1 to _fields.size()
      if _fields.get(id,1) = op & _fields.get(id,2) = mode then do
]=] [=[    do id = 1 to _fields.size()
      call livenesscapture..counternote(10)
      if _fields.get(id,1) = op & _fields.get(id,2) = mode then do
]=])
_work_once(_source_llrxascatalog [=[  field: method = .string
    arg opcode = .int, column = .int
]=] [=[  field: method = .string
    arg opcode = .int, column = .int
    call livenesscapture..counternote(2)
]=])
_work_once(_source_llrxascatalog [=[    row = slice as .string
    return word(row,column)
]=] [=[    call livenesscapture..counternote(3,size)
    row = slice as .string
    return word(row,column)
]=])
_work_once(_code "    if _discardready[item.id()] then return _discardvalue[item.id()]\n" [=[    if _discardready[item.id()] then do
      call livenesscapture..counternote(11)
      return _discardvalue[item.id()]
    end
    call livenesscapture..counternote(12)
]=])
# Typed fast paths carry inert generator markers; instrument only this private
# counted image. Reads count loads from the descriptor, not raw bit/token bytes.
if(LIVENESS_TYPED_CATALOG)
  foreach(_kind scalar vector bits text)
    if(_kind STREQUAL "scalar")
      set(_expected 24)
    elseif(_kind STREQUAL "vector")
      set(_expected 10)
    elseif(_kind STREQUAL "bits")
      set(_expected 4)
    else()
      set(_expected 1)
    endif()
    set(_marker "/* LCTYP query ${_kind} */")
    string(REGEX MATCHALL "/\\* LCTYP query ${_kind} \\*/" _markers "${_source_llrxascatalog}")
    list(LENGTH _markers _count)
    if(NOT _count EQUAL _expected)
      message(FATAL_ERROR "typed catalogue query marker changed: ${_kind}")
    endif()
    string(REPLACE "${_marker}" "call livenesscapture..counternote(17)" _source_llrxascatalog "${_source_llrxascatalog}")
  endforeach()
  foreach(_width 4 8)
    if(_width EQUAL 4)
      set(_expected 30)
    else()
      set(_expected 34)
    endif()
    string(REGEX MATCHALL "/\\* LCTYP read ${_width} \\*/" _markers "${_source_llrxascatalog}")
    list(LENGTH _markers _count)
    if(NOT _count EQUAL _expected)
      message(FATAL_ERROR "typed catalogue read marker changed: ${_width}")
    endif()
    string(REPLACE "/* LCTYP read ${_width} */" "call livenesscapture..counternote(18); call livenesscapture..counternote(19,${_width})" _source_llrxascatalog "${_source_llrxascatalog}")
  endforeach()
  _work_once(_source_llrxascatalog "/* LCTYP stringbytes size */" "call livenesscapture..counternote(20,size)")
  if(_source_llrxascatalog MATCHES "/\\* LCTYP")
    message(FATAL_ERROR "typed catalogue has an unsupported counter marker")
  endif()
endif()
# Exactly the four original top-level record scans of this method.
string(FIND "${_code}" "  liveness: method = .int\n" _start)
string(FIND "${_code}" "  liveadd: method = .int\n" _end)
if(_start LESS 0 OR _end LESS _start)
  message(FATAL_ERROR "liveness work source-scan method boundaries missing")
endif()
math(EXPR _length "${_end} - ${_start}")
string(SUBSTRING "${_code}" ${_start} ${_length} _live)
string(REGEX MATCHALL "    do i = 1 to _current.records\\(\\)" _scans "${_live}")
list(LENGTH _scans _scan_count)
if(NOT _scan_count EQUAL 4)
  message(FATAL_ERROR "liveness work expected four current source scans")
endif()
string(REPLACE "    do i = 1 to _current.records()\n" "    do i = 1 to _current.records()\n      call livenesscapture..counternote(1)\n" _newlive "${_live}")
string(REPLACE "${_live}" "${_newlive}" _code "${_code}")
_work_once(_source_llirgraph "      _start[op] = _reads[0] + 1; _count[op] = 0; _retired[op] = 0; _queued[op] = 1; _queue[op] = op\n" "      _start[op] = _reads[0] + 1; _count[op] = 0; _retired[op] = 0; _queued[op] = 1; _queue[op] = op\n      call livenesscapture..counternote(13)\n")
_work_once(_source_llirgraph "      tail = tail + 1; pending[tail] = b; queued[b] = 1; waiting = waiting + 1\n" "      tail = tail + 1; pending[tail] = b; queued[b] = 1; waiting = waiting + 1\n      call livenesscapture..counternote(14)\n")
if(LIVENESS_TRUSTED_TRAVERSAL)
  _work_once(_source_llirgraph "            pending[tail] = source; queued[source] = 1; waiting = waiting + 1\n" "            pending[tail] = source; queued[source] = 1; waiting = waiting + 1\n            call livenesscapture..counternote(14)\n")
else()
  _work_once(_source_llirgraph "          pending[tail] = source; queued[source] = 1; waiting = waiting + 1\n" "          pending[tail] = source; queued[source] = 1; waiting = waiting + 1\n          call livenesscapture..counternote(14)\n")
endif()
_work_once(_source_llirgraph "      waiting = waiting - 1; queued[b] = 0; changed = 0\n" "      waiting = waiting - 1; queued[b] = 0; changed = 0\n      call livenesscapture..counternote(15); call livenesscapture..counternote(16)\n")
_once("  _capturepost = .int[]\n" "  _capturepost = .int[]\n  _capturecountrows = .string[]\n")
_once("    costindex = .int; _costclockon = 0\n" "    costindex = .int; _costclockon = 0\n    assembler setattrs _capturecountrows,0\n")
_once("    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks\n" [=[    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_CONSTRUCTOR|ticks=' || _costconstructedticks
    workrow = .int
    do workrow = 1 to _capturecountrows[0]
      diagnostics[diagnostics[0] + 1] = _capturecountrows[workrow]
    end
]=])
foreach(_site RANGE 12 15)
  _once("call livenesscapturesnapshot(${_site},-1); costpassmark = costclock();" "call livenesscapturesnapshot(${_site},-1); call livenesscapture..counterbegin(); costpassmark = costclock();")
  _once("costpassmark; call livenesscapturesnapshot(${_site},costpassvalue);" "costpassmark; call livenesscapture..counterend(${_site},_phase,_capturecountrows); call livenesscapturesnapshot(${_site},costpassvalue);")
endforeach()
set(_counter_helper [=[
counterstate: initialiser expose _counteractive _countervalues
  _counteractive = 0; _countervalues = .int[]
  counterindex = .int
  do counterindex = 1 to 20; _countervalues[counterindex] = 0; end
  return
counterbegin: procedure = .void expose _counteractive _countervalues
  if _counteractive then assembler signal 'ERROR','nested liveness work counters'
  counterindex = .int
  do counterindex = 1 to 20; _countervalues[counterindex] = 0; end
  _counteractive = 1
  return
counternote: procedure = .void expose _counteractive _countervalues
  arg metric = .int, amount = 1
  if _counteractive = 0 then return
  if metric < 1 | metric > 20 | amount < 0 then assembler signal 'ERROR','invalid liveness work metric'
  _countervalues[metric] = _countervalues[metric] + amount
  return
counterend: procedure = .void expose _counteractive _countervalues
  arg site = .int, scope = .string, expose rows = .string[]
  if _counteractive = 0 then assembler signal 'ERROR','unmatched liveness work counters'
  _counteractive = 0
  rows[rows[0] + 1] = 'LIVENESS_WORK|site=' || site || '|scope=' || scope || @WORK_FIELDS@ || '|graph.queue_pushes=' || (_countervalues[13] + _countervalues[14]) || '|graph.queue_pops=' || _countervalues[15]
  return
]=])
set(_work_names source_visits catalog_fields catalog_rowbytes operand_decodes operand_probes module_prepare record_require table_get attributes schema_probes discard_hits discard_misses census.queue_pushes live.queue_pushes live.queue_pops live.block_visits typed_queries descriptor_reads descriptor_bytes typed_stringbytes)
set(_index 0)
set(_work_fields "")
foreach(_name IN LISTS _work_names)
  math(EXPR _index "${_index} + 1")
  string(APPEND _work_fields "'|${_name}=' || _countervalues[${_index}] || ")
endforeach()
string(REGEX REPLACE " \\|\\| $" "" _work_fields "${_work_fields}")
string(REPLACE "@WORK_FIELDS@" "${_work_fields}" _counter_helper "${_counter_helper}")
