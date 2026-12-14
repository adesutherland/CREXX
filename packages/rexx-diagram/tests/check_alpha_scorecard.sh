#!/bin/sh
# Prove score policy and evidence with native-sized independent witnesses.
set -eu
bundle=$(cd "$1" && pwd -P)
tool=$bundle/bin/crexx-diagram
fixtures=
if [ "$#" -gt 1 ]; then fixtures=$(cd "$2" && pwd -P); fi
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-scorecard.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
cd "$work"
export HOME="$work"
field() { plutil -extract "$2" raw -o - "$1"; }
number() {
    awk -v actual="$(field "$1" "$2")" -v wanted="$3" 'BEGIN { exit (actual-wanted < -0.000001 || actual-wanted > 0.000001) }'
}
cat > profile.json <<'JSON'
{"version":1,"id":"static-service","roles":{"box":["api","cache","worker"],"storage":["db"]},"rules":[
{"id":"pin","group":"required","metric":"pin_error","args":["api",10,20],"op":"le","threshold":0.001},
{"id":"containment","group":"required","metric":"parent_matches","args":["worker","crew"],"op":"eq","threshold":1},
{"id":"centre","group":"composition","metric":"centre_x_difference","args":["cache","worker"],"op":"eq","threshold":0},
{"id":"gap","group":"composition","metric":"vertical_gap_error","args":["cache","worker",25],"op":"eq","threshold":0},
{"id":"tracks","group":"traceability","metric":"route_ink_gap","args":["db","cache-db","worker-db",12],"op":"ge","threshold":8},
{"id":"frame","group":"traceability","metric":"frame_ink_gap","args":["db","cache-db","crew",12],"op":"ge","threshold":8},
{"id":"arrivals","group":"traceability","metric":"arrival_distance","args":["db","cache-db","worker-db"],"op":"eq","threshold":40},
{"id":"contrast","group":"palette","metric":"min_label_contrast","args":["*"],"op":"ge","threshold":4.5},
{"id":"variants","group":"palette","metric":"role_paint_variants","args":["box"],"op":"eq","threshold":1},
{"id":"roles","group":"palette","metric":"role_fill_difference","args":["box","storage"],"op":"eq","threshold":1}]}
JSON
cat > diagram.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,300,250],
"containers":[{"id":"crew","x":20,"y":10,"width":100,"height":180}],
"nodes":[
{"id":"api","x":10,"y":20,"width":40,"height":30,"pinned":true,"pin":[10,20]},
{"id":"cache","x":50,"y":30,"width":40,"height":30,"parent":"crew"},
{"id":"worker","x":50,"y":85,"width":40,"height":30,"parent":"crew"},
{"id":"db","x":200,"y":65,"width":40,"height":80,"ports":{"upper":[200,85],"lower":[200,125]}}],
"edges":[{"id":"cache-db","source":"cache","target":"db","target_port":"lower","stroke_width":1.5,
"path":[["M",90,45],["L",130,45],["L",130,125],["L",200,125]]},
{"id":"worker-db","source":"worker","target":"db","target_port":"upper","stroke_width":1.5,
"path":[["M",90,100],["L",140,100],["L",140,85],["L",200,85]]}]}
JSON
cat > diagram.svg <<'SVG'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 300 250">
<g data-id="crew"><rect x="20" y="10" width="100" height="180" fill="#FFFFFF" stroke="#000000"/></g>
<path data-id="cache-db" stroke="#000000" stroke-width="1.5" d="M90 45 L130 45 L130 125 L200 125"/>
<path data-id="worker-db" stroke="#000000" stroke-width="1.5" d="M90 100 L140 100 L140 85 L200 85"/>
<g data-id="api"><rect x="10" y="20" width="40" height="30" fill="#FFFFFF" stroke="#000000"/><text fill="#000000">API</text></g>
<g data-id="cache"><rect x="50" y="30" width="40" height="30" fill="#FFFFFF" stroke="#000000"/><text fill="#000000">Cache</text></g>
<g data-id="worker"><rect x="50" y="85" width="40" height="30" fill="#FFFFFF" stroke="#000000"/><text fill="#000000">Worker</text></g>
<g data-id="db"><rect x="200" y="65" width="40" height="80" fill="#DDFFEE" stroke="#224466"/><text fill="#000000">Database</text></g>
</svg>
SVG
"$tool" scorecard profile.json "$work" > report.json
for key in 'required:2' 'composition:2' 'traceability:3' 'palette:3'; do
    test "$(field report.json "groups.${key%:*}.passed")" = "${key#*:}"
