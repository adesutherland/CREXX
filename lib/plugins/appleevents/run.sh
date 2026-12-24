#!/bin/sh
set -eu
base=$(cd "$(dirname "$0")" && pwd)
tools=${AE_TOOLS:-$(dirname "$(command -v rxc)")}
lib=${AE_LIB:-"$base/build/bin"}
src=$(realpath "$1")
shift
work=${AE_WORK:-"$base/build/run"}
mkdir -p "$work"
cd "$work"
"$tools/rxc" -i "$lib" -o main "$src"
"$tools/rxas" -o main main
"$tools/rxlink" -p requirements -o linked main "$lib/rxappleevents_address" "$tools/library" "$tools/classlib"
if [ "${AE_NATIVE:-0}" = 1 ]; then
  "$tools/rxcpack" linked
  build_native() {
    clang linked.c -o program -L"$tools" -lrxvml -lrxpashim -lrxvmplugin -lrxvmref \
      -lrxvmmemory -lrxbin -lplatform "$tools/rxvm_mc_decimal_manual.a" \
      -ldecnumber -lavl_tree -lrxpa -framework Network -framework Security \
      -framework CoreFoundation \
      -Wl,-force_load,"$lib/providers/rxappleevents.a" "$@"
  }
  if grep -q '^required[[:space:]]rxfs[[:space:]]' requirements; then
    build_native -Wl,-force_load,"$tools/providers/rxfs.a"
  else
    build_native
  fi
  exec ./program "$@"
fi
"$tools/rxvm" --provider-path "${AE_PROVIDERS:-$lib/providers;$tools/providers}" linked -a "$@"
