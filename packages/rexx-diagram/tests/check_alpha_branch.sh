#!/bin/sh
# Ordered native geometry edits and self-contained offline replay.
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH CREXX_RXVM_JIT CREXX_DIAGRAM_FORGED

bundle=$(cd "${1:?pass the diagram bundle}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
branch_tool=${2:-$tool}
examples=$(cd "$(dirname "$0")/../examples" && pwd -P)
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram branch.XXXXXXXX")
cleanup() {
    for drawing in shop branch replay service service-branch rebind reflow refine sequence rejected; do
        if [ -d "$work/$drawing" ]; then
            for file in diagram.svg diagram.json diagram.projection.json diagram-baseline.svg diagram-baseline.json comparison.json replay.json; do
                if [ -f "$work/$drawing/$file" ]; then unlink "$work/$drawing/$file"; fi
            done
            rmdir "$work/$drawing"
        fi
    done
    for file in edits.json service-edits.json invalid.json altered.json before.json saved-replay.json; do
        if [ -f "$work/$file" ]; then unlink "$work/$file"; fi
    done
    rmdir "$work"
}
trap cleanup EXIT

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}
expect() {
    value=$(plutil -extract "$1" raw -o - "$data") || fail "Missing $1 in $data"
    [ "$value" = "$2" ] || fail "$1 in $data expected $2, got $value"
}
reject() {
    wanted=$1
    shift
    if error=$("$branch_tool" "$@" 2>&1); then fail 'Invalid native edit succeeded'; fi
    case "$error" in *"$wanted"*) ;; *) fail "$error" ;; esac
    [ ! -e "$work/rejected" ] || fail 'Invalid branch published an output'
}

"$tool" draw "$bundle/Shop/checkout-paths-revised.diagram" "$work/shop"
cp "$work/shop/diagram.json" "$work/before.json"
cat > "$work/edits.json" <<'REQUEST'
{"edits":[
  {"op":"unpin","id":"publisher"},
  {"op":"move","id":"publisher","dx":0,"dy":36},
  {"op":"pin-axis","id":"publisher","axis":"y","value":36}
]}
REQUEST
"$branch_tool" branch "$work/shop" "$work/edits.json" "$work/branch"
cmp "$work/before.json" "$work/shop/diagram.json"
cmp "$work/shop/diagram.svg" "$work/branch/diagram-baseline.svg"
data="$work/branch/diagram.json"
expect nodes.0.id handler
expect nodes.0.pinned true
expect nodes.0.ports.handler.1 44
expect nodes.0.port_definitions.handler.side south
expect nodes.2.y 101
expect nodes.3.id publisher
expect nodes.3.x 288
expect nodes.3.y 36
expect nodes.3.pin_axes 2
expect nodes.3.pin.1 36
expect edges.0.id dispatch
expect edges.0.source handler
expect edges.0.target publisher
expect edges.0.target_port west
data="$work/branch/comparison.json"
expect nodes 1
expect nodes.0.id publisher
expect nodes.0.before.1 0
expect nodes.0.after.1 36
expect edges.0.path_changed true
expect edges.2.id price
expect edges.2.path_changed false

cp "$work/branch/replay.json" "$work/saved-replay.json"
unlink "$work/shop/diagram.json"
unlink "$work/edits.json"
"$branch_tool" replay "$work/saved-replay.json" "$work/replay"
for file in diagram.svg diagram.json diagram-baseline.svg diagram-baseline.json comparison.json replay.json; do
    cmp "$work/branch/$file" "$work/replay/$file"
done

"$tool" draw "$examples/service.diagram" "$work/service"
cat > "$work/service-edits.json" <<'REQUEST'
{"layout":"reroute","edits":[{"op":"move","id":"service","dx":0,"dy":36}]}
REQUEST
"$branch_tool" branch "$work/service/diagram.json" "$work/service-edits.json" "$work/service-branch"
data="$work/service-branch/diagram.json"
expect containers.0.id service
expect containers.0.y -68
expect nodes.1.pinned true
expect nodes.1.pin.0 166
expect nodes.2.id worker
expect nodes.2.y 48
expect nodes.2.parent service
expect nodes.3.id cache
expect nodes.3.y -36
expect nodes.4.port_definitions.from-worker.side west
expect edges.3.target_port from-worker
expect edges.5.target_port from-cache
expect constraints.0.id cache-above-worker
expect constraints.0.gap 36

