#!/bin/sh
# Check immutable native geometry and hand-calculated trials through assess.
set -eu
bundle=$(cd "${1:?pass a staged diagram bundle}" && pwd -P)
examples=$(cd "$(dirname "$0")/../examples" && pwd -P)
tool=$bundle/bin/crexx-diagram
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-composition.XXXXXXXX")
cleanup() {
    if [ -d "$work" ] && [ ! -L "$work" ]; then
        find "$work" \( -type f -o -type l \) -exec unlink {} \;
        find "$work" -depth -type d -exec rmdir {} \;
    fi
}
trap cleanup EXIT
cd "$work"
export HOME="$work"

field() { plutil -extract "$2" raw -o - "$1"; }
number() {
    measured=$(field "$1" "$2")
    awk -v measured="$measured" -v expected="$3" 'BEGIN {
    delta = measured - expected
    exit (delta > 0.000001 || delta < -0.000001)
}'
}
cat > footprint.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,320,200],
"nodes":[{"id":"a","x":10,"y":10,"width":40,"height":30},
         {"id":"b","x":30,"y":20,"width":40,"height":30}],"edges":[]}
JSON
"$tool" assess footprint.json --width 640 --aesthetics > footprint-report.json
# Two 1200 pt² boxes overlap by 400 pt², centred at (40,30).
number footprint-report.json composition.footprint.box_area_pt2 2000
number footprint-report.json composition.footprint.balance.centroid_pt.0 40
number footprint-report.json composition.footprint.balance.centroid_pt.1 30
number footprint-report.json composition.footprint.box_coverage_fraction_of_canvas 0.03125
number footprint-report.json composition.footprint.box_margins_pt.2 250
number footprint-report.json composition.footprint.canvas.height_px 400

cat > margin.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,320,250],
"nodes":[{"id":"a","x":10,"y":10,"width":60,"height":30},
         {"id":"b","x":10,"y":70,"width":60,"height":30},
         {"id":"c","x":15,"y":130,"width":60,"height":30}],"edges":[]}
JSON
"$tool" assess margin.json --aesthetics --width 640 > margin-report.json
test "$(field margin-report.json composition.edit_trials.0.evidence)" = outer-edge
test "$(field margin-report.json composition.edit_trials.0.anchor)" = left
test "$(field margin-report.json composition.edit_trials.0.reference_nodes.0)" = b
test "$(field margin-report.json composition.edit_trials.0.reference_nodes.1)" = a
number margin-report.json composition.edit_trials.0.candidate_moves_pt.0.dx -5
plutil -insert nodes.2.pin_axes -integer 1 -- margin.json
"$tool" assess margin.json --aesthetics --width 640 > margin-pinned.json
if grep -q outer-edge margin-pinned.json; then exit 1; fi

cat > continuation.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[-60,-20,320,320],
"nodes":[{"id":"north","x":-35,"y":0,"width":70,"height":40},
         {"id":"hub","x":-35,"y":106,"width":70,"height":40,"shape":"interface"},
         {"id":"south","x":-5,"y":215,"width":70,"height":40}],
"edges":[],"spans":[{"id":"submit","source":"north","target":"hub","line":"solid","head":"open"},
                    {"id":"receive","source":"south","target":"hub","line":"solid","head":"open"}]}
JSON
"$tool" assess continuation.json --aesthetics --width 640 > continuation-report.json
test "$(field continuation-report.json composition.edit_trials.0.evidence)" = connected-continuation
test "$(field continuation-report.json composition.edit_trials.0.nodes.0)" = south
number continuation-report.json composition.edit_trials.0.candidate_moves_pt.0.dx -30
plutil -insert nodes.3 -json '{"id":"obstacle","x":-7,"y":64,"width":14,"height":12,"shape":"decision"}' -- continuation.json
"$tool" assess continuation.json --aesthetics --width 640 > continuation-blocked.json
if grep -q connected-continuation continuation-blocked.json; then exit 1; fi

cat > branches.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[-20,0,320,350],
"nodes":[{"id":"service-a","x":0,"y":241,"width":40,"height":56},
         {"id":"api-a","x":0,"y":130,"width":40,"height":56,"shape":"interface"},
         {"id":"service-b","x":180,"y":181,"width":40,"height":57},
         {"id":"api-b","x":180,"y":73,"width":40,"height":56,"shape":"interface"},
         {"id":"client","x":90,"y":130,"width":40,"height":56,"shape":"client"}],
