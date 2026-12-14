#!/bin/sh
# Run the same logical ownership oracles against the staged RXVM and RXForge commands.
set -eu
bundle=$(cd "$1" && pwd -P)
tool="$bundle/bin/crexx-diagram"
examples=$(cd "$(dirname "$0")/../examples" && pwd -P)
export PATH=/usr/bin:/bin
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-owned-marks.XXXXXXXX")
cleanup() {
    if [ -d "$work" ] && [ ! -L "$work" ]; then
        find "$work" \( -type f -o -type l \) -exec unlink {} \;
        find "$work" -depth -type d -exec rmdir {} \;
    fi
}
trap cleanup EXIT
cd "$work"
export HOME="$work"

field() { plutil -extract "$2" raw -o - "$1"; }
json() { plutil -extract "$2" json -o - "$1"; }

record() {
    count=$(field "$1" "$2")
    index=0
    while [ "$index" -lt "$count" ]; do
        if [ "$(field "$1" "$2.$index.$4")" = "$3" ]; then
            printf '%s.%s\n' "$2" "$index"
            return
        fi
        index=$((index + 1))
    done
    printf 'Missing %s %s in %s\n' "$2" "$3" "$1" >&2
    return 1
}

near() {
    awk -v actual="$(field "$1" "$2")" -v expected="$3" \
        'BEGIN { exit (actual - expected < -0.000001 || actual - expected > 0.000001) }'
}

pair() {
    # IDs in this fixture do not contain quotes or shell pattern characters.
    json "$1" ownership.intended_contacts | tr -d '[:space:]' | \
        grep -Eq "\"routes\":\[\"$2\",\"$3\"\]|\"routes\":\[\"$3\",\"$2\"\]"
}

shared() {
    count=$(field "$1" shared_runs)
    index=0
    while [ "$index" -lt "$count" ]; do
        first=$(field "$1" "shared_runs.$index.routes.0")
        second=$(field "$1" "shared_runs.$index.routes.1")
        if { [ "$first" = "$2" ] && [ "$second" = "$3" ]; } || { [ "$second" = "$2" ] && [ "$first" = "$3" ]; }; then
            test "$(field "$1" "shared_runs.$index.declared_trunk")" = "$4"
            return
        fi
        index=$((index + 1))
    done
    return 1
}

"$tool" draw "$bundle/Palette/Planning/archimate-library.diagram" arch
"$tool" assess arch --width 640 --compact > arch.json
test "$(field arch.json ownership.symbols)" = 3
dot=$(record arch.json ownership.symbols @dot-branch-assistant id)
triangle=$(record arch.json ownership.symbols @triangle-checkout-lending id)
test "$(field arch.json "$dot.owner")" = branch
test "$(field arch.json "$dot.member_ids")" = 5
test "$(field arch.json "$dot.valid")" = true
test "$(field arch.json "$triangle.owner")" = lending
test "$(field arch.json "$triangle.member_ids")" = 3
test "$(field arch.json "$triangle.valid")" = true
pair arch.json branch-assistant @dot-branch-assistant-1
pair arch.json checkout-lending @triangle-checkout-lending-c
pair arch.json @triangle-checkout-lending-a @triangle-checkout-lending-b
if pair arch.json checkout-lending @triangle-checkout-lending-a; then exit 1; fi
if pair arch.json assistant-checkout @dot-branch-assistant-3; then exit 1; fi

