#!/bin/sh
# Review drawings from the offline alpha against independently expected routes.
set -eu
bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd)
examples=$(cd "$(dirname "$0")/../examples" && pwd -P)
tool="$bundle/bin/crexx-diagram"
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-alpha-assess.XXXXXX")
cleanup() {
    for name in original revised rounded sequence strategy roadmap; do
        for file in diagram.svg diagram.json diagram.projection.json; do
            if [ -f "$scratch/$name/$file" ]; then unlink "$scratch/$name/$file"; fi
        done
        if [ -d "$scratch/$name" ]; then rmdir -- "$scratch/$name"; fi
    done
    for name in checkout-paths.model shop.model rounded.diagram review.json original.json preview.png invalid.json \
        contact.json curve.json paint.json paint.projection.json spans.json; do
        if [ -f "$scratch/$name" ]; then unlink "$scratch/$name"; fi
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
test "$(field measured_route_count)" -eq 3
test "$(field linear_route_count)" -eq 3
test "$(field route_measurement_complete)" = true
test "$(field caption_count)" -eq 3
test "$(field unmeasured_routes)" -eq 0
test "$(field findings)" -eq 3
test "$(field findings.0.kind)" = shared-departure
test "$(field findings.0.source)" = handler
# The shared run is half the 109 pt rank gap. The viewBox also includes
# automatically sized labels and varies with the resolved font.
view_width=$(plutil -extract bounds.2 raw -o - "$scratch/original/diagram.json")
awk -v measured="$(field findings.0.shared_length_px)" -v w="$view_width" 'BEGIN { expected = 54.5 * 640 / w; exit !(measured > expected - .01 && measured < expected + .01) }'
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
awk -v height="$(field findings.0.caption_bounds_px.3)" -v w="$view_width" 'BEGIN { expected = 19 * 320 / w; exit !(height > expected - .01 && height < expected + .01) }'

"$tool" draw checkout-paths-revised.diagram "$scratch/revised"
"$tool" assess "$scratch/revised" --width 640 > "$report"
test "$(field width_px)" -eq 640
test "$(field linear_route_count)" -eq 3
test "$(field caption_count)" -eq 3
test "$(field findings)" -eq 0
test "$(field coverage_complete)" = true
"$tool" export "$scratch/revised" "$scratch/preview.png" --width 640
sips -g pixelWidth "$scratch/preview.png" | awk '$1 == "pixelWidth:" && $2 == 640 { found = 1 } END { exit !found }'

# The native rounded graph has two cubic routes and one linear route. Its
# accent survives the view projection, themed renderer and installed review.
cp checkout-paths.model shop.model "$scratch/"
awk 'NR == 2 { print "layout reading style=rounded" }
     $0 == "show price" { print "show price style=accent"; next } { print }' \
    checkout-paths.diagram > "$scratch/rounded.diagram"
"$tool" draw "$scratch/rounded.diagram" "$scratch/rounded" --theme daylight
"$tool" assess "$scratch/rounded" > "$report"
test "$(field measured_route_count)" -eq 3
test "$(field linear_route_count)" -eq 1
test "$(field unmeasured_routes)" -eq 0
test "$(field projection_status)" = available
test "$(field style_measurement_complete)" = true
test "$(count_kind edge-style-mismatch)" -eq 0
test "$(count_kind edge-hierarchy-collapsed)" -eq 0
index=0
while [ "$(field "edge_style_observations.$index.relationship")" != price ]; do index=$((index + 1)); done
test "$(field "edge_style_observations.$index.requested_style")" = accent
test "$(field "edge_style_observations.$index.resolved_style")" = accent
test "$(field "edge_style_observations.$index.stroke")" = '#1D4ED8'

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

# A symmetric cubic has its apex at (50,13), while its endpoint chord
# stays on y=40. The two curves share their complete cubic and 20 pt of line.
cat > "$scratch/curve.json" <<'GEOMETRY'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,100,100],"nodes":[],"edges":[
{"id":"main","source":"fork","target":"one","path":[["M",10,50],["L",90,50]],"label":"Main","label_bounds":[45,12,10,7]},
{"id":"curve","source":"fork","target":"two","path":[["M",10,40],["C",10,4,90,4,90,40],["L",90,60]]},
{"id":"same","source":"fork","target":"three","path":[["M",10,40],["C",10,4,90,4,90,40],["L",90,80]]}]}
GEOMETRY
"$tool" assess "$scratch/curve.json" --width 1000 > "$report"
test "$(field measured_route_count)" -eq 3
test "$(field linear_route_count)" -eq 1
test "$(field caption_measurement_complete)" = true
test "$(count_kind caption-crosses-branch)" -eq 2
test "$(field findings.0.competing_relationship)" = curve
test "$(field findings.1.competing_relationship)" = same
test "$(field findings.2.kind)" = shared-departure
# Integrate the speed from the independent derivatives x'=480t(1-t),
# y'=216t-108. The polyline length approximates this value at the delivery scale.
awk -v measured="$(field findings.2.shared_length_px)" 'BEGIN {
    n = 1000
    for (i = 0; i <= n; i++) {
        t = i / n; dx = 480*t*(1-t); dy = 216*t-108
        weight = (i == 0 || i == n) ? 1 : ((i % 2 == 0) ? 2 : 4)
        sum += weight * sqrt(dx*dx + dy*dy)
    }
    expected = 10 * (20 + sum / (3*n))
    exit !(measured > expected - .1 && measured < expected + .1)
}'
plutil -replace edges.0.label_bounds -json '[45,38,10,3]' -- "$scratch/curve.json"
"$tool" assess "$scratch/curve.json" --width 1000 > "$report"
test "$(count_kind caption-crosses-branch)" -eq 0
test "$(field caption_measurement_complete)" = true

