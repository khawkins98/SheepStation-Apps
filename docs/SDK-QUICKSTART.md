# SheepStation Hybrid 1.0 SDK Quickstart

This standalone SDK snapshot contains everything needed to build, package,
sign, verify, and ship a classic Mac OS 9 PowerPC Hybrid 1.0 application from
an external repository:

- `kit/SheepHybrid/SheepHybrid.{h,c}`: pure C11 transport library (Gestalt
  3-selector discovery gate, `0xfe67` wire framing, `'ShHM'` ID 128 manifest
  parser with `SHSG` v1 support, SHA-256, FNV-1a32, central `SheepHybridPump()`
  event demultiplexer, and cooperative tile / bidirectional streaming helpers).
- `kit/SheepHybrid/SheepHybridMac.{h,c}`: Classic Mac OS 9 PowerPC transport
  adapter (Gestalt probing, single cached 68k MixedMode `UniversalProcPtr` for
  `0xfe67`, `'ShHM'` ID 128 resource reader, and bounded `FSpOpenDF`/`FSRead`
  data-fork streaming with `SheepHybridMacDispose()` cleanup).
- `kit/SheepHybrid/SheepHybridCanvas.{h,c}`: standalone Classic Mac OS 9
  32-bit `GWorld` surface helper for Hybrid `1.1` (`Init`, `Resize`,
  `AcquireAndBlit`, `Blit`, and `Dispose`) using `CopyBits(srcCopy)`.
- `tools/hybrid/`: packager (`pack.py`), verifier (`verify.py`), ECDSA P-256
  signer (`sign.py`), `'cfrg'` 0 patcher (`cfrg.py`), manifest codec
  (`manifest.py`), MacBinary II / resource fork codec (`rsrc.py`), and HFS
  disc builder (`hfs_image.py`).
- `tools/catalog.py`, `tools/disc.py`: self-contained HFS layout and
  driver-free disc wrapper helpers used by `verify.py` and `hfs_image.py`.
- `contracts/v1.0/`: frozen Hybrid 1.0 specifications (`package-format.md`,
  `guest-protocol.md`, `module-abi.md`), `contracts_v1_0.json`, and all 74
  conformance fixtures.
- `retro68.lock`: local image tag pinned to the Retro68 fork source commit.
- `SDK-MANIFEST.json`: SHA-256 digests and sizes for every file in this SDK.

## Prerequisites

- Git and Docker with linux/amd64 support. Run `bash retro68.sh --build` from the snapshot root to prepare the pinned compiler.
- Python 3.10+ (standard library only; zero extra pip packages)
- `openssl` CLI (macOS ships `/usr/bin/openssl`; Homebrew OpenSSL also works)
- `hfsutils` (`hformat`, `hcopy`, `humount`) when wrapping `.dsk` images
- A WebAssembly compiler producing a zero-import module (Rust, C/clang, etc.)

## 1. Build the PowerPC Shell

Link `kit/SheepHybrid/SheepHybrid.c` and `kit/SheepHybrid/SheepHybridMac.c`
into your Retro68 PowerPC application (`TYPE APPL`, unique 4-char creator code,
`'SIZE'` ID `-1` resource with enough RAM for your UI and streaming buffers).
Use `SheepHybridMacTransport()` as the `SheepHybridTransport` vtable, and call
`SheepHybridMacDispose()` after `SheepHybridClose()` when exiting.

For cooperative `POLL` handling when jobs, tiles, and streams may interleave
on the same session, prefer `SheepHybridPump(s, tr, dst_buf, dst_cap, handlers,
out_events_handled)` with a caller-supplied buffer (up to `SH_POLL_MAX_CAP` =
256 KiB for full viewport tiles or >32 KiB job replies) and a
`SheepHybridEventHandlers` table. The `*_Ex` tile/stream helpers also route
interleaved events (`SheepHybridDrainTilesEx`, `SheepHybridStreamUploadChunkEx`,
`SheepHybridStreamUploadCommitEx`, `SheepHybridStreamDownloadPollEx`,
`SheepHybridStreamDownloadCommitEx`). Note that `SheepHybridStream*Ex` use
`s->chunk_buf` (32 KiB) for compact non-tile events; drain 256 KiB
`TILE_FRAME`s via `SheepHybridPump()` or `SheepHybridDrainTilesEx()`.
Callback buffer pointers are borrowed for the callback duration only, and
callbacks must not re-enter `SheepHybridPump()` or any `*_Ex` helper.