cat > symbols-profile.json <<'JSON'
{"version":1,"id":"symbol-policy","roles":{},"rules":[
{"id":"assignment","group":"required","metric":"symbol_structure","args":["@dot-branch-assistant"],"op":"eq","threshold":0},
{"id":"realization","group":"required","metric":"symbol_structure","args":["@triangle-checkout-lending"],"op":"eq","threshold":0},
{"id":"published","group":"traceability","metric":"assignment_dot_extent","args":["@dot-branch-assistant",640],"op":"ge","threshold":4},
{"id":"thumbnail","group":"traceability","metric":"assignment_dot_extent","args":["@dot-branch-assistant",64],"op":"ge","threshold":4}]}
JSON
"$tool" scorecard symbols-profile.json arch > score.json
test "$(field score.json groups.required.passed)" = 2
test "$(field score.json rules.2.status)" = pass
test "$(field score.json rules.3.status)" = fail
extent=$(field arch/diagram.json bounds.2)
expected=$(awk -v width="$extent" 'BEGIN { print 9.5 * 640 / width }')
awk -v actual="$(field score.json rules.2.value)" -v wanted="$expected" \
    'BEGIN { exit (actual-wanted < -0.00001 || actual-wanted > 0.00001) }'

cp arch/diagram.json missing.json
# Remove the whole symbol; its shaft still establishes the expected five members.
for suffix in 1 2 3 4 5; do
    member=$(record missing.json spans "@dot-branch-assistant-$suffix" id)
    plutil -remove "$member" -- missing.json
done
"$tool" assess missing.json --width 640 > missing-report.json
dot=$(record missing-report.json ownership.symbols @dot-branch-assistant id)
test "$(field missing-report.json "$dot.issues")" = 5
test "$(field missing-report.json "$dot.member_ids")" = 0
if pair missing-report.json branch-assistant @dot-branch-assistant-3; then exit 1; fi
"$tool" scorecard symbols-profile.json missing.json > missing-score.json
test "$(field missing-score.json rules.0.status)" = fail
test "$(field missing-score.json rules.2.status)" = unmeasured

# The earlier horizontal assignment dot used five horizontal bands, spaced
# one point apart, whose half-lengths were 1.5, 2, 2.5, 2 and 1.5 points.
cp arch/diagram.json legacy.json
shaft=$(record legacy.json spans branch-assistant id)
x=$(field legacy.json "$shaft.points.0.0")
y=$(field legacy.json "$shaft.points.0.1")
owner=$(record legacy.json nodes branch id)
origin_x=$(field legacy.json "$owner.x")
origin_y=$(field legacy.json "$owner.y")
for band in 1 2 3 4 5; do
    member=$(record legacy.json spans "@dot-branch-assistant-$band" id)
    set -- $(awk -v x="$x" -v y="$y" -v ox="$origin_x" -v oy="$origin_y" -v band="$band" '
        BEGIN {
            split("1.5 2 2.5 2 1.5", radius)
            a=x+3-radius[band]; b=x+3+radius[band]; h=y+band-3
            printf "[[%.17g,%.17g],[%.17g,%.17g]] [%.17g,%.17g] [%.17g,%.17g]", a,h,b,h,a-ox,h-oy,b-ox,h-oy
        }')
    plutil -replace "$member.points" -json "$1" -- legacy.json
    plutil -replace "$member.source_offset" -json "$2" -- legacy.json
    plutil -replace "$member.target_offset" -json "$3" -- legacy.json
    plutil -remove "$member.stroke_width" -- legacy.json
done
"$tool" assess legacy.json --width 640 > legacy-report.json
dot=$(record legacy-report.json ownership.symbols @dot-branch-assistant id)
test "$(field legacy-report.json "$dot.valid")" = true
pair legacy-report.json branch-assistant @dot-branch-assistant-3
if pair legacy-report.json branch-assistant @dot-branch-assistant-2; then exit 1; fi
plutil -insert "$member.stroke_width" -float 3.08673711421261 -- legacy.json
"$tool" assess legacy.json --width 640 > mixed-report.json
case "$(field mixed-report.json "$dot.issues.0")" in *width*supported*construction*) ;; *) exit 1 ;; esac
if pair mixed-report.json branch-assistant @dot-branch-assistant-3; then exit 1; fi

