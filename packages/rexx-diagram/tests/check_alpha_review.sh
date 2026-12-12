#!/bin/sh
# Exercise the installed, offline reviewer on drawings produced by the public CLI.
set -eu
bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd)
tool="$bundle/bin/crexx-diagram"
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
scratch=$(mktemp -d "${TMPDIR:-/tmp}/diagram-alpha-review.XXXXXX")
cleanup() {
    for dir in first overview corrections square rounded flowing row separate; do
        for name in diagram.svg diagram.json diagram.projection.json; do
            file="$scratch/$dir/$name"
            if [ -f "$file" ]; then rm -- "$file"; fi
        done
        if [ -d "$scratch/$dir" ]; then rmdir -- "$scratch/$dir"; fi
    done
    for name in report.json trial.diagram referral.model; do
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
for kind in graph screen-flow wireframe requirement-trace coverage-matrix; do
    guide=$("$tool" guide "$kind")
    case "$guide" in *"$labels") ;; *) exit 1 ;; esac
done
if "$tool" guide unknown; then exit 1; fi

report="$scratch/report.json"
field() {
    plutil -extract "$1" raw -o - "$report"
}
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
