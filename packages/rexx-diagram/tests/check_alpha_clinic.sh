#!/bin/sh
# Exercise the Clinic starter from an installed-style, offline bundle.
set -eu
bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd)
tool="$bundle/bin/crexx-diagram"
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-alpha-clinic.XXXXXX")
cleanup() {
    for edition in initial preferred polished exception desk; do
        for file in diagram.svg diagram.json diagram.projection.json; do
            if [ -f "$scratch/$edition/$file" ]; then rm -- "$scratch/$edition/$file"; fi
        done
        if [ -d "$scratch/$edition" ]; then rmdir -- "$scratch/$edition"; fi
        if [ -f "$scratch/$edition.png" ]; then rm -- "$scratch/$edition.png"; fi
    done
    if [ -f "$scratch/report.json" ]; then rm -- "$scratch/report.json"; fi
    rmdir -- "$scratch"
}
trap cleanup EXIT

report="$scratch/report.json"
field() {
    plutil -extract "$1" raw -o - "$report"
}

cd "$bundle/Clinic"
test -s service-notes.md
"$tool" proof-compare transport.model repeat-riders.model dominance --type next-step \
    --direction forward --from receive --to assign --via confirm > "$report"
test "$(field baseline.outcome)" = dominated
test "$(field revision.outcome)" = bypass
test "$(field revision.counterexample.relationship_ids.0)" = reuse-details
test "$(field relationship_count_change)" -eq 1
"$tool" view-evidence initial.diagram reuse-details --view-file exception.diagram > "$report"
test "$(field views.0.items.0.status)" = absent
test "$(field views.1.items.0.status)" = visible
test "$(field views.1.items.0.marks.0.from)" = receive
test "$(field views.1.items.0.marks.0.to)" = assign

for edition in initial preferred polished exception; do
    "$tool" draw "$edition.diagram" "$scratch/$edition"
    "$tool" export "$scratch/$edition" "$scratch/$edition.png" --width 640
    sips -g pixelWidth "$scratch/$edition.png" | awk '$1 == "pixelWidth:" && $2 == 640 { found = 1 } END { exit !found }'
    "$tool" assess "$scratch/$edition" --width 640 > "$report"
    test "$(field width_px)" -eq 640
    test "$(field unmeasured_routes)" -eq 0
    if [ "$edition" = exception ]; then
        grep -Fq 'Reuse repeat riders’ pickup details (draft)' "$scratch/$edition/diagram.svg"
    fi
    case "$edition" in
        initial)
            test "$(field findings)" -eq 3
            test "$(field findings.0.kind)" = shared-departure
            test "$(field findings.1.relationship)" = confirmed
            test "$(field findings.1.competing_relationship)" = incomplete
            test "$(field findings.2.relationship)" = incomplete
            test "$(field findings.2.competing_relationship)" = confirmed ;;
        exception)
            test "$(field findings)" -eq 1
            test "$(field findings.0.kind)" = edge-near-node
            test "$(field findings.0.relationship)" = reuse-details
            test "$(field findings.0.node)" = confirm ;;
        *) test "$(field findings)" -eq 0 ;;
    esac
done
"$tool" compare desk-current.diagram desk-proposal.diagram "$scratch/desk" --theme lagoon --font Helvetica \
    --title 'Could the desk skip confirmation for repeat riders?' \
    --note 'How would staff spot a changed pickup point or contact number before assigning the ride?'
"$tool" assess "$scratch/desk" --width 1280 > "$report"
test "$(field measured_route_count)" -eq 9
test "$(field linear_route_count)" -eq 6
test "$(field coverage_complete)" = true
test "$(field findings)" -eq 1
test "$(field findings.0.kind)" = edge-near-node
test "$(field findings.0.relationship)" = after.reuse-details
test "$(field findings.0.node)" = after.confirm
test "$(field findings.0.side)" = top
# The comparison uses a heavier 2.5 pt stroke. The outline is 1 pt.
awk -v gap="$(field findings.0.gap_pt)" 'BEGIN { exit (gap != 6.25) }'
test "$(field findings.0.trial_clearance_pt)" -eq 20
"$tool" assess "$scratch/desk" --width 640 > "$report"
test "$(field caption_count)" -eq 7
test "$(field findings)" -eq 8
test "$(field findings.7.kind)" = edge-near-node
for i in 0 1 2 3 4 5 6; do
    test "$(field "findings.$i.kind")" = small-caption-bounds
done
echo RXDIAGRAM_ALPHA_CLINIC_OK