Note: `SheepHybridValidateFrame()` is host/test-only and guarded behind
`#ifdef SH_ENABLE_HOST_VALIDATION`. Guest-side `OPEN_CHUNK` streaming skips
redundant SHA-256 re-hashing of the PEF and Wasm payload; the host broker
verifies both digests against `'ShHM'` ID `128` on `OPEN_COMMIT`.

Frozen Hybrid 1.0 constants (defined in `kit/SheepHybrid/SheepHybrid.h`):

- Protocol version: `1.0` (`SH_PROTO_MAJOR=1`, `SH_PROTO_MINOR=0`)
- Module ABI version: `0x00010000` (`SH_MODULE_ABI_VER`)
- Gestalt selectors: `'ShHb' = 0x53480100`, `'ShHc' = 0x4859000F`,
  `'ShHk' = 0x4879496D`
- Optional feature bits: `0x0001` (`SH_FEAT_VIEWPORT_TILES`),
  `0x0002` (`SH_FEAT_STREAMS`)

Always call `SheepHybridDiscover()` before any `0xfe67` trap. When the host
broker is absent, fall back gracefully without trapping.

### Additive Hybrid 1.1 Surface and Diagnostics API

Hybrid `1.1` is backwards-compatible with `1.0` brokers and modules. On a
`1.1` host (`proto_minor >= 1`, `SH_CAP_SHM_SURFACE = 0x0010`,
`SH_CAP_DIAG_ERR = 0x0020`), `SheepHybrid` exposes:

- `SheepHybridSurfaceOpen(s, tr, width, height, &out_surface_gen)` (`0x000F`)
- `SheepHybridSurfaceRender(s, tr, doc_handle, surface_gen, arg0, arg1, ts_ms, &out_req_id)` (`0x0010`)
- `SheepHybridSurfaceAcquire(s, tr, surface_gen, dst_buf, dst_rowbytes, w, h, last_seq, &out_seq, &out_w, &out_h, &out_updated)` (`0x0011`)
- `SheepHybridGetLastError(s, tr, out_buf, out_cap, &out_len, &out_code)` (`0x0012`, clamped `<= 256` bytes)

Against a `1.0` host (`s->proto_minor < 1`), all four helpers return `0`
locally with `s->last_err_code = SH_ERR_BAD_VERSION` without invoking `0xfe67`.
For Classic Mac OS 9 rendering, link `kit/SheepHybrid/SheepHybridCanvas.c` to
acquire pixels directly into a locked 32-bit `GWorld` and blit via `CopyBits`.

## 2. Build the Zero-Import WebAssembly Engine

Your `.wasm` module must satisfy `contracts/v1.0/module-abi.md`:

- Zero imports (no import section, or count `0`)
- No `start` section
- Exported linear `"memory"` with an explicit `max_pages` limit
- Core exports (`optional_features = 0`, 6 total):
  `memory`, `sh_abi_version`, `sh_alloc`, `sh_free`, `sh_dispatch`, `sh_close`
- `sh_abi_version()` must return `0x00010000` (65536) for `1.0` or `0x00010001` (65537) for `1.1`
- Optional `0x0001` (`VIEWPORT_TILES`, +1 export): `sh_render_tile`
- Optional `0x0002` (`STREAMS`, +2 exports): `sh_stream_commit`,
  `sh_stream_export`
- Hybrid `1.1` feature `0x0004` (`SH_FEAT_SURFACE`, +1 export):
  `sh_render_surface(doc_handle, width, height, arg0, arg1, ts_ms) -> i32`
  (allowed in `required_features` or `optional_features` on `1.1` manifests;
  unknown feature bits `>= 0x08` are rejected)
- Benign LLVM/lld `wasm32` linker exports permitted alongside the exact
  contract set: `__data_end` (global `0x03`), `__heap_base` (global `0x03`),
  and `__indirect_function_table` (table `0x01`). Any other extra export,
  wrong-kind linker export, or import is rejected.

