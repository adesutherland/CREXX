#!/bin/sh
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH CREXX_RXVM_JIT CREXX_DIAGRAM_FORGED

bundle=$(cd "${1:?pass the diagram bundle}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram guide.XXXXXXXX")
cleanup() {
    for name in catalogue review archimate referral object malformed example schema; do
        if [ -f "$scratch/$name.json" ]; then unlink "$scratch/$name.json"; fi
    done
    if [ -d "$scratch/drawing" ]; then
        for name in diagram.svg diagram.json diagram.projection.json; do
            if [ -f "$scratch/drawing/$name" ]; then unlink "$scratch/drawing/$name"; fi
        done
        rmdir "$scratch/drawing"
    fi
    rmdir "$scratch"
}
trap cleanup EXIT

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}
expect() {
    actual=$(plutil -extract "$1" raw -o - "$data") || fail "Missing $1 in $data"
    [ "$actual" = "$2" ] || fail "$1 expected $2, got $actual"
}
contains() {
    case "$1" in *"$2"*) ;; *) fail "Expected $2 in: $1" ;; esac
}
reject() {
    message=$1
    shift
    if output=$("$tool" "$@" 2>&1); then fail 'Invalid guide or brief request succeeded'; fi
    contains "$output" "$message"
}

"$tool" guide kinds --json > "$scratch/catalogue.json"
data="$scratch/catalogue.json"
expect kinds.object.source_kind object
expect kinds.chart-line.source_kind chart
expect kinds.swimlane.source_kind activity
expect kinds.strategy-swot.template swot
expect kinds.requirement-trace.source_kind requirement-trace
expect kinds.decision-table.template decision-table
expect kinds.data-lineage.source_kind data-lineage
contains "$("$tool" guide kinds)" '`archimate`'
"$tool" guide review archimate --json > "$scratch/review.json"
data="$scratch/review.json"
expect selector archimate
contains "$(plutil -extract composition raw -o - "$data")" 'Pick the named view for the audience'
contains "$(plutil -extract preserve raw -o - "$data")" 'relationship types and directions'
contains "$("$tool" guide review chart-pie)" '## Polish'
reject "Unknown diagram kind 'missing'" guide review missing
"$tool" guide syntax swimlane --version 2 --json > "$scratch/schema.json"
data="$scratch/schema.json"
expect kind activity
expect version 2
"$tool" guide syntax swimlane --version 2 --example > "$scratch/example.json"
grep -q '^diagram 2 activity$' "$scratch/example.json"
"$tool" check "$scratch/example.json"
"$tool" guide syntax model --example > "$scratch/example.json"
grep -q '^model 2 records$' "$scratch/example.json"
"$tool" model "$scratch/example.json" > "$scratch/schema.json"
reject "Unknown diagram kind" guide syntax ../missing --example
"$tool" brief --source "$bundle/Clinic/desk-blueprint.diagram" > "$scratch/schema.json"
expect review_selector service-blueprint
"$tool" brief --source "$bundle/Booking/views/wireframe-preferred.diagram" > "$scratch/schema.json"
expect review_selector wireframe
expect audience 'Library service designers'
"$tool" guide review wireframe --json > "$scratch/schema.json"
expect selector wireframe

archimate="$bundle/Palette/Planning/archimate-library.diagram"
"$tool" brief --source "$archimate" --view application-support > "$scratch/archimate.json"
data="$scratch/archimate.json"
expect selected_view application-support
expect reading_questions 3
expect reading_questions.0 'Which service does the checkout process realize?'
expect reading_questions.1 'Which service supports both checkout and the circulation application?'
expect source_evidence.0.line 10
expect review_command 'crexx-diagram guide review archimate'
reject "unknown ArchiMate view 'missing'" brief --source "$archimate" --view missing

"$tool" brief --source "$bundle/Referral/first.diagram" --audience 'Clinic trainees' > "$scratch/referral.json"
data="$scratch/referral.json"
expect purpose 'Show where the clinic sends a referral.'
expect audience 'Clinic trainees'
expect reading_questions.0 'Who receives the referral?'
expect source_evidence.1.line 3

object="$bundle/Palette/UML/object.objects"
"$tool" draw "$object" "$scratch/drawing"
"$tool" brief --source "$object" --geometry "$scratch/drawing/diagram.json" --purpose 'Trace one loan.' > "$scratch/object.json"
data="$scratch/object.json"
expect purpose 'Trace one loan.'
expect model.owners.loan 'loan42 : Loan'
expect model.relations.0.id member-loan
expect model.relations.0.from reader
expect model.relations.0.to loan
reject 'requested kind disagrees' brief --source "$object" --kind class

printf '%s\n' '{"version":1,"units":"pt","nodes":[{"id":"start"}],"edges":[{"id":"route","source":"start","target":"missing"}]}' > "$scratch/malformed.json"
reject "missing owner of relation 'route'" brief --geometry "$scratch/malformed.json"
printf '%s\n' '{"version":1,"units":"pt","nodes":[{"id":"a"},{"id":"b"}],"edges":[{"id":"loop","source":"a","target":"b"},{"id":"loop","source":"b","target":"a"}]}' > "$scratch/malformed.json"
reject "duplicate relation ID 'loop'" brief --geometry "$scratch/malformed.json"
printf '%s\n' 'RXDIAGRAM_ALPHA_GUIDE_OK'
