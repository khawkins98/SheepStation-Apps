#!/usr/bin/env bash
# cases.c -> cases.wasm -> C. usage: module_build.sh OUT_DIR
# OUT_DIR is created outside the source tree or under build/ (ignored by Git).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd -P)
mkdir -p "$1"; out=$(cd "$1" && pwd -P)
W2C2_COMMIT=$(sed -n 's/^w2c2_commit=//p' "$here/w2c2.lock")
CLANG=${WASM_CLANG:-/opt/homebrew/opt/llvm/bin/clang}

if [[ ! -d "$out/w2c2/.git" ]]; then
    git clone -q https://github.com/turbolent/w2c2 "$out/w2c2"
fi
git -C "$out/w2c2" checkout -q -f --detach "$W2C2_COMMIT"
git -C "$out/w2c2" apply "$here/w2c2-function-enter.patch" "$here/w2c2-narrow-bounds.patch"
sources=()
for f in "$out"/w2c2/w2c2/*.c; do case "$f" in *test*) ;; *) sources+=("$f") ;; esac; done
cc -O1 -w -DHAS_GETOPT=1 -DHAS_UNISTD=1 -DHAS_LIBGEN=1 -DHAS_STRDUP=1 -DHAS_STRNDUP=1 \
    -DHAS_GLOB=1 -DHAS_PTHREAD=0 "${sources[@]}" -o "$out/w2c2-bin"

# --stack-first puts the C stack at the bottom of the module's memory, so running
# off it reaches addresses below zero, which trap. A large frame can still skip
# past them (see README). With --no-stack-first the overflow lands in static data
# and nothing reports it. Recent LLVM defaults to the former; ask anyway.
"$CLANG" --target=wasm32 -mcpu=mvp -mbulk-memory -mbulk-memory-opt -O2 -ffreestanding -nostdlib \
    -fno-delete-null-pointer-checks -Wall -Wextra -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast \
    -Wl,--no-entry -Wl,--stack-first -Wl,-z,stack-size=8192 \
    -Wl,--initial-memory=131072 -Wl,--max-memory=262144 -Wl,--strip-all \
    "$here/cases.c" -o "$out/cases.wasm"
python3 -I "$here/refuse_start.py" "$out/cases.wasm"
mkdir -p "$out/gen"
cp "$out/cases.wasm" "$out/gen/"
(cd "$out/gen" && "$out/w2c2-bin" -m cases.wasm cases.c 2>/dev/null)
cp "$out/w2c2/w2c2/w2c2_base.h" "$out/gen/"
python3 -I "$here/case_table.py" "$here/cases.txt" "$out/gen/case_table.h"
shasum -a 256 "$out/cases.wasm"
