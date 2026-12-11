#!/bin/sh
# Check the installed public model command and cross-view edits without Python.
set -eu

bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd -P)
test_dir=$(cd "$(dirname "$0")" && pwd -P)
tool="$bundle/bin/crexx-diagram"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-booking-model.XXXXXX")
trap 'find "$scratch" -depth -delete' EXIT
trap 'exit 1' HUP INT TERM
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
cp -R "$bundle/Booking" "$scratch/Booking with spaces"
cd "$scratch/Booking with spaces"
project=$PWD

field() {
    plutil -extract "$2" raw -o - "$1"
}

named_path() (
    collection=$2
    count=$(field "$1" "$collection")
    i=0
    while [ "$i" -lt "$count" ]; do
        key="$collection.$i"
        if [ "$(field "$1" "$key.id")" = "$3" ]; then
            printf '%s\n' "$key"
            return
        fi
        i=$((i + 1))
    done
    printf 'Missing %s ID %s in %s\n' "$collection" "$3" "$1" >&2
    return 1
)

expect_edge() (
    key=$(named_path "$1" relationships "$2")
    test "$(field "$1" "$key.type")" = "$3"
    test "$(field "$1" "$key.direction")" = "${6:-directed}"
    test "$(field "$1" "$key.from")" = "$4"
    test "$(field "$1" "$key.to")" = "$5"
)

"$tool" model booking.model > good.json
test "$(field good.json diagnostics)" = 0
test "$(field good.json nodes)" = 16
test "$(field good.json relationships)" = 17
for pair in choose-slot:screen confirm-button:control validate-slot:action req-available:requirement ac-check-slot:criterion test-free-slot:test-case; do
    key=$(named_path good.json nodes "${pair%%:*}")
    test "$(field good.json "$key.type")" = "${pair#*:}"
done
expect_edge good.json review-confirm contains review-booking confirm-button
expect_edge good.json submit-review navigates review-booking validate-slot
expect_edge good.json slot-taken navigates validate-slot slot-unavailable
expect_edge good.json save-needs-check depends-on save-booking validate-slot
expect_edge good.json check-criterion specifies req-available ac-check-slot
expect_edge good.json enforce-check satisfies validate-slot ac-check-slot
expect_edge good.json offer-retry satisfies change-slot-button ac-retry
expect_edge good.json reject-taken verifies test-slot-taken ac-check-slot
navigates=$(named_path good.json types navigates)
test "$(field good.json "$navigates.from_types.0")" = screen
test "$(field good.json "$navigates.from_types.1")" = action
verifies=$(named_path good.json types verifies)
test "$(field good.json "$verifies.to_types.0")" = criterion

"$tool" model booking-broken.model > broken.json
test "$(field broken.json relationships)" = 18
expect_edge broken.json bypass-check navigates review-booking save-booking
"$tool" model booking-repaired.model > repaired.json
test "$(field repaired.json nodes)" = 17
test "$(field repaired.json relationships)" = 18
expect_edge repaired.json retry-flow verifies test-retry ac-retry

# The same profile works under an import alias and a second alias resolves to
# the same canonical type ID as the first.
cat > aliases.model <<'EOF'
model 2 aliases
use "booking.model" as=library
use "./booking.model" as=mirror
type connects meta=relationship symmetric=true from-types=mirror.screen to-types=library.control
connects selection from=mirror.choose-slot to=library.slot-picker
type groups meta=containment from-types=library.screen
action audit
groups owns-audit from=library.choose-slot to=audit
EOF
"$tool" model aliases.model > aliases.json
test "$(field aliases.json nodes)" = 17
test "$(field aliases.json relationships)" = 19
expect_edge aliases.json selection connects library.choose-slot library.slot-picker symmetric
expect_edge aliases.json owns-audit groups library.choose-slot audit
connects=$(named_path aliases.json types connects)
test "$(field aliases.json "$connects.from_types.0")" = library.screen

cp "$test_dir/fixtures/booking-invalid.fixture" invalid.model
status=0
"$tool" model invalid.model > invalid.json || status=$?
test "$status" = 1
test "$(field invalid.json nodes)" = 0
test "$(field invalid.json diagnostics)" = 6

expect_diagnostic() (
    width=${#2}
    # An empty quoted field reports both quotes.
    if [ "$width" -eq 0 ]; then width=2; fi
    end=$(($4 + width))
    for i in 0 1 2 3 4 5; do
        key="diagnostics.$i"
        if [ "$(field invalid.json "$key.code")" = "$1" ] &&
           [ "$(field invalid.json "$key.token")" = "$2" ]; then
            test "$(field invalid.json "$key.path")" = "$project/invalid.model"
            test "$(field invalid.json "$key.line")" = "$3"
            test "$(field invalid.json "$key.column")" = "$4"
            test "$(field invalid.json "$key.end_column")" = "$end"
            if [ "$#" -eq 5 ]; then
                test "$(field invalid.json "$key.expected")" = "$5"
                test "$(field invalid.json "$key.related.0.path")" = "$project/booking-vocabulary.model"
            fi
            return
        fi
    done
    printf 'Missing diagnostic %s for %s\n' "$1" "$2" >&2
    return 1
)

expect_diagnostic D10_ENDPOINT_TYPE ac-retry 3 24 test-case
expect_diagnostic D10_ENDPOINT_TYPE test-slot-taken 3 36 criterion
expect_diagnostic UNKNOWN_FIELD labl 4 21
expect_diagnostic D10_UNKNOWN_ENDPOINT_TYPE ac-check-slot 5 48
expect_diagnostic D10_EMPTY_ENDPOINT_TYPES '' 6 48
expect_diagnostic D10_ENDPOINT_TYPE_CONTEXT action 7 37

check_labels() (
    for kind in requirement-trace coverage-matrix; do
        output="$1-$kind"
        "$tool" draw "views/$kind-polished.diagram" "$output"
        projection="$output/diagram.projection.json"
        key=$(named_path "$projection" nodes ac-check-slot)
        test "$(field "$projection" "$key.label")" = "$2"
        grep -q "$3" "$output/diagram.svg"
    done
)

check_labels before 'Recheck before saving' Recheck
sed 's/label="Recheck before saving"/label="Revalidate slot before save"/' booking.model > edited.model
mv edited.model booking.model
check_labels after 'Revalidate slot before save' Revalidate