cp arch/diagram.json absent-shaft.json
cp arch/diagram.projection.json absent-shaft.projection.json
shaft=$(record absent-shaft.json spans checkout-lending id)
plutil -remove "$shaft" -- absent-shaft.json
"$tool" assess absent-shaft.json --width 640 > absent-shaft-report.json
triangle=$(record absent-shaft-report.json ownership.symbols @triangle-checkout-lending id)
test "$(field absent-shaft-report.json "$triangle.owner")" = lending
case "$(field absent-shaft-report.json "$triangle.issues.0")" in *shaft*missing*) ;; *) exit 1 ;; esac

cp arch/diagram.json damage.json
member=$(record damage.json spans @dot-branch-assistant-3 id)
# Translate a stroke and both of its local offsets. An offset-only check passes.
shifted_point() {
    awk -v x="$(field damage.json "$1.0")" -v y="$(field damage.json "$1.1")" \
        'BEGIN { printf "[%.17g,%.17g]", x, y + 5 }'
}
plutil -replace "$member.points" -json "[$(shifted_point "$member.points.0"),$(shifted_point "$member.points.1")]" -- damage.json
plutil -replace "$member.source_offset" -json "$(shifted_point "$member.source_offset")" -- damage.json
plutil -replace "$member.target_offset" -json "$(shifted_point "$member.target_offset")" -- damage.json
member=$(record damage.json spans @triangle-checkout-lending-c id)
plutil -replace "$member.source" -string checkout -- damage.json
"$tool" assess damage.json --width 640 > damage-report.json
dot=$(record damage-report.json ownership.symbols @dot-branch-assistant id)
triangle=$(record damage-report.json ownership.symbols @triangle-checkout-lending id)
test "$(field damage-report.json ownership.symbols)" = 3
case "$(field damage-report.json "$dot.issues.0")" in *detached*distorted*) ;; *) exit 1 ;; esac
case "$(field damage-report.json "$triangle.issues.0")" in *foreign*stroke*) ;; *) exit 1 ;; esac
if pair damage-report.json branch-assistant @dot-branch-assistant-3; then exit 1; fi
if pair damage-report.json checkout-lending @triangle-checkout-lending-c; then exit 1; fi

"$tool" draw "$bundle/Palette/UML/class.uml" class
"$tool" assess class --width 640 > class.json
triangle=$(record class.json ownership.symbols student-member id)
test "$(field class.json "$triangle.owner")" = member
test "$(field class.json "$triangle.valid")" = true
"$tool" draw "$bundle/Palette/UML/component.uml" component
cp component/diagram.json component-damage.json
member=$(record component-damage.json spans service-lending/tip-right id)
plutil -remove "$member" -- component-damage.json
"$tool" assess component-damage.json --width 640 > component.json
triangle=$(record component.json ownership.symbols service-lending id)
test "$(field component.json "$triangle.owner")" = lending
case "$(field component.json "$triangle.issues.0")" in *Missing*service-lending/tip-right*) ;; *) exit 1 ;; esac

"$tool" draw "$bundle/Palette/Planning/org-chart.diagram" org
"$tool" assess org --width 640 > org.json
group=$(record org.json ownership.reporting_groups director manager)
test "$(field org.json "$group.common_bar")" = true
near org.json "$group.separation_pt" 0
pair org.json access-line collections-line
if pair org.json access-line archives-line; then exit 1; fi

# The earlier Library organisation layout split its bar on three heights and
# left the report under the middle of the row thirteen points off-centre.
cat > split.json <<'JSON'
{"version":1,"units":"pt","orientation":"x-right-y-down","bounds":[0,0,1280,160],
 "nodes":[
   {"id":"director","shape":"org-role","x":328,"y":0,"width":40,"height":40},
   {"id":"access","shape":"org-role","x":63.5,"y":92,"width":40,"height":40},
   {"id":"collections","shape":"org-role","x":315,"y":92,"width":40,"height":40},
   {"id":"programmes","shape":"org-role","x":579.5,"y":92,"width":40,"height":40}],
 "edges":[
   {"id":"access-line","source":"access","target":"director","source_port":"manager","target_port":"reports","head":"none",
    "path":[["M",83.5,92],["L",83.5,64],["L",348,64],["L",348,40]]},
   {"id":"collections-line","source":"collections","target":"director","source_port":"manager","target_port":"reports","head":"none",
    "path":[["M",335,92],["L",335,68],["L",348,68],["L",348,40]]},
   {"id":"programmes-line","source":"programmes","target":"director","source_port":"manager","target_port":"reports","head":"none",
    "path":[["M",599.5,92],["L",599.5,66],["L",348,66],["L",348,40]]}]}
