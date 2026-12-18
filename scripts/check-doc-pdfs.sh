#!/usr/bin/env bash
set -euo pipefail

asset_dir=${1:?Usage: check-doc-pdfs.sh ASSET_DIR TAG [BUILD_VERSION]}
tag=${2:?}
for book in language-reference programming-guide vm-specification library-reference; do
  pdf="$asset_dir/CREXX-$tag-$book.pdf"
  if [ ! -s "$pdf" ]; then
    echo "Missing or empty book PDF: $pdf" >&2
    exit 1
  fi
  # Book generation has Ghostscript. Asset collection on release runners
  # only needs to check the already validated four files are present.
  if [ -n "${3:-}" ]; then
    title=$(gs -q -dBATCH -dNOPAUSE -dPDFSTOPONERROR -dLastPage=1 \
      -sDEVICE=txtwrite -sOutputFile=- "$pdf" | tr -d '[:space:]' | tr '[:upper:]' '[:lower:]')
    name=$(printf %s "$book" | tr -d -)
    version=$(printf %s "$3" | tr '[:upper:]' '[:lower:]')
    if [[ "$title" != *"crexx$name"* || "$title" != *"buildversion:$version"* ]]; then
      echo "Wrong title or version in $pdf" >&2
      exit 1
    fi
    gs -q -dBATCH -dNOPAUSE -dPDFSTOPONERROR -sDEVICE=nullpage "$pdf"
  fi
done
