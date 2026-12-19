#!/bin/sh
# Check the offline corpus output of the common command.
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH CREXX_RXVM_JIT CREXX_DIAGRAM_FORGED

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}
expect() {
    actual=$(plutil -extract "$1" raw -o - "$data") || fail "Missing $1 in $data"
    [ "$actual" = "$2" ] || fail "$1 expected $2, got $actual"
}
find_span() {
    count=$(plutil -extract spans raw -o - "$data")
    span=0
    while [ "$span" -lt "$count" ]; do
        if [ "$(plutil -extract "spans.$span.id" raw -o - "$data")" = "$1" ]; then return 0; fi
        span=$((span + 1))
    done
    fail "Missing $1 in $data"
}

if [ "$#" -eq 2 ] && [ "$1" != --verify ]; then
    work=$(mktemp -d "${TMPDIR:-/tmp}/diagram gallery.XXXXXXXX")
    trap 'find "$work" -depth -delete' EXIT
    HOME=$work /bin/sh "$0" "$1" "$2" "$work/gallery"
    exit 0
elif [ "${1-}" = --verify ]; then
    output=${2:?pass an existing corpus gallery}
else
    tool=${1:?pass the unified crexx-diagram command}
    examples=${2:?pass the examples directory}
    output=${3:?pass a fresh gallery output directory}
    "$tool" gallery "$examples" "$output"
    if "$tool" gallery "$examples" "$output" --section uml; then
        fail 'Gallery reused an existing output directory'
    fi

    scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram gallery input.XXXXXXXX")
    cleanup() {
        if [ -f "$scratch/gallery-corpus.json" ]; then unlink "$scratch/gallery-corpus.json"; fi
        rmdir "$scratch"
    }
    trap cleanup EXIT
    cat > "$scratch/gallery-corpus.json" <<'MANIFEST'
[{"section":"uml","id":"escape","source":"../outside.uml","kind":"class","title":"Unsafe source"}]
MANIFEST
    if rejected=$("$tool" gallery "$scratch" "$scratch/rejected" 2>&1); then
        fail 'A traversing manifest path was accepted'
    fi
    case "$rejected" in
        *"invalid section, ID, source or title"*) ;;
        *) fail "$rejected" ;;
    esac
    [ ! -e "$scratch/rejected" ] || fail 'Invalid corpus created an output'
fi

index="$output/index.html"
[ -s "$index" ] || fail 'Gallery did not publish an index'
[ "$(grep -o '<article ' "$index" | wc -l | tr -d ' ')" -eq 51 ] || fail 'Expected 51 maintained drawings'
for section in uml business c4 palette shared; do
    grep -F "<section id=\"$section\">" "$index" >/dev/null || fail "Missing $section"
done
awk '
{ rest = $0
  while (match(rest, /(href|src)="[^"]+"/)) {
    attribute = substr(rest, RSTART, RLENGTH)
    path = substr(attribute, index(attribute, "\"") + 1)
    print substr(path, 1, length(path) - 1)
    rest = substr(rest, RSTART + RLENGTH)
  }
}' "$index" | while IFS= read -r path; do
    case "$path" in /*|*://*|../*|*/../*) fail "Nonlocal link $path" ;; esac
    [ -s "$output/$path" ] || fail "Broken gallery link $path"
done

data="$output/uml/object/brief.json"
expect kind object
expect reading_questions 3
expect source_evidence.0.line 7

data="$output/variants/uml/activity-curved/drawing/diagram.json"
find_span explained
expect "spans.$span.style" curved
expect "spans.$span.source" explain
expect "spans.$span.target" finish
data="$output/variants/uml/state-machine-elbow/drawing/diagram.json"
find_span cancelled
expect "spans.$span.style" elbow
expect "spans.$span.source" awaiting
expect "spans.$span.target" available

grep -F 'Checkout at the same scale' "$index" >/dev/null
for activity in checkout-plain checkout-lanes; do
    data="$output/business/$activity/diagram.json"
    expect spans 7
    find_span cannot-borrow
    expect "spans.$span.source" eligible
    expect "spans.$span.target" explain
    width=$(plutil -extract bounds.2 raw -o - "$data")
    grep -F "src=\"business/$activity/diagram.svg\" style=\"width:${width}px\"" "$index" >/dev/null
done
data="$output/business/archimate-application/diagram.projection.json"
expect selected_view application-support
expect archimate_relationships.eligibility-circulation.source eligibility
expect archimate_relationships.eligibility-circulation.target circulation

data="$output/c4/c4-dynamic/diagram.json"
expect spans 4
expect spans.1.id charge
expect spans.1.source checkout
expect spans.1.target payment
data="$output/c4/c4-dynamic/assessment-640.json"
expect width_px 640
expect publication.target png
for data in "$output"/*/*/assessment-640.json; do
    case "$(plutil -extract publication.status raw -o - "$data")" in
        measured|partial) ;;
        *) fail "Missing paint evidence in $data" ;;
    esac
done
data="$output/c4/c4-dynamic/assessment-640.json"

data="$output/palette/chart-embedded/diagram.json"
expect nodes.1.marks.0.value 72
[ -s "$output/sources/astronomy-shop/charts/pie.diagram" ] || fail 'Missing embedded chart definition'

data="$output/shared/booking-screen-flow/brief.json"
expect reading_questions.0 'Where does a taken slot send the reader?'
[ -s "$output/sources/booking/booking-vocabulary.model" ] || fail 'Missing transitive Booking model'
[ -s "$output/sources/astronomy-shop/shared/shop.model" ] || fail 'Missing transitive Shop model'
printf '%s\n' 'RXDIAGRAM_GALLERY_OK'
