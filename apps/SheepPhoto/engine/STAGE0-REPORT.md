# SheepPhoto Headless Engine: Stage 0 Report

Date: 2026-12-26
Work package: WP 0B-engine (`hybrid/s0-wp0b-engine`)
ABI contract: Generic WebAssembly Module ABI `0.1`

## Result Summary

**PASS (zero stop conditions triggered).** The real upstream PhotoCraft `0.24.6` headless crate stack (`photocraft-doc`, `photocraft-format`, `photocraft-compose`, `photocraft-paint`, `photocraft-raster`, `photocraft-color`, `photocraft-geom`, `photocraft-vector`, `craft-cms`) compiled cleanly to `wasm32-unknown-unknown` with:

- **0 imports** (import section absent)
- **No `start` section**
- **Exact 7 exports** with verified ABI `0.1` signatures: `memory`, `sh_abi_version`, `sh_alloc`, `sh_close`, `sh_dispatch`, `sh_free`, `sh_render_tile`
- **Declared linear-memory ceiling**: `max_pages = 4096` (`268,435,456` bytes / `256 MiB`) via `-C link-arg=--max-memory=268435456`
- **Strictly `--frozen --offline` builds** after `materialize.sh`
- **26 ABI boundary and error-path checks** passed in JavaScriptCore
- **Byte-exact 8-bit CPU pixel parity** vs native ARM64 across all `1,310,720` checked channel values (`5` x `256 x 256` RGBA8 tiles: edited, unchanged, undone, redone, reopened from `wasm32`-saved `.pcraft`)

Only one small, surgical patch was required outside our own crate: a 51-line patch to `zip-9.5.1` removing its unconditional `wasm32` dependency on `getrandom` (`wasm_js`), which had been the sole source of `wasm-bindgen` imports (4 imports in the unpatched build).

## Pinned Inputs and Digests

| Artifact | Value |
| --- | --- |
| Upstream repo | `storytold/photocraft` |
| Upstream version / commit | `0.24.6` / `3d66f4ef4448acd3ff969884df052d4b8cacf2f7` |
| Archive SHA-256 (`source.tgz`) | `dc0e8e247560a7e39c10e8fea774feb8cc6b93487c9132b3d5d8cdfcdc33eb50` |
| `craft-libs` pinned rev | `5645472602bd6021c93542c3706c83d58ee1795d` |
| Rust toolchain (`rust-toolchain.toml`) | `1.100.0` (target `wasm32-unknown-unknown` + native `aarch64-apple-darwin`) |
| `zip-9.5.1` patch | `apps/SheepPhoto/engine/patches/zip-9.5.1-no-wasm-js-getrandom.patch` |
| Patch SHA-256 | `0176b9d59b2b463f1a4e32f3c3b2fb9106b5df08236904499fea341105a56b7f` |
| JS/Wasm verification runtime | macOS system JavaScriptCore (`/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc`) |

## Compiled `.wasm` Binary Properties

| Metric | Value |
| --- | --- |
| Output file (ignored) | `build/photocraft/src/target/wasm32-unknown-unknown/release/sheepphoto_engine.wasm` |
| Exact size | `12,258,714` bytes (includes `1,015,187`-byte `name` custom section; code `6,169,043` B, data `5,063,805` B) |
| SHA-256 | `18a48ce1656868a1071063d54c49e3569bf32d337582b184fd67601ff23a0341` |
| Import count | `0` (section 2 absent) |
| Start section | Absent (`has_start_section: false`) |
| Export count | `7` exact (`memory`, `sh_abi_version`, `sh_alloc`, `sh_close`, `sh_dispatch`, `sh_free`, `sh_render_tile`) |
| Verified signatures | `sh_abi_version() -> i32`, `sh_alloc(i32) -> i32`, `sh_free(i32, i32) -> ()`, `sh_dispatch(i32, i32, i32, i32, i32, i32) -> i32`, `sh_close(i32) -> i32`, `sh_render_tile(i32, i32, i32, i32, i32, i32, i32) -> i32` |
| Initial linear memory | `96` pages (`6,291,456` bytes / `6.0 MiB`) |
| Declared max linear memory | `4096` pages (`268,435,456` bytes / `256.0 MiB`) |
| Peak linear memory in Stage 0 run | `319` pages (`20,905,984` bytes / `19.9375 MiB`, including the 4-session concurrency boundary test) |

