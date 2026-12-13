#!/bin/sh
# Exercise the installed notation palette using macOS system tools only.
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH CREXX_RXVM_JIT CREXX_DIAGRAM_FORGED DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR

bundle=$(cd "${1:?pass the alpha bundle}" && pwd -P)
examples=$(cd "$(dirname "$0")/../examples" && pwd -P)
tool="$bundle/bin/crexx-diagram"
palette="$bundle/Palette"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram palette check.XXXXXXXX")
cleanup() {
    for name in cache-miss checkout-lanes copy-states shop-order locker-swot positional class line pie pie-named org-chart gantt; do
        for item in diagram.svg diagram.json diagram.projection.json; do
            if [ -f "$scratch/$name/$item" ]; then unlink "$scratch/$name/$item"; fi
        done
        if [ -d "$scratch/$name" ]; then rmdir "$scratch/$name"; fi
    done
    for name in positional.diagram pie-named.diagram invalid.diagram diagram.png; do
        if [ -f "$scratch/$name" ]; then unlink "$scratch/$name"; fi
    done
    rmdir "$scratch"
}
trap cleanup EXIT

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}

assert_value() {
    actual=$(plutil -extract "$1" raw -o - "$data") || fail "Missing $1 in $data"
    [ "$actual" = "$2" ] || fail "$1 in $data expected $2, got $actual"
}

assert_text() {
    case "$1" in
        *"$2"*) ;;
        *) fail "Expected $2 in: $1" ;;
    esac
}

span() {
    assert_value "spans.$1.id" "$2"
    assert_value "spans.$1.source" "$3"
    assert_value "spans.$1.target" "$4"
    assert_value "spans.$1.label" "$5"
}

for name in cache-miss checkout-lanes copy-states shop-order locker-swot; do
    "$tool" check "$palette/$name.diagram"
    "$tool" draw "$palette/$name.diagram" "$scratch/$name"
    data="$scratch/$name/diagram.projection.json"
    assert_value route notation
    assert_value source "$palette/$name.diagram"
    assert_value header_line 1
done

data="$scratch/cache-miss/diagram.json"
span 6 fill api cache 'Save the title'
span 7 cached cache api Saved
span 8 response api reader 'Catalogue entry'
assert_value anchored_boxes.0.owner api
assert_value anchored_boxes.0.id activation-request
assert_text "$("$tool" inspect "$scratch/cache-miss" --mark cache)" '"label":"Cache"'
assert_text "$("$tool" inspect "$scratch/cache-miss" --span fill)" '"label":"Save the title"'
assert_text "$("$tool" inspect "$scratch/cache-miss")" '"span_count":9'

data="$scratch/checkout-lanes/diagram.json"
assert_value containers.0.label 'Library desk'
assert_value nodes.2.parent service
assert_value nodes.3.parent desk
span 3 restricted eligibility explain '[restricted]'

data="$scratch/copy-states/diagram.json"
span 2 returned borrowed awaiting 'Check in [hold exists] / notify reader'

data="$scratch/shop-order/diagram.json"
span 0 charge checkout payment '1. Charge card'
span 1 publish checkout events '2. Publish completion'

data="$scratch/locker-swot/diagram.json"
assert_value nodes.1.texts.1.id access
assert_value nodes.1.texts.1.text 'The lobby has a heavy door'
assert_value nodes.3.texts.1.id outage

"$tool" export "$scratch/checkout-lanes" "$scratch/diagram.png" --width 640
assert_text "$(sips -g pixelWidth "$scratch/diagram.png")" 'pixelWidth: 640'

# A positional sequence with the same authored facts yields the same drawing.
cat > "$scratch/positional.diagram" <<'SOURCE'
sequence 1
activations on
participant reader Reader
participant api Catalogue API
participant cache Cache
call request reader api Find a title
call lookup api cache Look up title
reply miss cache api Cache miss
call fill api cache Save the title
reply cached cache api Saved
reply response api reader Catalogue entry
SOURCE
"$tool" draw "$scratch/positional.diagram" "$scratch/positional"
cmp "$scratch/cache-miss/diagram.svg" "$scratch/positional/diagram.svg"
cmp "$scratch/cache-miss/diagram.json" "$scratch/positional/diagram.json"

# Existing source controls cover every public C4 and strategy choice.
for kind in context container component code landscape dynamic deployment; do
    "$tool" check "$examples/astronomy-shop/c4-$kind.diagram"
done
for kind in comparison roadmap matrix outside-in swot five-forces pestle ansoff bcg; do
    "$tool" check "$examples/business/strategy-$kind.diagram"
done

for kind in class component composite-structure deployment package profile use-case communication interaction-overview timing; do
    "$tool" check "$palette/UML/$kind.uml"
done
for kind in line bar pie; do
    "$tool" check "$palette/Charts/$kind.diagram"
done

"$tool" draw "$palette/UML/class.uml" "$scratch/class"
data="$scratch/class/diagram.json"
assert_value nodes.1.id loan
assert_value nodes.1.texts.2.text '- dueOn : Date'
span 5 student-member student member ''

"$tool" draw "$palette/Charts/line.diagram" "$scratch/line"
data="$scratch/line/diagram.json"
assert_value nodes.0.shape chart-line
assert_value nodes.0.marks.0.value 12
assert_value nodes.0.marks.1.value 19
assert_value nodes.0.marks.2.datum wednesday
assert_value nodes.0.marks.2.value 15
assert_value nodes.0.marks.3.datum thursday
assert_value nodes.0.marks.3.value 23

