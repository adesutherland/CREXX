#!/bin/sh
# Exercise the public app against independently constructed cREXX fixtures.
set -eu
tool=${1:?public crexx-diagram path required}
vm=${2:?rxvm path required}
image=${3:?linked inspection_matrix image required}
mode=${4:-deep}
case "$mode" in smoke|deep) ;; *) exit 2 ;; esac
cmake_program=${5:-$(command -v cmake)}
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH CREXX_DIAGRAM_FORGED DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-inspection-matrix.XXXXXXXX")
cleanup() {
    if [ -d "$scratch" ] && [ -O "$scratch" ] && [ ! -L "$scratch" ]; then
        "$cmake_program" -E remove_directory "$scratch"
    fi
}
trap cleanup EXIT
export HOME="$scratch/home"
mkdir "$HOME"
cd "$scratch"

field() { plutil -extract "$2" raw -o - "$1"; }
fail() { printf 'Inspection matrix %s: %s\n' "$case_id" "$*" >&2; exit 1; }
equal() {
    actual=$(field "$1" "$2") || fail "missing $2 in $1"
    [ "$actual" = "$3" ] || fail "$2 expected $3, got $actual"
}
find_kind() {
    # The public finding array is small. Return the unique matching index.
    report=$1
    kind=$2
    index=0
    found=
    total=$(field "$report" findings) || return 2
    while [ "$index" -lt "$total" ]; do
        if [ "$(field "$report" "findings.$index.kind")" = "$kind" ]; then
            [ -z "$found" ] || return 2
            found=$index
        fi
        index=$((index + 1))
    done
    [ -n "$found" ] || return 1
    printf 'findings.%s\n' "$found"
}

require_intrusion() {
    finding=$(find_kind "$1" caption-crosses-branch) || return 1
    equal "$1" "$finding.relationship" caption
    equal "$1" "$finding.competing_relationship" branch
    equal "$1" "$finding.source" fork
    equal "$1" "$finding.target" receipt
    equal "$1" "$finding.competing_target" rejection
}

check_intrusion_geometry() {
    finding=$(find_kind "$1" caption-crosses-branch) || fail "missing unique intrusion in $1"
    # Values independently derived by applying each reflection to the four
    # caption corners, then scaling the enclosing rectangle by width/180.
    case "$direction" in
        1) expected_bounds='75 40 20 10' ;;
        2) expected_bounds='85 40 20 10' ;;
        3) expected_bounds='40 75 10 20' ;;
        4) expected_bounds='40 85 10 20' ;;
        *) fail "invalid direction $direction" ;;
    esac
    awk -v w="$width" -v bounds="$expected_bounds" \
        -v x="$(field "$1" "$finding.caption_bounds_px.0")" -v y="$(field "$1" "$finding.caption_bounds_px.1")" \
        -v dx="$(field "$1" "$finding.caption_bounds_px.2")" -v dy="$(field "$1" "$finding.caption_bounds_px.3")" '
        function matches(actual, expected, difference) {
            difference = actual - expected * w / 180
            return difference >= -.00001 && difference <= .00001
        }
        BEGIN { split(bounds, b); exit !(matches(x,b[1]) && matches(y,b[2]) && matches(dx,b[3]) && matches(dy,b[4])) }' \
        || fail "fitted caption rectangle differs after reflection or translation in $1"
}

check_geometry_report() {
    equal "$1" width_px "$width"
    equal "$1" route_count 2
    case "$expected" in
        finding)
            require_intrusion "$1" || fail "missing unique caption intrusion in $1"
            check_intrusion_geometry "$1"
            count=1 ;;
        clear|uncertain|unsupported) count=0 ;;
        *) fail "unrecognized expected outcome $expected" ;;
    esac
    if [ "$case_id" = below-size ]; then
        count=2
        size=$(find_kind "$1" small-caption-bounds) || fail "missing unique finding below the size threshold"
        equal "$1" "$size.relationship" caption
    fi
    equal "$1" findings "$count"
    if [ "$expected" = unsupported ]; then
        equal "$1" measured_route_count 1
        equal "$1" unmeasured_routes 1
        equal "$1" unmeasured_routes.0 branch
    else
        equal "$1" measured_route_count 2
    fi
    case "$expected" in
        uncertain|unsupported)
            equal "$1" coverage_complete false
            equal "$1" unresolved_caption_relationships 1
            equal "$1" unresolved_caption_relationships.0 caption ;;
    esac
}