"edges":[],"spans":[
{"id":"provide-a","source":"service-a","target":"api-a","line":"dashed","head":"none"},
{"id":"provide-b","source":"service-b","target":"api-b","line":"dashed","head":"none"},
{"id":"use-a","source":"client","target":"api-a","line":"dashed","head":"open"},
{"id":"use-b","source":"client","target":"api-b","line":"dashed","head":"open"}]}
JSON
"$tool" assess branches.json --aesthetics --width 640 > branches-report.json
test "$(field branches-report.json composition.edit_trials.0.evidence)" = parallel-terminal-branches
test "$(field branches-report.json composition.edit_trials.0.anchor)" = bottom
test "$(field branches-report.json composition.edit_trials.0.nodes.0)" = service-b
test "$(field branches-report.json composition.edit_trials.0.relationships.1)" = provide-b
test "$(field branches-report.json composition.edit_trials.0.candidate_moves_pt.0.id)" = service-b
number branches-report.json composition.edit_trials.0.candidate_moves_pt.0.dy 59
test "$(field branches-report.json composition.edit_trials.0.candidate_moves_pt.1.id)" = api-b
number branches-report.json composition.edit_trials.0.candidate_moves_pt.1.dy 57
number branches-report.json composition.edit_trials.0.deviations.0.deviation_px -118
"$tool" assess branches.json --aesthetics --width 16 > small.json
if grep -q parallel-terminal-branches small.json; then exit 1; fi
cp branches.json pinned.json
plutil -insert nodes.3.pin_axes -integer 2 -- pinned.json
"$tool" assess pinned.json --aesthetics --width 640 > pinned-report.json
if grep -q parallel-terminal-branches pinned-report.json; then exit 1; fi
cp branches.json disconnected.json
plutil -remove spans.3 -- disconnected.json
"$tool" assess disconnected.json --aesthetics --width 640 > disconnected-report.json
if grep -q parallel-terminal-branches disconnected-report.json; then exit 1; fi

cat > guides.json <<'JSON'
{"guides":[{"id":"providers","anchor":"bottom","reference":"service-a","members":["service-b"]},
           {"id":"clients","anchor":"middle","reference":"api-a","members":["client","api-b"]}]}
JSON
"$tool" assess branches.json --guides guides.json --compact --width 640 > guides-report.json
test "$(field guides-report.json composition.polish_guides.0.members.0.status)" = candidate
number guides-report.json composition.polish_guides.0.members.0.deviation_pt -59
number guides-report.json composition.polish_guides.0.members.0.candidate_moves_pt.0.dy 59
test "$(field guides-report.json composition.polish_guides.1.members.0.status)" = aligned
if grep -q '"suggestion"' guides-report.json; then exit 1; fi
"$tool" assess pinned.json --guides guides.json --width 640 > guides-pinned.json
test "$(field guides-pinned.json composition.polish_guides.1.members.1.status)" = pinned
if field guides-pinned.json composition.polish_guides.1.members.1.candidate_moves_pt >/dev/null 2>&1; then exit 1; fi
plutil -replace guides.1.members.1 -string missing -- guides.json
if "$tool" assess branches.json --guides guides.json --width 640 > diagnostic 2>&1; then exit 1; fi
grep -q 'distinct known box' diagnostic

cat > routes.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[-16,0,320,320],
"nodes":[{"id":"a","x":0,"y":60,"width":40,"height":40},
         {"id":"b","x":120,"y":66,"width":40,"height":40},
         {"id":"p","x":0,"y":200,"width":40,"height":40},
         {"id":"q","x":120,"y":200,"width":40,"height":40}],
"edges":[{"id":"step","source":"a","target":"b","source_port":"east","target_port":"west",
          "points":[[40,80],[80,80],[80,86],[120,86]],
          "path":[["M",40,80],["L",80,80],["L",80,86],["L",120,86]]},
         {"id":"detour","source":"p","target":"q","source_port":"east","target_port":"west",
          "points":[[40,220],[60,220],[60,190],[100,190],[100,220],[120,220]],
          "path":[["M",40,220],["L",60,220],["L",60,190],["L",100,190],["L",100,220],["L",120,220]]}]}
JSON
"$tool" assess routes.json --width 640 --aesthetics > routes-report.json
test "$(field routes-report.json composition.routing.trials.0.kind)" = connector-dogleg
number routes-report.json composition.routing.trials.0.offset_px 12
number routes-report.json composition.routing.trials.0.alternative_moves_pt.0.dy 6
number routes-report.json composition.routing.trials.0.alternative_moves_pt.1.dy -6
test "$(field routes-report.json composition.routing.trials.1.kind)" = connector-detour
number routes-report.json composition.routing.trials.1.length_saving_px 120
cp routes.json blocked.json
plutil -insert nodes.4 -json '{"id":"block","x":74,"y":219,"width":10,"height":10}' -- blocked.json
"$tool" assess blocked.json --width 640 --aesthetics > blocked-report.json
if grep -q connector-detour blocked-report.json; then exit 1; fi
cp routes.json partial.json
plutil -remove edges.0.points -- partial.json
"$tool" assess partial.json --width 640 --aesthetics > partial-report.json
test "$(field partial-report.json composition.routing.status)" = incomplete
test "$(field partial-report.json composition.routing.unmeasured.0)" = step

