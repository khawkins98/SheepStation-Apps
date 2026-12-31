#!/bin/bash
# Materialize pinned PhotoCraft 0.24.6 source, apply headless upstream patches
# (zip-9.5.1, photocraft-algo-no-craft-facade, photocraft-io-format-features),
# and fetch locked Cargo dependencies into ignored build/photocraft/.
# Run build.sh afterwards for strictly --frozen --offline builds.
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/../../.." && pwd)"
eng_dir="$repo_root/apps/SheepPhoto/engine"
work="$repo_root/build/photocraft"
lock="$eng_dir/photocraft.lock"

read_lock() {
  awk -F= -v k="$1" '$1 == k { sub(/^[^=]*=/, ""); print; exit }' "$lock"
}

commit="$(read_lock commit)"
archive_url="$(read_lock archive_url)"
archive_sha256="$(read_lock archive_sha256)"
rust_toolchain="$(read_lock rust_toolchain)"
wasm_target="$(read_lock wasm_target)"
zip_crate="$(read_lock zip_crate)"
zip_patch="$eng_dir/$(read_lock zip_patch)"
zip_patch_sha256="$(read_lock zip_patch_sha256)"
algo_patch="$eng_dir/$(read_lock algo_patch)"
algo_patch_sha256="$(read_lock algo_patch_sha256)"
io_patch="$eng_dir/$(read_lock io_patch)"
io_patch_sha256="$(read_lock io_patch_sha256)"
format_save_patch="$eng_dir/$(read_lock format_save_patch)"
format_save_patch_sha256="$(read_lock format_save_patch_sha256)"
text_patch="$eng_dir/$(read_lock text_patch)"
text_patch_sha256="$(read_lock text_patch_sha256)"

verify_sha256() {
  local file="$1" want="$2" got
  got="$(shasum -a 256 "$file" | awk '{print $1}')"
  if [[ "$got" != "$want" ]]; then
    echo "SHA-256 mismatch for $file: got $got, want $want" >&2
    exit 1
  fi
}

apply_patch_idempotent() {
  local dir="$1" pfile="$2" label="$3"
  if (cd "$dir" && patch -p1 -R --dry-run --batch --force --silent < "$pfile" >/dev/null 2>&1); then
    echo "Patch already applied: $label"
  else
    echo "Applying patch: $label"
    (cd "$dir" && patch -p1 --batch --force --silent < "$pfile")
  fi
}

mkdir -p "$work"

tarball="$work/source.tgz"
if [[ ! -f "$tarball" ]]; then
  echo "Downloading PhotoCraft $commit..."
  curl -LsSf "$archive_url" -o "$tarball.tmp"
  mv "$tarball.tmp" "$tarball"
fi
verify_sha256 "$tarball" "$archive_sha256"
verify_sha256 "$zip_patch" "$zip_patch_sha256"
verify_sha256 "$algo_patch" "$algo_patch_sha256"
verify_sha256 "$io_patch" "$io_patch_sha256"
verify_sha256 "$format_save_patch" "$format_save_patch_sha256"
verify_sha256 "$text_patch" "$text_patch_sha256"

src="$work/src"
if [[ ! -f "$src/Cargo.toml" ]]; then
  rm -rf "$src"
  mkdir -p "$src"
  tar -xzf "$tarball" --strip-components=1 -C "$src"
fi

# Apply surgical PhotoCraft upstream patches cleanly and idempotently.
apply_patch_idempotent "$src" "$algo_patch" "photocraft-algo-no-craft-facade.patch"
apply_patch_idempotent "$src" "$io_patch" "photocraft-io-format-features.patch"
apply_patch_idempotent "$src" "$format_save_patch" "photocraft-format-low-mem-save.patch"
apply_patch_idempotent "$src" "$text_patch" "photocraft-text-no-font-manager.patch"

# Ensure the pinned zip crate source is in Cargo's cache before replacing Cargo.lock.
cargo_home="${CARGO_HOME:-$HOME/.cargo}"
zip_src="$(find "$cargo_home/registry/src" -maxdepth 2 -type d -name "$zip_crate" 2>/dev/null | head -n 1 || true)"
if [[ -z "$zip_src" ]]; then
  echo "Fetching $zip_crate into Cargo cache..."
  (cd "$src" && RUSTUP_TOOLCHAIN="$rust_toolchain" cargo fetch --locked --target "$wasm_target" --target aarch64-apple-darwin)
  zip_src="$(find "$cargo_home/registry/src" -maxdepth 2 -type d -name "$zip_crate" 2>/dev/null | head -n 1 || true)"
fi
if [[ -z "$zip_src" ]]; then
  echo "Could not locate $zip_crate under $cargo_home/registry/src" >&2
  exit 1
fi

# Stage SheepPhoto's engine crate, native schemagen crate, and locked Cargo.lock.
dst="$src/apps/sheepphoto-engine"
rm -rf "$dst"
mkdir -p "$dst/src/bin"
cp "$eng_dir/Cargo.toml" "$dst/Cargo.toml"
cp "$eng_dir/src/"*.rs "$dst/src/"
cp "$eng_dir/src/bin/refgen.rs" "$dst/src/bin/"
if [[ ! -f "$dst/src/schema.json" ]]; then
  printf '%s\n' '{"version":"0.24.6","counts":{"total":0},"categories":[],"menus":[],"tools":[],"commands":[]}' > "$dst/src/schema.json"
fi

sg="$src/apps/sheepphoto-schemagen"
rm -rf "$sg"
mkdir -p "$sg/src"
cp "$eng_dir/schemagen/Cargo.toml" "$sg/Cargo.toml"
cp "$eng_dir/schemagen/src/main.rs" "$sg/src/main.rs"

cp "$eng_dir/Cargo.lock" "$src/Cargo.lock"

patched_zip="$work/patched/$zip_crate"
rm -rf "$patched_zip"
mkdir -p "$work/patched"
cp -R "$zip_src" "$patched_zip"
(cd "$patched_zip" && patch -p1 --batch --force --silent < "$zip_patch")

patch_line='zip = { path = "../patched/zip-9.5.1" }'
if ! grep -Fq "$patch_line" "$src/Cargo.toml"; then
  printf '\n%s\n' "$patch_line" >> "$src/Cargo.toml"
fi

echo "Fetching locked dependencies for $wasm_target and aarch64-apple-darwin..."
(cd "$src" && RUSTUP_TOOLCHAIN="$rust_toolchain" cargo fetch --locked --target "$wasm_target" --target aarch64-apple-darwin)

echo "Materialized PhotoCraft ($commit) and all patches cleanly in $work"
