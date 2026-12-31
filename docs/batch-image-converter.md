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
- **MP workers (`MPLibrary`):** Resolved dynamically via CFM. Workers execute
  `sheep_batch_filter_tile` exclusively over strictly disjoint pre-allocated
  tile slices (`[y_start * stride .. y_end * stride)`, so no `&mut [u8]` aliases
  across workers), post `(job_id, tile_idx, status)` to `g_reply_q`, and end.
- **Two messages per worker (`apps/SheepBatchImage/batch_engine.h`):** Mac OS
  posts `(job_id, tile_idx, exit status)` to a second queue, `g_ended_q`, when a
  task ends for any reason. The application records both messages on the tile
  they name. Repeated messages, and messages from an earlier job, change nothing.
  The buffers are reused only when every started task has ended.
- **Cancel and quit:** `Esc`, `Cmd-.` and **Cancel** drop the current job and
  wait up to one second for its workers; idle time finishes the wait if needed.
  Quit and Shut Down do the same, then ask any worker still running to end and
  wait up to two more seconds. After that the application quits anyway, and Mac
  OS ends what is left. Any open `BatchTmp <8hex>.part`
  file is deleted via `deleteOwned` on failure, cancellation, or quit.

## When a worker fails

| What happens | What the user sees | What still works |
| --- | --- | --- |
| A worker ends without replying | `Failed: worker gave no result` on that file | The batch goes on to the next file |
| The Rust filter panics in a worker | `Failed: filter crashed` on that file | The batch goes on to the next file |
| No worker has ended for 10 seconds, so the application asks Mac OS to end those still running | `Failed: worker stopped responding` on that file | The batch goes on to the next file |
| Even that does not end them within 2 seconds | The same, and a request to quit and reopen | Quit and Shut Down only, because a worker may still write to the buffers |

None of these writes an output file, not even a partial one.

The buffers are used again only after Mac OS has confirmed that every worker
ended. Ending a worker in the middle of its reply is untested on Mac OS. If the
application gets no idle time for five seconds, for example because the emulator
was paused, the 10 seconds start again.

Shut Down was tested in SheepStation in the state of the last row, with a worker
that never sleeps. Chosen once, it quit the application, and the Mac powered off
two seconds later.

If a test's first pointer move after startup goes straight to the left edge of
the screen, SheepStation can leave the pointer at -1,-1, and the next menu may
not open. The same happened with an unrelated program that was idle, so the
converter is not the cause. A move to the middle of the screen brings the pointer
back. We have not tried this with a real mouse.

This is recovery from mistakes, not protection. A worker shares memory with the
application, so a wild write can still damage it. In Serial mode the filter runs
on the application thread, where a panic still quits the application.

`make batch-image-faults` builds a separate copy in `out/batch-image-faults`
whose workers fail on purpose, chosen by the input's file name (see
`apps/SheepBatchImage/batch_faults.h`). It is for tests only.

## Build, test, and first use

```sh
make test                 # Rust-free checks: C11 reference odd-width oracle, and the scheduler with 100 cancels, failing workers and a clock jump
make test-batch-image     # cargo test + Rust-vs-C parity (widths 1,3,5,7,17,63,64)
make batch-image-rust     # Build out/batch-image-rust/SheepBatchImage.dsk + build-receipt.json
python3 -B tests/batch_image_forks.py
make batch-image-faults   # Test build only: workers that fail on purpose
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