cat > "$scratch/pie-named.diagram" <<'SOURCE'
diagram 2 chart
chart outcomes type=pie label="Example checkout outcomes"
unit label="attempts"
datum confirmed value=72 label="Confirmed"
datum declined value=18 label="Declined"
datum abandoned value=10 label="Abandoned"
SOURCE
"$tool" check "$scratch/pie-named.diagram"
"$tool" draw "$palette/Charts/pie.diagram" "$scratch/pie"
"$tool" draw "$scratch/pie-named.diagram" "$scratch/pie-named"
cmp "$scratch/pie/diagram.svg" "$scratch/pie-named/diagram.svg"
cmp "$scratch/pie/diagram.json" "$scratch/pie-named/diagram.json"
data="$scratch/pie/diagram.json"
assert_value nodes.0.shape chart-pie
assert_value nodes.0.marks 3
assert_value nodes.0.marks.0.kind slice
assert_value nodes.0.marks.0.datum confirmed
assert_value nodes.0.marks.0.value 72
assert_value nodes.0.marks.1.datum declined
assert_value nodes.0.marks.1.value 18
assert_value nodes.0.marks.2.datum abandoned
assert_value nodes.0.marks.2.value 10

"$tool" draw "$palette/Planning/org-chart.diagram" "$scratch/org-chart"
data="$scratch/org-chart/diagram.json"
assert_value edges.3.id digitisation-line
assert_value edges.3.source digitisation
assert_value edges.3.target collections
span 0 programme-advice trustees programmes ''

"$tool" draw "$palette/Planning/gantt.diagram" "$scratch/gantt"
data="$scratch/gantt/diagram.json"
assert_value edges.4.source copy
assert_value edges.4.target verification
assert_value edges.5.source mapping
assert_value edges.5.target verification
span 6 gantt:date:2028-03-10 gantt:axis gantt:axis ''
assert_value nodes.7.id go-live
milestone_x=$(plutil -extract nodes.7.x raw -o - "$data")
milestone_width=$(plutil -extract nodes.7.width raw -o - "$data")
assert_value spans.6.points.0.0 "$((milestone_x + milestone_width / 2))"

reject() {
    if result=$("$tool" draw "$scratch/invalid.diagram" "$scratch/rejected" 2>&1); then
        fail 'Invalid notation drew successfully'
    fi
    assert_text "$result" "$1"
    [ ! -e "$scratch/rejected" ] || fail 'Invalid notation published a drawing'
}

sed 's/order=4/order=7/' "$palette/cache-miss.diagram" > "$scratch/invalid.diagram"
reject 'SEQUENCE_ORDER'

sed 's/inside explain parent=desk/inside explain parent=missing/' "$palette/checkout-lanes.diagram" > "$scratch/invalid.diagram"
reject 'unknown lane'

sed 's/from=borrowed to=awaiting/from=borrowed to=missing/' "$palette/copy-states.diagram" > "$scratch/invalid.diagram"
reject 'invalid.diagram:9:'

sed '/^technology checkout /d' "$palette/shop-order.diagram" > "$scratch/invalid.diagram"
reject "invalid.diagram:3:11: 'checkout' needs a technology declaration"

sed 's/slot=weakness/slot=missing/' "$palette/locker-swot.diagram" > "$scratch/invalid.diagram"
reject 'expected swot slot'

sed 's/student north member south/student north missing south/' "$palette/UML/class.uml" > "$scratch/invalid.diagram"
reject "unknown target element 'missing'"

sed 's/datum shipping 16/datum payment 16/' "$palette/Charts/bar.diagram" > "$scratch/invalid.diagram"
reject "duplicate datum 'payment'"

sed 's/value=72/value=-72/' "$scratch/pie-named.diagram" > "$scratch/invalid.diagram"
reject 'invalid.diagram:4:23: pie slices require nonnegative values'

sed 's/digitisation collections/digitisation missing/' "$palette/Planning/org-chart.diagram" > "$scratch/invalid.diagram"
reject "unknown role 'missing'"

sed 's/2028-03-10 Open public catalogue/2028-03-01 Open public catalogue/' "$palette/Planning/gantt.diagram" > "$scratch/invalid.diagram"
reject "finish-to-start dependency requires 'handover' to finish by the start of 'go-live'"

sed 's/from=borrowed to=awaiting/from=borrowed to=awaiting unknown=value/' "$palette/copy-states.diagram" > "$scratch/invalid.diagram"
reject 'unknown'

assert_text "$("$tool" guide palette)" 'state-machine'
assert_text "$("$tool" guide swimlane)" 'checkout-lanes.diagram'
assert_text "$("$tool" guide sequence)" 'cache-miss.diagram'
assert_text "$("$tool" guide state-machine)" 'copy-states.diagram'
assert_text "$("$tool" guide c4)" 'shop-order.diagram'
assert_text "$("$tool" guide uml)" 'Palette/UML'
assert_text "$("$tool" guide chart)" 'Palette/Charts/line.diagram'
assert_text "$("$tool" guide org-chart)" 'Palette/Planning/org-chart.diagram'
assert_text "$("$tool" guide gantt)" 'Palette/Planning/gantt.diagram'
printf '%s\n' 'RXDIAGRAM_ALPHA_PALETTE_OK'