Memory growth timeline in JavaScriptCore (`test_jsc.js`):

| Phase | Bytes | Pages (64 KiB) |
| --- | ---: | ---: |
| Module instantiation | `6,291,456` | `96` |
| After boundary tests (incl. 4 concurrent open sessions) and 32 KiB streamed open (`472,042` B `.pcraft`, 15 chunks) | `17,367,040` | `265` |
| After opacity edit, brush stroke, and two `256 x 256` tile renders | `18,481,152` | `282` |
| After 32 KiB streamed save (`495,642` B `.pcraft`, 16 chunks) | `20,905,984` | `319` |
| After reopen, 100 opacity+render iterations, and close | `20,905,984` | `319` |

## ABI `0.1` Hardening and Boundary Checks

- `inspect_wasm.py` parses Type (1) and Function (3) sections with strict UTF-8, duplicate-section rejection, exact section length checks, trailing-byte rejection, export index bounds checks, exact 7-export matching, exact function signature matching, and mandatory `memory.max_pages <= 4096`.
- `sh_alloc(len)` returns `0` for `len <= 0` or `len > 32 MiB`, caps active tracked allocations (`64`), and rejects pointers overflowing `i32::MAX`. `sh_free(ptr, len)` only frees exact tracked `(ptr, len)` entries.
- `sh_dispatch` and `sh_render_tile` validate `ptr > 0`, `len >= 0`, overflow safety, `end <= i32::MAX`, and `end <= memory_size::<0>() * 65536` on `wasm32` before forming slices.
- `sh_dispatch` validates `resp_ptr`/`resp_cap` and serializes replies before mutating session state or advancing handles so `ERR_TOO_SMALL` leaves no leaked handles or partial mutations.
- Module enforces the `32 MiB` upload cap unconditionally (`#[serde(deny_unknown_fields)]` rejects caller-supplied `stress_override`), grows staging buffers lazily with `try_reserve`, caps combined active upload bytes at `32 MiB`, caps concurrent `sessions` (`4`) and `uploads` (`4`), prevents handle wraparound collisions, validates layer existence/kind before cloning `doc`, and validates finiteness and count (`<= 4096`) on all stroke parameters.
- `test_jsc.js` executed `26` boundary/error-path assertions: all passed (negative/zero/oversized allocs, bogus frees, null/zero/negative/overflow ptrs & caps, small `resp_cap` without handle leak, all 4 session slots usable, 5th session rejected, unknown op, bad handle, `> 32 MiB` upload, rejected `stress_override`, `> 32 KiB` chunk, invalid tile dims/cap/ptr, non-finite stroke float).

## Patch Required and Why

In the unpatched build, `cargo tree -p sheepphoto-engine --target wasm32-unknown-unknown -i wasm-bindgen` traced every import to one transitive edge:

```text
wasm-bindgen v0.2.130
  <- getrandom v0.4.3
    <- zip v9.5.1
      <- craft-zip v0.1.0
        <- craft-pcraft-bundle / photocraft-format v0.24.6
```

That unpatched binary (`12,260,122` bytes) had 4 Wasm imports (`__wbindgen_externref_statics_end`, `__wbindgen_describe`, `__wbindgen_externref_table_set_null`, `__wbindgen_externref_table_grow`) and 78 exports (mostly `__wbindgen_describe_*`).

`zip-9.5.1` enables `getrandom` with `features = ["wasm_js"]` unconditionally on `wasm32`, even when `craft-zip` disables `aes-crypto` and `getrandom`. Its only two reachable call sites outside `aes-crypto` are:

1. `src/read/stream.rs` `staging_path`: random temp folder name for filesystem extraction (not used by in-memory `.pcraft` bundles).
2. `src/write.rs` ZipCrypto encryption header (not used by unencrypted `.pcraft` bundles).

`patches/zip-9.5.1-no-wasm-js-getrandom.patch` (51 lines) removes the `wasm32` `getrandom` dependency and returns explicit `Unsupported` / `invalid!` errors from both call sites on `wasm32`. No PhotoCraft crate sources were modified.

