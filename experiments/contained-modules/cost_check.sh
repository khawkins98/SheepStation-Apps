#!/usr/bin/env bash
# Count the PowerPC instructions each kind of check adds.
# usage: cost_check.sh OUT_DIR PYTHON   (PYTHON needs the unicorn package)
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd -P)
out=$(cd "$1" && pwd -P)
image=$(cat "$here/../../tools/retro68.lock")
mkdir -p "$out/cost"
docker run --rm --pull=never --platform linux/amd64 --network=none \
    -v "$here:/src:ro" -v "$out/gen:/gen:ro" -v "$out/cost:/out" "$image" sh -ec '
        G=/Retro68-build/toolchain/bin/powerpc-apple-macos-gcc
        build() { arm=$1; shift
            $G -std=gnu11 -O2 -w -I/src -I/gen -include /src/contained_entry.h "$@" \
                /src/cost_bench.c /gen/cases.c -nostartfiles -Wl,-e,bench_open \
                -Wl,-bE:/tmp/keep -Wl,-bpT:0x01000000 -Wl,-bpD:0x02000000 -o /out/$arm.xcoff; }
        printf "bench_exports\nbench_open\nbench_call\n" >/tmp/keep
        build unchecked -DW2C2_RUNTIME_CHECKS=0 -DCM_NO_ENTRY_CHECK
        build stock -DW2C2_RUNTIME_CHECKS=1 -DCM_NO_ENTRY_CHECK -DCM_WIDE_BOUNDS
        build narrow -DW2C2_RUNTIME_CHECKS=1 -DCM_NO_ENTRY_CHECK
        build entry -DW2C2_RUNTIME_CHECKS=1
        build all -DW2C2_RUNTIME_CHECKS=1 -DCM_LOOP_CHECK
        build depth -DW2C2_RUNTIME_CHECKS=1 -DCM_NO_ENTRY_CHECK -DCM_DEPTH_CHECK -include /src/cost_depth.h'
"$2" -I "$here/cost_count.py" "$out/cost"