plutil -replace edges.0.label_bounds -json '[45,6,10,7]' -- "$scratch/curve.json"
"$tool" assess "$scratch/curve.json" --width 1000 > "$report"
test "$(count_kind caption-crosses-branch)" -eq 0
test "$(field route_measurement_complete)" = true
test "$(field caption_measurement_complete)" = false
test "$(field unresolved_caption_relationships.0)" = main

plutil -replace edges.1.path.1 -json '["Q",50,12,90,40]' -- "$scratch/curve.json"
plutil -replace edges.2.path.1 -json '["C",10,4,90,4,90]' -- "$scratch/curve.json"
"$tool" assess "$scratch/curve.json" --width 1000 > "$report"
test "$(field route_count)" -eq 3
test "$(field measured_route_count)" -eq 1
test "$(field route_measurement_complete)" = false
test "$(field unmeasured_routes)" -eq 2
test "$(field unmeasured_routes.0)" = curve
test "$(field unmeasured_routes.1)" = same
test "$(field unresolved_caption_relationships.0)" = main
test "$(field findings)" -eq 0
test "$(field coverage_complete)" = false

# Distinguish a silently reverted role, a mismatched stroke despite the
# correct role, and a correctly resolved colour with low canvas contrast.
cat > "$scratch/paint.json" <<'GEOMETRY'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,100,100],"nodes":[],
"theme":{"canvas":"#FFFFFF"},"edge_palette":{"default":"#555555","accent":"#1D4ED8","warning":"#92400E","muted":"#AAAAAA"},"edges":[
{"id":"lost","source":"a","target":"b","path":[["M",0,20],["L",20,20]],"style":"default","stroke":"#555555"},
{"id":"wrong","source":"c","target":"d","path":[["M",0,40],["L",20,40]],"style":"warning","stroke":"#1D4ED8"},
{"id":"faint","source":"e","target":"f","path":[["M",0,60],["L",20,60]],"style":"muted","stroke":"#AAAAAA"}]}
GEOMETRY
cat > "$scratch/paint.projection.json" <<'PROJECTION'
{"relationships":[{"id":"lost","fields":{"style":"accent"}},{"id":"wrong","fields":{"style":"warning"}},{"id":"faint","fields":{"style":"muted"}}]}
PROJECTION
"$tool" assess "$scratch/paint.json" > "$report"
test "$(field coverage_complete)" = true
test "$(count_kind edge-style-mismatch)" -eq 2
test "$(field findings.0.relationship)" = lost
test "$(field findings.0.requested_style)" = accent
test "$(field findings.0.resolved_style)" = default
test "$(count_kind edge-hierarchy-collapsed)" -eq 1
test "$(field findings.1.relationship)" = lost
test "$(field findings.2.relationship)" = wrong
test "$(field findings.2.expected_stroke)" = '#92400E'
test "$(count_kind low-edge-contrast)" -eq 1
test "$(field findings.3.relationship)" = faint
awk -v measured="$(field findings.3.contrast_against_canvas)" 'BEGIN { exit !(measured > 2.32 && measured < 2.33) }'
test "$(field contrast_background_assumed)" = false

