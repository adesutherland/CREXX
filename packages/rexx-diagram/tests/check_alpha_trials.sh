#!/bin/sh
# Independent coordinates and route duties for bounded reading-task trials.
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH CREXX_RXVM_JIT CREXX_DIAGRAM_FORGED
bundle=$(cd "${1:?pass the diagram bundle}" && pwd -P)
tool=$bundle/bin/crexx-diagram
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-trials.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
cd "$work"
export HOME="$work"

field() { plutil -extract "$2" raw -o - "$1"; }
expect() {
    actual=$(field "$1" "$2")
    if [ "$actual" != "$3" ]; then
        printf '%s %s: expected %s, got %s\n' "$1" "$2" "$3" "$actual" >&2
        exit 1
    fi
}
close_to() {
    awk -v actual="$(field "$1" "$2")" -v target="$3" 'BEGIN { d=actual-target; exit(d < -0.00001 || d > 0.00001) }'
}

cat > press.diagram <<'VIEW'
diagram 2 graph
view press purpose="Trace the two checks that release the proof."
layout reading style=square spacing=adaptive
component copy label="Proofread copy" width=124 height=42
component artwork label="Preflight artwork" width=124 height=42
component release label="Release proof" width=124 height=48
component archive label="Archive artwork" width=124 height=42
component press-run label="Start press run" width=124 height=42
pin copy x=184 y=16
pin artwork x=184 y=144
pin release x=410 y=77
pin archive x=410 y=202
pin press-run x=608 y=80
port copy-in node=release side=west percent=20
port art-in node=release side=west percent=80
port art-out node=artwork side=south
relationship copy-release from=copy to=release from-port=east to-port=west
relationship art-release from=artwork to=release from-port=east to-port=west
relationship art-archive from=artwork to=archive from-port=art-out to-port=west
relationship release-press from=release to=press-run from-port=east to-port=west
VIEW
cat > separation.json <<'TASK'
{"version":1,"task":"Trace both checks into Release proof and follow artwork to the archive.",
 "intent":{"kind":"graph","purpose":"Trace proof release","rationale":"Keep both inputs distinct","priority_path":["art-release","release-press"]},
 "objective":{"metric":"arrival_separation","id":"release"},
 "protect_routes":{"art-archive":0,"release-press":0}}
TASK
cp press.diagram original.diagram
"$tool" improve press.diagram separated --task separation.json --width 640 > observed.json
cmp observed.json separated/decision.json
expect observed.json width_px 640
expect observed.json intent.priority_path.1 release-press
expect observed.json intent.rationale "Keep both inputs distinct"
for bad in disconnected unrelated; do
    if [ "$bad" = disconnected ]; then
        sed 's/"art-release","release-press"/"copy-release","art-release"/' separation.json > bad.json
        message="disconnected"
    else
        sed 's/"art-release","release-press"/"art-archive"/' separation.json > bad.json
        message="objective must measure"
    fi
    if "$tool" improve separated/baseline "$bad" --task bad.json > diagnostic 2>&1; then exit 1; fi
    grep -Fq "$message" diagnostic
    test ! -e "$bad"
done
expect observed.json direction maximise
expect observed.json baseline_value_pt 0
# 60 percent of a fixed 48-point side.
close_to observed.json selected_value_pt 28.8
expect observed.json selected_index 1
expect separated/selected/diagram.json edges.1.target_port art-in
expect separated/selected/diagram.json edges.2.target_port copy-in
expect observed.json baseline_contact_coverage_complete false
expect observed.json selected_contact_coverage_complete true
cmp original.diagram press.diagram
for path in nodes edges.0 edges.3; do
    plutil -extract "$path" xml1 -o baseline.xml separated/baseline/diagram.json
    plutil -extract "$path" xml1 -o selected.xml separated/selected/diagram.json
    cmp baseline.xml selected.xml
done
grep -q 'width="640"' separated/comparison.svg
grep -q 'data-stage="baseline"' separated/comparison.svg
grep -q 'data-stage="selected"' separated/comparison.svg
grep -q 'data-route="art-release"' separated/comparison.svg
grep -q 'data-route="copy-release"' separated/comparison.svg
if grep -q 'data-route="art-archive"' separated/comparison.svg; then exit 1; fi
mv separated relocated
"$tool" replay relocated/selected/replay.json replayed > replay.log
cmp relocated/selected/diagram.json replayed/diagram.json
cmp relocated/selected/diagram.svg replayed/diagram.svg

