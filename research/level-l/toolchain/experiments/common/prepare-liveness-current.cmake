# Private raw capture extension, included after current cleanup cost seams.
# The .def file is a data schema, never an alternate ownership/liveness algorithm.
foreach(_arg ROOT CAPTURE_DIRECTORY CATALOG_INPUT CAPTURE_PREFIX)
  if(NOT DEFINED ${_arg})
    message(FATAL_ERROR "liveness capture requires ${_arg}")
  endif()
endforeach()
if(LIVENESS_AUDIT)
  message(FATAL_ERROR "capture and demand-audit images are separate controls")
endif()
if(NOT CAPTURE_PREFIX MATCHES "^[/A-Za-z0-9_.-]+$")
  message(FATAL_ERROR "liveness private output prefix needs simple ASCII path spelling")
endif()
_once("  _costconstructedticks = .int\n" "  _costconstructedticks = .int\n  _capturepre = .int[]\n  _capturepost = .int[]\n")
_once("    costindex = .int; _costclockon = 0\n" "    costindex = .int; _costclockon = 0\n    do costindex = 12 to 15; _capturepre[costindex] = 0; _capturepost[costindex] = 0; end\n")
set(_relative
  lib/rxfnsl/rexx/llir.crexx
  lib/rxfnsl/rexx/lllimits.crexx
  lib/rxfnsl/target/lltarget.crexx
  lib/rxfnsl/target/lltargettransfer.crexx
  lib/rxfnsl/target/lltargetcfg.crexx
  lib/rxfnsl/target/lltargetflow.crexx
  lib/rxfnsl/analysis/llirgraph.crexx
  lib/rxfnsl/target/lltargetcleanup.crexx
  lib/rxfnsl/target/io/llrxaspost.crexx)
set(_hashes
  b46bcb6fe43d4c73cb46c7dfd25a5a4667859783a34c892709d15cd31dcac06b
  9a7ef3d09ec538830a4a2fb06d5f35d05e13983f38862b76e32b8f3bf91999cc
  a218c120d7d4bb73b5c8ec957e02001122dba91d7cbcf156e6398ed613823466
  ea24bdc41b902b9b6afb42eefcb9c69b9aa84683fe18d1212d7bc94fcf33bcf8
  f433bbafface698917ae62974af2a123343e7c1450a1ca401f9aca8162f301e7
  38789a31167540d20ae1756fd20d6185e06b46679bb802ec8cb04ee530ab762f
  bc11654704fd55501eca58e32baa632e11b776ff4575b942fb0717ecc82abd7f
  8080797b4e447fa410d0ba3efa1012c49ef52350fa14c99c59ca33c096303b1d
  f1f32a298aac2a7713b77de3513b9c9ffbf3258d4366150e716a213d788bb5fe)
set(_ordinal 0)
# C0/C2 retain their frozen graph input. B3/C3 admission is explicit, so a
# current graph cannot silently replace a baseline owner in an old control.
if(LIVENESS_TRUSTED_TRAVERSAL AND (NOT LIVENESS_BINDING_DEMAND OR NOT LIVENESS_TYPED_CATALOG))
  message(FATAL_ERROR "trusted traversal capture requires binding-demand and typed catalogue")
endif()
foreach(_path IN LISTS _relative)
  list(GET _hashes ${_ordinal} _expected)
  # The current private-getter increment changes no capture fields. Preserve
  # the frozen comparison cohort while admitting its reviewed current owners.
  if(_typed_getters)
    if(_path STREQUAL "lib/rxfnsl/target/lltargettransfer.crexx")
      set(_expected "219595674ad4387b8d5b01fe28880e8d2df2dcf70db5b862b7f01a09479f0fc4")
    endif()
  endif()
  set(_input "${ROOT}/${_path}")
  if(_path STREQUAL "lib/rxfnsl/target/lltargetcleanup.crexx")
    # INPUT was admitted by the outer source-pinned preparer. Its frozen
    # baseline remains usable after the owning checkout advances.
    set(_input "${INPUT}")
    set(_expected "${_identity}")
  endif()
  if(_path STREQUAL "lib/rxfnsl/analysis/llirgraph.crexx")
    if(DEFINED LIVENESS_GRAPH_INPUT)
      set(_input "${LIVENESS_GRAPH_INPUT}")
    endif()
    if(LIVENESS_TRUSTED_TRAVERSAL)
      set(_expected "ad1db6333cbe92396b15e6523190f11340cea9e136e74a99805b402013ef8e7d")
    endif()
  endif()
  file(READ "${_input}" _original)
  string(SHA256 _actual "${_original}")
  if(NOT _actual STREQUAL _expected)
    message(FATAL_ERROR "liveness capture owning source changed: ${_path}")
  endif()
  math(EXPR _ordinal "${_ordinal} + 1")
  get_filename_component(_stem "${_path}" NAME_WE)
  if(_stem STREQUAL "lltargetcleanup")
    set(_source_${_stem} "${_code}")
  else()
    set(_source_${_stem} "${_original}")
  endif()
