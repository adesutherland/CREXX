#!/bin/bash
# Alter paint while retaining the original viewBox, IDs and world geometry.
# Ordinary tests use the real public renderer. A missing capture cannot pass.
set -euo pipefail
bundle=$(cd "$1" && pwd -P)
examples=$(cd "$(dirname "$0")/../examples" && pwd -P)
tool="$bundle/bin/crexx-diagram"
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-ink.XXXXXXXX")
trap 'if [[ -d "$work" && -O "$work" && ! -L "$work" ]]; then find "$work" -depth -delete; fi' EXIT
export HOME="$work"
cd "$work"
field() { plutil -extract "$2" raw -o - "$1"; }
issue() { grep -Fq "\"kind\":\"$2\"" "$1"; }
"$tool" draw "$bundle/Referral/wrapping.diagram" base
"$tool" assess base --width 640 --aesthetics > full.json
test "$(field full.json publication.status)" = measured
test "$(field full.json publication.target)" = png
test "$(field full.json publication.checks.0.count)" = 4
test "$(field full.json publication.checks.1.count)" = 1
test "$(field full.json publication.checks.3.count)" = 2
test "$(field full.json findings)" = 0
test "$(field full.json publication.associations.0.id)" = refers
test "$(field full.json publication.associations.0.status)" = pass
test "$(field full.json publication.associations.0.owner_kind)" = edge
for check in 0 1 2 3; do test "$(field full.json publication.checks.$check.status)" = pass; done
"$tool" assess base --aesthetics --width 200 --compact > narrow.json
issue narrow.json small-arrow-ink
issue narrow.json small-text-ink
test "$(field narrow.json publication.checks.0.status)" = fail
test "$(field narrow.json publication.associations.0.id)" = refers
test "$(field narrow.json publication.associations.0.status)" = pass
if field narrow.json publication.marks >/dev/null 2>&1; then exit 1; fi
cat > profile.json <<'PROFILE'
{"version":1,"id":"booking","notation":"graph","path":["refers"],"thresholds":{"max_crossings":0,"max_shared_stroke_px":0,"min_glyph_height_px":30,"min_arrow_extent_px":4,"min_text_contrast":4.5,"min_graphic_contrast":3}}
PROFILE
"$tool" scan base --profile profile.json --width 640 > scan.json
test "$(field scan.json checks.2.status)" = fail
test "$(field scan.json checks.3.status)" = pass
test "$(field scan.json checks.4.status)" = pass
test "$(field scan.json checks.5.status)" = pass
cp base/diagram.json isolated.json
"$tool" assess isolated.json --aesthetics > alone.json
test "$(field alone.json publication.reason)" = missing-svg
test "$(field alone.json coverage_complete)" = false
test "$(field alone.json publication.associations.0.id)" = refers
test "$(field alone.json publication.associations.0.status)" = unmeasured
test "$(field alone.json publication.associations.0.reason)" = missing-svg

variant() {
    mkdir "$1"
    cp base/diagram.json "$1/"
    sed "$2" base/diagram.svg > "$1/diagram.svg"
    "$tool" assess "$1" --width 640 --aesthetics > "$1.json"
    issue "$1.json" "$3"
}
variant clipped 's@<g id="n0"@<clipPath id="limit"><rect x="268" y="-46" width="64" height="46"/></clipPath><g clip-path="url(#limit)" id="n0"@' clipped-text
if issue clipped.json covered-text; then exit 1; fi
variant covered 's@</svg>@<rect x="281" y="-46" width="100" height="46" fill="#ffffff"/></svg>@' covered-text
if issue covered.json clipped-text; then exit 1; fi
test "$(field covered.json publication.status)" = partial
test "$(field covered.json publication.checks.0.status)" = fail
variant caption-covered 's@</svg>@<rect x="176" y="-39" width="10" height="12" fill="#ffffff"/></svg>@' covered-text
test "$(field caption-covered.json publication.associations.0.status)" = unmeasured
test "$(field caption-covered.json publication.associations.0.reason)" = partial-caption-ink
if issue caption-covered.json caption-association; then exit 1; fi
variant low 's/#0f172a/#e9f3ff/g' low-rendered-contrast
test "$(field low.json publication.checks.2.status)" = fail
variant mismatch 's/IBM Plex Sans/IBM Plex Mono/g' font-mismatch
variant absent 's/IBM Plex Sans/No Such Referral Face/g' font-substitution
variant stale 's/>Clinical</>Changed</' stale-label
test "$(field stale.json coverage_complete)" = false
# Shape a character absent from the only installed test face. The public
# command usually enables system fallback, so isolate the same engine here.
mkdir glyph private
cp "$bundle/share/crexx-diagram/fonts/IBMPlexSans-Regular.ttf" private/
echo '<fontconfig><dir prefix="relative">private</dir><cachedir prefix="xdg">fontconfig</cachedir></fontconfig>' > isolated.conf
engine="$bundle/libexec/crexx-diagram-forged"
if [[ -f "$bundle/share/crexx-diagram/.rxvm-bundle" ]]; then engine="$bundle/libexec/crexx-diagram-vm"; fi
sed 's/>Clinical</>漢</' base/diagram.svg > glyph/diagram.svg
sed 's/Clinical/漢/g' base/diagram.json > glyph/diagram.json
FONTCONFIG_FILE="$work/isolated.conf" PANGOCAIRO_BACKEND=fontconfig \
    "$engine" assess "$work/glyph/diagram.json" 640 0 1 "" > glyph.json
