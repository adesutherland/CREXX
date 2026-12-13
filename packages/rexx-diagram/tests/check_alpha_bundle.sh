#!/bin/bash
# Each lane reads the same frozen bundle and owns its temporary projects.
# Wait for every child and propagate a failure from any lane.
set -euo pipefail
bundle=$(cd "${1:?pass a staged bundle directory}" && pwd -P)
tests=$(cd "$(dirname "$0")" && pwd -P)
export PATH=/usr/bin:/bin
[[ -f "$bundle/share/crexx-diagram/.alpha-bundle" && -x "$bundle/bin/crexx-diagram" ]]
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-bundle.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
run_checks() {
    export HOME="$work/$1"
    mkdir "$HOME"
    local check
    for check in "$@"; do
        echo "Checking $check"
        if [[ $check == graph_proofs ]]; then
            /bin/sh "$tests/check_graph_proofs.sh" "$bundle/bin/crexx-diagram" "$bundle/Graph-proofs" "$bundle/Booking"
        else
            /bin/sh "$tests/check_$check.sh" "$bundle"
        fi
    done
}
run_checks alpha_palette alpha_tables alpha_runtime alpha_clearance &
palette=$!
run_checks alpha_review alpha_clinic alpha_assess alpha_data alpha_evidence &
review=$!
run_checks booking_views booking_model forge_shop strategy_proof graph_proofs alpha_edges alpha_compare &
booking=$!
result=0
for job in "$palette" "$review" "$booking"; do
    wait "$job" || result=1
done
exit "$result"
