#!/bin/sh
# Compare the measured gaps with independent box geometry and the Clinic view.
set -eu
bundle=$(cd "$1" && pwd -P)
tool=$bundle/bin/crexx-diagram
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-clearance.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
cd "$work"
export HOME="$work"
"$tool" init Case --example Clinic
cd Case
field() { plutil -extract "$2" raw -o - "$1"; }
draw() { "$tool" draw "$1.diagram" "$2" --theme lagoon --font Helvetica; }
draw desk-proposal before
"$tool" assess before --width 640 > full.json
"$tool" assess before --compact --width 640 > brief.json
test "$(field full.json findings)" = 1
test "$(field full.json findings.0.kind)" = edge-near-node
test "$(field full.json findings.0.severity)" = warning
test "$(field full.json findings.0.node)" = confirm
test "$(field full.json findings.0.relationship)" = reuse-details
test "$(field full.json parallel_clearances.0.parallel_pt)" = 240
test "$(field full.json parallel_clearances.0.centreline_pt)" = 8
awk -v gap="$(field full.json findings.0.gap_pt)" 'BEGIN { exit (gap != 6.75) }'
test "$(field full.json findings.0.trial_clearance_pt)" = 20
test "$(field brief.json coverage_complete)" = true
test "$(field brief.json findings)" = 1
for key in kind severity relationship node side gap_pt gap_px parallel_px trial_clearance_pt; do
    test "$(field full.json "findings.0.$key")" = "$(field brief.json "findings.0.$key")"
done
grep -q '"suggestion"' full.json
if grep -Eq '"suggestion"|"edge_style_observations"' brief.json; then exit 1; fi
if "$tool" assess before --compact --compact > diagnostic 2>&1; then exit 1; fi

sed '/^show reuse-details /s/$/ clearance=20/' desk-proposal.diagram > wider.diagram
draw wider after
"$tool" inspect after --edge reuse-details > edge.json
test "$(field edge.json clearance_pt)" = 20
test "$(field edge.json nearest_unrelated_node.box_clearance_linf_pt)" = 20
"$tool" assess after --width 640 > report.json
test "$(field report.json findings)" = 0
awk -v gap="$(field report.json parallel_clearances.0.gap_pt)" 'BEGIN { exit (gap != 18.75) }'
test "$(field report.json parallel_clearances.0.parallel_pt)" = 240
test "$(field report.json measured_route_count)" = 5
test "$(field report.json coverage_complete)" = true
same() {
    plutil -extract "$1" xml1 -o a.xml -- before/diagram.json
    plutil -extract "$1" xml1 -o b.xml -- after/diagram.json
    cmp a.xml b.xml
}
same nodes
for i in 0 1 2 3 4; do
    if [ "$(field before/diagram.json "edges.$i.id")" = reuse-details ]; then
        for key in source target source_port target_port stroke label; do same "edges.$i.$key"; done
    else
        same "edges.$i"
    fi
done
sed 's/clearance=20/clearance=512/' wider.diagram > blocked.diagram
if draw blocked bad > diagnostic 2>&1; then exit 1; fi
grep -q 'blocked.diagram:20:' diagnostic
grep -q 'reuse-details.*cannot meet requested clearance' diagnostic
test ! -e bad
sed 's/clearance=20/clearance=7.9/' wider.diagram > invalid.diagram
if "$tool" check invalid.diagram > diagnostic 2>&1; then exit 1; fi
grep -q 'invalid.diagram:20:' diagnostic
grep -qi 'clearance' diagnostic
sed '/^show receive /s/$/ clearance=24/' desk-proposal.diagram > misplaced.diagram
if "$tool" check misplaced.diagram > diagnostic 2>&1; then exit 1; fi
grep -qi 'relationship' diagnostic

# Join two short vertical pieces and a collinear cubic. With a 2 pt edge
# and 1 pt outline a 10.5 pt centreline offset leaves exactly 0.75 em.
# The opposite box precludes a 20 pt clearance trial inside this channel.
cat > gap.json <<'GEOMETRY'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,200,200],
"edge_label_size":12,"nodes":[{"id":"near","x":60.5,"y":50,"width":40,"height":60},
{"id":"limit","x":16,"y":60,"width":10,"height":50}],
"edges":[{"id":"fast","source":"a","target":"b","stroke_width":2,
"path":[["M",50,115],["L",50,95],["C",50,90,50,80,50,75],["L",50,40]]}]}
GEOMETRY
review() { "$tool" assess gap.json --width 400 --compact > report.json; }
review
test "$(field report.json findings)" = 1
test "$(field report.json findings.0.side)" = left
test "$(field report.json findings.0.gap_px)" = 18
test "$(field report.json findings.0.parallel_px)" = 120
test "$(field report.json findings.0.severity)" = review
test "$(field report.json findings.0.blocking_node)" = limit
test "$(field report.json coverage_complete)" = false
test "$(field report.json unmeasured_style_edges.0)" = fast
if grep -q 'trial_clearance_pt' report.json; then exit 1; fi
plutil -replace nodes.0.x -float 66.5 -- gap.json
review
test "$(field report.json findings)" = 0
plutil -replace nodes.0.x -float 58 -- gap.json
plutil -replace nodes.0.height -integer 35 -- gap.json
review
test "$(field report.json findings)" = 0
plutil -replace nodes.0.height -integer 60 -- gap.json
plutil -replace nodes.0.id -string a -- gap.json
review
test "$(field report.json findings)" = 0
plutil -replace nodes.0.id -string near -- gap.json
plutil -insert edges.0.routing_group -string shared -- gap.json
"$tool" assess gap.json --width 400 > report.json
# Clearance cannot be edited independently on a grouped edge. A lone group
# name also cannot stand in for a verified shared stem and bus.
test "$(field report.json parallel_clearances)" = 0
test "$(field report.json findings)" = 1
test "$(field report.json findings.0.kind)" = shared-trunk-structure
test "$(field report.json findings.0.group)" = shared
test "$(field report.json findings.0.status)" = fail
echo RXDIAGRAM_ALPHA_CLEARANCE_OK
