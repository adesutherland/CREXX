cmake_minimum_required(VERSION 3.24)

# Generate a representation variant, not a second maintained algorithm.
# INPUT is the ordinary array source; OUTPUT is a build-tree .crexx file.
# Only the deliberately bounded source forms below are admitted. New storage,
# nested indexes or unsupported lvalues require review instead of guessing.
if(NOT DEFINED INPUT OR NOT DEFINED OUTPUT)
  message(FATAL_ERROR "ownership packed generation requires INPUT and OUTPUT")
endif()
file(READ "${INPUT}" _source)
string(SHA256 _source_identity "${_source}")
set(_fields bank index owned state map snapshot kind destination source
  head deptask depnext queue pending)

# Before inserting generated bare buffer operands, account for every selected
# field use in the maintained source. A new whole-array argument, assignment or
# return could otherwise become an unnoticed VALUE binary copy after rewriting.
set(_validated "${_source}")
foreach(_field IN LISTS _fields)
  string(REPLACE "_${_field} = .int[]" "" _validated "${_validated}")
endforeach()
string(JOIN "|" _alternatives ${_fields})
string(REGEX REPLACE "_(${_alternatives})\\[[^]]*\\]" "" _validated "${_validated}")
if(_validated MATCHES "(^|[^a-zA-Z_0-9])_(${_alternatives})([^a-zA-Z_0-9]|$)")
  message(FATAL_ERROR "ownership packed unsupported bare selected field: ${CMAKE_MATCH_0}")
endif()

function(_replace_once old new)
  string(FIND "${_source}" "${old}" _position)
  if(_position LESS 0)
    message(FATAL_ERROR "ownership packed source anchor missing: ${old}")
  endif()
  string(LENGTH "${old}" _old_length)
  math(EXPR _after "${_position} + ${_old_length}")
  string(SUBSTRING "${_source}" ${_after} -1 _tail)
  string(FIND "${_tail}" "${old}" _again)
  if(NOT _again EQUAL -1)
    message(FATAL_ERROR "ownership packed source anchor duplicated: ${old}")
  endif()
  string(SUBSTRING "${_source}" 0 ${_position} _before)
  set(_source "${_before}${new}${_tail}" PARENT_SCOPE)
endfunction()

# Arrays stay the source/default representation. Each selected binary remains
# on the same live receiver; no helper receives a VALUE binary argument.
foreach(_field IN LISTS _fields)
  _replace_once("_${_field} = .int[]" "_${_field} = .binary")
endforeach()
if(_source MATCHES "[.]int\\[\\]")
  message(FATAL_ERROR "ownership packed source has an unreviewed numeric array")
endif()

