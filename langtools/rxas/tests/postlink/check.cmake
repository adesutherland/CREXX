# One selected ordinary VM cell. Independent source/hand targets own values and
# physical observations; no output is recorded as a new golden.
foreach(required VM ASSEMBLER LINKER HELPER COMMAND_IMAGE OWNER_IMAGE SOURCE WORK)
  if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
    message(FATAL_ERROR "Missing ${required}")
  endif()
endforeach()
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef nonce)
set(task "${WORK}-${nonce}")
if(EXISTS "${task}")
  message(FATAL_ERROR "Refusing existing post-link scratch ${task}")
endif()
file(MAKE_DIRECTORY "${task}")

function(run_checked)
  execute_process(COMMAND ${ARGN} RESULT_VARIABLE result
    OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 90)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "Post-link control failed (${result}): ${ARGN}\n${out}\n${err}")
  endif()
  set(last_output "${out}" PARENT_SCOPE)
endfunction()

run_checked("${ASSEMBLER}" -n -o "${task}/root" "${SOURCE}/root.rxas")
foreach(kind quiet frame code)
  set(arm "${task}/${kind}")
  file(MAKE_DIRECTORY "${arm}" "${arm}/context")
  run_checked("${ASSEMBLER}" -n -o "${arm}/provider" "${SOURCE}/${kind}.rxas")
  run_checked("${ASSEMBLER}" -n -o "${arm}/hand" "${SOURCE}/${kind}.expected.rxas")
  run_checked("${LINKER}" -o "${arm}/normal" "${task}/root.rxbin" "${arm}/provider.rxbin")
  run_checked("${LINKER}" -o "${arm}/hand-linked" "${arm}/hand.rxbin" "${arm}/provider.rxbin")
  run_checked("${VM}" "${arm}/normal.rxbin")
  set(normal "${last_output}")
  run_checked("${VM}" "${arm}/hand-linked.rxbin")
  set(hand "${last_output}")
  if(kind STREQUAL "quiet")
    set(expected "8\n")
  elseif(kind STREQUAL "frame")
    set(expected "9\n8\n")
  else()
    # Three 3-cell LOADs precede a 4-cell CALL at cell9. VM_ADVANCE
    # captures its next-PC13; METALOADCALLERADDR exposes that numeric offset.
    set(expected "13\n8\n")
  endif()
  if(NOT normal STREQUAL expected OR NOT hand STREQUAL expected)
    message(FATAL_ERROR "${kind}: independent ordinary/hand value mismatch: [${normal}] [${hand}]")
  endif()
  run_checked("${VM}" "${COMMAND_IMAGE}" -a --helper "${HELPER}"
    --rxas "${ASSEMBLER}" --image "${arm}/normal.rxbin"
    --scratch "${arm}/context" --procedure main -o "${arm}/cleaned.rxbin")
  set(diagnostic "${last_output}")
  run_checked("${VM}" "${arm}/cleaned.rxbin")
  if(NOT last_output STREQUAL expected)
    message(FATAL_ERROR "${kind}: shared cleanup changed independent values: [${last_output}]")
  endif()
  file(READ "${arm}/context/cleaned-root.rxas" cleaned)
  if(kind STREQUAL "quiet")
    if(NOT diagnostic MATCHES "linked-root: changed:" OR cleaned MATCHES "load[ \t]+r[0-9]+,[ \t]*9([ \t\r\n]|$)")
      message(FATAL_ERROR "quiet: shared cleanup must remove the unobserved literal9 store\n${diagnostic}\n${cleaned}")
    endif()
    file(MAKE_DIRECTORY "${arm}/terminal-context")
    run_checked("${VM}" "${COMMAND_IMAGE}" -a --helper "${HELPER}"
      --rxas "${ASSEMBLER}" --image "${arm}/normal.rxbin"
      --scratch "${arm}/terminal-context" --procedure main
      --capabilities "dead assign" -o "${arm}/terminal.rxbin")
    if(NOT last_output MATCHES "linked-root: changed:")
      message(FATAL_ERROR "quiet: terminal schedule must publish cleanup\n${last_output}")
    endif()
    run_checked("${VM}" "${arm}/terminal.rxbin")
    if(NOT last_output STREQUAL expected)
      message(FATAL_ERROR "quiet: terminal cleanup disagrees with independent hand value8\n${last_output}")
    endif()
    file(READ "${arm}/terminal-context/cleaned-root.rxas" terminal)
    if(terminal MATCHES "load[ \t]+r[0-9]+,[ \t]*9([ \t\r\n]|$)")
      message(FATAL_ERROR "quiet: terminal cleanup retained dead literal9\n${terminal}")
    endif()
    # Exercise refusal at the public publication boundary with a valid image
    # already present, rather than only checking the in-memory API owner.
    file(SHA256 "${arm}/cleaned.rxbin" before_refusal)
    file(MAKE_DIRECTORY "${arm}/refusal-context")
    execute_process(COMMAND "${VM}" "${COMMAND_IMAGE}" -a --helper "${HELPER}"
      --rxas "${ASSEMBLER}" --image "${arm}/normal.rxbin"
      --scratch "${arm}/refusal-context" --procedure main --work 1
      -o "${arm}/cleaned.rxbin" RESULT_VARIABLE refused
      OUTPUT_VARIABLE refusal_output ERROR_VARIABLE refusal_error TIMEOUT 90)
    file(SHA256 "${arm}/cleaned.rxbin" after_refusal)
    if(refused EQUAL 0 OR NOT refusal_output MATCHES "linked-root: limit:" OR
        NOT before_refusal STREQUAL after_refusal)
      message(FATAL_ERROR "quiet: resource refusal must preserve the existing destination\n${refused}\n${refusal_output}\n${refusal_error}")
    endif()
  elseif(kind STREQUAL "frame")
    if(NOT cleaned MATCHES "load[ \t]+r1,[ \t]*9([ \t\r\n]|$)")
      message(FATAL_ERROR "frame: physical caller r1 lost its required value9\n${cleaned}")
    endif()
  elseif(NOT diagnostic MATCHES "linked-root: keep:" OR
      NOT diagnostic MATCHES "cleanup.linked.executable.observation" OR
      diagnostic MATCHES "executable.observation.unproved")
    message(FATAL_ERROR "code: exact known executable observation must retain the original owner\n${diagnostic}")
  endif()
  run_checked("${VM}" "${OWNER_IMAGE}" -a "${HELPER}" "${arm}/normal.rxbin" "${arm}/context" "${kind}")
  if(NOT last_output MATCHES "POSTLINK_OWNER[|]PASS[|]${kind}")
    message(FATAL_ERROR "${kind}: exact-source lifecycle/resource control missing\n${last_output}")
  endif()
endforeach()
file(REMOVE_RECURSE "${task}")
message("RXAS_POSTLINK|PASS")
