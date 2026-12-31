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
# Controls: the arms without a check are expected to miss cases.
"$out/host-stock" && { echo "stock arm missed nothing, so the stack cases prove nothing" >&2; exit 1; }
"$out/host-unchecked" && { echo "unchecked arm missed nothing" >&2; exit 1; }
"$out/host-checked"