printf '%s\n' '{"relationships":false}' > "$scratch/paint.projection.json"
"$tool" assess "$scratch/paint.json" > "$report"
test "$(field projection_status)" = invalid
test "$(field style_measurement_complete)" = false
test "$(field unmeasured_style_edges)" -eq 3
test "$(count_kind edge-style-mismatch)" -eq 0
test "$(count_kind low-edge-contrast)" -eq 1
printf '%s\n' '{"kind":"graph","route":"model"}' > "$scratch/paint.projection.json"
"$tool" assess "$scratch/paint.json" > "$report"
test "$(field projection_status)" = invalid

# A sequence has three lifelines and six visible messages, even when
# the lifelines carry activation boxes. The guides are outside route contacts.
"$tool" draw "$bundle/Palette/cache-miss.diagram" "$scratch/sequence"
"$tool" assess "$scratch/sequence" > "$report"
test "$(field projection_status)" = notation
"$tool" scan "$scratch/sequence" > "$report"
test "$(field selected_routes)" -eq 6
index=0
for id in request lookup miss fill cached response; do
    test "$(field "selected_routes.$index")" = "$id"
    index=$((index + 1))
done
test "$(field contact_coverage_complete)" = true
test "$(field crossings)" -eq 0
test "$(field contact_exclusions)" -eq 3
test "$(field contact_exclusions.0.id)" = lifeline-reader
test "$(field contact_exclusions.0.reason)" = guide
plutil -replace declarations.0.line -integer 1 -- "$scratch/sequence/diagram.projection.json"
"$tool" assess "$scratch/sequence" > "$report"
test "$(field projection_status)" = invalid

# A strategy comparison arrow is meaningful even though both endpoints
# belong to the same row and its cells are anchored marks.
"$tool" draw "$examples/business/strategy-comparison.diagram" "$scratch/strategy"
"$tool" assess "$scratch/strategy" > "$report"
test "$(field projection_status)" = notation
"$tool" scan "$scratch/strategy" > "$report"
test "$(field selected_routes)" -eq 3
test "$(field selected_routes.0)" = @change:collection
test "$(field contact_exclusions)" -eq 0
test "$(field contact_coverage_complete)" = true
"$tool" draw "$examples/referral/roadmap.diagram" "$scratch/roadmap"
"$tool" assess "$scratch/roadmap" > "$report"
test "$(field projection_status)" = notation

# Two diagonals cross at (50,50). A guide also crosses there but the
# route-contact report excludes only the guide. The box is unrelated.
cat > "$scratch/spans.json" <<'GEOMETRY'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,100,100],
"nodes":[],"edges":[],"anchored_boxes":[{"id":"activation","owner":"a","x":9,"y":8,"width":2,"height":4}],"spans":[
{"id":"guide","source":"a","target":"a","line":"guide","head":"none","points":[[50,0],[50,100]]},
{"id":"one","source":"a","target":"b","line":"solid","head":"filled","points":[[10,10],[90,90]]},
{"id":"two","source":"c","target":"d","line":"solid","head":"filled","points":[[10,90],[90,10]]}]}
GEOMETRY
"$tool" scan "$scratch/spans.json" --width 1000 > "$report"
test "$(field contact_coverage_complete)" = true
test "$(field crossings)" -eq 1
test "$(field crossings.0.routes.0)" = one
test "$(field crossings.0.routes.1)" = two
test "$(field crossings.0.point_px.0)" -eq 500
test "$(field crossings.0.point_px.1)" -eq 500
"$tool" scan "$scratch/spans.json" --path a b --width 1000 > "$report"
test "$(field selected_routes)" -eq 1
test "$(field selected_routes.0)" = one
test "$(field crossings.0.routes.1)" = two
plutil -remove spans.2.points -- "$scratch/spans.json"
"$tool" scan "$scratch/spans.json" > "$report"
test "$(field unmeasured_routes.0)" = two
test "$(field contact_coverage_complete)" = false
plutil -remove spans.2 -- "$scratch/spans.json"
plutil -remove spans.1 -- "$scratch/spans.json"
"$tool" scan "$scratch/spans.json" > "$report"
test "$(field selected_routes)" -eq 0
test "$(field contact_coverage_complete)" = false
plutil -replace spans -bool YES -- "$scratch/spans.json"
"$tool" scan "$scratch/spans.json" > "$report"
test "$(field span_inventory_complete)" = false
test "$(field contact_coverage_complete)" = false

if "$tool" assess "$scratch/revised" --width 0 > "$report" 2>&1; then exit 1; fi
printf '%s\n' '{"bounds":[1,2,3,4]}' > "$scratch/invalid.json"
if "$tool" assess "$scratch/invalid.json" > "$report" 2>&1; then exit 1; fi
echo RXDIAGRAM_ALPHA_ASSESS_OK
