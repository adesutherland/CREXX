cmake_minimum_required(VERSION 3.24)

foreach(_required_var IN ITEMS RXAS RXDAS SOURCE WORKING_DIRECTORY CASE)
    if(NOT DEFINED ${_required_var} OR "${${_required_var}}" STREQUAL "")
        message(FATAL_ERROR "Missing required variable ${_required_var}")
    endif()
endforeach()

file(MAKE_DIRECTORY "${WORKING_DIRECTORY}/${CASE}")
get_filename_component(_stem "${SOURCE}" NAME_WE)
set(_output_base "${WORKING_DIRECTORY}/${CASE}/${_stem}")
set(_rxbin "${_output_base}.rxbin")
set(_assembler_destination "${_output_base}")
set(_disassembly "${WORKING_DIRECTORY}/${CASE}/${_stem}.rxas")

execute_process(
        COMMAND "${RXAS}" ${RXAS_FLAGS} -o "${_assembler_destination}" "${SOURCE}"
        WORKING_DIRECTORY "${WORKING_DIRECTORY}/${CASE}"
        RESULT_VARIABLE _rxas_rc
        OUTPUT_VARIABLE _rxas_out
        ERROR_VARIABLE _rxas_err
)

if("-d" IN_LIST RXAS_FLAGS AND NOT _rxas_out MATCHES "LL_RXAS_STAGE: level=1[|]")
    message(FATAL_ERROR "Missing default optimization accounting for ${CASE}: ${_rxas_out}${_rxas_err}")
endif()
if(NOT _rxas_rc EQUAL 0)
    message(FATAL_ERROR
            "rxas failed for ${SOURCE}\n"
            "case: ${CASE}\n"
            "stdout:\n${_rxas_out}\n"
            "stderr:\n${_rxas_err}")
endif()

set(_rxdas_flags)
if(CASE STREQUAL "fast_alias_frame")
    list(APPEND _rxdas_flags -p)
endif()
execute_process(
        COMMAND "${RXDAS}" ${_rxdas_flags} -o "${_disassembly}" "${_rxbin}"
        WORKING_DIRECTORY "${WORKING_DIRECTORY}/${CASE}"
        RESULT_VARIABLE _rxdas_rc
        OUTPUT_VARIABLE _rxdas_out
        ERROR_VARIABLE _rxdas_err
)

if(NOT _rxdas_rc EQUAL 0)
    message(FATAL_ERROR
            "rxdas failed for ${_rxbin}\n"
            "case: ${CASE}\n"
            "stdout:\n${_rxdas_out}\n"
            "stderr:\n${_rxdas_err}")
endif()

file(READ "${_disassembly}" _disassembly_text)
string(REPLACE "\r\n" "\n" _disassembly_text "${_disassembly_text}")
string(REPLACE "\r" "\n" _disassembly_text "${_disassembly_text}")

# Compare effects inside their owning procedure. Physical registers are
# local to a frame and unrelated procedures can reuse every register number.
set(_module_text "${_disassembly_text}")
# Assemble each handwritten input in both modes and compare execution with
# the same independent expectation, including terminal failures.
function(_assemble_case source mode result)
    get_filename_component(stem "${source}" NAME_WE)
    set(image "${WORKING_DIRECTORY}/${CASE}/${stem}.${mode}.rxbin")
    execute_process(COMMAND "${RXAS}" "-${mode}" -o "${image}" "${source}"
        RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT status STREQUAL "0" OR NOT "${out}${err}" STREQUAL "")
        message(FATAL_ERROR "${CASE} ${mode} failed to assemble ${source} (${status})\n${out}${err}")
    endif()
    set(${result} "${image}" PARENT_SCOPE)
endfunction()

function(_control source)
    _assemble_case("${source}" n image)
    execute_process(COMMAND "${RXDAS}" -o "${image}.rxas" "${image}"
        COMMAND_ERROR_IS_FATAL ANY)
    file(READ "${image}.rxas" text)
    set(_disassembly_text "${text}" PARENT_SCOPE)
endfunction()

