#!/bin/sh
# Review drawings from the offline alpha against independently expected routes.
set -eu
bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd)
tool="$bundle/bin/crexx-diagram"
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-alpha-assess.XXXXXX")
cleanup() {
    for name in original revised rounded; do
        for file in diagram.svg diagram.json diagram.projection.json; do
            if [ -f "$scratch/$name/$file" ]; then rm -- "$scratch/$name/$file"; fi
        done
        if [ -d "$scratch/$name" ]; then rmdir -- "$scratch/$name"; fi
    done
    for name in checkout-paths.model shop.model rounded.diagram review.json original.json preview.png invalid.json contact.json; do
        if [ -f "$scratch/$name" ]; then rm -- "$scratch/$name"; fi
    done
    rmdir -- "$scratch"
}
trap cleanup EXIT

report="$scratch/review.json"
field() {
    plutil -extract "$1" raw -o - "$report"
}
count_kind() {
    index=0
    count=0
    total=$(field findings)
    while [ "$index" -lt "$total" ]; do
        if [ "$(field "findings.$index.kind")" = "$1" ]; then count=$((count + 1)); fi
        index=$((index + 1))
    done
    printf '%s\n' "$count"
}

cd "$bundle/Shop"
"$tool" draw checkout-paths.diagram "$scratch/original"
"$tool" assess "$scratch/original" > "$report"
test "$(field width_px)" -eq 640
test "$(field linear_route_count)" -eq 3
test "$(field caption_count)" -eq 3
test "$(field unmeasured_routes)" -eq 0
test "$(field findings)" -eq 3
test "$(field findings.0.kind)" = shared-departure
test "$(field findings.0.source)" = handler
# The east port is at x=128 pt. The shorter first segment ends at x=182.5 pt.
# The 634 pt viewBox scales that shared run to just over 55 px.
awk -v measured="$(field findings.0.shared_length_px)" 'BEGIN { expected = 54.5 * 640 / 634; exit !(measured > expected - .01 && measured < expected + .01) }'
test "$(field findings.1.kind)" = caption-crosses-branch
test "$(field findings.1.relationship)" = dispatch
test "$(field findings.1.target)" = publisher
test "$(field findings.1.competing_relationship)" = price
test "$(field findings.1.competing_target)" = money
test "$(field findings.2.kind)" = caption-crosses-branch
test "$(field findings.2.relationship)" = price
test "$(field findings.2.target)" = money
test "$(field findings.2.competing_relationship)" = dispatch
test "$(field findings.2.competing_target)" = publisher
cp "$report" "$scratch/original.json"
"$tool" assess "$scratch/original/diagram.json" --width 640 > "$report"
cmp "$scratch/original.json" "$report"

"$tool" assess "$scratch/original" --width 320 > "$report"
test "$(field width_px)" -eq 320
test "$(count_kind small-caption-bounds)" -eq 3
test "$(count_kind caption-crosses-branch)" -eq 2
awk -v height="$(field findings.0.caption_bounds_px.3)" 'BEGIN { expected = 19 * 320 / 634; exit !(height > expected - .01 && height < expected + .01) }'

"$tool" draw checkout-paths-revised.diagram "$scratch/revised"
"$tool" assess "$scratch/revised" --width 640 > "$report"
test "$(field width_px)" -eq 640
test "$(field linear_route_count)" -eq 3
test "$(field caption_count)" -eq 3
test "$(field findings)" -eq 0
"$tool" export "$scratch/revised" "$scratch/preview.png" --width 640
sips -g pixelWidth "$scratch/preview.png" | awk '$1 == "pixelWidth:" && $2 == 640 { found = 1 } END { exit !found }'

# The cubic bends in the two branch routes are explicitly outside measurement.
cp checkout-paths.model shop.model "$scratch/"
awk 'NR == 2 { print "layout reading style=rounded" } { print }' checkout-paths.diagram > "$scratch/rounded.diagram"
"$tool" draw "$scratch/rounded.diagram" "$scratch/rounded"
"$tool" assess "$scratch/rounded" > "$report"
test "$(field linear_route_count)" -eq 1
test "$(field unmeasured_routes)" -eq 2
test "$(field unmeasured_routes.0)" = dispatch
test "$(field unmeasured_routes.1)" = price
test "$(field findings)" -eq 0

# A diagonal through the caption's interior is a competing route. The
# parallel diagonal through its corner and the unrelated route are clear.
cat > "$scratch/contact.json" <<'GEOMETRY'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,100,100],"nodes":[],"edges":[
{"id":"main","source":"fork","target":"one","path":[["M",2,40],["L",40,40]],"label":"Main","label_bounds":[12,12,9,9]},
{"id":"cross","source":"fork","target":"two","path":[["M",2,30],["L",32,0]]},
{"id":"touch","source":"fork","target":"three","path":[["M",2,40],["L",42,0]]},
{"id":"other","source":"unrelated","target":"four","path":[["M",0,16],["L",40,16]]}]}
GEOMETRY
"$tool" assess "$scratch/contact.json" --width 1000 > "$report"
test "$(field findings)" -eq 1
test "$(field findings.0.kind)" = caption-crosses-branch
test "$(field findings.0.relationship)" = main
test "$(field findings.0.competing_relationship)" = cross

plutil -replace edges.0.label_bounds -json '[-1,12,9,9]' -- "$scratch/contact.json"
"$tool" assess "$scratch/contact.json" --width 1000 > "$report"
test "$(field findings)" -eq 1
test "$(field findings.0.kind)" = caption-outside-frame
test "$(field findings.0.caption_bounds_px.0)" -eq -10

if "$tool" assess "$scratch/revised" --width 0 > "$report" 2>&1; then exit 1; fi
printf '%s\n' '{"bounds":[1,2,3,4]}' > "$scratch/invalid.json"
if "$tool" assess "$scratch/invalid.json" > "$report" 2>&1; then exit 1; fi
echo RXDIAGRAM_ALPHA_ASSESS_OK