cat > ledger.diagram <<'VIEW'
diagram 2 graph
view ledger purpose="Trace approval and dispatch into the ledger."
layout reading style=square spacing=adaptive
component approve label="Approve order" width=104 height=48
component dispatch label="Dispatch order" width=104 height=48
component ledger label="Order ledger" width=112 height=64
pin approve x=0 y=88
pin dispatch x=308 y=232
pin ledger x=304 y=80
port dispatch-out node=dispatch side=north
port dispatch-in node=ledger side=south
relationship approve-ledger from=approve to=ledger from-port=east to-port=east
relationship dispatch-ledger from=dispatch to=ledger from-port=dispatch-out to-port=dispatch-in
VIEW
cat > ledger.json <<'TASK'
{"version":1,"task":"Shorten approval without weakening the dispatch route.",
 "objective":{"metric":"route_length","id":"approve-ledger"},"protect_routes":{"dispatch-ledger":0},
 "candidates":[
   {"edits":[{"op":"rebind","id":"approve-ledger","target_port":"absent"}]},
   {"edits":[{"op":"move","id":"ledger","dx":-48,"dy":0},{"op":"rebind","id":"approve-ledger","target_port":"west"}]},
   {"edits":[{"op":"rebind","id":"approve-ledger","target_port":"west"}]},
   {"edits":[{"op":"rebind","id":"approve-ledger","target_port":"west"}]}
 ]}
TASK
"$tool" draw ledger.diagram ledger-pinned
printf '%s\n' '{"edits":[{"op":"unpin-axis","id":"ledger","axis":"x"}]}' > release-x.json
"$tool" branch ledger-pinned release-x.json ledger-drawing > release-x.log
cp ledger-drawing/diagram.json ledger-input.json
"$tool" improve ledger-drawing shortened --task ledger.json --width 640 > ledger-observed.json
expect ledger-observed.json candidates.0.decision rejected
case "$(field ledger-observed.json candidates.0.reason)" in *'unknown port'*) ;; *) exit 1 ;; esac
expect ledger-observed.json candidates.1.decision rejected
case "$(field ledger-observed.json candidates.1.reason)" in *'dispatch-ledger'*'protected route growth'*) ;; *) exit 1 ;; esac
expect ledger-observed.json candidates.2.decision improved
expect ledger-observed.json candidates.3.decision tie
expect ledger-observed.json selected_index 3
# Approve's east edge is x=104. The chosen west attachment is x=304.
expect ledger-observed.json selected_value_pt 200
# The independent vertical dispatch run starts at y=232 and ends at y=144.
expect ledger-observed.json baseline_protected_lengths_pt.dispatch-ledger 88
expect ledger-observed.json candidates.2.protected_bounds_pt.dispatch-ledger.0 88
cmp ledger-input.json ledger-drawing/diagram.json
for path in nodes edges; do
    plutil -extract "$path" xml1 -o baseline.xml ledger-input.json
    plutil -extract "$path" xml1 -o selected.xml shortened/baseline/diagram.json
    cmp baseline.xml selected.xml
done

cat > detour.json <<'TASK'
{"version":1,"task":"Remove the approval detour and keep dispatch direct.",
 "objective":{"metric":"routing_detour","id":"approve-ledger"},"protect_routes":{"dispatch-ledger":0}}
TASK
cat > profile.json <<'PROFILE'
{"version":1,"id":"approval","path":["approve-ledger"],
 "thresholds":{"max_crossings":4,"max_shared_stroke_px":100}}
PROFILE
"$tool" improve ledger-drawing straightened --task detour.json --profile profile.json > detour-observed.json
expect detour-observed.json selected_value_pt 0
expect straightened/selected/diagram.json edges.0.target_port west
expect straightened/baseline/assessment.json scan.checks.0.status pass
expect straightened/selected/assessment.json scan.checks.0.status pass
# East attachment distance is 416 - 104 = 312 pt. The square spine detours
# 48 pt each way around the ledger before reaching that attachment.
expect detour-observed.json baseline_value_pt 96
expect detour-observed.json candidates.2.decision incomplete

cat > tie.json <<'TASK'
{"version":1,"task":"Read approval into the ledger.",
 "objective":{"metric":"route_length","id":"approve-ledger"},"candidates":[{"edits":[]}]}
TASK
"$tool" improve ledger-drawing unchanged --task tie.json > tie-observed.json
expect tie-observed.json selected_index 0
expect tie-observed.json candidates.0.decision tie
cmp unchanged/baseline/diagram.json unchanged/selected/diagram.json
sed 's/"route_length"/"arrival_separation"/;s/"approve-ledger"/"dispatch"/' tie.json > incomplete.json
if "$tool" improve ledger-drawing incomplete --task incomplete.json > error.log 2>&1; then exit 1; fi
grep -q 'objective unmeasured' error.log
test ! -e incomplete
if "$tool" improve ledger-drawing shortened --task ledger.json > error.log 2>&1; then exit 1; fi
cmp ledger-observed.json shortened/decision.json

# The narrower evidence from the documented Shop trial cannot certify its
# new route contacts. Preserve the current dispatch and pricing paths.
cat > shop.json <<'TASK'
{"version":1,"task":"Trace Checkout dispatch and preserve pricing.",
 "objective":{"metric":"route_length","id":"dispatch"},"protect_routes":{"price":0}}
TASK
"$tool" draw "$bundle/Shop/checkout-paths-revised.diagram" shop
"$tool" improve shop shop-try --task shop.json --width 640 > shop-observed.json
expect shop-observed.json candidates.0.decision incomplete
expect shop-observed.json selected_index 0
cmp shop-try/baseline/diagram.json shop-try/selected/diagram.json
printf '%s\n' RXDIAGRAM_ALPHA_TRIALS_OK
