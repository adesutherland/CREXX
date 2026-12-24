#!/bin/sh
# Exercise the public proof entry with authored controls and macOS system tools.
set -eu

tool=$1
graph_examples=$2
booking_examples=$3
export PATH=/usr/bin:/bin

fail() {
    printf '%s\n' "$1" "${result-}" >&2
    exit 1
}

proof() {
    expected_status=$1
    shift
    if result=$("$tool" proof "$@"); then
        status=0
    else
        status=$?
    fi
    [ "$status" = "$expected_status" ] || fail "Expected exit $expected_status, got $status: $*"
}

value() {
    printf '%s\n' "$result" | /usr/bin/plutil -extract "$1" raw -o - -- -
}

assert_value() {
    actual=$(value "$1") || fail "Expected JSON value at $1"
    [ "$actual" = "$2" ] || fail "$1: expected $2, got $actual"
}

assert_text() {
    case "$result" in
        *"$1"*) ;;
        *) fail "Expected output containing $1" ;;
    esac
}

release="$graph_examples/release.model"
proof 0 --help
assert_text 'dominance'
assert_text 'complete validated model'

# A change propagates opposite the authored dependent -> prerequisite edge.
proof 0 "$release" impact --type requires --direction reverse --from draft
assert_value nodes 3
assert_value nodes.0.start true
assert_value nodes.0.path.relationship_ids 0
assert_value nodes.1.id release
assert_value nodes.1.path.relationship_ids.0 review-needs-draft
assert_value nodes.1.path.relationship_ids.1 release-needs-review
assert_value nodes.1.path.steps.0.from draft
assert_value nodes.1.path.steps.0.model_from review
proof 0 "$release" impact --type requires --direction forward --from draft
assert_value nodes 1
assert_value nodes.0.id draft

# A symmetric link has one relationship ID and can be traced either way.
proof 0 "$release" impact --type consults --direction forward --from draft
assert_value scope.relationship_count 1
assert_value nodes.1.path.relationship_ids.0 draft-review
assert_value nodes.1.path.steps.0.model_direction symmetric
proof 0 "$release" impact --type consults --direction reverse --from draft
assert_value nodes.1.path.relationship_ids.0 draft-review

# A retry cycle can finish. A reachable withdrawn draft is stuck. The
# isolated step is neither reachable nor able to finish.
proof 0 "$release" reachability --type next-step --direction forward --from draft --to release --node-type work-step
assert_value nodes 7
assert_value nodes.0.id archive
assert_value nodes.0.reachable true
assert_value nodes.0.can_finish false
assert_value nodes.1.id draft
assert_value nodes.1.finish_path.relationship_ids.0 a-submit
assert_value nodes.1.finish_path.relationship_ids.1 approve
assert_value nodes.4.id isolated
assert_value nodes.4.reachable false
assert_value nodes.4.can_finish false
assert_value stuck_from_entries 1
assert_value stuck_from_entries.0 archive
assert_value outcome all-goals-reachable
proof 0 "$release" reachability --type next-step --direction forward --from draft --to release --to isolated --node-type work-step
assert_value outcome goals-unreachable
assert_value unreachable_goals 1
assert_value unreachable_goals.0 isolated
assert_value nodes.4.can_finish true
assert_value nodes.4.finish_path.node_ids.0 isolated
assert_value nodes.4.finish_path.relationship_ids 0

# Only the second entry gives a counterexample. Visit all entries and avoid
# counting an unreachable target as a pass.
ask_release_gate() {
    proof 0 "$1" dominance --type next-step --direction forward \
        --from invited-review --from expedited-entry --to release --via review
}
ask_release_gate "$release"
assert_value outcome dominated
assert_text '"counterexample":null'
ask_release_gate "$graph_examples/release-broken.model"
assert_value outcome bypass
assert_value counterexample.node_ids.0 expedited-entry
assert_value counterexample.relationship_ids.0 skip-review
assert_value counterexample.steps.0.source.line 3
ask_release_gate "$graph_examples/release-repaired.model"
assert_value outcome dominated
proof 0 "$release" dominance --type next-step --direction forward --from draft --to isolated --via review
assert_value outcome unreachable
assert_text '"path":null,"counterexample":null'
proof 0 "$release" dominance --type requires --type next-step --direction forward --from release --to archive --via review
assert_value outcome dominated
assert_value path.relationship_ids.0 release-needs-review
assert_value path.relationship_ids.1 withdraw