endforeach()
# The generated catalogue is a prepared authoritative build input, not regenerated.
file(READ "${CATALOG_INPUT}" _source_llrxascatalog)
if(LIVENESS_TYPED_CATALOG)
  if(NOT DEFINED CATALOG_BASELINE_INPUT)
    message(FATAL_ERROR "typed capture requires the original CATALOG_BASELINE_INPUT")
  endif()
  include("${CMAKE_CURRENT_LIST_DIR}/validate-liveness-typed.cmake")
  liveness_validate_typed("${CATALOG_BASELINE_INPUT}" "${CATALOG_INPUT}")
else()
  string(SHA256 _catalog_hash "${_source_llrxascatalog}")
  if(NOT _catalog_hash STREQUAL "2a69bd0a5ca7036cc48129cb88dafdb287b7463744ea06af488d1d1f8dbd09a2")
    message(FATAL_ERROR "liveness capture generated catalogue changed; review layout and getter roles")
  endif()
endif()
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../native/liveness-current-fields.def" _schema_lines)
set(_layout "")
set(_types "")
foreach(_line IN LISTS _schema_lines)
  if(_line MATCHES "^LC_SOURCE\\(([a-z]+),\"([^\"]+)\",\"([^\"]+)\"\\)$")
    set(_type "${CMAKE_MATCH_1}")
    get_filename_component(_stem "${CMAKE_MATCH_2}" NAME_WE)
    set(_stem_${_type} "${_stem}")
    set(_class_${_type} "${CMAKE_MATCH_3}")
  elseif(_line MATCHES "^LC_BEGIN\\(([a-z]+)\\)$")
    set(_type "${CMAKE_MATCH_1}")
    list(APPEND _types "${_type}")
    string(APPEND _layout "{${_type};")
    set(_method_${_type} "  livenesscapture: method = .void\n    arg output = reference .livenesscapture..packet\n    sink = dereference output\n    call sink.putint(1)\n")
    set(_has_object_array_${_type} FALSE)
  elseif(_line MATCHES "^LC_END\\(([a-z]+)\\)$")
    string(APPEND _layout "};")
    string(APPEND _method_${_type} "    return\n")
  elseif(_line MATCHES "^LC_([ISBVTYOAR])\\((_[a-zA-Z0-9_]+)(,([a-z]+))?\\)$")
    set(_kind "${CMAKE_MATCH_1}")
    set(_field "${CMAKE_MATCH_2}")
    set(_child "${CMAKE_MATCH_4}")
    if(_child)
      set(_child_type ".${_stem_${_child}}..${_class_${_child}}")
      if(_child STREQUAL "providers")
        set(_child_type ".lltargettransfer..linkedproviders")
      endif()
    endif()
    string(APPEND _layout "${_kind}:${_field}")
    if(_child)
      string(APPEND _layout ":${_child}")
    endif()
    string(APPEND _layout ";")
    if(_kind STREQUAL "I")
      string(APPEND _method_${_type} "    call sink.putint(${_field})\n")
    elseif(_kind STREQUAL "S")
      string(APPEND _method_${_type} "    call sink.puttext(${_field})\n")
    elseif(_kind STREQUAL "B")
      string(APPEND _method_${_type} "    call sink.putbytes(${_field})\n")
    elseif(_kind STREQUAL "V")
      string(APPEND _method_${_type} "    call sink.putints(${_field})\n")
    elseif(_kind STREQUAL "T")
      string(APPEND _method_${_type} "    call sink.puttexts(${_field})\n")
    elseif(_kind STREQUAL "Y")
      string(APPEND _method_${_type} "    call sink.putblobs(${_field})\n")
    elseif(_kind STREQUAL "O")
      string(APPEND _method_${_type} "    if (${_field} is ${_child_type}) & initialized(${_field}) then call ${_field}.livenesscapture(output)\n    else call sink.putint(0)\n")
    elseif(_kind STREQUAL "R")
      string(APPEND _method_${_type} "    if <refvalid>(${_field}) then do\n      captureref${_field} = dereference ${_field}\n      call captureref${_field}.livenesscapture(output)\n    end\n    else call sink.putint(0)\n")
    elseif(_kind STREQUAL "A")
      if(NOT _has_object_array_${_type})
        string(REPLACE "    sink = dereference output\n" "    sink = dereference output\n    captureindex = .int\n" _method_${_type} "${_method_${_type}}")
        set(_has_object_array_${_type} TRUE)
      endif()
      string(APPEND _method_${_type} "    call sink.putint(${_field}[0])\n    do captureindex = 1 to ${_field}[0]\n      if (${_field}[captureindex] is ${_child_type}) & initialized(${_field}[captureindex]) then do\n")
      if(_type STREQUAL "edit" AND _field STREQUAL "_fields")
        string(APPEND _method_${_type} "        captureoperand = ${_field}[captureindex] as .lltarget..operand\n        call captureoperand.livenesscapture(output)\n")
      else()
        string(APPEND _method_${_type} "        call ${_field}[captureindex].livenesscapture(output)\n")
      endif()
      string(APPEND _method_${_type} "      end\n      else call sink.putint(0)\n    end\n")
    endif()
  elseif(_line MATCHES "^LC_")
    message(FATAL_ERROR "liveness capture unsupported schema declaration: ${_line}")
  endif()
