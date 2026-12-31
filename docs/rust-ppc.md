# Native Rust PowerPC Applications (Opt-In)

Build a classic PowerPC Mac OS 9 application whose Rust code compiles directly
to big-endian PowerPC XCOFF and runs inside the guest on one emulated G4 with
Hybrid, WebView, networking, and host folder sharing disabled. Ordinary C builds
(`make build`, `make first-app`, `make suite`, `make setup`, `make test`) stay
completely independent of Rust.

For host-executed WebAssembly engines (`wasm32-unknown-unknown`) over the
`0xfe67` bridge, see [BounceRust and hybrid applications](hybrid-applications.md).

## Toolchain setup and pins

Two lockfiles govern the opt-in native Rust build:

- [tools/retro68.lock](../tools/retro68.lock): pinned `linux/amd64` Retro68
  container (`sheepstation-retro68:<rev>`) used for C/Rez compilation, archive
  re-indexing, XCOFF-to-PEF conversion, and MacBinary packaging.
- [tools/rust-ppc.lock](../tools/rust-ppc.lock): pinned host nightly `rustc`
  release, exact commit hash, LLVM version, `rust-src` `Cargo.lock` digest,
  and target spec SHA-256.

On macOS arm64 (`aarch64-apple-darwin`, the declared reproducibility platform):

```sh
rustup toolchain install nightly-2026-05-06 --component rust-src
make doctor
make check-rust-ppc-toolchain
```

`make check-rust-ppc-toolchain` verifies `rustc -Vv` (`release`, `commit-hash`,
`LLVM version`), `rust-src` (`library/Cargo.lock` SHA-256), `tools/powerpc-classic-macos.json`
SHA-256, and the Retro68 Docker image identity. Any mismatch stops the build.

## Build and verify the starter

From a clean checkout after toolchain setup, run one command from the Apps root:

```sh
make first-app-rust
```

This performs:

1. Host compilation of `examples/SheepCountRust` (`#![no_std]`, `core` + `alloc`)
   with `--locked`, `-Zjson-target-spec`, `-Zbuild-std=core,alloc`,
   `-Zbuild-std-features=compiler-builtins-mem`, `-C debuginfo=0`, and
   `--remap-path-prefix` for the repository root, `CARGO_HOME`, and `rustc` sysroot.
2. Deterministic archive repacking inside the pinned Retro68 container
   (`/usr/bin/ar x` followed by `powerpc-apple-macos-ar rcsD`) and linking via
   `CMakeLists.txt` (`-DBUILD_FIRST_APP_RUST=ON`) with `LabKit` and `rust_runtime.c`.
3. HFS volume packaging and catalog verification (`out/first-app-rust/SheepCountRust.dsk`),
   producing `out/first-app-rust/build-receipt.json`.

Inspect the MacBinary forks, run the host C-vs-Rust differential tests, and
check fork tamper rejection:

```sh
python3 -B tools/warm.py build/first-app-rust/SheepCountRust.bin
python3 -B tests/first_app_rust_forks.py
make test-rust-ppc
```

Expect `APPL`, creator `ScR1`, nonzero data and resource fork digests, and both
1-byte fork mutation tests rejected.

## Exact target and crate limits

The target description [tools/powerpc-classic-macos.json](../tools/powerpc-classic-macos.json)
uses LLVM's `powerpc-ibm-aix` 32-bit big-endian XCOFF backend (`cpu: 604`,
`data-layout: E-m:a-p:32:32-Fi32-i64:64-n32-f64:32:64`, `max-atomic-width: 32`,
`os: none`, `is-like-aix: true`, `panic-strategy: abort`, `relocation-model: pic`,
`has-thread-local: false`).

Observe these limits for every native Rust guest crate:

- **`no_std` only:** Use `#![no_std]` with `core` (and `alloc` when needed).
  Rust `std` is unsupported and unavailable.
- **Zero external dependencies in the starter:** `examples/SheepCountRust`
  depends only on `core`, `alloc`, and `compiler_builtins` from the pinned
  `rust-src` workspace. Keep `Cargo.lock` committed and build with `--locked`.
