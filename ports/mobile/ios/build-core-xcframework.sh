#!/usr/bin/env bash
# cREXX License (MIT)
#
# Builds CrexxMobileCore.xcframework (rxlean VM + ANSI terminal + mobile host +
# static rxconsole provider + embedded showcase RXBIN) for iOS devices and the
# iOS Simulator from ports/mobile/CMakeLists.txt.
#
#   ports/mobile/ios/build-core-xcframework.sh [--clean]
#
# Environment:
#   CREXX_HOST_BUILD_DIR  built host cREXX tree (default <repo>/cmake-build-release);
#                         its rxc/rxas/rxlink compile the showcase on this Mac.
#   CONFIG                CMake build type (default Release).
#   DEVELOPER_DIR         Xcode (default /Applications/Xcode.app/Contents/Developer).
#
# Output: ports/mobile/ios/build/CrexxMobileCore.xcframework
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "${HERE}/../../.." && pwd)"

# Xcode script phases export SDKROOT, ARCHS, *_DEPLOYMENT_TARGET and friends;
# they would leak into CMake's compiler detection for the other slice. Re-run
# with a minimal environment.
if [[ -n "${XCODE_VERSION_ACTUAL:-}" && -z "${CREXX_XCF_CLEAN_ENV:-}" ]]; then
    exec env -i \
        CREXX_XCF_CLEAN_ENV=1 \
        HOME="${HOME}" \
        USER="${USER:-}" \
        TMPDIR="${TMPDIR:-/tmp}" \
        PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin" \
        DEVELOPER_DIR="${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}" \
        CREXX_HOST_BUILD_DIR="${CREXX_HOST_BUILD_DIR:-}" \
        CONFIG="${CONFIG:-}" \
        "${BASH_SOURCE[0]}" "$@"
fi

export PATH="/opt/homebrew/bin:/usr/local/bin:${PATH}"
export DEVELOPER_DIR="${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}"
HOST_BUILD="${CREXX_HOST_BUILD_DIR:-}"
[[ -n "${HOST_BUILD}" ]] || HOST_BUILD="${REPO}/cmake-build-release"
CONFIG="${CONFIG:-}"
[[ -n "${CONFIG}" ]] || CONFIG=Release
BUILD="${HERE}/build"
XCF="${BUILD}/CrexxMobileCore.xcframework"
DEPLOYMENT_TARGET=16.0

if [[ "${1:-}" == "--clean" ]]; then
    rm -rf "${BUILD}/core-iphoneos" "${BUILD}/core-iphonesimulator" "${BUILD}/headers" "${XCF}"
fi

for tool in cmake ninja xcrun libtool xcodebuild; do
    command -v "${tool}" >/dev/null 2>&1 || { echo "error: ${tool} not found" >&2; exit 1; }
done
if [[ ! -f "${HOST_BUILD}/generated/crexx_version.h" ]]; then
    echo "error: ${HOST_BUILD} is not a built cREXX host tree" >&2
    echo "       cmake --build cmake-build-release --target rxc rxas rxlink library classlib console" >&2
    exit 1
fi

# build_slice <sdk> <archs (CMake list)>
build_slice() {
    local sdk="$1" archs="$2"
    local dir="${BUILD}/core-${sdk}"
    echo "==> CrexxMobileCore: ${sdk} (${archs}) ${CONFIG}"
    cmake -S "${REPO}/ports/mobile" -B "${dir}" -G Ninja \
        -DCMAKE_BUILD_TYPE="${CONFIG}" \
        -DCMAKE_SYSTEM_NAME=iOS \
        -DCMAKE_OSX_SYSROOT="${sdk}" \
        -DCMAKE_OSX_ARCHITECTURES="${archs}" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="${DEPLOYMENT_TARGET}" \
        -DCMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH=NO \
        -DCREXX_HOST_BUILD_DIR="${HOST_BUILD}" \
        -DCREXX_MOBILE_TESTS=OFF \
        -DCREXX_MOBILE_DEMO=ON
    cmake --build "${dir}" --target crexx_mobile_core rxlean_lib

    local core lean
    core="$(find "${dir}" -name libcrexx_mobile_core.a -not -path '*/CMakeFiles/*' | head -n 1)"
    lean="$(find "${dir}/crexx-vm" "${dir}" -name librxlean.a -not -path '*/CMakeFiles/*' 2>/dev/null | head -n 1)"
    if [[ -z "${core}" || -z "${lean}" ]]; then
        echo "error: missing libcrexx_mobile_core.a or librxlean.a under ${dir}" >&2
        exit 1
    fi
    mkdir -p "${dir}/merged"
    rm -f "${dir}/merged/libCrexxMobileCore.a"
    xcrun libtool -static -no_warning_for_no_symbols \
        -o "${dir}/merged/libCrexxMobileCore.a" "${core}" "${lean}"
    xcrun lipo -info "${dir}/merged/libCrexxMobileCore.a"
}

build_slice iphoneos "arm64"
build_slice iphonesimulator "arm64;x86_64"

# Public headers + Clang module (import CrexxMobileCore from Swift).
HEADERS="${BUILD}/headers"
rm -rf "${HEADERS}"
mkdir -p "${HEADERS}"
cp "${REPO}/ports/mobile/common/include/crexx_mobile_host.h" \
   "${REPO}/ports/mobile/common/include/crexx_ansi_term.h" "${HEADERS}/"
cat > "${HEADERS}/module.modulemap" <<'EOF'
module CrexxMobileCore {
    header "crexx_ansi_term.h"
    header "crexx_mobile_host.h"
    export *
}
EOF

rm -rf "${XCF}"
xcodebuild -create-xcframework \
    -library "${BUILD}/core-iphoneos/merged/libCrexxMobileCore.a" -headers "${HEADERS}" \
    -library "${BUILD}/core-iphonesimulator/merged/libCrexxMobileCore.a" -headers "${HEADERS}" \
    -output "${XCF}"

echo "==> ${XCF}"
du -sh "${XCF}"
