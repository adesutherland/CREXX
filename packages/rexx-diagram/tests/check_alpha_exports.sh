#!/bin/bash
# Verify publication formats through a staged cREXX Diagram command.
set -euo pipefail
bundle=$(cd -- "${1:?usage: check_alpha_exports.sh STAGED_BUNDLE [--browser]}" && pwd)
tool="$bundle/bin/crexx-diagram"
browser=${2-}
case "$browser" in ''|--browser) ;; *) exit 2 ;; esac
checks=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/crexx-diagram-exports.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
export HOME="$work/home"
mkdir -- "$HOME"
cd -- "$work"

"$tool" draw "$bundle/Shop/checkout-paths-revised.diagram" "$work/shop"
"$tool" draw "$bundle/Palette/Charts/pie.diagram" "$work/chart"
for fixture in shop chart; do
    drawing="$work/$fixture"
    cp -- "$drawing/diagram.svg" "$work/$fixture.original.svg"
    cp -- "$drawing/diagram.json" "$work/$fixture.original.json"
    "$tool" export "$drawing" "$work/$fixture.png"
    "$tool" export "$drawing" "$work/$fixture.pdf" --format pdf --width 640
    "$tool" export "$drawing" "$work/$fixture.html" --format canvas --width 640
    cmp -- "$work/$fixture.original.svg" "$drawing/diagram.svg"
    cmp -- "$work/$fixture.original.json" "$drawing/diagram.json"
    file -b "$work/$fixture.png" | grep -q 'PNG image data, 640 x'
    [ "$(dd if="$work/$fixture.pdf" bs=5 count=1 2>/dev/null)" = %PDF- ]
    grep -Fq 'width=\"640px\"' "$work/$fixture.html"
done
grep -Fq 'outcomes:declined' "$work/chart.html"
grep -Fq 'Order handler' "$work/shop.html"

reject() {
    local output=$1 message=$2
    shift 2
    if "$tool" export "$@" >"$work/rejected" 2>&1; then
        printf 'Invalid export succeeded: %s\n' "$*" >&2
        exit 1
    fi
    grep -Fq "$message" "$work/rejected"
    [ ! -e "$output" ] && [ ! -L "$output" ]
}
reject "$work/zero.html" 'positive integer' "$work/shop" "$work/zero.html" --format canvas --width 0
reject "$work/wrong.png" 'needs a .pdf suffix' "$work/shop" "$work/wrong.png" --format pdf
cp -- "$work/shop.html" "$work/original.html"
if "$tool" export "$work/shop" "$work/shop.html" --format canvas >"$work/rejected" 2>&1; then
    exit 1
fi
grep -Fq 'output already exists' "$work/rejected"
cmp -- "$work/original.html" "$work/shop.html"

mkdir -- "$work/invalid"
cp -- "$work/shop/diagram.svg" "$work/invalid/diagram.svg"
sed 's/"bounds":\[/"bounds":[1,/' "$work/shop/diagram.json" >"$work/invalid/diagram.json"
reject "$work/bounds.html" 'geometry bounds' "$work/invalid" "$work/bounds.html" --format canvas
cp -- "$work/shop/diagram.json" "$work/invalid/diagram.json"
sed 's/"bounds":\[[^,]*/"bounds":[-99999/' "$work/shop/diagram.json" >"$work/invalid/diagram.json"
reject "$work/viewbox.html" 'SVG viewBox and geometry bounds differ' "$work/invalid" "$work/viewbox.html" --format canvas
cp -- "$work/shop/diagram.json" "$work/invalid/diagram.json"
sed 's/data-id="handler"/data-id="unmatched"/' "$work/shop/diagram.svg" >"$work/invalid/diagram.svg"
reject "$work/identities.html" 'geometry ID unmatched' "$work/invalid" "$work/identities.html" --format canvas
sed 's|\(<svg [^>]*>\)|\1<script/>|' "$work/shop/diagram.svg" >"$work/invalid/diagram.svg"
reject "$work/active.html" 'unsupported SVG element script' "$work/invalid" "$work/active.html" --format canvas
[ -z "$(find "$work" -name '.crexx-diagram.*' -print -quit)" ]