- **Scalar FFI boundary:** Pass only C-compatible scalars and explicit output
  pointers across `extern "C"` boundaries in `#47`. Do not pass or return
  Toolbox aggregates by value (such as `Point`, `Rect`, or `FSSpec`) or unwind
  across C/Toolbox callbacks. ABI verification for structs and callbacks is
  tracked separately in [Apps #48](https://github.com/khawkins98/SheepStation-Apps/issues/48).
- **Application-thread allocation only:** `rust_runtime.c` backs `GlobalAlloc`
  with Classic Mac OS `NewPtr` and `DisposePtr` (bounded per-allocation size
  and alignment). Never allocate from MP tasks, and always use fallible
  allocations (`try_reserve`, `try_reserve_exact`) where OOM can be handled.
- **Abort on panic:** `panic = "abort"` routes panics to `ExitToShell()`, which
  only the application thread may call. If MP tasks run the crate, give it its
  own panic exit, like `sheep_batch_abort` in `SheepBatchImage`.
- **Movable handles:** Never retain a raw pointer into a movable Classic `Handle`
  across any Toolbox call that can move memory.
- **AIX memory intrinsics:** LLVM's `powerpc-ibm-aix` backend emits calls to
  `___memcpy`, `___memmove`, `___memset`, `___memcmp`, and `___bzero`.
  `examples/SheepCountRust/rust_runtime.c` forwards them to Retro68's C library.

## Reproducibility and receipts

`out/first-app-rust/build-receipt.json` records:

- `apps_revision` and `dirty`
- `declared_host_os`, `declared_host_arch`, `declared_host_triple`, and actual `host_triple`
- `rustc_release`, `rustc_commit`, `llvm_version`, and `rust_src_lock_sha256`
- `target_spec` and `target_sha256`
- `path_remapping` prefixes
- `retro68_lock`, `retro68_image_id`, and `retro68_repo_digests`
- `rust_archive_raw_sha256`, `rust_archive_retro_sha256`, `pef_sha256`,
  `application` (`data` and `resource` fork SHA-256 digests, `type`, `creator`, `flags`),
  `macbinary_sha256`, and `dsk_sha256`

When comparing builds between two independent machines of the same declared OS
and architecture (`macos`/`arm64`, `aarch64-apple-darwin`), compare `pef_sha256`,
`application.data`, and `application.resource` separately from `macbinary_sha256`
and `dsk_sha256`, because MacBinary creation/modification timestamps and HFS
volume dates vary by build clock.

### Checking the batch converter on GitHub's machines

The [Rebuild the batch converter](../.github/workflows/batch-image-repro.yml)
workflow builds `SheepBatchImage` from a clean clone. A GitHub-hosted Apple
Silicon Mac compiles the Rust half. A Linux runner links it with the Retro68
image, pulled by digest. The run fails if the executable or resource fork
differs from [tools/batch-image.expected.json](../tools/batch-image.expected.json).
On a Mac with Docker, repeat the check with:

```sh
python3 -B tools/batch_image_repro.py rust &&
  python3 -B tools/batch_image_repro.py link
```

`rust` deletes the previous build first, and `link` compiles the C half again.

A pass shows that this source, compiled by the pinned tools on a machine we do
not control, gives the recorded application. It rules out uncommitted files,
leftover build products and local paths as the cause of the recorded hashes. It
uses the same compiler downloads and the same container image as our own builds,
so it cannot reveal a fault or a back door in those. It does not run the
application, and an edit that never reaches the binary, such as a comment, still
passes.

If you change the application on purpose, the check fails until you record the
new hashes. Repeat the guest checks first, because the old results belong to the
old binary.

One pull request can change the source and the recorded hashes together, and the
check then passes. It cannot tell whether anyone repeated the guest checks, so
look for that evidence when reviewing a change to `batch-image.expected.json`.

### Building the Rust half on Linux

The result depends on the host, though the machine code does not. The pinned
nightly on Linux arm64 and x86-64 produced the same instructions, data and
relocations as on macOS arm64, but a different `pef_sha256`. Cargo includes the
host triple when it names the build script of `compiler_builtins`, which changes
the crate ID in that library's symbol names. PowerPC traceback tables carry those
names into the executable. With that one ID set to the macOS value, both Linux
builds matched the recorded hash. `batch_image_repro.py` therefore refuses to
build the Rust half on another host.

## Licenses

- Project-owned Rust and C files in `examples/SheepCountRust/` and `tools/`
  are licensed under GPL-2.0-or-later (`LICENSE`).
- Rust `core`, `alloc`, and `compiler_builtins` are dual-licensed under
  `MIT OR Apache-2.0` (see the Rust `rust-src` license notices).
- Retro68 build tools are GPL-licensed and its runtime/Multiversal headers
  carry their respective upstream terms.

## Guest verification (Mac OS 9.2.2)

Test on an owned disposable Mac OS 9.2.2 guest with one CPU and with Hybrid,
WebView, networking, and host folder sharing disabled:

1. Attach `out/first-app-rust/SheepCountRust.dsk` as read-only optical media,
   copy **SheepCountRust** to a private writable disk, and eject the disc.
2. Launch **SheepCountRust**. Confirm `SheepCountRust 1`, count `0`, disabled
   `Reset`, matching `Core Rust` and `C Ref` digests, `Alloc (main): OK` with
   `Live Allocs: 0`, and `OOM Probe (64 MiB): rc=-2 caught`.
3. Click **Count** (or press **Command-K**). Confirm the sheep count advances
   and both `Core Rust` and `C Ref` update to the new matching hex digest.
4. Click **Test OOM** (or press **Command-T**). Confirm `OOM Probe` increments
   its run count, reports `rc=-2 caught`, and leaves `Live Allocs: 0`.
5. Press **Command-R** to reset to `0`, then quit with **Command-Q** and shut
   down Mac OS 9.2.2 cleanly.

## SheepKit and Toolbox ABI verification (`#48`)

`kit/SheepKit/RustAbi.h` and `kit/SheepKit/RustRuntime.c` define the opt-in
C <-> Rust ABI contract for `SheepKit` and Classic Mac OS Toolbox calls:

- **Scalar and explicit-pointer FFI:** Public `SheepKit` bindings only pass
  scalars and explicit pointers across `extern "C"`. `tools/rust_ppc.py` checks
  every `extern "C"` declaration and callback type alias (`tests/rust_abi_negative.py`
  verifies compile-time/preflight rejection of by-value aggregate arguments,
  by-value aggregate returns, callbacks taking/returning by-value aggregates,
  and naturally aligned `FSSpec` structs).
- **`mac68k` 2-byte packing:** Classic Toolbox structs (`Point`, `Rect`,
  `RGBColor`, `EventRecord`, `FSSpec`, `CInfoPBRec`, `HParamBlockRec`) use
  `#[repr(C, packed(2))]` in Rust and `_Static_assert` against `<Multiverse.h>`
  in C, plus `SheepLayoutDesc` validation at boundary entry before dereferencing.
- **Toolbox shims and isolated `sret` probe:** `sheep_tb_pt_in_rect` wraps
  by-value `PtInRect(Point, const Rect *)` through explicit pointers. An
  isolated `sret` probe (`examples/SheepKitRust/src/sret_probe.rs` and
  `examples/SheepKitRust/sheep_kit_sret_probe.h`) tests 4-byte (`Point`-sized),
  8-byte (`Rect`-sized), and 16-byte struct returns in both directions
  (`C -> Rust` and `Rust -> C`) while staying excluded from `kit/SheepKit/RustAbi.h`.
  Measured PowerPC XCOFF (`rustc` `powerpc-ibm-aix` / Retro68 `powerpc-apple-macos-gcc`)
  codegen passes a hidden `r3` output pointer for 4B, 8B, and 16B `sret` values,
  whereas by-value 4B arguments pack into GPRs and non-AIX ABIs (such as `aarch64`
  or SysV PPC) return small aggregates in registers. `kit/SheepKit/RustAbi.h`
  therefore forbids by-value aggregate returns and arguments on public bindings.
- **Bidirectional register/stack spill verification:** `INTERLEAVED_FP` passes 32
  interleaved integer and `double` arguments (`16` pairs, exhausting `r3..r10` and
  `f1..f13` onto the stack) in both `C -> Rust` (`sheep_abi_interleaved_fp`) and
  `Rust -> C` (`sheep_abi_interleaved_fp_rust_to_c` -> `sheep_c_interleaved_fp_sink`).

Build and verify the host and guest ABI targets (opt-in; ordinary `make test`
and `make build` stay Rust-free):

```sh
make rust-abi
make test-rust-abi
make test-rust-abi-negative
python3 -B tests/rust_abi_forks.py
```

This builds `SheepKitRust` (`SkR1`, interactive `640x480` `LabKit` UI) and
`RustAbiProbe` (`RaP1`, headless `TestOut:rust_abi_report.txt` + nonce-matched
`[SHEEPSTATION-TESTBENCH]` probe) under `out/rust-abi/`.

## Batch image converter (`#49`)

See [Batch image converter](batch-image-converter.md) for `apps/SheepBatchImage/`
(`make batch-image-rust`, `make test-batch-image`), which pairs a `core`-only
(`-Zbuild-std=core`) `#![no_std]` filter with `SheepKit` file-ownership checks
and optional `MPLibrary` tile workers.