printf '%s\n' '{"edits":[{"op":"rebind","id":"worker-db","target_port":"from-cache"}]}' > "$work/edits.json"
"$branch_tool" branch "$work/service" "$work/edits.json" "$work/rebind"
data="$work/rebind/diagram.json"
expect edges.3.id worker-db
expect edges.3.source worker
expect edges.3.target db
expect edges.3.target_port from-cache
data="$work/rebind/comparison.json"
expect edges.3.binding_changed true
expect edges.5.binding_changed false

cat > "$work/edits.json" <<'REQUEST'
{"layout":"refine","edits":[{"op":"move","id":"cache","dx":24,"dy":-18}]}
REQUEST
"$branch_tool" branch "$work/service-branch" "$work/edits.json" "$work/refine"
data="$work/refine/diagram.json"
cache_x=$(plutil -extract nodes.3.x raw -o - "$data")
expect nodes.2.x "$cache_x"
worker_y=$(plutil -extract nodes.2.y raw -o - "$data")
cache_y=$(plutil -extract nodes.3.y raw -o - "$data")
cache_height=$(plutil -extract nodes.3.height raw -o - "$data")
awk -v worker="$worker_y" -v cache="$cache_y" -v height="$cache_height" 'BEGIN { gap=worker-cache-height-36; exit(gap < -0.00001 || gap > 0.00001) }'
expect constraints.0.id cache-above-worker

cat > "$work/edits.json" <<'REQUEST'
{"layout":"reflow","edits":[
  {"op":"unpin","id":"publisher"},
  {"op":"pin-axis","id":"publisher","axis":"y","value":120}
]}
REQUEST
"$branch_tool" branch "$work/before.json" "$work/edits.json" "$work/reflow"
data="$work/reflow/diagram.json"
expect nodes.3.pin_axes 2
expect nodes.3.y 120
expect nodes.1.pin.0 544

printf '%s\n' '{"edits":[{"op":"move","id":"unknown","dx":0,"dy":10}]}' > "$work/invalid.json"
reject 'edit 1' branch "$work/before.json" "$work/invalid.json" "$work/rejected"
printf '%s\n' '{"edits":[{"op":"move","id":"publisher","dx":0,"dy":10,"ignored":true}]}' > "$work/invalid.json"
reject 'unexpected or missing fields' branch "$work/before.json" "$work/invalid.json" "$work/rejected"
printf '%s\n' '{"edits":[{"op":"move","id":"publisher\u0000suffix","dx":0,"dy":10}]}' > "$work/invalid.json"
reject 'without NUL' branch "$work/before.json" "$work/invalid.json" "$work/rejected"
printf '%s\n' '{"edits":[]}' > "$work/invalid.json"
cp "$work/before.json" "$work/altered.json"
plutil -replace nodes.3.ports.west.0 -float 0 "$work/altered.json"
plutil -convert json "$work/altered.json"
reject 'native baseline could not reproduce nodes' branch "$work/altered.json" "$work/invalid.json" "$work/rejected"

"$tool" draw "$bundle/Palette/cache-miss.diagram" "$work/sequence"
reject 'branch supports routed graphs without spans' branch "$work/sequence" "$work/invalid.json" "$work/rejected"
printf '%s\n' '{"format":"crexx-geometry-branch-1","baseline_path":"elsewhere","operations":{"edits":[]}}' > "$work/invalid.json"
reject 'expected native world-coordinate' replay "$work/invalid.json" "$work/rejected"
printf '%s\n' 'RXDIAGRAM_ALPHA_BRANCH_OK'