Note on `Cargo.lock`: compared with upstream `Cargo.lock`, the only changes are adding the `sheepphoto-engine` member, switching `zip 9.5.1` to the local patched path, and removing `js-sys` and `wasm-bindgen` from `getrandom 0.4.3`.

## Reference Project and Native ARM64 vs `wasm32` (`jsc`) Parity

Generated by native ARM64 `refgen` using upstream `photocraft_doc`, `craft_cms::Builtin::Srgb`, and `photocraft_format::save_to_bytes`:

- Canvas: `512 x 512`, `Rgb`, `U8` (4 tiles of `256 x 256`)
- Layers (bottom to top):
  - `BackgroundGradient` (`raster`, `Normal`, opacity `1.0`, transparent cutout `[200..260, 200..260]`)
  - `ForegroundGroup` (`group`, `Normal`, opacity `1.0`)
    - `TopPattern` (`raster`, `Normal`, opacity `1.0`, transparent cutout `[96..160, 96..160]`, active grayscale `LayerMask` enabled `true`, density `1.0`, horizontal ramp `[140..220)`, 2 non-default tiles)
- Embedded ICC profile: standard sRGB from `craft_cms::Builtin::Srgb`, `652` bytes, FNV-64 `600597dd0ab194ea`
- `ref.pcraft`: `472,042` bytes, SHA-256 `7da7bd1e0d53cbeba4194eaf0a01bab964e1bc4cb09ade757f227faa99a65874`
- `native-saved.pcraft`: `495,642` bytes, SHA-256 `a0b7e72ff65f6f68faefbb5f65e1a93d3d856607e0b5b2286fe1acec898be27b`
- Sequence executed identically on ARM64 and `wasm32` (`jsc`):
  1. Stream open `ref.pcraft` in `32 KiB` chunks (15 chunks)
  2. Set `TopPattern` opacity to `0.73` (`undo_depth = 1`)
  3. Apply deterministic round brush stroke (`color = [0.10, 0.85, 0.45, 1.0]`, `size = 28.0`, `hardness = 0.65`, `opacity = 0.85`, `flow = 0.90`, `spacing = 0.15`, `seed = 42`, 4 points; `dirty_rect = [20, 28, 248, 228]`, `undo_depth = 2`)
  4. Render edited tile `(0, 0, 256, 256)` and unchanged tile `(256, 256, 256, 256)` via `sh_render_tile`
  5. Undo stroke (`OP_UNDO`) and render tile `(0, 0, 256, 256)` (asserted different from edited tile)
  6. Redo stroke (`OP_REDO`) and render tile `(0, 0, 256, 256)`
  7. Stream save in `32 KiB` chunks (16 chunks), reopen in a second handle, verify decoded tree (`name`, `kind`, `visible`, `blend_mode`, `opacity`, `fill_opacity`, `has_mask`, `mask_enabled`, `mask_density`, `mask_non_default_tiles`) and ICC FNV-64, and render tile `(0, 0, 256, 256)`

| Check | Pixels | Channels | Diff pixels | Diff channels | Max abs diff |
| --- | ---: | ---: | ---: | ---: | ---: |
| `edit` (opacity `0.73` + stroke) | `65,536` | `262,144` | `0` | `0` | `0` |
| `unchanged` (`(256, 256, 256, 256)`) | `65,536` | `262,144` | `0` | `0` | `0` |
| `undo1` (after undo stroke) | `65,536` | `262,144` | `0` | `0` | `0` |
| `redo` (after redo stroke) | `65,536` | `262,144` | `0` | `0` | `0` |
| `reopened` (from `wasm32`-saved `.pcraft`) | `65,536` | `262,144` | `0` | `0` | `0` |
| **Total** | **`327,680`** | **`1,310,720`** | **`0`** | **`0`** | **`0`** |

Native tile SHA-256 digests:
- `native-tile-edit.rgba` / `native-tile-redo.rgba`: `3154b1b6b4038c60762385171cca078cfbca9726f28265dff67d73b342751b7b`
- `native-tile-unchanged.rgba`: `f2f61c9df47cee11d1bf0157c713c7a2a86ad2452ec1b6ec6ee72324c4a08a38`
- `native-tile-undo1.rgba`: `65f4c9d7a367394dba92d63ad70ca81c7edc55f7ab736ba9b85a233ae6b52a41`

