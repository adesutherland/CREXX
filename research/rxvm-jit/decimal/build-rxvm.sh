#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

: "${CREXX_TOOL_BIN:?Set an absolute path to the rxc and rxas tool directory}"
import_path=${CREXX_IMPORT_PATH:-"$CREXX_TOOL_BIN"}

"$CREXX_TOOL_BIN/rxc" -i "$import_path" -o decimal decimal.crexx
"$CREXX_TOOL_BIN/rxas" -o decimal decimal.rxas
