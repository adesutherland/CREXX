#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

rxvm=${RXVM_UNDER_TEST:-"${CREXX_TOOL_BIN:?Set CREXX_TOOL_BIN or RXVM_UNDER_TEST}/rxvm"}
library=${CREXX_LIBRARY:-"${CREXX_TOOL_BIN:?Set CREXX_TOOL_BIN or CREXX_LIBRARY}/library.rxbin"}

invoke() {
    local mode=$1
    shift
    if [[ $mode == rxvm ]]; then
        "$rxvm" decimal.rxbin "$library" -a "$@"
    else
        ./decimal_jit "$mode" "$@"
    fi
}

valid=0
while read -r count seed value checksum; do
    expected="result kernel=decimal count=$count value=$value checksum=$checksum"
    for mode in aot jit rxvm; do
        if ! output=$(invoke "$mode" "$count" "$seed"); then
            printf '%s rejected valid input %s %s\n%s\n' "$mode" "$count" "$seed" "$output" >&2
            exit 1
        fi
        actual=$(awk '$1 == "result" { print }' <<< "$output")
        if [[ $actual != "$expected" ]]; then
            printf '%s %s %s\nExpected %s\nReceived %s\n' \
                "$mode" "$count" "$seed" "$expected" "$actual" >&2
            exit 1
        fi
        valid=$((valid + 1))
    done
done <<'CASES'
0 34 34 0
1 000000008 9 1
2 8 10 3
3 99999998 100000001 26
1000000 34 1000034 5889075
0 900000000 900000000 0
CASES

rejected=0
while read -r count seed; do
    for mode in aot jit rxvm; do
        status=0
        output=$(invoke "$mode" "$count" "$seed" 2>&1) || status=$?
        if [[ $status != 2 ]]; then
            printf '%s %s %s returned status %d (expected 2)\n%s\n' \
                "$mode" "$count" "$seed" "$status" "$output" >&2
            exit 1
        fi
        rejected=$((rejected + 1))
    done
done <<'CASES'
-1 0
3 900000001
20000001 0
1.0 8
1 0000000008
CASES

printf 'Verified %d exact results and %d invalid input rejections across AOT, ORC and RXVM\n' \
    "$valid" "$rejected"
