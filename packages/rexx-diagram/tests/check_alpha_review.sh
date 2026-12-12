#!/bin/sh
# Exercise the installed, offline reviewer on drawings produced by the public CLI.
set -eu
bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd)
tool="$bundle/bin/crexx-diagram"
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-alpha-review.XXXXXX")
cleanup() {
    for dir in first overview corrections square rounded flowing row separate strategy roadmap matrix sparse outside-in transformation invalid; do
        for name in diagram.svg diagram.json diagram.projection.json; do
            file="$scratch/$dir/$name"
            if [ -f "$file" ]; then rm -- "$file"; fi
        done
        if [ -d "$scratch/$dir" ]; then rmdir -- "$scratch/$dir"; fi
    done
    for name in report.json trial.diagram referral.model strategy.png transformation.png; do
        if [ -f "$scratch/$name" ]; then rm -- "$scratch/$name"; fi
    done
    rmdir -- "$scratch"
}
trap cleanup EXIT
cd "$bundle/Referral"
for starter in Referral Shop Booking Graph-proofs; do
    grep -q 'guide KIND' "$bundle/$starter/.agents/skills/crexx-diagram-alpha/SKILL.md"
done
labels=$("$tool" guide labels)
printf '%s\n' "$labels" | grep -q 'every title, label, message and caption'
for kind in graph screen-flow wireframe requirement-trace coverage-matrix strategy strategy-comparison strategy-roadmap roadmap \
    strategy-matrix strategy-transformation strategy-outside-in; do
    guide=$("$tool" guide "$kind")
    case "$guide" in *"$labels") ;; *) exit 1 ;; esac
done
if "$tool" guide unknown; then exit 1; fi
"$tool" guide suite | grep -q 'shared destination'
for selection in current diligence investment rollout delivery external alternatives; do
    suite=$("$tool" guide suite "$selection")
    test "$(printf '%s\n' "$suite" | head -n 1)" = "## $selection"
    test "$(printf '%s\n' "$suite" | grep -c '^## ')" -eq 1
done
if "$tool" guide suite unknown; then exit 1; fi

report="$scratch/report.json"
field() {
    plutil -extract "$1" raw -o - "$report"
}
"$tool" check strategy.diagram
"$tool" draw strategy.diagram "$scratch/strategy"
"$tool" inspect "$scratch/strategy" > "$report"
test "$(field comparison_rows)" -eq 3
test "$(field comparison_rows.0.id)" = status
test "$(field comparison_rows.2.topic)" = Appointments
test "$(field comparison_rows.2.proposed_lines)" -eq 3
"$tool" inspect "$scratch/strategy" --mark contact > "$report"
test "$(field texts.0.text)" = Appointments
test "$(plutil -extract rows.1.id raw -o - "$scratch/strategy/diagram.projection.json")" = missing
"$tool" export "$scratch/strategy" "$scratch/strategy.png" --width 640
sips -g pixelWidth "$scratch/strategy.png" | grep -Eq 'pixelWidth: 640$'
sed '/^item status slot=proposed/d' strategy.diagram > "$scratch/trial.diagram"
if "$tool" draw "$scratch/trial.diagram" "$scratch/invalid" > "$report" 2>&1; then exit 1; fi
grep -q "row 'status' is missing proposed" "$report"
test ! -e "$scratch/invalid"
"$tool" check roadmap.diagram
"$tool" draw roadmap.diagram "$scratch/roadmap"
"$tool" inspect "$scratch/roadmap" > "$report"
test "$(field roadmap_rows)" -eq 3
test "$(field roadmap_rows.0.workstream)" = Progress
test "$(field roadmap_rows.1.later_lines)" -eq 0
test "$(field roadmap_rows.2.now_lines)" -eq 0
test "$(field roadmap_rows.2.next_lines)" -gt 0
test "$(plutil -extract rows.0.next raw -o - "$scratch/roadmap/diagram.projection.json")" = 'Show progress online'
if plutil -extract rows.1.later raw -o - "$scratch/roadmap/diagram.projection.json" >/dev/null 2>&1; then exit 1; fi
sed '/^item missing slot=now/d; /^item missing slot=next/d' roadmap.diagram > "$scratch/trial.diagram"
if "$tool" draw "$scratch/trial.diagram" "$scratch/invalid" > "$report" 2>&1; then exit 1; fi
grep -q "row 'missing' is missing a now, next or later item" "$report"
test ! -e "$scratch/invalid"
for kind in matrix outside-in transformation; do
    "$tool" draw "$kind.diagram" "$scratch/$kind"
    "$tool" inspect "$scratch/$kind" > "$report"
    case "$kind" in
        matrix)
            test "$(field matrix_rows)" -eq 3
            test "$(field matrix_rows.2.measure_lines)" -gt 0
            test "$(plutil -extract columns.1.slot raw -o - "$scratch/matrix/diagram.projection.json")" = aim
            test "$(plutil -extract rows.0.cells.option raw -o - "$scratch/matrix/diagram.projection.json")" = "Online updates" ;;
        outside-in)
            test "$(field outside_in_rows)" -eq 3
            test "$(field outside_in_rows.0.test_lines)" -gt 0
            test "$(field outside_in_rows.1.id)" = missing ;;
        transformation)
            test "$(field milestones)" -eq 7
            test "$(field milestones.0.id)" = '@now:status'
            test "$(field milestones.6.id)" = '@later:contact'
            field milestones.0.anchor_to_dot_pt | awk '$1 > 13 {ok=1} END {exit !ok}'
            "$tool" inspect "$scratch/transformation" --mark '@next:status' > "$report"
            test "$(field label)" = 'Show progress online'
            "$tool" export "$scratch/transformation" "$scratch/transformation.png" --width 640
            sips -g pixelWidth "$scratch/transformation.png" | grep -Eq 'pixelWidth: 640$' ;;
    esac