Ensure `requested_mem_mib * 16 >= max_pages` (1 MiB equals 16 Wasm 64 KiB
pages) or the host broker will reject instantiation with `QUOTA_EXCEEDED`.

## 3. Package and Verify

Run from a repo referencing this SDK directory as `$SDK`:

```sh
PYTHONPATH="$SDK" python3 -B "$SDK/tools/hybrid/pack.py" \
  --input build/MyApp.bin \
  --payload build/engine.wasm \
  --output build/MyApp-hybrid.bin \
  --package-id com.example.myapp \
  --app-version 1.0.0 \
  --optional-features 0 \
  --requested-mem-mib 16

PYTHONPATH="$SDK" python3 -B "$SDK/tools/hybrid/verify.py" \
  build/MyApp-hybrid.bin --json
```

`pack.py` embeds the `.wasm` payload 8-byte aligned after the PEF container,
patches `'cfrg'` ID `0` to the exact nonzero `pef_length` (never `kWholeFork`),
writes the canonical 220-byte `'ShHM'` ID `128` manifest, and computes the
non-circular `canonical_package_digest`.

## 4. Sign with `SHSG` v1 (Optional, Recommended for Distribution)

Generate a publisher keypair outside your source repository (never commit
private keys):

```sh
PYTHONPATH="$SDK" python3 -B "$SDK/tools/hybrid/sign.py" generate-key \
  --out /tmp/publisher-dev.pem \
  --publisher-id com.example.publisher
```

Sign (or re-sign) your packaged `.bin`:

```sh
PYTHONPATH="$SDK" python3 -B "$SDK/tools/hybrid/sign.py" sign \
  --input build/MyApp-hybrid.bin \
  --output build/MyApp-signed.bin \
  --key /tmp/publisher-dev.pem \
  --publisher-id com.example.publisher

PYTHONPATH="$SDK" python3 -B "$SDK/tools/hybrid/verify.py" \
  --require-signed build/MyApp-signed.bin --json
```

Signing appends the `SHSG` v1 ECDSA P-256 block tightly after the `.wasm`
bytes inside the payload slice, updates `sig_offset`, `sig_length`, and
`payload_length` in `'ShHM'` 128, and preserves `canonical_package_digest`
and `payload_sha256`.

## 5. Approve Locally in `hybrid-approvals.json`

Use the `trusted_publishers_entry` printed by `sign.py` in your local
SheepStation `hybrid-approvals.json` (no compiled-in allowlists exist):

```json
{
  "trusted_publishers": [
    {
      "publisher_id": "com.example.publisher",
      "pubkey_sha256": "<64 lowercase hex chars>",
      "trust_tier": "third_party",
      "max_mem_mib": 256,
      "max_timeout_ms": 30000,
      "allow_tiles": true
    }
  ]
}
```

Revocation (`"revoked_publishers"`) overrides both `"trusted_publishers"` and
per-digest `"entries"`. Setting `"kill_switch": true` or
`NS_HYBRID_KILL_SWITCH=1` blocks all new launches immediately.

## 6. Wrap into a Bootable/Mountable HFS Disc Image

```sh
PYTHONPATH="$SDK" python3 -B - <<'PY'
from pathlib import Path
from tools.hybrid.hfs_image import build_hfs_disc

build_hfs_disc(
    Path("build/MyApp-signed.bin").read_bytes(),
    Path("out/MyApp.dsk"),
    app_name="MyApp",
    volume_label="MyApp",
)
PY

PYTHONPATH="$SDK" python3 -B "$SDK/tools/hybrid/verify.py" \
  --require-signed out/MyApp.dsk --app-name MyApp --json
```

## 7. Ship a Module-Only Update

To update only the WebAssembly engine while keeping the PowerPC shell intact:

1. Rebuild `engine-v2.wasm` with the same `optional_features` mask.
2. Re-run `pack.py` against the exact same `build/MyApp.bin` shell.
3. Re-sign with the same publisher key and `publisher_id`.
4. Confirm `pef_sha256` matches v1, `payload_sha256` differs, and
   `canonical_package_digest` differs.
5. An existing `trusted_publishers` entry approves the updated package
   automatically without editing `hybrid-approvals.json`.
