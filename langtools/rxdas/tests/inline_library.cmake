# cREXX License (MIT). Reassemble each module in the installed Level G library
# listing and exercise the resulting Unicode tables without a fallback library.
cmake_minimum_required(VERSION 3.24)
foreach(required IN ITEMS RXDAS RXAS RXAS_BOOT RXLINK RXBVM INPUT_RXBIN LIBRARY WORKING_DIRECTORY)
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
function(check_inline_status_exports listing_var)
  foreach(provider IN ITEMS ollama openai)
    # Both exported status methods carry inline payloads (either source-compiler
    # I4-I7 templates or pure-Rexx/llrxas RXI1 0x52584931 binary capsules).
    if(NOT ${listing_var} MATCHES "[.]meta \"rxfnsg[.]${provider}[.]status\"=\"[.]inline\" (\"I[4-7];[^\r\n]+\"|0x52584931[0-9a-fA-F]+)")
      fail("Missing inline payload for rxfnsg.${provider}.status")
    endif()
  endforeach()
endfunction()
check_inline_status_exports(listing)
string(FIND "${listing}" ".const §rxdas.const." position)
if(position LESS 0)
  fail("rxfnsg listing is missing its binary constant aliases")
endif()

# Each module owns independent procedure names, PCs and .globals. Markers are
# anchored to the beginning of comment lines, outside escaped source literals.
string(REGEX MATCHALL "\n\\* MODULE - [^\r\n]+" markers "${listing}")
set(names)
set(starts)
foreach(marker IN LISTS markers)
  # Stage 1 records the assembly filename. Older installed images use a stem.
  string(REGEX REPLACE "^\n\\* MODULE - " "" module "${marker}")
  string(REGEX REPLACE "[.]rxas$" "" name "${module}")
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
set(expected integer decimal packednumeric unicode rxsocket regex fmtmask qextra
  httpcodec httpcore http httpserver llm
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
    itos r0,r0
    say r0
    load r1,0xc1
    load r2,"IBM-1047"
    call2 r0,codec_decode(),r1,r2
    say r0
    ret 0
]=])
run_at("${work}" "${RXAS}" -n consumer)
# The codec uses strip and changestr for encoding names. Normalization
# uses upper for the form name and binary helpers for its buffers. The
# full runtime would supply another copy of the Unicode core under test.
run_at("${work}" "${RXLINK}" -r strip -r changestr -r binary -r upper -m support.map -o support "${LIBRARY}")
file(READ "${work}/support.map" support_map)
foreach(name IN LISTS names)
  if(support_map MATCHES "\n  ${name}([.]rxas)? from ")
    fail("Level B support unexpectedly supplies a rebuilt module: ${name}")
  endif()
endforeach()
set(vms "${RXBVM}")
if(DEFINED RXTVM AND NOT "${RXTVM}" STREQUAL "")
  list(APPEND vms "${RXTVM}")
endif()

# The product now owns both physical modes. The bootstrap remains
# independent. Keep the large Unicode table in the checked work budget.
foreach(assembler IN ITEMS RXAS RXAS_BOOT RXAS_OPT)
  set(products "${work}/${assembler}")
  file(MAKE_DIRECTORY "${products}")
  set(control "")
  set(flags -n)
  if(assembler STREQUAL "RXAS_OPT")
    set(RXAS_OPT "${RXAS}")
    set(flags -O1 --work 500000000)
  elseif(assembler STREQUAL "RXAS")
    list(APPEND flags --work 500000000)
  endif()
  foreach(name IN LISTS names)
    set(source "${name}.rxas")
    run_at("${work}" "${${assembler}}" ${flags} -o "${products}/${name}.rxbin" "${source}")
    string(APPEND control "INPUT ${name}.rxbin\nINCLUDE ${name}\n")
  endforeach()
  file(WRITE "${products}/library.ctl" "${control}PRESERVE INLINE\nOUTPUT rebuilt\n")
  run_at("${products}" "${RXLINK}" -c library.ctl)
  run_at("${products}" "${RXDAS}" -o rebuilt.rxas rebuilt.rxbin)
  file(READ "${products}/rebuilt.rxas" listing)
  check_inline_status_exports(listing)
  unset(listing)
  foreach(vm IN LISTS vms)
    run_at("${work}" "${vm}" --no-autoload consumer.rxbin "${products}/rebuilt.rxbin" support.rxbin)
    string(REPLACE "\r\n" "\n" output "${command_output}")
    if(NOT "${output}" STREQUAL "strasse\né\nΔ\n2\nA\n")
      fail("Unexpected ${assembler} Unicode output on ${vm}: ${output}")
    endif()
  endforeach()
endforeach()
file(REMOVE_RECURSE "${work}")
message(STATUS "Level G inline metadata, binary aliases and rebuilt Unicode operations passed")
