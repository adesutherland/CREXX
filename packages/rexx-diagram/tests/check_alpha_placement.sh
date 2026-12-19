#!/bin/bash
# Revision-bound source edits and offline replay on the public command.
set -euo pipefail
bundle=$(cd "${1:?staged bundle}" && pwd -P)
tool=$bundle/bin/crexx-diagram
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram placement.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
export PATH=/usr/bin:/bin HOME=$work
unset CREXX_PROVIDER_PATH CREXX_DIAGRAM_FORGED
cp -R "$bundle/Shop" "$work/My shop"
cd "$work/My shop"
source=checkout-paths-revised.diagram
placed=before/diagram.placed
cp "$source" original
cp shop.model saved.model
reject() {
    local message=$1
    shift
    if "$tool" "$@" > failure 2>&1; then
        echo "Unexpected success: $*" >&2
        exit 1
    fi
    grep -Fq "$message" failure || { cat failure >&2; exit 1; }
}
"$tool" draw "$source" before --placed
test "$(plutil -extract files raw -o - "$placed")" = 3
test "$(plutil -extract geometry.nodes.3.id raw -o - "$placed")" = publisher
reject 'already pinned' place-edit "$source" "$placed" nudge publisher --dy 36
reject 'invalid or duplicate option' place-edit "$source" "$placed" nudge publisher --dy bad --pin
sed 's/"Order publisher"/"Other node"/g' "$placed" > altered
reject 'replayed geometry differs' place-edit "$source" altered nudge publisher --dy 36 --pin
cmp original "$source"
echo '// a changed dependency' >> shop.model
reject 'stale view or imported model' place-edit "$source" "$placed" nudge publisher --dy 36 --pin
cp saved.model shop.model
cmp original "$source"
"$tool" place-edit "$source" "$placed" nudge publisher --dy 36 --pin > change.diff
sed 's/^pin publisher x=288 y=0$/pin publisher x=288 y=36/' original > expected
cmp expected "$source"
grep -q '^+pin publisher x=288 y=36$' change.diff
reject 'stale view' place-edit "$source" "$placed" nudge publisher --dy 36 --pin
cmp expected "$source"
"$tool" draw "$source" after --placed
test "$(plutil -extract nodes.3.y raw -o - after/diagram.json)" = 36
test "$(plutil -extract nodes.2.y raw -o - after/diagram.json)" = 101
sed 's/^view checkout-paths /view wrong-id /' original > wrong
reject 'keep the graph view identity' view-edit "$source" after/diagram.placed wrong
cmp expected "$source"
"$tool" view-edit "$source" after/diagram.placed original > restore.diff
cmp original "$source"
cmp saved.model shop.model
cmp checkout-paths.model "$bundle/Shop/checkout-paths.model"
cp checkout-paths.diagram free.diagram
"$tool" draw free.diagram free --placed
"$tool" place-edit free.diagram free/diagram.placed adopt publisher --axis x --pin
grep -Eq '^pin publisher x=[0-9.-]+$' free.diagram
sed -e 's/^show publisher /show publisher frame=service /' -e 's/^show handler$/show handler frame=service/' \
    checkout-paths.diagram > grouped.diagram
cat >> grouped.diagram <<'END'
frame service label="Service" padding=14
prefer handler x=10 weight=3
align top from=handler to=publisher axis=y
gap spacing from=handler to=publisher axis=x gap=90
END
"$tool" draw grouped.diagram grouped
test ! -e grouped/diagram.placed
test "$(plutil -extract containers.0.id raw -o - grouped/diagram.json)" = service
test "$(plutil -extract nodes.0.y raw -o - grouped/diagram.json)" = "$(plutil -extract nodes.3.y raw -o - grouped/diagram.json)"
test -z "$(find . \( -name '*.crexx-edit-lock' -o -name '.crexx-candidate.*' -o -name '.crexx-diagram.*' \) -print -quit)"
# Reconstruct in a directory without either the source or its imports.
cd "$work"
mv "My shop" offline
"$tool" placed-replay "offline/$placed" replay
cmp offline/before/diagram.json replay/diagram.json
cmp offline/before/diagram.svg replay/diagram.svg
echo RXDIAGRAM_ALPHA_PLACEMENT_OK
