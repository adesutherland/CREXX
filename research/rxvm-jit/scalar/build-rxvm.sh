#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

: "${CREXX_TOOL_BIN:?Set an absolute path to the rxc and rxas tool directory}"
import_path=${CREXX_IMPORT_PATH:-"$CREXX_TOOL_BIN"}

for source in random bounce; do
    "$CREXX_TOOL_BIN/rxc" -i "$import_path" -o "$source" "$source.crexx"
    "$CREXX_TOOL_BIN/rxas" -o "$source" "$source.rxas"
done