endforeach()
# Append methods at the end of the selected class, preserving existing field and
# method order. A source hash guards comments and the entire extraction grammar.
function(_capture_append stem classname method)
  set(_text "${_source_${stem}}")
  string(REGEX MATCHALL "(^|\n)${classname}: class[^\n]*\n" _heads "${_text}")
  list(LENGTH _heads _count)
  if(NOT _count EQUAL 1)
    message(FATAL_ERROR "liveness capture class boundary unavailable: ${stem}/${classname}")
  endif()
  list(GET _heads 0 _head)
  string(FIND "${_text}" "${_head}" _start)
  string(LENGTH "${_head}" _headsize)
  math(EXPR _body "${_start} + ${_headsize}")
  string(SUBSTRING "${_text}" ${_body} -1 _tail)
  string(REGEX MATCH "\n[A-Za-z][A-Za-z0-9_]*: (class|interface|procedure|initialiser)[^\n]*\n" _next "${_tail}")
  if(_next)
    string(FIND "${_tail}" "${_next}" _offset)
    math(EXPR _end "${_body} + ${_offset}")
  else()
    string(LENGTH "${_text}" _end)
  endif()
  string(SUBSTRING "${_text}" 0 ${_end} _before)
  string(SUBSTRING "${_text}" ${_end} -1 _after)
  set(_source_${stem} "${_before}\n${method}\n${_after}" PARENT_SCOPE)
endfunction()
foreach(_type IN LISTS _types)
  if(DEFINED _stem_${_type})
    _capture_append("${_stem_${_type}}" "${_class_${_type}}" "${_method_${_type}}")
  endif()
endforeach()
# Raw reference topology is separate from numeric stamp equality. No valid(),
# status(), prepare(), fields() or other semantic query is called here.
_capture_append(lltarget module [=[  livenesscapturegraphlink: method = .void
    arg graph = reference .llir..module, output = reference .livenesscapture..packet
    sink = dereference output; expected = reference _graph
    call sink.putint(graph <refsame> expected)
    return
]=])
_capture_append(lltargettransfer profile [=[  livenesscapturelinks: method = .void
    arg owner = reference .lltarget..module, output = reference .livenesscapture..packet
    sink = dereference output
    call sink.putint(<refvalid>(_owner)); call sink.putint(_owner <refsame> owner)
    call sink.putint(<refvalid>(_graph))
    target = dereference owner; call target.livenesscapturegraphlink(_graph,output)
    return
]=])
_capture_append(llirgraph index [=[  livenesscapturelinks: method = .void
    arg owner = reference .llir..module, edges = reference .llirgraph..edgeprofile, output = reference .livenesscapture..packet
    sink = dereference output
    call sink.putint(<refvalid>(_owner)); call sink.putint(_owner <refsame> owner)
    call sink.putint(<refvalid>(_edgeprofile)); call sink.putint(_edgeprofile <refsame> edges)
    return
]=])
_capture_append(lltargetcfg graph [=[  livenesscapturelinks: method = .void
    arg owner = reference .lltarget..module, transfers = reference .lltargettransfer..profile, output = reference .livenesscapture..packet
    sink = dereference output
    call sink.putint(<refvalid>(_owner)); call sink.putint(_owner <refsame> owner)
    call sink.putint(<refvalid>(_profile)); call sink.putint(_profile <refsame> transfers)
    call _index.livenesscapturelinks(reference _ir,reference _edges,output)
    return
]=])
_capture_append(lltargetflow analysis [=[  livenesscapturelinks: method = .void
    arg owner = reference .lltarget..module, transfers = reference .lltargettransfer..profile, cfg = reference .lltargetcfg..graph, output = reference .livenesscapture..packet
    sink = dereference output
    call sink.putint(<refvalid>(_owner)); call sink.putint(_owner <refsame> owner)
    call sink.putint(<refvalid>(_transfers)); call sink.putint(_transfers <refsame> transfers)
    call sink.putint(<refvalid>(_cfg)); call sink.putint(_cfg <refsame> cfg)
    return
]=])
# Catalogue constants are direct operands, not VALUE copies of the full blob.
string(REGEX MATCH "fingerprint: method = \\.string\n    return '([^']+)'" _fingerprint "${_source_llrxascatalog}")
if(NOT _fingerprint)
  message(FATAL_ERROR "liveness catalogue fingerprint declaration unavailable")
