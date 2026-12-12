#!/bin/sh
# Compare complete-model answers and trace their evidence through shared views.
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR

bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
referral="$bundle/Referral"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram evidence.XXXXXXXX")
scratch=$(cd "$scratch" && pwd -P)

cleanup() {
    for name in referral.model shortcut.model overview.diagram hidden.diagram shown.diagram \
        other.model other.diagram shop.model summary.diagram detail.diagram; do
        if [ -f "$scratch/$name" ]; then unlink "$scratch/$name"; fi
    done
    rmdir "$scratch"
}
trap cleanup EXIT

fail() {
    printf '%s\n' "$1" "${result-}" >&2
    exit 1
}

run() {
    expected=$1
    shift
    if result=$("$tool" "$@"); then status=0; else status=$?; fi
    [ "$status" = "$expected" ] || fail "Expected exit $expected, got $status for $*"
}

field() {
    printf '%s\n' "$result" | /usr/bin/plutil -extract "$1" raw -o - -- -
}

assert_value() {
    actual=$(field "$1") || fail "Expected JSON value at $1"
    [ "$actual" = "$2" ] || fail "$1 expected $2, got $actual"
}

compare_gate() {
    expected=$1
    shift
    run "$expected" proof-compare "$@" dominance --type next-step --direction forward \
        --from receive --to offer --via check-details
}

run 0 proof-compare --help
case "$result" in *'BASELINE REVISION QUESTION'*) ;; *) fail 'Comparison help lacks its command syntax' ;; esac
run 0 view-evidence --help
case "$result" in *'--view-file'*) ;; *) fail 'View evidence help lacks its candidate view option' ;; esac

cp "$referral/referral.model" "$referral/shortcut.model" "$referral/overview.diagram" "$scratch/"
sed 's/"referral.model"/"shortcut.model"/' "$scratch/overview.diagram" > "$scratch/hidden.diagram"
{
    cat "$scratch/hidden.diagram"
    printf '%s\n' 'show shortcut'
} > "$scratch/shown.diagram"

# Both files look alike. The changed import enables a direct path that
# is absent from the overview's authored selection.
compare_gate 0 "$scratch/overview.diagram" "$scratch/hidden.diagram"
assert_value baseline.outcome dominated
assert_value baseline.path.relationship_ids.0 review
assert_value baseline.path.relationship_ids.1 ready
assert_value baseline.scope.models.0.id referral
assert_value revision.scope.models.0.id shortcut
assert_value revision.scope.models.1.id referral
assert_value revision.outcome bypass
assert_value revision.counterexample.relationship_ids.0 shortcut
assert_value revision.counterexample.node_ids.0 receive
assert_value revision.counterexample.node_ids.1 offer
assert_value revision.counterexample.steps.0.source.path "$scratch/shortcut.model"
assert_value revision.counterexample.steps.0.source.line 4
assert_value revision.scope.from.0 receive
assert_value revision.scope.to offer
assert_value revision.scope.via check-details
assert_value revision.scope.direction forward
assert_value revision.scope.relationship_types.0 next-step
assert_value same_outcome false
assert_value same_sources false
assert_value relationship_count_change 1

compare_gate 0 "$scratch/hidden.diagram" "$scratch/shown.diagram"
assert_value same_outcome true
assert_value relationship_count_change 0
assert_value baseline.counterexample.relationship_ids.0 shortcut
assert_value revision.counterexample.relationship_ids.0 shortcut

compare_gate 0 "$scratch/hidden.diagram" "$scratch/hidden.diagram"
assert_value same_sources true

# Equal text IDs from different source declarations are distinct evidence.
sed 's/model 2 shortcut/model 2 alternate/' "$scratch/shortcut.model" > "$scratch/other.model"
sed 's/"shortcut.model"/"other.model"/' "$scratch/shown.diagram" > "$scratch/other.diagram"
run 0 view-evidence "$scratch/hidden.diagram" shortcut receive \
    --view-file "$scratch/shown.diagram" --view-file "$scratch/other.diagram" \
    --question 'Which link bypasses the check?'
