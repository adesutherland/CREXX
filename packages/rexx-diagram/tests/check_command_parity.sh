#!/bin/sh
# Exercise both public entry points in the same workspace. No checkout, user
# preferences, VM override or compiler commands are visible on PATH.
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH CREXX_DIAGRAM_FORGED DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
vm=$(cd "${1:?RXVM bundle required}" && pwd -P)
aot=$(cd "${2:?RXForge bundle required}" && pwd -P)
test -x "$vm/libexec/crexx-diagram-vm"
test -x "$aot/libexec/crexx-diagram-forged"
test ! -e "$aot/libexec/crexx-diagram-vm"
cmp "$vm/bin/crexx-diagram" "$aot/bin/crexx-diagram"
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram parity.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
export HOME="$work/home"
mkdir "$HOME"
cd "$work"
"$vm/bin/crexx-diagram" init Shop --example Shop
"$aot/bin/crexx-diagram" init Shop2 --example Shop
diff -r Shop Shop2
ln -s Shop alias
cd Shop
sed 's/^show emit$/show emit clearence=20/' checkout-paths.diagram > invalid.diagram
for engine in rxvm forge; do
    if [ "$engine" = rxvm ]; then tool=$vm/bin/crexx-diagram; else tool=$aot/bin/crexx-diagram; fi
    mkdir "$engine"
    "$tool" --help > "$engine/help"
    "$tool" capabilities --json > "$engine/manifest"
    "$tool" rules --json > "$engine/rules"
    "$tool" guide hazards > "$engine/hazards"
    "$tool" query checkout-paths.diagram children checkout > "$engine/children"
    test "$(plutil -extract ids raw -o - "$engine/children")" = 3
    grep -q '"publisher"' "$engine/children"
    "$tool" draw ../alias/checkout-paths.diagram "$engine/drawing" --theme lagoon --connectors rounded --placed
    test "$(plutil -extract source raw -o - "$engine/drawing/diagram.placed")" = "$(pwd -P)/checkout-paths.diagram"
    "$tool" placed-replay "$engine/drawing/diagram.placed" "$engine/offline"
    cmp "$engine/drawing/diagram.svg" "$engine/offline/diagram.svg"
    "$tool" guide skill > "$engine/skill"
    "$tool" guide suite > "$engine/strategy"
    grep -Fq 'inspect DRAWING --mark ID' "$engine/strategy"
    if grep -Fq 'Development adds' "$engine/strategy"; then exit 1; fi
    "$tool" guide syntax swimlane --version 2 --example > "$engine/checkout.diagram"
    "$tool" check "$engine/checkout.diagram" > "$engine/valid"
    "$tool" scan "$engine/drawing" --width 640 > "$engine/scan"
    "$tool" inspect "$engine/drawing" --edge emit > "$engine/edge"
    test "$(plutil -extract source.id raw -o - "$engine/edge")" = publisher
    test "$(plutil -extract target.id raw -o - "$engine/edge")" = kafka
    "$tool" assess "$engine/drawing" --width 640 --aesthetics --compact > "$engine/issues"
    "$tool" coverage "$engine/drawing" --width 640 --compact > "$engine/coverage"
    test "$(plutil -extract assurance.scope raw -o - "$engine/coverage")" = coverage
    test "$(plutil -extract measured_route_count raw -o - "$engine/issues")" = 3
    "$tool" export "$engine/drawing" "$engine/checkout.png" --width 640
    sips -g pixelWidth "$engine/checkout.png" | grep -q 'pixelWidth: 640$'
    if "$tool" draw invalid.diagram rejected > "$engine/error" 2>&1; then exit 1; else echo "$?" > "$engine/status"; fi
    grep -q 'invalid.diagram:10:' "$engine/error"
    grep -q clearence "$engine/error"
    grep -q clearance "$engine/error"
    test ! -e rejected
done
diff -r rxvm forge
cmp checkout-paths.diagram ../Shop2/checkout-paths.diagram
cmp shop.model ../Shop2/shop.model
echo RXDIAGRAM_COMMAND_PARITY_OK