endif()
set(_fingerprint "${CMAKE_MATCH_1}")
set(_catalog_method "  livenesscapture: method = .void\n    arg output = reference .livenesscapture..packet\n    sink = dereference output\n    call sink.putint(1)\n    rows = LL_RXAS_ROWS; rowindex = LL_RXAS_ROWINDEX; localprogram = LL_RXAS_LOCAL\n    call sink.putbytes(rows); call sink.putbytes(rowindex); call sink.putbytes(localprogram)\n    call sink.puttext('${_fingerprint}')\n    return\n")
_capture_append(llrxascatalog catalog "${_catalog_method}")
# One private interface method permits raw provider capture without creating a
# transfer -> postlink import cycle. The sole provider implementation is private.
set(_provider_anchor "  observations: method = .int\n    arg member = .int, name = .string, budget = reference .lltargettransfer..ownershipfact, depth = .int\n")
string(FIND "${_source_lltargettransfer}" "${_provider_anchor}" _provider_at)
if(_provider_at LESS 0)
  message(FATAL_ERROR "liveness raw-provider interface seam missing")
endif()
string(LENGTH "${_provider_anchor}" _provider_length)
math(EXPR _provider_after "${_provider_at} + ${_provider_length}")
string(SUBSTRING "${_source_lltargettransfer}" ${_provider_after} -1 _provider_tail)
string(FIND "${_provider_tail}" "${_provider_anchor}" _provider_again)
if(NOT _provider_again EQUAL -1)
  message(FATAL_ERROR "liveness raw-provider interface seam duplicated")
endif()
string(REPLACE "${_provider_anchor}" "${_provider_anchor}  livenesscapture: method = .void\n    arg output = reference .livenesscapture..packet\n" _source_lltargettransfer "${_source_lltargettransfer}")
# Raw module-private serial/policy snapshots do not invoke existing getters.
string(REPLACE "namespace llirgraph expose edgeprofile index cycles access readcensus live" "namespace llirgraph expose edgeprofile index cycles access readcensus live livenesscaptureserial" _source_llirgraph "${_source_llirgraph}")
string(APPEND _source_llirgraph "\nlivenesscaptureserial: procedure = .int expose serial\n  return serial\n")
string(REPLACE "namespace lllimits expose policy describe names beginpolicy endpolicy advisory allowance admit remaining" "namespace lllimits expose policy describe names beginpolicy endpolicy advisory allowance admit remaining livenesscapturepolicy" _source_lllimits "${_source_lllimits}")
string(APPEND _source_lllimits [=[
livenesscapturepolicy: procedure = .void expose _policydepth _policymodes _policywarned
  arg output = reference .livenesscapture..packet
  sink = dereference output; mode = 0
  if _policydepth > 0 then mode = _policymodes[_policydepth]
  call sink.putint(mode)
  warned = _policywarned.tails(); call sink.puttexts(warned)
  return
]=])
set(_snapshot [=[  livenesscapturesnapshot: method = .void
    arg site = .int, returned = .int
    if site < 12 | site > 15 then assembler signal 'ERROR','liveness capture static site unavailable'
    if returned = -1 then do
      if _capturepre[site] | _capturepost[site] then assembler signal 'ERROR','liveness capture repeated pre-state'
      _capturepre[site] = 1
    end
    else do
      if _capturepre[site] = 0 | _capturepost[site] then assembler signal 'ERROR','liveness capture unmatched/repeated post-state'
      _capturepost[site] = 1
    end
    capturepacket = .livenesscapture..packet()
    call capturepacket.begin()
    call capturepacket.putint(1)
    call capturepacket.putint(site); call capturepacket.puttext(_phase)
    call capturepacket.putint(returned)
    call capturepacket.putint(llirgraph..livenesscaptureserial())
    call lllimits..livenesscapturepolicy(reference capturepacket)
    call capturepacket.putint(18)
    call _profile.livenesscapturelinks(reference _current,reference capturepacket)
    call _cfg.livenesscapturelinks(reference _current,reference _profile,reference capturepacket)
    call _flow.livenesscapturelinks(reference _current,reference _profile,reference _cfg,reference capturepacket)
    capturecatalog = .llrxascatalog..catalog()
    call capturecatalog.livenesscapture(reference capturepacket)
    call livenesscapture(reference capturepacket)
    side = 'post'; if returned = -1 then side = 'pre'
    call capturepacket.savefile('@CAPTURE_PREFIX@-' || site || '-' || side || '.bin')
    return
]=])
string(REPLACE "@CAPTURE_PREFIX@" "${CAPTURE_PREFIX}" _snapshot "${_snapshot}")
_capture_append(lltargetcleanup request "${_snapshot}")
set(_code "${_source_lltargetcleanup}")
foreach(_site RANGE 12 15)
  _once("costpassmark = costclock(); costpassvalue = liveness(); _costpassticks[${_site}]" "call livenesscapturesnapshot(${_site},-1); costpassmark = costclock(); costpassvalue = liveness(); _costpassticks[${_site}]")
  _once("_costpassticks[${_site}] = _costpassticks[${_site}] + costclock() - costpassmark; _costpassclosed[${_site}]" "_costpassticks[${_site}] = _costpassticks[${_site}] + costclock() - costpassmark; call livenesscapturesnapshot(${_site},costpassvalue); _costpassclosed[${_site}]")
