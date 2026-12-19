#!/bin/sh
# The Clinic warning supplies a bounded edit. The oracle checks the actual
# source change, the unchanged graph, both trial scores and replay.
set -eu
bundle=$(cd "$1" && pwd -P)
tool=$bundle/bin/crexx-diagram
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-improve.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
cd "$work"
export HOME="$work"
cp "$bundle/Clinic/desk-proposal.diagram" "$bundle/Clinic/repeat-riders.model" "$bundle/Clinic/transport.model" .
cp desk-proposal.diagram before.diagram
cp repeat-riders.model original-repeat.model
field() { plutil -extract "$2" raw -o - "$1"; }

"$tool" improve desk-proposal.diagram choice --width 640 --theme lagoon --font Helvetica > choice.json
cmp choice.json choice/decision.json
test "$(field choice.json width_px)" = 640
test "$(field choice.json baseline_score)" = 1
test "$(field choice.json selected_score)" = 0
test "$(field choice.json selected_index)" = 1
test "$(field choice.json candidates)" = 2
test "$(field choice.json candidates.0.relationship)" = reuse-details
test "$(field choice.json candidates.0.trial_clearance_pt)" = 20
test "$(field choice.json candidates.0.decision)" = improved
test "$(field choice.json candidates.1.trial_clearance_pt)" = 24
test "$(field choice.json candidates.1.decision)" = tie
test "$(field choice/baseline/assessment.json findings.0.node)" = confirm
test "$(field choice/selected/assessment.json findings)" = 0
cmp before.diagram desk-proposal.diagram
cmp original-repeat.model repeat-riders.model
sed 's/^show reuse-details /show reuse-details clearance=20 /' before.diagram > expected.diagram
cmp expected.diagram choice/selected/view.diagram

same() {
    plutil -extract "$1" xml1 -o a.xml -- choice/baseline/diagram.json
    plutil -extract "$1" xml1 -o b.xml -- choice/selected/diagram.json
    cmp a.xml b.xml
}
same nodes
for i in 0 1 2 3 4; do
    if [ "$(field choice/baseline/diagram.json "edges.$i.id")" = reuse-details ]; then
        for key in source target source_port target_port label stroke; do same "edges.$i.$key"; done
        test "$(field choice/selected/diagram.json "edges.$i.clearance")" = 20
    else
        same "edges.$i"
    fi
done
"$tool" placed-replay choice/selected/diagram.placed replay > replay.log
cmp choice/selected/diagram.json replay/diagram.json
cmp choice/selected/diagram.svg replay/diagram.svg

"$tool" improve desk-proposal.diagram tied --clearance 8 --limit 1 --width 640 --theme lagoon --font Helvetica > tie.json
test "$(field tie.json selected_index)" = 0
test "$(field tie.json selected_score)" = 1
test "$(field tie.json candidates.0.decision)" = tie
cmp tied/baseline/diagram.json tied/selected/diagram.json
cmp before.diagram tied/selected/view.diagram

"$tool" improve desk-proposal.diagram blocked --clearance 512 --limit 1 --theme lagoon --font Helvetica > blocked.json
test "$(field blocked.json selected_index)" = 0
test "$(field blocked.json candidates.0.decision)" = rejected
case "$(field blocked.json candidates.0.reason)" in
    *'reuse-details'*'cannot meet requested clearance'*) ;;
    *) exit 1 ;;
esac
cmp blocked/baseline/diagram.json blocked/selected/diagram.json
cmp before.diagram desk-proposal.diagram
if "$tool" improve desk-proposal.diagram choice > rejected.log 2>&1; then exit 1; fi
cmp choice.json choice/decision.json
if "$tool" improve desk-proposal.diagram bad-limit --limit 0 > rejected.log 2>&1; then exit 1; fi
test ! -e bad-limit

# Force a revision change at the precise boundary between capturing and
# rendering. This engine-invocation fixture avoids a timing race in the test.
if [ -f "$bundle/share/crexx-diagram/.rxvm-bundle" ]; then
    REAL_ENGINE=$bundle/libexec/crexx-diagram-vm
    unset GVBINDIR
else
    REAL_ENGINE=$bundle/libexec/crexx-diagram-forged
    export GVBINDIR="$bundle/lib/graphviz"
fi
MUTATE_INPUT=$work/repeat-riders.model
export REAL_ENGINE MUTATE_INPUT
cat > mutate-runner <<'MUTATOR'
#!/bin/sh
set -eu
if [ "$1" = improve-render ]; then printf '\n// Concurrent imported-model edit\n' >> "$MUTATE_INPUT"; fi
exec "$REAL_ENGINE" "$@"
MUTATOR
chmod +x mutate-runner
mkdir stale-stage
if "$REAL_ENGINE" improve "$work/desk-proposal.diagram" "$work/stale-stage" "$work/mutate-runner"     640 1 lagoon Helvetica square '' > stale.log 2>&1; then exit 1; fi
grep -q 'stale view or imported model' stale.log
test ! -e stale-stage/decision.json
grep -q 'Concurrent imported-model edit' repeat-riders.model
cmp before.diagram desk-proposal.diagram
echo RXDIAGRAM_ALPHA_IMPROVE_OK
