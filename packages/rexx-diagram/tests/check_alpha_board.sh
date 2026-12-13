#!/bin/bash
# Check the local Miro app handoff without a board account or network access.
set -euo pipefail
bundle=$(cd -- "${1:?usage: check_alpha_board.sh STAGED_BUNDLE}" && pwd)
checks=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
tool="$bundle/bin/crexx-diagram"
work=$(mktemp -d "${TMPDIR:-/tmp}/crexx-diagram-board.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
export HOME="$work/home"
mkdir -- "$HOME" "$work/source"
cd -- "$work"
cp -- "$bundle/Shop/checkout-paths-revised.diagram" "$bundle/Shop/checkout-paths.model" "$bundle/Shop/shop.model" "$work/source/"
source="$work/source/checkout-paths-revised.diagram"

"$tool" draw "$source" "$work/checkout" --placed
"$tool" miro-export "$work/checkout" "$work/app" >"$work/scene-report.json"
grep -Fq '"nodes":4,"edges":3' "$work/scene-report.json"
grep -Fq '"scene":"scene.json","entrypoint":"index.html"' "$work/scene-report.json"
for asset in index.html panel.html board.mjs app-manifest.yaml scene.json; do
    [ -s "$work/app/$asset" ]
done
scene="$work/app/scene.json"
# Independent source revision from the original relative-path SHA-256 contract.
grep -Fq '"sourceRevision":"3f4bea7b84f580d8e43a431720a7836daf09ea1df9f601e148ed84d8aab6485c"' "$scene"
grep -Fq '"start":{"x":1,"y":0.5},"end":{"x":0,"y":0.5},"shape":"straight"' "$scene"
grep -Fq '"start":{"x":0.5,"y":1},"end":{"x":0.5,"y":0},"shape":"straight"' "$scene"

"$tool" miro-file "$work/checkout" "$work/checkout.vsdx" >"$work/file-report.json"
grep -Fq '"format":"vsdx"' "$work/file-report.json"
grep -Fq '"nodes":4,"edges":3' "$work/file-report.json"
unzip -tq "$work/checkout.vsdx"
unzip -Z1 "$work/checkout.vsdx" >"$work/parts.txt"
[ "$(wc -l <"$work/parts.txt")" -eq 15 ]
grep -Fxq '[Content_Types].xml' "$work/parts.txt"
grep -Fxq 'visio/masters/master1.xml' "$work/parts.txt"
grep -Fxq 'visio/masters/master2.xml' "$work/parts.txt"
if grep -q '^visio/media/' "$work/parts.txt"; then exit 1; fi
unzip -p "$work/checkout.vsdx" visio/pages/page1.xml >"$work/page.xml"
[ "$(grep -o 'Master="1"' "$work/page.xml" | wc -l)" -eq 4 ]
[ "$(grep -o 'Master="2"' "$work/page.xml" | wc -l)" -eq 3 ]
[ "$(grep -o '<Connect ' "$work/page.xml" | wc -l)" -eq 6 ]
grep -Fq 'Name="dispatch"' "$work/page.xml"
grep -Fq 'Passes completed order</Text>' "$work/page.xml"
grep -Fq 'FromSheet="5" FromCell="BeginX" FromPart="9" ToSheet="1" ToCell="Connections.X1"' "$work/page.xml"
grep -Fq 'FromSheet="5" FromCell="EndX" FromPart="12" ToSheet="4" ToCell="Connections.X1"' "$work/page.xml"
grep -Fq 'FromSheet="7" FromCell="BeginX" FromPart="9" ToSheet="1" ToCell="Connections.X2"' "$work/page.xml"
grep -Fq 'FromSheet="7" FromCell="EndX" FromPart="12" ToSheet="3" ToCell="Connections.X1"' "$work/page.xml"
grep -Fq '<Cell N="DirX" V="-1"/>' "$work/page.xml"
grep -Fq '<Cell N="DirY" V="-1"/>' "$work/page.xml"

sed 's/pin publisher x=288 y=0/pin publisher x=288 y=84/' "$source" >"$work/source/bent.diagram"
"$tool" draw "$work/source/bent.diagram" "$work/bent" --placed
"$tool" miro-file "$work/bent" "$work/bent.vsdx"
unzip -p "$work/bent.vsdx" visio/pages/page1.xml >"$work/bent.xml"
grep -Fq '<Cell N="ShapeRouteStyle" V="1"/>' "$work/bent.xml"
grep -Fq '<Row T="LineTo" IX="4">' "$work/bent.xml"

if command -v node >/dev/null; then
    node "$checks/check_miro_board.mjs" "$work/app" >"$work/review.json"
else
    revision=$(sed -n 's/.*"revision":"\([0-9a-f][0-9a-f]*\)".*/\1/p' "$scene")
    printf '%s\n' '{"view":"checkout-paths","revision":"'"$revision"'","sourceRevision":"3f4bea7b84f580d8e43a431720a7836daf09ea1df9f601e148ed84d8aab6485c","changes":[{"op":"move","id":"publisher","dx":36,"dy":0},{"op":"caption","id":"emit","label":"Publishes order event"}],"issues":[]}' >"$work/review.json"
fi

cp -- "$source" "$work/original.diagram"
sed -e 's/label="Publishes event"/label="Publishes order event"/' -e 's/pin publisher x=288 y=0/pin publisher x=324 y=0/' "$source" >"$work/expected.diagram"
"$tool" miro-propose "$source" "$work/checkout/diagram.placed" "$work/review.json" "$work/candidate.diagram" >"$work/proposal.json"
cmp -- "$work/expected.diagram" "$work/candidate.diagram"
cmp -- "$work/original.diagram" "$source"
grep -Fq '+pin publisher x=324 y=0' "$work/proposal.json"
grep -Fq 'Publishes order event' "$work/proposal.json"

sed 's/"issues": *\[\]/"issues":[{"code":"copy","id":"publisher","message":"Found a copy"}]/' "$work/review.json" >"$work/copied-review.json"
if "$tool" miro-propose "$source" "$work/checkout/diagram.placed" "$work/copied-review.json" "$work/invalid.diagram" >"$work/failed" 2>&1; then
    exit 1
fi
grep -Fq 'board review issues' "$work/failed"
[ ! -e "$work/invalid.diagram" ]

echo '// New author comment' >>"$source"
if "$tool" miro-propose "$source" "$work/checkout/diagram.placed" "$work/review.json" "$work/invalid.diagram" >"$work/failed" 2>&1; then
    exit 1
fi
grep -Fq 'source or imported model revision' "$work/failed"
[ ! -e "$work/invalid.diagram" ]
"$tool" miro-export "$work/checkout" "$work/previous"
cmp -- "$scene" "$work/previous/scene.json"
"$tool" draw "$source" "$work/updated" --placed
"$tool" miro-export "$work/updated" "$work/changed"
if grep -Fq '"sourceRevision":"3f4bea7b84f580d8e43a431720a7836daf09ea1df9f601e148ed84d8aab6485c"' "$work/changed/scene.json"; then
    exit 1
fi

sed 's/Order handler/Mismatched handler/' "$work/checkout/diagram.json" >"$work/tampered.json"
cp -- "$work/tampered.json" "$work/checkout/diagram.json"
if "$tool" miro-export "$work/checkout" "$work/rejected" >"$work/failed" 2>&1; then
    exit 1
fi
grep -Fq 'diagram.json differs from diagram.placed' "$work/failed"
[ ! -e "$work/rejected" ]
"$tool" draw "$source" "$work/themed" --theme midnight --placed
if "$tool" miro-export "$work/themed" "$work/rejected" >"$work/failed" 2>&1; then
    exit 1
fi
grep -Fq 'Miro export requires an unthemed plain graph' "$work/failed"
[ ! -e "$work/rejected" ]
[ -z "$(find "$work" -name '.crexx-diagram.*' -print -quit)" ]
printf '%s\n' RXDIAGRAM_ALPHA_BOARD_OK