endforeach()
_once("import rxfnsb\n" "import rxfnsb\nimport livenesscapture\n")
if(LIVENESS_COUNTS)
  include("${CMAKE_CURRENT_LIST_DIR}/prepare-liveness-counts.cmake")
endif()
if(LIVENESS_SOLVER)
  include("${CMAKE_CURRENT_LIST_DIR}/prepare-liveness-solver.cmake")
endif()
# All validation/transformations complete before any private image is written.
file(READ "${CMAKE_CURRENT_LIST_DIR}/../rexx/liveness-current-capture.crexx" _helper)
string(REPLACE "@CAPTURE_LAYOUT@" "${_layout}" _helper "${_helper}")
if(LIVENESS_SOLVER)
  string(APPEND _helper "${_solver_packet_export}")
endif()
if(LIVENESS_COUNTS)
  string(REPLACE "namespace livenesscapture expose packet layout\n" "namespace livenesscapture expose packet layout counterbegin counternote counterend\n" _helper "${_helper}")
  string(APPEND _helper "${_counter_helper}")
endif()
if(LIVENESS_SOLVER_COUNTS)
  string(REPLACE "namespace livenesscapture expose packet layout\n" "namespace livenesscapture expose packet layout counterbegin counternote counterend\n" _helper "${_helper}")
  string(APPEND _helper "${_counter_helper}")
endif()
foreach(_stem llir lllimits lltarget lltargettransfer lltargetcfg lltargetflow llirgraph llrxascatalog llrxaspost)
  set(_text "${_source_${_stem}}")
  string(REGEX MATCHALL "(^|\n)namespace [^\n]+\n" _namespaces "${_text}")
  list(LENGTH _namespaces _namespace_count)
  if(NOT _namespace_count EQUAL 1)
    message(FATAL_ERROR "liveness capture namespace seam changed: ${_stem}")
  endif()
  list(GET _namespaces 0 _namespace)
  string(REPLACE "${_namespace}" "${_namespace}import livenesscapture\n" _text "${_text}")
  set(_source_${_stem} "${_text}")
endforeach()
file(MAKE_DIRECTORY "${CAPTURE_DIRECTORY}")
file(WRITE "${CAPTURE_DIRECTORY}/livenesscapture.crexx" "${_helper}")
if(LIVENESS_SOLVER)
  file(WRITE "${CAPTURE_DIRECTORY}/livenessprepared.crexx" "${_solver_helper}")
endif()
foreach(_stem llir lllimits lltarget lltargettransfer lltargetcfg lltargetflow llirgraph llrxascatalog llrxaspost)
  file(WRITE "${CAPTURE_DIRECTORY}/${_stem}.crexx" "${_source_${_stem}}")
endforeach()
