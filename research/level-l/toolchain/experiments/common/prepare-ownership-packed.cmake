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
get_filename_component(_directory "${OUTPUT}" DIRECTORY)
file(MAKE_DIRECTORY "${_directory}")
file(WRITE "${OUTPUT}"
  "/* Generated from ownership-kernel.crexx SHA256 ${_source_identity}.\n * Edit the maintained array source and representation generator, not this file. */\n${_generated}")