"$vm" --no-autoload "$image" -a "$mode" > matrix
row_count=0
while read -r case_id direction width expected geometry; do
    row_count=$((row_count + 1))
    printf '%s\n' "$geometry" > "$case_id.json"
    "$tool" assess "$case_id.json" --width "$width" > "$case_id.full"
    check_geometry_report "$case_id.full"
    equal "$case_id.full" caption_count 1
    case "$expected" in
        uncertain|unsupported) equal "$case_id.full" caption_measurement_complete false ;;
        *) equal "$case_id.full" caption_measurement_complete true ;;
    esac
    case "$case_id" in
        intrusion|boundary|unsupported)
            "$tool" assess "$case_id.json" --width "$width" --compact > "$case_id.compact"
            check_geometry_report "$case_id.compact" ;;
    esac
done < matrix
case_id=matrix
if [ "$mode" = smoke ]; then rows=3; else rows=26; fi
[ "$row_count" -eq "$rows" ] || fail "expected $rows generated cases, got $row_count"

# Model a disabled detection at the public report boundary. The exact same
# gate must reject valid JSON missing the finding, even though both routes
# still report measured and their IDs and geometry have not been changed.
case_id=disabled-branch-finding
cp intrusion.full disabled.json
slot=$(find_kind disabled.json caption-crosses-branch) || fail "missing original finding"
plutil -remove "$slot" disabled.json
equal disabled.json measured_route_count 2
if require_intrusion disabled.json; then fail "gate accepted a dropped finding"; fi

check_association() {
    equal "$1" publication.associations 1
    equal "$1" publication.associations.0.id check
    equal "$1" publication.associations.0.owner_kind edge
    equal "$1" publication.associations.0.status "$2"
    case "$2" in
        finding)
            equal "$1" publication.associations.0.reason far-from-own-segment
            association=$(find_kind "$1" caption-association) || fail "missing unique caption association finding"
            equal "$1" "$association.id" check ;;
        pass|unmeasured)
            if find_kind "$1" caption-association >/dev/null; then fail "unexpected caption association finding"
            else [ "$?" -eq 1 ] || fail "invalid caption association findings"
            fi ;;
    esac
}

draw_case() {
    case_id=$1-$2
    "$vm" --no-autoload "$image" -a diagram "$1" > "$case_id.diagram"
    "$tool" draw "$case_id.diagram" "$case_id" --connectors "$2" > "$case_id.draw"
    "$tool" assess "$case_id" --width 640 --aesthetics > "$case_id.full"
    check_association "$case_id.full" "$3"
    "$tool" inspect "$case_id" --edge check > "$case_id.edge"
    equal "$case_id.edge" source.id a
    equal "$case_id.edge" source.port out
    equal "$case_id.edge" target.id b
    equal "$case_id.edge" target.port in
    case "$1" in
        right|left|up|down|wide|short)
            equal "$case_id.edge" routing_skeleton_bends 0
            case "$1" in wide) length=150 ;; *) length=66 ;; esac
            equal "$case_id.edge" routing_skeleton_length_pt "$length"
            case "$1" in
                right|short) start='104 52' end='170 52' ;;
                left) start='170 52' end='104 52' ;;
                up) start='52 170' end='52 104' ;;
                down) start='52 104' end='52 170' ;;
                wide) start='104 52' end='254 52' ;;
            esac
            [ "$(field "$case_id.edge" path.0.1) $(field "$case_id.edge" path.0.2)" = "$start" ] || fail "moved start pin or port"
            [ "$(field "$case_id.edge" path.1.1) $(field "$case_id.edge" path.1.2)" = "$end" ] || fail "moved end pin or port" ;;
        offset|obstructed)
            bends=2
            if [ "$1" = obstructed ]; then bends=4; fi
            equal "$case_id.edge" routing_skeleton_bends "$bends"
            command=L
            if [ "$2" != square ]; then command=C; fi
            equal "$case_id.edge" path.2.0 "$command" ;;
    esac
}

draw_case right square finding
draw_case wide square pass
if [ "$mode" = deep ]; then
    draw_case left rounded finding
    draw_case up square pass
    draw_case down flowing pass
    draw_case short square pass
    draw_case offset square pass
    draw_case offset rounded pass
    draw_case obstructed flowing pass

    case_id=right-compact
    "$tool" assess right-square --width 640 --aesthetics --compact > right.compact
    check_association right.compact finding
    case_id=missing-publication
    cp right-square/diagram.json detached.json
    "$tool" assess detached.json --width 640 --aesthetics > detached.full
    equal detached.full publication.status unmeasured
    equal detached.full publication.reason missing-svg
    equal detached.full coverage_complete false
    check_association detached.full unmeasured
    equal detached.full publication.associations.0.reason missing-svg
fi
printf 'RXDIAGRAM_INSPECTION_MATRIX_OK %s\n' "$mode"
