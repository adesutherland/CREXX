#!/usr/bin/env bash
# Print the CMake package directory for the LLVM used in Ubuntu product and QA builds.
set -euo pipefail
sudo apt-get update -qq >&2
sudo apt-get install -y llvm-18-dev zlib1g-dev libzstd-dev >&2
llvm-config-18 --cmakedir
