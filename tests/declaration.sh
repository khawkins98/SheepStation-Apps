#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
docker run --rm --platform linux/amd64 --network=none -v "$PWD:/src:ro" \
  "$(cat tools/retro68.lock)" sh -ec '
export LC_ALL=C
bin=/Retro68-build/toolchain/bin
src=/src/tests/tegetpoint.c
ppc="$bin/powerpc-apple-macos-gcc"
if "$ppc" -c "$src" -o /tmp/plain.o 2>/tmp/plain.log; then
    echo "Stock PowerPC accepted Point. Reassess the SheepKit override." >&2
    exit 1
fi
cat /tmp/plain.log
grep -q "error: invalid initializer" /tmp/plain.log
grep -q "Point p = TEGetPoint" /tmp/plain.log
"$ppc" -I/src/kit/SheepKit -DCHECK_LOCAL -c "$src" -o /tmp/local.o
"$bin/m68k-apple-macos-gcc" -c "$src" -o /tmp/legacy.o
echo "Expected stock PPC diagnostic, SheepKit PPC and stock 68K compiled"
'
