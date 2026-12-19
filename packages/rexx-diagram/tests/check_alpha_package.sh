#!/bin/bash
# Test the signed product and its actual public entry without an administrator
# password. Live installation, receipt handling and Gatekeeper are separate.
set -euo pipefail
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR CREXX_RXVM_JIT
package=${1:?pass the signed product package}
pkgutil --check-signature "$package" | grep 'Developer ID Installer:' >/dev/null
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram product.XXXXXXXX")
trap 'find "$scratch" -depth -delete' EXIT
installer -showChoicesXML -pkg "$package" -target / > "$scratch/choices.plist"
test "$(plutil -extract 0.childItems.0.choiceIdentifier raw -o - "$scratch/choices.plist")" = diagram
test "$(plutil -extract 0.childItems.0.choiceIsSelected raw -o - "$scratch/choices.plist")" = 1
pkgutil --expand-full "$package" "$scratch/install"
cd "$scratch/install"
grep -Fq 'hostArchitectures="arm64"' Distribution
grep -Fq 'os-version min="26.0"' Distribution
grep -Fq 'identifier="org.crexx.diagram"' diagram.pkg/PackageInfo
test ! -d diagram.pkg/Scripts
prefix="$PWD/diagram.pkg/Payload/usr/local"
tool="$prefix/bin/crexx-diagram"
base="$prefix/libexec/crexx-diagram"
bundle="$base/current"
export HOME="$scratch/new account"
mkdir "$HOME"
cd "$HOME"
test "$(readlink "$bundle")" = "$("$tool" --version)"
count=0
while IFS= read -r -d '' binary; do
    if ! file -b "$binary" | grep -q 'Mach-O'; then continue; fi
    codesign --verify --strict -R='anchor apple generic and certificate leaf[field.1.2.840.113635.100.6.1.13] exists' "$binary"
    codesign -dvv "$binary" 2>&1 | grep 'flags=.*(runtime)' >/dev/null
    codesign -dvv "$binary" 2>&1 | grep 'Timestamp=' >/dev/null
    count=$((count + 1))
done < <(find -H "$bundle/lib" "$bundle/libexec" -type f -print0)
test "$count" -gt 2
"$tool" doctor
"$tool" init 'My new project' --example Clinic
cd 'My new project'
test -s .agents/skills/crexx-diagram-alpha/SKILL.md
test -s .agents/skills/crexx-diagram-proofs/SKILL.md
"$tool" draw exception.diagram draft
"$tool" inspect draft --edge reuse-details > route.json
test "$(plutil -extract source.id raw -o - route.json)" = receive
test "$(plutil -extract target.id raw -o - route.json)" = assign
"$tool" assess draft --width 640 > findings.json
"$tool" export draft draft.png --width 640
sips -g pixelWidth draft.png | grep -q 'pixelWidth: 640'
"$tool" check "$bundle/Palette/Charts/pie.diagram"
"$tool" draw "$bundle/Shop/checkout-paths-revised.diagram" shop
test -s shop/diagram.svg
printf 'RXDIAGRAM_ALPHA_PACKAGE_OK (%s signed binaries)\n' "$count"
