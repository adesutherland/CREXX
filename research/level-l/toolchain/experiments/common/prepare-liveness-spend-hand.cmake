cmake_minimum_required(VERSION 3.24)
# Research-only current-ISA counterfactual, not an optimiser permission rule.
# Keep the complete prepared B3 graph module and its reviewed live.spend body.
# Independent arms isolate arithmetic computation and fast-path field retention.
foreach(_argument INPUT INPUT_SHA256 OUTPUT)
  if(NOT DEFINED ${_argument} OR "${${_argument}}" STREQUAL "")
    message(FATAL_ERROR "spend hand generation requires ${_argument}")
  endif()
endforeach()
if(NOT DEFINED ARM)
  set(ARM arithmetic)
endif()
if(NOT ARM STREQUAL "arithmetic" AND NOT ARM STREQUAL "fields" AND NOT ARM STREQUAL "clean")
  message(FATAL_ERROR "spend hand ARM must be arithmetic, fields or clean")
endif()
string(LENGTH "${INPUT_SHA256}" _hash_length)
if(NOT _hash_length EQUAL 64 OR NOT INPUT_SHA256 MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "spend hand INPUT_SHA256 must be the reviewed lowercase SHA256")
endif()
if(NOT EXISTS "${INPUT}" OR IS_DIRECTORY "${INPUT}")
  message(FATAL_ERROR "spend hand INPUT must be an existing file")
endif()
file(REAL_PATH "${INPUT}" _input_path)
get_filename_component(_output_absolute "${OUTPUT}" ABSOLUTE)
if(EXISTS "${_output_absolute}")
  if(IS_DIRECTORY "${_output_absolute}")
    message(FATAL_ERROR "spend hand OUTPUT must name a file")
  endif()
  file(REAL_PATH "${_output_absolute}" _output_path)
else()
  if(IS_SYMLINK "${_output_absolute}")
    message(FATAL_ERROR "spend hand OUTPUT must not be a dangling symlink")
  endif()
  get_filename_component(_output_parent "${_output_absolute}" DIRECTORY)
  get_filename_component(_output_name "${_output_absolute}" NAME)
  if(NOT IS_DIRECTORY "${_output_parent}")
    message(FATAL_ERROR "spend hand OUTPUT parent must already exist")
  endif()
  file(REAL_PATH "${_output_parent}" _output_parent)
  set(_output_path "${_output_parent}/${_output_name}")
endif()
if(_input_path STREQUAL _output_path)
  message(FATAL_ERROR "spend hand must not overwrite its baseline input")
endif()
file(SHA256 "${INPUT}" _input_hash)
if(NOT _input_hash STREQUAL INPUT_SHA256)
  message(FATAL_ERROR "spend hand full baseline changed; review the input before generation")
