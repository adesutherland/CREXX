#!/bin/sh
# Exercise model-backed views through the relocated Mac alpha entry point.
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR

bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-booking-views.XXXXXXXX")
kinds="screen-flow wireframe requirement-trace coverage-matrix"
versions="initial preferred polished"

drop_file() {
    if [ -f "$1" ]; then rm -- "$1"; fi
}

drop_drawing() {
    for file in diagram.svg diagram.json diagram.projection.json; do
        drop_file "$1/$file"
    done
    if [ -d "$1" ]; then rmdir -- "$1"; fi
    drop_file "$1.png"
}

cleanup() {
    for kind in $kinds; do
        for version in $versions; do drop_drawing "$scratch/$kind-$version"; done
    done
    for name in outside invalid; do drop_drawing "$scratch/$name"; done
    for name in booking.model booking-vocabulary.model outside.diagram invalid.diagram invalid.txt mark.json; do
        drop_file "$scratch/$name"
    done
    rmdir -- "$scratch"
}
trap cleanup EXIT

field() {
    plutil -extract "$2" raw -o - "$1"
}

contains() {
    if ! grep -Fq -- "$2" "$1"; then
        printf 'Missing %s in %s\n' "$2" "$1" >&2
        return 1
    fi
}

for kind in $kinds; do
    "$tool" guide "$kind" | grep -q 'At 640 px'
    for version in $versions; do
        stem="$kind-$version"
        source="$bundle/Booking/views/$stem.diagram"
        "$tool" check "$source"
        "$tool" draw "$source" "$scratch/$stem"
        test "$(field "$scratch/$stem/diagram.projection.json" kind)" = "$kind"
        contains "$scratch/$stem/diagram.svg" 'data-part="canvas"'
        "$tool" export "$scratch/$stem" "$scratch/$stem.png" --width 640
        sips -g pixelWidth "$scratch/$stem.png" | grep -Eq 'pixelWidth: 640$'
    done
    if cmp -s "$scratch/$kind-initial.png" "$scratch/$kind-preferred.png" ||
       cmp -s "$scratch/$kind-preferred.png" "$scratch/$kind-polished.png"; then
        printf 'A %s revision did not change the rendered figure\n' "$kind" >&2
        exit 1
    fi
done

flow="$scratch/screen-flow-polished"
for id in slot-taken choose-again; do
    "$tool" inspect "$flow" --edge "$id" > "$scratch/mark.json"
    if [ "$id" = slot-taken ]; then
        test "$(field "$scratch/mark.json" source.id)" = validate-slot
        test "$(field "$scratch/mark.json" target.id)" = slot-unavailable
    else
        test "$(field "$scratch/mark.json" source.id)" = slot-unavailable
        test "$(field "$scratch/mark.json" target.id)" = choose-slot
    fi
    contains "$flow/diagram.svg" "data-edge-label=\"$id\""
done

wireframe="$scratch/wireframe-polished"
"$tool" inspect "$wireframe" --mark change-slot-button > "$scratch/mark.json"
test "$(field "$scratch/mark.json" owner)" = slot-unavailable
test "$(field "$scratch/mark.json" width)" -gt 0
contains "$wireframe/diagram.svg" 'This time was taken.'
contains "$wireframe/diagram.svg" 'We check availability again'
contains "$wireframe/diagram.svg" 'data-box-id="confirm-button"'

trace="$scratch/requirement-trace-polished"
"$tool" inspect "$trace" --edge offer-retry > "$scratch/mark.json"
test "$(field "$scratch/mark.json" source.id)" = change-slot-button
test "$(field "$scratch/mark.json" target.id)" = ac-retry
"$tool" inspect "$trace" --edge enforce-check > "$scratch/mark.json"
test "$(field "$scratch/mark.json" source.id)" = validate-slot
test "$(field "$scratch/mark.json" target.id)" = ac-check-slot

matrix="$scratch/coverage-matrix-polished"
for id in accept-free reject-taken; do
    "$tool" inspect "$matrix" --mark "$id" > "$scratch/mark.json"
    test "$(field "$scratch/mark.json" owner)" = ac-check-slot
    contains "$matrix/diagram.svg" "data-box-id=\"$id\""
done
"$tool" inspect "$matrix" --mark @status:ac-retry > "$scratch/mark.json"
test "$(field "$scratch/mark.json" owner)" = ac-retry
contains "$matrix/diagram.svg" '>No verification</text>'
contains "$matrix/diagram.svg" '>Offer another slot</text>'

# Omitting every test from the drawing still leaves the complete-model result.
cp "$bundle/Booking/booking.model" "$bundle/Booking/booking-vocabulary.model" "$scratch/"
cat > "$scratch/outside.diagram" <<'EOF'
diagram 2 coverage-matrix
use "booking.model"
show ac-check-slot
show ac-retry
EOF
"$tool" draw "$scratch/outside.diagram" "$scratch/outside"
contains "$scratch/outside/diagram.svg" '>Linked outside</text>'
contains "$scratch/outside/diagram.svg" '>No verification</text>'

cat > "$scratch/invalid.diagram" <<'EOF'
diagram 2 wireframe
use "booking.model"
show slot-unavailable
show change-slot-button
EOF
if "$tool" draw "$scratch/invalid.diagram" "$scratch/invalid" > "$scratch/invalid.txt" 2>&1; then
    printf 'Wireframe drew a control with no selected containment\n' >&2
    exit 1
fi
contains "$scratch/invalid.txt" 'invalid.diagram:4:'
contains "$scratch/invalid.txt" "show the control's screen and contains link"
test ! -e "$scratch/invalid"

printf 'RXDIAGRAM_BOOKING_VIEWS_OK\n'
