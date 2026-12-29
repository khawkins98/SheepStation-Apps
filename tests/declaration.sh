#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
docker run --rm --pull=never --platform linux/amd64 --network=none -v "$PWD:/src:ro" \
  "$(cat tools/retro68.lock)" sh -ec '
export LC_ALL=C
bin=/Retro68-build/toolchain/bin
for arch in m68k powerpc; do
 for opt in 0 2; do
  "$bin/$arch-apple-macos-gcc" -std=c11 -Werror -O$opt -c /src/tests/tegetpoint.c -o /tmp/$arch-$opt-c.o
  "$bin/$arch-apple-macos-g++" -std=c++11 -Werror -O$opt -x c++ -c /src/tests/tegetpoint.c -o /tmp/$arch-$opt-cxx.o
 done
done
echo "Generated Point declarations compiled as C/C++ on 68K and PowerPC without overrides"
'
