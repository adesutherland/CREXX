#!/bin/sh
# Exercise the research kernels with an installed toolchain, outside CMake/CTest.
set -eu
if [ "$#" -ne 1 ]; then
  echo "usage: $0 /path/to/crexx/bin" >&2
  exit 2
fi
bin=$(CDPATH= cd -- "$1" && pwd)
src=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
cd "$work"
"${CC:-cc}" -std=c11 -O2 "$src/native/ownership-kernel.c" "$src/native/ownership-core.c" -o native
"$bin/rxc" --no-exe-import -i "$bin" -o owner "$src/rexx/ownership-kernel.crexx"
"$bin/rxas" owner
"$bin/rxlink" -s -o owner-linked owner "$bin/library.rxbin"
set -- --size 8 --case feedback --algorithm worklist --index dense --counts 1 --timers 0
./native "$@" > native.out
"$bin/rxbvm" --no-autoload owner-linked.rxbin -a "$@" > rexx.out
# Both kernels check each fact independently. Compare results and work as well.
for file in native.out rexx.out; do
  awk -F '|' '
    $1 == "OWNERSHIP_KERNEL" {
      for (i=2; i<=NF; ++i) {
        if ($i == "status=ok") ok++
        if ($i == "failures=0") verified++
        if ($i == "batch.failures=0") batch++
        if ($i ~ /^(roots|tasks|dependencies|queue.pushes|queue.pops|digest)=/) {
          print $i
          fields++
        }
      }
    }
    END { if (ok != 1 || verified != 1 || batch != 1 || fields != 6) exit 1 }
  ' "$file" > "$file.facts"
done
diff -u native.out.facts rexx.out.facts
cat rexx.out.facts
