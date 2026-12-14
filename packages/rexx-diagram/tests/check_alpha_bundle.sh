#!/bin/bash
# Each lane reads the same frozen bundle and owns its temporary projects.
# Wait for every child and propagate a failure from any lane.
set -euo pipefail
bundle=$(cd "${1:?pass a staged bundle directory}" && pwd -P)
tests=$(cd "$(dirname "$0")" && pwd -P)
export PATH=/usr/bin:/bin
[[ ( -f "$bundle/share/crexx-diagram/.alpha-bundle" || -f "$bundle/share/crexx-diagram/.rxvm-bundle" ) && -x "$bundle/bin/crexx-diagram" ]]
if [[ -n $(find "$bundle" \( -name '*.py' -o -name '*.pyc' -o -name 'diagram-reference' \) -print -quit) ]]; then
    echo "Reference code was staged in the application" >&2
    exit 1
fi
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
            /bin/bash "$tests/check_$check.sh" "$bundle"
        fi
    done
}
jobs=()
run_checks alpha_palette alpha_tables alpha_guide alpha_branch &
jobs+=("$!")
run_checks alpha_review alpha_clinic alpha_board alpha_scorecard &
jobs+=("$!")
run_checks booking_views booking_model forge_shop strategy_proof &
jobs+=("$!")
run_checks alpha_runtime alpha_clearance alpha_notations alpha_aesthetics &
jobs+=("$!")
run_checks alpha_preflight alpha_assess alpha_data alpha_evidence alpha_placement alpha_improve &
jobs+=("$!")
run_checks graph_proofs alpha_edges alpha_compare alpha_exports &
jobs+=("$!")
run_checks alpha_fonts alpha_publication alpha_ownership &
jobs+=("$!")
run_checks alpha_composition alpha_trials alpha_assurance &
jobs+=("$!")
result=0
for job in "${jobs[@]}"; do
    wait "$job" || result=1
done
exit "$result"
