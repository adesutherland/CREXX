#!/usr/bin/env bash
# Gather only checked downloads from this run. Duplicate names cannot silently
# overwrite one another. Documents are an optional, complete four-book set.
set -euo pipefail

download_dir=$1
asset_dir=$2
tag=$3
documents=$4
mkdir "$asset_dir"
expected=()
for host in linux-x64 windows-x64 macos-arm64 macos-x86_64; do
  expected+=("CREXX-$tag-$host.zip")
done
plugins=(linux-x64-vulkan windows-x64-vulkan macos-arm64-metal macos-x86_64-cpu)
if [[ $tag == dev-snapshot ]]; then
  expected+=(
    "CREXX-$tag-linux-x64.deb"
    "CREXX-$tag-windows-x64-unsigned-setup.exe"
    "llama.rexx-$tag-windows-x64-vulkan-unsigned-setup.exe"
  )
  for host in windows-x64 macos-arm64 macos-x86_64; do
    expected+=("CREXX-sdk-$GITHUB_SHA-$host.zip")
  done
else
  plugins+=(linux-x64-cuda windows-x64-cuda)
fi
for plugin in "${plugins[@]}"; do
  expected+=("llama.rexx-$tag-$plugin.zip")
done

find "$download_dir" -type f \( -name 'CREXX-*' -o -name 'llama.rexx-*' \) ! -name '*.pdf' -print0 > "$asset_dir.inputs"
count=0
while IFS= read -r -d '' src; do
  dest="$asset_dir/${src##*/}"
  if [[ -e $dest || ! -s $src ]]; then
    echo "Empty or duplicate asset: $src" >&2
    exit 1
  fi
  cp "$src" "$dest"
  count=$((count + 1))
done < "$asset_dir.inputs"

if [[ -s "$asset_dir/CREXX-$tag-macos-arm64.pkg" ]]; then
  expected+=(
    "CREXX-$tag-macos-arm64.pkg" "CREXX-$tag-macos-x86_64.pkg"
    "llama.rexx-$tag-macos-arm64-metal.pkg" "llama.rexx-$tag-macos-x86_64-cpu.pkg"
  )
fi
for name in "${expected[@]}"; do
  if [[ ! -s "$asset_dir/$name" ]]; then
    echo "Missing asset: $name" >&2
    exit 1
  fi
done
if [[ $count != "${#expected[@]}" ]]; then
  echo "Expected ${#expected[@]} binary assets, found $count" >&2
  exit 1
fi

docs_ready=false
if [[ $documents == true ]] && bash scripts/check-doc-pdfs.sh "$download_dir/documents" "$tag"; then
  for book in language-reference programming-guide vm-specification library-reference; do
    cp "$download_dir/documents/CREXX-$tag-$book.pdf" "$asset_dir/"
  done
  docs_ready=true
else
  echo "::warning::Document assets unavailable. Publishing qualified binaries without PDFs."
fi
echo "docs_ready=$docs_ready" >> "$GITHUB_OUTPUT"
ls -lh "$asset_dir"
