file(MAKE_DIRECTORY "${WORK}")

function(preprocess input expected_diagnostic)
    execute_process(
        COMMAND "${RXPP_BIN}" rxprecomp -I "${input}" -o "${WORK}/generated.crexx" -m "${MACLIB_FILE}"
        RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(expected_diagnostic STREQUAL "")
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "RXPP failed (${result}): ${out}${err}")
        endif()
    elseif(result EQUAL 0 OR NOT "${out}${err}" MATCHES "${expected_diagnostic}")
        message(FATAL_ERROR "Expected ${expected_diagnostic}, got (${result}): ${out}${err}")
    endif()
endfunction()

preprocess("${INPUT_FILE}" "")
file(READ "${WORK}/generated.crexx" source)
foreach(expected IN ITEMS
        "xmas_pcl: procedure = .string[]"
        "command|XMAS"
        "position|FAMILY|1|"
        "keyword|GIFTS|0|1"
        "keyword|BOXCAPACITY|0|4"
        "flag|LABELS"
        "command_dispatch: procedure = .int"
        "command_dispatch('XMAS' || ' ' ||"
        "call command_dispatch 'XMAS' || ' ' ||"
        "return pack_gifts(pdl)"
        "return seven(pdl)")
    string(FIND "${source}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Generated source lacks ${expected}:\n${source}")
    endif()
endforeach()

file(WRITE "${WORK}/quoted.rxpp" [=[
options levelg
##DALIAS COMMAND
command = "unchanged"
command greeting
    keyword from default "The ""cREXX"" team"
end command
]=])
preprocess("${WORK}/quoted.rxpp" "")
file(READ "${WORK}/generated.crexx" source)
foreach(expected IN ITEMS "command = \"unchanged\"" "greeting_pcl: procedure" [=[keyword|FROM|0|The "cREXX" team]=])
    string(FIND "${source}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Generated source lacks ${expected}:\n${source}")
    endif()
endforeach()

file(WRITE "${WORK}/unregistered.rxpp" [=[
options levelg
COMMAND GHOST
FLAG LOUD
END COMMAND
]=])
preprocess("${WORK}/unregistered.rxpp" "")
file(READ "${WORK}/generated.crexx" source)
string(FIND "${source}" "COMMAND GHOST" found)
if(found EQUAL -1)
    message(FATAL_ERROR "Unregistered COMMAND block was unexpectedly consumed:\n${source}")
endif()
string(FIND "${source}" "ghost_pcl: procedure" found)
if(NOT found EQUAL -1)
    message(FATAL_ERROR "Unregistered COMMAND block generated a provider:\n${source}")
endif()

file(WRITE "${WORK}/invalid.rxpp" "options levelg\n##DALIAS COMMAND\nCOMMAND XMAS\nKEYWORD FROM DEFAULT Santa\nEND COMMAND\n")
preprocess("${WORK}/invalid.rxpp" "invalid.rxpp:4: COMMAND: DEFAULT requires a double-quoted value")
file(WRITE "${WORK}/unterminated.rxpp" "options levelg\n##DALIAS COMMAND\nCOMMAND XMAS\nFLAG LOUD\n")
preprocess("${WORK}/unterminated.rxpp" "unterminated.rxpp:3: COMMAND: missing END COMMAND")

file(WRITE "${WORK}/duplicate-handler.rxpp" "options levelg\n##DALIAS COMMAND\nCOMMAND XMAS\nHANDLER first\nHANDLER second\nEND COMMAND\n")
preprocess("${WORK}/duplicate-handler.rxpp" "duplicate-handler.rxpp:5: COMMAND: duplicate HANDLER declaration")

file(WRITE "${WORK}/macro-collision.rxpp" "options levelg\n##DEFINE XMAS(value) {say value}\n##DALIAS COMMAND\nCOMMAND XMAS\nHANDLER greet\nEND COMMAND\n")
preprocess("${WORK}/macro-collision.rxpp" "macro-collision.rxpp:4: COMMAND: macro name collides with existing macro XMAS")