## Capability Coverage vs PhotoCraft `0.24.6`

| Area | Stage 0 status | Notes |
| --- | --- | --- |
| `.pcraft` ZIP open & save (in-memory, streamed in 32 KiB chunks) | Supported | Uses `photocraft_format::{load_from_bytes_with, save_to_bytes}` |
| Document tree: raster layers, groups, blend modes, opacity, fill opacity, layer masks | Supported | Verified round-trip structure and rendering |
| Embedded ICC profiles (sRGB) | Supported | `craft_cms::Builtin::Srgb`; `652` B preserved byte-for-byte |
| Deterministic brush stroke | Supported | Uses `photocraft_paint::render_stroke` |
| Copy-on-write undo / redo (`Arc`-shared tiles) | Supported | Capped at `MAX_UNDO_DEPTH = 32` snapshots |
| Viewport tile render (straight-alpha sRGB `RGBA8`) | Supported | Uses `photocraft_compose::render` + `Buffer::to_rgba8` |
| `photocraft-engine` / `engine-core` command bus | Not linked | Pulls in `chrono/wasmbind`, `web-time`, `craft-print`, `craft` platform/settings; Stage 0 links headless L1-L3 crates directly |
| Encrypted ZIP (`ZipCrypto` / `aes-crypto`) & filesystem staging extraction | Explicitly unsupported on `wasm32` | Fails closed with error via `zip-9.5.1` patch |
| PSD/PSB/PDF/RAW/SVG import & export, text shaping, GPU compositor, plugins, autosave/spill | Not exposed in Stage 0 | Out of scope for Stage 0 ABI `0.1` check |
| External classic guest / broker / restricted worker sandbox | `UNMEASURED` | Scheduled for Stage 1 |

## Stage 0 Budget Analysis

- **Streaming chunk size**: `32,768` B (`32 KiB`) enforced on both `OP_STREAM_OPEN_CHUNK` and `OP_SAVE_READ`.
- **Upload cap**: unconditional `33,554,432` B (`32 MiB`) enforced in-module (both per upload and combined across active upload staging buffers). Any future `128 MiB` stress override belongs strictly to host policy in Stage 1+, never untrusted request JSON.
- **Tile size**: `256 x 256` RGBA8 (`262,144` B/tile). No full-document retransfer occurs on opacity change.
- **`jsc` timing probe (single tile)**: over 100 consecutive committed `OP_SET_LAYER_OPACITY` + `256 x 256` `sh_render_tile` cycles on the `512 x 512` two-layer masked document in JavaScriptCore:
  - `p50 = 2 ms`, `p95 = 2 ms`, `max = 3 ms`
- **Provisional UX target context (`1200 x 720` at `800 x 600`, `p95 < 100 ms`)**: an `800 x 600` viewport spans up to `4 x 3 = 12` tiles (`256 x 256`). Linear extrapolation of `2 ms/tile` is `~24 ms` single-threaded CPU inside `jsc`, leaving headroom for broker IPC and `LabKit` bounded idle draining (`<= 512 KiB`, `<= 1` tick / `16.6 ms` per pass, max `2` frames in flight). End-to-end guest-to-screen latency on a `1200 x 720` document remains `UNMEASURED` until Stage 1 wires the classic guest and broker.
- **Note on binary size**: `12.26 MiB` unstripped release (`1.02 MiB` is the `name` section). Applying `-C strip=symbols` or PhotoCraft's `wasm-release` profile is available for Stage 1+ packaging if needed; Stage 0 kept default `release` for reproducible parity and fast CPU compositing.

## Reproduction

```sh
bash apps/SheepPhoto/engine/materialize.sh
make hybrid-engine-stage0
```

`materialize.sh` downloads and verifies the pinned PhotoCraft tarball, stages `sheepphoto-engine`, applies the `zip-9.5.1` patch, and fetches locked dependencies. `make hybrid-engine-stage0` runs `apps/SheepPhoto/engine/build.sh` strictly with `--frozen --offline`. Default `make test` and `make suite` do not depend on Rust or JavaScriptCore.