JSON
cat > org-profile.json <<'JSON'
{"version":1,"id":"reporting-policy","roles":{},"rules":[
{"id":"shape","group":"required","metric":"reporting_branch_shape","args":["director"],"op":"eq","threshold":0},
{"id":"bar","group":"composition","metric":"reporting_bar_split","args":["director",640],"op":"le","threshold":1},
{"id":"jog","group":"composition","metric":"reporting_central_jog","args":["collections-line",640],"op":"le","threshold":1}]}
JSON
"$tool" scorecard org-profile.json org > org-score.json
test "$(field org-score.json groups.composition.passed)" = 2
"$tool" scorecard org-profile.json split.json > split-score.json
test "$(field split-score.json groups.composition.failed)" = 2
near split-score.json rules.1.value 2
near split-score.json rules.2.value 6.5
near split-score.json rules.1.evidence.separation_pt 4
near split-score.json rules.2.evidence.jog_width_pt 13
cp split.json incomplete.json
plutil -remove edges.0.path -- incomplete.json
plutil -remove edges.2.path -- incomplete.json
"$tool" scorecard org-profile.json incomplete.json > incomplete-score.json
test "$(field incomplete-score.json rules.0.status)" = unmeasured
test "$(field incomplete-score.json rules.1.status)" = unmeasured
"$tool" assess incomplete.json --width 640 > incomplete-report.json
test "$(field incomplete-report.json ownership.coverage_complete)" = false
if pair incomplete-report.json access-line collections-line; then exit 1; fi

"$tool" draw "$examples/astronomy-shop/trunk.diagram" shop
"$tool" scan shop --width 640 > shop.json
"$tool" preflight "$examples/astronomy-shop/trunk.diagram" > live.json
test "$(field live.json phase)" = before-svg
test "$(json shop.json ownership)" = "$(json live.json ownership)"
trunk=$(record shop.json ownership.trunks checkout-requests id)
test "$(field shop.json "$trunk.verified")" = true
test "$(field shop.json "$trunk.source")" = checkout
test "$(field shop.json "$trunk.edge_ids")" = 6
pair shop.json cart catalog
shared shop.json cart catalog true
if pair shop.json cart orders-accounting; then exit 1; fi

cat > shop-profile.json <<'JSON'
{"version":1,"id":"shop-policy","roles":{},"rules":[
{"id":"checkout","group":"required","metric":"shared_trunk_structure","args":["checkout-requests"],"op":"eq","threshold":0},
{"id":"consumers","group":"required","metric":"shared_trunk_structure","args":["kafka-consumers"],"op":"eq","threshold":0}]}
JSON
"$tool" scorecard shop-profile.json shop > shop-score.json
test "$(field shop-score.json groups.required.passed)" = 2
cp shop/diagram.json foreign.json
edge=$(record foreign.json edges cart id)
plutil -replace "$edge.routing_group" -string kafka-consumers -- foreign.json
"$tool" scan foreign.json --width 640 > foreign-report.json
checkout=$(record foreign-report.json ownership.trunks checkout-requests id)
consumers=$(record foreign-report.json ownership.trunks kafka-consumers id)
test "$(field foreign-report.json "$checkout.verified")" = false
test "$(field foreign-report.json "$consumers.verified")" = false
if pair foreign-report.json cart catalog; then exit 1; fi
shared foreign-report.json cart catalog false
"$tool" scorecard shop-profile.json foreign.json > foreign-score.json
test "$(field foreign-score.json groups.required.failed)" = 2

echo RXDIAGRAM_OWNERSHIP_OK