endif()
get_filename_component(_root "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE)
file(SHA256 "${_root}/lib/rxfnsl/analysis/llirgraph.crexx" _source_hash)
if(NOT _source_hash STREQUAL "ad1db6333cbe92396b15e6523190f11340cea9e136e74a99805b402013ef8e7d")
  message(FATAL_ERROR "spend hand graph source changed; review the scalar/lifetime contract")
endif()
file(READ "${INPUT}" _source)
function(_spend_unique text needle output)
  string(FIND "${text}" "${needle}" _position)
  if(_position LESS 0)
    message(FATAL_ERROR "spend hand missing reviewed boundary or instruction: ${needle}")
  endif()
  string(LENGTH "${needle}" _length)
  math(EXPR _after "${_position} + ${_length}")
  string(SUBSTRING "${text}" ${_after} -1 _tail)
  string(FIND "${_tail}" "${needle}" _again)
  if(NOT _again LESS 0)
    message(FATAL_ERROR "spend hand duplicated reviewed boundary or instruction: ${needle}")
  endif()
  set(${output} ${_position} PARENT_SCOPE)
endfunction()
function(_spend_replace old new)
  _spend_unique("${_hand}" "${old}" _position)
  string(REPLACE "${old}" "${new}" _replacement "${_hand}")
  set(_hand "${_replacement}" PARENT_SCOPE)
endfunction()
_spend_unique("${_source}" "\n§llirgraph.live.spend() .locals=" _begin)
_spend_unique("${_source}" "\n§llirgraph.live.status() .locals=" _end)
if(NOT _end GREATER _begin)
  message(FATAL_ERROR "spend hand procedure ordering changed")
endif()
math(EXPR _length "${_end} - ${_begin}")
string(SUBSTRING "${_source}" ${_begin} ${_length} _body)
# Pin the first reviewed actual prepared B3 body, including numeric setup,
# frame size, source/TRACE metadata, fallback CALL and every other operation.
string(SHA256 _body_hash "${_body}")
if(NOT _body_hash STREQUAL "9ebf1e468d76e96cfc5d282b5bc0c519dee6df52eae67c4c2dbb7ccf91380cc4")
  message(FATAL_ERROR "spend hand actual RXAS body changed; review both sites and the complete body")
endif()
_spend_unique("${_body}" "\n   idiv r3,r3,1\n" _divide)
_spend_unique("${_body}" "\n   imult r1,r4,1\n" _multiply)
string(REGEX MATCHALL "\n[ \t]+(idiv|imult)[ \t]+r[0-9]+,[ \t]*r[0-9]+,[ \t]*1[ \t]*\n" _sites "${_body}")
list(LENGTH _sites _site_count)
if(NOT _site_count EQUAL 2)
  message(FATAL_ERROR "spend hand requires exactly the two reviewed RRI literal-one sites")
endif()
set(_hand "${_body}")
if(ARM STREQUAL "arithmetic")
  # The same set_int path retains reference/native-payload retirement even
  # for a dirty destination. Literal-one multiply/divide cannot fail.
  _spend_replace("\n   idiv r3,r3,1\n" "\n   ior r3,r3,0\n")
  _spend_replace("\n   imult r1,r4,1\n" "\n   ior r1,r4,0\n")
elseif(ARM STREQUAL "fields")
  # This sealed prepared-solver consumer has a valid receiver with attr21.
  # On its successful fast path no call, layout change or write to _work can
  # invalidate the retained integer. r7 is unused and outside r8's call
  # window. IGETATTR1 and ICOPY are field writes, not resource-retiring setters.
  # Generic malformed/resuming getter paths are outside this counterfactual.
  _spend_replace([=[   igetattr1 r5,21,a1
   .traceevent "V" 6 "R" "I" "r" 5 6136 6136 0 "_work" ""
   igte r5,r5,0
]=] [=[   igetattr1 r7,21,a1
   .traceevent "V" 6 "R" "I" "r" 7 6136 6136 0 "_work" ""
   igte r5,r7,0
]=])
  _spend_replace("\n   igetattr1 r3,21,a1\n" "\n   icopy r3,r7\n")
  _spend_replace([=[   igetattr1 r2,21,a1
   .traceevent "V" 6 "R" "I" "r" 2 6133 6133 0 "_work" ""
]=] [=[   icopy r2,r7
   .traceevent "V" 6 "R" "I" "r" 2 6133 6133 0 "_work" ""
]=])
  # A successful admit may have executed callbacks. Preserve its actual reload
  # and route it over the fast retained read; no extra branch runs when the
  # original policy guard succeeds. Keep source records in their original
  # order and remap only the first descriptive _work register above.
  _spend_replace([=[l16365iffalse:
l16367iffalse:
   .srcstep 6153 6153 17 "llirgraph.crexx" 2669 5 27 "    _work = _work + amount; return 1"
   igetattr1 r13,21,a1
]=] [=[l16365iffalse:
   .srcstep 6153 6153 17 "llirgraph.crexx" 2669 5 27 "    _work = _work + amount; return 1"
   igetattr1 r13,21,a1
   br lspendhandfieldsadd
l16367iffalse:
   icopy r13,r7
lspendhandfieldsadd:
]=])
else()
  # Scoped clean-destination control, not a general ICOPY rule. Successful
  # ISUB immediately precedes self-DIV and already retired r3's resources.
  # r1 begins clean in this exact procedure's frame and has no reference or
  # native producer; repeat calls cannot dirty it, and admit returns a literal
  # integer. The independent frame/primitive oracle owns these premises.
  _spend_replace("\n   idiv r3,r3,1\n" "\n")
  _spend_replace("\n   imult r1,r4,1\n" "\n   icopy r1,r4\n")
endif()
string(SUBSTRING "${_source}" 0 ${_begin} _prefix)
string(SUBSTRING "${_source}" ${_end} -1 _suffix)
# All validation precedes publication. No other procedure or module envelope
# is regenerated; each arm starts from the same original body, not another arm.
file(WRITE "${OUTPUT}" "${_prefix}${_hand}${_suffix}")
message(STATUS "Prepared live.spend ${ARM} hand arm; full module preserved")
