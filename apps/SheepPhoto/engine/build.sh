#!/bin/bash
# Strictly offline M1 build + schemagen + ABI 1.1 inspection + ARM64 vs wasm32 (jsc)
# parity check + optional upstream PhotoCraft 0.24.6 reopen verification.
# Requires materialize.sh to have prepared build/photocraft/ beforehand.
# Optional env: SHEEPPHOTO_ENGINE_VARIANT=v2 (changes reported build variant in OP_CAPS).
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/../../.." && pwd)"
eng_dir="$repo_root/apps/SheepPhoto/engine"
work="$repo_root/build/photocraft"
src="$work/src"
ref_dir="$work/ref"
lock="$eng_dir/photocraft.lock"
jsc="/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc"
photocraft_cli="${PHOTOCRAFT_CLI:-}"
variant="${SHEEPPHOTO_ENGINE_VARIANT:-v1}"
max_wasm_bytes=20971520

read_lock() {
  awk -F= -v k="$1" '$1 == k { sub(/^[^=]*=/, ""); print; exit }' "$lock"
}

rust_toolchain="$(read_lock rust_toolchain)"
wasm_target="$(read_lock wasm_target)"

if [[ ! -f "$src/Cargo.toml" || ! -d "$work/patched/zip-9.5.1" ]]; then
  echo "Missing materialized source under $work; run bash apps/SheepPhoto/engine/materialize.sh first" >&2
  exit 1
fi
if [[ ! -x "$jsc" ]]; then
  echo "Missing macOS JavaScriptCore binary at $jsc" >&2
  exit 1
fi

mkdir -p "$ref_dir"

# Refresh local engine and schemagen sources inside the workspace (fully offline).
dst="$src/apps/sheepphoto-engine"
mkdir -p "$dst/src/bin"
cp "$eng_dir/Cargo.toml" "$dst/Cargo.toml"
cp "$eng_dir/src/"*.rs "$dst/src/"
cp "$eng_dir/src/bin/refgen.rs" "$dst/src/bin/"

sg="$src/apps/sheepphoto-schemagen"
mkdir -p "$sg/src"
cp "$eng_dir/schemagen/Cargo.toml" "$sg/Cargo.toml"
cp "$eng_dir/schemagen/src/main.rs" "$sg/src/main.rs"
cp "$eng_dir/Cargo.lock" "$src/Cargo.lock"

echo "Building and running native ARM64 schema extractor (--frozen --offline)..."
(cd "$src" && RUSTUP_TOOLCHAIN="$rust_toolchain" cargo run --frozen --offline --release -p sheepphoto-schemagen -- "$ref_dir/schema.json")
cp "$ref_dir/schema.json" "$dst/src/schema.json"

echo "Building headless wasm32-unknown-unknown module (variant=$variant, profile=wasm-release, --frozen --offline)..."
(
  cd "$src" && \
  SHEEPPHOTO_ENGINE_VARIANT="$variant" \
  RUSTUP_TOOLCHAIN="$rust_toolchain" \
  CARGO_PROFILE_WASM_RELEASE_CODEGEN_UNITS=1 \
  CARGO_PROFILE_WASM_RELEASE_STRIP=symbols \
  CARGO_PROFILE_WASM_RELEASE_PANIC=abort \
  RUSTFLAGS="-C link-arg=--max-memory=536870912" \
  cargo build --frozen --offline --profile wasm-release --target "$wasm_target" -p sheepphoto-engine --lib
)

wasm="$src/target/$wasm_target/wasm-release/sheepphoto_engine.wasm"
if command -v wasm-opt >/dev/null 2>&1; then
  echo "Running wasm-opt -Oz..."
  wasm-opt -Oz --strip-debug "$wasm" -o "$wasm.opt"
  mv "$wasm.opt" "$wasm"
else
  echo "NOTE: wasm-opt not installed; skipping post-link wasm-opt -Oz."
fi

echo "Building native ARM64 reference oracle (--frozen --offline)..."
(cd "$src" && SHEEPPHOTO_ENGINE_VARIANT="$variant" RUSTUP_TOOLCHAIN="$rust_toolchain" cargo build --frozen --offline --release -p sheepphoto-engine --bin refgen)

echo "Running native unit tests (headroom guard + lossy-save refusal + bomb checks)..."
(cd "$src" && SHEEPPHOTO_ENGINE_VARIANT="$variant" RUSTUP_TOOLCHAIN="$rust_toolchain" cargo test --frozen --offline -p sheepphoto-engine --lib)

echo "Inspecting Wasm binary for ABI 1.1 compliance (10 exports, 0 imports, < 20 MiB)..."
python3 "$eng_dir/inspect_wasm.py" "$wasm" --max-bytes "$max_wasm_bytes" --json-out "$ref_dir/wasm-inspect.json"

echo "Generating deterministic >16 MiB reference .pcraft and native ARM64 oracle outputs..."
"$src/target/release/refgen" "$ref_dir"

wasm_saved="$ref_dir/wasm-saved.pcraft"
echo "Running M1 open/edit/filter/adjust/format/save parity checks in JavaScriptCore..."
"$jsc" "$eng_dir/test_jsc.js" -- "$wasm" "$ref_dir" "$wasm_saved" | tee "$ref_dir/jsc-result.json"

echo "Verifying wasm32-saved .pcraft in native ARM64 PhotoCraft 0.24.6 crates..."
"$src/target/release/refgen" --verify-saved "$wasm_saved" "$ref_dir" | tee "$ref_dir/native-verify-wasm-saved.log"

if [[ -n "$photocraft_cli" && -x "$photocraft_cli" ]]; then
  echo "Verifying wasm32-saved .pcraft with upstream photocraft-cli 0.24.6 info..."
  "$photocraft_cli" info "$wasm_saved" | tee "$ref_dir/photocraft-cli-info.json"
elif [[ -n "$photocraft_cli" ]]; then
  echo "NOTE: PHOTOCRAFT_CLI=$photocraft_cli is not executable; skipped optional CLI info check."
else
  echo "NOTE: PHOTOCRAFT_CLI not set; skipped optional photocraft-cli info check."
fi

echo "=== Artifact digests ==="
wc -c "$wasm" "$ref_dir/schema.json" "$ref_dir/ref-large.pcraft" "$wasm_saved" "$ref_dir/native-saved.pcraft"
shasum -a 256 "$wasm" "$ref_dir/schema.json" "$ref_dir/ref-large.pcraft" "$wasm_saved" "$ref_dir/native-saved.pcraft"