"$tool" inspect "$work/shop" --edge dispatch --crop "$work/edge.svg" --width 512 >"$work/edge.json"
grep -Fq '"crop_bounds":[-16,-16,464,76]' "$work/edge.json"
grep -Fq '"owners":["handler","publisher"]' "$work/edge.json"
grep -Fq '"path":[["M",128,22],["L",288,22]]' "$work/edge.json"
grep -Fq 'viewBox="-16 -16 464 76" width="512px"' "$work/edge.svg"
grep -Fq '<path d="M128 22 L288 22" fill="none" stroke="#d77e20"' "$work/edge.svg"
grep -Fq '<g opacity="0.22"><path id="e1" data-id="emit"' "$work/edge.svg"

"$tool" inspect "$work/shop/diagram.json" --node handler --crop "$work/node.png" --width 320 >"$work/node.json"
grep -Fq '"crop_bounds":[-16,-16,160,76]' "$work/node.json"
grep -Fq '"selection":{"kind":"node","id":"handler"' "$work/node.json"
file -b "$work/node.png" | grep -q 'PNG image data, 320 x 152,'
cmp -- "$work/shop.original.svg" "$work/shop/diagram.svg"
cmp -- "$work/shop.original.json" "$work/shop/diagram.json"

"$tool" draw "$bundle/Palette/cache-miss.diagram" "$work/sequence"
"$tool" inspect "$work/sequence" --span fill --crop "$work/span.svg" >"$work/span.json"
grep -Fq '"crop_bounds":[123,-16,302,226]' "$work/span.json"
grep -Fq '"selection":{"kind":"span","id":"fill","title":"Save the title"' "$work/span.json"
grep -Fq 'viewBox="123 -16 302 226"' "$work/span.svg"
grep -Fq 'data-span-id="fill"' "$work/span.svg"
if "$tool" inspect "$work/sequence" --span missing --crop "$work/missing.svg" >"$work/rejected" 2>&1; then
    exit 1
fi
grep -Fq 'unknown span ID missing' "$work/rejected"
[ ! -e "$work/missing.svg" ]
[ -z "$(find "$work" -name '.crexx-diagram.*' -print -quit)" ]

if command -v pdfinfo >/dev/null && command -v pdftotext >/dev/null && command -v pdfimages >/dev/null; then
    for fixture in shop chart; do
        pdfinfo "$work/$fixture.pdf" >"$work/pdf-info.txt"
        grep -Eq '^Pages:[[:space:]]+1$' "$work/pdf-info.txt"
        grep -Eq '^Page size:[[:space:]]+480 x [0-9.]+ pts' "$work/pdf-info.txt"
        pdftotext -layout "$work/$fixture.pdf" "$work/$fixture.txt"
        pdfimages -list "$work/$fixture.pdf" >"$work/images.txt"
        [ "$(wc -l <"$work/images.txt")" -eq 2 ]
    done
    grep -Fq 'Order handler' "$work/shop.txt"
    grep -Fq 'Example checkout outcomes' "$work/chart.txt"
    grep -Fq '18.0%' "$work/chart.txt"
fi

if [ "$browser" = --browser ]; then
    pdftoppm -r 96 -singlefile -png "$work/chart.pdf" "$work/chart-raster"
    node - "$work" <<'NODE' | node "$checks/check_exports_browser.cjs"
const fs = require("node:fs");
const work = process.argv[2];
const chart = JSON.parse(fs.readFileSync(work + "/chart/diagram.json"));
const mark = chart.nodes.flatMap(node => node.marks ?? []).find(item => item.id === "outcomes:declined");
const shop = JSON.parse(fs.readFileSync(work + "/shop/diagram.json"));
const node = shop.nodes.find(item => item.id === "handler");
const edge = shop.edges.find(item => item.id === "dispatch");
const segments = edge.points.slice(1).map(([x, y], index) => {
    const [a, b] = edge.points[index];
    return { length: Math.hypot(x - a, y - b), point: [(x + a) / 2, (y + b) / 2] };
});
const { point } = segments.sort((a, b) => b.length - a.length)[0];
console.log(JSON.stringify({ width: 640, views: [
    {
        bounds: chart.bounds, svg: work + "/chart/diagram.svg", canvas: work + "/chart.html",
        heading_pdf_raster: work + "/chart-raster.png", probes: [{ id: mark.id, point: mark.anchor }]
    }, {
        bounds: shop.bounds, svg: work + "/shop/diagram.svg", canvas: work + "/shop.html",
        probes: [{ id: node.id, point: [node.x + node.width / 2, node.y + node.height / 2] }, { id: edge.id, point }]
    }
] }));
NODE
fi
printf '%s\n' RXDIAGRAM_ALPHA_EXPORTS_OK
