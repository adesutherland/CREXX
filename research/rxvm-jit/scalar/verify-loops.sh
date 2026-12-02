#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

: "${CREXX_TOOL_BIN:?Set an absolute path to the tool directory}"
rxvm=${RXVM_UNDER_TEST:-"$CREXX_TOOL_BIN/rxvm"}
library=${CREXX_LIBRARY:-"$CREXX_TOOL_BIN/library.rxbin"}

invoke() {
    local mode=$1
    local kernel=$2
    shift 2
    if [[ $mode == rxvm ]]; then
        "$rxvm" "$kernel.rxbin" "$library" -a "$@"
    else
        ./jit_loops "$mode" "$kernel" "$@"
    fi
}

failed=0
valid=0
while IFS='|' read -r arguments answer; do
    read -r -a invocation <<< "$arguments"
    expected="result kernel=${invocation[0]} $answer"
    for mode in aot jit rxvm; do
        if output=$(invoke "$mode" "${invocation[@]}"); then
            actual=$(awk '$1 == "result" { print }' <<< "$output")
            if [[ $actual == "$expected" ]]; then
                valid=$((valid + 1))
                continue
            fi
            printf '%s %s\n  expected %s\n  received %s\n' \
                "$mode" "$arguments" "$expected" "$actual" >&2
        else
            printf '%s %s returned status %d\n' "$mode" "$arguments" "$?" >&2
        fi
        failed=1
    done
done <<'CASES'
random 0 74755|count=0 seed=74755 checksum=0
random 1 74755|count=1 seed=22896 checksum=22896
random 1 1000000|count=1 seed=63321 checksum=63321
random 19 0|count=19 seed=59007 checksum=677134
random 65536 197|count=65536 seed=197 checksum=2147450880
random 2000000 74755|count=2000000 seed=39811 checksum=65538762688
bounce 0 500 0 149 -150|count=0 x=500 y=0 vx=149 vy=-150 bounces=0
bounce 1 499 1 1 -1|count=1 x=500 y=0 vx=1 vy=-1 bounces=0
bounce 1 500 0 149 -150|count=1 x=500 y=0 vx=-149 vy=150 bounces=1
bounce 1 0 500 -150 149|count=1 x=0 y=500 vx=150 vy=-149 bounces=1
bounce 7 250 400 0 0|count=7 x=250 y=400 vx=0 vy=0 bounces=0
bounce 57 192 342 -27 83|count=57 x=297 y=498 vx=27 vy=83 bounces=11
bounce 2000000 192 342 -27 83|count=2000000 x=378 y=500 vx=27 vy=-83 bounces=375940
CASES

rejected=0
while read -r -a invocation; do
    for mode in aot jit rxvm; do
        status=0
        invoke "$mode" "${invocation[@]}" >/dev/null || status=$?
        if [[ $status == 2 ]]; then
            rejected=$((rejected + 1))
        else
            printf '%s %s returned status %d (expected 2)\n' \
                "$mode" "${invocation[*]}" "$status" >&2
            failed=1
        fi
    done
done <<'CASES'
random -1 0
random 20000001 74755
random 1 1000001
random 1.0 0
bounce 1 501 0 0 0
bounce 1 1 0 150 0
CASES

printf 'Verified %d correct results and %d guard rejections across aot, jit and rxvm\n' \
    "$valid" "$rejected"
exit "$failed"
