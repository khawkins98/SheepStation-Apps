#!/usr/bin/env bash
# Cross-compile the generated C and the probe with the pinned Retro68 image.
# usage: guest_build.sh OUT_DIR SHEEPSTATION_CHECKOUT
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd -P)
out=$(cd "$1" && pwd -P)
station=$(cd "$2/SheepShaver/tools" && pwd -P)
image=$(cat "$here/../../tools/retro68.lock")
bash "$here/../../tools/retro68.sh"
mkdir -p "$out/guest"
docker run --rm --pull=never --platform linux/amd64 --network=none \
    -v "$here:/src:ro" -v "$out/gen:/gen:ro" -v "$out/guest:/out" \
    -v "$station/guest-testbench:/testbench:ro" -v "$station/guest-tools-launcher:/launcher:ro" \
    "$image" sh -ec '
        T=/Retro68-build/toolchain
        cmake -S /src -B /tmp/build -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_TOOLCHAIN_FILE=$T/powerpc-apple-macos/cmake/retroppc.toolchain.cmake >/tmp/log 2>&1 &&
        cmake --build /tmp/build >>/tmp/log 2>&1 || { tail -60 /tmp/log; exit 1; }
        cp /tmp/build/*.bin /out/
        for arm in Checked Stock; do
            $T/bin/powerpc-apple-macos-objdump -d \
                "/tmp/build/CMakeFiles/Contained$arm.dir/gen/cases.c.obj" >"/out/$arm.lst"
        done
        cp "/tmp/build/CMakeFiles/ContainedChecked.dir/gen/cases.c.su" /out/frames.su'
# The entry check runs once the frame exists, so frames must stay well inside
# CM_STACK_RESERVE (12288 bytes).
awk -F'\t' '$2 > most { most = $2; name = $1 } $3 !~ /static/ { print "dynamic frame: " $1; bad = 1 }
    END { print "LARGEST-FRAME bytes=" most " " name; exit bad || most > 4096 }' "$out/guest/frames.su"
shasum -a 256 "$out"/guest/*.bin
