#!/bin/sh
# Exercise the public launcher in a clean home with no checkout or SDK on PATH.
set -eu
bundle=$(cd "${1:?bundle required}" && pwd -P)
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram install.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
cd "$work"
export HOME="$work/home"
personal="$HOME/Library/Application Support/cREXX Diagram"
mkdir -p "$personal" bin
ln -s "$bundle/bin/crexx-diagram" bin/crexx-diagram
ln -s bin/crexx-diagram launch
tool=$work/launch
"$tool" doctor > ready
grep -q 'Ready:' ready
"$tool" capabilities --json > manifest
test "$("$tool" --version)" = "$(plutil -extract version raw -o - manifest)"
"$tool" guide suite rollout | grep -q 'Referral/roadmap.diagram'
"$tool" guide workflow | grep -q 'Polish'
"$tool" guide settings | grep -q 'publicationWidthPx'
"$tool" guide strategy | grep -q 'guide service-blueprint'
"$tool" init 'My case'
test -f 'My case/.agents/skills/crexx-diagram-alpha/SKILL.md'
test -f 'My case/.agents/skills/crexx-diagram-proofs/SKILL.md'
printf '%s\n' preserve > 'My case/notes'
if "$tool" init 'My case' > diagnostic 2>&1; then exit 1; fi
grep -q preserve 'My case/notes'
for host in codex antigravity; do
    "$tool" skills install --host "$host"
    if "$tool" skills install --host "$host" > diagnostic 2>&1; then exit 1; fi
done
test -s "$HOME/.agents/skills/crexx-diagram-alpha/SKILL.md"
test -s "$HOME/.gemini/config/skills/crexx-diagram-alpha/SKILL.md"
cd 'My case'
printf '%s\n' '{"version":1,"font":"Times","theme":"midnight","writing":"Use precise verbs.","publicationWidthPx":600}' > "$personal/config.json"
"$tool" config explain > report
test "$(plutil -extract publicationWidthPx raw -o - report)" = 600
test "$(plutil -extract origins.publicationWidthPx raw -o - report)" = personal
printf '%s\n' '{"version":1,"theme":"lagoon","connectorStyle":"rounded","publicationWidthPx":720}' > .crexx-diagram/project.json
"$tool" config explain > report
test "$(plutil -extract origins.font raw -o - report)" = personal
test "$(plutil -extract origins.theme raw -o - report)" = project
test "$(plutil -extract writing raw -o - report)" = 'Use precise verbs.'
"$tool" draw overview.diagram project
test "$(plutil -extract theme.canvas raw -o - project/diagram.json)" = '#F6FCFA'
test "$(plutil -extract typeface raw -o - project/diagram.json)" = 'Times,serif'
test "$(plutil -extract connector_style raw -o - project/diagram.json)" = rounded
"$tool" export project project.png
sips -g pixelWidth project.png | grep -q 'pixelWidth: 720'
"$tool" draw overview.diagram alternate --theme midnight --font Menlo --connectors flowing
grep -q 'Menlo,monospace' alternate/diagram.svg
grep -q '#101C30' alternate/diagram.svg
test "$(plutil -extract connector_style raw -o - alternate/diagram.json)" = flowing
if "$tool" draw strategy.diagram unsupported --theme lagoon > diagnostic 2>&1; then exit 1; fi
test ! -e unsupported
for invalid in '{"version":1,"thme":"bad"}' '{"version":1,"font":"Other"}' '{"version":1,"publicationWidthPx":-1}' '{"version":1,"theme":"original","theme":"lagoon"}' '{"version":'; do
    printf '%s\n' "$invalid" > .crexx-diagram/project.json
    if "$tool" draw first.diagram invalid > diagnostic 2>&1; then exit 1; fi
    grep -q 'project.json' diagnostic
    test ! -e invalid
done
echo RXDIAGRAM_ALPHA_RUNTIME_OK
