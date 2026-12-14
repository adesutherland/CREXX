#!/bin/bash
# The staged Mac app must see private fonts without a user font installation.
set -euo pipefail
bundle=$(cd "${1:?pass the staged bundle}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram typography.XXXXXXXX")
trap 'if [[ -d "$work" && -O "$work" && ! -L "$work" ]]; then find "$work" -depth -delete; fi' EXIT
export HOME="$work"
cd "$work"
field() { plutil -extract "$2" raw -o - "$1"; }
assets="$bundle/share/crexx-diagram"
grep -q 'Copyright.*IBM Corp' "$assets/fonts/LICENSE.txt"
for family in Sans SansCondensed Serif Mono; do
    for weight in Regular SemiBold; do
        test -s "$assets/fonts/IBMPlex$family-$weight.ttf"
    done
done
"$tool" fonts > fonts.json
test "$(field fonts.json default)" = 'IBM Plex Sans'
test "$(field fonts.json families)" = 14
for family in 'IBM Plex Sans' 'IBM Plex Sans Condensed' 'IBM Plex Serif' 'IBM Plex Mono' \
    Arial Georgia Verdana Tahoma 'Times New Roman' 'Trebuchet MS' 'Courier New'; do
    grep -Fq "\"name\":\"$family\"" fonts.json
done
for index in 0 1 2 3; do
    test "$(field fonts.json families.$index.source)" = bundle
    test "$(field fonts.json families.$index.available)" = true
    test "$(field fonts.json families.$index.name)" = "$(field fonts.json families.$index.resolved)"
done
# Bypass the launcher's host search paths to reproduce a machine without
# Arial. A successful match on a fallback must not count as the chosen face.
engine="$bundle/libexec/crexx-diagram-forged"
if [[ -f "$assets/.rxvm-bundle" ]]; then engine="$bundle/libexec/crexx-diagram-vm"; fi
mkdir private
cp "$assets/fonts/IBMPlexSans-Regular.ttf" private/
echo '<fontconfig><dir prefix="relative">private</dir><cachedir prefix="xdg">fontconfig</cachedir></fontconfig>' > isolated.conf
isolated() { FONTCONFIG_FILE="$work/isolated.conf" PANGOCAIRO_BACKEND=fontconfig "$engine" "$@"; }
isolated fonts > isolated.json
test "$(field isolated.json families.0.available)" = true
test "$(field isolated.json families.4.name)" = Arial
test "$(field isolated.json families.4.available)" = false
if isolated config - - --font Arial > reason 2>&1; then exit 1; fi
grep -q 'unavailable font' reason
cp "$bundle/Referral/wrapping.diagram" wrapped.diagram
"$tool" draw wrapped.diagram automatic --placed
test "$(field automatic/diagram.json drawing.family)" = 'IBM Plex Sans,sans-serif'
test "$(field automatic/diagram.json nodes.0.label_run.faces.0)" = 'IBM Plex Sans'
test "$(field automatic/diagram.json nodes.0.label)" = 'Clinical intake team'
test "$(field automatic/diagram.json nodes.0.width)" = 124
test "$(field automatic/diagram.json nodes.0.label_run.lines.0.text)" = Clinical
test "$(field automatic/diagram.json nodes.0.label_run.lines.1.text)" = 'intake team'
grep -Fq '>Clinical</text>' automatic/diagram.svg
grep -Fq '>intake team</text>' automatic/diagram.svg
"$tool" placed-replay automatic/diagram.placed replay
cmp automatic/diagram.svg replay/diagram.svg
"$tool" export automatic automatic.pdf --format pdf --width 640
LC_ALL=C grep -aq '/BaseFont /[A-Z]*+IBMPlexSans' automatic.pdf
"$tool" export automatic automatic.png --width 640
sips -g pixelWidth automatic.png | grep -q 'pixelWidth: 640$'

# At 140 pt there is room for "Clinical intake". Balance shortens the
# widest line and preserves both words of "intake team" on the last one.
sed 's/width=124/width=140/' wrapped.diagram > balanced.diagram
sed 's/wrap=balanced/wrap=word/' balanced.diagram > word.diagram
for policy in word balanced; do
    "$tool" preflight "$policy.diagram" --font Menlo > "$policy.json"
    test "$(field "$policy.json" label_fit.wrapped.0.line_count)" = 2
    test "$(field "$policy.json" label_fit.failed)" = 0
done
test "$(field word.json label_fit.wrapped.0.text)" = $'Clinical intake\nteam'
test "$(field balanced.json label_fit.wrapped.0.text)" = $'Clinical\nintake team'
sed -e 's/Clinical intake team/Community referral review team/' -e 's/width=124/width=108/' wrapped.diagram > long.diagram
echo 'pin booking x=268 y=30' >> long.diagram
"$tool" draw long.diagram grown --font 'IBM Plex Mono'
test "$(field grown/diagram.json nodes.0.label_run.lines)" = 3
test "$(field grown/diagram.json nodes.0.height)" -gt 44
test "$(field grown/diagram.json nodes.0.x)" = 268
test "$(field grown/diagram.json nodes.0.y)" = 30
sed 's/width=108/width=108 height=22/' long.diagram > short.diagram
"$tool" preflight short.diagram --font 'IBM Plex Mono' > short.json
test "$(field short.json findings.0.kind)" = node-label-overflow
test "$(field short.json findings.0.fit.box_height_pt)" = 22
test "$(field short.json findings.0.node)" = booking
sed 's/Clinical intake team/ImpossiblyLongUnbrokenWord/' wrapped.diagram > token.diagram
"$tool" preflight token.diagram > token.json
test "$(field token.json findings.0.kind)" = node-label-overflow
test "$(field token.json label_fit.wrapped)" = 0

cp "$bundle/Referral/referral.model" .
sed 's/show receive width=136/show receive width=112 label="Clinical intake team" wrap=balanced/' \
    "$bundle/Referral/overview.diagram" > view.diagram
"$tool" draw view.diagram selected
test "$(field selected/diagram.json nodes.2.id)" = receive
test "$(field selected/diagram.json nodes.2.wrapped_label)" = $'Clinical\nintake team'
test "$(field selected/diagram.json nodes.2.pinned)" = true
sed 's/^show ready$/show ready wrap=word/' view.diagram > edge.diagram
if "$tool" check edge.diagram > reason 2>&1; then exit 1; fi
grep -q 'D10_WRAP_CONTEXT' reason
sed 's/wrap=balanced/wrap=bogus/' wrapped.diagram > typo.diagram
if "$tool" check typo.diagram > reason 2>&1; then exit 1; fi
grep -q 'expected none|word|balanced for wrap' reason

mkdir .crexx-diagram
echo '{"version":1,"font":"IBM Plex Sans Condensed"}' > .crexx-diagram/project.json
"$tool" draw wrapped.diagram themed --theme daylight
test "$(field themed/diagram.json drawing.weight)" = 600
test "$(field themed/diagram.json nodes.0.label_run.faces.0)" = 'IBM Plex Sans Condensed'
"$tool" draw wrapped.diagram host --font 'Times New Roman'
test "$(field host/diagram.json nodes.0.label_run.faces.0)" = 'Times New Roman'
sed 's/ width=124//' wrapped.diagram > invalid.diagram
if "$tool" draw invalid.diagram rejected > reason 2>&1; then exit 1; fi
grep -q 'booking needs width' reason
test ! -e rejected
echo RXDIAGRAM_FONTS_OK