# Keep all existing explicit initialization loops. BRESIZE also zero-fills
# growth; active appended task/dependency entries are written before reads.
# Reserve unused item0 so every positive logical ID is its packed item index.
# This removes representation-only subtraction at each individual access.
_replace_once("started = kernelclock(_timers); _phase = 1\n"
"started = kernelclock(_timers); _phase = 1
    storagebytes = (_roots + 1) * <sizeof..int>
    assembler bresize _bank,storagebytes
    assembler bresize _index,storagebytes
    assembler bresize _owned,storagebytes
    storagebytes = (_roots * 5 + 1) * <sizeof..int>
    assembler bresize _state,storagebytes
    if _dense then do
      storagebytes = (_size * 3 + 1) * <sizeof..int>
      assembler bresize _map,storagebytes
    end
")
_replace_once("_censusus = elapsedus(started,_timers); started = kernelclock(_timers); _phase = 2\n"
"_censusus = elapsedus(started,_timers); started = kernelclock(_timers); _phase = 2
    storagebytes = (_roots * 4 + 1) * <sizeof..int>
    assembler bresize _kind,storagebytes
    assembler bresize _destination,storagebytes
    assembler bresize _source,storagebytes
")
_replace_once("    t = .int; j = .int; i = .int; kind = .int; d = .int; s = .int\n"
"    t = .int; j = .int; i = .int; kind = .int; d = .int; s = .int
    storagebytes = (_roots * 5 + 1) * <sizeof..int>
    assembler bresize _head,storagebytes
    storagebytes = (_roots * 16 + 17) * <sizeof..int>
    assembler bresize _deptask,storagebytes
    assembler bresize _depnext,storagebytes
    storagebytes = (_taskcount + 1) * <sizeof..int>
    assembler bresize _queue,storagebytes
    assembler bresize _pending,storagebytes
")
_replace_once("    r = .int; f = .int; c = .int; expecteddigest = 0\n    started = kernelclock(_timers)\n"
"    r = .int; f = .int; c = .int; expecteddigest = 0
    started = kernelclock(_timers)
    storagebytes = (_roots * 5 + 1) * <sizeof..int>
    assembler bresize _snapshot,storagebytes
")
_replace_once("'|storage=arrays|roots='"
  "'|storage=packed|item.bytes=' || <sizeof..int> || '|roots='")

# Transform only selected bracket accesses. Index syntax is deliberately
# scalar and non-nested. A read becomes one direct packed view; a store keeps
# its original statement/conditional position with a direct packed lvalue.
string(JOIN "|" _alternatives ${_fields})
set(_access "_(${_alternatives})\\[[^]]*\\]")
set(_remaining "${_source}")
set(_original_prefix "")
set(_generated "")
set(_access_count 0)
while(_remaining MATCHES "${_access}")
  string(REGEX MATCH "${_access}" _matched "${_remaining}")
  string(FIND "${_remaining}" "${_matched}" _position)
  string(SUBSTRING "${_remaining}" 0 ${_position} _before)
  string(APPEND _original_prefix "${_before}")
  string(REGEX REPLACE "^(_[a-z]+)\\[([^]]*)\\]$" "\\1" _field "${_matched}")
  string(REGEX REPLACE "^(_[a-z]+)\\[([^]]*)\\]$" "\\2" _index "${_matched}")
  if(NOT _index MATCHES "^[a-zA-Z_0-9 ()+*/%<>-]+$")
    message(FATAL_ERROR "ownership packed unsupported scalar index: ${_matched}")
  endif()
  # Source-array index0 is cardinality, not an element. This fixture never
  # consumes it. Reject obvious new zero/negative literal uses instead of
  # silently returning the newly reserved packed item0. Dynamic positive IDs
  # retain the reviewed fixture-domain proof; this is not a generic lowering.
  string(REGEX REPLACE "[ \t()]" "" _literal_index "${_index}")
  if(_literal_index MATCHES "^[-+]?0+$" OR _literal_index MATCHES "^-[0-9]+$")
    message(FATAL_ERROR "ownership packed nonpositive logical literal index: ${_matched}")
  endif()
  string(LENGTH "${_matched}" _match_length)
  math(EXPR _after "${_position} + ${_match_length}")
  string(SUBSTRING "${_remaining}" ${_after} -1 _tail)
  string(REGEX MATCH "[^;\n]*$" _statement "${_original_prefix}")
  set(_write FALSE)
  if(_tail MATCHES "^[ \t]*=[^=]")
    if(_statement MATCHES "^[ \t]*$" OR
        _statement MATCHES "^[ \t]*if .+ then[ \t]*$")
      set(_write TRUE)
    elseif(NOT _statement MATCHES "^[ \t]*(if |else if |return )" AND
        NOT _statement MATCHES "=[^=]")
      message(FATAL_ERROR "ownership packed unsupported equality/lvalue: ${_statement}${_matched}")
    endif()
  endif()
  if(_write)
    set(_replacement "<packed..int>(${_index}) ${_field}")
  else()
    set(_replacement "(<packed..int>(${_index}) ${_field})")
  endif()
  string(APPEND _generated "${_before}${_replacement}")
  string(APPEND _original_prefix "${_matched}")
  set(_remaining "${_tail}")
  math(EXPR _access_count "${_access_count} + 1")
endwhile()
string(APPEND _generated "${_remaining}")
if(_generated MATCHES "_[a-zA-Z_0-9]+[ \t]*\\[" OR
    _generated MATCHES "[.]int\\[\\]" OR _access_count LESS 1)
  message(FATAL_ERROR "ownership packed residual or absent selected array access")
endif()
# Optional existing-ISA control. The ordinary packed output above is unchanged.
# Six approved groups use seven lexical windows because dense-map storage is
# acquired only inside its existing guard. No source helper call is rewritten.
if(NOT DEFINED LINK_REUSE)
  set(LINK_REUSE OFF)
endif()
string(TOUPPER "${LINK_REUSE}" _link_reuse)
if(NOT _link_reuse MATCHES "^(0|1|OFF|ON|FALSE|TRUE)$")
  message(FATAL_ERROR "ownership LINK_REUSE must be OFF or ON")
endif()

function(_reuse_window name begin end allowed_calls)
  set(_selected_fields ${ARGN})
  string(FIND "${_source}" "${begin}" _position)
  if(_position LESS 0)
    message(FATAL_ERROR "ownership borrow window missing: ${name}")
  endif()
  string(SUBSTRING "${_source}" ${_position} -1 _rest)
  string(LENGTH "${begin}" _begin_length)
  string(SUBSTRING "${_rest}" ${_begin_length} -1 _after_begin)
  string(FIND "${_after_begin}" "${begin}" _duplicate)
  if(NOT _duplicate EQUAL -1)
    message(FATAL_ERROR "ownership borrow window duplicated: ${name}")
  endif()
  string(FIND "${_rest}" "${end}" _end_position)
  if(_end_position LESS _begin_length)
    message(FATAL_ERROR "ownership borrow window end missing: ${name}")
  endif()
  string(SUBSTRING "${_rest}" 0 ${_end_position} _body)
  string(SUBSTRING "${_rest}" ${_end_position} -1 _tail)
  string(LENGTH "${end}" _end_length)
  string(SUBSTRING "${_tail}" ${_end_length} -1 _after_end)
  string(FIND "${_after_end}" "${end}" _duplicate)
  if(NOT _duplicate EQUAL -1)
    message(FATAL_ERROR "ownership borrow window end duplicated: ${name}")
  endif()
  # No lexical exit, handler installation or assembler mutation is admitted
  # inside a window. Calls are only the reviewed fixed-buffer helper closure.
  if(_body MATCHES "(^|[^a-zA-Z_0-9])(return|signal|assembler)([^a-zA-Z_0-9]|$)" OR
      _body MATCHES "[.][a-zA-Z_][a-zA-Z_0-9]*[ \t]*\\(")
    message(FATAL_ERROR "ownership borrow window has an unreviewed exit/effect: ${name}")
  endif()
  string(REGEX MATCHALL "[a-zA-Z_][a-zA-Z_0-9]*[ \t]*\\(" _calls "${_body}")
  foreach(_call IN LISTS _calls)
    string(REGEX REPLACE "[ \t]*\\($" "" _callee "${_call}")
    # A parenthesized condition is syntax, not a callable named if/while.
    if(_callee STREQUAL "if" OR _callee STREQUAL "while")
      continue()
    endif()
    list(FIND allowed_calls "${_callee}" _admitted)
    if(_admitted LESS 0)
      message(FATAL_ERROR "ownership borrow window has an unreviewed call: ${name}/${_callee}")
    endif()
  endforeach()
  string(REGEX MATCH "^[ \t]*" _indent "${begin}")
  set(_setup "")
  foreach(_field IN LISTS _selected_fields)
    if(NOT _body MATCHES "(^|[^a-zA-Z_0-9])_${_field}([^a-zA-Z_0-9]|$)")
      message(FATAL_ERROR "ownership borrow field absent: ${name}/${_field}")
    endif()
    set(_local "borrowed_${name}_${_field}")
    string(APPEND _setup "${_indent}${_local} = .binary\n${_indent}assembler link ${_local},_${_field}\n")
    string(REGEX REPLACE "(^|[^a-zA-Z_0-9])_${_field}([^a-zA-Z_0-9]|$)"
      "\\1${_local}\\2" _body "${_body}")
    if(_body MATCHES "(^|[^a-zA-Z_0-9])_${_field}([^a-zA-Z_0-9]|$)")
      message(FATAL_ERROR "ownership borrow field rewrite incomplete: ${name}/${_field}")
    endif()
  endforeach()
  set(_cleanup "")
  list(REVERSE _selected_fields)
  foreach(_field IN LISTS _selected_fields)
    string(APPEND _cleanup "${_indent}assembler unlink borrowed_${name}_${_field}\n")
  endforeach()
  string(SUBSTRING "${_source}" 0 ${_position} _prefix)
  set(_source "${_prefix}${_setup}${_body}${_cleanup}${_tail}" PARENT_SCOPE)
  math(EXPR _next_count "${_reuse_count} + 1")
  set(_reuse_count ${_next_count} PARENT_SCOPE)
endfunction()

if(_link_reuse MATCHES "^(1|ON|TRUE)$")
  set(_source "${_generated}")
  set(_reuse_count 0)
  _replace_once("    if _dense then do i = 1 to _size * 3; <packed..int>(i) _map = 0; end\n"
"    if _dense then do
      do i = 1 to _size * 3; <packed..int>(i) _map = 0; end
    end
")
  _reuse_window(census
    "    do i = 1 to _roots\n      <packed..int>(i) _bank = 0;"
    "    if _dense then do\n      do i = 1 to _size * 3;" ""
    bank index owned state)
  _reuse_window(map
    "      do i = 1 to _size * 3; <packed..int>(i) _map = 0; end\n"
    "    end\n    do i = 1 to _roots; ignored = lookup(i); end\n" ""
    map)
  _reuse_window(depinit
    "    do i = 1 to _roots * 5; <packed..int>(i) _head = 0; end\n"
    "    do t = 1 to _taskcount\n      kind =" ""
    head queue pending)
  _reuse_window(pop
    "      do while _qsize > 0 & _error = 0\n"
    "    end\n    else do\n      _changed = 1\n" "apply"
    queue pending)
  _reuse_window(arcs
    "      do while a > 0\n"
    "    end\n    return\n  apply: method = .void\n" "enqueue"
    deptask depnext)
  _reuse_window(copy
    "    do r = 1 to _roots\n      do f = 0 to 4\n        c = cell(r,f); <packed..int>(c) _snapshot ="
    "    _snapshotus = elapsedus(started,_timers);" "cell"
    state snapshot)
  _reuse_window(oracle
    "    do r = 1 to _roots\n      do f = 0 to 4\n        c = cell(r,f); wanted = expected(r,f)\n"
    "    if _digest <> expecteddigest then" "cell;expected"
    snapshot)
  if(NOT _reuse_count EQUAL 7)
    message(FATAL_ERROR "ownership borrow lexical window count changed")
  endif()
  _replace_once("'|storage=packed|item.bytes='" "'|storage=packed-borrowed|item.bytes='")
  set(_generated "${_source}")
endif()

get_filename_component(_directory "${OUTPUT}" DIRECTORY)
file(MAKE_DIRECTORY "${_directory}")
file(WRITE "${OUTPUT}"
  "/* Generated from ownership-kernel.crexx SHA256 ${_source_identity}.\n * Edit the maintained array source and representation generator, not this file. */\n${_generated}")