done
test "$(field report.json complexity.nodes)" = 4
test "$(field report.json complexity.max_nesting_depth)" = 1
number report.json rules.4.value 8.5
number report.json rules.4.evidence.limiting_run.interval.0 85
number report.json rules.4.evidence.limiting_run.interval.1 100
number report.json rules.5.value 8.75
test "$(field report.json rules.5.evidence.limiting_run.side)" = east
number report.json rules.6.value 40
test "$(field report.json rules.7.evidence.limiting_node_id)" = db
"$tool" scorecard profile.json diagram.json > repeat.json
cmp report.json repeat.json

cp diagram.json changed.json
plutil -replace nodes.0.pinned -bool NO -- changed.json
sed 's/fill="#000000">Database/fill="#DDFFEE">Database/' diagram.svg > changed.svg
"$tool" scorecard profile.json changed.json > changed-report.json
test "$(field changed-report.json rules.0.status)" = fail
number changed-report.json rules.0.value 0
test "$(field changed-report.json rules.7.status)" = fail
number changed-report.json rules.7.value 1
test "$(field changed-report.json rules.7.evidence.limiting_node_id)" = db
cp diagram.json hidden.json
sed 's/<text fill="#000000">Database/<text opacity = "0" fill="#000000">Database/' diagram.svg > hidden.svg
"$tool" scorecard profile.json hidden.json > hidden-report.json
test "$(field hidden-report.json rules.7.status)" = unmeasured
test "$(field hidden-report.json rules.7.evidence.unavailable_nodes.0)" = db

cp profile.json strict.json
plutil -replace rules.4.threshold -integer 9 -- strict.json
"$tool" scorecard strict.json diagram.json > strict-report.json
test "$(field strict-report.json rules.4.status)" = fail
number strict-report.json rules.4.value 8.5
plutil -replace rules.4.args -json '["db","cache-db","worker-db",500]' -- strict.json
cp diagram.json geometry-only.json
"$tool" scorecard strict.json geometry-only.json > incomplete.json
test "$(field incomplete.json rules.4.status)" = unmeasured
test "$(field incomplete.json rules.4.evidence.qualifying_runs)" = 0
test "$(field incomplete.json groups.palette.unmeasured)" = 3
test "$(field incomplete.json groups.required.passed)" = 2
cp profile.json invalid.json
plutil -replace rules.1.id -string pin -- invalid.json
if "$tool" scorecard invalid.json diagram.json > diagnostic; then exit 1; fi
grep -q 'duplicate rule ID pin' diagnostic

if [ -n "$fixtures" ]; then
    for fixture in compare/spacing-db-compact compare/spacing-db-adaptive authoring/service-daylight authoring/service-midnight; do
        "$tool" scorecard "$fixtures/scorecard/service-profile.json" "$fixtures/$fixture.json" > "${fixture##*/}.json"
    done
    number spacing-db-compact.json rules.5.value 2.5
    number spacing-db-compact.json rules.6.value -0.25
    number spacing-db-adaptive.json rules.5.value 4.5
    number spacing-db-adaptive.json rules.6.value 1.75
    for variant in daylight midnight; do
        file=service-$variant.json
        test "$(field "$file" groups.required.passed)" = 3
        test "$(field "$file" groups.composition.passed)" = 2
        test "$(field "$file" groups.traceability.passed)" = 3
        test "$(field "$file" groups.palette.passed)" = 3
        number "$file" rules.5.value 10.5
        number "$file" rules.6.value 13.75
        number "$file" rules.7.value 24
        number "$file" rules.5.evidence.limiting_run.command_indices.0 3
    done
    number service-daylight.json rules.8.value 11.893811
    number service-midnight.json rules.8.value 8.811648
    cp "$fixtures/scorecard/service-profile.json" service-strict.json
    plutil -replace rules.5.args -json '["db","cache-db","worker-db",25]' -- service-strict.json
    "$tool" scorecard service-strict.json "$fixtures/authoring/service-daylight.json" > service-strict-result.json
    number service-strict-result.json rules.5.value 22.5
    plutil -replace rules.5.args -json '["db","cache-db","worker-db",500]' -- service-strict.json
    "$tool" scorecard service-strict.json "$fixtures/authoring/service-daylight.json" > service-strict-result.json
    test "$(field service-strict-result.json rules.5.status)" = unmeasured
fi
echo RXDIAGRAM_ALPHA_SCORECARD_OK