cat > arrivals.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[-16,-16,320,220],
"nodes":[{"id":"client","x":0,"y":0,"width":40,"height":40,"shape":"uml-component"},
         {"id":"endpoint","x":100,"y":50,"width":40,"height":100,"shape":"uml-interface"}],
"edges":[],"spans":[{"id":"call","source":"client","target":"endpoint","line":"dashed","head":"open","label":"«use» data",
                      "points":[[40,20],[100,100]]}]}
JSON
"$tool" assess arrivals.json --width 640 --aesthetics > arrivals-report.json
test "$(field arrivals-report.json composition.routing.trials.0.kind)" = interface-arrival
test "$(field arrivals-report.json composition.routing.trials.0.candidate_side)" = west@20
number arrivals-report.json composition.routing.trials.0.candidate_point_pt.1 70
number arrivals-report.json composition.routing.trials.0.displacement_px 60

cat > corridor.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,320,200],
"nodes":[],"edges":[
{"id":"top","source":"a","target":"b","stroke_width":2,"path":[["M",20,100],["L",110,100]]},
{"id":"mid","source":"c","target":"d","stroke_width":2,"path":[["M",40,104],["L",130,104]]},
{"id":"low","source":"e","target":"f","stroke_width":2,"path":[["M",30,111],["L",100,111]]}]}
JSON
"$tool" assess corridor.json --width 640 --aesthetics > corridor-report.json
test "$(field corridor-report.json composition.routing.corridors.0.relationships.1)" = mid
number corridor-report.json composition.routing.corridors.0.ink_gaps_px.0 4
number corridor-report.json composition.routing.corridors.0.ink_gaps_px.1 10
number corridor-report.json composition.routing.corridors.0.parallel_px 120
grep -q connector-corridor-spacing corridor-report.json
plutil -remove edges.1 -- corridor.json
"$tool" assess corridor.json --width 640 --aesthetics > corridor-pair.json
test "$(field corridor-pair.json composition.routing.corridors)" = 0

# The real examples bind stable source IDs and drawing geometry.
"$tool" draw "$examples/kubernetes/overview.diagram" kube
"$tool" assess kube --width 640 --guides "$examples/kubernetes/polish-guides.json" > kube-report.json
test "$(field kube-report.json composition.footprint.nodes)" = 10
test "$(field kube-report.json composition.polish_guides.0.reference)" = kubernetes-api
number kube-report.json composition.polish_guides.0.members.0.deviation_pt -312
test "$(field kube-report.json composition.polish_guides.0.members.0.status)" = obstructed

"$tool" draw "$bundle/Shop/checkout-paths-revised.diagram" shop
"$tool" assess shop --width 640 --aesthetics > shop-report.json
number shop-report.json composition.footprint.box_area_pt2 23232
test "$(field shop-report.json composition.routing.status)" = observed

cat > service-guide.json <<'JSON'
{"guides":[{"id":"client-api","anchor":"left","reference":"client","members":["api"]}]}
JSON
"$tool" draw "$examples/service.diagram" service
"$tool" assess service --width 640 --guides service-guide.json > service-report.json
test "$(field service-report.json composition.polish_guides.0.members.0.status)" = pinned
number service-report.json composition.polish_guides.0.members.0.deviation_pt 166
number service-report.json composition.footprint.box_area_pt2 32256

"$tool" draw "$bundle/Clinic/desk-proposal.diagram" riders
"$tool" assess riders --width 640 --aesthetics > riders-report.json
test "$(field riders-report.json composition.footprint.nodes)" = 4
test "$(field riders-report.json composition.routing.unmeasured)" = 0
grep -q '"relationship":"reuse-details"' riders-report.json
"$tool" draw "$bundle/Palette/Planning/gantt.diagram" gantt
"$tool" assess gantt --width 640 --aesthetics > gantt-report.json
test "$(field gantt-report.json composition.status)" = protected
test "$(field gantt-report.json composition.edit_trials)" = 0

# Responsibility and workflow order give each activity box two semantic
# coordinates. A guide between two actions in the same lane cannot move one.
cat > checkout-guide.json <<'JSON'
{"guides":[{"id":"desk-actions","anchor":"middle","reference":"scan","members":["explain"]}]}
JSON
"$tool" draw "$examples/business/checkout-lanes.diagram" checkout
"$tool" assess checkout --width 640 --guides checkout-guide.json > checkout-report.json
test "$(field checkout-report.json composition.status)" = protected
test "$(field checkout-report.json composition.edit_trials)" = 0
test "$(field checkout-report.json composition.polish_guides.0.members.0.status)" = protected
cp checkout/diagram.json checkout-retained.json
"$tool" assess checkout-retained.json --width 640 --aesthetics > checkout-retained-report.json
test "$(field checkout-retained-report.json composition.status)" = protected
test "$(field checkout-retained-report.json composition.edit_trials)" = 0
echo RXDIAGRAM_ALPHA_COMPOSITION_OK
