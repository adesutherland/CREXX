#!/bin/sh
# Check every advertised example against the public reader. Preserve relative
# imports by writing each example over its own copy of the bundled sources.
set -eu
export PATH=/usr/bin:/bin
bundle=$(cd "${1:?pass the bundle directory}" && pwd -P)
tool=$bundle/bin/crexx-diagram
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram catalogue.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
export HOME=$work
cp -R "$bundle/share/crexx-diagram/examples" "$work/inputs"
cd "$work"
"$tool" guide kinds --json > kinds.json
"$tool" guide kinds > kinds.md
awk -F '`' '/^- `[a-z0-9-]+`\./ {print $2}' kinds.md | sort -u > names
plutil -extract kinds raw -o - kinds.json | sort > expected
test "$(wc -l < expected)" -ge 47
cmp expected names
while read -r kind; do
    sample=$(plutil -extract "kinds.$kind.sample" raw -o - kinds.json)
    case "/$sample/" in */../*|*//* ) exit 1 ;; esac
    test -s "inputs/$sample"
    "$tool" guide syntax "$kind" --example > "inputs/$sample"
    "$tool" check "inputs/$sample"
    "$tool" guide review "$kind" --json > review.json
    test "$(plutil -extract selector raw -o - review.json)" = "$kind"
done < names
echo RXDIAGRAM_CATALOGUE_OK
