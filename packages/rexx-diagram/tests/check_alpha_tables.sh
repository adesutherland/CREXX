#!/bin/sh
# Check two-condition decisions and stage roles through the bundled CLI.
set -eu
bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd)
tool="$bundle/bin/crexx-diagram"
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-alpha-tables.XXXXXX")
cleanup() {
    for name in pickup-rules desk-blueprint; do
        for file in diagram.svg diagram.json diagram.projection.json; do
            if [ -f "$scratch/$name/$file" ]; then rm -- "$scratch/$name/$file"; fi
        done
        if [ -d "$scratch/$name" ]; then rmdir -- "$scratch/$name"; fi
        if [ -f "$scratch/$name.png" ]; then rm -- "$scratch/$name.png"; fi
    done
    for file in report.json incomplete.diagram invalid-answer.diagram; do
        if [ -f "$scratch/$file" ]; then rm -- "$scratch/$file"; fi
    done
    rmdir -- "$scratch"
}
trap cleanup EXIT

report="$scratch/report.json"
field() {
    plutil -extract "$1" raw -o - "${2:-$report}"
}
reject() {
    if "$tool" check "$1" > "$report" 2>&1; then exit 1; fi
    grep -Fq "$2" "$report"
}

cd "$bundle/Clinic"
"$tool" guide decision-table | grep -q 'four condition pairs'
"$tool" guide service-blueprint | grep -q 'internal work'
for name in pickup-rules desk-blueprint; do
    "$tool" check "$name.diagram"
    "$tool" draw "$name.diagram" "$scratch/$name"
    "$tool" inspect "$scratch/$name" > "$report"
    projection="$scratch/$name/diagram.projection.json"
    case "$name" in
        pickup-rules)
            test "$(field decision_table_rows)" -eq 4
            test "$(field decision_table_rows.1.id)" = number-missing
            test "$(field decision_table_rows.1.action_lines)" -ge 1
            test "$(field columns.1.label "$projection")" = 'Contact number confirmed?'
            test "$(field rows.1.first "$projection")" = Yes
            test "$(field rows.1.second "$projection")" = No
            test "$(field rows.1.action "$projection")" = 'Confirm contact number'
            test "$(field rows.3.action "$projection")" = 'Request both details' ;;
        desk-blueprint)
            test "$(field service_blueprint_rows)" -eq 3
            test "$(field service_blueprint_rows.2.id)" = assign
            test "$(field service_blueprint_rows.2.backstage_lines)" -ge 1
            test "$(field rows.2.frontstage "$projection")" = 'Sends the pickup details'
            test "$(field rows.2.backstage "$projection")" = 'Assigns a ride after the check'
            test "$(field rows.2.requester "$projection")" = 'Receives the pickup details' ;;
    esac
    "$tool" export "$scratch/$name" "$scratch/$name.png" --width 640
    sips -g pixelWidth "$scratch/$name.png" | awk '$1 == "pixelWidth:" && $2 == 640 { found = 1 } END { exit !found }'
done
reject pickup-rules-overlap.diagram "duplicates the condition pair in rule 'ready'"
reject desk-blueprint-gap.diagram "row 'request' is missing backstage"
sed '/^item both-missing /d' pickup-rules.diagram > "$scratch/incomplete.diagram"
reject "$scratch/incomplete.diagram" 'missing the No/No condition pair'
sed 's/slot=first label="Yes"/slot=first label="Maybe"/' pickup-rules.diagram > "$scratch/invalid-answer.diagram"
reject "$scratch/invalid-answer.diagram" "expected Yes or No for decision condition 'first'"
echo RXDIAGRAM_ALPHA_TABLES_OK
