#!/bin/sh
# Compare fixed point geometry and real drawings through the common launcher.
set -eu
bundle=$(cd "$1" && pwd -P)
examples=$(cd "$(dirname "$0")/../examples" && pwd -P)
tool=$bundle/bin/crexx-diagram
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-aesthetics.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
cd "$work"
export HOME="$work"

field() { plutil -extract "$2" raw -o - "$1"; }
# A retry loop has no common departure. The outward caption straddles its
# own vertical and the return caption straddles that same competing route.
cat > retry.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,200,200],
"nodes":[],"edges":[
{"id":"wait","source":"stock","target":"list","path":[["M",80,30],["L",80,170]],"label":"Wait","label_bounds":[60,55,40,16]},
{"id":"retry","source":"list","target":"stock","path":[["M",120,170],["L",120,30]],"label":"Back","label_bounds":[70,95,40,16]}]}
JSON
"$tool" assess retry.json --width 640 --aesthetics --compact > retry-report.json
grep -Fq '"kind":"loop-caption-on-line","severity":"review","relationship":"wait"' retry-report.json
grep -Fq '"kind":"caption-crosses-route","relationship":"retry","competing_relationship":"wait"' retry-report.json
sed 's/60,55,40/30,55,40/;s/70,95,40/130,95,40/' retry.json > clear.json
"$tool" assess clear.json --width 640 --aesthetics > clear-report.json
if grep -Eq 'loop-caption-on-line|caption-crosses-route' clear-report.json; then exit 1; fi
cat > crowded.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,320,200],
"edge_label_size":12,"typeface":"Helvetica",
"theme":{"canvas":"#FFFFFF","frame_fill":"#FFFFFF","frame_stroke":"#999999","text":"#888888"},
"edge_palette":{"default":"#000000"},
"nodes":[
{"id":"a","label":"One","x":10,"y":20,"width":40,"height":30},
{"id":"b","label":"Two","x":80,"y":20,"width":40,"height":30},
{"id":"c","label":"Three","x":160,"y":23,"width":52,"height":30,"pin_axes":2}],
"edges":[
{"id":"first","source":"a","target":"b","stroke_width":2,"style":"default","stroke":"#000000","path":[["M",20,100],["L",55,100],["L",120,100]]},
{"id":"second","source":"a","target":"c","stroke_width":2,"style":"default","stroke":"#000000","path":[["M",20,103],["L",95,103]]}]}
JSON
cat > crowded.projection.json <<'JSON'
{"relationships":[{"id":"first"},{"id":"second"}]}
JSON
"$tool" assess crowded.json --width 640 > ordinary.json
test "$(field ordinary.json findings)" = 0
"$tool" assess crowded.json --width 640 --aesthetics > full.json
"$tool" assess crowded.json --width 640 --aesthetics --compact > compact.json
"$tool" assess crowded.json --width 640 --aesthetics > repeat.json
cmp full.json repeat.json
test "$(field full.json aesthetics.coverage_complete)" = true
test "$(field full.json aesthetics.glyph_ink_status)" = unmeasured
test "$(field full.json aesthetics.alignment.0.anchor)" = middle
test "$(field full.json aesthetics.alignment.0.coordinate_pt)" = 35
test "$(field full.json aesthetics.spacing.0.gaps_px.0)" = 60
test "$(field full.json aesthetics.spacing.0.gaps_px.1)" = 80
test "$(field full.json aesthetics.box_sizes.0.median_pt)" = 40
test "$(field full.json aesthetics.box_sizes.0.values_pt.2)" = 52
test "$(field full.json aesthetics.typography.0.font_family)" = Helvetica
test "$(field full.json aesthetics.typography.0.font_size_px)" = 26
test "$(field full.json aesthetics.typography.0.font_weight)" = 500
test "$(field full.json findings.0.kind)" = low-text-contrast
awk -v ratio="$(field full.json findings.0.text_contrast)" 'BEGIN { exit (ratio < 3.54 || ratio > 3.55) }'
test "$(field full.json findings.3.kind)" = box-guide-drift
test "$(field full.json findings.3.node)" = c
test "$(field full.json findings.3.offset_px)" = -6
test "$(field full.json findings.3.pinned_axis)" = true
test "$(field full.json findings.4.kind)" = uneven-box-spacing
test "$(field full.json findings.5.kind)" = box-size-outlier
test "$(field full.json findings.5.offset_px)" = 24
test "$(field full.json findings.6.kind)" = crowded-connector-ports
test "$(field full.json findings.6.distance_px)" = 6
test "$(field full.json findings.7.kind)" = close-connector-tracks
test "$(field full.json findings.7.gap_px)" = 2
test "$(field full.json findings.7.parallel_px)" = 150
test "$(field full.json findings.7.segment_start_px.1)" = 200
test "$(field compact.json findings)" = 8
for i in 0 3 4 5 6 7; do
    test "$(field full.json "findings.$i.kind")" = "$(field compact.json "findings.$i.kind")"
done
if grep -Eq '"suggestion"|"typography"' compact.json; then exit 1; fi
if "$tool" assess crowded.json --aesthetics --aesthetics > diagnostic 2>&1; then exit 1; fi

