#!/bin/sh
# Read only the relocated public CLI and its bundled examples.
set -eu
bundle=$(cd "${1:?bundle required}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-assurance.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
export HOME="$work"
cd "$work"
field() { plutil -extract "$2" raw -o - "$1"; }
row() { grep -Fq "\"rule\":\"$2\",\"target\":\"$3\",\"status\":\"$4\"" "$1"; }
"$tool" rules --json > rules
"$tool" guide hazards > guide
"$tool" capabilities --json > manifest
test "$(field manifest assessment.assuranceSchema)" = "$(field rules schema)"
for code in H01 H02 H03 H04 H05 H06 H07 H08 H09 H10; do
    grep -Fq "\"hazard\":\"$code\"" rules
    grep -Fq "$code" guide
done
if "$tool" rules --bad > rejected 2>&1; then exit 1; fi
"$tool" draw "$bundle/Shop/checkout-paths-revised.diagram" revised
"$tool" assess revised --compact > base
row base H03.association dispatch excluded
row base H04.contacts drawing excluded
"$tool" coverage revised --width 640 > full
"$tool" coverage revised --width 640 --compact > brief
for data in full brief; do
    test "$(field "$data" assurance.scope)" = coverage
    test "$(field "$data" assurance.counts.not-implemented)" = 0
    test "$(field "$data" assurance.measured)" = "$(field "$data" assurance.required)"
    row "$data" H01.meaning model excluded
    row "$data" H04.path dispatch pass
    row "$data" H09.edits trial excluded
    row "$data" H10.reading reader excluded
    plutil -extract assurance xml1 -o "$data.xml" "$data"
done
cmp full.xml brief.xml
"$tool" draw "$bundle/share/crexx-diagram/examples/uml/sequence.sequence" calls
"$tool" coverage calls --compact > seq
row seq H04.path lifeline-desk inapplicable
row seq H04.path record pass
row seq H03.association record pass
test "$(field seq scan.routes)" = 6
test "$(field seq composition.status)" = protected
test "$(field seq aesthetics.unmeasured_marks)" = 0
cp calls/diagram.json missing.json
"$tool" coverage missing.json --compact > absent
row absent H03.association record unmeasured
test "$(field absent coverage_complete)" = false
test "$(field absent assurance.measured)" -lt "$(field absent assurance.required)"
cat > empty.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,240,160],"nodes":[],"edges":[]}
JSON
"$tool" coverage empty.json --compact > blank
row blank H02.ownership scene unmeasured
row blank H04.contacts drawing inapplicable
test "$(field blank coverage_complete)" = false
# Intrinsic Oklab distance between black and white is one. Three peers
# produce a strict majority. Removing one peer leaves no majority.
cat > swatches.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,320,100],"edges":[],"nodes":[
{"id":"left","x":0,"y":10,"width":80,"height":40,"drawing":{"fill":"#000000","stroke":"none"}},
{"id":"middle","x":100,"y":10,"width":80,"height":40,"drawing":{"fill":"#000000","stroke":"none"}},
{"id":"right","x":200,"y":10,"width":80,"height":40,"drawing":{"fill":"#ffffff","stroke":"none"}}]}
JSON
"$tool" assess swatches.json --aesthetics > swatches
test "$(field swatches aesthetics.paint_peers.distinct_fills)" = 2
test "$(field swatches aesthetics.paint_peers.deviations.0.id)" = right
row swatches H07.peers drawing finding
awk -v d="$(field swatches aesthetics.paint_peers.nearest.0.delta_e_ok)" 'BEGIN{exit (d<0.99999 || d>1.00001)}'
plutil -remove nodes.0 -- swatches.json
"$tool" assess swatches.json --aesthetics --compact > tied
test "$(field tied aesthetics.paint_peers.deviations)" = 0
row tied H07.peers drawing pass
plutil -insert nodes.0.marks -json '[{"id":"foreign","kind":"unknown"}]' -- swatches.json
"$tool" coverage swatches.json --compact > unsupported
row unsupported H07.style foreign not-implemented
test "$(field unsupported coverage_complete)" = false
echo RXDIAGRAM_ASSURANCE_OK
