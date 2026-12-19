#!/bin/sh
# Exercise standalone notation through the same bundled command as the user.
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH CREXX_RXVM_JIT CREXX_DIAGRAM_FORGED

bundle=$(cd "${1:?pass the diagram bundle}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
palette="$bundle/Palette"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram notations.XXXXXXXX")
cleanup() {
    for name in default explicit support named object object-named embedded embedded-named; do
        for item in diagram.svg diagram.json diagram.projection.json; do
            if [ -f "$scratch/$name/$item" ]; then unlink "$scratch/$name/$item"; fi
        done
        if [ -d "$scratch/$name" ]; then rmdir "$scratch/$name"; fi
    done
    for name in invalid.diagram object-named.diagram archimate-named.diagram embedded-named.diagram pie-named.diagram; do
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
    [ "$actual" = "$2" ] || fail "$1 expected $2, got $actual"
}

assert_text() {
    case "$1" in
        *"$2"*) ;;
        *) fail "Expected $2 in: $1" ;;
    esac
}

reject() {
    source=$1
    expected=$2
    shift 2
    if result=$("$tool" draw "$source" "$scratch/rejected" "$@" 2>&1); then
        fail "Invalid notation drew successfully: $source"
    fi
    assert_text "$result" "$expected"
    [ ! -e "$scratch/rejected" ] || fail 'Invalid notation published a drawing'
}

archimate="$palette/Planning/archimate-library.diagram"
"$tool" check "$archimate" --view application-support
"$tool" draw "$archimate" "$scratch/default"
"$tool" draw "$archimate" "$scratch/explicit" --view service-delivery
"$tool" draw "$archimate" "$scratch/support" --view application-support
cmp "$scratch/default/diagram.svg" "$scratch/explicit/diagram.svg"
cmp "$scratch/default/diagram.json" "$scratch/explicit/diagram.json"
data="$scratch/default/diagram.projection.json"
assert_value selected_view service-delivery
assert_value archimate_relationships.assistant-checkout.kind assignment
assert_value archimate_relationships.checkout-lending.target lending
data="$scratch/default/diagram.json"
assert_value nodes 5
assert_value nodes.1.id assistant
assert_value nodes.1.label 'Circulation assistant'
assert_value nodes.4.id service-delivery
data="$scratch/support/diagram.projection.json"
assert_value selected_view application-support
assert_value archimate_relationships.eligibility-circulation.kind serving
assert_value archimate_relationships.eligibility-circulation.source eligibility
assert_value archimate_relationships.eligibility-circulation.target circulation
data="$scratch/support/diagram.json"
assert_value nodes 6
assert_value nodes.0.id eligibility
assert_value nodes.5.id application-support
reject "$archimate" "unknown ArchiMate view 'missing'" --view missing
sed 's/realization checkout lending/realization lending checkout/' "$archimate" > "$scratch/invalid.diagram"
reject "$scratch/invalid.diagram" 'invalid.diagram:20:31: unsupported ArchiMate triple service realization process' --view application-support

cat > "$scratch/archimate-named.diagram" <<'SOURCE'
diagram 2 archimate
element branch type=business-actor label="Library branch"
element assistant type=role label="Circulation assistant"
relationship branch-assistant type=assignment from=branch to=assistant
view service-delivery label="Service delivery"
show service-delivery node=branch
show service-delivery node=assistant
show service-delivery node=branch-assistant
SOURCE
"$tool" draw "$scratch/archimate-named.diagram" "$scratch/named" --view service-delivery
data="$scratch/named/diagram.json"
assert_value nodes 3
assert_value spans.0.id branch-assistant
assert_value spans.0.source branch
assert_value spans.0.target assistant
assert_value spans.0.label assigns

object="$palette/UML/object.objects"
"$tool" check "$object"
"$tool" draw "$object" "$scratch/object"
data="$scratch/object/diagram.json"
assert_value nodes.1.id loan
assert_value nodes.1.shape object
assert_value nodes.1.texts.0.text 'loan42 : Loan'
assert_value nodes.1.texts.1.text 'state = active'
assert_value nodes.1.texts.2.text 'due = 21 May'
assert_value nodes.2.texts.1.text 'barcode = B7'
assert_value edges.0.source reader
assert_value edges.0.target loan
assert_value edges.0.head none
grep -F 'text-decoration="underline"' "$scratch/object/diagram.svg" >/dev/null
reject "$object" '--view selects a named ArchiMate view' --view service-delivery