cp crowded.json clear.json
cp crowded.projection.json clear.projection.json
plutil -replace nodes.2.x -integer 150 -- clear.json
plutil -replace nodes.2.y -integer 20 -- clear.json
plutil -replace nodes.2.width -integer 40 -- clear.json
plutil -replace edges.1.path -json '[["M",20,120],["L",95,120]]' -- clear.json
plutil -replace theme.text -string '#000000' -- clear.json
"$tool" assess clear.json --width 640 --aesthetics > report.json
test "$(field report.json findings)" = 0
# Spacing and nominal sizes are known. This handwritten fixture has no
# shaped text, so it cannot establish whether the labels fit.
test "$(field report.json aesthetics.coverage_complete)" = true
test "$(field report.json coverage_complete)" = false
test "$(field report.json label_fit.unmeasured)" = 3
test "$(field report.json label_fit.unmeasured.0.reason)" = missing-label-run
test "$(field report.json aesthetics.spacing.0.spread_px)" = 0
"$tool" assess clear.json --width 160 --aesthetics > narrow.json
test "$(field narrow.json findings.0.kind)" = small-nominal-type
awk -v size="$(field narrow.json findings.0.font_size_px)" 'BEGIN { exit (size != 6.5) }'

cp clear.json incomplete.json
cp clear.projection.json incomplete.projection.json
plutil -replace edges.1.path -json '[["M",20,120],["C",40,160,70,180,95,120]]' -- incomplete.json
plutil -replace theme.text -string 'var(--ink)' -- incomplete.json
"$tool" assess incomplete.json --width 640 --aesthetics > report.json
test "$(field report.json measured_route_count)" = 2
test "$(field report.json coverage_complete)" = false
test "$(field report.json aesthetics.unmeasured_connector_tracks.0)" = second
test "$(field report.json aesthetics.unmeasured_paint.0.id)" = a
test "$(field report.json findings)" = 0

cat > contacts.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,320,200],
"nodes":[],"edges":[
{"id":"main","source":"a","target":"b","path":[["M",10,30],["L",100,30]]},
{"id":"next","source":"b","target":"c","path":[["M",100,30],["L",100,110]]},
{"id":"cross","source":"x","target":"y","path":[["M",50,20],["L",50,70]]},
{"id":"share","source":"p","target":"q","path":[["M",60,30],["L",80,30]]}]}
JSON
cat > reading.json <<'JSON'
{"version":1,"id":"primary","notation":"graph","task":"Follow the primary route.",
"viewport":{"width_px":640,"height_px":400},"path":["main","next"],
"thresholds":{"max_crossings":0,"max_shared_stroke_px":0,"min_glyph_height_px":8,
"min_arrow_extent_px":6,"min_text_contrast":4.5,"min_graphic_contrast":3}}
JSON
"$tool" scan contacts.json --width 640 --near-pt 12 > scan.json
test "$(field scan.json contact_coverage_complete)" = true
test "$(field scan.json crossings)" = 1
test "$(field scan.json crossings.0.point_px.0)" = 100
test "$(field scan.json crossings.0.point_px.1)" = 60
test "$(field scan.json shared_runs)" = 1
test "$(field scan.json shared_runs.0.length_px)" = 40
test "$(field scan.json routes.0.rendered_length_pt)" = 90
"$tool" scan crowded.json --width 640 --near-pt 12 > near.json
test "$(field near.json near_runs.0.centreline_gap_pt)" = 3
test "$(field near.json near_runs.0.parallel_pt)" = 75
"$tool" scan contacts.json --path a c --width 640 > path.json
test "$(field path.json selected_routes)" = 2
test "$(field path.json selected_routes.0)" = main
test "$(field path.json selected_routes.1)" = next
if "$tool" scan contacts.json --path c a --width 640 > diagnostic 2>&1; then exit 1; fi
grep -q 'no directed route' diagnostic
"$tool" assess contacts.json --profile reading.json --width 640 > profiled.json
test "$(field profiled.json scan.profile)" = primary
test "$(field profiled.json scan.checks.0.status)" = fail
test "$(field profiled.json scan.checks.1.status)" = fail
test "$(field profiled.json scan.checks.2.status)" = unmeasured
grep -Fq '"rule":"H04.path","target":"cross","status":"excluded","reason":"outside-profile"' profiled.json
grep -Fq '"rule":"H04.path","target":"main","status":"pass"' profiled.json
plutil -replace path -json '["next","main"]' -- reading.json
if "$tool" scan contacts.json --profile reading.json --width 640 > diagnostic 2>&1; then exit 1; fi
grep -q 'contiguous directed walk' diagnostic
"$tool" scan incomplete.json --width 640 > scan.json
test "$(field scan.json routes.1.status)" = cubic-chords
test "$(field scan.json contact_coverage_complete)" = true
test "$(field scan.json unmeasured_contact_pairs)" = 0
cp incomplete.json possible.json
plutil -replace edges.1.path -json '[["M",20,90],["C",40,160,70,180,95,90]]' -- possible.json
"$tool" scan possible.json --width 640 > scan.json
test "$(field scan.json contact_coverage_complete)" = false
test "$(field scan.json unmeasured_contact_pairs.0.routes.1)" = second
test "$(field scan.json curve_gaps.0.status)" = possible-contact
plutil -replace path -json '["first"]' -- reading.json
"$tool" scan clear.json --profile reading.json --width 640 > profile-clear.json
test "$(field profile-clear.json checks.0.status)" = pass
test "$(field profile-clear.json checks.1.status)" = pass
"$tool" scan possible.json --profile reading.json --width 640 > profile-incomplete.json
test "$(field profile-incomplete.json checks.0.status)" = unmeasured
test "$(field profile-incomplete.json checks.1.status)" = unmeasured