issue glyph.json missing-glyphs
test "$(field glyph.json coverage_complete)" = false
# On the Kubernetes overview the diagonal watch arrow loses a wing. The
# ordinary border contact of the horizontal binding arrow is intentional.
"$tool" draw "$examples/kubernetes/overview.diagram" overview
"$tool" assess overview --width 640 --aesthetics > overview.json
grep -Fq '"kind":"covered-arrow","id":"watch-pods"' overview.json
if grep -Fq '"kind":"covered-arrow","id":"bind-pods"' overview.json; then exit 1; fi
# A wide run can be fully visible outside the box, with no clip or overlay.
sed 's/ wrap=balanced//' "$bundle/Referral/wrapping.diagram" > fixed.diagram
"$tool" draw fixed.diagram unwrapped --font Menlo
"$tool" assess unwrapped --aesthetics > overflow.json
issue overflow.json ink-outside-node
if issue overflow.json clipped-text; then exit 1; fi
"$tool" assess base --aesthetics --width 16384 > limit.json
test "$(field limit.json publication.status)" = unmeasured
test "$(field limit.json coverage_complete)" = false
"$tool" draw "$bundle/Palette/cache-miss.diagram" sequence
"$tool" assess sequence --aesthetics --width 640 > sequence.json
test "$(field sequence.json publication.checks.0.count)" -gt 5
test "$(field sequence.json publication.checks.1.count)" -gt 2
# A self-call has one participant owner and a multi-segment return path.
"$tool" draw "$examples/uml/sequence.sequence" calls
"$tool" assess calls --aesthetics --width 640 --compact > calls.json
test "$(field calls.json publication.associations.3.id)" = record
test "$(field calls.json publication.associations.3.source)" = loans
test "$(field calls.json publication.associations.3.target)" = loans
test "$(field calls.json publication.associations.3.status)" = pass
"$tool" draw "$examples/astronomy-shop/c4-landscape.diagram" landscape
"$tool" assess landscape --aesthetics --width 640 --compact > landscape.json
test "$(field landscape.json publication.associations.1.id)" = exercise
test "$(field landscape.json publication.associations.1.status)" = pass

# Move the transition caption onto the cubic's bow. At 640 px the chord
# clears this ink by more than two glyph heights. The curve meets it.
"$tool" draw "$examples/uml/state-machine.uml" curve
mkdir bow
cp curve/diagram.json bow/
sed '/data-span-id="cancelled"/s/<text x="101.5" y="285.5"/<text x="73" y="308"/' curve/diagram.svg > bow/diagram.svg
"$tool" assess bow --aesthetics --width 640 --compact > bow.json
test "$(field bow.json publication.associations.2.id)" = cancelled
test "$(field bow.json publication.associations.2.status)" = pass
awk -v gap="$(field bow.json publication.associations.2.own_gap_bounds_px.1)" 'BEGIN { exit !(gap >= 0 && gap < 1) }'
# Keep the connector fixed while shifting its caption. The left-hand
# label normally sits just above its use arrow. Moving it down 72 pt puts
# it more than two ink heights away. Moving it right crowds the Loan service box.
"$tool" draw "$bundle/Palette/UML/component.uml" component
"$tool" assess component --aesthetics --width 640 > component.json
if issue component.json caption-association; then exit 1; fi
for which in far near; do
    mkdir "$which"
    cp component/diagram.json "$which/"
    if [[ "$which" == far ]]; then
        sed 's/<text x="251" y="22"/<text x="251" y="94"/' component/diagram.svg > "$which/diagram.svg"
    else
        sed 's/<text x="251" y="22"/<text x="593" y="45"/' component/diagram.svg > "$which/diagram.svg"
    fi
    "$tool" assess "$which" --aesthetics --width 640 > "$which.json"
    issue "$which.json" caption-association
done
grep -Fq '"far-from-own-segment"' far.json
grep -Fq '"near-unrelated-box"' near.json
test "$(field far.json publication.associations.0.id)" = kiosk-lending
test "$(field far.json publication.associations.0.status)" = finding
test "$(field near.json publication.associations.0.nearest_node)" = service

# Two separately attached horizontal routes. Move only the first caption
# beside the lower shaft, leaving the lower caption and both routes intact.
cat > competing.diagram <<'GRAPH'
diagram 2 graph
view lanes purpose="Trace both operations" audience="Engineers" question="Which operation reaches each destination?"
component intake label="Intake"
component ledger label="Ledger"
component stock label="Stock"
component shipping label="Shipping"
relationship save from=intake to=ledger from-port=out to-port=in label="Save"
relationship send from=stock to=shipping from-port=dispatch to-port=accept label="Send"
pin intake x=0 y=0
pin ledger x=300 y=0
pin stock x=0 y=150
pin shipping x=300 y=150
port out node=intake side=east
port in node=ledger side=west
port dispatch node=stock side=east
port accept node=shipping side=west
GRAPH
"$tool" draw competing.diagram tracks
"$tool" assess tracks --aesthetics --width 640 --compact > tracks.json
test "$(field tracks.json publication.associations.0.status)" = pass
test "$(field tracks.json publication.associations.1.status)" = pass
mkdir competing
cp tracks/diagram.json competing/
sed '/data-edge-label="save"/s/x="[^"]*" y="[^"]*"/x="146" y="169"/' tracks/diagram.svg > competing/diagram.svg
"$tool" assess competing --aesthetics --width 640 --compact > competing.json
test "$(field competing.json publication.associations.0.id)" = save
test "$(field competing.json publication.associations.0.status)" = finding
test "$(field competing.json publication.associations.0.competing_route)" = send
test "$(field competing.json publication.associations.0.reasons.1)" = near-competing-route
test "$(field competing.json publication.associations.1.status)" = pass
echo RXDIAGRAM_PUBLICATION_OK
