#!/bin/bash
# Compare the live graph assessment with a JSON-only reading on the staged Mac.
set -euo pipefail
bundle=$(cd "${1:?pass the staged bundle}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-fit.XXXXXXXX")
trap 'if [[ -d "$work" && -O "$work" && ! -L "$work" ]]; then find "$work" -depth -delete; fi' EXIT
export HOME="$work"
cd "$work"
field() { plutil -extract "$2" raw -o - "$1"; }
sed 's/label="Booking team"/label="Clinical intake team" width=124/' "$bundle/Referral/first.diagram" > fixed.diagram
sed 's/ width=124//' fixed.diagram > automatic.diagram
"$tool" preflight fixed.diagram --font Menlo --width 640 > before.json
test "$(field before.json phase)" = before-svg
test "$(field before.json label_fit.measured)" = 2
test "$(field before.json label_fit.failed)" = 1
test "$(field before.json findings.0.node)" = booking
test "$(field before.json findings.0.kind)" = node-label-overflow
test "$(field before.json findings.0.fit.resolved_faces.0)" = Menlo
test "$(field before.json findings.0.fit.box_width_pt)" = 124
awk -v w="$(field before.json findings.0.fit.required_width_pt)" 'BEGIN { exit !(w > 143 && w < 146) }'
test "$(field before.json findings.0.fit.trial_width_pt)" = 169
awk -v left="$(field before.json findings.0.fit.overflow_pt.left)" \
    -v right="$(field before.json findings.0.fit.overflow_pt.right)" \
    'BEGIN { exit !(left > 10 && left < 10.5 && left == right) }'
if "$tool" preflight "$bundle/Palette/cache-miss.diagram" > rejected 2>&1; then exit 1; fi
grep -q 'preflight requires a graph view' rejected
"$tool" preflight fixed.diagram --font Helvetica > fit.json
test "$(field fit.json label_fit.measured)" = 2
test "$(field fit.json findings)" = 0
"$tool" preflight automatic.diagram --font Menlo > fit.json
test "$(field fit.json label_fit.measured)" = 2
test "$(field fit.json findings)" = 0
test -z "$(find . -name '*.svg' -o -name '*.png')"
"$tool" draw fixed.diagram drawn --font Menlo
cp drawn/diagram.json isolated.json
"$tool" assess isolated.json --width 640 > reopened.json
for key in findings label_fit; do
    plutil -extract "$key" xml1 -o live.xml before.json
    plutil -extract "$key" xml1 -o saved.xml reopened.json
    cmp live.xml saved.xml
done
"$tool" draw automatic.diagram corrected --font Menlo
test "$(field corrected/diagram.json nodes.0.id)" = booking
test "$(field corrected/diagram.json nodes.0.width)" = 169
test "$(field corrected/diagram.json nodes.0.label_run.faces.0)" = Menlo
"$tool" assess corrected --width 640 --compact > report.json
test "$(field report.json findings)" = 0
test "$(field report.json label_fit.measured)" = 2
"$tool" export corrected corrected.png --width 640
sips -g pixelWidth corrected.png | grep -q 'pixelWidth: 640$'
plutil -replace nodes.0.label_run.missing -integer 1 -- isolated.json
"$tool" assess isolated.json --compact > report.json
test "$(field report.json label_fit.unmeasured.0.reason)" = missing-glyphs
test "$(field report.json coverage_complete)" = false
plutil -remove drawing -- isolated.json
"$tool" assess isolated.json --compact > report.json
test "$(field report.json label_fit.unmeasured)" = 2
test "$(field report.json coverage_complete)" = false
echo RXDIAGRAM_PREFLIGHT_OK
