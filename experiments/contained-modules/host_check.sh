#!/usr/bin/env bash
# Build the generated module natively and compare it with the engines.
# usage: host_check.sh OUT_DIR   (after module_build.sh OUT_DIR)
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd -P)
out=$(cd "$1" && pwd -P)
for engine in node bun "deno run --allow-read"; do
    if command -v "${engine%% *}" >/dev/null; then
        printf '%s ' "${engine%% *}"; $engine "$here/oracle.mjs" "$here/cases.txt" "$out/cases.wasm"
    fi
done
build() { # build ARM FLAGS...
    local arm=$1; shift
    cc -std=gnu11 -O2 -w -I"$here" -I"$out/gen" -include contained_entry.h -DCM_TEST_ALLOCATION "$@" -DARM="\"$arm\"" \
        "$out/gen/cases.c" "$here/contained.c" "$here/host_test.c" -o "$out/host-$arm"
}
build checked -DW2C2_RUNTIME_CHECKS=1 -DCM_LOOP_CHECK
build stock -DW2C2_RUNTIME_CHECKS=1 -DCM_NO_ENTRY_CHECK -DCM_WIDE_BOUNDS
build unchecked -DW2C2_RUNTIME_CHECKS=0 -DCM_NO_ENTRY_CHECK
# Controls: a build without a check must miss the cases that check is for. Ask
# for them by name, because other cases also fail and would hide a deleted one.
must_miss() { # must_miss ARM CASE...
    local arm=$1 name; shift
    "$out/host-$arm" >"$out/host-$arm.txt" || true
    cat "$out/host-$arm.txt"
    for name in "$@"; do
        grep -q "^MISS $name " "$out/host-$arm.txt" ||
            { echo "$arm build did not miss $name, so that case proves nothing" >&2; exit 1; }
    done
}
must_miss stock recurse-runaway mutual-runaway stop-request
must_miss unchecked load8-end store32-wild indirect-null
# Control: the smallest valid module with a start function must be refused.
printf '\0asm\1\0\0\0\1\4\1\140\0\0\3\2\1\0\10\1\0\12\4\1\2\0\13' >"$out/start.wasm"
python3 -I "$here/refuse_start.py" "$out/start.wasm" 2>/dev/null &&
    { echo "a module with a start function was accepted" >&2; exit 1; }
"$out/host-checked"
