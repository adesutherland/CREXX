#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec bash "$SCRIPT_DIR/crexx-qa.sh" "$SCRIPT_DIR/publish_snapshot.crexx" collect "$@"
