#!/bin/bash
# Package one frozen, locally qualified RXForge bundle. No user-home postinstall.
# Copyright (c) cREXX contributors. MIT.
set -euo pipefail
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
export COPYFILE_DISABLE=1
die() { printf '%s\n' "$*" >&2; exit 1; }
[[ $# = 2 ]] || die 'Usage: package-macos.sh ALPHA_BUNDLE NEW_OUTPUT.pkg'
bundle=$(cd "$1" && pwd -P)
out=$2
[[ "$out" = /* ]] || out="$PWD/$out"
[[ "$out" = *.pkg && ! -e "$out" && ! -L "$out" ]] || die 'Choose a new .pkg file'
[[ -f "$bundle/share/crexx-diagram/.alpha-bundle" ]] || die 'Expected a staged bundle'
manifest="$bundle/share/crexx-diagram/capabilities.json"
version=$(plutil -extract version raw -o - "$manifest")
minimum=$(plutil -extract platform.minMacOS raw -o - "$manifest")
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ && $minimum =~ ^[0-9]+\.[0-9]+$ ]] || die 'Invalid release or minimum macOS version'
: "${DIAGRAM_APP_IDENTITY:?Set the Developer ID Application identity}"
: "${DIAGRAM_INSTALLER_IDENTITY:?Set the Developer ID Installer identity}"
work=$(mktemp -d "${TMPDIR:-/tmp}/crexx-diagram-package.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
localroot="$work/root/usr/local"
base="$localroot/libexec/crexx-diagram"
payload="$base/$version"
mkdir -p "$payload" "$localroot/bin"
cp -R "$bundle/." "$payload/"
ln -s "$version" "$base/current"
# Keep the wrapper relocatable for expanded-package smoke tests too.
cat > "$localroot/bin/crexx-diagram" <<'LAUNCH'
#!/bin/sh
set -eu
prefix=$(CDPATH='' cd -P -- "$(/usr/bin/dirname -- "$0")/.." && pwd -P)
exec "$prefix/libexec/crexx-diagram/current/bin/crexx-diagram" "$@"
LAUNCH
chmod 755 "$localroot/bin/crexx-diagram"
xattr -cr "$payload"
while IFS= read -r -d '' binary; do
    if ! file -b "$binary" | grep -q 'Mach-O'; then continue; fi
    lipo -verify_arch arm64 "$binary"
    otool -l "$binary" | awk -v min="$minimum" '
        $1=="minos" {seen=1; if ($2+0 > min+0) exit 1}
        END {if (!seen) exit 1}' || die "Check the deployment target for $binary"
    if otool -L "$binary" | grep -Eq '[[:space:]]/(opt/|Users/|usr/local/|private/)'; then
        die "Non-portable library dependency in $binary"
    fi
    codesign --force --options runtime --timestamp --sign "$DIAGRAM_APP_IDENTITY" "$binary"
    codesign --verify --strict "$binary"
done < <(find "$payload/lib" "$payload/libexec" -type f -print0)
"$localroot/bin/crexx-diagram" doctor
id=org.crexx.diagram
pkgbuild --root "$work/root" --install-location / --ownership recommended \
    --identifier "$id" --version "$version" --filter '(^|/)\.DS_Store$' \
    --filter '(^|/)\._[^/]*$' "$work/diagram.pkg"
mkdir "$work/resources"
cat > "$work/resources/Welcome.html" <<EOF
<!doctype html><html lang="en"><meta charset="utf-8"><style>
body{font:14px -apple-system,sans-serif;line-height:1.4}h1{font-size:22px}
</style><body><h1>cREXX Diagram $version</h1>
<p>Apple Silicon preview for macOS $minimum or later. Draw, inspect and question diagrams offline.</p>
<p>The command is installed in /usr/local/bin. It includes its own runtime and examples.
Your projects and personal agent settings stay in your account.</p>
<p>After installation, open Terminal and run</p>
<pre>/usr/local/bin/crexx-diagram init ~/Desktop/Clinic --example Clinic</pre>
<p>Open the new Clinic folder in Codex and ask whether a repeat rider can skip pickup confirmation.</p>
</body></html>
EOF
cat > "$work/Distribution" <<EOF
<installer-gui-script minSpecVersion="2">
  <title>cREXX Diagram $version</title>
  <welcome file="Welcome.html"/>
  <conclusion file="Welcome.html"/>
  <options customize="never" require-scripts="false" hostArchitectures="arm64"/>
  <domains enable_localSystem="true" enable_currentUserHome="false" enable_anywhere="false"/>
  <volume-check><allowed-os-versions><os-version min="$minimum"/></allowed-os-versions></volume-check>
  <choices-outline><line choice="diagram"/></choices-outline>
  <choice id="diagram" visible="false"><pkg-ref id="$id"/></choice>
  <pkg-ref id="$id" version="$version" onConclusion="none">diagram.pkg</pkg-ref>
</installer-gui-script>
EOF
productbuild --distribution "$work/Distribution" --package-path "$work" --resources "$work/resources" \
    --sign "$DIAGRAM_INSTALLER_IDENTITY" --timestamp "$work/signed.pkg"
pkgutil --check-signature "$work/signed.pkg"
mv -n "$work/signed.pkg" "$out"
[[ ! -e "$work/signed.pkg" ]] || die 'Output created concurrently'
printf 'Developer ID signed. Submit this exact package for notarisation before handoff.\n'
