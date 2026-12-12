#!/bin/sh
# Exercise the development CLI with the same Booking views and proofs as the alpha.
set -eu

tool=${1:?pass the development crexx-diagram path}
booking=$(cd "${2:?pass the Booking source directory}" && pwd -P)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram booking development.XXXXXXXX")
scratch=$(cd "$scratch" && pwd -P)
kinds='screen-flow wireframe requirement-trace coverage-matrix'
versions='initial preferred polished'

cleanup() {
    for kind in $kinds; do
        for version in $versions; do
            output="$scratch/$kind-$version"
            if [ ! -d "$output" ]; then continue; fi
            for file in diagram.svg diagram.json diagram.projection.json brief.json \
                inputs/booking.model inputs/booking-vocabulary.model inputs/views/"$kind-$version.diagram"; do
                if [ -f "$output/$file" ]; then unlink "$output/$file"; fi
            done
            rmdir "$output/inputs/views" "$output/inputs" "$output"
        done
    done
    if [ -f "$scratch/invalid.diagram" ]; then unlink "$scratch/invalid.diagram"; fi
    rmdir "$scratch"
}
trap cleanup EXIT

field() {
    /usr/bin/plutil -extract "$2" raw -o - "$1"
}

for kind in $kinds; do
    for version in $versions; do
        stem="$kind-$version"
        source="$booking/views/$stem.diagram"
        output="$scratch/$stem"
        check=$("$tool" check "$source")
        [ "$(printf '%s\n' "$check" | field - syntax)" = valid ]
        draw=$("$tool" draw "$source" "$output" --purpose 'Review a booking view')
        [ "$(printf '%s\n' "$draw" | field - kind)" = "$kind" ]
        [ "$(field "$output/diagram.projection.json" kind)" = "$kind" ]
        [ "$(field "$output/diagram.json" units)" = pt ]
        [ "$(field "$output/brief.json" purpose)" = 'Review a booking view' ]
        grep -Fq 'data-part="canvas"' "$output/diagram.svg"
        cmp -s "$source" "$output/inputs/views/$stem.diagram"
        cmp -s "$booking/booking.model" "$output/inputs/booking.model"
        cmp -s "$booking/booking-vocabulary.model" "$output/inputs/booking-vocabulary.model"
    done
done

# A projection can be syntactically sound while the view fails to show a
# selected control in its screen. Both commands must catch the same error.
cat > "$scratch/invalid.diagram" <<EOF
diagram 2 wireframe
use "$booking/booking.model"
show slot-unavailable
show change-slot-button
EOF
if check=$("$tool" check "$scratch/invalid.diagram" 2>&1); then
    printf '%s\n' 'Invalid wireframe passed check' >&2
    exit 1
fi
if draw=$("$tool" draw "$scratch/invalid.diagram" "$scratch/rejected" 2>&1); then
    printf '%s\n' 'Invalid wireframe published output' >&2
    exit 1
fi
for diagnostic in "$check" "$draw"; do
    printf '%s\n' "$diagnostic" | grep -Fq 'show the control'
done
[ ! -e "$scratch/rejected" ]

report=$("$tool" proof "$booking/booking-broken.model" dominance \
    --type navigates --direction forward --from choose-slot --to save-booking --via validate-slot)
[ "$(printf '%s\n' "$report" | field - counterexample.relationship_ids.1)" = bypass-check ]

report=$("$tool" proof-compare "$booking/booking-broken.model" "$booking/booking-repaired.model" \
    coverage --type verifies --direction reverse --source-type criterion --target-type test-case)
[ "$(printf '%s\n' "$report" | field - baseline.missing_in_model.0)" = ac-retry ]
[ "$(printf '%s\n' "$report" | field - revision.missing_in_model)" = 0 ]

printf '%s\n' 'Development Booking checks passed for all twelve views and two graph questions.'
