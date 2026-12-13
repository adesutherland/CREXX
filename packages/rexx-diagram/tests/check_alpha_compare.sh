#!/bin/sh
# The diagram, not a presentation layer, owns both panels and all arrow IDs.
set -eu
bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd -P)
tool=$bundle/bin/crexx-diagram
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram comparison.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
cd "$work"
export HOME="$work"
"$tool" init Case --example Clinic
cd Case

title='Can a repeat rider skip confirmation?'
note='Check pickup point & number <before> assignment.'
"$tool" compare current.diagram proposal.diagram Pair --title "$title" --theme lagoon --note "$note" --font Helvetica
"$tool" inspect Pair > result.json
"$tool" inspect Pair --edge after.reuse-details > edge.json
"$tool" assess Pair --width 1280 > review.json
"$tool" export Pair pair.png --width 1280
test "$(sips -g pixelWidth pair.png | awk '/pixelWidth:/{print $2}')" = 1280
field() { plutil -extract "$2" raw -o - "$1"; }
test "$(field result.json comparison.title)" = "$title"
test "$(field result.json comparison.note)" = "$note"
test "$(field result.json node_count)" = 8
test "$(field result.json edge_count)" = 9
test "$(field edge.json source.id)" = after.receive
test "$(field edge.json target.id)" = after.assign
test "$(field edge.json change)" = added
test "$(field edge.json style)" = warning
test "$(field review.json measured_route_count)" = 9
test "$(field review.json linear_route_count)" = 3
test "$(field review.json coverage_complete)" = true
test "$(field review.json findings)" = 0
test "$(field Pair/diagram.projection.json panels.before.relationships)" = 4
test "$(field Pair/diagram.projection.json panels.after.relationships)" = 5
test "$(xmllint --xpath "string(//*[local-name()='text' and @data-part='note'])" Pair/diagram.svg)" = "$note"
test "$(xmllint --xpath "count(//*[local-name()='path' and @data-change='added'])" Pair/diagram.svg)" = 1
test "$(xmllint --xpath "string(//*[@data-id='after.reuse-details']/@marker-end)" Pair/diagram.svg)" = 'url(#arrow-warning)'
# Each panel has four nodes in model-ID order. Shared positions differ
# only by the documented horizontal offset. No invisible notify node.
dx=$(field result.json comparison.offset_x)
for i in 0 1 2 3; do
    a=nodes.$i
    b=nodes.$((i + 4))
    f() { field Pair/diagram.json "$1"; }
    test "after.$(f "$a.id" | cut -d. -f2-)" = "$(f "$b.id")"
    test "$(f "$a.y")" = "$(f "$b.y")"
    awk -v x="$(f "$a.x")" -v y="$(f "$b.x")" -v dx="$dx" 'BEGIN { exit (y - x != dx) }'
done
if grep -q '"after.notify"' Pair/diagram.json; then exit 1; fi
# Clearances belong to their own panel. Preserve a decimal request as well
# as its rounded route. Both panels register on the same four node IDs.
sed '/^show reuse-details /s/$/ clearance=22.5/' desk-proposal.diagram > wider.diagram
"$tool" compare desk-current.diagram wider.diagram cleared --theme lagoon --font Helvetica
"$tool" inspect cleared --edge after.reuse-details > cleared.json
awk -v gap="$(field cleared.json clearance_pt)" -v stroke="$(field cleared.json stroke_width_pt)" \
    -v actual="$(field cleared.json nearest_unrelated_node.box_clearance_linf_pt)" \
    'BEGIN { exit (gap != 22.5 || stroke != 2.5 || actual != 22.5) }'
"$tool" assess cleared --width 1280 > reviewed.json
test "$(field reviewed.json findings)" = 0
test "$(field reviewed.json measured_route_count)" = 9
test "$(field reviewed.json linear_route_count)" = 6
awk -v gap="$(field reviewed.json parallel_clearances.0.gap_pt)" 'BEGIN { exit (gap != 20.75) }'
"$tool" compare proposal.diagram current.diagram reverse
"$tool" inspect reverse --edge before.reuse-details > removed.json
test "$(field removed.json change)" = removed
# Move the whole layout ten points down and reconnect one named route.
# Translation is harmless. The relationship is still present on both sides.
sed 's/^next-step confirmed from=confirm /next-step confirmed from=receive /' transport.model > redirected.model
sed -e 's/"transport.model"/"redirected.model"/' -e 's/ y=0$/ y=10/' \
    -e 's/ y=84$/ y=94/' -e 's/ y=175$/ y=185/' current.diagram > redirected.diagram
"$tool" compare current.diagram redirected.diagram changed
test "$(xmllint --xpath "count(//*[local-name()='path' and @data-change='changed'])" changed/diagram.svg)" = 2
"$tool" inspect changed --edge after.confirmed > redirected.json
test "$(field redirected.json source.id)" = after.receive
test "$(field redirected.json change)" = changed
sed 's/width=106/wdith=106/' proposal.diagram > typo.diagram
if "$tool" compare current.diagram typo.diagram bad > diagnostic 2>&1; then exit 1; fi
grep -q 'typo.diagram:5:' diagnostic
grep -q 'wdith' diagnostic
test ! -e bad
long=$(printf '%400s' '' | tr ' ' W)
if "$tool" compare current.diagram proposal.diagram bad --note "$long" > diagnostic 2>&1; then exit 1; fi
grep -q 'shorten the text' diagnostic
test ! -e bad
sed 's/pin confirm x=160/pin confirm x=180/' proposal.diagram > drift.diagram
if "$tool" compare current.diagram drift.diagram bad > diagnostic 2>&1; then exit 1; fi
grep -q 'shared boxes differ' diagnostic
test ! -e bad
if "$tool" compare current.diagram desk-blueprint.diagram bad > diagnostic 2>&1; then exit 1; fi
test ! -e bad
if "$tool" compare current.diagram proposal.diagram Pair > diagnostic 2>&1; then exit 1; fi
test "$(field Pair/diagram.json comparison.title)" = "$title"
echo RXDIAGRAM_ALPHA_COMPARE_OK
