execute_process(COMMAND mktemp -d "${WORK}/deck.XXXXXXXX"
  OUTPUT_VARIABLE directory OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
cmake_path(IS_PREFIX WORK "${directory}" NORMALIZE below_work)
if(NOT below_work OR NOT directory MATCHES "/deck\\.[a-zA-Z0-9]+$")
  message(FATAL_ERROR "Unexpected test directory")
endif()
# ADDRESS environment names are literal. Exercise the same example for both aliases.
file(READ "${SOURCE}/examples/keynote.crexx" program)
string(REPLACE "address keynote " "address keynote${EDITION} " program "${program}")
string(REPLACE "addresscall(\"keynote\"" "addresscall(\"keynote${EDITION}\"" program "${program}")
file(WRITE "${directory}/verify.crexx" "${program}")
execute_process(COMMAND "${RUNNER_VM}" --provider-path "${TOOLS}/providers"
  "${RUNNER_BIN}" -a "${directory}/verify.crexx"
  "${directory}/Verification.key" --verify RESULT_VARIABLE status)
if(NOT status STREQUAL "0" OR NOT EXISTS "${directory}/Verification.key")
  message(FATAL_ERROR "Keynote verification failed (${status}). Check ${directory} for a partially saved deck.")
endif()
file(REMOVE_RECURSE "${directory}")
