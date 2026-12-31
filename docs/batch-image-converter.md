# Native Rust Batch Image Converter (`SheepBatchImage`, `#49`)

`SheepBatchImage` (`APPL` / `SbI1`) is an opt-in native PowerPC Mac OS 9 batch
image converter combining a pure `#![no_std]` (`core`-only) Rust tile filter
with a Classic Mac OS 9 `SheepKit` application-thread adapter and optional
`MPLibrary` worker tasks.

Ordinary C and Hybrid builds (`make test`, `make build`, `make regression`,
`make test-hybrid`) stay completely independent of Rust (`BUILD_BATCH_IMAGE`
defaults to `OFF`). `apps/SheepPhoto/` and `BounceRust` are untouched.

## `SheepPhoto` filter reuse evaluation

Before creating `apps/SheepBatchImage/filter/`, we evaluated reusing
`apps/SheepPhoto/engine/src/filters.rs`:

- **Toolchain and target:** `apps/SheepPhoto/engine` (`sheepphoto-engine`,
  `MIT OR Apache-2.0`, Rust `edition = "2024"`) compiles to
  `wasm32-unknown-unknown` and is executed host-side over the `0xfe67` bridge.
- **Dependencies and heap:** `filters.rs` imports `photocraft-algo`,
  `photocraft-geom`, `photocraft-raster::Surface`, `serde`, `serde_json`, and
  the git-sourced `craft-image-codecs` workspace (`apps/SheepPhoto/engine/Cargo.toml`),
  relying on `alloc`/`std` heap objects and JSON command parsing.
- **Classic Mac OS 9 constraints:** Native guest Rust builds target big-endian
  32-bit PowerPC XCOFF (`powerpc-classic-macos.json`, `-Zbuild-std=core`),
  pinned zero-external-dependency lockfiles (`tools/rust-ppc.lock`), fixed
  Classic `SIZE` partitions, and `sheep_rt_alloc` application-thread-only heap
  limits. Pulling `serde_json` and `photocraft-*` into the guest staticlib
  violates those constraints and exceeds Classic partition budgets.
- **Outcome:** `SheepPhoto` stays untouched; `apps/SheepBatchImage/filter/` is
  a local, zero-dependency, `#![no_std]` (`core`-only, no `alloc`, no `std`,
  no `libm`) tile filter (`GPL-2.0-or-later`).

## Supported format pair and filter contract

- **Format pair:** Uncompressed 24-bit BGR Windows/OS/2 BMP (`"BM"` header,
  `biSize >= 40`, `biPlanes == 1`, `biBitCount == 24`, `biCompression == 0`,
  bottom-up or top-down height `1..=2048`, `4`-byte padded row stride, max
  pixel payload `16 MiB`) -> uncompressed 24-bit BGR BMP (`54`-byte header,
  explicit `0x00` row-tail padding bytes).
- **Filter kernel:** Row-independent deterministic integer 3-tap horizontal
  crisp (`[1, 6, 1] + 4 >> 3`, clamped edge replication at `x = 0` and
  `x = width - 1`) followed by an integer fixed-point (`>> 8`) warm-sepia tone
  matrix (`u32` arithmetic clamped to `[0, 255]`). Because every output row
  depends only on its corresponding input row, serial and MP multi-tile splits
  produce byte-for-byte identical files and match the independent C11 reference
  in `apps/SheepBatchImage/batch_c_ref.h`.
- **Limits:** Compressed BMPs (`RLE`/`BITFIELDS`), `1/4/8/16/32`-bpp images,
  zero or `> 2048` dimensions, misaligned/undersized strides, truncated inputs,
  files larger than the `512 KiB` pre-allocated per-buffer cap, locked/optical
  destinations, `"SheepPkg Receipt"` directories, changed source inputs, and
  pre-existing `<stem>_out.bmp` files are refused without writing or overwriting
  any destination file.

## Thread ownership and cancellation draining

- **Application thread:** Owns all `LabKit`/`SheepKit` UI (`LabBeginSized` `624x408` fitting cleanly inside a `640x480` desktop), QuickDraw painting, Navigation Services dialogs, File Manager I/O (`Destination.h`, `Owned.h`, `Forks.h`), scan-time input snapshots (`BatchInputSnapshot` + `OwnedFile`), and pre-allocated heap buffers (`sheep_rt_alloc` / `sheep_rt_free`).
- **MP workers (`MPLibrary`):** Resolved dynamically via CFM (`_MPIsFullyInitialized`,
  `MPCreateTask`, `MPExit`, `MPCreateQueue`, `MPDeleteQueue`, `MPNotifyQueue`,
  `MPWaitOnQueue`). Workers execute `sheep_batch_filter_tile` exclusively over
  strictly disjoint pre-allocated tile slices (`[y_start * stride .. y_end * stride)`,
  so no `&mut [u8]` aliases across workers) and post `(job_id, tile_idx, status)`
  to `reply_q` before exiting.
- **Cancellation and quit drain (`apps/SheepBatchImage/batch_engine.h`):**
  Every dispatch and every cancellation (`Esc`, `Cmd-.`, **Cancel** button, or
  `Cmd-Q`/close/Finder Quit via `LabMayClose`) increments monotonic
  `current_job_id`. Completion replies with `job_id != current_job_id` are
  counted and discarded as stale. Buffers and `reply_q` are never freed until
  `in_flight_tasks == 0`, and any open `BatchTmp <8hex>.part` temp file is
  deleted via `deleteOwned` on failure, cancellation, or quit.

## Build, test, and first use

```sh
make test                 # Rust-free checks including C11 reference odd-width oracle
make test-batch-image     # cargo test + Rust-vs-C parity (widths 1,3,5,7,17,63,64) + 100x cancel drain
make batch-image-rust     # Build out/batch-image-rust/SheepBatchImage.dsk + build-receipt.json
python3 -B tests/batch_image_forks.py
```

In Mac OS 9.2.2 (1 CPU, Hybrid/WebView/net/shares disabled):

1. Mount a writable HFS volume named `BatchWork` containing `BatchInput` (24-bit
   BMPs) and `BatchOutput`, or select folders via **Choose Input** (`Cmd-I`) and
   **Choose Dest** (`Cmd-D`).
2. Toggle **MP Workers** (`Cmd-M`) to compare **MP Workers** vs **Serial** mode.
3. Click **Convert** (`Cmd-R`) to convert eligible BMPs atomically to
   `<stem>_out.bmp` (`Refused` entries leave originals and existing files intact).
4. Click **Cancel** (`Esc` / `Cmd-.`) during work or **Stress** (`Cmd-T`) to
   exercise 100 cancel/drain cycles, then quit with **Cmd-Q** and shut down
   cleanly via Finder **Special > Shut Down**.