assert_value question 'Which link bypasses the check?'
assert_value targets.0.id shortcut
assert_value targets.0.source.path "$scratch/shortcut.model"
assert_value targets.0.source.line 4
assert_value views 3
assert_value views.0.items.0.status absent
assert_value views.0.items.0.marks 0
assert_value views.0.items.1.status visible
assert_value views.1.items.0.status visible
assert_value views.1.items.0.marks.0.id shortcut
assert_value views.1.items.0.marks.0.from receive
assert_value views.1.items.0.marks.0.to offer
assert_value views.1.items.0.marks.0.source.path "$scratch/shown.diagram"
assert_value views.2.items.0.status absent
assert_value views.2.items.1.status visible

# The same model relationship can appear under a summary's ID or its own.
cp "$bundle/Shop/shop.model" "$scratch/shop.model"
cat > "$scratch/summary.diagram" <<'MODEL'
diagram 2 graph
view overview
use "shop.model"
show checkout
show kafka
summary order-events from=checkout to=kafka type=publishes label="Publishes order"
MODEL
cat > "$scratch/detail.diagram" <<'MODEL'
diagram 2 graph
view detail
use "shop.model"
show publisher
show kafka
show emit
MODEL
run 0 view-evidence "$scratch/shop.model" emit --view-file "$scratch/summary.diagram" --view-file "$scratch/detail.diagram"
assert_value targets.0.source.path "$scratch/shop.model"
assert_value views.0.items.0.id emit
assert_value views.0.items.0.status summarized
assert_value views.0.items.0.marks.0.kind summary
assert_value views.0.items.0.marks.0.id order-events
assert_value views.0.items.0.marks.0.from checkout
assert_value views.0.items.0.marks.0.source.line 6
assert_value views.1.items.0.status visible
assert_value views.1.items.0.marks.0.id emit
assert_value views.1.items.0.marks.0.from publisher

run 0 proof-compare "$referral/strategy-gaps.model" "$referral/strategy.model" strategy
assert_value baseline.outcome gaps
assert_value baseline.gaps.9.assumption.id status-addresses
assert_value baseline.hypotheses.2.contradicts.0.id status-contradicts
assert_value revision.outcome traced
assert_value revision.gaps 0

run 0 proof-compare "$bundle/Booking/booking-broken.model" "$bundle/Booking/booking-repaired.model" coverage \
    --type verifies --direction reverse --source-type criterion --target-type test-case
assert_value baseline.missing_in_model.0 ac-retry
assert_value revision.missing_in_model 0

compare_gate 1 "$scratch/hidden.diagram" "$scratch/missing.model"
assert_value baseline_status 0
assert_value baseline.outcome bypass
assert_value revision_status 1
assert_value revision.outcome unknown
assert_value revision.diagnostics 1
if field revision.counterexample > /dev/null 2>&1; then fail 'Invalid model returned a witness'; fi

run 2 proof-compare "$scratch/overview.diagram" "$scratch/hidden.diagram" dominance
assert_value baseline.diagnostics.0.code PROOF_ARGUMENT
assert_value revision.diagnostics.0.code PROOF_ARGUMENT
run 1 view-evidence "$scratch/hidden.diagram" unknown-id
assert_value diagnostics.0.code D10_QUERY_ID
run 1 view-evidence "$scratch/shortcut.model" shortcut
assert_value diagnostics.0.code D10_VIEW_EVIDENCE_VIEWS
run 2 view-evidence "$scratch/hidden.diagram" shortcut --view-file
assert_value diagnostics.0.code VIEW_EVIDENCE_ARGUMENT

printf '%s\n' 'Alpha evidence passed for full-model revisions, hidden bypasses, summaries and proof gaps.'
