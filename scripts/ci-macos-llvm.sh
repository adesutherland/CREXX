#!/usr/bin/env bash
# Select the matching Homebrew LLVM for product and QA tools. Intel images
# provide llvm@18. Installing unversioned LLVM there can trigger a source build.
set -euo pipefail
case "$1" in
  macos-x86_64) formula=llvm@18 ;;
  macos-arm64) formula=llvm ;;
  *) echo 'Unknown macOS CI platform' >&2; exit 1 ;;
esac
dir="$(brew --prefix "$formula")/lib/cmake/llvm"
if [ ! -f "$dir/LLVMConfig.cmake" ]; then
  HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_INSTALL_CLEANUP=1 brew install "$formula" >&2
  dir="$(brew --prefix "$formula")/lib/cmake/llvm"
fi
test -f "$dir/LLVMConfig.cmake"
printf '%s\n' "$dir"
