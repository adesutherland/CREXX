#!/bin/sh
# Check strategic traceability through the offline alpha entry point.
set -eu
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR

bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
referral="$bundle/Referral"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-strategy-proof.XXXXXXXX")

cleanup() {
    for name in strategy.model parallel.model wrong-endpoint.model wrong-direction.model dangling.model; do
        if [ -e "$scratch/$name" ]; then unlink "$scratch/$name"; fi
    done
    rmdir "$scratch"
}
trap cleanup EXIT

fail() {
    printf '%s\n' "$1" "${result-}" >&2
    exit 1
}

proof() {
    expected=$1
    shift
    if result=$("$tool" proof "$@"); then status=0; else status=$?; fi
    [ "$status" = "$expected" ] || fail "Expected exit $expected, got $status for $*"
}

field() {
    printf '%s\n' "$result" | plutil -extract "$1" raw -o - -- -
}

assert_value() {
    actual=$(field "$1") || fail "Expected JSON value at $1"
    [ "$actual" = "$2" ] || fail "$1 expected $2, got $actual"
}

assert_gap() {
    assert_value "gaps.$1.id" "$2"
    assert_value "gaps.$1.code" "$3"
}

assert_rejected() {
    assert_value outcome unknown
    assert_value diagnostics.0.code "$1"
    if field hypotheses >/dev/null 2>&1; then fail "Invalid model returned conclusions"; fi
}

proof 0 "$referral/strategy-gaps.model" strategy
assert_value outcome gaps
assert_value gaps 10
assert_gap 0 contact-hypothesis hypothesis-without-observation
assert_gap 1 contact-hypothesis hypothesis-without-support
assert_gap 2 missing-hypothesis hypothesis-without-support
assert_gap 3 status-hypothesis hypothesis-conflicting-evidence
assert_gap 4 contact-action intervention-without-hypothesis
assert_gap 5 contact-action intervention-without-outcome
assert_gap 6 contact-outcome outcome-without-intervention
assert_gap 7 contact-outcome outcome-without-measure
assert_gap 8 missing-action intervention-unsupported-hypothesis
assert_gap 9 status-action intervention-unsupported-hypothesis
assert_value hypotheses.2.supports.0.id status-supports
assert_value hypotheses.2.contradicts.0.id status-contradicts
assert_value hypotheses.2.contradicts.0.from status-reassurance
assert_value gaps.9.assumption.id status-addresses

proof 0 "$referral/strategy.model" strategy
assert_value operation strategy
assert_value scope.graph complete-model
assert_value scope.direction forward
assert_value scope.relationship_count 16
assert_value outcome traced
assert_value gaps 0
assert_value hypotheses.2.id status-hypothesis
assert_value hypotheses.2.observation_count 2
assert_value hypotheses.2.suggests.0.id status-repeat-suggests
assert_value hypotheses.2.suggests.1.from status-observation
assert_value hypotheses.2.supports.0.id status-supports

# Read from an intended result to its implementing action, assumption and
# proposed measure using the endpoints of the authored links.
assert_value outcomes.0.id contact-outcome
assert_value outcomes.0.delivers.0.id contact-delivers
assert_value outcomes.0.delivers.0.from contact-action
assert_value outcomes.0.tracks.0.id contact-tracks
assert_value outcomes.0.tracks.0.from contact-measure
assert_value outcomes.0.tracks.0.to contact-outcome
assert_value interventions.0.id contact-action
assert_value interventions.0.addresses.0.to contact-hypothesis
assert_value hypotheses.0.id contact-hypothesis
assert_value hypotheses.0.supports.0.id contact-supports
assert_value hypotheses.0.supports.0.source.line 50
[ "$(basename "$(field hypotheses.0.supports.0.source.path)")" = strategy.model ] ||
    fail "Expected a model source span"

# Import the complete strategy. A second authored witness from the same
# observation counts once, and an unrelated edge does not affect the report.
cp "$referral/strategy.model" "$scratch/strategy.model"
cat > "$scratch/parallel.model" <<'MODEL'
model 2 parallel
use "strategy.model"
suggests extra-status-suggests from=status-observation to=status-hypothesis
edge unrelated from=contact-action to=status-outcome
MODEL
proof 0 "$scratch/parallel.model" strategy
assert_value scope.relationship_count 17
assert_value outcome traced
assert_value hypotheses.2.observation_count 2
assert_value hypotheses.2.suggests 3
assert_value hypotheses.2.suggests.0.id extra-status-suggests
assert_value outcomes.2.delivers 1

# Ordinary model validation accepts a relationship without endpoint
# constraints. The strategy question still requires the prescribed direction.
cat > "$scratch/wrong-endpoint.model" <<'MODEL'
model 2 wrong-endpoint
type intervention meta=node
type hypothesis meta=node
type addresses meta=relationship
intervention proposal
hypothesis explanation
addresses reversed from=explanation to=proposal
MODEL
proof 1 "$scratch/wrong-endpoint.model" strategy
assert_rejected PROOF_STRATEGY_ENDPOINT
assert_value diagnostics.0.id reversed
assert_value diagnostics.0.source.line 7

cat > "$scratch/wrong-direction.model" <<'MODEL'
model 2 wrong-direction
type hypothesis meta=node
type addresses meta=relationship symmetric=true
hypothesis explanation
MODEL
proof 1 "$scratch/wrong-direction.model" strategy
assert_rejected PROOF_STRATEGY_TYPE
assert_value diagnostics.0.id addresses
assert_value diagnostics.0.source.line 3

cat > "$scratch/dangling.model" <<'MODEL'
model 2 dangling
type hypothesis meta=node
type supports meta=relationship
hypothesis explanation
supports rejected from=absent to=explanation
MODEL
proof 1 "$scratch/dangling.model" strategy
assert_rejected D10_UNKNOWN_ENDPOINT
assert_value diagnostics.0.line 5
proof 1 "$referral/referral.model" strategy
assert_rejected PROOF_STRATEGY_EMPTY
proof 2 "$referral/strategy.model" strategy --direction reverse
assert_rejected PROOF_ARGUMENT

printf '%s\n' 'Strategy proof passed for referral gaps and traceability.'