# This cubic has speed 300*(1-2t+2t^2), hence length 200 pt, and a
# maximum y of 75 pt. The horizontal witnesses have separations 7 and 12 pt.
cat > curved.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,320,200],
"nodes":[],"edges":[
{"id":"curve","source":"a","target":"b","path":[["M",0,0],["C",0,100,100,100,100,0]]},
{"id":"near","source":"x","target":"y","path":[["M",0,82],["L",100,82]]},
{"id":"limit","source":"p","target":"q","path":[["M",0,87],["L",100,87]]}]}
JSON
"$tool" scan curved.json --near-pt 12 --width 640 > curved-scan.json
test "$(field curved-scan.json crossings)" = 0
test "$(field curved-scan.json contact_coverage_complete)" = true
awk -v low="$(field curved-scan.json routes.0.arc_length_bounds_pt.0)" \
    -v high="$(field curved-scan.json routes.0.arc_length_bounds_pt.1)" \
    'BEGIN { exit (low > 200 || high < 200 || high - low > 0.1) }'
test "$(field curved-scan.json curve_gaps.0.status)" = near-miss
awk -v low="$(field curved-scan.json curve_gaps.0.distance_bounds_pt.0)" \
    -v high="$(field curved-scan.json curve_gaps.0.distance_bounds_pt.1)" \
    'BEGIN { exit (low > 7 || high < 7 || high - low > 0.4) }'
test "$(field curved-scan.json curve_gaps.1.status)" = threshold-straddled
awk -v low="$(field curved-scan.json curve_gaps.1.distance_bounds_pt.0)" \
    -v high="$(field curved-scan.json curve_gaps.1.distance_bounds_pt.1)" \
    'BEGIN { exit (low > 12 || high < 12 || high - low > 0.4) }'

# The route metrics are still available when exact pair examination would
# need more than the permitted number of segment comparisons.
awk 'BEGIN {
    printf "{\"version\":1,\"units\":\"pt\",\"orientation\":\"x-right-y-down\","
    printf "\"bounds\":[0,0,500,100],\"nodes\":[],\"edges\":["
    for (r=1;r<=2;r++) {
        if (r>1) printf ","
        printf "{\"id\":\"route-%d\",\"source\":\"a\",\"target\":\"b\",\"path\":[[\"M\",0,%d]", r, r
        for (i=1;i<=400;i++) printf ",[\"L\",%d,%d]",i,r+i%2
        printf "]}"
    }
    print "]}"
}' > bounded.json
"$tool" scan bounded.json --width 640 > bounded-report.json
test "$(field bounded-report.json routes)" = 2
test "$(field bounded-report.json contact_budget_exhausted)" = true
test "$(field bounded-report.json contact_coverage_complete)" = false

"$tool" draw "$bundle/Shop/checkout-paths-revised.diagram" shop --theme lagoon --font Helvetica
"$tool" assess shop --width 640 --aesthetics > shop.json
test "$(field shop.json width_px)" = 640
test "$(field shop.json measured_route_count)" = "$(field shop.json route_count)"
grep -q '"role":"connector-caption"' shop.json
test "$(field shop.json aesthetics.typography.0.font_family)" = Helvetica,sans-serif

"$tool" draw "$examples/kubernetes/overview.diagram" kubernetes
"$tool" assess kubernetes --width 640 --aesthetics > kubernetes.json
test "$(field kubernetes.json aesthetics.unmeasured_marks)" = 0
grep -Fq '"id":"submit-deployment","role":"span","fill":"none","stroke":' kubernetes.json
if [ "$(field kubernetes.json aesthetics.alignment)" -eq 0 ]; then exit 1; fi
"$tool" scan kubernetes --width 640 > scan.json
test "$(field scan.json route_count)" = 0
# The nine relationships include three hollow tips drawn as three spans each.
test "$(field scan.json span_count)" = 18
test "$(field scan.json routes.0.id)" = submit-deployment
test "$(field scan.json routes.0.rendered_length_pt)" = 145

"$tool" draw "$bundle/Palette/Planning/gantt.diagram" gantt
"$tool" assess gantt --width 640 --aesthetics > gantt.json
test "$(field gantt.json width_px)" = 640
if [ "$(field gantt.json aesthetics.excluded_layout_marks)" -eq 0 ]; then exit 1; fi
echo RXDIAGRAM_ALPHA_AESTHETICS_OK
