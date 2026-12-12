#!/bin/sh
# An authored cardinality is enforced at its model end even if the caption changes.
set -eu
bundle=$(cd "${1:?bundle required}" && pwd -P)
export PATH=/usr/bin:/bin
tool=$bundle/bin/crexx-diagram
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-data.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
cp "$bundle/Clinic/records.model" "$bundle/Clinic/entities.diagram" "$bundle/Clinic/lineage.diagram" "$work/"
cd "$work"
for kind in entities lineage; do
    "$tool" draw "$kind.diagram" "$kind"
    "$tool" export "$kind" "$kind.png" --width 640
    sips -g pixelWidth "$kind.png" | grep -q 'pixelWidth: 640'
done
"$tool" inspect entities --edge receives > report
test "$(plutil -extract label raw -o - report)" = '1 receives 0..1'
"$tool" inspect lineage --edge write > report
test "$(plutil -extract source.id raw -o - report)" = group
test "$(plutil -extract target.id raw -o - report)" = list
sed 's/to-role="0\.\.1"/to-role="lots"/' "$bundle/Clinic/records.model" > records.model
if "$tool" check entities.diagram >report 2>&1; then exit 1; fi
grep -q 'records.model:.*to-role' report
sed 's/show write/show receives/;s/show list width=125/show request\
show assignment/;/^pin list/d' "$bundle/Clinic/lineage.diagram" > invalid.diagram
cp "$bundle/Clinic/records.model" records.model
if "$tool" check invalid.diagram >report 2>&1; then exit 1; fi
grep -q 'expected dataset or transform' report
echo RXDIAGRAM_ALPHA_DATA_OK
