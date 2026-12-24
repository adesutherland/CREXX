cmake_minimum_required(VERSION 3.24)
foreach(_required IN ITEMS RXAS RXDAS VM GENERATOR WORK)
  if(NOT DEFINED ${_required} OR "${${_required}}" STREQUAL "")
    message(FATAL_ERROR "Missing ${_required}")
  endif()
endforeach()

file(MAKE_DIRECTORY "${WORK}")
set(_ordinary "${WORK}/ordinary.rxas")
set(_foreign "${WORK}/foreign.rxas")

execute_process(COMMAND "${VM}" --no-autoload "${GENERATOR}" -a "${_ordinary}" "${_foreign}"
  RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
string(REPLACE "\r\n" "\n" _out "${_out}")
if(NOT _status STREQUAL "0" OR NOT _out STREQUAL "BYTECOPY_GENERATED|PASS\n" OR NOT _err STREQUAL "")
  message(FATAL_ERROR "bytecopy-driver failed (${_status})\n${_out}\n${_err}")
endif()

foreach(_cell IN ITEMS "0;ordinary" "1;ordinary" "2;ordinary" "2;foreign")
  list(GET _cell 0 _level)
  list(GET _cell 1 _kind)
  set(_src "${WORK}/${_kind}.rxas")
  set(_stem "${WORK}/level-${_level}-${_kind}")
  set(_img "${_stem}.rxbin")
  set(_dis "${_stem}-disassembly.rxas")

  execute_process(COMMAND "${RXAS}" --opt-level "${_level}" --opt-work 100000000 --opt-bytes 100000000
    -o "${_img}" "${_src}"
    RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  if(NOT _status STREQUAL "0")
    message(FATAL_ERROR "rrxas failed on ${_stem} (${_status})\n${_out}\n${_err}")
  endif()

  execute_process(COMMAND "${RXDAS}" -o "${_dis}" "${_img}"
    RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  if(NOT _status STREQUAL "0")
    message(FATAL_ERROR "rxdas failed on ${_stem} (${_status})\n${_out}\n${_err}")
  endif()

  file(READ "${_dis}" _text)
  if(NOT _text MATCHES "bgetu8[ \t]+" OR NOT _text MATCHES "bsetu8[ \t]+")
    message(FATAL_ERROR "Expected scalar byte-copy loop operations in ${_stem}\n${_text}")
  endif()
  if(_kind STREQUAL "foreign")
    string(FIND "${_text}" "copy_sparrow()" _sparrow_pos)
    string(FIND "${_text}" "foreign_entry()" _foreign_pos)
    if(_sparrow_pos LESS 0 OR _foreign_pos LESS 0)
      message(FATAL_ERROR "Missing copy_sparrow or foreign_entry in ${_stem}\n${_text}")
    endif()
    string(SUBSTRING "${_text}" ${_sparrow_pos} -1 _sparrow_tail)
    string(REGEX MATCH "bctp[ \t]+([A-Za-z0-9_]+)," _m1 "${_sparrow_tail}")
    set(_loop_lbl "${CMAKE_MATCH_1}")
    string(SUBSTRING "${_text}" ${_foreign_pos} -1 _foreign_tail)
    string(REGEX MATCH "br[ \t]+([A-Za-z0-9_]+)" _m2 "${_foreign_tail}")
    set(_br_lbl "${CMAKE_MATCH_1}")
    if(_loop_lbl STREQUAL "" OR NOT _loop_lbl STREQUAL _br_lbl)
      message(FATAL_ERROR "Cross-frame branch target mismatch in ${_stem}: loop=${_loop_lbl} foreign=${_br_lbl}\n${_text}")
    endif()
  endif()

  execute_process(COMMAND "${VM}" --no-autoload "${_img}"
    RESULT_VARIABLE _status OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  string(REPLACE "\r\n" "\n" _out "${_out}")
  if(NOT _status STREQUAL "0" OR NOT _out STREQUAL "BYTECOPY_FACETS|PASS\n" OR NOT _err STREQUAL "")
    message(FATAL_ERROR "Unexpected runtime output for ${_stem} (${_status})\n${_out}\n${_err}")
  endif()
endforeach()

message(STATUS "RXAS_BYTECOPY|PASS")
