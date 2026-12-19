#!/bin/bash
# For a disposable GitHub Mac only. Use the ordinary developer packaging
# entry point with the two identities selected from an isolated keychain.
set -euo pipefail
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
[[ $# == 2 && ${GITHUB_ACTIONS:-} == true && ${RUNNER_ENVIRONMENT:-} == github-hosted &&
   ${GITHUB_REPOSITORY:-} == adesutherland/CREXX && $(uname -sm) == 'Darwin arm64' ]] ||
    { echo 'Expected a GitHub-hosted Apple Silicon signing job and two paths.' >&2; exit 2; }
: "${APPLE_DEVELOPER_ID_CERTIFICATE_BASE64:?Missing application certificate}"
: "${APPLE_DEVELOPER_ID_CERTIFICATE_PASSWORD:?Missing application certificate password}"
: "${APPLE_DEVELOPER_ID_INSTALLER_CERTIFICATE_BASE64:?Missing installer certificate}"
: "${APPLE_DEVELOPER_ID_INSTALLER_CERTIFICATE_PASSWORD:?Missing installer certificate password}"
: "${APPLE_TEAM_ID:?Missing team ID}"
umask 077
work=$(mktemp -d "$RUNNER_TEMP/diagram-signing.XXXXXXXX")
keychain="$work/signing.keychain-db"
created=0
cleanup() {
    if [[ $created == 1 ]]; then
        security list-keychains -d user -s "${saved[@]}"
        security delete-keychain "$keychain"
    fi
    find "$work" -depth -delete
}
trap cleanup EXIT
saved=()
while IFS= read -r item; do saved+=("$item"); done < <(security list-keychains -d user | sed -E 's/^ *"//;s/" *$//')
[[ ${#saved[@]} -gt 0 ]]
password=$(uuidgen)
security create-keychain -p "$password" "$keychain"
created=1
security set-keychain-settings -lut 3600 "$keychain"
security unlock-keychain -p "$password" "$keychain"
printf %s "$APPLE_DEVELOPER_ID_CERTIFICATE_BASE64" | base64 -D > "$work/application.p12"
printf %s "$APPLE_DEVELOPER_ID_INSTALLER_CERTIFICATE_BASE64" | base64 -D > "$work/installer.p12"
security import "$work/application.p12" -k "$keychain" -P "$APPLE_DEVELOPER_ID_CERTIFICATE_PASSWORD" -T /usr/bin/codesign
security import "$work/installer.p12" -k "$keychain" -P "$APPLE_DEVELOPER_ID_INSTALLER_CERTIFICATE_PASSWORD" -T /usr/bin/productbuild -T /usr/bin/productsign -T /usr/bin/pkgbuild
unset APPLE_DEVELOPER_ID_CERTIFICATE_BASE64 APPLE_DEVELOPER_ID_CERTIFICATE_PASSWORD
unset APPLE_DEVELOPER_ID_INSTALLER_CERTIFICATE_BASE64 APPLE_DEVELOPER_ID_INSTALLER_CERTIFICATE_PASSWORD
unlink "$work/application.p12"
unlink "$work/installer.p12"
security list-keychains -d user -s "$keychain" "${saved[@]}"
security set-key-partition-list -S apple-tool:,apple: -s -k "$password" "$keychain" >/dev/null
unset password
identity() {
    security find-identity -v -p basic "$keychain" |
        awk -v role="Developer ID $1:" -v team="($APPLE_TEAM_ID)" '
            index($0, role) && index($0, team) {print $2; found++}
            END {if (found != 1) exit 1}'
}
DIAGRAM_APP_IDENTITY=$(identity Application)
DIAGRAM_INSTALLER_IDENTITY=$(identity Installer)
export DIAGRAM_APP_IDENTITY DIAGRAM_INSTALLER_IDENTITY
# Use the same read and execute permissions as a normal system installation.
umask 022
bash "$(dirname "$0")/package-macos.sh" "$1" "$2"
