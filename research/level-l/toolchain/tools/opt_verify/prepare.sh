#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
repo=$(CDPATH= cd -- "$root/../../.." && pwd)
build=${OPT_VERIFY_NATIVE:-"$repo/cmake-build-release"}
cache=${OPT_VERIFY_CACHE:-"$build/tools/opt_verify"}
if [ -n "${OPT_VERIFY_TOOLS:-}" ]; then
  exec cmake "-DROOT=$root" "-DBUILD=$build" "-DCACHE=$cache" \
    "-DTOOLS=$OPT_VERIFY_TOOLS" \
    -P "$root/tools/opt_verify/prepare.cmake"
fi
: "${OPT_VERIFY_IMPORTS:?Set OPT_VERIFY_IMPORTS to the checked coherent import directory}"
: "${OPT_VERIFY_CONTROL:?Set OPT_VERIFY_CONTROL to its reviewed INPUT/OMIT linker control}"
exec cmake "-DROOT=$root" "-DBUILD=$build" "-DCACHE=$cache" \
  "-DIMPORTS=$OPT_VERIFY_IMPORTS" "-DCONTROL=$OPT_VERIFY_CONTROL" \
  -P "$root/tools/opt_verify/prepare.cmake"
