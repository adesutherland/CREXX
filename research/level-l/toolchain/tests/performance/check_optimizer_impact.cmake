if(NOT DEFINED RXVM OR NOT DEFINED IMAGE OR NOT IS_DIRECTORY "${WORK_DIR}")
    message(FATAL_ERROR "Set RXVM, IMAGE and WORK_DIR to the VM, linked report and scratch directory")
endif()

set(vm_options)
if(DEFINED PROVIDERS)
    list(APPEND vm_options --provider-path "${PROVIDERS}")
endif()

function(check_report name expected_rc input)
    string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef nonce)
    set(path "${WORK_DIR}/optimizer-impact-${name}-${nonce}.txt")
    file(WRITE "${path}" "${input}")
    execute_process(
        COMMAND "${RXVM}" ${vm_options} "${IMAGE}" -a "${path}"
        TIMEOUT 10
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    file(REMOVE "${path}")
    if(NOT rc STREQUAL "${expected_rc}")
        message(FATAL_ERROR "${name}: expected exit ${expected_rc}, got ${rc}\n${out}\n${err}")
    endif()

    set(report "${out}")
    if(expected_rc STREQUAL "2")
        if(NOT out STREQUAL "")
            message(FATAL_ERROR "${name}: invalid evidence produced a report\n${out}\n${err}")
        endif()
        set(report "${err}")
    elseif(NOT err STREQUAL "")
        message(FATAL_ERROR "${name}: unexpected stderr: ${err}")
    endif()
    foreach(line IN LISTS ARGN)
        string(FIND "\n${report}" "\n${line}\n" position)
        if(position LESS 0)
            message(FATAL_ERROR "${name}: expected line ${line}\n${report}")
        endif()
    endforeach()
endfunction()

check_report(calculation 0 [=[
crexx-optimizer-impact|1
scope|cohort|module|synthetic calibration
baseline|10|ordinary sample
repeat|9.8|unchanged repeat
phase|rich|4|exclusive interval
candidate|win|3|300000000|visits|may overlap loss|synthetic census and elapsed
bucket|win|first|one|100000000|visits|10|12|0.1|0.2|synthetic matched costs
bucket|win|second|two|200000000|visits|1|2|0.1|0.25|synthetic matched costs
candidate|loss|3|1000000|calls|may overlap win|synthetic census and elapsed
bucket|loss|signed|only|1000000|calls|-1000|-500|0.02|0.04|synthetic matched costs
]=]
    "phase_totals|4|6"
    "noise|1|0.2"
    "estimate_rank|1|win|0.75|1.4|7.5|14|above_observed_noise"
    "estimate_rank|2|loss|-1.04|-0.52|-10.4|-5.2|below_negative_observed_noise"
    "status|complete")

check_report(overlap 3 [=[
crexx-optimizer-impact|1
scope|cohort|module|synthetic calibration
baseline|10|ordinary sample
candidate|nested|3|100|visits|?|synthetic census and elapsed
bucket|nested|outer|shared|70|visits|10000000|10000000|0|0|synthetic matched cost
bucket|nested|inner|shared|50|visits|10000000|10000000|0|0|synthetic matched cost
]=]
    "bucket_net|nested|outer|0.7|0.7"
    "bucket_net|nested|inner|0.5|0.5"
    "estimate|nested|?|?|?|overlapping_partitions"
    "ceiling_rank|1|nested|3|30"
    "status|incomplete")

check_report(no_data 3 "crexx-optimizer-impact|1\n"
    "missing|scope" "missing|ordinary_baseline" "missing|candidate" "status|incomplete")

check_report(impossible_individual 2 [=[
crexx-optimizer-impact|1
candidate|bounded|3|100|visits|?|synthetic count
bucket|bounded|too-many|?|500|visits|1|2|0|0|synthetic cost
]=] "Invalid input at evidence line 3: eligible count exceeds observed candidate count for bounded")

check_report(impossible_disjoint_sum 2 [=[
crexx-optimizer-impact|1
candidate|bounded|3|100|visits|?|synthetic count
bucket|bounded|first|one|70|visits|1|2|0|0|synthetic cost
bucket|bounded|nested|one|50|visits|1|2|0|0|synthetic cost
bucket|bounded|other-unit|two|500|calls|1|2|0|0|synthetic cost
bucket|bounded|second|three|31|visits|1|2|0|0|synthetic cost
]=] "Invalid input at evidence line 6: eligible count exceeds observed candidate count for bounded")

message(STATUS "PASS: optimizer impact report calibration")