function(_execute_pair source expected exit_code)
    if(NOT RXBVM)
        message(FATAL_ERROR "Missing switch VM for ${CASE}")
    endif()
    foreach(mode IN ITEMS n O1)
        _assemble_case("${source}" "${mode}" image)
        foreach(machine IN LISTS RXBVM RXTVM)
            execute_process(COMMAND "${machine}" --no-autoload "${image}"
                RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
            string(REPLACE "\r\n" "\n" out "${out}")
            string(REGEX REPLACE "\n$" "" out "${out}")
            if(NOT status STREQUAL "${exit_code}" OR NOT out STREQUAL "${expected}" OR
               (ARGC GREATER 3 AND NOT err MATCHES "${ARGV3}") OR
               (ARGC EQUAL 3 AND NOT err STREQUAL ""))
                message(FATAL_ERROR "${CASE} ${machine} ${mode} got ${status}, expected ${exit_code}\n"
                    "Expected [${expected}] ${ARGV3}\nObserved [${out}] ${err}")
            endif()
        endforeach()
    endforeach()
endfunction()

# In these handwritten callers a0 is the argument count, so the two
# branch inputs are a zero-argument and a one-argument invocation. Check the
# return component and both legs of joins, even when DCE removes a producer.
function(_probe calls)
    file(READ "${SOURCE}" procedures)
    string(REPLACE "\n.globals=0\n" "\n" procedures "${procedures}")
    set(file "${WORKING_DIRECTORY}/${CASE}/probe.rxas")
    file(WRITE "${file}" "main() .locals=5\n${calls}\n    ret 0\nprobe_failed:\n    ret 97\n\n${procedures}")
    _execute_pair("${file}" "${ARGV1}" 0)
endfunction()

function(_folded name result)
    _in("${name}" "${_line_prefix}ret[ \t]+${result}${_line_suffix}" "constant return")
    _not_in("${name}" "${_line_prefix}[isfd]?copy[ \t]" "transport of a folded value")
endfunction()

function(_body name)
    string(FIND "${_module_text}" "\n${name}()" _start)
    if(_start EQUAL -1)
        _optimizer_fail("Missing procedure ${name}")
    endif()
    math(EXPR _start "${_start} + 1")
    string(SUBSTRING "${_module_text}" ${_start} -1 _text)
    string(REGEX MATCH "\n[A-Za-z_][A-Za-z0-9_]*\\(\\)" _next "${_text}")
    if(_next)
        string(FIND "${_text}" "${_next}" _end)
        string(SUBSTRING "${_text}" 0 ${_end} _text)
    endif()
    set(_disassembly_text "${_text}\n" PARENT_SCOPE)
endfunction()

function(_in name regex description)
    _body("${name}")
    _require("${regex}" "${name} — ${description}")
endfunction()

function(_not_in name regex description)
    _body("${name}")
    _forbid("${regex}" "${name} — ${description}")
endfunction()

function(_in_count name regex count description)
    _body("${name}")
    _count("${regex}" ${count} "${name} — ${description}")
endfunction()

function(_optimizer_fail MESSAGE)
    message(FATAL_ERROR
            "${MESSAGE}\n"
            "case: ${CASE}\n"
            "source: ${SOURCE}\n"
            "disassembly: ${_disassembly}\n"
            "--- disassembly ---\n${_disassembly_text}")
endfunction()

function(_require REGEX DESCRIPTION)
    if(NOT _disassembly_text MATCHES "${REGEX}")
        _optimizer_fail("Expected ${DESCRIPTION}: ${REGEX}")
    endif()
endfunction()

function(_forbid REGEX DESCRIPTION)
    if(_disassembly_text MATCHES "${REGEX}")
        _optimizer_fail("Did not expect ${DESCRIPTION}: ${REGEX}")
    endif()
endfunction()

function(_count REGEX EXPECTED DESCRIPTION)
    string(REGEX MATCHALL "${REGEX}" _matches "${_disassembly_text}")
    list(LENGTH _matches _actual)
    if(NOT _actual EQUAL EXPECTED)
        _optimizer_fail("Expected ${EXPECTED} ${DESCRIPTION}, found ${_actual}: ${REGEX}")
    endif()
endfunction()

# Physical optimization removes register-backed diagnostic events.
function(_value_trace REGEX DESCRIPTION)
    _forbid("${REGEX}" "${DESCRIPTION} after diagnostic omission")
endfunction()

function(_value_trace_count REGEX EXPECTED DESCRIPTION)
    _count("${REGEX}" 0 "${DESCRIPTION} after diagnostic omission")
endfunction()

set(_line_prefix "(^|\n)([ \t]*[A-Za-z_][A-Za-z0-9_]*:[ \t]*)?[ \t]*")
set(_line_suffix "[ \t]*(\\*|\n|$)")

if(CASE STREQUAL "fixed_registers_opt")
    # Four private constants (1..4), incremented and then decremented, are
    # always in range. RET has no result. The entire target is one void RET.
    _require("main\\(\\)[ \t]+\\.locals=0" "no live register frame")
    _count("${_line_prefix}ret${_line_suffix}" 1 "void return")
    _forbid("${_line_prefix}(load|inc[0-2]?|dec[0-2]?)[ \t]" "unused constant arithmetic")

elseif(CASE STREQUAL "fixed_registers_noopt")
    foreach(_instruction IN ITEMS "inc r0" "inc r1" "inc r2" "inc r3" "dec r0" "dec r1" "dec r2" "dec r3")
        string(REPLACE " " "[ \t]+" _instruction_regex "${_instruction}")
        _require("${_line_prefix}${_instruction_regex}${_line_suffix}" "unoptimised ${_instruction}")
    endforeach()
    foreach(_mnemonic IN ITEMS inc0 inc1 inc2 dec0 dec1 dec2)
        _forbid("${_line_prefix}${_mnemonic}${_line_suffix}" "shortcut ${_mnemonic} with -n")
    endforeach()
elseif(CASE STREQUAL "compare_branch")
    # The table is derived from the source comparison, the true/false edge
    # and the swapped-operand identity. Register numbering may be compacted.
    set(reg "r[0-9]+")
    set(dst "[^,\n]+")
    file(READ "${SOURCE}" compare_source)
    set(calls "main() .locals=3\n")
    set(procedures "")
    set(expected "")
    # Truth values for x below, equal to, and above the comparison boundary.
    set(outcomes_beq "0;1;0")
    set(outcomes_bne "1;0;1")
    set(outcomes_blt "1;0;0")
    set(outcomes_ble "1;1;0")
    set(outcomes_bgt "0;0;1")
    set(outcomes_bge "0;1;1")

    foreach(entry IN ITEMS
            "ieq_brt_rr;beq;rr" "ieq_brf_rr;bne;rr"
            "ine_brt_rr;bne;rr" "ine_brf_ri;beq;5"
            "ilt_brt_rr;blt;rr" "ilt_brf_ri;bge;3"
            "ilte_brt_rr;ble;rr" "ilte_brf_ri;bgt;4"
            "igt_brt_rr;bgt;rr" "igt_brf_ri;ble;6"
            "igte_brt_rr;bge;rr" "igte_brf_ri;blt;7"
            "igt_brt_ir;blt;8" "igte_brf_ir;bgt;9"
            "ilt_brt_ir;bgt;10" "ilte_brf_ir;blt;11")
        list(GET entry 0 proc)
        list(GET entry 1 branch)
        list(GET entry 2 rhs)
        if(rhs STREQUAL "rr")
            set(boundary 5)
            set(rhs "${reg}")
        else()
            set(boundary "${rhs}")
        endif()
        # Give the original two void exits distinct observable results, and
        # feed unknown operands as arguments so both branch edges can run.
        string(REGEX MATCH "case_${proc}\\(\\) \\.locals=[0-9]+\n[^:]*\nhit_${proc}:\n    ret" body "${compare_source}")
        if(NOT body)
            message(FATAL_ERROR "Missing source comparison case_${proc}")
        endif()
        string(REPLACE "r1" "a1" body "${body}")
        string(REPLACE "r2" "a2" body "${body}")
        string(REPLACE "    ret\nhit_${proc}:\n    ret" "    ret 0\nhit_${proc}:\n    ret 1" body "${body}")
        string(APPEND procedures "${body}\n\n")
        set(offset -1)
        foreach(value IN LISTS outcomes_${branch})
            math(EXPR x "${boundary} + ${offset}")
            string(APPEND calls "    load r1,${x}\n    load r2,${boundary}\n    call2 r0,case_${proc}(),r1,r2\n    itos r0,r0\n    say r0\n")
            list(APPEND expected "${value}")
            math(EXPR offset "${offset} + 1")
        endforeach()
        _in("case_${proc}" "${_line_prefix}${branch}[ \t]+${dst},${reg},${rhs}${_line_suffix}" "correct fused relation and operand order")
        _not_in("case_${proc}" "${_line_prefix}(ieq|ine|ilt|ilte|igt|igte|brt|brf)[ \t]" "redundant Boolean or unfused edge")
    endforeach()
    set(probe "${WORKING_DIRECTORY}/${CASE}/compare-edges.rxas")
    file(WRITE "${probe}" "${calls}    ret 0\n\n${procedures}")
    list(JOIN expected "\n" expected)
    _execute_pair("${probe}" "${expected}" 0)
    foreach(proc IN ITEMS unrelated_trace multiple_result_trace mixed_trace late_result_trace)
        _in("case_ieq_brt_${proc}" "${_line_prefix}beq[ \t]+${dst},${reg},${reg}${_line_suffix}" "diagnostic-only use permits direct BEQ")
    endforeach()
    _value_trace("\\.traceevent[^\n]*\"R\"[ \t]" "register-backed diagnostic")
    # The successors use these Boolean results through explicit values,
    # implicit call windows, rebound storage, or a string conversion.
    foreach(entry IN ITEMS "live_bool_target;32" "live_bool_deprecated_trim;33"
            "live_bool_call_argument;34" "call_window_phi_observes_result;38"
            "call_window_swap_observes_result;39" "call_window_link_observes_result;40"
            "call_count_argument_alias;42")
        list(GET entry 0 proc)
        list(GET entry 1 literal)
        _in("case_${proc}" "${_line_prefix}ieq[ \t]+${reg},${reg},${literal}${_line_suffix}" "observable comparison result")
        _in("case_${proc}" "${_line_prefix}brt[ \t]+${dst},${reg}${_line_suffix}" "branch on the materialised Boolean")
    endforeach()
    # The physical call-window inventory does not prove every path-specific
    # overwrite. Either keep its Boolean and BRT, or fuse the safe branch.
    foreach(entry IN ITEMS "call_window_killed_on_all_paths;37" "call_count_exact_window;41" "call_count_result_alias;43")
        list(GET entry 0 proc)
        list(GET entry 1 literal)
        _body("case_${proc}")
        if(_disassembly_text MATCHES "${_line_prefix}ieq[ \t]")
            _require("${_line_prefix}ieq[ \t]+${reg},${reg},${literal}${_line_suffix}" "original immediate comparison")
            _require("${_line_prefix}brt[ \t]+${dst},${reg}${_line_suffix}" "branch consumes the retained result")
        else()
            _require("${_line_prefix}beq[ \t]+${dst},${reg},${literal}${_line_suffix}" "proved direct branch")
        endif()
    endforeach()
    _in(case_fixed_call_outside_window "${_line_prefix}beq[ \t]+${dst},${reg},44${_line_suffix}" "fixed window excludes the result")
    foreach(proc IN ITEMS compare_unrelated_opaque_writes compare_destination_source_overlap compare_cleanup_only_reference)
        _in("case_${proc}" "${_line_prefix}beq[ \t]+${dst},${reg},${reg}${_line_suffix}" "dead Boolean folds into the branch")
    endforeach()
    foreach(proc IN ITEMS compare_destination_source_overlap_live compare_linked_destination)
        _in("case_${proc}" "${_line_prefix}ieq[ \t]+${reg},${reg},${reg}${_line_suffix}" "visible in-place destination")
        _in("case_${proc}" "${_line_prefix}brt[ \t]" "materialised Boolean branch")
    endforeach()
    _in(case_live_bool_target_igt "${_line_prefix}igt[ \t]" "observable greater-than result")
    _in(case_fgt_brt_deferred "${_line_prefix}fgt[ \t]" "float comparison retains its own semantics")
    _in(case_ilt_brf_destination_source_overlap "${_line_prefix}ble[ \t]+${dst},${reg},17${_line_suffix}" "inverted in-place literal comparison")
    # The dominating 0 makes 17 < r0 false on entry. Its call and backedge
    # are unreachable, and the subsequent load of 1 dies at the void return.
    _in(case_ilt_brf_destination_source_loop_kill "${_line_prefix}ret${_line_suffix}" "known initial branch returns")
    _not_in(case_ilt_brf_destination_source_loop_kill "${_line_prefix}(call|br|refmake)[ \t]" "unreachable loop body")
    _execute_pair("${CMAKE_CURRENT_LIST_DIR}/compare_live_callback_runtime.rxas" "\nPASS: live bool" 0)
elseif(CASE STREQUAL "compare_branch_noopt")
    foreach(_cmp IN ITEMS ieq ine ilt ilte igt igte)
        _require("${_line_prefix}${_cmp}[ \t]+" "unoptimised compare ${_cmp}")
    endforeach()
    foreach(_branch IN ITEMS brt brf)
        _require("${_line_prefix}${_branch}[ \t]+" "unoptimised conditional branch ${_branch}")
    endforeach()
    _count("${_line_prefix}\\.traceevent[^\n]*\"O\"" 10 "all operation trace events preserved with -n")
    foreach(_trace IN ITEMS result-delete unrelated-keep multi-delete-a multi-delete-b mixed-delete mixed-unrelated-keep-a mixed-unrelated-keep-b late-result-keep live-result-keep)
        _require("${_trace}" "unoptimised TRACE event ${_trace}")
    endforeach()
    foreach(_fused IN ITEMS beq bne blt ble bgt bge)
        _forbid("${_line_prefix}${_fused}[ \t]+" "fused branch ${_fused} with -n")
    endforeach()
elseif(CASE STREQUAL "compare_scoped_use")
    _in(private_compare "${_line_prefix}beq[ \t]+[^,\n]+,a1[^,\n]*,7${_line_suffix}" "private Boolean fused")
    foreach(proc IN ITEMS hidden_compare alias_compare)
        _in(${proc} "${_line_prefix}ieq[ \t]+r[0-9]+,a1[^,\n]*,7${_line_suffix}" "preserve hidden argument observation")
    endforeach()
    # A cleared Boolean before the actual is safe to fuse. The current
    # inventory can also keep the original IEQ across the two join paths.
    _in(overwritten_compare "${_line_prefix}(beq[ \t]+[^,\n]+|ieq[ \t]+r[0-9]+),a1[^,\n]*,7${_line_suffix}" "original or fused comparison before the all-path overwrite")
    _execute_pair("${SOURCE}" "PASS: scoped compare use" 0)
elseif(CASE STREQUAL "typed_copy_call_window")
    _in(captured_actual "${_line_prefix}icopy[ \t]+r3,r[0-9]+${_line_suffix}" "captured implicit actual")
    _in(overwritten_actual "${_line_prefix}load[ \t]+r13,99${_line_suffix}" "later value at the implicit actual")
    _in(earlier_actual "${_line_prefix}load[ \t]+r23,99${_line_suffix}" "earlier value at the implicit actual")
    foreach(proc IN ITEMS captured_actual overwritten_actual earlier_actual alias_overwrite rebound_actual joined_actual)
        _in(${proc} "${_line_prefix}call[ \t]+r[0-9]+,observe_actual\\(\\),r[0-9]+${_line_suffix}" "counted call observes its captured argument")
    endforeach()
    _execute_pair("${SOURCE}" "PASS: typed copy call window" 0)
elseif(CASE STREQUAL "semantic_batch_flow")
    # Input copies the known 7 before adding 1. Either arm returns that sum.
    # The other input is still unknown and equality with 5 may use BEQ.
    _forbid("${_line_prefix}(icopy|ieq)[ \t]" "temporary copy and Boolean")
    _require("${_line_prefix}iadd[ \t]+r[0-9]+,r[0-9]+,1${_line_suffix}" "consume original integer after forwarding")
    _require("${_line_prefix}beq[ \t]+[^,\n]+,r[0-9]+,5${_line_suffix}" "direct equality branch")
    _count("${_line_prefix}ret[ \t]+r[0-9]+${_line_suffix}" 2 "both branch results")
    _probe("    call r0,semantic_batch_flow()\n    itos r0,r0\n    say r0" "8")
elseif(CASE STREQUAL "joined_key_private_local" OR CASE STREQUAL "joined_key_fixed_point_private_local")
    if(CASE STREQUAL "joined_key_private_local")
        set(loop joined_key_loop)
        set(lookups 1)
    else()
        set(loop joined_key_fixed_point_loop)
        set(lookups 2)
    endif()
    # Key.1 is stored before the compiler temporary is overwritten. Each
    # subsequent lookup must read that value, with reuse or recomputation.
    _in("${CASE}" "${_line_prefix}concat[ \t]+r[0-9]+,\"Key\\.\",r[0-9]+${_line_suffix}" "form the key")
    _in_count("${CASE}" "${_line_prefix}stemset[ \t]" 1 "seed store")
    _in_count("${CASE}" "${_line_prefix}stemget[ \t]" ${lookups} "subsequent lookup(s)")
    _value_trace("\\.traceevent[^\n]*(seed-key|repeated-key|candidate-[ab])" "register-backed key events")

    # Execute the source loop for one iteration. Observe every GET, so an
    # earlier bad result cannot disappear behind the final return register.
    file(READ "${SOURCE}" procedures)
    string(REPLACE "    br ${loop}\n" "    load r7,1\n    br ${loop}\n" procedures "${procedures}")
    string(REGEX REPLACE "(    stemget (r[0-9]+),[^\n]+)" "\\1\n    say \\2" procedures "${procedures}")
    set(finite "${WORKING_DIRECTORY}/${CASE}/one-iteration.rxas")
    file(WRITE "${finite}" "main() .locals=1\n    call r0,${CASE}()\n    ret 0\n\n${procedures}")
    if(lookups EQUAL 1)
        _execute_pair("${finite}" "value" 0)
        _execute_pair("${CMAKE_CURRENT_LIST_DIR}/joined_key_changed_runtime.rxas" "PASS: H01 changed-key runtime" 0)
    else()
        _execute_pair("${finite}" "value\nvalue" 0)
    endif()
elseif(CASE STREQUAL "joined_key_private_local_noopt")
    _require("joined_key_private_local\\(\\)[ 	]+\\.locals=8" "original local count with optimisation disabled")
    _count("${_line_prefix}concat[ 	]+r[35],\"Key\\.\",r1${_line_suffix}" 2 "unoptimised joined-key materialisations")
    _require("${_line_prefix}stemset[ 	]+r0,r5,r2${_line_suffix}" "unoptimised seed consumer")
    _require("${_line_prefix}stemget[ 	]+r4,r0,r3${_line_suffix}" "unoptimised repeated consumer")
    _require("seed-key" "unoptimised seed TRACE")
    _require("repeated-key" "unoptimised repeated-key TRACE")
elseif(CASE STREQUAL "fast_alias_frame")
    # Two headers name the same instructions with a two-local difference.
    # Their source frame sizes (8 and 10) are sufficient for recomputation.
    # The observed G/A values below distinguish the two coordinate systems.
    _require("PROC[ \t]+@[^\n]*first_entry\\(\\)[ \t]+\\(locals=8\\)" "first alias retains its frame")
    _require("PROC[ \t]+@[^\n]*second_entry\\(\\)[ \t]+\\(locals=10\\)" "second alias retains its frame")
    # -p also prints every raw pool record. Only addressed .traceevent
    # directives are active in the transformed program.
    _value_trace("\\.traceevent[^\n]*(seed-key|repeated-key)" "register-backed key events")
    _control("${SOURCE}")
    _require("\\.traceevent[^\n]*seed-key" "original seed event")
    _require("\\.traceevent[^\n]*repeated-key" "original lookup event")
    _execute_pair("${SOURCE}" "ARG:7:value\nG:8:value" 0)

elseif(CASE STREQUAL "string_literal_reuse")
    # An unchanged literal has a known character length. Independent return
    # witnesses are length("outside")=7, length("mutated")=7 and
    # length("candidate-write")=15 even after a different local is changed.
    _in(string_literal_no_loop "${_line_prefix}ret[ \t]+7${_line_suffix}" "folded non-loop character length")
    _in(string_literal_source_mutated "${_line_prefix}load[ \t]+r[0-9]+,7${_line_suffix}" "reloaded literal length")
    _in(string_literal_link_candidate_written "${_line_prefix}load[ \t]+r[0-9]+,15${_line_suffix}" "seed survives the candidate write")
    _in(string_literal_link_seed_written "${_line_prefix}load[ \t]+r[0-9]+,\"seed-write\"${_line_suffix}" "candidate retains initial bytes")
    _in(string_literal_reuse "${_line_prefix}load[ \t]+r[0-9]+,6${_line_suffix}" "length of needle")
    _in_count(string_literal_reuse "${_line_prefix}strpos[ \t]" 2 "both source searches")
    _in(string_literal_reuse_metadata "${_line_prefix}load[ \t]+r[0-9]+,\"metadata\"${_line_suffix}" "metadata-case literal")
    _in(string_literal_cleanup_live "${_line_prefix}refmake[ \t]" "create the cleanup-sensitive descriptor")
    _in(string_literal_cleanup_live "${_line_prefix}load[ \t]+r[0-9]+,\"cleanup\"${_line_suffix}" "retain the replacing string setter")
    _value_trace("seed-load|candidate-a-load|candidate-a-assign|candidate-b-load" "register-backed string observations")
    set(calls "")
    foreach(procedure IN ITEMS string_literal_reuse string_literal_reuse_metadata
            string_literal_link_candidate_written string_literal_link_seed_written
            string_literal_source_mutated string_literal_no_loop)
        string(APPEND calls "    call r0,${procedure}()\n    itos r0,r0\n    say r0\n")
    endforeach()
    _probe("${calls}" "6\n8\n15\n10\n7\n7")
elseif(CASE STREQUAL "string_literal_reuse_noopt")
    _count("${_line_prefix}load[ \t]+r[123],\"needle\"${_line_suffix}" 3 "unoptimised loop literal loads")
    _require("${_line_prefix}strpos[ \t]+r4,r2,r0${_line_suffix}" "unoptimised first STRPOS")
    _require("${_line_prefix}strpos[ \t]+r4,r3,r0${_line_suffix}" "unoptimised second STRPOS")
    _require("\.traceevent[^\n]*\"r\"[ \t]+2[^\n]*candidate-a-load" "unoptimised candidate TRACE")
    _count("${_line_prefix}load[ \t]+r[12],\"metadata\"${_line_suffix}" 2 "unoptimised metadata-visible literal loads")
    _forbid("${_line_prefix}(scopy|link)[ \t]+r2,r1${_line_suffix}" "metadata-preserving replacement with optimisation disabled")
    foreach(_literal IN ITEMS candidate-write seed-write)
        _count("${_line_prefix}load[ \t]+r[12],\"${_literal}\"${_line_suffix}" 2 "unoptimised ${_literal} loads")
    endforeach()
    _count("${_line_prefix}load[ \t]+r[34],\"mutated\"${_line_suffix}" 2 "unoptimised loads around a seed mutation")
elseif(CASE STREQUAL "local_single_use_copy")
    # 7 takes the true arm, returning 1. The later 9 + 1 has no consumer.
    _forbid("${_line_prefix}(icopy|iadd|brt|br)[ \t]" "dead computations and constant branch")
    _require("${_line_prefix}(load[ \t]+r[0-9]+,1|ret[ \t]+1)${_line_suffix}" "true-arm integer result")
    _value_trace("observed-copy" "register-backed diagnostic")
    _probe("    call r0,local_single_use_copy()\n    itos r0,r0\n    say r0" "1")
elseif(CASE STREQUAL "branch_thread_flow")
    foreach(branch IN ITEMS brt brf brtf)
        _in("br_to_${branch}" "${_line_prefix}${branch}[ \t]" "preserve target condition and polarity")
        _not_in("br_to_${branch}" "${_line_prefix}br[ \t]" "unconditional hop to the target")
    endforeach()
    _in_count(different_condition "${_line_prefix}brt[ \t]" 2 "test both independent conditions")
    _in(long_distance "${_line_prefix}brt[ \t]" "conditional target survives a long metadata gap")
    _not_in(long_distance "${_line_prefix}br[ \t]" "unconditional hop across diagnostic records")
    _in(backward_target "${_line_prefix}brt[ \t]" "loop on the true condition")
    _in(backward_target "${_line_prefix}ret${_line_suffix}" "return on the false condition")
    _in(nonleading_target "${_line_prefix}null[ \t]" "keep target setup before branch")
    _value_trace("br-to-brt|gap-[0-9]" "register-backed branch diagnostics")
    _execute_pair("${CMAKE_CURRENT_LIST_DIR}/branch_thread_runtime.rxas" "PASS: K05 branch-thread runtime" 0)
elseif(CASE STREQUAL "branch_thread_flow_noopt")
    _count("${_line_prefix}brtf[ \t]+" 1 "unoptimised two-target branch")
    _count("${_line_prefix}brt[ \t]+" 10 "unoptimised true branches")
    _count("${_line_prefix}brf[ \t]+" 5 "unoptimised false branches")
    _count("${_line_prefix}br[ \t]+" 7 "unoptimised unconditional branches")
    _require("br-to-brt" "TRACE observation preserved with -n")
elseif(CASE STREQUAL "unreachable_metadata_epoch")
    # A source anchor may remain at the end of the transformed image. It
    # cannot create executable register observations or negate the branch.
    _forbid("${_line_prefix}ieq[ \t]" "materialised dead comparison")
    _value_trace("\\.traceevent[^\n]*(dead|result)" "register-backed comparison diagnostics")
    _require("${_line_prefix}bne[ \t]+[^,\n]+,r[0-9]+,0${_line_suffix}" "branch if the input is nonzero")
elseif(CASE MATCHES "^duplicate_link(_read|attr_)")
    include("${CMAKE_CURRENT_LIST_DIR}/check_duplicate_link.cmake")
elseif(CASE STREQUAL "whole_procedure_flow")
    _probe([=[
    call r0,typed_copy_compare()
    bne probe_failed,r0,1
    call r0,typed_copy_source_changed()
    bne probe_failed,r0,1
    call r0,typed_copy_live_across_call()
    bne probe_failed,r0,1
    load r1,0
    call r0,typed_copy_join()
    bne probe_failed,r0,1
    call r0,redundant_load_join()
    bne probe_failed,r0,5
    load r1,1
    call1 r0,typed_copy_join(),r1
    bne probe_failed,r0,1
    call1 r0,redundant_load_join(),r1
    bne probe_failed,r0,6
    ]=])
    _folded(typed_copy_compare 1)
    foreach(proc IN ITEMS typed_copy_join typed_copy_source_changed typed_copy_trace_live typed_copy_live_across_call)
        _not_in(${proc} "${_line_prefix}icopy " "redundant integer transport")
    endforeach()
    _in(typed_copy_other_view_live "${_line_prefix}scopy " "independent string component")
    foreach(proc IN ITEMS typed_copy_live_across_call complex_independent_region)
        _in(${proc} "call[ \t]+helper\\(\\)" "helper effect despite constant result")
    endforeach()
    foreach(proc IN ITEMS dead_results unreachable_cleanup)
        _not_in(${proc} "${_line_prefix}(load|ieq) " "unobserved work")
    endforeach()
    _in(redundant_load_join "iadd [^\n]*,3${_line_suffix}" "immediate after branch join")
elseif(CASE STREQUAL "whole_procedure_flow_noopt")
    _count("${_line_prefix}icopy[ \t]+r1,r0${_line_suffix}" 6 "all r1/r0 typed copies with -n")
    _require("${_line_prefix}icopy[ \t]+r5,r4${_line_suffix}" "call-crossing typed copy with -n")
    _count("${_line_prefix}load[ \t]+r0,3${_line_suffix}" 2 "redundant loads with -n")
    _require("${_line_prefix}load[ \t]+r0,99${_line_suffix}" "unreachable load with -n")
    _require("${_line_prefix}ieq[ \t]+r1,r0,99${_line_suffix}" "unreachable compare with -n")
    _require("${_line_prefix}load[ \t]+r0,5${_line_suffix}" "dead integer load with -n")
    _require("${_line_prefix}load[ \t]+r2,4\\.5${_line_suffix}" "dead float load with -n")
elseif(CASE STREQUAL "whole_procedure_panel")
    _probe([=[
    call r0,typed_float_compare()
    bne probe_failed,r0,1
    call r0,typed_string_compare()
    bne probe_failed,r0,1
    call r0,typed_decimal_deferred()
    bne probe_failed,r0,1
    call r0,signed_zero_distinct()
    bne probe_failed,r0,2
    call r0,conversion_intervening_write()
    bne probe_failed,r0,2
    call r0,full_copy_ownership_negative()
    bne probe_failed,r0,1
    call r0,null_intervening_write()
    bne probe_failed,r0,1
    call r0,signal_handler_edge()
    bne probe_failed,r0,0
    call r0,indirect_control_flow_fail_closed()
    bne probe_failed,r0,1
    ]=])
    foreach(proc IN ITEMS typed_float_compare typed_string_compare full_copy_ownership_negative null_intervening_write unrelated_register_metadata copy_across_unobserved_throw)
        _folded(${proc} 1)
    endforeach()
    _folded(signed_zero_distinct 2)
    _in(typed_decimal_deferred "deq " "provider-sensitive comparison")
    _not_in(full_copy_identity "${_line_prefix}copy " "self transport")
    _in_count(redundant_null_join "${_line_prefix}null " 1 "null after join")
    _in_count(redundant_conversion_join "${_line_prefix}itof " 1 "single conversion")
    _in_count(conversion_intervening_write "${_line_prefix}itof " 2 "both converted values")
    _in(copy_loop_mixed_entry "${_line_prefix}icopy " "value carried to next iteration")
    _not_in(copy_loop_dominated "${_line_prefix}icopy " "dominated copy")
    foreach(proc IN ITEMS trace_keeps_dead_load unreachable_trace_cleanup unreachable_source_step_cleanup trace_after_label)
        _not_in(${proc} "${_line_prefix}(copy|load|\\.traceevent|\\.srcstep) " "unreachable or diagnostic-only work")
    endforeach()
    foreach(proc IN ITEMS endlife_then_independent copy_before_endlife)
        _in(${proc} "refexpire " "lifetime boundary")
        _folded(${proc} 1)
    endforeach()
    _in(relevant_register_metadata "nr27\\.relevant" "live register metadata")
    foreach(proc IN ITEMS signal_handler_edge signal_async_value_edge copy_observed_by_throw_handler)
        _in(${proc} "sigbr [^\n]*FAILURE" "handler registration")
    endforeach()
    _in(signal_handler_edge "ret 107" "reachable handler body")
    _in(indirect_control_flow_fail_closed "jumpr " "indirect dispatch")
    _in(indirect_control_flow_fail_closed "\\.jcase [^\n]*hit" "reachable target")
elseif(CASE STREQUAL "attribute_reference_rebinding")
    _execute_pair("${SOURCE}" "attribute\nlocal" 0)
    # Neither an expired target nor a cleared descriptor is a valid
    # borrow. Failure must precede the SAY, even on the first REFLINK.
    foreach(invalidate IN ITEMS "refexpire r0" "null r1")
        string(REPLACE " " "_" stem "${invalidate}")
        set(input "${WORKING_DIRECTORY}/${CASE}/${stem}.rxas")
        file(WRITE "${input}" "main() .locals=3
    load r0,\"live\"
    refmake r1,r0
    ${invalidate}
    reflink r2,r1
    say r2
    unlink r2
    ret 0
")
        _execute_pair("${input}" "" 14 "SIGNAL REFERENCE_INVALID")
    endforeach()
    # An unrelated safe borrow must not authorize dropping an expiry
    # through another name. Exercise both directions of the alias.
    foreach(capture IN ITEMS 0 2)
        math(EXPR expire "2 - ${capture}")
        set(input "${WORKING_DIRECTORY}/${CASE}/alias${capture}.rxas")
        file(WRITE "${input}" "main() .locals=7
    load r4,\"safe\"
    refmake r5,r4
    reflink r6,r5
    say r6
    unlink r6
    null r5
    refexpire r4
    load r0,\"live\"
    link r2,r0
    refmake r1,r${capture}
    refexpire r${expire}
    reflink r3,r1
    say r3
    unlink r3
    unlink r2
    ret 0
")
        _execute_pair("${input}" "safe" 14 "SIGNAL REFERENCE_INVALID")
        set(image "${WORKING_DIRECTORY}/${CASE}/alias${capture}.O1.rxbin")
        execute_process(COMMAND "${RXDAS}" -o "${image}.rxas" "${image}"
            COMMAND_ERROR_IS_FATAL ANY)
        file(READ "${image}.rxas" _disassembly_text)
        _count("${_line_prefix}refmake[ \t]+" 1 "only the expired borrow needs a descriptor")
        _count("${_line_prefix}reflink[ \t]+" 1 "only the expired borrow needs a validity check")
    endforeach()
elseif(CASE STREQUAL "resumable_uses_runtime")
    _require("${_line_prefix}icopy[ \t]+r1,r0${_line_suffix}" "copy with an earlier unknown observation retained")
    _forbid("${_line_prefix}scopy[ \t]+r7,r6${_line_suffix}" "independent string copy removed")
    _require("${_line_prefix}seq[ \t]+r8,r6,\"rho\"${_line_suffix}" "independent string read redirected")
    _forbid("${_line_prefix}icopy[ \t]+r4,r3${_line_suffix}" "later integer copy removed")
    _require("${_line_prefix}iadd[ \t]+r9,r1,r3${_line_suffix}" "later integer read redirected")
elseif(CASE STREQUAL "whole_procedure_panel_noopt")
    foreach(_copy IN ITEMS "fcopy r11,r10" "scopy r13,r12" "dcopy r15,r14" "copy r16,r16" "copy r18,r17" "icopy r26,r25" "icopy r29,r28" "icopy r38,r37" "icopy r40,r39" "icopy r44,r43" "icopy r47,r46" "icopy r62,r61")
        string(REPLACE " " "[ \t]+" _copy_regex "${_copy}")
        _require("${_line_prefix}${_copy_regex}${_line_suffix}" "${_copy} with -n")
    endforeach()
    _count("${_line_prefix}null[ \t]+r20${_line_suffix}" 2 "both join NULLs with -n")
    _count("${_line_prefix}null[ \t]+r21${_line_suffix}" 2 "both separated NULLs with -n")
    _count("${_line_prefix}itof[ \t]+r22,r21${_line_suffix}" 2 "both join conversions with -n")
    _count("${_line_prefix}itof[ \t]+r23,r21${_line_suffix}" 2 "both separated conversions with -n")
    _require("${_line_prefix}load[ \t]+r32,88${_line_suffix}" "unreachable load with -n")
    _require("unreachable-trace" "unreachable TRACE with -n")
    _require("unreachable-source-step" "unreachable source step with -n")
    _require("${_line_prefix}load[ \t]+r49,107${_line_suffix}" "registered SIGNAL-handler body with -n")
    _require("${_line_prefix}load[ \t]+r50,109${_line_suffix}" "asynchronous SIGNAL-observed value with -n")
    _require("${_line_prefix}copy[ \t]+r52,r52${_line_suffix}" "TRACE-observed identity copy across a label with -n")
    _require("${_line_prefix}icopy[ \t]+r54,r53${_line_suffix}" "copy across throwing instruction with -n")
    _require("${_line_prefix}icopy[ \t]+r58,r57${_line_suffix}" "exception-handler copy with -n")
    _require("${_line_prefix}ieq[ \t]+r61,r62,1${_line_suffix}" "dead numeric result with -n")
elseif(CASE STREQUAL "nr18_flow_harvest")
    _probe([=[
    call r0,forward_integer_result()
    bne probe_failed,r0,7
    call r0,forward_float_result()
    feq r2,r0,2.5
    brf probe_failed,r2
    call r0,temporary_still_live()
    bne probe_failed,r0,9
    call r0,trace_between_producer_and_copy()
    bne probe_failed,r0,13
    call r0,compare_producer_result()
    bne probe_failed,r0,1
    call r0,jump_table_enables_local_flow()
    bne probe_failed,r0,19
    ]=])
    # A typed write into an explicitly cleared result can still require
    # component transport. It must not overwrite the other result views.
    _in(forward_integer_result "load r[0-9]+,7${_line_suffix}" "integer producer")
    _in(forward_float_result "load r[0-9]+,2\\.5" "float producer")
    _in(throwing_producer_deferred "iadd " "checked arithmetic")
    _in(async_final_observation "sigbr [^\n]*FAILURE" "exception edge")
    _in(typed_view_mismatch "fcopy " "independent float view")
    _in(source_step_after_copy "source-step-after-copy" "source anchor")
    _in(metadata_between_producer_and_copy "nr18\\.producer" "producer metadata")
    _in(temporary_cleanup_required "refmake " "reference creation")
    _in(destination_cleanup_required "refvalid " "reference observation")
    _in_count(jump_table_enables_local_flow "\\.jcase " 4 "four case edges")
    foreach(n IN ITEMS 19 21 35 37 39)
        _in(jump_table_enables_local_flow "(,|ret )${n}${_line_suffix}" "case or miss result ${n}")
    endforeach()
    _in(jump_table_without_local_miss_edge "jumpr " "dispatch without a local miss")
elseif(CASE STREQUAL "nr18_flow_harvest_noopt")
    foreach(_copy IN ITEMS "icopy r1,r0" "fcopy r3,r2" "icopy r24,r23" "icopy r19,r18" "icopy r21,r20" "icopy r35,r34" "icopy r37,r36" "icopy r39,r38" "icopy r45,r44" "icopy r47,r48")
        string(REPLACE " " "[ \t]+" _copy_regex "${_copy}")
        _require("${_line_prefix}${_copy_regex}${_line_suffix}" "${_copy} with -n")
    endforeach()
elseif(CASE STREQUAL "storage_identity_flow")
    _probe([=[
    call identity_straight()
    call identity_tainted_copy_base()
    call identity_alias_self_copy()
    load r1,0
    call r0,identity_join_agrees()
    call r0,identity_join_disagrees()
    call r0,identity_loop_stable()
    load r1,1
    call1 r0,identity_join_agrees(),r1
    call1 r0,identity_join_disagrees(),r1
    ]=])
    foreach(proc IN ITEMS identity_straight identity_join_agrees identity_join_disagrees identity_loop_stable identity_attribute_loop identity_tainted_copy_base identity_alias_self_copy identity_reference_unknown identity_lifetime_forgets_dynamic)
        _in(${proc} "${_line_prefix}link " "storage binding")
    endforeach()
    # An alias is not a raw self-copy. Physical EBB cleanup cannot assume
    # equality across a dynamic link, a detached base or an unknown join.
    _in(identity_tainted_copy_base "unlink [^\n]*\n[ \t]+copy " "copy into detached base")
    _in(identity_alias_self_copy "link [^\n]*\n[ \t]+copy " "conservative alias transfer")
    _in(identity_cri13_shape "attrlink [^\n]*,8${_line_suffix}" "one-based attribute slot")
    _in_count(identity_cri13_shape "${_line_prefix}copy " 1 "single surviving ownership transfer")
    _in(identity_signal_handler_unknown "sigbr " "registered handler")
    _in(identity_reference_unknown "reflink " "reference binding")
    _in(identity_lifetime_forgets_dynamic "linkarg " "dynamic caller binding")
elseif(CASE STREQUAL "redundant_itos_flow")
    _probe([=[
    call r0,itos_trace_batch()
    say r0
    call r0,itos_integer_write()
    say r0
    call r0,itos_string_write()
    say r0
    call r0,itos_context_write()
    say r0
    call r0,itos_link_transfer()
    say r0
    call r0,itos_chained_link_transfer()
    say r0
    call r0,itos_call_barrier()
    say r0
    load r1,0
    call r0,itos_join_missing()
    say r0
    load r1,1
    call1 r0,itos_join_missing(),r1
    say r0
    ]=] "41 \n42 \n41 \n41 \n41 \n41 \n41 \n41 \n41 ")
    _not_in(itos_trace_batch "\\.traceevent " "diagnostic-only value use")
    # String conversions have numeric context and storage effects. Do not
    # infer redundancy across a join, rebind or indirect write by opcode.
    foreach(proc IN ITEMS itos_integer_write itos_string_write itos_context_write itos_tainted_indirect)
        _in_count(${proc} "${_line_prefix}itos " 2 "conversions across a possible write")
    endforeach()
    foreach(proc IN ITEMS itos_trace_batch itos_join_missing itos_join_agrees itos_link_transfer itos_chained_link_transfer itos_unescaped_indirect itos_call_barrier)
        _in(${proc} "itos " "integer-to-string result")
        _in(${proc} "sconcat " "use of converted text")
    endforeach()
    _in(itos_context_write "setnumcas 2" "numeric case change")
    _in(itos_call_barrier "call itos_helper" "helper invocation")
elseif(CASE STREQUAL "redundant_itos_flow_noopt")
    _count("${_line_prefix}itos[ \t]+" 22 "all ITOS instructions with -n")
elseif(CASE STREQUAL "redundant_xtoy_flow")
    _probe([=[
    call r0,ftos_repeat()
    say r0
    call r0,dtos_repeat()
    say r0
    call r0,itod_source_write()
    dtos r0,r0
    say r0
    call r0,itod_link_transfer()
    dtos r0,r0
    say r0
    call r0,btof_repeat()
    feq r2,r0,1.0
    brf probe_failed,r2
    call r0,ftob_repeat()
    bne probe_failed,r0,1
    ]=] "1.25\n12\n13\n12")
    foreach(op IN ITEMS btof ftob stob)
        _in_count(${op}_repeat "${_line_prefix}${op} " 1 "single component conversion")
    endforeach()
    _in_count(itof_old_floor "${_line_prefix}itof " 1 "conversion required after the join")
    # A repeated opcode alone is insufficient to drop conversions with
    # signal continuations, same-component writes or numeric dependencies.
    foreach(op IN ITEMS ftoi stof stod dtoi dtob ftod dtof)
        _in_count(${op}_signal_path "${_line_prefix}${op} " 2 "both signal sites")
    endforeach()
    foreach(op IN ITEMS btoi itob)
        _in_count(${op}_same_component "${_line_prefix}${op} " 2 "in-place conversion sites")
    endforeach()
    foreach(op IN ITEMS itod dtos ftos)
        _in_count(${op}_context_write "${_line_prefix}${op} " 2 "conversions across numeric context change")
        _in(${op}_context_write "setnum" "numeric context write")
    endforeach()
    _in(itod_skip_continuation "sigtrap xtoy_skip_signal" "resuming handler")
    _in_count(itod_skip_continuation "${_line_prefix}itod " 2 "both handler continuations")
    _not_in(itod_trace_batch "\\.traceevent " "register-backed diagnostics")
    _in(itod_link_transfer "unlink " "borrow cleanup")
elseif(CASE STREQUAL "redundant_xtoy_flow_noopt")
    _count("${_line_prefix}itof[ \t]+r0,r1${_line_suffix}" 2 "both ITOF instructions with -n")
    _count("${_line_prefix}ftos[ \t]+" 4 "all FTOS instructions with -n")
    _count("${_line_prefix}dtos[ \t]+" 4 "all DTOS instructions with -n")
    _count("${_line_prefix}itod[ \t]+" 12 "all ITOD instructions with -n")
    foreach(_conversion IN ITEMS btod btof btos ftob stob ftoi stof stod dtoi dtob ftod dtof btoi itob)
        _count("${_line_prefix}${_conversion}[ \t]+" 2 "both ${_conversion} instructions with -n")
    endforeach()
elseif(CASE STREQUAL "copied_xtoy_component_placement")
    _probe([=[
    call r0,decimal_to_string()
    bne probe_failed,r0,2
    call r0,integer_to_string()
    bne probe_failed,r0,2
    call r0,float_to_string()
    bne probe_failed,r0,4
    call r0,linked_result_observed()
    bne probe_failed,r0,2
    call r0,call_result_observed()
    bne probe_failed,r0,2
    load r1,1
    call1 r0,branch_phi_observed(),r1
    bne probe_failed,r0,7
    call r0,branch_phi_observed()
    bne probe_failed,r0,2
    load r1,1
    call1 r0,single_domain_disjoint_isolation(),r1
    bne probe_failed,r0,34
    ]=])
    foreach(proc IN ITEMS integer_to_string float_to_string trace_observes_temporary_input source_result_changed source_result_observed)
        _not_in(${proc} "${_line_prefix}[if]copy " "typed copy fused into 2-op killing XTOY")
        _in(${proc} "[if]tos[ \t]+r[0-9]+,[ \t]*r[0-9]+" "2-operand killing string conversion")
    endforeach()
    _not_in(decimal_to_string "${_line_prefix}dcopy " "decimal copy fused into 2-op killing dtos")
    _in(decimal_to_string "dtos[ \t]+r[0-9]+,[ \t]*r[0-9]+" "2-operand killing decimal-to-string conversion")
    _in(float_to_string "\\.locals=3" "distinct physical registers for .float, .string, and .int")
    _in(integer_to_string "\\.locals=2" "same-domain .int compaction while isolating .string")
    _in(temporary_input_observed "icopy " "retained copy when refmake-escaped destination blocks fusion")
    _in(temporary_input_observed "${_line_prefix}itos[ \t]+r[0-9]+,[ \t]*r[0-9]+${_line_suffix}" "2-operand itos keeping integer source live")
    _not_in(read_write_result "${_line_prefix}icopy " "typed copy fused into 2-op killing itos before stoi")
    _in(read_write_result "stoi " "conversion back to integer")
    _in(context_boundary_not_crossed "setnumdgts 7[^\n]*\n[ \t]+itos " "conversion after context change")
    _in(branch_phi_observed "changed" "alternate string")
    _in(linked_result_observed "unlink " "release of aliased result")
    _execute_pair("${CMAKE_CURRENT_LIST_DIR}/copied_xtoy_component_placement_runtime.rxas"
                  "PASS: PERF3-12A X1 component placement runtime" 0)
    set(_licm_src "${CMAKE_CURRENT_LIST_DIR}/loop_xtoy_licm.rxas")
    _execute_pair("${_licm_src}" "PASS: UOR-01 loop XTOY LICM" 0)
    _assemble_case("${_licm_src}" O1 _licm_img)
    execute_process(COMMAND "${RXDAS}" -o "${_licm_img}.rxas" "${_licm_img}"
        COMMAND_ERROR_IS_FATAL ANY)
    set(_saved_mod "${_module_text}")
    file(READ "${_licm_img}.rxas" _module_text)
    string(REPLACE "\r\n" "\n" _module_text "${_module_text}")
    _in_count(itos_loop_hoist "${_line_prefix}itos[ \t]" 1 "single hoisted ITOS")
    _in(itos_loop_hoist "${_line_prefix}itos[ \t]+r[0-9]+,[^\n]+\n[A-Za-z_][A-Za-z0-9_]*:[ \t\n]" "ITOS hoisted before retargeted loop header label")
    _in_count(dtos_loop_dedup_hoist "${_line_prefix}dtos[ \t]" 1 "duplicate inner DTOS collapsed into single hoisted DTOS")
    _in(dtos_loop_dedup_hoist "${_line_prefix}dtos[ \t]+r[0-9]+,[^\n]+\n[A-Za-z_][A-Za-z0-9_]*:[ \t\n]" "DTOS hoisted before retargeted loop header label")
    _in(itos_loop_mutated_source "\n[A-Za-z_][A-Za-z0-9_]*:[ \t\n]+itos[ \t]" "mutated source retains ITOS inside loop")
    _in(dtos_loop_context_mutated "\n[A-Za-z_][A-Za-z0-9_]*:[ \t\n]+dtos[ \t]" "mutated numeric context retains DTOS inside loop")
    _in(itos_loop_conditional_arm "brf[ \t]+[^\n]+\n[ \t]*itos[ \t]" "conditional arm ITOS is not hoisted speculatively")
    set(_module_text "${_saved_mod}")
    _in(call_result_observed "call1 " "captured argument")
    _in(signal_handler_observes_source_result "sigbr " "handler edge")
    _in(metadata_observes_result "fixture.x1" "result metadata")
    _in(referenced_source_observed "refmake " "observable source reference")
    _in(referenced_source_observed "itos[ \t]+r[0-9]+,[ \t]*r[0-9]+" "2-operand itos reading referenced source without mutating it")
    # Single-domain disjoint isolation: 5 disjoint domains (.int, .float, .string, .decimal, .binary)
    # compact same-domain pairs (11 authored locals -> exact 5-domain minimum 3+2+2+2+1 = 10 physical locals),
    # and no physical register is shared across distinct domains.
    _in(single_domain_disjoint_isolation "\\.locals=10(\n|$)" "same-domain compaction with cross-domain physical register isolation")
    _body(single_domain_disjoint_isolation)
    string(REGEX MATCH "ftoi[ \t]+(r[0-9]+),[ \t]*(r[0-9]+)" _m_flt "${_disassembly_text}")
    set(_reg_int "${CMAKE_MATCH_1}")
    set(_reg_flt "${CMAKE_MATCH_2}")
    string(REGEX MATCH "dtoi[ \t]+r[0-9]+,[ \t]*(r[0-9]+)" _m_dec "${_disassembly_text}")
    set(_reg_dec "${CMAKE_MATCH_1}")
    string(REGEX MATCH "blen[ \t]+r[0-9]+,[ \t]*(r[0-9]+)" _m_bin "${_disassembly_text}")
    set(_reg_bin "${CMAKE_MATCH_1}")
    string(REGEX MATCH "stobin[ \t]+r[0-9]+,[ \t]*(r[0-9]+)" _m_str "${_disassembly_text}")
    set(_reg_str "${CMAKE_MATCH_1}")
    set(_dom_regs "${_reg_int}" "${_reg_flt}" "${_reg_dec}" "${_reg_bin}" "${_reg_str}")
    list(REMOVE_DUPLICATES _dom_regs)
    list(LENGTH _dom_regs _dom_reg_cnt)
    if(NOT _dom_reg_cnt EQUAL 5)
        _optimizer_fail("Cross-domain register sharing detected in single_domain_disjoint_isolation: int=${_reg_int} flt=${_reg_flt} dec=${_reg_dec} bin=${_reg_bin} str=${_reg_str}")
    endif()
elseif(CASE STREQUAL "copied_xtoy_component_placement_noopt")
    _count("${_line_prefix}dcopy[ \t]+r1,r0${_line_suffix}" 1 "unoptimised decimal provider copy")
    _count("${_line_prefix}dtos[ \t]+r1,r1${_line_suffix}" 1 "unoptimised decimal provider derivation")
    _count("${_line_prefix}icopy[ \t]+r1,r0${_line_suffix}" 13 "all safe and unsafe integer copies with -n")
    _require("${_line_prefix}icopy[ \t]+r1,r0${_line_suffix}" "unoptimised integer copy")
    _require("${_line_prefix}itos[ \t]+r1,r1${_line_suffix}" "unoptimised integer-to-string derivation")
    _require("${_line_prefix}fcopy[ \t]+r1,r0${_line_suffix}" "unoptimised float copy")
    _require("${_line_prefix}ftos[ \t]+r1,r1${_line_suffix}" "unoptimised float-to-string derivation")
    _require("provider-string" "TRACE event retained with -n")
    _require("placed-string-delete" "pure placement result TRACE retained with -n")
elseif(CASE STREQUAL "redundant_constant_flow")
    _probe([=[
    load r1,0
    call r0,old_integer_floor()
    bne probe_failed,r0,3
    call r0,same_constant_phi()
    bne probe_failed,r0,7
    call r0,different_constant_phi()
    bne probe_failed,r0,7
    load r1,1
    call1 r0,different_constant_phi(),r1
    bne probe_failed,r0,7
    call r0,repeated_float_bits()
    feq r2,r0,1.5
    brf probe_failed,r2
    call r0,linked_constant_storage()
    bne probe_failed,r0,11
    call r0,reference_cleanup_required()
    refvalid r1,r0
    brt probe_failed,r1
    call r0,insufficient_minattrs_after_setattrs()
    getattrs r1,r0
    bne probe_failed,r1,4
    ]=])
    _folded(old_integer_floor 3)
    _folded(same_constant_phi 7)
    _folded(different_constant_phi 7)
    _folded(repeated_float_bits "1\\.5")
    _folded(different_zero_bits "0\\.0")
    _folded(trace_equivalent_constant 12)
    _in(linked_constant_storage "unlink " "alias released")
    _in(reference_cleanup_required "refmake " "reference lifetime")
    _in(insufficient_minattrs_after_setattrs "minattrs [^\n]*,4" "growth beyond previous size")
elseif(CASE STREQUAL "redundant_constant_flow_noopt")
    _count("${_line_prefix}load[ \t]+r0,3${_line_suffix}" 2 "both old-floor loads with -n")
    _count("${_line_prefix}load[ \t]+r1,7${_line_suffix}" 3 "all equal-phi loads with -n")
    _count("${_line_prefix}load[ \t]+r2,7${_line_suffix}" 2 "both r2=7 loads with -n")
    _count("${_line_prefix}load[ \t]+r2,8${_line_suffix}" 1 "r2=8 load with -n")
    _count("${_line_prefix}load[ \t]+r3,1.5${_line_suffix}" 2 "both float loads with -n")
    _count("${_line_prefix}load[ \t]+r4,-0\\.0${_line_suffix}" 1 "negative zero with -n")
    _count("${_line_prefix}load[ \t]+r4,0\\.0${_line_suffix}" 1 "positive zero with -n")
    _count("${_line_prefix}load[ \t]+r(5|6),11${_line_suffix}" 2 "both linked-storage loads with -n")
    _count("${_line_prefix}load[ \t]+r7,12${_line_suffix}" 2 "both TRACE-observed loads with -n")
    _count("${_line_prefix}load[ \t]+r8,0${_line_suffix}" 2 "both cleanup loads with -n")
    _count("${_line_prefix}load[ \t]+r9,0${_line_suffix}" 2 "both native-cleanup loads with -n")
    _count("${_line_prefix}minattrs[ \t]+r1[01],[24]${_line_suffix}" 2 "both minattrs instructions with -n")
elseif(CASE STREQUAL "redundant_absent_flow")
    _probe([=[
    load r1,1
    call1 r0,different_absence_phi(),r1
    seq r2,r0,""
    brf probe_failed,r2
    call r0,intervening_scalar()
    seq r2,r0,""
    brf probe_failed,r2
    call r0,linked_absent_storage()
    seq r2,r0,""
    brf probe_failed,r2
    call reference_cleanup_required()
    call native_cleanup_required()
    ]=])
    foreach(proc IN ITEMS old_null_floor same_absence_phi different_absence_phi intervening_scalar trace_equivalent_absence)
        _in_count(${proc} "${_line_prefix}null " 1 "single final absence")
        _not_in(${proc} "${_line_prefix}load " "overwritten scalar")
    endforeach()
    _in(linked_absent_storage "link [^\n]*\n[ \t]+null [^\n]*\n[ \t]+unlink " "write through alias")
    _in(reference_cleanup_required "refmake " "reference creation")
elseif(CASE STREQUAL "redundant_absent_flow_noopt")
    foreach(_register IN ITEMS 0 2 3 4 7 9)
        _count("${_line_prefix}null[ \t]+r${_register}${_line_suffix}" 2 "both r${_register} NULL instructions with -n")
    endforeach()
    _count("${_line_prefix}null[ \t]+r1${_line_suffix}" 3 "all equal-phi NULL instructions with -n")
    _count("${_line_prefix}null[ \t]+r(5|6)${_line_suffix}" 2 "both linked-storage NULL instructions with -n")
elseif(CASE STREQUAL "redundant_self_copy_flow")
    _probe([=[
    call raw_copy_family()
    call linked_copy_family()
    call trace_anchor()
    load r1,0
    call r0,agreeing_storage_phi()
    call r0,divergent_storage_phi()
    load r1,1
    call1 r0,agreeing_storage_phi(),r1
    call1 r0,divergent_storage_phi(),r1
    call different_storage()
    ]=])
    foreach(proc IN ITEMS raw_copy_family trace_anchor different_storage)
        _not_in(${proc} "${_line_prefix}[isdfb]?copy " "redundant private transfer")
    endforeach()
    # The physical pass does not solve storage identity through alias joins.
    # In the divergent case either destination can be observable.
    _in(divergent_storage_phi "dcopy " "write through a non-unique alias")
    foreach(proc IN ITEMS linked_copy_family agreeing_storage_phi divergent_storage_phi)
        _in(${proc} "${_line_prefix}link " "alias")
        _in(${proc} "${_line_prefix}unlink " "alias release")
    endforeach()
    _not_in(trace_anchor "\\.traceevent " "register-only diagnostic")
elseif(CASE STREQUAL "redundant_self_copy_flow_noopt")
    foreach(_copy IN ITEMS "copy r0,r0" "icopy r1,r1" "fcopy r2,r2" "scopy r3,r3" "dcopy r4,r4" "bcopy r6,r6" "copy r8,r7" "bcopy r8,r7" "copy r14,r14" "dcopy r16,r15" "dcopy r18,r17" "copy r20,r21")
        string(REPLACE " " "[ \t]+" _copy_regex "${_copy}")
        _require("${_line_prefix}${_copy_regex}${_line_suffix}" "${_copy} with -n")
    endforeach()
elseif(CASE STREQUAL "successful_guard_flow")
    _probe([=[
    call constant_integer_range()
    load r1,6
    load r2,6
    call2 r0,range_subsumed(),r1,r2
    call2 r0,range_not_subsumed(),r1,r2
    call1 r0,range_mutated(),r1
    call symbolic_getattrs_range()
    ]=])
    # An established initialized root can lose a repeated guard. A
    # mutation, escaped root or externally visible breakpoint invalidates it.
    _in_count(repeated_initialized_guard "checkinit " 1 "single initialization guard")
    _in_count(mutated_initialized_guard "checkinit " 2 "both sides of mutation")
    foreach(proc IN ITEMS copied_uninitialized_tree_guard phi_initialized_mixed_uninit signal_path_initialized_guard escaped_arithmetic_initialized_guard breakpoint_arithmetic_initialized_guard)
        _in(${proc} "checkinit " "observable initialization check")
    endforeach()
    _not_in(isolated_arithmetic_initialized_guard "checkinit " "redundant private check")
    _in_count(mutated_type_guard "checktype " 2 "type change")
    _in(phi_type_mixed "checktype " "mixed-type join")
    foreach(proc IN ITEMS range_mutated range_not_subsumed symbolic_packed_range_repeat)
        _in_count(${proc} "ichkrng " 2 "non-subsumed range checks")
    endforeach()
    foreach(proc IN ITEMS range_reg_int_int range_reg_int_reg range_reg_reg_reg range_int_int_reg range_int_reg_reg range_subsumed symbolic_getattrs_range symbolic_getattrs_range_failure constant_integer_range_failure)
        _in(${proc} "ichkrng " "checked integer bound")
    endforeach()
    foreach(proc IN ITEMS binary_range_repeat binary_range_mutated constant_binary_range_failure ignored_arithmetic_range_guards literal_empty_range_after_signal)
        _in(${proc} "bcheckrange " "binary range check")
    endforeach()
    _in_count(binary_range_mutated "bcheckrange " 2 "binary mutation invalidates bound")
elseif(CASE STREQUAL "successful_guard_flow_noopt")
    _count("${_line_prefix}checkinit[ \\t]+" 17 "all initialization guards with -n")
    _count("${_line_prefix}checktype[ \\t]+" 8 "all type guards with -n")
    _count("${_line_prefix}ichkrng[ \\t]+" 23 "all integer range guards with -n")
    _count("${_line_prefix}bcheckrange[ \\t]+" 8 "all binary range guards with -n")
elseif(CASE STREQUAL "dead_null_and_local_ref")
    # A same-block borrow can use LINK. Loop-carried string storage
    # retains its clear until the prior-iteration lifetime is proven dead.
    _not_in(dead_loop_null_and_borrow "refmake |reflink " "non-escaping descriptor")
    _in(dead_loop_null_and_borrow "${_line_prefix}link " "direct local borrow")
    _in(dead_loop_null_and_borrow "${_line_prefix}unlink " "borrow release")
    _in_count(dead_loop_null_and_borrow "${_line_prefix}say " 2 "loop and borrow output")
    _in(retained_live_and_signal_nulls "null [^\n]*\n[ \t]+unlink " "clear linked root before detach")
    _in(retained_live_and_signal_nulls "sigbr [^\n]*OUT_OF_RANGE" "handler edge")
    _in(retained_live_and_signal_nulls "refvalid " "descriptor query")
    _in(retained_live_and_signal_nulls "reflink " "queried reference binding")
    _in_count(recycled_entry_live_null "${_line_prefix}say " 2 "entry branch and local write path")
    # Strip the empty header only when appending these procedures to a caller.
    _probe([=[
    call r0,dead_loop_null_and_borrow()
    bne probe_failed,r0,5
    call r0,retained_live_and_signal_nulls()
    bne probe_failed,r0,1
    ]=] "alpha\nborrowed-local\ntarget")
elseif(CASE STREQUAL "dead_null_and_local_ref_noopt")
    _count("${_line_prefix}null[ \\t]+" 7 "all authored nulls with -n")
    _count("${_line_prefix}refmake[ \\t]+" 2 "both authored refmakes with -n")
    _count("${_line_prefix}reflink[ \\t]+" 2 "both authored reflinks with -n")
else()
    _optimizer_fail("Unknown optimiser check case")
endif()
