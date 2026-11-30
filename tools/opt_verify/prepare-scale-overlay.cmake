cmake_minimum_required(VERSION 3.24)
# An opt-in observation derivative. Production sources are read-only inputs;
# disabled/ordinary preparation never uses these files. Owner identities and
# exact callsite cardinalities fail closed when the reviewed seams drift.
if(NOT DEFINED ROOT OR NOT DEFINED OUTPUT_DIRECTORY)
  message(FATAL_ERROR "scale overlay requires ROOT and OUTPUT_DIRECTORY")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/instrument-scale-loops.cmake")
set(_owners
  target/lltargetcleanup target/lltargetflow target/lltargettransfer
  target/lltargetcfg target/llrxasssa target/lltargetnormalize
  target/lltargetremap analysis/llirgraph analysis/llirssa
  target/io/llrxasinput target/io/llrxasoutput)
set(_hashes
  0b017fb07963eb80bacd934eb4592e9be652f20c68b305ab8ad5c66ad313136d
  071b3b62a5aef54f39332ac1d234bcf4bcd9ac5ae45c19bc19c64890a247a4bb
  406ab73b12ae13f7a9233686fdcc91e701bb2cf760c5954eac2a32bb69509e96
  f433bbafface698917ae62974af2a123343e7c1450a1ca401f9aca8162f301e7
  b77d952791ce043150aacaddeb261cec72e903d78d7360c17839d82b32a53b90
  34bb3486be6e9ced44458ba4cf922191502dd28f3e3ec1b76d8a34cdd40794b1
  fa6597c1e431ff79db2d8e848db6fba4a29e1947cdbbdb62442bfd567cecf4d8
  e23084926a74fa3a3e89e1b833429a03b98022a72f6a81cb20f8ecf5c85b1e1a
  cb84ccced11e3fb1f1691325277e086072dbb038f113d340c0f6ff2f904c3781
  f28f82729d68f18bfe7523b7674a7c156ee936c69cea998bb4417eff2c65e7fe
  997ad0b27ee61b3c6ea6221d9e7a5bfaab3e1ae53bbe78dc3a13d50d906f6ffb)

function(_once old new)
  string(FIND "${_code}" "${old}" _at)
  if(_at LESS 0)
    message(FATAL_ERROR "scale overlay missing seam: ${old}")
  endif()
  string(LENGTH "${old}" _length)
  math(EXPR _after "${_at} + ${_length}")
  string(SUBSTRING "${_code}" ${_after} -1 _tail)
  string(FIND "${_tail}" "${old}" _duplicate)
  if(NOT _duplicate EQUAL -1)
    message(FATAL_ERROR "scale overlay duplicated seam: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _code "${_code}")
  set(_code "${_code}" PARENT_SCOPE)
endfunction()

file(MAKE_DIRECTORY "${OUTPUT_DIRECTORY}")
set(_ordinal 0)
foreach(_owner IN LISTS _owners)
  list(GET _hashes ${_ordinal} _expected)
  math(EXPR _ordinal "${_ordinal} + 1")
  file(READ "${ROOT}/lib/rxfnsl/${_owner}.crexx" _code)
  string(SHA256 _actual "${_code}")
  if(NOT _actual STREQUAL _expected)
    message(FATAL_ERROR "scale owner changed; review pass/loop seams: ${_owner}")
  endif()
  # Plain DO blocks receive no visit. Every reviewed controlled header uses
  # the same seam owner as the deliberately nested quadratic calibration.
  opt_verify_instrument_loops("${_code}" "lib/rxfnsl/${_owner}.crexx" _code)
  _once("options levelb\n" "options levelb\nimport opt_meter\n")
  if(_owner STREQUAL "target/lltargetcleanup")
    # Constructor and each pass invocation are independent scopes. Attributing
    # shared facts, liveness and rematerialization to PREPARE avoids counting
    # them twice as both DEAD and COPIES work.
    _once("  request = .request\n" "  call opt_meter..beginpass(1)\n  request = .request\n")
    _once("  return request.run()\n" "  call opt_meter..endpass(1)\n  return request.run()\n")
    _once("    context = lltargetnormalize..codeview(reference _current," "    call opt_meter..beginpass(1)\n    context = lltargetnormalize..codeview(reference _current,")
    _once("    status = context.status()\n" "    call opt_meter..endpass(1)\n    status = context.status()\n")
    _once("  runpasses: method = .void\n" "  runpasses: method = .void\n    meter_result = .int\n")
    string(FIND "${_code}" "  runpasses: method = .void\n" _begin)
    string(FIND "${_code}" "/** Optional, bounded cleanup" _end)
    if(_begin LESS 0 OR _end LESS _begin)
      message(FATAL_ERROR "scale overlay runpasses boundaries changed")
    endif()
    string(SUBSTRING "${_code}" 0 ${_begin} _prefix)
    math(EXPR _length "${_end} - ${_begin}")
    string(SUBSTRING "${_code}" ${_begin} ${_length} _passes)
    string(SUBSTRING "${_code}" ${_end} -1 _suffix)
    set(_names facts permutations forward aliases branches liveness dead emptymaps assignmentbindings coalesce assignment layout prune render integeridentities typedgetters)
    set(_counts 3 1 4 2 2 4 4 5 1 1 1 1 1 3 1 1)
    set(_groups 1 2 2 2 3 1 5 1 1 6 7 4 3 1 2 2)
    set(_site 0)
    foreach(_name IN LISTS _names)
      list(GET _counts ${_site} _expected_count)
      list(GET _groups ${_site} _group)
      math(EXPR _site "${_site} + 1")
      string(REGEX MATCHALL "if ${_name}\\([^()\n]*\\) = 0 then leave" _matches "${_passes}")
      list(LENGTH _matches _count)
      if(NOT _count EQUAL _expected_count)
        message(FATAL_ERROR "scale ${_name}: expected ${_expected_count} sites, found ${_count}")
      endif()
      foreach(_match IN LISTS _matches)
        string(REGEX REPLACE "^if (.+) = 0 then leave$" "\\1" _call "${_match}")
        set(_actual_group ${_group})
        if(_name STREQUAL "forward" AND _call STREQUAL "forward(1)")
          set(_actual_group 6)
        endif()
        set(_replacement "call opt_meter..beginpass(${_actual_group}); meter_result = ${_call}; call opt_meter..endpass(${_actual_group}); if meter_result = 0 then leave")
        string(FIND "${_passes}" "${_match}" _at)
        string(SUBSTRING "${_passes}" 0 ${_at} _before)
        string(LENGTH "${_match}" _match_length)
        math(EXPR _after "${_at} + ${_match_length}")
        string(SUBSTRING "${_passes}" ${_after} -1 _tail)
        set(_passes "${_before}${_replacement}${_tail}")
      endforeach()
    endforeach()
    set(_code "${_prefix}${_passes}${_suffix}")
  endif()
  get_filename_component(_name "${_owner}" NAME)
  file(WRITE "${OUTPUT_DIRECTORY}/${_name}.crexx" "/* Private deterministic primary-visit overlay; source owner ${_owner}. */\n${_code}")
endforeach()
file(READ "${CMAKE_CURRENT_LIST_DIR}/scale_quadratic.rexx.in" _calibration)
opt_verify_instrument_loops("${_calibration}" "tools/opt_verify/scale_quadratic.rexx.in" _calibration)
file(WRITE "${OUTPUT_DIRECTORY}/scalequadratic.rexx" "${_calibration}")