done
# The roadmap and the alternative view must carry exactly the same work.
planned_rows() {
    plutil -extract rows xml1 -o - "$scratch/$1/diagram.projection.json"
}
test "$(planned_rows roadmap)" = "$(planned_rows transformation)"
# Distinguish a zero from an omitted value even with overlapping slot names.
cat > "$scratch/trial.diagram" <<'MATRIX'
diagram 2 strategy
template matrix
title label="Cost estimate"
item columns slot=id label="Option"
item columns slot=cost label="Total cost"
item columns slot=cost-1 label="First year cost"
item trial slot=id label="Trial"
item trial slot=cost-1 label="0"
MATRIX
"$tool" draw "$scratch/trial.diagram" "$scratch/sparse"
"$tool" inspect "$scratch/sparse" > "$report"
test "$(field matrix_rows.0.id_lines)" -eq 1
test "$(field matrix_rows.0.cost_lines)" -eq 0
test "$(field matrix_rows.0.cost-1_lines)" -eq 1
test "$(plutil -extract rows.0.cells.cost-1 raw -o - "$scratch/sparse/diagram.projection.json")" = 0
sed '/^item status slot=test/d' outside-in.diagram > "$scratch/trial.diagram"
if "$tool" draw "$scratch/trial.diagram" "$scratch/invalid" > "$report" 2>&1; then exit 1; fi
grep -q "row 'status' is missing test" "$report"
test ! -e "$scratch/invalid"
for name in first overview corrections; do
    "$tool" draw "$name.diagram" "$scratch/$name"
    "$tool" inspect "$scratch/$name" > "$report"
    case "$name" in
        first)
            test "$(field edges.0.source.id)" = clinic
            test "$(field edges.0.target.id)" = booking ;;
        overview) test "$(field edge_count)" -eq 2 ;;
        corrections) test "$(field edge_count)" -eq 5 ;;
    esac
    if grep -q '"dogleg"' "$report"; then exit 1; fi
done
cp referral.model "$scratch/"
for style in square rounded flowing; do
    sed -e "s/style=rounded/style=$style/" -e 's/ask width=144/ask width=120/' corrections.diagram > "$scratch/trial.diagram"
    "$tool" draw "$scratch/trial.diagram" "$scratch/$style"
    "$tool" inspect "$scratch/$style" --edge incomplete > "$report"
    test "$(field routing_skeleton_bends)" -eq 2
    test "$(field dogleg.axis)" = x
    test "$(field dogleg.offset_pt)" -eq 12
    test "$(field dogleg.style)" = "$style"
    test "$(field dogleg.status)" = compare
done
# A short step joining two centred ports warrants a comparison in either axis.
sed 's/pin offer x=472 y=0/pin offer x=472 y=8/' corrections.diagram > "$scratch/trial.diagram"
"$tool" draw "$scratch/trial.diagram" "$scratch/row"
"$tool" inspect "$scratch/row" --edge ready > "$report"
test "$(field dogleg.axis)" = y
test "$(field dogleg.offset_pt)" -eq 8
# The same shape can be intentional when ports have distinct roles.
sed 's/port ask-in node=ask side=north/port ask-in node=ask side=north percent=40/' corrections.diagram > "$scratch/trial.diagram"
"$tool" draw "$scratch/trial.diagram" "$scratch/separate"
"$tool" inspect "$scratch/separate" --edge incomplete > "$report"
test "$(field routing_skeleton_bends)" -eq 2
if grep -q '"dogleg"' "$report"; then exit 1; fi

for model in referral shortcut; do
    "$tool" proof "$model.model" dominance --direction forward --type next-step \
        --from receive --to offer --via check-details > "$report"
    if [ "$model" = referral ]; then
        test "$(field outcome)" = dominated
    else
        test "$(field outcome)" = bypass
        test "$(field path.relationship_ids.0)" = shortcut
    fi
done
echo RXDIAGRAM_ALPHA_REVIEW_OK
