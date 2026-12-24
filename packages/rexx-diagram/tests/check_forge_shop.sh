#!/bin/sh
# Exercise the same starter, public executable and native macOS utilities as a recipient.
set -eu

bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd)
tool="$bundle/bin/crexx-diagram"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-alpha-shop.XXXXXX")
cleanup() {
    project="$scratch/Shop with spaces"
    for dir in drawing revised; do
        for name in diagram.svg diagram.json diagram.projection.json; do
            file="$project/$dir/$name"
            if [ -f "$file" ]; then rm -- "$file"; fi
        done
        if [ -d "$project/$dir" ]; then rmdir -- "$project/$dir"; fi
    done
    for name in checkout-paths.model shop.model checkout-paths.diagram changed.model invalid.diagram inspected.json event.json checkout.png; do
        file="$project/$name"
        if [ -f "$file" ]; then rm -- "$file"; fi
    done
    if [ -d "$project" ]; then rmdir -- "$project"; fi
    rmdir -- "$scratch"
}
trap cleanup EXIT
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR

mkdir "$scratch/Shop with spaces"
cd "$scratch/Shop with spaces"
cp "$bundle/Shop/shop.model" "$bundle/Shop/checkout-paths.model" "$bundle/Shop/checkout-paths.diagram" .
test -s "$bundle/Shop/.agents/skills/crexx-diagram-alpha/SKILL.md"

field() {
    /usr/bin/plutil -extract "$2" raw -o - "$1"
}

verify_edge() {
    file=$1
    id=$2
    count=$(field "$file" edges)
    i=0
    while [ "$i" -lt "$count" ]; do
        if [ "$(field "$file" "edges.$i.id")" = "$id" ]; then
            test "$(field "$file" "edges.$i.source")" = "$3"
            test "$(field "$file" "edges.$i.target")" = "$4"
            return
        fi
        i=$((i + 1))
    done
    echo "Missing relationship $id" >&2
    return 1
}

"$tool" check checkout-paths.diagram
"$tool" draw checkout-paths.diagram drawing
test "$(field drawing/diagram.json nodes)" = 4
test "$(field drawing/diagram.json edges)" = 3
verify_edge drawing/diagram.json emit publisher kafka
verify_edge drawing/diagram.json price handler money
"$tool" inspect drawing > inspected.json
"$tool" inspect drawing --edge emit > event.json
test "$(field inspected.json node_count)" = 4
test "$(field inspected.json edge_count)" = 3
test "$(field event.json source.id)" = publisher
test "$(field event.json target.id)" = kafka
test "$(field event.json label)" = 'Publishes order'
length_pt=$(field event.json routing_skeleton_length_pt)
awk -v length_pt="$length_pt" 'BEGIN {exit !(length_pt > 0)}'
test "$(field event.json routing_skeleton_bends)" -eq 0
"$tool" export drawing checkout.png --format png --width 640
sips -g pixelWidth checkout.png | grep -Eq 'pixelWidth: 640$'

# A change in the transitively included model must reach a fresh rendering.
sed 's/label="Order publisher"/label="Revised publisher"/' shop.model > changed.model
mv changed.model shop.model
"$tool" draw checkout-paths.diagram revised
grep -q 'Revised publisher' revised/diagram.svg
if grep -q 'Revised publisher' drawing/diagram.svg; then
    echo 'The first drawing was overwritten' >&2
    exit 1
fi

# A missing relationship and a misspelt command must both fail for the caller.
if "$tool" inspect drawing --edge unknown-edge; then
    echo 'Unknown edge accepted' >&2
    exit 1
fi
sed 's/^show emit$/shwo emit/' checkout-paths.diagram > invalid.diagram
if "$tool" check invalid.diagram; then
    echo 'Invalid view accepted' >&2
    exit 1
fi