cat > "$scratch/object-named.diagram" <<'SOURCE'
diagram 2 object
theme daylight canvas=#F8FAFC frame-fill=#EFF4F5 frame-stroke=#7B8995 connector=#40576B text=#273746
paint daylight role=member fill=#E7F3F1 stroke=#467B75
paint daylight role=record fill=#F0ECF7 stroke=#7A6695
paint daylight role=stock fill=#F6F1E8 stroke=#8B7757
routing style=rounded spacing=adaptive
node reader shape=object role=member label="ada : Member | card = M17"
node loan shape=object role=record label="loan42 : Loan | state = active | due = 21 May"
node copy shape=object role=stock label="copy7 : BookCopy | barcode = B7"
edge member-loan from=reader from-port=east to=loan to-port=west
head member-loan type=none
edge loan-copy from=loan from-port=east to=copy to-port=west
head loan-copy type=none
SOURCE
"$tool" draw "$scratch/object-named.diagram" "$scratch/object-named"
cmp "$scratch/object/diagram.svg" "$scratch/object-named/diagram.svg"
cmp "$scratch/object/diagram.json" "$scratch/object-named/diagram.json"
sed 's/state = active/state/' "$scratch/object-named.diagram" > "$scratch/invalid.diagram"
reject "$scratch/invalid.diagram" "invalid.diagram:8:1: node 'loan'"

embedded="$palette/Charts/embedded.diagram"
"$tool" check "$embedded"
"$tool" draw "$embedded" "$scratch/embedded"
data="$scratch/embedded/diagram.json"
assert_value containers.0.id fixture
assert_value nodes.1.parent fixture
assert_value nodes.1.id outcomes
assert_value nodes.1.shape chart-pie
assert_value nodes.1.marks.0.datum confirmed
assert_value nodes.1.marks.0.value 72
assert_value nodes.2.parent fixture
assert_value nodes.2.shape chart-bar
assert_value nodes.2.marks.0.value 24
assert_value nodes.3.parent fixture
assert_value nodes.3.shape chart-line
assert_value nodes.3.marks.3.datum thursday
assert_value nodes.3.marks.3.value 23
assert_value edges.0.source runner
assert_value edges.0.target outcomes
assert_value edges.0.target_port sample-in
assert_value edges.1.source outcomes
assert_value edges.1.target report
assert_value edges.1.source_port sample-out

cat > "$scratch/pie-named.diagram" <<'SOURCE'
diagram 2 chart
chart outcomes type=pie label="Example checkout outcomes"
unit label="attempts"
datum confirmed value=72 label="Confirmed"
datum declined value=18 label="Declined"
datum abandoned value=10 label="Abandoned"
SOURCE
cat > "$scratch/embedded-named.diagram" <<'SOURCE'
diagram 2 graph
theme daylight canvas=#F8FAFC frame-fill=#EEF3F7 frame-stroke=#8EA2B2 connector=#38536A text=#152D40
container fixture padding=18 label="Example test data"
chart outcomes file="pie-named.diagram"
inside outcomes parent=fixture
place outcomes x=28 y=124
SOURCE
before=$(cksum "$scratch/embedded-named.diagram" "$scratch/pie-named.diagram")
"$tool" draw "$scratch/embedded-named.diagram" "$scratch/embedded-named"
[ "$before" = "$(cksum "$scratch/embedded-named.diagram" "$scratch/pie-named.diagram")" ] || fail 'Drawing mutated a source'
data="$scratch/embedded-named/diagram.json"
assert_value nodes.0.parent fixture
assert_value nodes.0.marks.0.datum confirmed
assert_value nodes.0.marks.0.value 72
data="$scratch/embedded-named/diagram.projection.json"
assert_value route notation
assert_value declarations.2.line 4
assert_value declarations.2.text 'chart outcomes file="pie-named.diagram"'

sed 's/value=72/value=-72/' "$scratch/pie-named.diagram" > "$scratch/invalid.diagram"
unlink "$scratch/pie-named.diagram"
mv "$scratch/invalid.diagram" "$scratch/pie-named.diagram"
reject "$scratch/embedded-named.diagram" 'pie-named.diagram:4:23: pie slices require nonnegative values'
unlink "$scratch/pie-named.diagram"
reject "$scratch/embedded-named.diagram" "embedded-named.diagram:4:1: could not read chart 'outcomes'"

assert_text "$("$tool" guide archimate)" 'archimate-library.diagram'
assert_text "$("$tool" guide object)" 'object.objects'
assert_text "$("$tool" guide chart)" 'Charts/embedded.diagram'
printf '%s\n' 'RXDIAGRAM_ALPHA_NOTATIONS_OK'
