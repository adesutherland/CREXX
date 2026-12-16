# cREXX License (MIT). Reassemble each module in the installed Level G library
# listing and exercise the resulting Unicode tables without a fallback library.
cmake_minimum_required(VERSION 3.24)
foreach(required IN ITEMS RXDAS RXAS RXAS_BOOT LLRXAS RXLINK RXBVM INPUT_RXBIN WORKING_DIRECTORY)
  if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
    message(FATAL_ERROR "Missing ${required}")
  endif()
endforeach()

string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef token)
set(work "${WORKING_DIRECTORY}/rxfnsg-roundtrip-${token}")
if(EXISTS "${work}")
  message(FATAL_ERROR "Round-trip working directory already exists: ${work}")
endif()
file(MAKE_DIRECTORY "${work}")

function(fail reason)
  file(REMOVE_RECURSE "${work}")
  message(FATAL_ERROR "${reason}")
endfunction()

function(run_at directory)
  execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${directory}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(NOT "${status}" STREQUAL "0")
    string(SUBSTRING "${output}\n${error}" 0 2500 diagnostic)
    fail("${ARGV1} failed in ${directory} (${status})\n${diagnostic}")
  endif()
  set(command_output "${output}" PARENT_SCOPE)
endfunction()

run_at("${work}" "${RXDAS}" -o listing.rxas "${INPUT_RXBIN}")
file(SIZE "${work}/listing.rxas" bytes)
if(bytes GREATER 50000000)
  fail("rxfnsg listing exceeds its 50 MB bound: ${bytes} bytes")
endif()
file(READ "${work}/listing.rxas" listing)
foreach(needle IN ITEMS [=[.meta "rxfnsg.ollama.status"=".inline"]=]
                        [=[.meta "rxfnsg.openai.status"=".inline"]=] ".const §rxdas.const.")
  string(FIND "${listing}" "${needle}" position)
  if(position LESS 0)
    fail("rxfnsg listing is missing ${needle}")
  endif()
endforeach()

# Each module owns independent procedure names, PCs and .globals. Markers are
# anchored to the beginning of comment lines, outside escaped source literals.
string(REGEX MATCHALL "\n\\* MODULE - [^\r\n]+" markers "${listing}")
set(names)
set(starts)
foreach(marker IN LISTS markers)
  string(REGEX REPLACE "^\n\\* MODULE - " "" name "${marker}")
  if(NOT name MATCHES "^[a-zA-Z0-9_]+$" OR name IN_LIST names)
    fail("Unexpected or duplicate module name: ${name}")
  endif()
  string(FIND "${listing}" "${marker}\n" at)
  if(at LESS 0)
    string(FIND "${listing}" "${marker}\r\n" at)
  endif()
  if(at LESS 0)
    fail("Module marker missing for ${name}")
  endif()
  list(APPEND names "${name}")
  list(APPEND starts ${at})
endforeach()
# Require every member of the Level G product and its shared Unicode core.
set(expected integer decimal packednumeric unicode httpcodec httpcore http httpserver llm
  unicode_casefold unicode_case_mapping unicode_codec unicode_grapheme unicode_normalization unicode_api)
set(sorted "${names}")
list(SORT sorted)
list(SORT expected)
if(NOT "${sorted}" STREQUAL "${expected}")
  fail("Unexpected Level G module inventory: ${names}")
endif()
string(LENGTH "${listing}" end)
list(APPEND starts ${end})
set(index 0)
foreach(name IN LISTS names)
  list(GET starts ${index} first)
  math(EXPR index "${index}+1")
  list(GET starts ${index} next)
  math(EXPR size "${next}-${first}")
  string(SUBSTRING "${listing}" ${first} ${size} body)
  file(WRITE "${work}/${name}.rxas" "${body}")
endforeach()
unset(listing)
unset(body)

file(WRITE "${work}/consumer.rxas" [=[.globals=0
rxunicode.tocasefold() .expose=rxunicode.tocasefold
rxunicode.tonfc() .expose=rxunicode.tonfc
rxunicode.touppercase() .expose=rxunicode.touppercase
rxunicode.graphemecount() .expose=rxunicode.graphemecount
codec_decode() .expose=_rxunicode.unicode_decode
main() .locals=3
    load r1,"Straße"
    call1 r0,rxunicode.tocasefold(),r1
    say r0
    load r1,"é"
    call1 r0,rxunicode.tonfc(),r1
    say r0
    load r1,"δ"
    call1 r0,rxunicode.touppercase(),r1
    say r0
    load r1,"áb"
    call1 r0,rxunicode.graphemecount(),r1
    itos r0
    say r0
    load r1,0xc1
    load r2,"IBM-1047"
    call2 r0,codec_decode(),r1,r2
    say r0
    ret 0
]=])
run_at("${work}" "${RXAS}" -n consumer)
set(vms "${RXBVM}")
if(DEFINED RXTVM AND NOT "${RXTVM}" STREQUAL "")
  list(APPEND vms "${RXTVM}")
endif()

foreach(assembler IN ITEMS RXAS RXAS_BOOT LLRXAS)
  set(products "${work}/${assembler}")
  file(MAKE_DIRECTORY "${products}")
  set(control "")
  set(flags -n)
  if(assembler STREQUAL "LLRXAS")
    # Allow the full normalization table to pass through the assembly work ledger.
    list(APPEND flags --work 500000000)
  endif()
  foreach(name IN LISTS names)
    set(source "${name}.rxas")
    run_at("${work}" "${${assembler}}" ${flags} -o "${products}/${name}.rxbin" "${source}")
    string(APPEND control "INPUT ${name}.rxbin\nINCLUDE ${name}\n")
  endforeach()
  file(WRITE "${products}/library.ctl" "${control}PRESERVE INLINE\nOUTPUT rebuilt\n")
  run_at("${products}" "${RXLINK}" -c library.ctl)
  foreach(vm IN LISTS vms)
    run_at("${work}" "${vm}" consumer.rxbin "${products}/rebuilt.rxbin")
    string(REPLACE "\r\n" "\n" output "${command_output}")
    if(NOT "${output}" STREQUAL "strasse\né\nΔ\n2\nA\n")
      fail("Unexpected ${assembler} Unicode output on ${vm}: ${output}")
    endif()
  endforeach()
endforeach()
file(REMOVE_RECURSE "${work}")
message(STATUS "Level G inline metadata, binary aliases and rebuilt Unicode operations passed")
