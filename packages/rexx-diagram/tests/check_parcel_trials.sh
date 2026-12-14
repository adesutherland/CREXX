#!/bin/sh
# Feed the independent four-tool consumer's output to the public editor.
set -eu
tool=${1:?expected launcher}
ports=${2:?expected parcel drawing}
task=${3:?expected parcel task}
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-ledger.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
export HOME="$work"
"$tool" improve "$ports" "$work/trial" --task "$task" --width 640 > "$work/decision.json"
cmp "$work/decision.json" "$work/trial/decision.json"
value() { plutil -extract "$1" raw -o - "$work/decision.json"; }
test "$(value selected_index)" = 1
test "$(value baseline_contact_coverage_complete)" = true
test "$(value selected_contact_coverage_complete)" = true
test "$(value candidates.0.decision)" = improved
test "$(value candidates.1.decision)" = rejected
case "$(value candidates.1.reason)" in *"added crossings"*) ;; *) exit 1 ;; esac
test "$(value candidates.2.decision)" = incomplete
awk -v old="$(value baseline_bounds_pt.0)" -v new="$(value selected_bounds_pt.1)" \
    -v base="$(value baseline_protected_bounds_pt.dispatch-ledger.0)" \
    -v changed="$(value candidates.0.protected_bounds_pt.dispatch-ledger.1)" \
    'BEGIN { exit !(new < old && base == 82 && changed <= base + 80) }'
echo RXDIAGRAM_PARCEL_TRIALS_OK