# The preferred witness is selected by canonical relationship ID over
# declaration order. Hidden nodes, a label override and a pin cannot change it.
for source in "$release" "$graph_examples/release-overview.diagram" "$graph_examples/release-detail.diagram"; do
    proof 0 "$source" dominance --type next-step --direction forward --from draft --to release --via review
    assert_value scope.graph complete-model
    assert_value scope.relationship_count 8
    assert_value outcome dominated
    assert_value path.node_ids.1 review
    assert_value path.relationship_ids.0 a-submit
    assert_value path.relationship_ids.1 approve
    assert_value path.steps.0.source.line 24
    assertion=$(/usr/bin/basename "$(value path.steps.0.source.path)")
    [ "$assertion" = release.model ] || fail "Expected a model source span"
    witness=${result#*'"path":'}
    if [ "$source" = "$release" ]; then
        baseline=$witness
    else
        [ "$witness" = "$baseline" ] || fail "Proof witness changed with the view"
    fi
done

# Coverage uses only direct relationships to a node of the requested type.
ask_release_coverage() {
    proof 0 "$1" coverage --type checks --direction reverse --source-type obligation --target-type inspection
}
ask_release_coverage "$release"
assert_value outcome gaps
assert_value nodes.0.links.0.id check-citations
assert_value nodes.1.id image-rights
assert_value nodes.1.covered false
assert_value nodes.1.links 0
assert_value missing_in_model.0 image-rights
ask_release_coverage "$graph_examples/release-repaired.model"
assert_value outcome covered
assert_value missing_in_model 0
assert_value nodes.1.links.0.id check-rights
proof 0 "$release" coverage --type checks --direction reverse --source-type person --target-type inspection
assert_value outcome unknown
assert_value nodes 0
assert_value warnings.0 'No node of type person occurs in this model.'

# Declared but unused type is distinguishable from a selector typo. A bad
# model and a bad question return diagnostics without graph conclusions.
proof 0 "$release" reachability --type emergency-step --type next-step --direction forward --from draft --to release
assert_value warnings.0 'No relationship of type emergency-step occurs in this model.'
assert_value outcome all-goals-reachable
assert_value scope.reported_node_types 0
assert_value nodes 11
proof 0 "$release" dominance --type emergency-step --direction forward --from draft --to release --via review
assert_value scope.relationship_count 0
assert_value outcome unreachable
proof 2 "$release" impact --type next-step --direction forward --from a-submit
assert_value outcome unknown
assert_value diagnostics.0.code PROOF_ARGUMENT
proof 2 "$release" impact --type next-step --direction forward --from unknown-node
assert_value outcome unknown
proof 2 "$release" impact --type misspelled --direction forward --from draft
assert_value outcome unknown
proof 2 "$release" dominance --type next-step --direction forward --from draft --to release
assert_text 'Specify --via ID'
proof 1 "$release/missing.model" impact --type next-step --direction forward --from draft
assert_value outcome unknown
assert_value diagnostics 1

# The same two questions over booking, whose edge and node types differ.
ask_booking_gate() {
    proof 0 "$1" dominance --type navigates --direction forward \
        --from choose-slot --to save-booking --via validate-slot
}
ask_booking_coverage() {
    proof 0 "$1" coverage --type verifies --direction reverse --source-type criterion --target-type test-case
}
booking="$booking_examples/booking.model"
ask_booking_gate "$booking"
assert_value outcome dominated
assert_value path.relationship_ids.2 slot-free
ask_booking_gate "$booking_examples/booking-broken.model"
assert_value outcome bypass
assert_value counterexample.relationship_ids.1 bypass-check
ask_booking_gate "$booking_examples/booking-repaired.model"
assert_value outcome dominated
ask_booking_coverage "$booking"
assert_value outcome gaps
assert_value missing_in_model.0 ac-retry
ask_booking_coverage "$booking_examples/booking-repaired.model"
assert_value outcome covered
assert_value nodes.1.links.0.id retry-flow

printf '%s\n' 'Graph proofs passed for document release and library booking.'
